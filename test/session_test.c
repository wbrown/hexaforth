//
// session_test VM.out CPU.out SOC.out [CPU.err]
//
// Compares what the Verilog printed when a session was typed at it with
// what vm.c printed.  vm.c is the reference.
//
// One file (rtl/session.fs: arithmetic, definitions, recursion, loops, a
// task and its pauses) is typed at the nucleus on three machines: the
// reference VM, the Verilog CPU with a plain memory (rtl/tb.cpp), and the
// whole system, which is the CPU with its own memory (rtl/tb_soc.cpp).
// The build saves the output of each.  This program compares the three
// outputs line by line, ignoring line endings and skipping empty lines
// (session.h).
//
// The VM adds three lines of its own to the machine's output: two about
// the image it loaded, at the start, and one with the number of
// instructions it executed, at the end.  Those lines do not come from the
// machine, and are skipped.
//
// It prints how many lines it compared and what they were.  It fails if
// there were none, because then it compared nothing.  With CPU.err, which
// is the test bench's own report of the run, it ends by printing the last
// line of that file: the number of cycles the session took.
//

#include <stdio.h>
#include "session.h"

int main(int argc, char *argv[]) {
    if (argc < 4 || argc > 5) {
        fprintf(stderr, "Usage: %s VM.out CPU.out SOC.out [CPU.err]\n", argv[0]);
        return(1);
    }
    said vm = lines_of(argv[1], 1), cpu = lines_of(argv[2], 0), soc = lines_of(argv[3], 0);
    int failed = !same(&vm, "vm.c", &cpu, "the CPU");
    failed += !same(&cpu, "the CPU", &soc, "the whole system");
    if (!vm.n) {
        printf("FAIL vm.c sent nothing: nothing was compared\n");
        failed++;
    }
    if (!failed) {
        printf("nucleus session: CPU and whole system match vm.c, %ld lines\n", vm.n);
        for(long n=0; n < cpu.n; n++) puts(cpu.line[n]);
    }
    if (argc > 4) {
        said run = lines_of(argv[4], 0);
        if (run.n) puts(run.line[run.n - 1]);
    }
    return(failed != 0);
}
