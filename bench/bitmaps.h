//
// bitmaps.h - checks a bitmap a machine dithered from a picture against
// the reference dither, which works one pixel at a time (test/dither.c).
//
// The benchmarks' check includes this file (check.c), and so does the test
// that types a benchmark's dither at the reference VM
// (test/picture_test.c).  Both give it the machine's memory and what the
// machine printed, so a bitmap is right for the test exactly when it is
// right for the benchmark.
//
// The cell size and the display are those of the machine the program is
// running as (vm_constants.h).  A bitmap stores its pixels the way the
// display does.
//

#ifndef HEXAFORTH_BITMAPS_H
#define HEXAFORTH_BITMAPS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../vm_constants.h"
#include "../test/dither.h"
#include "../util/room.h"
#include "tiff.h"

// Returns a number the machine printed with `.` as an unsigned cell.  `.`
// prints a cell as a signed number.
static uint64_t ucell(long long x) {
    const int spare = 64 - CELL_BITS;
    return(((uint64_t)x << spare) >> spare);
}

// If the machine printed an error at its console, returns a message with
// the error's number, as newly allocated text.  Returns NULL if it printed
// no error.
static char* could_not(const char* said) {
    static const char error[] = "error: ";
    const char* at = strstr(said, error);
    if (!at) return(NULL);
    char* is = NULL;
    text_more(&is, "the machine could not: %.*s", (int)(strlen(error) + strspn(at + strlen(error), "-0123456789")), at);
    return(is);
}

// Compares a bitmap the machine made, w by h pixels, with the cells it
// should have: `want`, with `stride` cells to a row.  `memory` is the
// machine's memory, of `len` bytes.  `said` is what the machine printed.
// The last line typed at the machine was
//     b @ . b 1+ @ .
// which prints the bitmap's address and the number of cells in one of its
// rows.  Returns a description of what is wrong, or NULL if the bitmap is
// right.
static char* bitmaps(const uint64_t* want, int stride, int w, int h, const uint8_t* memory, size_t len, const char* said) {
    int total = stride * h;
    static const char asked[] = "b @ . b 1+ @ . ";
    char* at = strstr(said, asked);
    char* end;
    char* why = NULL;
    if (at == NULL) {
        text_more(&why, "NOT CHECKED: the machine was not asked where its bitmap is");
        return(why);
    }
    uint64_t bitmap = ucell(strtoll(at + strlen(asked), &end, 10));
    uint64_t row = ucell(strtoll(end, NULL, 10));
    if (row != (uint64_t)stride || (bitmap + total) * CELL_BYTES > len) {
        text_more(&why, "NOT CHECKED: a bitmap of %d cells a row at cell %llu, where %d cells a row were wanted",
                  (int)row, (unsigned long long)bitmap, stride);
        return(why);
    }

    int differ = 0;
    for(int idx=0; idx < total; idx++) {
        uint64_t got = 0;
        memcpy(&got, memory + (bitmap + idx) * CELL_BYTES, CELL_BYTES);
        if (got != want[idx]) differ++;
    }
    fprintf(stderr, "%d by %d: %d cells of bitmap compared, %d differ\n", w, h, total, differ);
    if (differ || !total) text_more(&why, "%d by %d: %d cells of bitmap compared, %d differ", w, h, total, differ);
    return(why);
}

// Returns the cells of the reference dither of a picture, as newly
// allocated memory.  `size` says which grays are dithered: the picture's
// at full size (own), at half size (half), or at half size with each gray
// repeated as a 2 by 2 square (doubled).  `*w` and `*h` receive the
// bitmap's size in pixels, and `*stride` the number of cells in a row.
static uint64_t* dithered(const char* is_picture, const char* size, int* w, int* h, int* stride) {
    tiff picture = read_tiff(is_picture);
    int* gray = grays_of(picture.bytes, picture.w, picture.h, picture.samples, strcmp(size, "own"), w, h);
    if (!strcmp(size, "doubled")) {
        int* doubled = malloc(sizeof(int) * 4 * *w * *h);
        for(int y=0; y < 2 * *h; y++) for(int x=0; x < 2 * *w; x++) doubled[y * 2 * *w + x] = gray[(y / 2) * *w + x / 2];
        free(gray);
        gray = doubled, *w *= 2, *h *= 2;
    }
    uint8_t* black = calloc((size_t)*w * *h + 1, 1);
    dither(gray, *w, *h, black);
    uint64_t* want = cells_of(black, *w, 0, 0, *w, *h, CELL_BITS, DISP_LEFT_LOW, DISP_INK_BLACK, stride);
    free(picture.bytes), free(gray), free(black);
    return(want);
}

// Checks a bitmap the machine dithered from a picture against the
// reference dither of the picture at `size`.  Returns a description of
// what is wrong, or NULL if the bitmap is right.
static char* pictures(const char* is_picture, const char* size, const uint8_t* memory, size_t len, const char* said) {
    int w, h, stride;
    uint64_t* want = dithered(is_picture, size, &w, &h, &stride);
    char* why = bitmaps(want, stride, w, h, memory, len, said);
    free(want);
    return(why);
}

#endif //HEXAFORTH_BITMAPS_H
