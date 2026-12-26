\ desk.fs - the desktop: the applications opened, from their
\ source if they are not compiled, and the devices

require tasks.fs

create t-up   ," desktop"

\ ---- the applications: a record each (wm.fs, apps)

: app-named ( c-addr u -- rec|0 ) \ the one of that title
    >r >r  apps @
    begin dup while
        r> r@ over >r  3rd app-title >c label?
        if rdrop rdrop exit then
        @
    repeat
    rdrop rdrop
;

: app-new ( c-addr u xt -- ) \ a record, the newest
    align here  apps @ t,  apps !  t,
    d# 0 t,  d# 0 t,  d# 0 t,  s,  align ;

\ ends an application's source: word ( title -- ) opens its
\ window
header app
: cw-app ( "title" "word" -- )
    parse-name 2dup app-named ?dup if
        nip nip  tick swap 1+ !  exit
    then
    tick app-new
;

: app-noted ( n -- ) \ entry n, if it is an application's
    dup indexed? 0= if drop exit then
    entry@  dup ENTRY-TYPE + uw@ TYPE-APP <> if drop exit then
    count  2dup app-named if 2drop exit then
    d# 0 app-new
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
    app-title >c count include-named flush ;

header apps-compiled
: apps-compiled ( -- ) \ every application the disks have
    find-disks apps-noted  apps @
    begin dup while
        dup 1+ @ 0= if dup >r app-source r> then  @
    repeat
    drop
;

: progress ( label i n -- ) \ calc.fs 3/11
    rot >c count type space  swap (.) [char] / emit (.) ;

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
    over >r attempt if drop r@ app-failed ! then  rdrop ;

: app-compiled ( rec -- )
    'block-said @ >r  ['] progress-said 'block-said !
    ['] app-source app-tried  r> 'block-said !
;

: app-run ( rec -- ) dup app-title swap 1+ @ execute ;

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
    t-up >c count type cr
    event-loop
;

\ QEMU's virt: virtio input devices, and the console's keys

W64? [if]
: virt-poll ( -- ) input-poll uart-poll ;
header desktop
: desktop ( -- ) \ runs until ^Q with no window open
    display-init
    ['] on-event 'event !
    input-init
    nidev @ 0= d# 37 -throw
    ['] virt-poll 'poll !
    windows
;
[then]

W64? [if]
header cold
: cold ( -- ) ['] desktop catch drop ;
[then]
