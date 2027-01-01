\ ring-disk.fs - a block disk station on the 16-bit ring,
\ for the ROM of a machine that starts from one

require ring.fs

meta
2 top-kept !
1 addr-bits lshift 2 - constant rd-at
target
meta rd-at target constant RD-ID

$5f2 constant RING-WORD
$5f3 constant RING-LAST
$5f4 constant RING-CELL
$5f5 constant RING-END-CELL
#2 constant KIND-DISK

: rd-size ( blk -- n ) \ blocks on the disk blk selects
    RD-ID @ h# 30 or RING-WORD dev!  RING-LAST dev!
    RING-WORD dev@ drop  RING-WORD dev@
;

: rd-read ( a blk -- )
    RD-ID @ h# 31 or RING-WORD dev!  RING-LAST dev!
    RING-WORD dev@ drop  RING-CELL h# c0 io!
    BLKCELLS bounds begin
        2dup xor
    while
        h# c1 io@ over !  1+
    repeat
    2drop
;

: rd-write ( a blk -- )
    RD-ID @ h# 33 or RING-WORD dev!  RING-WORD dev!
    RING-CELL h# c0 io!
    BLKCELLS 1- bounds begin
        2dup xor
    while
        dup @ h# c1 io!  1+
    repeat
    nip @ RING-END-CELL dev!
    RING-WORD dev@ drop  RING-WORD dev@ drop
;

: disk? ( -- read write true | false )
    KIND-DISK ring-find ?dup 0= if false exit then
    d# 12 lshift RD-ID !
    d# 0 rd-size if ['] rd-read ['] rd-write true exit then
    false
;
