//
// lisa OUTPUT.s GRAFTYPES.a FILE.a ...
//
// Translates Bill Atkinson's Lisa Workshop 68000 QuickDraw assembly files
// into one GNU assembler file for `m68k-elf-as -m68000 --register-prefix-optional`.
//
// Each `.PROC` or `.FUNC` in Lisa Workshop assembly opens a local label
// scope.  Symbols in `GrafTypes.a` and symbols exported by `.PROC`, `.FUNC`
// or `.DEF` keep global names.  Every other label or `.EQU` inside procedure
// N receives the prefix `_pN_`.  File-top `.EQU` symbols outside
// `GrafTypes.a` receive `_fM_`.  Sub-local `@` labels reset at each normal
// label.  Unsized index registers in `(An,Xn)` get the Lisa `.w` default.
// Single-register `LABEL(Dn)` operands become `LABEL(pc,Dn.w)`.
//

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../util/room.h"

typedef struct {
    char** names;
    long count, room;
} sym_list;

typedef struct {
    sym_list exports;
    sym_list defs;
} proc_scope;

static void add_sym(sym_list* list, const char* name) {
    for(long idx=0; idx < list->count; idx++) {
        if (!strcmp(list->names[idx], name)) return;
    }
    ONE_MORE(list->names, list->count, list->room);
    char* copy = NULL;
    text_more(&copy, "%s", name);
    list->names[list->count++] = copy;
}

static bool has_sym(const sym_list* list, const char* name) {
    for(long idx=0; idx < list->count; idx++) {
        if (!strcmp(list->names[idx], name)) return(true);
    }
    return(false);
}

// Normalizes a Lisa identifier: lowercase letters, `_at_` for `@`, and `_`
// for internal dots such as `ONE.5`.
static char* norm_ident(const char* s, size_t len) {
    char* out = NULL;
    for(size_t idx=0; idx < len; idx++) {
        unsigned char c = (unsigned char)s[idx];
        if (c == '@') text_more(&out, "_at_");
        else if (c == '.') text_more(&out, "_");
        else text_more(&out, "%c", tolower(c));
    }
    if (!out) text_more(&out, "");
    return(out);
}

static bool is_data_reg(const char* s) {
    return(s[0] == 'd' && s[1] >= '0' && s[1] <= '7' && s[2] == '\0');
}

static bool is_addr_or_pc(const char* s) {
    if (s[0] == 'a' && s[1] >= '0' && s[1] <= '7' && s[2] == '\0') return(true);
    return(!strcmp(s, "sp") || !strcmp(s, "pc"));
}

static bool is_reg(const char* s) {
    if (is_data_reg(s) || is_addr_or_pc(s)) return(true);
    return(!strcmp(s, "sr") || !strcmp(s, "ccr") || !strcmp(s, "usp"));
}

static bool is_sized_reg(const char* s, bool data_only, char* base_out, char* size_out) {
    size_t len = strlen(s);
    char size = '\0';
    size_t base_len = len;
    if (len >= 4 && s[len - 2] == '.' && (s[len - 1] == 'w' || s[len - 1] == 'l')) {
        size = s[len - 1];
        base_len = len - 2;
    }
    if (base_len >= 8) return(false);
    memcpy(base_out, s, base_len);
    base_out[base_len] = '\0';
    bool ok = data_only ? is_data_reg(base_out) : (is_data_reg(base_out) || is_addr_or_pc(base_out));
    if (!ok) return(false);
    *size_out = size;
    return(true);
}

// Strips trailing `\r`, `\n`, `;` comments outside single quotes, and `*`
// comments at column 0.
static void strip_comment(char* line) {
    if (line[0] == '*') {
        line[0] = '\0';
        return;
    }
    bool in_quote = false;
    size_t idx = 0;
    for(; line[idx]; idx++) {
        if (line[idx] == '\r' || line[idx] == '\n') break;
        if (line[idx] == '\'') in_quote = !in_quote;
        else if (line[idx] == ';' && !in_quote) break;
    }
    while (idx > 0 && (line[idx - 1] == ' ' || line[idx - 1] == '\t')) idx--;
    line[idx] = '\0';
}

// Splits a stripped line into its optional label, directive or mnemonic,
// and operands.
static void split_line(const char* line, char** label, char** op, char** args) {
    *label = NULL;
    *op = NULL;
    *args = NULL;
    const char* p = line;
    if (*p && !isspace((unsigned char)*p)) {
        const char* start = p;
        while (*p && !isspace((unsigned char)*p) && *p != ':') p++;
        *label = norm_ident(start, (size_t)(p - start));
        if (*p == ':') p++;
    }
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) return;

    const char* op_start = p;
    while (*p && !isspace((unsigned char)*p) && *p != '(') p++;
    size_t op_len = (size_t)(p - op_start);

    // Handle an indented `NAME .EQU EXPR` line if one occurs.
    if (!*label) {
        const char* q = p;
        while (*q && isspace((unsigned char)*q)) q++;
        if ((q[0] == '.') &&
            tolower((unsigned char)q[1]) == 'e' &&
            tolower((unsigned char)q[2]) == 'q' &&
            tolower((unsigned char)q[3]) == 'u' &&
            (!q[4] || isspace((unsigned char)q[4]))) {
            *label = norm_ident(op_start, op_len);
            op_start = q;
            q += 4;
            op_len = 4;
            p = q;
        }
    }

    for(size_t idx=0; idx < op_len; idx++) {
        text_more(op, "%c", tolower((unsigned char)op_start[idx]));
    }
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p) text_more(args, "%s", p);
}

static void add_csv_syms(sym_list* list, sym_list* also, const char* args, bool first_only) {
    if (!args) return;
    const char* p = args;
    while (*p) {
        while (*p && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (!*p) break;
        const char* start = p;
        while (*p && !isspace((unsigned char)*p) && *p != ',') p++;
        char* sym = norm_ident(start, (size_t)(p - start));
        if (sym[0]) {
            add_sym(list, sym);
            if (also) add_sym(also, sym);
        }
        free(sym);
        if (first_only) break;
    }
}

static char* resolve_sym(const char* ident, long file_id, long proc_id, long at_scope,
                         const proc_scope* procs, const sym_list* file_defs) {
    char* out = NULL;
    if (!strncmp(ident, "_at_", 4)) {
        text_more(&out, "_a%ld_%s", at_scope, ident + 4);
        return(out);
    }
    if (is_reg(ident)) {
        text_more(&out, "%s", ident);
        return(out);
    }
    if (proc_id > 0 && has_sym(&procs[proc_id].defs, ident) && !has_sym(&procs[proc_id].exports, ident)) {
        text_more(&out, "_p%ld_%s", proc_id, ident);
        return(out);
    }
    if (file_id > 0 && has_sym(&file_defs[file_id], ident) &&
        !(proc_id > 0 && has_sym(&procs[proc_id].exports, ident))) {
        text_more(&out, "_f%ld_%s", file_id, ident);
        return(out);
    }
    // `fp` is an alias for `%a6` under `--register-prefix-optional`.
    if (!strcmp(ident, "fp")) text_more(&out, "_qd_fp");
    else text_more(&out, "%s", ident);
    return(out);
}

// Rewrites parenthesized 68000 addressing modes after symbols and literals
// have been normalized:
//   `LABEL(d0)`     -> `LABEL(pc,d0.w)`
//   `0(a1,d0)`      -> `0(a1,d0.w)`
//   `(a1,d0)`       -> `0(a1,d0.w)`
static char* fix_addressing(const char* src) {
    char* out = NULL;
    size_t n = strlen(src);
    size_t idx = 0;
    while (idx < n) {
        if (src[idx] != '(') {
            text_more(&out, "%c", src[idx++]);
            continue;
        }
        size_t close = idx + 1;
        bool nested = false;
        while (close < n && src[close] != ')') {
            if (src[close] == '(') {
                nested = true;
                break;
            }
            close++;
        }
        if (nested || close >= n) {
            text_more(&out, "%c", src[idx++]);
            continue;
        }
        // Trim whitespace inside `(...)`.
        size_t a = idx + 1, b = close;
        while (a < b && isspace((unsigned char)src[a])) a++;
        while (b > a && isspace((unsigned char)src[b - 1])) b--;
        char* inner = NULL;
        text_more(&inner, "%.*s", (int)(b - a), src + a);

        bool has_disp = idx > 0 && src[idx - 1] != ',' && !isspace((unsigned char)src[idx - 1]) && src[idx - 1] != '(';
        char reg1[16], reg2[16], sz1 = '\0', sz2 = '\0';
        char* comma = strchr(inner, ',');
        if (!comma && is_sized_reg(inner, true, reg1, &sz1)) {
            if (!has_disp) text_more(&out, "0");
            text_more(&out, "(pc,%s.%c)", reg1, sz1 ? sz1 : 'w');
            free(inner);
            idx = close + 1;
            continue;
        }
        if (comma && !strchr(comma + 1, ',')) {
            *comma = '\0';
            char* p1 = inner;
            char* p2 = comma + 1;
            while (*p1 && isspace((unsigned char)*p1)) p1++;
            while (*p2 && isspace((unsigned char)*p2)) p2++;
            size_t l1 = strlen(p1);
            while (l1 > 0 && isspace((unsigned char)p1[l1 - 1])) p1[--l1] = '\0';
            if (is_addr_or_pc(p1) && is_sized_reg(p2, false, reg2, &sz2)) {
                if (!has_disp) text_more(&out, "0");
                text_more(&out, "(%s,%s.%c)", p1, reg2, sz2 ? sz2 : 'w');
                free(inner);
                idx = close + 1;
                continue;
            }
            *comma = ',';
        }
        text_more(&out, "(%s)", inner);
        free(inner);
        idx = close + 1;
    }
    if (!out) text_more(&out, "");
    return(out);
}

static char* translate_args(const char* args, bool is_byte, bool is_ascii,
                            long file_id, long proc_id, long at_scope,
                            const proc_scope* procs, const sym_list* file_defs) {
    char* step = NULL;
    if (!args) {
        text_more(&step, "");
        return(step);
    }
    if (is_ascii) {
        const char* p = strchr(args, '\'');
        if (!p) {
            text_more(&step, "%s", args);
            return(step);
        }
        p++;
        text_more(&step, "\"");
        while (*p) {
            if (*p == '\'' && p[1] == '\'') {
                text_more(&step, "'");
                p += 2;
                continue;
            }
            if (*p == '\'') break;
            if (*p == '\\' || *p == '"') text_more(&step, "\\");
            text_more(&step, "%c", *p++);
        }
        text_more(&step, "\"");
        return(step);
    }

    const char* p = args;
    while (*p) {
        if (*p == '\'') {
            p++;
            uint32_t packed = 0;
            int count = 0;
            while (*p) {
                unsigned char c;
                if (*p == '\'' && p[1] == '\'') {
                    c = '\'';
                    p += 2;
                } else if (*p == '\'') {
                    p++;
                    break;
                } else {
                    c = (unsigned char)*p++;
                }
                if (is_byte) {
                    if (count > 0) text_more(&step, ",");
                    text_more(&step, "0x%02x", c);
                } else {
                    packed = (packed << 8) | c;
                }
                count++;
            }
            if (!is_byte) text_more(&step, "0x%x", packed);
            continue;
        }
        if (*p == '$' && isxdigit((unsigned char)p[1])) {
            p++;
            text_more(&step, "0x");
            while (isxdigit((unsigned char)*p)) text_more(&step, "%c", tolower((unsigned char)*p++));
            continue;
        }
        if (*p == '%' && (p[1] == '0' || p[1] == '1')) {
            p++;
            text_more(&step, "0b");
            while (*p == '0' || *p == '1') text_more(&step, "%c", *p++);
            continue;
        }
        if (*p == '<') {
            text_more(&step, "(");
            p++;
            continue;
        }
        if (*p == '>') {
            text_more(&step, ")");
            p++;
            continue;
        }
        if (isalpha((unsigned char)*p) || *p == '_' || *p == '@') {
            const char* start = p++;
            for(;;) {
                if (isalnum((unsigned char)*p) || *p == '_') p++;
                else if (*p == '.' && isdigit((unsigned char)p[1])) p++;
                else break;
            }
            char* ident = norm_ident(start, (size_t)(p - start));
            char* resolved = resolve_sym(ident, file_id, proc_id, at_scope, procs, file_defs);
            text_more(&step, "%s", resolved);
            free(ident);
            free(resolved);
            if (*p == '.' && (tolower((unsigned char)p[1]) == 'w' || tolower((unsigned char)p[1]) == 'l') &&
                !isalnum((unsigned char)p[2]) && p[2] != '_') {
                text_more(&step, ".%c", tolower((unsigned char)p[1]));
                p += 2;
            }
            continue;
        }
        text_more(&step, "%c", *p++);
    }
    if (!step) text_more(&step, "");
    char* fixed = fix_addressing(step);
    free(step);
    return(fixed);
}

static const char* map_branch_op(const char* op, char* buf) {
    static const char* const bops[] = {
        "bra", "bsr", "bhi", "bls", "bcc", "bcs", "bne", "beq", "bvc",
        "bvs", "bpl", "bmi", "bge", "blt", "bgt", "ble", "bhs", "blo"
    };
    size_t len = strlen(op);
    bool dot_s = len == 5 && op[3] == '.' && op[4] == 's';
    if (len != 3 && !dot_s) return(op);
    for(size_t idx=0; idx < sizeof(bops) / sizeof(bops[0]); idx++) {
        if (!strncmp(op, bops[idx], 3)) {
            const char* cc = !strncmp(op, "bhs", 3) ? "bcc" : !strncmp(op, "blo", 3) ? "bcs" : op;
            if (dot_s) snprintf(buf, 16, "j%.3s", cc);
            else snprintf(buf, 16, "%.3s.w", cc);
            return(buf);
        }
    }
    return(op);
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s OUTPUT.s GRAFTYPES.a FILE.a ...\n", argv[0]);
        return(1);
    }
    int nfiles = argc - 2;
    char** paths = argv + 2;

    sym_list globals = {0};
    sym_list* file_defs = room_for((size_t)nfiles, sizeof(sym_list));
    proc_scope* procs = NULL;
    long proc_count = 0, proc_room = 0;
    ONE_MORE(procs, proc_count, proc_room);
    proc_count = 1; // index 0 is outside any procedure

    char* line = NULL;
    long line_room = 0;

    // Pass 1: collect global exports, file-top `.EQU` symbols, and local
    // definitions inside each `.PROC` or `.FUNC`.
    for(int f=0; f < nfiles; f++) {
        FILE* in = fopen(paths[f], "rb");
        if (!in) {
            perror(paths[f]);
            return(1);
        }
        long cur_proc = 0;
        bool in_macro = false;
        while (line_of(in, &line, &line_room)) {
            strip_comment(line);
            if (!line[0]) continue;
            char *label, *op, *args;
            split_line(line, &label, &op, &args);
            if (op && !strcmp(op, ".macro")) in_macro = true;
            if (in_macro) {
                if (op && !strcmp(op, ".endm")) in_macro = false;
                free(label), free(op), free(args);
                continue;
            }
            if (op && !strcmp(op, ".end")) {
                free(label), free(op), free(args);
                break;
            }
            if (op && (!strcmp(op, ".proc") || !strcmp(op, ".func"))) {
                ONE_MORE(procs, proc_count, proc_room);
                cur_proc = proc_count++;
                add_csv_syms(&procs[cur_proc].exports, &globals, args, true);
            } else if (op && !strcmp(op, ".def") && cur_proc > 0) {
                add_csv_syms(&procs[cur_proc].exports, &globals, args, false);
            } else if (label && label[0]) {
                if (f == 0) add_sym(&globals, label);
                else if (cur_proc == 0) add_sym(&file_defs[f], label);
                else add_sym(&procs[cur_proc].defs, label);
            }
            free(label), free(op), free(args);
        }
        fclose(in);
    }

    // Pass 2: emit one GNU assembler source file.
    char* out = NULL;
    text_more(&out,
              "| Generated by lisa.c from QuickDraw.\n"
              "        .text\n"
              "        .equ grafbegin, 0x800\n"
              "        .equ jhidecursor, 0x800\n"
              "        .equ jshowcursor, 0x804\n"
              "        .equ jshieldcursor, 0x808\n"
              "        .equ jscrnaddr, 0x80c\n"
              "        .equ jscrnsize, 0x810\n"
              "        .equ jinitcrsr, 0x814\n"
              "        .equ jsetcrsr, 0x818\n"
              "        .equ jcrsrobscure, 0x81c\n"
              "        .equ jswapfont, 0x8e0\n"
              "        .equ widthptr, 0xb2a\n"
              "        .equ dsmemfullerr, 25\n");

    long next_proc = 1;
    long at_scope = 1;
    bool in_bytes = false;
    for(int f=0; f < nfiles; f++) {
        FILE* in = fopen(paths[f], "rb");
        if (!in) {
            perror(paths[f]);
            return(1);
        }
        text_more(&out, "\n| --- %s ---\n", paths[f]);
        long cur_proc = 0;
        bool in_macro = false;
        int lineno = 0;
        while (line_of(in, &line, &line_room)) {
            lineno++;
            strip_comment(line);
            if (!line[0]) continue;
            char *label, *op, *args;
            split_line(line, &label, &op, &args);
            if (op && !strcmp(op, ".macro")) in_macro = true;
            if (in_macro) {
                if (op && !strcmp(op, ".endm")) in_macro = false;
                free(label), free(op), free(args);
                continue;
            }
            if (op && (!strcmp(op, ".include") || !strcmp(op, ".ref") ||
                       !strcmp(op, ".list") || !strcmp(op, ".nolist"))) {
                free(label), free(op), free(args);
                continue;
            }
            if (op && !strcmp(op, ".end")) {
                free(label), free(op), free(args);
                break;
            }
            if (op && (!strcmp(op, ".proc") || !strcmp(op, ".func"))) {
                cur_proc = next_proc++;
                at_scope++;
                if (in_bytes) {
                    text_more(&out, "        .even\n");
                    in_bytes = false;
                }
                if (procs[cur_proc].exports.count > 0) {
                    const char* entry = procs[cur_proc].exports.names[0];
                    text_more(&out, "        .even\n        .globl %s\n%s:\n", entry, entry);
                }
                free(label), free(op), free(args);
                continue;
            }
            if (op && !strcmp(op, ".def")) {
                for(long idx=0; cur_proc > 0 && idx < procs[cur_proc].exports.count; idx++) {
                    text_more(&out, "        .globl %s\n", procs[cur_proc].exports.names[idx]);
                }
                free(label), free(op), free(args);
                continue;
            }
            if (op && !strcmp(op, ".equ")) {
                if (!label || !args) {
                    fprintf(stderr, "%s:%d: malformed .EQU\n", paths[f], lineno);
                    return(1);
                }
                char* lhs = (f == 0) ? NULL : resolve_sym(label, f, cur_proc, at_scope, procs, file_defs);
                if (!lhs) text_more(&lhs, "%s", label);
                char* rhs = translate_args(args, false, false, f, cur_proc, at_scope, procs, file_defs);
                text_more(&out, "        .equ %s, %s\n", lhs, rhs);
                free(lhs), free(rhs), free(label), free(op), free(args);
                continue;
            }

            bool this_is_byte = op && (!strcmp(op, ".byte") || !strcmp(op, ".ascii") || !strcmp(op, ".blkb"));
            if (!this_is_byte && in_bytes && (op || label)) {
                // Align to an even address before a word, long or instruction,
                // unless this line is only a byte label; check `op`.
                if (op) {
                    text_more(&out, "        .even\n");
                    in_bytes = false;
                }
            }

            if (label && label[0]) {
                if (strncmp(label, "_at_", 4) != 0) at_scope++;
                char* resolved = resolve_sym(label, f, cur_proc, at_scope, procs, file_defs);
                text_more(&out, "%s:\n", resolved);
                free(resolved);
            }
            if (!op) {
                free(label), free(args);
                continue;
            }

            if (this_is_byte) in_bytes = true;

            if (!strcmp(op, "unlink")) {
                char* full = translate_args(args, false, false, f, cur_proc, at_scope, procs, file_defs);
                char* comma = strchr(full, ',');
                if (comma) *comma = '\0';
                text_more(&out,
                          "        unlk a6\n"
                          "        .if (%s) == 0\n"
                          "        rts\n"
                          "        .elseif (%s) == 4\n"
                          "        move.l (sp)+,(sp)\n"
                          "        rts\n"
                          "        .else\n"
                          "        move.l (sp)+,a0\n"
                          "        add.w #(%s),sp\n"
                          "        jmp (a0)\n"
                          "        .endif\n",
                          full, full, full);
                free(full);
            } else if (!strcmp(op, "_longmul")) {
                text_more(&out, "        .word 0xa867\n");
            } else if (!strcmp(op, "_fixmul")) {
                text_more(&out, "        .word 0xa868\n");
            } else if (!strcmp(op, "_fixratio")) {
                text_more(&out, "        .word 0xa869\n");
            } else if (!strcmp(op, "_newhandle")) {
                text_more(&out, "        .word 0xa122\n");
            } else if (!strcmp(op, "_disposhandle")) {
                text_more(&out, "        .word 0xa023\n");
            } else if (!strcmp(op, "_sethandlesize")) {
                text_more(&out, "        .word 0xa024\n");
            } else if (!strcmp(op, "_gethandlesize")) {
                text_more(&out, "        .word 0xa025\n");
            } else if (!strcmp(op, "_hlock")) {
                text_more(&out, "        .word 0xa029\n");
            } else if (!strcmp(op, "_hunlock")) {
                text_more(&out, "        .word 0xa02a\n");
            } else if (!strcmp(op, "_getscrnbits")) {
                text_more(&out, "        .word 0xa833\n");
            } else if (!strcmp(op, "_syserror")) {
                text_more(&out, "        .word 0xa9c9\n");
            } else if (!strcmp(op, "_stackavail")) {
                text_more(&out, "        move.l sp,d0\n        sub.l 0x114,d0\n");
            } else if (!strcmp(op, "_swapfont")) {
                text_more(&out, "        move.l 0x8e0,a0\n        jsr (a0)\n");
            } else if (!strcmp(op, ".blkb") || !strcmp(op, ".block")) {
                char* rhs = translate_args(args, false, false, f, cur_proc, at_scope, procs, file_defs);
                text_more(&out, "        .space %s\n", rhs);
                free(rhs);
            } else if (!strcmp(op, ".blkw")) {
                char* rhs = translate_args(args, false, false, f, cur_proc, at_scope, procs, file_defs);
                text_more(&out, "        .space 2*(%s)\n", rhs);
                free(rhs);
            } else if (!strcmp(op, ".blkl")) {
                char* rhs = translate_args(args, false, false, f, cur_proc, at_scope, procs, file_defs);
                text_more(&out, "        .space 4*(%s)\n", rhs);
                free(rhs);
            } else {
                bool is_byte_lit = !strcmp(op, ".byte");
                bool is_ascii_lit = !strcmp(op, ".ascii");
                char bop[16];
                const char* emitted_op = map_branch_op(op, bop);
                char* rhs = translate_args(args, is_byte_lit, is_ascii_lit, f, cur_proc, at_scope, procs, file_defs);
                if (rhs[0]) text_more(&out, "        %s %s\n", emitted_op, rhs);
                else text_more(&out, "        %s\n", emitted_op);
                free(rhs);
            }
            free(label), free(op), free(args);
        }
        fclose(in);
    }
    if (in_bytes) text_more(&out, "        .even\n");

    if (!write_whole(argv[1], out, strlen(out))) {
        perror(argv[1]);
        return(1);
    }
    free(out);
    free(line);
    return(0);
}
