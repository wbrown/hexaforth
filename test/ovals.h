//
// What an oval is, one pixel at a time, for the tests of the words that
// draw one (forth/shapes.fs) and of the programs that use them.
//
// This is the definition those words are held to, asked of each pixel by
// itself.  The words carry a sum from row to row, and nothing of how they
// do that is here.
//

#ifndef HEXAFORTH_OVALS_H
#define HEXAFORTH_OVALS_H

#include <stdbool.h>
#include <stdint.h>

// Returns true if the pixel x across and y down in a box of w by h pixels
// is in the oval that fills the box.  It is if its centre is inside, or
// on, the ellipse that touches the four sides of the box.  The pixels of
// the box's middle row and column are in it as well, or of its middle two
// where the box has an even number, so an oval always reaches each side of
// its box.
static bool in_oval(int64_t x, int64_t y, int64_t w, int64_t h) {
    if (x < 0 || y < 0 || x >= w || y >= h) return(false);
    // How far the centre is from the middle of the box, in half pixels.
    const int64_t across = 2 * x + 1 - w, down = 2 * y + 1 - h;
    if (across >= -1 && across <= 1) return(true);
    if (down >= -1 && down <= 1) return(true);
    return(across * across * h * h + down * down * w * w <= w * w * h * h);
}

// Returns true if the pixel is one of the oval's outline: it is in the
// oval, and a pixel beside, above or below it is outside.
static bool on_oval(int64_t x, int64_t y, int64_t w, int64_t h) {
    return(in_oval(x, y, w, h) &&
           !(in_oval(x - 1, y, w, h) && in_oval(x + 1, y, w, h) && in_oval(x, y - 1, w, h) && in_oval(x, y + 1, w, h)));
}

#endif //HEXAFORTH_OVALS_H
