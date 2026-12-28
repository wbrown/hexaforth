# Why using variables is the wrong way to do it

A word keeps its working values on the stacks. A value that one word leaves for the next to pick up goes on a stack too. This document says why, with what happened when the drawing library was written the other way.

The figures here are a record of runs made on 2026-12-28, on the branch `hexaforth-drawing`. They are evidence for that day's code and are not kept in step with later code.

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

An oval is worked out a row at a time, and a word given by the caller runs on each row (`oval-rows`, `shapes.fs`). With 16-bit cells, a large oval's sums take two cells each. The first version kept every value in variables, on all three machines. The second had them on the stacks, except for a large oval on 16 bits, which still used eight fixed cells:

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

### Ovals got slower, and that is the price of being right

Filling one oval, in cycles on the 16-bit Verilog CPU with one-cycle memory:

| Box | Variables only | Stacks, with eight shared cells for large ovals | Stacks only |
|---|---|---|---|
| 16 x 16 | 3,630 | 3,930 | 3,920 |
| 35 x 15 | 5,590 | 6,110 | 6,420 |
| 121 x 77 | 23,300 | 25,100 | 27,500 |
| 239 x 151 | 47,900 | 51,300 | 56,200 |
| 501 x 331 | 121,600 | 128,600 | 139,600 |

At 239 x 151 the version on the stacks takes 17% more cycles than the one with variables on 16 bits, 9% more on 32 bits and 11% more on 64 bits. The variables were the faster way to do it, and the oval they gave could be wrong. The speed is not a reason to go back.

The first version on the stacks took 60,900 cycles for that oval. It called `2over` before each two-cell sum, and `2over` ends with a swap that an addition does not need. Without the swap it takes 56,200. When code on the stacks is slow, look at how the values are arranged before thinking of a variable.

## The excuses, and what was true

| What was said | What was true |
|---|---|
| There are too many values for the stacks. | A large oval on 16 bits needs thirteen cells. They fit on the two stacks. On 32 and 64 bits most of the variables were running sums that saved a multiply, which is one instruction here, so they were not needed at all. |
| It is harder to write. | It had not been tried. |
| The cells are saved if the word is called again while it runs. | That covers a nested call and not two tasks. |
| Nothing pauses there, so it cannot go wrong today. | That depends on every word that is run in between, now and later, and nothing checks it. |
| The values will belong to the task. | A block of memory for each task is still variables. The stacks already belong to the task. |
| It is only a scratch script. | The same habit was in the library. |

## How to do it

- **Ask which values are needed at all.** Many variables hold something that one instruction can work out again, or that is already part of the port.
- **Run a word on each item.** `oval-rows` takes a word and runs it on each row, with nothing of its own on the data stack while that word runs. The caller's values stay under each row's length, so neither side needs a variable. The alternative, a word that starts an oval and another that gives the next row, forces the oval to be kept somewhere between the two calls.
- **Split the work into passes that need fewer values.** The aligned copy needed eight values for a row with two ends and a middle. One pass needs six.
- **Go down a column instead of across a row** when that leaves less to carry. The narrow rectangle's three variables (two masks and a count) went away this way (`narrow-rect`, `display.fs`).
- **Give values that are stepped together the same shape.** In an oval, a row and a step inwards are each "add d to the total, and dd to d", so one word does both (`added`, `shapes.fs`).
- **Keep what a loop does not change on the return stack,** where it is an input of the ALU.

## What a variable is for

State that many words read and that outlives any one of them: the port in use, the front window, the head of the dictionary. A variable is wrong when it holds a value on its way from one word to the next.

## What is still in variables

`copy-bits` and `draw-chars` each keep a record of the copy or the text being drawn. They save it if they are called again while running. That covers one inside another, and it does not cover a task that pauses partway through. Nothing inside them pauses, which is the same thing that was said of the ovals.

## How to test for it

- **Use two tasks.** Start one that uses the word again and again and pauses inside it, and use the word at the prompt with the same pause. Compare both results with the word run by itself.
- **Run it on every machine.** The version with eight shared cells failed on the 16-bit machine alone.
- **See the test fail first.** The test with two tasks was run on the version with shared cells before that version was changed. The tests of the copies were run on a build with the passes in the wrong order on purpose, and failed on all three machines.
- **Search the diff for new cells** before calling the work done: every `create` and `variable` it adds. Eight of them were found that way after the work had been reported without them.
