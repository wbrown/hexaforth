//
// session.h - what a machine printed in a session, read as lines and
// compared with what vm.c printed, for the tests that include it.
//

#ifndef HEXAFORTH_SESSION_H
#define HEXAFORTH_SESSION_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../util/room.h"

#define OWN_FIRST   2                           // the number of lines the VM writes before the machine's output
static const char OWN_LAST[] = " instructions executed]";       // the end of the line the VM writes after it

typedef struct {
    char** line;
    long n, room;
} said;

static int nothing_in(const char* line) { return(!line[0] || line[0] == '\n'); }

// Reads a file's lines, each without its newline and with everything else
// the machine sent, a carriage return included.  Skips empty lines and, for
// the VM's output, the VM's own lines.
static said lines_of(const char* path, int of_the_vm) {
    FILE* in = fopen(path, "r");
    if (in == NULL) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    said all = { NULL, 0, 0 };
    char* line = NULL;
    long room = 0, read = 0;
    while (line_of(in, &line, &room)) {
        read++;
        if (of_the_vm && (read <= OWN_FIRST || strstr(line, OWN_LAST))) continue;
        if (nothing_in(line)) continue;
        line[strcspn(line, "\n")] = '\0';               // remove the newline, which the last line of a file may lack
        ONE_MORE(all.line, all.n, all.room);
        all.line[all.n] = room_for(strlen(line) + 1, 1);
        strcpy(all.line[all.n++], line);
    }
    fclose(in);
    free(line);
    return(all);
}

// Returns 1 if two outputs are the same.  Prints the first line where
// they differ.
static int same(const said* a, const char* a_is, const said* b, const char* b_is) {
    for(long n=0; n < a->n || n < b->n; n++) {
        const char* x = n < a->n ? a->line[n] : "(nothing more)";
        const char* y = n < b->n ? b->line[n] : "(nothing more)";
        if (!strcmp(x, y)) continue;
        printf("FAIL line %ld: %s sent\n    %s\n  and %s sent\n    %s\n", n + 1, a_is, x, b_is, y);
        return(0);
    }
    return(1);
}

#endif //HEXAFORTH_SESSION_H
