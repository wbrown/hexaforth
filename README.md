# hexaforth

Hexaforth is a stack machine whose instructions are fields that drive the hardware directly, a self-hosting Forth operating system with a desktop in the style of QuickDraw, and the Verilog to build the CPU. Its instruction set follows the Novix NC4016 and James Bowman's J1.

![The desktop: proportional titles and menu bar, overlapping windows clipped to regions, the Forth prompt and the Mandrill dither running as tasks, the Words decompiler, the calculator, and HexaPaint in front](doc/desktop.png)

The 16-bit machine has 65,536 cells (128KB in all) and a 512 by 342 monochrome display in main memory:

- **7,326 gates with a hardware multiplier (6,365 without it):** Yosys synthesizes the 16-bit CPU to fewer gates than a Z80 (9,868) and under a third of the gates of a 68000 (23,423) in the same pass. The gate count includes the top stack cells, program counter and stack pointers as flip-flops. The Z80 and 68000 counts include their registers the same way. The count excludes the two 256-cell stack RAMs below those registers (1KB in all) as memory. The Z80 and 68000 counts likewise exclude a stack in main RAM and the 68000 microcode ROMs.
- **1.2 MHz demo throttle:** An instruction averages 1.06 to 1.36 clocks while drawing. A 1.2 MHz clock gives 0.88 to 1.13 MIPS. An 8 MHz 68000 runs at about 1 MIPS. The demo throttles the machine to 1 MIPS (a 1979 microcomputer clock) and a 40 KB/s 8-inch floppy to show how little hardware the desktop needs. The TTL design targets 10 to 14 MHz. `synth` places and routes the 64-bit system at 27 MHz on an ECP5 FPGA.
- **4KB Forth kernel ROM:** The 1984 Macintosh 128K had 64KB of ROM outside its 128KB of RAM for QuickDraw and the Toolbox. That ROM did not have a compiler or an interpreter. Hexaforth's 4,096-byte ROM is inside the 128KB address space. That ROM does not have graphics or windowing code. The ROM has an interactive Forth interpreter and compiler, dictionary lookup, cooperative tasks, `catch` and `throw`, a serial loader, and the disk bootstrap.
- **Everything else in RAM, self-hosted from floppy:** QuickDraw-style drawing, clipping regions, proportional fonts, the window manager, the peephole optimizer, the framebuffer and the open programs are all in that 128KB. All 1,719 compiled words fit in 43,120 bytes. That total is smaller than the Macintosh's 64KB ROM. A machine booted from its 4KB ROM and a floppy compiles the desktop from Forth source on disk (`demo-boot-16`). The menu compiles each application from disk on demand (Forth prompt, block editor, Words decompiler and browser, calculator, Mandrill TIFF viewer, HexaPaint, and the 3D game Shufflepuck Cantina).

One instruction takes its input from a stack or memory, runs an ALU operation, sends the result to a stack or memory, and moves both stacks in one clock. A memory read or a shift adds one clock. A subroutine return folds into the instruction and does not add a clock. A 68000 instruction takes at least four clocks and often twelve or more.

One step of the Atkinson dither shows why instruction counts alone mislead. Each step compares a pixel with a threshold and keeps an eighth of the error to pass to neighbouring pixels. The 68000 code in `bench/m68k/atk.s` follows MacPaint and takes four instructions (one of them a branch) and about 30 clocks:

    cmp.w   d7,d2           ;  4   is it more than 127?
    bgt.s   ItsWhite        ; 10
    sub.w   d4,d2           ;  4   the error: how far short of white it is
    asr.w   #3,d2           ; 12   an eighth of it

The 16-bit hexaforth CPU uses nine branch-free instructions in `forth/atkinson.fs` and finishes the step in 10 clocks by keeping the pixel's black-or-white bit inside the error value:

    dup 896 <  h# 80ff and + 1+  3 rshift

The benchmarks dither the full 512 by 512 colour Mandrill:

- **16-bit hexaforth:** `bench-dither` takes **30.5 million clocks** to parse the TIFF header, read the 768KB file in 1KB blocks through the OS block interface into a sliding window, multiply RGB weights, and dither into RAM. The TIFF read accounts for 1.72 million of those clocks (`bench-io`). `bench-view` takes **30.9 million clocks** in the desktop viewer. The viewer reads the TIFF in 1KB blocks from one disk, switches tasks on every row, and writes the 32KB dithered bitmap in 1KB blocks to another disk. Streaming one block at a time fits the full desktop in 128KB.
- **64-bit hexaforth:** `bench-dither` takes **21.5 million clocks** into RAM (including 0.69 million clocks for the TIFF read). `bench-view` takes **22.0 million clocks** to read and write blocks in the viewer.
- **68000:** The host harness unpacks the TIFF and precomputes the RGB weight tables before starting the clock. `bench-m68k` then takes **63.2 million clocks** to run hand-written assembly from RAM to RAM.
- **Equal and target clocks:** The 16-bit CPU finishes in under half the clocks of the 68000. Its run includes TIFF parsing, sliding-window copies, RGB multiplies and block-device calls that the 68000 benchmark omits. The 64-bit CPU takes 2.7 seconds at 8 MHz against 7.9 seconds on an 8 MHz 68000, and 0.8 seconds at the FPGA's 27 MHz.

## What it is meant to show

- A 7,326-gate CPU throttled to 1.2 MHz and an 8-inch floppy runs a self-hosting graphical desktop in fewer gates than a 1976 Z80 at a 1979 microcomputer clock.
- The CPU does more work per clock than 1970s and early-1980s microprocessors even when a task takes more instructions.
- A 128KB machine fits a QuickDraw-class drawing layer, window manager, optimizing compiler, framebuffer and applications together in RAM on a CPU under a third the size of a 68000 at a seventh of the 68000's clock.
- Each ALU instruction acts directly as a hardware control word that selects the input, the operation, the destination and both stack movements.
- The whole system is small. The kernel takes 3,522 bytes in its 4,096-byte ROM. The paint program takes 2,292 bytes. All 1,719 compiled words take 43,120 bytes. The entire 64-bit machine in AArch64 assembler takes 864 bytes.

The CPU targets TTL boards, FPGAs and TinyTapeout.

## The machine

The machine has a data stack, a return stack, a cell-addressed memory and device ports. A cell is 16, 32 or 64 bits. An instruction is always 16 bits. `MODEL.md` defines the machine. `UNDERSTANDING.md` explains the design.

The J1 routes a result with one three-bit field of fixed paths. Hexaforth replaces that field with a two-bit input field and a two-bit output field. An ALU instruction has a three-bit tag and six control fields. The hardware executes every combination of those fields:

    15   14 13   12    11 10    9 8      7 6 5 4     3 2      1 0
     0    1  1   ret   input    output   operation   d-stack  r-stack

| Field | Choices |
|---|---|
| `input` | top of data stack, cell under top, memory cell addressed by top, or top of return stack |
| `operation` | pass input through, two operations that also write the cell under top, add, and, or, xor, multiply, complement, three comparisons, two shifts, fetch, or read a port |
| `output` | top of data stack, top of return stack, memory cell addressed by top, or a port |
| `d-stack`, `r-stack` | move up one, move down one or two, or stay in place |
| `ret` | return from subroutine in the same cycle |

Fetching is an input choice. Storing is an output choice. One instruction can therefore modify memory in place. `+!` is a single instruction (read memory, add, write memory). Drawing a glyph ORs a mask into a display cell in one instruction the same way. Subtraction takes three instructions (complement, add 1, add). The complemented value can come from any of the four inputs.

The other instruction formats are a jump, a conditional jump, a call, and a 12-bit literal. A literal pushes a shifted number, adds that number to the top of the stack, or fetches or stores one of 4,096 variables in a single instruction.

A Forth word names one instruction or a sequence of instructions. Many field combinations have the same effect. The fields form 4,960 distinct non-port instructions. Fifty-eight of those instructions have baseword names. The 64-bit system uses 429 of them (counted by the target `profile`). The cross-compiler and the on-machine peephole optimizer synthesize the unnamed instructions. Each compiler steps a symbolic model of the machine on two or three adjacent instructions to combine them into one. The compilers do not use a hand-written rule table. `MODEL.md` describes every field.

## The numbers

Named targets in the build print and check every figure below.

### The CPU (`gates`)

`cmake/gates.cmake` runs every CPU through the same Yosys synthesis pass:

- **Gate unit:** Yosys maps logic to two-input NANDs (1 gate), inverters (0.5 gates) and D flip-flops (4 gates). The synthesis pass compares logic on equal terms across all three designs. The original 1970s NMOS chips used hand-drawn pass-transistor layouts that do not map one-to-one to CMOS standard cells.
- **Registers (counted):** Yosys maps every CPU's registers to flip-flops. Hexaforth's counted registers are the top three data-stack cells (`T`, `N` and the cell under `N`), the top two return-stack cells (`R` and the cell under `R`), the program counter and the stack pointers. The Z80 (`tv80`) and 68000 (`fx68k`) figures include their register files the same way.
- **Memories (excluded):** Yosys reports RAM and ROM blocks separately and leaves them out on every CPU. Hexaforth's excluded memories are the two 256-cell stack RAMs below the top-of-stack registers (1KB in all at 16 bits). Dedicated SRAM ports serve those two stack RAMs on the model of the Novix NC4016 and J1a. Stack accesses do not contend with main memory. A Z80 or 68000 keeps its stack in main RAM. `fx68k`'s excluded memories are its microcode and nanocode ROMs.
- **Multiplier:** The 7,326-gate figure includes a hardware multiplier. The Z80 does not have a hardware multiplier.

| CPU | Gates |
|---|---|
| hexaforth, 16-bit cells | 7,326 |
| hexaforth, 16-bit cells without multiplier | 6,365 |
| Z80 (`tv80`) | 9,868 |
| 68000 (`fx68k`) | 23,423 |
| hexaforth, 32-bit cells | 16,337 |
| hexaforth, 64-bit cells | 42,017 |

### Drawing speed (`bench-draw`)

An instruction on the 16-bit Verilog CPU with one-cycle memory averages 1.35 clocks drawing text, 1.16 clocks scrolling and 1.06 clocks filling. Every instruction takes one base clock. A memory read or a shift adds one clock. A multiply adds two clocks.

### Against a 68000 (`bench-dither`, `bench-m68k`)

Both benchmarks dither the 512 by 512 Mandrill. `bench_check` compares every output pixel against the reference C dither before printing a figure:

- **Hexaforth (`bench/dither.fs`):** The timed run on the one-cycle-memory Verilog CPU parses the TIFF header and directory tags, reads the file in 1KB blocks through the OS block words into a sliding window, multiplies RGB weights, and writes the dithered bitmap into RAM. `cells-move` shifts partial rows across block boundaries.
- **68000 (`bench/m68k/run68k.c`):** The C harness unpacks the TIFF and precomputes three 512-byte RGB weight tables into flat RAM before starting Musashi's clock. Musashi then times hand-written 68000 assembly dithering from RAM to RAM.
- **Block transfer timing (`rtl/tb.cpp`, `bench/tb-disk.fs`):** Each block read or write costs the Verilog CPU its block words and a 9-byte port command. The test bench copies the 1KB block directly between disk and memory and does not simulate a drive wait. `demo-time` measures wall-clock time with a 40 KB/s floppy throttle separately on QEMU.

| Picture | 68000 (M clocks) | 64-bit (M clocks) | 32-bit (M clocks) | 16-bit (M clocks) |
|---|---|---|---|---|
| colour, full size | 63.2 | 21.5 | 31.5 | 30.5 * |
| colour, half size | 40.3 | 11.7 | 17.4 | 17.4 |
| grayscale, full size | 31.7 | 14.8 | 21.2 | 21.4 * |
| grayscale, half size | 13.3 | 4.4 | 6.7 | 7.6 |

\* `bench-dither` runs full-size 16-bit dithers on `forth/picture.fs` (the windowing system, the TIFF reader and the dither). Keeping a whole 32KB output bitmap in RAM at once to match `bench-m68k` does not fit in a 128KB image that also preloads every application. `bench-view` runs on the full desktop in 128KB.

### The viewer's picture (`bench-view`)

`bench/view.fs` runs on the full desktop image at all three cell widths (64, 32 and 16 bits):

- The timed run opens the TIFF on the pictures disk, spawns the background viewer task, yields with `pause` on every row, reads the TIFF in 1KB blocks from the pictures disk, and writes the dithered bitmap in 1KB blocks (32 blocks at full size, 8 at half size) to the system disk. The viewer keeps one 1KB block of the bitmap in RAM at a time.
- `bench_check` reads the bitmap back from the modified system disk image after the machine halts and compares every pixel against the reference dither. The viewer's per-row task switches, block-offset arithmetic and 32 block writes add 0.48 million clocks (0.43 million instructions) to `bench-dither` at full size.

| Picture | 64-bit (M clocks) | 32-bit (M clocks) | 16-bit (M clocks) |
|---|---|---|---|
| colour, full size | 22.0 | 32.0 | 30.9 |
| colour, half size | 11.9 | 17.6 | 17.7 |

### TIFF loading and disk block writes (`bench-io`)

`bench/io.fs` isolates the disk and sliding-window work from dithering on the full desktop image with one-cycle memory. `bench_check` verifies the last row read of each TIFF in memory and all 32 blocks written back to the system disk:

| Work | Blocks | 64-bit clocks | 32-bit clocks | 16-bit clocks | 64-bit instructions | 32-bit instructions | 16-bit instructions |
|---|---|---|---|---|---|---|---|
| colour TIFF read (768KB) | 771 | 693,325 | 1,036,086 | 1,715,091 | 591,091 | 885,209 | 1,466,924 |
| grayscale TIFF read (256KB) | 257 | 160,427 | 161,145 | 159,192 | 133,529 | 134,249 | 132,286 |
| dithered bitmap write (32KB) | 32 | 10,618 | 10,750 | 10,788 | 9,359 | 9,488 | 9,516 |

- **Sliding-window copies:** Each 512-byte grayscale row divides a 1,024-byte block evenly. `forth/tiff.fs` therefore does not shift partial rows. Grayscale read time stays flat across cell widths. Each 1,536-byte colour row straddles block boundaries. `cells-move` shifts the leftover cells in the sliding window as each block arrives. The colour TIFF read accounts for 5.6% of the 16-bit full-size dither clocks and 3.2% of the 64-bit clocks.
- **Block writes vs viewer streaming:** Writing all 32 bitmap blocks through `blk-write` and the 9-byte test-bench port command takes under 11,000 clocks (~337 clocks per 1KB block on 16-bit). Cooperative `pause` task switching on every row and per-row block-offset division (`u/mod`) account for almost all of the 0.48-million-clock difference between `bench-view` and `bench-dither`.

### On an FPGA (`synth`)

`synth` places and routes the 64-bit system for an 85k ECP5 at 15,836 LUTs, 1,039 flip-flops and 27.49 MHz.

### Code size (`examine-16`)

`examine-16` measures the compiled 16-bit desktop image (65,536 cells, 128KB, 512 by 342 display):

| Part | Words | Code (bytes) |
|---|---|---|
| The kernel, in a 4,096-byte ROM | 273 | 3,522 |
| All drawing: fills, copying, text | 151 | 5,144 |
| Regions | 41 | 1,592 |
| The window manager | 142 | 4,018 |
| The TIFF reader and the dither | 123 | 3,882 |
| Text kept as lines, which two windows scroll | 46 | 1,202 |
| The Forth window | 23 | 686 |
| The block editor | 11 | 426 |
| The picture viewer, and its picture kept as gray | 164 | 4,218 |
| The calculator | 19 | 666 |
| The paint program | 54 | 2,292 |
| The decompiler and the Words window | 149 | 5,030 |
| The menu's applications, compiled when they are picked | 29 | 662 |
| The drivers of a virtio keyboard and pointer | 23 | 600 |
| Files on the disks, found by label, and the boot's console | 62 | 1,800 |
| The compiler's peephole, on the machine | 113 | 3,690 |
| Everything | 1,719 | 43,120 |

The dictionary has 696 names in 6,556 bytes at five bits per character. The prebuilt image does not include the games on the third floppy. `playing-16` and `playing-64` measure `forth/shufflepuck.fs` from that floppy. A machine booted from disk (`demo-boot-16`, `demo-boot`) compiles a game from the menu and frees the game's working memory on close.

### The machine in AArch64 assembler (`size`)

`baremetal/hexaforth.S` implements the whole 64-bit machine and console in 864 bytes of AArch64 assembler:

| Part | Bytes |
|---|---|
| Starting up, and the time it started | 80 |
| Fetching an instruction and telling what kind it is | 24 |
| Jumps, conditional jumps and calls | 64 |
| Literals and variables | 80 |
| The ALU: choosing its input | 52 |
| The sixteen operations, two instructions each | 128 |
| Moving the stacks, and sending the result where it goes | 116 |
| The ports: the console, the stack depths, the clock, device cells | 296 |
| Halting | 24 |

The instruction execution loop takes 464 bytes (116 AArch64 instructions).

## What is in the kernel

The Forth image is the nucleus (`forth/nuc.fs`). The kernel is the first 4KB of the nucleus on page 0 in ROM. The kernel does not have drawing or windowing code. All graphics and windowing code is in RAM. The kernel has an interactive interpreter and compiler, dictionary lookup, cooperative task switching, `catch` and `throw`, a serial loader for a diskless board, and a disk driver that boots from block 0. A bare machine with only this 4KB ROM runs and compiles Forth at its console. The ROM has about 270 words. The dictionary names these kernel words:

| Group | Words |
|---|---|
| The stacks | `dup drop swap over nip tuck rot -rot ?dup 2dup 2drop 2swap 2over 3dup depth adepth`, and `>r r> r@ rdrop i j unloop` |
| Arithmetic | `+ - * 1+ 1- 2* 2/ negate abs min max um* um/mod u/mod` |
| Bits | `and or xor invert lshift rshift` |
| Comparison | `= <> < > u< u> 0= 0<> 0< 0> true false` |
| Double-cell numbers | `d+ dnegate s>d d2* 2@ 2!` |
| Memory | `@ ! +! or! and! xor! *! not! char@ c@ c! w! field@ field! ifield >c c> hi32 lo32 hi16 lo16 count cell+ cells aligned align cmove cells-move cells-fill /string bounds i@ i!` |
| The console and the ports | `key key? emit uart-emit 'emit 'console cr space bl type type-chars . .x .x2 hex1 accept io@ io!` |
| The interpreter | `source source-id sourceid >in parse parse-name isspace? isnotspace? isnotdelim >number base decimal hex state interpret1 numbered refill evaluate quit execute \ (` |
| The compiler | `: :noname ] [ immediate create does> variable constant , c, w, s, compile, literal 2literal postpone recurse exit ' inline: join-rules`, and `if else then ahead begin again until while repeat do ?do loop +loop leave`. `;` belongs to the peephole optimizer after the kernel. `[']` is there too on a machine with a display |
| The dictionary | `forth chain its-chain sfind >key samename? here allot dp cp` |
| Errors | `catch throw -throw` |
| Tasks | `up sbase spawn pause` |
| Blocks | `blk 'blk-read 'blk-write` |

The upper half of page 0 is outside the ROM and has nucleus words that the machine first uses after loading the system into memory: `words`, `name>`, `2rot`, `fill`, `cmove>`, and the double-cell words `dabs d>s d= d< du< d- d0< d0= d2/`. Keeping those words outside the ROM leaves room in the 4KB ROM for the boot disk driver. Each machine target has its own driver file.

## Running it

Building needs CMake and either Homebrew or apt. The CMake configure step runs `brew install` (or `apt-get install` as root) for any missing program or library among the twenty dependencies listed in `cmake/needs.cmake` (QEMU, Verilator, Yosys, LLVM and others). `cmake -DINSTALL_NEEDED=OFF` checks and reports missing dependencies and does not install anything.

    cmake -S . -B build/cmake
    cmake --build build/cmake --target demo         # the desktop, on QEMU
    cmake --build build/cmake --target demo-boot    # from ROM and disk: compiles each application when picked
    cmake --build build/cmake --target demo-boot-16 # the same, on the 16-bit machine
    cmake --build build/cmake --target quick        # tests on the reference VM alone (also the default target)
    cmake --build build/cmake --target check        # every test
    cmake --build build/cmake --target bench        # the benchmarks, on the Verilog CPU
    cmake --build build/cmake --target gates        # the gate counts

`demo` throttles QEMU to one million instructions a second (~1.2 MHz) and a 40 KB/s 8-inch floppy, and draws each pixel at twice actual size. CMake stores these configure-time settings for `demo`, `demo-boot`, `demo-16`, `demo-boot-16`, `run`, `demo-test` and `demo-time` until reconfigured:

| Setting | Meaning | Default |
|---|---|---|
| `MIPS` | millions of instructions per second (empty runs as fast as the host) | 1 |
| `DISK` | disk throughput in KB/s (empty runs at full host speed) | 40 |
| `SCALE` | display pixel scale factor | 2 |
| `KERNEL` | QEMU assembly kernel (`hexaforth` or `hexaforth-fast`) | `hexaforth` |
| `STRICT` | halt the kernel on an out-of-range memory fetch or store | `OFF` |

    cmake -DMIPS= -DDISK= -DSCALE=1 build/cmake    # as fast as the host, at actual size
    cmake -USCALE -UMIPS -UDISK build/cmake        # back to the defaults
    cmake --build build/cmake --target demo

`cmake --build` ignores `-D` flags passed after `--target demo`. Those settings belong to the configure step. `check` chooses its own settings for each test.

`demo` requires a QEMU binary built with display support. Two targets render on the reference VM without QEMU:

    cmake --build build/cmake --target hello        # types a window program at the reference VM and writes a PNG
    cmake --build build/cmake --target screenshot   # remakes doc/desktop.png

`DESKTOP.md` explains how to use the desktop and how to write a program for it.

## Using local LLM agents

A model served on the local machine can work in this repository as an agent. `AGENTS.md` gives the rules, the machine model, and the workflow for writing, running and debugging Forth. An agent writes scratch Forth files under `scratch/` and runs them through `./hexaforth` (a symlink at the top of the tree):

- `./hexaforth --typed FILE.fs` and `--evaluate 'TEXT'` type Forth at the built system and print the console output, the data stack and the halt reason.
- `--trace 'TEXT'` prints each step of the file's definitions and both stacks during execution.
- `--expect 'TEXT -> CELLS'` compares the final data stack against `CELLS` and prints the trace when they differ.

[doc/local-llm-models.md](doc/local-llm-models.md) records which local models pass the evaluation task, the oMLX inference server and `omp` agent setup, the sampling and reasoning settings for each model, and how each server handles request fields. `omp` loads its repository settings and edit-tool format from `.omp/config.yml`.

## What is in the tree

The repository has three implementations of the machine. The test suite checks the assembly kernels and the Verilog CPU against `vm.c`:

| Where | Implementation |
|---|---|
| `vm.c` | reference virtual machine in C |
| `baremetal/` | assembly machines for QEMU, where the desktop runs: two 64-bit AArch64 kernels (the 864-byte one and `hexaforth-fast`, which decodes by table) and one 16-bit Thumb-2 kernel |
| `rtl/` | synthesizable Verilog CPU, run in Verilator simulation and placed and routed for an ECP5 FPGA by `synth` |

Build options such as `KERNEL`, `kernel_size` and `build/kernel/` call those three assembly programs kernels because QEMU boots them. "The kernel" means the first 4KB of the Forth image everywhere else in the tree.

The operating system is Forth under `forth/`. The cross-compiler in `forth/cross.fs` is also Forth. The tests, inspection tools and benchmarks are C. CMake builds all three cell widths (64, 32 and 16 bits).

### The cross-compiler (`forth/cross.fs`)

gforth runs `forth/cross.fs` to build the nucleus image:

- `cross.fs` divides code into 4,096-instruction pages. Branches are page-relative. Calls within a page or into page 0 take one instruction. Calls to other pages go through an execution token.
- Its peephole optimizer combines adjacent instructions into one instruction wherever one does the same work. `util/fuse.h` steps the machine on symbolic terms (`vm_step.h`, the same step function `vm.c` executes on concrete cells) and checks every replacement on `vm.c` before emitting it.
- `bench/shorter.c` searches straight-line runs and loop bodies for shorter instruction sequences (`doc/superoptimizations.md`) and verifies each replacement on `vm.c`.
- Headerless words retain their names as labels for the disassembler and profiler. `cross.fs` inlines small words whenever the inlined instructions do not exceed the length of a call.

### The nucleus

The nucleus provides an interactive Forth prompt, an interpreter and compiler, `create` and `does>`, `catch` and `throw`, comments, disk blocks loaded as Forth source, five-bit-per-character dictionary names, and cooperative tasks that each own a slice of both stacks. Code compiled on the machine at boot, from the menu or at the prompt runs through the nucleus's own peephole optimizer (`forth/join.fs`, `forth/compose.fs`):

- The optimizer steps two or three instructions on a symbolic model of the machine to combine them into one instruction.
- The optimizer folds constant arithmetic by running the operation and applies generated rules from `forth/folds.fs`.
- The optimizer compiles single-instruction variable accesses and inlines small words.

### The desktop

The desktop draws in the style of QuickDraw onto a one-bit-per-pixel display in main memory, with transfer modes, patterns, `copy-bits`, a drawing port per window, proportional strike fonts and clipping regions. The window manager repaints a window only where it is visible and out of date. Drawing words keep working values on the stacks. `copy-bits` and `draw-chars` save their state on re-entry so interrupted drawing can restart cleanly. The desktop includes seven programs:

- **Forth** runs an interactive prompt in the compiler task while the rest of the desktop runs.
- **Editor** edits 16-by-64-character disk blocks, saves them to disk and loads them as Forth.
- **Words** browses and decompiles the dictionary into Forth words and shows each instruction's hardware fields under the pointer.
- **Mandrill** reads a TIFF from disk in a background task and renders it with Atkinson dithering or 16-level gray through Bayer or blue-noise masks.
- **Calculator** evaluates stack arithmetic from keys or pointer clicks.
- **HexaPaint** provides drawing tools and fill patterns, saves its canvas to disk and frees its RAM when sent behind another window.
- **Shufflepuck Cantina** runs a full-screen 3D air-hockey game compiled from `forth/shufflepuck.fs` on the games floppy when picked from the menu.

### The CPU (`rtl/`)

The Verilog CPU follows the J1a organization: one memory read port, top-of-stack cells in flip-flops, deeper stack cells in two dedicated small RAMs, and multi-cycle shifts, memory reads and multiplies that keep the clock period short. Its memory interface supports one-cycle or two-cycle read latency. `HF_KROM` maps the kernel to a zero-wait ROM that saves jumps the extra cycle of two-cycle memory.

## How it is tested

`cmake --build build/cmake --target check` runs the full test suite and prints one line per test:

- A small Forth compiler in C and `forth/cross.fs` both compile every instruction test, verify that their emitted instructions match, and run the test.
- The build compares the peephole-optimized image against an unoptimized build of the same source. Every straight-line run must leave the same state. Every call, jump and branch must reach the same target.
- The 64-bit, 32-bit and 16-bit machine suites test the nucleus prompt, comments and disk blocks loaded as source, clipping regions against pixel-by-pixel models, every drawing primitive against a pixel-at-a-time model, the TIFF reader and Atkinson dither against the C reference dither, scripted keyboard and pointer sessions on the desktop against expected screen bitmaps, and Shufflepuck Cantina compiled from the games disk frame by frame against a pixel-at-a-time C model (`test/game_test.c`).
- Each of the three assembly kernels runs 8,000 differential test cases against `vm.c`, boots the prebuilt desktop on QEMU for screen checks, and boots again from only its 4KB ROM and a floppy to verify self-hosted compilation of the desktop and menu applications.
- The Verilog CPU runs the differential test cases and a typed Forth session against `vm.c` at all three cell widths, with one-cycle and two-cycle memory, and with the kernel in ROM.
- `kernel_test` verifies that every word in the kernel ROM is reachable.

`MODEL.md` specifies the machine. Every test checks the assembly kernels and the Verilog against `vm.c`. `CLAUDE.md` documents the profiling and code-size report targets (`profile`, `peephole`, `pairs`, `phrases`, `subtracts` and `examine`).

## Status

`rtl/soc.v` is the starting point for a hardware build. The module wraps the CPU and memory with a clock, reset, handshake UART console and halt line. Parameters set the cell width, memory size, memory latency and `HF_KROM`. `synth` places and routes `rtl/soc.v` for an ECP5 FPGA and reports the achieved clock frequency.

A physical machine requires three additional parts:

- Video scanout hardware must drive a display from the bitmap in main memory.
- Keyboard, pointer and disk interfaces need Forth drivers for physical hardware. The repository's drivers target QEMU devices. `DESKTOP.md` specifies each driver interface.
- A board must connect the CPU, memory and devices.

## History

Hexaforth started in 2020 to test whether a virtual machine with unencoded control-word instructions runs faster than a bytecode-decoding VM. Its instruction layout came from the Novix NC4016, the [J1](https://excamera.com/files/j1.pdf) and swapforth's J1b, and replaced the J1's single three-bit result-routing field with separate two-bit input and output fields.

## Further reading

| Document | Contents |
|---|---|
| `MODEL.md` | machine specification followed by `vm.c`, the assembly kernels and the Verilog |
| `UNDERSTANDING.md` | rationale behind the instruction fields and machine organization |
| `DESKTOP.md` | user guide and programming guide for the desktop |
| `doc/boot.md` | how the machine starts from its 4KB ROM and compiles the desktop and applications from disk |
| `doc/hardware.md` | 1980-era hardware realization: stack RAMs, pin counts, bit-slices, gate arrays vs TTL, and device controllers |
| `doc/superoptimizations.md` | instruction sequences shortened by hand and by `bench/shorter.c` |
| `CLAUDE.md` | build, test and measurement targets, repository layout, and development rules |
| commit history | what each commit changed, why, and its measured cost or saving |
