//
// check IMAGE.hex picture PICTURE.tiff own|half|doubled MEMORY CONSOLE TIMED WHAT ON [PIECE ...]
// check IMAGE.hex view PICTURE.tiff own|half DISK CONSOLE TIMED WHAT ON [PIECE ...]
// check IMAGE.hex gray PICTURE.tiff SHIFT DSHIFT N AT MEMORY CONSOLE TIMED WHAT ON [PIECE ...]
// check IMAGE.hex io PICTURE.tiff MEMORY DISK CONSOLE TIMED WHAT ON [PIECE ...]
// check IMAGE.hex display MEMORY MEMORY TIMED WHAT ON [PIECE ...]
// check table RESULT ...
//
// Checks what a benchmark produced, and only then prints what the work
// cost.  A benchmark whose result was not checked has measured nothing,
// so this program is the only place its figure is printed.
//
// IMAGE.hex is the image the machine ran.  The cell size and the display
// are those of the machine the image was built for, which is recorded
// beside the image (util/image.h).  A bitmap stores its pixels the way
// the display does, so one description serves for both.
//
// `picture` checks a bitmap the machine dithered from a picture.  Every
// cell is compared with the reference dither, which works one pixel at a
// time (test/dither.c; bitmaps.h, which the test of the same work on the
// reference VM includes too).  MEMORY is the machine's memory when it stopped
// (rtl/tb.cpp writes it).  CONSOLE is what the machine printed.  The last
// line typed at the machine was
//     b @ . b 1+ @ .
// which prints the bitmap's address and the number of cells in one of its
// rows.  The picture was dithered at full size (own), at half size
// (half), or from its half-size grays with each gray repeated as a 2 by 2
// square (doubled).  If the machine printed an error at its console, it
// could not do the work and has measured nothing, so the result is a FAIL.
//
// `view` checks a bitmap the viewer made of a picture (forth/view.fs), at
// full size (own) or at half size (half).  The viewer writes its bitmap to
// the machine's first disk a block at a time, from the block
// DISK_VIEW_BLOCK, with as many whole rows in a block as fit.  DISK is
// that disk as the machine left it (rtl/tb.cpp writes it back).  Every
// cell on the disk is compared with the same reference dither.
//
// `gray` checks a bitmap the machine drew from the picture stored as gray
// (forth/gray.fs).  The gray has one sample for each square of
// 1 << SHIFT pixels a side.  The machine drew all of it with each sample
// 1 << DSHIFT pixels a side, through an N by N blue-noise mask.  The
// bitmap is compared with the same drawing done one pixel at a time
// (test/gray.h).  The display is compared too: the machine copied the
// bitmap to the top of the display, AT pixels from the left.
//
// `io` checks what bench/io.fs read and wrote without dithering.  It
// compares the last row of the colour picture and of its grays in MEMORY,
// and compares DISK_VIEW_BLOCKS blocks written to DISK from
// DISK_VIEW_BLOCK.
//
// `display` compares the display in the memory of two machines that were
// typed the same input: the reference VM (main.c writes its memory) and
// the Verilog CPU.  Every cell must be the same in both, and something
// must have been drawn.
//
// TIMED is the Verilog test bench's report of the run: the cycles between
// each mark the machine made and the next (figure.h).  WHAT names the
// work and ON names the machine.  Each PIECE names the work done between
// one mark and the next, in order.  If no PIECE is given, the whole work
// is one piece.  The program prints one line for each piece, or one line
// that says FAIL with the reason.  It writes what it compared to stderr.
// Its exit status is 0 in both cases.  The status is non-zero only when
// the check could not be run: wrong arguments, or a file that cannot be
// read.
//
// check table RESULT ...
//
// `table` prints the results the other forms wrote, in the order the
// files are given.  That is the table of the benchmarks.  It exits with 1
// if a result says FAIL, or if a result file is empty, which means the
// work was never checked.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../vm_constants.h"
#include "../util/image.h"
#include "../test/dither.h"
#include "../test/gray.h"
#include "../util/bluenoise.h"
#include "bitmaps.h"
#include "figure.h"
#include "tiff.h"

// Reads a whole file and returns it with a NUL after its last byte.
// `*len` receives its length.  Exits if the file cannot be read.
static char* read_all(const char* path, size_t* len) {
    FILE* in = fopen(path, "rb");
    if (in == NULL) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fseek(in, 0, SEEK_END);
    *len = ftell(in);
    fseek(in, 0, SEEK_SET);
    char* bytes = malloc(*len + 1);
    if (fread(bytes, 1, *len, in) != *len) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fclose(in);
    bytes[*len] = '\0';
    return(bytes);
}

// Compares the display in two memory files.  DISP_ROW(y) is the address
// of row y (vm_constants.h).  Returns a description of what is wrong, or
// NULL if the two displays are the same and something was drawn.
static char* displays(const char* one, const char* other) {
    size_t len, other_len;
    uint8_t* a = (uint8_t*)read_all(one, &len);
    uint8_t* b = (uint8_t*)read_all(other, &other_len);
    int across = DISP_W / CELL_BITS, total = 0, differ = 0, drawn = 0;
    for(int y=0; y < DISP_H; y++) {
        size_t row = (size_t)DISP_ROW(y) * CELL_BYTES;
        if (row + across * CELL_BYTES > len || row + across * CELL_BYTES > other_len) break;
        for(int idx=0; idx < across * CELL_BYTES; idx++) {
            if (a[row + idx] != b[row + idx]) differ++;
            if (a[row + idx]) drawn++;
        }
        total += across;
    }
    char* why = NULL;
    fprintf(stderr, "the display: %d cells compared, %d bytes differ from the reference VM's\n", total, differ);
    if (!drawn) text_more(&why, "NOT CHECKED: nothing was drawn");
    else if (differ || !total) text_more(&why, "the display: %d cells compared, %d bytes differ from the reference VM's", total, differ);
    return(why);
}

// Checks the bitmap the viewer left on its disk against the reference
// dither of the picture at `size`.  The bitmap starts at the block
// DISK_VIEW_BLOCK, and each block holds as many whole rows as fit.  A cell
// past the end of the disk's file counts as a cell that differs.  Returns
// a description of what is wrong, or NULL if the bitmap is right.
static char* views(const char* is_picture, const char* size, const char* is_disk) {
    int w, h, stride;
    uint64_t* want = dithered(is_picture, size, &w, &h, &stride);
    size_t len;
    uint8_t* disk = (uint8_t*)read_all(is_disk, &len);
    int block_cells = DISK_BLOCK / CELL_BYTES, block_rows = block_cells / stride;
    char* why = NULL;
    if (!block_rows || (h + block_rows - 1) / block_rows > DISK_VIEW_BLOCKS) {
        text_more(&why, "NOT CHECKED: a bitmap of %d by %d does not fit the %d blocks a disk has for it", w, h, DISK_VIEW_BLOCKS);
        free(want), free(disk);
        return(why);
    }
    int total = 0, differ = 0;
    for(int y=0; y < h; y++) {
        size_t row = (size_t)DISK_VIEW_BLOCK * block_cells + (size_t)(y / block_rows) * block_cells + (size_t)(y % block_rows) * stride;
        for(int x=0; x < stride; x++) {
            uint64_t got = 0;
            size_t at = (row + x) * CELL_BYTES;
            if (at + CELL_BYTES <= len) memcpy(&got, disk + at, CELL_BYTES);
            if (at + CELL_BYTES > len || got != want[y * stride + x]) differ++;
            total++;
        }
    }
    fprintf(stderr, "%d by %d: %d cells of the bitmap on the disk compared, %d differ\n", w, h, total, differ);
    if (differ || !total) text_more(&why, "%d by %d: %d cells of the bitmap on the disk compared, %d differ", w, h, total, differ);
    free(want), free(disk);
    return(why);
}

// Compares the picture on the display with `black`, which has one byte
// for each pixel of a w by h picture, non-zero where the pixel is black.
// The machine copied the picture to the top of the display, `dx` pixels
// from the left.  Pixels past the display's right or bottom edge are
// skipped.  Returns a description of what is wrong, or NULL if the
// display is right.
static char* on_display(const uint8_t* black, int w, int h, int dx, const char* is_memory) {
    size_t len;
    uint8_t* memory = (uint8_t*)read_all(is_memory, &len);
    int total = 0, differ = 0;
    for(int y=0; y < h && y < DISP_H; y++) {
        for(int x=0; x < w && x + dx < DISP_W; x++) {
            int sx = x + dx, bit = sx % CELL_BITS;
            size_t at = ((size_t)DISP_ROW(y) + sx / CELL_BITS) * CELL_BYTES;
            uint64_t cell = 0;
            if (at + CELL_BYTES <= len) memcpy(&cell, memory + at, CELL_BYTES);
            else differ++;
            bool set = cell >> (DISP_LEFT_LOW ? bit : CELL_BITS - 1 - bit) & 1;
            if ((DISP_INK_BLACK ? set : !set) != (bool)black[(size_t)y * w + x]) differ++;
            total++;
        }
    }
    free(memory);
    fprintf(stderr, "the display, from %d across: %d pixels compared, %d differ\n", dx, total, differ);
    char* why = NULL;
    if (differ || !total) text_more(&why, "the display, from %d across: %d pixels compared, %d differ", dx, total, differ);
    return(why);
}

// Checks a bitmap the machine drew from a picture stored as gray in
// sixteen levels.  The gray has one sample for each square of 1 << shift
// pixels a side.  The machine drew all of it with each sample 1 << dshift
// pixels a side, through an n by n blue-noise mask.  The bitmap is
// compared with the same drawing done one pixel at a time (test/gray.h),
// using the thresholds the disk's masks are made from (util/bluenoise.h).
// If the bitmap is right, the display is compared as well.  Returns a
// description of what is wrong, or NULL if both are right.
static char* grays(const char* is_picture, int shift, int dshift, int n, int dx, const char* is_memory, const char* said) {
    tiff picture = read_tiff(is_picture);
    int fw, fh, gw, gh, stride;
    int* gray = grays_of(picture.bytes, picture.w, picture.h, picture.samples, false, &fw, &fh);
    int* level = gray_kept(gray, fw, fh, shift, 4, &gw, &gh);
    uint8_t* mask = malloc((size_t)n * n);
    blue_bytes(n, mask);
    int w = gw << dshift, h = gh << dshift;
    uint8_t* black = calloc((size_t)w * h + 1, 1);
    gray_drawn(level, gw, 4, mask, n, 0, dshift, 0, 0, w, h, black);
    uint64_t* want = cells_of(black, w, 0, 0, w, h, CELL_BITS, DISP_LEFT_LOW, DISP_INK_BLACK, &stride);
    size_t len;
    uint8_t* memory = (uint8_t*)read_all(is_memory, &len);
    char* why = bitmaps(want, stride, w, h, memory, len, said);
    if (!why) why = on_display(black, w, h, dx, is_memory);
    free(picture.bytes), free(gray), free(level), free(mask), free(black), free(want), free(memory);
    return(why);
}

// ios checks what bench/io.fs read and wrote.  It compares the last row of
// the colour picture and of its grays in memory, and compares
// DISK_VIEW_BLOCKS blocks written to the disk from DISK_VIEW_BLOCK.  It
// returns a description of any mismatch, or NULL when all three match.
static char* ios(const char* is_picture, const char* is_memory, const char* is_disk, const char* said) {
    static const char asked[] = "row-last row-last wbuf @ . ";
    const char* at = strstr(said, asked);
    char* why = NULL;
    if (at == NULL) {
        text_more(&why, "NOT CHECKED: the machine was not asked where its rows and blocks are");
        return(why);
    }
    const char* p = at + strlen(asked);
    char* end = NULL;
    uint64_t gray_at = ucell(strtoll(p, &end, 10));
    uint64_t gray_cells = end > p ? ucell(strtoll((p = end), &end, 10)) : 0;
    uint64_t colour_at = end > p ? ucell(strtoll((p = end), &end, 10)) : 0;
    uint64_t colour_cells = end > p ? ucell(strtoll((p = end), &end, 10)) : 0;
    uint64_t wbuf_at = end > p ? ucell(strtoll((p = end), &end, 10)) : 0;
    bool parsed = end > p;

    tiff picture = read_tiff(is_picture);
    int gw, gh;
    int* gray = grays_of(picture.bytes, picture.w, picture.h, picture.samples, false, &gw, &gh);
    size_t mem_len, disk_len;
    uint8_t* memory = (uint8_t*)read_all(is_memory, &mem_len);
    uint8_t* disk = (uint8_t*)read_all(is_disk, &disk_len);

    size_t colour_row = (size_t)picture.w * picture.samples;
    size_t gray_row = (size_t)gw;
    size_t block_cells = DISK_BLOCK / CELL_BYTES;
    if (!parsed || !colour_row || !gray_row ||
        gray_cells * CELL_BYTES != gray_row || (gray_at + gray_cells) * CELL_BYTES > mem_len ||
        colour_cells * CELL_BYTES != colour_row || (colour_at + colour_cells) * CELL_BYTES > mem_len ||
        (wbuf_at + block_cells + DISK_VIEW_BLOCKS) * CELL_BYTES > mem_len) {
        text_more(&why, "NOT CHECKED: rows of %llu and %llu cells and blocks at %llu do not fit memory",
                  (unsigned long long)colour_cells, (unsigned long long)gray_cells, (unsigned long long)wbuf_at);
        free(picture.bytes), free(gray), free(memory), free(disk);
        return(why);
    }

    int colour_differ = 0, gray_differ = 0, disk_differ = 0, non_zero = 0;
    const uint8_t* want_colour = picture.bytes + (size_t)(picture.h - 1) * colour_row;
    const uint8_t* got_colour = memory + colour_at * CELL_BYTES;
    for(size_t idx=0; idx < colour_row; idx++) {
        if (got_colour[idx] != want_colour[idx]) colour_differ++;
    }
    const int* want_gray = gray + (size_t)(gh - 1) * gw;
    const uint8_t* got_gray = memory + gray_at * CELL_BYTES;
    for(size_t idx=0; idx < gray_row; idx++) {
        if (got_gray[idx] != (uint8_t)want_gray[idx]) gray_differ++;
    }
    int disk_bytes = DISK_VIEW_BLOCKS * DISK_BLOCK;
    for(int b=0; b < DISK_VIEW_BLOCKS; b++) {
        size_t disk_at = (size_t)(DISK_VIEW_BLOCK + b) * DISK_BLOCK;
        const uint8_t* want_blk = memory + (wbuf_at + b) * CELL_BYTES;
        for(int idx=0; idx < DISK_BLOCK; idx++) {
            if (want_blk[idx]) non_zero++;
            if (disk_at + idx >= disk_len || disk[disk_at + idx] != want_blk[idx]) disk_differ++;
        }
    }
    fprintf(stderr, "io: %d colour bytes (%d differ), %d gray bytes (%d differ), %d disk bytes (%d differ)\n",
            (int)colour_row, colour_differ, (int)gray_row, gray_differ, disk_bytes, disk_differ);
    if (!non_zero) {
        text_more(&why, "NOT CHECKED: nothing non-zero was written to the disk");
    } else if (colour_differ || gray_differ || disk_differ) {
        text_more(&why, "io: %d colour, %d gray and %d disk bytes differ",
                  colour_differ, gray_differ, disk_differ);
    }
    free(picture.bytes), free(gray), free(memory), free(disk);
    return(why);
}

// Prints each result file.  Returns 1 if any of them says FAIL or is
// empty, and 0 otherwise.
static int table(char** results, int count) {
    int failed = 0;
    for(int n=0; n < count; n++) {
        size_t len = 0;
        char* said = read_all(results[n], &len);
        fputs(said, stdout);
        if (!len) printf("%s: FAIL nothing was checked\n", results[n]);
        if (!len || strstr(said, "FAIL")) failed++;
        free(said);
    }
    return(failed != 0);
}

int main(int argc, char *argv[]) {
    if (argc >= 3 && !strcmp(argv[1], "table")) return(table(argv + 2, argc - 2));
    const char* self = argv[0];
    bool told = argc >= 3 && machine_of(argv[1]);       // take the cell size and the display from the image
    if (told) argv++, argc--;
    bool display = argc >= 7 && !strcmp(argv[1], "display"), picture = argc >= 9 && !strcmp(argv[1], "picture");
    bool gray = argc >= 12 && !strcmp(argv[1], "gray"), view = argc >= 9 && !strcmp(argv[1], "view");
    bool io = argc >= 9 && !strcmp(argv[1], "io");
    if (!told || (!display && !picture && !gray && !view && !io)) {
        fprintf(stderr, "Usage: %s IMAGE.hex picture PICTURE.tiff own|half|doubled MEMORY CONSOLE TIMED WHAT ON [PIECE ...]\n"
                        "       %s IMAGE.hex view PICTURE.tiff own|half DISK CONSOLE TIMED WHAT ON [PIECE ...]\n"
                        "       %s IMAGE.hex gray PICTURE.tiff SHIFT DSHIFT N AT MEMORY CONSOLE TIMED WHAT ON [PIECE ...]\n"
                        "       %s IMAGE.hex io PICTURE.tiff MEMORY DISK CONSOLE TIMED WHAT ON [PIECE ...]\n"
                        "       %s IMAGE.hex display MEMORY MEMORY TIMED WHAT ON [PIECE ...]\n"
                        "       %s table RESULT ...\n"
                        "IMAGE.hex is the image the machine ran, which says its machine beside it.\n",
                self, self, self, self, self, self);
        return(1);
    }
    int before = display ? 4 : gray ? 9 : 6;            // the index of TIMED in argv
    char** rest = argv + before;                        // TIMED, WHAT, ON, and then the names of the pieces
    int pieces = argc - before - 3;
    const char* timed = rest[0];
    const char* what = rest[1];
    const char* on = rest[2];

    char* why;
    if (display) {
        why = displays(argv[2], argv[3]);
    } else {
        size_t said_len;
        char* said = read_all(argv[before - 1], &said_len);
        why = could_not(said);
        if (!why && picture) {
            size_t len;
            uint8_t* memory = (uint8_t*)read_all(argv[4], &len);
            why = pictures(argv[2], argv[3], memory, len, said);
            free(memory);
        }
        if (!why && view) why = views(argv[2], argv[3], argv[4]);
        if (!why && gray) why = grays(argv[2], atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), atoi(argv[6]), argv[7], said);
        if (!why && io) why = ios(argv[2], argv[3], argv[4], said);
    }
    if (why) {
        char* failed = NULL;
        text_more(&failed, "FAIL %s", why);
        figure(what, NULL, on, failed);
        return(0);
    }
    for(int piece=0; piece < (pieces ? pieces : 1); piece++) {
        char* is = between(timed, piece + 1);
        figure(what, pieces ? rest[3 + piece] : NULL, on, is ? is : "FAIL the test bench said nothing of this mark");
    }
    return(0);
}
