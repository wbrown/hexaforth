\ shufflepuck.fs - Shufflepuck Cantina: a puck between two
\ paddles on a table, seen from its near end

\ The table is 4 feet by 8, and a unit is a 64th of a foot: x is
\ across from the left, and z along from the near end.  Places
\ are in 32nds of a unit, and speeds in 512ths of a unit a
\ millisecond.  Half the width is 2^7 units, and 2^12 places.
#128 constant HALF-WIDE
#512 constant TABLE-LONG
#256 constant EYE-BACK  \ the player's eye: behind the near end,
#160 constant EYE-UP    \ and above the table
#9 constant RADIUS      \ the puck's,
#3 constant PUCK-UP     \ and its height
#6 constant RAIL-UP

#24 constant PADDLE-HALF    \ half the paddle's width,
#16 constant PADDLE-UP      \ its height,
#2 constant PADDLE-EDGE     \ and how thick its edge is
#20 constant PADDLE-BACK    \ the nearest it comes: the puck
                            \ has room behind it

#16 constant SHORTEST   \ the fewest milliseconds to a frame,
#50 constant LONGEST    \ and the most things move in one
#640 constant FASTEST   \ the puck's speeds, and the least it
#100 constant SLOWEST   \ leaves a paddle with
#120 constant RIVAL-FASTEST     \ the rival's speed across

create puck 0 , 0 , 0 , 0 ,     \ x, its speed, z, its speed

\ a paddle is the same, and then what it covers
create paddle 0 , 0 , 0 , 0 ,   0 , 0 ,  0 , 0 , 0 , 0 ,
create rival  0 , 0 , 0 , 0 ,   0 , 0 ,  0 , 0 , 0 , 0 ,

create halves 0 ,   \ half the table's width at each z in pixels
create rows 0 ,     \ and the row of the screen
create aims 0 ,     \ the place each row of the near half shows
create pucks 0 ,    \ a record for each width the puck has
create puck-widest 0 ,  \ half its width at the near end

\ what a thing covers: a bitmap, and where it is, x y w h
create puck-under 0 , 0 ,  0 , 0 , 0 , 0 ,

create rally-room 0 , 0 ,  \ its memory's start, or 0; its end
create rally-then 0 ,   \ the time of the frame before

\ ---- the table as the eye sees it

: middle    ( -- x ) fb-w @ u2/ ;
: near-half ( -- n ) fb-w @ d# 15 * d# 5 rshift ;
: near-row  ( -- y ) fb-h @ d# 15 * d# 4 rshift ;

: near-px ( n -- n' ) \ units as pixels, at the near end
    near-half um* HALF-WIDE um/mod nip ;

: horizon ( -- y ) \ the row that is level with the eye
    near-row EYE-UP near-px - ;

: shrunk ( n z -- n' ) \ n pixels at the near end, seen at z
    >r EYE-BACK um*  r> EYE-BACK + um/mod nip ;

\ half the table's width at z, and the row of the screen
: eye-half ( z -- n ) near-half swap shrunk ;
: eye-row  ( z -- y ) EYE-UP near-px swap shrunk horizon + ;
: far-row  ( -- y ) TABLE-LONG 1- eye-row ;

: half-at ( z -- n ) halves @ + @ ;    \ the same, from halves
: row-at  ( z -- y ) rows @ + @ ;      \ and rows

: depths ( -- ) \ halves and rows
    TABLE-LONG halloc halves !  TABLE-LONG halloc rows !
    d# 0
    begin dup TABLE-LONG xor while
        dup eye-half  over halves @ + !
        dup eye-row   over rows @ + !
        1+
    repeat
    drop
;

: half-row ( -- y ) \ the row of the table's middle
    TABLE-LONG u2/ row-at ;

: row-z ( y -- z ) \ the place that row shows
    horizon - >r
    EYE-BACK d# 5 lshift  near-row horizon -  um*
    r> um/mod nip  EYE-BACK d# 5 lshift -
;

: aims-made ( -- )
    near-row 1+ half-row -  dup halloc aims !
    d# 0                                    ( n i )
    begin 2dup xor while
        dup half-row + row-z  over aims @ + !  1+
    repeat
    2drop
;

: seen ( n z -- n' ) \ n units at z in pixels
    half-at * d# 7 rshift ;

\ the product is of two halves of the place, so it fits a cell
: across ( x z -- x' ) \ a place at z as a column of the screen
    half-at >r
    dup d# 6 rshift r@ *  swap d# 63 and r@ * d# 6 rshift +
    d# 6 rshift  r> - middle +
;

: row-half ( y -- n ) \ half the table's width at a row
    horizon - near-half um*  near-row horizon - um/mod nip ;

: centred ( on? y half -- ) \ a line as far to each side
    >r  middle r@ - swap  r> 2* hline ;

: railed ( half -- half' ) dup d# 5 rshift + ;

: table-row ( y -- ) \ white between black rails
    dup row-half                            ( y half )
    2dup railed  false -rot centred
    true -rot centred
;

: bar ( y h half -- ) \ black, h rows from y
    >r >r
    false middle r> r@ swap >r - rot        ( on? x y )
    r> r> 2* swap fill-rect
;

: far-bar ( -- ) \ the far rail, which stands on the table
    RAIL-UP near-px TABLE-LONG 1- shrunk
    far-row over - swap  far-row row-half railed bar
;
: near-bar ( -- ) \ the table's near side
    near-row RAIL-UP near-px  near-half railed bar ;

: table-draw ( -- )
    p-gray pattern !  copy-mode
    d# 0 d# 0 fb-w @ fb-h @ pat-rect
    near-row far-row
    begin 2dup xor while  dup table-row 1+  repeat
    2drop
    far-bar near-bar
    TABLE-LONG u2/ false  over eye-row  rot eye-half centred
;

\ ---- what a thing on the table covers

: cover-x ( cover -- n ) CELL2 + @ ;
: cover-y ( cover -- n ) c# 3 + @ ;
: cover-w ( cover -- n ) c# 4 + @ ;
: cover-h ( cover -- n ) c# 5 + @ ;
: cover-box ( cover -- x y w h )
    >r  r@ cover-x  r@ cover-y  r@ cover-w  r> cover-h ;

: cover-made ( w h cover -- ) \ room for a box that size
    >r  swap 1- PXSHIFT rshift CELL2 +      ( h cells )
    tuck * halloc r@ !  r> 1+ !
;

: covered ( x y w h cover -- ) \ what is there is kept
    >r  r@ c# 5 + !  r@ c# 4 + !  r@ c# 3 + !  r@ CELL2 + !
    r> dup cover-box keep-bits
;

: uncovered ( cover -- ) dup cover-box put-bits ;
: bare ( cover -- ) \ it covers nothing
    d# 0 over c# 4 + !  d# 0 swap c# 5 + ! ;

\ ---- the puck's pictures, made on the screen

\ There is one for each width in pixels, and a record of it:
\ half its width, half the height of its outline, all its rows,
\ and two bitmaps: its outline filled, and its black.
: puck-half  ( rec -- n ) @ ;
: puck-flat  ( rec -- n ) 1+ @ ;
: puck-rows  ( rec -- n ) CELL2 + @ ;
: puck-mask  ( rec -- bitmap ) c# 3 + ;
: puck-black ( rec -- bitmap ) c# 5 + ;
: puck-edge  ( rec -- n ) \ how high its side is
    dup puck-rows swap puck-flat 2* 1+ - ;

: width-at ( z -- n ) \ half the puck's width in pixels
    half-at RADIUS *  HALF-WIDE u2/ +  d# 7 rshift ;
: widest    ( -- n ) puck-widest @ ;
: narrowest ( -- n ) TABLE-LONG 1- width-at ;

\ every picture is as wide as the widest, with its middle there
: sprite-w ( -- n ) widest 2* 1+ ;
: sprite-cells ( -- n ) \ the cells of a row
    sprite-w 1- PXSHIFT rshift 1+ ;

\ a circle on the table, n to each side, is this far up and down
: flat ( n -- n' )
    dup *  EYE-UP 2* um*  widest EYE-BACK * um/mod nip
    1+ u2/ ;

: root ( n -- r ) d# 0 begin 1+ 2dup dup * < until nip 1- ;

: reach ( rx ry dy -- n ) \ half an oval's width at row dy of it
    2* dup * >r  2* 1+ dup *  swap dup *    ( h w ) ( R: d )
    tuck r> um* rot um/mod nip  - root
;

: oval-row ( y rx ry dy -- )
    dup >r reach  swap r> + swap            ( y n )
    widest over -  -rot  2* 1+ pat-hline
;

: oval ( y rx ry -- ) \ filled, its middle at row y
    dup negate
    begin
        2over 2over oval-row
        1+ 2dup <
    until
    2drop 2drop
;

: puck-ovals ( y rec -- ) dup puck-half swap puck-flat oval ;

: puck-side ( rec -- ) \ all of it, black
    >r  false solid
    r@ puck-flat r@ puck-ovals
    r@ puck-flat r@ puck-edge +  r@ puck-ovals
    widest r@ puck-half -  r@ puck-flat
    r@ puck-half 2* 1+  r> puck-edge  pat-rect
;

: puck-top ( rec -- ) \ white inside a black edge
    true solid
    dup puck-flat  over puck-half d# 2 -
    rot puck-flat 1- d# 0 max  oval
;

: kept ( bitmap rows -- ) \ what is at the screen's top left
    sprite-cells over * halloc  rot tuck !  ( rows bitmap )
    sprite-cells over 1+ !
    swap >r  d# 0 d# 0 sprite-w r> keep-bits
;

: size-made ( n rec -- ) \ the puck n pixels to each side
    >r  dup r@ !  dup flat r@ 1+ !
    PUCK-UP * RADIUS u/mod nip  r@ puck-flat 2* 1+ +
    r@ CELL2 + !
    true d# 0 d# 0 sprite-w r@ puck-rows fill-rect
    r@ puck-side  r@ puck-mask r@ puck-rows kept
    r@ puck-top   r@ puck-black r> puck-rows kept
;

: size-rec ( n -- rec ) \ of the puck n pixels to each side
    narrowest - d# 3 lshift pucks @ + ;

: pucks-made ( -- )
    d# 0 width-at puck-widest !
    widest 1+ narrowest - d# 3 lshift halloc pucks !
    widest 1+ narrowest
    begin 2dup xor while
        dup dup size-rec size-made  1+
    repeat
    2drop
    sprite-w  widest size-rec puck-rows  puck-under cover-made
;

\ ---- the puck on the screen

: puck-z ( -- z ) puck CELL2 + @ d# 5 rshift ;

: puck-box ( rec -- x y w h )
    >r
    puck @ puck-z across  r@ puck-half -
    puck-z row-at  r@ puck-flat 1+ +  r@ puck-rows -
    r@ puck-half 2* 1+  r> puck-rows
;

: puck-part ( rec bitmap -- )
    widest rot puck-half -  d# 0  puck-under cover-box
    copy-bits ;

: puck-on ( -- ) \ what it covers is kept, and it is drawn
    puck-z width-at size-rec >r
    r@ puck-box puck-under covered
    bic-mode  r@ dup puck-mask puck-part
    or-mode   r> dup puck-black puck-part
    copy-mode
;

\ ---- a paddle on the screen: a pane of glass, on its edge

: pad-z     ( pad -- z ) CELL2 + @ d# 5 rshift ;
: pad-under ( pad -- cover ) c# 4 + ;

: pad-wide ( z -- n ) PADDLE-HALF swap seen 2* 1+ ;
: pad-tall ( z -- n ) PADDLE-UP swap seen ;

: pad-room ( z pad -- ) \ to keep what it covers there
    >r  dup pad-wide  swap pad-tall  r> pad-under cover-made ;

: pad-box ( pad -- x y w h )
    dup @ swap pad-z >r                     ( place ) ( R: z )
    r@ across  r@ pad-wide                  ( mid w )
    tuck u2/ -  swap                        ( x w )
    r@ row-at 1+  r@ pad-tall -  swap  r> pad-tall
;

: edge-row ( y n cover -- ) \ black, n rows of it from y
    >r  false r@ cover-x 2swap  r> cover-w swap  fill-rect ;

: edge-side ( x n cover -- ) \ black, n columns of it from x
    >r  false -rot  r@ cover-y swap  r> cover-h  fill-rect ;

: edges ( n cover -- ) \ a black edge n pixels thick inside it
    >r
    r@ cover-y  over r@ edge-row
    r@ cover-y r@ cover-h + over -  over r@ edge-row
    r@ cover-x  over r@ edge-side
    r@ cover-x r@ cover-w + over -  swap r> edge-side
;

: pad-kept ( pad -- ) \ what it covers is kept
    dup >r  pad-box r> pad-under covered ;
: pad-edged ( pad -- )
    >r  PADDLE-EDGE r@ pad-z seen d# 1 max  r> pad-under edges ;

: pad-on  ( pad -- ) dup pad-kept pad-edged ;
: pad-off ( pad -- ) pad-under uncovered ;

: rival-on ( -- ) \ white, to be seen against the gray
    rival pad-kept
    true rival pad-under cover-box fill-rect
    rival pad-edged ;

: puck-off ( -- ) puck-under uncovered ;

\ ---- the three of them, the farthest drawn first

\ the rival is always farther than the player
: past-player? ( -- f ) paddle pad-z puck-z < ;
: past-rival?  ( -- f ) rival pad-z puck-z < ;

: all-on ( -- )
    past-rival? if puck-on rival-on paddle pad-on exit then
    rival-on
    past-player? if puck-on paddle pad-on exit then
    paddle pad-on puck-on
;

: all-off ( -- ) \ the last drawn first
    past-rival? if
        paddle pad-off rival pad-off puck-off exit
    then
    past-player? if paddle pad-off puck-off
    else puck-off paddle pad-off then
    rival pad-off
;

\ ---- the puck's motion

: sixteenth ( n -- n' )
    dup 0< if negate d# 4 rshift negate exit then
    d# 4 rshift ;

\ a place and its speed, after ms more: it turns back at lo and
\ at hi
: moved ( ms lo hi a -- )
    >r  rot r@ 1+ @ * sixteenth  r@ @ +     ( lo hi p )
    2dup < if
        swap 2* swap - nip
        r@ 1+ @ abs negate r@ 1+ !  r> !  exit
    then
    nip 2dup > if
        swap 2* swap -  r@ 1+ @ abs r@ 1+ !
    else nip then
    r> !
;

: between ( n -- lo hi ) \ the puck's places on a table n units
    RADIUS - d# 5 lshift  RADIUS d# 5 lshift swap ;

: puck-moved ( ms -- )
    dup  HALF-WIDE 2* between puck moved
    TABLE-LONG between puck CELL2 + moved
;

: puck-served ( -- ) \ from the middle of the table, nearer
    HALF-WIDE d# 5 lshift puck !  d# 90 puck 1+ !
    TABLE-LONG d# 4 lshift puck CELL2 + !
    d# -160 puck c# 3 + !
;

\ ---- the paddle's motion: it stands where the pointer is

: held-in ( n m -- n' ) \ no farther than m from zero
    tuck min swap negate max ;

\ The answer has 13 bits, with a one before them until they are
\ all there; twice d or more is the most they hold.
: parted ( n d -- q ) \ n over d, in 4096ths
    >r  d# 1                                ( n q ) ( R: d )
    begin
        2*  over r@ u< 0= if 1+ swap r@ - swap then
        swap 2* swap  dup d# 13 rshift
    until
    rdrop nip  d# 8191 and
;

: aimed-z ( y -- z ) \ in the player's half
    half-row max  near-row min  half-row - aims @ + @
    PADDLE-BACK d# 5 lshift max ;

: on-table ( x -- x' ) \ where a paddle is between the rails
    PADDLE-HALF d# 5 lshift max
    HALF-WIDE 2* PADDLE-HALF - d# 5 lshift min ;

: aimed-x ( x z -- x' ) \ x is a column, and z in units
    half-at >r
    middle - r@ held-in r@ +  r> parted  on-table ;

: aimed ( -- x z ) \ the paddle's place
    pointer-in drop  aimed-z                ( column z )
    swap over d# 5 rshift aimed-x swap ;

: speed ( ms d -- v ) \ of d places in that time
    over FASTEST * d# 4 rshift held-in      ( ms d )
    d# 1 rot parted d# 2 rshift             ( d 1024/ms )
    over abs * d# 6 rshift
    swap 0< if negate then
;

: paddle-to ( ms p a -- ) \ a place, and the speed it takes
    >r  tuck r@ @ - speed                   ( p v ) ( R: a )
    r@ 1+ !  r> !
;

: paddle-moved ( ms -- )
    aimed >r  over swap paddle paddle-to
    r> paddle CELL2 + paddle-to ;

: paddle-placed ( -- ) \ there, and still
    aimed paddle CELL2 + !  paddle !
    d# 0 paddle 1+ !  d# 0 paddle c# 3 + ! ;

\ ---- the rival's: it goes across after the puck

: rival-z ( -- z ) TABLE-LONG PADDLE-BACK - ;

: rival-placed ( -- ) \ in the middle, and still
    HALF-WIDE d# 5 lshift rival !  d# 0 rival 1+ !
    rival-z d# 5 lshift rival CELL2 + !  d# 0 rival c# 3 + ! ;

: rival-moved ( ms -- )
    dup RIVAL-FASTEST * d# 4 rshift         ( ms most )
    puck @ rival @ -  swap held-in
    rival @ + on-table  rival paddle-to
;

\ ---- the puck meets a paddle

\ The puck is on one side of a paddle, 1 the far one and -1 the
\ near.  They have met if the gap between them closed in a
\ frame, however far each went, and the paddle was wide enough
\ there and then.
: apart ( pad -- dx dz ) \ from the paddle to the puck
    >r  puck @ r@ @ -  puck CELL2 + @ r> CELL2 + @ - ;

: side ( dz -- side ) 0< if d# -1 exit then d# 1 ;
: gap  ( dz side -- n ) * RADIUS d# 5 lshift - ;

: part ( n a b -- n' ) \ a b-th parts of n
    rot dup 0< >r abs                       ( a b |n| )
    rot um* rot um/mod nip
    r> if negate then
;

: crossed ( dx gap dx' gap' -- dx'' ) \ when the gap was zero
    >r >r                         ( dx gap ) ( R: gap' dx' )
    over r> swap -                          ( dx gap ddx )
    over r> -                               ( dx gap ddx n )
    >r swap r> part +
;

\ dx and dz are from the frame before
: met? ( dx dz side pad -- f )
    >r  tuck gap swap                       ( dx gap side )
    r> apart  rot gap                       ( dx gap dx' gap' )
    dup 0< 0=  >r 2over nip 0< r> or if
        2drop 2drop false exit
    then
    crossed abs  PADDLE-HALF RADIUS + d# 5 lshift > 0=
;

: away ( v side -- v' ) \ a speed that leaves the paddle
    tuck * SLOWEST max FASTEST min * ;

: struck ( side pad -- )
    >r
    r@ c# 3 + @ 2*  puck c# 3 + @ -  over away
    puck c# 3 + !
    puck 1+ @  r@ 1+ @ d# 4 / +  FASTEST held-in
    puck 1+ !
    RADIUS d# 5 lshift *  r> CELL2 + @ +
    puck CELL2 + !
;

: hit ( dx dz pad -- ) \ the puck turns, if they have met
    over side swap  2dup >r >r              ( dx dz side pad )
    met?  r> r> rot if struck else 2drop then ;

\ ---- a frame after a frame

\ The rival turns only a puck that comes at it: one that is
\ past it goes by again, from the far rail.
: stepped ( ms -- )
    >r  rival apart  paddle apart  r>       ( dx dz dx dz ms )
    dup puck-moved  dup rival-moved  paddle-moved
    paddle hit
    dup 0< if rival hit else 2drop then
;

: frame ( ms -- ) all-off  LONGEST min stepped  all-on ;

: rally-pass ( -- ) \ a frame, once its time is up
    msecs rally-then @ -
    dup SHORTEST u< if drop exit then
    dup rally-then +!  frame
;

\ ---- its window, whose content is the whole screen

: room-back ( -- ) \ its memory is free, if it is the last kept
    rally-room @ ?dup 0= if exit then
    rally-room 1+ @ over -                  ( a n )
    2dup hlast? if hgive  d# 0 rally-room ! else 2drop then
;

: pictures ( -- )
    depths aims-made pucks-made
    d# 0 paddle pad-room  rival-z rival pad-room ;

: rally-ready ( -- ok? ) \ it has its memory, and its pictures
    rally-room @ if true exit then
    himem @ rally-room !
    ['] pictures catch  himem @ rally-room 1+ !
    dup if room-back then  0=
;

: win-close ( win -- ) \ if it is open
    win-i dup 0< if drop else close-at then ;

: rally-front ( win -- ) \ it has the screen
    cursor-off
    rally-ready 0= if win-close exit then
    drop
    puck-under bare  paddle pad-under bare  rival pad-under bare
    puck-served  paddle-placed  rival-placed
    msecs rally-then !  ['] rally-pass 'whole !
;

: rally-back ( win -- ) \ and gives it back
    d# 0 'whole !  room-back  win-close ;

: rally-draw ( win -- )
    drop  table-draw
    rally-room @ if noclip all-off all-on then ;

: rally-key ( c win -- ) 2drop  d# 0 auto ! ;

: rally-open ( title -- )
    >r  d# -1 d# -19  fb-w @ d# 2 +  fb-h @ d# 20 +  r>
    ['] rally-draw ['] rally-key d# 0 window
    ['] rally-front over win-front !
    ['] rally-back swap win-back !
;

app" Shufflepuck Cantina" rally-open
