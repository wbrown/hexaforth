\ machine.fs - access to the machine underneath the VM

require reg.fs

\ ---- memory above the display, used a cell at a time: on a
\ machine of 64K cells no byte there has an address

\ The free cells are one run: what is kept is taken from its
\ start, and a task's working memory from its end.  A piece is
\ an even number of cells, from an even cell.

header himem \ where the free cells start
    create himem  meta display-end target ,
header hitop \ and where they end
    create hitop  meta heap-end target ,

nearby
: evened ( n -- n' ) 1+ d# -2 and ;
: hroom ( n -- n' ) \ evened; it throws if fewer are free
    dup hitop @ himem @ - u> d# 8 -throw  evened ;

header halloc
: halloc ( n -- a ) \ n cells, to keep
    hroom  himem @ swap himem +! ;
header hwork
: hwork ( n -- a ) \ n cells of working memory
    hroom  negate hitop +!  hitop @ ;

header hlast?
: hlast? ( a n -- f ) \ are they the last that halloc gave?
    evened + himem @ = ;

\ free again, if they are the last that halloc or hwork gave
header hgive
: hgive ( a n -- )
    2dup hlast? if drop himem ! exit then
    over hitop @ = if evened hitop +! drop exit then
    2drop
;
nearby-end

: (with-room) ( x n xt -- ) swap halloc swap execute ;

\ xt ( x a -- ) run with n cells at a, which are then given
\ back; false if there was no room or it threw
header with-room
: with-room ( x n xt -- ok? )
    himem @ >r
    ['] (with-room) catch if 2drop drop false else true then
    r> himem !
;

\ ---- fields, at the address of a byte

header l@ : l@ ( a -- x ) h# ffffffff field@ ;
header l! : l! ( x a -- ) h# ffffffff field! ;

header be16@ : be16@ ( a -- x )
    dup c@ d# 8 lshift swap 1+ c@ or ;
header be32@ : be32@ ( a -- x )
    dup be16@ d# 16 lshift swap d# 2 + be16@ or ;

header be32! : be32! ( x a -- )
    >r
    dup d# 24 rshift r@ c!
    dup d# 16 rshift r@ 1+ c!
    dup d# 8 rshift r@ d# 2 + c!
    r> d# 3 + c!
;

header be64! : be64! ( x a -- )
    over d# 32 rshift over be32!
    d# 4 + be32!
;
