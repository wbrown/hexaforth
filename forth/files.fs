\ files.fs - what the disks have, by its label: a source that is
\ read, and the names that are a file's own

create indexed 0 ,  \ bit d: disk d's first block is an index

: index? ( d -- f )
    DISK-SHIFT lshift ['] cblock catch if drop false exit then
    ENTRY-TYPE ifield TYPE-INDEX =
;

\ the word a machine has if its other disks are reached another
\ way than its ROM's driver's: it is run first
create "disks"
    'd' c, 'i' c, 's' c, 'k' c, 's' c,

header find-disks
: find-disks ( -- )
    "disks" >c d# 5 by-name
    d# 0 indexed !
    d# 0 begin
        dup DRIVES xor
    while
        dup index? if
            d# 1 over lshift indexed @ or indexed !
        then
        1+
    repeat
    drop
    indexed @ disks-there !
;

\ An entry's number counts through the disks, ENTRIES to a disk.
header entry@
: entry@ ( n -- e ) \ its first cell, in the block's buffer
    ENTRIES u/mod DISK-SHIFT lshift cblock
    swap ENTRY-BYTES BYTESHIFT rshift * + ;

header indexed?
: indexed? ( n -- f ) \ has the disk entry n is of an index?
    ENTRIES u/mod  indexed @ swap rshift  d# 1 and nip ;

\ A label is a counted string: an entry starts with its own.

\ the cells a label is kept in, the most an entry has room for
header LABEL-CELLS
meta disk-entry-type cell-bytes 1- + cell-bytes /
target constant LABEL-CELLS

\ a cell at a time; of the last, only what is among the u
: same-chars? ( a1 a2 u -- f ) \ the first u of each; u is not 0
    >r over - r> swap >r                ( a u ) ( R: a2 less a1 )
    begin
        over dup @ swap r@ + @ xor      ( a u x ) \ 0 if the same
        over CELLB >
    while
        if 2drop rdrop false exit then
        CELLB -  swap 1+ swap
    repeat
    rdrop  swap CELLB swap - d# 3 lshift lshift  nip 0=
;

header label?
: label? ( label1 label2 -- f ) \ are they the same?
    over @ h# ff and 1+ same-chars? ;

header label-text
: label-text ( c-addr u a -- ) \ as a label in the cells from a
    d# 0 over !  >r  bounds                 ( end c-addr )
    begin 2dup xor while
        dup c@ r@ char-add  1+
    repeat
    2drop rdrop
;
header label-at
: label-at ( "name" a -- )
    >r parse-name r> label-text ;

header label
: cw-label ( "name" -- label ) \ laid where data goes
    align here dup label-at  LABEL-CELLS >c tallot ;

\ from entry n on; a disk's first entry is the disk's own
: find-label ( label n -- n'|0 )
    dup ENTRIES DRIVES * = if 2drop d# 0 exit then
    dup ENTRIES 1- and 0= if
        dup indexed? if 1+ else ENTRIES + then
        find-label exit
    then
    2dup entry@ label? if nip exit then
    1+ find-label
;

: its-blocks ( n -- first blocks ) \ of entry n
    dup entry@ >r
    ENTRIES u/mod nip DISK-SHIFT lshift  r@ ENTRY-FIRST ifield +
    r> ENTRY-BLOCKS ifield
;

\ On the first disk that has the label; no blocks if none has.
\ The label is not to be in the block's buffer.
header labelled
: labelled ( label -- first blocks )
    d# 0 find-label dup if its-blocks exit then d# 0
;

\ ---- a file's own names

\ While a file is read, headers are laid in pieces of memory
\ above the image; when it is done they are out of
\ the dictionary.

$400 constant OWN-CELLS  \ a piece of memory for names,
$100 constant OWN-LEAST  \ and the least a block is begun with

\ the newest piece, and the dictionary's own hdp and hdl
create own 0 , 0 , 0 ,

\ the newest of the headers that stay: a chain of their own
\ until the file is done
create stays 0 ,

\ A piece: the piece before it, where its names end, the names.
: own-piece ( -- )
    own @ ?dup if hdp @ swap 1+ ! then
    OWN-CELLS halloc
    own @ over !  dup own !
    dup CELL2 + hdp !  OWN-CELLS + hdl !
;

: own-room ( -- ) \ before a block: room for the names it makes
    own @ 0= if exit then
    hdl @ hdp @ - OWN-LEAST u< if own-piece then
;

: dict-end ( -- a )
    \ the cell the dictionary's own headers end at
    own @ if own 1+ @ exit then  hdp @ ;

\ a file is begun: dpl, the scratch, where the dictionary's
\ headers end, the stays and the newest piece of the file this
\ is read from, or 0, and where its own names start
: own-names ( -- limit scr old stays piece base )
    dpl @  scratch @  dict-end  stays @  d# 0 stays !
    own @  dup 0= if
        hdp @ own 1+ !  hdl @ own CELL2 + !  own-piece
    then
    hdp @
;

\ the headers that stay, each into its chain: the oldest first,
\ so that the newest is found first
: stays-in ( -- )
    d# 0 stays @                            ( older newer )
    begin dup while  dup @ >r  tuck !  r>  repeat
    drop                                    ( oldest )
    begin dup while
        dup @ swap                          ( next hdr )
        dup its-chain  2dup @ swap !  !     ( next )
    repeat
    drop
;

\ ---- a file's own names, kept for the decompiler

\ In the blocks the disk's entry own-names has.  A record is a
\ cell with its top bit set, 1 more if the word is immediate;
\ the word's place; and its name.  A block is how many records
\ it has and then those.
\ A word of the scratch that only pushes a number has 2 more in
\ that cell, and the number where the place would be.  Other
\ code of the scratch has no record.

\ the first block, or 0; how many have records; how many in all
header own-kept create own-kept 0 , 0 , 0 ,
create own-fill 0 ,     \ the cells that are used of the last
bulk
\ the least place and the most of each block's words, and then
\ of its data
create own-ix
    meta disk-own-blocks 4 * cell-bytes * target allot
unbulk
create t-own ," own-names"

: own-where ( -- f ) \ is there anywhere to keep them?
    own-kept @ if true exit then
    t-own labelled  dup 0= if nip exit then
    OWN-BLKS min own-kept CELL2 + !  own-kept !
    BLKCELLS own-fill !  true
;

: own-buf ( -- a ) \ the block that records are going in
    own-kept @ own-kept 1+ @ + 1- cblock ;
header own-ix-of
: own-ix-of ( b -- a ) d# 2 lshift own-ix + ; \ block b's four
: own-ix-at ( -- a ) own-kept 1+ @ 1- own-ix-of ;

: own-none ( a -- ) \ a least and a most, of none
    d# -1 d# 1 rshift over !  d# 0 swap 1+ ! ;
: own-span ( x a -- ) \ those at a take in x
    2dup @ min over !  1+ tuck @ max swap ! ;

: own-more ( -- f ) \ another block, if there is one
    own-kept 1+ @ own-kept CELL2 + @ u< 0= if false exit then
    own-kept 1+ @ 1+  own-kept 1+ !
    d# 0 own-buf BLKCELLS cells-fill  update
    d# 1 own-fill !
    own-ix-at dup own-none CELL2 + own-none
    true
;

header data?
: data? ( x -- f ) \ is it where data is?
    VARS - DATA-CELLS u< ;

: name-cells ( hdr -- n ) \ the cells of its name
    CELL2 +  d# 0
    begin 1+ swap dup @ 0< >r 1+ swap r> until
    nip
;

\ the number, if the code at xt only pushes one and returns
header pushes
: pushes ( xt -- n true | false )
    dup i@ dup h# 8000 lit? 0= if 2drop false exit then
    lval swap                               ( n xt )
    begin
        1+ dup i@ dup h# c000 lit?          ( n xt w f )
    while
        lval rot + swap
    repeat
    nip h# 7403 = dup 0= if nip then
;

\ what a header's record has where the place goes, and 2 if
\ that is a number
: rec-key ( hdr -- key kind true | false )
    1+ @ d# 1 lshift d# 1 rshift
    dup SCRATCH0 u< if d# 0 true exit then
    pushes if d# 2 true exit then  false
;

\ is it code, and on another page than the block's words?
: page-left? ( key kind -- f )
    if drop false exit then
    own-ix-at 1+ @ ?dup if
        xor d# 12 rshift 0<> exit
    then
    drop false
;

\ kept as a record, if there is room.  A block has words of one
\ page, so that its least and its most are near each other
: own-rec ( hdr -- )
    dup rec-key 0= if drop exit then
    2dup page-left? -rot >r >r              ( hdr f ) ( R: kind key )
    over name-cells CELL2 +                 ( hdr f n )
    tuck own-fill @ + BLKCELLS u> or if     ( hdr n )
        own-more 0= if 2drop rdrop rdrop exit then
    then
    >r  dup own-buf own-fill @ +            ( hdr hdr to )
    tuck r@ cells-move  r> own-fill +!      ( hdr to )
    swap 1+ @ TOPBIT rshift  d# 1 TOPBIT lshift or
    r> swap r@ or                           ( to key first )
    3rd !  dup rot 1+ !                     ( key ) ( R: kind )
    r@ 0= over data? or if
        dup own-ix-at r@ + own-span
    then
    drop rdrop  d# 1 own-buf +!  update
;

: keep-run ( a e -- ) \ the headers from a up to e
    begin 2dup u< while
        over own-rec  swap dup name-cells + CELL2 + swap
    repeat
    2drop
;

: piece-after ( piece -- piece' ) \ after 0 is the oldest
    own @ begin 2dup @ xor while @ repeat nip ;

\ the headers from base on, which is in piece, the oldest first
: own-keep ( base piece -- )
    hdp @ own @ 1+ !
    begin
        tuck 1+ @ keep-run                  ( piece )
        dup own @ xor
    while
        piece-after  dup CELL2 + swap
    repeat
    drop
;

\ the names from base on are kept, and the pieces since piece
\ given back; with 0 for piece, headers are the dictionary's
: own-free ( piece base -- )
    own-where if
        dup 3rd ?dup 0= if d# 0 piece-after then  own-keep
    then
    hdp !
    begin dup own @ xor while
        own @  dup @ own !  OWN-CELLS hgive
    repeat
    ?dup if OWN-CELLS + hdl ! exit then
    own 1+ @ hdp !  own CELL2 + @ hdl !
;

\ The headers linked since the file began are the first of each
\ chain: those laid at old or after.  Of them the file's own,
\ laid at base or after, are out of the chain whose first is in
\ the cell p.

: own-out ( old base p -- old base )
    begin
        dup @ >r         ( old base p ) ( R: h )
        3rd r@ u> 0=
    while
        over r@ u> if
            drop r>      ( old base h )
        else
            r> @ over !  ( old base p )
        then
    repeat
    rdrop drop
;

\ the file is done: its own headers are out of the dictionary,
\ and what it had of the scratch is given back
: own-done ( limit scr old stays piece base -- )
    >r rot r>               ( limit scr stays piece old base )
    CHAINS negate
    begin dup while
        >r  forth CHAINS + r@ + own-out  r> 1+
    repeat
    drop nip  d# 0 lastword !
    stays-in  own-free
    stays !  scratch-back  dpl !
;

\ a header that is the dictionary's, and not the file's own
: public ( "name" -- )
    own @ 0= if mkheader exit then
    hdp @ hdl @  own 1+ @ hdp !  own CELL2 + @ hdl !
    mkheader
    hdp @ own 1+ !  hdl !  hdp !
;

\ The code compiled next is found by this name once the file is
\ done.
header header
: name-stays ( "name" -- )
    own @ 0= if parse-name 2drop exit then
    public  lastword @ 1+ stay-xt !
    stays @ lastword @ !  lastword @ stays !  d# 0 lastword !
;

\ ---- a file's own words that only push a number

\ The code of one goes to the scratch, unless its name stays or
\ join.fs does not compile the number inline.

: staying? ( -- f ) \ does a name that stays have the next code?
    stay-xt @ dup if @ cp @ = then ;

: aside? ( x -- f ) \ may the word that pushes x go there?
    own @ 0=  cp-kept @ or  staying? or
    if drop false exit then
    cw-meta  cp @ swap  tliteral exit,      ( xt )
    dup dup small dup 0< if 2drop false else number? then
    swap cp !  cw-target ;

: aside ( x xt -- ) \ xt defines the word that pushes x
    swap aside? dup >r if cw-meta then
    execute  r> if cw-target then ;

\ In a definition each compiles the kernel's word.
header-imm constant
:noname ( x "name" -- )
    state @ if ['] tconstant compile, exit then
    dup ['] tconstant aside ;
header-imm create
:noname ( "name" -- )
    state @ if ['] tcreate compile, exit then
    align here ['] tcreate aside ;
header-imm variable
:noname ( "name" -- )
    state @ if ['] variable compile, exit then
    align here ['] variable aside ;

\ ---- a file, read

create line-said 0 ,    \ true while anything is on the line

: line-ends ( -- ) line-said @ if cr then  d# 0 line-said ! ;

\ n as the file begins, a dot for each block
header dotted
: dotted ( label i n -- )
    swap if 2drop [char] . emit else nip . then ;

\ ( label i n -- ): says that block i of the n that a file has
\ starts, or with 0 for i that the file does.
header 'block-said create 'block-said 0 ,
meta t' dotted t' 'block-said tvar! target

: block-said ( first end blk label -- first end blk )
    >r  3dup rot tuck -  1+ -rot -          ( first end blk i n )
    r> -rot  'block-said @ execute
;

: file-blocks ( first end label -- ) \ loaded, and each said
    >r  over 1-  r@ block-said  1+          ( first end blk )
    begin
        2dup xor
    while
        r@ block-said  own-room
        dup >r swap >r swap >r  load  r> r> r> 1+
    repeat
    rdrop 2drop drop
;

: source? ( type -- f ) dup TYPE-SOURCE = swap TYPE-APP = or ;

: source-blocks ( label -- first end ) \ it throws if none has it
    d# 0 find-label
    dup 0= d# 38 -throw
    dup entry@ ENTRY-TYPE ifield source? 0= d# 38 -throw
    its-blocks over +
;

\ Drawing borrows the cells at here, so the label is copied
\ before it is typed.
header include-named
: include-named ( label -- ) \ the source of that label
    file-room
    LABEL-CELLS halloc  tuck LABEL-CELLS cells-move  dup >r
    line-ends  dup ctype space  true line-said !
    dup ['] source-blocks catch
    ?dup if r> LABEL-CELLS hgive throw then
    rot own-names                           ( first end label' ) >r >r >r >r >r >r
    ['] file-blocks catch  dup if nip nip nip then
    r> r> r> r> r> r> own-done  r> LABEL-CELLS hgive
    line-ends  throw
;

header include
: include-label ( "label" -- )
    align here dup label-at include-named ;

\ A file that has been required has a word of its name, which
\ does nothing.
header require
: require-label ( "label" -- ) \ included, if it has no such word
    >in @  parse-name sfind if 2drop exit then
    2drop  dup >r >in !  include-label
    blk @ ?dup if block drop then       \ the label, read again
    r> >in !  public attach exit,
;
