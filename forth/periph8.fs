\ periph8.fs - universal 2KB ROM for 1979 8-bit peripheral ULAs

\ Runs on ula_station8 (ula_hf8_ctl + ula_hf8_dp + ula_ring_io)
\ from one 2716 2Kx8 EPROM ($000..$7ff, $760..$7ff tables)
\ with four 2114A 1Kx4 SRAMs ($800..$fff):
\   $800..$83f  discrete 74LS193 data and return stacks
\   $840..$871  dispatch vectors, state and 16-byte PS/2 FIFO
\   $880..$bff  448 instructions ($0440..$05ff) for hot-patches
\   $c00..$fff  1,024-byte (4-page) floppy sector buffer

meta
: hf8-ok? ( insn -- f )
    dup $00f0 and dup $0070 <> swap $00e0 <> and
    swap $0003 and $0002 <> and ;
: hf8-fuse ( a b c -- one | 0 )
    (machine-fuse) dup if dup hf8-ok? 0= if drop 0 then then ;
: hf8-two ( a b c -- two | 0 )
    (machine-two) dup if
        dup 16 rshift hf8-ok?  over $ffff and hf8-ok?  and 0=
        if drop 0 then
    then ;
: hf8-lit-ins? ( insn -- f )
    dup $8000 and if
        dup $3000 and $3000 = if drop true exit then
        $3fff and 0= exit
    then
    dup $e000 and $6000 <> if drop false exit then
    dup hf8-ok? 0= if drop false exit then
    $00f0 and dup $0030 <> over $00a0 <> and
    swap dup $00b0 <> swap $00c0 < and and ;
: hf8-run-ok? ( addr n -- f )
    0 ?do
        dup i 2* + uw@ hf8-lit-ins? 0= if drop false unloop exit then
    loop  drop true ;
: hf8-lit ( run n branch? out -- m | -1 )
    3 pick 3 pick hf8-run-ok? 0= if 2drop 2drop -1 exit then
    dup >r  (machine-lit)
    dup 0< if rdrop exit then
    r> over hf8-run-ok? 0= if drop -1 then ;
: no-pass ( insn -- insn f ) false ;
' hf8-fuse is machine-fuse
' hf8-two is machine-two
' hf8-lit is machine-lit
' no-pass is fuse-few
target

$0 constant P-RING-STAT
$1 constant P-RING-DATA
$2 constant P-RING-LAST
$3 constant P-LAT
$4 constant P-PIN
$5 constant P-SER-CFG
$6 constant P-SER-DATA
$80 constant P-PAGE

create stk-pad      $60 allot       \ reserve $800..$83f stacks
create 'on-frame-lo 0 ,             \ $2040 ($840) frame xt lo
create 'on-frame-hi 0 ,             \ $2041 ($841) frame xt hi
create 'on-idle-lo  0 ,             \ $2042 ($842) idle xt lo
create 'on-idle-hi  0 ,             \ $2043 ($843) idle xt hi
create 'rd-sect-lo  0 ,             \ $2044 ($844) read xt lo
create 'rd-sect-hi  0 ,             \ $2045 ($845) read xt hi
create 'wr-sect-lo  0 ,             \ $2046 ($846) write xt lo
create 'wr-sect-hi  0 ,             \ $2047 ($847) write xt hi
create station-kind 0 ,             \ $2048 ($848) OP_INFO kind
create credits      0 ,             \ $2049 ($849) UART credits
create seen-f0      0 ,             \ $204a ($84a) PS/2 break
create seen-e0      0 ,             \ $204b ($84b) PS/2 ext
create mouse-step   0 ,             \ $204c ($84c) step scale

create pos-xy       0 , 0 , 0 , 0 , \ $204d..$2050 ($84d..$850)
create sent-xy      0 , 0 , 0 , 0 , \ $2051..$2054 ($851..$854)
create need-syn     0 ,             \ $2055 ($855) pending SYN
create prev-pin     0 ,             \ $2056 ($856) quadrature
create lat-shadow   0 ,             \ $2057 ($857) 74LS374 byte
create tmp-n        0 ,             \ $2058 ($858) poke count
create call-dst     0 ,             \ $2059 ($859) OP_CALL dst8
create blk-lo       0 ,             \ $205a ($85a) block lo
create blk-hi       0 ,             \ $205b ($85b) block hi
create drv-cyl      0 , 0 , 0 , 0 , \ $205c..$205f ($85c..$85f)
create ps2-r        0 ,             \ $2060 ($860) FIFO read
create ps2-w        0 ,             \ $2061 ($861) FIFO write
create ps2-q        $20 allot       \ $2062..$2071 ($862..$871)
create btn-edges    0 ,             \ $2072 ($872) queued m_btn edges

: dec ( n -- n-1 ) h# ff + ;
: page! ( pg -- ) P-PAGE io! ;
: exec2 ( lo hi -- ) page! >r ;
: ser@ ( -- b ) P-SER-DATA io@ ;
: ser! ( b -- ) P-SER-DATA io! ;

\ ---- 2-bit parcel ring framing and hot-patch monitor

: tx-claim? ( -- f )
    d# 1 P-RING-STAT io!  P-RING-STAT io@ d# 4 and ;

: tx-word ( lo hi -- )
    swap P-RING-DATA io!  P-RING-DATA io! ;

: tx-last ( lo hi -- )
    swap P-RING-DATA io!  P-RING-LAST io! ;

: tx-hdr ( dst8 op -- )
    swap  P-RING-STAT io@ d# 4 rshift or  tx-word ;

: rx-word ( -- lo hi last? )
    P-RING-DATA io@
    P-RING-STAT io@ d# 2 and
    P-RING-DATA io@ swap ;

: rx-drain ( last? -- )
    begin 0= while rx-word nip nip repeat ;

: noop-idle ( -- ) ;

: noop-frame ( dst8 last? op -- )
    drop rx-drain drop ;

: reply-1 ( dst8 op lo hi -- )
    >r >r  tx-hdr  r> r> tx-last ;

: reply-b ( dst8 op b -- )
    d# 0 reply-1 ;

: reply-0 ( dst8 op -- )
    d# 0 reply-b ;

: do-info ( dst8 last? -- )
    rx-drain  h# 02  station-kind @  reply-b ;

: do-poke ( dst8 last? -- )
    d# 0 tmp-n !
    0= if
        rx-word >r
        2* over d# 7 rshift or page!
        2*  r>
        begin 0= while
            rx-word >r
            >r  over !  1+  r> over !  1+
            dup 0= if P-PAGE io@ 1+ page! then
            tmp-n @ 1+ tmp-n !  r>
        repeat  drop
    then
    h# 04  tmp-n @  reply-b ;

: do-call ( dst8 last? -- )
    drop  call-dst !  rx-word 2drop
    rx-word rx-drain  exec2
    call-dst @ swap  h# 05 swap  reply-b ;

\ ---- Strap 00: 8N1 RS-232 console UART station (kind 1)

: uart-frame ( dst8 last? op -- )
    rot drop
    dup h# 10 = if
        drop  0= if rx-word rx-drain drop ser! then  exit
    then
    h# 12 = if credits @ 1+ credits ! then
    rx-drain ;

: uart-idle ( -- )
    credits @ 0= if exit then
    P-PIN io@ d# 1 and 0= if exit then
    tx-claim? 0= if exit then
    credits @ dec credits !
    d# 0  h# 11  ser@  reply-b ;

\ ---- Strap 01: 19-wire Shugart SA850 8-inch floppy (kind 2)

: blk-drv ( -- drv ) blk-hi @ d# 4 rshift ;

: blk-cyl ( -- cyl )
    blk-hi @ h# 0f and d# 4 lshift
    blk-lo @ d# 4 rshift or ;

: drv-cyl@ ( drv -- cyl+1 ) d# 8 page!  h# 5c + @ ;
: drv-cyl! ( cyl drv -- ) swap 1+ swap  d# 8 page!  h# 5c + ! ;

: flop-base ( -- mask )
    d# 1  blk-drv d# 4 + lshift
    blk-lo @ d# 8 and u2/ or  h# f7 xor ;

: step-pulse ( dir-bit -- )
    lat-shadow @ h# fd and or  dup lat-shadow !
    dup h# fe and P-LAT io!
    P-LAT io! ;

: recalibrate ( drv -- )
    d# 80 begin
        dup while P-PIN io@ h# 08 and while
        d# 2 step-pulse  dec
    repeat then
    drop  d# 0 swap drv-cyl! ;

: seek-cyl ( want drv -- )
    >r  r@ drv-cyl@ dec
    begin
        2dup xor
    while
        2dup u< if d# 2 step-pulse dec else d# 0 step-pulse 1+ then
    repeat
    nip  r> drv-cyl! ;

: shugart-sel? ( -- ready? )
    blk-drv d# 3 u> if false exit then
    flop-base dup lat-shadow ! P-LAT io!
    P-PIN io@ h# 20 and 0= ;

: shugart-seek ( -- ready? )
    shugart-sel? 0= if false exit then
    blk-drv dup drv-cyl@ 0= if dup recalibrate then
    blk-cyl swap seek-cyl  true ;

: next-sb ( pg idx -- pg' idx' more? )
    1+ dup if true exit then
    swap 1+ dup page! swap  over h# 10 xor ;

: sect0 ( -- pg 0 ) d# 12 dup page!  d# 0 ;

: sect-zero ( -- )
    sect0 begin d# 0 over !  next-sb while repeat  2drop ;

: shugart-find ( -- )
    blk-lo @ dup d# 8 and d# 4 lshift  swap d# 7 and or
    begin
        h# 0a P-SER-CFG io!
        ser@ h# fe = if
            ser@ over =  ser@ blk-cyl =  and
        else
            false
        then
    until  drop ;

: shugart-read ( -- )
    shugart-seek 0= if sect-zero exit then
    shugart-find
    h# 0a P-SER-CFG io!  ser@ drop
    sect0 begin ser@ over !  next-sb while repeat  2drop ;

: shugart-write ( -- )
    shugart-seek 0= if exit then
    P-PIN io@ h# 40 and 0= if exit then
    shugart-find
    d# 3 P-PIN io!
    d# 0 dup ser!  ser!  h# fb ser!  h# a1 ser!
    sect0 begin dup @ ser!  next-sb while repeat  2drop
    begin P-PIN io@ d# 2 and 0= until
    d# 7 P-PIN io! ;

: send-sector ( dst8 -- )
    h# 32 tx-hdr
    sect0
    begin
        dup @ -rot  next-sb
    while
        rot P-RING-DATA io!
    repeat
    2drop P-RING-LAST io! ;

: recv-sector ( -- )
    sect0 begin P-RING-DATA io@ over !  next-sb while repeat  2drop ;

: rx-blk ( -- )
    rx-word rx-drain  blk-hi ! blk-lo ! ;

: disk-frame ( dst8 last? op -- )
    dup h# 30 = if
        2drop rx-blk
        shugart-sel? if h# 30 h# d0 h# 04 reply-1 exit then
        h# 30 reply-0 exit
    then
    dup h# 31 = if
        2drop rx-blk  'rd-sect-lo @ 'rd-sect-hi @ exec2
        send-sector exit
    then
    h# 33 = if
        drop rx-word drop  blk-hi ! blk-lo !
        recv-sector  'wr-sect-lo @ 'wr-sect-hi @ exec2
        h# 34 reply-0 exit
    then
    rx-drain drop ;

\ ---- Strap 10: PS/2 Set-2 keyboard + quadrature mouse (kind 3)

: ps2-drain ( -- )
    begin P-PIN io@ d# 1 and while
        d# 8 page!
        ser@  ps2-w @ 1+ d# 15 and dup ps2-w !  h# 62 + !
    repeat ;

: step-15 ( lo hi neg? -- lo' hi' )
    mouse-step @ swap if negate h# ff else d# 0 then
    >r  rot over +
    tuck swap u< d# 1 and
    rot + r@ +
    dup h# 80 and if
        2drop  r> invert dup h# 7f and  exit
    then
    rdrop ;

: axis-step ( old-pin new-pin sh off -- )
    >r >r
    r@ rshift d# 3 and  swap r> rshift d# 3 and  swap
    2dup xor dup u2/ xor d# 1 and 0= if rdrop 2drop exit then
    swap 2* xor d# 2 and 0=
    d# 8 page!  r@ @  r@ 1+ @  rot step-15
    r@ 1+ !  r> ! ;

: quad-now ( -- )
    prev-pin @  P-PIN io@  dup prev-pin !
    2dup xor
    dup h# 40 and if btn-edges @ 1+ btn-edges ! then
    h# 3c and 0= if 2drop exit then
    2dup d# 2 h# 4d axis-step
    d# 4 h# 4f axis-step
    need-syn @ 0= if h# 31 need-syn ! then ;

: send-ev ( type code-lo code-hi val-lo val-hi -- )
    ps2-drain  quad-now
    >r >r  >r >r
    d# 0 h# 20 tx-hdr  d# 0 tx-word
    r> r> tx-word  r> r> tx-last
    quad-now ;

: send-ev0 ( type code-lo val-lo -- )
    >r  d# 0  r> d# 0  send-ev ;

: ps2-ext ( sc -- kc )
    h# 76 begin
        2dup @ = if nip 1+ @ exit then
        2+ dup h# 8e xor
    while repeat
    2drop d# 0 ;

: ps2-byte ( sc -- )
    dup h# f0 = if drop  d# 1 seen-f0 !  exit then
    dup h# e0 = if drop  d# 1 seen-e0 !  exit then
    dup h# f4 + d# 114 u< if
        d# 7 page!
        seen-e0 @ if ps2-ext else h# 82 + @ then
    else
        drop d# 0
    then
    seen-f0 @ d# 1 xor
    d# 0 dup seen-f0 !  seen-e0 !
    over if d# 1 -rot send-ev0 else 2drop then ;

: try-axis ( owed code off -- owed' )
    d# 8 page!  >r
    r@ @  r@ 1+ @
    over r@ d# 4 + @ xor  over r@ d# 5 + @ xor  or if
        tx-claim? if
            over r@ d# 4 + !  dup r> d# 5 + !
            >r >r  d# 3 swap d# 0  r> r>  send-ev
            drop d# 1 exit
        then
        need-syn @ d# 1 or need-syn !
    then
    rdrop 2drop drop ;

: report-btn ( -- )
    tx-claim? 0= if exit then
    btn-edges @ dec dup btn-edges !
    prev-pin @ d# 6 rshift xor d# 1 and
    >r  d# 1 h# 10 h# 01  r> d# 0  send-ev ;

: input-report ( -- )
    btn-edges @ 0= if
        need-syn @ dup h# fe and if
            h# fe + need-syn !  exit
        then
        drop
    then
    need-syn @  d# 0 need-syn !
    d# 0 h# 4d try-axis
    d# 1 h# 4f try-axis
    if
        tx-claim? if
            d# 0 dup dup send-ev0
        else
            need-syn @ d# 1 or need-syn !
        then
        exit
    then
    btn-edges @ if report-btn then ;

: input-idle ( -- )
    ps2-drain
    ps2-r @ ps2-w @ xor if
        tx-claim? 0= if exit then
        d# 8 page!
        ps2-r @ 1+ d# 15 and dup ps2-r !  h# 62 + @ ps2-byte  exit
    then
    quad-now  input-report ;

\ ---- Reset initialization and main ring loop

: handle-frame ( -- )
    rx-word  swap h# 0f and d# 4 lshift  -rot swap
    dup h# 02 = if drop do-info exit then
    dup h# 04 = if drop do-poke exit then
    dup h# 05 = if drop do-call exit then
    'on-frame-lo @  'on-frame-hi @  exec2 ;

: poll-ring ( -- )
    P-RING-STAT io@ d# 1 and if handle-frame exit then
    'on-idle-lo @  'on-idle-hi @  exec2 ;

: rom-copy ( rom-off ram-off cnt -- )
    begin
        >r  over d# 7 page! @  over d# 8 page! !
        1+ swap 1+ swap  r> dec dup
    while repeat
    drop 2drop ;

: init-vars ( -- )
    d# 8 page!  h# 48
    begin d# 0 over !  1+ dup h# 73 xor while repeat  drop
    d# 64 mouse-step !
    h# 62 h# 44 d# 4 rom-copy ;

: init-strap ( -- )
    P-RING-LAST io@ d# 3 and
    dup 1+ station-kind !
    dup 2* 2* h# 66 +  h# 40  d# 4  rom-copy
    dup 2* over u2/ or d# 3 and P-SER-CFG io!
    dup 0= if drop  d# 2 credits !  d# 1 P-PIN io!  exit then
    d# 1 = if
        h# ff lat-shadow !  d# 7 P-PIN io!  exit
    then
    P-PIN io@ prev-pin ! ;

: quit ( -- )
    begin poll-ring again ;

: main ( -- )
    init-vars  init-strap  quit ;

\ ---- Strap vector & PS/2 Set-2 tables at $762..$7ff in 2716 EPROM

meta
decimal
settle
tcp @ #1890 > [if]
    .( periph8.fs code exceeds $762 before ROM tables: ) tcp @ . abort
[then]
$762 tcp !
: xt, ( "name" -- ) parse-name target-named (tcode,) ;
xt, shugart-read   xt, shugart-write
xt, uart-frame     xt, uart-idle
xt, disk-frame     xt, noop-idle
xt, noop-frame     xt, input-idle
xt, noop-frame     xt, noop-idle

\ $776..$78d: 12 extended ($E0) pairs
: ps2e, ( kc sc -- ) swap #8 lshift or (tcode,) ;
#96  $5a ps2e,  #97  $14 ps2e,  #98  $4a ps2e,  #102 $6c ps2e,
#103 $75 ps2e,  #104 $7d ps2e,  #105 $6b ps2e,  #106 $74 ps2e,
#107 $69 ps2e,  #108 $72 ps2e,  #109 $7a ps2e,  #111 $71 ps2e,

\ $78e..$7ff: 114 bytes for normal Set-2 scancodes $0c..$7d (sc + $82)
create ps2-b #128 allot  ps2-b #128 erase
: ps2-n ( kc sc -- ) ps2-b + c! ;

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

:noname
    #57 #0 do
        ps2-b #12 + i 2* + c@
        ps2-b #12 + i 2* 1+ + c@ #8 lshift or
        (tcode,)
    loop ; execute
target
