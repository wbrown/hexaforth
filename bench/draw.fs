display-init
: mark 30 emit ;
create fox ," The quick brown fox jumps over the lazy dog 0123"
: t2 300 0 do fox ctext 64 40 draw-chars loop ;
: f1 100 0 do p-gray pattern ! 10 10 400 200 pat-rect loop ;
: s1 30 0 do 20 20 400 256 0 -16 scroll-rect loop ;
mark t2 mark f1 mark s1 mark
bye
