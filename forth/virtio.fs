\ virtio.fs - virtio devices, of any kind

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

\ ---- a device: n is its first device cell

: vstatus ( x n -- ) VR-STATUS + ;into vreg!  \ how far it is
: vreg! ( x n -- ) \ the register at device cell n is x
W32+? [if]
    dev!
[else]
    tuck dev!  d# 0 swap 1+ dev!
[then]
;

: vreg1! ( n -- ) \ the register after the one at cell n is 1
W64? [if]
    h# 100000000 swap vreg!
[else]
    VR-NEXT +  d# 1 swap vreg!
[then]
;

header vtold
: vtold ( n -- ) \ its queue has something new in it
    VR-GO + d# 0 swap vreg! ;

\ is a device of that kind there?  Its registers from the first
\ are "virt", version 2 and the kind.

: vdisk? ( n -- f ) d# 2 ;into vkind?
header vkind?
: vkind? ( n kind -- f )
W64? [if]
    d# 32 lshift >r  dup dev@ h# 274726976 xor
    swap 1+ dev@ d# 32 lshift  r> xor or
[else] >r  dup dev@
W32+? [if] h# 74726976 xor
[else] h# 6976 xor  over 1+ dev@ h# 7472 xor or
[then]
    over VR-VERSION + dev@ d# 2 xor or
    swap VR-KIND + dev@ r> xor or
[then]
    0= ;

\ started, with a queue of that many descriptors in the cells
\ from desc, avail and used
header vstarted
: vstarted ( desc avail used count n -- )
    >r  d# 0 r@ vstatus             \ reset
    d# 3 r@ vstatus                 \ seen, and driven
    r@ VR-CAN + vreg1!              \ of what it can do, the
    d# 1 r@ VR-CAN + vreg!          \ second 32: bit 32
    d# 11 r@ vstatus
    r@ VR-COUNT + vreg!
    r@ VR-USED + dev-addr!
    r@ VR-AVAIL + dev-addr!
    r@ VR-DESCS + dev-addr!
    r@ VR-READY + vreg1!            \ the queue is ready,
    d# 15 r> vstatus                \ and so is the driver
;

\ ---- the places a device can be: 32 of them, $200 bytes each.
\ A machine without devices reads 0 there (MODEL.md)

0 constant VPLACES              \ the first place, all of them,
meta $4000 cell-bytes / target constant VPLACES-ALL
meta $200 cell-bytes / target constant VPLACE   \ to the next

\ the first device cell of the first place, and past the last
header vdevs
: vdevs ( -- end n ) VPLACES VPLACES-ALL bounds ;
header vdev-next : vdev-next ( n -- n' ) VPLACE + ;
