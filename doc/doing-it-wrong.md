# An Example of Doing It Wrong

The first version of `forth/demoscene.fs` ran at target speed only by shrinking its drawing area to a `256 x 128` box in the middle of the window. A second attempt went full-screen by replacing Euclidean concentric moiré rings with a small circular quadratic-phase lens over a static background, changing what the demo actually was. The machine forced neither compromise. Writing C for a byte-addressed register machine in Forth syntax did.

This note records what went wrong, why those choices fought the machine (`MODEL.md`, `UNDERSTANDING.md`), and how the cell-native version renders both full-window acts (`512 x 342` on the 16-bit machine, `768 x 576` on the 32-bit and 64-bit machines) directly into `DISP_BASE` with no 2D offscreen composite buffers and no pre-shifted bitmap caches.

## Treating a cell machine like a byte-register machine

Hexaforth addresses memory by cells, keeps working values on the data stack (`T`, `N`) and return stack (`R`), and exposes `DISP_BASE` directly in main memory at sixteen, thirty-two, or sixty-four 1-bit pixels per cell. Every ALU instruction can read `T`, `N`, `[T]`, or `R`, combine that value with `N`, and write back to `T`, `R`, or `[T]` in a single instruction (`doc/superoptimizations.md`).

The rest of the tree leans into those properties:

- `forth/atkinson.fs` and `forth/gray.fs` pack multiple pixels into 16-bit SWAR lanes inside one cell, fan error terms across neighbors with one multiply, and keep a row's active state on `T`, `N`, and `R`.
- `forth/display.fs` settles alignment shifts and end masks once outside the loop (`SHIFTED`, `bsrc`, `fast-slab`), fills whole interior cells in four instructions per cell (`cells-fill`), and mutates display memory in place with `or!`, `and!`, and `xor!`.
- `]font` in `forth/cross.fs` unpacks glyphs once into cell-aligned rows so runtime text rendering walks a screen column by `DISP-STRIDE` with one `or!` per active scanline.
- `forth/shufflepuck.fs` builds compact 1-bit sprite shapes mathematically in a temporary heap room (`rally-room`) using a division-free oval recurrence (`reaches`, `narrowed`), shifts adjacent source cells inline onto `DISP_BASE` (`lies`, `shows`), and returns the room with `hgive` when its window closes.

The first `forth/demoscene.fs` ignored every one of those idioms.

## Five mistakes in the first implementation

### 1. Allocating a 2D offscreen polygon framebuffer

The full stage is `9,664` cells on the 16-bit machine (`512 x 302`) and `12,864` cells on the 32-bit machine (`768 x 536`). Because the first version of Act II cleared an offscreen polygon buffer (`pbuf`), rasterized 4-shade facets into `pbuf`, and blitted `pbuf` to `DISP_BASE` while re-clearing `pbuf` every frame, every cell in the active bounding box was touched three times per frame. To fit inside a frame budget at 1 MIPS (`IO_MSECS` in `vm.c`), the canvas was cut down to a hardcoded `256 x 128` rectangle: less than a fifth of the 16-bit screen and less than a thirteenth of the 32-bit and 64-bit screens.

An opaque convex 3D crystal needs no 2D backbuffer at all. Front-facing triangles scan-converted with half-open `[xl, xr)` spans cover a single contiguous horizontal interval `[new-x0[k], new-x1[k])` on each row pair `k` with no interior gaps. Writing 17 ordered Bayer halftone shades (`build-bayer`, expanded across any cell width with `rep8`) straight into `DISP_BASE` (`pat-pair`) overwrites the entire new silhouette in one pass. A lightweight 1D fringe pass (`erase-fringe`, `ink-pair`) then clears only the uncovered trailing crescents `[old-x0[k], new-x0[k])` and `[new-x1[k], old-x1[k])` where the silhouette retreated since the previous frame.

### 2. Screen-scraping and pre-shifting 2D bitmap copies

Act I (`I. WORD-PARALLEL XOR MOIRE RINGS`) XORs two simultaneously orbiting Euclidean concentric ring fields ($\lfloor \sqrt{dx^2 + dy^2} / P \rfloor \bmod 2$) across each machine word so their radial and hyperbolic moiré rays sweep from center to corners. The first version drew one bullseye onto `DISP_BASE` at startup, scraped those pixels back out with `keep-bits`, and allocated `PXCELL / 2` pre-shifted 2D copies (`8`, `16`, or `32` full copies) in heap memory (`mbase`). Scaling that pre-shifted cache to a full window would require over fifty-six thousand cells on the 16-bit machine—more than triple its available heap—and over one hundred fifty thousand cells on the 64-bit machine.

Trying to dodge the bullseye geometry altogether by substituting a separable quadratic Fresnel phase $(dx^2 + dy^2)$ was a second mistake: under XOR, $(x - x_1)^2 - (x - x_2)^2 = -2(x_1 - x_2)x + (x_1^2 - x_2^2)$ cancels the quadratic terms into straight rectilinear stripes rather than radial moiré rings, destroying the visual effect.

The cell-native solution keeps the exact Euclidean bullseye and drops both screen-scraping and pre-shifted copies:

1. Because a concentric bullseye is vertically symmetric ($R(dx, -dy) = R(dx, +dy)$), `build-moire` allocates a single unshifted upper-half 1-bit template `ring0` (`dy = 0 .. MROWS - 1`, `7,200` cells on 16-bit, `9,540` on 32-bit, `4,770` on 64-bit) inside `demo-room` and populates each black annulus directly in memory using a division-free $r^2 - 1 - dy^2$ chord recurrence (`shrink-rad`) and cell-masked `or!` spans (`or-span`).
2. Once per frame, `pick-xrow` inspects the sub-cell horizontal bit offsets `(b1, b2)` of the two Lissajous centers outside the scanline loop and selects one of four specialized word-parallel row kernels: `xor-00` (both aligned), `xor-01` (one aligned, swapping centers when `b2 = 0` by XOR commutativity), `xor-eq` (`b1 = b2`, XORing unshifted words before a single shift), or `xor-11` (general dual sliding-window shift). Separating the `b = 0` aligned cases outside the loop also honors Hexaforth's modulo-64 shift count rule (`MODEL.md`), where `64 lshift` on a 64-bit cell shifts by zero rather than clearing the word.
3. Inside `xor-11`, each source cell is fetched only once: its low-shifted bits combine with the other field's low-shifted bits into a single carry word held on `R` for the next cell, producing `16`, `32`, or `64` finished moiré pixels per cell straight into `DISP_BASE`.

### 3. Ignoring temporary heap lifecycle (`halloc` / `hgive`)

A desktop application shares main memory with every other window. Leaving static tables or leaked heap buffers resident after a window closes starves other applications—especially on the 16-bit machine, where the picture viewer's Atkinson dither needs nearly the entire heap above `DISP_BASE`. Following `forth/shufflepuck.fs` (`rally-room`), `demo-ready` brackets `build-moire` and `build-crystal` between `himem @ demo-room !` and `himem @ demo-room 1+ !`, and `demo-back` returns the entire allocation atomically via `hlast?` and `hgive` when the window closes.

### 4. Using fifty-nine scalar variables as fake registers

The first version declared fifty-nine `variable`s (`rx`, `ry3`, `rz`, `py0`, `py1`, `px0`, `px1`, `pcol0`, `pcol1`, `bcols`, `bsrc`, and forty-eight others) and shuttled loop values through memory on every step. Even though a `VAR_BASE` fetch or store is one instruction, every round-trip through a variable pays for the store, the memory-read cycle on fetch, and the stack shuffle to put the operand back under `T` (`doc/superoptimizations.md`, Working values live on the stacks).

Factoring into small words that keep active values on `T`, `N`, and `R`—such as `shrink-rad ( dy w rem -- w' rem' )` during annulus generation, `mask-pair ( d mask -- d )` during halftone facet fills, and the return-stack sliding carry in `xor-11`—lets `forth/join.fs` and `forth/compose.fs` fuse stack movements directly into the ALU instructions (`xor >r`, `r> swap !`, `over r@ +`).

### 5. Forgetting how disk-compiled loops differ from cross-compiled loops

`forth/cross.fs` rotates `begin 2dup xor while ... repeat` so the test runs at the bottom of the loop. The nucleus's runtime compiler (`forth/nuc.fs`), which compiles applications loaded from secondary disk images (`cmake/disks.cmake`), compiles `repeat` as an unconditional jump back to `begin` (`doc/superoptimizations.md`, Loops test at the bottom). In a tight per-cell inner loop compiled from disk, leaving `while ... repeat` unrotated adds an extra jump to every cell. Guarding the span once, unrolling cell pairs inside `xor-00`, `xor-01`, `xor-eq`, and `xor-11`, and ending every inner cell loop (`or-run`, `pat2-run`, `ink2-run`, `xor-11`) with `over over = until` keeps each turn to a single conditional branch at the bottom.

## Summary of the shift

| Aspect | First version (wrong) | Re-engineered version |
|---|---|---|
| Active canvas | Hardcoded `256 x 128` box | Full window (`512 x 302` on 16-bit, `768 x 536` on 32/64-bit) |
| 2D offscreen buffers | Pre-shifted `mbase` copies + `pbuf` backbuffer | None (`DISP_BASE` updated directly a cell at a time) |
| Act I synthesis | Screen-scraped `PXCELL / 2` 2D bitmap copies | One division-free half-bullseye (`ring0`) + sliding-window word-parallel XOR |
| Act II rasterization | 4 shades -> `pbuf` -> blit + clear | 17 Bayer shades (`rep8`) -> `DISP_BASE` + 1D silhouette crescent erase |
| Working state & heap | 59 scalar `variable`s as fake registers | Factored stack/return-stack words + `demo-room` freed via `hgive` on close |
