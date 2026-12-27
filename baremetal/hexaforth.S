// hexaforth.S - bare-metal AArch64 hexaforth: boot stub, UART, inner loop.
//
// Same instruction semantics as vm.c.  The Forth image is appended at
// `image` and becomes cell 0 of the machine's memory.  It may be the
// kernel's ROM alone, the first 4KB of an image: what is after it is the
// machine's memory all the same, with nothing in it, and the ROM reads the
// rest from the machine's disk (cmake/kernels.cmake, a kernel that is ROM).  An
// address is the number of a cell; the program counter is the number of an
// instruction.
//
//   instructions 0x0000-0x0fff  page 0: kernel code
//   instructions 0x8000-0xffff  code pages for definitions made at run time
//   between and above them      dictionary and data
//
// Code is paged.  The program counter is a flat word address and a page is
// 4096 words (8KB).  A 13-bit branch target with bit 12 clear is an absolute
// address in the kernel, reachable from anywhere; with bit 12 set it is an
// offset within the page the branch itself is in.  Return addresses and
// execution tokens are full program counters, so `exit` and `execute` cross
// pages with no extra state.
//
// IO ports:
//   0xf1 write   UART transmit            (emit)
//   0xe0 read    UART receive, blocking   (key)
//   0xe1 read    true if a character is waiting   (key?)
//   0xe2 read    the milliseconds since the machine started
//   0xc0 write   latch the number of a device cell
//   0xc1         read or write the latched device cell
//   0xc2 write   a cell address: that cell's physical address is stored to
//                the latched device cell
//   0xc3 write   the address of a cell that holds a cell address, which is
//                replaced by that cell's physical address
//   0xd0 read    data stack depth      write: set it
//   0xd1 read    return stack depth    write: set it
//
// The stacks are 256 cells each and are not part of the VM's memory.  Setting
// a depth changes only the depth: T and R, which are copies of the top
// cells, are written back first, so the cells a lowered depth hides are
// there again when it is raised.

        .equ    UART_BASE,   0x09000000      // PL011 on QEMU `virt`
        .equ    UART_FR,     0x18
// Device cell n is the 64 bits at DEV_BASE + 8n: QEMU `virt` has its 32
// virtio-mmio slots there, 64 device cells each.
        .equ    DEV_BASE,    0x0a000000
        .equ    SYSTEM_OFF,  0x84000008      // PSCI's number for turning the power off
// An address is the number of a cell.  Memory is 2^ADDR_BITS cells, and the
// stacks come after it.
#define AT(r)   [MEM, r, lsl #3]
        .equ    DSTACK_BASE, 8 << ADDR_BITS
        .equ    KERNEL_ROM,  0x200           // strict: no store below this
        .equ    VAR_BASE,    0x800           // the first of the cells one instruction reaches
        .equ    RSTACK_OFF,  0x800           // 256 cells each
        .equ    STACKS_SIZE, 0x1000
        .equ    PROFILE_AT,  0x400000        // where the counts of a kernel that counts are

        .equ    IO_EMIT,     0xf1
        .equ    IO_KEY,      0xe0
        .equ    IO_KEYQ,     0xe1
        .equ    IO_MSECS,    0xe2
        .equ    IO_DEV,      0xc0            // the four device ports start here
        .equ    IO_SP,       0xd0
        .equ    IO_RSP,      0xd1

// Built with -DPROFILE, the kernel counts how often the instruction at each
// address is executed, to be read out of the machine.  (Nothing reads them
// now: the target `profile` counts on the reference VM.)
//
// Built with -DSTRICT, a fetch or store outside memory, a store into the
// first 4KB of the kernel, or a stack that leaves its 256 cells, sends '!'
// and the address of the instruction, and halts.  The Forth system does
// none of these.
//
// Built with -DIPS=n, the kernel executes n instructions a second and no
// more, and evenly: after every 256 it waits for the time at which a
// machine of that speed would have finished them.  If that time has passed
// already (the host is slower than that, or the machine has been waiting
// for a key) it carries on from now, and does not hurry to make it up.  It
// keeps the count and the time in two registers and nothing in memory.
        .macro  INMEM reg
#ifdef STRICT
        lsr     x17, \reg, #ADDR_BITS          // outside memory
        cbnz    x17, trap
#endif
        .endm

        .macro  INRANGE ptr, off
#ifdef STRICT
        sub     x16, \ptr, STK
        sub     x16, x16, #\off
        cmp     x16, #0x800
        b.hi    trap
#endif
        .endm

MEM     .req    x19     // host address of cell 0
IOA     .req    x20     // latched device cell number
PC      .req    x21     // word address of next instruction
T       .req    x22     // top of data stack
R       .req    x23     // top of return stack
DS      .req    x24     // data stack pointer; DS[-1] is N
RS      .req    x25     // return stack pointer
UART    .req    x26
STK     .req    x27     // host address of the data stack; the return stack follows
PROF    .req    x28     // with -DPROFILE: a count for each instruction address
GOVN    .req    x29     // with -DIPS: instructions left before the time is looked at
GOVT    .req    x18     // and the time before which the next of them may not start
RUNNING .req    x8      // with -DSTRICT: the address of the current instruction
INS     .req    x9      // current instruction
INSw    .req    w9
IO      .req    x10     // IN on the way into the ALU, OUT on the way out
N       .req    x11
D       .req    x13     // signed data stack delta
RD      .req    x14     // signed return stack delta
OLDT    .req    x15

        .text
        .globl  _start, next, halt
_start:
        mrs     x0, cntvct_el0                  // the clock counts from here
        adr     x1, began
        str     x0, [x1]
        adr     MEM, image
        mov     x0, #DSTACK_BASE
        add     STK, MEM, x0
        add     x1, STK, #STACKS_SIZE
        mov     x0, STK                         // clear the stacks
1:      str     xzr, [x0], #8
        cmp     x0, x1
        b.lo    1b
#ifdef BRIDGE
        mov     x0, MEM                         // the display, if there is a bridge to one
        bl      bridge_init
#endif
        mov     UART, #UART_BASE
#ifdef PROFILE
        add     PROF, STK, #STACKS_SIZE         // 65,536 counts of eight bytes, 4MB past the
        add     PROF, PROF, #PROFILE_AT         // stacks, clear of what the bridge takes
#endif
        mov     DS, STK
        add     RS, STK, #RSTACK_OFF
        mov     PC, #0
        mov     IOA, #0
        mov     T, #0
        mov     R, #0
#ifdef IPS
        mrs     GOVT, cntvct_el0
        mov     GOVN, #1                        // look at the time at once
#endif

next:
#ifdef IPS
        subs    GOVN, GOVN, #1
        b.eq    govern
governed:
#endif
#ifdef PROFILE
        ldr     x16, [PROF, PC, lsl #3]         // count this instruction
        add     x16, x16, #1
        str     x16, [PROF, PC, lsl #3]
#endif
#ifdef STRICT
        mov     RUNNING, PC                     // PC is the return address by the time an
                                                // instruction that also returns can trap
#endif
        ldrh    INSw, [MEM, PC, lsl #1]
        add     PC, PC, #1
        tbnz    INSw, #15, literal
        ubfx    w10, INSw, #13, #2              // op_type
        cbnz    w10, 1f
        cbz     INSw, halt
jump:   tbnz    INSw, #12, 2f
        and     PC, INS, #0xfff                 // bit 12 clear: kernel, absolute
        b       next
2:      sub     PC, PC, #1                      // bit 12 set: same page as the branch
        bfxil   PC, INS, #0, #12
        b       next
1:      cmp     w10, #2
        b.eq    call
        b.hi    alu
        mov     x10, T                          // 0branch
        ldr     T, [DS, #-8]!
        INRANGE DS, 0
        cbz     x10, jump
        b       next

call:   str     R, [RS], #8
        INRANGE RS, RSTACK_OFF
        mov     R, PC
        b       jump

literal:
        ubfx    w10, INSw, #12, #2              // shift selector
        and     x12, INS, #0xfff
        cmp     w10, #3
        b.eq    variable
        add     w10, w10, w10, lsl #1
        lsl     w10, w10, #2                    // * 12
        lsl     x12, x12, x10
        tbnz    INSw, #14, 1f                   // imm+ : add to T
        str     T, [DS], #8
        INRANGE DS, 0
        mov     T, #0
1:      add     T, T, x12
        b       next

// A shift selector of 3 is not a literal: the twelve bits pick one of the
// 4,096 cells from VAR_BASE, which is fetched, or has T stored in it.
variable:
        add     x12, x12, #VAR_BASE
        INMEM   x12
        tbnz    INSw, #14, 1f
        str     T, [DS], #8                     // fetch: push it
        INRANGE DS, 0
        ldr     T, AT(x12)
        b       next
1:      str     T, AT(x12)                      // store: T goes, and is popped
        ldr     T, [DS, #-8]!
        INRANGE DS, 0
        b       next

alu:    ldur    N, [DS, #-8]
        ubfx    w12, INSw, #10, #2              // in_mux
        cmp     w12, #1
        csel    IO, N, T, lo                    // 0: N   1: T
        b.ls    1f
        mov     IO, R                           // 3: R
        tbnz    w12, #0, 1f
        INMEM T
        ldr     IO, AT(T)                       // 2: [T]
1:      ubfx    w12, INSw, #4, #4               // alu_op
        adr     x16, alu_ops
        add     x16, x16, x12, lsl #3
#ifdef STRICT
        cmp     w12, #14                        // [IN] fetches at IN
        b.ne    9f
        INMEM IO
9:
#endif
        cmp     N, IO                           // flags for the compare ops
        br      x16

        // Sixteen two-instruction slots, indexed by alu_op.
alu_ops:
        b       alu_done                        //  0  IN->
        nop
        stur    T, [DS, #-8]                    //  1  T<>N,IN->
        b       swap_t
        stur    T, [DS, #-8]                    //  2  T->N,IN->
        b       alu_done
        add     IO, IO, N                       //  3  IN+N
        b       alu_done
        and     IO, IO, N                       //  4  IN&N
        b       alu_done
        orr     IO, IO, N                       //  5  IN|N
        b       alu_done
        eor     IO, IO, N                       //  6  IN^N
        b       alu_done
        mul     IO, IO, N                       //  7  IN*N
        b       alu_done
        mvn     IO, IO                          //  8  ~IN
        b       alu_done
        csetm   IO, eq                          //  9  IN==N
        b       alu_done
        csetm   IO, lt                          // 10  N<IN
        b       alu_done
        csetm   IO, lo                          // 11  Nu<IN
        b       alu_done
        lsr     IO, IO, T                       // 12  IN>>T
        b       alu_done
        lsl     IO, IO, T                       // 13  IN<<T
        b       alu_done
        ldr     IO, AT(IO)                      // 14  [IN]
        b       alu_done
        cmp     IO, #IO_KEY                     // 15  io[IN]
        b.ne    io_read
key:
#ifdef BRIDGE
        bl      bridge_poll
#endif
        ldr     w12, [UART, #UART_FR]
        tbnz    w12, #4, key                    // RXFE: nothing received yet
        ldr     w10, [UART]
        and     IO, IO, #0xff
        b       alu_done
io_read:
        cmp     IO, #IO_KEYQ
        b.ne    7f
#ifdef BRIDGE
        bl      bridge_poll
#endif
        ldr     w12, [UART, #UART_FR]
        tst     w12, #0x10                      // RXFE clear: something is waiting
        csetm   IO, eq
        b       alu_done
7:      cmp     IO, #IO_DEV + 1                 // 0xc1: the latched device cell
        b.ne    5f
        mov     x16, #DEV_BASE
        ldr     IO, [x16, IOA, lsl #3]
        b       alu_done
5:      cmp     IO, #IO_MSECS
        b.ne    5f
        mrs     x16, cntvct_el0                 // the timer's ticks since the machine started,
        ldr     x17, began
        sub     x16, x16, x17
        mrs     x17, cntfrq_el0                 // by its ticks in a millisecond
        mov     x12, #1000
        udiv    x17, x17, x12
        udiv    IO, x16, x17
        b       alu_done
5:      cmp     IO, #IO_SP
        b.eq    1f
        cmp     IO, #IO_RSP
        mov     IO, #0
        b.ne    alu_done
        sub     IO, RS, #RSTACK_OFF
        b       2f
1:      mov     IO, DS
2:      sub     IO, IO, STK
        asr     IO, IO, #3
        b       alu_done
swap_t: mov     T, N

alu_done:
        tst     INSw, #0x1000                   // RET: R->PC
        csel    PC, R, PC, ne
        sbfx    D, INS, #2, #2
        sbfx    RD, INS, #0, #2
        add     DS, DS, D, lsl #3
        add     RS, RS, RD, lsl #3
        INRANGE DS, 0
        INRANGE RS, RSTACK_OFF
        cmp     D, #0
        b.le    1f
        stur    T, [DS, #-8]                    // pushed: old T becomes N
1:      cmp     RD, #0
        b.le    1f
        stur    R, [RS, #-8]
1:      mov     OLDT, T
        tbz     D, #63, 1f
        ldr     T, [DS]                         // popped: refill T
1:      ubfx    w12, INSw, #8, #2               // out_mux
        cbz     w12, out_t
        cmp     w12, #2
        b.eq    out_io
        b.hi    out_mem
        mov     R, IO                           // 1: ->R
        b       next
out_mem:
        INMEM OLDT
#ifdef STRICT
        cmp     OLDT, #KERNEL_ROM               // the first 4KB is never written
        b.lo    trap
#endif
        str     IO, AT(OLDT)                    // 3: ->[T]
        b       fix_r
out_io: cmp     OLDT, #IO_EMIT                  // 2: ->io[T]
        b.ne    2f
1:      ldr     w12, [UART, #UART_FR]
        tbnz    w12, #5, 1b                     // TXFF: transmit FIFO full
        str     w10, [UART]
        b       fix_r
2:      sub     x12, OLDT, #IO_DEV              // device ports 0xc0-0xc3
        cmp     x12, #3
        b.hi    8f
        cbnz    x12, 5f
        mov     IOA, IO                         // 0xc0: latch a device cell's number
        b       fix_r
5:      cmp     x12, #2
        b.hi    7f
        b.lo    6f
        add     IO, MEM, IO, lsl #3             // 0xc2: the physical address of cell IO
6:      mov     x16, #DEV_BASE                  // 0xc1 and 0xc2: store to the latched device cell
        str     IO, [x16, IOA, lsl #3]
        b       fix_r
7:      INMEM IO                                // 0xc3: the cell at IO holds a cell address
#ifdef STRICT
        cmp     IO, #KERNEL_ROM
        b.lo    trap
#endif
        ldr     x16, AT(IO)
        add     x16, MEM, x16, lsl #3           // which becomes that cell's physical address
        str     x16, AT(IO)
        b       fix_r
8:      add     x12, STK, IO, lsl #3            // new stack pointer
        cmp     OLDT, #IO_SP
        b.ne    4f
        str     T, [DS]                         // T back to its cell first
        mov     DS, x12
        ldr     T, [DS]
        b       fix_r
4:      cmp     OLDT, #IO_RSP
        b.ne    fix_r
        tbnz    RD, #63, 5f                     // R too, unless it was just popped
        str     R, [RS]
5:      add     RS, x12, #RSTACK_OFF
        ldr     R, [RS]
        b       next
out_t:  mov     T, IO                           // 0: ->T
fix_r:  tbz     RD, #63, next
        ldr     R, [RS]                         // popped: refill R
        b       next

#ifdef STRICT
trap:                                      // '!' and the address of the instruction
        mov     w10, #'!'
        str     w10, [UART]
        mov     PC, RUNNING
        mov     w11, #28
1:      lsr     x10, PC, x11
        and     w10, w10, #15
        cmp     w10, #10
        add     w12, w10, #'0'
        add     w10, w10, #('a' - 10)
        csel    w10, w12, w10, lo
        str     w10, [UART]
        subs    w11, w11, #4
        b.pl    1b
#endif
        // The power goes off, by the call to the platform's firmware (PSCI) that
        // asks for it.  QEMU's `virt` answers that call, and exits.
halt:   mov     w0, #(SYSTEM_OFF & 0xffff)
        movk    w0, #(SYSTEM_OFF >> 16), lsl #16
        hvc     #0
1:      wfi
        b       1b

#ifdef IPS
// Hold the machine to its speed.  May use x0 and x1.
govern: mrs     x0, cntfrq_el0                  // how long 256 instructions take,
        lsl     x0, x0, #8                      // in ticks of the timer
        ldr     x1, =IPS
        udiv    x0, x0, x1
        mrs     x1, cntvct_el0
        cmp     x1, GOVT
        b.hs    2f                              // late already: carry on from now
1:      mrs     x1, cntvct_el0                  // early: wait for the time
        cmp     x1, GOVT
        b.lo    1b
        add     GOVT, GOVT, x0
        b       3f
2:      add     GOVT, x1, x0
3:      mov     GOVN, #256
        b       governed
        .ltorg
#endif

        .balign 8
began:  .quad   0                               // the timer when the machine started: written once

        .balign 16
native_end:
image:  .incbin IMAGE
        .balign 8
image_end:
