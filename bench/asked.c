//
// asked IMAGE.hex [DISK.img [MEMORY.out]]
//
// The reference VM, recording what the nucleus's peephole asks its model.
// It is main.c and vm.c unchanged.  vm.c reports each instruction it is
// about to run through the macro RUNS, and this file defines RUNS.
//
// The peephole gives two instructions to jtwo, or three to jthree
// (forth/compose.fs), and gets back the one instruction that does the
// same, or 0 if there is none.  The answer depends on nothing but the
// instructions given.  This program follows a question at three points:
//
//   - at the first instruction of jtwo or of jthree, the instructions
//     given are on the data stack, and the address to return to is on the
//     return stack
//   - every instruction the machine runs from there until it returns is
//     the work of answering
//   - when it has returned there, the answer is on top of the data stack
//
// When the machine stops, the results are written to the file named by the
// environment variable ASKED, if it is set:
//
//   - how many questions were asked, how many were answered with an
//     instruction, and how many different questions there were
//   - the instructions run to answer them, and how many of those were run
//     for a question that had been asked before
//   - the questions asked again, by how many different questions were
//     asked since each was last asked, which is how many answers a memory
//     of them would have to hold to have that one
//   - the questions by how many candidates the model tried for each
//     (jcand), for those that got an answer and those that got none
//   - one line for each question, ordered by the instructions run for it:
//     the instructions given, the answer, how often it was asked, and what
//     one answer took.  A question that took less than a five-hundredth of
//     all the work is totalled with the others like it on one line
//
// ASKED_QUESTIONS names a second file, which gets every question on a line
// of its own for a program to read (util/pairs.c, never).
//
// ASKED_NAMES names the file of names that goes with the image
// (nuc.tables), which has the words with no header.  Recording starts
// again each time the machine starts at instruction 0, so the results
// cover the time since the last start.
//

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../vm.h"

static void ran(context* ctx, int64_t at, int sp, int rsp, int64_t t, int64_t r);

#define RUNS(at)    ran(ctx, at, SP, RSP, T, R)
#include "../vm.c"
#include "../util/words.h"
#include "../util/named.h"

typedef struct {
    int n;                      // how many instructions were given: 2 or 3
    uint16_t given[3];          // those instructions, the one that runs first first
    uint16_t answer;            // the one instruction that does the same, or 0 if there is none
    long asked;                 // the number of times it was asked
    double work;                // the instructions run to answer it, over all those times
    double first;               // the instructions run the first time
    long last;                  // the number of the asking that last asked it, the first asking being 1
} question;
static question* QUESTIONS;
static long questions, questions_room;
static long askings;            // the number of askings so far

// How long it was since a question was last asked, counted in the
// different questions asked in between: none, 1, 2 to 3, 4 to 7 and so on,
// each count of SINCE twice the one before, and the last one everything
// longer.  A memory of the answers to the last N different questions would
// have had the answer wherever fewer than N came in between.
#define SINCE 12
static double SINCE_ASKED[SINCE], SINCE_WORK[SINCE];    // the askings of each count, and the instructions run to answer them
static int since_now;           // the count of the question being answered, or -1 if it was never asked before

// The model answers by trying candidates: an instruction that might do the
// same is stepped, and what it leaves is compared (jcand).  The askings
// and their instructions, by how many candidates were tried, for those
// that got an answer [1] and those that got none [0].  The last count is
// that many or more.
#define TRIED 8
static double TRIED_ASKED[2][TRIED], TRIED_WORK[2][TRIED];
static long CANDIDATE = -1;     // the address of jcand
static int tried_now;           // the candidates tried for the question being answered

static context* MACHINE;
static long TWO = -1, THREE = -1;       // the addresses of jtwo and of jthree
static long NOW = -1;                   // the index of the question being answered, or -1 when none is
static double work_now;                 // the instructions run for it so far
static uint64_t back;                   // the address it returns to
static int deep;                        // the return stack's pointer when it was asked

// Returns the index of the record for a question, adding one if the
// question is new.
static long question_of(int n, const uint16_t* given) {
    for(long q=0; q < questions; q++) {
        if (QUESTIONS[q].n == n && !memcmp(QUESTIONS[q].given, given, n * sizeof(uint16_t))) return(q);
    }
    ONE_MORE(QUESTIONS, questions, questions_room);
    memset(&QUESTIONS[questions], 0, sizeof(question));
    QUESTIONS[questions].n = n;
    memcpy(QUESTIONS[questions].given, given, n * sizeof(uint16_t));
    return(questions++);
}

// Starts recording.  It is called when the machine starts, and finds jtwo
// and jthree.
static void watch(context* ctx) {
    MACHINE = ctx;
    word* words;
    int n = words_of((const uint8_t*)ctx->memory, MEM_BYTES, getenv("ASKED_NAMES"), &words);
    TWO = place_of(words, n, "jtwo");
    THREE = place_of(words, n, "jthree");
    CANDIDATE = place_of(words, n, "jcand");
    free(words);
    questions = 0;
    askings = 0;
    memset(SINCE_ASKED, 0, sizeof(SINCE_ASKED));
    memset(SINCE_WORK, 0, sizeof(SINCE_WORK));
    memset(TRIED_ASKED, 0, sizeof(TRIED_ASKED));
    memset(TRIED_WORK, 0, sizeof(TRIED_WORK));
    NOW = -1;
}

// Returns which count of SINCE a question is in as it is asked again: by
// how many different questions were asked since it was last asked.
static int since(const question* q) {
    long between = 0;
    for(long k=0; k < questions; k++) between += QUESTIONS[k].last > q->last;
    int count = 0;
    while (between && count < SINCE - 1) between >>= 1, count++;
    return(count);
}

// vm.c calls this before it runs each instruction.  `at` is the
// instruction's address, `sp` and `rsp` are the two stacks' pointers, and
// `t` and `r` are the tops of the data stack and the return stack.
static void ran(context* ctx, int64_t at, int sp, int rsp, int64_t t, int64_t r) {
    if (at == 0 || !MACHINE) watch(ctx);
    if (TWO < 0 || THREE < 0) return;
    if (NOW >= 0) {
        if ((uint64_t)at != back || rsp != deep - 1) {
            work_now++;
            tried_now += at == CANDIDATE;
            return;
        }
        // It has returned, and its answer is on top.
        question* q = &QUESTIONS[NOW];
        q->answer = (uint16_t)ucell(t);
        if (!q->asked++) q->first = work_now;
        q->work += work_now;
        if (since_now >= 0) SINCE_ASKED[since_now]++, SINCE_WORK[since_now] += work_now;
        const int tried = tried_now < TRIED ? tried_now : TRIED - 1;
        TRIED_ASKED[q->answer != 0][tried]++, TRIED_WORK[q->answer != 0][tried] += work_now;
        NOW = -1;
        return;
    }
    const int n = at == TWO ? 2 : at == THREE ? 3 : 0;
    if (!n || sp < n) return;
    uint16_t given[3];                  // ( a b ) or ( a b c ): the last given is on top
    for(int k=0; k < n; k++) given[k] = (uint16_t)ucell(k == n - 1 ? t : ctx->DSTACK[sp - n + k]);
    NOW = question_of(n, given);
    since_now = QUESTIONS[NOW].last ? since(&QUESTIONS[NOW]) : -1;
    QUESTIONS[NOW].last = ++askings;
    tried_now = 0;
    work_now = 1;                       // this instruction is the first of the work
    back = ucell(r);
    deep = rsp;
}

static int by_work(const void* a, const void* b) {
    const question* x = a;
    const question* y = b;
    if (x->work != y->work) return(x->work > y->work ? -1 : 1);
    return(memcmp(x->given, y->given, sizeof(x->given)));
}

// Writes an instruction: its name if it has one, and its number if not.  A
// name that is a phrase of several words is in brackets, so that it reads
// as the one instruction it is.
static void say_instruction(FILE* out, uint16_t w) {
    const char* name = word_of(w);
    if (!name) fprintf(out, " $%04x", w);
    else if (strchr(name, ' ')) fprintf(out, " [%s]", name);
    else fprintf(out, " %s", name);
}

// Writes the results to the file ASKED names.
void asked_said(void) {
    const char* path = getenv("ASKED");
    if (!path) return;
    FILE* out = fopen(path, "w");
    if (!out) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    if (TWO < 0 || THREE < 0) {
        fprintf(out, "the peephole's model: the image has no jtwo or no jthree, and nothing was watched\n");
        fclose(out);
        return;
    }
    init_opcodes(FORTH_WORDS);
    double asked[4] = { 0 }, answered[4] = { 0 }, work[4] = { 0 }, again[4] = { 0 }, for_none[4] = { 0 };
    long different[4] = { 0 }, with_answer[4] = { 0 };
    for(long k=0; k < questions; k++) {
        const question* q = &QUESTIONS[k];
        if (!q->asked) continue;
        for(int of = 0; of < 4; of += q->n) {           // 0 is the total of both, and n is the questions of n instructions
            asked[of] += q->asked;
            work[of] += q->work;
            again[of] += q->work - q->first;
            different[of]++;
            if (q->answer) answered[of] += q->asked, with_answer[of]++;
            else for_none[of] += q->work;
        }
    }
    const double all = work[0] ? work[0] : 1;
    fprintf(out, "the peephole's model, as it was asked while the machine ran (jtwo, jthree): %.0f times\n", asked[0]);
    fprintf(out, "                       asked  different  answered  different   instructions  for one asked before\n");
    static const char* const OF[4] = { "in all", "", "of two", "of three" };
    for(int of=0; of < 4; of++) {
        if (of == 1) continue;
        fprintf(out, "  %-18s %7.0f  %9ld  %8.0f  %9ld  %13.0f  %13.0f  %5.1f%%\n", OF[of], asked[of], different[of],
                answered[of], with_answer[of], work[of], again[of], work[of] ? 100 * again[of] / work[of] : 0);
    }
    fprintf(out, "  instructions run for a question that has no answer: %.0f, %.1f%% of them all\n", for_none[0],
            100 * for_none[0] / all);
    fprintf(out, "\n");

    // How long since each question asked again was last asked.  Each line
    // also has everything sooner than it added in: what a memory of that
    // many answers would have had the answer for.
    fprintf(out, "  a question asked again, by how many different questions were asked since it was last asked\n");
    fprintf(out, "  different since     asked  instructions    this and all sooner: asked  of all   instructions  of all\n");
    double sooner_asked = 0, sooner_work = 0;
    for(int count=0; count < SINCE; count++) {
        char is[40];
        const long from = count ? 1L << (count - 1) : 0, to = (1L << count) - 1;
        if (!count) snprintf(is, sizeof(is), "none");
        else if (count == SINCE - 1) snprintf(is, sizeof(is), "%ld or more", from);
        else if (from == to) snprintf(is, sizeof(is), "%ld", from);
        else snprintf(is, sizeof(is), "%ld to %ld", from, to);
        sooner_asked += SINCE_ASKED[count], sooner_work += SINCE_WORK[count];
        fprintf(out, "  %-16s  %7.0f  %12.0f  %26.0f  %5.1f%%  %13.0f  %5.1f%%\n", is, SINCE_ASKED[count], SINCE_WORK[count],
                sooner_asked, asked[0] ? 100 * sooner_asked / asked[0] : 0, sooner_work, 100 * sooner_work / all);
    }
    fprintf(out, "\n");

    // By how many candidates the model tried before it answered.
    fprintf(out, "  by how many candidates were tried (jcand)\n");
    fprintf(out, "  candidates    with an answer: asked  instructions    with none: asked  instructions  of all\n");
    for(int tried=0; tried < TRIED; tried++) {
        if (!TRIED_ASKED[0][tried] && !TRIED_ASKED[1][tried]) continue;
        char is[24];
        snprintf(is, sizeof(is), tried == TRIED - 1 ? "%d or more" : "%d", tried);
        fprintf(out, "  %-10s  %21.0f  %12.0f  %17.0f  %12.0f  %5.1f%%\n", is, TRIED_ASKED[1][tried], TRIED_WORK[1][tried],
                TRIED_ASKED[0][tried], TRIED_WORK[0][tried], 100 * TRIED_WORK[0][tried] / all);
    }
    fprintf(out, "\n");

    qsort(QUESTIONS, questions, sizeof(question), by_work);
    fprintf(out, "  asked   each  of all  the instructions given, and the one that does the same\n");
    double rest_asked = 0, rest_work = 0;
    long rest = 0;
    for(long k=0; k < questions; k++) {
        const question* q = &QUESTIONS[k];
        if (!q->asked) continue;
        if (q->work * 500 < all) {
            rest++, rest_asked += q->asked, rest_work += q->work;
            continue;
        }
        fprintf(out, "  %5ld  %5.0f  %5.1f%% ", q->asked, q->work / q->asked, 100 * q->work / all);
        for(int g=0; g < q->n; g++) say_instruction(out, q->given[g]);
        fprintf(out, "  :");
        if (q->answer) say_instruction(out, q->answer);
        else fprintf(out, " none");
        fprintf(out, "\n");
    }
    if (rest) {
        fprintf(out, "  %5.0f  %5.0f  %5.1f%%  (%ld more questions)\n", rest_asked, rest_work / rest_asked, 100 * rest_work / all,
                rest);
    }
    if (fclose(out)) {
        perror(path);
        exit(EXIT_FAILURE);
    }

    // Every question, for a program to read (util/pairs.c, never): how
    // many instructions were given, the three of them in hex with 0 for
    // one that was not given, the answer in hex, how often it was asked,
    // and the instructions run to answer it.
    const char* all_of = getenv("ASKED_QUESTIONS");
    if (!all_of) return;
    out = fopen(all_of, "w");
    if (!out) {
        perror(all_of);
        exit(EXIT_FAILURE);
    }
    for(long k=0; k < questions; k++) {
        const question* q = &QUESTIONS[k];
        if (!q->asked) continue;
        fprintf(out, "%d %04x %04x %04x %04x %ld %.0f\n", q->n, q->given[0], q->given[1], q->n > 2 ? q->given[2] : 0, q->answer,
                q->asked, q->work);
    }
    if (fclose(out)) {
        perror(all_of);
        exit(EXIT_FAILURE);
    }
}

#define main run_image
#include "../main.c"
#undef main

int main(int argc, char *argv[]) {
    run_image(argc, argv);
    asked_said();
    return(0);
}
