\ paint.fs - HexaPaint: a window to draw in with the pointer

\ The tools, two to a row: pencil and brush, eraser and line,
\ rectangle and filled rectangle, oval and filled oval.

require icons.fs        \ the tools' pictures
require winplace.fs

bulk
create p-brick  $ff prow, $80 prow, $80 prow, $80 prow,
                $ff prow, $08 prow, $08 prow, $08 prow,
create p-diag   $88 prow, $44 prow, $22 prow, $11 prow,
                $88 prow, $44 prow, $22 prow, $11 prow,
create p-dots   $00 prow, $22 prow, $00 prow, $88 prow,
                $00 prow, $22 prow, $00 prow, $88 prow,
unbulk

create pcv 0 , 0 ,     \ the canvas, a bitmap, or 0 if on
                       \ the disk
create cv-w 0 ,        \ its size in pixels
create cv-h 0 ,
create pport 0 ,       \ a port that draws in it
create picons 0 , 0 ,  \ the tools' pictures, as a bitmap
create ppats 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 ,  \ the patterns
create pwin 0 ,   \ the window
create ptool 0 ,  \ the tool in hand: 0 to 7
create ppat 0 ,   \ the pattern in hand
create pfill 0 ,  \ the pattern a run is in
create pen 1 ,    \ how many pixels across and down a dot is

create px0 0 ,     \ where the button went down, or a stroke
create py0 0 ,     \ has got to,
create px1 0 ,     \ and where the pointer is now, of a shape
create py1 0 ,     \ being pulled out
create pshape 0 ,  \ true while one is

\ ---- the canvas on the disk: CANVAS-BLK has a mark, its size
\ and what one pixel is in a cell; its rows are in the blocks
\ after, whole rows to a block
$4850 constant CANVAS-MARK

create pblk 0 , 0 ,  \ a block of the canvas, as a bitmap
create prpb 0 ,      \ the rows a block holds
create pdirty 0 ,    \ true if the canvas was drawn in since
create pstate 0 ,    \ 0 not looked at, 1 the disk has the
                     \ canvas, 2 it has none yet, 3 it cannot

: rows-of ( row -- n ) \ in the block that starts with this row
    cv-h @ swap - prpb @ min ;

: chunk ( row -- a n ) \ those rows in memory
    dup pcv CELL + @ * pcv @ +
    swap rows-of pcv CELL + @ *
;

: (with-blk) ( xt a -- ) pblk !  execute ;

: with-blk ( xt -- ok? ) \ with a block of memory at pblk
    BLKCELLS ['] (with-blk) with-room
;

: mark? ( -- f ) \ has the block a canvas of this machine's?
    pblk @ @ CANVAS-MARK =
    pblk @ 1+ @ cv-w @ = and
    pblk @ CELL2 + @ cv-h @ = and
    pblk @ c# 3 + @ d# 1 RAW>SRC = and
;

: look ( -- )
    pblk @ CANVAS-BLK blk-read
    mark? if d# 1 else d# 2 then pstate ! ;

: paged? ( -- f ) \ is the canvas's place the disk?
    pstate @ 0= if
        d# 3 pstate !
        'blk-read @ if ['] look with-blk drop then
    then
    pstate @ d# 3 <
;

: cv-read ( -- ) \ its rows, from the disk
    CANVAS-BLK 1+  d# 0                             ( blk row )
    begin
        dup cv-h @ <
    while
        over pblk @ swap blk-read
        dup chunk pblk @ -rot cells-move
        prpb @ +  swap 1+ swap
    repeat
    2drop
;

: cv-write ( -- ) \ and to it, and then the mark
    d# 0 pblk @ BLKCELLS cells-fill
    CANVAS-BLK 1+  d# 0                             ( blk row )
    begin
        dup cv-h @ <
    while
        dup chunk pblk @ swap cells-move
        over pblk @ swap blk-write
        prpb @ +  swap 1+ swap
    repeat
    2drop
    d# 0 pblk @ BLKCELLS cells-fill
    CANVAS-MARK pblk @ !  cv-w @ pblk @ 1+ !
    cv-h @ pblk @ CELL2 + !  d# 1 RAW>SRC pblk @ c# 3 + !
    pblk @ CANVAS-BLK blk-write
;

: cv-show ( -- ) \ from the disk, the blocks the clip asks for
    CANVAS-BLK 1+  d# 0                             ( blk row )
    begin
        dup cv-h @ <
    while
        dup rows-of over +  clip-rows >r  >  over r> <  and if
            over pblk @ swap blk-read
            dup >r  pblk d# 0 d# 0  d# 45 r@  cv-w @ r> rows-of
            copy-bits
        then
        prpb @ +  swap 1+ swap
    repeat
    2drop
;

: cv-cells ( -- n ) pcv CELL + @ cv-h @ * ;

: canvas ( -- ) \ in memory: as the disk has it, or white
    pcv @ if exit then
    cv-cells dup halloc  dup pcv !                  ( cells a )
    swap  d# 0 RAW>SRC -rot  cells-fill
    d# 0 pdirty !
    paged? if
        pstate @ d# 1 = if
            ['] cv-read with-blk 0= if d# 3 pstate ! then
        then
    then
;

\ written if drawn in, and out of memory; it stays in memory if
\ memory was given out after it
: page-out ( -- )
    pcv @ 0= if exit then
    paged? 0= if exit then
    pdirty @ if
        ['] cv-write with-blk 0= if d# 3 pstate ! exit then
        d# 1 pstate !  d# 0 pdirty !
    then
    pcv @ cv-cells  2dup hlast? 0= if 2drop exit then
    hgive  d# 0 pcv !
;

: paint-front ( win -- )
    drop
    paged? 0= if exit then
    pstate @ d# 1 = if canvas then
;

: paint-back ( win -- ) drop page-out ;

: ppats-fill ( -- )
    p-white ppats !  p-black ppats 1+ !
    p-dkgray ppats CELL2 + !  p-gray ppats c# 3 + !
    p-ltgray ppats c# 4 + !  p-brick ppats c# 5 + !
    p-diag ppats c# 6 + !  p-dots ppats c# 7 + !
;

: paint-init ( -- ) \ once
    cv-w @ if exit then
    fb-h @ d# 576 < if d# 240 d# 152 else d# 384 d# 256 then
    cv-h ! cv-w !
    cv-w @ PXMASK + PXSHIFT rshift  dup pcv CELL + !
    dup pblk CELL + !
    pcv cv-w @ cv-h @ bitmap-port pport !
    BLKCELLS swap u/mod nip prpb !
    icon-bits picons !  d# 128 PXSHIFT rshift picons CELL + !
    ppats-fill
    p-black ppat !
    ['] paint-front pwin @ win-front !
    ['] paint-back pwin @ win-back !
    top pwin @ = if pwin @ paint-front then
;

\ ---- drawing in the canvas

: in-canvas ( i*x xt -- ) \ xt draws in the canvas, in pfill
    pcv pport @ port-bitmap!
    port @ >r  pport @ port!
    copy-mode  pfill @ pattern !  execute
    r> port!
;

: pen-line ( x0 y0 x1 y1 -- ) pen @ line ;
: stroke ( x0 y0 x1 y1 -- ) ['] pen-line in-canvas ;

\ ---- the tools

: shape? ( -- f ) ptool @ d# 2 > ;  \ one that is pulled out

: stroke-pen ( -- ) \ of a tool that draws as it goes
    true pdirty !
    ptool @ 0= if d# 1 pen !  p-black pfill !  exit then
    ptool @ d# 1 = if d# 4 pen !  ppat @ pfill !  exit then
    d# 12 pen !  p-white pfill !
;

: between ( p q -- low n ) \ the places from one to the other
    2dup min -rot - abs 1+ ;

: shape-box ( -- x y w h )
    px0 @ px1 @ between  py0 @ py1 @ between  >r swap r> ;

\ the outline of the one pulled out, black, where the canvas's
\ first pixel is the port's
: shape ( -- )
    ptool @ d# 3 = if
        px0 @ py0 @ px1 @ py1 @ d# 1 line exit
    then
    ptool @ d# 6 < if false shape-box frame-rect exit then
    shape-box frame-oval
;

: shape-fill ( -- ) \ its inside, if it is a filled one
    ptool @ d# 5 = if shape-box pat-rect then
    ptool @ d# 7 = if shape-box fill-oval then
;

: commit ( -- ) \ the shape, in the canvas
    true pdirty !
    ppat @ pfill !  ['] shape-fill in-canvas
    p-black pfill !  ['] shape in-canvas
;

\ the canvas between two places, and a pen more, is out of date
: cv-inval ( x0 y0 x1 y1 -- )
    rot 2dup min >r max >r   ( x0 x1 ) ( R: top bottom )
    2dup max >r min r>       ( left right )
    over - pen @ + 1+        ( left w )
    swap d# 45 + swap
    r> r> tuck - pen @ + 1+  ( x w top h )
    rot swap
    pwin @ win-inval
;

: paint-track ( x y win -- ) \ what 'track runs
    drop  swap d# 45 - swap
    shape? if
        d# 1 pen !
        px0 @ py0 @ px1 @ py1 @ cv-inval
        py1 ! px1 !
        held @ 0= if d# 0 pshape !  commit  d# 1 pen ! then
        px0 @ py0 @ px1 @ py1 @ cv-inval
        exit
    then
    held @ 0= if 2drop exit then
    stroke-pen
    2dup px0 @ py0 @ 2swap stroke
    2dup px0 @ py0 @ cv-inval
    py0 ! px0 !
;

: tool-click ( x y -- )
    d# 22 u/mod nip 2*  swap d# 22 u/mod nip +
    dup d# 8 u< if ptool ! else drop then
    d# 0 d# 0 d# 44 d# 88 pwin @ win-inval
;

: pat-click ( x y -- )
    drop  d# 83 - d# 18 u/mod nip
    dup d# 8 u< if ppats + @ ppat ! else drop then
    d# 45 cv-h @ cv-w @ d# 21 pwin @ win-inval
;

: cv-click ( x y -- ) \ a stroke or a shape starts
    swap d# 45 - swap
    canvas
    2dup py0 ! px0 !  2dup py1 ! px1 !
    ['] paint-track 'track !
    shape? if
        true pshape !  d# 1 pen !
        2dup cv-inval
        exit
    then
    stroke-pen
    2dup 2dup stroke  2dup cv-inval
;

: paint-click ( x y win -- )
    pwin !  paint-init
    over d# 44 < if tool-click exit then
    dup cv-h @ > if pat-click exit then
    cv-click
;

: tool-at ( i n -- x y ) \ tool i's picture, n in from its box
    >r  dup d# 1 and d# 22 * r@ +
    swap d# 1 rshift d# 22 * r> + ;

: ptools ( -- ) \ the tools' pictures
    d# 0
    begin
        dup d# 8 <
    while
        >r
        picons  r@ d# 4 lshift  d# 0  r@ d# 3 tool-at
        d# 16 d# 16 copy-bits
        r> 1+
    repeat
    drop
;

: phand ( -- ) \ the tool and the pattern in hand, and the lines
    xor-mode  p-black pattern !
    ptool @ d# 1 tool-at  d# 20 d# 20 pat-rect
    false d# 44 d# 0 d# 1 cv-h @ d# 21 + fill-rect
    false d# 45 cv-h @ cv-w @ hline
    ppat @ pattern !  copy-mode
    d# 47 cv-h @ d# 3 + d# 30 d# 16 pat-rect
    false d# 46 cv-h @ d# 2 + d# 32 d# 18 frame-rect
;

: pat-x ( i -- x ) \ where pattern i's frame is across
    d# 18 * d# 82 + ;

: ppats-draw ( -- )
    d# 0
    begin
        dup d# 8 <
    while
        dup ppats + @ pattern !  copy-mode
        dup pat-x 1+  cv-h @ d# 3 +  d# 16 d# 16 pat-rect
        false over pat-x  cv-h @ d# 2 +  d# 18 d# 18 frame-rect
        1+
    repeat
    drop
;

: pulled ( -- ) \ the shape being pulled out, over the canvas
    d# 45 d# 0 cv-w @ cv-h @ clip-to
    p-black pattern !  copy-mode
    ox @ oy @  over d# 45 + over origin!  shape  origin!
;

: pcanvas ( -- ) \ from memory, or from the disk
    pcv @ if
        copy-mode
        pcv  d# 0 d# 0  d# 45 d# 0  cv-w @ cv-h @  copy-bits
        pshape @ if pulled then
        exit
    then
    paged? if
        pstate @ d# 1 = if
            copy-mode  ['] cv-show with-blk drop
        then
    then
;

: paint-draw ( win -- )
    pwin !  paint-init
    copy-mode  ptools  phand  ppats-draw  pcanvas
;

create paint-place #23 , #24 , #431 , #297 ,
create paint-small #23 , #24 , #287 , #193 ,  \ a small screen's

: paint-open ( title -- ) \ makes its window
    >r
    fb-h @ d# 576 < if paint-small else paint-place then placed
    r> ['] paint-draw ['] ignore-key ['] paint-click
    window drop
;

app" HexaPaint" paint-open
