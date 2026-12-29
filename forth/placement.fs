\ placement.fs - where data and code are laid: bulk, high, the
\ scratch, and the words that say a page

\ The nucleus has dp and the bulk's pointer, and compiles code
\ where cp is: here high is bulk.

\ dp and dpl change places with the bulk's, if it has a place
: bulk-swap ( -- )
    bdp @ 0= if exit then
    dp @ dpl @ u> d# 8 -throw
    dp @ bdp @ dp ! bdp !  dpl @ bdl @ dpl ! bdl !
;
header bulk : cw-bulk ( -- ) bulk-swap ;
header unbulk : cw-unbulk ( -- ) bulk-swap ;
header high : cw-high ( -- ) bulk-swap ;
header unhigh : cw-unhigh ( -- ) bulk-swap ;

W32+? [if]
\ ICELL-ROUND added to an instruction's number, and ICELL-MASK
\ kept, is the next instruction that begins a cell
meta
:: ICELL-ROUND cell-bytes 2/ 1- literal ;
:: ICELL-MASK cell-bytes 2/ negate literal ;
target

: unlaid ( end from -- ) \ zero, an instruction at a time
    begin 2dup xor while  d# 0 over i!  1+  repeat  2drop ;

\ whole cells are filled, and the instructions before the first
\ and after the last are done one at a time
header uncoded
: uncoded ( end from -- ) \ the code between is made zero
    2dup - d# 8 u< if unlaid exit then
    dup ICELL-ROUND + ICELL-MASK and      ( end from up )
    tuck swap unlaid                      ( end up )
    over ICELL-MASK and >r                ( end up ) ( R: down )
    d# 0 over (i>)  r@ (i>) over -        ( end up 0 a n )
    cells-fill
    drop r> unlaid ;
[else]
header uncoded
: uncoded ( end from -- ) \ the code between is made zero
    tuck - d# 0 -rot cells-fill ;
[then]

\ ---- the scratch

\ Code between meta and target goes to the scratch: the last
\ $400 instructions of the last code page, which is given back
\ when the file has been read (files.fs).
meta
code-base code-size + $400 - constant scratch-from
:: SCRATCH0 scratch-from literal ;
target
header scratch          \ where the scratch's next code goes
create scratch  meta scratch-from target ,
header cp-kept          \ cp while the scratch has it, or 0
create cp-kept 0 ,
meta scratch-from t' cpe tvar! target

header-imm meta : cw-meta ( -- )
    state @ cp-kept @ or if exit then
    cp @ cp-kept !  scratch @ cp !  d# 0 cpe ! ;
header-imm target : cw-target ( -- )
    cp-kept @ ?dup 0= if exit then
    cp @ scratch !  cp !  d# 0 cp-kept !  SCRATCH0 cpe ! ;

header scratch-back
: scratch-back ( x -- ) \ the scratch from x on is given back
    cw-target  dup scratch !
    CODE-BASE CODE-SIZE + swap uncoded ;

\ In code that is kept, a word of the scratch is inline.  One
\ that cannot be, or whose xt is asked for, throws -13.
: kept? ( xt -- f ) \ is xt a word code that is kept may call?
    SCRATCH0 u<  cp-kept @ or ;
: kept, ( xt -- ) \ what compile, does (nuc.fs)
    dup kept? if pcompile, exit then
    dup small dup 0< d# 13 -throw  placed ;
meta t' kept, t' 'compile tvar! target
header-imm [']
:noname ( "name" -- )
    tick  dup kept? 0= d# 13 -throw  tliteral ;

\ ---- the pages of code

\ pages (nuc.fs) has how far each page's code has got.  Source
\ of a block names the page its code goes on; typed, the words
\ that name one do nothing.

: 'cp ( -- a ) \ the cell that says where code is laid next
    cp-kept @ if cp-kept else cp then ;

: page-kept ( -- ) \ how far the page code is on has got
    'cp @  dup d# 12 rshift pages + ! ;

: highest ( -- ia ) \ how far the last page with code has got
    d# 0  pages CODE-PAGES bounds
    begin 2dup xor while
        dup @ ?dup if >r rot drop r> -rot then  1+
    repeat
    2drop ;

: lay-at ( ia -- ) \ code goes on from ia: -8 if past the pages
    dup CODE-BASE CODE-SIZE + u< 0= d# 8 -throw  'cp ! ;

header code-on
: code-on ( -- ) \ after the code there is past page 1
    page-kept  highest CODE-BASE max  'cp ! ;

: room-from ( ia -- n ) \ instructions from there to its page's
    dup h# fff or 1+                        \ end, or the scratch
    dup SCRATCH0 u> if drop SCRATCH0 then  swap - ;

: got-to ( page -- ia ) \ page is its first instruction
    dup d# 12 rshift pages + @ ?dup if nip then ;

: roomier ( ia ia' -- ia'' ) \ the one whose page has more room
    2dup room-from swap room-from > if nip else drop then ;

\ where the page with the most room has got to: page 1, or one
\ of the pages past it
: roomiest ( -- ia )
    page-kept  h# 1000 got-to  CODE-BASE    ( ia page )
    begin dup CODE-BASE CODE-SIZE + xor while
        tuck got-to roomier  swap h# 1000 +
    repeat
    drop ;

\ a file begins: its code goes on the page with the most room
header file-room
: file-room ( -- ) cp-kept @ if exit then  roomiest cp ! ;

\ before a definition (newpage?, nuc.fs): off a page that has
\ less room than one is begun with (cpr), if one has more
header code-room
: code-room ( -- )
    cp-kept @ if exit then
    cp @ room-from  dup h# 1000 cpr @ - < if    ( left )
        roomiest  tuck room-from < if cp ! exit then
    then
    drop ;
meta t' code-room t' 'code-room tvar! target

\ a definition from ia ran off its page: what it laid is zero,
\ the page has that room again, and code goes on on one that
\ has more, or -8
header code-off
: code-off ( ia -- )
    cp @ over uncoded  dup cp !  room-from
    roomiest  dup cp !  room-from < 0= d# 8 -throw ;

\ an error ended a definition: what it laid is zero, and its
\ page has that room again
header code-back
: code-back ( -- )
    state @ if  cp @ thisxt @ uncoded  thisxt @ cp !  then ;

header code-free
: code-free ( -- n ) \ bytes with no code, of the pages past page 1
    page-kept  SCRATCH0 CODE-BASE - >r
    pages CODE-BASE d# 12 rshift +  CODE-SIZE d# 12 rshift bounds
    begin 2dup xor while
        dup @ h# fff and  r> swap - >r  1+
    repeat
    2drop  r> d# 1 lshift ;

header code-page
: cw-code-page ( n -- ) \ on from where page n's code had got to
    blk @ 0= if drop exit then
    page-kept  dup pages + @ ?dup if nip else d# 12 lshift then
    lay-at ;
header sys-page
: cw-sys-page ( n -- ) CODE-BASE d# 12 rshift + cw-code-page ;

SMALL? [if]
header big-page   : cw-big-page ( n -- ) drop ;
header small-page : cw-small-page ( n -- ) cw-sys-page ;
header small-first : cw-small-first ( -- ) d# 1 cw-code-page ;
[else]
header big-page   : cw-big-page ( n -- ) cw-sys-page ;
header small-page : cw-small-page ( n -- ) drop ;
header small-first : cw-small-first ( -- ) ;
[then]
header low-page : cw-low-page ( -- ) ;
header low-page-end : cw-low-page-end ( -- ) ;
