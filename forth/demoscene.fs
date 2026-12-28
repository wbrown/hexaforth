\ demoscene.fs - Full-screen cell-native moire and 3D crystal

d# 20 constant SHORTEST

W32+? [if]
d# 960 constant RING-W   d# 318 constant MROWS
d# 18 constant RPITCH    d# 88 constant XAMP
d# 48 constant YAMP      d# 8 constant FSHIFT
d# 128 constant FMID     d# 180 constant CSCALE
[else]
d# 640 constant RING-W   d# 180 constant MROWS
d# 12 constant RPITCH    d# 56 constant XAMP
d# 28 constant YAMP      d# 5 constant FSHIFT
d# 16 constant FMID      d# 104 constant CSCALE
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

: sin256 ( a -- s )
    d# 255 and  dup d# 127 and
    dup d# 64 > if d# 128 swap - then
    qsin + @  swap d# 128 and if negate then ;
: cos256 ( a -- c ) d# 64 + sin256 ;

: asr7 ( n -- n' )
    dup 0< if negate d# 7 rshift negate exit then
    d# 7 rshift ;

: ptr-swap ( a1 a2 -- )
    over @  over @  swap  rot !  swap ! ;

: msw        ( -- n ) RING-W PXSHIFT rshift ;
: xhalf      ( -- x ) RING-W u2/ ;
: xmid       ( -- x ) RING-W fb-w @ - u2/ ;
: stage-top  ( -- y ) d# 22 ;
: stage-rows ( -- n ) fb-h @ d# 40 - ;
: stage-bot  ( -- y ) stage-top stage-rows + ;

\ ---- Act I: full-screen word-parallel XOR moire rings

variable ring0
variable xend     variable mend
variable ro-w     variable ro-rem
variable ri-w     variable ri-rem   variable ri-lim
variable s1l      variable s1r
variable s2l      variable s2r
variable p2d      variable dstd     variable 'xrow
variable rb1      variable rb2
variable cy1      variable cy2      variable mdst

: or1-cell ( x0 x1 a -- )
    3rd PXSHIFT rshift +  -rot
    PXMASK and leftn  swap PXMASK and leftn  xor
    swap or! ;

: or-run ( a1 a -- a1 )
    begin  d# -1 over !  1+  over over = until  drop ;

: or-span ( x0 x1 a -- )
    >r  RING-W min  swap d# 0 max  swap
    over over < 0= if 2drop rdrop exit then
    over over xor PXCELL u< if r> or1-cell exit then
    r>  swap  dup PXMASK and leftn mend !
    PXSHIFT rshift over + xend !
    swap  dup PXSHIFT rshift
    swap PXMASK and leftn  >r + r>
    invert over or!  1+
    dup xend @ xor if  xend @ swap or-run  then
    mend @ ?dup if swap or! exit then
    drop ;

: shrink-rad ( dy w rem -- w' rem' )
    rot 2* 1- -
    begin dup 0< while
        over 2* 1- +  swap 1- swap
    repeat ;

: band-row ( dy rowa -- )
    >r
    dup if
        dup  ro-w @  ro-rem @  shrink-rad  ro-rem ! ro-w !
        dup ri-lim @ < if
            dup  ri-w @  ri-rem @  shrink-rad  ri-rem ! ri-w !
        then
    then
    ri-lim @ < if
        xhalf ro-w @ -     xhalf ri-w @ -     r@ or-span
        xhalf ri-w @ + 1+  xhalf ro-w @ + 1+  r> or-span
        exit
    then
    xhalf ro-w @ -  xhalf ro-w @ + 1+  r> or-span ;

: ring-band ( rin rout -- )
    swap  dup ri-lim !  1- dup ri-w !  2* ri-rem !
    dup 1- dup ro-w !  2* ro-rem !
    MROWS min  ring0 @ >r
    d# 0 begin 2dup xor while
        dup r@ band-row
        r> msw + >r  1+
    repeat
    2drop rdrop ;

: build-moire ( -- )
    MROWS msw * halloc ring0 !
    d# 0 ring0 @ MROWS msw * cells-fill
    d# 17 d# 1 begin 2dup xor while
        dup 2* 1- RPITCH *  over 2* RPITCH *  ring-band
        1+
    repeat
    2drop ;

: xor-00 ( p1 p2 dst -- )
    3rd - dstd !  over - >r
    DISP-STRIDE bounds
    begin
        dup @  over r@ + @ xor  over dstd @ + !  1+
        dup @  over r@ + @ xor  over dstd @ + !  1+
    over over = until
    2drop rdrop ;

: xor-01 ( p1 p2 dst -- )
    3rd - dstd !  over - 1+ p2d !
    dup p2d @ + 1- @ s2l @ PIXL >r
    DISP-STRIDE bounds
    begin
        dup @  over p2d @ + @
        dup s2r @ PIXR  r> xor  swap s2l @ PIXL >r  xor
        over dstd @ + !  1+
        dup @  over p2d @ + @
        dup s2r @ PIXR  r> xor  swap s2l @ PIXL >r  xor
        over dstd @ + !  1+
    over over = until
    2drop rdrop ;

: xor-eq ( p1 p2 dst -- )
    3rd - 1- dstd !  over - p2d !
    dup @  over p2d @ + @ xor  s1l @ PIXL >r
    DISP-STRIDE bounds
    begin
        1+  dup @  over p2d @ + @ xor
        dup s1r @ PIXR  r> xor  swap s1l @ PIXL >r
        over dstd @ + !
        1+  dup @  over p2d @ + @ xor
        dup s1r @ PIXR  r> xor  swap s1l @ PIXL >r
        over dstd @ + !
    over over = until
    2drop rdrop ;

: xor-11 ( p1 p2 dst -- )
    3rd - 1- dstd !  over - p2d !
    dup @ s1l @ PIXL
    over p2d @ + @ s2l @ PIXL xor >r
    DISP-STRIDE bounds
    begin
        1+  dup @  dup s1r @ PIXR  r> xor >r  s1l @ PIXL
        over p2d @ + @  dup s2r @ PIXR  r> xor >r
        s2l @ PIXL xor  over dstd @ +  r> swap !  >r
        1+  dup @  dup s1r @ PIXR  r> xor >r  s1l @ PIXL
        over p2d @ + @  dup s2r @ PIXR  r> xor >r
        s2l @ PIXL xor  over dstd @ +  r> swap !  >r
    over over = until
    2drop rdrop ;

: pick-0 ( b2 -- )
    dup s2l !  PXCELL swap - s2r !
    s2l @ if ['] xor-01 else ['] xor-00 then  'xrow ! ;

: pick-xrow ( b1 b2 -- )
    over 0= if nip pick-0 exit then
    dup 0= if
        drop  dup s2l !  PXCELL swap - s2r !
        rb1 rb2 ptr-swap  cy1 cy2 ptr-swap
        ['] xor-01 'xrow !  exit
    then
    2dup = if
        drop  dup s1l !  PXCELL swap - s1r !
        ['] xor-eq 'xrow !  exit
    then
    dup s2l !  PXCELL swap - s2r !
    dup s1l !  PXCELL swap - s1r !
    ['] xor-11 'xrow ! ;

: moire-at ( t -- x1 y1 x2 y2 )
    dup 2* cos256 XAMP * asr7  xmid swap -
    over c# 3 * sin256 YAMP * asr7
    stage-top stage-rows u2/ + +
    rot dup c# 3 * d# 40 + sin256 XAMP * asr7  xmid +
    swap d# 5 * cos256 YAMP * asr7
    stage-top stage-rows u2/ + swap - ;

: moire-frame ( t -- )
    moire-at
    cy2 !  dup PXSHIFT rshift ring0 @ + rb2 !  PXMASK and >r
    cy1 !  dup PXSHIFT rshift ring0 @ + rb1 !  PXMASK and
    r> pick-xrow
    stage-top row mdst !
    stage-bot stage-top begin 2dup xor while
        dup cy1 @ - abs msw * rb1 @ +
        over cy2 @ - abs msw * rb2 @ +
        mdst @  'xrow @ execute
        DISP-STRIDE mdst +!  1+
    repeat
    2drop ;

\ ---- Act II: 17-shade Bayer 3D crystal direct to DISP_BASE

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

variable bayer    variable tdst
variable cur-pat  variable cur-pat1
variable fp0      variable fp1
variable fp2      variable fp3
variable fxor0    variable fxor1
variable pvx      variable pvy
variable px0      variable px-end
variable old-x0   variable new-x0   variable pdelta

variable old-ymin variable old-ymax
variable new-ymin variable new-ymax
variable cy-cos   variable cy-sin
variable cx-cos   variable cx-sin
variable tv0      variable tv1      variable tv2
variable xl-cur   variable xl-step
variable xs-cur   variable xs-step
variable el-cur   variable el-step
variable er-cur   variable er-step

: k-top ( -- k ) stage-top u2/ ;
: k-bot ( -- k ) stage-bot u2/ ;

: rep8 ( b -- cell )
    dup d# 8 lshift or
    dup d# 16 lshift or
    dup d# 32 lshift or ;

: build-bayer ( -- )
    d# 68 halloc bayer !
    d# 4 halloc >r
    d# -1 r@ d# 4 cells-fill
    r@ bayer @ d# 4 cells-move
    d# 16 d# 0 begin 2dup xor while
        dup bstep + @
        dup d# 2 rshift rep8 invert
        swap c# 3 and r@ + and!
        1+  r@  over d# 2 lshift bayer @ +  d# 4 cells-move
    repeat
    2drop rdrop ;

: build-crystal ( -- )
    build-bayer
    d# 5 halloc pvx !       d# 5 halloc pvy !
    d# 600 halloc old-x0 !  d# 600 halloc new-x0 ! ;

: clear-x01 ( a -- )
    fb-w @ over d# 300 cells-fill
    d# 0 swap d# 300 + d# 300 cells-fill ;

: crystal-bg ( -- )
    false d# 0 stage-top fb-w @ stage-rows fill-rect
    old-x0 @ clear-x01  new-x0 @ clear-x01
    k-bot old-ymin !  k-top old-ymax !
    k-bot new-ymin !  k-top new-ymax ! ;

: rot-y ( x z -- x1 z1 )
    2dup cy-sin @ *  swap cy-cos @ * + asr7 >r
    cy-cos @ *  swap cy-sin @ * - asr7  r> swap ;

: rot-x ( y z -- y2 z2 )
    2dup cx-sin @ *  swap cx-cos @ * swap - asr7 >r
    cx-cos @ *  swap cx-sin @ * + asr7  r> swap ;

: rot3 ( a -- rx ry rz )
    dup 1+ @ >r
    dup @  swap CELL2 + @  rot-y
    r> swap rot-x ;

: proj-one ( i -- )
    dup c# 3 * cverts + rot3  drop
    CSCALE * asr7  stage-top stage-rows u2/ + +  u2/
    k-top max k-bot min
    3rd pvy @ + !
    CSCALE * asr7  fb-w @ u2/ +
    d# 0 max fb-w @ min
    swap pvx @ + ! ;

: x-of   ( v -- x ) pvx @ + @ ;
: y-of   ( v -- k ) pvy @ + @ ;
: imin   ( a b -- m ) over over < if drop exit then nip ;
: imax   ( a b -- m ) over over < if nip exit then drop ;
: min-at ( x a -- )
    dup @ >r  over r> < if ! exit then  2drop ;
: max-at ( x a -- )
    over >r  dup @ r> < if ! exit then  2drop ;

: sort2 ( a1 a2 -- )
    over @ y-of  over @ y-of > if ptr-swap exit then
    2drop ;

: face-vis? ( a -- f )
    dup @ tv0 !  dup 1+ @ tv1 !  CELL2 + @ tv2 !
    tv1 @ x-of  tv0 @ x-of -
    tv2 @ y-of  tv0 @ y-of - *
    tv1 @ y-of  tv0 @ y-of -
    tv2 @ x-of  tv0 @ x-of - *  > ;

: face-shade ( f -- a )
    c# 3 * cnorms + rot3
    d# 86 *  swap d# -74 * +  swap d# -58 * +  asr7
    d# 96 +  d# 24 max  d# 3 rshift  d# 16 min
    d# 2 lshift bayer @ + ;

: set-fpat ( f -- )
    face-shade
    dup @ dup fp0 !  over CELL2 + @ dup fp2 !  xor fxor0 !
    dup 1+ @ fp1 !   c# 3 + @ dup fp3 !  fp1 @ xor fxor1 ! ;

: init-fpat ( ka -- )
    d# 1 and if fp2 @ fp3 @ else fp0 @ fp1 @ then
    cur-pat1 !  cur-pat ! ;

: edge-x0 ( va -- xf )
    x-of FSHIFT lshift FMID + ;

: edge-dx ( va vb -- dxf )
    2dup swap x-of  swap x-of swap - FSHIFT lshift
    -rot swap y-of  swap y-of swap -  / ;

: set-edges ( dk -- )
    u2/
    dup xl-step @ * xl-cur @ +
    swap xs-step @ * xs-cur @ + < if
        xl-cur @ el-cur !  xl-step @ el-step !
        xs-cur @ er-cur !  xs-step @ er-step !  exit
    then
    xs-cur @ el-cur !  xs-step @ el-step !
    xl-cur @ er-cur !  xl-step @ er-step ! ;

: mask-pair ( d mask -- d )
    dup >r
    over @  cur-pat @ xor  and  over xor!
    dup DISP-STRIDE +
    dup @  cur-pat1 @ xor  r> and  swap xor! ;

: pat2-run ( d1 d -- d1 )
    cur-pat1 @ >r
    begin
        cur-pat @ over !
        r@  over DISP-STRIDE + !
        1+  over over =
    until
    rdrop  drop ;

: pat-1cell ( x0 x1 dst -- )
    3rd PXSHIFT rshift +  -rot
    PXMASK and leftn  swap PXMASK and leftn  xor
    mask-pair drop ;

: pat-pair ( x0 x1 dst -- )
    >r  over over xor PXCELL u< if r> pat-1cell exit then  r>
    swap  dup PXMASK and leftn mend !
    PXSHIFT rshift over + xend !
    swap  dup PXSHIFT rshift
    swap PXMASK and leftn  >r + r>
    invert mask-pair  1+
    dup xend @ xor if  xend @ swap pat2-run  then
    mend @ dup if mask-pair drop exit then
    2drop ;

: ink2-mask ( d mask -- d )
    2dup swap or!
    over DISP-STRIDE + or! ;

: ink2-run ( d1 d -- d1 )
    begin
        d# -1 over !
        d# -1 over DISP-STRIDE + !
        1+  over over =
    until
    drop ;

: ink-1cell ( x0 x1 dst -- )
    3rd PXSHIFT rshift +  -rot
    PXMASK and leftn  swap PXMASK and leftn  xor
    ink2-mask drop ;

: ink-pair ( x0 x1 dst -- )
    >r  over over xor PXCELL u< if r> ink-1cell exit then  r>
    swap  dup PXMASK and leftn mend !
    PXSHIFT rshift over + xend !
    swap  dup PXSHIFT rshift
    swap PXMASK and leftn  >r + r>
    invert ink2-mask  1+
    dup xend @ xor if  xend @ swap ink2-run  then
    mend @ dup if ink2-mask drop exit then
    2drop ;

: tri-row ( xl xr -- )
    px0 @ >r
    over  r@ @  < if  over r@ !  then
    r> d# 300 + >r
    r@ @  over  < if  dup  r@ !  then
    rdrop  tdst @ pat-pair ;

: tri-span ( ka kb -- )
    new-x0 @ + px-end !
    dup init-fpat  dup new-x0 @ + px0 !  2* row tdst !
    el-cur @  er-cur @
    begin
        over FSHIFT rshift  over FSHIFT rshift
        over over < if tri-row else 2drop then
        er-step @ +  swap el-step @ +  swap
        cur-pat @ fxor0 @ xor cur-pat !
        cur-pat1 @ fxor1 @ xor cur-pat1 !
        px0 @ 1+ dup px0 !
        tdst @ DISP-STRIDE 2* + tdst !
        px-end @ =
    until
    2drop ;

: half-tri ( va vb -- )
    over y-of  over y-of  over over < if
        over new-ymin min-at  dup new-ymax max-at
        2over drop edge-x0 xs-cur !
        2swap edge-dx xs-step !
        over over swap -  dup set-edges
        xl-step @ * >r  tri-span
        r> xl-cur @ + xl-cur !  exit
    then
    2drop 2drop ;

: fill-tri ( f -- )
    dup c# 3 * cfaces + face-vis? 0= if drop exit then
    set-fpat
    tv0 tv1 sort2  tv1 tv2 sort2  tv0 tv1 sort2
    tv0 @ y-of  tv2 @ y-of = if exit then
    tv0 @ edge-x0 xl-cur !
    tv0 @ tv2 @ edge-dx xl-step !
    tv0 @ tv1 @ half-tri
    tv1 @ tv2 @ half-tri ;

: erase-one ( po -- )
    dup pdelta @ + >r
    dup @  r@ @  over over < if
        3rd d# 300 + @ imin  tdst @ ink-pair
    else
        2drop
    then
    dup d# 300 + @  r@ d# 300 + @
    over over > if
        rot @ imax  swap  rdrop  tdst @ ink-pair  exit
    then
    2drop drop rdrop ;

: reset-old ( ka kb -- )
    over -  >r  old-x0 @ +
    fb-w @  over           r@ cells-fill
    d# 0    swap d# 300 +  r> cells-fill ;

: swap-bounds ( -- )
    old-x0 new-x0 ptr-swap
    new-ymin @ old-ymin !  new-ymax @ old-ymax !
    k-bot new-ymin !       k-top new-ymax ! ;

: erase-fringe ( -- )
    new-x0 @ old-x0 @ - pdelta !
    old-ymin @  old-ymax @  over over < if
        over 2* row tdst !
        over old-x0 @ +  over old-x0 @ +  swap
        begin
            dup erase-one
            tdst @ DISP-STRIDE 2* + tdst !
            1+  over over =
        until
        2drop  reset-old
    else
        2drop
    then
    swap-bounds ;

: crystal-frame ( t -- )
    dup 2* cos256  over 2* sin256  cy-sin ! cy-cos !
    c# 3 * d# 19 + dup cos256  swap sin256  cx-sin ! cx-cos !
    d# 5 d# 0 begin 2dup xor while
        dup proj-one  1+
    repeat
    2drop
    d# 6 d# 0 begin 2dup xor while
        dup fill-tri  1+
    repeat
    2drop  erase-fringe ;

\ ---- Full-screen desktop window and stage framing

create demo-room 0 , 0 ,
variable demo-then  variable demo-tick
variable demo-act   variable demo-hold

create t-act1 ," HEXAFORTH // I. WORD-PARALLEL XOR MOIRE RINGS"
create t-act2 ," HEXAFORTH // II. 17-SHADE BAYER 3D CRYSTAL"
create t-keys ," SPACE: ACT   1/2: HOLD   0: AUTO   ^Q: EXIT"

: center-text ( cstr y -- )
    >r  ctext  3dup chars-width
    fb-w @ swap - u2/  r> draw-chars ;

: stage-bars ( act -- )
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
