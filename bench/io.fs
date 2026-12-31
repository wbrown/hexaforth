: mark 30 emit ;
create wbuf 0 ,
: tbp ( -- a ) tw 18 + ;
: row-cells ( -- n ) tw @ tw CELL2 + @ * c> ;
: read-rows ( img -- img )
    row-cells >r
    th @ negate begin dup while
        over tiff-row  r@ tbp +!  1+
    repeat drop rdrop ;
: read-tiff ( blk -- img )
    tiff-open dup image! pixels read-rows ;
: seed-blocks ( -- )
    BLKCELLS VIEW-BLKS + dup hwork dup wbuf ! swap
    1 >r  bounds begin 2dup xor while
        r> dup 251 * 1+ >r  over !  1+
    repeat 2drop rdrop ;

: write-blocks ( a -- )
    >r  VIEW-BLK VIEW-BLKS bounds begin 2dup xor while
        r@ over blk-write
        r> 1+ >r  1+
    repeat 2drop rdrop ;
: c-read ( -- img ) colour-picture read-tiff ;
: g-read ( -- img ) gray-picture read-tiff ;
: b-write ( -- ) wbuf @ write-blocks ;
: row-last ( img -- ) image! tbp @ row-cells - . row-cells . ;
seed-blocks
mark c-read mark g-read mark b-write mark
row-last row-last wbuf @ .
bye
