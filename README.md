# hexaforth

Hexaforth is a stack machine with unencoded 16-bit control-word instructions, a self-hosting Forth operating system and QuickDraw-style graphical desktop in 128KB of RAM and a 4KB boot ROM, and cycle-accurate Verilog for both an FPGA SoC and a 1979 40-pin uncommitted logic array (ULA) workstation. Seven 1979 single-layer-metal ULA designs under 1,000 gates each in 40-pin plastic DIPs implement the bit-sliced CPU, 60.15 Hz CRT scanout, 2-bit parcel ring, and Forth-programmed floppy, serial, keyboard and mouse controllers. The 16-bit ULA board matches a 1984 Macintosh 128K at 3.92 MHz on sixty-four 1979 150 ns `MK4116-2` DRAMs partitioned into uncontended lower-64KB code RAM and `74LS245`-isolated upper-64KB video RAM, and outruns an 8 MHz Motorola 68000 at 7.83 MHz on static RAM. The four-board electronics bill of materials totals \$815 to \$1,355 in nominal 1979 US dollars at a 1,000-unit startup run with 128KB of `4116` DRAM and amortized seven-mask ULA NRE (`doc/hardware.md`). A complete turnkey 1979 workstation with a monochrome CRT, Shugart 8-inch drive, keyboard, mouse, power supply and enclosure costs \$1,405 to \$2,320 to build and supports a \$3,995 to \$4,995 list price against \$18,000 to \$32,000 bitmapped workstations. The instruction set follows the Novix NC4016 and James Bowman's J1 and replaces fixed routing codes with independent input and output fields. A resident symbolic peephole optimizer fuses adjacent Forth words into single-clock control words. An on-device decompiler reconstructs structured Forth from live RAM.

| 128KB desktop | 1979 ULA board |
|---|---|
| ![The desktop: proportional titles and menu bar, overlapping windows clipped to regions, the Forth prompt and the Mandrill dither running as tasks, the Words decompiler, the calculator, and HexaPaint in front](doc/desktop.png) | ![The 1979 16-bit 40-pin ULA workstation main board and three strapped 2-bit parcel ring peripheral cards](doc/ula-board.svg) |

The 16-bit machine has 65,536 cells (128KB in all) and a 512 by 342 monochrome display in main memory:

- **Under 1,000 gates per 1979 40-pin ULA (7,593 gates monolithic):** Four 989-gate 4-bit slice ULAs and one 855-gate control ULA build the 16-bit host CPU in 4,811 logic gates across five 40-pin plastic DIPs (`gates`, zero internal RAMs, zero `$mul` blocks). Two more under-1,000-gate 40-pin ULAs run strappable 60.15 Hz TTL or RS-170 `525i` composite CRT scanout with HBLANK DRAM refresh (`983` gates) and the 2-bit parcel ring host (`981` gates). Three under-1,000-gate 40-pin ULAs (`842`, `939` and `985` gates) build each 8-bit Forth peripheral controller. Yosys synthesizes the monolithic 16-bit FPGA CPU (`rtl/hexaforth.v`) to 7,593 gates with a 3-cycle multiplier and 6,575 gates without the multiplier. Both 16-bit CPU implementations use fewer gates than a Z80 core (`tv80`, 9,868) and under a third of a 68000 core (`fx68k`, 23,423) in the same pass. Each figure counts registers as flip-flops and excludes RAM and microcode ROM blocks.
- **3.92 MHz 1979 split-VRAM `MK4116-2` ULA workstation and 1.2 MHz floor:** `verilog-ula-demo-boot-16` runs the pin-level 16-bit 40-pin ULA board (`rtl/soc_ula.v`) in an SDL2 window at 3.9168 MHz (`15.6672 MHz ÷ 4`) with sixty-four 150 ns `MK4116-2` DRAMs split along `MA[15]` into 64KB of uncontended code RAM and 64KB of `74LS245`-isolated video RAM (`2`-way `MA[0]` interleaved per half) and 19-wire Shugart SA850 MFM floppy pacing. `verilog-ula-demo-boot-ntsc-16` straps the same 40-pin video ULA (`rtl/ula_video.v`) to RS-170 `525i` monochrome composite output at 3.5795 MHz (`14.31818 MHz ÷ 4`) on a simulated `P4` paper-white CRT (`rtl/tb_sdl.cpp`). That 3.92 MHz `MK4116-2` board cold-boots from its 4KB ROM across 58 binary and 25 source MFM sectors to the graphical desktop in 10.69 seconds and compiles the 33-block `Forth` terminal application from the desktop menu in 5.69 seconds (`6.64` seconds on single-bank `4164-15` DRAM, `6.88` seconds on unified four-bank `MK4116-2`, and `16.78` / `11.05` seconds non-interleaved at 2.61 MHz on 200 ns `MK4116-3`, `ula-boot-time`). `demo` throttles QEMU to 1 MIPS (an Apple II-era ~1 MHz clock, 1.06 to 1.36 clocks per instruction) and a 40 KB/s 8-inch floppy. `verilog-demo-16` and `verilog-demo-boot-16` run the 16-bit `rtl/soc.v` FPGA system at 1.2 MHz in SDL2 (`rtl/tb_sdl.cpp`). That 1.2 MHz floor draws a 48-character line in 24.1 ms, fills a 400-by-200 pattern rectangle in 36.3 ms, scrolls a 400-by-256 region in 75.1 ms, and runs a 3D Shufflepuck frame in 6.5 to 10.5 ms (`bench-draw`, `playing-16`).
- **Target clocks:** The TTL design targets 10 to 14 MHz. `synth` places and routes the complete 64-bit `rtl/soc.v` system (CPU, 256KB block RAM, raster video scanout, and the 16-bit parcel ring with terminal, block disk, PS/2 keyboard and quadrature mouse stations) at 29.75 MHz on an ECP5 FPGA.
- **4KB Forth kernel ROM:** The Macintosh 128K had 64KB of ROM outside its 128KB of RAM without a compiler or an interpreter. Hexaforth's 4,096-byte ROM is inside the 128KB address space, does not have graphics or windowing code, and provides the interactive Forth interpreter and compiler, dictionary lookup, cooperative tasks, `catch` and `throw`, a serial loader and the disk bootstrap (`3,522` bytes with `forth/port-disk.fs`, or `3,828` bytes with the parcel-ring driver `forth/ring-disk.fs`).
- **Everything else in RAM, self-hosted from floppy:** QuickDraw-style drawing, regions, proportional fonts, the window manager, the peephole optimizer and the applications compile to 43,338 bytes across 1,727 words (smaller than the Macintosh's 64KB ROM). A machine booted from its 4KB ROM searches block-0 typed file directories across floppies (binary, Forth source, menu applications and data files) to compile the desktop and on-demand menu applications (`demo-boot-16`, `verilog-desktop-ring-16`, `forth/files.fs`, `doc/disk.md`).

One instruction takes its input from a stack or memory, runs an ALU operation, sends the result to a stack or memory, and moves both stacks in one clock. A memory read or a shift adds one clock. A subroutine return folds into the instruction and does not add a clock. A 68000 instruction takes at least four clocks and often twelve or more.

One step of the Atkinson dither shows why instruction counts alone mislead. Each step compares a pixel with a threshold and keeps an eighth of the error to pass to neighbouring pixels. The 68000 code in `bench/m68k/atk.s` follows MacPaint and takes four instructions (one of them a branch) and about 30 clocks:

    cmp.w   d7,d2           ;  4   is it more than 127?
    bgt.s   ItsWhite        ; 10
    sub.w   d4,d2           ;  4   the error: how far short of white it is
    asr.w   #3,d2           ; 12   an eighth of it

The 16-bit hexaforth CPU uses nine branch-free instructions in `forth/atkinson.fs` and finishes the step in 10 clocks by keeping the pixel's black-or-white bit inside the error value:

    dup 896 <  h# 80ff and + 1+  3 rshift

`<` produces a full-cell `-1` or `0` mask in one clock. `3 rshift` takes two clocks. Byte-wide `Scc`, extension-word literals and a 12-clock shift push that branch-free mask past 40 clocks on a 68000. Bill Atkinson's `HToneRow` branch is the faster form on the 68000.

Two pixel-checked benchmarks compare the synthesized Verilog CPUs against a Motorola 68000 on Musashi (`bench-m68k`, uncontended memory bus on both sides):

- **Macintosh QuickDraw (`bench-draw`, `bench-m68k`):** Compiled Forth on the 16-bit CPU runs 14,400 characters of text, 100 pattern fills and 30 region-clipped scrolls in **15.75M clocks** (1.97 seconds at 8 MHz, `LAT=1`). Bill Atkinson's original 68000 QuickDraw assembly takes **39.33M clocks** with `srcCopy` text (4.92 seconds at 8 MHz) and **33.73M clocks** with `srcOr` text (4.22 seconds) for the identical 175,104 pixels.
- **512 by 512 colour Mandrill dither (`bench-dither`, `bench-io`, `bench-m68k`):** The 16-bit CPU multiplies RGB weights per pixel and dithers in **28.7M clocks** without the TIFF read (3.59 seconds at 8 MHz, `LAT=1`) or **30.5M clocks** including 771 1KB sliding-window block reads (3.81 seconds). Hand-written 68000 assembly starting from unpacked RAM and precomputed RGB tables takes **63.2M clocks** (7.90 seconds at 8 MHz).
- **Single-port DRAM parity and SRAM scaling (`bench-ula`, `bench-scanout`, `doc/hardware.md`):** `rtl/soc_ula.v` simulates the under-1,000-gate 40-pin ULA board with live CRT scanout and runs the QuickDraw benchmark in **6.35 seconds** at 3.92 MHz (`370p60` TTL) and **6.94 seconds** at 3.58 MHz (RS-170 `525i` composite) on sixty-four 1979 150 ns `MK4116-2` DRAMs split across `MA[15]` into uncontended code RAM and `74LS245`-isolated video RAM (**7.10 seconds** unified four-way interleaved at 3.92 MHz without `74LS245` isolation), **6.28 seconds** at 3.92 MHz on single-supply 1979 100 ns `Intel 2118-3` or 1981 150 ns `4164-15` DRAMs (on par with a video-contended Macintosh 128K), **10.19 seconds** non-interleaved at 2.61 MHz on budget 200 ns `MK4116-3` DRAMs, and **2.89 seconds** at 7.83 MHz on 55 to 100 ns static RAM. `rtl/soc.v` runs the same contended benchmark on the monolithic 16-bit CPU in **5.51 seconds** at 3.7 MHz and **2.30 seconds** at 8.0 MHz.

## What it is meant to show

- Seven under-1,000-gate 1979 single-layer-metal 40-pin ULAs and sixty-four split-bus `MK4116-2` DRAMs run a self-hosted multitasking graphical workstation at 1984 Macintosh 128K speed five years early and scale past an 8 MHz 68000 on static RAM without new ULA masks (`doc/hardware.md`, `doc/counterfactual_history.md`).
- Each 16-bit ALU instruction drives the input mux, the ALU operation, the destination, both stack movements and subroutine return directly without microcode ROM.
- The resident symbolic peephole optimizer and two-pass live-RAM decompiler pair single-clock native control words with source-level inspection on the running machine (`forth/join.fs`, `forth/see.fs`).
- One width-free 16-bit instruction format scales across 8-bit peripheral station CPUs and 16-bit, 32-bit and 64-bit hosts without segment registers, size prefixes or software changes (`4`, `8` or `16` copies of `rtl/ula_slice4.v`, or `W` in `rtl/hexaforth.v`).
- Two-byte page-local calls, zero-byte folded returns and symbolic fusion keep all 1,727 compiled OS, graphics, compiler, decompiler and application words in 43,338 bytes above a 4KB boot ROM, alongside an 864-byte 64-bit VM in AArch64 assembler (`examine-16`, `size`).

## The machine

The machine has a data stack, a return stack, a cell-addressed memory and device ports. A cell is 16, 32 or 64 bits. An instruction is always 16 bits. `MODEL.md` defines the machine. `UNDERSTANDING.md` explains the design. `doc/hardware.md` and `doc/counterfactual_history.md` examine 1978 to 1985 chip partitioning, costs and historical context.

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

A Forth word names one instruction or a sequence of instructions. Many field combinations have the same effect. The fields form 4,960 distinct non-port instructions. Fifty-eight of those instructions have baseword names. The 64-bit system uses 429 of them (counted by the target `profile`). The cross-compiler and the on-machine peephole optimizer synthesize the unnamed instructions. Each compiler steps a symbolic model of the machine on two or three adjacent instructions and emits the single instruction with that combined effect. One instruction is minimal for that window. The compilers do not use a hand-written rule table. `MODEL.md` describes every field.

## The numbers

Named targets in the build print and check every figure below.

### The CPU (`gates`)

`cmake/gates.cmake` runs every CPU through the same Yosys synthesis pass:

- **Gate unit:** Yosys maps logic to two-input NANDs (1 gate), inverters (0.5 gates) and D flip-flops (4 gates). Original 1970s chips used hand-drawn NMOS pass-transistor layouts (~8,500 transistors on the Z80 die and 68,000 with microcode ROM on the 68000, roughly four times denser than standard-cell CMOS).
- **Registers (counted):** Yosys maps every CPU's registers to flip-flops: Hexaforth's five top-of-stack cells (`T`, `N`, the cell under `N`, `R` and the cell under `R`), program counter and stack pointers, alongside the full register files of `tv80` and `fx68k`.
- **Memories (excluded):** Yosys reports RAM and ROM blocks separately on every CPU. Hexaforth excludes the two stack RAMs below its five counted registers (256 cells deep by default for cooperative tasks, 1KB at 16 bits, parameterized by `DEPTH` in `rtl/hexaforth.v`). `fx68k` excludes its microcode and nanocode ROMs.
- **Dedicated stack ports:** Separate SRAM ports serve those two stack RAMs on the model of the Novix NC4016 and J1a. Stack accesses do not contend with main memory (a Z80 or 68000 keeps its stack in main RAM).
- **Datapath width and multiplier:** The 7,593-gate 16-bit CPU includes a three-cycle hardware multiplier (absent on the Z80) and matches the 68000's 16-bit ALU and 16-bit data bus (the 68000 sequences 32-bit operations in two passes through its 16-bit ALU). The 16,762-gate 32-bit CPU provides a single-pass 32-bit ALU, barrel shifter, multiplier and 32-bit bus in 72% of `fx68k`'s gates.

| CPU | Gates |
|---|---|
| hexaforth, 16-bit cells | 7,593 |
| hexaforth, 16-bit cells without multiplier | 6,575 |
| Z80 (`tv80`) | 9,868 |
| 68000 (`fx68k`) | 23,423 |
| hexaforth, 32-bit cells | 16,762 |
| hexaforth, 64-bit cells | 42,978 |

`gates` also synthesizes the 16-bit raster video scanout, the 16-bit cut-through parcel ring stations in `rtl/soc.v`, and the zero-RAM 40-pin bit-slice CPU and companion ULAs in `rtl/soc_ula.v` through the same pass:

| Module | Gates |
|---|---|
| `hf_video` (512 by 342 @ 60.15 Hz scanout) | 638 |
| `hf_ring_host` (16-bit host adapter; 3 queue RAMs excluded) | 2,214 |
| `hf_ring_term` (UART console station) | 981 |
| `hf_ring_disk` (1KB block disk station) | 1,271 |
| `hf_ring_kbd` (PS/2 Set-2 keyboard station; 1 table ROM excluded) | 1,637 |
| `hf_ring_mouse` (5-wire quadrature mouse station) | 2,068 |
| `ula_slice4` (40-pin 4-bit datapath slice ULA; 0 RAMs, 37+2 pins) | 989 |
| `ula_ctrl` (40-pin workstation control ULA; 0 RAMs, 37+2 pins) | 855 |
| `ula_video` (40-pin split-VRAM 370p60 / 525i CRT ULA; 0 RAMs, 38+2 pins) | 983 |
| `ula_ring_host` (40-pin 2-bit ring host ULA; 0 RAMs, 38+2 pins) | 981 |
| `ula_ring_tap2` (10-pin 2-bit cut-through parcel ring tap; 0 RAMs) | 945 |
| `ula_hf8_ctl` (40-pin 8-bit peripheral control ULA; 0 RAMs, 38+2 pins) | 842 |
| `ula_hf8_dp` (40-pin 8-bit peripheral datapath ULA; 0 RAMs, 38+2 pins) | 939 |
| `ula_ring_io` (40-pin 2-bit ring + serial/MFM I/O ULA; 0 RAMs, 38+2 pins) | 985 |
| `ula_periph` (40-pin nibble-serial 16-bit peripheral ULA; 0 RAMs, 38+2 pins) | 9,359 |

All seven 1979 workstation and peripheral station ULA designs (`ula_slice4`, `ula_ctrl`, `ula_video`, `ula_ring_host`, `ula_hf8_ctl`, `ula_hf8_dp` and `ula_ring_io`) stay under 1,000 gates each for 1978 to 1979 single-layer-metal 40-pin master slices (`doc/hardware.md`). `ula_hf8_ctl`, `ula_hf8_dp` and `ula_ring_io` execute unmodified 16-bit Hexaforth control words across an 8-bit cell datapath in 3 to 4 clocks (`ula_station8` in `rtl/ttl_parts.v` and `rtl/soc_ula.v`). One universal 2,048-byte Forth peripheral ROM drives the RS-232 UART, 19-wire Shugart SA850 8-inch floppy, PS/2 keyboard, 5-wire quadrature mouse, and live `OP_POKE`/`OP_CALL` `2114A` RAM hot-patching (`forth/periph8.fs`, `periph8-rom`, `verilog-rom-ula-hf8`, 1,890 code bytes plus 158 table bytes). `ula_periph` consolidates the peripheral station onto one mid-1980s 40-pin ULA and executes 16-bit cells 4 bits per clock at 19.48 clocks per instruction across the differential cases (`verilog-cases-ula-periph`) and 25.39 clocks per instruction across the nucleus session (`verilog-session-ula-periph`) from a universal 1,890-byte Forth ROM (`forth/periph.fs`, `periph-rom`, `verilog-rom-ula-periph`).

### Drawing speed against QuickDraw (`bench-draw`, `bench-m68k`)

`bench/draw.fs` times three drawing loops on a blank display:

- **`text`:** `draw-chars` draws a 48-character string 300 times at `(64, 40)` in the 8-by-16 `mono` strike font (`forth/mono.fs`, 14,400 characters).
- **`fills`:** `pat-rect` fills a 400-by-200 rectangle 100 times at `(10, 10)` with the 50% `gray` pattern.
- **`scrolls`:** `scroll-rect` scrolls a 400-by-256 rectangle 30 times at `(20, 20)` up by 16 pixels, computes the exposed region difference, and erases the exposed strip to white.

`bench-draw` runs compiled Forth (`forth/display.fs`, `forth/region.fs`) on the Verilog CPUs in `srcCopy` text mode (`text-or = 0`). An instruction on the 16-bit Verilog CPU at `LAT=1` averages 1.35 clocks drawing text, 1.06 clocks filling and 1.16 clocks scrolling. Every instruction takes one base clock. A memory read or a shift adds one clock. A multiply adds two clocks.

`bench-m68k` fetches Bill Atkinson's Macintosh QuickDraw 68000 assembly, translates the Lisa Workshop sources with `bench/m68k/lisa.c`, and runs the same three loops through `DrawText`, `FillRect` and `ScrollRect` on Musashi (`bench/m68k/qdglue.s`, `bench/m68k/run68k.c`). `run68k` builds a Macintosh `FontRec` with QuickDraw's optional per-glyph height table from `forth/mono.fs`. `run68k` times both `srcCopy` text (matching `bench/draw.fs`) and `InitPort`'s `srcOr` direct-to-screen fast path, and compares all 175,104 pixels of the 512 by 342 framebuffer against the 16-bit reference VM after each loop (0 differing pixels at all three stages). Both Musashi and `rtl/tb.cpp` model an uncontended memory bus.

The first table reports clocks in millions for QuickDraw on the 68000 and for the Verilog CPUs at `LAT=1` and `LAT=2`:

| Work | 68k copy (M clk) | 68k srcOr (M clk) | 64b LAT=1 (M clk) | 64b LAT=2 (M clk) | 32b LAT=1 (M clk) | 32b LAT=2 (M clk) | 16b LAT=1 (M clk) | 16b LAT=2 (M clk) |
|---|---|---|---|---|---|---|---|---|
| text | 27.55 | 21.94 | 6.83 | 8.81 | 8.10 | 10.48 | 8.69 | 11.27 |
| fills | 7.26 | 7.26 | 2.83 | 3.44 | 3.33 | 4.06 | 4.35 | 5.34 |
| scrolls | 4.53 | 4.53 | 1.68 | 2.19 | 2.07 | 2.68 | 2.70 | 3.51 |
| total | 39.33 | 33.73 | 11.34 | 14.44 | 13.50 | 17.22 | 15.75 | 20.12 |

The second table reports wall-clock time in seconds with every CPU clocked at 8 MHz, plus the 16-bit `LAT=1` CPU at its 1.2 MHz demo floor:

| Work | 68k copy (s) | 68k srcOr (s) | 64b LAT=1 (s) | 64b LAT=2 (s) | 32b LAT=1 (s) | 32b LAT=2 (s) | 16b LAT=1 (s) | 16b LAT=2 (s) | 16b 1.2MHz (s) |
|---|---|---|---|---|---|---|---|---|---|
| text | 3.44 | 2.74 | 0.85 | 1.10 | 1.01 | 1.31 | 1.09 | 1.41 | 7.24 |
| fills | 0.91 | 0.91 | 0.35 | 0.43 | 0.42 | 0.51 | 0.54 | 0.67 | 3.63 |
| scrolls | 0.57 | 0.57 | 0.21 | 0.27 | 0.26 | 0.34 | 0.34 | 0.44 | 2.25 |
| total | 4.92 | 4.22 | 1.42 | 1.80 | 1.69 | 2.15 | 1.97 | 2.51 | 13.13 |

One call on the 1.2 MHz 16-bit CPU at `LAT=1` takes 24.1 ms for a 48-character line of text, 36.3 ms for a 400-by-200 gray pattern fill, and 75.1 ms for a 400-by-256 region scroll (against 11.5 ms in `srcCopy` or 9.1 ms in `srcOr`, 9.1 ms, and 18.9 ms on the 8 MHz 68000).

### Atkinson dither against a 68000 (`bench-dither`, `bench-io`, `bench-m68k`)

`bench-dither` and `bench-m68k` both dither the 512 by 512 Mandrill. `bench_check` compares every output pixel against the reference C dither before printing a figure:

- **Hexaforth (`bench/dither.fs`):** The timed run on the Verilog CPU parses the TIFF header and directory tags, reads the file in 1KB blocks through the OS block words into a sliding window, multiplies RGB weights, and writes the dithered bitmap into RAM. `cells-move` shifts partial rows across block boundaries. The `dither only` rows subtract the TIFF read clocks from `bench-io` to match `bench-m68k`'s in-memory start.
- **68000 (`bench/m68k/run68k.c`):** The C harness unpacks the TIFF and precomputes three 512-byte RGB weight tables into flat RAM before starting Musashi's clock. Musashi then times hand-written 68000 assembly dithering from RAM to RAM. Both Musashi and `rtl/tb.cpp` model an uncontended memory bus and do not subtract video-scanout cycles.
- **Block transfer timing (`rtl/tb.cpp`, `bench/tb-disk.fs`):** Each block read or write costs the Verilog CPU the OS block words and a 9-byte port command. The test bench copies the 1KB block directly between disk and memory and does not simulate a drive wait. `demo-time` measures wall-clock time with a 40 KB/s floppy throttle separately on QEMU.
- **1984 DRAM (`doc/hardware.md`):** An 8 MHz 68000 uses roughly half of its four-clock (500 ns) bus cycle for address setup and strobes (`S0`, `S1` and `S7`) and required sixteen 150 ns `4164-15` 64K-by-1 DRAMs (256 to 260 ns cycle time, ~3.8 MHz) in the Macintosh 128K. That 3.6 to 3.8 MHz DRAM cycle runs the 16-bit 28.7M-clock dither in 7.5 to 7.9 seconds alongside the 8 MHz 68000's 7.90 seconds.
- **1980 to 1984 static RAM (`doc/hardware.md`):** Sixteen 1984 100 ns `HM6264-10` 8K-by-8 static RAMs complete one access per 125 ns clock across 128KB at 8 MHz (as on the 8 MHz Novix NC4016 in 1985). Eight 1980 70 ns `2148` 1K-by-4 static RAMs serve the two 256-cell stack RAMs with one extra cycle on two-cell drops, or sixteen in even-and-odd banks for single-cycle two-cell drops.
- **Video scanout bandwidth:** Refreshing a 512 by 342 monochrome display at 60 Hz reads 656,640 16-bit words a second (8.2% of single-clock memory slots at 8 MHz, against a third of the 1.96M four-clock bus slots on a 7.83 MHz 68000). An 833 ns cycle at the 1.2 MHz demo floor fits a 260 ns CPU DRAM access and a 260 ns video-scanout access sequentially in one clock with zero stall cycles.

The first table reports clocks in millions for one-cycle (`LAT=1`) and two-cycle (`LAT=2`) memory latency:

| Picture | 68000 (M clk) | 64b LAT=1 (M clk) | 64b LAT=2 (M clk) | 32b LAT=1 (M clk) | 32b LAT=2 (M clk) | 16b LAT=1 (M clk) | 16b LAT=2 (M clk) |
|---|---|---|---|---|---|---|---|
| colour, full size | 63.2 | 21.5 | 23.8 | 31.5 | 35.1 | 30.5 | 35.7 |
| colour, dither only | 63.2 | 20.8 | 22.8 | 30.5 | 33.8 | 28.7 | 33.4 |
| colour, half size | 40.3 | 11.7 | 13.0 | 17.4 | 19.0 | 17.4 | 20.0 |
| grayscale, full size | 31.7 | 14.8 | 16.6 | 21.2 | 24.6 | 21.4 | 26.0 |
| grayscale, dither only | 31.7 | 14.6 | 16.4 | 21.0 | 24.3 | 21.3 | 25.7 |
| grayscale, half size | 13.3 | 4.4 | 5.1 | 6.7 | 7.9 | 7.6 | 9.3 |

The second table reports wall-clock time in seconds with every CPU clocked at 8 MHz:

| Picture | 68000 (s) | 64b LAT=1 (s) | 64b LAT=2 (s) | 32b LAT=1 (s) | 32b LAT=2 (s) | 16b LAT=1 (s) | 16b LAT=2 (s) |
|---|---|---|---|---|---|---|---|
| colour, full size | 7.90 | 2.69 | 2.97 | 3.94 | 4.39 | 3.81 | 4.46 |
| colour, dither only | 7.90 | 2.60 | 2.85 | 3.81 | 4.22 | 3.59 | 4.18 |
| colour, half size | 5.04 | 1.46 | 1.62 | 2.17 | 2.38 | 2.18 | 2.50 |
| grayscale, full size | 3.96 | 1.85 | 2.08 | 2.65 | 3.07 | 2.68 | 3.24 |
| grayscale, dither only | 3.96 | 1.83 | 2.05 | 2.63 | 3.04 | 2.66 | 3.21 |
| grayscale, half size | 1.66 | 0.55 | 0.63 | 0.83 | 0.99 | 0.95 | 1.17 |

`bench-dither` runs the full-size 16-bit dithers on `forth/picture.fs` (the windowing system, the TIFF reader and the dither). A whole 32KB output bitmap in RAM does not fit alongside all preloaded applications in 128KB. `bench-view` streams the full-size dither on the complete 128KB desktop image.

### The viewer's picture (`bench-view`)

`bench/view.fs` runs on the full desktop image at all three cell widths (64, 32 and 16 bits):

- The timed run opens the TIFF on the pictures disk, spawns the background viewer task, yields with `pause` on every row, reads the TIFF in 1KB blocks from the pictures disk, and writes the dithered bitmap in 1KB blocks (32 blocks at full size, 8 at half size) to the system disk. The viewer keeps one 1KB block of the bitmap in RAM at a time.
- `bench_check` reads the 32 bitmap blocks back from the system disk image and compares every pixel against the reference dither. Per-row task switches, block-offset division and 32 block writes add 0.48M clocks (0.43M instructions) to `bench-dither` at `LAT=1` (3.87 seconds at `LAT=1` and 4.54 seconds at `LAT=2` on 16-bit at 8 MHz, or 2.74 and 3.06 seconds on 64-bit).

| Picture | 64b LAT=1 (M clk) | 64b LAT=2 (M clk) | 32b LAT=1 (M clk) | 32b LAT=2 (M clk) | 16b LAT=1 (M clk) | 16b LAT=2 (M clk) |
|---|---|---|---|---|---|---|
| colour, full size | 22.0 | 24.4 | 32.0 | 35.8 | 30.9 | 36.4 |
| colour, half size | 11.9 | 13.3 | 17.6 | 19.3 | 17.7 | 20.3 |

### Single-port RAM and live 60.15 Hz video scanout (`bench-scanout`)

`bench-scanout` runs `bench/draw.fs` and `bench/view.fs` on the full 16-bit `rtl/soc.v` system (`SINGLE_PORT=1`) with `rtl/hf_video.v` scanning out the 512 by 342 framebuffer at 60.15 Hz (15.6672 MHz dot clock, 704 by 370 frame, 658,282 display word reads per second) and `forth/ring-disk.fs` transferring every disk block over the 16-bit parcel ring. `bench_check` verifies every display and disk-bitmap pixel:

- **`8.0 MHz sp+vid` (100 ns `HM6264-10` static RAM):** Every active scanout read (`vreq`) and every CPU store (`we`) steals that clock's single memory access (`rbusy = vreq || we`).
- **`3.7 MHz sp+vid` (150 ns `4164-15` DRAM, ~270 ns cycle):** The same single-port contention runs at the Macintosh 128K's DRAM cycle rate, where 658,282 scanout reads per second take 17.8% of memory cycles. A real Macintosh 128K loses alternate bus slots during 67.2% live scan (~5.5 to 6.0 MHz effective on the 7.83 MHz 68000, or ~5.6 to 6.6 seconds on QuickDraw and ~10.5 seconds on the dither).
- **`1.2 MHz mux` (two-phase 833 ns cycle):** Two 416 ns DRAM phases inside one 833 ns clock serve video scanout in phase 0 without stalling the CPU and serve the CPU's single-port read or store in phase 1 (`rbusy = we`).

| Work | 8MHz (M clk) | 8MHz stolen (M) | 8MHz (s) | 3.7MHz (M clk) | 3.7MHz stolen (M) | 3.7MHz (s) | 1.2MHz (M clk) | 1.2MHz (s) |
|---|---|---|---|---|---|---|---|---|
| draw text | 10.04 | 1.40 | 1.26 | 11.10 | 2.48 | 3.00 | 9.30 | 7.75 |
| draw fills | 5.24 | 0.89 | 0.66 | 5.79 | 1.45 | 1.56 | 4.87 | 4.06 |
| draw scrolls | 3.09 | 0.39 | 0.39 | 3.49 | 0.80 | 0.94 | 2.91 | 2.42 |
| draw total | 18.37 | 2.68 | 2.30 | 20.37 | 4.73 | 5.51 | 17.08 | 14.23 |
| view colour own | 38.83 | 5.41 | 4.85 | 43.12 | 10.03 | 11.65 | 36.39 | 30.32 |

### 1979 40-pin bit-sliced ULA board (`bench-ula`, `ula-boot-time`, `board`)

`bench-ula` runs the same pixel-checked `bench/draw.fs` and `bench/view.fs` workloads on the under-1,000-gate 40-pin ULA chipset (`rtl/ula_slice4.v`, `rtl/ula_ctrl.v`, `rtl/ula_video.v`, `rtl/ula_ring_host.v`, `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v`, `rtl/ula_ring_io.v`, `rtl/ttl_parts.v` and `rtl/soc_ula.v`). Four `ula_slice4` DIPs (with 4-bit internal carry-lookahead and open-collector wired-AND zero outputs), one `ula_ctrl` DIP, eight `2148` stack SRAMs, four `74LS193` stack counters, transparent `74S373` address latches, `rtl/ula_video.v` and `rtl/ula_ring_host.v` (backed by one discrete `2114A` event FIFO) run on one 16-bit multiplexed `AD[15:0]` bus with `74LS245`-isolated upper-64KB video RAM (`VD[15:0]`), 1-bit neighbour-pin shifts, shift-and-add multiplies (`0` hardware `$mul` blocks) and three Forth-programmed `ula_station8` boards (`forth/periph8.fs`) on the 10-pin 2-bit parcel ring. The target `board` generates `doc/ula-board.svg` with the `MA[15]`-split 64-chip `MK4116-2` DRAM array and Yosys's gate counts for all seven ULA masks:

![The 1979 16-bit 40-pin ULA workstation main board and three strapped 2-bit parcel ring peripheral cards](doc/ula-board.svg)

- **Uncontended bit-sliced CPUs (`rtl/tb_ula.cpp`):** Four 4-bit slices complete `bench/draw.fs` in **21.11M clocks** (`11.10M` text, `6.28M` fills and `3.73M` scrolls). Eight copies of the identical `ula_slice4` DIP (32-bit cells) complete `bench/draw.fs` in **20.23M clocks** (`12.56M` text, `4.74M` fills and `2.93M` scrolls).
- **Cold ROM boot and self-hosted compilation (`ula-boot-time`):** `rtl/soc_ula.v` boots from only the 4KB ROM, reads 58 binary sectors and compiles 25 Forth source sectors over the Shugart SA850 MFM floppy station to reach the graphical desktop in **41.86M clocks** at `3.9168 MHz` on the `MA[15]`-split `MK4116-2` board (10.69 seconds, 1.99M host instructions; **42.85M clocks** / 10.94 seconds on unified four-way `MK4116-2`, **42.84M clocks** / 10.94 seconds on single-bank `4164-15` or `Intel 2118-3`, and **43.81M clocks** / 16.78 seconds non-interleaved at `2.6112 MHz` on `MK4116-3`). The resident symbolic peephole optimizer compiles the 33-block `Forth` menu application (`forth/term.fs`, `forth/text.fs` and `forth/winplace.fs`) in **22.28M clocks** at `3.9168 MHz` on the split-VRAM `MK4116-2` board (5.69 seconds, 2.62M host instructions; **26.01M clocks** / 6.64 seconds on single-bank `4164-15`, **26.96M clocks** / 6.88 seconds on unified four-way `MK4116-2`, and **28.85M clocks** / 11.05 seconds at `2.6112 MHz`).
- **Whole-board 16-bit ULA timings (`rtl/soc_ula.v`, `doc/hardware.md`):** `DIV=4` with `PIX_DIV=2` runs the board at `7.8336 MHz` (`55` to `100 ns` SRAM from a `31.3344 MHz` crystal). `3.92 2+2` (`DIV=4, BANK_ILV=1, SPLIT_VRAM=1, NTSC=0`) partitions sixty-four 1979 `150 ns` `MK4116-2` (`320 ns` `t_RC`) DRAMs along `MA[15]` into two `MA[0]`-interleaved 64KB buses with two `74LS245` transceivers, two upper `74LS157` muxes and three HBLANK `RAS#` refresh rows per `22.25 kHz` progressive scanline so CRT scanout stalls only `$8000..$FFFF` accesses. Strapping `ntsc=1` on the same split-VRAM `MK4116-2` board scans RS-170 `910 × 525i` half-line interlaced monochrome composite video at `3.5795 MHz` (`DIV=4, BANK_ILV=1, SPLIT_VRAM=1, NTSC=1`, `14.31818 MHz` crystal) with five HBLANK `RAS#` refresh rows per `15.734 kHz` line and completes `bench/draw.fs` in **24.84M clocks** / **6.94 seconds** (`13.61M` text, `6.95M` fills and `4.28M` scrolls) and `view colour own` in **308.57M clocks** / **86.20 seconds**. `3.92 flat` (`DIV=4, BANK_ILV=0, SPLIT_VRAM=0`) runs unified 1979 single-supply `100 ns` `Intel 2118-3` (`235 ns` `t_RC`) or 1981 single-bank `150 ns` `4164-15` DRAM. `3.92 4bk` (`DIV=4, BANK_ILV=1, SPLIT_VRAM=0`) runs unified four-way `MA[1:0]`-interleaved `MK4116-2` DRAM without `74LS245` VRAM isolation. `DIV=6` runs non-interleaved `200 ns` `MK4116-3` (`375 ns` `t_RC`) DRAMs at `2.6112 MHz`. `DIV=13` runs two memory phases per `1.2052 MHz` clock on 1979 5 µm CMOS arrays without video-scanout stalls. `doc/hardware.md` tabulates the 25-gate, 6-pad critical path, RS-170 `525i` `P4` and `P39` phosphor tradeoffs and 1979 RAM pricing across those tiers. `view colour own` also times all 803 serial MFM sector reads and writes (`14` `sys_clk` cycles per flux bit and 8-sector rotational waits) through the Forth-programmed Shugart SA850 floppy station (`forth/periph8.fs`).

| Work | 7.83MHz (M clk) | 7.83MHz (s) | 3.92 2+2 (M clk) | 3.92 2+2 (s) | 3.92 flat (M clk) | 3.92 flat (s) | 3.92 4bk (M clk) | 3.92 4bk (s) | 2.61MHz (M clk) | 2.61MHz (s) | 1.21MHz (M clk) | 1.21MHz (s) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| draw text | 11.93 | 1.52 | 13.52 | 3.45 | 13.04 | 3.33 | 14.93 | 3.81 | 14.19 | 5.43 | 11.10 | 9.21 |
| draw fills | 6.71 | 0.86 | 7.03 | 1.79 | 7.31 | 1.87 | 7.93 | 2.02 | 7.70 | 2.95 | 6.28 | 5.21 |
| draw scrolls | 4.01 | 0.51 | 4.32 | 1.10 | 4.26 | 1.09 | 4.97 | 1.27 | 4.72 | 1.81 | 3.73 | 3.10 |
| draw total | 22.65 | 2.89 | 24.87 | 6.35 | 24.62 | 6.28 | 27.83 | 7.10 | 26.61 | 10.19 | 21.11 | 17.52 |
| view colour own | 308.57 | 39.39 | 308.57 | 78.78 | 308.57 | 78.78 | 312.32 | 79.74 | 312.32 | 119.61 | 308.57 | 256.04 |

### TIFF loading and disk block writes (`bench-io`)

`bench/io.fs` isolates the disk and sliding-window work from dithering on the full desktop image at one-cycle (`LAT=1`) and two-cycle (`LAT=2`) memory latency. `bench_check` verifies the last row read of each TIFF in memory and all 32 blocks written back to the system disk:

| Work | Blocks | 64b LAT=1 (clk) | 64b LAT=2 (clk) | 32b LAT=1 (clk) | 32b LAT=2 (clk) | 16b LAT=1 (clk) | 16b LAT=2 (clk) |
|---|---|---|---|---|---|---|---|
| colour TIFF read (768KB) | 771 | 693,325 | 951,806 | 1,036,086 | 1,391,847 | 1,715,091 | 2,264,914 |
| grayscale TIFF read (256KB) | 257 | 160,427 | 233,538 | 161,145 | 234,252 | 159,192 | 231,801 |
| dithered bitmap write (32KB) | 32 | 10,618 | 15,127 | 10,750 | 15,262 | 10,788 | 15,314 |

- **Instruction counts:** The colour TIFF read executes 591,091 instructions on 64-bit, 885,209 on 32-bit and 1,466,924 on 16-bit. The grayscale TIFF read executes 133,529 instructions on 64-bit, 134,249 on 32-bit and 132,286 on 16-bit. The 32-block bitmap write executes 9,359 to 9,516 instructions.
- **Sliding-window copies:** A 512-byte grayscale row divides a 1,024-byte block evenly without partial-row shifts. Grayscale read time stays flat across cell widths. A 1,536-byte colour row straddles block boundaries and shifts leftover cells with `cells-move` (5.6% of 16-bit and 3.2% of 64-bit full-size dither clocks at `LAT=1`, or 6.3% and 4.0% at `LAT=2`).
- **Block writes vs viewer streaming:** Writing all 32 bitmap blocks through `blk-write` and the 9-byte test-bench port command takes under 11,000 clocks at `LAT=1` (~337 clocks per 1KB block on 16-bit) and under 16,000 clocks at `LAT=2`. Cooperative `pause` task switching on every row and per-row block-offset division (`u/mod`) account for almost all of the 0.48-million-clock difference between `bench-view` and `bench-dither`.

### Shufflepuck Cantina (`playing-16`, `playing-32`, `playing-64`)

`bench/shufflepuck.fs` compiles `forth/shufflepuck.fs` on a machine booted from disk and times opening the game, drawing the 3D table, and running 400 deterministic frames on the counting VM (512 by 342 display on 16-bit, 768 by 576 on 32-bit and 64-bit). Each frame saves and restores the display cell columns under the puck and paddles:

| Work | 16-bit (instr) | 32-bit (instr) | 64-bit (instr) |
|---|---|---|---|
| opening (perspective tables and sprites) | 358,000 | 487,000 | 514,000 |
| drawing the 3D table | 217,000 | 316,000 | 309,000 |
| one frame, player paddle still | 6,500 | 6,100 | 5,400 |
| one frame, player paddle moving | 10,500 | 12,300 | 15,500 |

### On an FPGA (`synth`)

`synth` places and routes the 64-bit `rtl/soc.v` system (CPU, 256KB pseudo-dual-port block RAM, raster video scanout, and the 16-bit parcel ring with terminal, disk, PS/2 keyboard and quadrature mouse stations) for an 85k ECP5 at 17,539 LUTs, 1,989 flip-flops and 29.75 MHz. The 64-bit CPU dithers the full-size colour Mandrill in 0.70 seconds dither-only and 0.72 seconds with the TIFF read at 29.75 MHz (`LAT=1`).

### Code size (`examine-16`, `examine-ring-16`)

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
| The virtio and parcel-ring input drivers | 31 | 818 |
| Files on the disks, found by label, and the boot's console | 62 | 1,800 |
| The compiler's peephole, on the machine | 113 | 3,690 |
| Everything | 1,727 | 43,338 |

The dictionary has 702 names in 6,622 bytes at five bits per character. Replacing `forth/port-disk.fs` in the 4KB ROM with the 16-bit parcel-ring block driver (`forth/ring-disk.fs`) brings the ROM kernel to 3,828 of 4,096 bytes (`examine-ring-16`). The prebuilt image does not include the games on the third floppy. `playing-16`, `playing-32` and `playing-64` measure `forth/shufflepuck.fs` from that floppy. A machine booted from disk (`demo-boot-16`, `demo-boot`) compiles a game from the menu and frees the game's working memory on close.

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
| The compiler | `: :noname ] [ immediate create does> variable constant , c, w, s, compile, literal 2literal postpone recurse exit ' inline: join-rules`, and `if else then ahead begin again until while repeat do ?do loop +loop leave`. `;` belongs to the peephole optimizer after the kernel. A machine with a display also includes `[']` in the ROM |
| The dictionary | `forth chain its-chain sfind >key samename? here allot dp cp` |
| Errors | `catch throw -throw` |
| Tasks | `up sbase spawn pause` |
| Blocks | `blk 'blk-read 'blk-write` |

The upper half of page 0 is outside the ROM and has nucleus words that the machine first uses after loading the system into memory: `words`, `name>`, `2rot`, `fill`, `cmove>`, and the double-cell words `dabs d>s d= d< du< d- d0< d0= d2/`. Keeping those words outside the ROM leaves room in the 4KB ROM for the boot disk driver. Each machine target has its own driver file.

## Running it

Building needs CMake and either Homebrew or apt. The CMake configure step runs `brew install` (or `apt-get install` as root) for any missing program or library among the dependencies listed in `cmake/needs.cmake` (QEMU, Verilator, SDL2, Yosys, LLVM and others). `cmake -DINSTALL_NEEDED=OFF` checks and reports missing dependencies and does not install anything.

    cmake -S . -B build/cmake
    cmake --build build/cmake --target demo                 # the desktop, on QEMU
    cmake --build build/cmake --target demo-boot            # from ROM and disk: compiles each application when picked
    cmake --build build/cmake --target demo-boot-16         # the same, on the 16-bit machine
    cmake --build build/cmake --target verilog-demo             # the desktop on rtl/soc.v in an SDL2 window
    cmake --build build/cmake --target verilog-demo-boot-16     # the 16-bit ROM cold boot on rtl/soc.v in SDL2
    cmake --build build/cmake --target verilog-ula-demo-boot-16      # the 16-bit ROM cold boot on the 40-pin ULA board in SDL2
    cmake --build build/cmake --target verilog-ula-demo-boot-ntsc-16 # the same on RS-170 525i composite + P4 paper-white CRT
    cmake --build build/cmake --target quick                    # tests on the reference VM alone (also the default target)
    cmake --build build/cmake --target check                    # every test
    cmake --build build/cmake --target bench                    # the benchmarks, on the Verilog CPU
    cmake --build build/cmake --target gates                    # the gate counts
    cmake --build build/cmake --target board                    # remakes doc/ula-board.svg from the gate counts

`demo` throttles QEMU to one million instructions a second (~1.2 MHz) and a 40 KB/s 8-inch floppy, and draws each pixel at twice actual size. `verilog-demo`, `verilog-demo-boot`, `verilog-demo-16` and `verilog-demo-boot-16` open an SDL2 window connected directly to `rtl/soc.v`'s raster video scanout, PS/2 Set-2 keyboard, 5-wire quadrature mouse, ring block disks and stdio UART console (`rtl/tb_sdl.cpp`). `verilog-ula-demo-16` and `verilog-ula-demo-boot-16` run the same SDL2 harness against the 16-bit multiplexed-bus board (`rtl/soc_ula.v`) at `3.9168 MHz` (`15.6672 MHz ÷ 4`) with `MA[15]`-split `74LS245`-isolated `MK4116-2` video RAM, `MA[0]` bank-precharge interleaving, HBLANK `RAS#` refresh and hardware MFM floppy pacing, and reconstruct the display directly from the external `vde`, `vid_px`, `hsync`, `vsync` and `csync_n` pins of the 40-pin video ULA (`rtl/ula_video.v`). `verilog-ula-demo-ntsc-16` and `verilog-ula-demo-boot-ntsc-16` strap `ntsc=1` (`14.31818 MHz ÷ 4 = 3.5795 MHz`) for RS-170 `910 × 525i` half-line interlaced monochrome composite video on a simulated `P4` paper-white CRT monitor. `F11` and `--phosphor` cycle the SDL2 window live across `digital`, `p39` green, `p4` paper-white and `p3` amber CRT phosphor models swept at a wall-clock `59.94 Hz` field rate. `F12` and `--raw-crt` switch the window between tear-free coherent frame latching and the raw CRT scanout beam. CMake stores these configure-time settings until reconfigured:

| Setting | Meaning | Default |
|---|---|---|
| `MIPS` | QEMU millions of instructions per second (empty runs as fast as the host) | 1 |
| `RTL_MHZ` | `verilog-demo*` clock rate in MHz (empty runs as fast as the host) | 1.2 |
| `ULA_MHZ` | `verilog-ula-demo*` clock rate in MHz (empty runs as fast as the host) | 3.9168 |
| `ULA_PHOSPHOR` | `verilog-ula-demo*` CRT phosphor override (`digital`, `p4`, `p39` or `p3`) | empty (`digital` / `p4`) |
| `DISK` | `demo*` and `verilog-demo*` disk throughput in KB/s (empty runs at full host speed) | 40 |
| `SCALE` | QEMU `ramfb` pixel scale factor | 2 |
| `RTL_SCALE` | `verilog-demo*` SDL2 window scale factor in logical points | 1 |
| `KERNEL` | QEMU assembly kernel (`hexaforth` or `hexaforth-fast`) | `hexaforth` |
| `STRICT` | halt the kernel on an out-of-range memory fetch or store | `OFF` |

    cmake -DMIPS= -DRTL_MHZ= -DULA_MHZ= -DDISK= -DSCALE=1 build/cmake         # as fast as the host, at actual size
    cmake -USCALE -URTL_SCALE -UMIPS -URTL_MHZ -UULA_MHZ -UDISK build/cmake   # back to the defaults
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
| `rtl/` | synthesizable Verilog systems (`rtl/soc.v` for FPGAs and `rtl/soc_ula.v` for the 1979 40-pin ULA board with `rtl/ula_slice4.v`, `rtl/ula_ctrl.v`, `rtl/ula_video.v`, `rtl/ula_ring_host.v`, `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v`, `rtl/ula_ring_io.v` and `rtl/ttl_parts.v`), tested in Verilator and placed and routed for an ECP5 FPGA by `synth` |

Build options such as `KERNEL`, `kernel_size` and `build/kernel/` call those three assembly programs kernels because QEMU boots them. "The kernel" means the first 4KB of the Forth image everywhere else in the tree.

The operating system is Forth under `forth/`. The cross-compiler in `forth/cross.fs` is also Forth. The tests, inspection tools and benchmarks are C. CMake builds all three cell widths (64, 32 and 16 bits).

### The cross-compiler (`forth/cross.fs`)

gforth runs `forth/cross.fs` to build the nucleus image:

- `cross.fs` divides code into 4,096-instruction pages. Branches are page-relative. Calls within a page or into page 0 take one instruction. Calls to other pages go through an execution token.
- Its peephole optimizer combines adjacent instructions into one instruction wherever one does the same work. `util/fuse.h` steps the machine on symbolic terms (`vm_step.h`, the same step function `vm.c` executes on concrete cells) and checks every replacement on `vm.c` before emitting it.
- `bench/shorter.c` searches straight-line runs and loop bodies for shorter instruction sequences (`doc/superoptimizations.md`) and verifies each replacement on `vm.c`.
- Headerless words retain their names as labels for the disassembler and profiler. `cross.fs` inlines small words whenever the inlined instructions do not exceed the length of a call.

### The nucleus

The nucleus provides an interactive Forth prompt, an interpreter and compiler, `create` and `does>`, `catch` and `throw`, comments, a flat typed file system across floppies (`forth/files.fs`, `doc/disk.md`), five-bit-per-character dictionary names, and cooperative tasks that each own a slice of both stacks. `forth/files.fs` scopes private definitions to each loaded source file and writes their names to disk for the decompiler. Compiled definitions run directly on the hardware program counter without a virtual instruction pointer or a software `NEXT` loop (`UNDERSTANDING.md`). Page-local and page-0 calls compile to one two-byte instruction and match 16-bit direct-threaded cell density at native hardware speed. Code compiled on the machine at boot, from the menu or at the prompt runs through the nucleus's own peephole optimizer (`forth/join.fs`, `forth/compose.fs`):

- The optimizer steps two or three instructions on a symbolic model of the machine to combine them into one two-byte control word.
- The optimizer folds constant arithmetic by running the operation and applies generated rules from `forth/folds.fs`.
- The optimizer compiles single-instruction variable accesses and inlines small words.
- The optimizer folds `;` returns into bit 12 of a preceding ALU instruction in zero extra bytes.

### The desktop

The desktop draws in the style of QuickDraw onto a one-bit-per-pixel display in main memory, with transfer modes, patterns, `copy-bits`, a drawing port per window, proportional strike fonts and clipping regions. The window manager repaints a window only where it is visible and out of date. Drawing words keep working values on the stacks. `copy-bits` and `draw-chars` save their state on re-entry for clean restarts after an interruption. Two-ended arena allocation manages persistent window records, front-window buffers, single-call scratch blocks and background task workspaces without heap fragmentation (`halloc`, `hgive`, `with-room` and `hwork`). The desktop includes seven programs:

- **Forth** runs an interactive prompt in the compiler task while the rest of the desktop runs.
- **Editor** edits 16-by-64-character disk blocks, saves them to disk and loads them as Forth.
- **Words** browses and decompiles every dictionary word in two passes over live RAM (`forth/see.fs`). The decompiler reconstructs `if`/`else`/`then` and loops and formats single-instruction variable accesses as `name @` or `name !`. The decompiler also expands fused control words into bold Forth phrases (`forth/fused.fs`) and loads file-private names from disk one block at a time. Clicking an underlined call opens that target word with a `Backspace` history stack. Pointing at any decompiled token decodes the instruction's 16-bit hardware fields in a live overlay.
- **Mandrill** streams a TIFF from disk in a background task one 1KB block at a time and switches via the `Picture` menu between Atkinson dithering and 16-level gray through Bayer or blue-noise masks.
- **Calculator** evaluates stack arithmetic from keys or pointer clicks.
- **HexaPaint** implements an eight-tool, eight-pattern bitmap editor in 2,292 bytes (`forth/paint.fs`, 54 words, 1,146 instructions):
  - Tools cover a Bresenham-connected pencil, 4-by-4 pattern brush and 12-by-12 eraser, plus live rubber-banded line, rectangle, filled rectangle, oval and filled oval across eight 8-by-8 patterns.
  - The `'run` vector routes the shape rasterizers to the screen during a drag preview and to the off-screen canvas on release.
  - Sending the window behind another flushes a dirty canvas to disk and frees the canvas RAM (`hgive`).
  - Exposing `clip-rows` on that background window reads only the intersecting disk blocks into a 1KB scratch buffer and blits those rows through `copy-bits` without reloading the canvas.
- **Shufflepuck Cantina** runs a full-screen 3D air-hockey game compiled from `forth/shufflepuck.fs` on the games floppy when picked from the menu.

### The CPU and raster video (`rtl/hexaforth.v`, `rtl/hf_mem.v`, `rtl/hf_video.v`)

The Verilog CPU follows the J1a organization with top-of-stack cells in flip-flops, deeper stack cells in two dedicated small RAMs, and multi-cycle shifts, memory reads and multiplies:

- `rtl/hf_mem.v` maps main memory to one write port and one shared read port (`1W + 1R` block RAM on an FPGA). `rtl/hf_video.v` scans out the monochrome framebuffer onto `hsync`, `vsync`, `vde` and `vid_px` by borrowing one read cycle every `W` active pixels (`rbusy`). `SINGLE_PORT=1` models single-port SRAM or DRAM contention across scanout reads, CPU stores and instruction fetches. `MUXED=1` models two memory phases inside one 833 ns 1.2 MHz clock period. Scanout uses phase 0 and does not stall the CPU in phase 1.
- `rtl/hexaforth.v` registers the memory read and write addresses and fetches the next instruction in parallel with the current instruction's ALU pass. Memory access time and ALU delay therefore do not add in series.
- The two-cycle memory mode registers the fetched instruction and 28 predecoded mux-select bits in `ir` before the datapath and gives RAM the full clock period (`LAT=2`).
- `HF_KROM` maps the kernel to a zero-wait ROM that saves jumps the extra cycle of two-cycle memory.

### The parcel ring (`rtl/hf_ring_host.v`, `rtl/hf_ring_tap.v`, `rtl/ula_ring_host.v`, `rtl/ula_ring_tap2.v`, `rtl/ula_ring_io.v`)

`rtl/soc.v` connects peripheral stations in a unidirectional point-to-point parcel loop (`host -> term -> disk -> kbd -> mouse -> host`, `doc/hardware.md`):

- **Point-to-point links:** Each hop in `rtl/soc.v` has 16 parcel data lines, an end-of-frame `last` bit, `valid` and `ready`. `rtl/soc_ula.v` serializes the identical 16-bit parcel protocol across a 10-pin 2-bit link (`2` data lines, `last`, `valid` and `ready` each way, 8 clocks per parcel) through `rtl/ula_ring_host.v` and `rtl/ula_ring_io.v` without changing any Forth driver. Every link has one sender and one receiver. No station shares a tri-state bus or decodes global address lines.
- **Cut-through tap and switchless enumeration:** Every station in `rtl/soc.v` wraps `rtl/hf_ring_tap.v`. Every station in `rtl/soc_ula.v` runs `rtl/ula_ring_io.v`. Each tap forwards frames addressed to other stations in one hop and injects local frames between passing frames. The host sends an `OP_ENUM` frame with payload `1` on reset. Each tap latches its station ID from that payload and forwards `ID + 1` to the next station without DIP switches or fixed slot wiring.
- **Hardware console bridge and device cells:** `rtl/hf_ring_host.v` and `rtl/ula_ring_host.v` bridge the CPU console ports (`0xf1`, `0xe0` and `0xe1`) directly to station 1 with credit flow control (`16` bytes on `rtl/hf_ring_host.v` and `2` bytes on `rtl/ula_ring_host.v`). The 4KB ROM console and serial `ipl` loader run unchanged before any ring driver loads. Forth drivers reach the ring through device cells `$5f0` through `$5f7` (`forth/ring.fs`, `forth/ring-disk.fs`, `forth/virtio-input.fs`).
- **Peripheral stations:** `rtl/soc.v` uses hardwired RTL stations (`rtl/hf_ring_term.v`, `rtl/hf_ring_disk.v`, `rtl/hf_ring_kbd.v` and `rtl/hf_ring_mouse.v`). `rtl/soc_ula.v` replaces every peripheral station with three identical Forth-programmed `ula_station8` boards (`rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v`, `rtl/ula_ring_io.v` and `forth/periph8.fs`, consolidated onto one chip in `rtl/ula_periph.v` and `forth/periph.fs`) without changes to the host CPU or the Forth drivers (`doc/hardware.md`).

### Whole-machine Verilator simulation (`rtl/soc.v`, `rtl/soc_ula.v`, `rtl/tb_sdl.cpp`, `rtl/tb_soc.cpp`)

Verilator compiles `rtl/soc.v` and `rtl/soc_ula.v` into cycle-accurate whole-machine executables for automated tests (`rtl/tb_soc.cpp`), contended benchmarks (`bench-scanout`, `bench-ula`) and interactive SDL2 desktop sessions (`rtl/tb_sdl.cpp`):

- **Pin-level I/O:** `rtl/tb_sdl.cpp` and `rtl/tb_soc.cpp` drive `rtl/soc.v` and `rtl/soc_ula.v` through their top-level pins. The harnesses clock 11-bit PS/2 Set-2 frames with odd parity onto `ps2_clk` and `ps2_data`, step two-axis Gray-code quadrature pulses on `mx_a`, `mx_b`, `my_a`, `my_b` and `m_btn`, throttle 16-bit floppy words on `disk_*`, and bridge terminal bytes on `tx_*` and `rx_*`. `rtl/tb_sdl.cpp` writes dirty drive-0 blocks back to the disk image on exit.
- **1979 40-pin ULA workstation board (`rtl/soc_ula.v`, `rtl/ula_slice4.v`, `rtl/ula_ctrl.v`, `rtl/ula_video.v`, `rtl/ula_ring_host.v`, `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v`, `rtl/ula_ring_io.v`, `rtl/ttl_parts.v`):** `rtl/soc_ula.v` wires four 40-pin 4-bit Datapath Slice ULAs, one 40-pin Control ULA, eight `2148` `1K×4` stack SRAMs, four `74LS193` stack counters, `74S373` transparent address latches, single-port 128KB memory, `rtl/ula_video.v` and `rtl/ula_ring_host.v` (paired with one discrete `2114A` and `74LS393` event FIFO) across one shared 16-bit multiplexed `AD[15:0]` bus, plus three `ula_station8` peripheral boards running `forth/periph8.fs` on the 10-pin 2-bit ring (8N1 RS-232 UART, 19-wire Shugart SA850 MFM floppy with 3:1 sector interleave, and PS/2 keyboard plus 5-wire quadrature mouse). The identical unparameterized `rtl/ula_slice4.v` and `rtl/ula_ctrl.v` modules also build 8-slice 32-bit and 16-slice 64-bit CPUs (`rtl/tb_ula.cpp`). `rtl/ula_video.v` divides the crystal onto `clk_out` (`DIV=4`, `DIV=6` or `DIV=13`) and scans out 512 by 342 video in either `22.25 kHz` progressive `370p60` TTL mode (`ntsc=0`) or `15.734 kHz` RS-170 `525i` half-line interlaced monochrome composite mode (`ntsc=1`, `csync_n`). `rtl/ula_ring_host.v` hosts the 10-pin 2-bit parcel ring and streams input events through the external `2114A` SRAM. `gates` verifies under-1,000-gate counts, zero internal RAM blocks, zero hardware multipliers, zero transparent latches and at most 38 signal pins plus `VCC` and `GND` on all seven 1979 40-pin workstation and station ULA designs.
- **Interactive desktop and cold ROM boot:** `verilog-ula-demo-16` and `verilog-ula-demo-boot-16` run the 16-bit 40-pin ULA board (`rtl/soc_ula.v`) at 3.92 MHz (`370p60` TTL) with physical MFM floppy pacing. `verilog-ula-demo-ntsc-16` and `verilog-ula-demo-boot-ntsc-16` run the same board at 3.58 MHz (RS-170 `525i` composite on a simulated `P4` paper-white phosphor CRT). `verilog-demo-16` and `verilog-demo-boot-16` run the 16-bit single-port `rtl/soc.v` machine (128KB RAM, 512 by 342 @ 60.15 Hz `rtl/hf_video.v` scanout) at 1.2 MHz and a 40 KB/s floppy rate. All `-boot-16` targets start with only the 4KB `forth/ring-disk.fs` ROM in memory and compile the desktop and menu applications over the parcel ring from floppy blocks. `verilog-demo` and `verilog-demo-boot` run the 64-bit 768 by 576 `rtl/soc.v` machine the same way.
- **Raster scanout, phosphor CRT simulation and SDL2 presentation:** `rtl/hf_video.v` and `rtl/ula_video.v` run full raster scanout and memory cycle-stealing on every clock and double-buffer completed fields on `vsync`. `rtl/tb_sdl.cpp` runs Verilator on a dedicated worker thread and publishes packed 1-bit framebuffers and UART/PS/2/mouse rings without locks to the main SDL2 UI thread. `rtl/tb_sdl.cpp` latches coherent frames on dirty `key` and `key?` polls (`0xe0` and `0xe1`, matching QEMU's `ramfb` bridge) and quiescent vertical blanks by default to avoid mid-refresh strobe across floppy reads. `F11` and `--phosphor` sweep `P4` paper-white, `P39` long-persistence green and `P3` amber monochrome CRT phosphors at a wall-clock `59.94 Hz` field rate with `14 MHz` analog low-pass filtering, vertical Gaussian beam spot overlap and `525i` per-field decay. `F12` and `--raw-crt` switch the window live to the raw CRT scanout buffer.
- **Physical hardware target:** A physical FPGA, TTL or ULA build requires board pin constraints (`.lpf` on ECP5) and a carrier PCB to wire `rtl/soc.v` or `rtl/soc_ula.v` to physical memory, a monitor, storage media, a PS/2 keyboard and a quadrature mouse.

## How it is tested

`cmake --build build/cmake --target check` runs the full test suite and prints one line per test:

- A small Forth compiler in C and `forth/cross.fs` both compile every instruction test, verify that their emitted instructions match, and run the test.
- The build compares the peephole-optimized image against an unoptimized build of the same source. Every straight-line run must leave the same state. Every call, jump and branch must reach the same target.
- The 64-bit, 32-bit and 16-bit suites check the nucleus prompt, comments and disk blocks loaded as source, clipping regions, every drawing primitive, the TIFF reader and the Atkinson dither against pixel-exact C models.
- Desktop tests drive scripted keyboard and pointer sessions against expected screen bitmaps and check Shufflepuck Cantina frame by frame against a pixel-exact C model (`test/game_test.c`).
- Each of the three assembly kernels runs 8,000 differential test cases against `vm.c`, boots the prebuilt desktop on QEMU for screen checks, and boots again from only its 4KB ROM and a floppy to verify self-hosted compilation of the desktop and menu applications.
- The 40-pin peripheral station ULAs (`rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v`, `rtl/ula_ring_io.v` and `rtl/ula_periph.v`) verify differential cases, nucleus sessions and universal 2KB Forth ROM operation across RS-232 UART, 19-wire Shugart SA850 MFM floppy, PS/2 keyboard, 5-wire quadrature mouse and live `OP_POKE`/`OP_CALL` `2114A` RAM hot-patching (`verilog-rom-ula-hf8`, `verilog-cases-ula-periph`, `verilog-session-ula-periph`, `verilog-rom-ula-periph`).
- The Verilog CPU, the 4-, 8- and 16-slice 40-pin ULA CPUs (`verilog-cases-ula-c16`, `verilog-cases-ula-c32`, `verilog-cases-ula-c64`), `rtl/soc.v` and `rtl/soc_ula.v` run the differential test cases, typed Forth sessions (`verilog-session-ula-c16`, `verilog-session-ula-c32`, `verilog-session-ula-c64`), millisecond clock checks (`verilog-ula-clock-16`), wire-level progressive `370p60` and RS-170 `525i` interlaced raster scanout comparisons against `vm.c` (`verilog-video-64`, `verilog-video-32`, `verilog-video-16`, `verilog-video-16-sp`, `verilog-ula-video-16`, `verilog-ula-video-16-split`, `verilog-ula-video-16-ntsc`, `verilog-ula-video-16-div13`), diskless bare-ROM serial loading over the ring (`verilog-ipl-ring`, `verilog-ipl-ring-16`, `verilog-ula-ipl-16`), full bare-ROM cold boot of the desktop over the ring disk with PS/2 keyboard typing, block writeback and 5-wire quadrature mouse window dragging (`verilog-desktop-ring`, `verilog-desktop-ring-16`, `verilog-ula-desktop-16`), and an SDL2 raster, phosphor CRT, mouse and PS/2 keyboard desktop self-test (`verilog-sdl-64`, `verilog-sdl-16`, `verilog-ula-sdl-16`, `verilog-ula-sdl-ntsc-16`).
- `kernel_test` verifies that every word in the kernel ROM is reachable.

`MODEL.md` specifies the machine. Every test checks the assembly kernels and the Verilog against `vm.c`. `CLAUDE.md` documents the profiling and code-size report targets (`profile`, `peephole`, `pairs`, `phrases`, `subtracts` and `examine`).

## History

Hexaforth started in 2020 to test whether a virtual machine with unencoded control-word instructions runs faster than a bytecode-decoding VM. Its instruction layout came from the Novix NC4016, the [J1](https://excamera.com/files/j1.pdf) and swapforth's J1b, and replaced the J1's single three-bit result-routing field with separate two-bit input and output fields.

## Further reading

| Document | Contents |
|---|---|
| `MODEL.md` | machine specification followed by `vm.c`, the assembly kernels and the Verilog |
| `UNDERSTANDING.md` | rationale behind the instruction fields and machine organization |
| `DESKTOP.md` | user guide and programming guide for the desktop |
| `doc/boot.md` | how the machine starts from its 4KB ROM and compiles the desktop and applications from disk |
| `doc/disk.md` | block 0's labelled file index across multiple 8-inch floppies |
| `doc/hardware.md` | 1979 to 1985 hardware realization: stack SRAMs, 40-pin package limits, under-1,000-gate bit-slice and peripheral ULAs, component and mask costs, and the 2-bit parcel ring |
| `doc/counterfactual_history.md` | 1978 to 1985 historical and economic context: CISC and microcode traps, Alto and Forth control-word roots, live RAM decompilation, the three-stage TTL-to-ULA-to-CMOS path, and width-free software migration |
| `doc/superoptimizations.md` | instruction sequences shortened by hand and by `bench/shorter.c` |
| `CLAUDE.md` | build, test and measurement targets, repository layout, and development rules |
| commit history | what each commit changed, why, and its measured cost or saving |
