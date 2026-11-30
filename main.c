//
// hexaforth [IMAGE.hex | --machine BITS] [--typed FILE.fs] [--evaluate TEXT]
//           [--trace TEXT] [--expect 'TEXT -> CELLS'] [DISK.img [MEMORY.out]]
//
// Runs an image on the reference VM (vm.c).
//
//   IMAGE.hex        The image to run.  An argument that ends in .hex is
//                    the image.  The default is the nucleus that CMake
//                    built for the first machine in util/machines.
//   --machine BITS   Run the built nucleus of the machine with BITS-bit
//                    cells: 16, 32 or 64.
//   --typed FILE.fs  Use FILE.fs as the console's input, followed by `bye`,
//                    which halts the machine.  The default input is stdin.
//   --evaluate TEXT  Use TEXT as the console's input, followed by `bye`.
//                    With --typed, TEXT is typed after the file.
//   --trace TEXT     The same as --evaluate, with the trace on while TEXT
//                    runs: TEXT is typed between the lines `trace-on` and
//                    `trace-off`, after the file and the --evaluate text.
//   --expect 'TEXT -> CELLS'
//                    The same as --trace, with the trace held back.  CELLS
//                    are what TEXT is to leave on the data stack, the top
//                    last.  If the stack at the end is another one, the
//                    program says so, prints the trace, and exits with a
//                    status other than 0.
//   DISK.img         The disk image, or several separated by commas, for
//                    disk 0, disk 1 and so on.
//   MEMORY.out       Write the machine's memory to this file when the
//                    machine stops.
//
// With --typed, --evaluate or --trace, the program prints the data stack
// and the reason the machine stopped, and for a machine that stopped
// without halting, the line it was running.  Its exit status is 0 only if
// the machine halted and every throw was caught.
//
// After `trace-on`, the program prints a line for each step that runs in a
// definition made since the image was loaded, with the data stack and
// what the definitions put on the return stack, until `trace-off`
// (trace_line, below; vm_stopped.h).  With text after a file, a line of
// the file that ran is left out of what is printed.
//

#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "vm.h"
#include "vm_stopped.h"
#include "vm_debug.h"
#include "util/image.h"
#include "util/words.h"

// Loads an image into the machine's memory.  If `verbose` is set, it also
// prints the image's path and sizes.
void load_hex(const char* filepath, const char* lstpath, context *ctx, bool verbose) {
    if (verbose) {
        printf("Loading %s\n", filepath);
        fflush(stdout);
    }
    FILE* hexfile = fopen(filepath, "r");
    FILE* lstfile = fopen(lstpath, "r");
    char *line = NULL;
    size_t len = 0;
    ssize_t read;

    if (hexfile == NULL) {
        perror(filepath);
        exit(EXIT_FAILURE);
    }
    ctx->HERE=0;

    int first_gap = -1;

    while ((read = getline(&line, &len, hexfile)) != -1) {
        *(uint32_t*)&(ctx->memory[ctx->HERE]) = (uint32_t)strtoul(line, NULL, 16);
        if (first_gap <= 0 && !*(uint64_t*)&(ctx->memory[ctx->HERE])) {
            first_gap = ctx->HERE;
        }
        ctx->HERE+=2;
    }

    // Find where the code ends, as an instruction address.  A line of the
    // image holds two instructions, and `first_gap` is the first line that
    // is zero.  The code ends there, or one instruction earlier if the
    // line before it has only its first instruction.
    int code_end = first_gap;
    if (code_end > 0 && !ctx->memory[code_end - 1]) code_end--;

    // Walk the image's dictionary, a chain after a chain (read_header,
    // vm_opcodes.c), and record each word's name at the address of its
    // code.
    const uint8_t *bytes = (const uint8_t *)ctx->memory;
    size_t image_len = (size_t)ctx->HERE * 2;
    uint32_t head = first_header(bytes, image_len);
    char word[256];
    dprintf("WORDS:\n");

    // DP0 and DP1 are where the headers start and end in memory, as
    // instruction addresses.  They are the lowest and the highest header
    // in memory, not the first and the last listed (read_header).
    uint32_t DP0 = code_end;
    uint32_t DP1 = DP0;
    uint16_t WORDCT=0;
    while (head) {
        uint64_t xt;
        uint32_t before = read_header(bytes, image_len, head, &xt, word);
        if (!word[0]) break;
        if (xt < 65536) asprintf(&ctx->meta[xt], "%s", word);
        uint32_t end = header_end(bytes, image_len, head) / 2;
        if (!WORDCT || head / 2 < DP0) DP0 = head / 2;
        if (!WORDCT || end > DP1) DP1 = end;
        WORDCT++;
        dprintf("  $%0.4X @ %s => $%0.4X\n", head, word, (unsigned)xt);
        head = before;
    }
    dprintf(" ... %d words scanned!\n", WORDCT);

#ifdef DEBUG
    for(int idx=0; idx < ctx->HERE; idx+=1) {
        char out[160];
        uint16_t cell = ctx->memory[idx];
        if (cell) {
            debug_address(out, ctx, idx);
            dprintf("IMG [$%0.4X]: %s\n", idx, out);
        }
    };
#endif
    /*
        } else {
            if (cell) {
                char* meta = ctx->meta[ctx->HERE];
                char* codeptr = ctx->meta[cell/2];
                printf("[0x%0.4x] %-19s 0x%04hx => %-10s =>\n",
                       (ctx->HERE),
                       meta ? meta : "",
                       cell,
                       codeptr ? codeptr : "");
            }
            if (next_cell) {
                char* meta = ctx->meta[ctx->HERE+1];
                char* codeptr = ctx->meta[next_cell/2];
                printf("[0x%0.4x] %-19s 0x%04hx => %-10s =>\n",
                       (ctx->HERE+1),
                       meta ? meta : "",
                       next_cell,
                       codeptr ? codeptr : "");
            }

        }

    } */

    fclose(hexfile);
    if (line)
        free(line);
    if (!verbose) return;
    printf("%s loaded: (CODE=%d bytes, CODE_FREE=%d bytes, DICT=%d bytes, WORDS=%d)\n",
           filepath,
           code_end * 2,
           (DP0 - code_end) * 2,
           (DP1 - DP0) * 2,
           WORDCT);
    fflush(stdout);
}

// If STOP_AFTER is set in the environment, a machine still running after
// that many seconds is stopped, and its memory is written to the file it
// would have been written to at a normal stop.  The memory can then be
// examined (disasm_hex --memory, memory-map).
static context* stopped;
static const char* stopped_to;
static void stop_it(int signal) {
    (void)signal;
    if (stopped_to) {
        FILE* memory = fopen(stopped_to, "wb");
        if (memory) {
            fwrite(stopped->memory, 1, MEM_BYTES, memory);
            fclose(memory);
        }
    }
    fprintf(stderr, "\nstopped after the %s seconds STOP_AFTER says\n", getenv("STOP_AFTER"));
    _exit(4);
}

static void usage(const char* self) {
    fprintf(stderr, "usage: %s [IMAGE.hex | --machine BITS] [--typed FILE.fs] [--evaluate TEXT] [--trace TEXT] [--expect 'TEXT -> CELLS'] [DISK.img [MEMORY.out]]\n", self);
    exit(EXIT_FAILURE);
}

static bool is_image(const char* name) {
    size_t len = strlen(name);
    return(len > 4 && !strcmp(name + len - 4, ".hex"));
}

// Returns the number of lines that end in the first `len` characters.
static long lines_in(const char* text, size_t len) {
    long lines = 0;
    for(size_t at = 0; at < len; at++) if (text[at] == '\n') lines++;
    return(lines);
}

// What is typed, and where each part of it ends, in lines of the input
// from 1: the file's lines, the text of --evaluate, then `trace-on`, the
// text of --trace or --expect and `trace-off`, and last the `bye` that this
// program types itself.
static struct {
    const char* text;   // everything that is typed
    size_t len;
    const char* path;   // the file, or NULL with none
    int depth;          // how deep the data stack is where the machine waits for a line's first key with nothing typed yet
    long file;          // the file's last line; 0 with no file
    long more;          // the last line of the text of --evaluate; the same as `file` with no such text
    long traced_from;   // the first line of the text of --trace or --expect; 0 with no such text
    long traced;        // its last line
} TYPED;

// Returns how many of the lines after line `after`, up to line `to`, have
// anything on them.
static long lines_with_text(long after, long to) {
    long line = 1, with = 0;
    bool any = false;
    for(size_t at = 0; at < TYPED.len && line <= to; at++) {
        const char c = TYPED.text[at];
        if (c == '\n') {
            if (any && line > after) with++;
            any = false;
            line++;
        } else if (c != ' ' && c != '\t' && c != '\r') {
            any = true;
        }
    }
    return(with);
}

// Counts the lines that were given and never typed, where the machine
// halted at line STOPS.line: those of the file, of the text of --evaluate,
// and of the text of --trace or --expect.  Returns how many there are in
// all.  The `bye` that this program types is none of them, so a run that
// halts at its own last line has none.
static long untyped(long left[3]) {
    const long at = STOPS.line;
    left[0] = at < TYPED.file ? lines_with_text(at, TYPED.file) : 0;
    left[1] = lines_with_text(at > TYPED.file ? at : TYPED.file, TYPED.more);
    left[2] = TYPED.traced_from ? lines_with_text(at >= TYPED.traced_from ? at : TYPED.traced_from - 1, TYPED.traced) : 0;
    return(left[0] + left[1] + left[2]);
}

// Returns a stream of the file's contents, then `more`, then `traced`
// between the lines `trace-on` and `trace-off`, then the line `bye`.  Any
// of `path`, `more` and `traced` may be NULL.
static FILE* typed_from(const char* path, const char* more, const char* traced) {
    static const char bye[] = "bye\n", on[] = "trace-on\n", off[] = "trace-off\n";
    size_t len = 0, extra = more ? strlen(more) : 0, last = traced ? strlen(traced) : 0;
    FILE* file = path ? fopen(path, "rb") : NULL;
    if (path && !file) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    if (file) {
        fseek(file, 0, SEEK_END);
        len = (size_t)ftell(file);
        rewind(file);
    }
    char* text = malloc(len + 1 + extra + 1 + sizeof(on) + last + 1 + sizeof(off) + sizeof(bye));
    if (!text || (file && fread(text, 1, len, file) != len)) {
        perror(path ? path : "the typed text");
        exit(EXIT_FAILURE);
    }
    if (file) fclose(file);
    if (len && text[len - 1] != '\n') text[len++] = '\n';      // end the file's last line, so that what follows starts a new one
    // With text after it, the file's lines are quiet: one that ran is left
    // out of what is printed, and so are the two lines that switch the
    // trace (STOPS.quiet_to, vm.c).
    if (file && (more || traced)) STOPS.quiet_to = lines_in(text, len);
    TYPED.file = lines_in(text, len);
    if (extra) memcpy(text + len, more, extra);
    len += extra;
    if (len && text[len - 1] != '\n') text[len++] = '\n';
    TYPED.more = lines_in(text, len);
    if (traced) {
        STOPS.quiet_also[0] = lines_in(text, len) + 1;
        memcpy(text + len, on, sizeof(on) - 1);
        len += sizeof(on) - 1;
        TYPED.traced_from = lines_in(text, len) + 1;
        memcpy(text + len, traced, last);
        len += last;
        if (text[len - 1] != '\n') text[len++] = '\n';
        TYPED.traced = lines_in(text, len);
        STOPS.quiet_also[1] = lines_in(text, len) + 1;
        memcpy(text + len, off, sizeof(off) - 1);
        len += sizeof(off) - 1;
    }
    memcpy(text + len, bye, sizeof(bye));
    TYPED.text = text;
    TYPED.len = len;
    TYPED.path = path;
    return(fmemopen(text, len + sizeof(bye) - 1, "r"));
}

// Prints the cells of a stack in hex, the top last.  A hex number is
// printed the way the machine prints one with `.x`: after the `$` that the
// nucleus reads a hex number by, and in upper case, so a cell can be typed
// back as it is printed.  The stack is `depth` cells: the cells in `cells`
// and, above them, `top`.  At most `most` are printed, the ones nearest
// the top.
static void say_stack(FILE* to, const int64_t* cells, int depth, int64_t top, int most) {
    const uint64_t mask = CELL_BITS == 64 ? ~0ull : (1ull << CELL_BITS) - 1;
    if (depth > STACK_CELLS) depth = STACK_CELLS;
    if (depth > most) fprintf(to, " ...");
    for(int at = depth > most ? depth - most : 0; at < depth - 1; at++) {
        fprintf(to, " $%llX", (unsigned long long)((uint64_t)cells[at] & mask));
    }
    if (depth > 0) fprintf(to, " $%llX", (unsigned long long)((uint64_t)top & mask));
}

// ---- the trace (vm_stopped.h): one line for each instruction reported

static const char* TABLES;      // the names file beside the image, which has the labels of its headerless words

// Returns the machine's words, in the order of their places, and how many
// there are.  They are the image's labels and every header now in the
// machine's memory (util/words.h), and are listed again when a chain of
// the dictionary has a new first header, which one has after each
// definition.
static const word* words_now(context *ctx, int* count) {
    static word* words;
    static int n;
    static uint32_t first[DICT_CHAINS];
    const uint8_t *bytes = (const uint8_t *)ctx->memory;
    int changed = !words;
    for(int chain=0; chain < DICT_CHAINS; chain++) {
        uint32_t head = chain_header(bytes, MEM_BYTES, chain);
        if (head != first[chain]) changed = 1;
        first[chain] = head;
    }
    if (changed) {
        free(words);
        n = words_of(bytes, MEM_BYTES, TABLES, &words);
    }
    *count = n;
    return(words);
}

// Returns the word an instruction is in, or NULL if it is in none.
static const word* word_around(context *ctx, int64_t at) {
    int n;
    const word* words = words_now(ctx, &n);
    const word* in = NULL;
    for(int idx=0; idx < n && words[idx].at <= at; idx++) if (words[idx].size) in = &words[idx];
    return(in && at < in->at + in->size ? in : NULL);
}

// Returns the name of the variable whose cell is at `address`, or NULL if
// no word is that variable.  A variable is a word that pushes the address
// of its cell and returns (`variable`, nuc.fs), and the compiler makes a
// fetch or a store through one a single instruction that has the address
// and not the name.  The newest such word is the one the source means.
static const char* variable_at(context *ctx, uint64_t address) {
    int n;
    const word* words = words_now(ctx, &n);
    const char* name = NULL;
    int64_t newest = -1;
    for(int idx=0; idx < n; idx++) {
        const word* w = &words[idx];
        if (w->size < 2 || w->at <= newest) continue;
        uint64_t pushed = 0;
        int64_t at = w->at;
        for(; at < w->at + w->size - 1; at++) {
            instruction ins = *(const instruction*)&ctx->memory[at];
            if (!ins.lit.lit_f || ins.lit.lit_shifts == 3 || (at == w->at) == (bool)ins.lit.lit_add) break;
            pushed += (uint64_t)ins.lit.lit_v << (ins.lit.lit_shifts * LIT_BITS);
        }
        instruction last = *(const instruction*)&ctx->memory[w->at + w->size - 1];
        if (at != w->at + w->size - 1 || last.lit.lit_f || last.alu.op_type != OP_TYPE_ALU || !last.alu.r_eip) continue;
        if (pushed == address) {
            name = w->name;
            newest = w->at;
        }
    }
    return(name);
}

// Writes a place in the code as the word it is in and the distance into
// it: `name`, `name+3`, or the address if it is in no word.
static void say_place(char* text, size_t room, context *ctx, int64_t at) {
    const word* in = word_around(ctx, at);
    if (!in) snprintf(text, room, "$%llX", (unsigned long long)at);
    else if (at > in->at) snprintf(text, room, "%s+%ld", in->name, (long)(at - in->at));
    else snprintf(text, room, "%s", in->name);
}

// Returns true if the instruction at `at` is one of the three that
// `trace-on` or `trace-off` is where it is compiled inline: a flag pushed,
// the trace's port pushed, and `io!`.  The trace leaves them out.  The
// flag may be any one instruction, because the nucleus compiles a 0 as
// `false`.
static bool switches_trace(context *ctx, int64_t at) {
    instruction writes[8], port = { 0 };
    port.lit.lit_f = true;
    port.lit.lit_v = IO_TRACE;
    if (lookup_word(ctx->words, "io!", writes) != 1) return(false);
    for(int64_t io = at; io <= at + 2; io++) {          // the `io!` is this instruction or one of the next two
        if (io < 2 || !ins_eq(*(const instruction*)&ctx->memory[io], writes[0])) continue;
        if (ins_eq(*(const instruction*)&ctx->memory[io - 1], port)) return(true);
    }
    return(false);
}

// A line of the trace is for one instruction that has just run, except
// where several instructions are one step of the source.  Those are one
// line, made when the last of them has run:
//
//   - a number, which is one literal instruction or several;
//   - a number and the instruction that takes it, as in `$20 rshift`;
//   - a call of a word on another page, which is the word's address pushed
//     and a call of `execute` (cross.fs, call,).
//
// A line has where the step is, what it is called, the data stack, and what
// the traced code has itself put on the return stack.  The return
// addresses of its calls are left out, and so is whatever was on the
// return stack when the trace was switched on (STOPS.trace_base).  A
// session reads a trace for the stack, and cut a trace of 76 lines of 150
// characters with grep, head and sed (doc/local-llm-models.md).

// A number that was pushed, whose line is held for the instruction after it.
static struct {
    bool held;
    int64_t at, last;           // where its first instruction is, and its last
    uint64_t number;
    char stacks[1024];          // the stacks as its last instruction left them, as a line has them
} PUSHED;

static bool RETURNS_TO[STACK_CELLS + 1];    // the cells of the return stack that are return addresses of traced calls
static int WAS_DEEP;                        // how deep the return stack was at the instruction reported last

// Writes the stacks as a line has them: the data stack, and the cells the
// traced code put on the return stack, if it put any.
static void stacks_said(char* text, size_t room, context *ctx, int sp, int64_t t, int rsp, int64_t r) {
    const uint64_t mask = CELL_BITS == 64 ? ~0ull : (1ull << CELL_BITS) - 1;
    FILE* to = fmemopen(text, room, "w");
    if (!to) exit(EXIT_FAILURE);
    bool any = false;
    fprintf(to, "data:");
    say_stack(to, ctx->DSTACK, sp, t, 8);
    for(int cell = STOPS.trace_base < 0 ? 0 : STOPS.trace_base; cell < rsp && cell < STACK_CELLS; cell++) {
        if (RETURNS_TO[cell]) continue;
        fprintf(to, "%s $%llX", any ? "" : "  return:", (unsigned long long)((uint64_t)(cell == rsp - 1 ? r : ctx->RSTACK[cell]) & mask));
        any = true;
    }
    fclose(to);
}

// What --expect was given: the text to type, and the cells the text is to
// leave on the data stack.  The text is typed with the trace on, and the
// trace is held: it is printed only if the stack at the end is another
// one, or the machine stopped.  A session that meets a wrong answer works
// the stack out by hand before it runs anything (doc/local-llm-models.md),
// so the wrong answer is to come with its trace, in the one run.
static struct {
    bool given;
    const char* text;               // the text, as it was given
    int count;                      // how many cells are expected
    uint64_t cells[STACK_CELLS];    // those cells, the top last
    FILE* to;                       // where the trace is held, or NULL once it is printed
    char* trace;                    // what is held
    size_t trace_len;
} EXPECT;

// Prints the trace that is held, and holds no more of it.
static void trace_released(FILE* to) {
    if (!EXPECT.to) return;
    fclose(EXPECT.to);
    EXPECT.to = NULL;
    if (STOPS.mid_line) fputc('\n', to);
    STOPS.mid_line = 0;
    fwrite(EXPECT.trace, 1, EXPECT.trace_len, to);
    free(EXPECT.trace);
    EXPECT.trace = NULL;
}

// Reads what --expect was given, `TEXT -> CELLS`, and returns the text.
// A cell is a number as it is typed or as a report prints it: decimal,
// with a `-` for a negative one, or hex after a `$`.
static const char* expect_from(char* given) {
    char* arrow = NULL;
    for(char* at = given; (at = strstr(at, "->")) != NULL; at += 2) arrow = at;
    if (!arrow) {
        fprintf(stderr, "--expect takes 'TEXT -> CELLS': the text to type, and after the -> the cells it is to leave on the data stack, the top last\n");
        exit(EXIT_FAILURE);
    }
    *arrow = 0;
    for(char* end = arrow; end > given && (end[-1] == ' ' || end[-1] == '\t'); end--) end[-1] = 0;
    for(char* word = strtok(arrow + 2, " \t\n"); word; word = strtok(NULL, " \t\n")) {
        const bool negative = word[0] == '-';
        const char* digits = word + negative;
        const bool hex = digits[0] == '$';
        char* end = NULL;
        uint64_t value = strtoull(digits + hex, &end, hex ? 16 : 10);
        if (!digits[hex] || *end || EXPECT.count == STACK_CELLS) {
            fprintf(stderr, "--expect: %s is not a cell: write a number in decimal, or in hex after a $\n", word);
            exit(EXIT_FAILURE);
        }
        EXPECT.cells[EXPECT.count++] = negative ? (uint64_t)0 - value : value;
    }
    EXPECT.given = true;
    EXPECT.text = given;
    EXPECT.to = open_memstream(&EXPECT.trace, &EXPECT.trace_len);
    if (!EXPECT.to) exit(EXIT_FAILURE);
    return(given);
}

// Prints a line: the place of the step, what it is called, and the stacks.
static void line_said(context *ctx, int64_t at, const char* called, const char* stacks) {
    char where[NAME_ROOM + 24];
    say_place(where, sizeof(where), ctx, at);
    if (EXPECT.to) {                // held, for the end of the run
        fprintf(EXPECT.to, "%-16s %-16s %s\n", where, called, stacks);
        return;
    }
    if (STOPS.mid_line) fputc('\n', ctx->OUT);
    STOPS.mid_line = 0;
    fprintf(ctx->OUT, "%-16s %-16s %s\n", where, called, stacks);
}

// Prints the line of a number that is held, if one is.
static void pushed_said(context *ctx) {
    char called[32];
    if (!PUSHED.held) return;
    PUSHED.held = false;
    snprintf(called, sizeof(called), "$%llX", (unsigned long long)PUSHED.number);
    line_said(ctx, PUSHED.at, called, PUSHED.stacks);
}

// Reports an instruction that has just run (STOPS.trace_say).  A number is
// called by its value in hex, a fetch or a store through a variable by the
// variable's name, a call by the word it calls, and a jump or a branch by
// where it goes.  An
// instruction with a return folded into it is called by its name and `;`.
// With `at` below zero, the number that is held is reported.
static void trace_line(context *ctx, int64_t at, int sp, int64_t t, int rsp, int64_t r) {
    if (at < 0) {
        pushed_said(ctx);
        if (at == -2) trace_released(ctx->OUT);     // the machine is stopping: what --expect held is said
        return;
    }
    if (STOPS.trace_fresh) {            // the trace was just switched on
        STOPS.trace_fresh = 0;
        PUSHED.held = false;
        memset(RETURNS_TO, 0, sizeof(RETURNS_TO));
        WAS_DEEP = STOPS.trace_base;
    }
    const uint16_t code = ctx->memory[at];
    instruction ins = *(const instruction*)&code;
    char called[NAME_ROOM + 64], stacks[1024];
    if (switches_trace(ctx, at)) return;
    const bool next = PUSHED.held && at == PUSHED.last + 1;     // the instruction after the number that is held
    const bool goes = !ins.lit.lit_f && ins.alu.op_type != OP_TYPE_ALU;
    int64_t to = goes ? branch(at + 1, ins.jmp.target) : -1;
    if (goes) {
        // A call of `execute` just after an address was pushed is the call
        // of the word at that address.
        const word* runs = word_around(ctx, to);
        if (next && runs && runs->at == to && !strcmp(runs->name, "execute")) {
            to = (int64_t)PUSHED.number;
            PUSHED.held = false;
        }
    }
    // What this instruction put on the return stack is the traced code's
    // own, unless it is the return address of a call into traced code.
    for(int cell = WAS_DEEP < 0 ? 0 : WAS_DEEP; cell < rsp && cell <= STACK_CELLS; cell++) RETURNS_TO[cell] = false;
    if (goes && ins.alu.op_type == OP_TYPE_CALL && rsp == WAS_DEEP + 1 && rsp >= 1 && rsp <= STACK_CELLS
        && to >= 0 && !(STOPS.image[to >> 3] & (1 << (to & 7)))) {
        RETURNS_TO[rsp - 1] = true;
    }
    WAS_DEEP = rsp;
    stacks_said(stacks, sizeof(stacks), ctx, sp, t, rsp, r);

    if (ins.lit.lit_f && ins.lit.lit_shifts != 3) {
        const uint64_t value = (uint64_t)ins.lit.lit_v << (ins.lit.lit_shifts * LIT_BITS);
        if (ins.lit.lit_add && next) {          // more of the number that is held
            PUSHED.number += value;
            PUSHED.last = at;
            strcpy(PUSHED.stacks, stacks);
            return;
        }
        pushed_said(ctx);
        if (!ins.lit.lit_add) {                 // a number pushed: its line is held
            PUSHED.held = true;
            PUSHED.at = PUSHED.last = at;
            PUSHED.number = value;
            strcpy(PUSHED.stacks, stacks);
            return;
        }
        snprintf(called, sizeof(called), "$%llX +", (unsigned long long)value);     // a number added to the top
        line_said(ctx, at, called, stacks);
        return;
    }
    if (ins.lit.lit_f) {
        // A variable fetched or stored, called as the source has it:
        // `total @`.  A number stored at once is one step with the store.
        const uint64_t cell = VAR_BASE + ins.lit.lit_v;
        const char* variable = variable_at(ctx, cell);
        char does[NAME_ROOM + 32];
        if (variable) snprintf(does, sizeof(does), "%s %s", variable, ins.lit.lit_add ? "!" : "@");
        else snprintf(does, sizeof(does), "var%s $%llX", ins.lit.lit_add ? "!" : "@", (unsigned long long)cell);
        if (next && ins.lit.lit_add) {
            PUSHED.held = false;
            snprintf(called, sizeof(called), "$%llX %s", (unsigned long long)PUSHED.number, does);
            line_said(ctx, PUSHED.at, called, stacks);
            return;
        }
        pushed_said(ctx);
        line_said(ctx, at, does, stacks);
        return;
    }
    if (goes) {
        pushed_said(ctx);
        say_place(called, sizeof(called), ctx, to);
        line_said(ctx, at, called, stacks);
        return;
    }
    const char* name = lookup_opcode(ctx->words, ins);
    instruction plain = ins;
    plain.alu.r_eip = 0;
    plain.alu.rstack = 0;
    const char* returning = !name && ins.alu.r_eip && ins.alu.rstack == -1 ? lookup_opcode(ctx->words, plain) : NULL;
    char does[NAME_ROOM + 24];
    if (name || returning) {
        snprintf(does, sizeof(does), "%s%s", name ? name : returning, returning ? " ;" : "");
    } else {
        // An instruction with no name is called by its fields, as
        // vm_opcodes.h writes them, with one space between them.
        char* fields = instruction_to_str(ins);
        size_t len = 0;
        does[len++] = '[';
        for(const char* from = fields; *from && len < sizeof(does) - 2; from++) {
            if (*from == ' ' && (len == 1 || does[len - 1] == ' ')) continue;
            does[len++] = *from;
        }
        while (len > 1 && does[len - 1] == ' ') len--;
        does[len++] = ']';
        does[len] = 0;
        free(fields);
    }
    if (next) {                                 // the number that is held, and the instruction that takes it
        PUSHED.held = false;
        snprintf(called, sizeof(called), "$%llX %s", (unsigned long long)PUSHED.number, does);
        line_said(ctx, PUSHED.at, called, stacks);
        return;
    }
    pushed_said(ctx);
    line_said(ctx, at, does, stacks);
}

// Returns the line that says how to trace, which is the last line of a
// typed run of a file that ran without the trace (STOPS.line_after).  The
// end of a run's output is where a wrong answer is read, and a session
// that meets one there has been seen to work the stack out by hand instead
// (doc/local-llm-models.md).  With text from --evaluate that fits on a
// command line as it is, the line is the same run with the trace on.
// `self` is the name this program was run by.
static const char* how_to_trace(const char* self, const char* file, const char* text) {
    static char line[2048];
    if (text && !strchr(text, '\n') && !strchr(text, '\'')) {
        snprintf(line, sizeof(line), "to see both stacks after each instruction of this: %s --typed %s --trace '%s'\n", self, file, text);
    } else {
        snprintf(line, sizeof(line), "to see both stacks after each instruction of a definition: %s --typed %s --trace 'A LINE THAT RUNS IT'\n", self, file);
    }
    return(line);
}

// A definition that is open: a line began it, and no `;` has ended it.  A
// line typed after it is compiled into it, and the prompt answers that
// line with ` ok` all the same.  A line that was meant to run the new word
// then ends in `error: -13` with the word's own name, because the word is
// in the dictionary only once its `;` is reached.  A session read that as
// its word's name being refused, and took nine minutes and four more files
// to find the `;` it had left out (doc/local-llm-models.md).  So a line
// that ends in an error while a definition is open is followed by a line
// that says so (line_begun).
static struct {
    int64_t state_at;       // the cell of the nucleus's `state`; 0 before it is looked for, -1 if the image has none
    bool open;              // set if the machine was compiling when the line it is on began
    long from;              // the line that began that definition
    char name[NAME_ROOM];   // its name, or "" where that line gives none
    uint64_t thrown;        // the number of uncaught throws when the line it is on began (STOPS.counted)
} OPEN;

// Returns what the nucleus's `state` holds: 0 while it interprets.  The
// word `state` pushes the address of that cell (nuc.fs).
static uint64_t state_now(context *ctx) {
    const uint8_t *bytes = (const uint8_t *)ctx->memory;
    if (!OPEN.state_at) {
        int n;
        const word* words = words_now(ctx, &n);
        OPEN.state_at = -1;
        for(int idx=0; idx < n; idx++) {
            if (!strcmp(words[idx].name, "state")) OPEN.state_at = (int64_t)pushed_at(bytes, words[idx].at);
        }
    }
    if (OPEN.state_at <= 0 || ((uint64_t)OPEN.state_at + 1) * CELL_BYTES > MEM_BYTES) return(0);
    return(cell_of(bytes, (size_t)OPEN.state_at));
}

// Writes the name of the definition that a line leaves open: the word
// after the line's last `:` that no `;` follows.  Comments are passed
// over.  The name is "" if the line has no such `:`.
static void opened_by(char* name, size_t room, const char* line, int len) {
    char words[STOP_LINE + 1];
    bool named = false;     // the next word is the name
    name[0] = 0;
    memcpy(words, line, (size_t)len);
    words[len] = 0;
    for(char* word = strtok(words, " \t"); word; word = strtok(NULL, " \t")) {
        if (named) {
            snprintf(name, room, "%s", word);
            named = false;
        } else if (!strcmp(word, "\\")) {
            break;
        } else if (!strcmp(word, "(")) {
            while (word && !strchr(word, ')')) word = strtok(NULL, " \t");
            if (!word) break;
        } else if (!strcmp(word, ":")) {
            named = true;
        } else if (!strcmp(word, ";")) {
            name[0] = 0;
        }
    }
}

// Called at the first key of each line of input, when the line before it
// is done (STOPS.line_begins).  If that line ended in an error and a
// definition was open when it began, this says so.  Then it notes whether
// a definition is open now, and which line began it.
static void line_begun(context *ctx) {
    const bool compiling = state_now(ctx) != 0;
    if (STOPS.line && OPEN.open && STOPS.counted > OPEN.thrown) {
        if (STOPS.mid_line) fputc('\n', ctx->OUT);
        STOPS.mid_line = 0;
        if (OPEN.name[0]) fprintf(ctx->OUT, "The definition of %s began on line %ld and no ; has ended it", OPEN.name, OPEN.from);
        else fprintf(ctx->OUT, "A definition began on line %ld and no ; has ended it", OPEN.from);
        fprintf(ctx->OUT, ", so line %ld was compiled into it. End a definition with ;\n", STOPS.line);
    }
    // The depth of the data stack at the first line's first key is the
    // interpreter's own, with nothing of the user's on it.  What is deeper
    // than that when the file's last line is done is what the file left,
    // and text typed after the file starts with it there.  A session's
    // file left four cells, and it took them for the stack of a machine
    // that had not started afresh (doc/local-llm-models.md).
    if (!STOPS.line) TYPED.depth = ctx->SP;
    if (STOPS.line && STOPS.line == TYPED.file && (TYPED.more > TYPED.file || TYPED.traced_from)) {
        const int left = ctx->SP - TYPED.depth;
        if (left > 0 && left <= STACK_CELLS) {
            if (STOPS.mid_line) fputc('\n', ctx->OUT);
            STOPS.mid_line = 0;
            fprintf(ctx->OUT, "%s left %d cell%s on the data stack before the text was typed (top last):",
                    TYPED.path, left, left == 1 ? "" : "s");
            say_stack(ctx->OUT, ctx->DSTACK, left, ctx->DSTACK[left - 1], 16);
            fputc('\n', ctx->OUT);
        }
    }
    if (compiling && !OPEN.open) {
        OPEN.from = STOPS.line;
        opened_by(OPEN.name, sizeof(OPEN.name), STOPS.line_text, STOPS.line_len);
    }
    OPEN.open = compiling;
    OPEN.thrown = STOPS.counted;
}

// Says that the machine halted at a line before the last one it was given,
// and what was never typed because of it: `left` is the count of such
// lines in each part (untyped).  A file that ends with `bye` does this to
// the text of --evaluate, --trace or --expect, which is typed after the
// file.  A session's file ended so, and its one traced run printed no
// trace and no reason (doc/local-llm-models.md).
static void halted_early(const char* file, const long left[3]) {
    const long at = STOPS.line;
    const int in = at <= TYPED.file ? 0 : at <= TYPED.more ? 1 : 2;     // the part that line is in
    const char* option = EXPECT.given ? "--expect" : "--trace";
    const char* parts[3];
    char lines[48], last[32];
    int count = 0;
    if (in == 0) printf("halted at line %ld of %s: ", at, file);
    else if (in == 1) printf("halted at line %ld of the text of --evaluate: ", at - TYPED.file);
    else printf("halted at line %ld of the text of %s: ", at - TYPED.traced_from + 1, option);
    printf("%.*s\n", STOPS.line_len, STOPS.line_text);
    if (left[in] == 1) snprintf(lines, sizeof(lines), "the line after it");
    else snprintf(lines, sizeof(lines), "the %ld lines after it", left[in]);
    snprintf(last, sizeof(last), "the text of %s", option);
    if (left[in]) parts[count++] = lines;
    if (in < 1 && left[1]) parts[count++] = "the text of --evaluate";
    if (in < 2 && left[2]) parts[count++] = last;
    printf("That line halted the machine before hexaforth typed %s", parts[0]);
    for(int part = 1; part < count; part++) printf("%s %s", part == count - 1 ? " and" : ",", parts[part]);
    printf(". Leave bye out: hexaforth types it itself after the last line it is given.\n");
}

// Prints the result of a typed run: the data stack and "halted" if the
// machine halted, and otherwise the reason it stopped.  The stack is
// printed only after a halt, because at any other stop it also holds the
// interpreter's working values.  `ended` names the option whose text is
// the end of the input, --trace or --evaluate, and is NULL if the input
// ends with the --typed file, `file`.  The last line says how to trace,
// if the run has such a line (how_to_trace).  Returns true if the machine
// halted and every throw was caught.
static bool typed_report(context *ctx, const char* file, const char* ended, const char* image, const char* memory_to) {
    int cells = ctx->SP < 0 ? 0 : ctx->SP > STACK_CELLS ? STACK_CELLS : ctx->SP;
    long left[3];               // the lines that were given and never typed (untyped)
    bool early = false;         // set if the machine halted before the last line that was given
    stops_said(ctx);            // what was held back is said first
    STOPS.mid_line = 0;         // the line the machine was on is ended below
    printf("\n");
    switch (STOPS.reason) {
        case STOP_HALT:
            early = STOPS.line && untyped(left);
            if (early) trace_released(stdout);      // what --expect held of a text that was cut short
            if (cells) {
                printf("data stack (%d cell%s, top last):", ctx->SP, ctx->SP == 1 ? "" : "s");
                say_stack(stdout, ctx->DSTACK, cells, ctx->DSTACK[cells - 1], 16);      // at most 16 cells, the ones nearest the top
                printf("\n");
            } else {
                printf("data stack: empty\n");
            }
            // After a halt before the last line that was given, the run
            // says what was never typed.  The text of --expect is among
            // that, or was cut short, so there is no stack to set beside
            // the one expected.
            if (early) {
                halted_early(file, left);
                return(false);
            }
            // With --expect, the stack is set beside the one expected.  A
            // line that ended in an error emptied the stack, so after one
            // the two are left as they are and the trace is printed.
            bool expected = true;
            if (EXPECT.given && !STOPS.counted) {
                const uint64_t mask = CELL_BITS == 64 ? ~0ull : (1ull << CELL_BITS) - 1;
                expected = ctx->SP == EXPECT.count;
                for(int at = 0; expected && at < EXPECT.count; at++) {
                    if (((uint64_t)ctx->DSTACK[at] & mask) != (EXPECT.cells[at] & mask)) expected = false;
                }
                if (expected) {
                    printf("as expected\n");
                } else if (!EXPECT.count) {
                    printf("expected: empty\n");
                } else {
                    printf("expected (%d cell%s, top last):", EXPECT.count, EXPECT.count == 1 ? "" : "s");
                    for(int at = 0; at < EXPECT.count; at++) printf(" $%llX", (unsigned long long)(EXPECT.cells[at] & mask));
                    printf("\n");
                }
            }
            // STOPS.counted is the number of uncaught throws (main, below).
            if (!STOPS.counted) {
                printf("halted\n");
            } else {
                printf("halted after %llu uncaught error%s\n",
                       (unsigned long long)STOPS.counted, STOPS.counted == 1 ? "" : "s");
            }
            if (EXPECT.given && (STOPS.counted || !expected)) {
                const char* why = STOPS.counted ? "A line ended in an error." : "The stack is not the one expected.";
                fflush(EXPECT.to);              // so that the length of what is held is known
                if (EXPECT.trace_len) {
                    printf("%s Every step of the text, with the stack after it:\n", why);
                    trace_released(stdout);
                } else if (file) {
                    printf("%s The text ran no definition of %s, so it has no steps to print.\n", why, file);
                } else {
                    printf("%s No file was given with --typed, so the text ran no definition and has no steps to print.\n", why);
                }
            }
            if (STOPS.line_after) fputs(STOPS.line_after, stdout);
            return(!STOPS.counted && expected);
        case STOP_END_OF_INPUT:
            if (ended) printf("%s: end of the text inside an unfinished definition or [if]\n", ended);
            else printf("%s: end of file inside an unfinished definition or [if]\n", file);
            return(false);
        default:
            trace_released(stdout);     // the machine was stopped: what --expect held is said
            fflush(stdout);
            post_mortem(stderr, ctx, image, memory_to);
            stops_say_line(stderr);
            return(false);
    }
}

int main(int argc, char *argv[]) {
    const char *image = NULL, *file = NULL, *text = NULL, *traced = NULL, *bits = NULL, *disks = NULL, *memory_to = NULL;
    for(int idx=1; idx < argc; idx++) {
        const char* arg = argv[idx];
        if (!strcmp(arg, "--typed") && idx + 1 < argc) file = argv[++idx];
        else if (!strcmp(arg, "--evaluate") && idx + 1 < argc) text = argv[++idx];
        else if (!strcmp(arg, "--trace") && idx + 1 < argc) traced = argv[++idx];
        else if (!strcmp(arg, "--expect") && idx + 1 < argc) traced = expect_from(argv[++idx]);
        else if (!strcmp(arg, "--machine") && idx + 1 < argc) bits = argv[++idx];
        else if (arg[0] == '-') usage(argv[0]);
        else if (!image && !disks && is_image(arg)) image = arg;
        else if (!disks) disks = arg;
        else if (!memory_to) memory_to = arg;
        else usage(argv[0]);
    }
    if (image && bits) {
        fprintf(stderr, "give an image or --machine, one of the two: %s is already the image of one machine\n", image);
        exit(EXIT_FAILURE);
    }
    if (!image) image = built_nucleus(bits);
    bool typed = file || text || traced;        // the console's input is a file, text or both, in place of stdin

    context *ctx = calloc(sizeof(context), 1);
    if (getenv("STOP_AFTER")) {
        stopped = ctx;
        stopped_to = memory_to;
        signal(SIGALRM, stop_it);
        alarm((unsigned)atoi(getenv("STOP_AFTER")));
    }
    ctx->words = FORTH_WORDS;
    init_opcodes(ctx->words);           // the names of the instructions, for the trace
    STOPS.trace_say = trace_line;
    // The names file is beside the image, with the same name (cross.fs).
    size_t named = strlen(image);
    char* tables = malloc(named + sizeof(".tables"));
    if (!tables) exit(EXIT_FAILURE);
    strcpy(tables, image);
    strcpy(tables + (is_image(image) ? named - 4 : named), ".tables");
    TABLES = tables;
    machine_from(image);                // use the machine the image was built for (util/image.h)
    load_hex(image, NULL, ctx, !typed);
    stops_mark_image(ctx);              // the trace reports the code that is defined from here on
    // Line-buffer the machine's output, so that everything it printed is
    // already written if it is stopped from outside.
    setvbuf(stdout, NULL, _IOLBF, 0);
    ctx->OUT=stdout;
    ctx->IN = typed ? typed_from(file, text, traced) : stdin;
    // DISK.img is one file, or several separated by commas, for disk 0,
    // disk 1 and so on (vm.c).  Each is opened read-write if possible, and
    // read-only otherwise.
    if (disks) {
        char* files = strdup(disks);
        int drive = 0;
        for(char* file = strtok(files, ","); file; file = strtok(NULL, ","), drive++) {
            if (drive == DISK_DRIVES) {
                fprintf(stderr, "%s: more disks than the %d a machine has\n", disks, DISK_DRIVES);
                exit(EXIT_FAILURE);
            }
            FILE* disk = fopen(file, "r+b");
            if (!disk) disk = fopen(file, "rb");
            if (!disk) {
                perror(file);
                exit(EXIT_FAILURE);
            }
            fseek(disk, 0, SEEK_END);
            ctx->DISKS[drive] = disk;
            ctx->DISKBLOCKS[drive] = ftell(disk) / DISK_BLOCK;
        }
        free(files);
    }
    // Take the stop conditions from the environment (vm_stopped.h).  If
    // the machine stops for one of them, print the report of where it was.
    stops_from_env();
    if (typed) {
        // A typed run stops on a halt, and also when the machine:
        //
        //   - reads a key at the end of its input.  The input ends with
        //     `bye`, so this happens only when `bye` was compiled or
        //     skipped: the input ended inside a definition or an [if].
        //   - runs more instructions than its budget without reading a
        //     key, which is an infinite loop.
        //   - runs an address that was never written.
        //
        // Uncaught throws are counted at instruction 1.  `throw` restarts
        // the prompt with `1 execute` (nuc.fs), and that is the only way
        // instruction 1 runs: when the machine starts, `main` falls
        // through into `quit`.
        STOPS.on = 1;
        STOPS.at_end = 1;
        STOPS.counted_at = 1;
        STOPS.line_begins = line_begun;     // a line that ends in an error inside an open definition is told so
        if (!STOPS.budget) STOPS.budget = STOP_BUDGET_DEFAULT;
        stops_watch_code(ctx);
        // A file run without the trace ends with how to trace, wherever
        // the run ends: at a halt, or where the machine was stopped.
        if (file && !traced) STOPS.line_after = how_to_trace(argv[0], file, text);
    }
    vm(ctx);
    bool ok = true;
    if (typed) {
        ok = typed_report(ctx, file, EXPECT.given ? "--expect" : traced ? "--trace" : text ? "--evaluate" : NULL, image, memory_to);
    } else {
        printf("\n[%lld instructions executed]\n", ctx->CYCLES);
        if (STOPS.on && STOPS.reason != STOP_HALT) {
            post_mortem(stderr, ctx, image, memory_to);
        }
    }
    // Write the machine's memory to MEMORY.out.  rtl/tb.cpp writes the same
    // file, and the benchmarks compare the two (bench/).
    if (memory_to) {
        FILE* memory = fopen(memory_to, "wb");
        if (!memory) {
            perror(memory_to);
            exit(EXIT_FAILURE);
        }
        fwrite(ctx->memory, 1, MEM_BYTES, memory);
        fclose(memory);
    }
    return(ok ? EXIT_SUCCESS : EXIT_FAILURE);
}
