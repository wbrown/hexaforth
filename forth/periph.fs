\ periph.fs - universal 2KB ROM for the 40-pin peripheral ULA

\ Runs on rtl/ula_periph.v from one 2716 2KB page-0 EPROM
\ ($0000..$03ff) with four 2114A 1Kx4 static RAMs at VAR_BASE
\ ($2000..$23ff):
\   $2010..$2037  dispatch vectors, state and 16-byte PS/2 FIFO
\   $2040..$21ff  448 cells for live OP_POKE / OP_CALL patches
\   $2200..$23ff  512-cell (1,024-byte) sector buffer

$0 constant P-RING-STAT
$1 constant P-RING-RX
$2 constant P-RING-TX
$3 constant P-RING-TXL
$4 constant P-GPIO0
$5 constant P-GPIO-OE0
$6 constant P-GPIO1
$7 constant P-GPIO-OE1
$8 constant P-SER-CFG
$9 constant P-SER-DATA
$a constant P-QUAD-DX
$b constant P-QUAD-DY
$c constant P-TIMER
$d constant P-BTN

$2200 constant SECT-BUF
$2400 constant SECT-END

create 'on-frame    0 ,     \ $2010 ( dst12 last? op -- )
create 'on-idle     0 ,     \ $2011 ( -- )
create 'read-sect   0 ,     \ $2012 ( blk -- )
create 'write-sect  0 ,     \ $2013 ( blk -- )
create station-kind 0 ,     \ $2014 OP_INFO station kind
create credits      0 ,     \ $2015 UART OP_KEY credits
create seen-f0      0 ,     \ $2016 PS/2 break prefix
create seen-e0      0 ,     \ $2017 PS/2 extended prefix
create mouse-step   0 ,     \ $2018 units per quadrature edge
create pos-x        0 ,     \ $2019 clamped X (0..32767)
create pos-y        0 ,     \ $201a clamped Y (0..32767)
create sent-x       0 ,     \ $201b last reported X
create sent-y       0 ,     \ $201c last reported Y
create need-syn     0 ,     \ $201d pending SYN_REPORT flag
create gpio-shadow  0 ,     \ $201e Shugart output latch
create tmp-a        0 ,     \ $201f OP_POKE write pointer
create tmp-n        0 ,     \ $2020 OP_POKE word counter
create call-dst     0 ,     \ $2021 OP_CALL reply destination
create drv-cyl      0 , 0 , 0 , 0 , \ $2022..$2025 head cyl
create ps2-r        0 ,     \ $2026 PS/2 FIFO read index
create ps2-w        0 ,     \ $2027 PS/2 FIFO write index
create ps2-q        $20 allot       \ $2028..$2037 16-cell FIFO

: ?dup ( x -- 0 | x x ) dup if dup then ;
: execute ( xt -- ) >r ;
: latch ( n -- ) h# c0 io! ;
: dev@ ( n -- x ) latch  h# c1 io@ ;
: dev! ( x n -- ) latch  h# c1 io! ;

\ ---- 2-bit parcel ring framing and hot-patch monitor

: reply-hdr ( dst12 op -- hdr )
    P-RING-STAT dev@ h# f000 and d# 4 rshift or or ;

: rx-item ( -- x last? ) \ next parcel and its end-of-frame bit
    begin P-RING-STAT dev@ dup d# 1 and 0= while drop repeat
    d# 2 and  P-RING-RX dev@ swap ;

: rx-drain ( last? -- ) \ discard parcels until end of frame
    begin 0= while rx-item nip repeat ;

: noop-idle ( -- ) ;

: noop-frame ( dst12 last? op -- )
    drop rx-drain drop ;

: reply-1 ( dst12 op val -- ) \ send 2-parcel reply frame
    -rot reply-hdr P-RING-TX dev!
    P-RING-TXL dev! ;

: do-info ( dst12 last? -- )
    rx-drain  h# 02  station-kind @  reply-1 ;

: do-poke ( dst12 last? -- ) \ OP_POKE ($04): write words to RAM
    d# 0 tmp-n !
    0= if
        rx-item swap tmp-a !
        begin 0= while
            rx-item swap  tmp-a @ !
            tmp-a @ 1+ tmp-a !
            tmp-n @ 1+ tmp-n !
        repeat
    then
    h# 04  tmp-n @  reply-1 ;

: do-call ( dst12 last? -- ) \ OP_CALL ($05): run xt ( arg -- y )
    if h# 05 d# 0 reply-1 exit then
    call-dst !
    rx-item ?dup if
        rx-drain drop  call-dst @ h# 05 d# 0 reply-1  exit
    then
    rx-item rx-drain  execute
    call-dst @ swap  h# 05 swap  reply-1 ;

\ ---- Strap 00: 8N1 RS-232 console UART station (kind 1)

: uart-frame ( dst12 last? op -- )
    dup h# 10 = if
        drop
        0= if rx-item rx-drain emit else drop then
        drop exit
    then
    h# 12 = if
        rx-drain drop  credits @ 1+ credits !  exit
    then
    rx-drain drop ;

: uart-idle ( -- )
    credits @ 0= if exit then
    P-SER-CFG dev@ d# 1 and 0= if exit then
    credits @ 1- credits !
    d# 0  h# 11  P-SER-DATA dev@  reply-1 ;

\ ---- Strap 01: 19-wire Shugart SA850 8-inch floppy (kind 2)

: blk-drv ( blk -- drv ) d# 12 rshift ;
: blk-cyl ( blk -- cyl ) d# 4 rshift h# ff and ;

: blk-id ( blk -- id ) \ {cyl[7:0], side, sec[2:0]} header word
    dup blk-cyl d# 8 lshift
    over d# 3 rshift d# 1 and d# 7 lshift or
    swap d# 7 and or ;

: flop-base ( blk -- mask ) \ select DS0#..DS3# and SIDE#
    dup blk-drv d# 8 + d# 1 swap lshift
    h# 0f1c xor
    swap h# 8 and 0= h# 40 and or ;

: step-pulse ( dir-bit -- ) \ pulse STEP# with DIR# stable
    gpio-shadow @ h# 0020 invert and or
    dup gpio-shadow !
    dup h# 0010 invert and P-GPIO0 dev!
    P-GPIO0 dev! ;

: recalibrate ( drv -- ) \ step outward until TRK00# asserts
    d# 80 begin
        dup 0<>  P-GPIO0 dev@ h# 1000 and  and
    while
        h# 0020 step-pulse  1-
    repeat
    drop  d# 0 swap drv-cyl + ! ;

: seek-cyl ( want drv -- )
    dup drv-cyl + @
    begin
        3rd over xor
    while
        3rd over < if
            h# 0020 step-pulse  1-
        else
            d# 0 step-pulse  1+
        then
    repeat
    swap drv-cyl + !  drop ;

: shugart-seek ( blk -- ready? )
    dup blk-drv dup d# 3 u> if 2drop false exit then
    over flop-base dup gpio-shadow ! P-GPIO0 dev!
    P-GPIO0 dev@ h# 4000 and if 2drop false exit then
    dup drv-cyl + @ 0< if dup recalibrate then
    swap blk-cyl swap seek-cyl  true ;

: sect-zero ( -- )
    SECT-END SECT-BUF begin
        d# 0 over !  1+
        2dup =
    until
    2drop ;

: shugart-find ( blk -- ) \ wait for matching $A1FE ID header
    blk-id
    begin
        h# 0a P-SER-CFG dev!
        key h# a1fe = if key over = else false then
    until
    drop ;

: shugart-read ( blk -- )
    dup shugart-seek 0= if drop sect-zero exit then
    shugart-find
    h# 0a P-SER-CFG dev!  key drop
    SECT-END SECT-BUF begin
        key over !  1+
        2dup =
    until
    2drop ;

: shugart-write ( blk -- )
    dup shugart-seek 0= if drop exit then
    P-GPIO0 dev@ h# 8000 and 0= if drop exit then
    shugart-find
    gpio-shadow @ h# 0008 invert and P-GPIO0 dev!
    P-SER-DATA latch
    d# 0 h# c1 io!  h# a1fb h# c1 io!
    SECT-END SECT-BUF begin
        dup @ h# c1 io!  1+
        2dup =
    until
    2drop
    begin P-SER-CFG dev@ d# 2 and 0= until
    gpio-shadow @ P-GPIO0 dev! ;

: shugart-size ( blk -- n )
    dup blk-drv d# 3 u> if drop d# 0 exit then
    flop-base dup gpio-shadow ! P-GPIO0 dev!
    P-GPIO0 dev@ h# 4000 and if d# 0 exit then
    d# 1232 ;

: send-sector ( dst12 -- ) \ reply OP_DATA ($32) + 512 words
    h# 32 reply-hdr P-RING-TX dev!
    P-RING-TX latch
    h# 23ff SECT-BUF begin
        dup @ h# c1 io!  1+
        2dup =
    until
    drop @ P-RING-TXL dev! ;

: recv-sector ( -- ) \ read 512 words from ring into SECT-BUF
    P-RING-RX latch
    SECT-END SECT-BUF begin
        h# c1 io@ over !  1+
        2dup =
    until
    2drop ;

: disk-frame ( dst12 last? op -- )
    dup h# 30 = if
        drop
        if d# 0 else rx-item rx-drain shugart-size then
        h# 30 swap reply-1  exit
    then
    dup h# 31 = if
        drop
        if
            sect-zero
        else
            rx-item rx-drain  'read-sect @ execute
        then
        send-sector  exit
    then
    h# 33 = if
        if h# 34 d# 0 reply-1 exit then
        P-RING-RX dev@  recv-sector
        'write-sect @ execute
        h# 34  d# 0  reply-1  exit
    then
    rx-drain drop ;

\ ---- Strap 10: PS/2 Set-2 keyboard + quadrature mouse (kind 3)

meta
decimal
create ps2-rom #128 cells allot  ps2-rom #128 cells erase
: ps2-n ( kc sc -- ) cells ps2-rom +  dup @ rot or swap ! ;
: ps2-e ( kc sc -- )
    >r #8 lshift  r> cells ps2-rom +  dup @ rot or swap ! ;

#1  $76 ps2-n   #2  $16 ps2-n   #3  $1e ps2-n   #4  $26 ps2-n
#5  $25 ps2-n   #6  $2e ps2-n   #7  $36 ps2-n   #8  $3d ps2-n
#9  $3e ps2-n   #10 $46 ps2-n   #11 $45 ps2-n   #12 $4e ps2-n
#13 $55 ps2-n   #14 $66 ps2-n   #15 $0d ps2-n   #16 $15 ps2-n
#17 $1d ps2-n   #18 $24 ps2-n   #19 $2d ps2-n   #20 $2c ps2-n
#21 $35 ps2-n   #22 $3c ps2-n   #23 $43 ps2-n   #24 $44 ps2-n
#25 $4d ps2-n   #26 $54 ps2-n   #27 $5b ps2-n   #28 $5a ps2-n
#29 $14 ps2-n   #30 $1c ps2-n   #31 $1b ps2-n   #32 $23 ps2-n
#33 $2b ps2-n   #34 $34 ps2-n   #35 $33 ps2-n   #36 $3b ps2-n
#37 $42 ps2-n   #38 $4b ps2-n   #39 $4c ps2-n   #40 $52 ps2-n
#41 $0e ps2-n   #42 $12 ps2-n   #43 $5d ps2-n   #44 $1a ps2-n
#45 $22 ps2-n   #46 $21 ps2-n   #47 $2a ps2-n   #48 $32 ps2-n
#49 $31 ps2-n   #50 $3a ps2-n   #51 $41 ps2-n   #52 $49 ps2-n
#53 $4a ps2-n   #54 $59 ps2-n   #55 $7c ps2-n   #57 $29 ps2-n
#71 $6c ps2-n   #72 $75 ps2-n   #73 $7d ps2-n   #74 $7b ps2-n
#75 $6b ps2-n   #76 $73 ps2-n   #77 $74 ps2-n   #78 $79 ps2-n
#79 $69 ps2-n   #80 $72 ps2-n   #81 $7a ps2-n   #82 $70 ps2-n
#83 $71 ps2-n

#96  $5a ps2-e  #97  $14 ps2-e  #98  $4a ps2-e  #102 $6c ps2-e
#103 $75 ps2-e  #104 $7d ps2-e  #105 $6b ps2-e  #106 $74 ps2-e
#107 $69 ps2-e  #108 $72 ps2-e  #109 $7a ps2-e  #111 $71 ps2-e

settle codeptr target constant SC-MAP meta
:noname #128 #0 do ps2-rom i cells + @ (tcode,) loop ; execute
target

: ps2-drain ( -- ) \ move any arrived PS/2 bytes into ps2-q
    begin P-SER-CFG dev@ d# 1 and while
        P-SER-DATA dev@
        ps2-w @ dup 1+ d# 15 and ps2-w !
        ps2-q + !
    repeat ;

: send-ev ( type code val -- ) \ emit 4-parcel OP_EVENT ($20)
    >r >r
    d# 0 h# 20 reply-hdr
    P-RING-TX latch  h# c1 io!  h# c1 io!
    r> h# c1 io!
    r> P-RING-TXL dev! ;

: clamp-add ( pos mag -- pos' )
    +  dup 0< if drop h# 7fff then ;

: clamp-sub ( pos mag -- pos' )
    2dup u< if 2drop d# 0 exit then
    - ;

: clamp-pos ( pos delta step -- pos' )
    over 0< if swap negate * clamp-sub exit then
    * clamp-add ;

: ps2-byte ( sc -- )
    dup h# f0 = if drop  d# 1 seen-f0 !  exit then
    dup h# e0 = if drop  d# 1 seen-e0 !  exit then
    dup h# 80 u< if
        SC-MAP + @
        seen-e0 @ if d# 8 rshift then
        h# ff and
    else
        drop d# 0
    then
    seen-f0 @ 0= d# 1 and
    d# 0 seen-f0 !  d# 0 seen-e0 !
    over if
        d# 1 -rot send-ev  ps2-drain
    else
        2drop
    then ;

: mouse-move ( -- )
    pos-x @  P-QUAD-DX dev@  mouse-step @  clamp-pos  pos-x !
    pos-y @  P-QUAD-DY dev@  mouse-step @  clamp-pos  pos-y ! ;

: input-idle ( -- )
    ps2-drain
    ps2-r @ ps2-w @ <> if
        ps2-r @ dup 1+ d# 15 and ps2-r !
        ps2-q + @ ps2-byte  exit
    then
    P-SER-CFG dev@
    dup d# 4 and if drop  mouse-move  exit then
    pos-x @ sent-x @ <> if
        drop  pos-x @ dup sent-x !
        d# 1 need-syn !  d# 3 swap d# 0 swap send-ev  exit
    then
    pos-y @ sent-y @ <> if
        drop  pos-y @ dup sent-y !
        d# 1 need-syn !  d# 3 swap d# 1 swap send-ev  exit
    then
    need-syn @ if
        drop  d# 0 need-syn !
        d# 0 d# 0 d# 0 send-ev  exit
    then
    d# 8 and if d# 1  h# 0110  P-BTN dev@  send-ev then ;

\ ---- Reset initialization and main ring loop

: handle-frame ( stat -- )
    d# 2 and  P-RING-RX dev@
    dup h# 0f00 and d# 4 lshift  swap h# ff and  rot swap
    dup h# 02 = if drop do-info exit then
    dup h# 04 = if drop do-poke exit then
    dup h# 05 = if drop do-call exit then
    'on-frame @ execute ;

: poll-ring ( -- )
    P-RING-STAT dev@ dup d# 1 and if handle-frame exit then
    drop  'on-idle @ execute ;

: init-vars ( -- )
    ['] noop-frame 'on-frame !
    ['] noop-idle 'on-idle !
    ['] shugart-read 'read-sect !
    ['] shugart-write 'write-sect !
    d# 0 station-kind !  d# 0 credits !
    d# 0 seen-f0 !  d# 0 seen-e0 !
    d# 16 mouse-step !
    d# 0 pos-x !  d# 0 pos-y !
    d# 0 sent-x !  d# 0 sent-y !
    d# 0 need-syn !  d# 0 gpio-shadow !
    d# 0 ps2-r !  d# 0 ps2-w !
    d# -1 drv-cyl !  d# -1 drv-cyl 1+ !
    d# -1 drv-cyl d# 2 + !  d# -1 drv-cyl d# 3 + ! ;

: init-strap ( -- )
    P-GPIO1 dev@ u2/ d# 3 and
    dup d# 0 = if
        drop  d# 1 station-kind !  d# 2 credits !
        d# 0 P-SER-CFG dev!
        ['] uart-frame 'on-frame !
        ['] uart-idle 'on-idle !  exit
    then
    dup d# 1 = if
        drop  d# 2 station-kind !
        h# 0f9c dup gpio-shadow ! P-GPIO0 dev!
        h# 0ffc P-GPIO-OE0 dev!
        d# 2 P-SER-CFG dev!
        ['] disk-frame 'on-frame !  exit
    then
    d# 2 = if
        d# 3 station-kind !
        d# 5 P-SER-CFG dev!
        ['] input-idle 'on-idle !  exit
    then
    d# 4 station-kind !
    d# 3 P-SER-CFG dev! ;

: quit ( -- )
    begin poll-ring again ;

: main ( -- )
    init-vars  init-strap  quit ;

meta
decimal
tcp @ #2048 > [if]
    .( periph.fs exceeds the 2KB 2716 ROM) abort
[then]
target
