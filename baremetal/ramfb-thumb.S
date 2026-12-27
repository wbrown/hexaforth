// ramfb-thumb.S - the bridge from the display of the machine with 16-bit
// cells to QEMU's ramfb, in Thumb-2.
//
// ramfb.S is the same bridge for the kernels with 64-bit cells, and its top
// describes what a bridge does, what the display is and what SCALE does.
// This one compares and draws the bitmap 32 pixels at a time, which is two
// cells: the first cell is the low half of the word, so the word's lowest
// bit is its leftmost pixel.
//
//   bridge_init   r0 = host address of cell 0, r1 = free host memory.
//                 Called once at boot, before the kernel sets its own
//                 registers.  Keeps r4, and may use the rest.
//   bridge_poll   Called whenever the machine asks whether a key is
//                 waiting, or waits for one.  Keeps r0 and r4-r11.
//
// Neither uses a stack: the kernel has none.

#ifndef SCALE
#define SCALE     1
#endif

        .syntax unified
        .thumb

        .equ    FWCFG,    0x09020000    // data, selector at +8, DMA address at +16
        .equ    ROWWORDS, DISP_W / 32           // words in a row of the bitmap
        .equ    MAPBYTES, DISP_W * DISP_H / 8
        .equ    STRIDE,   DISP_W * SCALE * 4    // bytes in a row of pixels
        .equ    FBBYTES,  STRIDE * DISP_H * SCALE
        .equ    WORDSTEP, 32 * SCALE * 4        // bytes of pixels a word is across
        .equ    ROWSTEP,  STRIDE * SCALE        // and from a row of the bitmap to the next

        // The state block.
        .equ    SRC,      0             // the bitmap
        .equ    FB,       4             // the pixels ramfb shows
        .equ    SHADOW,   8             // the bitmap as last drawn
        .equ    LAST,     12            // the timer when it was last drawn
        .equ    INTERVAL, 16            // timer ticks between drawings
        .equ    DMA,      24            // request: control, length, address
        .equ    CFG,      40            // ramfb: address, format, flags, width, height, stride
        .equ    DIR,      72            // one entry of the firmware's file directory
        .equ    SAVED,    136           // the registers bridge_poll keeps
        .equ    STATE,    176

        .text
        .globl  bridge_init, bridge_poll

        .thumb_func
bridge_init:
        adr     r12, state
        ldr     r2, =(DISP_BASE * 2)
        add     r2, r0, r2
        str     r2, [r12, #SRC]
        str     r1, [r12, #FB]
        ldr     r3, =FBBYTES
        add     r3, r1, r3
        str     r3, [r12, #SHADOW]
        mov     r2, #0x00ffffff                 // an empty bitmap is a white screen
1:      str     r2, [r1], #4
        cmp     r1, r3
        blo     1b
        ldr     r2, =MAPBYTES
        add     r2, r3, r2
        mov     r1, #0
2:      str     r1, [r3], #4
        cmp     r3, r2
        blo     2b
        mrc     p15, 0, r1, c14, c0, 0          // the timer's ticks in a second
        lsr     r1, r1, #5
        str     r1, [r12, #INTERVAL]

        // Find the file etc/ramfb in the firmware's directory.  Everything
        // the firmware says or is told is big-endian.
        ldr     r0, =FWCFG
        movw    r1, #0x1900                     // select 0x0019, the directory
        strh    r1, [r0, #8]
        mov     r2, #0                          // how many entries
        mov     r3, #4
3:      ldrb    r1, [r0]
        orr     r2, r1, r2, lsl #8
        subs    r3, r3, #1
        bne     3b
4:      cmp     r2, #0                          // no ramfb: nothing to show on
        beq     9f
        sub     r2, r2, #1
        add     r5, r12, #DIR                   // size, select, reserved, name
        mov     r3, #64
5:      ldrb    r1, [r0]
        strb    r1, [r5], #1
        subs    r3, r3, #1
        bne     5b
        ldrd    r5, r6, [r12, #(DIR + 8)]
        ldr     r7, =0x2f637465                 // "etc/"
        cmp     r5, r7
        bne     4b
        ldr     r7, =0x666d6172                 // "ramf"
        cmp     r6, r7
        bne     4b
        ldrh    r5, [r12, #(DIR + 16)]          // "b" and the end of the name
        cmp     r5, #'b'
        bne     4b
        ldrh    r6, [r12, #(DIR + 4)]
        rev16   r6, r6                          // the file's selector

        mov     r3, #0                          // the high half of each address
        ldr     r1, [r12, #FB]
        rev     r1, r1
        strd    r3, r1, [r12, #CFG]
        ldr     r1, =0x34325258                 // XRGB8888
        rev     r1, r1
        strd    r1, r3, [r12, #(CFG + 8)]
        ldr     r1, =(DISP_W * SCALE)
        rev     r1, r1
        ldr     r2, =(DISP_H * SCALE)
        rev     r2, r2
        strd    r1, r2, [r12, #(CFG + 16)]
        ldr     r1, =STRIDE
        rev     r1, r1
        str     r1, [r12, #(CFG + 24)]

        lsl     r6, r6, #16                     // select the file and write
        orr     r6, r6, #0x18
        rev     r6, r6
        mov     r1, #28                         // 28 bytes
        rev     r1, r1
        strd    r6, r1, [r12, #DMA]
        add     r1, r12, #CFG                   // from the configuration
        rev     r1, r1
        strd    r3, r1, [r12, #(DMA + 8)]
        add     r1, r12, #DMA
        rev     r1, r1
        str     r3, [r0, #16]
        str     r1, [r0, #20]                   // the low half starts it
9:      bx      lr

        .thumb_func
bridge_poll:
        adr     r12, state
        mrrc    p15, 1, r1, r2, c14             // the timer: its low half is enough
        ldrd    r2, r3, [r12, #LAST]            // and the interval
        sub     r2, r1, r2
        cmp     r2, r3
        it      lo
        bxlo    lr
        str     r1, [r12, #LAST]
        add     r1, r12, #SAVED
        stmia   r1, {r0, r4-r11, lr}

        ldr     r0, [r12, #SRC]
        ldr     r1, [r12, #SHADOW]
        ldr     r4, [r12, #FB]                  // where the word's pixels start
        mov     r11, #0x00ffffff
        ldr     r5, =DISP_H
1:      mov     r6, #ROWWORDS
2:      ldr     r7, [r0], #4
        ldr     r8, [r1], #4
        cmp     r7, r8
        beq     5f
        str     r7, [r1, #-4]
        mov     r3, r4
        .rept   SCALE                           // each row of pixels the word is on
        mov     r8, r7
        mov     r9, #32
3:      lsrs    r8, r8, #1                      // C: the pixel
        ite     cs
        movcs   r10, #0                         // a set bit is black
        movcc   r10, r11
        .rept   SCALE
        str     r10, [r3], #4
        .endr
        subs    r9, r9, #1
        bne     3b
        ldr     r9, =(STRIDE - WORDSTEP)        // the same place in the next row
        add     r3, r3, r9
        .endr
5:      add     r4, r4, #WORDSTEP
        subs    r6, r6, #1
        bne     2b
        ldr     r9, =(ROWSTEP - STRIDE)         // the rows the last one was drawn on
        add     r4, r4, r9
        subs    r5, r5, #1
        bne     1b
        add     r1, r12, #SAVED
        ldmia   r1, {r0, r4-r11, pc}

        .ltorg
        .balign 8
state:  .space  STATE
