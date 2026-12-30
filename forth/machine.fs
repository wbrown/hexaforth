\ machine.fs - access to the machine underneath the VM

require reg.fs

header msecs
: msecs ( -- n ) \ milliseconds since the machine started
    h# e2 io@ ;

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
    hroom  himem @ tuck + himem ! ;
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
