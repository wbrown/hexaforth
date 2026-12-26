//
// console VM.out SENT.out TYPED.fs QEMU ARGUMENT...
//
// Types a file at a machine on QEMU and compares what the machine prints
// with what vm.c printed for the same file (VM.out).
//
// QEMU and its arguments are the command to run.  The arguments must put
// the machine's serial line on QEMU's standard input and output.  What the
// machine prints is written to SENT.out as it comes.
//
// The file ends with `bye`, which halts the machine.  A machine that halts
// turns its power off, and QEMU exits, which ends the session.  A machine
// that prints nothing for SILENT seconds and has not halted has failed, and
// QEMU is stopped.  The two outputs are compared line by line
// (test/session.h).
//

#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../test/session.h"

#define SILENT  30                      // the longest the machine may go without printing, in seconds.  It is a choice

static void fail(const char* what) {
    perror(what);
    exit(EXIT_FAILURE);
}

int main(int argc, char *argv[]) {
    if (argc < 5) {
        fprintf(stderr, "Usage: %s VM.out SENT.out TYPED.fs QEMU ARGUMENT...\n", argv[0]);
        return(1);
    }
    said want = lines_of(argv[1], 1);
    unsigned char* typed;
    size_t len = file_bytes(argv[3], &typed);
    if (!want.n || !len) {
        printf("FAIL there is nothing to %s\n", want.n ? "type" : "compare with");
        return(1);
    }

    int in[2], out[2];
    if (pipe(in) || pipe(out)) fail("a pipe");
    pid_t qemu = fork();
    if (qemu < 0) fail("fork");
    if (!qemu) {
        dup2(in[0], 0);
        dup2(out[1], 1);
        close(in[1]);
        close(out[0]);
        execvp(argv[4], argv + 4);
        perror(argv[4]);
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    signal(SIGPIPE, SIG_IGN);           // if QEMU does not start, the comparison says so
    FILE* sent = fopen(argv[2], "wb");
    if (!sent) fail(argv[2]);

    struct pollfd from[2] = { { out[0], POLLIN, 0 }, { in[1], POLLOUT, 0 } };
    size_t gone = 0;
    int halted = 1;
    for(;;) {
        if (poll(from, gone < len ? 2 : 1, SILENT * 1000) <= 0) {
            halted = 0;
            kill(qemu, SIGKILL);
            break;
        }
        if (gone < len && from[1].revents) {
            ssize_t took = write(in[1], typed + gone, len - gone < 512 ? len - gone : 512);
            gone = took > 0 ? gone + (size_t)took : len;
        }
        if (!from[0].revents) continue;
        char some[4096];
        ssize_t n = read(out[0], some, sizeof(some));
        if (n <= 0) break;              // QEMU has exited
        fwrite(some, 1, (size_t)n, sent);
        fflush(sent);
    }
    int status;
    waitpid(qemu, &status, 0);
    fclose(sent);

    said got = lines_of(argv[2], 0);
    int failed = !same(&want, "vm.c", &got, "the machine on QEMU");
    if (!halted) {
        printf("FAIL the machine did not halt: it printed nothing for %d seconds and QEMU was still running\n", SILENT);
        failed = 1;
    } else if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        printf("FAIL QEMU ended with an error\n");
        failed = 1;
    }
    if (failed) return(1);
    printf("the machine on QEMU matches vm.c, %ld lines, and halted\n", want.n);
    for(long n=0; n < got.n; n++) puts(got.line[n]);
    return(0);
}
