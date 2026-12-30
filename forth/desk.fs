\ desk.fs - the desktop: the applications opened, from their
\ source if they are not compiled, and the devices

require tasks.fs
require virtio-input.fs

create t-up   ," desktop"

\ ---- the applications: a record each (wm.fs, apps)

: app-named ( label -- rec|0 ) \ the one of that title
    >r  apps @
    begin dup while
        r@ over app-title label? if rdrop exit then
        @
    repeat
    rdrop
;

: next-title ( -- label ) \ where the title of the next one goes
    align here app-title ;

: app-new ( xt -- ) \ a record, the newest: it has its title
    apps @ here tuck !  tuck 1+ tuck !  ( a a+1 )
    1+ false swap d# 3 cells-fill  apps !
    next-title LABEL-CELLS + here - >c tallot ;

\ ends an application's source: word ( title -- ) opens its
\ window
header app"
: cw-app ( "title<quote>" "word" -- )
    d# 34 parse next-title label-text
    next-title app-named ?dup if
        tick swap 1+ !  exit
    then
    tick app-new
;

: app-noted ( n -- ) \ entry n, if it is an application's
    dup indexed? 0= if drop exit then
    entry@  dup ENTRY-TYPE ifield TYPE-APP <> if drop exit then
    dup app-named if drop exit then
    next-title LABEL-CELLS cells-move  d# 0 app-new
;

\ a record for each application of the disks that has none, with
\ 0 for its word
: apps-noted ( -- )
    d# 0 begin
        dup ENTRIES DRIVES * xor
    while
        dup app-noted 1+
    repeat
    drop
;

\ ---- an application's source, compiled

: app-source ( rec -- )
    app-title include-named flush ;

header apps-compiled
: apps-compiled ( -- ) \ every application the disks have
    find-disks apps-noted  apps @
    begin dup while
        dup 1+ @ 0= if dup >r app-source r> then  @
    repeat
    drop
;

: progress ( label i n -- ) \ calc.fs 3/11
    rot ctype space  swap (.) [char] / emit (.) ;

\ block i of a file's n starts: on the serial line, and in the
\ status
: progress-said ( label i n -- )
    3dup dotted
    over 0= if 2drop drop exit then
    cursor-off  true status-box fill-rect  p-black pattern !
    ['] progress status-draw
    cursor-show  key? drop
;

\ xt ( rec -- ) is run; app-failed has the record if it throws
: app-tried ( rec xt -- )
    over >r attempt if
        drop  r@ app-failed !  status-box inval-rect
    then
    rdrop
;

: app-compiled ( rec -- )
    'block-said @ >r  ['] progress-said 'block-said !
    ['] app-source app-tried  r> 'block-said !
;

: app-run ( rec -- )
    d# 1 over + >r  app-title  r> @ execute ;

\ the job: its window is opened, and first it is compiled if it
\ is not
: app-launched ( rec -- )
    ['] uart-emit 'emit !
    launching
    dup 1+ @ 0= if dup app-compiled then
    dup 1+ @ if ['] app-run app-tried else drop then
    launched
;

: launch ( rec -- ) \ by the task that compiles
    ['] app-launched over app-job to-compiler ;

\ ---- the desktop

: apps-open ( -- ) \ each that is compiled, the newest first
    apps @
    begin dup while
        dup 1+ @ if dup >r app-run r> then  @
    repeat
    drop
;

header windows
: windows ( -- ) \ ^Q with no window open ends it
    no-windows
    find-disks  apps-noted
    ['] launch 'launch !
    compiler-start
    apps-open
    t-up ctype cr
    event-loop
;

: devices-poll ( -- ) input-poll uart-poll ;  \ and the console

header desktop
: desktop ( -- ) \ windows, worked by the machine's devices
    display-init
    input-init
    ['] devices-poll 'poll !
    windows
;

header cold
: cold ( -- ) \ the prompt follows, at once if it has no devices
    ['] desktop catch drop ;
