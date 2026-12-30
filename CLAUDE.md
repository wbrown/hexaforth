# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository. It holds the rules for working here and says where things are.

Do not put a size, a count, a profile figure or the history of a change in this file. The build prints the first three and the history belongs in a commit message, so a figure written here is a second copy that someone has to keep in step. The README is the one document with figures: the ones the project exists to show, each next to the target that prints it.

## Languages

The project is written in C and Forth, and when this branch began it used only those two. The tests were C: `test/main.c`, an array of `hexaforth_test`, and the small Forth compiler in `test/compiler.c`, which reads the same instruction definitions the VM does. `util/baseword_fs_gen.c` generated the words from `vm_opcodes.h`, and `cross.fs` built the image. Each definition was stated once and everything else was generated from it.

- Do not write Python, whether as a test, a generator, a tool or a model of the machine. The repository once had Python generators, tests and tools, all of it was removed, and it stays removed.
- Write C as C. The C that replaced the Python follows C's own idioms, so read `test/main.c`, `test/compiler.c`, `test/vm_test.c` and `util/baseword_fs_gen.c` before writing any, and write in their style. Do in Forth the work that belongs to Forth, since `cross.fs` already compiles and joins the image.
- State each fact once. An encoding, a layout or a table lives in one place, and everything else that needs it is generated from that place or reads it there, so a change that has to repeat a fact in another file or another language is wrong. The same goes for a number: refer to an address or a size by the name it has where it is defined, in place of writing the number out again.
- Contrastive testing is good, and it is a different thing from a second source of truth. A source of truth is the place where a fact is defined, and everything that needs the fact is built from it. Two of them can disagree, leaving it open which is right and the build depending on someone keeping them in step. A contrastive test is a second version, made independently, that exists only to be compared with the first, so when the two disagree one of them is wrong and it is already settled which one decides. `test/main.c` compiles each test with the Forth compiler written in C (`test/compiler.c`) and with `cross.fs` and compares the instructions, and the kernels and the Verilog are run against `vm.c`, the reference VM. To tell which kind a second thing is, take it away and see whether something stops building or only a check disappears. A model of the machine that the peephole's tables were generated from was a second source of truth, and the same model used only to check tables generated from `vm.c` would have been a contrastive test.
- Do not ask whether C and Forth can do a thing. Do not offer to measure whether they are enough. They did all of it before this project had anything else, and when "I do not know how much of this they can absorb; I have not measured it" was said about exactly this, it was a way of keeping code that was a mistake to write. What is measured is what a change costs.
- A test must fail when the set of things it finds to test is empty, so check how many things a test reports that it compared.
- `bench/m68k/` is the one directory in a third language. It is 68000 assembly: the same work written for another machine, to be timed against this one, which can only be written in that machine's language. It exists only to be timed.

## When a tool falls short

The code written here to build the product or to check it can be wrong or fall short, and when it is, the bug is in that code.

- Fix the tool where the flaw is. Do not add a rule to steer around what a tool gets wrong. Do not give up anything the product had because doing it or confirming it is beyond a tool. Saying of a tool that "it declines these" states that the change is unfinished, which is a different thing from stating a cost of the change.
- A replacement must do everything the old thing did before the old thing is removed. A new way of building the product starts from what the product had and the machine ran, so put the new beside the old and compare them on everything the old one produced while both still exist.
- Find out what an instruction or a run of instructions does by running it on `vm.c`; reading its fields gives only a guess. Run every belief about what the machine does, however sure, before building anything on it or removing anything because of it, and if a tool and a belief disagree, suspect both until the code has been run on the machine.
- Test only from a state a program can be in: a return goes to a return address, and a fetch through a cell finds an address in that cell. What the machine does from a state beyond any program's reach is irrelevant to the machine and the product, so keep whatever it alone would rule out.
- Being too careful is a defect like any other. Leaving out something right because checking it was beyond the tool puts the tool before the product, so say what went unchecked and why, and fix that.
- When someone questions what was done, stop and examine the premise. Do not go on building on it. Do not answer by showing that something else is true.

## A question about the work

- A question about the work in progress ("is this a shortcut?", "why are we doing this?", "what precisely are we checking?", "why are we not done?") means that the work looks wrong to the person asking, and it usually is. It asks for more than information, and continuing needs separate permission.
- When such a question is asked, stop all running and changing. Answer the question and only the question: yes or no first, then what was done and why.
- The answer ends there. What to do about it is decided by the person who asked, after hearing the answer, so leave it out of the reply and leave it undone.
- "Stop" means the same, more strongly. All running, changing, committing and pushing waits until told to continue, whatever else seems to call for it.

## Reporting on the work

- Report what was done, what failed, and what the reader must decide. Anything else must be presented as what it is.
- A consequence of the work whose handling is already clear is part of the work, so do it. Report it, if at all, as a line saying what was done.
- Do not bring back something already decided or agreed, as a question or as a plan, to have it agreed a second time. Do it.
- Say only what the reader can use. Leave out the excuse offered before the work is finished, and the warning whose only use is to be pointed to afterwards. If something may go wrong, find out whether it does.
- Write a decision down in the words it was made in. Do not add "may", "could" or "later" to it. Do not list it among the undecided things. Hold everything built after it to it.
- When offering ways to do something, make sure every one of them includes what was decided.

## The machine model

`MODEL.md` defines the machine: the stacks, memory and display that `vm.c`, the kernels in `baremetal/` and the Verilog must all provide in the same way. Read it before changing any of the three, and keep all three consistent with it. Read `UNDERSTANDING.md` first, because it explains why the machine is designed as it is. `DESKTOP.md` explains how to use the desktop and how to write a program for it, with an example that is run (`doc/hello.fs`, the target `hello`).

Three names have two meanings each:

| Name | One meaning | The other |
|---|---|---|
| nucleus | the image `cross.fs` builds from `nuc.fs` | the Forth that runs in that image. "The nucleus's compiler" and "the nucleus's peephole" are the ones on the machine, which compile what is typed, and `cross.fs` has a compiler and a peephole of its own |
| kernel | the first 4KB of that image, on page 0, which may be a ROM. `kernel_test` and `examine` are about this kind | any of the three programs in `baremetal/` that are the machine in assembly (`KERNEL`, `kernel_size`, `build/kernel/`, `kernel-hexaforth`). `size` is about this kind |
| port | an address of the machine where a device is reached (`MODEL.md`) | in the drawing words, the record of the drawing state |

In a comment or a message, "nothing" can mean zero, and a number "below nothing" is negative.

## The instruction set

An instruction is a control word. Its fields give where the ALU's input comes from, which operation to do, where the result goes, how each stack moves, and whether to return. Every combination is an instruction that `vm.c`, the kernels and the Verilog already execute, so fields take the place of opcodes in this machine, and a baseword is only a name for one of these instructions.

- Do not judge an encoding, or a sequence that one encoding replaces, by whether it looks useful. Measure where it occurs in the image and how often it runs, because a site that is rare in the source may be in the hottest loop.
- A name costs one line in `vm_opcodes.h` and is free to the machine. At the prompt, an instruction is written only by its name or by a phrase that the nucleus's peephole joins.
- In source that `cross.fs` compiles, any control word can be written by its fields, and the peephole joins it with its neighbours as it joins a named one: `meta N->IN [IN] ->[T] d-1 alu target`. `MODEL.md` describes each field.
- Most instructions are written as a phrase of standard words that the peephole joins. A baseword's name must mean what the standard says it means, so the shift right by one is `u2/`, and `2/`, which keeps the sign, is a word of the nucleus.
- A name in `vm_opcodes.h` with a space in it is a phrase. `dup >r` is written as its two words and the compilers make one instruction from them, and the entry is there so that a trace, a test or a reader can find the instruction from the source text. Do not define a word for a phrase, in `cross.fs` or on the machine. Do not run words together in source.
- When several instructions do the same thing, one represents them all: the one whose operation has the lowest number in its field, and among those the lowest instruction number (`util/fuse.h`, `plainer`). Both compilers produce that one, and names go to that one. `util/joins.c` stops the build at a name that belongs to an instruction other than the representative, and at a phrase whose instruction does something other than its words do.
- The cell under the top can be both of the ALU's inputs. A cell equals itself, so `N->IN IN==N` gives -1 and `N->IN IN^N` gives 0 whatever the cell holds. `true` and `false` are those two instructions, so `true` pushes -1 in one instruction. The compilers and the search for fewer instructions know only the facts about the arithmetic that `vm.c` states beside each operation: the step on terms reasons from those facts (`util/fuse.h`, `t_made`), tests each one against the arithmetic when it starts, and uses only the facts `vm.c` states.
- Do not propose a new ALU operation, or any other change to the machine, for speed. The operation field is full, the ALU has two inputs, and the design depends on the fields composing, so first show what the existing fields give, and whether the work is needed at all.
- Think of a word as data moving, one cell at a time: from where, through what, to where. Bytes, opcodes and per-element loops are habits from other machines.
- A loop counts up, because a literal is unsigned: adding one takes one instruction, and subtracting one takes two, a -1 pushed and an add. A loop over memory uses its addresses as the count (`bounds begin 2dup xor while ... 1+ repeat 2drop`), and a second address is the first address plus the distance between them. A loop that only counts starts at a negative number and counts up to zero (`negate begin dup while ... 1+ repeat drop`). A value that is the same on every iteration is kept on the return stack, where it is an input of the ALU. The kernel has `cells-move ( from to n )` and `cells-fill ( x a n )`, so use them before writing another loop over cells.
- The listing is the program, and the source is only what was asked for. After writing or changing a word, read what the compiler made of it and count what ran, before saying what it costs or how to shorten it: `disasm_hex IMAGE.hex NAME` for a word of the image, `disasm_hex IMAGE.hex --typed FILE.fs` for a file typed at the nucleus, and `--counts WORK` for how often each instruction ran. Then give the word to `shorter` (`bench/shorter.c`): `--files` for a word of the image, and `--memory` for a word typed from a file.
- The ALU's inputs are the top of the data stack, the cell under it, memory at the top, and the top of the return stack. A word that needs a third cell of the data stack (`rot`, `2over`, `2swap`, `3rd`) is therefore a call to a word of the kernel, which runs several instructions. Where a loop needs one, put its cells in another order.
- Put the cells a step will use on the return stack in the order it uses them. One instruction then fetches a cell from there, works on it and pops it (`over r> +`), and a cell used on every pass stays on top (`over r@ u<`). A cell pushed there only to get it out of the way has to be brought back with calls.
- R holds a value: no instruction stores through it, and a fetch through it takes no offset. An address that several stores share is walked on the data stack, where `tuck !` stores and keeps the address, a literal add steps it to the next cell, and `false swap !` stores a zero. An address kept on R is brought back and added to for every store, which is an instruction more each time (`spawn`, `nuc.fs`; `text-nl`, `text.fs`).
- An instruction that a tool prints by its fields has words. Having no name says nothing about that: the compilers work out what a run of words does together and lay the one instruction that does it. Read the fields as words: `[T]->IN` is `@` first, `R->IN` is `r@` or `r>` first, `->R` is `>r` after, `->[T]` is a store, `d+1` keeps both cells (`2dup`), `d+0` keeps the cell under (`over`), `d-2` drops it too (`nip`), and `r-1` with no R input is `rdrop`. So `T->IN IN&N ->T d-2` is `and nip`, and `R->IN IN-> ->[T] d-1` is `r@ swap !`. The phrase book has the words for an instruction (the target `phrases`, `build/phrases.txt`), and a phrase of four or five words can still be one instruction (`over r> + >r dup`). Before saying that source cannot make an instruction, write the words in a scratch file and read what the compiler made (`disasm_hex IMAGE.hex --typed FILE.fs`).
- What an operation is to leave, the operation keeps. Write the operand first and the `over` beside the operation (`r@ 6 + @ over +`), which the compilers make one instruction. A `dup` written before the operand is fetched stays an instruction of its own.
- The ALU adds, multiplies, shifts, compares and does the bitwise operations. It has no subtraction and no carry, so store a value in a form that one of those can test. A remainder stored as itself minus its modulus is negative until it carries, and one unsigned compare with the modulus shows that. A sum that is over when it is negative is tested by its sign.
- Divide a long word where few cells pass from one part to the next. A word for each step of the arithmetic makes each word rearrange the stacks for the next.

## Shell code

Change a file with the Edit tool, and create a new one with Write. Do not write a shell or Python script to edit source, because a change made that way bypasses the diff and the approval, the harness stays unaware that the file changed, and a wrong replacement is easy to miss. Read and search with Read, Grep and Glob, in place of `cat`, `sed` and `grep`.

When running a suite, keep all of its output in a file and print a summary from that file. Do not cut the results or take only their first lines.

A missing tool leaves the ban on scripts in force. Code written to investigate something, to measure it or to compare two things is forbidden as a script, inside the tree or outside it. Where it is worth writing, write it as a function in the tree's C that a test or a tool includes (`util/words.h`, `util/cut.h`, `util/reach.h`, `test/nucleus.c`). CMake builds and runs the tests.

Answer a question about an image, a profile or a program's output with a tool of the tree. The command line is closed to such questions: a pipe from one program into another, typed input fed to a program, and a program whose job is to search, count, compare or script are all refused (`.claude/hooks/validate-bash.sh`). Where the question is beyond every tool, extend a tool. The questions the tools answer:

| Question | Tool |
|---|---|
| What does a word do, instruction by instruction? | Define the word in a file and run it with the trace on: `hexaforth --typed FILE.fs --trace '2 NAME .'`. Each instruction of the file's definitions is printed with its fields and both stacks (Building an image, below) |
| What does a line of Forth do at the prompt? | `hexaforth --evaluate 'TEXT'` types the text at the built nucleus and prints what it printed, the data stack and why the machine stopped |
| What does the nucleus compile from typed text? | `disasm_hex IMAGE.hex --typed FILE.fs` types the file at the nucleus and shows the words the file defines, as the nucleus compiled them |
| How many times did each instruction of a word run? | `disasm_hex IMAGE.hex NAME --counts WORK` reads the work a counting VM wrote (`RUN_WORK`). The target `peephole` writes the drawing benchmark's work (`build/peephole/draw.work`). Check there that the work runs a word at all before using `bench-draw` to measure a change to that word |
| Which words make an instruction that a tool printed by its fields? | The target `phrases` writes the phrase book, `build/phrases.txt`: every instruction that a run of up to three words does, in order of its number, with its fields and the phrase to write, and whether `cross.fs` makes one instruction of the phrase (`util/phrases.c`) |
| Which runs and loops of a word would a shorter sequence replace? | `shorter IMAGE.hex IMAGE.tables --files IMAGE.sizes FILE.fs COUNTS` searches the words of a source file of the image. `shorter IMAGE.hex IMAGE.tables --memory MEMORY COUNTS` searches the words a machine compiled from a file typed at it, where one run of the VM that counts wrote the memory and the counts: `RUN_WORK=COUNTS counting IMAGE.hex --typed FILE.fs --evaluate 'TEXT' "" MEMORY`, with text that runs the words. `ONLY`, a list of words separated by commas, keeps the search to those words (`bench/shorter.c`) |
| What does the nucleus's own compiler cost the desktop's work, compared with `cross.fs`? | The target `booted-work-64`, and the same target for each other machine. It runs the profile's activities on the system as `cross.fs` compiles it and on a machine that booted from its disk and compiled the applications there. Read `build/64/booted-work/activities.txt` first, and then `compared.txt` beside it, which has the words |
| What did a boot compile for a word, compared with `cross.fs`? | `booted-64` gives the lengths. `disasm_hex build/64/boot/nuc.hex --memory build/64/booted/memory --own build/64/booted/disk.img NAME` shows the word as the machine compiled it, and `disasm_hex build/64/nuc.hex NAME` as `cross.fs` did |
| What do the nucleus's joins make of `cross.fs`'s instructions for a word? | The target `peephole` writes every word for which the two differ in length to `build/peephole/words.txt`, and `typed word build/peephole/typed.txt NAME...` then shows those words one run at a time. This is the joins alone, not what the nucleus compiles from source (Measuring, below) |
| Which kinds of run do the nucleus's joins leave longer than `cross.fs`'s peephole does, and what is each worth? | The target `peephole-16`, and the same target for each other machine. It writes `build/16/peephole/peephole.txt`, and `kinds.txt` beside it lists every kind. It covers the code of the machine's boot image. The target `peephole` covers the whole system on the first machine, and writes `build/peephole/kinds.txt` |
| How far is `peephole` from what a machine compiles? | The target `peephole-booted`. For each word a boot of the first machine compiled, it gives what the joins made of `cross.fs`'s instructions and what the machine made of the source, and lists the words for which the two differ (`build/peephole/booted.txt`) |
| What does it cost a machine to boot and compile from its disk, and which words is the cost in? | The targets `compiling-64`, `compiling-32` and `compiling-16` |
| What does each source file cost that boot to read and compile? | The target `loading-64`, and the same target for each other machine (`bench/loaded.c`). It reports each file's blocks, instructions and cycles, in the order the files are read |
| Which code of the nucleus's peephole would a shorter sequence replace, and what would that save of a boot's work? | The target `shorter-peephole-16`, and the same target for each other machine. It runs `compiling-16` first, and writes `build/16/compiling/shorter-peephole.txt` |
| Which code that a boot compiled would a shorter sequence replace? | The target `shorter-booted-16`, and the same target for each other machine. It boots the machine from its disk, compiles the applications, and searches every run and loop of the words that machine compiled, named from the names it kept on its disk (`shorter --memory MEMORY --own DISK`). It takes as long as its searches do, and writes `build/16/compiling/shorter-booted.txt` |
| What does that boot look up in the dictionary? | The target `finding-64`, and the same target for each other machine (`bench/finds.c`). It reports how often a name is looked up, how many headers are examined, what each chain of the dictionary had of both, and the headers examined for each name |
| What does that boot ask the peephole's model, and how much of the answering is for a question it was asked before? | The target `asked-64`, and the same target for each other machine (`bench/asked.c`). It reports how often two or three instructions are given to be made one, how many different questions that is, how many have an answer, the instructions run to answer them, and each question by what it cost |
| What does a table of the kinds of instruction that are never one instruction together spare that model, by the bits that make a kind, and how large is it? | The target `never-64`, and the same target for each other machine (`util/pairs.c`, `never`). The step is asked about every pair of effects, and for several choices of which bits of an instruction make its kind the report gives the table's size and how much of the boot's unanswered questions of two it says no to. The nucleus has one such table (`FIRST_KIND` and `SECOND_KIND`, `util/joins.c`), so the questions `asked-64` records are the ones that table let through |
| What did a boot compile, compared with what `cross.fs` compiles for the same words, and which of the boot's instructions are missing from the decompiler's table? | The target `booted-64`, and the same target for each other machine (`bench/booted.c`). It gets the machine's memory from `desktop_test` run with `BOOTED` set, which ends when the applications are compiled and does not run the checks |
| How many words, headers and bytes does an image have? | `examine` |
| How much of each part of a machine's memory is used and free? | The target `memory-table-64`, and the same target for each other machine. It covers the system as `cross.fs` built it, and the machine after it has compiled the applications from its disk. `quick` and `check` print these tables |
| What did a machine compile, and what does its dictionary hold, when it has stopped? | `disasm_hex IMAGE.hex --memory MEMORY.out` reads the memory the reference VM wrote, in place of the image. With `--headers` it prints only the dictionary, a chain after a chain, each from its first header to the header where it stops, which shows where a chain was broken. With `--cells FROM TO` it prints the cells between two addresses |
| How is an image laid out, as a basis for improving the layout? | The targets `listing-64`, `listing-32` and `listing-16` write `build/64/listing.txt`, `build/32/listing.txt` and `build/16/listing.txt` (`disasm_hex --layout`). A listing has what each page holds and has free, the calls that go to a word on another page with how often the desktop's work runs each and what they cost, the data by cell, and then every word in order of address |
| What would the calls between pages be if some words were in the kernel's page? | `disasm_hex build/16/nuc.hex --layout --counts build/16/listing/desktop.counts --near NAME`, with `--near` repeated for each word. For each word it lists the long calls to it that would become short, and the calls it would then make long, by the word called |
| What does a shape cost, and where do its instructions go? | The target `bench-shapes` times ovals, lines and polygons on the Verilog CPU at every cell size (`bench/shapes.fs`). `shapes-costs-16`, and the same target for each other machine, types the same file on the VM that counts and charges each word with everything it calls (`build/bench/shapes-costs-16/paths.txt`) |
| How deep do the stacks go under a drawing word? | The tests `display-64-3`, and the same for each other machine, print the most cells any check took of each stack, and fail at more than half of a task's first part (`VIEW1-PART`, `tasks.fs`). `heap IMAGE.hex --typed FILE.fs` with `HEAP` set says what the return stack held when it was deepest |
| What was a measurement before a change? | `build/kept/log.txt`, and then `compared WAS WAS.work IS IS.work`, which compares the work of two images by word |
| Which words did a change make longer or shorter, and which did it add or take out? | `compared WAS IS`, with the two images' directories and no work. It lists every word whose length differs, the ones that grew first, and then the words that only one of the images has, each with its length |

The reference VM can be stopped so that its memory can be given to those tools. `STOP_AFTER` is set in the environment of `hexaforth`, and `vm_stopped.h` has the other three variables:

| Variable | Stops the reference VM |
|---|---|
| `STOP_AFTER` | when it is still running after that many seconds, and the VM then writes its memory |
| `STOP_AT` | before the instruction at that address |
| `STOP_ON_STORE` | after a store to that cell |
| `STOP_BUDGET` | when it has run more than that many instructions since it last took a key |

A machine that stops somewhere unexpected prints the address, both stacks and the instructions it ran before, and writes its memory, and a machine whose stack goes out of range prints what its return stack held. The desktop's test on QEMU (`guitest`) writes that machine's memory to the file `MEMORY` names, for the same tools. The strict kernel prints `!` and the address where it halted, and the memory shows which word that address is in. A kernel that halts turns the machine's power off, which makes QEMU exit, so `guitest` runs QEMU with `-no-shutdown`, which keeps the stopped machine and its memory.

## Writing Forth here

- Lay source out as `doc/formatting.md` describes: lines of 64 characters, definitions that fit a block, stack comments after the name, and lines broken only where a phrase ends. Read it before formatting Forth, and before changing `util/wrap.c`, which follows it.
- A comment says what a word does, in a line after its stack comment, and only where the word needs one (`doc/formatting.md`, Comments). Why the word is written that way, a warning, a comparison with another way of writing it and its history belong in the commit message and in `doc/superoptimizations.md`.
- An address is the number of a cell, and `@` and `!` fetch and store one cell. A branch target, a call target and an execution token are each the number of an instruction (`i@`, `i!`). The machine counts only in cells and instructions.
- Do not use the address of a byte. Text is a cell, which character from there is the first, and how many there are (`a i u`), and a string that is kept is a counted string in cells (`chars.fs`: `ctext`, `ctype`, `char-add`, `char!`; `char@` and `type-chars` are in the kernel). The words that take a byte address are the standard's (`c@`, `c!`, `count`, `type`, `cmove`, `parse`, `evaluate`), and they are for the text the interpreter is reading, which is the line typed and the block's buffer. `>c count` before a word that prints, compares or copies text is wrong: there is a word of cells for each of those. On a 64K-cell machine the memory from `halloc` has no byte addresses, so such code reads other memory there and appears to work on the wider machines.
- A word keeps its working values on the stacks. The top of the data stack, the cell under it and the top of the return stack are directly available, and a word that needs more is built from smaller words. A word that keeps its working values in variables loses reentrancy. State that many words read (the port) belongs in variables, and a value that one word stores for the next word to fetch belongs on the stacks. Where a word needs a great many values (`copy-bits`, `draw-chars`), see how those two save theirs when they are run while they are already running.
- A variable is in the cells that one instruction can reach, starting at `VAR_BASE`. Put other data (a font, a table, a buffer) between `bulk` and `unbulk`, or between `high` and `unhigh` if it is only reached one cell at a time, so that the variables keep their place within reach.
- A word that another file uses has a header (`header name : name`), so it can also be typed at the prompt. A word used only in its own file is headerless, and `cross.fs` keeps its name as a label. On the machine, an included file's own names exist only until the file has been read (`files.fs`), so another file's headerless word is lost to the nucleus, and `.public` lists every such use that `cross.fs` saw. A macro that another file uses needs a word with a header that expands it (`header FACE : code-face FACE ;`, `text.fs`), as `names.fs` has for `cross.fs`'s own macros. A header's name can be found only after its file has been read: inside the file, the name still means what it meant before, as it does in `cross.fs`.
- A small word is inlined in place of a call only where the result is at most as long as the call. Where code runs so often that the call and its return matter, write `in-place` before the call to keep the word inline there (`in-place -`). Use `in-place` only after measuring how often that code runs and what the work costs with it and without it.
- Names ignore case, on the machine and in `cross.fs`: `LINE` and `line` are the same name. A macro (`::`) and a word are looked up in the same place. A word that took a macro's name would hide the macro from every later file, so `cross.fs` stops at the file that defines such a word, and a macro defined after a word of the same name would take over the word's name, so `cross.fs` refuses that macro. The one exception is a baseword: a word may have a baseword's name, because that is how the baseword gets a body.
- Defining a name that already exists is allowed. Forth finds the newest definition, and code compiled afterwards uses that one. `cross.fs` records each such name, grouped by what it hides, in `.shadows` beside the image, and `quick` and `check` print the list before their tests (`util/again.c`). Read that list to catch a name that was redefined by accident, instead of finding it by debugging. Two words with the same name are told apart by the order in which the source defines them (`.lst`), and the tools pair the words of two builds the same way (`util/cut.h`).
- The dictionary is several chains of headers (`DICT_CHAINS`, `vm_constants.h`), and the cells from `forth` each hold the first header of one. A name is in the chain its first cell selects (`chain#`, `chains.fs`), and a search follows that chain one header at a time (`sfind`, `nuc.fs`). A header created on the machine is linked in front of the rest of its chain, so a search finds the newest definition of a name. The image's headers are linked, within each chain, in order of how often the system's source uses each name (`headers-ordered`, `cross.fs`), which differs from the order they were defined in. `words` and the Words window list the dictionary a chain after a chain, and code that needs a word's position in that list reads the dictionary itself (`first_header` and `read_header`, `vm_opcodes.c`). `doc/dictionary.md` describes the chains and everything that reads a header.
- When something changes, code marks the area that is out of date (`inval-rect`, `win-inval`), and the event loop does the drawing. Three things are drawn straight onto the screen instead, removed before anything is painted and put back afterwards: the pointer, a dragged window's outline, and a window's overlay (`'overlay`, `wm.fs`). Every drawing word takes coordinates in the port, and only `display.fs` knows how the display is laid out. A port here is the record of the drawing state (origin, clip, pattern and font). The screen has one and each window has one, and it is a different thing from a port of the machine.
- A table is written in the source file that defines it, in a form a person can read: a font is its strike, one row at a time; the key map is rows of keys; an icon is rows of `#` and `.`. Do not generate a table from another source.
- The kernel's code must fit in the kernel ROM (`KROM_BYTES`) at every cell size. The VM prints the kernel's length when it loads an image (`CODE=`). When the kernel outgrows the ROM, look for duplicated code before moving a word out of the kernel.
- The kernel favours size over speed. `um*` takes one step for every bit of a cell, whatever the numbers are, `u/mod` has a single shortcut, for a small dividend, `c@` goes through `field@`, and a name is converted to text one code at a time. A program that multiplies, divides or reads characters heavily defines its own word for that, and times what the word costs instead of estimating it.
- A baseword of two instructions is compiled inline wherever it is written. In the kernel it can be made `callable` instead, and is then compiled as a call wherever the peephole leaves it unjoined with its neighbours. The top of `nuc.fs` lists which basewords are `callable`. A baseword stays inline if words that run frequently are built from it, and the decision is made by measuring (the target `bench-draw`). `2drop` and `io!` are each one instruction that has to leave the return to another instruction, and they are `callable` too: each stays inline except at the end of a definition, where it is compiled as a jump to the word.
- A shift count is taken modulo 64 at every cell size, so on a 16-bit or 32-bit machine a shift by the cell's width gives zero, and a shift by 64 leaves the value unchanged.

## The order of the code

A list includes its files in order (`system.fs`, `picture.fs`, the end of `nuc.fs`), and `cross.fs` places their code in that order. The order is chosen, and it matters.

- Code past the kernel is in pages, and the order decides which page a file is on, which files share that page, and which pages have room. A call within a page, or from any page into the kernel's page, is one instruction. A call to a word on any other page pushes the word's address and calls `execute`, which is longer where it is written and slower every time it runs.
- Code that everything goes through comes first, straight after the kernel. The nucleus's peephole (`join.fs`, `compose.fs`) compiles every definition made on the machine and uses only the kernel, so place it ahead of the applications. After them it would share the last page with them and get the room that page has left.
- The file placed last gets the room that is left, so place last the file that needs the least.
- When a page runs out of room, look at the order first: what is on that page, why it is there, and whether it should be. Do not split a file, set part of a file aside, or make anything smaller in order to keep an order that was wrong.
- Every page can call the upper half of the kernel's page with one instruction. That half is for the words that other pages call most. Do not put code there merely because it overflowed another page. Such a word stays in its own file, between `nearby` and `nearby-end` (`cross.fs`), and is compiled the way it would be on its own page, where the kernel proper is compiled for size.
- A word placed there calls its old page the long way, so the words it calls move with it, down to the leaf words. Otherwise the move loses more than it saves. A group stops at a word that is the entry to a loop of many words (`rgn-op` to the merges, `draw-chars` to the text). `disasm_hex IMAGE.hex --layout --counts WORK --near NAME...` shows what the calls would be if the named words were there, so run it before moving a word, and run `listing-16` after.
- A rule that places one thing places only that thing. The decompiler's table is the last data in the image so that its length leaves everything else where it is (`system.fs`), and the code that reads the table is placed on its own merits.
- Before changing an order, and again after, run `listing-16` or the listing for another machine. It shows where code is, how much room each page has left, and which calls go from one page to another. A list includes its files in a single order, each file after the files it needs, and between files it names the page that the following files go on. A list can return to an earlier page, where code continues from where that page's code ended (`code-page`, `cross.fs`), so a file can go on any page that has room for it.
- A list of files holds only its includes and the pages it names. Code that a list would define goes in a file, so that every word belongs to a file (`examine`).

## Measuring

- Measure before saying what a change will save, and before choosing what to change. Multiplying how often something is done by its assumed cost leaves out the loop around it, and leaves out whatever is rare and expensive.
- Runtime is measured in cycles, because instructions differ in how many they take. A memory read, a shift and a multiply each take more than one cycle, and with two-cycle memory (`LAT = 2`, the tests named `lat2`) so does a jump, a call, a return or a taken branch. The top of `rtl/hexaforth.v` gives the costs, and the target `bench` reports cycles.
- The target `bench` runs the benchmarks, which `cmake/bench.cmake` lists (`bench-draw`, `bench-shapes`, `bench-dither`, `bench-gray`, `bench-view`, `bench-m68k`, and `gates`). Each piece of work is a file typed at the prompt, the same file on the Verilog CPU at every cell size, and a benchmark checks what the work produced before it prints a figure for it. Every figure comes from a run, so to find what a change costs, run the benchmark before the change and after it.
- What the nucleus compiles from source is measured on a machine that compiled it: one that booted from its disk. `booted-work-16`, and the same target for each other machine, runs the profile's activities on that machine and on the system as `cross.fs` compiles it, and compares the two by activity and by word. `booted-16` compares the lengths of the words. Run both on every machine before choosing a change to the nucleus's compiler, and after making one. An activity that does the same thing on both machines is like for like, and the report finds those: an activity drew the same if the code that draws, which `cross.fs` compiles on both machines, ran the same instructions for it (`DRAWING_FILES`, `cmake/machines.cmake`). It totals those activities by themselves. Paging through the Words window is never among them, because the list is the machine's dictionary and a booted machine's is in another order, so read the activities before any total. The viewer's activities make the picture's gray again after the boot, which is the dither to sixteen levels as the nucleus compiles it. The last activities type the words of the dither's benchmark in the Forth window (`bench/dither.fs`) and dither the picture to black and white at half its size, as `bench-dither` does: the viewer itself makes that bitmap once, when it starts, and keeps it on the disk. The Forth window takes 78 characters of a line and drops the rest (`term.fs`), so the profile breaks a longer line at a blank, and stops if the dither did not run.
- The target `peephole` measures the nucleus's joins, and nothing else of its compiler. It passes `cross.fs`'s instructions for each run of the system's code to the nucleus's `emit1`, one at a time, and compares the result with what `cross.fs`'s own peephole makes of them. In those instructions `cross.fs` has already decided which words are in line and has written every number. The nucleus decides both for itself when it compiles source, and calls a small word that `cross.fs` puts in line, so a figure from `peephole` is not a figure for what the nucleus compiles. `peephole-booted` lists the words for which the two differ. `peephole` reports what each join saves in code size and in the desktop's and the drawing benchmark's work, lists the kinds of run that `cross.fs` leaves shorter, and checks every join against the machine's step, which is what it is for. Run it after a change to `join.fs` or `compose.fs`. Only the first machine holds the whole system built with the peephole off, so `peephole-16`, `peephole-32` and `peephole-64` cover the code of each machine's boot image.- Anything the machine is compared with does the same work and is checked against the same model. The 68000 in `bench/m68k/` runs the machine's own dither, written in 68000 assembly, and produces the same bitmap.
- A target that measures keeps its results (`util/keep.c`), and a measuring target is unfinished until it does. The results go under `build/kept/`, in a directory named for the measured image by a hash of its bytes, then the target's name, then the number of the run, with the image and its names kept beside them, and every kept result stays as it was written. `build/kept/log.txt` has one line for each run, in order, with the commit the tree was at. To find what a change did, compare the results kept before it with the results kept after it, and trust those over a remembered figure.
- Compare two profiles by word, because their totals include the time the disk driver waits, which depends on the host. `compared WAS WAS.work IS IS.work` (`bench/compared.c`) lists two counts of work side by side, by word. `WAS` and `IS` are the directories that hold each image and its names: a build directory (`build/16`) or a kept one (`build/kept/IMAGE/image`). Read its output before believing a total, because if the same words ran fewer times, the work was different and the lower total only looks like a saving.
- Do not state an estimate as a fact. Do not leave something untested to avoid finding out.

## Making the kernel smaller

To find what is in the kernel, and what a change to it saves, read the image at every cell size. The peephole and the inlining of small words make a count taken from the source wrong. The functions that read an image are in the tree's C, and a test or a tool includes them:

| Header | What it reads from an image |
|---|---|
| `util/words.h` | its words, and the length of each |
| `util/cut.h` | its calls, jumps and branches, and where each goes |
| `util/reach.h` | what reaches each word |
| `util/layout.h` | its pages of code, and how much of each page every source file has |

The target `examine` prints what `util/layout.h` finds in the nucleus's image: the kernel's length, what is on each page, and each file's words and code. `examine-16`, `examine-32` and `examine-64` print the same for each machine in `util/machines`, and `examine-virt` prints it for QEMU's image, whose ROM is the fullest because it includes the virtio disk's driver.

- Before making a word shorter, find what reaches it (`util/reach.h`): calls and jumps to it from the kernel and from every other page, its address pushed as a number or stored in a cell of data, and the word before it falling through into it. `kernel_test`, which the test `kernel` runs, fails if a headerless kernel word is unreachable. A header that a newer header of the same name shadows counts as absent, because a search finds the newest (`.shadows`). Run by hand with `typed` (`build/cmake/kernel_test build/64/nuc.hex build/64/nuc.tables typed`), it lists the words that are reached only by typing their names, and run with `to` and some names, it lists what reaches each of those words, and from which word. Run with `never`, a name, the image's `.sizes` file and some source files, it fails if a word of those files reaches the named word, and prints the way there. Whether a word that is only typed should stay is a separate decision from that count.
- A word that ends by running another word can be placed directly before that word and fall through into it, saving its jump and its return. It ends with `;into` and the other word's name, and `cross.fs` stops if another definition comes between the two. Only one word can be directly before another, so choose the one that runs most often (`disasm_hex IMAGE.hex NAME --counts WORK` gives the counts), and let the others jump. `;fallthru` is different: it ends a definition whose last word returns for it, which makes an exit redundant (`inline;`, `offered`).
- An empty word that falls through is a second name for the word after it: `begin` is `landing` and `again` is `code,` (`nuc.fs`). Such a word must have a header, and `cross.fs` stops at a headerless one. Where an address has both a label and a header, the label names the word whose code is there. `see` and `disasm_hex` show that name, and `disasm_hex` lists the headers under it (`util/words.h`, `by_place`).
- Two names for the same instructions share one body, with a header for each: a second `header` line before the definition (`1+` and `cell+`, `nuc.fs`). Code that goes from a word's address to its name then finds only one of them: `see` shows the first, `disasm_hex` shows both, and the Words window keeps the one that was chosen. Before giving a word a second header, check everything else that goes from a word's address to its header.
- A word that is reached only through another word receives only what that word passes on. `pcompile,` runs before the kernel's `(compile,)`, and itself inlines every small word whose body is at most as long as a call to it, so to find which cases of the second word still receive a word, apply the first word's rule to every word in the image. A case that every word bypasses is dead code, however much of the second word it takes up.
- A path that is dead at one cell size is still in that machine's kernel, unless the source leaves it out at that size (`W64? [if]`). Run that machine to confirm that the path is dead.
- Try each change by itself, in a copy of the tree, and build it for every cell size. Its saving is the difference in the kernel's length. Before adding up what several changes save, build them together and measure the total.
- A change that must leave a word's behaviour as it was is tested by checks in the tree (`test/prompt_test.c`). Each check is the text to type and the result it must leave. If a word lacks checks, write checks for it before changing it, and confirm that the kernel passes them as it stands. Cover numbers at the limits of a cell as well as small ones, a name that fills its cells exactly, and characters that are typed and then erased.
- To find what a change costs in time, time work that runs the changed code. If the benchmarks leave that code out, write a file that runs it, and type the file the way a benchmark's file is typed, with a mark around each piece (`rtl/tb.cpp`), at the old kernel and at the changed one.
- A word of the nucleus can live outside the ROM if it is called only from outside the nucleus and is first needed once the image is in memory. The end of `nuc.fs` has those words, in the upper half of the kernel's page, where a call to one is still one instruction, and it gives the test a word must pass before it is put there. The tools measure a kernel's length up to where its code ends, and `cross.fs` refuses to build an image whose kernel ends outside its ROM (`rom-ends`).
- The targets `shorter-16`, `shorter-32` and `shorter-64`, and `shorter-virt` for QEMU's kernel, search a kernel's ROM for code that a shorter sequence would replace (`bench/shorter.c`, `--rom`). The search takes every straight-line run of each word, whole and in parts, and every loop. For each one it reports the shortest sequence it found that leaves the same result, and it runs both on `vm.c`. It finds adjacent instructions that a shorter sequence can replace while everything else stays where it is. Duplicated code is beyond it, and is found by reading.

## Building

CMake builds the C (`CMakeLists.txt`): `hexaforth` (the reference VM, one program that runs as the machine its image is for), `hexaforth-debug` (the same, with a trace of every instruction), `hexaforth_test`, `kernel_test`, `fewer_test`, `basewords-fs-gen`, `generate-test-cases` and `examine-image`. The target `examine` runs `examine-image` on the image.

`CMakeLists.txt` names the project, sets the directories the build writes to, and sets how the C is compiled. Everything else is in the parts it includes, in this order. Each part covers one subject, describes that subject at its top with its targets and the options they take, and uses what the earlier parts define:

| Part | Subject |
|---|---|
| `cmake/needs.cmake` | the programs and libraries the project needs from outside the tree |
| `cmake/kinds.cmake` | the kinds of thing the build makes, each defined once |
| `cmake/default-machine.cmake` | the two generated Forth files (`forth/folds.fs`, `forth/fused.fs`), the function that builds a system's decompiler table (`tabled`), the default machine's tests and report (`kernel`, `default-machine`, `examine`), and the tests that run independently of an image |
| `cmake/disks.cmake` | the tools that make a disk, the source that goes on one, and the pictures |
| `cmake/machines.cmake` | the machines in `util/machines`, and for each one its images, disks, tests and reports |
| `cmake/reports.cmake` | the first machine's reports |
| `cmake/glossary.cmake` | the glossary, `doc/words.md`, and the two tests of it |
| `cmake/kernels.cmake` | the kernels, and the desktop on QEMU |
| `cmake/verilog.cmake` | the Verilog, its tests, and `synth` |
| `cmake/bench.cmake`, `cmake/gates.cmake` | the benchmarks, and the CPU's size |
| `cmake/said.cmake`, `cmake/clangd.cmake` | the targets `said`, `figures` and `clangd` |
| `cmake/check.cmake` | `check` and `quick`, which come last because those two targets cover every test and every tool |

`CMakeLists.txt` includes each part with `include()`, so to CMake the parts are one directory, and a file or a target that one part defines has the same name in every later part. `clangd` checks the C that the parts before it compile, so include a part that compiles C before `cmake/clangd.cmake`.

`cmake/kinds.cmake` defines each kind of thing once. Add a new thing by calling the function for its kind, since a copy of another thing's commands would define the kind a second time:

| Function | What it builds |
|---|---|
| `image` | an image. It is the only place that runs `cross.fs` |
| `system` (`cmake/machines.cmake`) | a system, which is a machine's images and their disks. It builds QEMU's system as well as the system of each machine in `util/machines` |
| `tabled` (`cmake/default-machine.cmake`) | a system's decompiler table |
| `tool` | a tool |
| `machine_tool` | a tool that includes the machine or reads a machine's image. Such a tool is one program for every machine, and it gets the code every such tool shares from a library |
| `stepping_tool` | a tool that includes `util/fuse.h`, which is also one program for every machine |
| `report` | a report. It depends on whatever makes each file its commands name, so its dependencies are worked out for it |

`cmake --build build/cmake` on its own builds the default target: every tool, and then `quick`. After such a build every tool in `build/cmake` is up to date with its source. Run a tool by hand only after such a build.

`cmake/needs.cmake` is the one list of the programs and libraries the project needs from outside the tree. For each it gives what it is for, and the Homebrew package and the apt package that provide it. When CMake configures, it looks for each one and installs all the missing ones in a single step, with Homebrew, or with apt as root, and with `-DINSTALL_NEEDED=OFF` it only looks and reports what is missing. CMake and either Homebrew or apt are therefore all the setup a system needs. Add a needed program to that file, and run it by the name the file gives it, whatever `PATH` holds.

CMake also compiles and runs everything else: the machines, the kernels, the Verilog, the tests, the reports and the benchmarks. The parts define what each thing is built from, once. Add a new tool, test or report to the part it belongs to. Do not add a compiler command line in a script, a script, or a Makefile. Code that reads what a program printed, or computes something from it, is a function in the tree's C that a tool includes, where a script would have a pipe of `grep` and `awk`: `baremetal/symbols.h` finds a kernel's symbols, and `bench/figure.h` reads what a test bench reported between two marks.

### The machines

`util/machines` lists the machines the system is tested on, and CMake reads it. The first machine has 64-bit cells, and the reports, `hello` and the screenshot use it. It is also the default machine: the one `vm_constants.h` describes by default, and the one `forth/basewords.fs` defines. It is built once, in `build/64/`, with that file. Its decompiler table is `forth/fused.fs`, and the targets named for the default machine (`kernel`, `examine`) use that build. `util/machines` and `vm_constants.h` both state its sizes, so the test `default-machine` generates the definition from the sizes in `util/machines` and fails if it differs from `forth/basewords.fs`.

For each machine, CMake builds the definition that `cross.fs` reads, the nucleus and its disks, in a directory of `build/` named for the machine's cell width in bits (`build/32/nuc.hex`).

The tools and the tests are built once and serve every machine. Each is one program in CMake's build directory (`hexaforth`, `prompt_test`), and it runs as the machine its image is for, getting the machine's sizes as values when it runs (`THIS_MACHINE`, `vm_constants.h`), where a program built for one machine would have them compiled in as constants. `cross.fs` writes an image's machine to a file beside the image (`nuc.machine`), and a program that reads the image becomes that machine (`machine_from`, `util/image.h`). A program takes its machine from that file or from what it was given, and stops when both are missing. It also stops if an image is for a different machine from the one it read before. A tool built on `util/fuse.h` is one program too (`costs`, `shorter`, `compared`): the machine it tries code on has a memory of its own size, and the cell width of the image it is given.

The kernels are for the machine QEMU calls virt. That machine has the sizes of the 64-bit machine and a disk of its own, so it has its own image too, built in `build/virt/` (`machine-virt`). The 16-bit kernel's machine is the same with the sizes of the 16-bit machine, built in `build/virt-16/` (`machine-virt-16`, `examine-virt-16`). The kernels are built in `build/kernel/` and the Verilog in `build/rtl/`. The Verilog is tested on the machine that `vm_constants.h` gives by default for each cell size (`build/default-32/`; with 64-bit cells that is the default machine).

### The targets

All of that is built only when a target needs it:

| Target | What it does |
|---|---|
| `check` | runs every test. Each test has what it needs built first |
| `quick` | runs the tests that need only the reference VM. A build of the default target runs it |
| `profile`, `shorter-loops`, `subtracts`, `peephole`, `peephole-booted`, `pairs`, `phrases`, and `examine-16`, `peephole-16` and `booted-work-16` and the same targets for each other machine | the reports |
| `screenshot` | regenerates the README's picture of the desktop (`doc/desktop.png`) |
| `hello` | types `doc/hello.fs` at the reference VM |
| `seen` | builds the tools that show a machine's display from the memory the reference VM writes (`screen`, `png`) |
| `bench`, `gates` | the benchmarks, and the CPU's size |
| `run`, `demo`, `demo-boot`, `demo-test`, `demo-time`, `size` | use the kernel that `KERNEL`, `STRICT`, `SCALE`, `MIPS` and `DISK` select (`cmake -DMIPS=5 build/cmake`). `demo-boot` starts the machine with only its ROM in memory, and the machine reads its image from the disk, compiles its desktop from the source there, and compiles each application when it is picked |
| `run-16`, `demo-16`, `demo-boot-16` | the same as `run`, `demo` and `demo-boot`, for the machine with 16-bit cells on its own kernel. `run-16` starts from its ROM and a disk. The two demos take `STRICT`, `SCALE`, `MIPS` and `DISK` |
| `synth` | synthesizes the Verilog and reports the result |

### Building an image

`gforth` builds an image from the Forth:

```bash
cd forth
gforth ./cross.fs ./basewords.fs ./nuc.fs      # writes build/nuc.hex and the files beside it
BUILD=../build/32/ gforth ./cross.fs ../build/32/basewords.fs ./nuc.fs   # writes the image there
```

The checked-in `forth/basewords.fs` defines the machine with 64-bit cells. The source is a file in `forth/`, written as `./name.fs`, and the output files take its name. These variables in gforth's environment change what is built:

| Variable | What it does |
|---|---|
| `BUILD` | names the directory the image and the files beside it are written to. It must already exist, and its name must end in `/` |
| `BOOT=on` | builds the image that a machine boots from a disk with, which is the system without the files `apps.fs` lists. CMake builds it with `boot-system-64` and the same target for each other machine, in `build/64/boot/`. CMake also makes two disks for it: `apps.img`, which `boot_test` starts the machine from, and `desk.img`, which the desktop's checks start it from and which also holds what the desktop keeps on its first disk |
| `ROM` | names the file with the machine's own part of its ROM, which is the driver for the disk the machine starts from (`ROM=virt-disk.fs`). The default is `port-disk.fs`, the reference VM's driver. A ROM is built for one machine and `nuc.fs` leaves the controller to that file, so a machine with a different disk has a different file, and its own image |
| `PEEPHOLE=off` | builds the same image with the peephole off. That build reads the `.inline` file of the build with the peephole on and writes files with the same names, so it needs a directory of its own, with that `.inline` copied into it. CMake does this in `build/64/plain/` |
| `FUSED` | names the decompiler table to build an image with. The default is `forth/fused.fs`, the default machine's table, and every other machine uses the table CMake makes for it (`FUSED=../build/32/fused.fs`) |

A disk has at most 1,024 blocks, the capacity of an 8-inch floppy, and `mkdisk` refuses to make a larger one, so the pictures are on a disk of their own (`build/pictures.img`, the target `pictures`). It is the second disk of every machine that shows or checks the desktop, and the viewer finds its picture there by its label (`doc/disk.md`, Several disks). The games are on another (`build/games.img`, the target `games`), which is the third disk of the four demos. A game is in no image: the machine compiles it from that disk when it is picked.

`build/cmake/hexaforth [IMAGE.hex | --machine BITS] [--typed FILE.fs] [--evaluate TEXT] [--trace TEXT] [--expect 'TEXT -> CELLS'] [DISK.img [MEMORY.out]]` runs an image on the reference VM, as the machine the image is for.

The same program is `./hexaforth` at the top of the tree. When CMake is configured, it puts a link to the built program there and makes `scratch/` for files of Forth typed at it, and git ignores both (`CMakeLists.txt`). `AGENTS.md` gives every command for typing Forth as `./hexaforth --typed scratch/FILE.fs`, because a model that reads `build/cmake` in each command takes a build to come first. A tree that was once built in its own directory has the program of that build at the top, and configuring replaces it with the link, so `./hexaforth` is always the program built now.

A typed run of a file without `--trace` ends with one more line, which gives the same run with the trace on (`how_to_trace`, `main.c`; `STOPS.line_after`). In its sessions the Nemotron met each wrong answer by working the stack out by hand, and its reasoning never named `--trace`, so the line is put where a session reads the wrong answer.

A line that ends in an error while a definition is open is followed by a line that names the definition and the line that began it, and says that no `;` has ended it (`line_begun`, `main.c`). The prompt answers a line of an open definition with ` ok` as it answers any line, and the line that was meant to run the new word ends in `error: -13` with that word's own name. The program reads the nucleus's `state` at the first key of each line (`STOPS.line_begins`, `vm.c`), so the report costs the kernel nothing.

A run with text after a file begins with a line that gives the cells the file's lines left on the data stack, if they left any (`line_begun`). The text starts with those cells under its own, and a session took them for the stack of a machine that had not started afresh. The depth of the stack at the first line's first key is the interpreter's own, and what is deeper than that when the file's last line is done is the file's. A read of a port therefore stores the two depths in the context, as a write does (`IO_IN`, `vm.c`).

A line of the trace is for one step: an instruction, or the instructions of one number, of a number and the instruction that takes it (`$20 rshift`), or of a call to a word on another page. It has the place, what the step is called, the data stack, and what the traced code itself put on the return stack, with the return addresses of its calls left out (`trace_line`, `main.c`). A fetch or a store through a variable is one instruction that has the cell's address, and it is called by the variable's name, as the source has it (`variable_at`). A definition that ends with a call to a word of the system jumps to that word, and the jump is reported when the word has returned to the definition's caller, with the stack as the word left it (`trace_step`, `vm.c`). Where the machine stops inside a word that was called, that call is the last line of the trace (`trace_stopped`). With text after a file, a line of the file that ran is left out of what is printed, and so are the two lines that switch the trace (`STOPS.quiet_to`, `vm.c`), and a line that stopped at an error is printed as before. `--expect` exists because a session does not choose to trace. At a wrong answer the Nemotron's first move was to work the whole word out by hand, for thousands of tokens, and its second was a debug version that prints; `--trace` was in its plan and was run in one session of three. With the answer stated in the run, the wrong answer comes with its trace and there is nothing to choose (`EXPECT`, `main.c`). All three are for a session that reads the output. The Nemotron cut a trace of 76 lines of 150 characters with `grep`, `head` and `sed`, a call for each piece, and the same word now traces in 51 lines of about 60.

| Argument | Meaning |
|---|---|
| `IMAGE.hex` | the image to run. The default is the nucleus built for the first machine in `util/machines`, which is `build/64/nuc.hex` |
| `--machine BITS` | run the built nucleus of the machine with cells of that size: `--machine 16` runs `build/16/nuc.hex` |
| `--typed FILE.fs` | use the file as the console's input, followed by `bye`. The default input is stdin. A `bye` of the file's own halts the machine before the lines and the text after it are typed, and the run then names that line, says what was never typed, and exits with status 1 (`halted_early`, `main.c`) |
| `--evaluate TEXT` | use the text as the console's input, followed by `bye`. With `--typed` as well, the text is typed after the file, so a file of definitions can be run from the command line (`--typed FILE.fs --evaluate '2 sum .'`) |
| `--trace TEXT` | the same, with the trace on while the text runs: the text is typed between the lines `trace-on` and `trace-off`, after the file and after the text of `--evaluate` (`--typed FILE.fs --trace '2 sum .'`) |
| `--expect 'TEXT -> CELLS'` | the same as `--trace`, with the trace held back. The cells are what the text is to leave on the data stack, the top last, each in decimal or in hex after a `$`. The program prints `as expected`, or the stack expected and then the trace, and its exit status is 0 only for the stack expected (`--typed FILE.fs --expect '17 5 /mod -> 2 3'`) |
| `DISK.img` | the disk. Give several with commas between them, the first being disk 0 (`DISK0.img,DISK1.img`), since a block's number selects its disk (`doc/disk.md`, Several disks) |
| `MEMORY.out` | the file the VM writes its memory to when it stops |

With `--typed`, `--evaluate` or `--trace`, the run is a typed run: the program prints what the machine printed, then the data stack, then the reason the machine stopped. Its exit status is 0 only if the machine halted and every throw was caught. A typed run also stops at the end of input that leaves a definition or an `[if]` unfinished, and when the machine runs more instructions than its budget without reading a key (`STOP_BUDGET_DEFAULT`, `vm_stopped.h`), so an infinite loop ends with a report. The reference VM keeps the line of input it last read, and the report of a machine that stopped without halting ends with that line and its number in the input, where the text of `--evaluate` follows the file's last line and the text of `--trace` follows that (`stops_say_line`, `vm.c`).

`trace-on` and `trace-off` are writes to port `0xe0`, which only the reference VM acts on (`MODEL.md`, The ports). After `trace-on`, `hexaforth` prints a line for each instruction that runs in code defined since the image was loaded, which is the definitions that were typed, after the instruction has run: where it is, what it is called, its fields as `vm_opcodes.h` writes them, and both stacks. Every hex number in the reference VM's reports (a stack's cells, an address, an instruction) is printed the way the machine's `.x` prints one: after a `$`, the prefix the nucleus reads a hex number by, and in upper case, so a cell can be typed back as it is printed. `.x` prints every digit of a cell at the machine's width, and the reports leave the leading zeros out. A number without the `$` is decimal. A call from one such definition to another is followed, and a call to a word of the image is one line, printed when that word has returned. The trace stays on until `trace-off`, and stops after `TRACE_MOST` instructions in one run, which is 500 unless the environment gives another number (`vm_stopped.h`).

Beside an image, `cross.fs` writes these files. The last three are what it saw of names as it compiled, and are to be read before giving a word a header or removing one:

| File | What it holds |
|---|---|
| `.lst` | every word that has code, in the order the source defines them, each with the instruction it starts at and its name |
| `.sizes` | code and data by file |
| `.inline` | the calls it inlined and the loops it turned. A build with the peephole off reads this file, so build with the peephole on first |
| `.machine` | the machine the image is for, as one line of its sizes, which a tool that is given the image reads |
| `.tables` | the names for the decompiler, which go on the disk |
| `.public` | the names the source gives a header, by the file that defines them, and after them every headerless name (a word, table, constant or macro) that a file other than its own uses. The nucleus would miss such a name when it compiles that file |
| `.needs` | for each file, the files whose words it uses, and everything it needs through those files |
| `.shadows` | the names that were defined when a definition of that name already existed, grouped by what each hides |

### What `cross.fs` asks the machine

`cross.fs` asks the machine three questions, and `util/fuse.h` answers them:

- which one instruction does the work of two or three
- which shorter run does the work of a run that has numbers or variables in it
- which one or two instructions do the work of a 0 pushed after ALU instructions, or of four to six ALU instructions (`fuse_few`)

`util/fuse.h` includes `vm.c`. gforth compiles it each time an image is built, using `libtool`, and `cross.fs` calls it through gforth's C interface. `fuse.h` finds an answer with the machine's step on terms and then runs the answer on `vm.c`, and the build stops if the two disagree. `fuse.h` saves the answers it found and ran in the tree's `build/`, whatever `BUILD` is (`build/fuse-*.kept`), in a file whose name comes from the text of `fuse.h` and of the machine, so a change to either starts a new file, and the first image built after such a change takes longer than the rest. gforth prints the C compiler's warnings about `fuse.h` each time. Where gforth comes from Homebrew, the compiler needs the path to Homebrew's headers, which `cmake/kinds.cmake` sets, and which by hand is `CPATH="$(brew --prefix)/include" gforth ...`.

### Generated files

Four files are generated and checked in. The three Forth files each have a command in `cmake/default-machine.cmake`, which lists what the file is made from, and `doc/words.md` has its command in `cmake/glossary.cmake`:

| File | What it holds | What writes it |
|---|---|---|
| `forth/basewords.fs` | the default machine's definition | `basewords-fs-gen`, from `vm_constants.h` and `vm_opcodes.h` |
| `forth/folds.fs` | the rules the nucleus's peephole applies | `util/joins.c`, which needs only the machine |
| `forth/fused.fs` | the words the decompiler shows for each instruction | `util/fused.c`, from a built image |
| `doc/words.md` | every word that has a header, with its stack comment | `util/glossary.c`, from the Forth source and the first machine's `.public` file |

`joins.c` and `fused.c` both include `fuse.h` and ask the machine. The target `forth-env` makes `folds.fs` and `fused.fs`, and every nucleus that includes either is built after it.

`basewords.fs` also has two pieces of the program's source that are generated from the machine's definitions: the basewords as words with headers, and the names of an instruction's fields for the decompiler. Each is a macro whose body is ordinary source (`source:` and `;source`, `cross.fs`), and `names.fs` uses each macro at the place where its source is compiled.

### The decompiler's table

The decompiler's table is made from an image and is also part of that image, so the build takes three steps. It builds an image with an empty table, in `build/64/untabled/` (`FUSED` names the table to build with), it makes the table from that image, and then it builds the nucleus with the table. The table is the last data in the image (`system.fs`), so its length leaves everything else in place and the two images have the same instructions, which the test `tables-64` checks. Each field of the table is sixteen bits, packed into cells (`w,`, `hdr,`; `ffield`, `see.fs`). The table has an entry only for an instruction that some phrase of up to four words names. The decompiler shows any other instruction by its number, and `fused` lists those instructions when it makes a table.

Each machine has its own instructions, so each system that includes the decompiler has its own table. `forth/fused.fs` is the default machine's, and the others are made the same way (`tabled`, `cmake/default-machine.cmake`): for example `build/16/fused.fs`, from the images in `build/16/untabled/`. A system's nucleus and its boot image are then built with its table. A table covers three sets of instructions:

1. The instructions in the image, which `cross.fs` compiled.
2. The instructions the nucleus compiles from the boot image's code. The boot image is built a second time with the peephole off, and each run of that code is typed at the nucleus (`fused --made`), as the target `peephole` does for the whole system. The boot image is used because the whole system with the peephole off is too large for the 64K-cell machine.
3. The instructions a machine compiles when it boots from its disk and compiles the applications there. The reference VM boots that image from a disk made from it, and `fused` reads the VM's memory once it has booted (`fused --booted`). The reference VM lacks QEMU's disk, so the table of QEMU's system takes this set from the boot of the 64-bit machine, which has the same sizes.

The nucleus's peephole computes what two or three instructions do together (`forth/compose.fs`), which serves it as a table of joined instructions would. The target `pairs` gives it every pair it can meet and checks each answer against the machine's step, and `peephole` does the same for what it joins in the system's code.

## Testing

After a change, run the tests that cover it. After any change to `cross.fs`, `nuc.fs` or the machine, run all of them: `cmake -S . -B build/cmake` and then `cmake --build build/cmake --target check` runs every test below and prints a line for each.

`cmake --build build/cmake` on its own runs the target `quick`: the tests that need only the reference VM (`on_the_vm`, in `cmake/kinds.cmake`). They include every machine's prompt, boot, desktop and drawing tests, and the comparison of the two builds. Run `quick` while changing the source. Before their tests, `quick` and `check` print the names the system's source redefines, and how much of each machine's memory is used and free. Both are information, printed to be read.

A test declares what it needs built (`needs`, in `cmake/kinds.cmake`), and those things are built before the test runs, however it is run. Each target a test names is built by a test of its own, `built-TARGET`, and the test waits for that one. If a test's needs fail to build, the test is skipped and counts as failed, so a test runs only on what the current source built. A new test must declare its needs, and CMake stops at a test that omits them.

The target `check` runs every test CMake has (`ctest`). It prints one line for each test, and writes each test's full output to `Testing/Temporary/LastTest.log` in CMake's build directory. `ctest -V -R NAME`, run in that directory, runs the tests whose names contain `NAME`, building what they need first, and prints their output.

| Test | What it checks |
|---|---|
| `hexaforth_test` | compiles each test in `test/tests.h` with the Forth compiler written in C (`test/compiler.c`) and with `cross.fs`, compares the instructions, and runs the test on the VM |
| `kernel` | runs `kernel_test`, which checks that something reaches every word in the kernel (`util/reach.h`), for the default machine |
| `drawing-never-pauses-64`, and the same test for each other machine | no word of `display.fs`, `region.fs`, `gfx.fs` or `shapes.fs` reaches `pause`, by its own calls or by those of the words they go to (`kernel_test`, `never`). A word that draws keeps its place in the port while it works, so another task must not draw before it is done |
| `tables-64`, and the same test for each other machine | each machine's decompiler table matches its image. `fused` regenerates the table from the finished nucleus, and the test fails if the file differs, listing the entries the file lacks. `tables-64` checks `forth/fused.fs`, the default machine's table. `tables-virt` checks the table of QEMU's system, and only `check` runs it |
| `default-machine` | the first machine in `util/machines` is the default machine: `basewords-fs-gen`, given that machine's sizes, must produce exactly `forth/basewords.fs` |
| `shadows` | `cross.fs` records each kind of redefined name, and records only those. `forth/shadowed.fs` is a program with a redefinition of each kind, and `test/shadowed.shadows` is the list `cross.fs` must write for it |
| `loops` | `cross.fs` compiles control structures as the standard defines them. `forth/loops.fs` has a `while` ended by `until` and a loop with two `while`s, and the test runs it on the VM and checks what it prints |
| `refused-if`, `refused-then`, `refused-into`, `refused-empty` | `cross.fs` must refuse each of four programs (`forth/refused-if.fs` and the three files named for the other tests) and print the reason: an unresolved branch, an unmatched `then`, a word that falls through (`;into`) into a definition other than the one it names, and an empty, headerless word that falls through |
| `typed-64`, `typed-thrown-64`, and the same tests for each other machine | `hexaforth --typed` on a file with no errors, and on a file with an undefined word, which throws and is named in the error |
| `typed-unfinished`, `typed-forever`, `typed-underflow`, `typed-exit-ok`, `typed-exit-error` | `hexaforth --typed` on a file that ends inside a definition, on a file that loops forever and on a file that takes a cell from an empty stack, the last two reported with the line that was running, and its exit status for a file with no errors and for a file with one |
| `evaluated`, `evaluated-after`, `evaluated-after-empty`, `evaluated-after-error`, `evaluated-unfinished`, `evaluated-exit-ok`, `evaluated-exit-error` | `hexaforth --evaluate` on text with no errors, on text typed after a `--typed` file whose word it runs, where the file's lines that ran are left out, the cells the file left on the stack are given in the first line, a file that left none has no such line, and a line of the file that stopped at an error is printed, and on text that ends inside a definition, and its exit status for text with no errors and for text with one |
| `traced-text`, `traced-text-unfinished`, `traced-text-exit-error` | `hexaforth --trace`: its text is typed between `trace-on` and `trace-off`, after the file and the text of `--evaluate`, and a definition is reported an instruction at a time only where the `--trace` text runs it; text that ends inside a definition; and the exit status for text with an error |
| `top-link` | `./hexaforth`, run from the top of the tree, is the built program: text typed at it with `--evaluate` is run and reported |
| `expected-right`, `expected-wrong`, `expected-stopped`, `expected-exit-ok`, `expected-exit-error`, `expected-error`, `expected-no-file`, `expected-no-arrow` | `hexaforth --expect`: with the stack expected it says so and prints no trace; with another it prints both stacks and then the trace of the text; where the machine stops in the text the trace is printed before the report; its exit status for each; after a line that ended in an error it gives no verdict on the stack and prints the trace; in a run without `--typed` whose text ran no definition it says that no file was given; and what it says of an argument with no `->` |
| `halted-early-trace`, `halted-early-expect`, `halted-early-exit`, `halted-early-lines`, `halted-at-end` | a typed run that halts before the last line it was given names the line that halted the machine and says what was never typed: the text of `--trace`, the text of `--expect` with no verdict on the stack, or the lines of the file after it; its exit status is non-zero; and a file whose last line is `bye`, run by itself, halts as any run does |
| `open-definition`, `open-definition-none`, `open-definition-same` | a line that ends in an error while a definition is open is followed by a line that names the definition and the line that began it; an error outside any definition has no such line; and neither has an error on the line that began the definition |
| `traced-last-far`, `traced-last-near`, `traced-stopped-in` | the trace reports a definition's last word, where that is a word of the system on another page or in the kernel, with the stack as the word left it; and the word that the machine stopped in is the last line of the trace |
| `typed-says-trace`, `traced-says-nothing`, `traced-far`, `traced-variable` | a run of a file without `--trace` ends with the line that gives the same run with the trace on, and a run with `--trace` has no such line; the trace reports a word of the system on another page, which is called through `execute`, by the word's own name; and it reports a fetch and a store through a variable by the variable's name |
| `typed-traced`, `typed-trace-most` | the trace: after `trace-on`, two typed definitions are reported an instruction at a time as they run, one calling the other, and nothing is reported after `trace-off`; and the trace stops after the number of instructions `TRACE_MOST` gives |
| `words-doc` | `doc/words.md` is what `glossary` writes from the source now. The target `words` writes the file again |
| `agents-words` | each stack comment in the word tables of `AGENTS.md` is the one in the source |
| `fewer` | runs `fewer_test`, which checks the search for the shortest sequence that does the work of a run, or of one turn of a loop (`util/fewer.h`, `util/turns.h`). It gives the search runs whose shortest form is known, and runs each answer on `vm.c` |
| `picture-16-colour-own`, `picture-16-gray-own`, `picture-16-small-twice` | the dithers the benchmarks run on the 16-bit machine's system with only the picture viewer (`picture.fs`), each typed at the reference VM: the benchmark's own files, with the same system and disks, and the bitmap checked by the code the benchmarks' check uses (`bench/bitmaps.h`). The picture at full size takes nearly all the memory that system leaves, so `picture-16-colour-own` fails when data added to the system leaves too little |
| `ovals-64`, and the same test for each other machine | the rows of an oval, as the library walks them, against the definition of an oval asked of each pixel: every box the machine's display holds, and the boxes at the limits of what the library draws, which `ovals_test` reads from `shapes.fs`. A box the library does not draw is left out |
| `game-64-3`, and the same test for each other machine and seed | the game Shufflepuck Cantina against a model of it in C: the tables of the view, the puck drawn at every distance, and a game with the pointer moved at random, with every pixel of the screen and the place and speed of each thing compared after each frame. Then the game is closed, which must free its memory, and is compiled from the games' disk |
| `kernel-hexaforth`, `kernel-hexaforth-fast`, `kernel-hexaforth-thumb` | each kernel against `vm.c`: the two AArch64 kernels, and the Thumb-2 kernel for 16-bit cells |
| `console-hexaforth`, `console-hexaforth-fast`, `console-hexaforth-thumb`, `console-hexaforth-thumb-boot` | each kernel on QEMU, typed at over its serial line, prints what `vm.c` prints for the same text, and `bye` halts the machine and ends QEMU. The first three type `test/console.fs` at the image in memory. The last starts the 16-bit kernel from its ROM and a virtio disk, compiles the desktop's source, and types `test/disks.fs`, which writes a block, reads it back and reads a second disk |
| `waits-hexaforth`, `waits-hexaforth-fast`, `waits-hexaforth-thumb` | each kernel on QEMU runs the machine's other tasks while it waits for a character (`MODEL.md`, The ports, `0xe1`). `test/waits.fs` starts a task that prints, and nothing more is typed until it has printed |
| `traps-hexaforth`, `traps-hexaforth-thumb` | each small kernel, built with `STRICT`, stops at a store into the kernel's ROM, prints the address of the instruction that stored, and turns the power off. `test/traps.fs` has the word that stores and prints where it is |
| `clock-hexaforth`, `clock-hexaforth-fast`, `clock-hexaforth-thumb` | each kernel's clock on QEMU against the host's (`MODEL.md`, The clock). `test/clock.fs` defines a word that prints a reading, and the time between two readings must be within what the host saw |
| `qemu-hexaforth-display-strict` | the desktop on QEMU with the small kernel. The test drives the desktop and checks its screen, and the target `demo-test` does the same with the kernel selected in CMake |
| `qemu-hexaforth-rom-display-strict`, `qemu-hexaforth-fast-rom-display`, `qemu-hexaforth-thumb-rom-display-strict` | the same checks on QEMU, with each kernel started with only its ROM in memory. The machine reads its image from the disk through the driver in that ROM, and compiles the desktop from its source there, and then each application as the checks pick it from the menu. This is the only test of the desktop on the fast kernel and on the 16-bit one |
| `verilog-cases-c64` and `verilog-session-c64` (and `c32`, `c16`; each with `-lat2`, for two-cycle memory; and `c64-lat2-krom`, with the kernel in a ROM), and `verilog-memory` | the Verilog against `vm.c`, on the cases and on a session typed at the nucleus |
| `verilog-clock-c64`, and the same test for each other way the CPU is built | the clock of `soc.v`: `rtl/clock.fs` reads it many times, and each reading is compared with the cycles run |
| `builds` | compares the image with the image built with the peephole off. Every straight-line run must leave what the plain run leaves, and every call, jump and branch must go where the plain one goes. It fails if the two images have the same number of instructions, because then the plain build is incomplete. `check` runs it, and it is to be run after any change to a compiler or a peephole |

Each machine in `util/machines`, with 64-bit, 32-bit and 16-bit cells and each with a display and `STRICT`, has tests of the prompt, comments and a block read as source, the machine started from its ROM and a disk, the desktop, the drawing words, an oval's rows, regions, the dither and the TIFF reader (`prompt-32`, `boot-16`, `desktop-16`, `display-64-3`, `ovals-32`). The desktop's checks run a second time on the machine started from its ROM alone, which reads its image from the disk, starts with an empty desktop, and compiles each application from its source there as the checks pick it from the menu (`desktop-booted-16`). A test that uses random input runs once for each seed, the seed is the last part of its name, and the CMake option `SEEDS` selects the seeds. Code is cell-size safe only if these tests have run it.

To catch code that stores into the kernel, or goes outside memory or a stack, build the VM with `-DSTRICT` and with `-DROM_BYTES` set to the size of the kernel ROM, or use the small kernel with `STRICT`.

### The reports

The target `profile` shows where the desktop's instructions go. It works the desktop on the reference VM that counts, through a table of things a person would do, and reports the work of each by file, by word and by kind of instruction (it writes `build/profile/desktop.counts`). Then it reports what that work costs, in three files (`bench/costs.c`):

| File | What it holds |
|---|---|
| `paths.txt` | each word charged with everything it calls. Read it before saying what a change will save |
| `loops.txt` | the loops, by what they cost |
| `vars.txt` | what the variables cost, for the files `PROFILE_FILES` names, or for all files |

The profile ends with the encoding set against the work (`util/survey.c`): the instructions the image uses, and the runs that a shorter run would replace, which `cross.fs` left as they are.

The target `phrases` prints the phrase book. For every instruction that some run of the machine's words does the work of, it gives the shortest such run, whether `cross.fs` makes one instruction of it, and whether each name means what it means in gforth.

The target `shorter-loops` is a separate step (`bench/shorter.c`). For each loop that ran in the profile's work, it inlines the words the loop calls and searches for the shortest sequence that does one turn, wherever the values are kept, a search that is beyond the peephole. It runs the profile first. It is slow, because a loop takes many searches and each search looks at up to `SEARCH_STATES` states (`cmake/default-machine.cmake`).

## Where things are

### The machine, in C

| File | What it is |
|---|---|
| `vm_constants.h` | the machine's sizes, the display, the kernel ROM's size, the number of chains the dictionary is, and the layout of the disk |
| `vm_instruction.h` | the fields of an instruction |
| `vm_opcodes.h` | the fields' names, the basewords (`FORTH_OPS`), and the codes of a name (`NAME_CODES_REPR`) |
| `vm.c` | the reference VM |
| `vm_loop.h` | the machine's loop and its operations on a cell. `vm.c` includes it once for each cell width, with the width a constant in each copy, and `vm()` checks the machine's width once, when it starts, and runs the loop for that width. `vm.c` includes it once more with the width a run-time value, for code outside the loop that handles cells |
| `vm_step.h` | the one implementation of what a literal or an ALU instruction does, which `vm.c` runs on cells and `util/fuse.h` runs on terms |
| `main.c` | the `hexaforth` program: it loads an image and runs it, with a file as the console's input if `--typed` names one and text as that input if `--evaluate` or `--trace` gives some, and prints the lines of the trace |
| `vm_debug.c` | the trace |
| `vm_stopped.h` | why the reference VM stopped, what stops it besides a halt, the environment variables that set those stops, the report on a machine that stopped somewhere unexpected, the most cells each stack has held, and the trace that `trace-on` starts |
| `vm_opcodes.c` | builds instructions from the definitions, and reads an image's dictionary, a chain after a chain (`first_header`, `read_header`) |

### The tools, in `util/`

| File | What it is |
|---|---|
| `baseword_fs_gen.c` | writes `basewords.fs` |
| `disasm_hex.c` | prints an image's code word by word, formatted and named the way `see` does it, with every instruction's address, number and fields. On a terminal it prints in colour |
| `stack.c` | prints the stacks, for `hexaforth_test` |
| `hex2bin.c` | converts an image, or only its ROM, to the bytes a kernel includes |
| `memimage.c` | converts an image to the files the Verilog loads |
| `image.c` | reads an image, and finds the built nucleus for a program that is given no image |
| `mkdisk.c` | makes a disk, with source formatted as its blocks. With `--boot` it makes a disk that a machine with only its ROM starts from (`doc/boot.md`), and with `--boot-desk` that disk is the desktop's disk as well. With `--disk` it makes a disk that is an index and its files, for the disks a machine has besides the one it starts from |
| `lines.h` | parses a line of Forth source into words, strings and comments, for the tools that format source |
| `wrap.c` | fits source to the lines of a block (the target `wrap`) |
| `fuse.h` | finds the instruction that does the work of others. It finds each answer with the machine's step on terms and then runs the answer on `vm.c`. Its top explains what it trusts and why |
| `joins.c`, `fused.c` | the two generators, which include `fuse.h` |
| `phrases.c` | the phrase book. It includes `fuse.h` too |
| `survey.c` | the encoding set against a profile. It includes `fuse.h` too |
| `room.h` | storage that grows: a list, a file or a line of any length, and text. With it, every tool and test reads input of any size |
| `named.h` | a word of `vm_opcodes.h` by its name, an instruction's name, and the form of an instruction that the decompiler's table stores |
| `pairs.c` | checks what the nucleus computes for two and for three instructions against the machine's step: every pair it can meet, and what it joined in the system's code. It asks the nucleus's table of kinds about every pair too, and fails if the table says no to a pair the model answers. With `never` it measures what a table of kinds that are never one instruction spares the nucleus's model, of the questions a boot asked it, for each choice of the bits that make a kind |
| `one.h` | which runs of instructions are one instruction, by the machine's step: the instruction a run is, and for every pair of effects whether a first and a second are one instruction. `joins.c` makes the nucleus's table of kinds from it, and `pairs.c` measures with it |
| `words.h` | an image's words, by header and by label, for the tools that read an image; the decompiler's table, read from an image; and how much of a word's code a booted machine compiled |
| `typed.h` | the instructions the nucleus compiled from typed code, read from the output of `bench/typed.c` |
| `cut.h` | cuts two builds of an image into the same straight-line runs |
| `reach.h` | what reaches each word of an image: calls and jumps, its address pushed or stored in a cell, and the word before it falling through into it |
| `kinds.h` | groups the instructions by their effect, identifies the instructions with a number in them, and formats an instruction as text |
| `loops.h` | an image's loops, and one turn of a loop |
| `fewer.h` | searches for the shortest sequence that leaves a wanted result. It searches on the step's terms and runs each answer on `vm.c` |
| `turns.h` | searches for a shorter sequence that does one turn of a loop, in each of the ways one could |
| `layout.h` | how an image is laid out: its pages of code, what each file has, the dictionary and the data. `examine.c` prints it |
| `map.c` | where a machine's memory goes. It lists every part of an image, or of the memory the reference VM wrote when it stopped, in memory order, with the free space between the parts. The target `memory-map-64`, and the same target for each other machine, prints it for the image, the machine at its prompt, the boot from a disk and the desktop. With `--table` it prints one line for each part, with the space used and the space free (`memory-table-64`, and the same target for each other machine) |
| `screen.c` | a machine's display, from the memory the reference VM writes when it stops |
| `png.c` | writes a screen as a PNG. The writer itself is `png_file.h`, which a tool with a bitmap of its own includes |
| `clangd.c` | reports what clangd, the language server, found in the C, from what it printed for each file (the target `clangd`). Its report must be empty |
| `said.c` | finds the file names the tree's text mentions and checks that each file exists (the target `said`). Run it when a file is renamed or removed |
| `keep.c` | saves what a target measured, filed under the measured image, where the next measurement leaves it intact |
| `glossary.c` | writes `doc/words.md`: every word that has a header, with the stack comment and the description from the Forth source. With `--check` it compares the stack comments in a document's tables with the source's |
| `again.c` | lists the names a source redefines, from the `.shadows` file beside each machine's image, each name once. `quick` and `check` print this list |

### The tests, in `test/`

| File | What it is |
|---|---|
| `tests.h` | the tests |
| `compiler.c` | the small Forth compiler |
| `vm_test.c`, `main.c`, `generate_test_cases.c` | the test program `hexaforth_test`, and the generator of its test cases |
| `nucleus.c` | runs the nucleus on `vm.c` and types at its prompt, from a fresh start or from the state the last typing left it in, and reads what the typing left on its stack and in its memory. A test that types at the nucleus is built with it. It refuses a line longer than the nucleus reads (`TYPED_MOST`, `nucleus.h`), which the machine would cut. What it types always ends with the word that stops the machine, so it stops and reports a machine that runs on without reading a key, or that reads one when it has read all it was typed (`vm_stopped.h`) |
| `dither_test.c` | checks the machine's dither, read out of the machine's memory, against a dither that works one pixel at a time |
| `dither.c` | that dither, which the test and the benchmarks share |
| `gray_test.c` | checks a picture kept as gray and drawn through a mask against the same work done one pixel at a time in `gray.h`. The desktop's checks of the viewer's menu also use `gray.h` |
| `source_test.c`, `source.fs` | comments, at the prompt and in a block of a disk that `mkdisk` made from that file |
| `boot_test.c`, with `boot.fs`, `boot-more.fs` and `boot-error.fs` | the machine started from its ROM alone, and from its whole image. The cases are a disk that `mkdisk --boot` made from the image and those files; a diskless start, with the image sent to the console; and an error in a block. A store into the ROM stops the machine |
| `prompt_test.c` | the nucleus at its prompt: its compiler, its arithmetic, variables, tasks and names. Each check is the text to type and the result it must leave |
| `bar.h` | what the right end of the menu bar must be, pixel by pixel: the status text and a light for each disk. `boot_test.c` and `deskcheck.c` include it |
| `typed.fs`, `typed-thrown.fs`, `typed-unfinished.fs`, `typed-forever.fs`, `typed-underflow.fs`, `typed-traced.fs` | the files the tests of `hexaforth --typed` type |
| `kernel_test.c` | the kernel's words and what reaches each. It includes `reach.h` |
| `fewer_test.c` | the search for a shorter sequence. Its cases are runs and turns written as words, each with the shortest length the search must find |
| `region_test.c` | regions against their pixels. The text typed at the machine is also applied to a plane of pixels, and every cell of every region is compared with the one form those pixels have as a region. It has the machine's rule for a region that is too long (`bands-fit?`, `region.fs`), with the length read from the source, and tries regions of every length about that limit |
| `display_test.c` | the drawing words. The text typed at the machine is also drawn one pixel at a time, and every pixel is compared after every step. Its drawing has the library's limits, read from `shapes.fs`, so a shape past one is drawn by neither. After each check the machine's free memory must be where it was, and the test fails if a check took more of either stack than half of a task's first part (`STOPS.rsp_most`, `vm_stopped.h`) |
| `ovals_test.c` | an oval's rows, taken from the machine a box at a time and compared with the definition in `ovals.h`. With a width and a height it tests every box up to those, for a run by hand past the display's size |
| `lines.h` | the places a line goes through from one end to the other, stated once for the tests of the drawing words and of HexaPaint |
| `ovals.h` | which pixels of a box are in the oval that fills it, asked of each pixel by itself. The tests of the drawing words, of HexaPaint and of the game include it, and it has nothing of how the words work an oval out |
| `game_test.c` | Shufflepuck Cantina. The game is typed at the machine and also played and drawn here, one pixel at a time, from the constants in its source, and the two are compared after every frame |
| `tables.c` | reads the system's tables from the Forth source that defines them, for a test that needs a font, a pattern or the windows' positions, and a constant's value (`constant`). It also tells whether a file defines a word that has no header (`own_word`), so that a test which types such a name stops when the word is gone. That source is the only copy of each |
| `shadowed.shadows` | the list `cross.fs` must write for `forth/shadowed.fs`, a program with a redefinition of each kind that is recorded (the test `shadows`) |
| `deskcheck.c` | the desktop's checks. They are a table of actions with the keys and the pointer, and what must then be on the screen, for whatever machine runs them. To find a word's position in the Words window's list, it reads that machine's dictionary from the machine's memory (`desk_memory`) |
| `deskvm.c` | the reference VM as that machine, with its two disks. It starts with its image in memory, or from its ROM alone and the first disk. The test stops it in its event loop to examine it, and then resumes it. On a machine started from its ROM it also compares the bar with what the console printed at each block of each application compiled (`STOPS.key_asked`, `vm_stopped.h`) |
| `desktop_test.c` | runs the checks on `deskvm.c`'s machine |
| `tiff_test.c` | the TIFF reader. Each file is only a header and a directory, on a disk of random bytes. The machine dithers the file, and the test dithers the same bytes one pixel at a time |
| `picture_test.c` | a dither the benchmarks time, on the reference VM. It types the benchmark's files at the system the benchmark runs the dither on, with the benchmarks' disks, and checks the bitmap with `bench/bitmaps.h` |
| `builds_test.c` | compares the two builds, run for run. It includes `fuse.h` and asks the machine |
| `session_test.c` | compares what the Verilog sent in a session with what `vm.c` sent |
| `session.h` | reads what a machine printed as lines, and compares two outputs. `session_test.c` and `baremetal/console.c` include it |
| `console.fs`, `disks.fs`, `waits.fs`, `traps.fs`, `clock.fs` | what the tests of the kernels at QEMU's console type (`console-hexaforth`, `console-hexaforth-thumb-boot`, `waits-hexaforth`, `traps-hexaforth`, `clock-hexaforth`) |

### The benchmarks and reports, in `bench/`

The target `bench` runs the benchmarks, and `cmake/bench.cmake` describes each one:

| File | What it is |
|---|---|
| `draw.fs`, `shapes.fs`, `dither.fs`, `gray.fs`, `view.fs` | the work, as it is typed. `shapes.fs` draws ovals, lines and polygons, each many times, and a line and a polygon many times the screen's height. `dither.fs` dithers into memory, which is what the 68000 does. `view.fs` has the picture viewer make the picture, which writes its bitmap to the disk a block at a time |
| `shufflepuck.fs` | a fixed game of Shufflepuck Cantina (`forth/shufflepuck.fs`), the same every time. The target `playing-64`, and the same target for each other machine, types it on the counting VM, and reports what opening the game, drawing its table and 400 frames take, with the pointer moving and with it still. `build/bench/playing-64/words.txt` has how often each instruction of the game ran |
| `tb-disk.fs` | the words that read and write a block of a disk on the Verilog test bench, over the console's line (`rtl/tb.cpp`) |
| `pictures.fs` | finds the pictures the work uses, by their labels on the machine's disks |
| `grays.c` | writes the picture's grays as files. They are on a disk of their own beside the pictures' disk |
| `tiff.c` | reads a picture from a TIFF, for the tools here |
| `check.c` | checks what the work produced, and then prints what the work cost. It also prints the benchmarks' table |
| `figure.h` | prints a line of that table, and reads what a test bench reported between two marks |
| `bitmaps.h` | checks a bitmap a machine dithered from a picture, in the machine's memory, against the dither that works one pixel at a time. `check.c` includes it, and so does `test/picture_test.c` |
| `m68k/` | the same dither for a 68000, in 68000 assembly, and the 68000 that runs it. It is the one directory in a third language, because it is what the machine is measured against |
| `gates.c` | the CPU's size beside a Z80's and a 68000's, from Yosys's counts (the target `gates`) |
| `packed.cmake` | converts the 68000's Verilog to a form Yosys reads |

The target `peephole` measures the nucleus's compiler with these:

| File | What it is |
|---|---|
| `runs.c` | cuts the image into straight-line runs, and prints each run as it was typed and as `cross.fs` compiled it |
| `typed.c` | passes each instruction of the runs to the nucleus's `emit1`, and reports what its joins made of them. With `held` it keeps the runs that another image has at the same addresses, so that work counted on a machine's whole image weighs the runs of its boot image |
| `counting.c` | the reference VM, counting how many times the instruction at each address runs. It runs by itself, or as the VM in a test |
| `idle.fs` | starts the machine and stops it. Its counts are subtracted from the counts of the work |
| `apps-compiled.fs` | typed at a machine that booted from its disk, it compiles every application the disk has. Every report on what a boot compiles types it |
| `weigh.c` | weighs the runs, and the nucleus's joins, by those counts, and lists the kinds of run that `cross.fs` makes shorter than the nucleus's joins do. Its top says why this is not a measure of what the nucleus compiles from source |

The profile and the other reports:

| File | What it is |
|---|---|
| `profile.c` | where the desktop's instructions go. With `rom` it works the desktop of a machine that booted from its ROM and its disk, and names the words that machine compiled. Three variables in the environment add to it: `ONLY` keeps the work it writes to the activities whose names contain its value, `DRAWN` names the source files that draw, for the instructions each activity ran in them, and `DITHERS` names the dither's benchmark file, which it then types in the Forth window to dither the picture as its last activity |
| `work.h` | the work by address, in the format of the file the profile writes |
| `files.h` | the source files an image is made of, from its `.sizes` file. It is the only C that reads that file |
| `costs.c` | what the work costs: each word with everything it calls, the loops, and the variables |
| `compared.c` | lists two counts of work, from two images, side by side by word. Given only the two images, it lists the words whose length differs and the words only one of them has. With `--booted` and a booted machine's memory and disk, one side is that machine, and the words it compiled are named from the names it kept on its disk. With `--profiles` it sets two profiles side by side, an activity to a line |
| `booted.c` | what a machine compiled when it booted, beside the same words as `cross.fs` compiles them, and the boot's instructions that are missing from the decompiler's table. Given `peephole`'s `typed.txt` as well, it lists the words for which the nucleus's joins on `cross.fs`'s instructions differ from what the machine compiled of the source |
| `finds.c` | the reference VM, watching `sfind`: the names looked up in the dictionary, and the headers examined for each name |
| `loaded.c` | the reference VM, watching `include`: the blocks, instructions and cycles of each source file the machine reads from its disk and compiles |
| `asked.c` | the reference VM, watching what the nucleus's peephole asks its model (`jtwo`, `jthree`, `compose.fs`): the instructions given, the one instruction that came back or none, how often each question was asked, and the instructions run to answer it |
| `shorter.c` | the loops that ran, each with a shorter sequence that does one turn (the target `shorter-loops`). With `--rom` it searches every run and every loop of a kernel's ROM (the targets `shorter-16`, `shorter-32`, `shorter-64` and `shorter-virt`). With `--files` it searches every run and every loop of the words of the source files it is given, and weighs each shorter sequence by how often a count of work ran it (the target `shorter-peephole-16`, and the same target for each other machine). With `--memory` it does the same for the words a machine compiled, from the memory and the work that one run of `counting` wrote, and with `--own` and the disk that machine booted from, for every word its boot compiled (the target `shorter-booted-16`, and the same target for each other machine) |
| `uses.c` | where the work uses a small word, called or inlined, how often, and the value the word is passed. The target `subtracts` runs it for `-`, `1-` and `negate`, and its top explains how to run it for any other word |
| `heap.c` | the reference VM, watching the heap. It runs by itself, or as the VM in a test. It reports what was allocated and to which word, how much of each piece was ever stored to, what was freed, and the least of the heap that was free at any time. It also reports the highest cell of each stack that was used, what the return stack held then, word by word, and how many files were being read. The target `memory-map-64`, and the same target for each other machine, prints its report after each map |
| `cycles.h` | the cycles the Verilog takes for each instruction |

### The toolchain and the nucleus, in `forth/`

| File | What it is |
|---|---|
| `cross.fs` | the cross-compiler. It reads the machine from `basewords.fs` and derives the rest. It has the addresses of data, bulk, headers and code pages (`data-base`, `hdr-base`, `code-base`, `code-size`), which differ with the machine's size; headers and labels, and the search order of the image's headers (`headers-ordered`); the record of redefined names (`.shadows`); the peephole and the inlining of small words; and the tables of names |
| `loops.fs`, `refused-if.fs`, `refused-then.fs`, `refused-into.fs`, `refused-empty.fs`, `shadowed.fs` | test programs for `cross.fs`, separate from the system. `loops.fs` has control structures that must compile as the standard defines them (the test `loops`), `cross.fs` must refuse the four `refused` programs (the tests named for them), and `shadowed.fs` is the program of the test `shadows` |
| `nuc.fs` | the nucleus: the kernel on page 0, the interpreter and compiler, the dictionary, and tasks (`spawn`, `pause`). After the kernel it includes `join.fs`, the first thing on page 1, then `chars.fs`, and then `system.fs` if the machine has a display. It includes the file `ROM` names into its ROM. At its end are its words that are in the upper half of the kernel's page and outside the ROM, with the test a word must pass before it is put there |
| `port-disk.fs`, `virt-disk.fs` | a machine's own part of its ROM, which is the driver for the disk the machine starts from. Each defines `disk?`, which the nucleus calls. `port-disk.fs` drives the controller at ports `$b0`-`$b2`. `virt-disk.fs` is for QEMU's virt, and includes `virtio-disk.fs`, the driver for a virtio block device, one source for every cell size. `virt-disk.fs` also has, in the upper half of the kernel's page, the words that reach that machine's other disks with the same driver, each disk being a device of its own |
| `reg.fs` | the four words a driver reaches a device's cells with (`MODEL.md`, The ports): two read and write a device cell, and two give the device the address of a cell of memory. The ROM's driver requires it if it needs them, and `machine.fs` requires it on every machine |
| `virtio.fs` | what the driver of any virtio device needs, one source for every cell size: whether a device of a kind is there (`vkind?`), the words that start one and tell it of a request (`vstarted`, `vtold`), and the places a device can be (`vdevs`, `vdev-next`). It is in every machine's image. QEMU's ROM has it, because the disk's driver requires it, and `system.fs` requires it for the others. A machine without devices reads zero in those places, so the drivers find none there |
| `join.fs` | the nucleus's own peephole, for text typed at the prompt and for source read from blocks (described below) |
| `chars.fs` | text in cells: a character stored, and counted strings. Its code is in the upper half of the kernel's page |
| `image.fs` | what the image tells the decompiler about itself, which may be compiled after the image is made (`hdp0`, `tstamp`, `fused-at`) |
| `apps.fs` | the applications, which are the end of the system's list: every file after the window manager and the console, and the page each file goes on. The image a machine boots from a disk leaves them out (`BOOT=on`). `cross.fs` still reads their source for that image, to count the names it uses, for the order of the image's headers (`says`, `system.fs`). `mkdisk` puts each file the list names on that disk (`BOOT_SOURCES`, `cmake/default-machine.cmake`), and the machine compiles an application from there when it is picked from the menu (`doc/boot.md`), at any cell size |
| `start.fs` | block 1 of the disk a machine starts from, which the boot loads. It requires the desktop. Every machine has the same one: the reference VM boots the source QEMU boots, so that the two can be compared, and only the driver in the ROM is a machine's own |

`join.fs` does these things:

- It joins two or three instructions into one. `compose.fs` computes the result by stepping them on a machine whose cells hold where each value came from. Before it asks about two instructions it looks in a table of the kinds of instruction that are never one instruction together (`never?`), which `util/joins.c` makes from the machine's step (`folds.fs`). A kind is some bits of an instruction, and the target `never-64` measures which bits spare a boot most.
- It folds numbers, by running the instruction (`folds.fs`).
- It compiles a 0 as `false` and a -1 as `true`, which it joins like any other ALU instruction.
- It applies rules that `util/joins.c` generates from the machine's step (`folds.fs` too). A rule replaces a `dup`, `r@` or `r>`, something pushed and an instruction with what was pushed and one instruction. What was pushed is a number, a variable, a variable with a number added to it, `false`, `true`, or `r@` or `r>`, and those last two have sets of rules of their own. The rule is tried when the instruction arrives, and again when the instruction has joined the one before it. Others replace three or four instructions with two: `0 =` after an instruction, `over 0` before one, and a store after `r@ + r>`. One moves a literal add back from before a `+`. The table of rules is data, in fields of sixteen bits that `i@` reads (`folds-at`).
- It compiles the one instruction that fetches or stores a variable (`var,`).
- It inlines a small word where the inlined code is at most as long as a call to it, and leaves every other call to the kernel's `(compile,)`.

The words that move the return stack are in `join.fs` too. Each is an immediate word that offers its instruction to the instruction before it, and the exit is the same.

The system's source uses words of `cross.fs`, and the nucleus has them too, so that it can compile that source. Each is a header with the name of `cross.fs`'s word, on a word with a different name, because `cross.fs` refuses a word of the program that takes the name of one of its own words. Five files are one text for both compilers: `cross.fs` compiles each for the nucleus, and gforth compiles the same file for `cross.fs` itself (`host-included`), so the two compilers share a single copy.

| File | Words |
|---|---|
| `literals.fs` | `d#`, `h#`, `c#`, `,"`, `char`, `[char]` |
| `conditional.fs` | `[if]`, `[else]`, `[then]` |
| `divide.fs` | `/` and `mod`, which source between `meta` and `target` uses as well |
| `pixels.fs` | `picture[` and its rows, and rows of pixels (`p,`, `prow,`, `lefts,`) |
| `chains.fs` | `chain#`, which chain of the dictionary a name is in. It is a word of the kernel, which `nuc.fs` includes, and `cross.fs` runs it to link each of the image's headers into its chain |

Each compiler implements these in its own way:

| File | Words |
|---|---|
| `placement.fs` | `bulk` and `high`; `meta` and `target`, between which the machine compiles code into the scratch area, the end of the last code page, and frees it when the file has been read; the words that select a page, which in a block continue that page's code from where it ended (`pages`, `nuc.fs`) and typed at the prompt leave the page as it is; `file-room`, which puts a file's code on the page with the most room when the file begins, so that a file's words are together; `code-room`, which every definition goes through, typed or read from a disk, and which moves off a page that is nearly full to the one with the most room; and `code-back`, which gives a page back the code of a definition that an error ended (`attempt`, `tasks.fs`) |
| `macros.fs` | `::`, with `literal` and `s"` as they work in its body |
| `names.fs` | the kernel's words under `cross.fs`'s names, and a word for each macro, flag and constant that `cross.fs` defines with `both::`, `both-flag::` and `both-constant`, generated from that list |

### The system, in `forth/`

`forth/system.fs` includes the system's files and sets where each code page starts. `nuc.fs` includes the list that `SYSTEM` names, or `system.fs` by default. The system has two parts. The first is the minimum that compiles source from a disk and draws: the kernel's page, the page of code that compiles, and the page of code that draws, at every cell size. The second is the applications (`apps.fs`). `forth/picture.fs` is another list: a system with only the picture viewer, which leaves the 16-bit machine enough memory to dither the picture at full size.

| File | What it is |
|---|---|
| `machine.fs` | a device's cells through the ports (`reg.fs`), the clock (`msecs`), and memory above the image (`halloc`, `hwork`, `hgive`; `DESKTOP.md`, Memory) |
| `blocks.fs` | the block interface, built on the kernel's vectors `'blk-read` and `'blk-write`: `block`, `cblock`, `blk-read`, `load` (which reports where an error in a block happened), `thru` and `.(`. When a definition in a block runs off its page of code, `reading` compiles it a second time on another page, and zeroes what it compiled on the page it ran off, so a block's code fills a page almost to its end, where typed source keeps a kilobyte in reserve (`cpr`, `nuc.fs`) |
| `files.fs` | finds what is on the disks by label, and has `header` (described below) |
| `virtio-input.fs` | the driver for virtio keyboards and pointers, which QEMU has, one source for every cell size. Every machine compiles it. `input-init` throws -37 where there is none |
| `display.fs` | the display and all drawing on it: the port, fills, `copy-bits`, fonts and text |
| `mono.fs`, `sans.fs` | one font each |
| `spin.fs` | the disk light's glyphs |
| `keymap.fs` | the keys |
| `icons.fs` | the tools' pictures |
| `region.fs` | regions, and `scroll-rect`. Its top describes the form of a region, and `display.fs` is the only other file that reads that form |
| `console.fs` | the screen as the console alongside the serial line, and `boot`, which the kernel's ROM runs once it has read the system from a disk (`doc/boot.md`) |
| `tiff.fs`, `atkinson.fs` | the TIFF reader and the dither. Both work one row at a time, and the dither produces black and white or sixteen levels |
| `gray.fs` | a picture kept as gray in bit planes, which the 16-level dither makes. It is drawn through a mask that is stored on the disk, also as bit planes (Bayer's, or blue noise; `util/bluenoise.h` makes the masks and describes the layout). The viewer keeps its bitmap and its gray on the disk: it makes each a block at a time and writes it to the disk, and paints the window from the blocks its clip needs (`view.fs`) |
| `mandrill.fs` | the picture by itself |
| `gfx.fs` | rectangles |
| `shapes.fs` | ovals, filled and outlined, lines with a square pen, and polygons, in any port. It says which pixels are in each and how far a shape may reach, and `test/ovals.h` has the oval's definition for the tests |
| `wm.fs` | windows, the pointer, the menu, the status at the right of the bar, and the event loop (`'poll`, `on-event`, `win-front`, `win-back`, `'track`, `'moved`, and `'whole`, for a window that has the whole screen). It has the form of an application's record (`apps`), which the menu lists |
| `tasks.fs` | where each task's part of the two stacks starts, and the one task that compiles (`to-compiler`, `attempt`). The menu gives it an application to compile, and the Forth window a typed line |
| `winplace.fs` | `placed`, which turns an application's table of where its window goes, in percent of the screen, into a position that is on the screen |
| `text.fs` | text stored in cells, one line at a time. A line starts at the start of a cell and ends at an EOL, and its indent and its faces are codes in the line. The file's words insert a line, find a line a cell at a time, and draw a line. The Forth window's text and the Words window's definition are texts of this kind, and the top of the file lists the codes |
| `term.fs`, `edit.fs`, `view.fs`, `calc.fs`, `paint.fs` | the Forth window, the block editor, the picture viewer, the calculator and HexaPaint. The viewer's menu is at the end of `view.fs`, and each of its lines makes the viewer's task redo the picture, either dithered or kept as gray and drawn through a mask |
| `shufflepuck.fs` | the game Shufflepuck Cantina, which has the whole screen. It is on the games' disk and in no list of the system's files |
| `see.fs` | the decompiler and the Words window |
| `desk.fs` | the applications: `app"`, the line that ends an application's source with its title and the word that opens its window; `apps-noted`, which makes a record for each application in the disks' indexes; and `launch`, which compiles the one that is picked and opens its window. Then `windows`, which opens the windows of the applications in the image and runs the event loop; `desktop`, which starts the machine's keyboard and pointer and runs `windows`; and `cold`, which the machine runs when it starts, and which leaves it at its prompt if it has neither device |
| `viewdesk.fs` | `windows` for the `picture.fs` system, which opens only the picture's window |

`files.fs` finds what is on the disks by label. A machine can have several disks, and a block's number selects the disk (`doc/disk.md`). `find-disks` asks each disk for an index when the machine starts, `labelled` returns the blocks of a label from the first disk that has it, and `include` reads a source file that way, printing the file's label, its length in blocks, and a dot as each block starts. The word in `'block-said` is given the label, the block and the number of blocks as each block starts, and the desktop's shows them in the menu bar. `require` reads a file only if it has not been required before: when the file is done it defines a public word of the file's name, which does nothing, and it looks for that word first. `cross.fs` has a `require` that defines the same word, so the machine finds a file that is built into its image. A file requires the files whose words it uses, where those are applications' files. An included file's names are its own: they leave the dictionary when the file has been read, except the names a header gives, which can be found only from then on. Where a disk has blocks reserved for them (its index's entry `own-names`, which `mkdisk --boot-desk` makes), a file's own names are written there as the file ends, and the decompiler uses them to show a word the boot compiled (`see.fs`). The kernel's ROM stores the words of the disk it finds in the vectors, from the driver its machine's build gave it (`nuc.fs`, `main`), and the nucleus and the system reach a disk only through those vectors.

### The kernels, in `baremetal/`

| File | What it is |
|---|---|
| `hexaforth.S`, `hexaforth-fast.S` | the small kernel and the kernel decoded by table, which behave the same |
| `hexaforth-thumb.S` | the kernel for 16-bit cells, in Thumb-2. QEMU runs it on a Cortex-A7, and it is assembled for a Cortex-M3, so the assembler refuses an instruction that a Cortex-M3 lacks. The exception is the one that turns the power off when the machine halts, which makes QEMU exit. The target `run-16` boots it at its console, and `demo-boot-16` boots its desktop |
| `console.c` | types a file at a machine on QEMU over its serial line and compares what it prints with what `vm.c` printed. With `--waits`, `--traps` and `--clock` it makes the checks of the tests of those names |
| `ramfb.S`, `ramfb-thumb.S` | the bridge that shows the display on QEMU, for the AArch64 kernels and for the 16-bit one |
| `difftest_dump.c`, `difftest.c` | `difftest_dump.c` writes the cases that the kernels and the Verilog are run against, and `difftest.c` runs a kernel on them |
| `symbols.h` | finds the addresses of a kernel's own symbols, for the tools that include it |
| `size.c` | a kernel's size, and the size of each part of it from one label to the next |
| `qemu.c` | QEMU as a machine the desktop's checks can run on, of whatever cell size the kernel's image is for. It sends keys and the pointer, dumps the screen and reads the memory |
| `guitest.c` | runs those checks on it |
| `desktime.c` | reports when the desktop is ready and when its picture is finished, purely by watching the machine |
| `block1.fs` | the contents of block 1 of the disk the desktop is given, which is the block the editor opens on |

### The Verilog, in `rtl/`

| File | What it is |
|---|---|
| `hexaforth.v`, `hf_mem.v`, `soc.v` | the CPU, the memory, and the two together with the clock's counter. The test benches are here too |
| `tb.cpp` | the test bench, which also times a piece of work. Its top explains how marks are made and how it serves as a disk |
| `session.fs` | the text typed at the nucleus on the Verilog and on `vm.c`. `test/session_test.c` compares the two outputs |
| `clock.fs` | the text that reads the clock of the whole system (`tb_soc.cpp`) |
| `synth.c` | reports the result of a synthesis |

### The documents, in `doc/`

| File | What it is |
|---|---|
| `desktop.png` | the README's picture of the desktop, which the target `screenshot` makes |
| `hello.fs` | the window `DESKTOP.md` describes, which the target `hello` types at the reference VM |
| `words.md` | every word that has a header, by file, with its stack comment and its description. It is generated (`util/glossary.c`, the target `words`), and ends with the Forth-2012 core words the system lacks |
| `formatting.md` | how Forth source is formatted, from *Thinking Forth*: what is written by hand and what `util/wrap.c` does |
| `boot.md` | how the machine starts from its ROM and a disk, and compiles the system from source on the machine: what is built, what is decided, what is still to be decided, and the order of the work. It is a plan, and its first part is built |
| `disk.md` | block 0, the disk's index: what is on a disk, where, and of what type. Part of the design is built |
| `dictionary.md` | how a name is found, the dictionary's chains, what a search costs and which target reports that, what reads a header, and the changes to the dictionary that are held back: what each is, what it would change, and the room it needs in the ROM |
| `fields.md` | the fields of a cell: how an instruction or a character is fetched from a cell and stored in one, what a boot spends on that and which targets report it, and the ways to spend less, in the order they are worked |
| `code-room.md` | the room for code on the 16-bit machine once it has compiled its applications from its disk, which target prints it, and the changes held back that would give it more: what each is, and what it would change |
| `local-llm-models.md` | running a model served on the same machine as an agent in this tree: the inference server and `omp`, how each is set up, which model finishes a task and how the others did on it, the sampling and reasoning settings for each model, what each server does with a request's fields, and how well a model reads a cell printed with its leading zeros and without them |
| `hardware.md` | the machine as chips: how deep other Forths' stacks are, where a stack can be kept and what each place costs, the pin count, how the CPU divides among several chips, what the parts cost, how a disk drive or a keyboard would reach the machine, and a controller for each device built from the same CPU. It is notes of what was looked up and worked out, with all of it still to be built |
| `why-not-variables.md` | why a word's working values go on the stacks: what went wrong in the drawing library when they were in variables, with the measurements, how each case was written without them, and how to test for it |
| `superoptimizations.md` | each way the machine's work has been made shorter or faster, by hand or by the tools: where it is used, what it replaced, why in the machine's terms, and the commit that measured it. It also has what the search for shorter sequences (`bench/shorter.c`) has found: each loop turn before and after, with the stacks |

## Writing a program for the cross-compiler

```forth
meta
    4 org
target

header double : double d# 2 * ;
header main : main d# 21 double drop halt ;
header quit : quit halt ;
```

- `meta` and `target` switch between the host and the program.
- `header name` before a definition gives it a dictionary header.
- `main` and `quit` must be defined, because the image starts with them: `cross.fs` compiles the image's first two instructions, which run `main` and then `quit`, and `4 org` starts the program's code after them, at byte 4.
- A number in a definition is written `d# 123` or `h# ff`.
- `emit` sends a character to the console, which is how a program like this one shows its result.
- An instruction written by its fields goes between `meta` and `target`, with the input first and `alu` last (`MODEL.md`, Instructions).
- The peephole joins what it can, and computes arithmetic on known numbers, so the image may have fewer instructions than were written.

`cd forth && gforth ./cross.fs ./basewords.fs ./yourprogram.fs` writes `build/yourprogram.hex`, for the machine with 64-bit cells. `build/cmake/hexaforth build/yourprogram.hex` runs it, and `build/cmake/disasm_hex build/yourprogram.hex` shows its code, one word at a time and one instruction to a line. Each of the two is one program, which runs as the machine the image is for. With words named after the image, `disasm_hex` shows only those words, and with two addresses (`0 0x20`) it shows only the words with code between them: `build/cmake/disasm_hex build/16/nuc.hex apixels` shows one word of the nucleus. `less -R` keeps the colour, and `--no-color` turns it off.

## Adding to the machine

To name an instruction the machine already has, add a line to `FORTH_OPS` in `vm_opcodes.h`, and to name a field, add a line to `INS_FIELDS`. Then rebuild `basewords-fs-gen` and run it, and the Forth has the name. A change to what the machine does is a change to `MODEL.md`, `vm.c`, the kernels and the Verilog together.
