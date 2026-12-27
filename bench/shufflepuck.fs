\ shufflepuck.fs - a game of forth/shufflepuck.fs, the same one
\ every time it is played (the target playing-64)

\ It is typed after the game's source, whose words it uses.  A
\ frame is 28 milliseconds of the game.  The pointer goes across
\ and back, up and down, and in the last frames it stays.
: ax ( v n -- v' ) swap 32768 um* rot um/mod nip 1+ ;
: at ( x y -- )
    swap fb-w @ ax 3 0 rot on-event
    fb-h @ ax 3 1 rot on-event ;
: aim-set ( n -- )
    dup 7 * fb-w @ 2 - u/mod drop
    swap 3 * near-row half-row - u/mod drop half-row + at ;
: moving ( n -- )
    0 begin 2dup xor while
        dup aim-set 28 frame 1+
    repeat 2drop ;
: still ( n -- )
    0 begin 2dup xor while 28 frame 1+ repeat 2drop ;

\ what a piece of work takes, in thousands of instructions
: timed ( n xt -- ) msecs >r execute msecs r> - . ;

display-init no-windows
create game-title ," Shufflepuck Cantina"
: opened ( n -- ) drop game-title rally-open launched ;
0 ' opened timed
0 ' rally-draw timed
0 aim-set puck-served rival-placed paddle-placed
400 ' moving timed
400 ' still timed
puck @ . paddle @ . rival @ .
bye
