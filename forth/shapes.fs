\ shapes.fs - ovals, lines and polygons, drawn in the port

\ A shape's coordinates are from -FARTHEST to FARTHEST-1.  An
\ oval's box and a pen are at most BOX-MOST pixels wide and
\ high.  A shape outside these limits is not drawn.

$2000 constant FARTHEST
$800 constant BOX-MOST

: outside? ( x y -- f ) \ is x or y outside the limit?
    FARTHEST + swap FARTHEST + or  FARTHEST 2* u< 0= ;

\ An oval fills a box w pixels wide and h high: the pixels
\ whose centres are inside the ellipse that touches the box's
\ sides, and the middle row and column (two, if even).

\ A row v half-pixels from the middle has n pixels: the most,
\ odd or even as w is, with (n-1)^2 h^2 <= w^2 (h^2 - v^2).
\ over is a quarter of the left side minus the right.  u is v+1.

: first-u ( h -- u ) d# 1 and d# 2 swap - ;

\ ---- a row at a time.  u and n are the top two cells, and
\ the walk's own cells are under them.

W64? [if]
: sq ( n -- nn ) dup * ;
: first-over ( w h u -- over )
    >r dup * over 2* 1- *
    r> 1- if over dup * - then
    nip 2/ 2/ negate ;
: further ( ww over u -- ww over' u' ) \ moves out a row
    >r over r@ * + r> d# 2 + ;
: narrowed ( over n hh -- over' n' )
    \ takes 2 from n while over is above 0
    begin 3rd 0> 3rd d# 2 > and while
        swap d# 2 - swap  2dup * >r rot r> - -rot
    repeat
    drop ;
[then]

W64? [if]
header oval-first
: oval-first ( w h -- ww over u n ) \ starts at the middle row
    2dup dup first-u first-over
    swap first-u  rot dup dup * swap  >r -rot r> ;
header oval-row
: oval-row ( ww over u n h -- ww over' u' n' ) \ moves out a row
    >r  >r further r>  swap r> swap >r
    sq narrowed  r> swap ;
header oval-drop
: oval-drop ( ww over u n h -- ) \ ends the walk
    drop 2drop 2drop ;
[then]

W64? [if] [else] W32+? [if]
: mul16 ( u32 u16 -- ud ) \ u16 fits in 16 bits
    over h# ffff and over *  -rot swap d# 16 rshift *
    dup d# 16 lshift  rot over +  tuck swap u< negate
    rot d# 16 rshift + ;
: d2/ ( d -- d/2 )
    dup TOPBIT lshift >r  2/ swap u2/ r> or swap ;
: d0> ( d -- f ) 2dup dnegate nip 0< ;
: first-over ( w h u -- over. )
    >r  dup *  over 2* 1-  mul16
    r> 1- if  rot dup * negate s>d d+  else  rot drop  then
    d2/ d2/ dnegate ;
: further ( ww over. u -- ww over.' u' ) \ moves out a row
    >r  3rd r@ mul16 d+  r> d# 2 + ;
[then] [then]

W64? [if] [else] W32+? [if]
: narrowed ( over. n hh -- over.' n' )
    swap >r >r
    begin
        d0>  r> r@ d# 2 >  swap >r  and
    while
        r> r> d# 2 - dup >r
        over >r  mul16 dnegate d+
    repeat
    rdrop r> ;
[then] [then]

W64? [if] [else] W32+? [if]
header oval-first
: oval-first ( w h -- ww over. u n ) \ starts at the middle row
    2dup dup first-u first-over
    2swap first-u  over dup *  -rot >r >r
    -rot  r> r> swap ;
header oval-row
: oval-row ( .. u n h -- .. u' n' ) \ moves out a row
    dup * >r >r  further
    r> r> rot >r  narrowed  r> swap ;
header oval-drop
: oval-drop ( ww over. u n h -- ) \ ends the walk
    2drop 2drop 2drop ;
[then] [then]

\ With 16-bit cells a pair, s then q, is the number q*M + s.
\ Where w/h in lowest terms a/b has b up to EXACT-MOST, M is b
\ squared and q*M + s is a squared.  Otherwise M is TALL-MOD
\ and q*M + s is w squared in units of h squared.

\ Under u and n the walk has three pairs and M:
\   d.   what a row adds to e.
\   e.   what a row adds to p., stored less M
\   p.   below 0 when the row's ends are outside the oval

\ A row of a box over EXACT-MOST high may be a pixel out at
\ each end, unless its ratio reduces to terms up to EXACT-MOST.
\ A box under FLAT-ROWS high is drawn only if it is no wider
\ than flat-most has for its height, which is the widest whose
\ sums fit a cell.

W32+? [if] [else]
$b5 constant EXACT-MOST
$7fff constant TALL-MOD
$43 constant FLAT-ROWS
[then]

W32+? [if] [else]
high
create flat-most
    #2048 , #2048 , #2048 , #743 , #662 , #715 , #743 , #775 ,
    #809 , #843 , #876 , #908 , #940 , #971 , #1001 , #1031 ,
    #1061 , #1090 , #1118 , #1145 , #1170 , #1196 , #1219 ,
    #1245 , #1271 , #1292 , #1316 , #1340 , #1364 , #1383 ,
    #1407 , #1429 , #1451 , #1471 , #1493 , #1510 , #1532 ,
    #1552 , #1572 , #1592 , #1610 , #1630 , #1648 , #1668 ,
    #1683 , #1701 , #1721 , #1739 , #1755 , #1773 , #1791 ,
    #1809 , #1825 , #1843 , #1859 , #1875 , #1893 , #1909 ,
    #1925 , #1941 , #1954 , #1970 , #1986 , #2000 , #2016 ,
    #2032 , #2046 ,
unhigh
[then]

W32+? [if] [else]
: oval-step ( d. e. p. u n M -- d. e.' p.' u' n' )
    swap >r swap >r swap >r  swap >r >r >r >r
    over r> +  over r> +             ( d. y e ) ( R: n u p. M )
    over r@ u< if  swap r@
        over invert over + invert nip nip  swap 1+  then
    swap r>  over r> +                 ( d. e y M z )
    2dup u< if  + >r swap r> over r> +
    else  nip >r swap r> over r> + 1+  then
    dup h# fff u> if
        r> r> swap >r  dup d# 2 u> if  ( d. e. p. n ) ( R: u )
            begin d# 2 - dup >r + r>
            2dup u< over d# 3 u< or until  then
        r> d# 2 + swap exit  then
    r> d# 2 + r> ;
[then]

W32+? [if] [else]
: pair-negate ( s q M -- s' q' )
    >r  over if invert swap r> swap - swap exit then
    negate rdrop ;
: e-stored ( s q M -- s' q' ) \ the pair less M, as e. has it
    >r  over if swap r> - swap exit then  rdrop 1- ;
: pair-quarter ( s q M -- s' q' ) \ a quarter, rounded down
    over 2/ 2/ >r  swap d# 3 and
    2dup swap d# 3 and * >r
    swap d# 2 rshift *  swap r> + d# 2 rshift +  r> ;
[then]

W32+? [if] [else]
: squared/ ( a b -- s q ) \ a squared, as a pair of b squared
    >r  r@ u/mod  2dup * dup +  r@ u/mod
    rot dup * +  -rot  r@ * swap dup * +
    r> dup *  2dup u< if drop swap exit then
    - swap 1+ ;
: exact-pair ( a b w -- s q M c )
    >r  dup dup * >r  squared/  r>  r> 2* 1- ;
[then]

W32+? [if] [else]
: oval-pair ( s q M c w h -- d. e. p. u n )
    \ c is 2w - 1, less what an approximate ratio leaves over
    first-u swap >r >r >r >r            ( s q ) ( R: w u c M )
    2dup d# 0 r@ m2* r@ pair-negate  2swap      ( d. s q )
    r> r>  r@ d# 1 and  -rot over >r >r swap if \ h is odd
        e-stored  d# 0 r>
    else
        pair-negate  r> +  d# 0 true 2swap
    then
    r> pair-quarter  r> r> ;
[then]

W32+? [if] [else]
: gcd ( a b -- g ) begin ?dup while tuck u/mod drop repeat ;
: mod* ( u -- ud ) TALL-MOD um* ;
: mod/ ( ud -- q ) TALL-MOD um/mod nip ;
: rem-delta ( rem h -- delta )
    swap dup 0< >r abs um* mod/
    dup d# 3 rshift -  r> if negate then ;
[then]

W32+? [if] [else]
: box-pair ( w h -- s q M c )
    2dup gcd  2dup u/mod nip  dup EXACT-MOST u> 0= if
        >r nip  over swap u/mod nip  r> rot exact-pair exit
    then
    2drop  swap 2dup >r >r nip  dup um* r@ um/mod  r@ u/mod
    r> swap >r >r  swap mod* r@ um/mod nip  r@ u2/ +
    swap mod* rot d# 0 d+  r@ um/mod
    swap r@ u2/ -  r@ rem-delta  r> r> rot >r
    3rd over or 0= if
        swap rdrop  dup um* mod/  r@ dup * swap -
        dup 2/ 2/ - >r  1+ swap
    else nip then
    TALL-MOD  r> r> 2* 1- swap - ;
[then]

W32+? [if] [else]
header oval-first
: oval-first ( w h -- .. u n ) \ starts at the middle row
    2dup >r >r  box-pair  over
    r> r> rot >r  oval-pair  r> -rot ;
header oval-row
: oval-row ( .. u n h -- .. u' n' ) \ moves out a row
    drop rot dup >r oval-step r> -rot ;
header oval-drop
: oval-drop ( .. u n h -- ) \ ends the walk
    2drop 2drop 2drop 2drop 2drop ;
[then]

\ ---- drawn, with the origin at the box's middle

: mid-run ( n y -- n ) \ draws n pixels of row y, centred
    over u2/ negate swap 3rd pat-hline ;

: out-rows ( u -- up down ) dup u2/ negate tuck + 1- ;

: pair ( n u -- ) \ draws the two rows u out, n pixels each
    out-rows 2dup = if drop mid-run drop exit then
    >r mid-run r> mid-run drop ;

: filled ( w h -- )
    dup >r oval-first
    begin 2dup swap pair  over r@ < while r@ oval-row repeat
    r> oval-drop ;

: two-runs ( n m y -- n m )
    \ draws m pixels at each end of row y, which has n
    >r  over u2/ negate
    2dup swap r@ swap pat-hline
    3rd + over - r> 3rd pat-hline ;

: edges ( n next u -- )
    \ draws both ends of the rows u out, which have n pixels:
    \ the pixels beyond the next row out, at least 1 each end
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
    2dup swap d# 0 swap edges  r> oval-drop ;

W32+? [if] [else]
: beyond? ( w h -- f ) \ can cells of 16 bits not draw the box?
    dup FLAT-ROWS u< if flat-most + @ u> exit then
    2drop false ;
[then]

: no-box? ( x y w h -- x y w h f ) \ empty, or over a limit?
    2dup min 0> 0=  >r 2dup max BOX-MOST >  r> or
    >r 2over outside?  r> or
W32+? [if] [else]
    dup if exit then  drop 2dup beyond?
[then]
;

: middle ( x y w h -- mx my ) u2/ rot + >r u2/ + r> ;
: origin+ ( dx dy -- ) oy +! ox +! ;
: to-middle ( x y w h -- mx my w h ) \ moves the origin there
    2over 2over middle 2dup origin+
    >r >r 2swap 2drop r> r> 2swap ;
: back ( mx my -- ) negate swap negate swap origin+ ;

header fill-oval
: fill-oval ( x y w h -- ) \ in the pattern and the mode
    no-box? if 2drop 2drop exit then
    to-middle filled back ;

\ An oval's edge is its pixels that have a pixel outside the
\ oval beside, above or below them.
header frame-oval
: frame-oval ( x y w h -- ) \ draws the oval's edge
    no-box? if 2drop 2drop exit then
    to-middle outline back ;

\ ---- lines

\ A line is a row of positions, each beside the last or
\ diagonal to it.  A pen p pixels square is put with its top
\ left on each, and every pixel it covers is drawn once.

\ The line is drawn from its upper end, a run at a time: the
\ positions in one row, or in one column if the line is
\ taller than it is wide.  The next run starts diagonally.

\ A run continues while f is above 0, and each step along it
\ subtracts m from f.  The diagonal step adds k.  f starts 1
\ higher for a line given from its lower end.

\ sp is the pen's size, negative for a line that goes left.
\ The origin is at the run's first position.

: pen-1 ( sp -- q ) abs 1- ;
: lead ( sp -- x ) dup 0> swap pen-1 and ;
: trail ( sp -- x ) 0< d# 1 and ;
: thin? ( sp -- sp f ) dup pen-1 0= ;
: corner ( sp -- ) \ draws the pen's part that no run draws
    thin? if drop exit then
    dup trail d# 0 rot pen-1 dup pat-rect ;
: run-left ( n sp -- x ) 0< d# 1 rot - and ;

\ A run of n positions newly covers a row, or a column, as
\ long as the run and the pen together, and a block beside it.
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

: walk-start ( major minor rev -- k f t m ) \ t counts up to 0
    >r 2* 2dup - r> + >r  over 2* over - swap
    rot negate swap  r> -rot ;

: along ( f t m -- f' t' n )
    \ steps to the run's last position; the run has n
    >r  dup >r
    begin over 0> over and while
        swap r> r@ swap >r - swap 1+
    repeat
    r> negate 1+  rdrop  over + ;

: across-runs ( k f t m sp -- )
    dup corner  swap >r >r   ( k f t ) ( R: m sp )
    begin
        r> r@ swap >r along  ( k f t n )
        dup r@ 2dup across-row across-block
        over while
        r@ 0< if negate then  ox +!  oy @ 1+ oy !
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

: downward ( x dx y dy -- x' dx' y' h rev )
    \ the line from its upper end; rev is 1 if it was reversed
    dup 0< if
        dup >r + r> negate  2swap dup >r + r> negate  2swap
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

: level-line ( x dx y dy p -- ) \ a horizontal or vertical line
    >r tuck d# 0 min + swap abs r@ +  2swap
    tuck d# 0 min + swap abs r> +  2swap rot swap pat-rect ;

: no-line? ( x0 y0 x1 y1 p -- x0 y0 x1 y1 p f )
    >r  2over outside? >r  2dup outside?  r> or
    r> swap  over 1- BOX-MOST u< 0= or ;

header line
: line ( x0 y0 x1 y1 p -- ) \ in the pattern and the mode
    no-line? if drop 2drop 2drop exit then
    >r  rot tuck - >r >r over - r> r>       ( x dx y dy )
    3rd 0= over 0= or if r> level-line exit then
    downward r> sloping-line ;

\ ---- polygons

\ A corner x y is the top left corner of pixel x y.  A pixel
\ is in a polygon if its centre is inside it, or on an edge
\ that has the inside to its right.

\ A polygon has two sides.  Both go down from its top corner,
\ one each way round its corners.  A side is nine cells, which
\ fill-poly allocates while it runs:
\   x      the first pixel of the row whose centre is at the
\          side's edge or right of it
\   e      how far right of the edge that centre is, in units
\          of 1/d of a pixel
\   b      the pixels the edge goes right, which a row down
\          subtracts from e
\   d      the rows the edge goes down
\   left   the rows of the edge still to come
\   at     the corner the edge ends at
\   by     the cells from one corner to the side's next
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

: top-corner ( first last -- c ) \ the first of the top corners
    over >r  CELL2 + swap                   ( end c ) ( R: top )
    begin 2dup xor while
        dup c-y r@ c-y < if rdrop dup >r then
        CELL2 +
    repeat
    2drop r> ;

: all-in? ( first last -- f ) \ is every corner in the limit?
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

: in-ring ( c s -- c' ) \ wraps c from one end to the other
    >r  r@ s-first @ over swap u< if drop r@ s-last @ then
    r@ s-last @ over u< if drop r@ s-first @ then
    rdrop ;

: next-corner ( s -- c )
    dup >r s-at @ r@ s-by @ +  r> in-ring ;

: settled ( x e d -- x' e' )
    \ moves x until e is from 0 to d-1
    >r
    begin dup 0< while  r@ + >r 1+ r>  repeat
    begin dup r@ < 0= while  r@ -  swap 1- swap  repeat
    rdrop ;

: settle ( x e s -- ) >r  r@ s-d @ settled  r@ s-e !  r> ! ;

: new-edge ( s -- ) \ starts the side's next edge that goes down
    >r
    begin
        r@ s-at @  r@ next-corner  dup r@ s-at !
        from-corners dup 0> 0=  ( x dx dy other? )
    while drop 2drop repeat
    r@ s-d 2dup ! 1+ !          \ d, and left after it
    r@ s-b over swap !  r@ s-d @ swap - 2/  r> settle ;

: step-edge ( s -- ) \ moves the side a row down its edge
    >r  r@ @  r@ s-e @ r@ s-b @ -  r> settle ;

: side-row ( s -- x ) \ the side's x in the next row
    dup s-left @ if dup step-edge else dup new-edge then
    d# -1 over s-left +!  @ ;

: sides-start ( first last top p -- ) \ starts both sides at top
    >r  r@ s-at !  r@ s-last !  r@ s-first !
    CELL2 r@ s-by !  d# 0 r@ s-left !
    r@ dup SIDE + SIDE cells-move
    CELL2 negate r> SIDE + s-by ! ;

: sides-row ( p -- x n ) \ the next row's left end and length
    dup side-row swap SIDE + side-row
    2dup > if swap then  over - ;

: poly-rows ( top bottom p -- )
    >r swap                                 ( end y ) ( R: p )
    begin 2dup xor while
        r@ sides-row  >r over r> pat-hline  1+
    repeat
    2drop rdrop ;

\ fill-poly takes n corners at a, an x and a y each.  The
\ polygon must turn the same way at every corner.
header fill-poly
: fill-poly ( a n -- ) \ in the pattern and the mode
    dup 0> 0= if 2drop exit then
    1- CELL2 * over +                       ( first last )
    2dup all-in? 0= if 2drop exit then
    2dup top-corner                         ( first last top )
    SIDE 2* halloc >r  r@ sides-start       ( R: sides )
    r@ s-at @ c-y  r@ s-first @ r@ s-last @ lowest-y
    r@ poly-rows
    r> SIDE 2* hgive ;
