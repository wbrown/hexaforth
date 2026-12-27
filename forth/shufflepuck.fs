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

create paddle 0 , 0 , 0 , 0 ,   \ a paddle is the same
create rival  0 , 0 , 0 , 0 ,

create halves 0 ,   \ half the table's width at each z in pixels
create rows 0 ,     \ and the row of the screen
create aims 0 ,     \ the place each row of the near half shows
create pucks 0 ,    \ a record for each width the puck has
create puck-widest 0 ,  \ half its width at the near end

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

\ n pixels as they are seen at each z.  The quotient is taken
\ from the remainder at each step of z, and mended.
: shrinks ( n to -- )
    EYE-BACK - >r  d# 0 swap EYE-BACK       ( r q d )
    begin
        2dup r@ + !
        1+ -rot tuck -                      ( d q r )
        begin dup 0< while  >r 1- over r> +  repeat
        swap rot
        dup TABLE-LONG EYE-BACK + =
    until
    drop 2drop rdrop
;

: raised ( n a -- ) \ n is added to each of such a table
    swap >r TABLE-LONG bounds
    begin 2dup xor while  r@ over +!  1+  repeat
    2drop rdrop ;

: depths ( -- ) \ halves and rows
    TABLE-LONG halloc halves !  TABLE-LONG halloc rows !
    near-half halves @ shrinks
    EYE-UP near-px rows @ shrinks  horizon rows @ raised ;

: half-row ( -- y ) \ the row of the table's middle
    TABLE-LONG u2/ row-at ;

\ from the near row up: d is a row less the horizon's, and q is
\ the place it shows, from the eye
: aims-made ( -- )
    near-row 1+ half-row - halloc aims !
    horizon half-row - aims @ + >r
    d# 0  EYE-BACK d# 5 lshift  near-row horizon -  ( r q d )
    begin
        over EYE-BACK d# 5 lshift -  over r@ + !
        dup r@ + aims @ xor
    while
        1- >r tuck + r> swap                    ( q d r )
        begin 2dup > 0= while  over - rot 1+ -rot  repeat
        -rot
    repeat
    drop 2drop rdrop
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

: table-row ( half y -- ) \ white between black rails
    2dup swap railed  false -rot centred
    swap true -rot centred
;

\ from the row above the near one up, half the width a row less
: table-rows ( far -- )
    >r  near-half EYE-UP near-px d# 0 near-row  ( q n r y )
    begin
        1- >r near-half -                       ( q n r )
        begin dup 0< while  over + rot 1- -rot  repeat
        r>  2over drop over table-row
        dup r@ =
    until
    2drop 2drop rdrop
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
    far-row table-rows
    far-bar near-bar
    TABLE-LONG u2/ false  over eye-row  rot eye-half centred
;

\ ---- what is drawn on the screen, and what it covers

\ Things are drawn a column of cells at a time, and each cell is
\ kept before it changes.  A block is some columns side by side:
\ its cells are kept a column after a column, and after them the
\ first cell of its first column, that of its last, from the
\ first cell of a column to past its last, and where they are.
create kept 0 ,         \ past the last block kept
create kept-from 0 ,    \ the first is here
create foot 0 ,         \ where the column being gone down ends
create deep 0 ,         \ from a column's first cell to there
create tall 0 ,         \ and how many cells it has

: block-tall ( h -- ) dup tall !  DISP-STRIDE * deep ! ;

: block-kept ( a last start -- ) \ the cells from start to kept
    kept @ >r
    r@ c# 3 + !  r@ 1+ !  r@ !
    deep @ r@ CELL2 + !  r> c# 4 + kept ! ;

: column-back ( from a -- from' )
    dup deep @ + foot !
    swap >r  d# 1 swap                      ( 1 a ) ( R: from )
    begin
        r@ @ over !  over r> + >r
        DISP-STRIDE +  dup foot @ =
    until
    2drop r>
;

: block-back ( end -- start ) \ the block kept before end
    c# 4 - >r
    r@ CELL2 + @ deep !
    r@ 1+ @  r@ c# 3 + @  r@ @              ( last from a )
    begin
        dup >r column-back r>
        1+ >r over r@ u< r> swap
    until
    drop 2drop  r> c# 3 + @
;

: all-off ( -- ) \ the last drawn first
    kept @
    begin dup kept-from @ xor while block-back repeat
    kept ! ;
: bare ( -- ) kept-from @ kept ! ;  \ nothing is drawn

\ the pixels of a mask in each cell of a column, black
create mark 0 ,
: blacked ( mask a -- )
    >r mark !  DISP-STRIDE kept @       ( stride to ) ( R: a )
    dup tall @ + foot !
    begin
        r@ @ over !  1+
        r@ @ RAW>SRC mark @ or RAW>SRC r@ !
        over r> + >r  dup foot @ =
    until
    kept ! drop rdrop ;

\ w pixels from bit b of the cell at a: brush ( mask a -- ) is
\ given each cell they are in, and beside is from one to the
\ next
create brush 0 ,
create beside 0 ,
: brushed ( w b a -- last ) \ the last cell
    >r  dup leftn invert >r  +  r> r>       ( end mask a )
    begin
        rot dup PXCELL >
    while
        PXCELL - -rot                       ( end' mask a )
        tuck brush @ execute
        beside @ +  d# -1 swap
    repeat
    leftn rot and over  brush @ execute
;

: box ( x y w h -- ) \ black, on the screen
    block-tall  ['] blacked brush !  d# 1 beside !
    -rot prow  dup >r  kept @ >r  brushed   ( last )
    r> r> -rot block-kept ;

\ ---- pictures

\ A record of one: half its width, its rows, its black, and from
\ there to its outline filled.  It is as wide as two halves and
\ the pixel in the middle, and each of the two bitmaps is a
\ column of cells after a column, with a blank one before the
\ first and after the last.
: pic-half  ( rec -- n ) @ ;
: pic-rows  ( rec -- n ) 1+ @ ;
: pic-black ( rec -- a ) CELL2 + @ ;
: pic-fill  ( rec -- n ) c# 3 + @ ;

: pic-made ( half rows rec -- ) \ blank
    >r  r@ 1+ !  dup r@ !
    2* PXSHIFT rshift CELL2 +  r@ pic-rows *
    dup r@ c# 3 + !
    2* r@ pic-rows +  dup halloc            ( cells a )
    dup r@ CELL2 + !  d# 0 swap rot cells-fill
    r> pic-rows beside !
;

\ n pixels to each side of the picture's middle, in a row of the
\ one whose blank column is first
: run-set ( n row first rec -- )
    >r  r@ pic-rows + +                     ( n a )
    over r@ pic-half swap -                 ( n a x )
    dup PXMASK and -rot
    PXSHIFT rshift r> pic-rows * +          ( n b a )
    rot 2* 1+ -rot  brushed drop
;

\ out pixels to each side are its outline, and in of them white,
\ or none if that is below zero
: row-set ( in out row rec -- )
    >r  ['] or! brush !
    2dup r@ pic-black r@ run-set
    tuck r@ pic-black r@ pic-fill + r@ run-set
    over 0< if 2drop rdrop exit then        ( in row )
    ['] xor! brush !  r@ pic-black r> run-set
;

\ ---- the puck's: one for each width in pixels

: puck-flat ( rec -- n ) c# 4 + @ ; \ half its outline's height
: puck-edge ( rec -- n ) \ how high its side is
    dup pic-rows swap puck-flat 2* 1+ - ;

: width-at ( z -- n ) \ half the puck's width in pixels
    half-at RADIUS *  HALF-WIDE u2/ +  d# 7 rshift ;
: widest    ( -- n ) puck-widest @ ;
: narrowest ( -- n ) TABLE-LONG 1- width-at ;

\ a circle on the table, n to each side, is this far up and down
: flat ( n -- n' )
    dup *  EYE-UP 2* um*  widest EYE-BACK * um/mod nip
    1+ u2/ ;

\ Half an oval's width n at each row from its middle: the most
\ for which (n/rx)^2 + (2dy/(2ry+1))^2 is no more than 1.  left
\ is what that leaves, over both of the numbers divided by, and
\ one more.
create oval-h 0 ,       \ (2ry+1)^2
create oval-dy 0 ,      \ what the next row takes from left,
create oval-ddy 0 ,     \ and how much more the one after takes

: narrowed ( n a left -- n' a left' ) \ until left is above 0
    begin dup 0> 0= while
        >r swap dup 2* 1- oval-h @ *  r> +  ( a n left' )
        >r 1- swap r>
    repeat ;

: reaches ( rx ry to -- ) \ for rows 0 to ry
    over 1+ over + >r  >r
    2* 1+ dup * oval-h !
    dup dup * d# 2 lshift  dup oval-dy !  2* oval-ddy !
    d# 1 r>                                 ( n left a )
    begin
        rot 2dup swap !                     ( left a n )
        swap 1+ dup r@ xor
    while                                   ( left n a )
        rot oval-dy @ -  oval-ddy @ oval-dy +!
        narrowed swap
    repeat
    drop 2drop rdrop
;

\ for each row from the middle, half the width
create outer 0 ,    \ of the outline,
create inner 0 ,    \ and of the white inside it

: row-out ( row rec -- n ) \ half the outline's width there
    >r  r@ puck-flat over -
    swap r@ puck-flat - r> puck-edge -  max
    d# 0 max  outer @ + @ ;
: row-in ( row rec -- n ) \ and half the white's, or -1
    puck-flat tuck - abs                    ( flat dy )
    swap 1- d# 0 max  over < if drop d# -1 exit then
    inner @ + @ ;

: size-made ( n rec -- ) \ the puck n pixels to each side
    >r  dup flat dup r@ c# 4 + !            ( n flat )
    2* 1+  over PUCK-UP * RADIUS u/mod nip +
    r@ pic-made
    r@ pic-half  r@ puck-flat  outer @ reaches
    r@ pic-half d# 2 -  r@ puck-flat 1- d# 0 max
    inner @ reaches
    r@ pic-rows d# 0
    begin 2dup xor while                    ( rows row )
        dup r@ row-in  over r@ row-out      ( rows row in out )
        2over nip r@ row-set  1+
    repeat
    2drop rdrop
;

: size-rec ( n -- rec ) \ of the puck n pixels to each side
    narrowest - d# 3 lshift pucks @ + ;

: pucks-made ( -- )
    d# 0 width-at puck-widest !
    widest flat 1+ dup halloc outer !  halloc inner !
    widest 1+ narrowest - d# 3 lshift halloc pucks !
    widest 1+ narrowest
    begin 2dup xor while
        dup dup size-rec size-made  1+
    repeat
    2drop
;

\ ---- a picture on the screen

\ A cell of the screen shows the end of a column of the picture
\ and the start of the next.  from-left and from-right shift the
\ two, and next-col is from one to the other.
create from-left 0 ,
create from-right 0 ,
create next-col 0 ,
create fill-at 0 ,      \ from the black to the outline filled,
create keep-at 0 ,      \ and to where what it covers is kept

: lies ( b rec -- a ) \ from bit b of a cell: its first column
    over from-right !
    swap ?dup if
        PXCELL swap - from-left !
        dup pic-rows next-col !  pic-black exit
    then
    d# 0 from-left !  d# 0 next-col !       \ all of one column
    dup pic-black swap pic-rows + ;

meta
\ the pixels of the picture for the cell, R being the first
:: shows ( -- x ) ( R: a -- a )
    s" r@ @ from-left @ PIXL" evaluate
    s" next-col @ r@ + @ from-right @ PIXR or" evaluate ;
:: cut-out ( -- x ) ( R: a -- a )
    s" fill-at @ r@ +  dup @ from-left @ PIXL" evaluate
    s" swap next-col @ + @ from-right @ PIXR or" evaluate ;
target

: pic-col ( a from -- a from' ) \ a column of the screen
    over deep @ + foot !
    >r  d# 1 over                       ( a 1 a ) ( R: from )
    begin
        dup @  dup keep-at @ r@ + !
        RAW>SRC dup if cut-out invert and then
        shows or RAW>SRC over !
        over r> + >r  DISP-STRIDE +  dup foot @ =
    until
    2drop r>
;

: pic-on ( x y rec -- )
    >r  r@ pic-fill fill-at !  r@ pic-rows block-tall
    prow over r@ lies                       ( b a from )
    kept @ over - keep-at !
    rot r> pic-half 2* +  PXSHIFT rshift    ( a from columns-1 )
    3rd + >r  over swap                 ( a a from ) ( R: last )
    begin
        pic-col  over r@ xor
    while
        swap 1+ swap
    repeat                                  ( a last from )
    keep-at @ +  kept @ swap kept !
    rdrop block-kept
;

: puck-z ( -- z ) puck CELL2 + @ d# 5 rshift ;

: puck-on ( -- )
    puck-z width-at size-rec >r
    puck @ puck-z across  r@ pic-half -
    puck-z row-at  r@ puck-flat 1+ +  r@ pic-rows -
    r> pic-on ;

\ ---- a paddle on the screen: a pane of glass, on its edge

: pad-z    ( pad -- z ) CELL2 + @ d# 5 rshift ;
: pad-wide ( z -- n ) PADDLE-HALF swap seen 2* 1+ ;
: pad-tall ( z -- n ) PADDLE-UP swap seen ;
: pad-edge ( z -- n ) PADDLE-EDGE swap seen d# 1 max ;

: pad-box ( pad -- x y w h )
    dup @ swap pad-z >r                     ( place ) ( R: z )
    r@ across  r@ pad-wide                  ( mid w )
    tuck u2/ -  swap                        ( x w )
    r@ row-at 1+  r@ pad-tall -  swap  r> pad-tall
;

: rows-edged ( x y w h n -- x y w h ) \ the top and the bottom
    >r
    2over 2over drop r@ box                 ( x y w h )
    2over 2over r@ - rot + swap r> box ;

: side-edged ( h y x n -- h y )
    2over swap rot swap  box ;

: sides-edged ( x y w h n -- ) \ between those
    dup >r 2* -  rot r@ +  2swap            ( h y x w ) ( R: n )
    over + r@ -  r> swap                    ( h y x n x' )
    over >r >r  side-edged  r> r> side-edged  2drop
;

: pad-on ( pad -- )
    >r  r@ pad-box  r> pad-z pad-edge
    dup >r rows-edged  r> sides-edged ;

\ The rival's is white, to be seen against the gray.  It is
\ always as far away, so there is one picture of it.
: rival-z ( -- z ) TABLE-LONG PADDLE-BACK - ;
create glass 0 , 0 , 0 , 0 ,

: glass-in ( row -- n ) \ half the white's width there, or -1
    rival-z pad-edge                        ( row n )
    2dup < >r  tuck + glass pic-rows < 0= r> or
    if drop d# -1 exit then
    glass pic-half swap - ;

: glass-made ( -- )
    PADDLE-HALF rival-z seen  rival-z pad-tall  glass pic-made
    glass pic-rows d# 0
    begin 2dup xor while
        dup glass-in over  glass pic-half swap
        glass row-set  1+
    repeat
    2drop ;

: rival-on ( -- )
    rival @ rival-z across  glass pic-half -
    rival-z row-at 1+  glass pic-rows -  glass pic-on ;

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

\ A time is its milliseconds, and before them rate: 1024 over
\ them.
: rated ( ms -- rate ms ) d# 1 over parted d# 2 rshift swap ;

: speed ( rate ms d -- v ) \ of d places in that time
    swap FASTEST * d# 4 rshift held-in      ( rate d )
    tuck abs * d# 6 rshift
    swap 0< if negate then
;

: paddle-to ( rate ms p a -- ) \ a place, and the speed it takes
    >r  dup r@ @ -  over r@ !               ( rate ms p d )
    nip speed  r> 1+ ! ;

: paddle-moved ( rate ms -- )
    2dup aimed >r  paddle paddle-to
    r> paddle CELL2 + paddle-to ;

: paddle-placed ( -- ) \ there, and still
    aimed paddle CELL2 + !  paddle !
    d# 0 paddle 1+ !  d# 0 paddle c# 3 + ! ;

\ ---- the rival's: it goes across after the puck

: rival-placed ( -- ) \ in the middle, and still
    HALF-WIDE d# 5 lshift rival !  d# 0 rival 1+ !
    rival-z d# 5 lshift rival CELL2 + !  d# 0 rival c# 3 + ! ;

: rival-moved ( rate ms -- )
    dup RIVAL-FASTEST * d# 4 rshift         ( rate ms most )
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
    dup puck-moved  rated  2dup rival-moved  paddle-moved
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

: box-room ( w h -- n ) \ the cells to keep what a box covers
    swap PXMASK + PXSHIFT rshift 1+  * c# 4 + ;
: pad-room ( z -- n )
    >r  r@ pad-wide  r@ pad-edge  box-room
    r@ pad-edge  r> pad-tall  box-room  +  2* ;
: pic-room ( rec -- n )
    dup pic-half 2* 1+ swap pic-rows box-room ;
: kept-made ( -- ) \ room for all that is ever drawn at once
    d# 0 pad-room  glass pic-room +
    widest size-rec pic-room +
    halloc kept-from !  bare ;

: pictures ( -- )
    depths aims-made pucks-made glass-made kept-made ;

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
    bare puck-served  paddle-placed  rival-placed
    msecs rally-then !  ['] rally-pass 'whole !
;

: rally-back ( win -- ) \ and gives it back
    d# 0 'whole !  bare room-back  win-close ;

: rally-draw ( win -- )
    drop  all-off table-draw
    rally-room @ if all-on then ;

: rally-key ( c win -- ) 2drop  d# 0 auto ! ;

: rally-open ( title -- )
    >r  d# -1 d# -19  fb-w @ d# 2 +  fb-h @ d# 20 +  r>
    ['] rally-draw ['] rally-key d# 0 window
    ['] rally-front over win-front !
    ['] rally-back swap win-back !
;

app" Shufflepuck Cantina" rally-open
