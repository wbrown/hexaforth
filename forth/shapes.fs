\ shapes.fs - ovals, lines and polygons, drawn in the port

\ A shape's places are from -FARTHEST to FARTHEST-1 each way, so
\ that what is worked out from them fits a cell of 16 bits.  An
\ oval's box is BOX-MOST pixels each way at most, and so is a
\ pen.  A shape outside these is not drawn, on any machine.

$2000 constant FARTHEST
$400 constant BOX-MOST

: outside? ( x y -- f ) \ is the place further than that?
    FARTHEST + swap FARTHEST + or  FARTHEST 2* u< 0= ;

\ An oval fills a box w pixels by h.  A pixel is in it if its
\ centre is inside the ellipse that touches the box's sides, or
\ if it is in the middle row or column of the box: the middle
\ two, if the box has an even number.

\ The rows are taken from the middle out.  One whose centre is v
\ half pixels from the middle has n pixels, n being even if w
\ is: the most for which
\     (n-1)^2 h^2  <=  w^2 (h^2 - v^2)
\ over is a quarter of what the left side has over the right.  A
\ row further out adds w^2 u to it, where u is v+1, and 2 less
\ of n takes (n-2) h^2 from it.

: first-u ( h -- u ) d# 1 and d# 2 swap - ;

\ ---- a row at a time: the walk has n pixels in the row it is
\ at, which is u out, and under them what it carries: w squared
\ and over.  With cells of 16 bits those two take two cells each

W32+? [if]
: sq ( n -- nn ) dup * ;
: first-over ( w h u -- over )
    >r dup * over 2* 1- *
    r> 1- if over dup * - then
    nip 2/ 2/ negate ;
: further ( ww over u -- ww over' u' ) \ a row out
    >r over r@ * + r> d# 2 + ;
: narrowed ( over n hh -- over' n' ) \ until none is over
    begin 3rd 0> 3rd d# 2 > and while
        swap d# 2 - swap  2dup * >r rot r> - -rot
    repeat
    drop ;
[then]

W32+? [if]
header oval-first
: oval-first ( w h -- ww over u n ) \ the middle row
    2dup dup first-u first-over
    swap first-u  rot dup dup * swap  >r -rot r> ;
header oval-row
: oval-row ( ww over u n h -- ww over' u' n' ) \ the next out
    >r  >r further r>  swap r> swap >r
    sq narrowed  r> swap ;
header oval-drop
: oval-drop ( ww over u n -- ) 2drop 2drop ;
[then]

\ With cells of 16 bits each sum takes two, and nothing is
\ multiplied from row to row.  A row out adds e to over, and ee
\ to e.  2 less of n adds g to over, and gg to g.
W32+? [if] [else]
: d* ( lo hi n -- lo' hi' ) tuck * >r um* r> + ;
: d0> ( d -- f )
    dup 0> if 2drop true exit then  0= swap 0<> and ;
: first-over ( w h u -- lo hi )
    >r  dup um*  3rd 2* 1- d*
    r> 1- if rot dup um* dnegate d+ else rot drop then
    d2/ d2/ dnegate ;
: over-d+ ( a. b. -- a. a+b. ) >r >r 2dup r> r> d+ ;
: added ( dd. d. l. -- dd. d.' l.' ) \ d to l, and dd to d
    over-d+ >r >r  over-d+  r> r> ;
[then]

W32+? [if] [else]
: further ( ee. e. gg. g. over. -- ee. e.' gg. g. over.' )
    2swap >r >r  2swap >r >r  added
    r> r> 2swap  r> r> 2swap ;
: narrowed ( gg. g. over. n -- gg. g.' over.' n' )
    begin >r 2dup d0> r> swap  over d# 2 > and while
        >r added r> d# 2 -
    repeat ;
: row-sums ( w h -- ee. e. )
    first-u >r  dup um*  2dup 2dup d+  2swap
    r> 1- if 2drop 2dup then ;
: narrow-sums ( w h -- gg. g. )
    swap d# 2 - >r  dup um*  2dup 2dup d+  2swap
    r> d* dnegate ;
[then]

W32+? [if] [else]
header oval-first
: oval-first ( w h -- ee. e. gg. g. over. u n ) \ the middle row
    2dup >r >r row-sums
    r> r> 2dup >r >r narrow-sums
    r> r> 2dup >r >r dup first-u first-over
    r> r> first-u swap ;
header oval-row
: oval-row ( .. u n h -- .. u' n' ) \ the next out
    drop >r >r further  r> d# 2 +  r> swap >r
    narrowed  r> swap ;
header oval-drop
: oval-drop ( ee. e. gg. g. over. u n -- )
    2drop 2drop 2drop  2drop 2drop 2drop ;
[then]

\ ---- drawn, with the origin at the box's middle

: mid-run ( n y -- n ) \ n pixels of row y, about the middle
    over u2/ negate swap 3rd pat-hline ;

: out-rows ( u -- up down ) dup u2/ negate tuck + 1- ;

: pair ( n u -- ) \ the two rows u out, or the one middle row
    out-rows 2dup = if drop mid-run drop exit then
    >r mid-run r> mid-run drop ;

: filled ( w h -- )
    dup >r oval-first
    begin 2dup swap pair  over r@ < while r@ oval-row repeat
    oval-drop rdrop ;

: two-runs ( n each y -- n each ) \ each end of a row of n
    >r  over u2/ negate
    2dup swap r@ swap pat-hline
    3rd + over - r> 3rd pat-hline ;

\ of the rows u out, of n pixels: those past the ends of the
\ next row out, and at least the first and the last
: edges ( n next u -- )
    >r  over d# 2 - min
    dup 0> 0= if drop r> pair exit then
    over swap - u2/  r> out-rows
    2dup = if drop two-runs 2drop exit then
    >r two-runs r> two-runs 2drop ;

: outline ( w h -- )
    dup >r oval-first
    begin over r@ < while
        r@ over >r oval-row
        over d# 2 -  r>  3rd rot edges
    repeat
    2dup swap d# 0 swap edges  oval-drop rdrop ;

: no-box? ( x y w h -- x y w h f ) \ none, or one not drawn
    2dup min 0> 0=  >r 2dup max BOX-MOST >  r> or
    >r 2over outside?  r> or ;

: middle ( x y w h -- mx my ) u2/ rot + >r u2/ + r> ;
: origin+ ( dx dy -- ) oy +! ox +! ;
: to-middle ( x y w h -- mx my w h ) \ the origin goes there
    2over 2over middle 2dup origin+
    >r >r 2swap 2drop r> r> 2swap ;
: back ( mx my -- ) negate swap negate swap origin+ ;

header fill-oval
: fill-oval ( x y w h -- ) \ in the pattern and the mode
    no-box? if 2drop 2drop exit then
    to-middle filled back ;

\ the pixels of it that have one outside it beside, above or
\ below them
header frame-oval
: frame-oval ( x y w h -- )
    no-box? if 2drop 2drop exit then
    to-middle outline back ;

\ ---- lines

\ A line goes from place to place, each beside the last or at a
\ corner of it, and a pen of p by p pixels has its top left on
\ each.  Every pixel the pen covers is drawn once.

\ It is taken from its upper end, a run at a time: the places it
\ has in a row, or in a column if it goes down more than across.
\ Then it steps to a corner.  Where f is above 0 the next place
\ is along the run, which takes m from f, and elsewhere it is at
\ the corner, which adds k.  A line taken from its other end has
\ the same places with 1 more in f.

\ sp is the pen, below 0 for a line that goes left.  The origin
\ is at a run's first place.

: pen-1 ( sp -- q ) abs 1- ;
: lead ( sp -- x ) dup 0> swap pen-1 and ;
: trail ( sp -- x ) 0< d# 1 and ;
: thin? ( sp -- sp f ) dup pen-1 0= ;
: corner ( sp -- ) \ what the first place has that no run draws
    thin? if drop exit then
    dup trail d# 0 rot pen-1 dup pat-rect ;
: run-left ( n sp -- x ) 0< d# 1 rot - and ;

\ what a run of n places newly covers: a row or a column as long
\ as the run and the pen, and a block beside it
: across-row ( n sp -- )
    2dup run-left -rot pen-1 tuck + pat-hline ;
: across-block ( n sp -- )
    thin? if 2drop exit then
    2dup run-left over lead +
    -rot pen-1 >r >r d# 0 r> r> pat-rect ;
: down-col ( n sp -- )
    dup lead -rot pen-1 + >r d# 0 d# 1 r> pat-rect ;
: down-block ( n sp -- )
    thin? if 2drop exit then
    dup trail -rot pen-1 dup rot pat-rect ;

: walk-start ( major minor rev -- k f t m ) \ t is below 0
    >r 2* 2dup - r> + >r  over 2* over - swap
    rot negate swap  r> -rot ;

\ to the last place of the run, which has n
: along ( f t m -- f' t' n )
    >r  dup >r
    begin over 0> over and while
        swap r> r@ swap >r - swap 1+
    repeat
    dup r> - 1+  rdrop ;

: across-runs ( k f t m sp -- )
    dup corner  swap >r >r   ( k f t ) ( R: m sp )
    begin
        r> r@ swap >r along  ( k f t n )
        dup r@ 2dup across-row across-block
        over while
        r@ 0< if negate then  ox +!  d# 1 oy +!
        >r over + r> 1+
    repeat
    drop 2drop drop rdrop rdrop ;

: down-runs ( k f t m sp -- )
    dup corner  swap >r >r   ( k f t ) ( R: m sp )
    begin
        r> r@ swap >r along  ( k f t n )
        dup r@ 2dup down-col down-block
        over while
        oy +!  r@ 0< 2* 1+ ox +!
        >r over + r> 1+
    repeat
    drop 2drop drop rdrop rdrop ;

\ from its upper end, and whether that is its other end
: downward ( x dx y dy -- x' dx' y' h rev )
    dup 0< if
        tuck + swap negate  2swap tuck + swap negate  2swap
        d# 1
    else d# 0 then ;

: sloping-line ( x dx y h rev p -- )
    ox @ >r oy @ >r
    swap >r >r  >r swap r>  2swap origin+  ( dx h ) ( R: rev p )
    over 0< r> swap if negate then         ( dx h sp )
    >r swap abs swap r>  r> swap >r  ( adx h rev ) ( R: sp )
    >r 2dup > r> swap if
        walk-start r> across-runs
    else
        >r swap r> walk-start r> down-runs
    then
    r> oy ! r> ox ! ;

: level-line ( x dx y dy p -- ) \ or an upright one
    >r tuck d# 0 min + swap abs r@ +  2swap
    tuck d# 0 min + swap abs r> +  2swap rot swap pat-rect ;

: no-line? ( x0 y0 x1 y1 p -- x0 y0 x1 y1 p f )
    >r  2over outside? >r  2dup outside?  r> or
    r> swap  over 1- BOX-MOST u< 0= or ;

\ in the pattern and the mode
header line
: line ( x0 y0 x1 y1 p -- )
    no-line? if drop 2drop 2drop exit then
    >r  rot tuck - >r >r over - r> r>       ( x dx y dy )
    3rd 0= over 0= or if r> level-line exit then
    downward r> sloping-line ;

\ ---- polygons

\ A corner is a place between pixels: that of x y is the top
\ left of pixel x y.  A pixel is in a polygon if its centre is
\ inside, or on an edge that has the inside to its right.

\ A polygon has two sides, which go down from its top corner,
\ one each way round its corners.  A side is nine cells, which
\ fill-poly has for as long as it runs:
\   x      the first pixel of its row whose centre is not left
\          of the side's edge
\   e      how far past the edge that centre is, in units of
\          which d are a pixel
\   b      what a row further down takes from e: the pixels
\          the edge goes right
\   d      the rows the edge goes down
\   left   the rows the edge has left
\   at     the corner the edge ends at
\   by     the cells from a corner to the side's next
\   first, last   the polygon's first and last corners

$9 constant SIDE
: s-e ( s -- a ) 1+ ;
: s-b ( s -- a ) d# 2 + ;
: s-d ( s -- a ) d# 3 + ;
: s-left ( s -- a ) d# 4 + ;
: s-at ( s -- a ) d# 5 + ;
: s-by ( s -- a ) d# 6 + ;
: s-first ( s -- a ) d# 7 + ;
: s-last ( s -- a ) d# 8 + ;

: from-corners ( c c' -- x dx dy )
    over @ -rot  over @ over @ swap - -rot  1+ @ swap 1+ @ - ;

: c-y ( c -- y ) 1+ @ ;

: top-corner ( first last -- c ) \ the first of the highest
    over >r  CELL2 + swap                   ( end c ) ( R: top )
    begin 2dup xor while
        dup c-y r@ c-y < if rdrop dup >r then
        CELL2 +
    repeat
    2drop r> ;

: all-in? ( first last -- f ) \ is no corner outside?
    CELL2 + swap                            ( end c )
    begin 2dup xor while
        dup @ over c-y outside? if 2drop false exit then
        CELL2 +
    repeat
    2drop true ;

: lowest-y ( first last -- y )
    over c-y >r  CELL2 + swap               ( end c ) ( R: y )
    begin 2dup xor while  dup c-y r> max >r  CELL2 +  repeat
    2drop r> ;

: in-ring ( c s -- c' ) \ past an end, the other end
    >r  dup r@ s-first @ u< if drop r@ s-last @ then
    dup r@ s-last @ u> if drop r@ s-first @ then
    rdrop ;

: next-corner ( s -- c )
    dup >r s-at @ r@ s-by @ +  r> in-ring ;

: settled ( x e d -- x' e' ) \ e from 0 to below d, by moving x
    >r
    begin dup 0< while  r@ +  swap 1+ swap  repeat
    begin dup r@ < 0= while  r@ -  swap 1- swap  repeat
    rdrop ;

: settle ( x e s -- ) >r  r@ s-d @ settled  r@ s-e !  r> ! ;

: new-edge ( s -- ) \ its next edge that goes down
    >r
    begin
        r@ s-at @  r@ next-corner  dup r@ s-at !
        from-corners dup 0> 0=              ( x dx dy other? )
    while drop 2drop repeat
    dup r@ s-left !  r@ s-d !
    dup r@ s-b !  r@ s-d @ swap - 2/  r> settle ;

: step-edge ( s -- ) \ a row down its edge
    >r  r@ @  r@ s-e @ r@ s-b @ -  r> settle ;

: side-row ( s -- x ) \ its x in the next row
    dup s-left @ if dup step-edge else dup new-edge then
    d# -1 over s-left +!  @ ;

: sides-start ( first last top p -- ) \ both at the top corner
    >r  r@ s-at !  r@ s-last !  r@ s-first !
    CELL2 r@ s-by !  d# 0 r@ s-left !
    r@ dup SIDE + SIDE cells-move
    CELL2 negate r> SIDE + s-by ! ;

: sides-row ( p -- x n ) \ the next row, from its left end
    dup side-row swap SIDE + side-row
    2dup > if swap then  over - ;

: poly-rows ( top bottom p -- )
    >r swap                                 ( end y ) ( R: p )
    begin 2dup xor while
        r@ sides-row  >r over r> pat-hline  1+
    repeat
    2drop rdrop ;

\ a polygon of n corners, each an x and a y at a, that turns
\ one way all round
header fill-poly
: fill-poly ( a n -- )
    dup 0> 0= if 2drop exit then
    1- CELL2 * over +                       ( first last )
    2dup all-in? 0= if 2drop exit then
    2dup top-corner                         ( first last top )
    SIDE 2* halloc >r  r@ sides-start       ( R: sides )
    r@ s-at @ c-y  r@ s-first @ r@ s-last @ lowest-y
    r@ poly-rows
    r> SIDE 2* hgive ;
