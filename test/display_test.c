//
// display_test IMAGE.hex FORTH [SEED]
//
// Tests the drawing words in forth/display.fs, and the ovals, lines and
// polygons in forth/shapes.fs, against the same drawing done one pixel at
// a time.
//
// It is a contrastive test.  The text typed at the machine is also read
// here, a word at a time, and drawn on a model of the screen that has one
// byte per pixel.  In the model a pixel is drawn only if both the clip
// rectangle and the clip region contain it; a fill takes the pattern's bit
// for each pixel and applies the mode; text is each glyph's pixels with
// the style applied; and a copy or a scroll takes each pixel from where it
// was.  The machine draws a cell at a time, with masks and shifts.
// Nothing is built from the model.
//
// FORTH is the directory of the system's source.  The fonts and the
// patterns are tables there (mono.fs, sans.fs, display.fs), written as
// readable source, and the test reads them from there.  It has no glyph
// and no pattern of its own.
//
// The machine is the nucleus on vm.c (nucleus.h).  A check is a label and
// the text to type, starting from a freshly initialized display.  After
// the text is typed, every pixel of the display is read out of the
// machine's memory and compared, and the machine must have left nothing on
// its stack.  The memory that is free must also be where it was: a word
// that takes memory to work in gives it back (himem and hitop,
// forth/machine.fs).
//
// Everything is done twice.  The first time the port in use is the
// display's.  The second time it is a port with a bitmap of its own, as
// big as the display and in memory (bitmap-port), which the same words
// draw in: the pixels compared are that bitmap's, and no cell of the
// display may change.
//
// After the listed checks come random steps, the same every time for a
// given seed.  Each step is typed at the machine in the state the previous
// step left.  The steps are fills, text, copies and scrolls, mixed with
// changes to the origin, the clip rectangle and region, the pattern, the
// mode, the font and the style.  The display is compared after every step.
//
// The ovals are drawn in the model by the definition of an oval (ovals.h),
// asked of each pixel.  Every box of up to OVAL_MOST pixels a side is
// filled and outlined, and random ovals follow, each after a random step
// like those above, so they meet every kind of clip, mode and pattern.
// Random lines and polygons follow in the same way: a line is a pen at
// each place of the line (lines.h), and a pixel is in a polygon by its
// centre (fill_poly(), below).
//
// A shape drawn by chance in white, or outside the clip, changes nothing
// that is seen, and then nothing was compared.  So two random shapes in
// three are drawn to be seen: black, inverting what is there, over a pixel
// that can be drawn (shape_begun(), below).  The test fails if one of
// those changed nothing.
//
// A picture drawn in the source (icons.fs) is also typed at the machine,
// and the bits the machine compiles for it are compared with what the
// source draws (picture_laid(), below).
//
// It prints how many checks and steps it made and how many pixels it
// compared.  It also prints, for each of the four drawing words and each
// kind of shape, how many steps changed something visible.  It fails if
// that number is 0 for any of them, because then that word was not tested.
//

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nucleus.h"
#include "../vm_stopped.h"
#include "lines.h"
#include "ovals.h"
#include "tables.h"

#define W       DISP_W
#define H       DISP_H
#define SCREEN  ((size_t)W * H)
#define STEPS   300             // the number of random steps
#define OVALS   200             // the number of random ovals
#define CORNERS_MOST 12         // the most corners of a polygon
#define STACK_MOST (2 * CORNERS_MOST + 8)       // the most values the model's stack holds
#define POLYS   300             // the number of random polygons
#define LINES   200            // the number of random lines
#define LINE_MOST 7             // a line is drawn to every place this near, in each direction
#define PEN_MOST 6              // with every pen of up to this many pixels
#define ALIGNED 200            // the number of random copies by whole cells
#define OVAL_MOST 30           // every box up to this many pixels a side is drawn as an oval
#define UNDER   12345           // the number pushed under whatever a check leaves

enum { EMPTY = 9999 };          // for a check that leaves no black pixel on any screen

typedef struct {
    const char* label;
    const char* typed;
    int empty;                  // the screen height up to which no pixel is black, or 0
} check;

// Text that sets up a background to draw over, and the two regions most
// of the checks clip to.  rc is a frame.  re is two rectangles that
// overlap at a corner, with a bar removed.
#define GROUND  "p-gray pattern !  0 0 400 200 pat-rect  p-black pattern !\n"
#define FRAME   "40 30 200 100 ra rect-rgn  90 60 80 30 rb rect-rgn  ra rb rc rgn-diff\n"
#define CORNERS "20 20 120 80 ra rect-rgn  100 60 150 90 rb rect-rgn  ra rb rc rgn-or\n" \
                "60 50 200 20 rd rect-rgn  rc rd re rgn-diff\n"

static check SAID[] = {
    // Fills.
    {"a rectangle of black", "10 20 100 50 pat-rect"},
    {"a rectangle of one pixel", "77 33 1 1 pat-rect"},
    {"a rectangle a pixel high, across the whole screen", "0 100 9999 1 pat-rect"},
    {"a rectangle a pixel wide, down the whole screen", "130 0 1 9999 pat-rect"},
    {"a rectangle that starts and ends in one cell", "65 10 30 5 pat-rect"},
    {"a rectangle from the first pixel of a cell to the last of the next", "64 10 128 5 pat-rect"},
    {"a rectangle off the left and the top", "-40 -40 100 60 pat-rect"},
    {"a rectangle off the right and the bottom", "-60 fb-w @ + -30 fb-h @ + 100 60 pat-rect"},
    {"a rectangle that is not on the screen", "-200 -200 100 60 pat-rect", EMPTY},
    {"a rectangle bigger than the screen", "-10 -10 9999 9999 pat-rect"},
    {"a rectangle of gray", "p-gray pattern !  3 5 150 40 pat-rect"},
    {"a rectangle of light gray", "p-ltgray pattern !  3 5 150 40 pat-rect"},
    {"a rectangle of dark gray", "p-dkgray pattern !  3 5 150 40 pat-rect"},
    {"a rectangle of white, over black", "0 0 200 100 pat-rect  p-white pattern !  30 20 90 40 pat-rect"},
    {"gray over gray: the pattern is where the screen has it", GROUND "p-gray pattern !  33 17 90 40 pat-rect"},
    {"black, or-mode, over gray", GROUND "or-mode  30 20 90 40 pat-rect"},
    {"dark gray, or-mode, over gray", GROUND "or-mode  p-dkgray pattern !  30 20 90 40 pat-rect"},
    {"black, xor-mode, over gray", GROUND "xor-mode  30 20 90 40 pat-rect"},
    {"light gray, xor-mode, over gray", GROUND "xor-mode  p-ltgray pattern !  30 20 90 40 pat-rect"},
    {"black, bic-mode, over gray", GROUND "bic-mode  30 20 90 40 pat-rect"},
    {"dark gray, bic-mode, over gray", GROUND "bic-mode  p-dkgray pattern !  30 20 90 40 pat-rect"},
    {"copy-mode again, after another", GROUND "xor-mode copy-mode  p-ltgray pattern !  30 20 90 40 pat-rect"},

    // Ovals.
    {"an oval", "10 20 101 51 fill-oval"},
    {"an oval of an even number of pixels each way", "10 20 100 50 fill-oval"},
    {"an oval as wide and as high as the screen", "0 0 fb-w @ fb-h @ fill-oval"},
    {"an oval bigger than the screen", "-100 -80 700 500 fill-oval"},
    {"an oval's outline", "10 20 101 51 frame-oval"},
    {"the outline of an oval as wide and as high as the screen", "0 0 fb-w @ fb-h @ frame-oval"},
    {"flat ovals, filled and outlined", "10 20 400 6 fill-oval  10 40 400 2 frame-oval  10 60 401 9 frame-oval"},
    {"tall ovals, filled and outlined", "10 10 6 300 fill-oval  40 10 2 300 frame-oval  60 10 9 301 frame-oval"},
    {"ovals of one pixel, one row and one column", "10 10 1 1 fill-oval  20 10 1 1 frame-oval\n"
     "10 20 50 1 fill-oval  10 30 50 1 frame-oval  80 10 1 50 fill-oval  90 10 1 50 frame-oval"},
    {"ovals of nothing", "10 10 0 50 fill-oval  10 10 50 0 frame-oval  10 10 -5 20 fill-oval  10 10 20 -5 frame-oval", EMPTY},
    {"an oval of gray", "p-gray pattern !  33 17 150 90 fill-oval"},
    {"an oval, xor-mode, over gray: no pixel is drawn twice", GROUND "xor-mode  30 20 121 77 fill-oval"},
    {"an outline, xor-mode, over gray: no pixel is drawn twice", GROUND
     "xor-mode  30 20 121 77 frame-oval  200 20 30 90 frame-oval  240 20 90 7 frame-oval"},
    {"an oval in a port that starts elsewhere, cut by the clip rectangle",
     "100 50 origin!  20 15 100 60 clip!  10 10 90 80 fill-oval  0 0 140 70 frame-oval"},
    {"an oval clipped to a frame", FRAME "rc rgn-clip!  30 20 220 120 fill-oval"},
    {"an outline clipped to what is not a frame", CORNERS "re rgn-clip!  25 25 200 110 frame-oval"},

    // Lines.
    {"a shallow line, a steep one and a diagonal", "10 10 210 50 1 line  10 60 50 260 1 line  60 60 200 200 1 line"},
    {"level and upright lines, each way", "10 10 200 10 1 line  200 20 10 20 5 line  10 30 10 200 1 line  30 200 30 30 7 line"},
    {"lines of a thick pen, down and up, to the right and to the left",
     "20 20 220 70 4 line  240 20 200 120 9 line  20 200 220 150 12 line  300 200 260 90 3 line"},
    {"a line of one place, with a pen of one pixel and a thick one", "10 10 10 10 1 line  20 20 20 20 12 line"},
    {"a line of a pen of nothing", "10 10 50 50 0 line  10 10 50 50 -3 line", EMPTY},
    {"a thick line, xor-mode, over gray: no pixel is drawn twice", GROUND
     "xor-mode  30 20 230 90 8 line  260 20 230 150 5 line  30 120 150 121 1 line"},
    {"a line of light gray", "p-ltgray pattern !  20 20 200 90 12 line"},
    {"a line off the screen's corners", "-50 -40 9 fb-w @ + 20 fb-h @ + 6 line"},
    {"a line in a port that starts elsewhere, cut by the clip rectangle",
     "100 50 origin!  20 15 100 60 clip!  0 0 140 90 6 line  140 0 0 80 1 line"},
    {"a line clipped to what is not a frame", CORNERS "re rgn-clip!  10 10 300 160 9 line"},
    // A line takes no memory, so one many times as long as the screen is
    // drawn as a short one is.
    {"lines from far above the screen to far below it, steep and thick",
     "10 -8000 300 8000 3 line  400 8000 20 -8000 1 line  200 -8000 210 8000 12 line"},
    {"shallow lines from far to the left of the screen to far to its right",
     "-8000 10 8000 300 1 line  8000 20 -8000 200 5 line"},
    {"a line that ends above the screen, and one that starts below it", "10 -8000 300 -20 4 line  10 8000 300 400 4 line", 400},
    {"a long line cut by the clip rectangle", "100 50 200 100 clip!  10 -8000 300 8000 6 line  -8000 100 8000 110 2 line"},

    // Polygons.
    {"a triangle, its corners given one way round and the other",
     "10 10 120 40 50 130 3 poly  210 10 250 130 320 40 3 poly"},
    {"a polygon that is a rectangle", "10 20 110 20 110 70 10 70 4 poly"},
    {"a triangle that starts at each of its corners",
     "10 10 60 30 20 80 3 poly  160 30 120 80 110 10 3 poly  220 80 210 10 260 30 3 poly"},
    {"a triangle with a level top, and one with a level bottom", "10 10 110 10 40 90 3 poly  150 90 250 90 190 10 3 poly"},
    {"a diamond, whose sides turn in the same row", "100 10 180 90 100 170 20 90 4 poly"},
    {"a polygon of eight corners", "60 10 110 10 150 50 150 90 110 130 60 130 20 90 20 50 8 poly"},
    {"corners along an edge, and one given twice", "10 10 60 10 110 10 110 60 110 110 60 60 6 poly  200 10 200 10 260 40 210 90 4 poly"},
    {"triangles that share edges, xor-mode: no pixel is in two, and none is in neither",
     "xor-mode  100 100 20 30 170 10 3 poly  100 100 170 10 230 120 3 poly\n"
     "100 100 230 120 90 190 3 poly  100 100 90 190 20 30 3 poly"},
    {"long thin triangles", "10 10 400 14 200 13 3 poly  10 40 14 300 12 150 3 poly  30 40 400 300 31 42 3 poly"},
    {"polygons of no height and of no width", "10 10 100 10 50 10 3 poly  10 20 10 90 10 50 3 poly  40 40 1 poly  50 50 90 90 2 poly", EMPTY},
    {"a triangle of gray, over gray, or-mode", GROUND "or-mode  p-dkgray pattern !  30 20 200 60 80 150 3 poly"},
    {"a polygon off every side of the screen", "-60 -40 700 -50 900 500 -80 600 4 poly"},
    // A polygon takes the same memory whatever its height.
    {"a polygon many times as high as the screen", "100 -8000 400 100 250 8000 3 poly"},
    {"a polygon that is all above the screen, and one all below it", "10 -8000 300 -700 200 -10 3 poly  10 8000 300 700 200 400 3 poly", 400},
    {"a polygon many times as high as the clip rectangle", "100 50 200 100 clip!  -500 -8000 600 20 900 8000 100 7000 4 poly"},
    {"a polygon with an edge that goes left nearly as far as it goes down, both many times the screen",
     "8000 -8000 -7500 8000 8000 8000 3 poly"},

    // The limits of a shape (shapes.fs): at each it is drawn, and one
    // past each it is not.
    {"lines to the last places of the space, each way",
     "10 10 8191 300 2 line  300 20 -8192 200 1 line  20 30 100 8191 3 line  40 300 200 -8192 1 line"},
    {"lines to a place past the space are not drawn",
     "10 10 8192 300 2 line  300 20 -8193 200 1 line  20 30 100 8192 3 line  40 300 200 -8193 1 line", EMPTY},
    {"a line from a place past the space is not drawn", "8192 10 20 300 2 line  30 -8193 200 40 1 line", EMPTY},
    {"a pen of the most pixels", "-1900 -1900 -1880 -1890 2048 line"},
    {"a pen of one more is not drawn", "-1900 -1900 -1880 -1890 2049 line", EMPTY},
    {"ovals of the most pixels each way", "-1550 -1550 2048 2048 fill-oval  420 -1900 30 2048 frame-oval  -1900 260 2048 70 frame-oval"},
    {"an oval of one more is not drawn", "-1550 -1550 2049 2048 fill-oval  -1550 -1550 2048 2049 fill-oval  420 -1900 30 2049 frame-oval", EMPTY},
    {"an oval whose box starts past the space is not drawn", "-8193 10 100 100 fill-oval  10 8192 100 100 frame-oval", EMPTY},
    // The limits cells of 16 bits have for an oval: a wider machine draws
    // every one of these.
    {"flat ovals: the widest that cells of 16 bits draw 4 rows high and 66, one wider than each, and the widest of all, 67 high",
     "-200 10 662 4 fill-oval  -200 30 663 4 fill-oval  -1700 50 2046 66 frame-oval\n"
     "-1700 130 2047 66 frame-oval  -1700 210 2048 67 frame-oval"},
    {"tall ovals whose sides do not reduce, and one whose sides are as 1 to 2",
     "10 -200 295 545 fill-oval  -150 -250 295 546 fill-oval\n"
     "-100 -250 543 546 frame-oval  320 -250 273 546 frame-oval"},
    {"a tall oval whose sides are as 5 to 4, and a circle of the most pixels", "-400 -300 1000 800 frame-oval  -1500 -1500 2048 2048 fill-oval"},
    {"a polygon with corners at the last places of the space", "-8192 -8192 8191 8191 -8192 8191 3 poly"},
    {"a polygon with a corner past the space is not drawn",
     "-8193 -8192 8191 8191 -8192 8191 3 poly  -8192 -8192 8191 8192 -8192 8191 3 poly", EMPTY},
    {"a polygon in a port that starts elsewhere, cut by the clip rectangle",
     "100 50 origin!  20 15 100 60 clip!  0 0 140 20 90 110 3 poly"},
    {"a polygon clipped to what is not a frame", CORNERS "re rgn-clip!  10 10 300 60 120 170 3 poly"},

    // The origin and the clip rectangle.
    {"a rectangle in a port that starts elsewhere", "100 50 origin!  10 20 100 50 pat-rect"},
    {"a rectangle in a port that starts off the screen", "-30 -20 origin!  10 10 100 50 pat-rect"},
    {"a rectangle cut by the clip rectangle", "50 40 100 60 clip!  10 20 300 200 pat-rect"},
    {"a rectangle outside the clip rectangle", "50 40 100 60 clip!  200 20 30 20 pat-rect", EMPTY},
    {"a clip rectangle off the screen's edges", "-20 -20 9999 9999 clip!  -40 -40 100 60 pat-rect"},
    {"the clip rectangle is in the port", "100 50 origin!  10 10 60 40 clip!  0 0 300 200 pat-rect"},
    {"a clip rectangle made smaller", "50 40 100 60 clip!  70 20 200 50 clip-to  0 0 9999 9999 pat-rect"},
    {"a clip rectangle made nothing", "50 40 100 60 clip!  300 20 20 20 clip-to  0 0 9999 9999 pat-rect", EMPTY},
    {"no clip rectangle again", "50 40 100 60 clip!  noclip  10 20 300 200 pat-rect"},

    // The clip region.
    {"a rectangle clipped to a frame", FRAME "rc rgn-clip!  0 0 9999 9999 pat-rect"},
    {"gray clipped to a frame", FRAME "rc rgn-clip!  p-gray pattern !  10 40 300 60 pat-rect"},
    {"xor-mode clipped to a frame, over gray", GROUND FRAME "rc rgn-clip!  xor-mode  10 40 300 60 pat-rect"},
    {"a region and a clip rectangle", FRAME "rc rgn-clip!  60 20 100 80 clip!  0 0 9999 9999 pat-rect"},
    {"a region, in a port that starts elsewhere: a region is on the screen",
     FRAME "rc rgn-clip!  30 30 origin!  0 0 150 60 pat-rect"},
    {"a rectangle clipped to what is not a frame", CORNERS "re rgn-clip!  0 0 9999 9999 pat-rect"},
    {"a region that is a rectangle", "40 30 200 100 ra rect-rgn  ra rgn-clip!  0 0 9999 9999 pat-rect"},
    {"a region of nothing", "rb rgn-clip!  0 0 9999 9999 pat-rect", EMPTY},
    {"a region partly off the screen", "-50 -50 200 100 ra rect-rgn  ra rgn-clip!  0 0 9999 9999 pat-rect"},
    {"no region again", FRAME "rc rgn-clip!  0 rgn-clip!  10 20 300 200 pat-rect"},
    {"no clip is no region either", FRAME "rc rgn-clip!  noclip  10 20 300 200 pat-rect"},

    // Text.
    {"text", "t\" Hexaforth\" 20 30 draw-chars"},
    {"text in sans", "sans font !  t\" Hexaforth, and more\" 20 30 draw-chars"},
    {"every character, in mono",
     "t\"  !\" 8 8 draw-chars  34 0 ch tb 1 100 8 draw-chars\n"
     "t\" #$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNO\" 8 30 draw-chars\n"
     "t\" PQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\" 8 50 draw-chars"},
    {"every character, in sans",
     "sans font !  t\"  !\" 8 8 draw-chars  34 0 ch tb 1 100 8 draw-chars\n"
     "t\" #$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNO\" 8 30 draw-chars\n"
     "t\" PQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\" 8 50 draw-chars"},
    {"a character that is not in the font is drawn as a space", "7 0 ch 200 1 ch tb 2 20 30 draw-chars", EMPTY},
    {"text of no characters", "tb 0 20 30 draw-chars", EMPTY},
    {"text that starts in the middle of a cell", "t\" Hexaforth\" 61 30 draw-chars"},
    {"bold text", "-1 bold !  t\" Hexaforth\" 20 30 draw-chars"},
    {"italic text", "-1 italic !  t\" Hexaforth\" 20 30 draw-chars"},
    {"inverse text", "-1 inverse !  t\" Hexaforth\" 20 30 draw-chars"},
    {"bold italic inverse text, in sans",
     "sans font !  -1 bold !  -1 italic !  -1 inverse !  t\" Hexaforth\" 20 30 draw-chars"},
    {"plain text again", "-1 bold !  -1 italic !  0 bold !  0 italic !  t\" Hexaforth\" 20 30 draw-chars"},
    {"text over gray: its white is drawn too", GROUND "t\" Hexaforth\" 20 30 draw-chars"},
    {"text that only adds its black, over gray", GROUND "-1 text-or !  t\" Hexaforth\" 20 30 draw-chars"},
    {"inverse text that only adds its black is drawn whole", GROUND
     "-1 text-or !  -1 inverse !  t\" Hexaforth\" 20 30 draw-chars"},
    {"text is not drawn through the mode", GROUND "xor-mode  t\" Hexaforth\" 20 30 draw-chars"},
    {"text off the top", "t\" Hexaforth\" 20 -7 draw-chars"},
    {"text off the bottom", "t\" Hexaforth\" 20 -9 fb-h @ + draw-chars"},
    {"text off the right: the character that is cut is drawn", "t\" Hexaforth\" -43 fb-w @ + 30 draw-chars"},
    {"text off the left: the character that is cut is not drawn", "t\" Hexaforth\" -13 30 draw-chars"},
    {"text cut by the clip rectangle", "30 34 50 6 clip!  t\" Hexaforth\" 20 30 draw-chars"},
    {"text in a port that starts elsewhere", "100 50 origin!  t\" Hexaforth\" 20 30 draw-chars"},
    {"text clipped to a frame", FRAME "rc rgn-clip!  sans font !  t\" Hexaforth, and more of it\" 30 55 draw-chars"},
    {"bold text clipped to what is not a frame", CORNERS "re rgn-clip!  -1 bold !  t\" Hexaforth and more\" 30 44 draw-chars"},

    // Copies.
#define PICTURE GROUND "sans font !  t\" Hexaforth\" 20 30 draw-chars  60 70 40 9 pat-rect\n"
    {"a copy to elsewhere", PICTURE "screen 10 20 420 30 100 70 copy-bits"},
    {"a copy of one pixel", PICTURE "screen 62 71 500 300 1 1 copy-bits"},
    {"a copy to the right, over itself", PICTURE "screen 10 20 17 20 100 70 copy-bits"},
    {"a copy to the left, over itself", PICTURE "screen 10 20 3 20 100 70 copy-bits"},
    {"a copy down, over itself", PICTURE "screen 10 20 10 25 100 70 copy-bits"},
    {"a copy up, over itself", PICTURE "screen 10 20 10 15 100 70 copy-bits"},
    {"a copy down and to the right, over itself", PICTURE "screen 10 20 13 22 100 70 copy-bits"},
    {"a copy up and to the left by a whole cell", PICTURE "screen 74 20 10 12 100 70 copy-bits"},
    // A copy by whole cells is made straight across, the ends of the rows
    // apart from their whole cells, and it reads what it also writes.
    {"a copy to the right by whole cells, over itself", PICTURE "screen 23 20 87 20 201 70 copy-bits"},
    {"a copy to the left by whole cells, over itself", PICTURE "screen 87 20 23 20 201 70 copy-bits"},
    {"a copy down and to the right by whole cells, over itself", PICTURE "screen 23 20 87 27 201 70 copy-bits"},
    {"a copy down and to the left by whole cells, over itself", PICTURE "screen 87 20 23 27 201 70 copy-bits"},
    {"a copy up and to the right by whole cells, over itself", PICTURE "screen 23 20 87 13 201 70 copy-bits"},
    {"a copy up and to the left by whole cells, over itself", PICTURE "screen 87 20 23 13 201 70 copy-bits"},
    {"a copy down and to the right, of whole cells only", PICTURE "screen 0 20 64 27 256 70 copy-bits"},
    {"a copy up and to the left, of whole cells only", PICTURE "screen 64 20 0 13 256 70 copy-bits"},
    {"a copy onto itself", PICTURE "screen 10 20 10 20 100 70 copy-bits"},
    {"a copy to off the left and the top", PICTURE "screen 10 20 -30 -20 100 70 copy-bits"},
    {"a copy to off the right and the bottom",
     PICTURE "screen 10 20 -50 fb-w @ + -40 fb-h @ + 100 70 copy-bits"},
    {"a copy, or-mode", PICTURE "or-mode  screen 10 20 60 40 100 70 copy-bits"},
    {"a copy, xor-mode", PICTURE "xor-mode  screen 10 20 60 40 100 70 copy-bits"},
    {"a copy, bic-mode", PICTURE "bic-mode  screen 10 20 60 40 100 70 copy-bits"},
    {"a copy cut by the clip rectangle", PICTURE "430 40 60 30 clip!  screen 10 20 420 30 100 70 copy-bits"},
    {"a copy in a port that starts elsewhere", PICTURE "5 7 origin!  screen 5 13 415 23 100 70 copy-bits"},
    {"a copy clipped to a frame", PICTURE FRAME "rc rgn-clip!  screen 10 20 60 40 100 70 copy-bits"},

    // Scrolls.
    {"a scroll up by a line", PICTURE "0 0 300 150 0 -16 scroll-rect"},
    {"a scroll down by a line", PICTURE "0 0 300 150 0 16 scroll-rect"},
    {"a scroll to the right", PICTURE "0 0 300 150 8 0 scroll-rect"},
    {"a scroll to the left", PICTURE "0 0 300 150 -3 0 scroll-rect"},
    {"a scroll up and to the right", PICTURE "0 0 300 150 5 -7 scroll-rect"},
    {"a scroll of part of the picture", PICTURE "30 25 100 60 0 -16 scroll-rect"},
    {"a scroll by more than the rectangle is", PICTURE "30 25 100 60 0 -80 scroll-rect"},
    {"a scroll by nothing", PICTURE "30 25 100 60 0 0 scroll-rect"},
    {"a scroll cut by the clip rectangle", PICTURE "40 30 80 40 clip!  0 0 300 150 0 -16 scroll-rect"},
    {"a scroll in a port that starts elsewhere", PICTURE "5 7 origin!  0 0 300 150 0 -16 scroll-rect"},
    {"a scroll clipped to a frame", PICTURE FRAME "rc rgn-clip!  0 0 300 150 0 -16 scroll-rect"},
    {"a scroll clipped to what is not a frame", PICTURE CORNERS "re rgn-clip!  0 0 300 150 5 -7 scroll-rect"},
    {"a scroll leaves the pattern white and the mode a copy",
     PICTURE "xor-mode  0 0 300 150 0 -16 scroll-rect  200 100 150 80 pat-rect"},
    {""}};

// ---- the system's patterns and fonts, read from its source (tables.h)

#define THERE(names) ((int)(sizeof(names) / sizeof((names)[0])) - 1)    // the number of entries in a list, not counting its NULL terminator
static const char* PATTERNS[] = { "p-white", "p-black", "p-gray", "p-ltgray", "p-dkgray", NULL };
static pattern patterns[THERE(PATTERNS)];
static const char* FONTS[] = { "mono", "sans", NULL };
static font fonts[THERE(FONTS)];

static void tables(const char* dir) {
    tables_are(dir);
    for(int n=0; PATTERNS[n]; n++) patterns[n] = pattern_named("display.fs", PATTERNS[n]);
    for(int n=0; FONTS[n]; n++) fonts[n] = font_named(FONTS[n]);
}

// ---- the model of the screen, one pixel at a time

#define REGIONS 5               // ra to re
static uint8_t* px;             // the screen: one byte per pixel, 1 for black
static uint8_t* before;         // a copy of the screen, for operations that read pixels from it
static uint8_t* rgn[REGIONS];   // each region's pixels on the screen: 1 if the pixel is in the region
static int clip_x0, clip_y0, clip_x1, clip_y1;  // the clip rectangle, in screen coordinates
static int clip_rgn;            // the index of the clip region, or -1 for none
static int ox, oy;              // the port's origin on the screen
static int filled, mode, type_face;     // the current pattern, mode and font, each as an index
static bool bold, italic, inverse, text_or;
static char text[64];           // the model of the text buffer, tb

enum { COPY, OR, XOR, BIC };

static void screen_start(void) {
    memset(px, 0, SCREEN);
    for(int r=0; r < REGIONS; r++) memset(rgn[r], 0, SCREEN);
    clip_x0 = clip_y0 = 0, clip_x1 = W, clip_y1 = H;
    clip_rgn = -1;
    ox = oy = 0;
    filled = 1, mode = COPY, type_face = 0;         // the defaults: black, copy mode, plain text in mono
    bold = italic = inverse = text_or = false;
    memset(text, 0, sizeof(text));
}

static bool on_screen(int x, int y) { return(x >= 0 && x < W && y >= 0 && y < H); }

// Returns true if a pixel can be drawn: the clip rectangle and the clip
// region both contain it.
static bool visible(int x, int y) {
    return(x >= clip_x0 && x < clip_x1 && y >= clip_y0 && y < clip_y1 &&
           (clip_rgn < 0 || rgn[clip_rgn][(size_t)y * W + x]));
}

// Returns the pixel that results from drawing `is` over `was` in a mode.
static int through(int how, int was, int is) {
    return(how == COPY ? is : how == OR ? was | is : how == XOR ? was ^ is : was & !is);
}

static int low(int a, int b) { return(a < b ? a : b); }
static int high(int a, int b) { return(a > b ? a : b); }

// The limits of a shape, from the source that sets them (shapes.fs): one
// with a place further out than the farthest, or with a box or a pen of
// more pixels than the most, is not drawn.
static bool outside(long x, long y) {
    static long far;
    if (!far) far = (long)constant("shapes.fs", "FARTHEST");
    return(x < -far || x >= far || y < -far || y >= far);
}
static bool too_many(long pixels) {
    static long most;
    if (!most) most = (long)constant("shapes.fs", "BOX-MOST");
    return(pixels > most);
}

// A machine with 16-bit cells works an oval over EXACT-MOST pixels high
// from a ratio near that of its sides, in terms that fit a cell
// (shapes.fs).  If that ratio is the sides' own, which it is when the
// height of their ratio in its lowest terms fits, the oval is exact.  If
// not, a row may be one pixel out at each end.  `loose` marks the pixels
// that the ovals drawn since the last comparison may differ at, and
// `nearly` counts the pixels that did.
static uint8_t* loose;
static long nearly;
static bool own_ratio(long w, long h) {
    static long exact;
    if (!exact) exact = (long)constant("shapes.fs", "EXACT-MOST");
    long a = w, b = h;
    while (b) { const long t = a % b; a = b; b = t; }
    return(h / a <= exact);
}
static bool may_be_out(long w, long h) {
    static long exact;
    if (!exact) exact = (long)constant("shapes.fs", "EXACT-MOST");
    return(CELL_BITS < 32 && h > exact && !own_ratio(w, h));
}

// The limits a machine with 16-bit cells has for an oval besides
// (shapes.fs): a box under FLAT-ROWS high is drawn only if it is no wider
// than the table flat-most has for its height.
static bool beyond(long w, long h) {
    static long rows;
    static int64_t* flat;
    if (!rows) {
        rows = (long)constant("shapes.fs", "FLAT-ROWS");
        table("shapes.fs", "flat-most", &flat, (int)rows);
    }
    if (CELL_BITS >= 32 || w < 1 || h < 1 || h >= rows) return(false);
    return(w > flat[h]);
}

// Returns true for the two pixels at an end of a row of an oval: the last
// that is in the oval and the first that is outside it.
static bool row_end(int64_t x, int64_t y, int64_t w, int64_t h) {
    const bool in = in_oval(x, y, w, h);
    return(in != in_oval(x - 1, y, w, h) || in != in_oval(x + 1, y, w, h));
}

// Fills a rectangle with the current pattern, through the current mode.
static void pat_rect(int x, int y, int w, int h) {
    x += ox, y += oy;
    for(int yy=high(y, 0); yy < low(y + h, H); yy++) {
        for(int xx=high(x, 0); xx < low(x + w, W); xx++) {
            if (!visible(xx, yy)) continue;
            int is = pattern_pixel(&patterns[filled], xx, yy);
            uint8_t* p = px + (size_t)yy * W + xx;
            *p = through(mode, *p, is);
        }
    }
}

// Draws the pixels of a box that `in` says are in a shape, with the
// current pattern, through the current mode.
static void shape(bool (*in)(int64_t, int64_t, int64_t, int64_t), int x, int y, int w, int h) {
    if (outside(x, y) || too_many(w) || too_many(h) || beyond(w, h)) return;
    x += ox, y += oy;
    for(int yy=high(y, 0); yy < low(y + h, H); yy++) {
        for(int xx=high(x, 0); xx < low(x + w, W); xx++) {
            if (!visible(xx, yy) || !in(xx - x, yy - y, w, h)) continue;
            uint8_t* p = px + (size_t)yy * W + xx;
            *p = through(mode, *p, pattern_pixel(&patterns[filled], xx, yy));
        }
    }
    if (w < 1 || h < 1 || !may_be_out(w, h)) return;
    // The ends of its rows may be a pixel out.  An outline is of the pixels
    // with one outside beside, above or below, so the pixels beside, above
    // and below a row's end may be out with it.
    for(int yy=high(y - 1, 0); yy < low(y + h + 1, H); yy++) {
        for(int xx=high(x - 1, 0); xx < low(x + w + 1, W); xx++) {
            const int64_t bx = xx - x, by = yy - y;
            bool out = row_end(bx, by, w, h);
            if (in == on_oval) {
                out = out || row_end(bx - 1, by, w, h) || row_end(bx + 1, by, w, h) ||
                      row_end(bx, by - 1, w, h) || row_end(bx, by + 1, w, h);
            }
            if (out && visible(xx, yy)) loose[(size_t)yy * W + xx] = 1;
        }
    }
}

// Marks in `before` the pixels a pen of `pen` by `pen` pixels covers with
// its top left at x, y.
static int pen;
static void pen_at(int x, int y) {
    for(int yy=high(y, 0); yy < low(y + pen, H); yy++) {
        for(int xx=high(x, 0); xx < low(x + pen, W); xx++) before[(size_t)yy * W + xx] = 1;
    }
}

// Draws a line with a pen of w by w pixels: every pixel that the pen
// covers at some place of the line (lines.h), once.
static void draw_line(int x0, int y0, int x1, int y1, int w) {
    if (outside(x0, y0) || outside(x1, y1) || too_many(w)) return;
    pen = w;
    memset(before, 0, SCREEN);      // the pixels covered
    line_places(x0 + ox, y0 + oy, x1 + ox, y1 + oy, pen_at);
    for(int yy=0; yy < H; yy++) {
        for(int xx=0; xx < W; xx++) {
            uint8_t* p = px + (size_t)yy * W + xx;
            if (before[(size_t)yy * W + xx] && visible(xx, yy)) *p = through(mode, *p, pattern_pixel(&patterns[filled], xx, yy));
        }
    }
}

// Fills a polygon of n corners, which are places between pixels.  A pixel
// is in it if the edges that cross the row of its centre, at the centre or
// to the left of it, are an odd number.  So a centre that is on an edge
// belongs to the polygon on the right of the edge.
static void fill_poly(const long* corners, int n) {
    for(int k=0; k < n; k++) {
        if (outside(corners[2 * k], corners[2 * k + 1])) return;
    }
    for(int y=0; y < H; y++) {
        for(int x=0; x < W; x++) {
            if (!visible(x, y)) continue;
            const long cx = 2 * (x - ox) + 1, cy = 2 * (y - oy) + 1;    // the centre, in halves of a pixel
            bool in = false;
            for(int k=0; k < n; k++) {
                const long *a = corners + 2 * k, *b = corners + 2 * ((k + 1) % n);
                if (a[1] > b[1]) { const long* c = a; a = b, b = c; }
                if (cy < 2 * a[1] || cy > 2 * b[1]) continue;           // cy is odd, so it is at neither end
                if ((cx - 2 * a[0]) * (b[1] - a[1]) >= (b[0] - a[0]) * (cy - 2 * a[1])) in = !in;
            }
            if (!in) continue;
            uint8_t* p = px + (size_t)y * W + x;
            *p = through(mode, *p, pattern_pixel(&patterns[filled], x, y));
        }
    }
}

// Draws text: each character's glyph, or the space's glyph for a character
// the font lacks.  A character is skipped if it lies entirely left of the
// clip rectangle, if it starts left of the screen, or if it starts at or
// past the right edge of the clip rectangle.  In italic, the top half of a
// glyph is shifted one pixel right.  In bold, a pixel is black if the
// glyph is black there or one pixel to the left.  In inverse, the glyph's
// black and white are swapped.  Text overwrites what is under it, except
// that with text-or set and inverse off, only its black pixels are added.
static void draw_text(const char* chars, int count, int x, int y) {
    const font* f = &fonts[type_face];
    int pen = x + ox;
    y += oy;
    for(int n=0; n < count; n++) {
        int width, start = glyph_of(f, (unsigned char)chars[n], &width);
        if (!(pen + width <= clip_x0 || pen < 0 || pen >= clip_x1)) {
            for(int row=0; row < f->rows; row++) {
                for(int k=0; k < width; k++) {
                    int from = italic && row < f->rows / 2 ? k - 1 : k;     // the glyph column drawn at this position
                    bool is = from >= 0 && strike_pixel(f, start + from, row);
                    if (bold && from >= 1 && strike_pixel(f, start + from - 1, row)) is = true;
                    if (inverse) is = !is;
                    if (!visible(pen + k, y + row)) continue;
                    uint8_t* p = px + (size_t)(y + row) * W + pen + k;
                    *p = text_or && !inverse ? *p | is : is;
                }
            }
        }
        pen += width;
    }
}

// Copies a rectangle of the screen to another position, through the
// current mode.
static void copy_bits(int sx, int sy, int dx, int dy, int w, int h) {
    sx += ox, sy += oy, dx += ox, dy += oy;
    if (w > 0 && h > 0 && (!on_screen(sx, sy) || !on_screen(sx + w - 1, sy + h - 1))) {
        fprintf(stderr, "display_test: a copy is from what is not on the screen\n");
        exit(EXIT_FAILURE);
    }
    memcpy(before, px, SCREEN);
    for(int j=0; j < h; j++) {
        for(int i=0; i < w; i++) {
            if (!visible(dx + i, dy + j)) continue;
            uint8_t* p = px + (size_t)(dy + j) * W + dx + i;
            *p = through(mode, *p, before[(size_t)(sy + j) * W + sx + i]);
        }
    }
}

// Scrolls a rectangle.  A pixel moves to a position if both that position
// and the position it comes from can be drawn and are inside the
// rectangle.  A position that can be drawn and has no pixel moving into it
// becomes white.  The scroll leaves the pattern white and the mode copy.
static int sc_x, sc_y, sc_w, sc_h;
static bool moves(int x, int y) {
    return(x >= sc_x && x < sc_x + sc_w && y >= sc_y && y < sc_y + sc_h && on_screen(x, y) && visible(x, y));
}
static void scroll_rect(int x, int y, int w, int h, int dx, int dy) {
    sc_x = x + ox, sc_y = y + oy, sc_w = w, sc_h = h;
    memcpy(before, px, SCREEN);
    for(int j=high(sc_y, 0); j < low(sc_y + h, H); j++) {
        for(int i=high(sc_x, 0); i < low(sc_x + w, W); i++) {
            if (!moves(i, j)) continue;
            px[(size_t)j * W + i] = moves(i - dx, j - dy) ? before[(size_t)(j - dy) * W + i - dx] : 0;
        }
    }
    mode = COPY;
    filled = 0;
}

// ---- applying the typed text to the model

// A value on the model's stack: a number, or the thing a name refers to.
typedef struct {
    char is;                    // its kind: n a number; p a pattern; f a font; r a region; v a variable;
    long n;                     // t the text buffer; q text quoted on the line; s the screen
    const char* chars;
} value;

static const char* VARIABLES[] = { "pattern", "font", "bold", "italic", "inverse", "text-or", NULL };
static const char* MODES[] = { "copy-mode", "or-mode", "xor-mode", "bic-mode", NULL };

static int among(const char* names[], const char* word) {
    for(int n=0; names[n]; n++) {
        if (!strcmp(names[n], word)) return(n);
    }
    return(-1);
}

static const char* reading;     // the text being applied, for error messages
// Reports text the model cannot apply, and exits.
static void cannot(const char* word, const char* why) {
    fprintf(stderr, "display_test: %s %s, in:\n%s\n", word, why, reading);
    exit(EXIT_FAILURE);
}

// Applies typed text to the model, one word at a time.  A word is a
// number, a name, or one of the display's words, which takes the same
// arguments here as on the machine.  t" is the test's own word: it gives
// the text up to the next " on the line.
static void pixels_do(const char* typed) {
    value stack[STACK_MOST + 1];
    int sp = 0;
    reading = typed;
    for(const char* at = typed; ; ) {
        while (isspace((unsigned char)*at)) at++;
        if (!*at) break;
        char word[32];
        size_t len = strcspn(at, " \n");
        if (len >= sizeof(word)) len = sizeof(word) - 1;
        memcpy(word, at, len);
        word[len] = '\0';
        at += len;

        // Words that push a value.
        char* end;
        long n = strtol(word, &end, 10);
        value v = { 0 };
        int which;
        if (!*end) v = (value){ 'n', n };
        else if ((which = among(PATTERNS, word)) >= 0) v = (value){ 'p', which };
        else if ((which = among(FONTS, word)) >= 0) v = (value){ 'f', which };
        else if ((which = among(VARIABLES, word)) >= 0) v = (value){ 'v', which };
        else if (word[0] == 'r' && word[1] >= 'a' && word[1] < 'a' + REGIONS && !word[2]) v = (value){ 'r', word[1] - 'a' };
        else if (!strcmp(word, "tb")) v = (value){ 't' };
        else if (!strcmp(word, "screen")) v = (value){ 's' };
        else if (!strcmp(word, "fb-w") || !strcmp(word, "fb-h")) v = (value){ 'n', word[3] == 'w' ? W : H };
        if (v.is) {
            if (sp >= STACK_MOST) cannot(word, "is more than the stack holds");
            stack[sp++] = v;
            if (v.is == 't') stack[sp++] = (value){ 'n', 0 };           // text is a cell and which character from there is its first
            continue;
        }
        if (!strcmp(word, "t\"")) {
            if (*at == ' ') at++;                   // skip the space after the word, which is not part of the text
            const char* close = strchr(at, '"');
            if (!close || sp > STACK_MOST - 2) cannot(word, "has no text after it");
            stack[sp++] = (value){ 'q', 0, at };
            stack[sp++] = (value){ 'n', 0 };
            stack[sp++] = (value){ 'n', close - at };
            at = close + 1;
            continue;
        }

        // poly is the test's own word: it takes the corners and how many
        // there are, and gives them to fill-poly.
        if (!strcmp(word, "poly")) {
            const long n = sp ? stack[--sp].n : 0;
            if (n < 1 || n > CORNERS_MOST || sp < 2 * n) cannot(word, "has not the corners it takes");
            sp -= 2 * (int)n;
            long corners[2 * CORNERS_MOST];
            for(int k=0; k < 2 * n; k++) corners[k] = stack[sp + k].n;
            fill_poly(corners, (int)n);
            continue;
        }

        // Words that take arguments.  The arguments are numbers, except
        // where a check below requires another kind.
        int takes = !strcmp(word, "pat-rect") || !strcmp(word, "clip!") || !strcmp(word, "clip-to") ||
                    !strcmp(word, "fill-oval") || !strcmp(word, "frame-oval") ? 4 :
                    !strcmp(word, "copy-bits") ? 7 :
                    !strcmp(word, "scroll-rect") ? 6 :
                    !strcmp(word, "rect-rgn") || !strcmp(word, "draw-chars") || !strcmp(word, "line") ? 5 :
                    !strncmp(word, "rgn-", 4) && strcmp(word, "rgn-clip!") ? 3 :
                    !strcmp(word, "origin!") || !strcmp(word, "!") || !strcmp(word, "ch") ||
                    !strcmp(word, "+") ? 2 :
                    !strcmp(word, "rgn-clip!") || !strcmp(word, "@") ? 1 :
                    !strcmp(word, "noclip") || among(MODES, word) >= 0 ? 0 : -1;
        if (takes < 0) cannot(word, "is not a word that is drawn here");
        if (sp < takes) cannot(word, "has not what it takes");
        sp -= takes;
        const value* s = stack + sp;
        long a[7];
        for(int idx=0; idx < takes; idx++) a[idx] = s[idx].n;

        if (!strcmp(word, "@")) {
            stack[sp++] = s[0];                     // fb-w and fb-h were pushed as their contents, so @ changes nothing
        } else if (!strcmp(word, "+")) {
            stack[sp++] = (value){ 'n', a[0] + a[1] };
        } else if (!strcmp(word, "pat-rect")) {
            pat_rect((int)a[0], (int)a[1], (int)a[2], (int)a[3]);
        } else if (!strcmp(word, "fill-oval") || !strcmp(word, "frame-oval")) {
            shape(word[1] == 'i' ? in_oval : on_oval, (int)a[0], (int)a[1], (int)a[2], (int)a[3]);
        } else if (!strcmp(word, "line")) {
            draw_line((int)a[0], (int)a[1], (int)a[2], (int)a[3], (int)a[4]);
        } else if (!strcmp(word, "draw-chars")) {
            if (s[0].is != 't' && s[0].is != 'q') cannot(word, "is not given text");
            draw_text((s[0].is == 't' ? text : s[0].chars) + a[1], (int)a[2], (int)a[3], (int)a[4]);
        } else if (!strcmp(word, "ch")) {
            if (a[1] < 0 || a[1] >= (long)sizeof(text)) cannot(word, "is past the end of the text");
            text[a[1]] = (char)a[0];
        } else if (!strcmp(word, "copy-bits")) {
            if (s[0].is != 's') cannot(word, "is not from the screen");
            copy_bits((int)a[1], (int)a[2], (int)a[3], (int)a[4], (int)a[5], (int)a[6]);
        } else if (!strcmp(word, "scroll-rect")) {
            scroll_rect((int)a[0], (int)a[1], (int)a[2], (int)a[3], (int)a[4], (int)a[5]);
        } else if (!strcmp(word, "clip!")) {
            int x = (int)a[0] + ox, y = (int)a[1] + oy;
            clip_x0 = high(x, 0), clip_y0 = high(y, 0);
            clip_x1 = low(x + (int)a[2], W), clip_y1 = low(y + (int)a[3], H);
        } else if (!strcmp(word, "clip-to")) {
            int x = (int)a[0] + ox, y = (int)a[1] + oy;
            clip_x0 = high(x, clip_x0), clip_y0 = high(y, clip_y0);
            clip_x1 = low(x + (int)a[2], clip_x1), clip_y1 = low(y + (int)a[3], clip_y1);
        } else if (!strcmp(word, "noclip")) {
            clip_x0 = clip_y0 = 0, clip_x1 = W, clip_y1 = H;
            clip_rgn = -1;
        } else if (!strcmp(word, "origin!")) {
            ox = (int)a[0], oy = (int)a[1];
        } else if (!strcmp(word, "rgn-clip!")) {
            if (s[0].is != 'r' && !(s[0].is == 'n' && !a[0])) cannot(word, "is given no region");
            clip_rgn = s[0].is == 'r' ? (int)a[0] : -1;
        } else if (!strcmp(word, "rect-rgn")) {
            if (s[4].is != 'r' || a[4] == clip_rgn) cannot(word, "is not to a region that can be made");
            for(int y=0; y < H; y++) {
                for(int x=0; x < W; x++) {
                    rgn[a[4]][(size_t)y * W + x] = x >= a[0] && x < a[0] + a[2] && y >= a[1] && y < a[1] + a[3];
                }
            }
        } else if (takes == 3) {
            int how = !strcmp(word, "rgn-and") ? 0 : !strcmp(word, "rgn-or") ? 1 : !strcmp(word, "rgn-diff") ? 2 : -1;
            if (how < 0 || s[0].is != 'r' || s[1].is != 'r' || s[2].is != 'r' || a[2] == clip_rgn) {
                cannot(word, "is not of regions, to a region that can be made");
            }
            for(size_t idx=0; idx < SCREEN; idx++) {
                bool in_a = rgn[a[0]][idx], in_b = rgn[a[1]][idx];
                rgn[a[2]][idx] = how == 0 ? in_a && in_b : how == 1 ? in_a || in_b : in_a && !in_b;
            }
        } else if (!strcmp(word, "!")) {
            if (s[1].is != 'v') cannot(word, "is not to a variable drawn here");
            const char* name = VARIABLES[a[1]];
            if (!strcmp(name, "pattern") && s[0].is == 'p') filled = (int)a[0];
            else if (!strcmp(name, "font") && s[0].is == 'f') type_face = (int)a[0];
            else if (!strcmp(name, "bold") && s[0].is == 'n') bold = a[0];
            else if (!strcmp(name, "italic") && s[0].is == 'n') italic = a[0];
            else if (!strcmp(name, "inverse") && s[0].is == 'n') inverse = a[0];
            else if (!strcmp(name, "text-or") && s[0].is == 'n') text_or = a[0];
            else cannot(name, "is given what it does not hold");
        } else {
            mode = among(MODES, word);
        }
    }
    if (sp) cannot("what is typed", "leaves something");
}

// ---- the machine

static int checks, steps, compared, drew, failed;
static uint8_t* last;           // the screen at the previous comparison
static bool in_bitmap;          // true while the port in use has a bitmap of its own, in memory
static uint64_t bitmap_at, bitmap_stride;       // that bitmap's first cell, and the cells from a row to the next
static uint64_t* screen_was;    // the display's cells when that port came into use
static uint64_t heap_cells[2], heap_was[2];     // the cells that say where the free memory starts and ends, and what they held

// How deep the stacks go.  The VM keeps the most cells each stack held
// (STOPS.sp_most and rsp_most), and the machine says how deep the return
// stack is inside a word typed at the prompt, through its port (IO_RSP).
// So what a check took of each stack is known: of the data stack with what
// was typed for the words to take, and of the return stack with the
// return address of the word that was typed.  A task draws in its part of
// the two stacks, and the first part is the event loop's, up to where the
// next one starts (VIEW1-PART, tasks.fs).  A drawing word may take half of
// that, which leaves the other half to the loop and the program.
static int word_runs_at;        // how deep the return stack is inside a word typed at the prompt
static int deepest[2];          // the most cells a check took of the data stack, and of the return stack
static char deepest_in[2][256]; // the check that took each

#define ACROSS  (W / CELL_BITS)                 // the cells of the display's rows that have pixels
#define WHERE   (in_bitmap ? ", in a port with a bitmap of its own" : "")      // put after a label

// Starts the machine and its display, and defines the words the test uses
// besides the display's own: a text buffer, a word that stores a character
// in it, a word that quotes text from the line, room for a polygon's
// corners with a word that fills it, and five regions.  With in_bitmap, it
// also makes a bitmap as big as the display, all white, and a port that
// draws in it, and brings that port into use.
static void display_start(void) {
    start();
    line("display-init");
    line("create tb0 64 allot  : tb tb0 0 ;  : ch 3 lshift tb0 swap char! ;");
    line(": t\" 34 parse >r  dup c> swap 1 >c 1- and  r> ;");      // from where in its cell the text is on the line
    line("create pb %d >c allot", 2 * CORNERS_MOST);                // allot takes bytes, and >c makes cells of them
    line(": poly dup >r 2* begin dup while 1- swap over pb + ! repeat drop  pb r> fill-poly ;");
    for(int r=0; r < REGIONS; r++) line("new-rgn constant r%c", 'a' + r);
    // scroll-rect makes a region the first time it is used, and keeps it
    // (scroll-update, region.fs).  A scroll of one pixel by nothing has it
    // made now, so that the free memory compared after each check is what
    // a word took and gave back.  A scroll leaves the pattern white.
    line("0 0 1 1 0 0 scroll-rect  p-black pattern !");
    if (in_bitmap) {
        line("create tbits 0 , 0 ,  : tcells fb-w @ PXMASK + PXSHIFT rshift dup tbits 1+ !  fb-h @ * ;");
        line(": tmade tcells dup halloc dup tbits !  swap 0 RAW>SRC -rot cells-fill ;");
        line("tmade  tbits fb-w @ fb-h @ bitmap-port port!");
    }
    line("%d", UNDER);
    type();
    if (machine.SP != 1 || left(0) != UNDER) {
        printf("FAIL the machine did not start its display%s.  It said:\n%s\n", WHERE, said);
        exit(EXIT_FAILURE);
    }
    line("himem hitop");
    type_more();
    for(int n=0; n < 2; n++) heap_cells[n] = left(1 - n), heap_was[n] = fetch(heap_cells[n]);
    line(": level %d io@ ;", IO_RSP);
    line("level");
    type_more();
    word_runs_at = (int)left(0);
    if (in_bitmap) {
        line("tbits @  tbits 1+ @");
        type_more();
        bitmap_at = left(1), bitmap_stride = left(0);
        for(int y=0; y < H; y++) {
            for(int c=0; c < ACROSS; c++) screen_was[y * ACROSS + c] = fetch(DISP_ROW(y) + c);
        }
    }
    screen_start();
    memset(last, 0, SCREEN);
}

// Returns 1 if a pixel of the bitmap the machine draws in is black: the
// display's, or that of the port made for the test.
static int machine_pixel(int x, int y) {
    uint64_t row = in_bitmap ? bitmap_at + (uint64_t)y * bitmap_stride : (uint64_t)DISP_ROW(y);
    uint64_t cell = fetch(row + x / CELL_BITS);
    int bit = x % CELL_BITS;
    int set = cell >> (DISP_LEFT_LOW ? bit : CELL_BITS - 1 - bit) & 1;
    return(DISP_INK_BLACK ? set : !set);
}

// Returns how many cells of the display are not what they were when the
// port with a bitmap of its own came into use.
static int display_touched(void) {
    int touched = 0;
    for(int y=0; y < H; y++) {
        for(int c=0; c < ACROSS; c++) touched += fetch(DISP_ROW(y) + c) != screen_was[y * ACROSS + c];
    }
    return(touched);
}

// Types text at the machine in the state it was left in.  The text has
// already been applied to the model.  Every pixel is then compared.  The
// machine must have left nothing on its stack, and its free memory where
// it was.  In a port with a bitmap of its own, no cell of the display may
// have changed.  Returns true if all of that held.  With `say`, it prints
// each thing that did not.
static bool typed_leaves(const char* label, const char* typed, bool say) {
    for(const char* row = typed; row; row = strchr(row, '\n') ? strchr(row, '\n') + 1 : NULL) {
        if (strcspn(row, "\n") > 120) {             // the machine accepts lines of at most this length
            fprintf(stderr, "display_test: %s: a line is too long to type:\n%s\n", label, row);
            exit(EXIT_FAILURE);
        }
    }
    const bool may_take_heap = strstr(typed, "scroll-rect");
    if (!may_take_heap) store(heap_cells[1], heap_was[0]);
    line("%d", UNDER);
    line("%s", typed);
    STOPS.sp_most = STOPS.rsp_most = 0;
    type_more();
    if (!may_take_heap && fetch(heap_cells[1]) == heap_was[0]) store(heap_cells[1], heap_was[1]);
    const int took[2] = {STOPS.sp_most - 1, STOPS.rsp_most - word_runs_at + 1};     // less the cell under the text
    for(int s=0; s < 2; s++) {
        if (took[s] <= deepest[s]) continue;
        deepest[s] = took[s];
        snprintf(deepest_in[s], sizeof(deepest_in[s]), "%s%s", label, WHERE);
    }

    bool kept = machine.SP == 1 && left(0) == UNDER;
    if (!kept && say) {
        printf("FAIL %s%s: the machine left %d cells, and is to leave what was there.  It said:\n%s\n",
               label, WHERE, machine.SP, said);
    }
    bool given_back = fetch(heap_cells[0]) == heap_was[0] && fetch(heap_cells[1]) == heap_was[1];
    if (!given_back && say) {
        printf("FAIL %s%s: the free memory was from cell %llu to %llu, and is from %llu to %llu\n", label, WHERE,
               (unsigned long long)heap_was[0], (unsigned long long)heap_was[1],
               (unsigned long long)fetch(heap_cells[0]), (unsigned long long)fetch(heap_cells[1]));
    }
    int touched = in_bitmap ? display_touched() : 0;
    if (touched && say) printf("FAIL %s%s: %d cells of the display changed\n", label, WHERE, touched);
    int differ = 0, shown = 0;
    for(int y=0; y < H; y++) {
        for(int x=0; x < W; x++) {
            int is = machine_pixel(x, y), should = px[(size_t)y * W + x];
            if (is == should) continue;
            if (loose[(size_t)y * W + x]) {             // an end of a row of a tall oval: the machine's pixel stands
                px[(size_t)y * W + x] = (uint8_t)is;
                nearly++;
                continue;
            }
            differ++;
            if (say && shown++ < 5) {
                if (shown == 1) printf("FAIL %s%s:\n", label, WHERE);
                printf("     the pixel at %d, %d is %s and should be %s\n", x, y,
                       is ? "black" : "white", should ? "black" : "white");
            }
        }
    }
    if (differ && say) printf("     %d pixels differ\n", differ);
    memset(loose, 0, SCREEN);
    compared += W * H;
    if (memcmp(last, px, SCREEN)) drew++;
    memcpy(last, px, SCREEN);
    return(kept && given_back && !touched && !differ);
}

// ---- random numbers

static uint64_t seed;
static int below(int n) {       // returns a random number from 0 to n - 1
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return((int)((seed >> 32) % (uint64_t)n));
}
static int between(int low, int past) { return(low + below(past - low)); }      // returns a random number from low to past - 1
#define ONE_OF(...) ((int[]){ __VA_ARGS__ })[below(sizeof((int[]){ __VA_ARGS__ }) / sizeof(int))]

static char* typed;             // the text a step types, in a buffer that grows as needed
static size_t typed_len, typed_room;

// Makes room for `more` more characters of typed text.
static void room_to_type(size_t more) {
    if (typed_len + more + 1 <= typed_room) return;
    typed_room = 2 * (typed_len + more + 1);
    typed = realloc(typed, typed_room);
    if (typed == NULL) {
        fprintf(stderr, "display_test: there is no room for what a step types\n");
        exit(EXIT_FAILURE);
    }
}

// Empties the typed text.
static void nothing_typed(void) {
    typed_len = 0;
    room_to_type(0);
    typed[0] = '\0';
}

// Appends formatted text to the typed text.
static void more(const char* format, ...) {
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    int len = vsnprintf(NULL, 0, format, args);     // measure the text first, then format it
    va_end(args);
    room_to_type(len);
    typed_len += vsnprintf(typed + typed_len, len + 1, format, again);
    va_end(again);
}

// Appends text that sets a region to a random rectangle, on the screen or
// partly off it.
static void region_rect(char name) {
    more("%d %d %d %d r%c rect-rgn\n", between(-30, W - 19), between(-30, H - 19),
         between(1, 501), between(1, 401), name);
}

// Looks for a random pixel on the screen that can be drawn: one inside
// the clip rectangle that the clip region also contains.  Returns false if
// it finds none in a fixed number of tries.
static bool can_be_seen(int* x, int* y) {
    if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0) return(false);
    for(int n=0; n < 64; n++) {
        *x = between(clip_x0, clip_x1), *y = between(clip_y0, clip_y1);
        if (visible(*x, *y)) return(true);
    }
    return(false);
}

// Chooses a position to draw at.  It is anywhere on the screen or a
// little off it; or, more often, a little up and left of a pixel that can
// be drawn, so that most of what is drawn is not hidden by the clip
// rectangle and the region.
static void somewhere(int* x, int* y) {
    if (below(4) && can_be_seen(x, y)) {
        *x -= below(30), *y -= below(12);
    } else {
        *x = between(-40, W + 1), *y = between(-40, H + 1);
    }
}

// Begins the text of a random shape, and chooses a pixel for it.  Two
// shapes in three are drawn to be seen: black, inverting what is there,
// and laid by whoever asked over the pixel chosen, which can be drawn, in
// whatever clip the steps before left.  If that clip leaves no pixel that
// can be drawn, the shape has none.  The others are anywhere, in the
// pattern and the mode the steps before left or in ones chosen here.
// Returns true for a shape drawn to be seen.
static bool shape_begun(int* x, int* y) {
    nothing_typed();
    if (below(3)) {
        if (!can_be_seen(x, y)) {
            more("noclip  ");
            *x = below(W), *y = below(H);
        }
        more("xor-mode  p-black pattern !  ");
        return(true);
    }
    somewhere(x, y);
    if (below(2)) more("%s  ", MODES[below(THERE(MODES))]);
    if (below(2)) more("%s pattern !  ", PATTERNS[below(THERE(PATTERNS))]);
    return(false);
}

// What was done with the random shapes of one kind: how many were drawn,
// how many of them changed what is seen, how many were drawn to be seen,
// and how many of those changed nothing, which is to be none.
typedef struct { int drawn, seen, sure, unseen; } shapes;

// Types a random shape's text, which is in `typed`, and counts it.
static void shape_typed(shapes* of, bool sure, const char* label, int* wrong) {
    pixels_do(typed);
    int was = drew;
    if (!typed_leaves(label, typed, *wrong < 5)) ++*wrong;
    of->drawn++, of->seen += drew - was, of->sure += sure;
    if (sure && drew == was) {
        if (!of->unseen++) printf("FAIL %s%s: it was drawn to be seen, and nothing that is seen changed\n", label, WHERE);
    }
}

// Prints what was done with the random shapes of one kind.
static void shapes_said(const char* what, const shapes* of) {
    printf("%d %s by chance%s: what could be seen changed in %d; %d were drawn to be seen, and %d of those changed nothing\n",
           of->drawn, what, WHERE, of->seen, of->sure, of->unseen);
}

// Returns a side for a random oval's box, where `most` is the display's:
// any size the display has, often a small one, sometimes one past the
// display, and sometimes one of four that are fixed.
static int oval_side(int most) {
    switch (below(8)) {
        case 0: return(ONE_OF(1, 2, 25, 26));
        case 1: return(between(most + 1, most + 201));
        case 2: case 3: return(between(1, 41));
        default: return(between(1, most + 1));
    }
}

// Builds one random step, which draws something or changes a drawing
// setting.  Fills and text are the most common.
static const char* step(void) {
    static const char* does[] = { "rect", "rect", "rect", "rect", "text", "text", "text", "text", "copy",
                                  "scroll", "clip", "noclip", "mode", "origin", "font", "region", "region",
                                  "noregion", "pattern", "style", "text-or" };
    const char* what = does[below(sizeof(does) / sizeof(does[0]))];
    nothing_typed();
    int x, y;
    somewhere(&x, &y);
    if (!strcmp(what, "rect")) {
        if (below(2)) more("%s pattern !  ", PATTERNS[below(THERE(PATTERNS))]);     // half the time; otherwise the current pattern is used
        more("%d %d %d %d pat-rect", x - ox, y - oy, ONE_OF(1, 7, 64, 130, 300), ONE_OF(1, 3, 16, 60));
    } else if (!strcmp(what, "text")) {
        int count = ONE_OF(1, 2, 9, 20);
        for(int n=0; n < count; n++) more("%d %d ch\n", between(33, 127), n);
        more("tb %d %d %d draw-chars", count, x - ox, y - oy);
    } else if (!strcmp(what, "copy")) {
        // Copy from anywhere on the screen, to a random position or to a position near the source.
        int w = between(1, 201), h = between(1, 81);
        int sx = between(0, W - w + 1), sy = between(0, H - h + 1);
        if (below(2)) x = sx + between(-9, 10), y = sy + between(-3, 4);
        more("screen %d %d %d %d %d %d copy-bits", sx - ox, sy - oy, x - ox, y - oy, w, h);
    } else if (!strcmp(what, "scroll")) {
        // Scroll a rectangle on the screen: anywhere, or more often around a pixel that can be drawn.
        int w = between(10, 301), h = between(10, 121);
        if (below(4) && can_be_seen(&x, &y)) {
            x = low(high(x - below(w), 0), W - w), y = low(high(y - below(h), 0), H - h);
        } else {
            x = between(0, W - w + 1), y = between(0, H - h + 1);
        }
        int way = below(5);
        more("%d %d %d %d %d %d scroll-rect", x - ox, y - oy, w, h,
             ((int[]){ 0, 0, 8, -3, 5 })[way], ((int[]){ -16, 16, 0, 0, -7 })[way]);
    } else if (!strcmp(what, "clip")) {
        more("%d %d %d %d clip!", between(-20, W - 49), between(-20, H - 49), between(20, 501), between(20, 401));
    } else if (!strcmp(what, "noclip")) {
        more("noclip");
    } else if (!strcmp(what, "mode")) {
        more("%s", MODES[below(4)]);
    } else if (!strcmp(what, "origin")) {
        if (below(2)) more("0 0 origin!"); else more("%d %d origin!", between(-30, 301), between(-30, 301));
    } else if (!strcmp(what, "font")) {
        more("%s font !", FONTS[below(THERE(FONTS))]);
    } else if (!strcmp(what, "region")) {
        // Combine two or three rectangles.  The current clip region must
        // not be rebuilt while it is in use, so the clip region is removed
        // first.
        static const char* how[] = { "and", "or", "diff", "diff" };
        more("0 rgn-clip!\n");
        region_rect('a');
        region_rect('b');
        more("ra rb rc rgn-%s\n", how[below(4)]);
        if (below(10) < 6) {
            region_rect('d');
            more("rc rd re rgn-%s\nre rgn-clip!", how[below(3)]);
        } else {
            more("rc rgn-clip!");
        }
    } else if (!strcmp(what, "noregion")) {
        more("0 rgn-clip!");
    } else if (!strcmp(what, "pattern")) {
        more("%s pattern !", PATTERNS[below(THERE(PATTERNS))]);
    } else if (!strcmp(what, "style")) {
        int which = below(3);
        bool is = which == 0 ? inverse : which == 1 ? bold : italic;
        more("%d %s !", is ? 0 : -1, which == 0 ? "inverse" : which == 1 ? "bold" : "italic");
    } else {
        more("%d text-or !", below(2) ? -1 : 0);
    }
    return(typed);
}

// Which side of the line from a to b a place c is on.
static long side(const long* a, const long* b, const long* c) {
    return((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]));
}

static int by_place(const void* a, const void* b) {
    const long *p = a, *q = b;
    return(p[0] != q[0] ? (p[0] > q[0]) - (p[0] < q[0]) : (p[1] > q[1]) - (p[1] < q[1]));
}

// Makes the convex polygon around n places: its corners, one way round.
// Returns how many there are.
static int around(long places[][2], int n, long corners[][2]) {
    qsort(places, n, sizeof(places[0]), by_place);
    int count = 0;
    for(int pass=0; pass < 2; pass++) {
        const int from = count;
        for(int k=0; k < n; k++) {
            const long* p = places[pass ? n - 1 - k : k];
            while (count - from >= 2 && side(corners[count - 2], corners[count - 1], p) <= 0) count--;
            corners[count][0] = p[0], corners[count++][1] = p[1];
        }
        count--;                // the last corner of a pass is the first of the other
    }
    return(count);
}

// ---- a picture drawn in the source, as the machine compiles it

// A picture is rows of # and . in the source, and cross.fs compiles it
// into the image.  The nucleus compiles one too, when it compiles such a
// file from a disk (picture[, pixels.fs).  This types the source lines of
// one picture table at the nucleus, and compares every pixel the nucleus
// compiled with the pixel in the source, as tables.h reads it.  The memory
// the nucleus uses for the rows while they are typed must be freed
// afterwards.  Returns true if all of that held.
static bool picture_laid(const char* dir, const char* file, const char* name) {
    int64_t* drawn;
    int count = table(file, name, &drawn, 0);
    char path[strlen(dir) + strlen(file) + 2];
    sprintf(path, "%s/%s", dir, file);
    FILE* in = fopen(path, "r");
    if (in == NULL) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    start();
    line("himem @  create laid");
    char text[256];
    bool within = false, ended = false;
    while (!ended && fgets(text, sizeof(text), in)) {
        text[strcspn(text, "\n")] = '\0';
        within |= !strncmp(text, "picture[", 8);
        ended = !strncmp(text, "]picture", 8);
        if (within) line("%s", text);
    }
    fclose(in);
    line("himem @  laid  here");
    type();
    if (!count || !ended || machine.SP != 4) {
        printf("FAIL the picture %s of %s: it is %d numbers in the source, and the machine left %d cells.  It said:\n%s\n",
               name, file, count, machine.SP, said);
        return(false);
    }
    uint64_t at = left(1), end = left(0);
    bool right = left(3) == left(2) && end - at == (uint64_t)count * 64 / CELL_BITS;
    if (!right) {
        printf("FAIL the picture %s of %s: the machine laid %d cells of it, which is to be %d; "
               "and what it gives out was at %d before and is at %d\n", name, file, (int)(end - at),
               count * 64 / CELL_BITS, (int)left(3), (int)left(2));
    }
    int differ = 0;
    for(int p=0; right && p < count * 64; p++) {
        int bit = p % CELL_BITS;
        int is = fetch(at + p / CELL_BITS) >> (DISP_LEFT_LOW ? bit : CELL_BITS - 1 - bit) & 1;
        int should = (uint64_t)drawn[p / 64] >> (63 - p % 64) & 1;
        if (is != should && differ++ < 5) {
            if (differ == 1) printf("FAIL the picture %s of %s:\n", name, file);
            printf("     pixel %d of those laid is %s and should be %s\n", p, is ? "ink" : "none", should ? "ink" : "none");
        }
        compared++;
    }
    if (differ) printf("     %d pixels differ\n", differ);
    free(drawn);
    return(right && !differ);
}

// Runs two tasks that draw shapes in the same port at once, with a mode
// that pauses at every cell of every row.  Xor-mode commutes, so the screen
// after both have finished must match the model's screen with one drawn
// after the other, the origin must be where it started, neither task may
// take memory from the heap, and the spawned task must stay in its half of
// its stack part.
static void two_tasks(void) {
    static const char* TASK_A_MODEL =
        "12 15 119 75 fill-oval  40 -10 95 210 fill-oval\n"
        "180 20 84 61 frame-oval  150 -40 290 120 5 line\n"
        "300 5 240 195 1 line  10 140 260 175 1 line  70 30 210 180 7 line\n"
        "30 20 190 70 80 200 3 poly  210 35 305 60 275 185 195 150 4 poly";
    static const char* TASK_A_FORTH =
        "12 15 119 75 fill-oval  40 -10 95 210 fill-oval\n"
        "180 20 84 61 frame-oval  150 -40 290 120 5 line\n"
        "300 5 240 195 1 line  10 140 260 175 1 line  70 30 210 180 7 line\n"
        "tpa1 3 fill-poly  tpa2 4 fill-poly";
    static const char* TASK_B =
        "65 40 90 112 fill-oval  25 85 131 54 frame-oval\n"
        "280 90 30 45 1 line  190 210 235 15 1 line\n"
        "20 200 250 155 9 line  110 160 40 380 6 line\n"
        "140 15 270 95 210 215 95 150 4 poly  15 160 135 190 55 290 3 poly";
    const int part = (int)constant("tasks.fs", "VIEW1-PART");
    display_start();
    line("code-on");
    line("create trec 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 ,");
    line("create tdone 0 ,");
    line("create tpa1 30 , 20 , 190 , 70 , 80 , 200 ,");
    line("create tpa2 210 , 35 , 305 , 60 , 275 , 185 , 195 , 150 ,");
    line("xor-mode  'mode @ constant xor-xt");
    line(": m-pause pause xor-xt execute ;");
    line(": task-a\n%s ;", TASK_A_FORTH);
    line(": task-run task-a  ['] cells up @ 2 + !  1 tdone ! ;");
    line(": task-wait begin tdone @ 0= while pause repeat  up @ dup !  xor-mode"
         "  ox @ 17 <>  oy @ 23 <>  or if 99 then ;");
    type_more();

    nothing_typed();
    more("noclip 17 23 origin! copy-mode p-white pattern ! -17 -23 %d %d pat-rect xor-mode p-black pattern !\n%s\n%s",
         W, H, TASK_A_MODEL, TASK_B);
    pixels_do(typed);

    int was_deep[2] = { deepest[0], deepest[1] };
    char was_in[2][256];
    memcpy(was_in, deepest_in, sizeof(was_in));
    nothing_typed();
    more("noclip 17 23 origin! copy-mode p-white pattern ! -17 -23 %d %d pat-rect p-black pattern !\n"
         "0 tdone !  ' m-pause 'mode !  ' task-run %d %d trec spawn\n"
         "%s\n"
         "task-wait",
         W, H, part, part, TASK_B);
    bool right = typed_leaves("two tasks drawing shapes at once", typed, true);
    const bool fit = STOPS.sp_most <= part + part / 2 && STOPS.rsp_most <= part + part / 2;
    if (!fit) {
        printf("FAIL two tasks drawing shapes at once%s: stacks reached %d and %d, past %d\n",
               WHERE, STOPS.sp_most, STOPS.rsp_most, part + part / 2);
        right = false;
    }
    memcpy(deepest, was_deep, sizeof(deepest));
    memcpy(deepest_in, was_in, sizeof(deepest_in));
    checks++;
    if (!right) failed++;
    printf("%s two tasks drawing shapes at once%s\n", right ? "ok  " : "FAIL", WHERE);
}

// Checks offscreen copy-bits and mask-bits (aligned, bit-shifted and clipped)
// and the port's save-under mode (keep-on, keep-off, kept-off, kept-clear).
static void kept_mode(void) {
    enum { SW = 45, SH = 16 };
    uint8_t s_px[SW * SH] = { 0 }, m_px[SW * SH] = { 0 };
    for(int y=0; y < SH; y++) {
        for(int x=0; x < SW; x++) {
            s_px[y * SW + x] = (x >= 17 && x < 30 && y >= 5 && y < 11) ? 0 :
                               (x >= 5 && x < 30 && y >= 3 && y < 13) ? 1 :
                               pattern_pixel(&patterns[2], x, y);
            m_px[y * SW + x] = (x >= 3 && x < 42 && y >= 2 && y < 14) &&
                               !(x >= 14 && x < 25 && y >= 5 && y < 11);
        }
    }
    display_start();
    line("code-on");
    line("create sbm 0 , 0 ,  create mbm 0 , 0 ,");
    line(": bmm ( w h bm -- ) >r swap PXMASK + PXSHIFT rshift dup r@ 1+ ! * halloc r> ! ;");
    line("%d %d sbm bmm  %d %d mbm bmm", SW, SH, SW, SH);
    line("port @  sbm %d %d bitmap-port constant sp0  sp0 port!", SW, SH);
    line("p-gray pattern ! 0 0 %d %d pat-rect", SW, SH);
    line("p-black pattern ! 5 3 25 10 pat-rect  p-white pattern ! 17 5 13 6 pat-rect");
    line("dup port!  mbm sp0 port-bitmap!  sp0 port!  p-white pattern ! 0 0 %d %d pat-rect", SW, SH);
    line("p-black pattern ! 3 2 39 12 pat-rect  p-white pattern ! 14 5 11 6 pat-rect  port!");
    line("create kbuf 700 >c allot  kbuf kept-clear");
    type_more();
    heap_was[0] = fetch(heap_cells[0]);

    nothing_typed();
    more("13 19 origin!  p-ltgray pattern !  -13 -19 %d %d pat-rect\n"
         "p-gray pattern !  18 10 95 45 fill-oval  p-black pattern !  110 12 70 41 frame-oval\n"
         "10 55 185 25 4 line  sans font !  -1 bold !  t\" Ground text\" 22 30 draw-chars\n"
         "mono font !  0 bold !  10 8 220 110 clip!", W, H);
    pixels_do(typed);
    bool right = typed_leaves("the ground for offscreen blits and keep-on", typed, true);

    static const struct { int sx, sy, dx, dy, w, h; bool masked; } BLITS[] = {
        { 0, 0, 23, 14, 45, 16, false },
        { 2, 1, 83, 18, 41, 14, true },
        { 0, 0, 51, 44, 45, 16, true },
        { 4, 2, -3, 10, 30, 14, true }
    };
    nothing_typed();
    for(size_t b=0; b < sizeof(BLITS) / sizeof(BLITS[0]); b++) {
        const int sx = BLITS[b].sx, sy = BLITS[b].sy, dx = BLITS[b].dx, dy = BLITS[b].dy;
        for(int r=0; r < BLITS[b].h; r++) {
            for(int c=0; c < BLITS[b].w; c++) {
                const int xx = dx + ox + c, yy = dy + oy + r;
                if (!visible(xx, yy)) continue;
                if (BLITS[b].masked && !m_px[(sy + r) * SW + sx + c]) continue;
                px[(size_t)yy * W + xx] = s_px[(sy + r) * SW + sx + c];
            }
        }
        more("%ssbm %d %d %d %d %d %d %s", b ? "\n" : "", sx, sy, dx, dy, BLITS[b].w, BLITS[b].h,
             BLITS[b].masked ? "mbm mask-bits" : "copy-bits");
    }
    right &= typed_leaves("offscreen copy-bits and mask-bits", typed, true);

    line("kbuf keep-on");
    line("p-black pattern ! 20 12 50 14 pat-rect  p-dkgray pattern ! 35 16 40 12 pat-rect");
    line("p-black pattern ! 80 14 28 12 fill-oval  15 34 75 44 3 line");
    line("115 15 155 21 135 33 3 poly  -1 text-or ! t\" Kept\" 24 20 draw-chars  0 text-or !");
    line("sbm 0 0 47 22 45 16 copy-bits  sbm 0 0 97 24 45 16 mbm mask-bits  keep-off");
    type_more();
    int over_px = 0;
    for(int y=0; y < H; y++) for(int x=0; x < W; x++) over_px += machine_pixel(x, y) != px[(size_t)y * W + x];
    if (over_px < 400) {
        printf("FAIL keep-on%s: only %d pixels changed while drawing\n", WHERE, over_px);
        right = false;
    }
    right &= typed_leaves("kept-off restores what was drawn over", "kbuf kept-off", true);

    pixels_do(CORNERS "0 rgn-clip!");
    nothing_typed();
    more(CORNERS "re rgn-clip!  kbuf keep-on  p-black pattern ! 25 25 70 30 pat-rect\n"
         "sbm 0 0 93 52 45 16 mbm mask-bits  keep-off  0 rgn-clip!  kbuf kept-off");
    right &= typed_leaves("kept-off under a non-rectangular region", typed, true);

    pixels_do("p-black pattern !  30 30 45 18 pat-rect");
    right &= typed_leaves("kept-clear discards what was kept",
                          "kbuf keep-on  p-black pattern ! 30 30 45 18 pat-rect  kbuf kept-clear  keep-off  kbuf kept-off",
                          true);
    checks++;
    if (!right) failed++;
    printf("%s offscreen blits and save-under mode%s\n", right ? "ok  " : "FAIL", WHERE);
}

// Checks the port's fringe-erase mode (fringe-room, fringe-on, fringe-use,
// fringe-off, fringe-end) across moving shapes without full-band clears.
static void fringe_mode(void) {
    static const char* FRAMES[] = {
        "p-white pattern !  60 16 110 35 60 54 3 poly  60 16 60 54 20 35 3 poly  p-gray pattern ! 130 60 45 28 pat-rect",
        "p-white pattern !  66 20 114 35 66 50 3 poly  66 20 66 50 28 35 3 poly  p-ltgray pattern ! 124 64 50 22 pat-rect",
        "p-white pattern !  54 15 108 36 54 56 3 poly  54 15 54 56 14 35 3 poly  p-dkgray pattern ! 138 58 36 34 pat-rect",
        "p-white pattern !  185 18 235 36 195 54 3 poly  p-gray pattern ! 240 62 30 26 fill-oval",
        "p-white pattern !  18 20 58 35 26 52 3 poly  p-ltgray pattern ! 65 60 28 28 fill-oval",
        "p-white pattern !  40 16 95 26 50 38 3 poly  110 64 175 74 130 94 3 poly",
        "p-white pattern !  10 15 190 36 30 55 3 poly  p-gray pattern ! 150 60 80 34 pat-rect",
        ""
    };
    display_start();
    line("code-on  96 fringe-room halloc constant fbuf");
    type_more();
    heap_was[0] = fetch(heap_cells[0]);

    nothing_typed();
    more("11 17 origin!  copy-mode  p-black pattern !  -11 -17 %d %d pat-rect\n"
         "p-gray pattern !  -11 5 %d 8 pat-rect  -11 109 %d 8 pat-rect", W, H, W, W);
    pixels_do(typed);
    bool right = typed_leaves("the stage before fringe-on", typed, true);
    line("fbuf 30 96 fringe-on  fringe-off");
    type_more();

    for(size_t f=0; f < sizeof(FRAMES) / sizeof(FRAMES[0]); f++) {
        const bool clipped = f == 6, restore_mode = f == 7;
        nothing_typed();
        if (clipped) more("20 10 200 92 clip!\n");
        more("copy-mode  p-black pattern !  -11 13 %d 96 pat-rect", W);
        if (FRAMES[f][0]) more("\n%s", FRAMES[f]);
        if (clipped) more("\nnoclip");
        if (restore_mode) more("\np-ltgray pattern !  xor-mode  0 -10 24 8 pat-rect  copy-mode");
        pixels_do(typed);

        nothing_typed();
        if (clipped) more("20 10 200 92 clip!\n");
        more("copy-mode  fbuf fringe-use");
        if (FRAMES[f][0]) more("\n%s", FRAMES[f]);
        if (restore_mode) more("\np-ltgray pattern !  xor-mode");
        more("\n0 fringe-end  fringe-off");
        if (clipped) more("\nnoclip");
        if (restore_mode) more("\n0 -10 24 8 pat-rect  copy-mode");
        char label[64];
        snprintf(label, sizeof(label), "fringe-end frame %zu", f);
        right &= typed_leaves(label, typed, true);
    }
    checks++;
    if (!right) failed++;
    printf("%s fringe-erase mode across %zu frames%s\n", right ? "ok  " : "FAIL",
           sizeof(FRAMES) / sizeof(FRAMES[0]), WHERE);
}

// Checks the port's paired-row polygon and fringe mode (pair-on, pair-off):
// even/odd row span pairing with full 1px vertical pattern rows, watertight
// shared edges, odd clip boundaries, incremental paired fringe-end against
// fresh full-stage redraws, and per-port preservation across port!.
static void pair_mode(void) {
    static const char* FRAMES[] = {
        "p-white pattern !  60 17 118 35 60 55 3 poly  p-ltgray pattern !  60 17 60 55 18 35 3 poly",
        "p-white pattern !  68 21 124 37 68 51 3 poly  p-gray pattern !  68 21 68 51 26 37 3 poly",
        "p-ltgray pattern !  175 19 235 39 191 59 3 poly  p-white pattern !  30 62 96 74 52 94 3 poly",
        "p-gray pattern !  26 18 176 38 36 58 3 poly  p-white pattern !  140 60 198 74 164 84 3 poly",
        "p-white pattern !  10 14 235 42 36 96 3 poly",
        ""
    };
    uint8_t* ref = malloc(SCREEN);
    uint8_t* inc = malloc(SCREEN);
    display_start();
    line("code-on  96 fringe-room halloc constant pfbuf");
    line("create pbm 0 , 0 ,  32 PXMASK + PXSHIFT rshift dup pbm 1+ ! 16 * halloc pbm !");
    line("pbm 32 16 bitmap-port constant pp1");
    type_more();
    heap_was[0] = fetch(heap_cells[0]);

    // Paired polygon over black: rows (2k, 2k+1) share [x0, x1) while p-ltgray
    // keeps distinct even/odd pattern rows, and two triangles sharing an edge
    // leave no interior black crack.
    line("11 17 origin!  copy-mode  p-black pattern !  -11 -17 %d %d pat-rect", W, H);
    line("pair-on  p-white pattern !  40 15 100 35 40 55 3 poly  40 15 40 55 12 35 3 poly");
    line("p-ltgray pattern !  130 15 200 35 150 57 3 poly  pair-off");
    type_more();
    bool right = true;
    int pat_even = 0, pat_odd = 0;
    for(int k=16; k < 36; k++) {
        int y0 = 2 * k, y1 = y0 + 1;
        for(int x=0; x < 125; x++) {
            if (machine_pixel(x, y0) != machine_pixel(x, y1)) {
                printf("FAIL pair-on%s: row %d and %d differ at x=%d\n", WHERE, y0, y1, x);
                right = false;
                break;
            }
        }
        if (k >= 20 && k < 28 && machine_pixel(51, y0) != 0) {
            printf("FAIL pair-on%s: shared mesh edge left a gap at (51, %d)\n", WHERE, y0);
            right = false;
        }
        for(int x=135; x < 215; x++) {
            pat_even += !machine_pixel(x, y0);
            pat_odd += !machine_pixel(x, y1);
        }
    }
    if (!pat_even || !pat_odd || pat_even == pat_odd) {
        printf("FAIL pair-on%s: pattern rows did not stay 1px (%d vs %d)\n", WHERE, pat_even, pat_odd);
        right = false;
    }

    // Odd clip top (29) and odd clip bottom (101) cut through row pairs cleanly.
    for(int y=0; y < H; y++) for(int x=0; x < W; x++) ref[(size_t)y * W + x] = machine_pixel(x, y);
    line("pair-on  p-white pattern !  20 12 160 72 clip!  10 5 210 45 40 95 3 poly  noclip  pair-off");
    type_more();
    int clipped_in = 0;
    for(int y=0; y < H; y++) {
        for(int x=0; x < W; x++) {
            uint8_t is = machine_pixel(x, y), was = ref[(size_t)y * W + x];
            bool in_clip = x >= 31 && x < 191 && y >= 29 && y < 101;
            if (!in_clip && is != was) {
                printf("FAIL pair-on odd clip%s: pixel (%d, %d) changed outside clip\n", WHERE, x, y);
                right = false;
                y = H;
                break;
            }
            clipped_in += in_clip && is != was;
        }
    }
    if (!clipped_in) {
        printf("FAIL pair-on odd clip%s: nothing changed inside clip\n", WHERE);
        right = false;
    }

    // port! preserves port-pair per port, and pair-off restores exact 1px polygons.
    line("pair-on  port @  pp1 port!  p-black pattern ! 0 0 32 16 pat-rect");
    line("p-white pattern ! 2 1 30 7 6 15 3 poly  port!");
    type_more();
    line("p-black pattern ! -11 -17 %d %d pat-rect  p-white pattern ! 40 15 104 35 40 55 3 poly  pair-off", W, H);
    type_more();
    for(int x=0; x < 130; x++) {
        if (machine_pixel(x, 40) != machine_pixel(x, 41)) {
            printf("FAIL port!%s: did not preserve pair-on on original port at x=%d\n", WHERE, x);
            right = false;
            break;
        }
    }

    // Paired fringe-on / fringe-end across moving frames vs fresh full-stage redraws.
    nothing_typed();
    more("11 17 origin!  copy-mode  p-black pattern !  -11 -17 %d %d pat-rect\n"
         "p-gray pattern !  -11 5 %d 8 pat-rect  -11 109 %d 8 pat-rect", W, H, W, W);
    pixels_do(typed);
    right &= typed_leaves("the stage before paired fringe-on", typed, true);
    for(int y=0; y < H; y++) for(int x=0; x < W; x++) inc[(size_t)y * W + x] = machine_pixel(x, y);

    for(size_t f=0; f < sizeof(FRAMES) / sizeof(FRAMES[0]); f++) {
        const bool clipped = f == 4;
        // Reference: fresh clear of the stage + draw frame f with pair-on.
        line("copy-mode  p-black pattern !  -11 13 %d 96 pat-rect  pair-on", W);
        if (clipped) line("21 16 200 74 clip!");
        if (FRAMES[f][0]) line("%s", FRAMES[f]);
        if (clipped) line("noclip");
        line("pair-off");
        type_more();
        for(int y=0; y < H; y++) for(int x=0; x < W; x++) ref[(size_t)y * W + x] = machine_pixel(x, y);

        // Replay incremental paired fringe-on..fringe-end up to frame f on clean stage.
        line("copy-mode  p-black pattern !  -11 -17 %d %d pat-rect", W, H);
        line("p-gray pattern !  -11 5 %d 8 pat-rect  -11 109 %d 8 pat-rect", W, W);
        line("pair-on  pfbuf 30 96 fringe-on  fringe-off  pair-off");
        for(size_t j=0; j < f; j++) {
            if (j == 4) line("21 16 200 74 clip!");
            line("pair-on  copy-mode  pfbuf fringe-use");
            if (FRAMES[j][0]) line("%s", FRAMES[j]);
            line("0 fringe-end  fringe-off  pair-off");
            if (j == 4) line("noclip");
        }
        type_more();
        nothing_typed();
        if (clipped) more("21 16 200 74 clip!\n");
        more("pair-on  copy-mode  pfbuf fringe-use");
        if (FRAMES[f][0]) more("\n%s", FRAMES[f]);
        more("\n0 fringe-end  fringe-off  pair-off");
        if (clipped) more("\nnoclip");
        memcpy(px, ref, SCREEN);
        char label[64];
        snprintf(label, sizeof(label), "paired fringe-end frame %zu", f);
        right &= typed_leaves(label, typed, true);
    }

    // Exact 1px fill-poly after pair-off matches the pixel model.
    memcpy(px, inc, SCREEN);
    nothing_typed();
    more("copy-mode  p-black pattern !  -11 13 %d 96 pat-rect\n"
         "p-ltgray pattern !  25 18 195 39 55 97 3 poly", W);
    pixels_do(typed);
    right &= typed_leaves("pair-off restores exact 1px fill-poly", typed, true);

    free(inc);
    free(ref);
    checks++;
    if (!right) failed++;
    printf("%s paired-row polygon and fringe mode%s\n", right ? "ok  " : "FAIL", WHERE);
}

// Makes every check on the port in use, which is the display's, or with
// in_bitmap one that has a bitmap of its own: the listed checks, each from
// a display freshly started, and then the steps and the shapes by chance,
// each from where the last left things.  The steps are the same for a
// given seed, whichever port it is.
static void drawn_all(int given) {
    seed = 0x9e3779b97f4a7c15ull * (uint64_t)(given + 1);
    if (!seed) seed = 1;        // a zero seed would produce only zeros

    for(check* test = SAID; strlen(test->label); test++) {
        display_start();
        pixels_do(test->typed);
        bool right = typed_leaves(test->label, test->typed, true);
        int black = 0;
        for(size_t idx=0; idx < SCREEN; idx++) black += px[idx];
        const bool want_empty = H <= test->empty;
        if (!black != want_empty) {
            printf("FAIL %s%s: %d pixels are black, and %s should be\n",
                   test->label, WHERE, black, want_empty ? "none" : "some");
            right = false;
        }
        checks++;
        if (!right) failed++;
        if (right && getenv("FAILED_ONLY")) continue;      // a run that is read for what failed leaves the rest out
        printf("%s %s%s: %d pixels are black\n", right ? "ok  " : "FAIL", test->label, WHERE, black);
    }

    // The random steps.  For each drawing word, count how many steps used
    // it and how many of those changed something visible.
    static const char* DRAWS[] = { "pat-rect", "draw-chars", "copy-bits", "scroll-rect", NULL };
    // The steps start from a screen that is covered: gray, with rows of
    // text across it.  So the area a step copies, scrolls or fills is not
    // mostly white.
    int wrong = 0, tried[THERE(DRAWS)] = { 0 }, seen[THERE(DRAWS)] = { 0 };
    display_start();
    for(int y=-24; y < H; y += 24) {
        nothing_typed();
        if (y < 0) {
            more("p-ltgray pattern !  0 0 %d %d pat-rect  p-black pattern !", W, H);
        } else {
            more("%s font !  %d bold !", FONTS[y / 24 % THERE(FONTS)], y / 48 % 2 ? -1 : 0);
            for(int x=-(y % 7); x < W; x += 260) more("\nt\" Rows of text, 0123456789, to move.\" %d %d draw-chars", x, y);
            more("\nmono font !  0 bold !");
        }
        pixels_do(typed);
        if (!typed_leaves("the screen the steps start from", typed, wrong < 5)) wrong++;
    }
    for(int n=0; n < STEPS; n++) {
        const char* does = step();
        char label[48];
        snprintf(label, sizeof(label), "step %d, %.30s", n, strrchr(does, '\n') ? strrchr(does, '\n') + 1 : does);
        pixels_do(does);
        steps++;
        int was = drew;
        if (!typed_leaves(label, does, wrong < 5)) wrong++;
        int which = among(DRAWS, strrchr(does, ' ') ? strrchr(does, ' ') + 1 : does);
        if (which >= 0) tried[which]++, seen[which] += drew - was;
    }

    // The ovals: a screen of each height, with every width on it, and then
    // the random ones.  Each kind must have changed something visible.
    static const char* OVAL_WORDS[] = { "fill-oval", "frame-oval" };
    int boxes = 0;
    for(int h=1; h <= OVAL_MOST; h++) {
        for(int kind=0; kind < 2; kind++) {
            nothing_typed();
            more("noclip 0 0 origin! copy-mode p-white pattern ! 0 0 %d %d pat-rect p-black pattern !", W, H);
            for(int w=1; w <= OVAL_MOST; w++, boxes++) {
                more("\n%d %d %d %d %s", 5 + (w - 1) % 15 * 33, 3 + (w - 1) / 15 * 33, w, h, OVAL_WORDS[kind]);
            }
            char label[48];
            snprintf(label, sizeof(label), "%s, %d high", OVAL_WORDS[kind], h);
            pixels_do(typed);
            if (!typed_leaves(label, typed, wrong < 5)) wrong++;
        }
    }
    // An oval drawn to be seen is laid over its pixel: a filled one with
    // the pixel in the middle of its box, and an outline with it in the
    // middle of the box's top row, which is in every oval's outline.
    shapes ovals[2] = { { 0 } };
    for(int n=0; n < OVALS; n++) {
        const char* does = step();
        pixels_do(does);
        if (!typed_leaves("the step before an oval", does, wrong < 5)) wrong++;
        const int kind = below(2);
        int x, y;
        const bool sure = shape_begun(&x, &y);
        const int w = oval_side(W), h = oval_side(H);
        if (sure) x -= w / 2, y -= kind ? 0 : h / 2;
        const size_t from = typed_len;
        more("%d %d %d %d %s", x - ox, y - oy, w, h, OVAL_WORDS[kind]);
        char label[64];
        snprintf(label, sizeof(label), "oval %d, %.40s", n, typed + from);
        shape_typed(&ovals[kind], sure, label, &wrong);
    }

    // The lines: from one place to every place of a square around it, with
    // a pen of each size, a screen to a pen, and then random ones, each
    // after a random step.
    int lines = 0;
    for(int w=1; w <= PEN_MOST; w++) {
        nothing_typed();
        more("noclip 0 0 origin! copy-mode p-white pattern ! 0 0 %d %d pat-rect xor-mode p-black pattern !", W, H);
        const int to = LINE_MOST, apart = 2 * to + w + 1;
        for(int n=0; n < (2 * to + 1) * (2 * to + 1); n++, lines++) {
            const int dx = n % (2 * to + 1) - to, dy = n / (2 * to + 1) - to;
            const int across = (W - apart) / apart, down = (H - apart) / apart;
            const int x = n % across * apart + to, y = n / across % down * apart + to;
            more("\n%d %d %d %d %d line", x, y, x + dx, y + dy, w);
        }
        char label[48];
        snprintf(label, sizeof(label), "lines of a pen of %d", w);
        pixels_do(typed);
        if (!typed_leaves(label, typed, wrong < 5)) wrong++;
    }
    // A line drawn to be seen starts at its pixel, which the pen covers.
    shapes lined = { 0 };
    for(int n=0; n < LINES; n++) {
        const char* does = step();
        pixels_do(does);
        if (!typed_leaves("the step before a line", does, wrong < 5)) wrong++;
        int x, y;
        const bool sure = shape_begun(&x, &y);
        const size_t from = typed_len;
        more("%d %d %d %d %d line", x - ox, y - oy, x - ox + between(-300, 301), y - oy + between(-200, 201),
             ONE_OF(1, 1, 2, 4, 12, 40));
        char label[80];
        snprintf(label, sizeof(label), "line %d, %.60s", n, typed + from);
        shape_typed(&lined, sure, label, &wrong);
    }
    printf("%d lines, to every place within %d with each pen to %d pixels%s\n", lines, LINE_MOST, PEN_MOST, WHERE);
    shapes_said("lines", &lined);

    // The polygons: each goes around some random places in a box, with its
    // corners one way round or the other and starting from any of them,
    // and is drawn after a random step.  One drawn to be seen has three of
    // its places at corners of the box, so that the pixel at the box's
    // first corner is inside it.
    shapes polys = { 0 };
    int corners_drawn = 0;
    for(int n=0; n < POLYS; n++) {
        const char* does = step();
        pixels_do(does);
        if (!typed_leaves("the step before a polygon", does, wrong < 5)) wrong++;
        int x, y;
        const bool sure = shape_begun(&x, &y);
        const int w = ONE_OF(3, 12, 60, 200, 500), h = ONE_OF(3, 12, 60, 200, 340);
        long places[CORNERS_MOST][2], corners[CORNERS_MOST + 2][2];
        const int count = ONE_OF(3, 3, 3, 5, 9);
        for(int k=0; k < count; k++) places[k][0] = x - ox + below(w), places[k][1] = y - oy + below(h);
        if (sure) {
            places[0][0] = x - ox, places[0][1] = y - oy;
            places[1][0] = x - ox + w, places[1][1] = y - oy;
            places[2][0] = x - ox, places[2][1] = y - oy + h;
        }
        const int many = around(places, count, corners);
        if (many < 1) continue;                 // every place was the same one
        const size_t from = typed_len;
        const int first = below(many), way = below(2);
        for(int k=0; k < many; k++) {
            const long* c = corners[(way ? first + k : first + many - k) % many];
            more("%ld %ld ", c[0], c[1]);
        }
        more("%d poly", many);
        char label[96];
        snprintf(label, sizeof(label), "polygon %d, %.76s", n, typed + from);
        shape_typed(&polys, sure, label, &wrong);
        corners_drawn += many;
    }
    printf("the polygons had %d corners in all\n", corners_drawn);
    shapes_said("polygons", &polys);

    // Copies by whole cells, near enough that most are over themselves,
    // each after a random step.  Two in three are made to where a pixel can
    // be drawn, if the clip leaves one: a copy that is all clipped away
    // compares nothing.
    int aligned_seen = 0;
    for(int n=0; n < ALIGNED; n++) {
        const char* does = step();
        pixels_do(does);
        if (!typed_leaves("the step before a copy by whole cells", does, wrong < 5)) wrong++;
        int w = between(1, 301), h = between(1, 81);
        int sx = between(0, W - w + 1), sy = between(0, H - h + 1);
        int across = CELL_BITS * between(-3, 4), down = between(-9, 10);
        int x, y;
        if (below(3) && can_be_seen(&x, &y)) {          // the source is to be on the screen, and the pixel in what is copied to
            const int first = high(0, x - w + 1 - across), last_x = low(W - w, x - across);
            const int top = high(0, y - h + 1 - down), last_y = low(H - h, y - down);
            if (first <= last_x && top <= last_y) sx = between(first, last_x + 1), sy = between(top, last_y + 1);
        }
        nothing_typed();
        more("copy-mode  screen %d %d %d %d %d %d copy-bits", sx - ox, sy - oy, sx + across - ox, sy + down - oy, w, h);
        char label[80];
        snprintf(label, sizeof(label), "copy %d, %.60s", n, typed);
        pixels_do(typed);
        int was = drew;
        if (!typed_leaves(label, typed, wrong < 5)) wrong++;
        aligned_seen += drew - was;
    }
    printf("%d copies by whole cells%s: what could be seen changed in %d\n", ALIGNED, WHERE, aligned_seen);

    printf("%d ovals, each of every box to %d by %d%s\n", boxes, OVAL_MOST, OVAL_MOST, WHERE);
    shapes_said("filled ovals", &ovals[0]);
    shapes_said("ovals' outlines", &ovals[1]);
    // Every drawing word and every kind of shape must have changed what is
    // seen, and so must every shape that was drawn to be seen.
    bool all_seen = seen[0] && seen[1] && seen[2] && seen[3] && aligned_seen &&
                    ovals[0].seen && ovals[1].seen && lined.seen && polys.seen &&
                    !ovals[0].unseen && !ovals[1].unseen && !lined.unseen && !polys.unseen;
    printf("%s %d steps by chance%s, each from where the last left things: %d not as they should be; "
           "what could be seen changed in %d of %d fills, %d of %d texts, %d of %d copies and %d of %d scrolls\n",
           wrong || !all_seen ? "FAIL" : "ok  ", STEPS, WHERE, wrong,
           seen[0], tried[0], seen[1], tried[1], seen[2], tried[2], seen[3], tried[3]);
    failed += wrong + !all_seen;
    two_tasks();
    kept_mode();
    fringe_mode();
    pair_mode();
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s IMAGE.hex FORTH [SEED]\n", argv[0]);
        return(1);
    }
    if (!W) {
        fprintf(stderr, "this machine has no display\n");
        return(1);
    }
    int given = argc > 3 ? atoi(argv[3]) : 1;
    alarm(1200);                // kill the test if the machine never stops

    nucleus_is(argv[1]);
    tables(argv[2]);
    px = malloc(SCREEN);
    before = malloc(SCREEN);
    last = malloc(SCREEN);
    loose = calloc(SCREEN, 1);
    screen_was = malloc((size_t)H * ACROSS * sizeof(uint64_t));
    for(int r=0; r < REGIONS; r++) rgn[r] = malloc(SCREEN);

    drawn_all(given);

    // A picture drawn in the source, compiled by the machine: the picture
    // of the tools, which is drawn in pieces side by side and is wider than
    // 64 pixels.
    static const char* PICTURES[][2] = { { "icons.fs", "icon-bits" } };
    for(size_t n=0; n < sizeof(PICTURES) / sizeof(PICTURES[0]); n++) {
        bool right = picture_laid(argv[2], PICTURES[n][0], PICTURES[n][1]);
        checks++;
        if (!right) failed++;
        printf("%s the picture %s of %s, typed at the machine, is laid as the source draws it\n",
               right ? "ok  " : "FAIL", PICTURES[n][1], PICTURES[n][0]);
    }

    in_bitmap = true;
    drawn_all(given);

    printf("the display and a bitmap in memory, cells of %d bits, %d by %d, seed %d: %d checks and %d steps, %d failed; "
           "%d pixels compared with the same drawn a pixel at a time\n",
           CELL_BITS, W, H, given, checks, steps, failed, compared);
    if (CELL_BITS < 32) {
        printf("     %ld pixels at the ends of the rows of ovals over %ld high are a pixel out\n",
               nearly, (long)constant("shapes.fs", "EXACT-MOST"));
    }
    const int part = (int)constant("tasks.fs", "VIEW1-PART");
    const bool too_deep = deepest[0] > part / 2 || deepest[1] > part / 2;
    printf("%s the most a check took of the data stack is %d cells (%s), and of the return stack %d (%s); "
           "half of a task's first part is %d\n",
           too_deep ? "FAIL" : "    ", deepest[0], deepest_in[0], deepest[1], deepest_in[1], part / 2);
    return(failed || too_deep || !compared);
}
