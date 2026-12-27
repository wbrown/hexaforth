//
// region_test IMAGE.hex FORTH [SEED]
//
// Tests regions (forth/region.fs) against their pixels.  FORTH is the
// directory of the Forth source.
//
// A set of pixels has exactly one form as a region: a count of the cells
// that follow, a band that ends at the region's top, one band for each run
// of rows with the same crossings, and a last band that ends at NEVER.  So
// a region the machine made is correct if every cell of it matches that
// form of the pixels it should contain, and wrong if any cell differs.
//
// It is a contrastive test.  The text typed at the machine is also read
// here, a word at a time, and applied to pixels: a region is a plane of
// pixels, a rectangle sets each of its pixels, and the intersection of two
// regions is each pixel that is in both.  Nothing is built from this
// model, and it has no bands or crossings in it until the pixels are
// converted to a region's form for the comparison.
//
// The machine is the nucleus on vm.c (nucleus.h).  A check is a label and
// the text to type: rectangles made in the regions r0 to r7, then
// combined, moved and copied.  After the text is typed, each of the eight
// regions is read out of the machine's memory and compared with the form
// of its pixels.  The last region made is also tested for emptiness
// (rgn-empty?) and for its bounding rectangle (rgn-box).
//
// After the listed checks come random steps, the same every time for a
// given seed.  Each step is typed at the machine in the state the previous
// step left, so regions are built from regions that were built from
// regions, the way the windows build them.
//
// A result that has more cells than the machine gives a region is made a
// simpler one that contains it: the rectangle around both regions for a
// union, the second region for an intersection and the first for a
// difference (simpler()).  The machine decides before it writes each band,
// from the crossings of the two bands it reads, so it may do this to a
// result that would only just have fitted.  fits() has the machine's rule,
// so every result is known here and every step is compared.
//
// It prints how many checks and steps it made, and how many regions and
// cells it compared.  It fails if it compared none, because then it tested
// nothing.
//

#include <ctype.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nucleus.h"
#include "tables.h"

#define REGIONS 8               // r0 to r7
#define FROM    (-512)          // the first coordinate of the pixel plane, both across and down
#define ACROSS  2048            // the plane's size in pixels, both across and down
#define PLANE   ((size_t)ACROSS * ACROSS)
#define STEPS   400             // the number of random steps
#define UNDER   12345           // the number pushed under whatever a check leaves

typedef struct {
    const char* label;
    const char* typed;
} check;

// Text that sets up the shapes the checks use: two rectangles, in r0 and
// r1; a frame, in r2; four rectangles side by side, in r2; and four
// rectangles down a diagonal, in r2.
#define CORNER  "0 0 20 20 r0 rect-rgn  10 10 20 20 r1 rect-rgn\n"
#define APART   "0 0 20 20 r0 rect-rgn  50 60 20 20 r1 rect-rgn\n"
#define BESIDE  "0 0 20 20 r0 rect-rgn  50 0 20 20 r1 rect-rgn\n"
#define ACROSS_EDGE "0 0 20 20 r0 rect-rgn  20 0 20 20 r1 rect-rgn\n"
#define DOWN_EDGE   "0 0 20 20 r0 rect-rgn  0 20 20 20 r1 rect-rgn\n"
#define WITHIN  "0 0 60 60 r0 rect-rgn  20 20 20 20 r1 rect-rgn\n"
#define SAME    "5 6 30 40 r0 rect-rgn  5 6 30 40 r1 rect-rgn\n"
#define ONE     "5 6 30 40 r0 rect-rgn\n"
#define FRAME   WITHIN "r0 r1 r2 rgn-diff\n"
#define BAR     "10 25 40 10 r3 rect-rgn\n"
#define TEETH   "0 0 5 30 r0 rect-rgn  10 0 5 30 r1 rect-rgn  r0 r1 r2 rgn-or\n" \
                "20 0 5 30 r0 rect-rgn  r2 r0 r3 rgn-or  30 0 5 30 r0 rect-rgn  r3 r0 r2 rgn-or\n"
#define STAIRS  "0 0 10 10 r0 rect-rgn  5 5 10 10 r1 rect-rgn  r0 r1 r2 rgn-or\n" \
                "10 10 10 10 r0 rect-rgn  r2 r0 r3 rgn-or  15 15 10 10 r0 rect-rgn  r3 r0 r2 rgn-or\n"

// Regions that nearly fill the cells of one: 32 squares down a diagonal, in
// r1; 16 bars across, in r3; and 8 bars down, in r6.  Each is a rectangle
// that TWICE joins with a copy of itself, moved, time after time.
#define TWICE(a, to, by)    a " r7 rgn-copy  " by " r7 rgn-offset  " a " r7 " to " rgn-or\n"
#define SQUARES "0 0 9 9 r0 rect-rgn\n" TWICE("r0", "r1", "20 20") TWICE("r1", "r2", "40 40") \
                TWICE("r2", "r1", "80 80") TWICE("r1", "r2", "160 160") TWICE("r2", "r1", "320 320")
#define BARS    "0 0 640 9 r4 rect-rgn\n" TWICE("r4", "r3", "0 40") TWICE("r3", "r4", "0 80") \
                TWICE("r4", "r3", "0 160") TWICE("r3", "r4", "0 320") "r4 r3 rgn-copy\n" \
                "0 0 9 640 r5 rect-rgn\n" TWICE("r5", "r6", "80 0") TWICE("r6", "r5", "160 0") \
                TWICE("r5", "r6", "320 0")

static check SAID[] = {
    // A rectangle, and an empty region.
    {"a rectangle", "10 20 30 40 r0 rect-rgn"},
    {"a rectangle of one pixel", "7 9 1 1 r0 rect-rgn"},
    {"a rectangle with no width is nothing", "10 20 0 40 r0 rect-rgn"},
    {"a rectangle with no height is nothing", "10 20 30 0 r0 rect-rgn"},
    {"a rectangle with less than no width is nothing", "10 20 -2 40 r0 rect-rgn"},
    {"a rectangle with less than no height is nothing", "10 20 30 -2 r0 rect-rgn"},
    {"a rectangle that starts left of nothing and above it", "-30 -20 50 40 r0 rect-rgn"},
    {"a rectangle that is all left of nothing and above it", "-300 -200 50 40 r0 rect-rgn"},
    {"a region made another rectangle", "0 0 9 9 r0 rect-rgn  30 30 5 5 r0 rect-rgn"},
    {"a region made nothing", "0 0 9 9 r0 rect-rgn  r0 rgn-none"},
    {"a copy of a rectangle", ONE "r0 r1 rgn-copy"},
    {"a copy of nothing, over a rectangle", ONE "r1 r0 rgn-copy"},
    {"a rectangle moved", ONE "10 20 r0 rgn-offset"},
    {"a rectangle moved left of nothing and above it", ONE "-100 -200 r0 rgn-offset"},
    {"nothing moved", "10 20 r0 rgn-offset"},

    // Two rectangles.  Most of these operations never examine a band.
    {"what two rectangles share", CORNER "r0 r1 r2 rgn-and"},
    {"what is in either of two rectangles", CORNER "r0 r1 r2 rgn-or"},
    {"what is in one rectangle and not in another", CORNER "r0 r1 r2 rgn-diff"},
    {"and in the other and not in the one", CORNER "r1 r0 r2 rgn-diff"},
    {"two rectangles apart: what they share is nothing", APART "r0 r1 r2 rgn-and"},
    {"two rectangles apart, joined", APART "r0 r1 r2 rgn-or"},
    {"two rectangles apart, and the other way about", APART "r1 r0 r2 rgn-or"},
    {"two rectangles apart: one less the other is the one", APART "r0 r1 r2 rgn-diff"},
    {"two rectangles in the same rows: what they share is nothing", BESIDE "r0 r1 r2 rgn-and"},
    {"two rectangles in the same rows, joined", BESIDE "r0 r1 r2 rgn-or"},
    {"two rectangles in the same rows: one less the other", BESIDE "r0 r1 r2 rgn-diff"},
    {"two rectangles with an edge between them, joined, are a rectangle", ACROSS_EDGE "r0 r1 r2 rgn-or"},
    {"two rectangles with an edge between them share nothing", ACROSS_EDGE "r0 r1 r2 rgn-and"},
    {"two rectangles with an edge between them: one less the other", ACROSS_EDGE "r0 r1 r2 rgn-diff"},
    {"one rectangle on another, joined, is a rectangle", DOWN_EDGE "r0 r1 r2 rgn-or"},
    {"one rectangle on another shares nothing with it", DOWN_EDGE "r0 r1 r2 rgn-and"},
    {"one rectangle on another, less it", DOWN_EDGE "r0 r1 r2 rgn-diff"},
    {"a rectangle within another: what they share", WITHIN "r0 r1 r2 rgn-and"},
    {"a rectangle within another, joined", WITHIN "r0 r1 r2 rgn-or"},
    {"a rectangle less one within it is a frame", WITHIN "r0 r1 r2 rgn-diff"},
    {"a rectangle less one it is within is nothing", WITHIN "r1 r0 r2 rgn-diff"},
    {"a rectangle and the same rectangle: what they share", SAME "r0 r1 r2 rgn-and"},
    {"a rectangle and the same rectangle, joined", SAME "r0 r1 r2 rgn-or"},
    {"a rectangle less the same rectangle is nothing", SAME "r0 r1 r2 rgn-diff"},
    {"a rectangle and itself: what they share", ONE "r0 r0 r2 rgn-and"},
    {"a rectangle and itself, joined", ONE "r0 r0 r2 rgn-or"},
    {"a rectangle less itself is nothing", ONE "r0 r0 r2 rgn-diff"},

    // An empty region combined with one that is not empty.
    {"a rectangle and an empty region, intersected", ONE "r0 r1 r2 rgn-and"},
    {"an empty region and a rectangle, intersected", ONE "r1 r0 r2 rgn-and"},
    {"a rectangle and an empty region, joined", ONE "r0 r1 r2 rgn-or"},
    {"an empty region and a rectangle, joined", ONE "r1 r0 r2 rgn-or"},
    {"a rectangle minus an empty region", ONE "r0 r1 r2 rgn-diff"},
    {"an empty region minus a rectangle", ONE "r1 r0 r2 rgn-diff"},
    {"two empty regions intersected, over a rectangle", ONE "r1 r2 r0 rgn-and"},
    {"two empty regions joined, over a rectangle", ONE "r1 r2 r0 rgn-or"},
    {"an empty region minus an empty region, over a rectangle", ONE "r1 r2 r0 rgn-diff"},

    // Regions that are not rectangles, whose bands are examined.
    {"a frame and a bar across its hole, joined", FRAME BAR "r2 r3 r4 rgn-or"},
    {"a bar and a frame, joined", FRAME BAR "r3 r2 r4 rgn-or"},
    {"what a frame and a bar across its hole share", FRAME BAR "r2 r3 r4 rgn-and"},
    {"what a bar and a frame share", FRAME BAR "r3 r2 r4 rgn-and"},
    {"a frame less a bar across its hole", FRAME BAR "r2 r3 r4 rgn-diff"},
    {"a bar less a frame", FRAME BAR "r3 r2 r4 rgn-diff"},
    {"a frame and its hole, joined, are the rectangle again", FRAME "r2 r1 r4 rgn-or"},
    {"a frame shares nothing with its hole", FRAME "r2 r1 r4 rgn-and"},
    {"a frame less its hole is the frame", FRAME "r2 r1 r4 rgn-diff"},
    {"a frame less the rectangle it was made of is nothing", FRAME "r2 r0 r4 rgn-diff"},
    {"a frame and itself: what they share", FRAME "r2 r2 r4 rgn-and"},
    {"a frame and itself, joined", FRAME "r2 r2 r4 rgn-or"},
    {"a frame less itself is nothing", FRAME "r2 r2 r4 rgn-diff"},
    {"what a frame and nothing share", FRAME "r2 r5 r4 rgn-and"},
    {"nothing and a frame, joined", FRAME "r5 r2 r4 rgn-or"},
    {"a frame less nothing", FRAME "r2 r5 r4 rgn-diff"},
    {"a copy of a frame", FRAME "r2 r4 rgn-copy"},
    {"a copy of a rectangle, over a frame", FRAME "r1 r2 rgn-copy"},
    {"a frame made nothing", FRAME "r2 rgn-none"},
    {"a frame made a rectangle", FRAME "1 2 3 4 r2 rect-rgn"},
    {"a frame moved", FRAME "7 -9 r2 rgn-offset"},
    {"a frame moved by nothing", FRAME "0 0 r2 rgn-offset"},
    {"a frame moved left of nothing and above it", FRAME "-100 -100 r2 rgn-offset"},
    {"a frame and the frame moved, joined", FRAME "r2 r4 rgn-copy  5 5 r4 rgn-offset  r2 r4 r5 rgn-or"},
    {"what a frame and the frame moved share", FRAME "r2 r4 rgn-copy  5 5 r4 rgn-offset  r2 r4 r5 rgn-and"},
    {"a frame less the frame moved", FRAME "r2 r4 rgn-copy  5 5 r4 rgn-offset  r2 r4 r5 rgn-diff"},
    {"a frame less the frame moved across only", FRAME "r2 r4 rgn-copy  5 0 r4 rgn-offset  r2 r4 r5 rgn-diff"},
    {"a frame less the frame moved down only", FRAME "r2 r4 rgn-copy  0 5 r4 rgn-offset  r2 r4 r5 rgn-diff"},
    {"what is in one of two rectangles and not in both",
     CORNER "r0 r1 r2 rgn-diff  r1 r0 r3 rgn-diff  r2 r3 r4 rgn-or"},
    {"two rectangles joined, less what they share",
     CORNER "r0 r1 r2 rgn-or  r0 r1 r3 rgn-and  r2 r3 r4 rgn-diff"},

    // Regions with many crossings in a band, and with many bands.
    {"four rectangles side by side", TEETH "r2 r4 rgn-copy"},
    {"four rectangles side by side and a bar under them: a comb", TEETH "0 30 35 5 r0 rect-rgn  r2 r0 r4 rgn-or"},
    {"four rectangles side by side and a bar across them", TEETH "-5 10 50 5 r0 rect-rgn  r2 r0 r4 rgn-or"},
    {"what four rectangles side by side and a bar across them share",
     TEETH "-5 10 50 5 r0 rect-rgn  r2 r0 r4 rgn-and"},
    {"four rectangles side by side, less a bar across them", TEETH "-5 10 50 5 r0 rect-rgn  r2 r0 r4 rgn-diff"},
    {"a bar less four rectangles across it", TEETH "-5 10 50 5 r0 rect-rgn  r0 r2 r4 rgn-diff"},
    {"four side by side, and the gaps between them, are a rectangle",
     TEETH "0 0 35 30 r0 rect-rgn  r0 r2 r4 rgn-diff  r2 r4 r5 rgn-or"},
    {"four side by side and the same moved to where each ends",
     TEETH "r2 r4 rgn-copy  5 0 r4 rgn-offset  r2 r4 r5 rgn-or"},
    {"what four side by side and the same moved a pixel share",
     TEETH "r2 r4 rgn-copy  1 0 r4 rgn-offset  r2 r4 r5 rgn-and"},
    {"four rectangles down a diagonal: stairs", STAIRS "r2 r4 rgn-copy"},
    {"stairs and the stairs moved across, joined", STAIRS "r2 r4 rgn-copy  3 0 r4 rgn-offset  r2 r4 r5 rgn-or"},
    {"what stairs and the stairs moved down share", STAIRS "r2 r4 rgn-copy  0 3 r4 rgn-offset  r2 r4 r5 rgn-and"},
    {"stairs less the stairs moved", STAIRS "r2 r4 rgn-copy  -2 3 r4 rgn-offset  r2 r4 r5 rgn-diff"},
    {"stairs less a rectangle in the middle of them", STAIRS "8 8 9 9 r0 rect-rgn  r2 r0 r4 rgn-diff"},
    {"what stairs and four side by side share",
     STAIRS "r2 r6 rgn-copy\n" TEETH "r6 r2 r4 rgn-and"},
    {"stairs and four side by side, joined",
     STAIRS "r2 r6 rgn-copy\n" TEETH "r6 r2 r4 rgn-or"},
    {"stairs less four side by side",
     STAIRS "r2 r6 rgn-copy\n" TEETH "r6 r2 r4 rgn-diff"},

    // Results that have more cells than a region is given.
    {"64 squares down a diagonal, joined, are the rectangle around them",
     SQUARES "r1 r3 rgn-copy  10 10 r3 rgn-offset  r1 r3 r4 rgn-or"},
    {"a rectangle less 32 squares is the rectangle", SQUARES "0 0 640 640 r0 rect-rgn  r0 r1 r4 rgn-diff"},
    {"what 16 bars across and 8 down share is the 8", BARS "r3 r6 r4 rgn-and"},
    {""}};

// ---- the pixels

static uint8_t* plane[REGIONS]; // each region's pixels: one byte per pixel of the plane, 1 if the pixel is in the region
static uint8_t* moved;          // a spare plane, which a region is moved into

// Returns a pointer to a pixel of a plane.  A pixel outside the plane is
// a bug in this test, which then exits.
static uint8_t* pixel(uint8_t* p, int x, int y) {
    if (x < FROM || x >= FROM + ACROSS || y < FROM || y >= FROM + ACROSS) {
        fprintf(stderr, "region_test: the pixel at %d, %d is not on the plane\n", x, y);
        exit(EXIT_FAILURE);
    }
    return(p + (size_t)(y - FROM) * ACROSS + (x - FROM));
}

// Sets region r's pixels to a rectangle.
static void rectangle(int x, int y, int w, int h, int r) {
    memset(plane[r], 0, PLANE);
    for(int yy=y; yy < y + h; yy++) {
        for(int xx=x; xx < x + w; xx++) *pixel(plane[r], xx, yy) = 1;
    }
}

// Sets region `to` to the intersection, the union or the difference of
// regions a and b, according to `how`.
static void combined(int a, int b, int to, const char* how) {
    for(size_t idx=0; idx < PLANE; idx++) {
        bool in_a = plane[a][idx], in_b = plane[b][idx];
        plane[to][idx] = !strcmp(how, "rgn-and") ? in_a && in_b :
                         !strcmp(how, "rgn-or") ? in_a || in_b : in_a && !in_b;
    }
}

// Moves region r's pixels by dx, dy.
static void move(int dx, int dy, int r) {
    memset(moved, 0, PLANE);
    for(int y=FROM; y < FROM + ACROSS; y++) {
        for(int x=FROM; x < FROM + ACROSS; x++) {
            if (*pixel(plane[r], x, y)) *pixel(moved, x + dx, y + dy) = 1;
        }
    }
    uint8_t* was = plane[r];
    plane[r] = moved;
    moved = was;
}

// ---- the form of a region's pixels

static int64_t AS_END;          // the value added to a row number to mark the end of a band, read from the machine
static int64_t NEVER;           // the end of the last band, read from the machine
static uint64_t room;           // the most cells a region may have (RGN-CELLS, region.fs)

typedef struct {
    int64_t* cells;             // the region's cells: the count, and then the bands
    int count, cells_room;      // the number of cells, including the count cell, and the allocated size
    bool empty;                 // true if it has no pixels; otherwise x, y, w, h are its bounding rectangle
    int x, y, w, h;
} form;

static form forms[REGIONS];     // the form of each region's pixels
static bool stale[REGIONS];     // true if the pixels have changed since the form was computed

// Makes room in a form for `count` cells.  The allocation at least doubles
// each time it grows.
static void cells_for(form* f, int count) {
    if (count <= f->cells_room) return;
    f->cells_room = count > 2 * f->cells_room ? count : 2 * f->cells_room;
    f->cells = realloc(f->cells, f->cells_room * sizeof(int64_t));
    if (f->cells == NULL) {
        fprintf(stderr, "region_test: there is no room for a region of %d cells\n", count);
        exit(EXIT_FAILURE);
    }
}

// Appends a cell to a form.
static void cell(form* f, int64_t x) {
    cells_for(f, f->count + 1);
    f->cells[f->count++] = x;
}

// Computes the form of region r's pixels.
static void form_of(int r) {
    static int cross[ACROSS + 1], last[ACROSS + 1];
    form* f = &forms[r];
    const uint8_t* p = plane[r];
    int top = INT_MAX, bottom = INT_MIN, left = INT_MAX, right = INT_MIN;
    for(int y=FROM; y < FROM + ACROSS; y++) {
        if (memchr(p + (size_t)(y - FROM) * ACROSS, 1, ACROSS)) {
            if (top == INT_MAX) top = y;
            bottom = y + 1;
        }
    }
    cells_for(f, 1);
    f->count = 1;               // the first cell is the count, which is filled in last
    f->empty = top == INT_MAX;
    if (!f->empty) {
        cell(f, 0);
        cell(f, top + AS_END);
        int last_n = -1;
        for(int y=top; y < bottom; y++) {
            // Find the row's crossings: the x positions where it goes from
            // outside the region to inside, or back.
            const uint8_t* row = p + (size_t)(y - FROM) * ACROSS;
            int n = 0;
            bool was = false;
            for(int x=0; x < ACROSS; x++) {
                if ((bool)row[x] != was) cross[n++] = FROM + x;
                was = row[x];
            }
            if (was) cross[n++] = FROM + ACROSS;
            if (n == last_n && !memcmp(cross, last, n * sizeof(int))) {
                f->cells[f->count - 1] = y + 1 + AS_END;    // the same crossings: extend the band above by one row
                continue;
            }
            cell(f, n);
            for(int idx=0; idx < n; idx++) cell(f, cross[idx]);
            cell(f, y + 1 + AS_END);
            memcpy(last, cross, n * sizeof(int));
            last_n = n;
            if (n && cross[0] < left) left = cross[0];
            if (n && cross[n - 1] > right) right = cross[n - 1];
        }
    }
    cell(f, 0);
    cell(f, NEVER);
    f->cells[0] = f->count - 1;
    f->x = left;
    f->y = top;
    f->w = right - left;
    f->h = bottom - top;
    stale[r] = false;
}

// ---- applying the typed text to the pixels

static int made;                // the region the last operation wrote
static int simplified;          // how many results did not fit
static int near;                // and how many of those have no more cells than a region has room for

// A band of a form is its number of crossings, the crossings, and its end.
// These return the end of the band at an index, and the index of the next.
static int64_t band_end(const form* f, int at) { return(f->cells[at + 1 + f->cells[at]]); }
static int band_after(const form* f, int at) { return(at + 2 + (int)f->cells[at]); }

// Returns true if the machine has room to combine regions a and b into the
// region `made`.  It writes the result a band at a time, and before each
// one it wants room, after the bands it has written, for every crossing of
// the next band of each region (region.fs, bands-fit?).  A band the same as
// the last extends the last, so what it has written is the bands of the
// result as far down as it has got.
static bool fits(const form* a, const form* b, const form* made) {
    if (a->empty || b->empty) return(true);     // the result is a copy, or empty
    int at_a = 1, at_b = 1, last = 1;
    for(;;) {
        if ((uint64_t)(band_after(made, last) + a->cells[at_a] + b->cells[at_b]) >= room - 1) return(false);
        const int64_t end_a = band_end(a, at_a), end_b = band_end(b, at_b), end = end_a < end_b ? end_a : end_b;
        if (end == NEVER) return(true);
        while (band_end(made, last) < end) last = band_after(made, last);
        if (end_a == end) at_a = band_after(a, at_a);
        if (end_b == end) at_b = band_after(b, at_b);
    }
}

// Changes the pixels of `to`, which regions a and b were combined into, to
// what the machine makes of a result that it has no room to make.
static void simpler(int a, int b, int to, const char* how) {
    for(int r=0; r < REGIONS; r++) {
        if (stale[r] && r != to) form_of(r);
    }
    form_of(to);
    const form *fa = &forms[a], *fb = &forms[b];
    if (fits(fa, fb, &forms[to])) return;
    simplified++;
    if ((uint64_t)forms[to].count <= room) near++;
    if (!strcmp(how, "rgn-and")) {
        memcpy(plane[to], plane[b], PLANE);
    } else if (!strcmp(how, "rgn-diff")) {
        memcpy(plane[to], plane[a], PLANE);
    } else {
        int x = fa->x < fb->x ? fa->x : fb->x, y = fa->y < fb->y ? fa->y : fb->y;
        int right = fa->x + fa->w > fb->x + fb->w ? fa->x + fa->w : fb->x + fb->w;
        int bottom = fa->y + fa->h > fb->y + fb->h ? fa->y + fa->h : fb->y + fb->h;
        rectangle(x, y, right - x, bottom - y, to);
    }
}

// Applies typed text to the pixels, one word at a time.  A word is a
// number, a region (r0 to r7), or one of region.fs's words, which takes
// the same arguments here as it does on the machine.
static void pixels_do(const char* typed) {
    int64_t stack[16];
    int sp = 0;
    for(const char* at = typed; ; ) {
        while (isspace((unsigned char)*at)) at++;
        if (!*at) break;
        char word[32];
        size_t len = strcspn(at, " \n");
        if (len >= sizeof(word)) len = sizeof(word) - 1;
        memcpy(word, at, len);
        word[len] = '\0';
        at += len;

        char* end;
        long n = strtol(word, &end, 10);
        int takes = !*end || (word[0] == 'r' && isdigit((unsigned char)word[1]) && !word[2]) ? 0 :
                    !strcmp(word, "rect-rgn") ? 5 :
                    !strcmp(word, "rgn-and") || !strcmp(word, "rgn-or") || !strcmp(word, "rgn-diff") ||
                    !strcmp(word, "rgn-offset") ? 3 :
                    !strcmp(word, "rgn-copy") ? 2 :
                    !strcmp(word, "rgn-none") ? 1 : -1;
        if (takes < 0 || sp < takes || (!takes && sp == 16)) {
            fprintf(stderr, "region_test: %s is typed where it cannot be done to pixels, in:\n%s\n", word, typed);
            exit(EXIT_FAILURE);
        }
        if (!takes) {
            stack[sp++] = *end ? word[1] - '0' : n;
            continue;
        }
        sp -= takes;
        const int64_t* s = stack + sp;
        made = (int)s[takes - 1];
        if (made < 0 || made >= REGIONS) {
            fprintf(stderr, "region_test: %s is done to what is no region, in:\n%s\n", word, typed);
            exit(EXIT_FAILURE);
        }
        if (takes == 5) rectangle((int)s[0], (int)s[1], (int)s[2], (int)s[3], made);
        else if (!strcmp(word, "rgn-offset")) move((int)s[0], (int)s[1], made);
        else if (takes == 3) {
            combined((int)s[0], (int)s[1], made, word);
            simpler((int)s[0], (int)s[1], made, word);
        } else if (takes == 2) memcpy(plane[made], plane[s[0]], PLANE);
        else memset(plane[made], 0, PLANE);
        stale[made] = true;
    }
    for(int r=0; r < REGIONS; r++) {
        if (stale[r]) form_of(r);
    }
}

// ---- the machine

static uint64_t where[REGIONS]; // the address of each region in the machine
static int checks, steps, regions, compared, boxes, failed;

// Starts the machine with eight empty regions, and clears their pixels.
static void regions_start(void) {
    start();
    for(int r=0; r < REGIONS; r++) line("new-rgn constant r%d", r);
    line("r0 r1 r2 r3 r4 r5 r6 r7");
    type();
    if (machine.SP != REGIONS) {
        printf("FAIL the machine did not make its regions.  It said:\n%s\n", said);
        exit(EXIT_FAILURE);
    }
    for(int r=0; r < REGIONS; r++) {
        where[r] = left(REGIONS - 1 - r);
        memset(plane[r], 0, PLANE);
        form_of(r);
    }
}

// Types text at the machine in the state it was left in.  The text has
// already been applied to the pixels.  Every region is then compared with
// the form of its pixels, and the last region made is tested for emptiness
// and for its bounding rectangle.  Returns true if everything matched.
// With `say`, it prints each mismatch.
static bool typed_leaves(const char* label, const char* typed, bool say) {
    const form* f = &forms[made];
    line("%s", typed);
    line("%d r%d rgn-empty?", UNDER, made);
    if (!f->empty) line("r%d rgn-box", made);
    type_more();

    bool right = true;
    for(int r=0; r < REGIONS; r++) {
        const form* want = &forms[r];
        int differ = 0, first = -1;
        if (!in_memory(where[r], want->count)) {
            differ = want->count;
        } else {
            for(int idx=0; idx < want->count; idx++) {
                if (fetch(where[r] + idx) != as_cell(want->cells[idx])) {
                    if (first < 0) first = idx;
                    differ++;
                }
            }
        }
        regions++;
        compared += want->count;
        if (!differ) continue;
        right = false;
        if (!say) continue;
        printf("FAIL %s: r%d is not the form of its pixels: %d cells of %d differ, the first cell %d\n",
               label, r, differ, want->count, first);
        printf("     it should be");
        for(int idx=0; idx < want->count && idx < 48; idx++) printf(" %lld", (long long)want->cells[idx]);
        printf("\n     and it is   ");
        for(int idx=0; idx < want->count && idx < 48; idx++) {
            printf(" %lld", (long long)(fetch(where[r] + idx) << (64 - CELL_BITS)) >> (64 - CELL_BITS));
        }
        printf("\n");
    }

    int64_t leaves[6] = { UNDER, f->empty ? -1 : 0, f->x, f->y, f->w, f->h };
    int count = f->empty ? 2 : 6;
    bool asked = machine.SP == count;
    for(int idx=0; asked && idx < count; idx++) {
        asked = left(count - 1 - idx) == as_cell(leaves[idx]);
    }
    boxes++;
    if (!asked) {
        right = false;
        if (say) {
            printf("FAIL %s: r%d, asked whether it is empty%s, should leave", label, made,
                   f->empty ? "" : " and for the rectangle around it");
            for(int idx=1; idx < count; idx++) printf(" %lld", (long long)leaves[idx]);
            printf(" and left %d cells.  The machine said:\n%s\n", machine.SP, said);
        }
    }
    return(right);
}

// ---- random numbers

static uint64_t seed;
static int below(int n) {       // returns a random number from 0 to n - 1
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return((int)((seed >> 32) % (uint64_t)n));
}
static int between(int low, int high) { return(low + below(high - low)); }
static int grid(int x) { return((x < 0 ? x - 49 : x) / 50 * 50); }      // rounds x down to a multiple of fifty

// Performs one random step: it makes a rectangle, combines two regions,
// moves a region or copies one.  Unions are chosen more often than any
// other operation, so that the regions contain enough for intersections
// and differences to work on.
static const char* step(int n, int* wrong) {
    static const char* how[] = { "rect-rgn", "rect-rgn", "rect-rgn", "rgn-or", "rgn-or", "rgn-or", "rgn-or",
                                 "rgn-or", "rgn-diff", "rgn-diff", "rgn-diff", "rgn-and", "rgn-and",
                                 "rgn-offset", "rgn-copy" };
    static char typed[80];      // the text the step typed, which is returned
    int to = below(REGIONS), a, b;
    do a = below(REGIONS); while (a == to);
    do b = below(REGIONS); while (b == to);
    const char* does = how[below(sizeof(how) / sizeof(how[0]))];
    if (!strcmp(does, "rect-rgn")) {
        int x = between(-40, 800), y = between(-40, 600), w = between(-2, 300), h = between(-2, 200);
        if (below(10) < 3) {            // snap to a grid, so that rectangles share edges and crossings coincide
            x = grid(x), y = grid(y), w = grid(w), h = grid(h);
        }
        snprintf(typed, sizeof(typed), "%d %d %d %d r%d rect-rgn", x, y, w, h, to);
    } else if (!strcmp(does, "rgn-offset")) {
        int dx = between(-60, 60), dy = between(-60, 60);
        const form* f = &forms[to];
        if (!f->empty && (f->x + dx < FROM || f->x + f->w + dx > FROM + ACROSS ||
                          f->y + dy < FROM || f->y + f->h + dy > FROM + ACROSS)) {
            dx = dy = 0;                // the move would leave the plane, so move by 0 instead
        }
        snprintf(typed, sizeof(typed), "%d %d r%d rgn-offset", dx, dy, to);
    } else if (!strcmp(does, "rgn-copy")) {
        snprintf(typed, sizeof(typed), "r%d r%d rgn-copy", a, to);
    } else {
        snprintf(typed, sizeof(typed), "r%d r%d r%d %s", a, b, to, does);
    }
    pixels_do(typed);
    char label[32];
    snprintf(label, sizeof(label), "step %d, %s", n, typed);
    steps++;
    if (!typed_leaves(label, typed, *wrong < 5)) (*wrong)++;
    return(typed);
}

// Joins 32 squares down a diagonal with more, one at a time, until the
// machine has no room.  Each square adds as many cells as the last, so
// `beside` of them first have a second square beside them, which moves the
// cells a union needs in all by one crossing's pair.  With 0, 1 and 2 of
// those, one union needs exactly the most cells there may be and the next
// size needs too many.  Returns the most cells a union was that fitted.
static int filled(int beside) {
    enum { MORE = 20 };         // more squares than fit
    int fitted = 0;
    char typed[160], label[80];
    regions_start();
    pixels_do(SQUARES "r1 r4 rgn-copy");
    bool right = typed_leaves("32 squares", SQUARES "r1 r4 rgn-copy", true);
    const int had = simplified;
    for(int n=0; right && simplified == had && n < MORE; n++) {
        const int at = 640 + 20 * n;
        size_t len = (size_t)snprintf(typed, sizeof typed, "%d %d 9 9 r0 rect-rgn ", at, at);
        if (n < beside) {
            len += (size_t)snprintf(typed + len, sizeof typed - len,
                                    " %d %d 9 9 r2 rect-rgn  r0 r2 r3 rgn-or  r3 r0 rgn-copy ", at + 20, at);
        }
        snprintf(typed + len, sizeof typed - len, " r4 r3 rgn-copy  r3 r0 r4 rgn-or");
        snprintf(label, sizeof label, "square %d more, %d with one beside", n + 1, beside);
        pixels_do(typed);
        right = typed_leaves(label, typed, true);
        if (simplified == had) fitted = forms[4].count;
    }
    checks++;
    if (!right || simplified == had || !fitted) {
        printf("FAIL squares joined until there is no room, %d with one beside\n", beside);
        failed++;
        return(0);
    }
    printf("ok   squares joined until there is no room, %d with one beside: the last that fitted is %d cells\n",
           beside, fitted);
    return(fitted);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s IMAGE.hex FORTH [SEED]\n", argv[0]);
        return(1);
    }
    tables_are(argv[2]);
    int given = argc > 3 ? atoi(argv[3]) : 1;
    seed = 0x9e3779b97f4a7c15ull * (uint64_t)(given + 1);
    if (!seed) seed = 1;        // a zero seed would produce only zeros
    alarm(900);                 // kill the test if the machine never stops

    nucleus_is(argv[1]);
    for(int r=0; r < REGIONS; r++) plane[r] = malloc(PLANE);
    moved = malloc(PLANE);

    // Read from the machine the value that marks the end of a band, and
    // the number of cells it gives a region, which must be enough for the
    // most cells the source lets one have.  A rectangle of one pixel at
    // row 0 has these cells after its count: 0 and its top, which at row 0
    // is AS-END alone; 2 and its two sides; its bottom; and 0 and NEVER.
    // A region starts on an even cell, so of the cells from one region to
    // the next but one, one for each of the two is not a region's.
    start();
    line("new-rgn constant r0  0 0 1 1 r0 rect-rgn  new-rgn drop  r0 new-rgn");
    type();
    uint64_t r0 = machine.SP == 2 ? left(1) : 0;
    if (machine.SP != 2 || !in_memory(r0, 9) || fetch(r0) != 8 || fetch(r0 + 6) != fetch(r0 + 2) + 1) {
        printf("FAIL the machine did not make a rectangle.  It said:\n%s\n", said);
        return(1);
    }
    AS_END = (int64_t)fetch(r0 + 2);
    NEVER = (int64_t)fetch(r0 + 8);
    room = (uint64_t)constant("region.fs", "RGN-CELLS");
    const uint64_t given_cells = (left(0) - r0) / 2 - 1;
    if (given_cells < room) {
        printf("FAIL the machine gives a region %d cells, and one may have %d\n", (int)given_cells, (int)room);
        return(1);
    }

    for(check* test = SAID; strlen(test->label); test++) {
        regions_start();
        pixels_do(test->typed);
        bool right = typed_leaves(test->label, test->typed, true);
        checks++;
        if (!right) failed++;
        printf("%s %s: r%d is %d cells\n", right ? "ok  " : "FAIL", test->label, made, forms[made].count);
    }

    for(int beside=0; beside < 3; beside++) filled(beside);

    // A rectangle is nine cells, including the count.  The steps must
    // produce regions larger than that, or they tested little.
    int wrong = 0, most = 0, more = 0;
    regions_start();
    const int had = simplified, had_near = near;        // of the checks before the steps
    for(int n=0; n < STEPS; n++) {
        step(n, &wrong);
        if (forms[made].count > most) most = forms[made].count;
        if (forms[made].count > 9) more++;
    }
    failed += wrong;
    printf("%s %d steps by chance, each from where the last left the regions: %d not as they should be; "
           "%d made a region that is more than a rectangle, the most cells one was is %d of the %d the "
           "machine gives one, and %d made one it had no room to make, %d of them of no more cells than that\n",
           wrong || !more ? "FAIL" : "ok  ", STEPS, wrong, more, most, (int)room, simplified - had, near - had_near);
    if (!simplified) printf("FAIL no result had more cells than the machine gives a region\n");

    printf("regions, cells of %d bits, seed %d: %d checks and %d steps, %d failed; %d regions and %d cells "
           "compared with the form of their pixels, and %d asked for the rectangle around them\n",
           CELL_BITS, given, checks, steps, failed, regions, compared, boxes);
    return(failed || !compared || !boxes || !more || !simplified);
}
