//
// The places a line goes through, for the tests of the word that draws one
// (forth/shapes.fs) and of the programs that use it.
//
// A line goes from its first place to its second, both included, a step at
// a time: across, down, or both at once.  The steps are those of
// Bresenham's line, and where a step could go either way the two ends are
// not treated alike, so a line between two places the other way round may
// differ by a pixel here and there.  The word that draws a line finds
// where each row of it starts and ends, and nothing of how it does that is
// here.
//

#ifndef HEXAFORTH_LINES_H
#define HEXAFORTH_LINES_H

#include <stdlib.h>

// Calls `at` with each place of the line from x0, y0 to x1, y1, in order.
static void line_places(int x0, int y0, int x1, int y1, void (*at)(int x, int y)) {
    const int dx = abs(x1 - x0), sx = x1 < x0 ? -1 : 1;
    const int dy = -abs(y1 - y0), sy = y1 < y0 ? -1 : 1;
    int err = dx + dy;
    for(int x=x0, y=y0; ; ) {
        at(x, y);
        if (x == x1 && y == y1) return;
        const int e2 = 2 * err;
        if (e2 >= dy) err += dy, x += sx;
        if (e2 <= dx) err += dx, y += sy;
    }
}

#endif //HEXAFORTH_LINES_H
