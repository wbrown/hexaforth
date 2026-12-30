# Why using variables is the wrong way to do it

A word keeps its working values on the stacks. A value that one word leaves for the next to pick up goes on a stack too. This document says why, with what happened when the drawing library was written the other way.

The figures here are a record of runs made on 2026-12-28 and 2026-12-29, on the branch `hexaforth-drawing`. They are evidence for those days' code and are not kept in step with later code.

## The reason: the stacks belong to a task, and a variable belongs to everyone

The system runs several tasks. Each has its own part of the data stack and of the return stack (`tasks.fs`), and `pause` switches from one to the next. A variable is one cell of memory, and every task sees the same one.

So a word that is partway through its work when `pause` runs is safe if its values are on the stacks. If they are in variables, this can happen:

1. Task A starts an oval. Its running sums go into the variables.
2. Task A pauses between two rows.
3. Task B starts an oval of its own, with the same word. Its sums go into the same variables.
4. Task B pauses. Task A takes its next row from task B's sums.

Nothing stops and nothing is reported. The result is wrong only when two tasks meet at that point, so the fault comes and goes, and it shows up somewhere other than where it was made.

## The evidence

### An oval came out wrong, and the whole test suite passed

An oval is worked out a row at a time (`oval-row`, `shapes.fs`). With 16-bit cells, a large oval's sums were then kept in two cells each. The first version kept every value in variables, on all three machines. The second had them on the stacks, except for a large oval on 16 bits, which still used eight fixed cells:

```forth
: oval2-row ( k less -- k' less' ) \ to the next row out
    ove @ oveh @ d+
    ove @ oveh @ ovee @ oveeh @ d+ oveh ! ove !
    ...
```

It saved those cells when an oval was started inside another, and put them back afterwards. A comment said that the word run on each row must not pause. The full `check` passed on it, with the desktop on QEMU.

Then a test was written with two tasks, each taking the rows of an oval and pausing at every row (`test/prompt_test.c`):

| Machine | Where the values were | Result |
|---|---|---|
| 16-bit | eight shared cells | **failed**: two of the three results were wrong |
| 32-bit | the stacks | passed |
| 64-bit | the stacks | passed |

With the 16-bit values moved to the stacks, and nothing else about the test changed, all three pass.

This shows three things:

- **Saving the cells for a nested call is not enough.** It works when the inner oval finishes before the outer one goes on. Two tasks take turns, and neither finishes first.
- **A comment does not enforce anything.** Code that pauses there works on 32 and 64 bits and breaks on 16.
- **Passing tests said nothing about it.** They drew ovals one after another, and one inside another. None had two tasks.

### Copies got faster without them

An aligned copy moves whole cells, with a mask for the pixels at each end of a row. The version with variables worked out the masks and the row lengths once, stored them in five cells, and fetched them again for every row. The version on the stacks makes three passes down the rows, one for each end and one for the whole cells, and holds what each pass needs on the stacks.

`bench-draw`, the scrolls, in cycles on the Verilog CPU:

| Machine | Memory | `main` | With variables | On the stacks | Change from variables |
|---|---|---|---|---|---|
| 16-bit | one cycle | 2,704,760 | 2,086,400 | 2,028,290 | -2.8% |
| 32-bit | one cycle | 2,065,594 | 1,476,934 | 1,418,824 | -3.9% |
| 64-bit | one cycle | 1,681,794 | 1,091,064 | 1,032,954 | -5.3% |
| 16-bit | two cycles | 3,505,184 | 2,677,304 | 2,614,724 | -2.3% |
| 32-bit | two cycles | 2,683,251 | 1,891,251 | 1,828,671 | -3.3% |
| 64-bit | two cycles | 2,193,254 | 1,397,504 | 1,334,924 | -4.5% |

The saving is the same number on all three machines: 23,760 fewer instructions and 34,800 fewer cells read. A read of memory takes more than one cycle, and the stacks are not in memory.

The two versions also go through the rows in a different way, so the table compares two designs. Taking the variables away is what led to the second one.

### A loop that fetched the same value on every turn cost a tenth of the work

When a port got a bitmap of its own, the distance from one row to the next stopped being a constant and became a field of the port. The port is state that many words read, so it belongs in memory. The loops then fetched that field again for every row they drew:

```forth
begin  2dup or!  port-stride @ +  r@ over =  until
```

Raising the calculator, in cycles (the instructions that ran, each at the CPU's cost for it):

| Machine | `main`, a constant | Fetched on every row | Fetched once, then on the return stack |
|---|---|---|---|
| 16-bit | 350,370 | 389,781 (+11.2%) | 338,843 (-3.3%) |
| 64-bit | 292,491 | 324,759 (+11.0%) | 285,987 (-2.2%) |

The last version also does four rows for each test of the end, so it changes two things. The return stack is an input of the ALU: the cell and the step to the next row are two instructions, where the fetched version took three and a read of memory.

Text had the same fault in its loops. On the Verilog CPU with 16-bit cells and one-cycle memory, drawing text took 1.5% more cycles than on `main` with the fetch in the loop, and 0.4% more with the value on the return stack.

Fetching from a variable is right once, before the loop.

### The oval on the stacks carried values it did not need

Filling one oval, in cycles on the 16-bit Verilog CPU with one-cycle memory. The first three columns of figures are runs of 2026-12-28. The last is from `bench-shapes` on 2026-12-29, which draws three of these boxes, each many times in a loop:

| Box | Variables only | Stacks, with eight shared cells for large ovals | Thirteen cells on the stacks | Eight cells on the stacks |
|---|---|---|---|---|
| 16 x 16 | 3,630 | 3,930 | 3,920 | 3,830 |
| 35 x 15 | 5,590 | 6,110 | 6,420 | |
| 121 x 77 | 23,300 | 25,100 | 27,500 | 19,050 |
| 239 x 151 | 47,900 | 51,300 | 56,200 | |
| 501 x 331 | 121,600 | 128,600 | 139,600 | 108,500 |

At 239 x 151 the first version on the stacks took 17% more cycles than the one with variables, and this document called that the price of being right. It was the price of thirteen cells. A sum did not fit a cell of 16 bits, so each of the oval's five sums was kept in two, and the step from one row to the next moved all of them from one stack to the other and back.

The sums never needed two cells each. An oval's shape depends only on the ratio of its sides, and a sum can be kept as a count of the height squared and a remainder below it, each in one cell (`oval-step`, `shapes.fs`). That makes three pairs and the row's two numbers, which is eight cells, and the step calls nothing. A box over `EXACT-MOST` high carries a ninth, the lower term of the ratio its rows are worked from, and a row of such a box may be a pixel out at each end (`DESKTOP.md`). The oval of 501 x 331 is one of those. The new form is faster than the variables on the two larger ovals. On the smallest, whose start is most of its work, it is 5.5% slower.

The version with thirteen cells had already been made faster by arranging them better: it called `2over` before each two-cell sum, `2over` ends with a swap that an addition does not need, and without the swap the oval of 239 x 151 went from 60,900 cycles to 56,200. That was work on the wrong question. When code on the stacks is slow, ask first which of its values it needs.

### A table of a shape's rows was a variable with a row number

A line and a polygon were then drawn in two loops. The first worked out an x for every row of the shape and stored it in memory taken for the purpose (`hwork`). The second fetched each x back and drew the row. Nothing was ever looked up in the table: each x was read once or twice, in the order it was written, by the next loop.

That is a value one word stores for the next to fetch, with a row number. It brought what memory brings:

- **It had to be taken, and there might be none.** A shape many times the port's height asked for a cell for each of its rows, seen or not, and threw -8.
- **It had a size, so it had to be clipped.** The clipping was taken out to make room for other code, and putting it back meant carrying a dozen values through one word.
- **It had to be given back,** which holds only while nothing pauses with it taken.
- **Every row was handled twice.** On the 16-bit machine, storing an x took 23 instructions a row and fetching a row's two ends took 30, beside 141 for the word that draws the row (`shapes-costs-16`).

A row's ends now go to the word that draws the row as they are found. An oval and a line each find both ends in one walk. A polygon's ends come from two sides, and each side is a record that `fill-poly` takes for the call (What is still in memory, below).

## The excuses, and what was true

| What was said | What was true |
|---|---|
| There are too many values for the stacks. | A large oval on 16 bits was given thirteen cells, which fit on the two stacks, and it needs eight. On 32 and 64 bits most of the variables were running sums that saved a multiply, which is one instruction here, so they were not needed at all. |
| It is harder to write. | It had not been tried. |
| The cells are saved if the word is called again while it runs. | That covers a nested call and not two tasks. |
| Nothing pauses there, so it cannot go wrong today. | That depends on every word that is run in between, now and later, and nothing checks it. |
| The values will belong to the task. | A block of memory for each task is still variables. The stacks already belong to the task. |
| It is only a scratch script. | The same habit was in the library. |

## How to do it

- **Ask which values are needed at all, before anything else.** Many variables hold something that one instruction can work out again, or that is already part of the port. A word that seems to need ten values usually needs fewer in another form: the 16-bit oval's thirteen cells became eight when each sum was kept as a count and a remainder.
- **Leave what is carried under what is used.** `oval-row` goes from one row of an oval to the next. The row's two numbers are the top two cells, and the oval's sums stay under them from call to call, so the caller works on the top of the stack between rows, and neither side needs a variable or a word passed in.
- **Split the work into passes that need fewer values.** The aligned copy needed eight values for a row with two ends and a middle. One pass needs six.
- **Go down a column instead of across a row** when that leaves less to carry. The narrow rectangle's three variables (two masks and a count) went away this way (`narrow-rect`, `display.fs`).
- **Give values that are stepped together the same shape.** In the 16-bit oval each sum is a pair, a remainder and a count, and a row adds one pair to the next and that one to the third, each with the same carry (`oval-step`, `shapes.fs`).
- **Keep what a loop does not change on the return stack,** where it is an input of the ALU.

## What a variable is for

State that many words read and that outlives any one of them: the port in use, the front window, the head of the dictionary. A variable is wrong when it holds a value on its way from one word to the next.

## What is still in memory

`copy-bits` and `draw-chars` each keep a record of the copy or the text being drawn. They save it if they are called again while running. That covers one inside another, and it does not cover a task that pauses partway through. Nothing inside them pauses, which is the same thing that was said of the ovals.

`fill-poly` keeps its two sides in memory that it takes for the call and gives back (`halloc`, `hgive`): a record for each side, the same size whatever the polygon's height. Only the last piece taken can be given back, so this too holds only while nothing inside it pauses.

That nothing pauses is now tested. The tests `drawing-never-pauses-64`, and the same for each other machine, fail if a word of the drawing files reaches `pause`, by its own calls or by those of the words it goes to.

## How to test for it

- **Use two tasks.** Start one that uses the word again and again and pauses inside it, and use the word at the prompt with the same pause. Compare both results with the word run by itself.
- **Run it on every machine.** The version with eight shared cells failed on the 16-bit machine alone.
- **See the test fail first.** The test with two tasks was run on the version with shared cells before that version was changed. The tests of the copies were run on a build with the passes in the wrong order on purpose, and failed on all three machines.
- **Search the diff for new cells** before calling the work done, and report every `create` and `variable` it adds. Eight were on the branch when the work was reported as finished: five came with the aligned copies, where one word stored them and the next read them back, and three with a word that nothing called and no test covered. The report did not say that they had been added. A later list of what was left with this fault named the ovals and the narrow rectangles and none of the eight, though two of them were known to be there when it was written. They came out when they were asked about, and the scrolls then took fewer cycles (Copies got faster without them, above).
