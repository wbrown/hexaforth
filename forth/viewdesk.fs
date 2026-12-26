\ viewdesk.fs - the desktop of the picture-only
\ system (picture.fs)

header windows
: windows ( -- ) \ open it; ^Q with none open ends it
    no-windows
    find-disks
    'blk-read @ if
        d# 0 d# 20  fb-w @  fb-h @ d# 20 -
        apps @ app-title  view-window view-picture
    then
    event-loop
;
