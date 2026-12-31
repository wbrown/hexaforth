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

: drop6 ( a b c d e f -- ) 2drop 2drop 2drop ;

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
    drop6 2drop 2drop ;
[then]

\ ---- drawn, centred on the box's middle

: out-rows ( u my -- up down ) over u2/ - tuck + 1- ;

: oval-y ( xl n m y -- xl n m )
    >r  dup if
        3rd r@ 3rd pat-hline
        3rd 3rd + over -  r> 3rd pat-hline  exit
    then
    drop  2dup r> swap pat-hline  d# 0 ;

: edges ( u n next mx my -- )
    \ draws the rows u out, n pixels wide, or both ends beyond
    \ next, at least 1 pixel each end
    >r  3rd u2/ - >r  over d# 2 - min
    dup d# 1 < if drop d# 0 else over swap - u2/ then
    r> 2swap  swap >r  rot  r> r> out-rows
    2dup xor if >r oval-y r> else drop then
    oval-y drop 2drop ;

: box-mid ( x y w h -- w h mx my )
    2dup u2/ >r u2/ >r  2swap  swap r> +  swap r> + ;

W32+? [if] [else]
: beyond? ( w h -- f ) \ can cells of 16 bits not draw the box?
    dup FLAT-ROWS u< if flat-most + @ u> exit then
    2drop false ;
[then]

: no-box? ( x y w h -- x y w h f ) \ empty, or over a limit?
    2dup min d# 1 <  >r 2dup max BOX-MOST >  r> or
    >r 2over outside?  r> or
W32+? [if] [else]
    dup if exit then  drop 2dup beyond?
[then]
;

: draw-oval ( x y w h sign -- )
    >r  no-box? if rdrop 2drop 2drop exit then
    dup r> * >r  box-mid  r> -rot  >r >r >r  oval-first
    begin
        over  r@ abs  < if
            r@ abs  over >r  oval-row
            over d# 2 -  r>  3rd  r@ 0< and  false
        else  2dup d# 0 true  then
        r> r> r@  over >r  rot >r  rot >r  edges  r>
    until
    r> abs oval-drop  rdrop rdrop ;

header fill-oval
: fill-oval ( x y w h -- ) \ in the pattern and the mode
    d# 1 draw-oval ;

\ An oval's edge is its pixels that have a pixel outside the
\ oval beside, above or below them.
header frame-oval
: frame-oval ( x y w h -- ) \ draws the oval's edge
    true draw-oval ;

\ ---- lines

\ A line goes through positions each beside or diagonal to the
\ last.  A pen p pixels square has its top left on each, and
\ every pixel it covers is drawn once.

\ Drawn from its upper end, a row of the port at a time, across
\ the rows the clip leaves.  cursor-at finds the last position
\ on row m in one step, and step1 advances a row, for the
\ leading position and a trailing one behind it.

: small/mod ( u d -- r q )
    2dup d# 4 lshift u< 0= if u/mod exit then
    d# 0 >r
    begin 2dup u< 0= while tuck - swap r> 1+ >r repeat
    drop r> ;

W32+? [if] [else]
: um-small/mod ( ud u -- r q )
    over if um/mod exit then  nip small/mod ;
[then]

: line-c0 ( w h rev -- w h c0 )
    >r 2dup  2dup > if drop r> + 1- else nip r> - then ;

: line-step ( w h -- 2h dr dq w )
    over >r  dup 2* >r  small/mod swap 2* swap  r> -rot r> ;

: cursor-at ( w h c0 m -- w h e u )
    3rd over > 0= if  2drop d# 0 3rd exit  then
W32+? [if]
    swap >r  3rd * 2*  r> +  over 2* small/mod
[else]
    swap >r  3rd um* d2*  r> d# 0 d+  3rd 2* um-small/mod
[then]
    >r  invert  over 2* +  3rd r> min ;

: edge-step ( d dr e dq x -- d dr e' dq x' )
    over + >r  >r  over in-place -
    dup 0< if  >r over r> +  r>  r> 1+ exit  then
    r> r> ;

: step1 ( 2h dr dq w e u -- 2h dr dq w e' u' )
    rot >r  >r swap r>  edge-step
    r> tuck min  >r rot r> ;

: step-swap ( 2h dr dq w a b c d -- 2h dr dq w c' d' a b )
    2swap >r >r  step1  r> r> ;

: pack-xt ( xt dx -- sxt w )
    swap FARTHEST + swap
    dup 0< if negate swap invert swap then ;

: span-rows ( top bot -- y0 y1 k0 f )
    clip-rows
    rot min  >r  over max
    tuck swap -  r> swap
    >r 2dup < r> swap ;

: line-rows ( yt h p -- y0 y1 k0 f ) + over + span-rows ;

: thick-start ( w h c0 k0 d -- .. elo ulo ehi uhi wait )
    over -  dup d# 0 max >r  negate d# 0 max >r
    over >r  cursor-at
    r> r>  2swap >r >r  cursor-at
    >r >r  line-step
    r> r>  r> r>  r> ;

: thick-span ( ulo ehi uhi wait sp sxt -- ulo ehi uhi x n )
    >r >r  if  d# 0  else  3rd r@ 0< -  then
    over over -  r> abs +  r> swap >r
    dup 0< if  nip invert over -  else  +  then
    FARTHEST -  r> ;

: downward ( x dx y dy -- yt h xt dx rev )
    \ the line from its upper end; rev is 1 if it was reversed
    dup 0< if
        dup >r + r> negate  2swap
        dup >r + r> negate  d# 1
    else  2swap d# 0  then ;

: sloping-line ( yt h rev p xt dx -- )
    pack-xt  swap >r  swap >r  swap >r
    over  r> line-c0  3rd 3rd >
    r> dup rot  if dup negate else 1- over then  >r
    >r >r >r  2swap  r> -rot  r>  line-rows 0= if
        rdrop rdrop rdrop  drop 2drop 2drop drop exit
    then  r>  2swap >r >r  thick-start  >r
    begin
        r> r> r> r> r@  over >r rot >r rot >r  3rd >r
        thick-span  r> -rot  r> dup 1+ >r  swap pat-hline
        r> dup r@ xor  while  >r  >r step-swap r>
        ?dup if 1- >r 2swap else false >r step-swap then
    repeat
    rdrop rdrop rdrop  drop6 2drop 2drop ;

: level-span ( c dc p -- c' n )
    >r  tuck d# 0 min +  swap abs r> + ;

: level-line ( x dx y dy p -- ) \ a horizontal or vertical line
    dup >r  level-span  2swap  r> level-span
    2swap rot swap pat-rect ;

: no-line? ( x0 y0 x1 y1 p -- x0 y0 x1 y1 p f )
    >r  2over outside? >r  2dup outside?  r> or
    r> swap  over 1- BOX-MOST u< 0= or ;

header line
: line ( x0 y0 x1 y1 p -- ) \ in the pattern and the mode
    no-line? if drop 2drop 2drop exit then
    >r  rot tuck - >r >r over - r> r>       ( x dx y dy )
    3rd 0= over 0= or if r> level-line exit then
    downward  r> 2swap  sloping-line ;

\ ---- polygons

\ A corner x y is the top left corner of pixel x y.  A pixel
\ is in a polygon if its centre is inside it, or on an edge
\ that has the inside to its right.

\ A polygon has two sides, one each way round its corners from
\ its top corner, walked across the rows the clip leaves.  Both
\ sides stay on the data stack, six cells each:
\   d, dr, dq   rows the edge goes down, and its whole step and
\               remainder to the right
\   e, x        remainder, and the first pixel at or right of
\               the edge
\   at          the corner the edge ends at

: c-y ( c -- y )
    1+ @  port-pair @ if oy @ + d# -2 and oy @ - then ;

: from-corners ( c c' -- x dx dy )
    over @ -rot  over @ over @ swap - -rot  c-y swap c-y - ;

: poly-bounds ( first last -- top bot ok? )
    over dup >r  c-y >r  CELL2 + swap
    begin 2dup xor while
        dup @ over c-y  2dup outside? if
            2drop 2drop  r> r> false exit
        then
        nip  dup r> max  swap
        r> dup c-y  rot > if drop over then
        >r >r  CELL2 +
    repeat
    2drop  r> r> swap true ;

: edge-start ( x0 dx d skip -- d dr e dq x )
    2swap swap >r  swap 2* 1+ >r  dup abs >r
    dup 0<  tuck xor  3rd small/mod  rot dup >r  xor
    swap  r@ if invert 3rd + then  swap
W32+? [if]
    3rd  r>  r> r> *  rot dup >r  rot dup >r
    over 1- swap -  rot +  swap 2* small/mod
[else]
    3rd  r>  r> r> um*  2swap
    over >r  >r  dup 2*  swap 1- r@ -
    swap >r  d# 0 d+  r> um-small/mod
[then]
    swap u2/  r> r> swap if drop swap negate
    else swap invert + swap then  r> +  >r swap r> ;

: ring-step ( first last c by -- first last c' )
    0< if
        3rd over = if drop dup exit then  CELL2 - exit
    then
    2dup = if drop over exit then  CELL2 + ;

: find-edge ( first last y by top -- x0 dx d skip cy )
    rot >r  swap >r
    begin
        dup r@  swap >r  ring-step
        dup c-y  r> swap  r> swap  r@ > 0=
    while >r drop repeat
    drop  2swap 2drop
    r> over c-y - >r
    over c-y >r  swap from-corners
    r> r> swap ;

: edge-at ( first last y by top -- d dr e dq x cy )
    find-edge >r
    port-pair @ if u2/ swap u2/ swap then
    edge-start  r> ;

: poly-hline ( x1 x2 rowa sy -- rowa' sy' )
    nip  -rot  2dup > if swap then  over -  rot
    dup 1+ >r  oy @ - swap
    port-pair @ if
        3dup pat-hline  swap 1+ swap pat-hline  d# 0 r> 1+ exit
    then
    pat-hline  d# 0 r> ;

: band-start ( first last top y yendA -- .. syend rowa sy )
    >r >r  3dup  r@ d# 1 rot edge-at
    r> swap  r> min
    oy @ tuck +  -rot +
    port-pair @ if d# -2 and swap 1+ d# -2 and swap then
    d# 0 swap ;

: next-fp1 ( f l top c1 c2 y -- f l top c1' c2 y )
    swap >r >r  dup r@ = if
        drop  3dup  r@ true rot find-edge  set-fp1
    then  r> r> swap ;

: next-fp2 ( f l top c1 c2 y -- f l top c1 c2' y )
    2dup = if
        nip  swap >r >r  3dup  r@ d# 1 rot find-edge  set-fp2
        r> r> -rot
    then ;

: fp-poly-rows ( first last top y0 y1 -- )
    >r  dup dup
    begin
        next-fp1 next-fp2
        >r  2dup min  r> swap  r@ min
        tuck fp-band
        dup r@ < 0=
    until  2drop 2drop 2drop rdrop ;

W32+? [if] W64? [if] [else]

: next-b1 ( f l top c1 c2 y -- f l top c1' c2 y )
    swap >r >r  dup r@ = if
        drop  3dup  r@ true rot edge-at  set-b1
    then  r> r> swap ;

: next-b2 ( f l top c1 c2 y -- f l top c1 c2' y )
    2dup = if
        nip  swap >r >r  3dup  r@ d# 1 rot edge-at  set-b2
        r> r> -rot
    then ;

: b32-poly-rows ( first last top y0 y1 -- )
    >r  dup dup
    begin
        next-b1 next-b2
        >r  2dup min  r> swap  r@ min
        tuck b32-band
        dup r@ < 0=
    until  2drop 2drop 2drop rdrop ;

[then] [then]

: slow-poly-rows ( first last top y0 y1 -- )
    >r begin
        >r  3dup  r@ true rot edge-at
        r> swap  r@ min
        2swap >r >r  2swap >r >r  rot >r
        band-start  rot >r
        begin
            r>  r> r> r> r> r>  dup >r edge-step r>
            swap >r  swap >r  swap >r  swap >r  swap >r
            swap >r  swap >r  swap >r  >r
            dup >r edge-step r>  r> r> r>  poly-hline  dup r@ =
        until
        drop6 drop  r> oy @ -  rdrop rdrop rdrop rdrop rdrop
        dup r@ <
    while repeat  2drop 2drop rdrop ;

: poly-rows ( first last top y0 y1 -- )
    rot >r  2over 2over poly-fast? if
        r> -rot
W64? [if]
        fp-poly-rows exit
[else] W32+? [if]
        port-pair @ if fp-poly-rows else b32-poly-rows then exit
[else]
        fp-poly-rows exit
[then] [then]
    then
    r> -rot slow-poly-rows ;

\ fill-poly takes n corners at a, an x and a y each.  The
\ polygon must turn the same way at every corner.
header fill-poly
: fill-poly ( a n -- ) \ in the pattern and the mode
    dup d# 1 < if 2drop exit then
    1- CELL2 * over +
    2dup poly-bounds 0= if 2drop 2drop exit then
    over c-y swap  span-rows nip 0= if
        2drop drop 2drop exit
    then  poly-rows ;
