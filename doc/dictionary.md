# The dictionary

How a name is found, what a search costs, which targets report the cost, what has been done about it, and what is still to do. The dictionary is several chains, and this file describes them. For each change that was held back, it describes the change, what it would save, and everything it would affect. Measured figures are printed by the targets this file names, and the commit that made a change records what the change saved.

## A header

A header is a run of cells:

| Cells | What they hold |
|---|---|
| the first | a link to the header that a search examines next, or 0 at the end of the chain |
| the second | the word's execution token, with the top bit set if the word is immediate |
| the rest | the name, which is five-bit codes packed into cells, with the top bit of its last cell set (`cross.fs` lists the codes) |

The dictionary is several chains of headers (`DICT_CHAINS`, `vm_constants.h`). `forth` is the first cells of the data, one cell for each chain, and each holds the first header of its chain, or 0. A name is in the chain that the first cell of its packed name selects: its first two codes, one xor the other (`chain#`, `chains.fs`). `chain` (`nuc.fs`) gives the cell of a name's chain, and `its-chain` the cell of a header's.

- A header created on the machine is written at the address `hdp` holds (`mkheader`, `nuc.fs`) and linked to the first header of its name's chain. It becomes that chain's first header when its definition ends (`attach`, which `;` runs), so a word becomes findable only when its definition ends, and a search finds the newest definition of a name.
- While a file is read from a disk, its own names are written in memory taken from the heap, and they leave their chains when the file is done. The names a `header` gives stay, and are linked into their chains at that point (`files.fs`).
- `cross.fs` links the image's headers of each chain in order of how often the system's source uses each name, most used first (`headers-ordered`). It counts every word of the source it reads, and where the image is built without the applications, it counts the words of their source too (`says`, `system.fs`). Headers with the same name keep their order. `cross.fs` chooses a header's chain with the same `chain#` the machine runs: gforth compiles `chains.fs` for it.

A link can therefore point forward in memory as well as back, and a chain's order is the order a search follows, which differs from the order its words were defined in. `words` and the Words window list the dictionary a chain after a chain, each chain in that order.

## The search

`sfind` (`nuc.fs`) packs the name it is given the way a header's name is packed (`>key`). Then it follows the links of the name's chain, comparing the first cell of each header's name with the first cell of the packed name, and where the two are equal it compares the remaining cells (`same-cells?`). This is the code it runs for each header it passes, one instruction to a line, as `disasm_hex build/16/nuc.hex sfind` shows it, with labels in place of the addresses. The code for a header whose first cell matches is between `0jump M` and `M`:

```
L:  dup              is this the end?
    0jump END
    dup @ >r         the link, saved
    2 +              on to the name
    2dup @ =         its first cell against the key's
    0jump M          not this one
M:  r> nip           the link, in place of the name's address
    jump L
```

The compare is one instruction, and the rest comes from the header's layout. Two instructions test for the end. Three save the link and bring it back, because the link is two cells before the cell that is compared, and on this machine adding a number takes one instruction and subtracting a number takes three, so the short way back from the name to the link is to have saved it.

A number written with `d#`, `h#` or `c#` skips the lookup and goes to `numbered` (`nuc.fs`, `literals.fs`). A bare number is looked up first, as any word is, and passes every header of its chain before it is tried as a number.

## What reads a header

A change to the dictionary changes the code listed here, which is all the code that knows the layout of a header or that the dictionary is chains.

Code that follows the links, to the end or to a given header:

| Where | Code |
|---|---|
| `nuc.fs` | `sfind`, which follows one chain, and `words`, which follows each |
| `see.fs` | `each-chain`, which runs a word along each chain, and the words it runs: `xt-in`, `lit-in`, `count-in`, `nth-in`, `index-in`. `next-hdr` gives the header listed after a header, and `last-made` the header created last. The decompiler uses them to name a word, and the Words window uses them to list the words |
| `files.fs` | `own-out`, which removes a file's own names from one chain, and `own-done`, which runs it for each |
| the C | `first_header` and `read_header` (`vm_opcodes.c`), which list every header a chain after a chain, and the code that starts from them: `main.c`, `test/main.c`, `util/words.h`, `util/reach.h`, `util/disasm_hex.c`, `bench/finds.c`, `test/deskcheck.c`. `chain_header` gives a chain's first header and `header_chain` the chain a header is in |

Code that links a header in:

| Where | Code |
|---|---|
| `nuc.fs` | `mkheader`, `attach` |
| `files.fs` | `name-stays`, `stays-in` |
| `cross.fs` | `(header)`, `headers-ordered`, and the code that sets `forth` and `hdp0` |

Code that knows where a header's link, token and name are:

| Where | Code |
|---|---|
| `nuc.fs` | `sfind`, `samename?`, `mkheader`, `words`, `its-chain`, and `immediate` (`timmediate`) |
| `blocks.fs` | `begins?`, which tests whether the last header created is the first of its chain |
| `files.fs` | `name-cells`, `rec-key`, `own-rec`, `keep-run` |
| `see.fs` | `hxt`, and the code that shows a header's name |
| `cross.fs` | the code that writes a header, and the tables of names |
| the C | `read_header` and `header_end`, which are the only C that knows a header is two cells followed by the name |

## What a search costs, and which targets report it

| Target or command | What it reports |
|---|---|
| `compiling-16`, and the same target for each other machine | what it costs a machine to boot and compile its applications from its disk. It charges each word with everything it calls, and lists the loops |
| `finding-16`, and the same target for each other machine (`bench/finds.c`) | how often a name is looked up, and how many headers are examined, by what was found; how many headers the best order of each chain's image headers would examine; for each chain, the image's headers in it, the searches that followed it and the headers they examined, beside what each chain would have if they were spread evenly; and each name, with the headers examined for it |
| `disasm_hex build/16/boot/nuc.hex sfind --counts build/16/compiling/work` | how many times each instruction of the loop ran |

Three changes were made, and the commit that made each records what it saved. In 6e3253d the image's headers were linked by use, and a number after `d#` skipped the lookup. Before those two, the search was most of the cost of a boot's compiling, and after them it was still the largest single cost. Then the dictionary became chains. Since then:

- `sfind` is a small part of a boot's compiling. The peephole (`kept,`) and reading the source's text (`parse-name`) are the largest costs, and both are independent of the dictionary.
- Most of the headers a search passes are still headers created on the machine after the image was built: a file's own names, and the names that stay. A search for a word of the image passes those of its chain first.
- The order of each chain's image headers is close to the best order for that work. `finding-16` prints both.
- The names that most often miss are bare numbers, `0` and `1` first. Each passes every header of its chain.

## The chains

- **How many.** `DICT_CHAINS` (`vm_constants.h`) is the one place the number is written. `cross.fs` reads it from the machine's definition (`dict-chains`), and the Forth has it as `CHAINS`. It is a power of two, because a chain is chosen by masking. Each chain costs one cell among the variables.
- **Which chain.** The first cell of a packed name has the name's first code in its lowest five bits. Chosen by those bits alone, names fall unevenly, because a few letters begin most names. `chain#` mixes in the second code (`dup 5 rshift xor`), which spreads them nearly evenly, and a third code or a multiply was measured to improve that only slightly. `finding-16` prints how the searches of a boot fall among the chains. Choosing a chain takes a few instructions, once for a search and once for a header that is created, because the name is packed before either.
- **A file's own names.** `own-done` takes a file's own names out of every chain when the file is done. The headers linked since the file began are the first of each chain, and are the ones laid at or after the cell where the dictionary's own headers ended when the file began (`dict-end`). Of those, the file's own are the ones laid at or after the cell where its own names begin, and the rest are names that stay. `own-names` keeps both cells among the five a file being read has on the return stack, so the chains take no more of a task's part of that stack (`doc/hardware.md` has what a deeper stack costs). `memory-map-16`, and the same target for each other machine, prints the highest cell of that stack a boot uses, what the stack held then, word by word, and how many files were being read.
- **The decompiler.** With the names from the disk in memory, `see.fs` looks along a chain only as far as the headers created since the image, which are the first of each chain and the ones laid at or after `hdp0`, the cell where the image's headers end.
- **The Words window.** It lists the chains one after another. A word created since the window last came to the front is somewhere in that list, so the list goes to the word created last when the window comes to the front, with that word at its top (`wnewest`). The header created last is the one at the highest address among the chains' first headers (`last-made`).
- **The tools.** `first_header` and `read_header` list every header, a chain after a chain, which is the Words window's order, and `disasm_hex --headers` prints each header with its chain's number.

## Changes held back

Two changes to the loop have been held back. They were one step when they were first proposed. Both exist only on paper: the loops below are written from instructions the present loop already has, and the saving given for each is a count of those instructions, which a measurement has yet to confirm.

### A last header that always matches

Every chain ends in the same header, whose first name cell is set to the key's first cell before each search. The compare is then true at that header at the latest, which replaces the loop's test for the end, and a match at that header means the search missed. With the header's present layout, and the branch at the bottom of the loop:

```
M:  r> nip           the link, in place of the name's address
C:  dup @ >r         the link, saved            (the loop is entered here)
    2 +              on to the name
    2dup @ =         its first cell against the key's
    0jump M          not this one
```

It saves three of the eight instructions the search spends on each header it passes, and it changes three things:

- `sfind`.
- Where a chain ends. `cross.fs` writes that last header, and it must be in memory that can be stored to.
- All the code that follows the links to the end, which must stop one header sooner.

The layout of a header and the code that reads its fields stay as they are.

### The link in the cell after the first name cell

Links point at a header's first name cell, and the link is the cell after it. From the cell that is compared, the next header is then one add and one fetch away:

```
N:  1 +              the cell after the first name cell
    @                the link: the next header's first name cell
C:  2dup @ =         its first cell against the key's   (entered here)
    0jump N          not this one
```

With a last header that always matches as well, the loop is four instructions where it is eight now.

The link then sits between the first cell of a name and the rest of the name, so either a name is in two parts, or its first cell is stored twice, which costs one more cell for every header. Either way, this changes all the code that knows where a header's link, token and name are, as well as everything the first change changes. Compared with the first change alone, it saves one more instruction of the five.

### Taken together

With the chains in place, the two changes to the loop save little, because the loop they shorten runs that many times less often. The first change gives most of what the two give together, for a much smaller change.

## The room in the ROM

Both change `sfind`, which is in the kernel's ROM with `mkheader`, `attach`, `chain` and `its-chain`, and a kernel must fit its ROM on every machine: `cross.fs` refuses to build an image whose kernel ends outside its ROM (`rom-ends`).

The reference machines' ROMs have room. QEMU's has the least, because its ROM includes the driver for a virtio disk (`virt-disk.fs`, `virtio-disk.fs`), which is longer than the reference machines' driver (`port-disk.fs`). `examine-16`, and the same target for each other reference machine, prints the length of the kernel, the room left in its ROM, and each file's words and code. `examine-virt` prints the same for QEMU's image.

A last header that always matches takes two instructions out of the loop, and adds the store of the key and the test for that header, so by a count from the source the kernel stays about the same length.

The room the chains needed was made by making what is in QEMU's ROM shorter, twice, before they were written. The first time used what the search for shorter sequences finds in the ROM's runs (`shorter-virt`). The second time was by reading the ROM beside its source, which finds what is beyond the search: a word that ends by running another, a word that is another word's instructions, and a header that a newer header hides. `doc/superoptimizations.md` describes each, and every word that was in the ROM and is still called is still there. `CLAUDE.md` (Making the kernel smaller) describes how room is made, and three ways are still to be examined for a change that needs more:

1. A word that is needed only after the image is read can leave the ROM. It goes in the upper half of the kernel's page, where the end of `nuc.fs` has the words that are there now. `kernel_test`, run with `typed` after the image and its names, lists the kernel words with a header that are reached only by typing them.
2. A dead case of a word, and a path that is dead at one cell size, stay in the ROM until the source leaves them out.
3. The driver is part of the ROM as much as the nucleus is, and the driver is what fills this ROM.

A word is on the kernel's page so that every page can call it in one instruction, for code the machine compiles later as well as for the image, so a word that only later code calls still belongs on that page.

## To be decided

- Whether either change to the loop is made.
- Whether a bare number goes on being looked up first.
