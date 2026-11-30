\ a file with bye before its last two lines, which are never typed
: twice ( n -- 2n ) 2 * ;
bye
7 twice .
8 twice .
