\ demoscene.fs - Full-screen moire rings and Bayer 3D crystal

d# 20 constant SHORTEST
d# 12000 constant ACT-MS
d# 37888 constant CRYSTAL-WRAP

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

: qsin@ ( q -- s ) \ quarter-turn 0..256 in 128ths
    dup d# 256 = if drop d# 128 exit then
    dup d# 2 rshift qsin +  dup @  swap 1+ @ over -
    rot d# 3 and *  d# 2 rshift + ;

: sin1024 ( a -- s ) \ sine of a/1024 turn, in 128ths
    d# 1023 and  dup d# 511 and
    dup d# 256 > if d# 512 swap - then
    qsin@  swap d# 512 and if negate then ;
: cos1024 ( a -- c ) d# 256 + sin1024 ;

: asr7 ( n -- n' ) \ signed divide by 128 toward zero
    dup 0< if negate d# 7 rshift negate exit then
    d# 7 rshift ;

: mul/64 ( u k -- q )
W32+? [if]
    * d# 6 rshift
[else]
    um*  swap d# 6 rshift  swap d# 10 lshift  or
[then] ;

: msw        ( -- n ) RING-W PXSHIFT rshift ;
: xhalf      ( -- x ) RING-W u2/ ;
: xmid       ( -- x ) RING-W fb-w @ - u2/ ;
: stage-top  ( -- y ) d# 22 ;
: stage-rows ( -- n ) fb-h @ d# 40 - ;
: stage-bot  ( -- y ) stage-top stage-rows + ;

\ ---- Act I: concentric discs in a bitmap port, word-XORed

create ring-bm 0 , 0 ,
create mring 0 , 0 , 0 , 0 ,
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
    rot tuck - dstd !  tuck - >r
    port-stride @ bounds
    begin
        dup @  over r@ + @ xor  over dstd @ + !  1+
        dup @  over r@ + @ xor  over dstd @ + !  1+
    over over = until
    2drop rdrop ;

: xor-01 ( p1 p2 dst -- ) \ first row aligned, second shifted
    rot tuck - dstd !  tuck - 1+ p2d !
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
    rot tuck - 1- dstd !  tuck - p2d !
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
    rot tuck - 1- dstd !  tuck - p2d !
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

: moire-at ( ms -- x1 y1 x2 y2 ) \ the two orbiting centres
    h# ffff and
    dup d# 5 rshift cos1024 XAMP * asr7  xmid swap -
    over c# 3 mul/64 sin1024 YAMP * asr7
    stage-top stage-rows u2/ + +
    rot dup c# 3 mul/64 d# 160 + sin1024 XAMP * asr7  xmid +
    swap d# 5 mul/64 cos1024 YAMP * asr7
    stage-top stage-rows u2/ + swap - ;

: ring-set ( x y a -- b )
    tuck !
    over PXSHIFT rshift ring-bm @ +  swap 1+ !
    PXMASK and ;

: p-at ( y a -- p )
    dup @ rot - abs msw *  swap 1+ @ + ;

: moire-frame ( ms -- ) \ draws one frame of the moire rings
    moire-at  over PXMASK and 0= if 2swap then
    mring CELL2 + ring-set >r  mring ring-set  r> xrow-xt >r
    stage-top row  stage-top
    begin dup stage-bot xor while
        2dup  dup mring p-at  swap mring CELL2 + p-at
        rot  r@ execute
        swap port-stride @ +  swap 1+
    repeat
    2drop rdrop ;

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
create old-box 0 , 0 , 0 , 0 ,
create new-box 0 , 0 , 0 , 0 ,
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

: box-empty ( a -- )
    CBOX over !  CBOX over 1+ !
    d# 0 over CELL2 + !  d# 0 swap c# 3 + ! ;

: clear-cbox ( -- )
    cbox-port @ ?dup if
        port @ >r  port!
        false d# 0 d# 0 CBOX CBOX fill-rect
        r> port!
    then ;

: build-crystal ( -- ) \ patterns, vertices and crystal port
    build-bayer
    d# 10 halloc pverts !  d# 6 halloc tri-pts !
    CBOX PXSHIFT rshift  dup cbox-bm 1+ !
    CBOX * halloc cbox-bm !
    cbox-bm CBOX CBOX bitmap-port cbox-port !
    clear-cbox  old-box box-empty ;

: crystal-bg ( -- )
    false d# 0 stage-top fb-w @ stage-rows fill-rect
    clear-cbox  old-box box-empty ;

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

: box-add ( x y -- )
    dup new-box 1+ @ min  d# 0 max  new-box 1+ !
    1+ new-box c# 3 + @ max  CBOX min  new-box c# 3 + !
    dup PXMASK invert and  new-box @ min  d# 0 max  new-box !
    PXCELL + PXMASK invert and
    new-box CELL2 + @ max  CBOX min  new-box CELL2 + ! ;

: proj-one ( i -- ) \ projects vertex i into cbox coordinates
    dup c# 3 * cverts + rot3  drop
    CSCALE * asr7  CBOX u2/ +
    swap  CSCALE * asr7  CBOX u2/ +
    swap  2dup box-add
    rot CELL2 * pverts @ + pt! ;

: v-xy ( v -- x y ) CELL2 * pverts @ +  dup @  swap 1+ @ ;

: tri-load ( a -- ) \ copies a face's three corners to tri-pts
    dup @ v-xy  tri-pts @ pt!
    dup 1+ @ v-xy  tri-pts @ CELL2 + pt!
    CELL2 + @ v-xy  tri-pts @ c# 4 + pt! ;

W32+? [if] [else]
: sm* ( a b -- d. ) \ signed single-cell product as two cells
    2dup xor 0< >r  abs swap abs um*  r> if dnegate then ;
[then]

: face-vis? ( -- f ) \ true if tri-pts turns clockwise
    tri-pts @ >r
    r@ c# 3 + @  r@ 1+ @ -
    r@ c# 4 + @  r@ @ -
W32+? [if]
    *  r@ CELL2 + @ r@ @ -
    r> d# 5 + @  tri-pts @ 1+ @ -  *  < ;
[else]
    sm*  r@ CELL2 + @ r@ @ -
    r> d# 5 + @  tri-pts @ 1+ @ -  sm*  d< ;
[then]

: face-shade ( f -- pat ) \ pattern for face f's normal
    c# 3 * cnorms + rot3
    d# 86 *  swap d# -74 * +  swap d# -58 * +  asr7
    d# 136 +  d# 0 max  d# 14 *  d# 8 rshift
    d# 2 +  d# 16 min  d# 3 lshift  bayer @ + ;

: draw-face ( f -- ) \ fills face f if it faces the eye
    dup c# 3 * cfaces + tri-load
    face-vis? 0= if drop exit then
    face-shade pattern !  copy-mode  tri-pts @ c# 3 fill-poly ;

: set-trig ( ms -- ) \ rotation angles at ms milliseconds
W32+? [if]
    dup d# 226720 * d# 20 rshift
    dup cos1024 trig !  sin1024 trig 1+ !
    d# 340079 * d# 20 rshift d# 76 +
[else]
    dup d# 8 um* d# 37 um/mod nip
    dup cos1024 trig !  sin1024 trig 1+ !
    d# 12 um* d# 37 um/mod nip d# 76 +
[then]
    dup cos1024 trig CELL2 + !  sin1024 trig c# 3 + ! ;

: box-rect ( a -- x y w h )
    >r  r@ @  r@ 1+ @
    r@ CELL2 + @  r@ @ -
    r@ c# 3 + @  r> 1+ @ - ;

: union-rect ( -- x y w h )
    old-box @ new-box @ min
    old-box CELL2 + @ new-box CELL2 + @ max  over -
    old-box 1+ @ new-box 1+ @ min  swap
    old-box c# 3 + @ new-box c# 3 + @ max  2over nip - ;

: crystal-blit ( -- )
    union-rect  2dup min d# 1 < if 2drop 2drop exit then
    >r >r  2dup  cbox-y +  swap cbox-x +  swap
    r> r>  copy-mode  >r >r >r >r  cbox-bm -rot
    r> r> r> r>  copy-bits ;

: crystal-frame ( ms -- ) \ draws one frame of the 3D crystal
    set-trig  new-box box-empty
    d# 5 d# 0 begin 2dup xor while  dup proj-one  1+  repeat
    2drop
    port @ >r  cbox-port @ port!
    copy-mode  false old-box box-rect fill-rect
    d# 6 d# 0 begin 2dup xor while  dup draw-face  1+  repeat
    2drop  r> port!
    crystal-blit
    new-box old-box c# 4 cells-move ;

\ ---- Full-screen desktop window and stage framing

create demo-room 0 , 0 ,
variable demo-then  variable demo-ms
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
    demo-ms @
    demo-act @ if crystal-frame else moire-frame then ;

: act-set ( act -- )
    d# 1 and  dup demo-act !  d# 0 demo-ms !  stage-draw ;

: ms-advance ( dt -- )
    demo-ms @ +
    demo-hold @ 0=  over ACT-MS u< 0=  and if
        drop  demo-act @ 1+ act-set  exit
    then
    demo-act @ if
        begin dup CRYSTAL-WRAP u< 0= while
            CRYSTAL-WRAP -
        repeat
    else
        h# ffff and
    then
    demo-ms ! ;

: demo-pass ( -- )
    msecs demo-then @ -
    dup SHORTEST u< if drop exit then
    dup demo-then +!
    ms-advance  act-shown ;

: win-close ( win -- )
    win-i dup 0< if drop else close-at then ;

: demo-front ( win -- )
    cursor-off
    demo-ready 0= if win-close exit then
    drop  d# 0 demo-hold !  d# 0 demo-act !  d# 0 demo-ms !
    msecs demo-then !  ['] demo-pass 'whole ! ;

: demo-back ( win -- )
    d# 0 'whole !  room-back  win-close ;

: stage-hit? ( -- f )
    clip c# 3 + @ stage-top >  clip 1+ @ stage-bot <  and ;

: demo-draw ( win -- )
    demo-act @ stage-bars
    demo-room @ 0=  stage-hit? 0=  or if drop exit then
    ?dup if win-port else noclip then
    demo-act @ if crystal-bg then  act-shown ;

: demo-key ( c win -- )
    drop  d# 0 auto !
    dup bl = if
        drop  demo-act @ 1+ act-set  act-shown
        msecs demo-then !  exit
    then
    dup [char] 1 = if
        drop  true demo-hold !  d# 0 act-set  act-shown
        msecs demo-then !  exit
    then
    dup [char] 2 = if
        drop  true demo-hold !  d# 1 act-set  act-shown
        msecs demo-then !  exit
    then
    [char] 0 = if d# 0 demo-hold ! then ;

: demo-open ( title -- )
    >r  d# -1 d# -19  fb-w @ d# 2 +  fb-h @ d# 20 +  r>
    ['] demo-draw ['] demo-key d# 0 window
    ['] demo-front over win-front !
    ['] demo-back swap win-back ! ;

app" Demoscene" demo-open
