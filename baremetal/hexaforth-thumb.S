// hexaforth-thumb.S - the machine with 16-bit cells, in Thumb-2: boot stub,
// UART, inner loop.
//
// Same instruction semantics as vm.c.  hexaforth.S is the same kernel for
// 64-bit cells, and its top describes what the two share: the image at
// `image` and the machine's memory after it, the pages of code, and the
// ports.  What is different here is the size of a cell.
//
// It runs on QEMU's `virt` with a Cortex-A7.  Every instruction but the one
// that turns the power off (halt) is one a Cortex-M3 also has: the build
// assembles it for that, and the assembler refuses any other
// (cmake/kernels.cmake).  The Cortex-A7's timer is a coprocessor's
// registers, and a Cortex-M3 has none there: the clock (port 0xe2) reads it
// through TICKS and TICKS_A_SECOND, and a kernel held to a speed (-DIPS=n)
// reads it too.
//
// Built with -DBRIDGE it calls the bridge that shows the display
// (ramfb-thumb.S).
//
// A cell in a register is its 16 bits with zeros above them.  An add, a
// multiply, an invert and a left shift can leave bits above a cell, and each
// is followed by a uxth.  The signed compare extends the sign of both sides
// first.
//
// Device cell n is the 16 bits at DEV_BASE + 2n.  A device here has 32-bit
// registers and takes no access of another size, so a register is two device
// cells, the low half first:
//
//   a read of either half reads the register, and gives that half
//   a write of the low half is held, and a write of the high half writes
//   the register, with the held half as its low half
//
// The address a device takes is 64 bits, as it is on the machine with 64-bit
// cells.  Port 0xc2 stores it to two registers, which are the latched device
// cell and the three after it.  Port 0xc3 puts it in four cells of memory,
// which are the cell it is given and the three after it.

#if CELL_BITS != 16 || ADDR_BITS != 16
#error "this kernel is for 16-bit cells, and 65,536 of them"
#endif
#ifdef PROFILE
#error "this kernel has no counts"
#endif

        .syntax unified
        .thumb

        .equ    UART_BASE,   0x09000000      // PL011 on QEMU `virt`
        .equ    UART_FR,     0x18
        .equ    DEV_BASE,    0x0a000000      // its 32 virtio-mmio slots, 256 device cells each
        .equ    SYSTEM_OFF,  0x84000008      // PSCI's number for it
#define AT(r)   [MEM, r, lsl #1]
        .equ    MEM_BYTES,   2 << ADDR_BITS  // the stacks come after memory
        .equ    KERNEL_ROM,  0x800           // strict: no store below this cell
        .equ    VAR_BASE,    0x2000          // the first of the cells one instruction reaches
        .equ    RSTACK_OFF,  0x200           // 256 cells each
        .equ    STACKS_SIZE, 0x400

        .equ    IO_EMIT,     0xf1
        .equ    IO_KEY,      0xe0
        .equ    IO_KEYQ,     0xe1
        .equ    IO_MSECS,    0xe2
        .equ    IO_DEV,      0xc0            // the four device ports start here
        .equ    IO_SP,       0xd0
        .equ    IO_RSP,      0xd1

INS     .req    r0      // current instruction
IO      .req    r1      // IN on the way into the ALU, OUT on the way out
N       .req    r2
D       .req    r3      // signed data stack delta
MEM     .req    r4      // host address of cell 0
EIP     .req    r5      // word address of next instruction
T       .req    r6      // top of data stack
R       .req    r7      // top of return stack
DS      .req    r8      // data stack pointer; DS[-1] is N
RS      .req    r9      // return stack pointer
IOA     .req    r10     // latched device cell number
GOVN    .req    r11     // with -DIPS: instructions left before the time is looked at
RD      .req    r12   // signed return stack delta
OLDT    .req    r14
RUNNING .req    r13     // with -DSTRICT: four times the address of the current
                        // instruction, since the low two bits of r13 are 0

// Built with -DSTRICT, a store into the first 4KB of the kernel, or a stack
// that leaves its 256 cells, sends '!' and the address of the instruction,
// and halts.  Every 16-bit address is in memory.
        .macro  INRANGE ptr, off
#ifdef STRICT
        sub     r14, \ptr, MEM
        sub     r14, r14, #MEM_BYTES
        sub     r14, r14, #\off
        cmp     r14, #RSTACK_OFF
        bhi     trap
#endif
        .endm

        .macro  INRAM reg
#ifdef STRICT
        cmp     \reg, #KERNEL_ROM
        blo     trap
#endif
        .endm

// The Cortex-A7's timer: its 64-bit count of ticks, and how many it makes in
// a second.
        .macro  TICKS low, high
        mrrc    p15, 1, \low, \high, c14
        .endm
        .macro  TICKS_A_SECOND reg
        mrc     p15, 0, \reg, c14, c0, 0
        .endm

        .text
        .globl  _start, next, halt
        .thumb_func
_start:
        TICKS   r0, r1                          // the clock counts from here
        adr     r2, began
        strd    r0, r1, [r2]
        movw    MEM, #:lower16:image
        movt    MEM, #:upper16:image
#ifdef BRIDGE
        mov     r0, MEM                         // the display, in the memory after the stacks
        add     r1, MEM, #(MEM_BYTES + STACKS_SIZE)
        bl      bridge_init
#endif
        add     DS, MEM, #MEM_BYTES
        add     RS, DS, #RSTACK_OFF
        mov     r0, DS                          // clear the stacks
        add     r1, DS, #STACKS_SIZE
        mov     T, #0
1:      str     T, [r0], #4
        cmp     r0, r1
        blo     1b
        mov     EIP, #0
        mov     IOA, #0
        mov     R, #0
#ifdef IPS
        mov     GOVN, #1                        // look at the time at once
#endif

next:
#ifdef IPS
        subs    GOVN, GOVN, #1
        beq     govern
governed:
#endif
#ifdef STRICT
        lsl     r3, EIP, #2                     // EIP is the return address by the time an
        mov     RUNNING, r3                     // instruction that also returns can trap
#endif
        ldrh    INS, [MEM, EIP, lsl #1]
        add     EIP, EIP, #1
        lsls    r3, INS, #17                    // C: bit 15   N: bit 14
        bcs     literal
        bpl     1f
        lsls    r3, r3, #1                      // N: bit 13
        bmi     alu

call:   strh    R, [RS], #2
        INRANGE RS, RSTACK_OFF
        uxth    R, EIP
        b       jump

1:      lsls    r3, r3, #1
        bmi     zbranch
        cmp     INS, #0
        beq     halt
jump:   tst     INS, #0x1000
        bne     2f
        ubfx    EIP, INS, #0, #12               // bit 12 clear: kernel, absolute
        b       next
2:      sub     EIP, EIP, #1                    // bit 12 set: same page as the branch
        bfi     EIP, INS, #0, #12
        b       next

zbranch:
        mov     r1, T
        ldrh    T, [DS, #-2]!
        INRANGE DS, 0
        cmp     r1, #0
        beq     jump
        b       next

literal:
        ubfx    r3, INS, #12, #2                // shift selector
        ubfx    r2, INS, #0, #12
        cmp     r3, #3
        beq     variable
        add     r3, r3, r3, lsl #1
        lsl     r3, r3, #2                      // * 12
        lsl     r2, r2, r3
        tst     INS, #0x4000                    // imm+ : add to T
        bne     1f
        strh    T, [DS], #2
        INRANGE DS, 0
        mov     T, #0
1:      add     T, T, r2
        uxth    T, T
        b       next

// A shift selector of 3 is not a literal: the twelve bits pick one of the
// 4,096 cells from VAR_BASE, which is fetched, or has T stored in it.
variable:
        add     r2, r2, #VAR_BASE
        tst     INS, #0x4000
        bne     1f
        strh    T, [DS], #2                     // fetch: push it
        INRANGE DS, 0
        ldrh    T, AT(r2)
        b       next
1:      strh    T, AT(r2)                       // store: T goes, and is popped
        ldrh    T, [DS, #-2]!
        INRANGE DS, 0
        b       next

alu:    ldrh    N, [DS, #-2]
        ubfx    r3, INS, #10, #2                // in_mux
        mov     IO, N                           // 0: N
        cbz     r3, 1f
        mov     IO, T                           // 1: T
        cmp     r3, #2
        blo     1f
        ite     hi
        movhi   IO, R                           // 3: R
        ldrhls  IO, AT(T)                       // 2: [T]
1:      ubfx    r3, INS, #4, #4                 // alu_op
        tbb     [pc, r3]
alu_ops:
        .byte   (alu_done - alu_ops) / 2        //  0  IN->
        .byte   (op_swap - alu_ops) / 2
        .byte   (op_under - alu_ops) / 2
        .byte   (op_add - alu_ops) / 2
        .byte   (op_and - alu_ops) / 2
        .byte   (op_or - alu_ops) / 2
        .byte   (op_xor - alu_ops) / 2
        .byte   (op_mul - alu_ops) / 2
        .byte   (op_invert - alu_ops) / 2
        .byte   (op_equal - alu_ops) / 2
        .byte   (op_less - alu_ops) / 2
        .byte   (op_uless - alu_ops) / 2
        .byte   (op_rshift - alu_ops) / 2
        .byte   (op_lshift - alu_ops) / 2
        .byte   (op_fetch - alu_ops) / 2
        .byte   (op_io - alu_ops) / 2

op_swap:                                        //  1  T<>N,IN->
        strh    T, [DS, #-2]
        mov     T, N
        b       alu_done
op_under:                                       //  2  T->N,IN->
        strh    T, [DS, #-2]
        b       alu_done
op_add: add     IO, IO, N                       //  3  IN+N
        b       to_cell
op_and: and     IO, IO, N                       //  4  IN&N
        b       alu_done
op_or:  orr     IO, IO, N                       //  5  IN|N
        b       alu_done
op_xor: eor     IO, IO, N                       //  6  IN^N
        b       alu_done
op_mul: mul     IO, IO, N                       //  7  IN*N
        b       to_cell
op_invert:                                      //  8  ~IN
        mvn     IO, IO
        b       to_cell
op_equal:                                       //  9  IN==N
        cmp     N, IO
        ite     eq
        movweq  IO, #0xffff
        movne   IO, #0
        b       alu_done
op_less:                                        // 10  N<IN
        sxth    N, N
        sxth    IO, IO
        cmp     N, IO
        ite     lt
        movwlt  IO, #0xffff
        movge   IO, #0
        b       alu_done
op_uless:                                       // 11  Nu<IN
        cmp     N, IO
        ite     lo
        movwlo  IO, #0xffff
        movhs   IO, #0
        b       alu_done
op_rshift:                                      // 12  IN>>T, the count modulo 64
        and     r3, T, #63
        lsr     IO, IO, r3
        b       alu_done
op_lshift:                                      // 13  IN<<T
        and     r3, T, #63
        lsl     IO, IO, r3
        b       to_cell
op_fetch:                                       // 14  [IN]
        ldrh    IO, AT(IO)
        b       alu_done
op_io:  b       io_read                         // 15  io[IN]

to_cell:
        uxth    IO, IO
alu_done:
        tst     INS, #0x1000                    // RET: R->PC
        it      ne
        movne   EIP, R
        sbfx    D, INS, #2, #2
        sbfx    RD, INS, #0, #2
        add     DS, DS, D, lsl #1
        add     RS, RS, RD, lsl #1
        INRANGE DS, 0
        INRANGE RS, RSTACK_OFF
        cmp     D, #0
        it      gt
        strhgt  T, [DS, #-2]                    // pushed: old T becomes N
        cmp     RD, #0
        it      gt
        strhgt  R, [RS, #-2]
        mov     OLDT, T
        cmp     D, #0
        it      lt
        ldrhlt  T, [DS]                         // popped: refill T
        ubfx    r3, INS, #8, #2                 // out_mux
        cmp     r3, #2
        beq     out_io
        bhi     out_mem
        cbz     r3, out_t
        mov     R, IO                           // 1: ->R
        b       next
out_mem:
        INRAM   OLDT
        strh    IO, AT(OLDT)                    // 3: ->[T]
        b       fix_r
out_t:  mov     T, IO                           // 0: ->T
fix_r:  cmp     RD, #0
        it      lt
        ldrhlt  R, [RS]                         // popped: refill R
        b       next

// The ports read.  May use r2, r3, r12 and r14.
io_read:
        cmp     IO, #IO_KEY
        bne     2f
1:
#ifdef BRIDGE
        bl      bridge_poll
#endif
        mov     r12, #UART_BASE
        ldr     r3, [r12, #UART_FR]
        tst     r3, #0x10                       // RXFE: nothing received yet
        bne     1b
        ldr     IO, [r12]
        uxtb    IO, IO
        b       alu_done
2:      cmp     IO, #IO_KEYQ
        bne     3f
#ifdef BRIDGE
        bl      bridge_poll
#endif
        mov     r12, #UART_BASE
        ldr     r3, [r12, #UART_FR]
        tst     r3, #0x10                       // RXFE clear: something is waiting
        ite     eq
        movweq  IO, #0xffff
        movne   IO, #0
        b       alu_done
3:      cmp     IO, #IO_DEV + 1                 // 0xc1: the latched device cell
        bne     4f
        mov     r12, #DEV_BASE
        lsr     r3, IOA, #1
        ldr     IO, [r12, r3, lsl #2]           // the register it is half of
        tst     IOA, #1
        ite     eq
        uxtheq  IO, IO
        lsrne   IO, IO, #16
        b       alu_done
4:      cmp     IO, #IO_MSECS
        beq     clock
        add     r12, MEM, #MEM_BYTES
        cmp     IO, #IO_SP
        beq     5f
        cmp     IO, #IO_RSP
        mov     IO, #0
        bne     alu_done
        add     r12, r12, #RSTACK_OFF
        sub     IO, RS, r12
        b       6f
5:      sub     IO, DS, r12
6:      asr     IO, IO, #1
        b       to_cell

// The clock: the timer's ticks since the machine started, by its ticks in a
// millisecond.  The ticks are 64 bits and the divide is of 32, so what the
// high half leaves is divided with the low half a bit at a time.  The
// quotient's bits come into r1 as the low half's go out.
clock:  adr     r3, began
        ldrd    r12, r14, [r3]
        TICKS   r1, r2
        subs    r1, r1, r12
        sbc     r2, r2, r14
        TICKS_A_SECOND r12
        mov     r3, #1000
        udiv    r12, r12, r3
        udiv    r3, r2, r12
        mls     r2, r3, r12, r2
        mov     r3, #32
1:      adds    r1, r1, r1
        adc     r2, r2, r2
        cmp     r2, r12
        itt     hs
        subhs   r2, r2, r12
        addhs   r1, r1, #1
        subs    r3, r3, #1
        bne     1b
        b       to_cell

// The ports written: 2, ->io[T].  RD is still wanted.  May use r0, r2 and r3.
out_io: cmp     OLDT, #IO_EMIT
        bne     2f
        mov     r2, #UART_BASE
1:      ldr     r3, [r2, #UART_FR]
        tst     r3, #0x20                       // TXFF: transmit FIFO full
        bne     1b
        str     IO, [r2]
        b       fix_r
2:      sub     r3, OLDT, #IO_DEV               // device ports 0xc0-0xc3
        cmp     r3, #3
        bhi     out_depth
        cmp     r3, #1
        bhi     5f
        beq     3f
        mov     IOA, IO                         // 0xc0: latch a device cell's number
        b       fix_r
3:      adr     r2, held                        // 0xc1: store to the latched device cell
        tst     IOA, #1
        bne     4f
        str     IO, [r2]                        // the low half of a register
        b       fix_r
4:      ldr     r3, [r2]                        // the high half
        orr     IO, r3, IO, lsl #16
        mov     r2, #DEV_BASE
        lsr     r3, IOA, #1
        str     IO, [r2, r3, lsl #2]
        b       fix_r
5:      cmp     r3, #2
        bhi     6f
        add     IO, MEM, IO, lsl #1             // 0xc2: the physical address of cell IO
        mov     r2, #DEV_BASE
        lsr     r3, IOA, #1
        add     r2, r2, r3, lsl #2
        str     IO, [r2]
        mov     r3, #0
        str     r3, [r2, #4]
        b       fix_r
6:      INRAM   IO                              // 0xc3: the cell at IO holds a cell address
        add     r2, MEM, IO, lsl #1
        ldrh    r3, [r2]
        add     r3, MEM, r3, lsl #1             // which becomes that cell's physical address
        strh    r3, [r2]
        lsr     r3, r3, #16
        strh    r3, [r2, #2]
        mov     r3, #0
        strh    r3, [r2, #4]
        strh    r3, [r2, #6]
        b       fix_r

out_depth:                                      // a depth: T or R back to its cell first
        add     r2, MEM, #MEM_BYTES
        cmp     OLDT, #IO_SP
        bne     1f
        strh    T, [DS]
        add     DS, r2, IO, lsl #1
        ldrh    T, [DS]
        b       fix_r
1:      cmp     OLDT, #IO_RSP
        bne     fix_r
        cmp     RD, #0                          // unless R was just popped
        it      ge
        strhge  R, [RS]
        add     r2, r2, #RSTACK_OFF
        add     RS, r2, IO, lsl #1
        ldrh    R, [RS]
        b       next

#ifdef STRICT
trap:                                           // '!' and the address of the instruction
        mov     r2, #UART_BASE
        mov     r0, #'!'
        str     r0, [r2]
        mov     EIP, RUNNING
        lsr     EIP, EIP, #2
        mov     r1, #28
1:      lsr     r0, EIP, r1
        and     r0, r0, #15
        cmp     r0, #10
        ite     lo
        addlo   r0, r0, #'0'
        addhs   r0, r0, #('a' - 10)
        str     r0, [r2]
        subs    r1, r1, #4
        bpl     1b
#endif
        // The power goes off, by the call to the platform's firmware (PSCI) that
        // asks for it.  QEMU's `virt` answers that call, and exits.  A Cortex-M3
        // has no such call, and this is the one instruction here it lacks.
halt:   movw    r0, #:lower16:SYSTEM_OFF
        movt    r0, #:upper16:SYSTEM_OFF
        .cpu    cortex-a7
        hvc     #0
        .cpu    cortex-m3
1:      wfi
        b       1b

#ifdef IPS
// Hold the machine to its speed, as hexaforth.S does.  May use r0-r3, r12
// and r14.
govern: TICKS_A_SECOND r0                       // how long 256 instructions take, in
        lsl     r0, r0, #4                      // ticks of the timer: 16 of them over a
        ldr     r1, =(IPS / 16)                 // 16th of the speed, which fits 32 bits
        udiv    r0, r0, r1
        adr     r3, govt
        ldrd    r1, r2, [r3]                    // the time the next may not start before
        TICKS   r12, r14
        cmp     r12, r1
        sbcs    r12, r14, r2
        bhs     2f                              // late already: carry on from now
1:      TICKS   r12, r14                        // early: wait for the time
        cmp     r12, r1
        sbcs    r12, r14, r2
        blo     1b
        b       3f
2:      TICKS   r1, r2
3:      adds    r1, r1, r0
        adc     r2, r2, #0
        strd    r1, r2, [r3]
        mov     GOVN, #256
        b       governed
        .ltorg
        .balign 8
govt:   .space  8                               // that time
#endif

        .balign 8
began:  .space  8                               // the timer when the machine started: written once
held:   .word   0                             // the low half of a register, until its high half is written

        .balign 16
native_end:
image:  .incbin IMAGE
        .balign 8
image_end:
