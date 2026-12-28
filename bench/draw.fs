display-init
: mark 30 emit ;
create fox ," The quick brown fox jumps over the lazy dog 0123"
: t2 300 0 do fox ctext 64 40 draw-chars loop ;
: f1 100 0 do p-gray pattern ! 10 10 400 200 pat-rect loop ;
: s1 30 0 do 20 20 400 256 0 -16 scroll-rect loop ;
: f2 p-black pattern ! 100 0 do 10 10 400 200 pat-rect loop ;
: f3 p-gray pattern ! 100 0 do 10 10 400 40 pat-rect loop ;
: f4 100 0 do 10 10 40 200 pat-rect loop ;
: f5 100 0 do 10 10 16 16 pat-rect loop ;
: f6 xor-mode 101 0 do 10 10 1 200 pat-rect loop copy-mode ;
mark t2 mark f1 mark s1 mark f2 mark f3 mark f4 mark f5 mark f6 mark
bye
