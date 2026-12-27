// tb_soc.cpp - boot the synthesisable system (soc.v: CPU, hf_mem and the
// clock) with the memory image built into it.
//
//   tb_soc                 stdin is the UART; what it sends is printed
//   tb_soc clock TYPED.fs  the file is the UART's input, and has the machine
//                          read its clock many times (rtl/clock.fs).  After
//                          each reading it sends MARK and the reading's low
//                          sixteen bits, the low byte first.  Each reading
//                          is compared with the cycles since the reset

#include "Vsoc.h"
#include <cstdio>
#include <cstring>
#include <vector>

#define MARK    30      // the character before a reading
#define AFTER   16      // the most cycles from a reading to the MARK sent after it
#define ENOUGH  256     // the milliseconds the readings must pass, so that both bytes are compared

int main(int argc, char **argv) {
    bool clock = argc == 3 && !strcmp(argv[1], "clock");
    FILE *from = clock ? fopen(argv[2], "rb") : stdin;
    if (!from) { perror(argv[2]);  return 2; }
    Vsoc top;
    std::vector<unsigned char> in;
    for (int c; (c = getc(from)) != EOF;) in.push_back(c);
    size_t at = 0;
    unsigned long long cycles = 0, marked = 0;
    int taking = 0;                 // the bytes of a reading still to come
    unsigned reading = 0, last = 0;
    long readings = 0, wrong = 0;
    top.rst = 1;
    top.clk = 0;  top.eval();  top.clk = 1;  top.eval();
    top.rst = 0;
    while (!top.halted && cycles < 2000000000ull) {
        top.tx_ready = 1;
        top.rx_valid = at < in.size();
        top.rx_data = at < in.size() ? in[at] : 0;
        top.clk = 0;  top.eval();
        if (top.tx_valid) {
            if (taking == 2) { reading = top.tx_data;  taking--; }
            else if (taking == 1) {
                reading |= (unsigned)top.tx_data << 8;  taking--;
                unsigned least = (marked - AFTER) / MSEC & 0xffff, most = marked / MSEC & 0xffff;
                readings++;
                last = reading;
                if (reading != least && reading != most && ++wrong <= 20)
                    printf("FAIL at cycle %llu the clock read %u, and %u milliseconds had passed\n", marked, reading, most);
            } else if (clock && top.tx_data == MARK) { marked = cycles;  taking = 2; }
            else putchar(top.tx_data);
        }
        if (top.rx_ready) at++;
        top.clk = 1;  top.eval();
        cycles++;
    }
    if (clock) {
        printf("\n%ld readings of the clock, the last %u, and %ld wrong\n", readings, last, wrong);
        if (last < ENOUGH) printf("FAIL the readings are to pass %d milliseconds\n", ENOUGH);
        if (!top.halted) printf("FAIL the machine did not halt\n");
        return !top.halted || wrong || last < ENOUGH;
    }
    fprintf(stderr, "\n%s after %llu cycles\n", top.halted ? "halted" : "stopped", cycles);
    return top.halted ? 0 : 1;
}
