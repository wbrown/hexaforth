//
// run68k PROGRAM.bin AT PICTURE.tiff gray|colour own|half
// run68k IMAGE.hex draw PROGRAM.bin AT MONO.fs TEXT_VM FILLS_VM SCROLLS_VM [copy|or]
//
// Runs 68000 comparison benchmarks on Musashi and reports the clock counts
// after checking every pixel of the output bitmap.
//
// The first form runs the Mandrill dither (glue.s, atk.s and gray.s) with
// the picture already in the 68000's memory, and compares every pixel with
// the reference pixel-at-a-time dither (test/dither.c).
//
// The second form runs the three loops of bench/draw.fs (text, fills and
// scrolls) through Bill Atkinson's Macintosh QuickDraw (qdglue.s and
// quickdraw.s, translated by lisa.c).  run68k builds a Macintosh FontRec
// and Fixed width table in memory from MONO.fs (forth/mono.fs).  run68k
// records the clocks between each mark and compares every pixel of the 512
// by 342 bitmap after each loop against TEXT_VM, FILLS_VM and SCROLLS_VM
// from the 16-bit reference VM.
//

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "m68k.h"
#undef TRUE
#undef FALSE
#include "../../vm_constants.h"
#include "../../util/image.h"
#include "../../test/dither.h"
#include "../figure.h"
#include "../tiff.h"

// The size of the 68000's memory, and the addresses things are put at.
// The program is below the bitmap, and its stack grows down from STACK.
#define MEMORY      (1 << 20)
#define BITMAP      0x10000
#define TABLES      0x1f000
#define PICTURE     0x20000
#define FONT_WIDTHS 0x27000
#define FONT_DATA   0x28000
#define HEAP_START  0x30000
#define STACK       0xf0000
#define TRAP_FAIL   0xffffa     // qdglue.s stores an unhandled Line-A trap word here
#define MARK        0xffffc     // qdglue.s writes a byte here at each timing mark
#define DONE        0xffffe     // the program writes to this address when it is done
#define MAX_MARKS   16

static uint8_t memory[MEMORY];
static bool done;
static bool marked;
static uint16_t unhandled_trap;

// Musashi calls the functions below to read and write the 68000's memory.
// A write to MARK ends the current timeslice so the main loop records the
// exact clock count; a write to DONE ends the run.
unsigned int m68k_read_memory_8(unsigned int a) {
    return(memory[a & (MEMORY - 1)]);
}

unsigned int m68k_read_memory_16(unsigned int a) {
    return(m68k_read_memory_8(a) << 8 | m68k_read_memory_8(a + 1));
}

unsigned int m68k_read_memory_32(unsigned int a) {
    return(m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2));
}

void m68k_write_memory_8(unsigned int a, unsigned int v) {
    a &= MEMORY - 1;
    memory[a] = v;
    if (a == MARK) {
        marked = true;
        m68k_end_timeslice();
    } else if (a == DONE) {
        done = true;
        m68k_end_timeslice();
    }
}

void m68k_write_memory_16(unsigned int a, unsigned int v) {
    if ((a & (MEMORY - 1)) == TRAP_FAIL) unhandled_trap = (uint16_t)v;
    m68k_write_memory_8(a, v >> 8);
    m68k_write_memory_8(a + 1, v);
}

void m68k_write_memory_32(unsigned int a, unsigned int v) {
    m68k_write_memory_16(a, v >> 16);
    m68k_write_memory_16(a + 2, v);
}

// Stores 16-bit and 32-bit values in the 68000's memory, high byte first.
static void put_word(unsigned at, unsigned v) {
    memory[at] = (uint8_t)(v >> 8);
    memory[at + 1] = (uint8_t)v;
}

static void put_long(unsigned at, unsigned v) {
    for(int idx=0; idx < 4; idx++) memory[at + idx] = v >> (8 * (3 - idx));
}

// Writes one of gray.s's tables.  For each sample value from 0 to 255 it
// stores parts * value as 16 bits, high byte first: the sample weighted by
// `parts` parts of 256.
static void table(unsigned at, int parts) {
    for(int idx=0; idx < 256; idx++) put_word(at + (unsigned)(2 * idx), (unsigned)(parts * idx));
}

static size_t load_program(const char* path, unsigned at) {
    FILE* in = fopen(path, "rb");
    if (in == NULL) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    size_t len = fread(memory + at, 1, BITMAP - at, in);
    if (!feof(in)) {
        fprintf(stderr, "%s runs into the bitmap\n", path);
        exit(EXIT_FAILURE);
    }
    fclose(in);
    put_long(0, STACK);
    put_long(4, at);
    return(len);
}

// Parses forth/mono.fs and writes a Macintosh FontRec (with its optional
// per-glyph height table) at FONT_DATA and a 256-entry Fixed character
// width table at FONT_WIDTHS.
static void build_mono_font(const char* mono_path) {
    unsigned char* raw = NULL;
    size_t len = file_bytes(mono_path, &raw);
    if (!raw) {
        perror(mono_path);
        exit(EXIT_FAILURE);
    }
    char* text = room_for(len + 1, 1);
    memcpy(text, raw, len);
    free(raw);

    const char* start = strstr(text, "font[");
    const char* end = start ? strstr(start, "]font") : NULL;
    if (!start || !end) {
        fprintf(stderr, "%s has no font[ ... ]font block\n", mono_path);
        exit(EXIT_FAILURE);
    }

    long* decs = NULL;
    long ndecs = 0, dec_room = 0;
    uint64_t* hexes = NULL;
    long nhex = 0, hex_room = 0;

    const char* p = start + 5;
    while (p < end) {
        if (*p == '\\') {
            while (p < end && *p != '\n') p++;
            continue;
        }
        if (isspace((unsigned char)*p)) {
            p++;
            continue;
        }
        if (*p == '#' && isdigit((unsigned char)p[1])) {
            ONE_MORE(decs, ndecs, dec_room);
            char* next = NULL;
            decs[ndecs++] = strtol(p + 1, &next, 10);
            p = next;
            continue;
        }
        if (*p == '$' && isxdigit((unsigned char)p[1])) {
            ONE_MORE(hexes, nhex, hex_room);
            char* next = NULL;
            hexes[nhex++] = strtoull(p + 1, &next, 16);
            p = next;
            continue;
        }
        while (p < end && !isspace((unsigned char)*p)) p++;
    }

    if (ndecs < 6) {
        fprintf(stderr, "%s: too few font header numbers\n", mono_path);
        exit(EXIT_FAILURE);
    }
    int height = (int)decs[0];
    int first_ch = (int)decs[1];
    int nglyphs = (int)decs[2];
    int u64_per_row = (int)decs[3];
    int last_ch = first_ch + nglyphs - 1;
    if (ndecs != 5 + nglyphs + 1 || nhex != (long)height * u64_per_row) {
        fprintf(stderr, "%s: expected %d offsets and %d strike cells, got %ld and %ld\n",
                mono_path, nglyphs + 1, height * u64_per_row, ndecs - 5, nhex);
        exit(EXIT_FAILURE);
    }
    const long* loc = decs + 5;

    // One extra zero word at the end of each row keeps DrawText's longword
    // strike fetch inside the row for the last glyph.
    int row_words = u64_per_row * 4 + 1;
    int row_bytes = row_words * 2;
    int entries = (last_ch - first_ch) + 3; // glyphs, missing symbol, terminator
    int wid_max = 0;
    for(int g=0; g < nglyphs; g++) {
        int w = (int)(loc[g + 1] - loc[g]);
        if (w > wid_max) wid_max = w;
    }

    unsigned pos = FONT_DATA;
    put_word(pos + 0, 0x9001);                                          // FORMAT: fixed font + height table
    put_word(pos + 2, (unsigned)first_ch);                              // MINCHAR
    put_word(pos + 4, (unsigned)last_ch);                               // MAXCHAR
    put_word(pos + 6, (unsigned)wid_max);                               // MAXWD
    put_word(pos + 8, 0);                                               // FBBOX (kernMax)
    put_word(pos + 10, 0);                                              // FBBOY (nDescent)
    put_word(pos + 12, (unsigned)wid_max);                              // FBBDX (fRectWidth)
    put_word(pos + 14, (unsigned)height);                               // FBBDY (fRectHeight)
    put_word(pos + 16, (unsigned)(5 + height * row_words + entries));   // LENGTH (words from offset 16 to owTable)
    put_word(pos + 18, (unsigned)height);                               // ASCENT
    put_word(pos + 20, 0);                                              // DESCENT
    put_word(pos + 22, 0);                                              // XOFFSET (leading)
    put_word(pos + 24, (unsigned)row_words);                            // RASTER

    unsigned strike = FONT_DATA + 26;
    for(int r=0; r < height; r++) {
        for(int c=0; c < u64_per_row; c++) {
            uint64_t bits = hexes[r * u64_per_row + c];
            for(int b=0; b < 8; b++) {
                memory[strike + (unsigned)(r * row_bytes + c * 8 + b)] = (uint8_t)(bits >> (56 - 8 * b));
            }
        }
    }

    unsigned loctab = strike + (unsigned)(height * row_bytes);
    for(int g=0; g <= nglyphs; g++) put_word(loctab + (unsigned)(2 * g), (unsigned)loc[g]);
    put_word(loctab + (unsigned)(2 * (nglyphs + 1)), (unsigned)loc[nglyphs]);

    unsigned owtab = loctab + (unsigned)(2 * entries);
    for(int g=0; g < nglyphs; g++) {
        unsigned w = (unsigned)(loc[g + 1] - loc[g]);
        put_word(owtab + (unsigned)(2 * g), w & 0xff);                  // offset 0, width w
    }
    put_word(owtab + (unsigned)(2 * nglyphs), 0x0000);                  // missing symbol: offset 0, width 0
    put_word(owtab + (unsigned)(2 * (nglyphs + 1)), 0xffff);            // end of owTable

    unsigned htab = owtab + (unsigned)(2 * entries);
    for(int g=0; g < nglyphs; g++) {
        int x0 = (int)loc[g], x1 = (int)loc[g + 1];
        int first_row = -1, last_row = -1;
        for(int r=0; r < height; r++) {
            bool ink = false;
            for(int x=x0; x < x1; x++) {
                if ((memory[strike + (unsigned)(r * row_bytes + (x >> 3))] >> (7 - (x & 7))) & 1) {
                    ink = true;
                    break;
                }
            }
            if (ink) {
                if (first_row < 0) first_row = r;
                last_row = r;
            }
        }
        unsigned topht = first_row < 0 ? 0 : (((unsigned)first_row << 8) | (unsigned)(last_row - first_row + 1));
        put_word(htab + (unsigned)(2 * g), topht);
    }
    put_word(htab + (unsigned)(2 * nglyphs), 0);
    put_word(htab + (unsigned)(2 * (nglyphs + 1)), 0);

    for(int ch=0; ch < 256; ch++) {
        unsigned w = (ch >= first_ch && ch <= last_ch)
                     ? (unsigned)(loc[ch - first_ch + 1] - loc[ch - first_ch])
                     : (unsigned)wid_max;
        put_long(FONT_WIDTHS + (unsigned)(4 * ch), w << 16);
    }

    free(decs);
    free(hexes);
    free(text);
}

static unsigned long long run_cpu(unsigned long long* marks, int* nmarks,
                                  uint8_t snapshots[3][(DISP_W_MOST / 8) * DISP_H_MOST], size_t snap_bytes) {
    unsigned long long clocks = 0;
    *nmarks = 0;
    while (!done) {
        int used = m68k_execute(100000000);
        if (used <= 0) {
            fprintf(stderr, "the 68000 stopped\n");
            exit(EXIT_FAILURE);
        }
        clocks += (unsigned long long)used;
        if (marked) {
            marked = false;
            int m = *nmarks;
            if (m < MAX_MARKS) marks[(*nmarks)++] = clocks;
            if (snapshots && m >= 1 && m <= 3) memcpy(snapshots[m - 1], memory + BITMAP, snap_bytes);
        }
        if (clocks > 100000000000ull) {
            fprintf(stderr, "the 68000 did not finish\n");
            exit(EXIT_FAILURE);
        }
    }
    return(clocks);
}

static void compare_snapshot(const uint8_t* qd_bits, const char* vm_path, int* total, int* differ, int* black) {
    unsigned char* vm_mem = NULL;
    size_t vm_len = file_bytes(vm_path, &vm_mem);
    if (!vm_mem) {
        perror(vm_path);
        exit(EXIT_FAILURE);
    }
    int row_bytes = DISP_W / 8;
    *total = 0;
    *differ = 0;
    *black = 0;
    for(int y=0; y < DISP_H; y++) {
        for(int x=0; x < DISP_W; x++) {
            int qd_black = (qd_bits[y * row_bytes + (x >> 3)] >> (7 - (x & 7))) & 1;
            int bit = x % CELL_BITS;
            size_t cell_at = ((size_t)DISP_ROW(y) + (size_t)(x / CELL_BITS)) * (size_t)CELL_BYTES;
            uint64_t cell = 0;
            if (cell_at + (size_t)CELL_BYTES <= vm_len) memcpy(&cell, vm_mem + cell_at, (size_t)CELL_BYTES);
            else (*differ)++;
            bool set = (cell >> (DISP_LEFT_LOW ? bit : CELL_BITS - 1 - bit)) & 1;
            int vm_black = (DISP_INK_BLACK ? set : !set) ? 1 : 0;
            if (qd_black != vm_black) (*differ)++;
            if (qd_black) (*black)++;
            (*total)++;
        }
    }
    free(vm_mem);
}

static int run_draw(int argc, char* argv[]) {
    if (argc < 9 || argc > 10 || !machine_of(argv[1])) {
        fprintf(stderr, "Usage: %s IMAGE.hex draw PROGRAM.bin AT MONO.fs TEXT_VM FILLS_VM SCROLLS_VM [copy|or]\n",
                argv[0]);
        return(1);
    }
    unsigned at = (unsigned)strtoul(argv[4], NULL, 0);
    bool src_or = argc == 10 && !strcmp(argv[9], "or");
    size_t prog_len = load_program(argv[3], at);
    build_mono_font(argv[5]);

    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_set_reg(M68K_REG_A0, BITMAP);
    m68k_set_reg(M68K_REG_A1, FONT_DATA);
    m68k_set_reg(M68K_REG_A2, FONT_WIDTHS);
    m68k_set_reg(M68K_REG_A3, MARK);
    m68k_set_reg(M68K_REG_A4, HEAP_START);
    m68k_set_reg(M68K_REG_D0, src_or ? 1 : 0);
    m68k_set_reg(M68K_REG_D1, (unsigned)DISP_W);
    m68k_set_reg(M68K_REG_D2, (unsigned)DISP_H);

    static uint8_t snapshots[3][(DISP_W_MOST / 8) * DISP_H_MOST];
    size_t snap_bytes = (size_t)(DISP_W / 8) * (size_t)DISP_H;
    unsigned long long marks[MAX_MARKS];
    int nmarks = 0;
    run_cpu(marks, &nmarks, snapshots, snap_bytes);

    const char* on = src_or ? "68000 (srcOr)" : "68000";
    if (unhandled_trap) {
        char* is = NULL;
        text_more(&is, "FAIL unhandled Line-A trap $%04x", unhandled_trap);
        figure("draw", NULL, on, is);
        free(is);
        return(0);
    }
    if (nmarks != 4) {
        char* is = NULL;
        text_more(&is, "FAIL expected 4 timing marks, got %d", nmarks);
        figure("draw", NULL, on, is);
        free(is);
        return(0);
    }

    static const char* const pieces[3] = { "text", "fills", "scrolls" };
    for(int idx=0; idx < 3; idx++) {
        int total = 0, differ = 0, black_pixels = 0;
        compare_snapshot(snapshots[idx], argv[6 + idx], &total, &differ, &black_pixels);
        fprintf(stderr, "QuickDraw %s (%s): %d by %d: %d pixels compared, %d differ, %d black\n",
                pieces[idx], on, DISP_W, DISP_H, total, differ, black_pixels);
        bool failed = differ || !total || !black_pixels;
        char* is = NULL;
        unsigned long long piece_clocks = marks[idx + 1] - marks[idx];
        if (idx == 0) {
            text_more(&is, "%s%llu clocks; %d by %d: %d pixels compared, %d differ (program %zu bytes)",
                      failed ? "FAIL " : "", piece_clocks, DISP_W, DISP_H, total, differ, prog_len);
        } else {
            text_more(&is, "%s%llu clocks; %d by %d: %d pixels compared, %d differ",
                      failed ? "FAIL " : "", piece_clocks, DISP_W, DISP_H, total, differ);
        }
        figure("draw", pieces[idx], on, is);
        free(is);
    }
    return(0);
}

int main(int argc, char* argv[]) {
    if (argc >= 3 && !strcmp(argv[2], "draw")) return(run_draw(argc, argv));
    if (argc != 6) {
        fprintf(stderr,
                "Usage: %s PROGRAM.bin AT PICTURE.tiff gray|colour own|half\n"
                "       %s IMAGE.hex draw PROGRAM.bin AT MONO.fs TEXT_VM FILLS_VM SCROLLS_VM [copy|or]\n",
                argv[0], argv[0]);
        return(1);
    }
    unsigned at = (unsigned)strtoul(argv[2], NULL, 0);
    bool colour = !strcmp(argv[4], "colour");
    bool half = !strcmp(argv[5], "half");
    size_t len = load_program(argv[1], at);

    // Put the picture in memory: its samples as the file has them, or its
    // grays.
    tiff picture = read_tiff(argv[3]);
    int w, h;
    int* gray = grays_of(picture.bytes, picture.w, picture.h, picture.samples, false, &w, &h);
    size_t bytes = (size_t)w * h * (colour ? (size_t)picture.samples : 1);
    if (colour && picture.samples != 3) {
        fprintf(stderr, "%s is not of three samples\n", argv[3]);
        return(1);
    }
    if (PICTURE + bytes > STACK - 0x1000) {
        fprintf(stderr, "%s is too big for the 68000's memory\n", argv[3]);
        return(1);
    }
    uint8_t* grays = malloc((size_t)w * h);
    for(int idx=0; idx < w * h; idx++) grays[idx] = (uint8_t)gray[idx];
    memcpy(memory + PICTURE, colour ? picture.bytes : grays, bytes);
    table(TABLES, 77);
    table(TABLES + 512, 150);
    table(TABLES + 1024, 29);

    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_set_reg(M68K_REG_A0, PICTURE);
    m68k_set_reg(M68K_REG_A1, BITMAP);
    m68k_set_reg(M68K_REG_A2, TABLES);
    m68k_set_reg(M68K_REG_A3, DONE);
    m68k_set_reg(M68K_REG_D0, (unsigned)w);
    m68k_set_reg(M68K_REG_D1, (unsigned)h);

    unsigned long long marks[MAX_MARKS];
    int nmarks = 0;
    unsigned long long clocks = run_cpu(marks, &nmarks, NULL, 0);

    // Compare the bitmap the program made with the reference dither, pixel
    // by pixel.
    int dw, dh;
    int* wanted = grays_of(grays, w, h, 1, half, &dw, &dh);
    uint8_t* black = calloc((size_t)dw * dh + 1, 1);
    dither(wanted, dw, dh, black);
    int differ = 0;
    for(int y=0; y < dh; y++) {
        for(int x=0; x < dw; x++) {
            int got = memory[BITMAP + y * (dw / 8) + x / 8] >> (7 - (x & 7)) & 1;
            if (got != black[y * dw + x]) differ++;
        }
    }
    bool failed = differ || !(dw * dh);
    char* work = NULL;
    char* is = NULL;
    text_more(&work, "dither %s %s", argv[4], argv[5]);
    text_more(&is, "%s%llu clocks; %d by %d: %d pixels compared, %d differ (program %d bytes)",
              failed ? "FAIL " : "", clocks, dw, dh, dw * dh, differ, (int)len);
    figure(work, NULL, "68000", is);
    return(0);                  // the line printed says whether it failed; `check table` turns that into an exit status (check.c)
}
