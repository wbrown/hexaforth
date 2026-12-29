\ tasks.fs - the parts of the two stacks that tasks have, and
\ the task that compiles

\ Where each part starts, in both stacks.  The first is the
\ prompt's and the event loop's, from 0.  A part ends where the
\ next one starts.

header VIEW1-PART #64 constant VIEW1-PART  \ a viewer's,
header VIEW2-PART #96 constant VIEW2-PART  \ another's,
header COMPILER-PART #128 constant COMPILER-PART

\ ---- the task that compiles

\ There is one dictionary, one compiler's state and one block's
\ buffer, so one task compiles, a job at a time.  A job is three
\ cells that belong to whoever wants it done: the job after it,
\ its word ( x -- ), and x.

create compiler 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0 ,
create jobs 0 ,     \ the first of those that wait, or 0

header to-compiler
: to-compiler ( x xt job -- ) \ after those that wait
    tuck 1+ !  tuck CELL2 + !  >r
    jobs
    begin
        dup @
    while
        @ dup r@ = if drop rdrop exit then
    repeat                                  ( last ) ( R: job )
    d# 0 r@ !  r> swap !
;

: compiler-turn ( -- ) \ the next job, if one waits
    jobs @ ?dup 0= if exit then
    dup @ jobs !
    dup CELL2 + @ swap 1+ @ execute
;

\ catch, and after an error nothing is being compiled: the code
\ of a definition it ended is given back (code-back)
header attempt
: attempt ( i*x xt -- j*x 0 | i*x n )
    catch dup if code-back  d# 0 state !  d# 0 sourceid ! then ;

header compiler-start
: compiler-start ( -- ) \ once
    compiler @ if exit then
    ['] compiler-turn COMPILER-PART dup compiler spawn ;
