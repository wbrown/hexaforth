\ chars.fs - text in cells: a character stored, and counted
\ strings

\ Text is a cell, which character from there is its first, and
\ how many it has.  A counted string starts at a cell, and the
\ first character of that is how many come after it.  The
\ kernel has char@ and type-chars.

nearby
header char!
: char! ( c a bit -- ) \ that many bits into a's cells
    PXSHIFT over swap rshift >r  over r> + >r   ( R: a' )
    PXMASK and nip                              ( c s )
    h# ff over lshift >r  lshift                ( c' ) ( R: a' m )
    r> invert r@ @ and or  r> !
;

header ctext
: ctext ( cstr -- a i u ) \ of a counted string
    d# 1 over @ h# ff and
;

header char-add
: char-add ( c cstr -- ) \ onto the end of a counted string
    d# 1 over +!  dup @ h# ff and d# 3 lshift char! ;

header ctype
: ctype ( cstr -- ) \ a counted string, typed
    ctext type-chars ;
nearby-end
