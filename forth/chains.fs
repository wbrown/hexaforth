\ chains.fs - which chain of the dictionary a name is in

\ cross.fs runs this too, where it links the image's headers:
\ gforth compiles this file for it (host-included).

\ A name's first two codes, one xor the other.
: chain# ( x -- n ) \ of a name whose first cell is x
    dup d# 5 rshift xor  CHAINS 1- and
;
