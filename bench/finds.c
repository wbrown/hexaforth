//
// finds IMAGE.hex [DISK.img [MEMORY.out]]
//
// The reference VM, recording every search of the dictionary.  It is
// main.c and vm.c unchanged.  vm.c reports each instruction it is about to
// run through the macro RUNS, and this file defines RUNS.
//
// The dictionary is chains of headers, and a name is in the chain its
// first cell selects (forth/chains.fs).  sfind (nuc.fs) takes a name and
// follows the links of the name's chain, from the chain's first header,
// until it finds a header with that name or reaches the end.  Headers
// created on the machine come before the image's.  This program follows a
// search at four points in sfind:
//
//   - at its first instruction, the name is read from the machine's
//     memory
//   - each turn of its loop is one header examined.  The first header
//     examined says which chain the search follows
//   - where it calls same-cells?, it has a header whose name begins as
//     the name does.  The last such header before sfind returns is the
//     one it found
//   - its last instruction is the return it takes when it found no header
//
// This program does not know the layout of a header, or how a name's
// chain is chosen.  read_header, header_end and header_chain
// (vm_opcodes.c) tell which header a cell belongs to and which chain a
// header is in.
//
// When the machine stops, the results are written to the file named by the
// environment variable FINDS, if it is set:
//
//   - the number of searches and the number of headers examined.  Of
//     those headers, the numbers examined for names found in the image's
//     own headers, for names found in headers created since, and for
//     names not found
//
//   - the number of headers the same searches would have examined if the
//     image's headers of each chain were ordered by how often each is
//     found.  The headers created since would still come first: a search
//     that finds one of the image's headers passes all of those in its
//     chain, and then the image's headers before the one it finds
//
//   - one line for each chain: the image's headers in it, the searches
//     that followed it, and the headers they examined, beside what each
//     chain would have if the headers examined were spread evenly
//
//   - one line for each name, ordered by the headers examined for it: the
//     number of times it was searched for and found, the headers examined
//     per search, the name's share of all the headers examined, and the
//     position of its header among the image's in its chain, counting the
//     first header examined as 1
//
// FINDS_NAMES names the file of names that goes with the image
// (nuc.tables), which has the words with no header.  Recording starts
// again each time the machine starts at instruction 0, so the results
// cover the time since the last start.
//

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../vm.h"

static void ran(context* ctx, int64_t at, int sp, int64_t t);

#define RUNS(at)    ran(ctx, at, SP, T)
#include "../vm.c"
#include "../util/words.h"

typedef struct {
    char name[NAME_ROOM];
    long asked, found;          // the number of searches for the name, and the number that found it
    double looked;              // the total of headers examined in those searches
    double looked_missed;       // the part of that total from searches that did not find the name
    double looked_there;        // the part from searches that found the image's header for the name
    double looked_since;        // the part from searches that found a header created since the image
    long in_image;              // the position of the name's header among the image's in its chain: 1 is the first examined, and 0 means the image has none
    int chain;                  // the chain that header is in
    long found_there;           // the number of searches that found the image's header
    double made_since;          // the total of headers created since the image that those searches examined before they reached it
} asking;
static asking* ASKED;
static long nasked, asked_room;

typedef struct {
    uint32_t from, to;          // the bytes one of the image's headers occupies
    long place;                 // its position among the image's headers of its chain, the first examined being 1
} header;
static header* HEADERS;
static long nheaders, headers_room;

// What each chain had: the image's headers in it, the searches that
// followed it and the headers they examined.  The entry after the last
// chain's is for the searches that found their chain empty, whose chain is
// then not known.
static long CHAIN_HEADERS[DICT_CHAINS + 1];
static double CHAIN_ASKED[DICT_CHAINS + 1], CHAIN_LOOKED[DICT_CHAINS + 1];

static context* MACHINE;
static long FROM = -1, TO, HEAD = -1, SAME = -1;       // sfind's first address and the address after its last; the head of its loop; the address of same-cells?
static long NOW = -1;           // the index of the name being searched for, or -1 when no search is under way
static long turns;              // the number of turns of the loop in this search
static uint64_t first_examined; // the address of the first header this search examined, or 0 if its chain was empty
static uint64_t candidate;      // the address on top of the stack at the last call of same-cells?, which is inside the header being compared

// Returns the index of the record for a name, adding one if the name is
// new.
static long asking_of(const char* name) {
    for(long n=0; n < nasked; n++) if (!strcmp(ASKED[n].name, name)) return(n);
    ONE_MORE(ASKED, nasked, asked_room);
    memset(&ASKED[nasked], 0, sizeof(asking));
    snprintf(ASKED[nasked].name, NAME_ROOM, "%s", name);
    return(nasked++);
}

// Starts recording.  It is called when the machine starts.  It finds
// sfind and reads the image's headers from the machine's memory, which
// holds the image unchanged at that time.
static void watch(context* ctx) {
    MACHINE = ctx;
    const uint8_t* image = (const uint8_t*)ctx->memory;
    const size_t len = MEM_BYTES;
    word* words;
    int n = words_of(image, len, getenv("FINDS_NAMES"), &words);
    FROM = place_of(words, n, "sfind");
    SAME = place_of(words, n, "same-cells?");
    nasked = nheaders = 0;
    NOW = HEAD = -1;
    memset(CHAIN_HEADERS, 0, sizeof(CHAIN_HEADERS));
    memset(CHAIN_ASKED, 0, sizeof(CHAIN_ASKED));
    memset(CHAIN_LOOKED, 0, sizeof(CHAIN_LOOKED));
    for(int idx=0; idx < n; idx++) if (words[idx].at == FROM && words[idx].size) TO = FROM + words[idx].size;
    free(words);
    if (FROM < 0) return;
    // The head of sfind's loop is the target of its last backward jump.
    for(long at=FROM; at < TO; at++) {
        instruction ins = *(instruction*)&ctx->memory[at];
        if (ins.lit.lit_f || ins.jmp.op_type != OP_TYPE_JMP) continue;
        long to = (long)branch(at + 1, ins.jmp.target);
        if (to >= FROM && to < at) HEAD = to;
    }
    // The image's headers are read a chain after a chain, so a header's
    // position in its chain is one more than that of the header read
    // before it in the same chain.
    for(uint32_t head = first_header(image, len); head; ) {
        uint64_t xt;
        char name[NAME_ROOM];
        int chain = header_chain(image, len, head);
        if (chain < 0) chain = DICT_CHAINS;
        ONE_MORE(HEADERS, nheaders, headers_room);
        HEADERS[nheaders].from = head;
        HEADERS[nheaders].to = header_end(image, len, head);
        HEADERS[nheaders++].place = ++CHAIN_HEADERS[chain];
        head = read_header(image, len, head, &xt, name);
        long of = asking_of(name);
        if (!ASKED[of].in_image) {                      // keep the first header with that name, which is the one a search finds
            ASKED[of].in_image = CHAIN_HEADERS[chain];
            ASKED[of].chain = chain;
        }
    }
}

// Returns the position, among the image's headers of its chain, of the
// header a cell belongs to, counting the first header examined as 1.
// Returns 0 if the cell is in none of the image's headers.
static long header_holding(uint64_t cell) {
    uint64_t byte = cell * CELL_BYTES;
    for(long idx=0; idx < nheaders; idx++) if (byte >= HEADERS[idx].from && byte < HEADERS[idx].to) return(HEADERS[idx].place);
    return(0);
}

// vm.c calls this before it runs each instruction.  `at` is the
// instruction's address, `sp` is the data stack's pointer and `t` is the
// top of the data stack.
static void ran(context* ctx, int64_t at, int sp, int64_t t) {
    if (at == 0 || !MACHINE) watch(ctx);
    if (FROM < 0 || HEAD < 0) return;
    if (at == FROM && sp >= 2) {                        // ( c-addr u ): the name, which is lowered because a name has one case
        uint64_t from = ucell(ctx->DSTACK[sp - 2]), count = ucell(t);
        char name[NAME_ROOM];
        size_t len = 0;
        const uint8_t* bytes = (const uint8_t*)ctx->memory;
        for(uint64_t idx=0; idx < count && len + 1 < NAME_ROOM && from + idx < MEM_BYTES; idx++) {
            name[len++] = (char)tolower(bytes[from + idx]);
        }
        name[len] = '\0';
        NOW = asking_of(name);
        turns = 0;
        candidate = 0;
        first_examined = 0;
        return;
    }
    if (NOW < 0 || at < FROM || at >= TO) return;
    if (at == HEAD && !turns++) first_examined = ucell(t);      // the loop's head has the header's address on top, or 0 at the end
    instruction ins = *(instruction*)&ctx->memory[at];
    if (!ins.lit.lit_f && ins.jmp.op_type == OP_TYPE_CALL && (long)branch(at + 1, ins.jmp.target) == SAME) candidate = ucell(t);
    if (ins.lit.lit_f || ins.alu.op_type != OP_TYPE_ALU || !ins.alu.r_eip) return;

    // sfind is returning.  A return from its last instruction means it
    // found no header, and any other return means it found one.
    asking* a = &ASKED[NOW];
    int found = at != TO - 1;
    long looked = found ? turns : turns - 1, which = found ? header_holding(candidate) : 0;
    // The chain is the one the first header examined is in now, which the
    // machine's memory says.
    int chain = first_examined ? header_chain((const uint8_t*)ctx->memory, MEM_BYTES, (uint32_t)(first_examined * CELL_BYTES)) : -1;
    if (chain < 0) chain = DICT_CHAINS;
    CHAIN_ASKED[chain]++;
    CHAIN_LOOKED[chain] += looked;
    a->asked++;
    a->looked += looked;
    if (!found) {
        a->looked_missed += looked;
    } else if (which) {
        a->found++, a->found_there++;
        a->looked_there += looked;
        a->made_since += looked - which;
    } else {
        a->found++;
        a->looked_since += looked;
    }
    NOW = -1;
}

static int by_looked(const void* a, const void* b) {
    const asking* x = a;
    const asking* y = b;
    if (x->looked != y->looked) return(x->looked > y->looked ? -1 : 1);
    return(strcmp(x->name, y->name));
}

// Orders names by chain, and within a chain by how often the image's
// header was found, the one found most often first.
static int by_found_there(const void* a, const void* b) {
    const asking* x = *(const asking* const*)a;
    const asking* y = *(const asking* const*)b;
    if (x->chain != y->chain) return(x->chain < y->chain ? -1 : 1);
    if (x->found_there != y->found_there) return(x->found_there > y->found_there ? -1 : 1);
    return(x->in_image < y->in_image ? -1 : x->in_image > y->in_image);
}

// Writes the results to the file FINDS names.
void finds_said(void) {
    const char* path = getenv("FINDS");
    if (!path) return;
    FILE* out = fopen(path, "w");
    if (!out) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    if (FROM < 0 || HEAD < 0) {
        fprintf(out, "the dictionary: the image has no sfind, or it has no loop, and nothing was watched\n");
        fclose(out);
        return;
    }
    double asked = 0, found = 0, looked = 0, there = 0, since = 0, missed = 0, found_there = 0, made_since = 0;
    long names = 0;
    for(long n=0; n < nasked; n++) {
        const asking* a = &ASKED[n];
        names += a->asked != 0;
        asked += a->asked, found += a->found, looked += a->looked;
        there += a->looked_there, since += a->looked_since, missed += a->looked_missed;
        found_there += a->found_there, made_since += a->made_since;
    }

    // Compute what the searches would examine if the image's headers of
    // each chain were ordered by how often each is found, with the one
    // found most often first.  A search that finds one of them would still
    // pass the headers created since the image, as it did, and then the
    // image's headers that come before it in its chain's new order.
    asking** order = room_for(nasked + 1, sizeof(asking*));
    long ordered = 0;
    for(long n=0; n < nasked; n++) if (ASKED[n].found_there) order[ordered++] = &ASKED[n];
    qsort(order, ordered, sizeof(asking*), by_found_there);
    double in_order = 0;
    for(long n=0, place=0; n < ordered; n++) {
        place = n && order[n]->chain == order[n - 1]->chain ? place + 1 : 1;
        in_order += (double)place * order[n]->found_there;
    }
    free(order);
    const double of_image = there - made_since;        // the image's own headers examined by the searches that found one of them
    const double all = looked ? looked : 1;

    fprintf(out, "the dictionary, as it was asked for while the machine ran (sfind): %.0f times, and %.0f found\n", asked, found);
    fprintf(out, "  the image has %ld headers in %d chains; %ld names were asked for\n", nheaders, DICT_CHAINS, names);
    fprintf(out, "  headers looked at: %.0f, which is %.0f each time\n", looked, asked ? looked / asked : 0);
    fprintf(out, "    when a header of the image's was found (%.0f times)  %12.0f  %5.1f%%\n", found_there, there, 100 * there / all);
    fprintf(out, "      of those, headers made since the image             %12.0f  %5.1f%%\n", made_since, 100 * made_since / all);
    fprintf(out, "      and the image's own                                %12.0f  %5.1f%%\n", of_image, 100 * of_image / all);
    fprintf(out, "    when one made since was found (%.0f times)           %12.0f  %5.1f%%\n", found - found_there, since, 100 * since / all);
    fprintf(out, "    when none was (%.0f times)                           %12.0f  %5.1f%%\n", asked - found, missed, 100 * missed / all);
    fprintf(out, "  were the image's headers of each chain in the order of how often each is found, the image's own\n"
                 "  looked at would be %.0f where they are %.0f, and all of them %.0f: %.1f%% of what they are\n\n",
            in_order, of_image, looked - of_image + in_order, 100 * (looked - of_image + in_order) / all);

    // The chains.  The searches of all the chains must be all the
    // searches, and their headers all the headers examined.  If they
    // differ, a search's chain was not found and the lines would describe
    // something else.
    double chains_asked = 0, chains_looked = 0;
    for(int chain=0; chain <= DICT_CHAINS; chain++) chains_asked += CHAIN_ASKED[chain], chains_looked += CHAIN_LOOKED[chain];
    if (chains_asked != asked || chains_looked != looked) {
        fprintf(out, "  the chains: %.0f searches and %.0f headers were counted by chain, where %.0f and %.0f were\n"
                     "  seen, so nothing is said of them\n\n", chains_asked, chains_looked, asked, looked);
    } else {
        fprintf(out, "  the chains: the image's headers in each, the searches that followed it and the headers they\n"
                     "  looked at.  Were those headers spread evenly, each chain would have %.0f\n", looked / DICT_CHAINS);
        fprintf(out, "  chain  headers    asked  looked at  of all\n");
        for(int chain=0; chain < DICT_CHAINS; chain++) {
            fprintf(out, "  %5d  %7ld  %7.0f  %9.0f  %5.1f%%\n", chain, CHAIN_HEADERS[chain], CHAIN_ASKED[chain],
                    CHAIN_LOOKED[chain], 100 * CHAIN_LOOKED[chain] / all);
        }
        if (CHAIN_ASKED[DICT_CHAINS]) {
            fprintf(out, "  a chain with no header  %7.0f\n", CHAIN_ASKED[DICT_CHAINS]);
        }
        fprintf(out, "\n");
    }

    // The names, ordered by the headers examined for each.  A name with at
    // least one five-hundredth of all the headers examined has a line of
    // its own, and the rest are totalled on one line.
    qsort(ASKED, nasked, sizeof(asking), by_looked);
    fprintf(out, "name                             asked    found   looked at     each  of all  in its chain\n");
    double rest_asked = 0, rest_found = 0, rest_looked = 0;
    long rest = 0;
    for(long n=0; n < nasked; n++) {
        const asking* a = &ASKED[n];
        if (!a->asked) continue;
        if (a->looked * 500 < all) {
            rest++, rest_asked += a->asked, rest_found += a->found, rest_looked += a->looked;
            continue;
        }
        fprintf(out, "%-30s %7ld  %7ld  %10.0f  %7.1f  %5.1f%%", a->name, a->asked, a->found, a->looked,
                a->looked / a->asked, 100 * a->looked / all);
        if (a->in_image) fprintf(out, "  %6ld", a->in_image);
        fprintf(out, "\n");
    }
    if (rest) {
        char others[40];
        snprintf(others, sizeof(others), "(%ld more names)", rest);
        fprintf(out, "%-30s %7.0f  %7.0f  %10.0f  %7.1f  %5.1f%%\n", others, rest_asked, rest_found, rest_looked,
                rest_looked / rest_asked, 100 * rest_looked / all);
    }
    if (fclose(out)) {
        perror(path);
        exit(EXIT_FAILURE);
    }
}

#define main run_image
#include "../main.c"
#undef main

int main(int argc, char *argv[]) {
    run_image(argc, argv);
    finds_said();
    return(0);
}
