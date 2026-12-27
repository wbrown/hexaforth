//
// loaded IMAGE.hex [DISK.img [MEMORY.out]]
//
// The reference VM, recording what each source file costs the machine to
// read from its disk and compile.  It is main.c and vm.c unchanged.  vm.c
// reports each instruction it is about to run through the macro RUNS, and
// this file defines RUNS.
//
// The machine reads a file with include-named (forth/files.fs), which
// include runs.  This program follows it at four points:
//
//   - at the first instruction of include, a file begins.  The
//     address to return to is on the return stack
//   - at the first call of find-label after that, the file's label is on
//     the data stack
//   - at each call of load, one of the file's blocks begins
//   - when include has returned, the file is done
//
// Every instruction the machine runs between a file's beginning and its end
// is charged to that file.  A file included from inside another is charged
// for itself, and the file that includes it is not charged for it.
//
// When the machine stops, the results are written to the file named by the
// environment variable LOADED: one line for each file, in the order they
// were read, with its blocks, its instructions and its cycles
// (bench/cycles.h), and then what was run outside any file, and the total.
// The program fails if it saw no file, or if a file it saw was not done.
//
// LOADED_NAMES names the file of names that goes with the image
// (nuc.tables), which has the words with no header.  Recording starts
// again each time the machine starts at instruction 0.
//

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../vm.h"

static void ran(context* ctx, int64_t at, int sp, int rsp, int64_t t, int64_t r);

#define RUNS(at)    ran(ctx, at, SP, RSP, T, R)
#include "../vm.c"
#include "../util/words.h"
#include "cycles.h"

typedef struct {
    char label[DISK_LABEL];     // the file's label on the disk
    long blocks;                // the number of its blocks that were loaded
    double instructions;
    double cycles;
    long inside;                // the index of the file that included it, or 0 if none did
    uint64_t back;              // the address its include returns to
    int deep;                   // the return stack's pointer when its include began
} file;

// The files in the order they were read.  Entry 0 is what the machine ran
// outside any file.
static file* FILES;
static long files, files_room;
static long NOW;                // the index of the file being read, or 0

static context* MACHINE;
static long INCLUDE = -1, FIND = -1, LOAD = -1;     // the addresses of include, find-label and load

static void file_begins(uint64_t back, int deep) {
    ONE_MORE(FILES, files, files_room);
    memset(&FILES[files], 0, sizeof(file));
    FILES[files].inside = NOW;
    FILES[files].back = back;
    FILES[files].deep = deep;
    NOW = files++;
}

// Starts recording.  It is called when the machine starts, and finds the
// three words.
static void watch(context* ctx) {
    MACHINE = ctx;
    word* words;
    int n = words_of((const uint8_t*)ctx->memory, MEM_BYTES, getenv("LOADED_NAMES"), &words);
    INCLUDE = place_of(words, n, "include-named");
    FIND = place_of(words, n, "find-label");
    LOAD = place_of(words, n, "load");
    free(words);
    files = 0;
    NOW = 0;
    file_begins(0, 0);
}

// vm.c calls this before it runs each instruction.  `at` is the
// instruction's address, `sp` and `rsp` are the two stacks' pointers, and
// `t` and `r` are the tops of the data stack and the return stack.
static void ran(context* ctx, int64_t at, int sp, int rsp, int64_t t, int64_t r) {
    if (at == 0 || !MACHINE) watch(ctx);
    if (NOW && (uint64_t)at == FILES[NOW].back && rsp == FILES[NOW].deep - 1) NOW = FILES[NOW].inside;
    if (at == INCLUDE) file_begins(ucell(r), rsp);
    file* f = &FILES[NOW];
    if (NOW && at == FIND && !f->label[0] && sp >= 2) {         // ( label n ): the cell a counted string starts at
        uint64_t from = ucell(ctx->DSTACK[sp - 2]) * CELL_BYTES;
        const uint8_t* bytes = (const uint8_t*)ctx->memory;
        if (from + DISK_LABEL <= MEM_BYTES) {
            for(int idx=0; idx < bytes[from] && idx + 1 < DISK_LABEL; idx++) f->label[idx] = (char)bytes[from + 1 + idx];
        }
    }
    if (at == LOAD) f->blocks++;
    instruction ins = *(instruction*)&ctx->memory[at];
    f->instructions++;
    f->cycles += cycles_of(ins, ins.lit.lit_shifts == 3 && !ins.lit.lit_add);
}

static void say_file(FILE* out, const char* label, const file* f, double all) {
    fprintf(out, "%-18s %7ld %13.0f %12.0f  %5.1f%%", label, f->blocks, f->instructions, f->cycles, 100 * f->cycles / all);
    if (f->blocks) fprintf(out, " %10.0f", f->cycles / f->blocks);
    if (f->inside) fprintf(out, "  from %s", FILES[f->inside].label);
    fprintf(out, "\n");
}

// Writes the results to the file LOADED names.  Returns 0 if there was no
// file to report, or if one was not done.
static int loaded_said(void) {
    const char* path = getenv("LOADED");
    if (!path) return(1);
    if (INCLUDE < 0 || FIND < 0 || LOAD < 0) {
        fprintf(stderr, "loaded: the image lacks include, find-label or load, so nothing was watched\n");
        return(0);
    }
    if (files < 2 || NOW) {
        fprintf(stderr, files < 2 ? "loaded: the machine included no file\n" : "loaded: %s was not done when the machine stopped\n",
                FILES[NOW].label);
        return(0);
    }
    FILE* out = fopen(path, "w");
    if (!out) {
        perror(path);
        return(0);
    }
    file all = { 0 };
    for(long n=0; n < files; n++) {
        all.blocks += FILES[n].blocks;
        all.instructions += FILES[n].instructions;
        all.cycles += FILES[n].cycles;
    }
    fprintf(out, "what each source file cost to read and compile, cells of %d bits, in the order they were read\n", CELL_BITS);
    fprintf(out, "file                blocks  instructions       cycles  of all  each block\n");
    for(long n=1; n < files; n++) say_file(out, FILES[n].label, &FILES[n], all.cycles);
    say_file(out, "(outside them)", &FILES[0], all.cycles);
    say_file(out, "all of it", &all, all.cycles);
    if (fclose(out)) {
        perror(path);
        return(0);
    }
    return(1);
}

#define main run_image
#include "../main.c"
#undef main

int main(int argc, char *argv[]) {
    run_image(argc, argv);
    return(loaded_said() ? 0 : EXIT_FAILURE);
}
