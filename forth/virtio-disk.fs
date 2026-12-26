\ virtio-disk.fs - a virtio block device as a disk, for the ROM
\ of a machine that starts from one

\ virtio-mmio version 2, polled.  The device is registers of 32
\ bits, and where each is, in bytes:
\   $00  the magic number, "virt"
\   $04  the version
\   $08  the kind of device (2 is a block device)
\   $20  what the driver can do, 32 bits at a time
\   $24  which 32 those are
\   $38  how many descriptors the queue has
\   $44  1 when the queue is ready
\   $50  written to say that the queue has a request
\   $70  how far the driver has got
\   $80, $90, $a0  where the descriptors, what is offered and
\        what is done are: 64 bits each
\ A cell of 64 bits is two of them, the first in its low half,
\ and one of them is two cells of 16 bits, the low half first
\ (reg.fs).

require reg.fs

meta
: vreg ( bytes -- cell ) cell-bytes / ;
target
meta $04 vreg target constant VR-NEXT   \ from one to the next
meta $04 vreg target constant VR-VERSION
meta $08 vreg target constant VR-KIND
meta $20 vreg target constant VR-CAN
meta $38 vreg target constant VR-COUNT
meta $40 vreg target constant VR-READY  \ the one before it
meta $50 vreg target constant VR-GO
meta $70 vreg target constant VR-STATUS
meta $80 vreg target constant VR-DESCS
meta $90 vreg target constant VR-AVAIL
meta $a0 vreg target constant VR-USED

\ The memory shared with the device: the last cells of memory
\ (top-kept).  Offsets are in bytes and fields are
\ little-endian:
\   0    four descriptors of 16: where (64 bits), how long (32),
\        flags (16; 1: another follows, 2: the device writes it)
\        and which follows (16).  0 is the request's header, 1
\        the block, 2 the status
\   48   the header: 0 to read or 1 to write (32), unused (32),
\        and which 512 bytes are first (64)
\   64   offered: unused (16), how many requests (16), and
\        where each of the last four starts
\   80   done: unused (16), how many (16), and the last four
\   120  the status: a byte, 0 if all is well
\   128  the device's first cell: a cell
\ vq@ and vq! take a 16-bit field's number: its offset / 2.

meta
#144 cell-bytes / top-kept !
1 addr-bits lshift top-kept @ - cell-bytes * constant vq-at
: vq-cell ( bytes -- cell ) vq-at + cell-bytes / ;
target
meta vq-at 2/ target constant VQI   \ offset 0, in 16-bit units
meta 0 vq-cell target constant VQ   \ offset 0, in cells
meta #16 vq-cell target constant VQ-BLOCK
meta #32 vq-cell target constant VQ-STATUS
meta #48 vq-cell target constant VQ-HEADER
meta #56 vq-cell target constant VQ-FIRST
meta #64 vq-cell target constant VQ-AVAIL
meta #80 vq-cell target constant VQ-USED
meta #120 vq-cell target constant VQ-RESULT
meta #128 vq-cell target constant VQ-DEV
meta #136 cell-bytes / target constant VQ-CELLS

: vdev+ ( n -- n' ) VQ-DEV @ + ;    \ cell n of the device
: vstatus ( x -- ) VR-STATUS ;into v!   \ how far it has got
: v! ( x n -- ) \ the register at cell n is x
    vdev+
W32+? [if]
    dev!
[else]
    tuck dev!  d# 0 swap 1+ dev!
[then]
;

: v1! ( n -- ) \ the register after the one at cell n is 1
W64? [if]
    h# 100000000 swap v!
[else]
    VR-NEXT +  d# 1 swap v!
[then]
;

: va! ( a n -- ) vdev+ dev-addr! ;  \ cell n: where cell a is
: vq! ( x n -- ) VQI + i! ;    \ 16-bit field n
: vq@ ( n -- x ) VQI + i@ ;

\ is a block device at those device cells?  Its registers from
\ the first are "virt", version 2 and kind 2.

: vdisk? ( n -- f )
W64? [if]
    dup dev@ h# 274726976 xor
    swap 1+ dev@ d# 32 lshift  h# 200000000 xor or
[else]
W32+? [if]
    dup dev@ h# 74726976 xor
[else]
    dup dev@ h# 6976 xor  over 1+ dev@ h# 7472 xor or
[then]
    over VR-VERSION + dev@ d# 2 xor or
    swap VR-KIND + dev@ d# 2 xor or
[then]
    0=
;

: vstart ( n -- ) \ the device there, started again
    d# 0 VQ VQ-CELLS cells-fill  VQ-DEV !
    d# 0 vstatus                    \ reset
    d# 3 vstatus                    \ seen, and driven
    VR-CAN v1!  d# 1 VR-CAN v!      \ of what it can do, the
    d# 11 vstatus                   \ second 32: bit 32
;into vqueue

: vqueue ( -- )
    d# 4 VR-COUNT v!                \ four descriptors
    VQ VR-DESCS va!  VQ-AVAIL VR-AVAIL va!
    VQ-USED VR-USED va!
    VQ-HEADER VQ cell-addr!         \ 0: the header, 16 bytes
    d# 16 d# 4 vq!  d# 1 d# 6 vq!  d# 1 d# 7 vq!
    d# 1024 d# 12 vq!  d# 2 d# 15 vq!   \ 1: the block
    VQ-RESULT VQ-STATUS cell-addr!  \ 2: the status, a byte,
    d# 1 d# 20 vq!  d# 2 d# 22 vq!  \ which the device writes
    VR-READY v1!                    \ the queue is ready,
    d# 15 vstatus                   \ and so is the driver
;

: vwrite ( a blk -- ) d# 1 ;into vio
\ type: 0 to read the block to the cells from a, 1 to write it
: vio ( a blk type -- )
    dup d# 24 vq!
    2* d# 3 xor d# 14 vq!           \ a block read is written
    2* VQ-FIRST !
    VQ-BLOCK cell-addr!
    d# 41 vq@ dup 1+ d# 33 vq!      \ one more than are done
    d# 0 VR-GO v!                   \ the device is told,
    begin                           \ and waited for
        d# 41 vq@ over xor
    until
    drop
    d# 60 vq@ 0<> d# 38 -throw
;

: vread  ( a blk -- ) d# 0 vio ;

: vdisk ( n -- read write true )
    vstart  ['] vread ['] vwrite true
;
