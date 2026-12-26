//
// difftest KERNEL.bin CASES.bin KERNEL.symbols IMAGE.hex
//
// Runs a kernel against vm.c, which is the reference machine.  IMAGE.hex is
// the image of the kernel's system, which says the machine the kernel is for
// (util/image.h).  The size of its cell says which CPU the kernel runs on:
// an AArch64 for 64-bit cells, and a 32-bit Arm running Thumb for 16-bit
// cells.
//
// CASES.bin is the file difftest_dump wrote.  Each case has a machine's
// memory and its starting address, the input it will read, and the state
// vm.c reached when it ran the case: the two stacks, the output it wrote,
// and its memory.  Each case is run here on the kernel under Unicorn,
// which emulates that CPU with only the memory it is given and a UART.
// Like vm.c it has no devices: where the kernel has its device cells, every
// read gives zero.  The kernel must halt with the same stacks, the same
// output and the same memory, byte for byte.
//
// The kernel is loaded at the address it is linked for (_start), and its
// boot stub is run once, up to the point where it fetches its first
// instruction (next).  Every case then starts from the state the stub
// left.  `image` is the address where the kernel has the machine's memory,
// and the stacks follow that memory.  `halt` is the address the kernel
// stops at.  Those four are the kernel's own symbols, which the build
// keeps in a file beside the kernel (symbols.h).
//

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicorn/unicorn.h>
#include "../util/image.h"
#include "../vm_constants.h"
#include "symbols.h"

#define RAM        0x40000000ull       // the address of the memory of QEMU's virt machine
#define UART        0x09000000ull       // the address of its UART
#define UART_DATA   0x00                // the UART's data register: one character
#define UART_FLAGS  0x18                // the UART's flag register
#define RX_EMPTY    0x10                // the flag that says there is nothing to read
#define DEVICES     0x0a000000ull       // the address of its virtio-mmio slots, which are the kernel's device cells (DEV_BASE)
#define DEVICES_BYTES 0x4000            // 32 slots of 512 bytes
#define STEPS       100000              // the most instructions a case may run.  It is a choice, and more than any case needs
#define SHOWN       40                  // the most failures that are printed
#define STACK_BYTES ((uint64_t)STACK_CELLS * CELL_BYTES)        // the size of one stack; STACK_CELLS is the machine's
#define MAPPED      0x1000              // the unit the emulator maps memory in

// A CPU a kernel runs on, and the registers the kernel keeps the machine
// in.  `odd` is added to an address the emulator is started at: Thumb code
// is started at its address plus one.
typedef struct {
    int cell_bits;                      // the cell of the kernels that run on it
    const char* name;
    uc_arch arch;
    uc_mode mode;
    int odd;
    int pc;                             // the CPU's own program counter
    int eip, t, r, ds, rs;              // the machine's program counter, the top of each stack, and the pointer to each
} cpu;

static const cpu CPUS[] = {
    {64, "AArch64", UC_ARCH_ARM64, UC_MODE_ARM, 0, UC_ARM64_REG_PC,
     UC_ARM64_REG_X21, UC_ARM64_REG_X22, UC_ARM64_REG_X23, UC_ARM64_REG_X24, UC_ARM64_REG_X25},
    {16, "Thumb", UC_ARCH_ARM, UC_MODE_THUMB, 1, UC_ARM_REG_PC,
     UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8, UC_ARM_REG_R9},
    {0}};

static uc_engine* uc;
static const uint8_t* rx;               // the input the case will read
static size_t rx_len, rx_at;            // its length, and the number of bytes read so far
static uint8_t* tx;                     // everything the case has written; the buffer grows as needed
static size_t tx_len, tx_room;

// Returns memory for `count` items of `size` bytes each, extending `had`.
// Exits if there is not enough memory.
static void* more_room(void* had, size_t count, size_t size) {
    void* room = realloc(had, (count ? count : 1) * size);
    if (room == NULL) {
        fprintf(stderr, "difftest: there is no room for %zu of %zu bytes\n", count, size);
        exit(EXIT_FAILURE);
    }
    return(room);
}

// Exits with a message if a call to the emulator failed.
static void must(uc_err err, const char* what) {
    if (err == UC_ERR_OK) return;
    fprintf(stderr, "difftest: %s: %s\n", what, uc_strerror(err));
    exit(EXIT_FAILURE);
}

// Emulates the UART.  A read of the flag register tells whether there is
// more input.  A read of the data register takes the next character of the
// input.  A write to the data register is a character of output.
static void uart(uc_engine* on, uc_mem_type type, uint64_t address, int size, int64_t value, void* user) {
    uint64_t at = address - UART;
    uint32_t is = 0;
    if (type == UC_MEM_READ && at == UART_FLAGS) {
        is = rx_at < rx_len ? 0 : RX_EMPTY;
        uc_mem_write(on, address, &is, 4);
    } else if (type == UC_MEM_READ && at == UART_DATA) {
        is = rx_at < rx_len ? rx[rx_at++] : 0;
        uc_mem_write(on, address, &is, 4);
    } else if (type == UC_MEM_WRITE && at == UART_DATA) {
        if (tx_len == tx_room) tx = more_room(tx, tx_room = 2 * tx_room + MAPPED, 1);
        tx[tx_len++] = (uint8_t)value;
    }
}

// Emulates a machine with no devices.  A read of a device cell gives zero,
// whatever the kernel wrote there before.
static void no_device(uc_engine* on, uc_mem_type type, uint64_t address, int size, int64_t value, void* user) {
    static const uint8_t zero[8];
    uc_mem_write(on, address, zero, (size_t)size);
}

// Returns the value of a register.
static uint64_t reg(int which) {
    uint64_t value = 0;
    uc_reg_read(uc, which, &value);
    return(value);
}

// Reads a stack as the kernel keeps it, and compares it with the cells it
// is to have, which are 64 bits each in the file of cases.  The top cell is
// in a register, and the cells under it are in memory, starting one cell
// past the stack's base.  The bits of a register above a cell must be
// zero.  Returns true if the two are the same.  `*depth` receives the
// stack's depth.
static bool stack_is(uint64_t base, int pointer, int top, const uint8_t* want, int want_depth, int* depth) {
    *depth = (int)((int64_t)(reg(pointer) - base) / CELL_BYTES);
    if (*depth < 0) *depth = 0;
    if (*depth != want_depth) return(false);
    for(int n=0; n < want_depth; n++) {
        uint64_t is = 0, cell;
        if (n == want_depth - 1) is = reg(top);
        else must(uc_mem_read(uc, base + (uint64_t)(n + 1) * CELL_BYTES, &is, CELL_BYTES), "a cell of a stack");
        memcpy(&cell, want + 8 * (size_t)n, 8);
        if (is != (cell & (UINT64_MAX >> (64 - CELL_BITS)))) return(false);
    }
    return(true);
}

// Appends one fault of a case to the text of its faults.  The text grows
// as needed.
static void also(char** why, const char* format, ...) {
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    size_t had = *why ? strlen(*why) : 0, more = vsnprintf(NULL, 0, format, args);
    va_end(args);
    *why = more_room(*why, had + more + 1, 1);
    vsnprintf(*why + had, more + 1, format, again);
    va_end(again);
}

// The file of cases, which is read one field at a time.  `at` is the
// offset of the next field.
static const uint8_t* cases;
static size_t cases_len, at;

// Returns the next n bytes of the cases.  Exits if the file ends before
// them.
static const uint8_t* take(size_t n) {
    if (at + n > cases_len) {
        fprintf(stderr, "difftest: the cases end in the middle of one\n");
        exit(EXIT_FAILURE);
    }
    at += n;
    return(cases + at - n);
}

// Returns the next 32-bit number of the cases.
static uint32_t u32(void) {
    uint32_t v;
    memcpy(&v, take(4), 4);
    return(v);
}

// Reads a whole file.  `*len` receives its length.  Exits if the file
// cannot be read.
static uint8_t* file(const char* path, size_t* len) {
    FILE* in = fopen(path, "rb");
    if (in == NULL) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fseek(in, 0, SEEK_END);
    *len = ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t* bytes = malloc(*len + 1);
    if (fread(bytes, 1, *len, in) != *len) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fclose(in);
    return(bytes);
}

int main(int argc, char *argv[]) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s KERNEL.bin CASES.bin KERNEL.symbols IMAGE.hex\n", argv[0]);
        return(1);
    }
    machine_from(argv[4]);
    const cpu* on = CPUS;
    while (on->cell_bits && on->cell_bits != CELL_BITS) on++;
    if (!on->cell_bits) {
        fprintf(stderr, "difftest: there is no kernel for %d-bit cells\n", CELL_BITS);
        return(1);
    }
    size_t code_len;
    uint8_t* code = file(argv[1], &code_len);
    cases = file(argv[2], &cases_len);
    uint64_t stacks = MEM_BYTES;                        // the stacks follow the machine's memory
    uint64_t dstack = stacks, rstack = stacks + STACK_BYTES;    // first the data stack, and then the return stack
    uint64_t start = symbol_at(argv[3], "_start"), image = symbol_at(argv[3], "image");
    uint64_t next = symbol_at(argv[3], "next"), halt = symbol_at(argv[3], "halt");

    // Map memory from the address QEMU has it at to the end of the kernel
    // or the end of the second stack, whichever is higher, rounded up to
    // the emulator's mapping unit.
    uint64_t end = image + stacks + 2 * STACK_BYTES;
    if (start + code_len > end) end = start + code_len;
    uint64_t mapped = (end - RAM + MAPPED - 1) / MAPPED * MAPPED;
    must(uc_open(on->arch, on->mode, &uc), on->name);
    must(uc_mem_map(uc, RAM, mapped, UC_PROT_ALL), "its memory");
    must(uc_mem_map(uc, UART, MAPPED, UC_PROT_ALL), "its UART");
    must(uc_mem_map(uc, DEVICES, DEVICES_BYTES, UC_PROT_ALL), "its device cells");
    must(uc_mem_write(uc, start, code, code_len), "the kernel");
    uc_hook hook, devices;
    must(uc_hook_add(uc, &hook, UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, uart, NULL, UART, UART + MAPPED - 1), "its UART");
    must(uc_hook_add(uc, &devices, UC_HOOK_MEM_READ, no_device, NULL, DEVICES, DEVICES + DEVICES_BYTES - 1), "its device cells");
    start |= on->odd;
    must(uc_emu_start(uc, start, next, 0, 0), "the kernel's start");       // run the boot stub once
    uc_context* booted;
    must(uc_context_alloc(uc, &booted), "the machine as it starts");
    must(uc_context_save(uc, booted), "the machine as it starts");

    uint8_t nothing[2 * STACK_BYTES];                   // zeros to clear the two stacks with
    memset(nothing, 0, sizeof(nothing));
    int total = 0, failed = 0;
    while (at < cases_len) {
        uint32_t label_len = u32();
        const char* label = (const char*)take(label_len);
        uint32_t eip = u32(), mem_len = u32();
        const uint8_t* memory = take(mem_len);
        rx_len = u32(), rx = take(rx_len), rx_at = 0;
        int32_t sp = (int32_t)u32(), rsp = (int32_t)u32();
        int want_d = sp > 0 ? sp : 0, want_r = rsp > 0 ? rsp : 0;
        const uint8_t* d_cells = take(8 * (size_t)want_d);
        const uint8_t* r_cells = take(8 * (size_t)want_r);
        uint32_t out_len = u32();
        const uint8_t* out = take(out_len);
        const uint8_t* want_mem = take(mem_len);
        total++;

        uc_context_restore(uc, booted);
        uc_mem_write(uc, image, memory, mem_len);
        uc_mem_write(uc, image + stacks, nothing, sizeof(nothing));
        uint64_t from = eip;
        uc_reg_write(uc, on->eip, &from);
        tx_len = 0;
        uc_err ran = uc_emu_start(uc, next | on->odd, halt, 0, STEPS);
        bool halted = ran == UC_ERR_OK && reg(on->pc) == halt;

        uint8_t* got_mem = more_room(NULL, mem_len, 1);
        char* why = NULL;
        if (!halted) also(&why, "did not halt%s%s; ", ran ? ": " : "", ran ? uc_strerror(ran) : "");
        int depth;
        if (!stack_is(image + dstack, on->ds, on->t, d_cells, want_d, &depth)) {
            also(&why, "the data stack is %d deep and is to be %d, or its cells differ; ", depth, want_d);
        }
        if (!stack_is(image + rstack, on->rs, on->r, r_cells, want_r, &depth)) {
            also(&why, "the return stack is %d deep and is to be %d, or its cells differ; ", depth, want_r);
        }
        uc_mem_read(uc, image, got_mem, mem_len);
        for(uint32_t idx=0; idx < mem_len; idx++) {
            if (got_mem[idx] != want_mem[idx]) {
                also(&why, "memory differs at 0x%x; ", idx);
                break;
            }
        }
        free(got_mem);
        if (tx_len != out_len || memcmp(tx, out, out_len)) {
            also(&why, "it wrote %d bytes and is to write %d, or they differ; ", (int)tx_len, (int)out_len);
        }
        if (why) {
            failed++;
            if (failed <= SHOWN) printf("FAIL %.*s: %s\n", (int)label_len, label, why);
            free(why);
        }
    }
    printf("%d/%d cases match vm.c\n", total - failed, total);
    return(failed || !total);
}
