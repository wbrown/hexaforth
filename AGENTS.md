# Hexaforth

Hexaforth is a stack machine, a Forth system that runs on it, and three implementations of the machine: `vm.c` (the reference VM, in C), two AArch64 kernels in `baremetal/` that run under QEMU, and Verilog in `rtl/`. The Forth system is a nucleus (kernel, interpreter, compiler, dictionary, tasks) and, where the machine has a display, a desktop of windows and applications.

`MODEL.md` specifies the machine, and the kernels and the Verilog are tested against `vm.c`. If code and `MODEL.md` disagree, report it and leave `MODEL.md` as it is. A change to what the machine does changes `MODEL.md`, `vm.c`, both kernels and the Verilog together.

## Rules

- Say that something builds, runs or passes only when a tool result in this session shows it, and quote that result. Quote only output that a tool actually printed.
- Do not call a word tested on one input. Run it on a second input that differs from the first, and make the inputs lopsided: two different numbers, and a cell whose two halves differ. A word that takes two values the wrong way round gives the right answer whenever the two are equal, so `7 7` and a cell of all ones hide that fault, and `17 5` and `$100000000` show it (Developing and debugging a word, step 2).
- A tool call that returned an error left everything as it was. Do not make the same call again, because it returns the same error. Read what the error names and change that in the call. After a second error from one tool, do the step with another: `write` puts a whole file in place where `edit` failed.
- Run commands yourself with the tools, including any you would otherwise hand to the user.
- Do not work a whole solution out before running anything. A turn that ends inside its reasoning is discarded, so write one line, run it, and choose the next step from what it printed.
- Do not trace a definition by hand. To trace it is to go through it word by word and work out what each word leaves on the stack. A trace by hand goes wrong in the same place as the definition, because both come from what you meant each word to do. So it shows the definition right just after the machine has shown it wrong, and the next thought is that `swap`, `u<` or `!` must be at fault. They are not: the machine keeps the stack, and the machine is right. When a word gives a wrong answer, the next thing you write is a command, and never "let me check my algorithm" or "let me trace through this". Run the word with `--expect`, which prints what every step left on the stack (Developing and debugging a word, step 3).
- Do not add lines that print, and do not write a debug version of a word, to see its intermediate values. `--expect` and `--trace` print every one of them, each variable by its name, from the word as it is.
- Do not work out by hand what a line outside a definition leaves on the stack. Run the line with `--evaluate` and read the stack that `hexaforth` prints.
- Do not reason inside a tool call's arguments. Decide what a file will contain before you write it, and put only that in the call: `hexaforth` types a file line by line, so a note to yourself in it is a line of undefined words.
- When the user asks a question about work in progress, stop all running and editing, and answer the question: yes or no first, then what was done and why. End the answer there, because the user decides what happens next. "Stop" means the same.
- Report what was done, what failed, and what the user must decide. A decision stays decided once it is made, so act on it.
- The project is written in C and Forth, so a test, a generator or a measuring tool is C in the tree that CMake builds and runs. Python, shell scripts and Makefiles stay out of the tree.
- Each fact (an encoding, a layout, a table, a size) is defined in one place, and everything else is generated from it or reads it there. Refer to a size or an address by its name.
- Measure instead of estimating. Find out what instructions do by running them on `vm.c`, and what a change costs by running the benchmark before and after it. Runtime is counted in cycles, because a memory read, a shift and a multiply each take more than one.
- The ALU's operation field is full and the design depends on the fields composing, so look for speed in the fields the machine has, and leave its operations as they are.

In the shell:

- Edit a file with the `edit` tool and create one with the `write` tool. Read a file with the `read` tool, and search with the `grep` and `glob` tools. The shell is for running programs.
- A shell call is one program and its arguments, run from the top of the tree. Do not use `&&`, `||`, `;`, pipes, `<` or here-documents. Do not run `cd`, `echo`, `cat`, `head`, `tail`, `sed`, `awk`, `grep`, `sort`, `wc`, `diff`, `python` or a debugger.
- Read a program's output whole, and give each program a call of its own. Four calls that break the rule above, each with the call to make in its place:
  - Wrong: `./hexaforth --typed scratch/try.fs 2>&1 | tail -6`. Right: `./hexaforth --typed scratch/try.fs`. `tail` and `head` cut the output, and the line with the `error:` can be in the part they cut. The stack and the reason the machine stopped are the last lines `hexaforth` prints.
  - Wrong: `ls scratch && ./hexaforth --typed scratch/try.fs`. Right: the `glob` tool for the files, and then `./hexaforth --typed scratch/try.fs` in a call of its own.
  - Wrong: `./hexaforth --evaluate 'words' | grep mod`. Right: the `grep` tool on `doc/words.md`, which has every word with its stack comment.
  - Wrong: `./hexaforth --typed scratch/try.fs --trace '5 0 10 between? .' 2>&1 | grep between | sed -n '35,60p'`. Right: `./hexaforth --typed scratch/try.fs --trace '5 0 10 between? .'`. A trace is a line for each step of your definitions and nothing more, so one call prints all of it. A piece cut out of it leaves the rest for another call, and each call is another turn.
- Ask the tree's own tools (Tools, below) about an image, a profile or a program's output, and extend one of them when the question is beyond them all.

## The machine

- A cell is 64, 32 or 16 bits. The system is built and tested at all three sizes (`util/machines`), and 64 is the default.
- Memory is an array of cells. An address is a cell number, and `@` and `!` fetch and store one cell. The machine counts in cells and instructions throughout.
- There are two stacks, data and return, both separate from memory. T is the top of the data stack, N the cell under it, and R the top of the return stack.
- An instruction is 16 bits, and code is addressed by instruction. A wider cell holds several instructions, the first in its low bits.

| Top bits | Instruction |
|---|---|
| `1` | literal |
| `000` | jump |
| `001` | conditional jump, which pops T and jumps if it was zero |
| `010` | call |
| `011` | ALU instruction |

A literal holds a 12-bit number and a shift of 0, 12 or 24, and either pushes the shifted number or adds it to T. The fourth value of its shift field makes it fetch or store one of the 4,096 cells starting at `VAR_BASE`, so a variable kept there costs one instruction to fetch or to store.

An ALU instruction is made of fields in place of an opcode. Its fields select the input (N, T, the cell T points to, or R), one of sixteen operations, where the result goes (T, R, the cell T points to, or port T), how each stack moves, and whether to return. Every combination is an instruction, and a baseword such as `dup` or `+` is a name for one of them (`vm_opcodes.h`).

A literal is unsigned, so adding 1 is one instruction and subtracting 1 is two, and loops count up. A shift count is taken modulo 64 at every cell size. Code is in pages of 4,096 instructions, and a call within a page, or into page 0 where the kernel is, is one instruction, while a call into any other page pushes the address and calls `execute`.

## Writing Forth

The system is an image, and `./hexaforth`, at the top of the tree, runs it. To write a word, put Forth in a file under `scratch/` and run the file. `hexaforth` types the file at the system's prompt, a line at a time, as a person would.

```
./hexaforth --typed scratch/try.fs
```

Before you write a word:

- Run `./hexaforth --evaluate '1 2 + .'`. If it prints `1 2 + . 3  ok`, the system is ready, and Forth that you type at it needs nothing else. Do not build anything before typing Forth at it. If the shell says that `./hexaforth` is missing, or `./hexaforth` says that an image is, the system has yet to be built, and `cmake --build build/cmake` builds it, once (Changing the system, below).
- Do not read the source under `forth/` to find out what a word does. The table of core words below has each word's stack comment, `doc/words.md` has the stack comment of every other word, and one run of the word on numbers shows the rest: `./hexaforth --evaluate '17 5 u/mod . .'` prints `3 2`, the quotient and then the remainder.

For example, with this in `scratch/try.fs`:

```forth
\ the square of a number, and a cell in hex
: square ( n -- n*n ) dup * ;
7 square .
-1 .x
s" hello" type
1 2 +
```

the command prints:

```
\ the square of a number, and a cell in hex  ok
: square ( n -- n*n ) dup * ;  ok
7 square . 49  ok
-1 .x $FFFFFFFFFFFFFFFF  ok
s" hello" type hello ok
1 2 +  ok
bye 
data stack (1 cell, top last): $3
halted
to see both stacks after each instruction of a definition: ./hexaforth --typed scratch/try.fs --trace 'A LINE THAT RUNS IT'
```

Each line of the file is echoed, followed by what it printed and `ok`. The line `bye` above the data stack is `hexaforth`'s own: it types `bye`, which halts the machine, after the last line it is given. Do not put `bye` in a file. It halts the machine at that line, before the text of `--evaluate`, `--trace` or `--expect` is typed, so that text prints nothing. At the end `hexaforth` prints the data stack and the reason the machine stopped, and then the command that traces a line of yours. When a run prints a wrong answer, the next thing to do is to run the line that gave it with `--expect` and the answer you expected, or with that last line's `--trace`, before you think about the definition. A number after a `$` is hex, in what `.x` prints and in everything `hexaforth` itself prints, and it is written the way a hex number is typed, so it can be typed back as it is printed. `.x` prints every digit of the cell, and `hexaforth` leaves the leading zeros out. A number without the `$` is decimal. Quote this output when you report what a word does.

| In the output | Meaning |
|---|---|
| `ok` at the end of a line | the line ran. A line inside a definition that no `;` has ended yet was compiled into that definition, and it also ends with `ok` |
| `error: -13 17 5 /mod remainder` | a word is undefined. After the number comes the line as far as the word the error came from, so the undefined word is the last one shown, here `remainder`. The rest of the line is skipped, and the stack is emptied |
| `The definition of square began on line 1 and no ; has ended it, so line 2 was compiled into it.` | the line above this one, with its `error:`, was meant to run and was compiled, because the definition before it has no `;`. Its `error: -13` names the new word itself: a word is in the dictionary only once its `;` is reached. Put the `;` at the end of the definition and run again |
| `error: -8` | the dictionary or the code page is full |
| `error: -25 1 2 >r .s` | the line ended with a cell that `>r` put on the return stack still there, or took one with `r>` that it did not put there. A line takes back what it puts there: `1 2 >r .s r>` |
| `halted` | the file ran to its end, and the exit status is 0 |
| `halted after 1 uncaught error` | one line had an error, and the exit status is 1 |
| `halted at line 5 of scratch/try.fs: bye` | that line halted the machine before the rest of what the run was given was typed, and the line after this one says what was left: `That line halted the machine before hexaforth typed the text of --trace.` Take `bye` out of the file and run again. The exit status is 1 |
| `end of file inside an unfinished definition or [if]` | a `;` or a `[then]` is missing. For the text of `--evaluate` the line says `end of the text` |
| `stack out of range (data -1, return 5)` | a stack went below empty. The machine stops there with exit status 3, and the line `while running line 3: ...` gives the line, counted from the first line of the file. Step 6 of Developing and debugging a word finds the word at fault |
| `the machine stopped: it ran on` | an infinite loop, in the line that `while running line` gives |
| `scratch/try.fs left 1 cell on the data stack before the text was typed (top last): $3` | the first line of a run with text after a file whose lines left cells on the stack. Every run starts with an empty stack, so these are what the file's own lines left, and the text starts with them under its own cells: they are in the stack that `--expect` compares and in every line of a trace. Where the file was meant to leave none, one of its lines leaves more than it takes |
| `as expected` | the stack is the one that `--expect` was given |
| `expected (1 cell, top last): $FFFFFFFFFFFFFFFF` | the stack is another one. Every step of the text follows the line `halted`, with the stack after it |
| `A line ended in an error. Every step of the text, with the stack after it:` | a run with `--expect` had an error, which empties the stack, so the steps are printed in place of a verdict on the stack |
| `No file was given with --typed, so the text ran no definition and has no steps to print.` | a run with `--expect` left the file out. Name the file in the same run: `./hexaforth --typed scratch/try.fs --expect '7 square -> 49'` |
| `to see both stacks after each instruction of this: ./hexaforth --typed FILE --trace 'TEXT'` | the last line of a run of a file without the trace: the same run with the trace on. Run it when the run printed a wrong answer or stopped |

- `--evaluate 'TEXT'` types its text at the system in place of a file, so one line can be tried from the command line: `./hexaforth --evaluate '17 5 mod .'` prints `17 5 mod . 2  ok`. With `--typed` as well, the text is typed after the file's last line, where it can run the words the file defines. Only the text's lines are then printed: a line of the file is left out when it ran, and is printed with its error when it stopped at one. Put the text in single quotes, because inside double quotes the shell replaces `$ff`. A line with a `'` in it, such as `'q' emit`, goes in the file.
- Every run starts from the system as it was built, so a word defined in one run is gone in the next. Name the file with `--typed` in every run that uses its words: `./hexaforth --evaluate '7 twice .'` by itself ends in `error: -13 7 twice`.
- `--expect 'TEXT -> CELLS'` types its text the same way and sets the stack the text leaves beside the cells after the `->`, the top last. With `: square ( n -- n*n ) dup * ;` in the file, `./hexaforth --typed scratch/try.fs --expect '7 square -> 49'` prints `as expected`. With another stack it prints both stacks and then every step of the text, in that one run (Developing and debugging a word, steps 2 and 3). Write a cell as you type it or as a report prints it: `49`, `-1`, `$31`. The text leaves its answer on the stack, so it has no `.` and no `.x`.
- `--trace 'TEXT'` types its text the same way with the trace on, which prints a line for each step of your definitions as it runs, with the data stack and what they have put on the return stack (Developing and debugging a word, step 3). The trace of a word of forty lines is about sixty short lines, and it is all there is in the output, so read it whole.
- `--machine 16` and `--machine 32` run the file on the machine with cells of that size: `./hexaforth --machine 16 --typed scratch/try.fs`. The default is 64-bit cells.
- The cell with every bit set is typed `-1`. `-1` and `$FFFFFFFFFFFFFFFF` are the same cell, and that cell is also the largest unsigned number: a cell has no sign of its own, and `u<`, `um*` and `rshift` take it as unsigned.
  - `./hexaforth --evaluate '-1 $FFFFFFFFFFFFFFFF = .'` prints `-1`, which is true: they are one cell.
  - `./hexaforth --evaluate '-1 32 rshift .x'` prints `$00000000FFFFFFFF`, the upper half of all ones, shifted as an unsigned cell.
  - `./hexaforth --evaluate '-1 $FFFFFFFFFFFFFFF = .'` prints `0`, which is false: fifteen F's is another cell, and on the stack it looks the same as sixteen.

  So when a task or a test names that cell as a row of F's, type `-1` in its place: `-1 -1` for two of them. Do not type the row, because it is easy to type one F short.
- Keep a scratch file under `scratch/`, which git ignores.
- `words` prints every name in the dictionary, and `see square` prints a word's definition as the machine has it.
- `doc/words.md` lists every word of the system with its stack comment.

### Developing and debugging a word

The machine keeps the stack and prints it, so every step here is a run: words tried on numbers, a definition tested, a definition that gives a wrong answer traced, and a long word worked out in variables and then built on the stacks from small words that were each run first. Definitions go in the file. A line that runs them goes after them in the file, or on the command line with `--evaluate`, which leaves the file as it is.

1. Try the words on numbers before defining anything.

   ```
   ./hexaforth --evaluate '17 5 2dup mod'
   ```

   prints

   ```
   17 5 2dup mod  ok
   bye 
   data stack (3 cells, top last): $11 $5 $2
   halted
   ```

   so `2dup mod` left the two numbers and the remainder, 2. The stack is in hex, and `$11` is 17. Add the next words to the text and run it again: `17 5 2dup mod -rot /` leaves `$2 $3`, the remainder and the quotient.

2. Put the words that worked in a definition, and test it with inputs that differ from each other and whose answers you worked out beforehand. Where the system has a word that does part of the same work, compare with it. The file

   ```forth
   : /mod ( n1 n2 -- rem quot ) 2dup mod -rot / ;
   17 5 /mod . .
   -17 5 /mod . .
   100 7 /mod  100 7 / = .  100 7 mod = .
   ```

   prints

   ```
   : /mod ( n1 n2 -- rem quot ) 2dup mod -rot / ;  ok
   17 5 /mod . . 3 2  ok
   -17 5 /mod . . -3 -2  ok
   100 7 /mod  100 7 / = .  100 7 mod = . -1 -1  ok
   ```

   Give the machine the answer you worked out, and it does the comparing. `--expect 'TEXT -> CELLS'` types the text and sets the stack it leaves beside the cells after the `->`, the top last:

   ```
   ./hexaforth --typed scratch/try.fs --expect '17 5 /mod -> 2 3'
   ```

   prints

   ```
   17 5 /mod  ok
   bye 
   data stack (2 cells, top last): $2 $3
   as expected
   halted
   ```

   One right answer does not test a word, because a fault can hide behind the input. This `/mod` divides the wrong way round, with a `swap` before its `/`:

   ```forth
   : /mod ( n1 n2 -- rem quot ) 2dup mod -rot swap / ;
   ```

   `./hexaforth --typed scratch/try.fs --expect '7 7 /mod -> 0 1'` prints `as expected`, because two equal numbers divide the same either way round. Two different numbers show the fault: `--expect '17 5 /mod -> 2 3'` prints

   ```
   17 5 /mod  ok
   bye 
   data stack (2 cells, top last): $2 $0
   expected (2 cells, top last): $2 $3
   halted
   The stack is not the one expected. Every step of the text, with the stack after it:
   /mod             2dup             data: $11 $5 $11 $5
   /mod+3           mod              data: $11 $5 $2
   /mod+4           -rot             data: $2 $11 $5
   /mod+5           swap             data: $2 $5 $11
   /mod+8           /                data: $2 $0
   ```

   So run a word on at least two inputs, and choose them lopsided: numbers that differ from each other, and for a word that takes a cell apart, a cell whose parts differ, such as `$100000000`. A cell of all ones has every part the same, and hides a word that takes the parts in the wrong order.

3. When the stack is another one, `--expect` prints every step of the text with the stack after it, in the same run. Suppose `scratch/try.fs` holds this first version of a range check:

   ```forth
   : between? ( n lo hi -- f ) over - -rot - u< ;
   ```

   5 is between 0 and 10, so the answer expected is true, which is -1:

   ```
   ./hexaforth --typed scratch/try.fs --expect '5 0 10 between? -> -1'
   ```

   prints

   ```
   5 0 10 between?  ok
   bye 
   data stack (1 cell, top last): $0
   expected (1 cell, top last): $FFFFFFFFFFFFFFFF
   halted
   The stack is not the one expected. Every step of the text, with the stack after it:
   between?         over             data: $5 $0 $A $0
   between?+1       -                data: $5 $0 $A
   between?+2       -rot             data: $A $5 $0
   between?+3       -                data: $A $5
   between?+4       u< ;             data: $0
   ```

   Those last lines are the trace: a line for each step of a definition of the file, once the step has run. A line has where the step is, what it is called, and the data stack as the step left it, each cell in hex after a `$`, with the top last. It is short enough to read whole, so read all of it. `--trace 'TEXT'` prints the same lines for text that has no answer to state.

   Read the data stack down the lines, against what each word was meant to leave. `over` and `-` left `$5 $0 $A`, which is n, lo and hi-lo, as meant. `-rot` and the second `-` left `$A $5`, which is hi-lo with n-lo on top of it. `u<` is true when the second cell is less than the top, so it compared hi-lo with n-lo, and the comparison meant is n-lo with hi-lo. The fault is at the first line whose stack differs from what was meant. Change that one thing, here a `swap` before `u<`, and test again with numbers inside the range, outside it and at each end of it:

   ```forth
   : between? ( n lo hi -- f ) over - -rot - swap u< ;
   5 0 10 between? .  15 0 10 between? .  -3 0 10 between? .
   0 0 10 between? .  10 0 10 between? .
   ```

   prints

   ```
   : between? ( n lo hi -- f ) over - -rot - swap u< ;  ok
   5 0 10 between? .  15 0 10 between? .  -3 0 10 between? . -1 0 0  ok
   0 0 10 between? .  10 0 10 between? . -1 0  ok
   ```

4. Work out a word that needs more than three values with its values in variables, and then move them to the stacks for the finished word. An instruction reaches T, N and R, so three values are what a word keeps track of on the stacks with ease, and a longer stack comment written by hand is where a definition goes wrong. A variable has a name, so a word that keeps its values in variables has an easy time with any number of them. `inside? ( x y l t r b -- f )` asks whether the point x, y is in the rectangle from l, t to r, b. It has six values, and it is `between?` twice, once for x and once for y.

   First with variables. The word stores the six, the top of the stack first, and fetches each one by its name:

   ```forth
   : between? ( n lo hi -- f ) over - -rot - swap u< ;
   variable x  variable y  variable l
   variable t  variable r  variable b
   : inside? ( x y l t r b -- f )
     b ! r ! t ! l ! y ! x !
     x @ l @ r @ between?
     y @ t @ b @ between?  and ;
   5 5 0 0 10 10 inside? .  15 5 0 0 10 10 inside? .
   5 15 0 0 10 10 inside? .  0 9 0 0 10 10 inside? .
   ```

   The last two lines try a point inside the rectangle, one to its right, one below it, and one on its left edge, and they print

   ```
   5 5 0 0 10 10 inside? .  15 5 0 0 10 10 inside? . -1 0  ok
   5 15 0 0 10 10 inside? .  0 9 0 0 10 10 inside? . 0 -1  ok
   ```

   Those answers are right, and they are what the finished word has to print. The finished word keeps the six on the stacks, for memory and speed: T, N and R are inputs of the ALU, so it saves the six cells and the twelve fetches and stores. Build it from smaller words, and run each small word before you write the next.

   The first small word only puts the six in the order the two `between?`s take them. Try it on six different numbers, so that the stack shows where each one went:

   ```forth
   : between? ( n lo hi -- f ) over - -rot - swap u< ;
   : paired ( x y l t r b -- x l r y t b ) rot >r >r rot r> r> ;
   ```

   `./hexaforth --typed scratch/try.fs --evaluate '1 2 3 4 5 6 paired'` reports this stack:

   ```
   data stack (6 cells, top last): $1 $3 $5 $2 $6 $4
   ```

   The first four are x, l, r and y, as the stack comment has them, and the last two are b and t where the comment has t and b. A `swap` after the first `rot` puts them right, and the same command then ends with `$1 $3 $5 $2 $4 $6`. Only now is the word that uses `paired` written, and run on the same four points:

   ```forth
   : paired ( x y l t r b -- x l r y t b ) rot swap >r >r rot r> r> ;
   : inside? ( x y l t r b -- f ) paired between? >r between? r> and ;
   5 5 0 0 10 10 inside? .  15 5 0 0 10 10 inside? .
   5 15 0 0 10 10 inside? .  0 9 0 0 10 10 inside? .
   ```

   prints the answers that the version with variables printed:

   ```
   5 5 0 0 10 10 inside? .  15 5 0 0 10 10 inside? . -1 0  ok
   5 15 0 0 10 10 inside? .  0 9 0 0 10 10 inside? . 0 -1  ok
   ```

   A trace of a word built this way follows each call into the small word, and shows a value on the return stack while it is parked there. `--trace '5 7 0 1 10 11 inside? .'` prints:

   ```
   5 7 0 1 10 11 inside? . 
   inside?          paired           data: $5 $7 $0 $1 $A $B
   paired           rot              data: $5 $7 $0 $A $B $1
   paired+1         swap >r          data: $5 $7 $0 $A $1  return: $B
   paired+2         >r               data: $5 $7 $0 $A  return: $B $1
   paired+3         rot              data: $5 $0 $A $7  return: $B $1
   paired+4         r>               data: $5 $0 $A $7 $1  return: $B
   paired+5         r>               data: $5 $0 $A $7 $1 $B
   paired+6         exit             data: $5 $0 $A $7 $1 $B
   inside?+1        between?         data: $5 $0 $A $7 $1 $B
   between?         over             data: $5 $0 $A $7 $1 $B $1
   between?+1       -                data: $5 $0 $A $7 $1 $A
   between?+2       -rot             data: $5 $0 $A $A $7 $1
   between?+3       -                data: $5 $0 $A $A $6
   between?+4       swap             data: $5 $0 $A $6 $A
   between?+5       u< ;             data: $5 $0 $A $FFFFFFFFFFFFFFFF
   inside?+2        >r               data: $5 $0 $A  return: $FFFFFFFFFFFFFFFF
   inside?+3        between?         data: $5 $0 $A  return: $FFFFFFFFFFFFFFFF
   between?         over             data: $5 $0 $A $0  return: $FFFFFFFFFFFFFFFF
   between?+1       -                data: $5 $0 $A  return: $FFFFFFFFFFFFFFFF
   between?+2       -rot             data: $A $5 $0  return: $FFFFFFFFFFFFFFFF
   between?+3       -                data: $A $5  return: $FFFFFFFFFFFFFFFF
   between?+4       swap             data: $5 $A  return: $FFFFFFFFFFFFFFFF
   between?+5       u< ;             data: $FFFFFFFFFFFFFFFF  return: $FFFFFFFFFFFFFFFF
   inside?+4        r>               data: $FFFFFFFFFFFFFFFF $FFFFFFFFFFFFFFFF
   inside?+5        and ;            data: $FFFFFFFFFFFFFFFF
   -1  ok
   ```

   The first line is the call of `paired`, with the stack it was handed, and the lines under it are `paired` itself. `return:` is what the definitions have put on the return stack, and a line leaves it out when that is nothing: the `$B` and the `$1` are b and t, parked there by the two `>r` and brought back by the two `r>`. Each `between?` line is a call, with the stack that `between?` was handed, and its own lines follow. When a word built from tested words gives a wrong answer, read the stack at each call line: the first call that was handed the wrong cells is where the fault is.

5. A loop is traced the same way, with a line for each step of each turn. With `: sum ( n -- total ) 0 swap 0 do i + loop ;` as the file, `--trace '2 sum .'` traces two turns:

   ```
   2 sum . 
   sum              false            data: $2 $0
   sum+1            swap             data: $0 $2
   sum+2            false            data: $0 $2 $0
   sum+3            (do)             data: $0 $FFFFFFFFFFFFFFFE  return: $0
   sum+4            >r               data: $0  return: $0 $FFFFFFFFFFFFFFFE
   sum+5            i                data: $0 $0  return: $0 $FFFFFFFFFFFFFFFE
   sum+6            +                data: $0  return: $0 $FFFFFFFFFFFFFFFE
   sum+7            r>               data: $0 $FFFFFFFFFFFFFFFE  return: $0
   sum+8            (loopnext)       data: $0 $FFFFFFFFFFFFFFFF $FFFFFFFFFFFFFFFF  return: $0
   sum+9            sum+11           data: $0 $FFFFFFFFFFFFFFFF  return: $0
   sum+10           sum+4            data: $0 $FFFFFFFFFFFFFFFF  return: $0
   sum+4            >r               data: $0  return: $0 $FFFFFFFFFFFFFFFF
   sum+5            i                data: $0 $1  return: $0 $FFFFFFFFFFFFFFFF
   sum+6            +                data: $1  return: $0 $FFFFFFFFFFFFFFFF
   sum+7            r>               data: $1 $FFFFFFFFFFFFFFFF  return: $0
   sum+8            (loopnext)       data: $1 $0 $0  return: $0
   sum+9            sum+11           data: $1 $0  return: $0
   sum+11           (loopdone)       data: $1
   sum+12           exit             data: $1
   1  ok
   ```

   | In the trace | Meaning |
   |---|---|
   | `false` | a `0` in the definition, which is compiled as that instruction |
   | `u< ;` | the definition's last word with its return in the same instruction |
   | `swap >r` | two words that the compiler made one instruction of |
   | `$20 rshift`, `$FFFFFFFF and` | a number and the word that takes it, as one step. A number is in hex after a `$`, as the stacks are, so `32 rshift` in the file is `$20 rshift` here |
   | `$5` by itself | a number that the next step does not take at once |
   | `i`, `-`, `mod` | a call to a word of the system, as one step, printed when that word has returned |
   | `paired`, a definition of the file | the call, printed with the stack that definition was handed, and then a line for each of that definition's steps |
   | `total @`, `total !`, `$5 total !` | a variable fetched or stored, by its name, and a number stored in one as one step |
   | `sum+11` as the name | a jump or a branch, named by the place it goes to |
   | a name in brackets, such as `[N->IN IN>>T ->R d-1 r+1 alu]` | several words that the compiler made one instruction of and that have no name together: the instruction's fields, as `vm_opcodes.h` writes them |
   | `return:` | what your definitions have put on the return stack, with the top last. The return addresses of their calls are left out |
   | `the trace stopped after 500 instructions` | the limit of one run, which `TRACE_MOST=2000 ./hexaforth --typed scratch/try.fs` raises |

   `trace-on` and `trace-off` are words, so they can also stand in a file, around the lines to trace. They do nothing on a machine other than the reference VM.

6. When a run stops with an error, find the word at fault by running, change that one thing, and run again. Two errors look like this, each from a line typed after the `/mod` file of step 2:

   ```
   17 5 /mod remainder . error: -13 17 5 /mod remainder 
   ```

   ```
   17 5 /mod . . . 3 2 
   stack out of range (data -1, return 5) at $31
   the return stack: $369 $5C7 $735 $735 $1
   while running line 5: 17 5 /mod . . .
   to see both stacks after each instruction of this: ./hexaforth --typed scratch/try.fs --trace '17 5 /mod . . .'
   ```

   The first ends with `remainder`, which is the undefined word. The second is a stack that ran out in line 5, which is the text, typed after the file's four lines. The machine prints `stack out of range` at the instruction that went below an empty stack, and the word at fault is that one, or an earlier word that took more cells than the stack held. Find it in two runs:

   - Run the named line without its last words, and read the stack. `./hexaforth --typed scratch/try.fs --evaluate '17 5 /mod'` reports this stack:

     ```
     data stack (2 cells, top last): $2 $3
     ```

     `/mod` left the two cells that its stack comment says, and the line has three `.`, so the third `.` is the word at fault.

   - When a definition leaves fewer cells than its stack comment says, the word at fault is inside it, and `--trace` shows which. With `: mean ( a b -- n ) + 2/ nip ;` as the whole of `scratch/try.fs`, `./hexaforth --typed scratch/try.fs --evaluate '10 14 mean'` reports `data stack: empty` where the comment says one cell, and `./hexaforth --typed scratch/try.fs --trace '10 14 mean .'` prints

     ```
     10 14 mean . 
     mean             +                data: $18
     mean+1           2/               data: $C
     mean+2           nip ;            data:
     1
     stack out of range (data -1, return 5) at $31
     the return stack: $369 $5C7 $735 $735 $1
     while running line 3: 10 14 mean .
     ```

     Read down the data stack for the first word that takes more cells than the line above it shows. `2/` left one cell, `$C`, and `nip` takes two, so the `nip` is the word at fault. The `1` and the stop come later, from the `.` of the line, which ran on the empty stack that `mean` left.

Which of these to run:

| What you have | What to run |
|---|---|
| a phrase, and a question about what it leaves | the phrase on different numbers with `--evaluate`, and read the stack it prints (step 1) |
| a word that needs more than three values | a version with its values in variables first, and then its small words one at a time, each on different numbers (step 4) |
| a definition, and the answer an input should give | `--expect 'TEXT -> CELLS'` (step 2) |
| a definition that gives a wrong answer | the same input with `--expect`, which prints every step: read down the data stack (step 3) |
| a word built of tested words that gives a wrong answer | `--trace` on one input, read at the call lines (step 4) |
| a loop that does the wrong number of turns, or leaves the wrong total | `--trace` on a small count (step 5) |
| a run that stops with `error: -13` | the last word the error line shows, which is the undefined one (step 6) |
| a run that stops with `stack out of range` | the named line without its last words, and then `--trace` on the definition that left too few cells (step 6) |

- `.s` prints the data stack, the top last, and leaves it as it was: `1 2 3 .s` prints `1 2 3`.
- `see /mod` prints the definition as the machine compiled it.
- A comment is `\` and the rest of the line, or `( ... )` with a space after the `(`. Do not start a comment with `#`, `//` or `/*`, because Forth reads each of them as a word, which is undefined here, and the line ends in `error: -13`. A name inside a stack comment, such as `rem`, is a label for the reader. Do not use one as a word before a `variable` or a `:` of yours has defined it.
- A `( ... )` comment ends at its `)`, and the line goes on as Forth from there. Do not write a note after one. Start a note with `\`, which takes the rest of the line:

  | | The line | What it does |
  |---|---|---|
  | wrong | `dup +   ( n n ) add them` | `error: -13   dup +   ( n n ) add`, because `add` is read as a word |
  | right | `dup +   \ ( n n ) add them` | `ok` |
  | wrong | `>r      ( a ) R: b` | `error: -13`, because `R:` is read as a word |
  | right | `>r      ( a ) ( R: b )`, or `>r      \ ( a ) R: b` | `ok` |
- A test whose two inputs are equal hides a word that confuses them, so give the inputs different values.
- Report the output of a run made after the last edit to the file.

### What differs from standard Forth

| Standard Forth | Here |
|---|---|
| an address counts bytes | an address `a` is the number of a cell, so `cell+` adds 1. `c@` and `c!` take a byte address `c-addr`, which `>c` makes from a cell address |
| `u.` | absent. `.` prints a signed number in decimal, and `.x` prints a whole cell in hex after a `$`: `-1 .x` prints `$FFFFFFFFFFFFFFFF` |
| `."` | absent. Write `s" text" type` |
| `/mod`, `*/`, `*/mod`, `m*`, `fm/mod`, `sm/rem` | absent. `/`, `mod`, `um*`, `um/mod` and `u/mod` are there |
| `abort`, `abort"` | absent. Write `-1 throw` |
| `spaces`, `move`, `erase`, `char+`, `chars` | absent. `cmove` and `cells-move` are there |
| `<#`, `#`, `#s`, `#>`, `hold`, `sign`, `.r`, `u.r` | absent |
| `pick`, `roll`, `2>r`, `2r>` | absent. `3rd` copies the third cell |
| `case`, `within`, `value`, `defer`, `pad` | absent |
| `find`, `word`, `>body`, `environment?` | absent. `sfind` and `parse-name` are there |
| numbers | decimal. `$ff` is hex, and `'q'` is the character q |
| `um*` | takes a step for every bit of a cell, so a word that multiplies heavily defines its own |

### The core words

`x` is any cell, `n` a signed number, `u` an unsigned number, `d` and `ud` a number in two cells with the high cell on top, `f` a flag (0 or -1), `c` a character, `a` a cell address, `c-addr` a byte address and `xt` an execution token.

| Word | Stack | What it does |
|---|---|---|
| `dup` | `( x -- x x )` | copies the top cell |
| `drop` | `( x -- )` | removes it |
| `swap` | `( x1 x2 -- x2 x1 )` | exchanges the top two |
| `over` | `( x1 x2 -- x1 x2 x1 )` | copies the second |
| `nip` | `( x1 x2 -- x2 )` | removes the second |
| `tuck` | `( x1 x2 -- x2 x1 x2 )` | copies the top under the second |
| `rot` | `( x1 x2 x3 -- x2 x3 x1 )` | brings the third to the top |
| `-rot` | `( x1 x2 x3 -- x3 x1 x2 )` | puts the top under the other two |
| `?dup` | `( x -- 0 \| x x )` | copies the top if it is non-zero |
| `2dup` | `( x1 x2 -- x1 x2 x1 x2 )` | copies the top pair |
| `2drop` | `( x1 x2 -- )` | removes the top pair |
| `2swap` | `( x1 x2 x3 x4 -- x3 x4 x1 x2 )` | exchanges the top two pairs |
| `2over` | `( x1 x2 x3 x4 -- x1 x2 x3 x4 x1 x2 )` | copies the second pair |
| `depth` | `( -- n )` | the number of cells on the stack |
| `+` | `( n1 n2 -- n3 )` | adds |
| `-` | `( n1 n2 -- n3 )` | subtracts n2 from n1 |
| `*` | `( n1 n2 -- n3 )` | multiplies, keeping one cell of the product |
| `/` | `( n1 n2 -- n3 )` | divides n1 by n2, rounding towards zero |
| `mod` | `( n1 n2 -- n3 )` | the remainder of that division |
| `1+` | `( n -- n+1 )` | adds 1 |
| `1-` | `( n -- n-1 )` | subtracts 1 |
| `2*` | `( x -- x' )` | shifts left one bit |
| `2/` | `( n -- n/2 )` | shifts right one bit, keeping the sign |
| `negate` | `( n -- -n )` | changes the sign |
| `abs` | `( n -- u )` | the absolute value |
| `min` | `( n1 n2 -- n3 )` | the smaller |
| `max` | `( n1 n2 -- n3 )` | the larger |
| `um*` | `( u1 u2 -- ud )` | the two-cell product of two unsigned cells |
| `um/mod` | `( ud u -- rem quot )` | divides a two-cell number by a cell |
| `u/mod` | `( u1 u2 -- rem quot )` | divides u1 by u2 |
| `and` | `( x1 x2 -- x3 )` | bitwise and |
| `or` | `( x1 x2 -- x3 )` | bitwise or |
| `xor` | `( x1 x2 -- x3 )` | bitwise exclusive or |
| `invert` | `( x -- x' )` | flips every bit |
| `lshift` | `( x u -- x' )` | shifts x left u bits |
| `rshift` | `( x u -- x' )` | shifts x right u bits, filling with zeros |
| `hi32` | `( dw -- w )` | the upper 32 bits of a 64-bit cell |
| `lo32` | `( dw -- w )` | the lower 32 bits |
| `=` | `( x1 x2 -- f )` | true if they are equal |
| `<>` | `( x1 x2 -- f )` | true if they differ |
| `<` | `( n1 n2 -- f )` | true if n1 is less, signed |
| `>` | `( n1 n2 -- f )` | true if n1 is greater, signed |
| `u<` | `( u1 u2 -- f )` | true if u1 is less, unsigned |
| `u>` | `( u1 u2 -- f )` | true if u1 is greater, unsigned |
| `0=` | `( x -- f )` | true if x is zero |
| `0<>` | `( x -- f )` | true if x is non-zero |
| `0<` | `( n -- f )` | true if n is negative |
| `0>` | `( n -- f )` | true if n is positive |
| `true` | `( -- -1 )` | the true flag |
| `false` | `( -- 0 )` | the false flag |
| `@` | `( a -- x )` | fetches the cell at a |
| `!` | `( x a -- )` | stores x in the cell at a |
| `+!` | `( n a -- )` | adds n to the cell at a |
| `c@` | `( c-addr -- c )` | fetches a byte |
| `c!` | `( c c-addr -- )` | stores a byte |
| `cell+` | `( a -- a+1 )` | the address of the next cell |
| `>c` | `( a -- c-addr )` | the byte address of a cell |
| `here` | `( -- a )` | the cell that the next `,` fills |
| `,` | `( x -- )` | puts a cell at `here` |
| `c,` | `( c -- )` | puts a byte there |
| `allot` | `( n -- )` | reserves n bytes |
| `emit` | `( c -- )` | prints a character |
| `cr` | `( -- )` | ends the line |
| `space` | `( -- )` | prints a space |
| `type` | `( c-addr u -- )` | prints u characters |
| `.` | `( n -- )` | prints a signed decimal number and a space |
| `.x` | `( u -- )` | prints `$`, the hex digits of a whole cell and a space |
| `.x2` | `( u -- )` | prints `$`, 2 hex digits and a space |
| `.s` | `( -- )` | prints the data stack, the top last, and keeps it |
| `s>d` | `( n -- d )` | makes a cell a two-cell number |
| `d+` | `( d1 d2 -- d3 )` | adds two-cell numbers |
| `dnegate` | `( d -- -d )` | changes the sign of a two-cell number |
| `execute` | `( xt -- )` | runs the word xt names |
| `'` | `( "name" -- xt )` | the execution token of the next word in the text |
| `catch` | `( xt -- 0 \| n )` | runs xt, and returns what it threw, or 0 |
| `throw` | `( n -- )` | returns to the nearest `catch` if n is non-zero |
| `words` | `( -- )` | prints every name |
| `see` | `( "name" -- )` | prints a word's definition |
| `bye` | `( -- )` | halts the machine |

Control structures and defining words work as in standard Forth, inside a definition:

| Written | Notes |
|---|---|
| `: name ... ;` | defines a word. `recurse` calls the word being defined, and `exit` returns from it |
| `f if ... then` and `f if ... else ... then` | |
| `begin ... f until`, `begin ... f while ... repeat`, `begin ... again` | |
| `limit start do ... loop` | `i` is the index, `leave` ends the loop, and `n +loop` steps by n. `?do` skips the loop when limit equals start |
| `>r`, `r>`, `r@`, `rdrop` | move a cell to the return stack, move it back, copy it, and remove it. Balance them within one definition. They work in a line typed at the prompt as well, balanced within that line: `1 2 >r . r> .` prints `1 2` |
| `variable name`, `x constant name`, `create name` | `create name 0 , 0 ,` makes two cells at the address `name` gives |
| `[char] q` in a definition, `char q` outside one | the character q |

Style:

- Work a word out with its values in variables. The finished word keeps them on the stacks, for memory and speed: T, N and R are inputs of the ALU, and a value on a stack costs no cell of memory, no fetch and no store (Developing and debugging a word, step 4). In a finished word, a value that is the same on every turn of a loop goes on the return stack.
- A word keeps track of three values on the stacks with ease. Build a finished word that needs more from smaller words, each run by itself first (step 4).
- A loop over memory uses its addresses as the count: `bounds begin 2dup xor while ... 1+ repeat 2drop`.
- Give every definition a stack comment after its name.

## Changing the system

This part is for a task that changes the system itself: the C, the Forth under `forth/`, a kernel or the Verilog. Forth that you type at `./hexaforth` from a file under `scratch/` changes none of them, and uses nothing in this part.

### The system's source

The system is the Forth in `forth/`, and `cmake --build build/cmake` compiles it into the image. Source in `forth/` is written a little differently from text for `hexaforth --typed`:

| In `forth/` | Typed |
|---|---|
| `d# 10`, `h# ff` | `10`, `$ff` |
| `[char] q` | `'q'` |
| `header name : name ... ;` for a word that another file or the prompt uses | `: name ... ;` |

`build/cmake/disasm_hex build/64/nuc.hex NAME --no-color` prints the instructions of a word of the system. `hexaforth-debug` takes the same arguments as `hexaforth` and traces every instruction the machine runs, with its fields and both stacks.

### Building and testing

| Command | What it does |
|---|---|
| `cmake -S . -B build/cmake` | configures the build, installing any missing dependency with Homebrew or apt, and puts the link `./hexaforth` and the directory `scratch/` at the top of the tree |
| `cmake --build build/cmake` | builds every tool and runs `quick`, the tests that need only the reference VM |
| `cmake --build build/cmake --target check` | runs every test, on the reference VM, QEMU and the Verilog |
| `ctest --test-dir build/cmake -V -R NAME` | runs the tests whose names contain `NAME`, building what they need first |

Run `check` after any change to `cross.fs`, `nuc.fs` or the machine. Code is safe at a cell size only if a test has run it at that size. After a change to the C or to a file under `forth/`, run a tool by hand only after `cmake --build build/cmake` on its own, which leaves every tool in `build/cmake` up to date.

### Tools

A target is run with `cmake --build build/cmake --target NAME`.

| Command or target | What it shows |
|---|---|
| `./hexaforth --typed FILE.fs` | types a file of Forth at the built system, and prints what it printed, the stack and why the machine stopped (Writing Forth, above) |
| `./hexaforth --evaluate 'TEXT'` | types the text in place of a file, or after the file that `--typed` names. `--evaluate 'words'` lists every name in the dictionary, and `--evaluate 'see NAME'` prints a word's definition |
| `./hexaforth --typed FILE.fs --expect 'TEXT -> CELLS'` | types the text after the file and sets the stack it leaves beside the cells: `as expected`, or both stacks and then every step of the text |
| `./hexaforth --typed FILE.fs --trace 'TEXT'` | types the text after the file with the trace on: a line for each step of the file's definitions that the text runs, with the data stack and what the definitions put on the return stack |
| `build/cmake/hexaforth-debug --evaluate 'TEXT'` | the same run with a trace of every instruction from the machine's start, the system's own as well, which is tens of thousands of lines for one line of text. `--trace` traces your definitions alone |
| `build/cmake/disasm_hex IMAGE.hex [NAME...]` | an image's code, one instruction to a line, for every word or for the named ones |
| `build/cmake/disasm_hex IMAGE.hex --typed FILE.fs` | what the nucleus compiles when `FILE.fs` is typed at it |
| `build/cmake/disasm_hex IMAGE.hex NAME --counts WORK` | how many times each instruction of a word ran |
| target `examine` | an image's words, headers and bytes, by page and by file |
| target `bench` | what each benchmark costs in cycles on the Verilog CPU |
| target `profile` | where the desktop's instructions go, by file, by word and by kind of instruction |

### Where things are

| Path | What is there |
|---|---|
| `hexaforth`, `scratch/` | the built program, as a link to `build/cmake/hexaforth`, and the directory for files of Forth typed at it. Git ignores both |
| `MODEL.md`, `UNDERSTANDING.md`, `DESKTOP.md` | the machine's specification, why it is designed as it is, and how to use and program the desktop |
| `vm.c`, `vm_loop.h`, `vm_step.h` | the reference VM |
| `vm_constants.h`, `vm_instruction.h`, `vm_opcodes.h` | the machine's sizes, the fields of an instruction, and the names of the fields and the basewords |
| `forth/cross.fs` | the cross-compiler, which gforth runs, and its peephole |
| `forth/basewords.fs` | the 64-bit machine's definition for `cross.fs`, which is generated |
| `forth/nuc.fs` | the nucleus: the kernel on page 0, the interpreter, the compiler, the dictionary and tasks |
| `forth/join.fs`, `forth/compose.fs` | the nucleus's own peephole |
| `forth/system.fs`, `forth/apps.fs` | the system's files and the applications, in the order their code is placed |
| `util/` | the tools: the disassembler, the image readers, the generators and the disk maker |
| `test/` | the tests |
| `bench/` | the benchmarks, the profile and the reports |
| `baremetal/` | the AArch64 kernels and the QEMU test harness |
| `rtl/` | the Verilog CPU, its memory and its test bench |
| `cmake/` | the build, one file to a subject |
| `doc/` | the other documents, among them `doc/words.md`, which lists every word with its stack comment, and `doc/formatting.md` on how Forth source is laid out |
