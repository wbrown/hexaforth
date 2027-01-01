\ ring.fs - the 16-bit parcel ring, at device cells $5f0..$5f7

require reg.fs

$5f0 constant RING-ID
$5f2 constant RING-WORD
$5f3 constant RING-LAST
$5f6 constant RING-EVSTAT
$5f7 constant RING-EVWORD

#2 constant KIND-DISK
#3 constant KIND-INPUT

header ring-stations
: ring-stations ( -- n ) \ stations on the ring, or 0
    RING-ID dev@ h# 7ff and h# 267 <> if d# 0 exit then
    begin RING-ID dev@ dup h# 800 and 0= while drop repeat
    d# 12 rshift h# f and
;

: ring-kind ( id -- kind ) \ what kind of station id is
    d# 12 lshift h# 02 or RING-LAST dev!
    RING-WORD dev@ drop  RING-WORD dev@
;

header ring-find
: ring-find ( kind -- id|0 ) \ first station of that kind
    ring-stations ?dup 0= if drop d# 0 exit then
    swap >r  1+ d# 1 begin
        2dup xor
    while
        dup ring-kind r@ = if nip rdrop exit then
        1+
    repeat
    2drop rdrop d# 0
;

header ring-input?
: ring-input? ( -- f ) KIND-INPUT ring-find 0<> ;

header ring-ev?
: ring-ev? ( -- f ) RING-EVSTAT dev@ ;

header ring-ev@
: ring-ev@ ( -- type code value )
    RING-EVWORD dev@  RING-EVWORD dev@  RING-EVWORD dev@ ;
