display-init
: mark 30 emit ;
create tri 10 , 10 , 120 , 40 , 50 , 130 ,
create oct 60 , 10 , 110 , 10 , 150 , 50 , 150 , 90 ,
           110 , 130 , 60 , 130 , 20 , 90 , 20 , 50 ,
create quad 10 , 10 , 500 , 60 , 420 , 330 , 40 , 300 ,
: o1 400 0 do 20 20 16 16 fill-oval loop ;
: o2 40 0 do 20 20 121 77 fill-oval loop ;
: o3 10 0 do 6 6 501 331 fill-oval loop ;
: o4 40 0 do 20 20 121 77 frame-oval loop ;
: l1 400 0 do 30 30 32 31 1 line loop ;
: l2 100 0 do 10 10 210 40 1 line loop ;
: l3 100 0 do 10 10 110 210 1 line loop ;
: l4 40 0 do 10 10 160 160 4 line loop ;
: l5 20 0 do 10 10 110 210 12 line loop ;
: p1 100 0 do tri 3 fill-poly loop ;

: p2 40 0 do oct 8 fill-poly loop ;
: p3 10 0 do quad 4 fill-poly loop ;
create far 100 , -8000 , 400 , 100 , 250 , 8000 ,
: f1 10 0 do 10 -8000 300 8000 3 line loop ;
: f2 10 0 do far 3 fill-poly loop ;
mark o1 mark o2 mark o3 mark o4 mark l1 mark l2 mark l3 mark l4
mark l5 mark p1 mark p2 mark p3 mark f1 mark f2 mark
bye
