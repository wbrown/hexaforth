\ shapes.fs - ovals and lines, drawn in the port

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

\ ---- lines

\ A line goes from place to place, each beside the last or at a
\ corner of it, and a pen of p by p pixels has its top left on
\ each.  Every pixel the pen covers is drawn once.  adx and h
\ are how many columns and rows it goes.  Along a line to the
\ left, a column is counted as minus its x, so u always grows.

: sign ( n -- 1|-1 ) 0< 2* 1+ ;

: to-last ( u t h -- u' t' ) \ to the last place in the row
    2* >r
    begin dup 0> while  r@ -  swap 1+ swap  repeat
    rdrop ;

: to-next ( u t adx h -- u' t' ) \ from there to the next row
    >r  2dup + r@ + 0< if rdrop 2* + exit then
    r> - 2* +  swap 1+ swap ;

: line-start ( u adx h xt -- xt u t adx h )
    -rot 2dup 2* - -rot  >r >r rot swap r> r> ;

\ xt ( i*x first last -- j*x ) is run for each row
: path-rows ( i*x u adx h xt -- j*x )
    >r  3rd 3rd +  r> swap >r  line-start
    dup negate >r                           ( R: end -rows )
    begin r@ while
        swap >r dup >r  3rd >r to-last  ( R: ... adx h first )
        r> swap >r  swap dup >r  rot dup >r execute
        r> r> r> r> r> swap                 ( xt u t adx h )
        2dup >r >r to-next r> r>
        r> 1+ >r
    repeat
    rdrop  2drop drop r> rot execute ;

\ The same for a pen d and one more high.  Two go along the
\ line, g being d rows behind l.  A row the pen covers is from
\ the first place in g's row to the last in l's.

: lead-last ( lu lt adx h -- lu' lt' adx h )
    swap >r dup >r to-last r> r> swap ;
: lead-next ( lu lt adx h -- lu' lt' adx h )
    2dup >r >r to-next r> r> ;
: behind ( gu gt lu lt adx h -- lu lt gu gt adx h )
    >r >r 2swap r> r> ;
\ xt, run for the row they are at
: swept-row ( i*x xt gu gt lu lt adx h -- j*x xt ... h )
    >r >r >r dup >r  swap >r over >r  rot dup >r execute
    r> r> r> r> r> r> r> ;

: swept-rows ( i*x u adx h d xt -- j*x )
    >r >r  3rd 3rd +  r> r> rot >r  swap >r  line-start
    2over 2swap  dup negate r> swap >r >r   ( R: end -rows d )
    begin
        r> r@ swap >r if lead-last else
            2swap 2drop  r> r> r@ -rot >r >r  d# 0 2swap
        then
        swept-row  dup r@ +
    while
        r> r@ swap >r if lead-next  r> r> 1+ >r >r then
        r@ 0> 0= if behind lead-last lead-next behind then
        r> 1- >r
    repeat
    rdrop rdrop rdrop  2drop 2drop 2drop drop ;

: right-run ( sy p y first last -- sy p y' )
    over - >r 3rd r> +  >r over r> pat-hline  3rd + ;
: left-run ( sy p y first last -- sy p y' )
    tuck swap - >r negate 3rd r> +
    >r over r> pat-hline  3rd + ;

: right-1 ( sy y first last -- sy y' )
    over - 1+ >r  over r> pat-hline  over + ;
: left-1 ( sy y first last -- sy y' )
    tuck swap - 1+ >r negate  over r> pat-hline  over + ;

\ s is below 0 while the next row's pixel is right below this
\ one's.  A row adds a to s then, and b if it steps across too.
: steep-start ( y x dx dy -- sx sy x y s -rows a b )
    2dup sign swap sign swap  2swap abs swap abs
    2*  2dup swap - -rot  2dup swap 2* -   ( ... sx sy s h a b )
    rot negate 1- -rot
    >r >r >r >r  2swap swap  r> r> r> r> ;

: steep-line ( y x dx dy -- ) \ of one pixel to a row
    steep-start >r >r >r        ( sx sy x y s ) ( R: b a -rows )
    begin
        >r  2dup d# 1 pat-hline  3rd +  r>
        dup 0< if
            r> r@ swap >r +
        else
            r> r> r@ -rot >r >r +
            >r >r 3rd + r> r>
        then
    r> 1+ dup >r 0= until
    rdrop rdrop rdrop  2drop 2drop drop ;

: level-line ( y x dx dy p -- ) \ or an upright one
    >r >r  dup >r d# 0 min + swap  r> r>    ( x y dx dy )
    rot over d# 0 min + -rot
    abs r@ + swap abs r> + swap pat-rect ;

: u-start ( x dx -- u adx left? ) \ how the columns are counted
    dup 0< if abs swap negate swap true else false then ;

: line-args ( y x dx dy -- sy y h x dx )
    rot >r  rot over sign swap  2swap abs r> rot ;

: shallow-line ( y x dx dy -- ) \ of one pixel, by its rows
    line-args u-start  >r rot r>          ( sy y u adx h left? )
    if ['] left-1 else ['] right-1 then
    path-rows 2drop ;

: thick-line ( y x dx dy p -- )
    dup 1- >r  >r line-args r>              ( sy y h x dx p )
    -rot >r >r  swap >r
    swap 3rd 0< if over + 1- then           ( sy p y' )
    r> r> r> u-start  >r rot r>  r> swap    ( ... h d left? )
    if ['] left-run else ['] right-run then
    swept-rows 2drop drop ;

\ in the pattern and the mode
header line
: line ( x0 y0 x1 y1 p -- )
    dup 0> 0= if drop 2drop 2drop exit then
    >r  rot tuck -  >r -rot over -  r>      ( y0 x0 dx dy )
    2dup 0= swap 0= or if r> level-line exit then
    r@ 1- if r> thick-line exit then
    rdrop  2dup abs swap abs <
    if shallow-line else steep-line then ;
