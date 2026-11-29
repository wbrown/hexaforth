//
// pairs type IMAGE.hex IMAGE.tables            prints the input to type at the nucleus
// pairs read IMAGE.hex OUTPUT                  checks what the nucleus answered
// pairs seen IMAGE.hex TYPED                   checks what it joined in the system's code
// pairs never IMAGE.hex QUESTIONS              what a table of kinds that never join would spare a boot
//
// Every mode works on the machine the image was built for: the step runs
// with that machine's cell size.
//
// The nucleus computes the single instruction equivalent to two
// instructions, or to three (forth/compose.fs).  This program gives it
// every pair of instructions it can be given, and every run of three
// named instructions, and checks each answer against the machine's step.
//
// The instructions the nucleus can be given are the named ones
// (vm_opcodes.h), because those are what a person types, plus the result
// of joining any two instructions it can be given: after a join, the
// nucleus tries to join the result with the instruction before it.  The
// expected answer for a run comes from the step (vm_step.h), which fuse.h
// runs on terms.  It is the instruction cross.fs compiles for that run.
//
// `type` prints lines to type at the image's prompt.  The lines put the
// instructions in a table, which is allocated in the memory above the
// image because the nucleus's data area has no room for it.  They define a
// word that calls compose.fs's jtwo on every pair in the table, and its
// jthree on every run of three named instructions, and prints each result
// that is one instruction: the table indexes of the two or three
// instructions, and then the result.  jtwo and jthree have no dictionary
// header, so their addresses come from the image's labels.
//
// `read` reports, for the pairs and then for the runs of three:
//
//   how many the step shows are equivalent to one instruction
//   of those, how many the nucleus answered with exactly the instruction
//     cross.fs compiles, how many with a different equivalent instruction,
//     and how many it did not join
//   how many answers are not equivalent to the run.  Each of these is
//     printed, and is a bug.
//
// Before the nucleus asks its model about two instructions it looks in a
// table of the kinds of instruction that are never one instruction
// together (never?, join.fs; util/joins.c makes the table).  The word that
// is typed asks that table about every pair too, and `read` reports how
// many pairs it says no to, and how many of those the model makes one
// instruction of.  Each of those is printed, and is a bug.
//
// It fails if any answer was wrong, if the table said no to a pair the
// model answers or to no pair at all, or if nothing was compared.
//
// `seen` checks against the step what the nucleus joined when the
// system's own source was typed at it.  TYPED is the file `typed read`
// prints, which the target `peephole` keeps.  It checks every place where
// the nucleus replaced instructions with other instructions: ALU
// instructions, literals and the instructions that fetch or store a
// variable, however many there are on each side.  For the joins of ALU
// instructions that leave one instruction or none, it reports how often
// the result was exactly the instruction cross.fs compiles, and how often
// a different equivalent one, and lists each of the different ones beside
// what cross.fs compiles.
//
// Some of the nucleus's rules hold only after a particular instruction:
// `false =` is `invert` after an instruction that leaves a flag.  TYPED
// records the instruction before each join.  A join that is not equivalent
// on its own is checked again with that instruction in front of both
// sides, and counted separately.
//
// A join the step cannot follow is counted and not checked.
//
// It fails if any result is not equivalent to the run, or if there were no
// joins to check.
//
// `never` measures what such a table spares, for each choice of the bits
// that make a kind.  Most of what the model is asked has no answer
// (bench/asked.c, whose file of a boot's questions is QUESTIONS), and the
// model steps the instructions to find that out.  A table says so first:
// take a kind to be some of the bits of an instruction, and give the
// table a bit for each pair of kinds, set if any first instruction of the
// one kind and any second of the other are one instruction.  Where the
// bit is clear there is no answer, whatever the two instructions are.
// The nucleus's table is of one choice (FIRST_KIND, SECOND_KIND,
// util/joins.c), and the questions a boot's model is asked are the ones
// that table let through.  The step is asked about
// every pair of effects an instruction can have, the first of an
// instruction that does not return.  An instruction the step cannot
// follow reads or writes a port, and counts as never one instruction with
// another, as the model has it.  For several choices of what a kind is,
// and then adding a bit at a time, the report gives the table's size and
// how much of the boot's unanswered questions of two it says no to.  It
// fails if the model answered a question that the step says has no
// answer.
//

#include "fuse.h"
#include "one.h"
#include "image.h"
#include "words.h"

static int MEETS[EVERY_WORD];           // 1 for each instruction the nucleus can be given
static uint16_t MET[EVERY_WORD];        // those instructions, in the order they were found
static int met;                         // how many there are
static int named_ones;                  // the first named_ones entries of MET are the named instructions

static void meet(uint16_t x) {
    if (MEETS[x]) return;
    MEETS[x] = 1;
    MET[met++] = x;
}

// The single instruction cross.fs compiles for a run is one_of's (one.h).
static uint16_t two(uint16_t a, uint16_t b) {
    uint16_t run[2] = { a, b };
    return(one_of(run, 2));
}

// Returns 1 if two runs are equivalent on the step.  The final states
// include where each run returns to, so a run that returns is equivalent
// only to another that returns.
static int same_runs(const uint16_t* a, int alen, const uint16_t* b, int blen) {
    named x, y;
    forget();
    uint64_t left = names(a, alen, &x);
    return(left && names(b, blen, &y) == left && same_named(&x, &y));
}

// Returns 1 if the step can follow a run to its end.  It cannot follow an
// instruction it does not model, or a run that goes on after a return.
static int followed(const uint16_t* run, int len) {
    named m;
    forget();
    return(names(run, len, &m) != 0);
}

// Returns 1 if an instruction is equivalent to a run.
static int does(uint16_t y, const uint16_t* run, int len) {
    if (alu_at[y] < 0 || returns(y) != returns(run[len - 1])) return(0);
    named a, b;
    forget();
    uint64_t left = names(run, len, &a);
    return(left && names(&y, 1, &b) == left && same_named(&a, &b));
}

// Fills MET with the named instructions, and then with the result of
// joining any two instructions already in it, until no join gives a new
// one.  Of the instructions that return, only `exit` is included, because
// it is the only one a person types.  The nucleus tries to join `exit`
// with the instruction before it, and then to join that result with the
// instruction before that.
static void meet_all(void) {
    uint16_t the_exit = ins_named("exit");
    for(word_node* w = FORTH_WORDS; w->repr && strlen(w->repr); w++) {
        if (w->num_ins != 1) continue;
        uint16_t ins = *(uint16_t*)&w->ins[0];
        if (alu_at[ins] >= 0 && (!returns(ins) || ins == the_exit)) meet(ins);
    }
    named_ones = met;
    for(int done=0; done < met; done++) {
        for(int other=0; other <= done; other++) {
            uint16_t y = two(MET[done], MET[other]);
            if (y) meet(y);
            if (other != done && (y = two(MET[other], MET[done]))) meet(y);
        }
    }
}

// Counts of the nucleus's answers for a set of runs:
//
//   are      runs the step shows are equivalent to one instruction
//   very     answers that are exactly the instruction cross.fs compiles
//   other    answers that are a different equivalent instruction
//   missed   runs equivalent to one instruction that the nucleus did not
//            join
//   wrong    answers that are not equivalent to the run
//   said     runs the nucleus gave any answer for
typedef struct { long are, very, other, missed, wrong, said; } tally;

// Checks the nucleus's answer for one run against the step, and counts it
// in the tally.  `said` is the answer, or 0 if the nucleus gave none.  A
// wrong answer is printed.
static void hold(tally* t, const uint16_t* run, int len, uint16_t said) {
    uint16_t is = one_of(run, len);
    t->are += is != 0;
    if (!said) { t->missed += is != 0; return; }
    t->said++;
    if (said == is) { t->very++; return; }
    if (does(said, run, len)) { t->other++; return; }
    t->wrong++;
    printf("WRONG: the nucleus makes %04x of", said);
    for(int idx=0; idx < len; idx++) printf(" %04x", run[idx]);
    if (is) printf(", which are %04x", is);
    printf("\n");
}

static void say(const char* what, const tally* t) {
    printf("%s that are one instruction: %ld\n", what, t->are);
    printf("  the nucleus gave the very instruction for %ld, another that does the same for %ld, and none for %ld\n",
           t->very, t->other, t->missed);
    printf("  it was wrong of %ld\n", t->wrong);
}

// Prints an instruction's name, or its number in hex if it has no name.
static void say_ins(uint16_t ins) {
    const char* name = word_of(ins);
    if (name) printf(" %s", name);
    else printf(" $%04x", ins);
}

// Checks against the step everything the nucleus joined in the system's
// code, as recorded in the file `typed`.  Returns the program's exit
// status.
static int seen(const char* typed) {
    FILE* in = fopen(typed, "r");
    if (!in) { perror(typed); return(1); }
    uint16_t nothing = ins_named("noop");
    number_set had = {0};
    long times = 0, very = 0, other = 0, wrong = 0, different = 0, others = 0;
    long after_one = 0;                 // joins that are equivalent only after the instruction before them
    long to_more = 0;                   // joins of ALU instructions that leave two instructions or more
    long numbered = 0;                  // joins that contain a literal or a variable's instruction
    long not_followed = 0;              // joins the step cannot follow
    char* line = NULL;
    long room = 0;
    while (line_of(in, &line, &room)) {
        const char* bar = line + strcspn(line, " ");        // start after the word's name, which may itself contain a bar
        for(int n=0; n < 4 && bar; n++) bar = strchr(bar + 1, '|');
        for(const char* rest = bar ? bar + 1 : NULL; rest; ) {
            rest += strspn(rest, " \n");
            size_t len = strcspn(rest, " \n");
            if (!len) break;
            // run[0] is the instruction before the join, if there is one.
            // The instructions that went in follow it from run[1], and
            // `made` has the same first instruction and then the ones that
            // came out.
            uint16_t run[RUN], made[RUN];
            int n = 0, out = 0, before = 0, after = 0, alu_only = 1;
            for(const char* at = rest; at < rest + len; ) {
                if (*at == '>') { after = 1; at++; continue; }
                if (*at == ',') { at++; continue; }
                char* end;
                uint16_t ins = (uint16_t)strtol(at, &end, 16);
                int* count = after ? &out : &n;
                if (end == at || 1 + *count == RUN) {
                    fprintf(stderr, "pairs: %s has a join that is not instructions in hex, or is longer than a run: %.*s\n",
                            typed, (int)len, rest);
                    fclose(in);
                    return(1);
                }
                at = end;
                if (*end == ':') {
                    before = 1;
                    run[0] = made[0] = ins;
                    at++;
                    continue;
                }
                alu_only &= alu_at[ins] >= 0;
                (after ? made : run)[1 + (*count)++] = ins;
            }
            rest += len;
            if (!out) made[1 + out++] = nothing;
            if (!n || !followed(run + 1, n) || !followed(made + 1, out)) { not_followed++; continue; }
            int alone = same_runs(run + 1, n, made + 1, out);
            if (!alone && before && !followed(run, n + 1)) { not_followed++; continue; }
            times++;
            if (!alone && !(before && same_runs(run, n + 1, made, out + 1))) {
                wrong++;
                printf("WRONG: the nucleus replaced");
                for(int idx=0; idx < n; idx++) printf(" %04x", run[1 + idx]);
                printf(" with");
                for(int idx=0; idx < out; idx++) printf(" %04x", made[1 + idx]);
                if (before) printf(", after %04x", run[0]);
                printf(", and the two are not equivalent\n");
                continue;
            }
            after_one += !alone;
            if (!alu_only) { numbered++; continue; }
            if (out > 1) { to_more++; continue; }
            if (!alone) continue;
            uint16_t said = made[1], is = one_of(run + 1, n);
            uint64_t key = mix(n, said);
            for(int idx=0; idx < n; idx++) key = mix(key, run[1 + idx]);
            int first = !already_in(&had, key);
            different += first;
            if (said == is) { very++; continue; }
            other++;
            if (!first) continue;
            others++;
            printf("differs from cross.fs:");
            for(int idx=0; idx < n; idx++) say_ins(run[1 + idx]);
            printf(" becomes");
            say_ins(said);
            printf(" in the nucleus, and");
            if (is) say_ins(is); else printf(" stays as written");
            printf(" in cross.fs\n");
        }
    }
    fclose(in);
    printf("joins the nucleus made in the system's code, checked against the step: %ld, of which %ld are wrong\n", times, wrong);
    printf("  %ld are of ALU instructions, leave one instruction or none, and are equivalent on their own (%ld distinct joins)\n",
           very + other, different);
    printf("    %ld give the instruction cross.fs compiles, and %ld give a different equivalent one (%ld distinct)\n",
           very, other, others);
    printf("  %ld are of ALU instructions and leave two instructions or more\n", to_more);
    printf("  %ld contain a number or a variable's instruction\n", numbered);
    printf("  %ld are equivalent only after the instruction before them\n", after_one);
    printf("  %ld more joins are not checked, because the step cannot follow them\n", not_followed);
    if (!times) {
        fprintf(stderr, "pairs: %s records no joins that can be checked\n", typed);
        return(1);
    }
    return(wrong ? 1 : 0);
}

// ---- never: kinds of instruction that are never one instruction together

// A question of two instructions that a boot asked the nucleus's model
// (bench/asked.c): the instructions, the answer or 0, how often it was
// asked, and the instructions run to answer it.
typedef struct { uint16_t a, b, answer; long asked; double work; } asked_two;
static asked_two* ASKED;
static long nasked, asked_room;

// The bits of an ALU instruction that are fields (vm_instruction.h), each
// with its name.  A mask is made by setting a field to all ones, so the
// places of the bits come from the definition.
typedef struct { uint16_t bits; const char* name; } field;
static field FIELDS[6];
static void list_fields(void) {
    instruction in = {0}, op = {0}, out = {0}, d = {0}, r = {0}, ret = {0};
    in.alu.in_mux = 3, op.alu.alu_op = 15, out.alu.out_mux = 3, d.alu.dstack = -1, r.alu.rstack = -1, ret.alu.r_eip = 1;
    const field are[6] = {
        { *(uint16_t*)&in, "input" }, { *(uint16_t*)&op, "operation" }, { *(uint16_t*)&out, "result" },
        { *(uint16_t*)&d, "data stack" }, { *(uint16_t*)&r, "return stack" }, { *(uint16_t*)&ret, "return" },
    };
    memcpy(FIELDS, are, sizeof(FIELDS));
}

// Returns the mask of the fields named, which are separated by `+`.
static uint16_t fields_of(const char* names) {
    uint16_t mask = 0;
    for(int f=0; f < COUNT(FIELDS); f++) if (strstr(names, FIELDS[f].name)) mask |= FIELDS[f].bits;
    return(mask);
}

// Writes what a mask keeps: each field it has all of, and each it has part
// of with the bits it has.
static void say_mask(char* to, size_t room, uint16_t mask) {
    size_t len = 0;
    to[0] = '\0';
    for(int f=0; f < COUNT(FIELDS); f++) {
        uint16_t has = mask & FIELDS[f].bits;
        if (!has) continue;
        len += snprintf(to + len, len < room ? room - len : 0, "%s%s", len ? ", " : "", FIELDS[f].name);
        if (has != FIELDS[f].bits) len += snprintf(to + len, len < room ? room - len : 0, " ($%x of it)", has);
    }
    if (!len) snprintf(to, room, "nothing");
}

static int ones_in(uint16_t mask) {
    int n = 0;
    for(; mask; mask &= mask - 1) n++;
    return(n);
}

// What a table would have said no to, of a boot's questions with no
// answer; and how many questions that had an answer it would have refused,
// which must be none.
typedef struct { double asked, work; long refused; } spared;

// A kind is the bits of an instruction under a mask, the first
// instruction's under one mask and the second's under another.  The table
// has a bit for each pair of kinds, which is set if any first instruction
// of the one kind and any second of the other are one instruction
// together.  Returns what the table spares.
static spared table_of(uint16_t first, uint16_t second) {
    static uint8_t* may;
    static unsigned first_kind[EVERY_WORD], second_kind[EVERY_WORD];
    const int wide = ones_in(second);
    if (!may) may = room_for((size_t)1 << 26, 1);
    memset(may, 0, (size_t)1 << (ones_in(first) + wide));
    for(int x=0; x < EVERY_WORD; x++) first_kind[x] = kind_of(x, first) << wide, second_kind[x] = kind_of(x, second);
    for(int a=0; a < EVERY_WORD; a++) {
        if (EFFECT[a] < 0 || returns(a)) continue;      // the first of two is never one that returns
        const uint8_t* row = ONE + (size_t)EFFECT[a] * effects;
        for(int b=0; b < EVERY_WORD; b++) if (EFFECT[b] >= 0 && row[EFFECT[b]]) may[first_kind[a] | second_kind[b]] = 1;
    }
    spared s = {0};
    for(long q=0; q < nasked; q++) {
        if (may[first_kind[ASKED[q].a] | second_kind[ASKED[q].b]]) continue;
        if (ASKED[q].answer) s.refused++;
        else s.asked += ASKED[q].asked, s.work += ASKED[q].work;
    }
    return(s);
}

static double none_work, all_work;      // the instructions run for the questions of two with no answer, and for every question

// Prints a line for a table: what a kind of each instruction is, the
// table's size, and what it spares.
static void say_table(uint16_t first, uint16_t second) {
    char of_first[120], of_second[120];
    const spared s = table_of(first, second);
    const long bits = 1L << (ones_in(first) + ones_in(second));
    say_mask(of_first, sizeof(of_first), first);
    say_mask(of_second, sizeof(of_second), second);
    printf("  %7ld bits, %5ld bytes: says no to %5.0f asked, %8.0f instructions, %5.1f%% of those with no answer and %5.1f%% of all\n",
           bits, (bits + 7) / 8, s.asked, s.work, none_work ? 100 * s.work / none_work : 0, all_work ? 100 * s.work / all_work : 0);
    printf("      the first by its %s; the second by its %s\n", of_first, of_second);
    if (s.refused) printf("      WRONG: it says no to %ld questions that the nucleus answered\n", s.refused);
}

// Reports what a table of kinds that are never one instruction would
// spare the model, of the questions a boot asked it (`path`, which
// bench/asked.c wrote).  Returns the program's exit status.
static int never(const char* path) {
    FILE* in = fopen(path, "r");
    if (!in) { perror(path); return(1); }
    char* line = NULL;
    long room = 0;
    double threes_work = 0, twos_work = 0, twos_asked = 0, none_asked = 0;
    while (line_of(in, &line, &room)) {
        int n;
        unsigned a, b, c, answer;
        long asked;
        double work;
        if (sscanf(line, "%d %x %x %x %x %ld %lf", &n, &a, &b, &c, &answer, &asked, &work) != 7) continue;
        all_work += work;
        if (n != 2) { threes_work += work; continue; }
        ONE_MORE(ASKED, nasked, asked_room);
        ASKED[nasked++] = (asked_two){ (uint16_t)a, (uint16_t)b, (uint16_t)answer, asked, work };
        twos_work += work, twos_asked += asked;
        if (!answer) none_work += work, none_asked += asked;
    }
    fclose(in);
    if (!nasked) {
        fprintf(stderr, "pairs: %s has no question of two instructions\n", path);
        return(1);
    }
    list_fields();
    list_ones();                        // every pair of effects, by the step (one.h)
    const long firsts = first_effects, are = pairs_one;

    // What the step says of the questions themselves.
    double step_none_asked = 0, step_none_work = 0;
    long missed = 0, wrong = 0;
    for(long q=0; q < nasked; q++) {
        const asked_two* k = &ASKED[q];
        const int is = one_with(k->a, k->b);
        if (k->answer && !is) wrong++;
        if (k->answer) continue;
        if (is) missed++;
        else step_none_asked += k->asked, step_none_work += k->work;
    }

    printf("kinds of instruction that are never one instruction together, and what a table of them would spare the\n"
           "nucleus's model, of what a boot asked it (%s)\n\n", path);
    printf("the step follows ALU instructions of %d different effects, %ld of them of instructions that do not return;\n"
           "of the %ld pairs of a first that does not return and a second, %ld are one instruction\n\n",
           effects, firsts, firsts * effects, are);
    printf("the model was asked about two instructions %.0f times, and gave no answer %.0f times; the instructions run\n"
           "for those with no answer: %.0f, which is %.1f%% of all it ran (%.0f, with the questions of three)\n",
           twos_asked, none_asked, none_work, all_work ? 100 * none_work / all_work : 0, all_work);
    printf("  the step says they are no one instruction for %.0f of those askings, %.0f instructions: a table can\n"
           "  spare no more\n", step_none_asked, step_none_work);
    printf("  the step says they are one instruction for %ld different questions the model gave no answer to\n", missed);
    if (wrong) printf("  WRONG: the model answered %ld different questions that the step says are no one instruction\n", wrong);
    printf("\na table has a bit for each pair of kinds, and says no where no first of the one kind and no second of the\n"
           "other are one instruction.  By what a kind is:\n");
    static const char* const TABLES[][2] = {
        { "operation", "operation" },
        { "operation", "input+operation" },
        { "input+operation", "operation" },
        { "input+operation", "input+operation" },
        { "operation+result", "input+operation" },
        { "input+operation+result", "input+operation" },
        { "input+operation+result", "input+operation+result" },
        { "operation+result+data stack", "input+operation+data stack" },
        { "input+operation+result+data stack+return stack", "input+operation+result+data stack+return stack+return" },
    };
    for(int k=0; k < COUNT(TABLES); k++) say_table(fields_of(TABLES[k][0]), fields_of(TABLES[k][1]));

    // The bits that spare most for the table's size.  A bit of one
    // instruction says nothing until bits of the other are beside it, so
    // this starts from every bit of both instructions, with which the
    // table is every pair, and takes away one bit at a time: the bit whose
    // loss costs least.  A line is printed for each table of SHOWN bits to
    // a pair of kinds or fewer, down to LEAST.
#define SHOWN 16
#define LEAST 8
    printf("\ntaking one bit of either instruction away at a time, the bit that costs least to lose:\n");
    uint16_t all_fields = 0;
    for(int f=0; f < COUNT(FIELDS); f++) all_fields |= FIELDS[f].bits;
    // What a kind has: the first instruction's bits, and the second's in
    // the high half.  The first of two never returns, so that bit of it
    // says nothing and is left out.
    uint32_t has = (uint32_t)(all_fields & ~fields_of("return")) | (uint32_t)all_fields << 16;
    for(int bits = ones_in((uint16_t)has) + ones_in((uint16_t)(has >> 16)); bits > LEAST; bits--) {
        uint32_t least = 0;
        double keeps = -1;
        for(int bit=0; bit < 32; bit++) {
            const uint32_t one = (uint32_t)1 << bit;
            if (!(has & one)) continue;
            const spared s = table_of((uint16_t)(has & ~one), (uint16_t)((has & ~one) >> 16));
            if (s.work > keeps) keeps = s.work, least = one;
        }
        has &= ~least;
        if (bits - 1 <= SHOWN) say_table((uint16_t)has, (uint16_t)(has >> 16));
    }

    // A kind that is a run of bits next to each other takes one shift and
    // one mask to get out of an instruction.  For each size of table, the
    // two runs that spare most.
    printf("\nwith a kind that is a run of bits next to each other, the two runs that spare most:\n");
    int top = 0;
    while (all_fields >> top) top++;
    for(int bits=LEAST; bits <= 13; bits++) {
        uint16_t best_first = 0, best_second = 0;
        double most = -1;
        for(int of_first=1; of_first < bits; of_first++) {
            const int of_second = bits - of_first;
            for(int from=0; from + of_first <= top - 1; from++) {      // the first has no bit for a return
                const uint16_t first = (uint16_t)(((1 << of_first) - 1) << from);
                for(int at=0; at + of_second <= top; at++) {
                    const uint16_t second = (uint16_t)(((1 << of_second) - 1) << at);
                    const spared s = table_of(first, second);
                    if (s.work > most) most = s.work, best_first = first, best_second = second;
                }
            }
        }
        say_table(best_first, best_second);
    }
    return(wrong ? 1 : 0);
}

int main(int argc, char *argv[]) {
    int type = argc == 4 && !strcmp(argv[1], "type");
    int read = argc == 4 && !strcmp(argv[1], "read");
    int kinds = argc == 4 && !strcmp(argv[1], "never");
    if (!type && !read && !kinds && !(argc == 4 && !strcmp(argv[1], "seen"))) {
        fprintf(stderr, "usage: pairs type IMAGE.hex IMAGE.tables\n       pairs read IMAGE.hex OUTPUT\n"
                        "       pairs seen IMAGE.hex TYPED\n       pairs never IMAGE.hex QUESTIONS\n");
        return(1);
    }
    machine_from(argv[2]);                      // take the cell size from the image before the step is used
    get_ready();
    if (kinds) return(never(argv[3]));
    if (!type && !read) return(seen(argv[3]));
    meet_all();

    if (type) {
        uint8_t* image;
        size_t len = load_image(argv[2], &image);
        word* words;
        int n = words_of(image, len, argv[3], &words);
        long jtwo = place_of(words, n, "jtwo"), jthree = place_of(words, n, "jthree"), never = place_of(words, n, "never?");
        if (jtwo < 0 || jthree < 0 || never < 0) {
            fprintf(stderr, "pairs: jtwo, jthree and never? are not all among the words of %s\n", argv[2]);
            return(1);
        }
        // The table is larger than the nucleus's data area, so it is
        // allocated in the memory above the image (halloc, machine.fs).
        printf("decimal %d >c halloc constant tb  variable tp  tb tp !\n", met);
        printf(": t, tp @ !  1 tp +! ;\nhex\n");
        for(int at=0; at < met; at++) printf("%x t,%s", MET[at], at % 8 == 7 || at == met - 1 ? "\n" : " ");
        printf(": j2 %lx execute ;\n: j3 %lx execute ;\n: nv %lx execute ;\ndecimal\n", jtwo, jthree, never);
        printf(": in tb + @ ;\nvariable nos\n");
        // For each pair, what the table of kinds says first, which is
        // counted, and then the model: a pair the model answers has a line,
        // and the line ends with a ! if the table had said no to it.
        printf(": row %d 0 do dup in i in nv dup negate nos +!\n", met);
        printf("  over in i in j2 ?dup if rot dup . -rot i . . if 33 emit then cr else drop then loop drop ;\n");
        printf(": twos %d 0 do i row loop  nos @ . 35 emit cr ;\n", met);
        printf(": r3 %d 0 do over in over in i in j3 ?dup if >r over . dup . r> i . . cr then loop 2drop ;\n", named_ones);
        printf(": threes %d 0 do %d 0 do j i r3 loop loop ;\n", named_ones, named_ones);
        printf("%d emit twos %d emit cr\n", '[', ']');  // the brackets are emitted by character code, so the echo of this input has none
        printf("%d emit threes %d emit cr\n", '{', '}');
        printf("bye\n");
        return(0);
    }

    // Read the nucleus's output.  Between [ and ] there is one line for
    // each pair it joined, and between { and } one line for each run of
    // three.  A line has the table indexes of the instructions and then
    // the result, all as numbers.  A pair or a run of three with no line
    // was not joined.
    FILE* in = fopen(argv[3], "r");
    if (!in) { perror(argv[3]); return(1); }
    uint16_t* said_two = room_for((size_t)met * met, sizeof(uint16_t));
    uint16_t* said_three = room_for((size_t)named_ones * named_ones * named_ones, sizeof(uint16_t));
    char* line = NULL;
    long room = 0;
    int part = 0, ended = 0;                    // part: 0 before the pairs, 1 in them, 2 between, 3 in the threes, 4 after
    long refused = 0, never_said = -1;          // the pairs the table of kinds refused that the model answers, and all it refused
    while (line_of(in, &line, &room)) {
        if (strstr(line, "error") || strstr(line, "out of range") || strstr(line, "outside memory")) {
            fprintf(stderr, "pairs: the nucleus said: %s", line);
            return(1);
        }
        const char* at = line;
        if (strchr(line, '[') && part == 0) { part = 1; at = strchr(line, '[') + 1; }
        if (strchr(line, '{') && part == 2) { part = 3; at = strchr(line, '{') + 1; }
        long a, b, c, y;
        if (part == 1 && strchr(at, '#')) sscanf(at, "%ld", &never_said);
        else if (part == 1 && sscanf(at, "%ld %ld %ld", &a, &b, &y) == 3 && a < met && b < met) {
            said_two[a * met + b] = y;
            if (strchr(at, '!')) {
                refused++;
                printf("WRONG: the table of kinds says %04x and %04x are never one instruction, and the nucleus makes %04lx of them\n",
                       MET[a], MET[b], y);
            }
        }
        if (part == 3 && sscanf(at, "%ld %ld %ld %ld", &a, &b, &c, &y) == 4 && a < named_ones && b < named_ones && c < named_ones) {
            said_three[(a * named_ones + b) * named_ones + c] = y;
        }
        if (strchr(line, ']') && part == 1) part = 2;
        if (strchr(line, '}') && part == 3) { part = 4; ended = 1; }
    }
    fclose(in);
    if (!ended) {
        fprintf(stderr, "pairs: %s is not all of what the nucleus was to say\n", argv[3]);
        return(1);
    }

    tally twos = {0}, threes = {0};
    for(int a=0; a < met; a++) {
        for(int b=0; b < met; b++) {
            uint16_t run[2] = { MET[a], MET[b] };
            hold(&twos, run, 2, said_two[(long)a * met + b]);
        }
    }
    for(int a=0; a < named_ones; a++) {
        for(int b=0; b < named_ones; b++) {
            for(int c=0; c < named_ones; c++) {
                uint16_t run[3] = { MET[a], MET[b], MET[c] };
                hold(&threes, run, 3, said_three[((long)a * named_ones + b) * named_ones + c]);
            }
        }
    }
    printf("instructions that have a name: %d; that the nucleus can meet, with what any two of those are together: %d\n",
           named_ones, met);
    say("pairs of those", &twos);
    say("runs of three that have a name", &threes);
    printf("the nucleus's table of kinds says no to %ld of the %ld pairs, and to %ld that the nucleus makes one instruction of\n",
           never_said, (long)met * met, refused);

    if (!twos.said || !threes.said) {
        fprintf(stderr, "pairs: the nucleus said nothing is one instruction: nothing was compared\n");
        return(1);
    }
    if (never_said <= 0) {
        fprintf(stderr, "pairs: the table of kinds said no to nothing: it was not held to anything\n");
        return(1);
    }
    return(twos.wrong || threes.wrong || refused ? 1 : 0);
}
