//
// Created by Wes Brown on 12/31/20.
//

#ifndef HEXAFORTH_VM_H
#define HEXAFORTH_VM_H

#include <inttypes.h>
#include <stdio.h>
#include "vm_opcodes.h"

typedef struct { int EIP;
    int        HERE;
    int        SP;
    int        RSP;
    int        DBGP;
    uint16_t   memory[MEM_MOST / 2];        // sized for the largest machine; this machine uses MEM_BYTES of it
    int64_t    DSTACK_park;
    int64_t    DSTACK[STACK_CELLS];
    int64_t    RSTACK_park;
    int64_t    RSTACK[STACK_CELLS];
    int64_t    DBGSTACK_park;
    int64_t    DBGSTACK[32];
    FILE       *OUT;
    FILE       *IN;
    char*      meta[65536];
    word_node* words;
    uint64_t   CYCLES;                  // the instructions run, as of when the loop last stopped
    uint64_t   NOW;                     // the instructions run before the one that is reading a port
    FILE       *DISKS[DISK_DRIVES];     // the file behind each disk, or NULL
    int64_t    DISKBLK;                 // the block number last written to the disk port: it selects a disk and a block
    int64_t    DISKBLOCKS[DISK_DRIVES]; // the number of blocks on each disk
    } context;

static inline uint8_t clz(uint64_t N);
static inline int64_t io_write_handler(context *ctx, uint64_t io_addr, int64_t io_write);
static inline int64_t io_read_handler(context *ctx, uint64_t io_addr);
int vm(context *ctx);

#endif //HEXAFORTH_VM_H
