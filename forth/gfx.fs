\ gfx.fs - rectangles in plain white and black

\ White for true, black for false: it is left as the pattern.

header hline : hline ( on? x y n -- )
    >r >r >r solid r> r> r> pat-hline ;

header fill-rect : fill-rect ( on? x y w h -- )
    >r >r >r >r solid r> r> r> r> pat-rect
;

: frame-h ( x y w h -- ) \ the top and the bottom
    >r >r 2dup r@ pat-hline  ( x y ) ( R: h w )
    r> swap r> + 1- swap pat-hline
;

: frame-v ( x y w h -- ) \ the left and the right
    swap >r >r 2dup d# 1 r@ pat-rect  ( x y ) ( R: w h )
    r> r> >r rot r> + 1- -rot         ( x' y h )
    d# 1 swap pat-rect
;

header frame-rect : frame-rect ( on? x y w h -- )
    >r >r >r >r solid r> r> r> r>
    2over 2over frame-h frame-v
;

\ sb-begin sends emit to a buffer, sb-end puts it back, and
\ sb-draw draws the buffer: a counted string

create sbuf #64 allot
create sb-old 0 ,

header sb : sb ( -- a i u ) \ what was sent
    sbuf ctext ;

: sb-emit ( c -- )
    sbuf @ h# ff and d# 63 < if sbuf char-add else drop then
;

header sb-begin : sb-begin ( -- )
    d# 0 sbuf !  'emit @ sb-old !  ['] sb-emit 'emit ! ;
header sb-end : sb-end   ( -- ) sb-old @ 'emit ! ;
header sb-draw : sb-draw  ( x y -- )
    >r >r sb r> r> draw-chars ;

\ characters of 8 by 16 pixels, from 2 in from the corner
header char-xy : char-xy ( col row -- x y )
    d# 4 lshift d# 2 +  swap d# 3 lshift d# 2 +  swap ;
