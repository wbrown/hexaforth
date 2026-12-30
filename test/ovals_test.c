//
// ovals_test IMAGE.hex FORTH [WIDE HIGH [LOWEST]]
//
// Tests the rows of an oval (forth/shapes.fs): in every box the machine's
// display holds, and in the boxes at the limits of what the library draws,
// which the display may not hold (at_the_limits()).  FORTH is the directory
// of the Forth source, which the limits are read from.  With WIDE and HIGH
// it tests every box up to that width and that height and no other, and
// with LOWEST only the heights from that one up.  A box the library does
// not draw is left out (drawn()).
//
// It is a contrastive test.  The machine works an oval's rows out from the
// middle row outwards, carrying a sum from one row to the next.  Here each
// row is counted by the definition of an oval, which is asked of a pixel
// by itself (ovals.h): the pixels of the row that are in the oval.
//
// The machine is the nucleus on vm.c (nucleus.h).  For the boxes of one
// height it is typed one line, which takes the rows of the oval of each
// width and mixes them into one number, each row's pixels in turn.  The
// same number is made here.  Where the two differ, the widths are typed one
// at a time, and the first box whose rows differ is printed with both sets
// of rows.
//
// A machine with 16-bit cells has limits of its own (shapes.fs):
//
//   - It works a box over EXACT-MOST pixels high from a ratio near that of
//     its sides, in terms that fit a cell.  If that ratio is the sides' own
//     the rows are exact, and if not a row may be one pixel out at each end.
//     So where the number of such boxes differs, the machine keeps the rows
//     of each box in its memory, and each row is compared here: a row of a
//     box whose ratio is not its own may have 2 pixels more or 2 fewer.
//   - It draws a box over TALL-MOST high only if the ratio is the sides'
//     own.
//   - It draws a box under FLAT-ROWS high only if it is no wider than the
//     table flat-most has for its height.
//
// It prints how many boxes and how many rows it compared, how many boxes it
// left out, and how many rows were a pixel out at each end.  It fails if it
// compared none.
//

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "nucleus.h"
#include "ovals.h"
#include "tables.h"

#define MIXED   31              // what the number so far is multiplied by before a row's pixels are added
#define FAILED_MOST 5           // the most boxes that are printed
#define KEPT_CELLS  10944       // the cells of the machine's memory that hold the rows kept at a time

static int BOX_MOST;                        // the most pixels a box has each way (shapes.fs)
static int EXACT_MOST, TALL_MOST, FLAT_ROWS;    // the limits of a machine with 16-bit cells (shapes.fs),
static int64_t* flat_most;                  // and the widest box it draws of each height under FLAT_ROWS

static uint64_t kept;           // where the machine keeps rows, on a machine with 16-bit cells
static long boxes, rows;        // the boxes and the rows compared,
static long left_out, out;      // the boxes left out, and the rows that were a pixel out at each end
static int failed;              // the runs of boxes that had a box whose rows were wrong

static int common(int a, int b) {       // the greatest number that divides both
    while (b) { const int t = a % b; a = b; b = t; }
    return(a);
}

// Returns true if the ratio a machine with 16-bit cells works the box from
// is the ratio of its sides: in its lowest terms that ratio's height fits.
static int own_ratio(int w, int h) {
    return(h / common(w, h) <= EXACT_MOST);
}

// Returns true if the library draws the oval of w by h.
static int drawn(int w, int h) {
    if (w > BOX_MOST || h > BOX_MOST) return(0);
    if (CELL_BITS >= 32) return(1);
    if (h < FLAT_ROWS) return(w <= flat_most[h]);
    return(h <= TALL_MOST || own_ratio(w, h));
}

// Returns true if a row of the box may be a pixel out at each end.
static int may_be_out(int w, int h) {
    return(CELL_BITS < 32 && h > EXACT_MOST && !own_ratio(w, h));
}

// Returns how many pixels of row y are in the oval that fills a box of w
// by h.  The pixels of a row that are in an oval are the same number each
// side of the box's middle with none missing between them (in_oval() takes
// a pixel by how far it is from the middle, and anything nearer than a
// pixel that is in is in).  So the first of them is found by halving, and
// the row has all the pixels from it to the one as far from the other
// side.
static int row_pixels(int w, int h, int y) {
    int out_at = -1, in = (w - 1) / 2;      // a pixel that is outside, or the one left of the box, and one that is inside
    if (!in_oval(in, y, w, h)) return(0);
    while (in - out_at > 1) {
        const int mid = (in + out_at) / 2;
        if (in_oval(mid, y, w, h)) in = mid; else out_at = mid;
    }
    return(w - 2 * in);
}

// Mixes the rows of the oval of w by h into `so_far`, from the middle row
// outwards.  Two rows as far from the middle have the same pixels, and
// are taken once.
static uint64_t mixed(uint64_t so_far, int w, int h, long* count) {
    for(int y=(h - 1) / 2; y >= 0; y--, ++*count) so_far = as_cell((int64_t)(so_far * MIXED + (uint64_t)row_pixels(w, h, y)));
    return(so_far);
}

// Types the queued line and returns the one cell it must leave.
static uint64_t one_left(void) {
    type_more();
    if (machine.SP != 1) {
        printf("FAIL the machine left %d cells, and is to leave one.  It said:\n%s\n", machine.SP, said);
        exit(EXIT_FAILURE);
    }
    return(left(0));
}

// Prints the rows of a box as the machine gives them and as they are to
// be.
static void box_said(int w, int h) {
    line("%d %d rows-walked", w, h);
    type_more();
    printf("FAIL the oval of %d by %d: the machine said its rows, from the middle, are\n     %s\n     and they are to be\n    ",
           w, h, said);
    for(int y=(h - 1) / 2; y >= 0; y--) printf(" %d", row_pixels(w, h, y));
    printf("\n");
}

// Compares the rows of the boxes of one height, from w1 to w2 wide, with
// the definition's, a row at a time.  The machine keeps the rows of as many
// boxes at a time as its memory at `kept` holds.  A row of a box that may
// be out may have 2 pixels more or 2 fewer than the definition gives, and
// each such row is counted in `out`.  Returns 0 at the first box with a row
// that is wrong, which is printed if `say` is true.
static int near_enough(int h, int w1, int w2, int say) {
    const int a_box = (h + 1) / 2, widths = KEPT_CELLS / a_box;
    for(int from=w1; from <= w2; from += widths) {
        const int to = from + widths <= w2 + 1 ? from + widths : w2 + 1;
        line("%d %d %d widths-kept", from, to, h);
        type_more();
        uint64_t at = kept;
        for(int w=from; w < to; w++) {
            for(int y=(h - 1) / 2; y >= 0; y--, at++) {
                const int64_t got = (int64_t)fetch(at), want = row_pixels(w, h, y);
                if (got == want) continue;
                if (!may_be_out(w, h) || (got != want + 2 && got != want - 2)) {
                    if (say) box_said(w, h);
                    return(0);
                }
                out++;
            }
        }
    }
    return(1);
}

// Tests the boxes of one height from w1 to w2 wide, all of which the
// library draws.
static void widths_tested(int h, int w1, int w2) {
    uint64_t should = 0;
    for(int w=w1; w <= w2; w++, boxes++) should = mixed(should, w, h, &rows);
    line("%d %d %d tall-walked", w1, w2 + 1, h);
    if (one_left() == should) return;
    if (CELL_BITS < 32 && h > EXACT_MOST) {     // a box of this height may be a pixel out
        if (!near_enough(h, w1, w2, failed < FAILED_MOST)) failed++;
        return;
    }
    // Some box is wrong: the first is found a width at a time.
    if (failed++ >= FAILED_MOST) return;
    for(int w=w1; w <= w2; w++) {
        long again = 0;
        line("0 mixed-to !  %d %d walked  mixed-to @", w, h);
        if (one_left() == mixed(0, w, h, &again)) continue;
        box_said(w, h);
        break;
    }
}

// Tests the boxes of one height from w1 to w2 wide that the library draws.
static void height_tested(int h, int w1, int w2) {
    int from = 0;               // where a run of widths that are drawn starts, or 0
    for(int w=w1; w <= w2 + 1; w++) {
        const int is = w <= w2 && drawn(w, h);
        if (is && !from) from = w;
        if (!is && from) widths_tested(h, from, w - 1), from = 0;
        if (!is && w <= w2) left_out++;
    }
}

// Tests the boxes at the limits of what the library draws that are wider
// than `wide` or higher than `high`: the widest box at every height, every
// width at the tallest, and on a machine with 16-bit cells every width at
// each height under FLAT_ROWS and at the heights on each side of each of
// its other limits.
static void at_the_limits(int wide, int high) {
    for(int h=1; h <= BOX_MOST; h++) height_tested(h, BOX_MOST, BOX_MOST);
    height_tested(BOX_MOST, 1, BOX_MOST);
    if (CELL_BITS >= 32) return;
    for(int h=1; h <= BOX_MOST; h++) {
        const int a_side = h == FLAT_ROWS || h == EXACT_MOST || h == EXACT_MOST + 1 || h == TALL_MOST || h == TALL_MOST + 1;
        if (h >= FLAT_ROWS && !a_side) continue;
        if (h > high) height_tested(h, 1, BOX_MOST);
        else if (wide < BOX_MOST) height_tested(h, wide + 1, BOX_MOST);
    }
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s IMAGE.hex FORTH [WIDE HIGH [LOWEST]]\n", argv[0]);
        return(1);
    }
    alarm(600);                 // kill the test if the machine never stops
    nucleus_is(argv[1]);
    if (!DISP_W) {
        fprintf(stderr, "this machine has no display\n");
        return(1);
    }
    const int ranged = argc > 4;
    const int wide = ranged ? atoi(argv[3]) : DISP_W, high = ranged ? atoi(argv[4]) : DISP_H;
    const int lowest = argc > 5 ? atoi(argv[5]) : 1;
    if (wide < 1 || lowest < 1 || lowest > high) {
        fprintf(stderr, "no box is up to %d wide and from %d to %d high\n", wide, lowest, high);
        return(1);
    }
    tables_are(argv[2]);
    BOX_MOST = (int)constant("shapes.fs", "BOX-MOST");
    EXACT_MOST = (int)constant("shapes.fs", "EXACT-MOST");
    TALL_MOST = (int)constant("shapes.fs", "TALL-MOST");
    FLAT_ROWS = (int)constant("shapes.fs", "FLAT-ROWS");
    table("shapes.fs", "flat-most", &flat_most, FLAT_ROWS);
    start();
    line("variable mixed-to");
    line(": mix-in ( n -- ) mixed-to @ %d * + mixed-to ! ;", MIXED);
    line(": walked ( w h -- )");
    line("  dup >r oval-first");
    line("  begin dup mix-in  over r@ < while r@ oval-row repeat");
    line("  r> oval-drop ;");
    line(": tall-walked ( w1 w2 h -- s )");
    line("  0 mixed-to !  -rot swap do i over walked loop  drop mixed-to @ ;");
    line(": rows-walked ( w h -- )");
    line("  dup >r oval-first");
    line("  begin dup .  over r@ < while r@ oval-row repeat");
    line("  r> oval-drop ;");
    if (CELL_BITS < 32) {
        line("variable kept-at  %d halloc constant kept", KEPT_CELLS);
        line(": rows-kept ( w h -- )");
        line("  dup >r oval-first");
        line("  begin dup kept-at @ !  1 kept-at +!  over r@ < while r@ oval-row repeat");
        line("  r> oval-drop ;");
        line(": widths-kept ( w1 w2 h -- )");
        line("  kept kept-at !  -rot swap do i over rows-kept loop  drop ;");
    }
    type();
    if (CELL_BITS < 32) {
        line("kept");
        kept = one_left();
    }

    for(int h=lowest; h <= high; h++) height_tested(h, 1, wide);
    if (!ranged) at_the_limits(wide, high);
    printf("%s ovals, cells of %d bits: the rows of every box that is drawn, to %d wide and from %d to %d high%s, "
           "which is %ld boxes and %ld rows, with %ld boxes left out; "
           "in %d places a box's rows are not what they are to be\n",
           failed ? "FAIL" : "ok  ", CELL_BITS, wide, lowest, high, ranged ? "" : ", and of the boxes at the limits",
           boxes, rows, left_out, failed);
    if (CELL_BITS < 32) {
        printf("     of the rows of boxes over %d high, %ld are a pixel out at each end\n", EXACT_MOST, out);
    }
    return(failed || !boxes);
}
