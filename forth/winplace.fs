\ winplace.fs - where an application's window goes on the screen

\ A window's place is four cells: how far across and down the
\ screen its corner is, in percent, and its width and height.
\ It is never so high that no title shows between it and the
\ menu bar.

: percent ( n p -- n' ) um* d# 100 um/mod nip ;

\ from `at` or before it, so that size ends by the edge; in the
\ middle, if size is more than there is
: kept-in ( at size edge -- at' )
    swap -  dup 0< if nip 2/ exit then  min ;

\ from x or before it, so that inside the frame the characters
\ at char-xy are at a multiple of 8 on the screen
: lined-up ( x -- x' )
    d# 0 d# 0 char-xy drop 1+ >r  r@ +  d# 7 invert and  r> - ;

header placed
: placed ( a -- x y w h ) \ where that is, on this screen
    >r
    fb-w @ r@ @ percent  r@ CELL2 + @  fb-w @ kept-in  lined-up
    r@ c# 3 + @  fb-h @ d# 34 -  min               ( x h )
    fb-h @ r@ 1+ @ percent  over fb-h @ kept-in  d# 20 max
    swap  r> CELL2 + @ swap
;
