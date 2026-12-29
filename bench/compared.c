//
// compared WAS WAS.work IS IS.work [--booted MEMORY DISK.img]
//
// Compares two measurements of the same work, word by word.
//
// WAS and IS are each a directory that holds an image and its names
// (nuc.hex, nuc.tables).  It is either a directory an image is built in
// (build/16), or one an image was kept in
// (build/kept/IMAGE-AS-IT-IS/image, util/keep.c).  Each .work file gives
// the number of times each instruction of that image ran (work.h).  A
// counting VM writes it, and it is kept beside the image.
//
// The totals alone do not show what a change did, and the two images
// cannot be compared address by address, because a change moves every
// word after it.  Words are matched by name instead.  Each image's counts
// are totalled by the word each address is in, and the two totals for a
// word are printed side by side.  A word is charged for its own
// instructions that ran, and not for the words it calls.  So a word that
// is called less often has a smaller total of its own, and the word that
// calls it less often has fewer instructions run as well.  (paths.txt,
// which is kept too, gives the cost of a word with everything it calls.)
// All the words with one name are reported on one line.
//
// It prints the total each image ran, in instructions and in cycles
// (cycles.h).  Then it prints every word that ran in either image, ordered
// by how much its cycles changed, with the word's length in each image.
// A word whose length differs was compiled differently after the change.
// If only one image has a word, the other image's columns are blank.  If
// both have it and it ran in only one, the other's columns are 0.
//
// It fails if every word has the same length and ran the same number of
// times in both images, because then there was nothing to compare: the
// same image and the same work were given twice.
//
// compared WAS WAS.work IS IS.work --booted MEMORY DISK.img
//
// The same, where IS is the image a machine booted from, and the machine
// compiled the rest of its system from its disk (doc/boot.md).  The words
// it compiled are in its memory and their names are on its disk, so both
// are given: MEMORY is the machine's memory when it had booted, and
// DISK.img its disk as it left it.  WAS is then the same system as
// cross.fs compiles it, and the report sets a word the machine compiled
// beside cross.fs's word of the same name, in the same work.
//
// compared WAS IS
//
// Compares the two images' words by length alone, whether or not any work
// ran them.  It prints each word whose length differs, the ones that grew
// most first, and then how many words grew and how many shrank, and by how
// many instructions.  After those it prints the words that only IS has and
// the words that only WAS has, the longest first, each with its length, and
// how many instructions each list is: code that a change added or took out
// is in those two lists and not among the words that grew.  It fails if no
// word's length differs and each image has only words the other has.
//
// compared --profiles WAS.txt IS.txt
//
// Sets two profiles of the desktop side by side, an activity to a line
// (bench/profile.c): the instructions of work it was in each, the change,
// and the turns of the event loop it took in each.  The total of two
// profiles hides an activity that did something else in one of them, as
// paging through the Words window does on a machine whose dictionary is
// laid out another way.  Where the profiles say what each activity ran in
// the code that draws (DRAWN, bench/profile.c), an activity that ran the
// same there in both, in the same turns, drew the same things: those
// activities are like for like, and they are totalled by themselves.  A
// difference of up to DREW_APART of the drawing's instructions still
// counts as the same, and is printed: one machine may take a region from
// the heap where the other finds one free.  It fails if the two have no
// activity in common, or if none drew the same.
//

#include <math.h>
#include "../util/fuse.h"
#include "../util/cut.h"
#include "../util/kinds.h"
#include "cycles.h"
#include "work.h"

typedef struct {
    char name[NAME_ROOM];
    double ran[2], cycles[2];           // instructions run and cycles, in WAS ([0]) and in IS ([1])
    long size[2];                       // the word's length in instructions, in each image
    char in[2];                         // non-zero if the image has the word
} line;

static line* LINES;
static long lines, lines_room;
static double all_ran[2], all_cycles[2];

// Returns the line for a name, creating it if there is none.
static line* line_named(const char* name) {
    for(long n=0; n < lines; n++) if (!strcmp(LINES[n].name, name)) return(&LINES[n]);
    ONE_MORE(LINES, lines, lines_room);
    line* is = &LINES[lines++];
    memset(is, 0, sizeof(line));
    snprintf(is->name, sizeof(is->name), "%s", name);
    return(is);
}

// Returns the name that the code a word names is reported under.  Several
// words can name the same code, and the first of them does.  For a booted
// machine it is the first of them that the other image has a word of, if
// there is one: a definition can have a header of another name (header
// F-BOLD : code-bold), and cross.fs's word is under one of the two.
static const char* called(const word* words, int n, int w, int which, bool booted) {
    int first = w;
    while (first > 0 && words[first - 1].at == words[w].at) first--;
    for(int k=first; booted && k < n && words[k].at == words[w].at; k++) {
        for(long l=0; l < lines; l++) if (LINES[l].in[!which] && !strcmp(LINES[l].name, words[k].name)) return(words[k].name);
    }
    return(words[first].name);
}

// Totals one image's counts by word, and each word's length.  `which` is 0
// for WAS and 1 for IS.  If `counts` is NULL, only the lengths are taken.
// `memory` and `disk`, if they are given, are of a machine that booted
// from the image: its memory when it had booted, and the disk as it left
// it.  The machine's memory then has the code, and its words are the
// image's and the ones it compiled, whose names it kept on the disk
// (words.h, kept_of).
static void weigh(int which, const char* dir, const char* counts, const char* memory, const char* disk) {
    cut_image m;
    char* hex = NULL;
    char* tables = NULL;
    double* work;
    text_more(&hex, "%s/nuc.hex", dir);
    text_more(&tables, "%s/nuc.tables", dir);
    cut(&m, hex, tables);
    const uint16_t* code = m.code;
    word* words = m.words;
    int n = m.n;
    if (memory) {
        uint8_t* is;
        uint8_t* left;
        size_t len = m.instructions * sizeof(uint16_t), is_len = file_bytes(memory, &is), left_len = file_bytes(disk, &left);
        uint64_t pages = data_called(tables, "pages");
        if (is_len < len || !left_len || !pages) {
            fprintf(stderr, "compared: %s is to be the memory of a machine that booted from %s, and %s its disk\n", memory, hex, disk);
            exit(EXIT_FAILURE);
        }
        word* kept = NULL;
        long kept_room = 0, nkept = kept_of(is, len, m.words, m.n, left, left_len, &kept, 0, &kept_room);
        if (!nkept) {
            fprintf(stderr, "compared: %s has no names that the machine kept for the words it compiled\n", disk);
            exit(EXIT_FAILURE);
        }
        n = words_and(is, len, tables, kept, nkept, &words);
        for(int w=0; w < n; w++) {              // a word the machine compiled ends where its page's code does
            long made = compiled_of((const uint8_t*)m.code, is, pages, &words[w]);
            if (made) words[w].size = made;
        }
        code = (const uint16_t*)is;
        free(left);
    }
    free(hex);
    free(tables);
    for(int w=0; w < n; w++) {
        line* l = line_named(called(words, n, w, which, memory != NULL));
        l->in[which] = 1;
        l->size[which] += words[w].size;
    }
    if (!counts) return;
    long counted = work_read(counts, &work, NULL);
    if (!counted) exit(EXIT_FAILURE);
    long places = m.instructions < counted ? m.instructions : counted;
    int w = -1;
    for(long at=0; at < places; at++) {
        while (w + 1 < n && words[w + 1].at <= at) w++;
        if (!code[at] || work[at] == 0) continue;       // there is no instruction here: code that ran here was compiled at the prompt
        line* l = line_named(w < 0 ? "(before any word)" : called(words, n, w, which, memory != NULL));
        double cycles = work[at] * cycles_of(ins_of(code[at]), NUMBER_IN[code[at]].does == FETCHES_AT_IT);
        l->ran[which] += work[at];
        l->cycles[which] += cycles;
        all_ran[which] += work[at];
        all_cycles[which] += cycles;
    }
}

static double change_of(const line* l) { return(l->cycles[1] - l->cycles[0]); }

// Orders the words by how much longer each is in IS, the one that grew
// most first.
static int by_growth(const void* a, const void* b) {
    const line* x = a;
    const line* y = b;
    long grew = x->size[1] - x->size[0], grew_too = y->size[1] - y->size[0];
    if (grew != grew_too) return(grew < grew_too ? 1 : -1);
    return(strcmp(x->name, y->name));
}

// Prints the words that only one image has and that have code, the longest
// first, each with its length.  `which` is the image that has them: 0 for
// WAS and 1 for IS.  LINES is in order of growth, where a word only IS has
// grew by its length and a word only WAS has shrank by its length, so the
// longest are first in that order for IS and last for WAS.  Stores in
// `*long_in_all` the instructions they are, and returns how many there are.
static long only_in(int which, long* long_in_all) {
    long found = 0;
    *long_in_all = 0;
    for(long k=0; k < lines; k++) {
        const line* l = &LINES[which ? k : lines - 1 - k];
        if (!l->in[which] || l->in[!which] || !l->size[which]) continue;
        if (!found++) printf("\n%-24s %6s\n", which ? "only the second has" : "only the first has", "long");
        printf("%-24s %6ld\n", l->name, l->size[which]);
        *long_in_all += l->size[which];
    }
    return(found);
}

// Prints each word that both images have and whose length differs, then
// the words that only one image has, and the totals.  Returns the number
// of words printed.
static long lengths(void) {
    long differ = 0, grew = 0, shrank = 0, more = 0, fewer = 0;
    qsort(LINES, lines, sizeof(line), by_growth);
    printf("%-24s %6s %6s\n", "word", "long:", "is");
    for(long n=0; n < lines; n++) {
        const line* l = &LINES[n];
        if (!l->in[0] || !l->in[1] || l->size[0] == l->size[1]) continue;
        printf("%-24s %6ld %6ld\n", l->name, l->size[0], l->size[1]);
        differ++;
        if (l->size[1] > l->size[0]) grew++, more += l->size[1] - l->size[0];
        else shrank++, fewer += l->size[0] - l->size[1];
    }
    long added, gone;
    long new_words = only_in(1, &added), old_words = only_in(0, &gone);
    printf("\n%ld words are longer, by %ld instructions; %ld are shorter, by %ld\n", grew, more, shrank, fewer);
    printf("%ld words are only in the second, %ld instructions; %ld are only in the first, %ld\n",
           new_words, added, old_words, gone);
    printf("in all the second has %+ld instructions\n", more - fewer + added - gone);
    return(differ + new_words + old_words);
}

static int by_change(const void* a, const void* b) {
    double x = fabs(change_of(a)), y = fabs(change_of(b));
    if (x != y) return(x < y ? 1 : -1);
    return(strcmp(((const line*)a)->name, ((const line*)b)->name));
}

// Prints one image's figure for a word, or blanks if the image does not
// have the word.
static void figure(int has, int width, double is) {
    if (has) printf(" %*.0f", width, is);
    else printf(" %*s", width, "");
}

#define DREW_APART 0.0001               // the share of the drawing's instructions by which two machines may differ and
                                        // still have drawn the same.  It is a choice

// An activity of a profile (bench/profile.c): its name, the instructions
// of work it was in each profile, and the turns of the event loop it took.
typedef struct {
    char* name;
    double work[2];
    long turns[2];
    char in[2];
    double drawing[2];                  // the instructions of its work that ran in the code that draws
    char drew[2];                       // non-zero if the profile gives that
} activity;

static activity* DID;
static long did, did_room;

// Reads a profile's activities.  A line for one is its name, a colon, and
// `N instructions of work (M run, T turns of the loop)`.  Returns how many
// the profile has.
static long activities_of(int which, const char* profile) {
    static const char marks[] = " instructions of work (";
    FILE* in = fopen(profile, "r");
    if (!in) { perror(profile); exit(EXIT_FAILURE); }
    char* text = NULL;
    long room = 0, found = 0, last = -1;
    while (line_of(in, &text, &room)) {
        double drawing;
        if (last >= 0 && sscanf(text, "  in the drawing: %lf", &drawing) == 1) {     // of the activity on the line before
            DID[last].drawing[which] = drawing;
            DID[last].drew[which] = 1;
            continue;
        }
        char* mark = strstr(text, marks);
        if (!mark) continue;
        char* colon = mark;
        while (colon > text && !(colon[0] == ':' && colon[1] == ' ')) colon--;
        double run;
        long turns;
        if (colon == text || sscanf(mark + sizeof(marks) - 1, "%lf run, %ld turns", &run, &turns) != 2) continue;
        *colon = '\0';
        long n = 0;
        while (n < did && strcmp(DID[n].name, text)) n++;
        if (n == did) {
            ONE_MORE(DID, did, did_room);
            memset(&DID[did], 0, sizeof(activity));
            text_more(&DID[did++].name, "%s", text);
        }
        DID[n].work[which] = strtod(colon + 2, NULL);
        DID[n].turns[which] = turns;
        DID[n].in[which] = 1;
        last = n;
        found++;
    }
    fclose(in);
    free(text);
    return(found);
}

// Prints two profiles' activities side by side, in the first one's order.
static int profiles(const char* was, const char* is) {
    if (!activities_of(0, was) || !activities_of(1, is)) {
        fprintf(stderr, "compared: %s and %s are each to be a profile with activities in it\n", was, is);
        return(1);
    }
    double all[2] = { 0, 0 }, same[2] = { 0, 0 };
    long both = 0, alike = 0, drawn = 0;
    printf("was  %s\nis   %s\n\n", was, is);
    printf("%-80s %12s %12s %9s %7s %6s  %s\n", "activity", "work: was", "is", "change", "turns:", "is", "drew");
    for(long n=0; n < did; n++) {
        const activity* a = &DID[n];
        printf("%-80.80s", a->name);
        figure(a->in[0], 12, a->work[0]);
        figure(a->in[1], 12, a->work[1]);
        if (a->in[0] && a->in[1] && a->work[0] > 0) {
            printf(" %+8.2f%%", 100 * (a->work[1] - a->work[0]) / a->work[0]);
            both++, all[0] += a->work[0], all[1] += a->work[1];
        } else {
            printf(" %9s", "");
        }
        figure(a->in[0], 7, (double)a->turns[0]);
        figure(a->in[1], 6, (double)a->turns[1]);
        // An activity drew the same in both if the loop took the same turns
        // and the code that draws ran the same instructions for it, or
        // within DREW_APART of the same: a region taken from the heap on
        // one machine and found free on the other is a few instructions.
        if (a->in[0] && a->in[1] && a->drew[0] && a->drew[1]) {
            double apart = a->drawing[1] - a->drawing[0], most = a->drawing[0] > a->drawing[1] ? a->drawing[0] : a->drawing[1];
            drawn++;
            if (a->turns[0] == a->turns[1] && fabs(apart) <= DREW_APART * most) {
                if (apart == 0) printf("  the same");
                else printf("  the same but for %+.0f", apart);
                alike++, same[0] += a->work[0], same[1] += a->work[1];
            } else {
                printf("  %+.0f", apart);
            }
        }
        putchar('\n');
    }
    if (!both) {
        fprintf(stderr, "compared: the two profiles have no activity in common\n");
        return(1);
    }
    printf("\n%-80s %12.0f %12.0f %+8.2f%%\n", "all the activities both have", all[0], all[1], 100 * (all[1] - all[0]) / all[0]);
    if (!drawn) return(0);
    // The activities that drew the same did the same thing on both
    // machines, and their work is the like for like.  The test fails if
    // there are none, since nothing was then compared like for like.
    if (!alike) {
        fprintf(stderr, "compared: no activity drew the same in both profiles: nothing is like for like\n");
        return(1);
    }
    printf("%-80s %12.0f %12.0f %+8.2f%%\n", "the activities that drew the same, which are like for like", same[0], same[1],
           100 * (same[1] - same[0]) / same[0]);
    printf("\ndrew: `the same` where the loop took the same turns in both and the code that draws ran the same instructions,\n"
           "or within %g of them; if not, how many more instructions it ran in the second.  %ld of %ld activities drew the same.\n",
           DREW_APART, alike, drawn);
    return(0);
}

int main(int argc, char *argv[]) {
    int booted = argc == 8 && !strcmp(argv[5], "--booted");
    if (argc == 4 && !strcmp(argv[1], "--profiles")) return(profiles(argv[2], argv[3]));
    if (argc != 5 && argc != 3 && !booted) {
        fprintf(stderr, "usage: compared WAS WAS.work IS IS.work [--booted MEMORY DISK.img]\n"
                        "       compared WAS IS\n"
                        "       compared --profiles WAS.txt IS.txt\n"
                        "  WAS and IS: each a directory with nuc.hex and nuc.tables in it\n");
        return(1);
    }
    int by_length = argc == 3;
    const char* is_in = by_length ? argv[2] : argv[3];
    // Both images must be for the same machine, which is recorded beside
    // each image.  Reading an image for a different machine stops the
    // program (util/image.h).  An image that was kept before images
    // recorded their machine is taken to be for the other image's machine.
    char* was = NULL;
    char* is = NULL;
    text_more(&was, "%s/nuc.hex", argv[1]);
    text_more(&is, "%s/nuc.hex", is_in);
    if (!machine_of(is)) machine_from(was);
    free(was);
    free(is);
    get_ready();
    list_kinds();
    if (by_length) {
        weigh(0, argv[1], NULL, NULL, NULL);
        weigh(1, is_in, NULL, NULL, NULL);
        if (lengths()) return(0);
        fprintf(stderr, "compared: both have the same words, each as long in both: there is nothing to compare\n");
        return(1);
    }
    weigh(0, argv[1], argv[2], NULL, NULL);
    weigh(1, argv[3], argv[4], booted ? argv[6] : NULL, booted ? argv[7] : NULL);

    printf("was  %s, %s: %.0f instructions run, %.0f cycles\n", argv[1], argv[2], all_ran[0], all_cycles[0]);
    printf("is   %s, %s: %.0f instructions run, %.0f cycles\n", argv[3], argv[4], all_ran[1], all_cycles[1]);
    printf("the change: %+.0f instructions (%+.2f%%), %+.0f cycles (%+.2f%%)\n\n",
           all_ran[1] - all_ran[0], all_ran[0] ? 100 * (all_ran[1] - all_ran[0]) / all_ran[0] : 0,
           all_cycles[1] - all_cycles[0], all_cycles[0] ? 100 * (all_cycles[1] - all_cycles[0]) / all_cycles[0] : 0);

    qsort(LINES, lines, sizeof(line), by_change);
    long changed = 0;
    for(long n=0; n < lines; n++) {
        const line* l = &LINES[n];
        if (change_of(l) != 0 || l->ran[0] != l->ran[1] || l->size[0] != l->size[1]) changed++;
    }
    if (!changed) {
        fprintf(stderr, "compared: every word is as long and ran the same in both: there is nothing to compare\n");
        return(1);
    }
    printf("%-24s %12s %12s %12s %8s %12s %12s %6s %6s\n", "word", "cycles: was", "is", "change", "of all",
           "run: was", "is", "long:", "is");
    for(long n=0; n < lines; n++) {
        const line* l = &LINES[n];
        if (l->ran[0] == 0 && l->ran[1] == 0) continue;
        printf("%-24s", l->name);
        figure(l->in[0], 12, l->cycles[0]);
        figure(l->in[1], 12, l->cycles[1]);
        printf(" %+12.0f %+7.2f%%", change_of(l), all_cycles[0] ? 100 * change_of(l) / all_cycles[0] : 0);
        figure(l->in[0], 12, l->ran[0]);
        figure(l->in[1], 12, l->ran[1]);
        figure(l->in[0], 6, (double)l->size[0]);
        figure(l->in[1], 6, (double)l->size[1]);
        putchar('\n');
    }
    return(0);
}
