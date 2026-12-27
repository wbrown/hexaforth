# Fields of a cell

What a field is, how the kernel fetches and stores one, what a boot spends on that, which targets report it, and the ways to spend less, in the order they are worked. Measured figures are printed by the targets this file names, and the commit that makes a change records what the change saved.

## A field

A field is a part of a cell: an instruction, which is sixteen bits, or a character, which is eight.

- On the 16-bit machine an instruction is a cell, and `i@` is `@`. Only a character is a field there.
- On a machine with wider cells, two or four instructions share a cell, and four or eight characters do.
- An instruction's address is its number. A character of the text the interpreter reads has a byte address, and any other is found by its cell and how many bits from there it is (`char@`; `MODEL.md`).
- Two tables are sixteen-bit fields packed into cells, to save memory (`w,`): the rules of the nucleus's peephole (`forth/folds.fs`), which `i@` reads, and the decompiler's table (`forth/fused.fs`), which `ffield` reads.

## How one is fetched and stored

`nuc.fs` has one code for a field that is found by a byte address. It takes that address and a mask:

| Word | What it is |
|---|---|
| `c@` | `h# ff`, and runs on into `field@` |
| `field@ ( c-addr mask -- x )` | finds the cell and the byte's place in it, fetches the cell, and runs on into `(field)` |
| `(field)` | shifts the cell down to the field and masks it |
| `c!`, `w!`, `i!` | the same way, through `field!`, which fetches the cell, puts the field in it and stores the cell. `i!` is `2*`, which makes the instruction's number a byte address, and runs on into `w!` |

That is the least code, and the kernel favours size. `disasm_hex build/32/nuc.hex "c@" "field@" "(field)"` shows the instructions. `char@` has its own code, because it is given the cell and the bits.

The fetch of an instruction has code of its own too, because the compiler fetches instructions more than it does anything else with a field. `i@` fetches the cell the instruction is in (`(i>)`), shifts the instruction up to the top of the cell, and shifts it down again. The count of the shift up is the inverse of the instruction's number, times sixteen: a shift takes the low six bits of its count (`MODEL.md`), so on the 64-bit machine that is the right count as it stands, and the 32-bit machine keeps one bit of the number first.

## What a boot spends on fields, and which targets report it

| Target or command | What it reports |
|---|---|
| `compiling-32`, and the same target for each other machine | what a boot from the disk costs, each word with everything it calls. `i@`, `c@` and `field@` each have a line. A word that runs on into another (`;into`) is charged for it, so the cost of a fetch reaches the word that asked for it |
| `disasm_hex build/32/boot/nuc.hex NAME --counts build/32/compiling/work` | how often each instruction of a word ran in that boot, and so how often the word called `i@` or `c@` |

What they showed when this was written:

- On the wide machines the fetches of instructions cost more than the fetches of characters, and together they are the largest single cost of a boot. The wide machines' boots are longer than the 16-bit machine's by about that much, though all three compile the same source.
- Most of the instruction fetches are one word reading a table. `makes` (`join.fs`) searches the list of the instructions that compute a number, a field at a time, for every instruction that is compiled. `tidy`, `number-at` and `wants` reach it too.
- The other instruction fetches are the compiler reading code: a word that is put in line (`lays`, `small`), the instructions set aside while a word is tried (`keep`, `fits`), the instruction before the one being compiled (`plain?`, `pushed`), and the rule sets (`set-of`, `crossed`).
- The character fetches are a name made into its key (`>key`), the end of a name looked for (`stepped`), and the blanks at the two ends of a run that is scanned by the cell (`-blanks`).
- On the 16-bit machine only the characters cost.

## The ways to spend less

None of these changes the machine. They are in the order of what the counts say each is worth.

1. **A table the compiler reads in its inner loop is read by the cell.** Packing a table into fields saves memory, and costs a fetch of a field at every probe. That is right for a table that is large and read rarely, as the decompiler's is. The list `makes` searches is short and is read for every instruction compiled, so it is laid a cell to an entry. `joins.c` also gives `makes` a mask and a value to test before it searches, as it gives the rules.
2. **A cell is fetched once and all of it used, where fields are read in order.** A cell holds two or four instructions and four or eight characters. `>key` and `stepped` take a name's characters one fetch each, and `lays` and `small` do the same with a word's instructions, as `keep` and `fits` did with the instructions they set aside. One fetch, and a shift for each field, does that work, and where fields are only moved the cell is moved whole. Blanks are already scanned this way (`spaced`, `nuc.fs`).
3. **What was just compiled is kept, in place of being read back.** The compiler looks at the last one or two instructions it laid, for each new one. `code,` can leave them in cells.
4. **The fetch of one field is made shorter.** A fetch of an instruction that skips the byte address and the general mask is about a third shorter. It costs room in the kernel's ROM, which is the scarcest thing the system has (`examine-virt`), so it comes last.

Whether the machine's existing fields give a fetch and a shift in one instruction has yet to be run on `vm.c`.

## What has been done

The commit that made each change records what it saved.

- **The list `makes` searches is a cell to an entry** (the first way). `joins.c` lays it apart from the rules, as `numbers-table` in `folds.fs`, and `numbers-at` (`join.fs`) holds where it is. The rule sets stay packed: a set is read only when the instruction before the one being compiled could have one.
- **The list is searched only for an instruction that could be in it** (the first way). `joins.c` works out the bits every instruction of the list has, and `folds.fs` puts them in two cells of `join.fs` as a mask and a value (`of-number`). `makes` tests an instruction against them first, and most instructions go no further. An instruction that has those bits and is absent from the list is still searched for through all of it, as `dup`, `over` and `swap` are.
- **The table of a character's code is a cell to an entry** (the first way again). `>key` reads `kcode` (`nuc.fs`) once for every character of a name it packs, which was a second fetch of a field for each character. `codes-of-chars,` (`cross.fs`) lays it, between `high` and `unhigh`: above the display on the 16-bit machine and in the bulk on the 32-bit. The 64-bit machine has neither place, so there the table is among the variables and takes their room: `memory-table-64` prints what is left.
- **The instructions set aside while a word is tried are moved as cells** (the second way). `keep` and `fits` (`join.fs`) copied the eight instructions before the code pointer one at a time, an `i@` and an `i!` each, and most trials end with them copied back. They now move the cells those instructions are in with `cells-move`. `(i>)` (`cross.fs`) is the cell an instruction is in.
- **Code is made zero a cell at a time** (the second way). `uncoded` (`placement.fs`) stored a zero into every instruction of the scratch when a file had been read. It now fills the whole cells, and stores into the instructions before the first whole cell and after the last. A check types ranges that begin and end at each place in a cell (`test/prompt_test.c`).
- **An instruction is fetched by code of its own** (the fourth way). `i@` (`nuc.fs`) no longer goes by way of a byte address, `field@` and `(field)`. It is longer in the ROM of each machine with wider cells, and `examine-virt` prints what room that leaves. A check stores eight instructions and fetches each back (`test/prompt_test.c`). `i!` still goes through `field!`.
- **`costs` charges a word that runs on into another for that word.** Before, the cost of `field@` and `(field)` reached no caller, and a boot's phases on the wide machines added up to much less than the boot.
