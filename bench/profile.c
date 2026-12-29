//
// profile IMAGE.hex IMAGE.tables IMAGE.sizes DISK.img PICTURES.img PICTURE.tiff FORTH OUT [rom]
//
// Reports where the desktop's instructions go.
//
// With `rom`, the machine starts with only its ROM in memory.  IMAGE.hex
// is then the image it boots with and DISK.img a disk it can start from:
// it reads the image from the disk and compiles the applications from
// their source there (doc/boot.md), and the desktop that is worked is the
// one it compiled.  The words it compiled are named from the names it kept
// on its disk, and their code is reported as `(compiled at the boot)`
// where the report is by file.  The boot itself is not part of any
// activity's work.
//
// The machine has two disks, as it has in the desktop's test
// (test/deskvm.h): DISK.img, and PICTURES.img, which has PICTURE.tiff
// under its label.
//
// The desktop runs on the reference VM that counts how many times the
// instruction at each address runs (counting.c).  It is driven through a
// few things a person would do (DONE, below).  Each is written in the
// notation the desktop's checks use for their actions (test/deskcheck.c).
// After each one the counts are read, and the increase since the reading
// before is that activity's.
//
// The desktop never stops: its event loop keeps turning whether or not
// anything is happening.  So one reading is taken while nothing happens,
// to learn what one turn of the loop costs.  That cost is subtracted from
// each activity once for every turn the loop made while the activity ran.
// The remainder is the work the activity caused.  On this machine the
// number of turns is exact: the loop makes one turn for each thing it is
// sent (test/deskvm.h).
//
// For each activity it prints the work and where the work went: by source
// file, by word, and by kind of instruction.  If the environment variable
// DETAIL is set, each activity whose name contains DETAIL's value also has
// its words listed: each word's instructions, the number of times it was
// called, and the instructions per call.  At the end it prints the cells
// of each stack that were ever used: every task has a part of each stack.
//
// It writes OUT/desktop.counts: the work of all the activities by address,
// and what one turn of the loop runs when nothing is happening (work.h
// describes the file).  If the environment variable ONLY is set, the file
// has the work of the activities whose names contain ONLY's value, and of
// no others: every activity is still run and printed.
//
// If the environment variable DITHERS names the file of the dither's
// benchmark (bench/dither.fs), three more activities follow the rest: the
// Forth window is raised, the file is typed in it, and the picture is
// dithered to black and white at half its size, as the target bench-dither
// has it dithered.  The viewer dithers the picture once, when it starts,
// which is before the first activity and, on a machine that boots from its
// disk, in with the boot.
//
// If the environment variable DRAWN names source files, with commas
// between them, each activity also has the instructions of its work that
// ran in those files' code.  Given the files that draw, that figure says
// what the activity drew: it is the same on two machines that drew the
// same things, however the code that asked for the drawing was compiled
// (compared --profiles reads it).
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../test/deskvm.h"
#include "../test/nucleus.h"
#include "../test/tables.h"
#include "../util/image.h"
#include "../util/words.h"
#include "counting.h"
#include "files.h"
#include "work.h"

static const struct { const char* name; const char* does; } DONE[] = {
    {"typing two lines in the Forth window", "'2 3 + .\r' ': sq dup * ; 12 sq .\r'"},
    {"printing 40 lines, which scroll", "': p 40 0 do i . cr loop ; p\r'"},
    {"the Forth window: a page back, and forward again", "pgup pgdn"},
    {"raising the calculator", "front:calc"},
    {"the calculator: keys and buttons", "'12\r34+' click:calc+17+108 click:calc+119+132"},
    {"bringing windows to the front in turn, until it is the Words window", "cycle:words"},
    // The list is the machine's dictionary in the order it is searched,
    // which is another order on a machine that compiled its applications.
    // So paging to a word is its own activity, apart from choosing the
    // word, which shows the same definition wherever the word is listed.
    {"the Words window: paging to dither-row", "click:words+10+8 away down find:dither-row"},
    {"the Words window: dither-row chosen, a word of the applications", "name:dither-row"},
    // The Words window's definition starts 112 pixels from the left of the
    // window's content, and a character is 8 by 16 pixels.  The pointer is
    // put on every other character of the definition's second and third
    // lines.
    {"the Words window: the pointer over the definition, from one word to the next",
     "at:words+116+18 at:words+132+18 at:words+148+18 at:words+164+18 at:words+180+18 at:words+196+18 "
     "at:words+212+18 at:words+228+18 at:words+244+18 at:words+260+18 at:words+276+18 at:words+292+18 "
     "at:words+308+18 at:words+324+18 "
     "at:words+116+34 at:words+132+34 at:words+148+34 at:words+164+34 at:words+180+34 at:words+196+34 "
     "at:words+212+34 at:words+228+34 at:words+244+34 at:words+260+34 at:words+276+34 at:words+292+34 "
     "at:words+308+34 at:words+324+34"},
    {"the Words window: paging to fill-rect", "find:fill-rect"},
    {"the Words window: fill-rect chosen, a word of the drawing", "name:fill-rect"},
    {"the Words window: paging to tiff-open", "find:tiff-open"},
    {"the Words window: tiff-open chosen, a long definition, a page down and back", "name:tiff-open pgdn pgup"},
    {"the Words window: six words down, and a page", "down down down down down down right"},
    {"raising the Forth window, and dragging it away and back", "front:forth drag:forth+60+50 drag:forth-60-50"},
    // The editor opens on block 1, which is another block on a disk a
    // machine boots from.  It is filled first, so that the editor shows
    // the same text on any disk.
    {"filling block 1, which the editor shows", "'1 block 1024 97 fill update\r'"},
    {"raising the editor", "front:editor"},
    {"typing eleven characters in the editor", "'hello there'"},
    {"moving the pointer across the screen",
     "point:100,160 point:140,164 point:180,168 point:220,172 point:260,176 point:300,180 point:340,184 "
     "point:380,188 point:420,192 point:460,196 point:500,200 point:540,204 point:580,208 point:620,212 "
     "point:660,216"},
    // The picture is made again, by the lines of the viewer's menu
    // (view.fs, pic-do).  `blue` makes the gray, which is the dither to
    // sixteen levels, and draws it through a mask.  `ordered`, `darker`
    // and `lighter` draw the gray that is kept through a mask again.
    // `coarser` and `finer` make the gray again where that changes how
    // fine it is, which depends on the memory the machine has for it.
    // `atkinson` shows the black and white bitmap, which the viewer made
    // when it started and kept on the disk.  These come last, so that the
    // activities before them are as they were.
    {"raising the viewer", "front:viewer away"},
    {"the viewer, blue: the picture made gray, and drawn through a blue-noise mask", "picture:blue away"},
    {"the viewer, ordered: the gray drawn through Bayer's mask", "picture:ordered away"},
    {"the viewer, coarser", "picture:coarser away"},
    {"the viewer, finer", "picture:finer away"},
    {"the viewer, darker: the gray drawn through the mask again", "picture:darker away"},
    {"the viewer, lighter: and again", "picture:lighter away"},
    {"the viewer, atkinson: the bitmap it dithered when it started, from the disk", "picture:atkinson away"},
    // HexaPaint's strokes and shapes, pulled with the pointer as the
    // desktop's checks pull them.  They come after the viewer's, so that
    // the activities before them are as they were.
    {"raising HexaPaint", "menu pick:paint away"},
    {"HexaPaint: the pencil pulled across the canvas", "pull:10,10,60,40 away"},
    {"HexaPaint: the brush, in gray", "tool:1 pattern:3 pull:20,60,100,70 away"},
    {"HexaPaint: a line", "tool:3 pull:5,145,230,5 away"},
    {"HexaPaint: an oval, and one filled",
     "tool:6 pull:30,80,110,140 tool:7 pattern:4 pull:130,100,220,145 away"},
    {NULL}};

// ---- the word, the file and the kind of an address

static word* WORDS;             // the image's words (words.h); and with `rom`, the words the machine compiled when it booted
static int words;
static long image_places;       // the number of instructions in the image as it was built
static const uint16_t* BUILT;   // with `rom`: the image as it was built.  Where it has no instruction, the machine compiled the code
static span* SPANS;             // the source files, and the code each one has (files.h)
static int spans;

// Returns the name of the word an address is in.  An address past the end
// of the image as it was built is in code that was defined at the prompt,
// and the text returned says so.
static const char* word_of(long at) {
    if (at >= image_places) return("(defined at the prompt)");
    return(word_at(WORDS, words, at));
}

// Returns the source file the code at an address came from.  A file that
// includes other files has their code inside its own, so the file is the
// smallest one that has the address.  Code that is in none of the system's
// files is the nucleus's own (nuc.fs).
static const char* file_of(long at) {
    const char* is = file_at(SPANS, spans, at);
    if (BUILT && at < image_places && !BUILT[at]) return("(compiled at the boot)");
    return(is ? is : at >= image_places ? "(defined at the prompt)" : "nuc.fs");
}

// The source files that draw, with commas between them, from the
// environment variable DRAWN.  draws() is true for an address in the code
// of one of them, in a word too long to be compiled in line.  cross.fs
// compiles that code on every machine, so two machines that draw the same
// things run the same instructions there.  A word that a compiler may put
// in line is left out: in line, its instructions run in the code that
// called it, and the two compilers do not put the same words in line.
// IN_LINE_MOST is the longest such word, with its exit (join.fs, small).
#define IN_LINE_MOST 4
static const char* DRAWN;
static bool draws(long at) {
    const char* file = DRAWN && !(BUILT && at < image_places && !BUILT[at]) ? file_at(SPANS, spans, at) : NULL;
    if (!file) return(false);
    size_t len = strlen(file);
    bool listed = false;
    for(const char* in = DRAWN; *in && !listed; in += strcspn(in, ",") + (in[strcspn(in, ",")] == ',')) {
        listed = strcspn(in, ",") == len && !strncmp(in, file, len);
    }
    long size = 0;
    for(int idx=0; listed && idx < words && WORDS[idx].at <= at; idx++) if (WORDS[idx].size) size = WORDS[idx].size;
    return(size > IN_LINE_MOST);
}

// Adds the words a machine compiled when it booted to WORDS.  The machine
// kept their names on its disk (words.h, kept_of), which is the copy
// deskvm.c made in the directory `out`.  Returns the number of names.
static long own_words(const char* tables, const char* out, size_t len) {
    static const char file[] = "/disk.img";
    char* path = room_for(strlen(out) + sizeof(file), 1);
    sprintf(path, "%s%s", out, file);
    fflush(machine.DISKS[0]);
    uint8_t* disk;
    size_t disk_len = file_bytes(path, &disk);
    word* kept = NULL;
    long kept_room = 0, nkept = kept_of((const uint8_t*)machine.memory, len, WORDS, words, disk, disk_len, &kept, 0, &kept_room);
    if (nkept) words = words_and((const uint8_t*)machine.memory, len, tables, kept, nkept, &WORDS);
    free(disk);
    free(path);
    return(nkept);
}

// Returns the kind of the instruction at an address.  A literal fetches or
// stores a variable if its shift field has the value that vm_opcodes.h
// names "var".
static const char* kind_of(long at) {
    instruction ins = *(instruction*)&machine.memory[at];
    bool variable = ins.lit.lit_f && !strcmp(LIT_SHIFT_REPR[ins.lit.lit_shifts], "var");
    if (ins.lit.lit_f) return(variable ? "variable fetch or store" : ins.lit.lit_add ? "literal add" : "literal push");
    return(ins.jmp.op_type == OP_TYPE_JMP ? "jump" : ins.jmp.op_type == OP_TYPE_CJMP ? "conditional branch" :
           ins.jmp.op_type == OP_TYPE_CALL ? "call" : "ALU");
}

// ---- the counts, totalled by file, word or kind

typedef struct { const char* of; double much, calls; } share;  // a name, the instructions charged to it, and its calls
static share* SHARES;           // the list grows as names are found (room.h)
static long shares, shares_room;

// Adds instructions and calls to the share with that name, creating the
// share if there is none.
static void shared(const char* of, double much, double calls) {
    long n = 0;
    while (n < shares && strcmp(SHARES[n].of, of)) n++;
    ONE_MORE(SHARES, shares, shares_room);
    if (n == shares) SHARES[shares++] = (share){ of, 0, 0 };
    SHARES[n].much += much;
    SHARES[n].calls += calls;
}

static int by_most(const void* a, const void* b) {
    double x = ((const share*)a)->much, y = ((const share*)b)->much;
    return(x < y ? 1 : x > y ? -1 : 0);
}

static long places;             // the number of addresses that have counts: RAN_TO, which grows as more code runs (counting.h)

// Totals the counts by file, word or kind, whichever `of` returns for an
// address, and prints the `most` largest totals.  If `each` is not 0, a
// total is printed divided by `each`.  Otherwise it is printed as a
// percentage of `whole`.
static void by(const char* what, const double* counts, const char* (*of)(long), int most, double whole, double each) {
    shares = 0;
    for(long at=0; at < places; at++) {
        if (counts[at] > 0) shared(of(at), counts[at], 0);
    }
    qsort(SHARES, shares, sizeof(share), by_most);
    printf("  %s", what);
    for(long n=0; n < shares && n < most; n++) {
        if (each) printf("%s %s %.0f", n ? "," : "", SHARES[n].of, SHARES[n].much / each);
        else printf("%s %s %.0f%%", n ? "," : "", SHARES[n].of, 100 * SHARES[n].much / whole);
    }
    printf("\n");
}

// ---- the readings

// Each array below has one entry for each address that has counts.  More
// addresses run as the work goes on, and AS_MANY() extends the arrays with
// zeros.
static uint64_t* last;          // the counts at the last reading
static uint64_t* counts;        // the increase in the counts since the last reading
static double* net;             // that increase, less what the loop's turns would have run with nothing happening
static double* work;            // the sum of `net` over all the activities so far
static double* a_turn;          // what one turn of the loop runs when nothing is happening
static long last_turns;         // the number of turns the loop had made at the last reading

// Takes a reading.  It sets `counts` to the increase since the last
// reading, and returns the number of turns the loop made in that time.
static long reading(void) {
    static long room[5];
    desk_screen();                      // let the machine take everything that was sent to it
    places = RAN_TO;
    AS_MANY(last, places, room[0]);
    AS_MANY(counts, places, room[1]);
    AS_MANY(net, places, room[2]);
    AS_MANY(work, places, room[3]);
    AS_MANY(a_turn, places, room[4]);
    for(long at=0; at < places; at++) counts[at] = RAN[at] - last[at], last[at] = RAN[at];
    long turns = deskvm_turns - last_turns;
    last_turns = deskvm_turns;
    return(turns);
}

// Prints the cells of a stack that were ever used.  The machine starts
// with every stack cell 0, and it does not clear a cell when the cell is
// dropped, so a cell that is not 0 was used.  One or two cells of 0
// between such cells do not end a range.
static void used(const char* stack, const int64_t* cells) {
    printf("  the %s stack:", stack);
    for(int at=0; at < STACK_CELLS; at++) {
        if (!cells[at]) continue;
        int end = at;
        for(int next=at + 1; next < STACK_CELLS && next <= end + 3; next++) if (cells[next]) end = next;
        printf(" cells %d to %d,", at, end);
        at = end;
    }
    printf(" of %d\n", STACK_CELLS);
}

// Performs an activity and prints its work: the increase in the counts
// since the last reading, less what the loop's turns would have run with
// nothing happening.
static const char* DETAIL;      // from the environment: the activities whose words are listed
static const char* ONLY;        // from the environment: the activities whose work is written, or NULL for all
static void did(const char* name, const char* does) {
    desk_does(does);
    desk_turns(12);
    long turns = reading();
    double total = 0, ran = 0, drawing = 0;
    bool written = !ONLY || strstr(name, ONLY);
    for(long at=0; at < places; at++) {
        net[at] = counts[at] - turns * a_turn[at];
        if (net[at] < 0) net[at] = 0;
        if (written) work[at] += net[at];
        total += net[at];
        ran += counts[at];
        if (net[at] > 0 && draws(at)) drawing += net[at];
    }
    printf("\n%s: %.0f instructions of work (%.0f run, %ld turns of the loop)\n", name, total, ran, turns);
    if (DRAWN) printf("  in the drawing: %.0f instructions (%s)\n", drawing, DRAWN);
    if (total <= 0) return;
    by("by file: ", net, file_of, 6, total, 0);
    by("by word: ", net, word_of, 9, total, 0);
    by("by kind: ", net, kind_of, 9, total, 0);
    if (DETAIL && strstr(name, DETAIL)) {               // list each word with its instructions and its calls
        shares = 0;
        for(long at=0; at < places; at++) {
            bool first = at < image_places && place_of(WORDS, words, word_of(at)) == at;
            if (net[at] > 0) shared(word_of(at), net[at], first ? net[at] : 0);
        }
        qsort(SHARES, shares, sizeof(share), by_most);
        for(long w=0; w < shares && w < 40; w++) {
            printf("    %-20s %12.0f %10.0f calls %8.1f each\n", SHARES[w].of, SHARES[w].much, SHARES[w].calls,
                   SHARES[w].much / (SHARES[w].calls > 1 ? SHARES[w].calls : 1));
        }
    }
}

// Dithers the picture to black and white, as the benchmark of the dither
// does (the target bench-dither): `file` is that benchmark's words
// (bench/dither.fs), which are typed in the Forth window, and the picture
// is then dithered at half its size by the word `half` of that file.  The
// viewer makes this bitmap once, when it starts, and keeps it on the disk,
// so nothing the viewer is asked afterwards dithers it again.  The picture
// is found on the disks by its label, which is the name of its file.
//
// The Forth window takes WINDOW_LINE characters of a line and drops the
// rest (term.fs, ladd).  The file is written to the width of a block's
// line, which is less (the target `wrap`), and a line that is longer than
// the window takes stops the program.  It also stops if the picture was
// not dithered: the work of dither-row, which dithers a row, is then
// nothing.
#define WINDOW_LINE 78
static void dithers(const char* file, const char* picture) {
    FILE* in = fopen(file, "r");
    if (!in) { perror(file); exit(EXIT_FAILURE); }
    char* text = NULL;
    char* typed = NULL;
    long room = 0;
    while (line_of(in, &text, &room)) {
        text[strcspn(text, "\r\n")] = '\0';
        if (strchr(text, '\'')) {
            fprintf(stderr, "%s has a line with a ' in it, which cannot be typed as an action: %s\n", file, text);
            exit(EXIT_FAILURE);
        }
        if (strlen(text) > WINDOW_LINE) {
            fprintf(stderr, "%s has a line of %zu characters, and the Forth window takes %d of a line: %s\n",
                    file, strlen(text), WINDOW_LINE, text);
            exit(EXIT_FAILURE);
        }
        if (*text) text_more(&typed, "'%s\r' ", text);
    }
    fclose(in);
    if (!typed) { fprintf(stderr, "%s has nothing to type\n", file); exit(EXIT_FAILURE); }
    const char* label = strrchr(picture, '/') ? strrchr(picture, '/') + 1 : picture;
    char* asked = NULL;
    text_more(&asked, "'label %s labelled drop half\r'", label);
    did("raising the Forth window, to dither in", "menu pick:forth away");
    did("the dither's words typed in the Forth window", typed);
    did("the picture dithered to black and white, at half its size", asked);
    long row = place_of(WORDS, words, "dither-row");
    if (row < 0 || row >= places || net[row] <= 0) {
        fprintf(stderr, "the picture was not dithered: dither-row did not run after %s was typed in the Forth window\n", file);
        exit(EXIT_FAILURE);
    }
    free(text), free(typed), free(asked);
}

int main(int argc, char *argv[]) {
    bool rom = argc == 10 && !strcmp(argv[9], "rom");
    if (argc != 9 && !rom) {
        fprintf(stderr, "Usage: %s IMAGE.hex IMAGE.tables IMAGE.sizes DISK.img PICTURES.img PICTURE.tiff FORTH OUT [rom]\n",
                argv[0]);
        return(1);
    }
    alarm(1800);                // kill the program if the machine never stops
    uint8_t* image;
    size_t len = load_image(argv[1], &image);
    image_places = len / 2;
    words = words_of(image, len, argv[2], &WORDS);
    spans = files_of(argv[3], &SPANS);
    tables_are(argv[7]);

    desk on = deskvm_start(argv[1], argv[4], argv[5], argv[6], argv[8], true, rom);
    if (!desk_begins(&on)) {
        fprintf(stderr, "the desktop did not come up with its windows where they are to start\n");
        return(1);
    }
    if (rom) {
        BUILT = (const uint16_t*)image;
        if (!own_words(argv[2], argv[8], len)) {
            fprintf(stderr, "the machine kept no names for the words it compiled when it booted\n");
            return(1);
        }
    }
    long turns = reading();
    double all = 0;
    for(long at=0; at < places; at++) all += counts[at];
    printf("booting, with the picture dithered: %.0f instructions, %ld turns of the loop\n", all, turns);

    // Measure what one turn of the loop runs when nothing is happening.
    desk_turns(200);
    turns = reading();
    all = 0;
    for(long at=0; at < places; at++) a_turn[at] = (double)counts[at] / turns, all += a_turn[at];
    printf("\na turn of the event loop with nothing happening: %.0f instructions\n", all);
    by("by word: ", a_turn, word_of, 9, all, 1);

    DETAIL = getenv("DETAIL");
    ONLY = getenv("ONLY");
    DRAWN = getenv("DRAWN");
    for(int n=0; DONE[n].name; n++) did(DONE[n].name, DONE[n].does);
    if (getenv("DITHERS")) dithers(getenv("DITHERS"), argv[6]);

    printf("\nthe cells of each stack that were used:\n");
    used("data", machine.DSTACK);
    used("return", machine.RSTACK);

    static const char file[] = "/desktop.counts";
    char* path = room_for(strlen(argv[8]) + sizeof(file), 1);
    sprintf(path, "%s%s", argv[8], file);
    return(work_written(path, work, a_turn, places) ? 0 : 1);
}
