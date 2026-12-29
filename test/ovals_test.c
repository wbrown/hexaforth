//
// ovals_test IMAGE.hex FORTH
//
// Tests the rows of an oval (forth/shapes.fs) in every box the machine's
// display holds: every width up to the display's with every height up to
// the display's.  FORTH is the directory of the Forth source.
//
// It is a contrastive test.  The machine works an oval's rows out from the
// middle row outwards, carrying a sum from one row to the next.  Here each
// row is counted by the definition of an oval, which is asked of a pixel
// by itself (ovals.h): the pixels of the row that are in the oval.
//
// The machine is the nucleus on vm.c (nucleus.h).  For each height it is
// typed one line, which takes the rows of the oval of every width at that
// height and mixes them into one number, each row's pixels in turn.  The
// same number is made here.  Where the two differ, the widths of that
// height are typed one at a time, and the first box whose rows differ is
// printed with both sets of rows.
//
// On a machine with 16-bit cells, the walk works a box over EXACT-MOST
// pixels high (shapes.fs) from a ratio near that of its sides, and a row
// of such a box may be one pixel out at each end.  So where the number of
// such a height differs, the machine keeps the rows of each box in its
// memory, and each row is compared here: it must have the definition's
// pixels, or 2 more or 2 fewer.  Every other box must have exactly the
// definition's rows.
//
// It prints how many boxes and how many rows it compared, and how many of
// those rows were a pixel out at each end.  It fails if it compared none.
//

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "nucleus.h"
#include "ovals.h"
#include "tables.h"

#define W       DISP_W
#define H       DISP_H
#define MIXED   31              // what the number so far is multiplied by before a row's pixels are added
#define FAILED_MOST 5           // the most boxes that are printed
#define KEPT_WIDTHS 64          // the widths of one height whose rows the machine keeps at a time

static int EXACT_MOST;          // the height up to which every row is exact on a machine with 16-bit cells (shapes.fs)

// Returns true if a row of a box this high may be a pixel out at each end.
static int may_be_out(int h) {
    return(CELL_BITS < 32 && h > EXACT_MOST);
}

// Returns how many pixels of row y are in the oval that fills a box of w
// by h.  The pixels of a row that are in an oval are the same number each
// side of the box's middle with none missing between them (in_oval() takes
// a pixel by how far it is from the middle, and anything nearer than a
// pixel that is in is in).  So the first of them is found by halving, and
// the row has all the pixels from it to the one as far from the other
// side.
static int row_pixels(int w, int h, int y) {
    int out = -1, in = (w - 1) / 2;         // a pixel that is outside, or the one left of the box, and one that is inside
    if (!in_oval(in, y, w, h)) return(0);
    while (in - out > 1) {
        const int mid = (in + out) / 2;
        if (in_oval(mid, y, w, h)) in = mid; else out = mid;
    }
    return(w - 2 * in);
}

// Mixes the rows of the oval of w by h into `so_far`, from the middle row
// outwards.  Two rows as far from the middle have the same pixels, and
// are taken once.
static uint64_t mixed(uint64_t so_far, int w, int h, long* rows) {
    for(int y=(h - 1) / 2; y >= 0; y--, ++*rows) so_far = as_cell((int64_t)(so_far * MIXED + (uint64_t)row_pixels(w, h, y)));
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

// Compares the rows of every box of one height with the definition's, a
// row at a time.  The machine keeps the rows of KEPT_WIDTHS boxes at a
// time in its memory at `kept`.  A row may have 2 pixels more or 2 fewer
// than the definition gives, and each such row is counted in `*out`.
// Returns 0 at the first box with a row further out, which is printed if
// `say` is true.
static int near_enough(int h, uint64_t kept, long* out, int say) {
    for(int from=1; from <= W; from += KEPT_WIDTHS) {
        const int to = from + KEPT_WIDTHS <= W + 1 ? from + KEPT_WIDTHS : W + 1;
        line("%d %d %d widths-kept", from, to, h);
        type_more();
        uint64_t at = kept;
        for(int w=from; w < to; w++) {
            for(int y=(h - 1) / 2; y >= 0; y--, at++) {
                const int64_t got = (int64_t)fetch(at), want = row_pixels(w, h, y);
                if (got == want) continue;
                if (got != want + 2 && got != want - 2) {
                    if (say) box_said(w, h);
                    return(0);
                }
                ++*out;
            }
        }
    }
    return(1);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s IMAGE.hex FORTH\n", argv[0]);
        return(1);
    }
    alarm(600);                 // kill the test if the machine never stops
    nucleus_is(argv[1]);
    if (!W) {
        fprintf(stderr, "this machine has no display\n");
        return(1);
    }
    tables_are(argv[2]);
    EXACT_MOST = (int)constant("shapes.fs", "EXACT-MOST");
    start();
    line("variable mixed-to");
    line(": mix-in ( n -- ) mixed-to @ %d * + mixed-to ! ;", MIXED);
    line(": walked ( w h -- )");
    line("  dup >r oval-first");
    line("  begin dup mix-in  over r@ < while r@ oval-row repeat");
    line("  r> oval-drop ;");
    line(": tall-walked ( h -- s )");
    line("  0 mixed-to !  %d 1 do i over walked loop  drop mixed-to @ ;", W + 1);
    line(": rows-walked ( w h -- )");
    line("  dup >r oval-first");
    line("  begin dup .  over r@ < while r@ oval-row repeat");
    line("  r> oval-drop ;");
    if (may_be_out(H)) {
        line("variable kept-at  %d halloc constant kept", KEPT_WIDTHS * ((H + 1) / 2));
        line(": rows-kept ( w h -- )");
        line("  dup >r oval-first");
        line("  begin dup kept-at @ !  1 kept-at +!  over r@ < while r@ oval-row repeat");
        line("  r> oval-drop ;");
        line(": widths-kept ( w1 w2 h -- )");
        line("  kept kept-at !  -rot swap do i over rows-kept loop  drop ;");
    }
    type();
    uint64_t kept = 0;
    if (may_be_out(H)) {
        line("kept");
        kept = one_left();
    }

    long boxes = 0, rows = 0, out = 0;
    int failed = 0;
    for(int h=1; h <= H; h++) {
        uint64_t should = 0;
        for(int w=1; w <= W; w++, boxes++) should = mixed(should, w, h, &rows);
        line("%d tall-walked", h);
        if (one_left() == should) continue;
        if (may_be_out(h)) {
            if (!near_enough(h, kept, &out, failed < FAILED_MOST)) failed++;
            continue;
        }
        // Some box of this height is wrong: the first is found a width at a time.
        if (failed++ >= FAILED_MOST) continue;
        for(int w=1; w <= W; w++) {
            long again = 0;
            line("0 mixed-to !  %d %d walked  mixed-to @", w, h);
            if (one_left() == mixed(0, w, h, &again)) continue;
            box_said(w, h);
            break;
        }
    }
    printf("%s ovals, cells of %d bits: the rows of every box to %d by %d, which is %ld boxes and %ld rows; "
           "%d heights have a box whose rows are not what they are to be\n",
           failed ? "FAIL" : "ok  ", CELL_BITS, W, H, boxes, rows, failed);
    if (may_be_out(H)) {
        printf("     of the rows of boxes over %d high, %ld are a pixel out at each end\n", EXACT_MOST, out);
    }
    return(failed || !boxes);
}
