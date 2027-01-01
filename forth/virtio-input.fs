\ virtio-input.fs - keyboards and pointers as virtio
\ input devices

require virtio.fs
require ring.fs

create rinput 0 ,   \ true when the ring has an input station

\ A device (virtio.fs) has a queue of 64 buffers of 8
\ bytes, and writes an event in each: its type and its code, of
\ 16 bits, and a value of 32, in Linux's input codes.

\ A queue is 16-bit fields, and where its parts start is counted
\ in them:
\   0     the descriptors, 8 fields each: where (4), how many
\         bytes (2), flags (2: the device writes it), and which
\         follows
\   512   the buffers, 4 fields each
\   768   offered: unused, how many, and which each is
\   836   done: unused, how many, and 4 fields for each: which
\         it is (2), and how long (2)
#64 constant EVENTS
#512 constant Q-BUFFERS
#768 constant Q-OFFERED
#836 constant Q-DONE
#1096 constant Q-FIELDS         \ and all of them

: f>cell ( n -- a ) BYTESHIFT 1- rshift ;
: cell>f ( a -- n ) BYTESHIFT 1- lshift ;

\ A device's record: the record before it or 0, the device's
\ first cell, its queue's first field, and how many events have
\ been taken.
create idevs 0 ,    \ the newest record

: qfield ( n rec -- ia ) \ field n of its queue
    CELL2 + @ + ;
: qcell ( n rec -- a ) qfield f>cell ;  \ the cell it starts

: queue-room ( -- ia ) \ all 0, from a multiple of 16 bytes
    Q-FIELDS d# 7 + f>cell  dup halloc      ( n a )
    2dup swap d# 0 -rot cells-fill
    nip cell>f  d# 7 + d# 7 invert and
;

\ descriptor i is buffer i, which the device is offered
: offered-first ( i rec -- i )
    >r
    dup d# 2 lshift Q-BUFFERS + r@ qcell
    over d# 3 lshift r@ qcell  cell-addr!
    dup d# 3 lshift r@ qfield               ( i ia )
    d# 8 over d# 4 + i!  d# 2 swap d# 6 + i!
    dup dup Q-OFFERED + d# 2 + r> qfield i!
;

: idev-init ( n -- ) \ the input device at device cell n
    c# 4 halloc >r
    idevs @ r@ !  r@ 1+ !
    queue-room r@ CELL2 + !  d# 0 r@ c# 3 + !
    d# 0 r@ qcell  Q-OFFERED r@ qcell  Q-DONE r@ qcell
    EVENTS r@ 1+ @ vstarted
    d# 0 begin
        dup EVENTS xor
    while
        r@ offered-first 1+
    repeat
    Q-OFFERED 1+ r@ qfield i!               \ all of them
    r@ 1+ @ vtold
    r> idevs !
;

header input-init
: input-init ( -- ) \ every input device there is
    ring-input? rinput !
    vdevs begin
        2dup xor
    while
        dup d# 18 vkind? if dup idev-init then
        vdev-next
    repeat
    2drop
    idevs @ rinput @ or 0= d# 37 -throw
;

\ the next event: its buffer, and what is in it.  The value is
\ its low 16 bits
: idev-take ( rec -- i type code value )
    >r
    r@ c# 3 + @ EVENTS 1- and d# 2 lshift
    Q-DONE + d# 2 + r@ qfield i@            ( i )
    dup d# 2 lshift Q-BUFFERS + r> qfield   ( i ia )
    dup i@ swap 1+  dup i@ swap 1+  i@
;

: idev-give ( i rec -- ) \ buffer i is offered again
    >r
    Q-OFFERED 1+ r@ qfield  dup i@          ( i ia n )
    rot over EVENTS 1- and
    Q-OFFERED + d# 2 + r@ qfield i!         ( ia n )
    1+ swap i!
    r@ c# 3 + dup @ 1+ h# ffff and swap !
    r> 1+ @ vtold
;

: idev-poll ( rec -- ) \ the events it has now, and none after
    >r  Q-DONE 1+ r@ qfield i@              ( end )
    begin
        dup r@ c# 3 + @ xor
    while
        r@ idev-take on-event
        r@ idev-give
    repeat
    drop rdrop
;

: ring-poll ( -- )
    rinput @ 0= if exit then
    begin ring-ev? while ring-ev@ on-event repeat
;

header input-poll
: input-poll ( -- ) \ each event the devices have, to on-event
    ring-poll  idevs @
    begin dup while
        dup >r idev-poll r> @
    repeat
    drop
;
