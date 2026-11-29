//
// one.h - which runs of instructions are one instruction, by the machine's
// step, for the tools that include it.  It includes fuse.h and asks the
// machine through it, after get_ready().
//

#ifndef HEXAFORTH_ONE_H
#define HEXAFORTH_ONE_H

#include "fuse.h"
#include "room.h"

// Returns the single instruction cross.fs compiles for a run, or 0 if the
// run is not equivalent to one instruction.
static uint16_t one_of(const uint16_t* run, int len) {
    named a, b;
    forget();
    uint64_t left = names(run, len, &a);
    if (!left) return(0);
    int found = find(left);
    if (found < 0) return(0);
    uint16_t one = ALU[found].stands;
    names(&one, 1, &b);
    return(same_named(&a, &b) && returns(one) == returns(run[len - 1]) ? one : 0);
}

// Every pair of ALU instructions, a first that does not return and a
// second: whether the two are one instruction together.  Instructions
// with the same final state are one effect, which its representative
// stands for (fuse.h, ALU), and the step is asked once for each pair of
// effects.  An instruction the step cannot follow reads or writes a port:
// it is counted as one instruction with no other, which is what the
// nucleus's model makes of it (forth/compose.fs, jbad).
static int* EFFECT;             // for each instruction, the number of its effect, or -1 if the step cannot follow it
static int effects;             // how many different effects there are
static long first_effects;      // how many of them are of instructions that do not return
static long pairs_one;          // how many pairs of effects are one instruction
static uint8_t* ONE;            // for a first of one effect and a second of another, whether the two are one instruction

static void list_ones(void) {
    EFFECT = room_for(EVERY_WORD, sizeof(int));
    int* of_stand = room_for(EVERY_WORD, sizeof(int));
    uint16_t* stands = room_for(EVERY_WORD, sizeof(uint16_t));
    memset(of_stand, -1, EVERY_WORD * sizeof(int));
    for(int x=0; x < EVERY_WORD; x++) {
        EFFECT[x] = -1;
        if (alu_at[x] < 0) continue;
        const uint16_t s = ALU[alu_at[x]].stands;
        if (of_stand[s] < 0) of_stand[s] = effects, stands[effects++] = s;
        EFFECT[x] = of_stand[s];
    }
    ONE = room_for((size_t)effects * effects, 1);
    for(int ea=0; ea < effects; ea++) {
        if (returns(stands[ea])) continue;
        first_effects++;
        for(int eb=0; eb < effects; eb++) {
            const uint16_t run[2] = { stands[ea], stands[eb] };
            pairs_one += ONE[(size_t)ea * effects + eb] = one_of(run, 2) != 0;
        }
    }
    free(of_stand);
    free(stands);
}

// Returns 1 if a first instruction and a second are one instruction
// together.
static int one_with(uint16_t a, uint16_t b) {
    return(EFFECT[a] >= 0 && EFFECT[b] >= 0 && !returns(a) && ONE[(size_t)EFFECT[a] * effects + EFFECT[b]]);
}

// Returns the bits of an instruction that a mask keeps, moved together.
static unsigned kind_of(uint16_t x, uint16_t mask) {
    unsigned kind = 0;
    for(int bit=0, to=0; bit < 16; bit++) if (mask >> bit & 1) kind |= (unsigned)(x >> bit & 1) << to++;
    return(kind);
}

#endif // HEXAFORTH_ONE_H
