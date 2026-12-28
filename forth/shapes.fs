\ shapes.fs - ovals, drawn in the port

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
\ of n takes (n-2) h^2 from it.  k is 2-n.

: first-u ( h -- u ) d# 1 and d# 2 swap - ;

: oval-start ( w h -- k over h u w )
    over >r  dup first-u >r                 ( w h ) ( R: w u )
    2dup dup * swap 2* 1- *                 ( w h hh[2w-1] )
    r@ 1- if 3rd dup * - then
    2/ 2/ negate                            ( w h over )
    swap rot d# 2 swap -                    ( over h k )
    -rot  r> r> ;

: narrower ( k over h -- k' over' ) \ until none is over
    >r
    begin 2dup 0> swap 0< and while
        over r@ * r@ * +  swap d# 2 + swap
    repeat
    rdrop ;

\ xt ( i*x n -- j*x ) is run with the pixels of each row, from
\ the middle out, or of each two, one each side of the middle.
\ The middle row has all w.
: oval1-rows ( i*x w h xt -- j*x )
    -rot >r 2dup >r >r  swap execute  r> r> r>
    oval-start                              ( xt k over h u w )
    begin >r 2dup > while
        dup r@ * r@ *  swap d# 2 + >r       ( xt k over h more )
        swap dup >r  -rot + swap narrower
        >r dup >r  d# 2 swap -  over >r  swap execute
        r> r> r>  r> r> r>
    repeat
    rdrop 2drop 2drop drop ;

\ ---- with cells of 16 bits it takes two of them, unless the
\ box is small

W32+? [if]
header oval-rows
: oval-rows ( i*x w h xt -- j*x ) oval1-rows ;
[then]

#25 constant SMALL-OVAL     \ sides for which one cell is enough

W32+? [if] [else]
\ Two cells each: l is what the right side has over the left, a
\ quarter of it.  A row further out adds e to l, and ee to e; 2
\ less of n adds g to l, and gg to g.
: d* ( lo hi n -- lo' hi' ) tuck * >r um* r> + ;
: squared ( n -- lo hi )
    dup d# 256 < if dup * d# 0 exit then  dup um* ;
: minus-twice ( lo hi -- lo' hi' ) 2dup d+ dnegate ;
: over-d+ ( a b -- a a+b ) >r >r 2dup r> r> d+ ;
: added ( dd d l -- dd d' l' ) \ d to l, and dd to d
    over-d+ >r >r  over-d+  r> r> ;
[then]

W32+? [if] [else]
: oval2-start ( w h -- ee e gg g l k )
    over >r >r  squared 2dup minus-twice 2swap dnegate
    r@ first-u 1- if 2over 2swap else d# 0 d# 0 then
    r> squared  2swap 2over                 ( ee e hh l' hh )
    r@ 2* 1- d* d+ d2/ d2/  2swap           ( ee e l hh )
    2dup minus-twice  2swap r@ d# 2 - d*
    >r >r 2swap r> r> 2swap  d# 2 r> - ;
[then]

W32+? [if] [else]
: oval2-row ( ee e gg g l k -- ee e' gg g' l' k' ) \ one further
    >r  2swap >r >r 2swap >r >r  added
    r> r> 2swap r> r> 2swap
    begin dup 0< r@ 0< and while added r> d# 2 + >r repeat
    r> ;
[then]

W32+? [if] [else]
: oval2-rows ( i*x w h xt -- j*x )
    -rot >r 2dup >r >r  swap execute  r> r> r>
    dup 1- u2/ negate >r  oval2-start       ( R: -rows )
    begin r@ while
        r> 1+ >r  oval2-row
        dup >r  d# 2 swap -                 ( xt ee e gg g l n )
        swap >r swap >r  swap >r swap >r  swap >r swap >r
        swap >r swap >r  swap >r swap >r
        over >r swap execute
        r>  r> r>  r> r>  r> r>  r> r>  r> r>  r>
    repeat
    rdrop  2drop 2drop 2drop 2drop 2drop 2drop ;
[then]

W32+? [if] [else]
header oval-rows
: oval-rows ( i*x w h xt -- j*x )
    >r 2dup max SMALL-OVAL > r> swap
    if oval2-rows else oval1-rows then ;
[then]

\ ---- drawn: up and down are the two rows, and x2 is twice the
\ middle

: at-row ( row x n -- row ) rot dup >r swap pat-hline r> ;

: at-both ( up down x n -- up down ) \ or the one middle row
    2over = if at-row exit then
    2dup >r >r  at-row swap  r> r> at-row swap ;

: outward ( up down -- up' down' ) 1+ swap 1- swap ;

: fill-row ( up down x2 n -- up' down' x2 )
    over >r  tuck - 2/ swap at-both outward  r> ;

: oval-box ( x y w h -- up down x2 w h )
    2dup >r >r  rot                         ( x w h y )
    over 1- u2/ over +  -rot swap u2/ +     ( x w up down )
    2swap swap 2* +  r> r> ;

: no-box? ( x y w h -- x y w h f ) 2dup min 0> 0= ;

header fill-oval
: fill-oval ( x y w h -- ) \ in the pattern and the mode
    no-box? if 2drop 2drop exit then
    oval-box ['] fill-row oval-rows  2drop drop ;

\ of a row of n, the pixels past the ends of the next row out,
\ and at least the first and the last
: edge-row ( up down x2 n next -- up' down' x2 )
    over d# 2 - min
    dup 0> 0= if drop fill-row exit then
    3rd >r                                  ( R: x2 )
    over swap - u2/ >r  tuck - 2/ r>        ( n left each )
    2dup >r >r  - +  r> r>              ( right left each )
    rot over >r >r at-both  r> r> at-both
    outward r> ;

\ n is 0 before the first row
: frame-row ( up down x2 n next -- up' down' x2 next )
    over 0= if nip exit then
    dup >r edge-row r> ;

\ the pixels of it that have one outside it beside, above or
\ below them
header frame-oval
: frame-oval ( x y w h -- )
    no-box? if 2drop 2drop exit then
    oval-box  >r >r d# 0 r> r>
    ['] frame-row oval-rows  d# 0 edge-row  2drop drop ;
