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
// console --waits TEXT SENT.out TYPED.fs QEMU ARGUMENT...
//
// Tests that the machine runs its other tasks while it waits for a
// character (MODEL.md, The ports).  The file starts a task that prints
// TEXT, and leaves the machine at its prompt.  Nothing more is typed until
// TEXT has been printed, and then `bye` is.  A machine that only waits
// never prints it, and fails when it has been silent for SILENT seconds.
// The machine echoes what is typed, so the file must not have TEXT in it.
//
// console --traps SENT.out TYPED.fs QEMU ARGUMENT...
//
// Tests that a kernel built with STRICT stops at a store it does not allow.
// The file prints `bad=` and the execution token, in hex, of a word that
// makes such a store, and then runs that word.  The machine is to print `!`
// and the address of the instruction that stored, which must be one of that
// word's first BAD_LONG, and nothing after it, and then turn its power off.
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
#define BAD_LONG    4                   // the number of instructions `1 0 ! ;` is at most
#define BAD_AT      "bad="              // what test/traps.fs prints before the word's execution token

static void fail(const char* what) {
    perror(what);
    exit(EXIT_FAILURE);
}

// Returns 1 if the last line the machine sent is `!` and an address in the
// word whose execution token it printed.
static int trapped(const said* got) {
    const char* last = got->n ? got->line[got->n - 1] : "";
    const char* mark = strrchr(last, '!');
    unsigned long bad = 0, at = 0;
    int told = 0, len = 0;
    for(long n=0; n < got->n; n++) {
        const char* text = strstr(got->line[n], BAD_AT);
        while (text && sscanf(text + strlen(BAD_AT), "%lx", &bad) != 1) text = strstr(text + 1, BAD_AT);
        told |= text != NULL;
    }
    if (!told) {
        printf("FAIL the machine did not print %s and an execution token\n", BAD_AT);
        return(0);
    }
    if (!mark || sscanf(mark, "!%8lx%n", &at, &len) != 1 || len != 9 || mark[len]) {
        printf("FAIL the last line is not to end with ! and an address, and is \"%s\"\n", last);
        return(0);
    }
    if (at < bad || at >= bad + BAD_LONG) {
        printf("FAIL the machine stopped at $%lX, and the word that stores is at $%lX\n", at, bad);
        return(0);
    }
    return(1);
}

int main(int argc, char *argv[]) {
    const char* awaited = NULL;         // what a task is to print before `bye` is typed, or NULL
    int traps = argc > 1 && !strcmp(argv[1], "--traps");
    if (argc > 2 && !strcmp(argv[1], "--waits")) {
        awaited = argv[2];
        argc--, argv++;                 // it is where VM.out would be
    }
    if (argc < 5) {
        fprintf(stderr, "Usage: %s VM.out | --waits TEXT | --traps SENT.out TYPED.fs QEMU ARGUMENT...\n", argv[0]);
        return(1);
    }
    said want = { NULL, 0, 0 };
    if (!awaited && !traps) want = lines_of(argv[1], 1);
    unsigned char* typed;
    size_t len = file_bytes(argv[3], &typed);
    if ((!awaited && !traps && !want.n) || !len) {
        printf("FAIL there is nothing to %s\n", len ? "compare with" : "type");
        return(1);
    }
    if (awaited && (!*awaited || memmem(typed, len, awaited, strlen(awaited)))) {
        printf("FAIL %s has the text a task is to print, and the machine echoes it\n", argv[3]);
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
    size_t gone = 0, matched = 0;       // how much is typed, and how much of the awaited text has just been printed
    int halted = 1, waited = 0;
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
        for(ssize_t at=0; awaited && !waited && at < n; at++) {         // the text is one character, repeated or not
            matched = some[at] == awaited[matched] ? matched + 1 : some[at] == awaited[0];
            waited = !awaited[matched];
        }
        if (waited == 1) {
            static unsigned char bye[] = "bye\n";
            typed = bye, len = sizeof(bye) - 1, gone = 0;
            waited = 2;                 // it is typed once
        }
    }
    int status;
    waitpid(qemu, &status, 0);
    fclose(sent);

    said got = lines_of(argv[2], 0);
    int failed = 0;
    if (traps) {
        failed = !trapped(&got);
    } else if (!awaited) {
        failed = !same(&want, "vm.c", &got, "the machine on QEMU");
    } else if (!waited) {
        printf("FAIL no other task ran while the machine waited for a character: %s was not printed\n", awaited);
        failed = 1;
    }
    if (!halted) {
        printf("FAIL the machine did not halt: it printed nothing for %d seconds and QEMU was still running\n", SILENT);
        failed = 1;
    } else if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        printf("FAIL QEMU ended with an error\n");
        failed = 1;
    }
    if (failed) return(1);
    if (traps) printf("the machine on QEMU stopped at a store into its ROM, said where, and turned its power off\n");
    else if (awaited) printf("the machine on QEMU ran a task while it waited for a character, and halted\n");
    else printf("the machine on QEMU matches vm.c, %ld lines, and halted\n", want.n);
    for(long n=0; n < got.n; n++) puts(got.line[n]);
    return(0);
}
