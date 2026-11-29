//
// picture_test IMAGE.hex DISKS PICTURE.tiff own|half|doubled TYPED.fs ...
//
// Tests a dither that the benchmarks time, on the reference VM.  The
// machine is the nucleus on vm.c (nucleus.h), started from the system the
// benchmark runs the dither on, with the benchmarks' disks.  The files the
// benchmark types are typed at its prompt, and the bitmap is compared with
// the reference dither by the code the benchmarks' check uses
// (bench/bitmaps.h).
//
// The benchmarks run on the Verilog CPU, and only the target `bench` runs
// them.  A dither there fails when its machine lacks the memory for it.
// The machine of 64K cells dithers the picture at its own size on the
// system with the picture alone (forth/picture.fs), and that takes nearly
// all the memory the system leaves, so data added to that system can make
// the dither fail.  This test runs the same work where every test is run.
//
// IMAGE.hex is the system.  DISKS is its disks, with commas between them,
// the first being disk 0, as `hexaforth` is given them.  Each is opened
// for reading only.  PICTURE.tiff is the picture the machine finds on
// those disks, and the argument after it says which dither of the picture
// the bitmap must match (bench/check.c).  Each TYPED.fs is typed at the
// prompt, in order.  The last line typed asks where the bitmap is:
//     b @ . b 1+ @ .
//
// It prints how many cells of bitmap it compared.  It fails if the machine
// printed an error, if a cell differs, or if it compared none.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nucleus.h"
#include "../bench/bitmaps.h"

// Gives the machine its disks.  A machine is started without any (start),
// so this is called after it.
static void disks_are(const char* disks) {
    char* files = strdup(disks);
    int drive = 0;
    for(char* file = strtok(files, ","); file; file = strtok(NULL, ","), drive++) {
        if (drive == DISK_DRIVES) {
            fprintf(stderr, "%s: more disks than the %d a machine has\n", disks, DISK_DRIVES);
            exit(EXIT_FAILURE);
        }
        FILE* disk = fopen(file, "rb");
        if (!disk) {
            perror(file);
            exit(EXIT_FAILURE);
        }
        fseek(disk, 0, SEEK_END);
        machine.DISKS[drive] = disk;
        machine.DISKBLOCKS[drive] = ftell(disk) / DISK_BLOCK;
    }
    free(files);
}

// Queues every line of a file to be typed at the machine.
static void typed_is(const char* path) {
    FILE* in = fopen(path, "r");
    if (!in) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    char* text = NULL;
    long room = 0;
    while (line_of(in, &text, &room)) {
        text[strcspn(text, "\n")] = '\0';
        line("%s", text);
    }
    fclose(in);
    free(text);
}

int main(int argc, char *argv[]) {
    if (argc < 6) {
        fprintf(stderr, "Usage: %s IMAGE.hex DISKS PICTURE.tiff own|half|doubled TYPED.fs ...\n", argv[0]);
        return(1);
    }
    const char* is_picture = argv[3];
    const char* size = argv[4];
    alarm(600);                 // kill the test if the machine never stops

    nucleus_is(argv[1]);
    start();
    disks_are(argv[2]);
    for(int n=5; n < argc; n++) typed_is(argv[n]);
    type();

    char* why = could_not(said);
    if (!why) why = pictures(is_picture, size, (const uint8_t*)machine.memory, MEM_BYTES, said);
    if (why) {
        printf("FAIL %s, cells of %d bits: %s.  The machine said:\n%s\n", argv[argc - 1], CELL_BITS, why, said);
        return(1);
    }
    printf("ok   %s, cells of %d bits: the bitmap is the picture dithered a pixel at a time (%s)\n",
           argv[argc - 1], CELL_BITS, size);
    return(0);
}
