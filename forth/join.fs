\ join.fs - the nucleus's peephole

\ An instruction being compiled is combined with the one or two
\ before it, if one instruction does the same (compose.fs).  No
\ instruction before syncpt, where a branch lands, is changed.
\ 7403 exit, 643c +, 6800 @, 6308 !, 6400 does nothing, 8000 a
\ literal pushed, c000 added, b000 f000 a variable (MODEL.md).

create jn 0 ,          \ the instruction being compiled

\ an ALU instruction with no return, that no branch lands after
: plain? ( ia -- f )
    dup syncpt @ u< if drop false exit then
    i@ h# f000 and h# 6000 =
;

include compose.fs

\ folds.fs puts here where its table of the kinds of instruction
\ that are never one instruction together is.  Five cells: the
\ shift and the mask that give the first instruction's kind, the
\ same for the second's, and how many bits the second's is.
\ Then a bit for each pair of kinds, in fields of sixteen bits.
create never-at 0 ,

: its-kind ( w a -- k ) \ by the shift and the mask at a
    tuck @ rshift  over 1+ @ and nip ;

: never? ( a b -- f ) \ true if a then b are never one
    never-at @ >r                           ( a b ) ( R: table )
    r@ d# 2 + its-kind  swap r@ its-kind    ( kb ka )
    r@ d# 4 + @ lshift or                   ( i )
    dup d# 4 rshift  r> d# 5 + (>i) + i@    ( i bits )
    swap d# 15 and rshift  d# 1 and 0= ;

: join1 ( -- f ) \ jn and the two before, or the one, as one
    prev plain? 0= if false exit then
    prev 1- plain? if
        prev 1- i@ prev i@ jn @ jthree ?dup if
            jn !  d# -2 cp +!  true exit
        then
    then
    prev i@ jn @  2dup never? if 2drop false exit then
    jtwo ?dup if
        jn !  d# -1 cp +!  true exit
    then
    false
;

: lval ( insn -- n ) \ the number a literal has
    h# fff over and >r
    d# 12 rshift d# 3 and d# 12 *  r> swap lshift ;

: lit? ( insn kind -- f ) \ h# 8000 a push, h# c000 an add
    over h# c000 and =  swap h# 3000 and h# 3000 <>  and ;

\ the address just pushed, and how many instructions push it
: var-lit ( -- address n | 0 )
    prev i@ dup h# 8000 lit? if lval d# 1 exit then
    dup h# c000 lit?  prev 1- i@ h# 8000 lit?  and if
        lval prev 1- i@ lval + d# 2 exit
    then
    drop d# 0
;

: var, ( insn -- ) \ @ or ! after a variable's address is one
    >r
    var-lit ?dup 0= if r> code, exit then
    ( address instructions )
    cp @ over - syncpt @ <
    rot VARS - dup d# 4095 u> rot or if  ( instructions place )
        2drop r> code, exit
    then
    swap negate cp @ + cp !
    r> h# 6308 = if h# f000 else h# b000 then or code,
;

\ ---- numbers: code that only computes a number is run, and
\ the number compiled.  folds.fs lists the instructions that
\ compute one number from one or from two, and puts here those
\ that compute one from none: true and false.

create of-none 0 , 0 ,

: of-none? ( w -- f )
    dup of-none @ =  swap of-none 1+ @ =  or ;

\ folds.fs puts here the bits that r@ and r> both have, a mask
\ and their value under it; and the same for dup, r@ and r>
create of-r 0 , 0 , 0 , 0 ,

: folds ( -- ia ) folds-at @ ;

\ folds.fs puts here where its list of the instructions that
\ compute a number is: how many from one number, how many from
\ two, and then the instructions, a cell each
create numbers-at 0 ,
\ and here the bits every one of them has: a mask, and their
\ value under it
create of-number 0 , 0 ,

\ how many numbers w computes one from, 1 or 2, if it is one of
\ those folds.fs lists, and 0 if it is not.  The list is
\ searched for a w that has the bits every one of them has.
: makes ( w -- n )
    dup of-number @ and  of-number 1+ @ xor if
        drop d# 0 exit
    then
;into listed

: listed ( w -- n ) \ the same, for a w that has those bits
    numbers-at @ d# 2 +                             ( w a )
    numbers-at @ @ over +  numbers-at @ 1+ @ +  swap ( w end a )
    begin
        2dup xor
    while
        >r  over r@ @ = if
            2drop  r> numbers-at @ d# 2 + -
            numbers-at @ @ u<  d# 2 +  exit
        then
        r> 1+
    repeat
    2drop drop d# 0
;

\ how many numbers are needed before w, going back: a push
\ gives one, what `makes` n takes n and gives one, and what
\ computes one from none gives one
: wants ( wanted w -- wanted' true | false )
    dup h# 8000 lit? if drop 1- true exit then
    dup h# c000 lit? if drop true exit then
    dup makes ?dup if nip 1- + true exit then
    of-none? if 1- true exit then
    drop false
;

: number-at ( e -- s | 0 )
    \ where the number that ends at e starts
    d# 1 swap                                       ( wanted a )
    begin
        1-  dup syncpt @ u< if 2drop d# 0 exit then
        >r  r@ i@ wants 0= if rdrop d# 0 exit then  r>
        over 0=
    until
    nip
;

: number@ ( s e -- n ) \ run, with an exit put at e
    dup i@ >r  ( R: the instruction at e )
    cp @ >r  dup cp !  exit,  r> cp !
    >r execute
    r> r> swap i!
;

: renumber ( n s -- )
    \ compiles n over the code from s, if n is at most as long
    syncpt @ >r  cp @ dup syncpt ! >r
    over tliteral  cp @ r@ -  r@ cp !
    ( n s len ) ( R: syncpt, where the code ends )
    over r> swap - u>  r> syncpt !  if 2drop exit then
    cp ! tliteral
;

: room? ( -- f ) \ past the code, for a number to be tried in
    cp @ h# fff and h# ff0 u< ;

: tidy ( -- f ) \ a number just compiled, as few instructions
    cp @ number-at dup if
        dup cp @ number@ swap renumber  true
    then
;

: fold ( -- f ) \ jn compiled, if what ends with it is a number
    jn @ code,  tidy dup 0= if d# -1 cp +! then
;

\ ---- after dup, r@ or r>, a push and an instruction are the
\ push and another instruction.  folds.fs has a set of rules
\ for each of the three, and says what a rule is.
: set-of ( x -- set | 0 ) \ the set for dup, r@ or r>
    folds d# 5 +                                    ( x set )
    folds i@ negate                                 ( x set -n )
    begin
        dup
    while
        >r  2dup i@ = if rdrop nip exit then
        dup 1+ i@ d# 3 * + d# 2 +  r> 1+
    repeat
    drop 2drop d# 0
;

\ w as the first rule of the set that it matches changes it
: crossed ( w set -- y | 0 )
    dup d# 2 +  swap 1+ i@ d# 3 *  bounds  ( w end rule )
    begin
        2dup xor
    while
        >r  over r@ i@ and  r@ 1+ i@ = if
            drop  r> d# 2 + i@ xor  exit
        then
        r> d# 3 +
    repeat
    2drop drop d# 0
;

: pushed ( -- n ) \ how many instructions pushed what was pushed
    prev i@ dup h# c000 and h# 8000 = if drop d# 1 exit then
    dup of-none? if drop d# 1 exit then
    h# c000 lit? if
        prev 1- i@ h# c000 and h# 8000 =  d# 2 and  exit
    then
    d# 0
;

\ the n instructions after the one at `at` go down over it
: push-down ( n at y -- end end )
    jn !  swap bounds                               ( end at )
    begin 2dup xor while
        dup 1+ i@ over i!  1+
    repeat
    d# -1 cp +!
;

\ a dup, r@ or r>, what is pushed and jn become what is pushed
\ and another instruction
: across ( -- )
    pushed ?dup 0= if exit then                     ( n )
    prev over -                                     ( n at )
    dup syncpt @ u< 0= if
        dup i@ set-of ?dup if                       ( n at set )
            jn @ swap crossed ?dup if push-down then
        then
    then
    2drop
;

: join, ( insn -- ) \ compiled, unless it comes to 6400
    jn !  join1 if begin join1 0= until across then
    jn @ dup h# 6400 = if drop exit then  code, ;

\ ---- a 0 was compiled as false.  folds.fs has two lists of
\ sets of rules for it, and says what a set is.
: zero-part ( -- ia ) folds dup 1+ i@ + ;
: set-past ( set -- set' ) dup d# 2 + i@ d# 3 * + d# 3 + ;

: zero-at ( set -- ia | 0 )
    \ the address of the instruction the set's rules change
    1+ i@ ?dup if
        prev 1- i@ <> if d# 0 exit then
        prev d# 2 -
    else
        prev 1-
    then
    dup plain? and
;

: zero-test ( -- f ) \ compiles jn, an =, by a rule for X 0 =
    zero-part i@ jn @ <> if false exit then
    zero-part d# 2 +                                ( set )
    begin
        dup i@
    while
        dup zero-at ?dup if                         ( set ia )
            2dup i@ swap 1+ crossed ?dup if         ( set ia y )
                over i!  1+ cp !  i@ join,  true exit
            then
            drop
        then
        set-past
    repeat
    drop false
;

: before-zero ( -- f ) \ changes jn by a rule for A 0 jn
    prev 1- plain? 0= if false exit then
    zero-part dup 1+ i@ +                           ( set )
    begin
        dup i@
    while
        dup i@ prev 1- i@ = if
            jn @ over 1+ crossed ?dup if            ( set y )
                jn !  1+ i@ prev 1- i!  d# -1 cp +!  true exit
            then
        then
        set-past
    repeat
    drop false
;

: add-back ( -- f )
    \ moves the add before jn, a +, back by a rule
    jn @ h# 643c <> if false exit then
    prev i@ h# c000 lit? 0= if false exit then
    prev 1- plain? 0= if false exit then
    prev 1- i@  folds dup d# 3 + i@ +  crossed 0= if
        false exit
    then
    prev 1- i@  prev i@ prev 1- i!  prev i!  true
;

: store-set? ( set -- f ) \ do the set's B and A match the code?
    dup i@ prev i@ =  swap 1+ i@ prev d# 2 - i@ =  and ;

: stored-as ( set y -- ) \ replaces A X B, and jn with y
    jn !  d# 2 + i@ prev d# 2 - i!  d# -2 cp +! ;

: store-rule ( -- ) \ changes jn, a !, by a rule for A X B !
    jn @ h# 6308 <> if exit then
    prev 1- plain?  prev d# 2 - plain?  and 0= if exit then
    folds dup d# 2 + i@ +                           ( set )
    begin
        dup i@
    while
        dup store-set? if
            prev 1- i@ over d# 2 + crossed
            ?dup if stored-as exit then
        then
        dup d# 3 + i@ d# 3 * + d# 4 +
    repeat
    drop
;

: emit-lit ( w -- ) \ a literal: after an add, tidy
    dup code,  h# c000 lit? if room? if tidy drop then then ;

\ jn, a +, is added to the number before it, where that is no
\ more instructions than the number is
: add-to ( -- f )
    jn @ h# 643c <> if false exit then
    cp @ number-at ?dup 0= if false exit then
    dup cp @ number@                ( s n )
    dup d# 36 rshift if 2drop false exit then
    over cp @ swap - >r             ( s n ) ( R: its length )
    cp @ >r  dup h# c000 segs,      ( s n ) ( R: length end )
    cp @ r@ -  r> cp !              ( s n added )
    r> u> if 2drop false exit then
    swap cp !  h# c000 segs,  true
;

: after-lit ( -- ) \ compiles jn, which follows a literal
    jn @  dup h# 6800 = over h# 6308 = or if var, exit then
    drop  add-back if jn @ join, exit then
    across  jn @ code,
;

: after-zero ( -- f ) \ compiles jn by a rule, if it follows a 0
    prev i@ of-none 1+ @ <> if false exit then
    zero-test if true exit then
    before-zero dup if jn @ join, then
;

: after-none ( -- ) \ compiles jn, which follows false or true
    after-zero if exit then  across
    jn @ dup h# c and d# 4 = if code, exit then  join,
;

\ ---- after dup, r@ or r>, what r@ or r> pushes and jn are
\ that push and another instruction.  folds.fs has a set of
\ rules for each pair of the two that has any.  The push is
\ compiled again, now that what was before it is gone.
: r-set? ( set w -- f ) \ is the set for w, after what is here?
    over 1+ i@ = if i@ prev 1- i@ = exit then  drop false ;

: r-before? ( -- f ) \ could what is before the push have a set?
    prev 1- i@ of-r d# 2 + @ and of-r d# 3 + @ <> if
        false exit
    then
    prev 1- plain? ;

: across-r ( w -- f ) \ w was pushed.  True if a rule took jn
    dup of-r @ and of-r 1+ @ <> if drop false exit then
    r-before? 0= if drop false exit then
    >r  folds dup d# 4 + i@ +               ( set ) ( R: w )
    begin
        dup i@
    while
        dup r@ r-set? if
            jn @ over 1+ crossed ?dup if    ( set y )
                nip  d# -2 cp +!  r> join,  join,  true exit
            then
        then
        set-past
    repeat
    drop rdrop false
;

: after-push ( -- f ) \ compiles jn if it follows a push
    prev i@ dup h# 8000 and if drop after-lit true exit then
    dup of-none? if drop after-none true exit then
    across-r
;

: none, ( -- f )
    \ compiles false or true as it is, unless the instruction
    \ before it moves a stack down
    jn @ of-none? 0= if false exit then
    prev i@ d# 10 and if false exit then
    jn @ code,  true
;

: emit0 ( w -- ) \ an instruction of a word compiled inline
    dup h# 8000 = if drop of-none 1+ @ then
    dup h# 8000 and if emit-lit exit then
    dup h# 1000 and if h# effc and then     \ without the return
    jn !
    prev syncpt @ u< 0= if
        room? if
            jn @ makes if fold if exit then then
            add-to if exit then
        then
        after-push if exit then
        none, if exit then
    then
    store-rule  jn @ join,
;

: lays ( xt n -- ) \ n instructions of a word, inline
    bounds begin 2dup xor while dup i@ emit0 1+ repeat 2drop ;

: quiet? ( w -- f ) \ does w do the same for any value in R?
    dup h# ff3 and h# d00 = if drop true exit then
    dup h# c00 and h# c00 <>  swap h# 300 and h# 100 <>  and ;

\ of a word inline: w goes on (0), is the last (1), or cannot
\ be inline (-1): a call, a branch, or what uses or moves R
: inline-kind ( w -- k )
    dup h# 8000 and if drop d# 0 exit then
    dup h# e000 and h# 6000 <> if drop d# -1 exit then
    dup h# 1000 and if
        dup quiet? swap d# 3 and d# 3 = and if d# 1 exit then
        d# -1 exit
    then
    dup quiet? swap d# 3 and 0= and if d# 0 exit then
    d# -1
;

\ how many instructions a word is inline, a bare exit not
\ counted, or -1 if it cannot be inline or is too long
: small ( xt -- n )
    d# 0 swap                                       ( n ia )
    begin
        over d# 3 > if 2drop d# -1 exit then
        dup i@                                      ( n ia w )
        dup h# 7403 = if 2drop exit then
        inline-kind ?dup if
            nip 0< if drop d# -1 exit then  1+ exit
        then
        1+ swap 1+ swap
    again
;

\ A small word is tried inline, and called if that is longer.
\ keep copies the cells that hold the eight instructions before
\ cp to past the code, and moves syncpt up to those eight; fits
\ puts the cells back.

\ KEPT is how many cells eight instructions can be in, and
\ KEPT-ON how many cells on they are kept, which is past the
\ sixteen instructions after cp
meta
cell-bytes 2/ constant per-cell
:: KEPT     8 per-cell 2* 2 - + per-cell / literal ;
:: KEPT-ON  #24 per-cell 2* 2 - + per-cell / literal ;
target

: roomy? ( -- f ) \ past the code, for what is kept
    cp @ h# fff and h# fe0 u<
    cpe @ cp @ - h# 20 u< 0=  and ;

: keep ( -- syncpt cp ) \ before a word is tried
    syncpt @ cp @
    dup d# 8 -  dup syncpt @ max syncpt !
    (i>)  dup KEPT-ON +  KEPT cells-move ;

\ true if no more than `more` instructions were added; if not,
\ the code is as it was
: fits ( syncpt cp more -- f )
    over + cp @ u< if
        dup cp !  d# 8 - (i>)  dup KEPT-ON + swap
        KEPT cells-move
        syncpt !  false exit
    then
    drop syncpt !  true ;

\ the word just called, to be tried again with what comes next
create waits 0 ,        \ its xt, or 0

\ w is what comes next.  If the waiting word's call is still
\ the last instruction, the word and w are tried inline in its
\ place.  True if w was compiled.
: again? ( w -- w false | true )
    waits @ ?dup 0= if false exit then      ( w xt )
    d# 0 waits !
    prev i@ over near h# 4000 or <>
    syncpt @ cp @ = or  roomy? 0= or if drop false exit then
    d# -1 cp +!
    2dup >r >r  keep 2swap                  ( syncpt cp w xt )
    dup small lays  emit0
    d# 2 fits if rdrop rdrop true exit then
    r> r> (compile,)  false ;

: emit1 ( w -- ) \ emit0, after a waiting word is tried again
    dup h# 8000 and 0= if
        dup h# 1000 and if h# effc and then
        again? if exit then
    then
    emit0 ;

\ compiles the instruction after the call of it, and returns to
\ its caller's caller: each word below compiles one instruction.
\ Where nothing is being compiled, as in a line typed at the
\ prompt, it goes on past that instruction into the rest of the
\ word, which takes its own return address off the return stack,
\ does there what the instruction does, and puts the address
\ back.  So a line may put a cell there and take it back.
: offered ( -- )
    r>  state @ if i@ emit1 exit then
    1+ >r ;
inline-operand
header-imm >r      :noname  offered >r      r> swap >r >r ;
header-imm r>      :noname  offered r>      r> r> swap >r ;
header-imm r@      :noname  offered r@      r> r@ swap >r ;
header-imm rdrop   :noname  offered rdrop   r> rdrop >r ;

\ an exit: texit makes a call before it a jump; an exit it
\ compiles instead is taken back and given to join,
: returns ( -- )
    cp @  texit  cp @ = if exit then
    d# -1 cp +!  h# 7403 join, ;
header-imm exit    :noname  returns ;
header-imm ;       :noname  returns attach t[ ;

: placed ( xt n -- ) \ inline, whatever comes of it
    dup 0= if 2drop exit then
    over i@ emit1  1- swap 1+ swap lays ;

: number? ( xt n -- f ) \ does the word only push a number?
    over i@ h# 8000 lit? >r  + 1- i@ h# 8000 and  r> and ;

: near? ( xt -- f ) \ does one instruction call it from here?
    dup d# 12 rshift 0=  swap cp @ xor d# 12 rshift 0=  or ;

create placing 0 ,      \ true after in-place
header-imm in-place  :noname  true placing ! ;

\ a trial is for a word of two instructions or more that one
\ instruction calls, not a number and not after in-place; any
\ other small word is inlined outright
: tried? ( xt n -- f )
    placing @  d# 0 placing !  if 2drop false exit then
    dup d# 2 < if 2drop false exit then
    over near? 0= if 2drop false exit then
    number? 0=  roomy? and ;

\ a call, if xt is being defined or is not small; inline, by
\ a trial if tried? says.  A word whose trial failed waits.
: pcompile, ( xt -- )
    dup thisxt @ = if (compile,) exit then
    dup small dup 0< if drop (compile,) exit then   ( xt n )
    2dup tried? 0= if placed exit then
    d# 0 waits !
    over >r  keep 2swap lays
    d# 1 fits if rdrop exit then
    r> dup (compile,) waits ! ;
