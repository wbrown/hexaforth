//
// gates_said LABEL YOSYS.stat [--ula MAX_SIGNAL_PINS]
//
// Reports the size of a module in gates from Yosys's cell counts.
//
// Yosys synthesizes each module to two-input NAND gates, inverters and D
// flip-flops (cmake/gates.cmake defines the flow) and prints one line per
// cell kind in `stat`.  A NAND counts as one gate, an inverter as half a
// gate, and a flip-flop as four gates.  Memories and multipliers left unmapped
// are reported without adding to the gate count.  Any inferred transparent
// latch (`$_DLATCH_`) fails the check.  With `--ula MAX_SIGNAL_PINS`, the
// module must also have zero unmapped memories, zero unmapped multipliers,
// and at most MAX_SIGNAL_PINS signal port bits (leaving two pins for VCC and
// GND in a 40-pin DIP when MAX_SIGNAL_PINS is 38).
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../util/room.h"

// Returns the first all-digit token on a line, or 0 when none exists.
static long count_in(const char* line) {
    for(const char* at = line + strspn(line, " \t"); *at; at += strspn(at, " \t")) {
        size_t word = strcspn(at, " \t\r\n");
        if (word && strspn(at, "0123456789") == word) return(strtol(at, NULL, 10));
        at += word ? word : 1;
    }
    return(0);
}

int main(int argc, char *argv[]) {
    long max_pins = -1;
    if (argc == 5 && !strcmp(argv[3], "--ula")) {
        max_pins = strtol(argv[4], NULL, 10);
    } else if (argc != 3) {
        fprintf(stderr, "Usage: %s LABEL YOSYS.stat [--ula MAX_SIGNAL_PINS]\n", argv[0]);
        return(1);
    }
    FILE* in = fopen(argv[2], "r");
    if (in == NULL) {
        perror(argv[2]);
        return(1);
    }
    long nand = 0, not = 0, flops = 0, latches = 0;
    long memories = 0, multipliers = 0, port_bits = 0, room = 0;
    char* line = NULL;
    while (line_of(in, &line, &room)) {
        long count = count_in(line);
        if (strstr(line, "$_NAND_")) nand = count;
        if (strstr(line, "$_NOT_")) not = count;
        if (strstr(line, "$_DFF_")) flops += count;
        if (strstr(line, "$_DLATCH_")) latches += count;
        if (strstr(line, "$mem_v2")) memories = count;
        if (strstr(line, "$mul")) multipliers = count;
        if (strstr(line, "port bits") && !strstr(line, "wire")) port_bits = count;
    }
    fclose(in);
    free(line);
    printf("%-26s %6ld gates: NAND %6ld  NOT %6ld  flip-flops %5ld;  memories left out %ld",
           argv[1], (4 * nand + 2 * not + 16 * flops) / 4, nand, not, flops, memories);
    if (multipliers) printf(", multipliers left out %ld", multipliers);
    if (max_pins >= 0) printf(", pins %ld+2=%ld", port_bits, port_bits + 2);
    printf("\n");
    if (latches) {
        fprintf(stderr, "%s: %ld transparent latches inferred\n", argv[1], latches);
        return(1);
    }
    if (max_pins >= 0) {
        if (memories || multipliers) {
            fprintf(stderr, "%s: ULA left %ld memories and %ld multipliers unmapped\n",
                    argv[1], memories, multipliers);
            return(1);
        }
        if (port_bits <= 0 || port_bits > max_pins) {
            fprintf(stderr, "%s: %ld signal pins exceed ULA limit %ld\n",
                    argv[1], port_bits, max_pins);
            return(1);
        }
    }
    return(nand + not + flops ? 0 : 1);
}
