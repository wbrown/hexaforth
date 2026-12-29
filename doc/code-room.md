# Room for code on the 16-bit machine

A machine that boots from its disk compiles its applications into the room the boot image leaves on its code pages. On the 16-bit machine those pages are nearly full once every application is compiled, and the oval's walk for 16-bit cells (`shapes.fs`) is longer than the routine it replaced. `memory-table-16` prints what each page has left.

## Changes held back

Five changes would give that machine room. None of them is made. The first is measured. For the other four, what each would save is the length of the words it would take out, which `examine-16` prints, and no change has been built to confirm it.

### 1. A smaller scratch

The machine compiles the code between `meta` and `target` in the scratch, which is the end of the last code page (`placement.fs`). `memory-map-16`, and the same target for each other machine, prints how much of the scratch held code at the most (`bench/heap.c`). A boot that compiles every application uses about half of it, on every machine. Code that runs past the scratch's end throws -8 and leaves the machine working.

The scratch can therefore give part of its unused half to the code pages. That changes one number in `placement.fs`, on every machine, and nothing that is drawn. How much of the scratch the games' disk uses has not been measured.

### 2. Ovals at most 256 pixels wide

The walk's start (`oval-start`, `squared/`) works the square of the width out in parts, so that an oval of any width is exact. A start that squares the width in one cell is shorter, and it holds up to 256 pixels wide. A wider oval would then be left undrawn, or drawn from a near ratio as a tall one is, with its rows a pixel out at each end. `ovals-16` checks every box up to the display's width.

### 3. No ovals over `EXACT-MOST` high

The near ratio and its correction (`nearest`, `convergent`, `tall-c`, `tall-start`) serve only a box over `EXACT-MOST` pixels high. Without them the 16-bit machine would leave such an oval undrawn. The tall ovals of `display_test.c`, the taller boxes of `ovals_test.c` and the largest oval of the benchmark (`bench/shapes.fs`) are such ovals.

### 4. Only circles over `EXACT-MOST` high

The ratio of a circle's sides is 1 to 1 whatever its size, so a circle needs neither the near ratio nor the correction. The 16-bit machine would draw a tall circle and leave any other tall oval undrawn.

### 5. Changes 2 and 3 together

The walk would then be a start that squares the sides and the row step, with nothing for a larger box.
