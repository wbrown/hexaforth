\ display.fs - drawing in a bitmap, a bit a pixel: the display,
\ or one in memory.  In the flags these words take, true is
\ white.

header fb-w \ the display's width and height in pixels
    create fb-w  meta disp-w target ,
header fb-h create fb-h  meta disp-h target ,

\ ---- the port in use; port! changes it for another's record

create gstate 0 , 0 ,  0 , 0 , 0 , 0 ,  0 , 0 ,  0 , 0 , 0 ,
              0 ,  0 ,  0 , 0 , 0 , 0 ,  0 ,
              meta disp-base target ,
              meta disp-stride target ,
              meta disp-w target ,  meta disp-h target ,
              0 ,  0 ,  0 ,
$19 constant PORT-CELLS

header ox      : ox      gstate ;          \ its origin, on the
header oy      : oy      gstate CELL + ;   \ screen
header clip    : clip    gstate CELL2 + ;  \ left top right end
header pattern : pattern gstate c# 6 + ;   \ what fills are of
header 'mode   : 'mode   gstate c# 7 + ;   \ ( src mask a -- )
header inverse : inverse gstate c# 8 + ;   \ how text looks
header bold    : bold    gstate c# 9 + ;
header italic  : italic  gstate c# 10 + ;
header font    : font    gstate c# 11 + ;
header clip-rgn : clip-rgn gstate c# 12 + ;  \ a region, or 0
header text-or : text-or gstate c# 17 + ;  \ text adds black
\ the bitmap drawn in: its first cell, the cells from a row to
\ the next, and its width and height in pixels
header port-bits   : port-bits   gstate c# 18 + ;
header port-stride : port-stride gstate c# 19 + ;
header port-w      : port-w      gstate c# 20 + ;

header port-h      : port-h      gstate c# 21 + ;

\ the same, compiled in line; clip0 is the rectangle asked for
$0 at: gstate ox        $1 at: gstate oy
    $2 at: gstate clip
$6 at: gstate pattern   $7 at: gstate 'mode
    $8 at: gstate inverse
$9 at: gstate bold      $a at: gstate italic
    $b at: gstate font
$c at: gstate clip-rgn  $d at: gstate clip0
    $11 at: gstate text-or
$12 at: gstate port-bits  $13 at: gstate port-stride
$14 at: gstate port-w     $15 at: gstate port-h
$16 at: gstate port-kept  $17 at: gstate port-fringe
$18 at: gstate port-pair

nearby
header origin! : origin! ( x y -- ) oy ! ox ! ;
nearby-end

nearby
header row : row ( y -- a ) \ the first cell of row y
BANKED? [if]
    port-bits @ DISP-BASE = if
        DISP-BANKS u/mod DISP-STRIDE *
        swap DISP-BANK-STEP * + DISP-BASE + exit
    then
[then]
    port-stride @ * port-bits @ +
;
nearby-end

INK-BLACK? [if]
header ink   : ink   ( mask a -- ) or! ;
header paper : paper ( mask a -- ) swap invert swap and! ;
[else]
header paper : paper ( mask a -- ) or! ;
header ink   : ink   ( mask a -- ) swap invert swap and! ;
[then]

nearby
: borrow ( cells -- a ) \ at here, while the asker runs
    align here swap >c dp +!
    dp @ dpl @ u> d# 8 -throw
;
nearby-end

: x!   ( bits a -- ) xor! ;  \ invert
: seg! ( bits mask a -- ) \ replace
    dup >r @ swap invert and or r> ! ;

nearby
header prow : prow ( x y -- n a ) \ a pixel's cell, how far in
    row over PXSHIFT rshift + swap PXMASK and swap ;
nearby-end

: dplot ( on? x y -- )
    prow >r LEFT1 swap PIXR
    swap if r> paper else r> ink then
;

header 'plot create 'plot 0 ,  \ ( on? x y -- )  where plot goes
header plot
: plot ( on? x y -- ) oy @ + >r  ox @ +  r> 'plot @ execute ;

\ ---- modes and patterns

\ In a source a set bit is black, whatever the display's is.

INK-BLACK? [if]
: m-copy ( src mask a -- ) >r tuck and swap r> seg! ;
[else]
: m-copy ( src mask a -- )
    >r swap invert over and swap r> seg! ;
[then]
: m-or   ( src mask a -- ) >r and r> ink ;
: m-xor  ( src mask a -- ) >r and r> x! ;
: m-bic  ( src mask a -- ) >r and r> paper ;

nearby
header copy-mode : copy-mode ( -- ) ['] m-copy 'mode ! ;
nearby-end
header or-mode   : or-mode   ( -- ) ['] m-or   'mode ! ;
nearby
header xor-mode  : xor-mode  ( -- ) ['] m-xor  'mode ! ;
nearby-end
header bic-mode  : bic-mode  ( -- ) ['] m-bic  'mode ! ;

\ a pattern: eight cells, each a row of 8 pixels repeated
header p-white  create p-white   $00 prow, $00 prow, $00 prow,
    $00 prow, $00 prow, $00 prow, $00 prow, $00 prow,
header p-black  create p-black   $ff prow, $ff prow, $ff prow,
    $ff prow, $ff prow, $ff prow, $ff prow, $ff prow,
header p-gray   create p-gray    $aa prow, $55 prow, $aa prow,
    $55 prow, $aa prow, $55 prow, $aa prow, $55 prow,
header p-ltgray create p-ltgray  $88 prow, $22 prow, $88 prow,
    $22 prow, $88 prow, $22 prow, $88 prow, $22 prow,
header p-dkgray create p-dkgray  $77 prow, $dd prow, $77 prow,
    $dd prow, $77 prow, $dd prow, $77 prow, $dd prow,

create lefts  lefts,
header leftn : leftn ( n -- mask ) lefts + @ ; \ n at the left

\ ---- clipping to a region (region.fs), a row at a time

\ the region's pixels on a row, as a row of the screen
create mrow  meta disp-stride cell-bytes * target allot
create mk0 1 ,     \ for the rows from this
create mk1 0 ,     \ up to this
create mbase 0 ,   \ the first cell of the row on the screen
create mnone 0 ,   \ true if the region has none of the row
create mrgn 0 ,    \ the region masked, or 0 if none is
create mone 0 ,    \ true if it is one run of pixels there,
create mx0 0 ,     \ from this
create mx1 0 ,     \ up to this
create mmask 0 ,   \ true if the mask is to be used
create mforce 0 ,  \ true if whoever draws does not trim

: mspan ( x0 x1 -- ) \ set those pixels of mrow
    port-w @ min swap d# 0 max tuck -              ( x n )
    swap dup PXSHIFT rshift mrow + >r  PXMASK and
    ( n b ) ( R: the cell )
    begin
        over 0>
    while
        2dup PXCELL swap - min                     ( n b k )
        tuck leftn swap PIXR  r@ or!               ( n k )
        -  d# 0
        r> 1+ >r
    repeat
    2drop rdrop
;

\ a band ends at its row plus AS-END, so that END-MIN < tells
\ a crossing from an end; the last band ends at NEVER
meta
1 cell-bits 3 - #32 min lshift
dup target constant AS-END
meta dup 2/ target constant END-MIN
meta 2* target constant NEVER

: mfind ( y -- band ) \ y's band; sets mk0 and mk1
    AS-END + >r           ( R: y plus AS-END, as an end is )
    END-MIN negate mk0 !
    mrgn @ 1+
    begin
        dup dup @ + 1+ @  ( band end )
        dup r@ > 0=       \ it ends at y, or above
    while
        AS-END - mk0 !
        dup @ + CELL2 +
    repeat
    AS-END - mk1 !  rdrop
;

: band-mask ( band -- ) \ its crossings, as pixels of mrow
    dup @ 0= mnone !
    dup @ d# 2 = if
        true mone !  dup CELL + @ mx0 !  dup CELL2 + @ mx1 !
    then
    dup 1+ swap @ bounds                            ( end p )
    begin
        2dup xor
    while
        dup @ over 1+ @ mspan
        CELL2 +
    repeat
    2drop
;

: rmask ( y -- ) \ y on the screen
    mrgn @ 0= if drop exit then
    dup row mbase !
    dup mk0 @ < 0=  over mk1 @ <  and if drop exit then
    d# 0 mrow port-stride @ cells-fill
    d# 0 mone !
    mfind band-mask
    mforce @  mone @ 0=  or mmask !
;

: rm ( mask a -- mask' a )
    mmask @ if dup mbase @ - mrow + @ rot and swap then
;

: span-clip ( x n -- x' n' ) \ cut to the row's one run
    over mx0 @ < if + mx0 @ tuck - then
    over + mx1 @ min over -
;

: band-stale ( -- ) \ the band is to be found again
    d# 1 mk0 !  d# 0 mk1 ! ;

\ clip is clip0 cut to the region, if that is a rectangle
nearby
: clip-rect-rgn ( rgn -- ) \ 0 top, 2 x0 x1 bottom, 0 never
    >r
    r@ c# 4 + @ clip @ max clip !
    r@ CELL2 + @ AS-END - clip CELL + @ max clip CELL + !
    r@ c# 5 + @ clip CELL2 + @ min clip CELL2 + !
    r> c# 6 + @ AS-END - clip c# 3 + @ min clip c# 3 + !
;

: clip-by ( rgn -- ) \ the region, in clip or as mrgn
    dup @ d# 8 = if clip-rect-rgn exit then
    dup @ d# 2 = if drop  clip @ clip CELL2 + ! exit then
    mrgn !
;

: reclip ( -- )
    clip0 @ clip !  clip0 CELL + @ clip CELL + !
    clip0 CELL2 + @ clip CELL2 + !
    clip0 c# 3 + @ clip c# 3 + !
    d# 0 mrgn !  d# 1 mk0 !  d# 0 mk1 !  d# 0 mnone !
    d# 0 mone !  d# 0 mmask !  d# 0 mforce !
    clip-rgn @ ?dup if clip-by then
    clip CELL2 + @ clip @ >  clip c# 3 + @ clip CELL + @ >
    and 0= if
        clip @ clip CELL2 + !  clip CELL + @ clip c# 3 + !
    then
;

header rgn-clip! : rgn-clip! ( rgn|0 -- ) clip-rgn !  reclip ;
nearby-end

: under! ( a mask row -- a ) \ the row's pixels the mask says
    >r over @ r> xor and  over xor! ;

\ ---- a row's cells: n pixels from bit b of the cell at a

W32+? [if]
\ n pixels from bit b: the first cell's mask, the whole cells,
\ and the last cell's mask.  A mask of 0 is no cell.
: spans ( b n -- m1 w m0 )
    2dup + PXCELL > 0= if                      \ all in one cell
        leftn swap PIXR  >r d# 0 d# 0 r> exit
    then
    over 0= if
        nip  dup PXMASK and leftn  swap PXSHIFT rshift
        d# 0 exit
    then
;into parts
[then]

\ the same in more than one cell, with a mask for the first
\ cell whatever b is: all of it, if b is 0
: parts ( b n -- m1 w m0 )
    swap >r  r@ + PXCELL in-place -
    dup PXMASK and leftn  swap PXSHIFT rshift  true r> PIXR
;

W32+? [if]
: many-slab ( b n a src -- )
    >r >r  parts  r> swap r@ under!  1+ tuck + swap
    begin 2dup xor while  r@ over !  1+  repeat
    drop swap dup if r@ under! else drop then  drop rdrop ;

\ a row of the pattern
: fast-slab ( b a row n -- )
    swap RAW>SRC >r  swap >r            ( b n ) ( R: src a )
    2dup +  dup PXCELL > 0= if
        drop  in-place leftn swap PIXR
        r> tuck @ r> xor and swap xor!  exit
    then
    dup PXCELL 2* > 0= if
        nip  PXCELL in-place - in-place leftn
        swap true swap PIXR
        r> tuck @ r@ xor and over xor!
        1+ tuck @ r> xor and swap xor!  exit
    then
    drop  r> r> many-slab ;

[else]

\ a row of the pattern
: fast-slab ( b a row n -- )
    swap RAW>SRC >r  swap >r  swap      ( n b ) ( R: src a )
    2dup + PXCELL > 0= if
        swap leftn swap PIXR
        r> tuck @ r> xor and swap xor!  exit
    then
    swap parts  r> swap r@ under!  1+ tuck + swap
    begin 2dup xor while  r@ over !  1+  repeat
    drop swap ?dup if r@ under! then  drop rdrop ;
[then]

: cell-mode ( a mask row -- a ) \ through the mode and region
    >r over rm  r> -rot  'mode @ execute
;

: slow-slab ( b a row n -- ) \ the same, a cell through the mode
    swap >r  swap >r  swap              ( n b ) ( R: row a )
    2dup + PXCELL > 0= if
        swap leftn swap PIXR  r> swap r> cell-mode drop  exit
    then
    swap parts  r> swap r@ cell-mode  1+ tuck + swap
    begin 2dup xor while  d# -1 r@ cell-mode  1+  repeat
    drop swap ?dup if r@ cell-mode then  drop rdrop
;

: rowed ( ds s dd a -- ds s' dd a' ) \ to the next row
    over + >r >r  over +  r> r> ;

W32+? [if]
: move-12 ( ds s dd a end w -- )
    >r  swap  rot >r  2swap  swap >r  -rot  r> r> r>
    d# 1 = if  swap >r >r
        begin
            rot  2dup @ swap !
            r> swap r@ + swap >r  -rot r@ +  2dup =
        until  2drop drop rdrop rdrop exit
    then  swap >r >r
    begin
        rot  2dup @ swap !  2dup 1+ @ swap 1+ !
        r> swap r@ + swap >r  -rot r@ +  2dup =
    until  2drop drop rdrop rdrop ;
[then]

: move-rows ( ds s dd a end w -- )
W32+? [if]
    dup d# 2 > 0= if move-12 exit then
[then]
    swap >r >r
    begin
        3rd over r@ cells-move  rowed
        r> r@ swap >r over =
    until
    2drop 2drop rdrop rdrop ;

: span-rows! ( ds s dd a h w -- )
    >r  swap >r  over *  r> tuck +  r> move-rows ;

: kept-cells ( x0 x1 -- c0 n ) \ the cells those pixels are in
    1- PXSHIFT rshift  swap PXSHIFT rshift  tuck - 1+ ;

meta small-first target

header kept-room
: kept-room ( w h -- n ) \ cells to keep a box w by h
    swap PXMASK + PXSHIFT rshift 1+ * c# 4 + ;

header kept-clear
: kept-clear ( buf -- ) \ nothing kept in buf
    dup 1+ swap ! ;

header keep-on
: keep-on ( buf -- ) \ save cells drawn over into buf
    port-kept ! ;

header keep-off
: keep-off ( -- ) \ stop saving cells drawn over
    d# 0 port-kept ! ;

meta 0 small-page target

SMALL? [if] nearby [then]

header pair-on
: pair-on ( -- ) \ fill polygons two rows at a time
    true port-pair ! ;

header pair-off
: pair-off ( -- ) \ fill polygons one row at a time
    d# 0 port-pair ! ;

SMALL? [if] nearby-end [then]

: one-kept ( end -- start )
    c# 4 - >r
    r@ c# 3 + @  r@ @  port-stride @  r@ 1+ @
    r@ CELL2 + @  r@ c# 3 + @  span-rows!
    r> @ ;

header kept-off
: kept-off ( buf -- ) \ put back what buf kept, last first
    dup @  over 1+
    begin 2dup xor while  swap one-kept swap  repeat
    drop  swap ! ;

: keep-box ( x y n rows -- )
    >r  rot dup >r +  r> swap kept-cells
    >r  swap row +  r> r>
    2dup *  port-kept @ @ + >r
    port-kept @ @ r@ !  dup r@ CELL2 + !
    over r@ c# 3 + !  rot dup r@ 1+ !
    port-stride @ swap  2swap  over
    port-kept @ @ -rot  span-rows!
    r> c# 4 + port-kept @ ! ;

meta small-first target

header fringe-room
: fringe-room ( rows -- n ) \ cells for a fringe of rows
    d# 2 lshift c# 9 + ;

header fringe-use
: fringe-use ( buf -- ) \ resume tracking spans in buf
    port-fringe ! ;

meta 0 small-page target

header fringe-on
: fringe-on ( buf y0 rows -- ) \ track spans on rows from y0
    rot >r  r@ port-fringe !
    d# 0 r@ 3rd fringe-room cells-fill
    2dup or d# 1 and 0=  port-pair @ and
    d# 1 and  dup r@ c# 8 + !  rshift
    swap r@ !  dup r@ 1+ !
    dup r@ c# 4 + !  dup r@ c# 6 + !
    r@ c# 9 +  dup r@ CELL2 + !  over 2* over + r> c# 3 + !
    swap d# 2 lshift  bounds
    begin 2dup xor while  h# 7fff over !  CELL2 +  repeat
    2drop ;

SMALL? [if] nearby [then]

header fringe-off
: fringe-off ( -- ) \ stop tracking spans
    d# 0 port-fringe ! ;

SMALL? [if] nearby-end [then]

: fringe-range ( i0 i1 f -- )
    >r  r@ c# 7 + @ max r@ c# 7 + !
    r@ c# 6 + @ min r> c# 6 + ! ;

: fringe-fp ( x0 x1 fp -- )
    >r  over r@ @ < if over r@ ! then
    r> 1+ >r  r@ @ over < if r> ! drop exit then
    rdrop 2drop ;

: fringe-span ( x0 x1 y -- )
    port-fringe @ >r  r@ @ in-place -  r@ c# 8 + @ rshift
    dup r@ 1+ @ u< 0= if drop 2drop rdrop exit then
    dup dup 1+ r@ fringe-range
    2* r> c# 3 + @ +  fringe-fp ;

: fringe-box ( x y n rows -- )
    rot tuck + >r  >r over + r>
    begin dup r@ xor while  3dup fringe-span  1+  repeat
    drop 2drop rdrop ;

header slab
: slab ( x y n -- )
    port-kept @ if 3dup d# 1 keep-box then
    port-fringe @ if
        3dup swap >r over + r> fringe-span
    then
    >r
    dup d# 7 and pattern @ + @ >r  ( x y ) ( R: n row )
    prow r> r>                     ( b a row n )
    mmask @ 0=  'mode @ ['] m-copy =
    and if fast-slab exit then
    slow-slab
;

nearby
header solid : solid ( on? -- )
    if p-white else p-black then pattern !  copy-mode ;
nearby-end

\ ---- clipping: from here on, coordinates are in the port

nearby
: >screen ( x y -- x' y' ) oy @ + swap ox @ + swap ;

header clip! : clip! ( x y w h -- )
    >r >r >screen
    over d# 0 max clip0 !
    dup d# 0 max clip0 CELL + !
    swap r> + port-w @ min clip0 CELL2 + !
    r> + port-h @ min clip0 c# 3 + !
    reclip
;

header clip-screen! : clip-screen! ( x0 y0 x1 y1 -- )
    clip0 c# 3 + !  clip0 CELL2 + !  clip0 CELL + !  clip0 !
    reclip
;

header noclip : noclip ( -- ) \ the whole bitmap
    d# 0 clip-rgn !
    d# 0 d# 0 port-w @ port-h @ clip-screen!
;

header clip-to : clip-to ( x y w h -- ) \ this and the clip
    >r >r >screen
    over clip0 @ max clip0 !
    dup clip0 CELL + @ max clip0 CELL + !
    swap r> + clip0 CELL2 + @ min clip0 CELL2 + !
    r> + clip0 c# 3 + @ min clip0 c# 3 + !
    reclip
;

header clip-rows : clip-rows ( -- top bottom ) \ in the port
    clip CELL + @ oy @ -  clip c# 3 + @ oy @ - ;

: clip-span ( x n -- x' n' ) \ n' is not positive if none
    over clip @ < if + clip @ tuck - then
    over + clip CELL2 + @ min over -
;
nearby-end

: rgn-slab ( x y n -- ) \ what the region leaves of it
    over rmask
    mnone @ if drop 2drop exit then
    swap >r clip-span  mone @ if span-clip then  r> swap
    dup 0> if slab else drop 2drop then
;

nearby
header pat-hline : pat-hline ( x y n -- )
    >r >screen r>
    over dup clip CELL + @ < swap clip c# 3 + @ < 0= or if
        drop 2drop exit
    then
    mrgn @ if rgn-slab exit then
    swap >r clip-span r> swap
    dup 0> if slab else drop 2drop then
;
nearby-end

\ plain white or black is filled a column of cells at a time
W32+? [if] BANKED? [if] [else]

\ x to n cells, each s past the last.  In the loops x is in N, a
\ in T and s in R, and under s is where the loop ends: the cells
\ over a multiple of four, and then four at a time.

: col-1 ( x a n s -- x a s end )
    dup >r  * over +  r> swap ;

: col-and! ( x a n s -- )
    col-1 >r >r
    begin r> r@ swap >r over xor while  2dup and! r@ +  repeat
    rdrop rdrop 2drop ;

: col-xor! ( x a n s -- )
    col-1 >r >r
    begin r> r@ swap >r over xor while  2dup xor! r@ +  repeat
    rdrop rdrop 2drop ;

: col-ends ( x a n s -- x a end1 end2 s )
    dup >r swap  2dup * >r  ( x a s n ) ( R: s n*s )
    d# 3 and *  over +  over r> +  r>
;

: col-or! ( x a n s -- )
    col-ends swap >r dup >r swap >r >r
    begin r> r@ swap >r over xor while  2dup or! r@ +  repeat
    rdrop rdrop
    r> r@ swap >r over xor if
        begin
            2dup or! r@ +  2dup or! r@ +
            2dup or! r@ +  2dup or! r@ +
            r> r@ swap >r over =
        until
    then
    rdrop rdrop 2drop
;

: col! ( x a n s -- )
    col-ends swap >r dup >r swap >r >r
    begin r> r@ swap >r over xor while  2dup ! r@ +  repeat
    rdrop rdrop
    r> r@ swap >r over xor if
        begin
            2dup ! r@ +  2dup ! r@ +  2dup ! r@ +  2dup ! r@ +
            r> r@ swap >r over =
        until
    then
    rdrop rdrop 2drop
;

: column ( v mask a n s -- )
    \ v's pixels the mask says, as above
    >r >r >r                                ( R: s n a )
    dup invert 0= if drop r> r> r> col! exit then
    over invert 0= if nip r> r> r> col-or! exit then
    dup invert  r> r> r> 3dup >r >r >r  col-and!
    and ?dup if r> r> r> col-or! else rdrop rdrop rdrop then
;

: strip ( a n mask -- a n ) \ a column of the pattern
    >r 2dup  pattern @ @ RAW>SRC  r> 2swap
    port-stride @ column
;

: row-cells ( a rows w -- ) \ w whole cells of each row
    -rot port-stride @ >r  r@ * over +  r> swap >r >r
    pattern @ @ RAW>SRC -rot        ( v w a ) ( R: end stride )
    begin
        3dup swap cells-fill  r@ +  r> r@ swap >r over =
    until
    2drop drop rdrop rdrop
;

\ along the rows or down the columns, whichever takes fewer
\ cycles
: whole-cells ( a rows w -- a' rows )
    2dup dup u2/ + < if
        >r  2dup r@ row-cells  swap r> + swap  exit
    then
    negate
    begin
        dup
    while
        >r  d# -1 strip swap 1+ swap  r> 1+
    repeat
    drop
;

: plain-rect ( x y n rows -- ) \ on the screen and clipped
    >r >r prow r> swap >r  ( b n ) ( R: rows a )
    spans r> r> rot        ( m1 w a rows m0 )
    ?dup if strip swap 1+ swap then
    rot whole-cells        ( m1 a rows )
    rot ?dup if strip then
    2drop
;

: plain? ( -- f )
    pattern @ dup p-white = swap p-black = or
    'mode @ ['] m-copy = and
    mmask @ 0= and
;

\ ---- a narrow rectangle in any mode and pattern, down its
\ columns: the rows of the pattern in turn, every eighth row
\ of the bitmap at a time

: col-off! ( v a n s -- ) >r >r >r invert r> r> r> col-and! ;

: 8-mode ( src mask a n -- ) \ n of those rows, through the mode
    port-stride @ d# 3 lshift  >r >r >r     ( src mask )
    'mode @ ['] m-copy = if
        swap RAW>SRC swap  r> r> r> column exit
    then
    and r> r> r>                            ( v a n s )
    'mode @ ['] m-xor = if col-xor! exit then
    'mode @ ['] m-or  =
INK-BLACK? [if] [else] 0= [then]
    if col-or! else col-off! then
;

\ these pixels of a cell of each of the rows, from row y at a
: pat-column ( a y rows mask -- )
    >r rot r> swap 2swap                    ( mask a y rows )
    dup d# 8 min negate
    begin dup while  >r >r >r               ( R: -k rows y )
        2dup  r@ d# 7 and pattern @ + @ -rot
        r> r@ swap 1+ >r                    ( R: -k rows y' )
        d# 7 + d# 3 rshift 8-mode
        port-stride @ +  r> r> 1-
    r> 1+ repeat
    drop 2drop 2drop
;

: pat-strip ( a y rows mask -- a' y rows )
    \ and to the next cell
    >r 3dup r> pat-column  rot 1+ -rot ;

: narrow-rect ( x y n rows -- ) \ clipped, with nothing masked
    >r >r  tuck prow swap r> spans          ( y a m1 w m0 )
    swap r> swap negate >r                  ( R: -w )
    swap >r >r  -rot swap  r> r>            ( m1 a y rows m0 )
    ?dup if pat-strip then
    begin r@ while  d# -1 pat-strip  r> 1+ >r  repeat
    rdrop  >r rot r> swap                   ( a y rows m1 )
    ?dup if pat-column else 2drop drop then
;

: narrow? ( n rows -- f ) \ fewer cycles that way?
    swap PXSHIFT rshift 1+                  ( rows cells )
    'mode @ ['] m-copy = if
        d# 7 * d# 19 +
    else
        d# 3 * d# 8 + d# 28 min
    then >
;

[then] [then]

BANKED? [if]

: rows-fill ( x y n rows -- ) \ on the screen, clipped, unmasked
    port-kept @ if 2over 2over keep-box then
    port-fringe @ if 2over 2over fringe-box then
    >r swap r> over + >r swap
    ( x y n ) ( R: past the last row )
    begin
        over r@ <
    while
        >r 2dup r@ slab
        1+ r>
    repeat
    drop 2drop rdrop
;

[else]

\ ---- along the rows: n pixels from bit b of the cell at a, and
\ from one row to the next a goes on by the stride, which is
\ on R

: row-start ( x y n -- b n y a ) \ first row's cell and bit
    >r tuck prow r> swap >r rot r> ;

: rows-fill ( x y n rows -- ) \ on the screen, clipped, unmasked
    port-kept @ if 2over 2over keep-box then
    port-fringe @ if 2over 2over fringe-box then
W32+? [if]
    plain? if plain-rect exit then
    2dup narrow? if narrow-rect exit then
[then]
    >r row-start  r> port-stride @ >r negate >r
    begin r@ while
        >r 3dup d# 7 and pattern @ + @ swap r@ -rot
        'mode @ ['] m-copy = if fast-slab else slow-slab then
        1+ r> r> r@ rot + swap 1+ >r
    repeat
    rdrop rdrop 2drop 2drop ;

[then]

W32+? [if]

: run-fill ( y rows x n -- ) \ n pixels of a run from x, if any
    dup 0> if  2swap >r swap r>  rows-fill exit  then
    2drop 2drop
;

: runs ( y rows band -- ) \ what the band has of the rows
    -rot >r >r  ( band ) ( R: rows y )
    dup 1+ swap @ bounds
    begin
        2dup xor
    while
        dup @  over 1+ @ over -  clip-span     ( end p x n )
        r> r@ over >r  2swap run-fill
        CELL2 +
    repeat
    2drop rdrop rdrop
;

: bands-fill ( y yend -- ) \ a band of the region at a time
    swap  mrgn @ 1+ >r  ( yend y ) ( R: band )
    begin
        2dup >
    while
        over  r@ dup @ + 1+ @ AS-END -  min  over max
        ( yend y e )
        tuck over -  ( yend e y rows )
        dup 0> if r@ runs else 2drop then
        r> dup @ + CELL2 + >r
    repeat
    2drop rdrop
;

: masked-rect ( x y n yend -- ) \ a rectangle a run of a band
    d# 0 mmask !  band-stale
    clip @ >r  clip CELL2 + @ >r  ( R: clip's left and right )
    >r rot  dup clip !  + clip CELL2 + !  r>  ( y yend )
    bands-fill
    r> clip CELL2 + !  r> clip !
;

[else]

: masked-rect ( x y n yend -- )
    >r  begin over r@ < while
        3dup rgn-slab  swap 1+ swap
    repeat  drop 2drop rdrop ;

[then]

nearby
header pat-rect : pat-rect ( x y w h -- )
    >r >r >screen r> r>
    >r over r> +  clip c# 3 + @ min  >r
    ( x y w ) ( R: past the last row drawn )
    swap  clip CELL + @ max  swap
    >r swap r> clip-span rot swap        ( x' y n' )
    over r@ <  over 0> and  0= if drop 2drop rdrop exit then
    mrgn @ 0= if
        over r> swap - rows-fill exit
    then
    r> masked-rect
;
nearby-end

\ ---- copying

\ a bitmap: its first row, and the cells from a row to the next
header screen create screen 0 , 0 ,  \ the one that is drawn in

header copy-busy create copy-busy 0 ,

header copy-state create copy-state  \ a copy, up to copy-end
create sbm 0 ,      \ the source, and where in it
create mbm 0 ,      \ a mask bitmap, or 0
create ssx 0 ,
create ssy 0 ,
create bdx 0 ,      \ where on the screen
create bdy 0 ,
create bw 0 ,
create bh 0 ,

create boff 0 ,     \ pixels to shift the source left by
create boffr 0 ,    \ and the next cell right by
create bi0 0 ,      \ from a source row's first cell, less one
create bp0 0 ,      \ where what a row's first cell has is
create mp0 0 ,      \ and the mask row's
create baside 0 ,   \ true if a row is copied within itself
create bdirect 0 ,  \ true if rows go straight across
create bpair 0 ,    \ stride to a paired second row, or 0

W32+? [if] W64? [if] [else]
create b2d 0 ,
create b2dr 0 ,
create b2e 0 ,
[then] [then]

create rowbuf  meta disp-stride 4 + cell-bytes * target allot
header copy-end create copy-end

meta 0 small-page 4 big-page target

BANKED? [if] [else]

: cell-mask ( x0 x1 -- mask a )
    over PXSHIFT rshift bi0 @ + >r
    PXMASK and in-place leftn
    swap PXMASK and in-place leftn xor  r> ;

W32+? [if]

: span-cell ( mask a -- )
    bpair @ if
        over over @ bh @ xor and over xor!
        bpair @ +  tuck @ bw @ xor and swap xor!  exit
    then
    tuck @ bh @ xor and swap xor! ;

: span-mid ( a end -- end )
    bpair @ dup if
        over +  3rd bpair @ +
        bw @ >r  begin  r@ over !  1+  2dup = until
        rdrop 2drop
    else  drop  then
    swap  bh @ >r  begin  r@ over !  1+  2dup = until
    nip rdrop ;

W64? [if] [else]

meta
:: PAIR-CELL
    s" over over @ bh @ xor and over xor!" evaluate
    s" bpair @ + tuck @ bw @ xor and swap xor!" evaluate ;
target

: pair-mid ( a end -- end )
    over 1+ over = if
        swap  bh @ over !  bpair @ + bw @ swap !  exit
    then
    over CELL2 + over = if
        swap  bh @ over !  bh @ over 1+ !
        bpair @ +  bw @ over !  bw @ swap 1+ !  exit
    then
    over bpair @ +  over bpair @ +  swap
    bw @ >r  begin  r@ over !  1+  2dup = until
    rdrop 2drop
    swap  bh @ >r  begin  r@ over !  1+  2dup = until
    nip rdrop ;

: pair-slab ( x0 x1 -- )
    2dup xor PXCELL u< if cell-mask PAIR-CELL exit then
    dup PXMASK and in-place leftn >r
    PXSHIFT rshift bi0 @ + >r
    dup PXMASK and in-place leftn invert
    swap PXSHIFT rshift bi0 @ +  dup >r  PAIR-CELL
    r> 1+ r>  2dup xor if pair-mid else nip then
    r> dup if swap PAIR-CELL exit then  2drop ;

[then]

[else]

nearby

: span-cell ( mask a -- )
    over over @ bh @ xor and over xor!
    port-stride @ +  tuck @ bw @ xor and swap xor! ;

nearby-end

: span-mid ( a end -- end )
    swap  bh @ >r
    begin
        r@ over !  bw @ over port-stride @ + !  1+
    2dup = until
    nip rdrop ;

[then]

: span-slab ( x0 x1 -- )
    2dup xor PXCELL u< if cell-mask span-cell exit then
    dup PXMASK and in-place leftn >r
    PXSHIFT rshift bi0 @ + >r
    dup PXMASK and in-place leftn invert
    swap PXSHIFT rshift bi0 @ +  dup >r  span-cell
    r> 1+ r>  2dup xor if span-mid else nip then
    r> dup if swap span-cell exit then  2drop ;

W32+? [if] W64? [if] [else]

: fast-fp-row ( x0 x1 -- )
    bp0 @ dup if
        >r  over r@ @ < if over r@ ! then
        r> 1+ >r  r@ @ over < if dup r> ! else rdrop then
    else  drop  then
    bdy @ d# 7 and rowbuf +  dup @ bh !  1+ @ bw !
    bpair @ if pair-slab exit then
    span-slab ;

: pair-frow ( x0 x1 -- )
    bp0 @ >r
    over r@ @ < if over r@ ! then
    r> 1+ >r  r@ @ over < if dup r> ! else rdrop then
    bdy @ d# 7 and rowbuf +  dup @ bh !  1+ @ bw !
    pair-slab ;

[then] [then]

W64? [if]

: fast-fp-row ( x0 x1 -- )
    bp0 @ >r  over r@ @ < if over r@ ! then
    r> 1+ >r  r@ @ over < if dup r> ! else rdrop then
    bdy @ d# 7 and rowbuf +  dup @ bh !  1+ @ bw !
    span-slab ;

[then]

W32+? [if] [else]

: fast-fp-row ( x0 x1 -- )
    bp0 @ >r  over r@ @ < if over r@ ! then
    r> 1+ >r  r@ @ over < if dup r> ! else rdrop then
    bdy @ d# 7 and rowbuf +  dup @ bh !  1+ @ bw !
    span-slab ;

[then]
[then]

meta small-first 4 big-page target

: fringe-cut1 ( x0 x1 y -- )
    >r  over -  swap ox @ -  r> oy @ -  rot pat-hline ;

: fringe-cut ( x0 x1 y2 -- )
    >r  2dup < 0= if 2drop rdrop exit then
    r@ d# 1 and if
        2dup  r@ u2/ fringe-cut1  r> u2/ 1+ fringe-cut1  exit
    then
    r> u2/ fringe-cut1 ;

: old-take ( pold -- ol or )
    >r  r@ @  r@ 1+ @  h# 7fff r@ !  d# 0 r> 1+ ! ;

: fringe-1row ( pold pnew y2 -- )
    >r  swap old-take
    rot  dup 1+ @ dup 0= if
        2drop r> fringe-cut exit
    then
    swap @  >r -rot swap r>
    2dup < if
        3rd min  r@ fringe-cut
        2dup < if  r> fringe-cut exit  then
        2drop rdrop exit
    then
    drop >r  2dup < if
        swap r> max  swap  r> fringe-cut  exit
    then
    2drop rdrop rdrop ;

meta 0 small-page 4 big-page target

BANKED? [if] [else]

: full-fringe? ( f -- f ok? )
    mrgn @  port-kept @ or  copy-busy @ or
    clip @ or  clip CELL2 + @ port-w @ xor or
W32+? [if] [else]
    over c# 8 + @ 0= or
[then]
    over @ clip CELL + @ < or if false exit then
    dup @  over 1+ @ 3rd c# 8 + @ lshift  +
    clip c# 3 + @ > 0= ;

W32+? [if]

W64? [if]

: cut-fast ( x0 x1 -- )
    2dup xor PXCELL u<  bh @ invert 0=  and if
        cell-mask
        bpair @ ?dup if >r over over or! r> + then  or!  exit
    then
    span-slab ;

[else]

meta
:: INK-CELL
    s" bpair @ dup if >r over over or! r> + else drop then or!"
    evaluate ;
target

: ink-mid ( a end -- end )
    bpair @ dup if
        over +  3rd bpair @ +
        true >r  begin  r@ over !  1+  2dup = until
        rdrop 2drop
    else  drop  then
    swap  true >r  begin  r@ over !  1+  2dup = until
    nip rdrop ;

: ink-slab ( x0 x1 -- )
    2dup xor PXCELL u< if cell-mask INK-CELL exit then
    dup PXMASK and in-place leftn >r
    PXSHIFT rshift bi0 @ + >r
    dup PXMASK and in-place leftn invert
    swap PXSHIFT rshift bi0 @ +  dup >r  INK-CELL
    r> 1+ r>  2dup xor if ink-mid else nip then
    r> dup if swap INK-CELL exit then  2drop ;

: cut-fast ( x0 x1 -- )
    bh @ invert if span-slab exit then  ink-slab ;

: ink-1row ( -- )
    bp0 @ >r  r@ @  r@ 1+ @  h# 7fff r@ !  d# 0 r> 1+ !
    mp0 @ 1+ @ dup 0= if  drop ink-slab exit  then
    >r  mp0 @ @  swap >r
    over over < if
        r@ min  ink-slab  r> r> swap
    else
        drop  r> swap r> max swap
    then
    2dup < if ink-slab exit then  2drop ;

: ink-fringe-rows ( -- )
    begin bp0 @ r@ xor while
        bp0 @ 1+ @ if ink-1row then
        sbm @ bi0 +!  CELL2 bp0 +!  CELL2 mp0 +!
    repeat
    rdrop  d# 0 bpair !  d# 0 copy-busy ! ;

[then]

[else]

: cut-fast ( x0 x1 -- )
    2dup xor PXCELL u<  baside @ and if
        cell-mask  over over or!  port-stride @ +  or!  exit
    then
    span-slab ;

[then]

: fast-1row ( -- )
    bp0 @ >r  r@ @  r@ 1+ @  h# 7fff r@ !  d# 0 r> 1+ !
    mp0 @ 1+ @ dup 0= if  drop cut-fast exit  then
    >r  mp0 @ @  swap >r
    2dup < if
        r@ min  cut-fast  r> r> swap
    else
        drop  r> swap r> max swap
    then
    2dup < if cut-fast exit then  2drop ;

: fast-fringe-rows ( -- )
    begin bp0 @ r@ xor while
        bp0 @ 1+ @ if fast-1row then
        sbm @ bi0 +!  CELL2 bp0 +!  CELL2 mp0 +!
    repeat
    rdrop
W32+? [if] d# 0 bpair ! [else] d# 0 baside ! [then]
    d# 0 copy-busy ! ;

: fast-fringe ( f -- )
    >r  r@ c# 4 + @  r@ c# 5 + @
    2dup < 0= if 2drop rdrop exit then
    true copy-busy !  pattern @ @ RAW>SRC dup bh ! bw !
W32+? [if]
    r@ c# 8 + @  dup if port-stride @ else d# 0 then  bpair !
    port-stride @ swap lshift sbm !
[else]  bh @ invert 0= baside !  port-stride @ 2* sbm !  [then]
    2* r@ CELL2 + @ +  swap  dup 2*
    dup r@ CELL2 + @ + bp0 !  r@ c# 3 + @ + mp0 !
W32+? [if] r@ c# 8 + @ lshift [else] 2* [then]
    r> @ +  row bi0 !  >r
W32+? [if] W64? [if] [else]
    bh @ invert 0= if ink-fringe-rows exit then
[then] [then]
    fast-fringe-rows ;

[then]

: slow-at ( f i -- f i )
    2dup 2*  over CELL2 + @ over +
    dup 1+ @ 0= if drop 2drop exit then
    -rot  swap c# 3 + @ +
    2over swap >r  r@ c# 8 + @ dup >r lshift
    r> swap  r> @ + 2* +  fringe-1row ;

: slow-fringe ( f -- )
    dup c# 4 + @  over c# 5 + @
    >r  begin dup r@ < while  slow-at 1+  repeat
    rdrop 2drop ;

header fringe-end : fringe-end ( on? -- ) \ erase old fringe
    port-fringe @ ?dup 0= if drop exit then
    d# 0 port-fringe !  pattern @ >r  'mode @ >r  swap solid
    dup >r
BANKED? [if] slow-fringe [else]
    full-fringe? if fast-fringe else slow-fringe then
[then]
    r@ CELL2 + @  r@ c# 3 + @  r@ CELL2 + !  r@ c# 3 + !
    r@ c# 6 + @ r@ c# 4 + !  r@ c# 7 + @ r@ c# 5 + !
    r@ 1+ @ r@ c# 6 + !  d# 0 r@ c# 7 + !
    r> port-fringe !  r> 'mode !  r> pattern ! ;

meta 0 small-page 0 big-page target

: bm-row ( y bm -- a )
    dup @ ?dup if -rot 1+ @ * + else drop row then ;

: src-row ( y -- a ) sbm @ bm-row ;

: row-found ( y -- ) \ a source row, for bp0: it is put aside if
    mbm @ ?dup if
        over swap bm-row ssx @ PXSHIFT rshift + bi0 @ + mp0 !
    then
    src-row ssx @ PXSHIFT rshift +      \ it is written over
    baside @ if
        rowbuf 1+
        ssx @ PXMASK and bw @ + PXMASK + PXSHIFT rshift 1+
        cells-move  rowbuf 1+
    then
    bi0 @ + bp0 !
;

meta
:: SHIFTED ( p -- raw ) \ from the cell at p and the next
    s" dup @ boff @ PIXL swap 1+ @ boffr @ PIXR or" evaluate ;
target

: bsrc ( p -- raw ) boff @ if SHIFTED else @ then ;

: mask-cell ( a mask dist -- a )
    >r  swap rm swap
    over r@ + mp0 @ bp0 @ - + bsrc RAW>SRC and
    over r> + bsrc  under! ;

: copy-cell ( a mask dist -- a ) \ from the cell dist from a
    mbm @ if mask-cell exit then
    >r over r> + bsrc
    mmask @ 0=  'mode @ ['] m-copy =  and if under! exit then
    RAW>SRC cell-mode
;

\ n pixels from bit b of the cell at a, from the cell dist on

: row-out ( b n dist a -- )
    swap >r >r swap                     ( n b ) ( R: dist a )
    2dup + PXCELL > 0= if
        swap leftn swap PIXR  r> swap r> copy-cell drop  exit
    then
    swap parts  r> swap r@ copy-cell  1+ tuck + swap
    begin 2dup xor while  d# -1 r@ copy-cell  1+  repeat
    drop swap ?dup if r@ copy-cell then  drop rdrop
;

: whole-row ( row -- ) \ all of the row that is copied
    bdx @ swap bdy @ + prow        ( b a )
    bw @ swap  bp0 @ over -  swap  ( b n dist a )
    row-out
;

W32+? [if]

: move! ( a mask dist -- a ) \ from the cell dist on from a
    >r over r> + @ under!
;

\ n pixels from bit b of the cell at a, from the cell dist on.
\ The two instructions written by their fields: a + dist to R,
\ then the cell there to the cell at a.

: move-row ( b n dist a -- )
    swap >r >r swap                     ( n b ) ( R: dist a )
    2dup + PXCELL > 0= if
        swap leftn swap PIXR  r> swap r> move! drop  exit
    then
    swap parts  r> swap r@ move!  1+ tuck + swap
    begin 2dup xor while
        over  meta R->IN IN+N ->R d-1 r+1 alu target
        meta R->IN [IN] ->[T] alu target  rdrop  1+
    repeat
    drop swap ?dup if r@ move! then  drop rdrop
;

: row-direct ( row x n -- ) \ n pixels of a row, from x
    >r
    2dup swap bdy @ + prow          ( row x b a ) ( R: n )
    2swap
    ssx @ bdx @ - +  PXSHIFT rshift
    swap ssy @ + src-row +          ( b a from )
    over in-place -  swap  r> -rot  ( b n dist a )
    move-row
;

[then]

: copy-clip ( bitmap sx sy dx dy w h -- ) \ into the record
    bh ! bw ! bdy ! bdx ! ssy ! ssx ! sbm !
    ox @ bdx +!  oy @ bdy +!
    sbm @ @ 0= if ox @ ssx +!  oy @ ssy +! then
    clip @ bdx @ - d# 0 max  dup bdx +!  dup ssx +!
    negate bw +!
    clip CELL + @ bdy @ - d# 0 max  dup bdy +!  dup ssy +!
    negate bh +!
    clip CELL2 + @ bdx @ - bw @ min bw !
    clip c# 3 + @ bdy @ - bh @ min bh !
;

: copy-how ( -- ) \ how the source lies against the screen
    ssx @ PXMASK and  bdx @ PXMASK and -  PXCELL +
    dup PXMASK and  dup boff !  PXCELL swap - boffr !
    PXSHIFT rshift 1- bi0 !
    sbm @ @  dup port-bits @ =  swap 0=  or
    ssy @ bdy @ =  and  baside !
W32+? [if]
    'mode @ ['] m-copy =  mbm @ 0= and
    boff @ 0= and  baside @ 0= and  bdirect !
[then]
;

W32+? [if]
: one-run ( row -- ) \ what the region's one run has of a row
    bdx @ bw @ span-clip           ( row x n )
    dup 0> 0= if 2drop drop exit then
    bdirect @ if row-direct exit then
    >r  ( row x ) ( R: n )
    over ssy @ + row-found
    dup PXSHIFT rshift
    bdx @ PXSHIFT rshift -  bp0 @ +
    >r  swap bdy @ + prow
    ( b a ) ( R: n, where its first comes from )
    r> over -  swap  r> -rot
    row-out
;
[then]

: masked-row ( row -- ) \ under a region that is not a rectangle
    dup bdy @ + rmask
    mnone @ if drop exit then
W32+? [if]
    mone @ if one-run exit then
[then]
    dup ssy @ + row-found  whole-row
;

: copy-row ( row -- )
    mrgn @ if masked-row exit then
    dup ssy @ + row-found  whole-row
;

BANKED? [if] [else] W32+? [if]

: upward? ( -- f ) \ the last row is copied first
    ssy @ bdy @ < ;

: strides ( -- ds dd )
    \ to the source's next row, and to the port's
    sbm @ @ if sbm @ 1+ @ else port-stride @ then
    port-stride @
    upward? if >r negate r> negate then
;

\ The cells c past the first, in the row that is copied first,
\ and where a is after the last row
: cells-at ( c -- ds s dd a end )
    upward? if bh @ 1- else d# 0 then >r
    dup ssx @ PXSHIFT rshift + bi0 @ +
    ssy @ r@ + src-row +
    swap bdx @ PXSHIFT rshift +  bdy @ r> + row +
    >r  strides >r swap r>  r>
    over bh @ * over +
;

W32+? [if]
: mask-moved ( c mask -- )
    >r cells-at r> swap >r >r
    begin
        3rd dup mp0 @ + bsrc RAW>SRC r@ and
        ?dup if swap bsrc under! else drop then
        rowed  r> r@ swap >r over =
    until
    2drop 2drop rdrop rdrop ;

: edge-moved ( c mask -- ) \ those pixels of a cell of each row
    dup 0= if 2drop exit then
    mbm @ if mask-moved exit then
    >r cells-at r> swap >r >r
    begin
        3rd bsrc r@ swap under!
        rowed  r> r@ swap >r over =
    until
    2drop 2drop rdrop rdrop ;

[else]

: edge-moved ( c mask -- ) \ those pixels of a cell of each row
    dup 0= if 2drop exit then
    >r cells-at r> swap >r >r
    begin
        3rd  mbm @ if
            dup mp0 @ + bsrc RAW>SRC r@ and
            ?dup if swap bsrc under! else drop then
        else
            bsrc r@ swap under!
        then
        rowed  r> r@ swap >r over =
    until
    2drop 2drop rdrop rdrop ;
[then]

: cells-moved ( c w -- ) \ w whole cells of each row
    dup 0= if 2drop exit then
    boff @ 0=  mbm @ 0=  and if
        >r cells-at r> move-rows exit
    then
    bounds
    begin 2dup xor while  dup true edge-moved  1+  repeat
    2drop
;

\ Straight across, with nothing masked: the first cells of the
\ rows, the whole ones and the last.  A copy to the right, which
\ may be over itself, starts with the last.
: direct-rows ( -- )
    bdx @ PXMASK and bw @ spans
    dup >r  0<> d# 1 and swap  ( m1 b w ) ( R: m0 )
    ssx @ bdx @ < if
        2dup + >r rot r> swap edge-moved  cells-moved
        d# 0 r> edge-moved  exit
    then
    d# 0 r> edge-moved
    2dup cells-moved  + swap edge-moved
;

: same-stride? ( -- f )
    mbm @ 1+ @
    sbm @ @ if sbm @ 1+ @ else port-stride @ then  = ;

: can-direct? ( -- f )
    mrgn @ 0=  'mode @ ['] m-copy =  and
    dup 0= if exit then  drop
    sbm @ @ dup 0= swap port-bits @ = or if bdirect @ exit then
    mbm @ 0= if true exit then
    d# 0 mbm @ bm-row  d# 0 src-row  -  mp0 !
    same-stride? ;

[then] [then]

: (copy-bits) ( bitmap sx sy dx dy w h -- )
    copy-clip
    bw @ 0>  bh @ 0>  and 0= if exit then
    port-kept @ if bdx @ bdy @ bw @ bh @ keep-box then
    mrgn @ 0=  port-fringe @ 0<> and  mbm @ 0= and if
        bdx @ bdy @ bw @ bh @ fringe-box
    then
    copy-how
BANKED? [if] [else] W32+? [if]
    can-direct? if direct-rows exit then
[then] [then]
;into copy-rows

: copy-rows ( -- )
W32+? [if] [else]
    mrgn @ if true mforce !  band-stale then
[then]
    bh @ negate
    begin dup while
        dup bh @ +  \ from the bottom up if they move down
        ssy @ bdy @ < if bh @ 1- swap - then       ( count row )
        copy-row  1+
    repeat  drop
W32+? [if] [else]
    mforce @ if d# 0 mforce !  band-stale then
[then] ;

: (copy-mask) ( bitmap sx sy dx dy w h mask -- )
    mbm !  (copy-bits) ;

\ a rectangle of a bitmap drawn where a mask's pixels are black
header mask-bits
: mask-bits ( bitmap sx sy dx dy w h mask -- )
    copy-busy @ if
        dp @ >r
        copy-end copy-state - borrow >r
        copy-state r@ copy-end copy-state - cells-move
        (copy-mask)
        r> copy-state copy-end copy-state - cells-move
        r> dp !
        exit
    then
    true copy-busy !  (copy-mask)  d# 0 copy-busy !
;

\ a rectangle of a bitmap to the one drawn in, in the mode
header copy-bits : copy-bits ( bitmap sx sy dx dy w h -- )
    d# 0 mask-bits ;

: screen-rect ( x y w h -- x0 y0 x1 y1 ) \ cut to the bitmap
    >r >r >screen  over r> +  over r> +  ( X0 Y0 X1 Y1 )
    port-h @ min >r  port-w @ min >r
    d# 0 max swap d# 0 max swap          ( x0 y0 ) ( R: Y1 X1 )
    over r> max  over r> max
;

: rect-span? ( x y w h -- x0 x1 y0 h ok? )
    screen-rect  rot tuck -
    dup d# 1 < >r  2swap 2dup < 0=
    r> or 0= >r  2swap  r> ;

: bm-span ( bm x0 x1 y0 h -- ds s dd a h n )
    >r >r  kept-cells  r> swap >r  row +
    port-stride @ swap  rot dup 1+ @ swap @
    r> r> swap ;

\ the whole cells under the rectangle, into the bitmap
header keep-bits : keep-bits ( bitmap x y w h -- )
    rect-span? 0= if 2drop 2drop drop exit then
    bm-span span-rows! ;

meta 0 small-page 4 big-page target

BANKED? [if]

: poly-fast? ( first last y0 y1 -- f ) 2drop 2drop false ;
: set-fp1 ( x0 dx d skip cy -- cy ) >r 2drop 2drop r> ;
: set-fp2 ( x0 dx d skip cy -- cy ) >r 2drop 2drop r> ;
: fp-band ( y yend -- ) 2drop ;

[else]

W32+? [if]
: copy-span? ( -- f )
    mrgn @ 0=  'mode @ ['] m-copy =  and  port-kept @ 0=  and ;
[then]

: pat-prep ( -- )
INK-BLACK? [if]
    pattern @ rowbuf d# 8 cells-move
[else]
    pattern @  d# 0
    begin dup d# 8 xor while
        2dup + @ RAW>SRC  over rowbuf + !  1+
    repeat  2drop
[then]
    rowbuf @  rowbuf d# 8 + ! ;

meta
:: FSHIFT
    cell-bits #64 = if #44 else
    cell-bits #32 = if #8 else #5 then then literal ;
:: FMID
    cell-bits #32 = if #127 else #15 then literal ;
:: XMAX
    cell-bits #64 = if $10000 else
    cell-bits #32 = if $4000 else #1023 then then literal ;
target

meta small-first 4 big-page target

: poly-fringe? ( sy0 sy1 -- f )
    port-fringe @ ?dup 0= if 2drop true exit then
    >r
W32+? [if]
    port-pair @ 0<> d# 1 and  r@ c# 8 + @  xor if
        2drop rdrop false exit
    then
[else]
    r@ c# 8 + @ 0= if 2drop rdrop false exit then
[then]
    swap r@ @ < if drop rdrop false exit then
    r@ @ -  r@ c# 8 + @ rshift  r> 1+ @ > 0= ;

meta 0 small-page 4 big-page target

: poly-x? ( first last -- f )
    CELL2 + swap
    begin 2dup xor while
        dup @ ox @ +  dup clip @ <  swap clip CELL2 + @ >  or
        if 2drop false exit then
        CELL2 +
    repeat  2drop true ;

: poly-fast? ( first last y0 y1 -- f )
    mrgn @  port-kept @ or  copy-busy @ or
    'mode @ ['] m-copy xor  or
W32+? [if] [else]
    port-pair @ 0=  or
[then]
    clip @ 0<  or  clip CELL2 + @ XMAX < 0=  or if
        2drop 2drop false exit
    then
    oy @ +  swap oy @ +  swap
W32+? [if] port-pair @ if [then]
    2dup or d# 1 and if 2drop 2drop false exit then
W32+? [if] then [then]
    poly-fringe? 0= if 2drop false exit then
    poly-x? dup if pat-prep then ;

: band-fringe-init ( sy syend -- )
    port-fringe @ ?dup 0= if  2drop
W32+? [if] W64? [if]  rowbuf c# 9 + bp0 !  d# 0 sbm !
[else]  d# 0 bp0 !  [then]
[else]  rowbuf c# 9 + bp0 !  d# 0 sbm !  [then]
        exit  then
    >r  r@ @ -  swap r@ @ -  swap
W32+? [if]
    r@ c# 8 + @ if  u2/ swap u2/ swap  then
W64? [if]  CELL2 sbm !  [then]
[else]
    u2/ swap u2/ swap  CELL2 sbm !
[then]
    over 2* r@ c# 3 + @ + bp0 !  r> fringe-range ;

W64? [if]

: norm14 ( d -- dp s )
    d# 0
    over d# 128 < if d# 8 +  swap d# 8 lshift swap then
    over d# 2048 < if d# 4 +  swap d# 4 lshift swap then
    over d# 8192 < if d# 2 +  swap d# 2 lshift swap then
    over d# 16384 < if 1+  swap 2* swap then ;

: nr30 ( dp x -- dp x' )
    2dup *  h# 80000000 swap in-place -  *  d# 30 rshift ;

: recip44 ( d -- q )
    dup d# 1 = if  drop d# 1 d# 44 lshift exit  then
    dup >r  norm14 >r
    d# 94906 over 2* in-place -
    nr30 nr30 nr30
    2dup *  h# 80000000 swap in-place -  *  d# 16 rshift
    nip  r> lshift
    d# 1 d# 44 lshift  over r@ *  in-place -
    over d# 15 rshift  *  d# 29 rshift  +
    dup r> *  d# 1 d# 44 lshift  < if 1+ then ;

: edge-fp ( x0 dx d skip -- step acc )
    2* 1+  3rd *
    over d# 15 lshift +  over + 1-  u2/
    >r  recip44
    tuck *  swap r> *
    rot ox @ + h# -4000 + d# 44 lshift + ;

[else]

: fdiv ( u d -- q )
    2dup u< if 2drop d# 0 exit then
    d# 1 >r
    begin over d# 4 rshift over u< 0= while
        d# 4 lshift  r> d# 4 lshift >r
    repeat
    begin over u2/ over u< 0= while 2*  r> 2* >r repeat
    d# 0
    begin
        >r  2dup u< 0= if
            tuck in-place - swap  r> r@ + >r
        then
        u2/  r>  r> u2/ dup >r  0=
    until  rdrop nip nip ;

: edge-fp ( x0 dx d skip -- step acc )
W32+? [if] [else] u2/ swap u2/ swap [then]
    >r  over 0< >r  swap abs FSHIFT lshift  swap fdiv
    r> if negate then  dup r> *  over 2/ +  FMID +
    rot ox @ + FSHIFT lshift + ;

[then]

W32+? [if]
: prep-fp ( x0 dx d skip -- step acc )
    port-pair @ if u2/ swap u2/ swap then  edge-fp ;
[then]

meta small-first 4 big-page target

: set-fp1 ( x0 dx d skip cy -- cy )
    >r W32+? [if] prep-fp [else] edge-fp [then]
    bdx !  ssy !  r> ;

: set-fp2 ( x0 dx d skip cy -- cy )
    >r W32+? [if] prep-fp [else] edge-fp [then]
    boffr !  boff !  r> ;

meta 0 small-page 4 big-page target

W64? [if]

: fp-band ( y yend -- )
    oy @ +  swap oy @ +  swap  2dup < 0= if 2drop exit then
    true copy-busy !  2dup band-fringe-init  >r  dup bdy !
    row bi0 !  port-pair @ if  port-stride @ dup bpair ! 2* d# 2
    else  d# 0 bpair !  port-stride @ d# 1  then  mp0 ! ssx !
    bdx @  boffr @
    begin
        over FSHIFT rshift  over FSHIFT rshift
        2dup < if fast-fp-row else
            swap 2dup < if fast-fp-row else 2drop then
        then
        ssx @ bi0 +!  sbm @ bp0 +!  boff @ +  swap ssy @ + swap
        bdy @ mp0 @ + dup bdy !  r@ =
    until  boffr ! bdx ! rdrop  d# 0 bpair ! d# 0 copy-busy ! ;

[else] W32+? [if]

: pair-band ( sy syend -- )
    >r  dup bdy !  row bi0 !
    bp0 @ if CELL2 else rowbuf c# 9 + bp0 ! d# 0 then sbm !
    port-stride @ dup bpair ! 2* ssx !  bdx @  boffr @
    begin
        over FSHIFT rshift  over FSHIFT rshift
        2dup < if pair-frow else
            swap 2dup < if pair-frow else 2drop then
        then
        ssx @ bi0 +!  sbm @ bp0 +!
        boff @ +  swap ssy @ + swap
        bdy @ d# 2 + dup bdy !  r@ =
    until  boffr !  bdx !  rdrop
    d# 0 bpair !  d# 0 copy-busy ! ;

: 1row-band ( sy syend -- )
    >r  dup bdy !  row bi0 !  bp0 @ 0<> CELL2 and sbm !
    d# 0 bpair !  port-stride @ ssx !  bdx @  boffr @
    begin
        over FSHIFT rshift  over FSHIFT rshift
        2dup < if fast-fp-row else
            swap 2dup < if fast-fp-row else 2drop then
        then
        ssx @ bi0 +!  sbm @ bp0 +!
        boff @ +  swap ssy @ + swap
        bdy @ 1+ dup bdy !  r@ =
    until  boffr !  bdx !  rdrop  d# 0 copy-busy ! ;

: fp-band ( y yend -- )
    oy @ +  swap oy @ +  swap  2dup < 0= if 2drop exit then
    true copy-busy !  2dup band-fringe-init
    port-pair @ 0= if 1row-band exit then
    pair-band ;

[else]

: fp-band ( y yend -- )
    oy @ +  swap oy @ +  swap  2dup < 0= if 2drop exit then
    true copy-busy !  2dup band-fringe-init
    >r  dup bdy !  row bi0 !
    port-stride @ 2* ssx !  bdx @  boffr @
    begin
        over FSHIFT rshift  over FSHIFT rshift
        2dup < if fast-fp-row else
            swap 2dup < if fast-fp-row else 2drop then
        then
        ssx @ bi0 +!  sbm @ bp0 +!
        boff @ +  swap ssy @ + swap
        bdy @ d# 2 + dup bdy !  r@ =
    until  boffr !  bdx !  rdrop  d# 0 copy-busy ! ;

[then] [then]

W32+? [if] W64? [if] [else]

: set-b1 ( d dr e dq x cy -- cy )
    >r  ox @ + bdx !  ssy !  ssx !  negate mbm !  sbm !  r> ;

: set-b2 ( d dr e dq x cy -- cy )
    >r ox @ + boffr ! boff ! b2e ! negate b2dr ! b2d ! r> ;

: step-b1 ( -- x1 )
    bdx @  ssy @
    ssx @ mbm @ +  dup 0< if  sbm @ +  swap 1+ swap  then
    ssx !  bdx +! ;

: step-b2 ( -- x2 )
    boffr @  boff @
    b2e @ b2dr @ +  dup 0< if  b2d @ +  swap 1+ swap  then
    b2e !  boffr +! ;

: b32-band ( y yend -- )
    oy @ +  swap oy @ +  swap  2dup < 0= if 2drop exit then
    true copy-busy !  d# 0 bpair !  2dup band-fringe-init
    swap  dup bdy !  row bi0 !  bp0 @ 0<> CELL2 and >r
    begin
        step-b1 step-b2  2dup > if swap then
        2dup xor if fast-fp-row else 2drop then
        port-stride @ bi0 +!  r@ bp0 +!
        bdy @ 1+ dup bdy !  over =
    until  drop rdrop  d# 0 copy-busy ! ;

[then] [then]
[then]

meta 0 small-page 0 big-page target

W32+? [if]

BANKED? [if]
: copy-span? ( -- f ) false ;
[then]

: put-fast? ( x0 x1 y0 h -- x0 x1 y0 h f )
    copy-span? 0= if false exit then
    over clip CELL + @ -
    >r  2dup + clip c# 3 + @ swap -  r> or >r
    2swap  over PXMASK invert and clip @ -
    over PXMASK + PXMASK invert and
    clip CELL2 + @ swap -  or
    >r 2swap r> r> or 0< 0= ;

header put-bits : put-bits ( bitmap x y w h -- ) \ and back
    rect-span? 0= if 2drop 2drop drop exit then
    put-fast? if
        bm-span >r >r 2swap r> r> span-rows! exit
    then
    >r  -rot over - >r
    swap oy @ -  swap dup PXMASK and  swap ox @ -
    rot  >r >r d# 0 r> r>  r> r>  copy-bits ;

[else]

header put-bits : put-bits ( bitmap x y w h -- ) \ and back
    rect-span? 0= if 2drop 2drop drop exit then
    >r  -rot over - >r
    swap oy @ -  swap dup PXMASK and  swap ox @ -
    rot  >r >r d# 0 r> r>  r> r>  copy-bits ;

[then]

\ eight pixels b into a cell: what it has, and what the next has
nearby
: over8 ( bits b -- here next )
    >r dup r@ PIXR swap r>  ( here bits b )
    dup PXCELL d# 8 - > if
        PXCELL swap - PIXL
    else
        2drop d# 0
    then
;

header xor8
: xor8 ( bits x y -- ) \ invert the pixels where bits are set
    prow
;into xor8-at
: xor8-at ( bits b a -- ) \ from bit b of the cell at a
    >r  swap EDGE swap over8
    ?dup if r@ 1+ x! then
    r> x!
;
nearby-end

\ ---- the pointer's picture, inverted: its top left is at x y

create arrow  \ twelve rows of eight pixels, a cell each
    $80 pcell, $c0 pcell, $e0 pcell, $f0 pcell, $f8 pcell,
    $fc pcell,
    $fe pcell, $f0 pcell, $d8 pcell, $18 pcell, $0c pcell,
    $0c pcell,

header cursor-xor : cursor-xor ( x y -- )
    prow  arrow >r                      ( b a ) ( R: its row )
    begin
        2dup r@ @ -rot xor8-at
        port-stride @ +
        r> 1+ dup >r  arrow d# 12 + =
    until
    2drop rdrop
;

\ ---- text

meta 4 big-page target

\ A font is as ]font lays it (cross.fs).

nearby
: glyph# ( c -- i ) \ the font's first, if it has not c
    font @ CELL + @ in-place -
    dup font @ CELL2 + @ u< 0= if drop d# 0 then
;

\ a glyph's lane: its width in the low five bits, then its first
\ row with black, then the row after its last
: ginfo ( i -- x )
W32+? [if]
    dup LANESHIFT rshift font @ c# 4 + @ + 1+ @
    swap LANES 1- and d# 4 lshift rshift  h# ffff and
[else]
    font @ c# 4 + @ + 1+ @
[then]
;
nearby-end

\ Text is in cells (chars.fs).

nearby
header chars-width : chars-width ( a i u -- n ) \ in pixels
    rot >r                            ( i u ) ( R: a )
    d# 3 lshift swap d# 3 lshift swap
    d# 0 -rot bounds                  ( n end bit )
    begin
        2dup xor
    while
        r@ over char@ glyph# ginfo h# 1f and  ( n end bit w )
        >r rot r> + -rot
        d# 8 +
    repeat
    2drop
    r> drop
;

: char-width ( c -- n ) glyph# ginfo h# 1f and ;
nearby-end

$20 constant MAX-ROWS    \ the highest a font may be
$80 constant MAX-GLYPHS  \ the most that one call will draw

header text-busy create text-busy 0 ,

header text-state create text-state  \ a string, up to text-end
create ta 0 ,      \ the text: a cell,
create tf 0 ,      \ which character from there is its first,
create tu 0 ,      \ and how many there are
create tx 0 ,      \ where the first glyph drawn goes
create ty 0 ,
create pen 0 ,     \ where the next glyph goes
create tr 0 ,      \ the row being drawn
create styled 0 ,  \ true if the rows need more than copying
create tkeep 0 ,   \ the pixels that stay, of the cells stored
create tn 0 ,      \ how many rows are drawn
create tend 0 ,    \ the end of those cells of tband
create gd 0 ,      \ from a cell of tband to the glyph's row
create tk 0 ,      \ pixels of a glyph's left that are left out
create tq 0 ,      \ where its rows that are drawn start
create tcm 0 ,     \ the pixels drawn, of the cells being stored

create tor 0 ,     \ true if the text only adds its black
create hi 0 ,      \ how far across the cell they reach
create cx 0 ,      \ where on the screen the cell starts
create vx0 0 ,     \ the pixels of the row drawn: from here
create vx1 0 ,     \ to here
create r0 0 ,      \ and the rows of the glyphs: from this
create r1 0 ,      \ to this

create gn 0 ,      \ how many glyphs will be seen
create gw 0 ,      \ how wide the one in hand is,
create ga 0 ,      \ where its rows are,
create frows 0 ,   \ where the rows of the font's glyphs start,
create gcpg 0 ,    \ and how many cells a glyph's are

W32+? [if]
create m0x 0 ,     \ the cell the drawing starts in,
create m0 0 ,      \ and the pixels of it that are drawn
create m1x 0 ,     \ the cell it ends in,
create m1 0 ,      \ and its
create gx 0 ,      \ its lane (gspan),
create ra 0 ,      \ and which of them are drawn: from this
create rb 0 ,      \ to this
create lsb 0 ,     \ a lane of the font's: its bits as a shift,
create lb 0 ,      \ its bits,
create lm 0 ,      \ the lowest lane of a cell,
create lone 0 ,    \ and 1 in each lane of a cell

create rsh 0 ,     \ the rows in a cell, as a shift,
create rless 0 ,   \ and one less than how many they are
create 'lanes 0 ,  \ what is done with a cell of a glyph's rows
create gm 0 ,      \ the glyph's width at the left of each lane,
create gm1 0 ,     \ and a pixel less
create tclip 0 ,   \ true if the font's last rows are not drawn
create ttrim 0 ,   \ true if the clip was trimmed to one run
create tcx0 0 ,    \ and what its sides were
create tcx1 0 ,
[then]
\ a cell of the screen for each row, a glyph's rows styled, and
\ a cell for each glyph that will be seen
create tband  meta $20 cell-bytes * target allot
create tsty   meta $20 cell-bytes * target allot
create gbuf   meta $80 cell-bytes * target allot
header text-end create text-end

\ a glyph noted, and gw set: its number << 16 | its lane; or
\ where a cell is 16 bits, its width << 8 | its number
: gnote ( c -- g )
    glyph# dup ginfo
W32+? [if]
    dup h# 1f and gw !  swap d# 16 lshift or
[else]
    h# 1f and dup gw !  d# 8 lshift or
[then]
;

: glyphs ( -- ) \ notes each glyph that will be seen
    d# 0 gn !  tx @ pen !  ta @ >r
    tf @ d# 3 lshift  tu @ d# 3 lshift  bounds  ( end bit )
    begin 2dup xor  pen @ clip CELL2 + @ <  and while
        dup PXSHIFT rshift r@ + @  over PXMASK and rshift
        h# ff and  gnote  pen @ gw @ +      ( end bit g x' )
        dup clip @ >  pen @ 0< 0= and  gn @ MAX-GLYPHS < and
        if
            gn @ 0= if pen @ tx ! then
            over gbuf gn @ + !  d# 1 gn +!  dup vx1 !
        then
        pen !  drop d# 8 +
    repeat
    2drop rdrop
;

: font-rows ( -- ) \ what the port's font says of its rows
    font @ CELL2 + @ LANES 1- + LANESHIFT rshift
    font @ c# 4 + @ + 1+ frows !
    font @ c# 3 + @  dup h# ff and gcpg !
W32+? [if]
    d# 8 rshift lsb !
    d# 1 lsb @ lshift  dup lb !  d# 1 swap lshift 1- lm !
    PXSHIFT lsb @ in-place - dup rsh !
    d# 1 swap lshift 1- rless !
    font @ c# 4 + @ @ lone !
[else]
    drop
[then]
;

: gset ( g -- ) \ the glyph in hand, from what was noted
W32+? [if]
    dup h# ffff and  dup gx !  h# 1f and gw !  d# 16 rshift
[else]
    dup d# 8 rshift gw !  h# ff and
[then]
    gcpg @ * frows @ + ga !
;

W32+? [if]
: gspan ( -- ) \ which of its rows with black are drawn
    gx @ d# 5 rshift  dup h# 1f and r0 @ max ra !
    d# 5 rshift r1 @ min rb !
;
[then]

: endmask ( x -- mask ) \ what is drawn of the cell from x
    vx1 @ over - d# 0 max PXCELL min leftn
    vx0 @ rot - d# 0 max PXCELL min leftn invert and
;

: colmask ( -- mask ) \ what is drawn of the cell at cx
    cx @ vx0 @ < 0=  cx @ PXCELL + vx1 @ > 0=
    and if d# -1 exit then
W32+? [if]
    cx @ m0x @ = if m0 @ exit then
    cx @ m1x @ = if m1 @ exit then
[then]
    cx @ endmask
;

\ The cells gathered replace what is there, or their black is
\ added to it.

: rows-masked ( -- ) \ through the region, a row at a time
    d# 0
    begin dup tn @ < while
        dup r0 @ + ty @ +  dup rmask  mnone @ if drop else
            row cx @ PXSHIFT rshift +  tcm @ swap rm
            >r  over tband + @ over and
            ( i mask bits ) ( R: a )
            swap tor @ if drop d# 0 then  r> seg!
        then
        d# 0 over tband + !  1+
    repeat  drop
;

BANKED? [if] [else] W32+? [if]
: rows-plain ( -- ) \ with nothing to mask
    port-stride @ >r
    r0 @ ty @ + row  cx @ PXSHIFT rshift + >r
    tend @ tband                     ( end t ) ( R: stride a )
    begin
        r@ @ tkeep @ and  over @ tcm @ and or
        r> tuck !  r@ + >r  false over !
        1+ 2dup =
    until
    2drop rdrop rdrop
;
[then] [then]

: tflush ( -- ) \ store the cells gathered; start on the next
    colmask tcm !
BANKED? [if]
    rows-masked
[else] W32+? [if]
    tor @ tcm @ invert or tkeep !
    mrgn @ 0=  ttrim @ or  if rows-plain else rows-masked then
[else]
    rows-masked
[then] [then]
    cx @ PXCELL + cx !  d# 0 hi !
;

\ ---- a glyph's rows, into the cells being gathered

W32+? [if]

meta
\ the lowest lane of a cell, as a row at the left of a cell; and
\ n pixels at the left of every lane
:: LANE
    disp-left-low if s" lm @ and"
    else s" PXCELL lb @ - lshift" then evaluate ;
:: LANE-LEFT
    disp-left-low if s" leftn lone @ *"
    else s" leftn PXCELL lb @ - rshift lone @ *" then
    evaluate ;
target

\ the rows in c, the first lowest, hi pixels along, to t on
: +lanes ( c t -- )
    >r
    begin dup while
        dup LANE hi @ PIXR r@ or!
        r> 1+ >r  lb @ rshift
    repeat
    drop rdrop
;

: -lanes ( c t -- ) \ the same rows, less their first tk pixels
    >r
    begin dup while
        dup LANE tk @ PIXL r@ or!
        r> 1+ >r  lb @ rshift
    repeat
    drop rdrop
;

: style-cell ( p -- c ) \ a cell of the glyph's rows, styled
    dup @ swap ga @ in-place -              ( c k )
    d# 8 rsh @ rshift <  italic @ and
    if gm1 @ and d# 1 PIXR then
    bold @ if dup gm1 @ and d# 1 PIXR or then
    inverse @ if gm @ xor then
INK-BLACK? [if] [else]
    gm @ xor
[then]
;

: gcell ( p -- c ) styled @ if style-cell exit then @ ;

\ the glyph's rows from ra up to rb, a cell of them at a time,
\ to the word in 'lanes ( c t -- ).  Row r is lane r and rless
\ of cell r >> rsh: with lanes of 8 bits in a cell of 64, row
\ 11 is lane 3 of the second cell.  The first cell is shifted
\ down so that ra's lane is its lowest.
: glyph-band ( -- )
    ra @ rb @ < 0= if exit then
    ra @ rsh @ rshift ga @ +                        ( p )
    dup gcell  ra @ rless @ and lsb @ lshift rshift
    ra @ r0 @ in-place - tband +  'lanes @ execute
    ra @ rless @ or 1+                              ( p row )
;into band-rest

: band-rest ( p row -- ) \ the cells after the first
    begin dup rb @ < while
        swap 1+ swap
        over gcell  over r0 @ in-place - tband +
        'lanes @ execute
        rless @ + 1+
    repeat
    2drop
;

: band+ ( -- ) \ the glyph's rows into the cells, hi along
    styled @ if
        r0 @ ra !  r1 @ rb !
        gw @ LANE-LEFT gm !  gw @ 1- d# 0 max LANE-LEFT gm1 !
    else
        gspan
    then
    ['] +lanes 'lanes !  glyph-band
;

\ the glyph's rows less their first n pixels start the cells
: band> ( n -- ) tk !  ['] -lanes 'lanes !  glyph-band ;

[else]

: style ( pixels n -- pixels' n ) \ a row of a glyph, styled
    >r
    italic @ if tr @ d# 8 < if d# 1 PIXR then then
    bold @ if dup d# 1 PIXR or then
    r@ leftn and
    inverse @ if r@ leftn xor then
INK-BLACK? [if] [else]
    r@ leftn xor
[then]
    r>
;

: +rows ( -- ) \ the glyph's rows into the cells, hi along
    tend @ tband
    begin
        2dup xor
    while
        dup gd @ + @ hi @ PIXR over or!
        1+
    repeat
    2drop
;

: srows ( rows -- rows' ) \ those drawn, styled, in tsty
    r0 @ + tq !
    d# 0
    begin
        dup tn @ <
    while
        dup r0 @ + tr !
        tq @ over + @ gw @ style drop  over tsty + !
        1+
    repeat
    drop
    tsty r0 @ -
;

: band+ ( -- )
    ga @  styled @ if srows then
    r0 @ + tband in-place - gd !  +rows
;

\ the glyph's rows less their first n pixels start the cells
: band> ( n -- )
    tk !
    tend @ tband
    begin
        2dup xor
    while
        dup gd @ + @ tk @ PIXL over !
        1+
    repeat
    2drop
;

[then]

\ ---- text that only adds its black, with nothing to mask:
\ straight to the screen

INK-BLACK? [if] BANKED? [if] [else] W32+? [if]

\ the rows in c, the first lowest, hi pixels along, to the cell
\ at dst and those below it
: or-plain ( c dst -- )
    port-stride @ >r >r
    begin dup while
        dup LANE hi @ PIXR r@ or!
        r> r@ + >r  lb @ rshift
    repeat
    drop rdrop rdrop
;

: or-right ( c dst -- ) \ the same, only the pixels of tcm
    port-stride @ >r >r
    begin dup while
        dup LANE hi @ PIXR tcm @ and r@ or!
        r> r@ + >r  lb @ rshift
    repeat
    drop rdrop rdrop
;

: or-left ( c dst -- ) \ what runs over into the next cell
    port-stride @ >r >r
    begin dup while
        dup LANE tk @ PIXL tcm @ and r@ or!
        r> r@ + >r  lb @ rshift
    repeat
    drop rdrop rdrop
;

\ c, whose first row is `row`, without its rows from rb on
: lanes-cut ( c row -- c' )
    tclip @ 0= if drop exit then
    rb @ swap in-place -  dup rless @ > if drop exit then
    lsb @ lshift d# 1 swap lshift 1- and
;

\ the glyph's rows from ra up to rb, a cell of them at a time,
\ to the word in 'lanes ( c dst -- )
: glyph-screen ( dst -- )
    ra @ rsh @ rshift ga @ + swap          ( p dst )
    over @  ra @ rless @ and lsb @ lshift rshift
    ra @ lanes-cut  over 'lanes @ execute  ( p dst )
    rless @ 1+ ra @ rless @ and in-place -  port-stride @ * +
    ra @ rless @ or 1+                     ( p dst row )
;into screen-rest

: screen-rest ( p dst row -- ) \ the cells after the first
    begin dup rb @ < while
        >r  swap 1+ swap                   ( p dst )
        over @ r@ lanes-cut  over 'lanes @ execute
        rless @ 1+ port-stride @ * +
        r> rless @ + 1+
    repeat
    drop 2drop
;

: glyph-over ( dst -- ) \ what runs over into the next cell
    hi @ gw @ + PXCELL > if
        PXCELL hi @ - tk !
        cx @ PXCELL + cx !
        colmask ?dup if
            tcm !  ['] or-left 'lanes !  1+ glyph-screen exit
        then
    then
    drop
;

: glyph-or ( g -- ) \ a glyph's rows that are drawn, at pen
    gset gspan
    ra @ rb @ < 0= if exit then
    PXMASK dup invert  pen @ and cx !  pen @ and hi !
    ra @ ty @ + row  pen @ PXSHIFT rshift +         ( dst )
    colmask dup 1+ if
        ?dup if
            tcm !  ['] or-right 'lanes !  dup glyph-screen
        then
    else
        drop  ['] or-plain 'lanes !  dup glyph-screen
    then
    glyph-over
;

: text-fast ( -- ) \ every glyph that will be seen
    tx @ pen !
    gbuf gn @ bounds
    begin
        2dup xor
    while
        dup @ glyph-or
        gw @ pen +!
        1+
    repeat
    2drop
;

[then] [then] [then]

: text-span ( -- ) \ the pixels drawn, and the cells they end in
    tx @ clip @ max vx0 !
    vx1 @ clip CELL2 + @ min vx1 !
W32+? [if]
    vx0 @ PXMASK invert and  dup m0x !  endmask m0 !
    vx1 @ 1- PXMASK invert and  dup m1x !  endmask m1 !
[then]
;

: text-how ( -- ) \ whether it is styled, or only adds its black
    italic @ bold @ or inverse @ or
INK-BLACK? [if] [else]
    drop true
[then]
    styled !
    r1 @ r0 @ - tn !
W32+? [if]
    r1 @ font @ @ < tclip !
[then]
INK-BLACK? [if]
    text-or @ inverse @ 0= and tor !
[else]
    d# 0 tor !
[then]
;

: text-gather ( -- ) \ into cells, stored as they fill
    tband tn @ + tend !  d# 0 tband tn @ cells-fill
    PXMASK dup invert  tx @ and cx !  tx @ and hi !
    gbuf gn @ bounds
    begin 2dup xor while
        dup @ gset  band+
        hi @ gw @ +  dup PXCELL < if  hi !  else
            PXCELL in-place -        ( pixels over )
            tflush  ?dup if dup hi !  gw @ swap - band> then
        then  1+
    repeat
    2drop  hi @ if tflush then
;

: text-body ( -- ) \ rows r0 up to r1 of the string
    font-rows
    glyphs
    gn @ 0= if exit then
    text-span  text-how
    port-kept @ if
        vx0 @  ty @ r0 @ +  vx1 @ vx0 @ -  tn @  keep-box
    then
INK-BLACK? [if] BANKED? [if] [else] W32+? [if]
    tor @  styled @ 0= and  mrgn @ 0= ttrim @ or
    and if text-fast exit then
[then] [then] [then]
    text-gather
;

W32+? [if]

\ the clip trimmed to the region's run, if the rows are in one
: text-masked ( -- none? ) \ true if none of it can be seen
    ty @ r0 @ + rmask
    mk1 @  ty @ r1 @ +  < 0= if
        mnone @ if true exit then
        mone @ if
            true ttrim !
            clip @ tcx0 !  clip CELL2 + @ tcx1 !
            clip @ mx0 @ max clip !
            clip CELL2 + @ mx1 @ min clip CELL2 + !
        then
    then
    ttrim @ 0= if true mforce !  band-stale then
    false
;

[then]

: (draw-chars) ( a i u x y -- )
    ty ! tx ! tu ! tf ! ta !
    ox @ tx +!  oy @ ty +!
    clip CELL + @ ty @ - d# 0 max r0 !
    clip c# 3 + @ ty @ - font @ @ min MAX-ROWS min r1 !
    r0 @ r1 @ < 0= if exit then
W32+? [if]
    d# 0 ttrim !
    mrgn @ if text-masked if exit then then
    text-body
    ttrim @ if tcx0 @ clip !  tcx1 @ clip CELL2 + ! then
[else]
    mrgn @ if true mforce !  band-stale then
    text-body
[then]
    mforce @ if d# 0 mforce !  band-stale then ;

nearby

\ u characters from character i of the cells from a
header draw-chars : draw-chars ( a i u x y -- )
    text-busy @ if
        dp @ >r
        text-end text-state - borrow >r
        ( R: where memory was, the copy )
        text-state r@ text-end text-state - cells-move
        (draw-chars)
        r> text-state text-end text-state - cells-move
        r> dp !
        exit
    then
    true text-busy !  (draw-chars)  d# 0 text-busy !
;

header draw-char : draw-char ( c x y -- )
    dp @ >r
    rot d# 1 borrow tuck !                          ( x y a )
    -rot >r >r  d# 0 d# 1  r> r> draw-chars
    r> dp !
;
nearby-end

\ ---- ports that are not in use

header port \ the record of the port in use, or 0
    create port 0 ,
header screen-port create screen-port 0 ,

nearby
header port! : port! ( port -- )
    port @ ?dup if gstate swap PORT-CELLS cells-move then
    dup port !
    gstate PORT-CELLS cells-move
    reclip
;

: plain-font ( -- font ) SYSTEM-FONT ;
nearby-end

\ a port not in use draws in this bitmap, of the size it was
header port-bitmap!
: port-bitmap! ( bitmap port -- )
    >r  dup @ r@ c# 18 + !  1+ @ r> c# 19 + ! ;

\ all of a bitmap, black, copying, plain text.  A bitmap is no
\ wider than the display, and its rows have no more cells
header bitmap-port
: bitmap-port ( bitmap w h -- port )
    PORT-CELLS halloc >r
    d# 0 r@ PORT-CELLS cells-fill
    \ h in cells 5, 16 and 21, and then w in 4, 15 and 20
    r@ c# 5 +  2dup !  c# 11 +  2dup !  c# 5 + !
    r@ c# 4 +  2dup !  c# 11 +  2dup !  c# 5 + !
    r@ port-bitmap!
    plain-font r@ c# 11 + !                   \ font
    p-black r@ c# 6 + !                       \ pattern
    ['] m-copy r@ c# 7 + !                    \ 'mode
    r>
;

create display-bits  meta disp-base target ,
                     meta disp-stride target ,
header new-port : new-port ( -- port ) \ all of the display
    display-bits fb-w @ fb-h @ bitmap-port ;

header display-init
: display-init ( -- )
    ['] dplot 'plot !
    d# 0 text-busy !  d# 0 copy-busy !
    d# 0 port !
    new-port dup screen-port ! port!
;

meta 0 big-page target
