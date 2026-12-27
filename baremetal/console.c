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
// console --clock BITS SENT.out TYPED.fs QEMU ARGUMENT...
//
// Tests the machine's clock (MODEL.md, The clock) against the host's.  BITS
// is the size of its cell.  The file defines a word, `now`, that prints
// `ms=` and a reading.  It is typed several times, with a pause between.
// The host knows when it typed `now` and when the reading came back, and
// the machine read its clock between the two.  So the time between two
// readings is at least from the first coming back to the second being
// typed, and at most from the first being typed to the second coming back.
// A reading is also at most the time since QEMU was started.  Then `bye` is
// typed.
//

#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../test/session.h"

#define SILENT  30                      // the longest the machine may go without printing, in seconds.  It is a choice
#define BAD_LONG    4                   // the number of instructions `1 0 ! ;` is at most
#define BAD_AT      "bad="              // what test/traps.fs prints before the word's execution token
#define READING_AT  "ms="               // what test/clock.fs prints before a reading of the clock
#define READINGS    6                   // how many times the clock is read
#define PAUSE       250                 // the milliseconds between one reading and the next.  Both are choices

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

// Returns the host's time in milliseconds.
static double host_ms(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return((double)now.tv_sec * 1e3 + (double)now.tv_nsec / 1e6);
}

// Starts QEMU.  `*to` receives the end of its standard input to write to,
// and `*from` the end of its standard output to read.
static pid_t started(char** command, int* to, int* from) {
    int in[2], out[2];
    if (pipe(in) || pipe(out)) fail("a pipe");
    pid_t qemu = fork();
    if (qemu < 0) fail("fork");
    if (!qemu) {
        dup2(in[0], 0);
        dup2(out[1], 1);
        close(in[1]);
        close(out[0]);
        execvp(command[0], command);
        perror(command[0]);
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    signal(SIGPIPE, SIG_IGN);           // if QEMU does not start, the comparison says so
    *to = in[1], *from = out[0];
    return(qemu);
}

// A reading of the machine's clock, and the host's time when it was asked
// for and when it had come back.
typedef struct {
    long long ms;
    double asked, came;
} reading;

// Types `now` and waits for the reading.  Returns 0 if none comes.
static int read_clock(int to, int from, FILE* sent, reading* it) {
    static const char ask[] = "now\n";
    char got[4096];                     // what has been printed since: the echo, and the reading
    size_t len = 0;
    it->asked = host_ms();
    if (write(to, ask, sizeof(ask) - 1) != sizeof(ask) - 1) return(0);
    while (len < sizeof(got) - 1) {
        struct pollfd more = { from, POLLIN, 0 };
        if (poll(&more, 1, SILENT * 1000) <= 0) return(0);
        ssize_t n = read(from, got + len, sizeof(got) - 1 - len);
        if (n <= 0) return(0);
        it->came = host_ms();
        fwrite(got + len, 1, (size_t)n, sent);
        len += (size_t)n;
        got[len] = '\0';
        for(const char* at = got; (at = strstr(at, READING_AT)); at++) {
            char* end;
            it->ms = strtoll(at + strlen(READING_AT), &end, 10);
            if (end != at + strlen(READING_AT) && *end) return(1);      // a number, and what follows it
        }
    }
    return(0);
}

// Returns 1 if the machine's clock keeps the host's time.
static int keeps_time(int bits, int to, int from, FILE* sent, double began) {
    const unsigned long long cell = ~0ull >> (64 - bits);
    reading first, is;
    int right = 1;
    for(int idx=0; idx < READINGS; idx++) {
        if (idx) usleep(PAUSE * 1000);
        if (!read_clock(to, from, sent, &is)) {
            printf("FAIL the machine did not print a reading of its clock\n");
            return(0);
        }
        // The first is not a measure of anything but the start: the file is
        // still being read when it is asked for.
        double at = (double)((unsigned long long)is.ms & cell);
        if (at > is.came - began + 1) {
            printf("FAIL the clock read %.0f ms, and QEMU was started %.0f ms before\n", at, is.came - began);
            right = 0;
        }
        if (!idx) continue;
        if (idx == 1) {
            first = is;
            continue;
        }
        double passed = (double)((unsigned long long)(is.ms - first.ms) & cell);
        double least = is.asked - first.came, most = is.came - first.asked;
        int kept = passed >= least - 1 && passed <= most + 1;           // a reading is the whole milliseconds
        printf("%s %.0f ms passed on the machine, and from %.1f to %.1f on the host\n",
               kept ? "ok  " : "FAIL", passed, least, most);
        right &= kept;
    }
    return(right);
}

int main(int argc, char *argv[]) {
    const char* awaited = NULL;         // what a task is to print before `bye` is typed, or NULL
    int traps = argc > 1 && !strcmp(argv[1], "--traps");
    int clocked = 0;                    // the bits of the machine's cell, if its clock is tested
    if (argc > 2 && !strcmp(argv[1], "--clock")) {
        clocked = atoi(argv[2]);
        if (clocked < 16 || clocked > 64) {
            printf("FAIL a cell is not %s bits\n", argv[2]);
            return(1);
        }
        argc--, argv++;                 // it is where VM.out would be
    }
    if (argc > 2 && !strcmp(argv[1], "--waits")) {
        awaited = argv[2];
        argc--, argv++;                 // it is where VM.out would be
    }
    if (argc < 5) {
        fprintf(stderr, "Usage: %s VM.out | --waits TEXT | --traps | --clock BITS SENT.out TYPED.fs QEMU ARGUMENT...\n", argv[0]);
        return(1);
    }
    said want = { NULL, 0, 0 };
    int compares = !awaited && !traps && !clocked;
    if (compares) want = lines_of(argv[1], 1);
    unsigned char* typed;
    size_t len = file_bytes(argv[3], &typed);
    if ((compares && !want.n) || !len) {
        printf("FAIL there is nothing to %s\n", len ? "compare with" : "type");
        return(1);
    }
    if (awaited && (!*awaited || memmem(typed, len, awaited, strlen(awaited)))) {
        printf("FAIL %s has the text a task is to print, and the machine echoes it\n", argv[3]);
        return(1);
    }

    int to, out;
    double began = host_ms();
    pid_t qemu = started(argv + 4, &to, &out);
    FILE* sent = fopen(argv[2], "wb");
    if (!sent) fail(argv[2]);
    static unsigned char bye[] = "bye\n";
    int kept = 1;
    if (clocked) {
        kept = write(to, typed, len) == (ssize_t)len && keeps_time(clocked, to, out, sent, began);
        typed = bye, len = sizeof(bye) - 1;
    }

    struct pollfd from[2] = { { out, POLLIN, 0 }, { to, POLLOUT, 0 } };
    size_t gone = 0, matched = 0;       // how much is typed, and how much of the awaited text has just been printed
    int halted = 1, waited = 0;
    for(;;) {
        if (poll(from, gone < len ? 2 : 1, SILENT * 1000) <= 0) {
            halted = 0;
            kill(qemu, SIGKILL);
            break;
        }
        if (gone < len && from[1].revents) {
            ssize_t took = write(to, typed + gone, len - gone < 512 ? len - gone : 512);
            gone = took > 0 ? gone + (size_t)took : len;
        }
        if (!from[0].revents) continue;
        char some[4096];
        ssize_t n = read(out, some, sizeof(some));
        if (n <= 0) break;              // QEMU has exited
        fwrite(some, 1, (size_t)n, sent);
        fflush(sent);
        for(ssize_t at=0; awaited && !waited && at < n; at++) {         // the text is one character, repeated or not
            matched = some[at] == awaited[matched] ? matched + 1 : some[at] == awaited[0];
            waited = !awaited[matched];
        }
        if (waited == 1) {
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
    } else if (clocked) {
        failed = !kept;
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
    else if (clocked) printf("the clock of the machine on QEMU keeps the host's time, and the machine halted\n");
    else if (awaited) printf("the machine on QEMU ran a task while it waited for a character, and halted\n");
    else printf("the machine on QEMU matches vm.c, %ld lines, and halted\n", want.n);
    for(long n=0; n < got.n; n++) puts(got.line[n]);
    return(0);
}
