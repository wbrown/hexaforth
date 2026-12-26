//
// Checks the right end of the desktop's menu bar, pixel by pixel.
//
// At the right end of the bar there is a light for each disk, disk 0's at
// the right edge and each later disk's one light's width further left, and
// left of the lights the status (wm.fs).  A light is an arrow at its left
// edge, if its disk was just used, and a floppy ten pixels in, both two
// pixels down.  They are glyphs of the font spin: the floppy at each of
// four quarter turns, an arrow for a read and an arrow for a write.  The
// status is text in the font sans that ends where the lights begin, in a
// box of a fixed width.  Every other pixel of the box and the lights is
// white, so anything else drawn there is an error.  (A machine once showed
// sixteen lights, and no test noticed.)
//
// The width of a light and the size of the box are read from wm.fs.
//

#ifndef HEXAFORTH_BAR_H
#define HEXAFORTH_BAR_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../vm_constants.h"
#include "tables.h"

enum { ANY_ARROW = -1, NO_ARROW = 0, READ_ARROW = 4, WRITE_ARROW = 5 };
enum { BAR_ROWS = 19, BAR_DOWN = 2, FLOPPY_IN = 10, FLOPPY_TURNS = 4 };

typedef struct {
    font spin, sans;
    int light;                  // the width of a disk's light
    int status;                 // the width of the status's box
} bar_end;

// Reads the bar's fonts and sizes from the source, the first time.
static const bar_end* the_bar(void) {
    static bar_end bar;
    if (!bar.light) {
        int64_t *corner, *box;
        table("wm.fs", "disk-corner", &corner, 2);
        table("wm.fs", "status-size", &box, 2);
        bar = (bar_end){ font_named("spin"), font_named("sans"), (int)corner[0], (int)box[0] };
        free(corner);
        free(box);
    }
    return(&bar);
}

// Returns true if a glyph has ink at a position, counted from the glyph's
// top left corner.
static bool glyph_ink(const font* f, int code, int x, int row) {
    int width, start = glyph_of(f, code, &width);
    return(x >= 0 && x < width && row >= 0 && row < f->rows && strike_pixel(f, start + x, row));
}

// Returns the number of pixels of a light that differ from a floppy at one
// of its turns with an arrow, or with none.
static int light_wrong(int left, int turn, int arrow, bool (*is_black)(int, int)) {
    const bar_end* bar = the_bar();
    int wrong = 0;
    for(int y=0; y < BAR_ROWS; y++) {
        for(int x=0; x < bar->light; x++) {
            bool ink = glyph_ink(&bar->spin, turn, x - FLOPPY_IN, y - BAR_DOWN) ||
                       (arrow != NO_ARROW && glyph_ink(&bar->spin, arrow, x, y - BAR_DOWN));
            wrong += is_black(left + x, y) != ink;
        }
    }
    return(wrong);
}

static int text_wide(const char* text) {
    int wide = 0, width;
    for(; *text; text++) {
        glyph_of(&the_bar()->sans, (unsigned char)*text, &width);
        wide += width;
    }
    return(wide);
}

// Returns the number of pixels of the status's box that differ from the
// status drawn in it and nothing else.
static int status_wrong(const char* status, int disks, bool (*is_black)(int, int)) {
    const bar_end* bar = the_bar();
    int wrong = 0, end = DISP_W - disks * bar->light;
    for(int y=0; y < BAR_ROWS; y++) {
        for(int x=end - bar->status; x < end; x++) {
            bool ink = false;
            int at = end - text_wide(status), width;
            for(const char* c = status; *c; c++, at += width) {
                glyph_of(&bar->sans, (unsigned char)*c, &width);
                ink |= glyph_ink(&bar->sans, (unsigned char)*c, x - at, y - BAR_DOWN);
            }
            wrong += is_black(x, y) != ink;
        }
    }
    return(wrong);
}

// Returns the number of pixels of the bar's end that differ from what it
// must show: the status, and a light for each disk and for no more.  A
// floppy may be at any of its turns.  `arrows` has each disk's arrow, and
// ANY_ARROW accepts either arrow or none.  The number of pixels compared
// is added to `*compared`.
static int bar_end_wrong(const char* status, int disks, const int* arrows, bool (*is_black)(int, int), long* compared) {
    static const int EITHER[] = { NO_ARROW, READ_ARROW, WRITE_ARROW };
    const bar_end* bar = the_bar();
    int wrong = status_wrong(status, disks, is_black);
    for(int d=0; d < disks; d++) {
        int least = bar->light * BAR_ROWS;
        for(int turn=0; turn < FLOPPY_TURNS; turn++) {
            for(int e=0; e < 3; e++) {
                if (arrows[d] != ANY_ARROW && arrows[d] != EITHER[e]) continue;
                int differ = light_wrong(DISP_W - (d + 1) * bar->light, turn, EITHER[e], is_black);
                if (differ < least) least = differ;
            }
        }
        wrong += least;
    }
    *compared += (long)(bar->status + disks * bar->light) * BAR_ROWS;
    return(wrong);
}

#endif //HEXAFORTH_BAR_H
