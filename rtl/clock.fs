: sent $f1 io! ;
: one $e2 io@ 30 sent dup sent 8 rshift sent ;
: many 0 begin one 1+ dup 12000 = until drop ; many
bye
