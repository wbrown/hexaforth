\ demoscene.fs - Full-screen moire rings and Bayer 3D crystal

d# 20 constant SHORTEST

W32+? [if]
d# 960 constant RING-W   d# 318 constant MROWS
d# 18 constant RPITCH    d# 88 constant XAMP
d# 48 constant YAMP      d# 180 constant CSCALE
d# 384 constant CBOX
[else]
d# 640 constant RING-W   d# 180 constant MROWS
d# 12 constant RPITCH    d# 56 constant XAMP
d# 28 constant YAMP      d# 104 constant CSCALE
d# 224 constant CBOX
[then]

create qsin
    d# 0 , d# 3 , d# 6 , d# 9 , d# 13 , d# 16 , d# 19 ,
    d# 22 , d# 25 , d# 28 , d# 31 , d# 34 , d# 37 , d# 40 ,
    d# 43 , d# 46 , d# 49 , d# 52 , d# 55 , d# 58 , d# 60 ,
    d# 63 , d# 66 , d# 68 , d# 71 , d# 74 , d# 76 , d# 79 ,
    d# 81 , d# 84 , d# 86 , d# 88 , d# 91 , d# 93 , d# 95 ,

    d# 97 , d# 99 , d# 101 , d# 103 , d# 105 , d# 106 ,
    d# 108 , d# 110 , d# 111 , d# 113 , d# 114 , d# 116 ,
    d# 117 , d# 118 , d# 119 , d# 121 , d# 122 , d# 122 ,
    d# 123 , d# 124 , d# 125 , d# 126 , d# 126 , d# 127 ,
    d# 127 , d# 127 , d# 128 , d# 128 , d# 128 , d# 128 ,

: sin256 ( a -- s ) \ sine of a/256 turn, in 128ths
    d# 255 and  dup d# 127 and
    dup d# 64 > if d# 128 swap - then
    qsin + @  swap d# 128 and if negate then ;
: cos256 ( a -- c ) d# 64 + sin256 ;

: asr7 ( n -- n' ) \ signed divide by 128 toward zero
    dup 0< if negate d# 7 rshift negate exit then
    d# 7 rshift ;

: msw        ( -- n ) RING-W PXSHIFT rshift ;
: xhalf      ( -- x ) RING-W u2/ ;
: xmid       ( -- x ) RING-W fb-w @ - u2/ ;
: stage-top  ( -- y ) d# 22 ;
: stage-rows ( -- n ) fb-h @ d# 40 - ;
: stage-bot  ( -- y ) stage-top stage-rows + ;

\ ---- Act I: concentric discs in a bitmap port, word-XORed

create ring-bm 0 , 0 ,
variable s1l      variable s1r
variable s2l      variable s2r
variable p2d      variable dstd

: ring-disc ( n -- ) \ disc n, black if even and white if odd
    dup d# 1 and 0<> solid
    RPITCH * >r
    xhalf r@ - 1+  d# 1 r@ -  r> 2* 1- dup  fill-oval ;

: build-moire ( -- ) \ draws the half-bullseye into ring-bm
    port @ >r
    MROWS msw * halloc ring-bm !  msw ring-bm 1+ !
    ring-bm RING-W MROWS bitmap-port port!
    copy-mode  true d# 0 d# 0 RING-W MROWS fill-rect
    d# 32 begin dup while  dup ring-disc  1-  repeat  drop
    r> port! ;

: xor-00 ( p1 p2 dst -- ) \ both ring rows cell-aligned
    3rd - dstd !  over - >r
    port-stride @ bounds
    begin
        dup @  over r@ + @ xor  over dstd @ + !  1+
        dup @  over r@ + @ xor  over dstd @ + !  1+
    over over = until
    2drop rdrop ;

: xor-01 ( p1 p2 dst -- ) \ first row aligned, second shifted
    3rd - dstd !  over - 1+ p2d !
    dup p2d @ + 1- @ s2l @ PIXL >r
    port-stride @ bounds
    begin
        dup @  over p2d @ + @
        dup s2r @ PIXR  r> xor  swap s2l @ PIXL >r  xor
        over dstd @ + !  1+
        dup @  over p2d @ + @
        dup s2r @ PIXR  r> xor  swap s2l @ PIXL >r  xor
        over dstd @ + !  1+
    over over = until
    2drop rdrop ;

: xor-eq ( p1 p2 dst -- ) \ both rows at the same bit offset
    3rd - 1- dstd !  over - p2d !
    dup @  over p2d @ + @ xor  s1l @ PIXL >r
    port-stride @ bounds
    begin
        1+  dup @  over p2d @ + @ xor
        dup s1r @ PIXR  r> xor  swap s1l @ PIXL >r
        over dstd @ + !
        1+  dup @  over p2d @ + @ xor
        dup s1r @ PIXR  r> xor  swap s1l @ PIXL >r
        over dstd @ + !
    over over = until
    2drop rdrop ;

: xor-11 ( p1 p2 dst -- ) \ two distinct bit offsets
    3rd - 1- dstd !  over - p2d !
    dup @ s1l @ PIXL
    over p2d @ + @ s2l @ PIXL xor >r
    port-stride @ bounds
    begin
        1+  dup @  dup s1r @ PIXR  r> xor >r  s1l @ PIXL
        over p2d @ + @  dup s2r @ PIXR  r> xor >r
        s2l @ PIXL xor  over dstd @ +  r> swap !  >r
        1+  dup @  dup s1r @ PIXR  r> xor >r  s1l @ PIXL
        over p2d @ + @  dup s2r @ PIXR  r> xor >r
        s2l @ PIXL xor  over dstd @ +  r> swap !  >r
    over over = until
    2drop rdrop ;

: set-s1 ( b -- ) dup s1l !  PXCELL swap - s1r ! ;
: set-s2 ( b -- ) dup s2l !  PXCELL swap - s2r ! ;

: xrow-xt ( b1 b2 -- xt ) \ picks the row kernel for offsets
    over 0= if
        nip  ?dup if set-s2 ['] xor-01 exit then
        ['] xor-00 exit
    then
    2dup = if  drop set-s1 ['] xor-eq exit  then
    set-s2 set-s1 ['] xor-11 ;

: moire-at ( t -- x1 y1 x2 y2 ) \ the two orbiting centres
    dup 2* cos256 XAMP * asr7  xmid swap -
    over c# 3 * sin256 YAMP * asr7
    stage-top stage-rows u2/ + +
    rot dup c# 3 * d# 40 + sin256 XAMP * asr7  xmid +
    swap d# 5 * cos256 YAMP * asr7
    stage-top stage-rows u2/ + swap - ;

: ring-base ( x -- rb b )
    dup PXSHIFT rshift ring-bm @ +  swap PXMASK and ;

: ring-at ( cy rb y -- cy rb p )
    3rd swap - abs msw *  over + ;

: moire-frame ( t -- ) \ draws one frame of the moire rings
    moire-at  over PXMASK and 0= if 2swap then
    swap ring-base >r  2swap  swap ring-base  r> xrow-xt
    >r  stage-top
    begin dup stage-bot xor while
        dup >r  ring-at >r  2swap  r> r@ swap >r
        ring-at >r  2swap  r> r> swap
        r> r>  dup >r  swap  dup 1+ >r  row swap execute
        r>
    repeat
    drop rdrop  2drop 2drop ;

\ ---- Act II: Bayer 3D crystal drawn with fill-poly

create bstep
    h# 220 , h# 08a , h# 088 , h# 222 ,
    h# 111 , h# 047 , h# 045 , h# 113 ,
    h# 110 , h# 046 , h# 044 , h# 112 ,
    h# 221 , h# 08b , h# 089 , h# 223 ,

create cverts
    d# 0 ,    d# -124 , d# 0 ,
    d# 0 ,    d# 124 ,  d# 0 ,
    d# 108 ,  d# 0 ,    d# 0 ,
    d# -54 ,  d# 0 ,    d# 94 ,
    d# -54 ,  d# 0 ,    d# -94 ,

create cfaces
    d# 0 , d# 2 , d# 3 ,   d# 0 , d# 3 , d# 4 ,
    d# 0 , d# 4 , d# 2 ,   d# 1 , d# 3 , d# 2 ,
    d# 1 , d# 4 , d# 3 ,   d# 1 , d# 2 , d# 4 ,

create cnorms
    d# 59 ,   d# -51 , d# 101 ,   d# -117 , d# -51 , d# 0 ,
    d# 59 ,   d# -51 , d# -101 ,  d# 59 ,   d# 51 ,  d# 101 ,
    d# -117 , d# 51 ,  d# 0 ,     d# 59 ,   d# 51 ,  d# -101 ,

create cbox-bm 0 , 0 ,
create trig 0 , 0 , 0 , 0 ,
variable bayer
variable cbox-port
variable pverts
variable tri-pts

: cbox-x ( -- x ) fb-w @ CBOX - u2/  PXMASK invert and ;
: cbox-y ( -- y )
    stage-top stage-rows u2/ +  CBOX u2/ -  d# 7 invert and ;

: rep8 ( b -- cell ) \ an 8-pixel byte repeated across a cell
    dup d# 8 lshift or
W32+? [if]
    dup d# 16 lshift or
[then]
W64? [if]
    dup d# 32 lshift or
[then]
;

: build-bayer ( -- ) \ ordered Bayer patterns of eight cells
    d# 136 halloc bayer !
    d# -1 bayer @ d# 8 cells-fill
    d# 16 d# 0 begin 2dup xor while
        dup d# 3 lshift bayer @ +
        dup dup d# 8 + d# 8 cells-move  d# 8 +
        over bstep + @  dup d# 2 rshift rep8 invert
        swap c# 3 and  rot +
        2dup and!  c# 4 + and!  1+
    repeat
    2drop ;

: build-crystal ( -- ) \ patterns, vertices and crystal port
    build-bayer
    d# 10 halloc pverts !  d# 6 halloc tri-pts !
    CBOX PXSHIFT rshift  dup cbox-bm 1+ !
    CBOX *  dup halloc  dup cbox-bm !
    d# 0 swap rot cells-fill
    cbox-bm CBOX CBOX bitmap-port cbox-port ! ;

: crystal-bg ( -- )
    copy-mode
    false d# 0 stage-top fb-w @ stage-rows fill-rect ;

: rot-y ( x z -- x1 z1 )
    2dup trig 1+ @ *  swap trig @ * + asr7 >r
    trig @ *  swap trig 1+ @ * - asr7  r> swap ;

: rot-x ( y z -- y2 z2 )
    2dup trig c# 3 + @ *  swap trig CELL2 + @ *
    swap - asr7 >r
    trig CELL2 + @ *  swap trig c# 3 + @ * + asr7  r> swap ;

: rot3 ( a -- rx ry rz ) \ rotates a 3-cell vector by trig
    dup 1+ @ >r
    dup @  swap CELL2 + @  rot-y
    r> swap rot-x ;

: pt! ( x y a -- ) tuck 1+ !  ! ;

: proj-one ( i -- ) \ projects vertex i into cbox coordinates
    dup c# 3 * cverts + rot3  drop
    CSCALE * asr7  CBOX u2/ +
    swap  CSCALE * asr7  CBOX u2/ +
    swap  rot CELL2 * pverts @ + pt! ;

: v-xy ( v -- x y ) CELL2 * pverts @ +  dup @  swap 1+ @ ;

: tri-load ( a -- ) \ copies a face's three corners to tri-pts
    dup @ v-xy  tri-pts @ pt!
    dup 1+ @ v-xy  tri-pts @ CELL2 + pt!
    CELL2 + @ v-xy  tri-pts @ c# 4 + pt! ;

: sm* ( a b -- d. ) \ signed single-cell product as two cells
    2dup xor 0< >r  abs swap abs um*  r> if dnegate then ;

: face-vis? ( -- f ) \ true if tri-pts turns clockwise
    tri-pts @ >r
    r@ c# 3 + @  r@ 1+ @ -
    r@ c# 4 + @  r@ @ -     sm*
    r@ CELL2 + @ r@ @ -
    r> d# 5 + @  tri-pts @ 1+ @ -  sm*  d< ;

: face-shade ( f -- pat ) \ pattern for face f's normal
    c# 3 * cnorms + rot3
    d# 86 *  swap d# -74 * +  swap d# -58 * +  asr7
    d# 136 +  d# 0 max  d# 14 *  d# 8 rshift
    d# 2 +  d# 16 min  d# 3 lshift  bayer @ + ;

: draw-face ( f -- ) \ fills face f if it faces the eye
    dup c# 3 * cfaces + tri-load
    face-vis? 0= if drop exit then
    face-shade pattern !  copy-mode  tri-pts @ c# 3 fill-poly ;

: set-trig ( t -- ) \ rotation angles for frame t
    dup 2* dup cos256 trig !  sin256 trig 1+ !
    c# 3 * d# 19 + dup cos256 trig CELL2 + !
    sin256 trig c# 3 + ! ;

: crystal-frame ( t -- ) \ draws one frame of the 3D crystal
    set-trig
    d# 5 d# 0 begin 2dup xor while  dup proj-one  1+  repeat
    2drop
    port @ >r  cbox-port @ port!
    copy-mode  false d# 0 d# 0 CBOX CBOX fill-rect
    d# 6 d# 0 begin 2dup xor while  dup draw-face  1+  repeat
    2drop  r> port!
    copy-mode  cbox-bm d# 0 d# 0 cbox-x cbox-y CBOX CBOX
    copy-bits ;

\ ---- Full-screen desktop window and stage framing

create demo-room 0 , 0 ,
variable demo-then  variable demo-tick
variable demo-act   variable demo-hold

create t-act1 ," HEXAFORTH // I. WORD-PARALLEL XOR MOIRE RINGS"
create t-act2 ," HEXAFORTH // II. BAYER 3D CRYSTAL"
create t-keys ," SPACE: ACT   1/2: HOLD   0: AUTO   ^Q: EXIT"

: center-text ( cstr y -- )
    >r  ctext  3dup chars-width
    fb-w @ swap - u2/  r> draw-chars ;

: stage-bars ( act -- )
    copy-mode
    false d# 0 d# 0 fb-w @ stage-top fill-rect
    false d# 0 stage-bot fb-w @ d# 18 fill-rect
    true d# 0 stage-top 1- fb-w @ d# 1 fill-rect
    true d# 0 stage-bot fb-w @ d# 1 fill-rect
    sans font !  true inverse !  d# 0 text-or !
    if t-act2 else t-act1 then  d# 4 center-text
    t-keys  stage-bot d# 3 +  center-text
    d# 0 inverse ! ;

: stage-draw ( act -- )
    dup stage-bars
    demo-room @ 0= if drop exit then
    if crystal-bg then ;

: room-back ( -- )
    demo-room @ ?dup 0= if exit then
    demo-room 1+ @ over -
    2dup hlast? if hgive  d# 0 demo-room ! else 2drop then ;

: demo-setup ( -- ) build-moire build-crystal ;

: demo-ready ( -- ok? )
    demo-room @ if true exit then
    himem @ demo-room !
    ['] demo-setup catch  himem @ demo-room 1+ !
    dup if room-back then  0= ;

: act-shown ( -- )
    demo-tick @
    demo-act @ if crystal-frame else moire-frame then ;

: act-set ( act -- )
    d# 1 and  dup demo-act !  stage-draw ;

: demo-step ( -- )
    d# 1 demo-tick +!
    demo-hold @ 0=  demo-tick @ d# 255 and 0=  and if
        demo-act @ 1+ act-set
    then
    act-shown ;

: demo-pass ( -- )
    msecs demo-then @ -  SHORTEST u< if exit then
    msecs demo-then !  demo-step ;

: win-close ( win -- )
    win-i dup 0< if drop else close-at then ;

: demo-front ( win -- )
    cursor-off
    demo-ready 0= if win-close exit then
    drop  d# 0 demo-tick !  d# 0 demo-hold !
    d# 0 act-set  act-shown
    msecs demo-then !  ['] demo-pass 'whole ! ;

: demo-back ( win -- )
    d# 0 'whole !  room-back  win-close ;

: demo-draw ( win -- )
    drop  demo-act @ stage-draw
    demo-room @ if act-shown then ;

: demo-key ( c win -- )
    drop  d# 0 auto !
    dup bl = if
        drop  demo-act @ 1+ act-set  act-shown  exit
    then
    dup [char] 1 = if
        drop  true demo-hold !  d# 0 act-set  act-shown  exit
    then
    dup [char] 2 = if
        drop  true demo-hold !  d# 1 act-set  act-shown  exit
    then
    [char] 0 = if d# 0 demo-hold ! then ;

: demo-open ( title -- )
    >r  d# -1 d# -19  fb-w @ d# 2 +  fb-h @ d# 20 +  r>
    ['] demo-draw ['] demo-key d# 0 window
    ['] demo-front over win-front !
    ['] demo-back swap win-back ! ;

app" Demoscene" demo-open
