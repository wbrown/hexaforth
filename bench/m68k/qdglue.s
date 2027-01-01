| bench/draw.fs on the 68000 through Bill Atkinson's Macintosh QuickDraw.
|
| Whoever starts this program (run68k.c) sets:
|   a0  where the screen bitmap goes    d0  txMode (0 srcCopy, 1 srcOr)
|   a1  the mono FontRec in memory      d1  screen width in pixels
|   a2  the 256-entry Fixed WidthTab    d2  screen height in pixels
|   a3  MARK (TRAP_FAIL at -2, DONE at +2)
|   a4  start of the handle heap
|
| Setup runs before the first mark: low-memory vectors, InitGraf, OpenPort,
| TextMode, and allocating ScrollRect's updateRgn.  Between the four marks
| are the three loops of bench/draw.fs:
|   text     300 times: MoveTo(64, 56) and DrawText(fox, 0, 48)
|   fills    100 times: FillRect((10, 10, 210, 410), gray)
|   scrolls   30 times: ScrollRect((20, 20, 276, 420), 0, -16, updateRgn)

        .text
        .globl  _start
_start:
        move.l  a0,scrn_base
        move.w  d0,tx_mode
        move.w  d1,scrn_right
        lsr.w   #3,d1
        move.w  d1,scrn_row
        move.w  d2,scrn_bot
        move.l  a1,font_master
        move.l  a2,width_tab
        move.l  a3,mark_addr
        move.l  a4,heap_bump

        | Low-memory vectors and globals used by QuickDraw.
        move.l  #atrap,0x0028                   | Line 1010 trap vector
        move.l  #0x090000,0x0114                | HeapEnd (below stack at 0xf0000)
        move.l  #crsr_nop,0x0800                | JHideCursor
        move.l  #crsr_nop,0x0804                | JShowCursor
        move.l  #crsr_shield,0x0808             | JShieldCursor
        move.l  #crsr_nop,0x0814                | JInitCrsr
        move.l  #crsr_set,0x0818                | JSetCrsr
        move.l  #crsr_nop,0x081c                | JCrsrObscure
        move.l  #fm_swap_font,0x08e0            | JSwapFont
        move.l  a2,0x0b2a                       | WidthPtr

        lea     a5_world,a5
        pea     qd_theport
        jsr     initgraf
        pea     the_port
        jsr     openport
        move.w  tx_mode,-(sp)
        jsr     textmode
        clr.l   -(sp)
        jsr     newrgn
        move.l  (sp)+,update_rgn

        movea.l mark_addr,a3
        move.b  #1,(a3)                         | mark 1: start of text

        move.w  #300-1,d7
t2_loop:
        move.w  #64,-(sp)                       | h = 64
        move.w  #56,-(sp)                       | v = 40 + ascent (16)
        jsr     moveto
        pea     fox
        clr.w   -(sp)
        move.w  #48,-(sp)
        jsr     drawtext
        dbra    d7,t2_loop

        movea.l mark_addr,a3
        move.b  #1,(a3)                         | mark 2: start of fills

        move.w  #100-1,d7
f1_loop:
        pea     r_fill
        pea     qd_theport-24                   | QuickDraw gray pattern
        jsr     fillrect
        dbra    d7,f1_loop

        movea.l mark_addr,a3
        move.b  #1,(a3)                         | mark 3: start of scrolls

        move.w  #30-1,d7
s1_loop:
        pea     r_scroll
        clr.w   -(sp)                           | dh = 0
        move.w  #-16,-(sp)                      | dv = -16
        move.l  update_rgn,-(sp)
        jsr     scrollrect
        dbra    d7,s1_loop

        movea.l mark_addr,a3
        move.b  #1,(a3)                         | mark 4: end of scrolls
        move.b  #1,2(a3)                        | DONE
1:      bra.s   1b

| Cursor jump vectors.  ShieldCursor pushes four words (8 bytes) before JSR.
crsr_nop:
        rts

crsr_shield:
        move.l  (sp)+,a0
        addq.l  #8,sp
        jmp     (a0)

crsr_set:
        move.l  (sp)+,a0
        lea     14(sp),sp
        jmp     (a0)

| FUNCTION FMSwapFont(inRec: FMInput): FMOutPtr;
fm_swap_font:
        move.l  width_tab,0x0b2a
        move.l  (sp)+,a0
        addq.l  #4,sp
        move.l  #fm_output,(sp)
        jmp     (a0)

| Line 1010 trap dispatcher for the Mac OS Memory Manager and _GetScrnBits.
| Each master-pointer entry is 16 bytes:
|   0(mp)  data pointer (*handle)       8(mp)  logical byte size
|   4(mp)  allocated byte capacity     12(mp)  next free master pointer
atrap:
        movem.l d1-d3/a1-a2,-(sp)               | 20 bytes saved; SR at 20(sp), PC at 22(sp)
        movea.l 22(sp),a1
        move.w  (a1)+,d1
        move.l  a1,22(sp)

        cmpi.w  #0xa122,d1                      | _NewHandle
        jbeq    trap_newhandle
        cmpi.w  #0xa023,d1                      | _DisposHandle
        jbeq    trap_disposhandle
        cmpi.w  #0xa024,d1                      | _SetHandleSize
        jbeq    trap_sethandlesize
        cmpi.w  #0xa025,d1                      | _GetHandleSize
        jbeq    trap_gethandlesize
        cmpi.w  #0xa029,d1                      | _HLock
        jbeq    trap_ok
        cmpi.w  #0xa02a,d1                      | _HUnlock
        jbeq    trap_ok
        cmpi.w  #0xa833,d1                      | _GetScrnBits
        jbeq    trap_getscrnbits

        movea.l mark_addr,a1
        move.w  d1,-2(a1)                       | report unhandled trap
        move.b  #1,2(a1)
1:      bra.s   1b

trap_newhandle:
        move.l  d0,d2
        addi.l  #63,d2
        andi.w  #0xfff0,d2                      | cap >= 64, multiple of 16
        lea     mp_free,a2
nh_search:
        move.l  (a2),d3
        jbeq    nh_alloc
        movea.l d3,a1
        cmp.l   4(a1),d2
        jbls    nh_reuse
        lea     12(a1),a2
        jbra    nh_search
nh_reuse:
        move.l  12(a1),(a2)
        move.l  d0,8(a1)
        andi.b  #0x7f,(a1)
        movea.l a1,a0
        jbra    trap_ok
nh_alloc:
        movea.l mp_bump,a1
        lea     16(a1),a2
        move.l  a2,mp_bump
        movea.l heap_bump,a2
        move.l  a2,0(a1)
        adda.l  d2,a2
        move.l  a2,heap_bump
        move.l  d2,4(a1)
        move.l  d0,8(a1)
        clr.l   12(a1)
        movea.l a1,a0
        jbra    trap_ok

trap_disposhandle:
        move.l  mp_free,12(a0)
        move.l  a0,mp_free
        jbra    trap_ok

trap_sethandlesize:
        move.l  d0,8(a0)
        cmp.l   4(a0),d0
        jbls    trap_ok
        move.l  d0,d2
        addi.l  #63,d2
        andi.w  #0xfff0,d2
        movea.l heap_bump,a2
        move.l  a2,d3
        adda.l  d2,a2
        move.l  a2,heap_bump
        move.l  0(a0),d1
        andi.l  #0x00ffffff,d1
        movea.l d1,a1
        movea.l d3,a2
        move.l  4(a0),d1
        lsr.l   #2,d1
        subq.w  #1,d1
shs_copy:
        move.l  (a1)+,(a2)+
        dbra    d1,shs_copy
        move.l  d3,0(a0)
        move.l  d2,4(a0)
        bra.s   trap_ok

trap_gethandlesize:
        move.l  8(a0),d0
        andi.w  #0xfff0,20(sp)
        bne.s   1f
        ori.w   #0x0004,20(sp)
1:      movem.l (sp)+,d1-d3/a1-a2
        rte

trap_ok:
        moveq   #0,d0
        andi.w  #0xfff0,20(sp)
        ori.w   #0x0004,20(sp)                  | Z=1 (noErr)
        movem.l (sp)+,d1-d3/a1-a2
        rte

trap_getscrnbits:
        movea.l 26(sp),a1
        move.l  scrn_base,(a1)+
        move.w  scrn_row,(a1)+
        clr.l   (a1)+                           | top = 0, left = 0
        move.w  scrn_bot,(a1)+
        move.w  scrn_right,(a1)+
        movem.l (sp)+,d1-d3/a1-a2
        move.l  2(sp),6(sp)
        move.w  0(sp),4(sp)
        addq.l  #4,sp
        rte

        .even
fox:
        .ascii  "The quick brown fox jumps over the lazy dog 0123"
        .even
r_fill:
        .word   10, 10, 210, 410                | top, left, bottom, right
r_scroll:
        .word   20, 20, 276, 420                | top, left, bottom, right

fm_output:
        .word   0                               | errNum
        .long   font_master                     | fontHandle
        .byte   0, 0, 0, 0, 0, 0                | bold, italic, ulOffset, ulShadow, ulThick, shadow
        .byte   0, 16, 0, 8, 0, 0               | extra, ascent, descent, widMax, leading, unused
        .word   1, 1                            | numer
        .word   1, 1                            | denom

        .even
font_master:    .long   0
width_tab:      .long   0
mark_addr:      .long   0
heap_bump:      .long   0
scrn_base:      .long   0
scrn_row:       .word   0
scrn_bot:       .word   0
scrn_right:     .word   0
tx_mode:        .word   0
update_rgn:     .long   0

mp_free:        .long   0
mp_bump:        .long   mp_pool

        .even
a5_world:       .long   0
                .space  256                     | QuickDraw private and public globals below thePort
qd_theport:     .long   0
the_port:       .space  128                     | GrafPort (108 bytes)
mp_pool:        .space  16*256                  | 256 master-pointer slots
