# The machine as hardware

This document examines the machine as 1980-era chips: stack depth across Forth systems, stack placement in registers or external SRAM, video scanout and memory contention, package pin counts, 4-bit slice gate arrays, component and mask costs in nominal 1979 to 1982 currency, the 16-bit parcel ring, and peripheral controllers built from the same CPU. `rtl/soc.v` implements raster video scanout, memory contention and the 16-bit parcel ring in Verilog. `rtl/soc_ula.v` simulates the 1979 16-bit multiplexed-bus workstation board built from four 40-pin 4-bit Datapath Slice ULAs (`rtl/ula_slice4.v`), one 40-pin Control ULA (`rtl/ula_ctrl.v`), discrete `2148` stack SRAMs, `74LS193` stack counters and `74S373` address latches (`rtl/ttl_parts.v`), single-port 128KB memory, the zero-RAM 40-pin video and ring companion ULA (`rtl/ula_vid_ring.v`), and the 10-pin 2-bit parcel ring (`rtl/ula_ring_tap2.v`). `rtl/tb_ula.cpp` tests the same 40-pin slice and control ULAs at 16-bit (4 slices), 32-bit (8 slices) and 64-bit (16 slices) against `vm.c`. The CPU-based peripheral controllers below are hardware design notes. `doc/counterfactual_history.md` examines the 1978 to 1985 historical context behind those hardware and software choices. `MODEL.md` defines the machine.

Named targets in the build print every figure measured from this repository. Every other figure describes an external machine or component from the sources listed at the end, or follows directly from the machine definition.

## How deep a stack is

Each stack has `STACK_CELLS` cells (`MODEL.md`). Cooperative tasks share both stacks. `spawn` assigns each task a slice of each stack from a given base cell. The main task starts at the bottom of each stack. The viewer tasks and the Forth window task start at higher offsets (`view.fs`, `term.fs`). Each task uses only its assigned slice.

`memory-map-16` and the matching targets for 32-bit and 64-bit cells print peak stack usage across cold boot and the desktop: the highest cell reached on each stack, the return-stack call chain at that peak, and the nesting depth of open source files. `files.fs` keeps return-stack state across each open file. Nested `include` or `require` calls add another frame per nested file. Multi-chain dictionary lookup also saves chain heads on the stack during nested loads (`doc/dictionary.md`).

Software and hardware Forth systems allocate different stack depths:

| System | Data (cells) | Return (cells) |
|---|---|---|
| Gforth default | 16K | 15K |
| Forth-83 test floor | 32 (64 bytes at 16b) | 24 (48 bytes at 16b) |
| Forth 2012 | system-defined (`STACK-CELLS`) | system-defined (`RETURN-STACK-CELLS`) |
| J1 | 33 | 32 |
| WISC CPU/16 (TTL) | 256 | 256 |
| Novix NC4016 | 256 (off-chip SRAM) | 256 (off-chip SRAM) |
| Harris RTX 2000 | 256 (on-chip) | 256 (on-chip) |

- Software Forths on general-purpose computers allocate thousands of stack cells. Hardware Forths allocate around 32 or 256 cells.
- Koopman measured running Forth programs and concluded that "a stack size of 32 will eliminate stack buffer overflows for almost all programs". Koopman's deepest measured program reached 52 data-stack cells and 39 return-stack cells. Self-hosted compilation of nested source files uses deeper return stacks than steady-state application execution.
- GreenArrays processors use circular stacks that overwrite the oldest cell on overflow.

## Where the Verilog keeps a stack

`rtl/hexaforth.v` divides each stack between top-of-stack flip-flops and a backing memory:

- Flip-flops store `T`, `N` and the cell under `N` (`s3`), plus `R` and the cell under `R` (`r2`).
- Two small memories of `DEPTH` cells store the deeper entries below those five registers. Each stack memory has one synchronous write port fed from `s3` or `r2` and two asynchronous read ports (`dq4` and `dq5`, `rq3` and `rq4`). Two-cell drops refill `s3` or `r2` in one cycle.
- The registered stack depths drive the stack memory read addresses directly at the start of the cycle before instruction decode finishes. Stack memory outputs feed only the `s3`, `r2` and `N` refill paths and stay off the ALU critical path.
- Eight-bit registers track both stack depths, the depth-port target register and the test-bench comparisons (`rtl/tb.cpp`). Raising stack depth past 256 cells requires widening those registers alongside `DEPTH`.

`vm.c` and the AArch64 kernels keep both stacks in host memory sized by `STACK_CELLS`.

## What a deeper stack costs

Both stacks together store twice `STACK_CELLS` cells:

| Cell (bits) | 256 deep (bits) | 512 deep (bits) |
|---|---|---|
| 16 | 8,192 | 16,384 |
| 32 | 16,384 | 32,768 |
| 64 | 32,768 | 65,536 |

Hardware cost depends on where the design places those bits:

- **FPGA LUT RAM:** Yosys maps each asynchronous-read stack memory on the ECP5 (`synth`) to `16` by `4` distributed LUT RAM primitives (6 LUTs per primitive) and duplicates each stack memory to serve two independent read addresses. Doubling `DEPTH` doubles the LUT RAM count. `synth` prints total LUT usage. `nextpnr.log` breaks out distributed RAM LUTs on its opening summary lines.
- **FPGA block RAM:** One ECP5 `DP16KD` block RAM provides 512 entries of 36 bits with one write port and one synchronous read port. Serving two read addresses up to 512 cells takes two blocks per stack at 16 or 32 bits and four blocks per stack at 64 bits. Synchronous block RAM requires the next-cycle stack depth address before the clock edge and a write-to-read bypass mux when a pushed cell is popped on the next cycle. `rtl/hexaforth.v` does not implement block-RAM stacks.
- **On-chip custom SRAM:** One six-transistor static RAM bit cell equals roughly 1.5 four-transistor NAND2 gates before dual-read ports and decoders. Two 256-cell stacks exceed the transistor count of the CPU logic counted by `gates` at every cell width. Two 512-cell stacks double that area. Novix kept both stacks off-chip in 1985 because its gate array lacked room for them. The later Harris RTX 2000 integrated two 256-by-16 stacks on-chip.
- **On-chip flip-flops:** `gates` counts four gates per D flip-flop before read muxes. Two 256-cell flip-flop stacks require several times the gate count of the CPU core.
- **External SRAM chips:** Off-chip SRAM provides stack depth up to the RAM chip's capacity at constant package count. Standard 1980 static RAMs organized `1,024` by `4` bits include the `2114A` (100 to 250 ns) and Intel's 1980 `2148` (~70 ns). One `1,024` by `4` chip stores four bits of a stack at any depth from 32 to 1,024 cells and uses four chips per stack at 16 bits.

## A machine of 1980

External static RAM chips beside the CPU match 1980 component density and complete stack accesses inside one clock cycle. This layout matches the 1985 Novix NC4016 built from 1980 parts:

- CPU flip-flops store the top cells of each stack as in `rtl/hexaforth.v`.
- Dedicated external static RAM chips store the deeper cells of each stack on independent address and data buses.

The Novix NC4016 executed every non-memory instruction except long literals in one clock at up to 8 MHz because its dedicated stack bus operated "in parallel with other operations".

Asynchronous 1980 static RAM fits inside the clock cycle for the same timing reason as the LUT RAM in `rtl/hexaforth.v`. The depth register presents the stack address at the start of the cycle. The refilled value latches into `s3` or `r2` at the end of the cycle. The ALU datapath operates only on the top-of-stack flip-flops. Stack SRAM access time only needs to match main-memory instruction fetch time.

Three choices trade clock cycles against pin and chip count:

- **Two-cell drops (`!`, `2drop`):** Refilling two cells in one clock requires two simultaneous stack reads. Even-and-odd interleaved SRAM banks serve both reads in one cycle at twice the SRAM chip count and an extra stack data bus. A single SRAM bank per stack takes one extra cycle on two-cell drops (matching the two-cycle store on the Novix NC4016).
- **Main memory slower than the datapath:** `LAT=2` in `rtl/hexaforth.v` pipelines main-memory reads across two clocks and keeps single-cycle register and stack timing.
- **Stacks in main memory:** Keeping stacks in main RAM (as on the 8086 and 68000) turns every stack refill or spill into a main-memory access that contends with instruction fetches.

## Video scanout and memory contention

`rtl/hf_video.v` scans the monochrome 1-bit framebuffer from `DISP_BASE` in main memory and drives `hsync`, `vsync`, `vde` and `vid_px`:

- The 16-bit raster scans 512 by 342 active pixels inside a 704 by 370 frame at 60.15 Hz (15.6672 MHz dot rate, 32 cell reads per active line).
- The 32-bit and 64-bit rasters scan 768 by 576 active pixels inside a 960 by 600 frame at 60 Hz (34.56 MHz dot rate).
- `VNUM` and `VDEN` advance the horizontal counter by the dot-to-memory clock ratio with a fractional accumulator when `clk` runs slower than the pixel dot rate.
- `rtl/hf_mem.v` maps main memory to one pseudo-dual-port block RAM array (`1W + 1R`) on an FPGA (`SINGLE_PORT=0`). Stores use the write port in parallel with reads. Video scanout borrows the single read port for one clock every `W` active pixels (`vreq`). `rbusy` stalls CPU reads for that cycle.
- `SINGLE_PORT=1` in `rtl/soc.v` models a single-port RAM array. `rbusy` stalls CPU fetches and data reads on every active scanout read and every store (`vreq || we`) at full memory speed (`MUXED=0`). Two 416 ns memory phases fit inside one 833 ns clock period at the 1.2 MHz floor (`MUXED=1`). Phase 0 serves video scanout without stalling the CPU. Phase 1 serves the CPU's single-port read or store.
- `verilog-video-64`, `verilog-video-32`, `verilog-video-16` and `verilog-video-16-sp` reconstruct one frame from `hsync`, `vsync`, `vde` and `vid_px` and compare every pixel against `vm.c`. `bench-scanout` times `bench/draw.fs` and `bench/view.fs` under single-port contention (`gates` reports `hf-video-16`).

## Pins

External stack RAMs give a monolithic CPU three cell-wide data buses: data stack, return stack and main memory. Those three data buses require 48 data pins at 16-bit cells, 96 at 32-bit cells and 192 at 64-bit cells. Main-memory address lines and stack depth addresses add further pins. A monolithic 16-bit CPU with separate unmultiplexed buses needs roughly 80 signal pins before clock, control, console and power pins:

- All three data buses operate in the same cycle. Main memory fetches an instruction on every cycle. `>r` and `r>` read one stack RAM and write the other stack RAM in the same cycle.
- External eight-bit up/down counters beside the stack RAMs can replace the stack address pins with two step lines per stack (as on the WISC CPU/16).
- The 4KB kernel ROM shares the main-memory bus off-chip or compiles into internal combinational logic under `HF_KROM`.

Microprocessors and gate arrays of 1975 to 1985 spanned three package tiers:

| Part | Year | Pins | Package |
|---|---|---|---|
| `6502`, `Z80`, `Am2901`, `8086`, Ferranti `2C` and `5C` ULAs | 1975 to 1982 | 40 | 0.6-inch molded plastic DIP |
| `MC68000L` (later `MC68000P`) | 1979 (plastic 1981 to 1982) | 64 | 0.9-inch side-brazed ceramic DIP (3.2 inches long) |
| `68020`, Novix `NC4016`, `80386` | 1984 to 1985 | 114 to 132 | ceramic pin-grid array |

Forty pins in a 0.6-inch molded plastic DIP formed the practical commodity ceiling in 1979 to 1980. Moving past 40 pins imposed three penalties:

- **Standardized 40-pin plastic tooling:** Lead-frame stampers, epoxy molding presses, automated IC test handlers, board insertion machines and stamped leaf-spring sockets across the industry stopped at 40 pins. Intel multiplexed address and data on the 1978 `8086` specifically to stay inside a 40-pin plastic DIP.
- **Ceramic cost and warping past 40 pins:** A 64-pin DIP at 0.1-inch pitch exceeds 3.2 inches in length. Differential thermal expansion across that span cracked dies, warped early epoxy moldings and sheared bond wires. Motorola therefore introduced the 1979 `MC68000L` in a costly hermetic side-brazed ceramic package before stabilizing the plastic `MC68000P` in 1981 to 1982. One 64-pin ceramic package and machined socket cost more than an entire £1 to £2 40-pin plastic ULA. Internal 1.5-inch lead fingers across a 64-pin package also added high `Vcc` and ground inductance.
- **40-pad master-slice perimeters:** Workhorse 1979 to 1982 ULA base wafers such as Ferranti's `2C` and `5C` series and 1,000- to 1,500-gate US master slices placed roughly 40 bonding pads around the die perimeter to match 40-pin plastic lead frames. Demanding 48 or 64 pins forced a semi-custom design onto a larger, costlier master-slice die solely for extra perimeter pads.

Those package limits divide the three cell widths:

- A single-chip 16-bit CPU fits a 1980 package only by paying for a 64-pin ceramic DIP, keeping stack depth counters off-chip, and multiplexing main-memory address and data pins. Staying in 40-pin plastic DIPs splits the 16-bit CPU into 4-bit slices.
- A single-chip 32-bit CPU requires mid-1980s pin-grid array packaging (114+ pins) and spans multiple 40-pin chips in 1980.
- A single-chip 64-bit CPU exceeds 1980s microprocessor pin counts and requires bit-slice partitioning.

Every external pin adds five physical costs:

- **Package geometry:** Dual-in-line pins spaced at 0.1 inches make a 64-pin DIP over three inches long. Higher pin counts require pin-grid array packages, costly sockets and denser multi-layer PCB routing.
- **Die perimeter:** Bonding pads ring the edge of the die and do not shrink proportionally with logic gates. High pin counts force a small logic core onto a pad-limited die with unused interior silicon.
- **Output drivers:** Off-chip pad drivers charge PCB traces and external input capacitance (~100x an internal gate load), draw dynamic power, and inject ground bounce when wide buses switch simultaneously.
- **Propagation delay:** Off-chip stack accesses add output pad delay, SRAM access time and input pad setup to the clock period.
- **Board assembly:** Every pin adds a PCB trace and a solder joint.

Pad count rather than logic gate count governs monolithic chip cost across three buses. Multiplexing buses trades clock cycles to save pins. On-chip stack SRAM trades die area to save pins.

## Several chips

Slicing the datapath vertically across the cell width keeps pin count constant per slice at 16, 32 and 64 bits. Splitting a CPU by functional unit into separate ALU, register and PC chips leaves full cell-wide buses crossing every chip boundary and saves almost no pins. AMD's 1975 `Am2901` sliced a register datapath into 4-bit, 40-pin DIPs. Niklaus Wirth's 1980 Lilith workstation ganged four `Am2901` slices for a 16-bit datapath:

| Part | Count | Contents |
|---|---|---|
| 4-bit slice | `W / 4` (4, 8 or 16) | 4 bits of `T`, `N`, `s3`, `R`, `r2` and `pc`, input mux, adder and bitwise logic, and 4 lines each for data-stack RAM, return-stack RAM, memory data and memory address |
| Control | 1 | state machine, memory and multi-cycle waits, 8-bit data and return stack depth addresses, and I/O port strobes |
| Stack SRAM | `2 * (W / 4)` | one `1,024` by 4 static RAM chip (`2148` or `2114A`) per stack per slice |

Hexaforth's architecture simplifies bit-slicing in three ways:

- **The instruction is the control word:** Every slice receives the same 16 instruction lines and decodes its own local mux selects combinationally (`dec` in `rtl/hexaforth.v`). Broadcasting those 16 lines eliminates microcode ROMs and wide control buses.
- **Width scales by chip count:** The same 4-bit slice chip builds 16-bit (4 slices), 32-bit (8 slices) and 64-bit (16 slices) machines for each value of `W` in `rtl/hexaforth.v`.
- **Byte- and nibble-wide RAM matches the slices:** Standard 4-bit static RAMs (`2148`, `2114A`) wire 1:1 to each 4-bit slice without cross-board data routing.

Five signals cross between adjacent slices:

- **Adder carry:** Carry ripples across slices (or through an external `74S182` look-ahead generator) for `+`, `<`, `u<` and literal addition. Carry propagation determines the combinational path growth from 16 to 64 bits.
- **Zero detect:** Open-drain or wired-AND lines combine slice zero flags for `=` and conditional jumps (`0branch`).
- **Comparison flag:** The top slice's comparison result broadcasts back to all slices so true fills every bit with `1`.
- **Shifted literals:** Each slice selects its 4-bit window of the 12-bit immediate shifted by 0, 12 or 24 bits directly from the broadcast instruction lines.
- **Program counter carry:** Carry links the 4-bit `pc` incrementers across slices. Calls and returns transfer `pc` and `R` locally inside each slice.

Two operations span the whole cell width:

- **Variable shifts:** A monolithic CPU barrel-shifts in one extra cycle. Bit-sliced chips either shift one bit per clock across neighbour pins, step 4 bits per clock across a nibble ring, or use external combinatorial shifters.
- **Multiplication:** Bit-sliced chips step shift-and-add multiplication one bit per clock (matching `um*`) or omit hardware multiply (`gates` reports the CPU with and without the multiplier).

Pad crossings and ripple carry lengthen the clock period relative to a single-chip CPU. Single-clock instructions still execute in one clock.

### Fitting a 40-pin ULA family

An unmultiplexed 4-bit slice of `rtl/hexaforth.v` totals roughly 56 raw signals. An unmultiplexed 8-bit slice totals roughly 71 raw signals. A 4-bit slice fits inside a 40-pin plastic DIP and inside the 1,200- to 1,500-gate limit of 1980 gate arrays by multiplexing its four main-memory address and data pins and reading each external `2148` stack RAM once per cycle with one extra cycle on two-cell drops. Four distinct 40-pin ULA metal masks build the complete workstation and its peripheral stations:

| ULA mask | Copies (16-bit) | Role inside 40 pins |
|---|---|---|
| 4-bit slice | 4 (8 at 32b, 16 at 64b) | 4-bit slice of `T`, `N`, `s3`, `R`, `r2`, `pc`, `fpc`, input mux, adder, logic, carry and zero chains, 1-bit shift and multiply chains, and multiplexed main-bus and stack-RAM ports (`rtl/ula_slice4.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| Control | 1 | instruction register, 11-bit broadcast control bus, two-cycle `POP2` stack refills, multi-cycle shift and multiply sequencing, variable addresses, and bus and I/O strobes (`rtl/ula_ctrl.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| Video and ring host | 1 | 15.6672 MHz dot crystal divider (`CLK` out at `÷4` or `÷13`, or `÷4` from 31.3344 MHz with `PIX_DIV=2`), 512 by 342 scanout, flip-flop queues (`0` RAM blocks), and a 10-pin 2-bit parcel ring (`rtl/ula_vid_ring.v`, `rtl/ula_ring_tap2.v`, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| Peripheral CPU | 1 per station | nibble-serial (4-bit per clock, ~8 clocks per instruction) 16-bit Hexaforth CPU wired to two external `2114A` `1,024` by 4 static RAMs, the 10-pin 2-bit ring tap, and 19 device I/O pins |

- **Bit-sliced CPU timing (`bench-ula`):** `rtl/ula_slice4.v` buffers each single-cycle stack push locally until the external `2148` SRAM is free and takes one extra cycle only on two-cell drops (`POP2`). Shifts and shift-and-add multiplies step across 1-bit neighbour pins without hardware `$mul` blocks and terminate early when the remaining bits reach zero. `bench-ula` measures `bench/draw.fs` and `bench/view.fs` across the 16-bit and 32-bit bit-sliced CPUs and the full `rtl/soc_ula.v` board (`README.md`).

- **Ring throughput at 10 pins:** The 2-bit parcel link transfers one 16-bit parcel every 8 clocks (`301 KB/s` at `1.205 MHz`, `980 KB/s` at `3.92 MHz` and `1.96 MB/s` at `7.83 MHz`) and preserves `$5f0` through `$5f7` and the Forth ring drivers unchanged.
- **Companion ULA gate-array class:** `gates` synthesizes `rtl/ula_vid_ring.v` with all console, input-event and parcel staging queues mapped to flip-flops (`0` RAM blocks, `0` transparent latches) and verifies the 38-signal-pin limit (`40` DIP pins with `VCC` and `GND`). That flip-flop-only companion fits one 1982 to 1983 4,000-gate array (`Mostek MKGD02TG` or `Ferranti` `R`-series) or splits into two smaller 1980 gate arrays (video and clock generator on one chip, 2-bit ring host on the second).
- **Broadcast control word without microcode:** An `Am2901` bit-slice CPU required an external microcode sequencer and 48- to 80-bit microcode PROMs because encoded opcodes do not map directly to datapath muxes. Each Hexaforth slice receives the 16-bit instruction directly and decodes its own mux selects in combinational logic without microcode ROM.

## What the chips cost

Discrete TTL has zero mask cost before the first machine and a high parts and assembly cost on every machine. Full-custom NMOS has a high design and mask cost before the first machine and a low unit cost only in mass production. An uncommitted logic array or gate array customizes only the final one or two metal interconnect layers on stockpiled base wafers and starts to save money against discrete TTL at about 1,000 pieces.

All prices in the two tables and notes below are in nominal 1979 to 1982 US dollars or British pounds, unadjusted for inflation (`£1` traded between `\$1.75` and `\$2.35` across 1979 to 1982):

| Technology | Upfront NRE | Unit price |
|---|---|---|
| TTL and bit-slice, UK 1980 ads | £0 | 74LS gate package 11p to 18p; `2114` `1,024` by 4 static RAM (300 ns) £2.50 to £3.00 |
| TTL and bit-slice, US 1980 *Byte* ads | \$0 | `74LS00` \$0.28 to \$0.40; `2114` `1,024` by 4 static RAM \$4.00 to \$6.00; `Am2901` 4-bit ALU slice \$19.95 to \$24.95 |
| Ferranti ULA (1,000 to 2,000 gates, 1982) | £5,000 per design on Ferranti's £46,500 ULA Designer system, or £15,000 turnkey (1 metal mask, 6 to 10 weeks) | £4 to £8 in 1,000-piece lots; £1 to £2 in high volume |
| US gate array (CDI, AMI, Interdesign, 1980 to 1982) | \$10,000 to \$25,000 per design including prototype samples (1 to 2 metal masks, 2 to 4 man-months) | \$8 to \$15 in 1,000- to 5,000-piece lots; \$2 to \$4 at 50,000 to 100,000+ pieces |
| Full-custom 5 µm NMOS LSI (1979 to 1981) | \$250,000 to \$500,000+ per chip (8 to 11 mask layers, 3 to 10+ man-years, 50,000 to 100,000+ annual foundry minimum) | unavailable at 1,000 pieces; \$3 to \$8 in 40-pin plastic DIP at 100,000+ pieces |

- **Board, power and chip count:** Discrete TTL adds PCB area, power supply capacity and solder joints to raw IC cost. HP reported in 1984 that a gate array took a fifth of the board space, a quarter of the power and half the cost of the discrete logic the array replaced. Sinclair's 1981 ZX81 replaced 18 TTL chips of the ZX80 with one Ferranti `2C184E` ULA. Sinclair's 1982 ZX Spectrum integrated video, clock and I/O logic in one ~900-gate Ferranti `5C102E` ULA. A discrete TTL build of the 16-bit CPU spans well over a hundred packages. Koopman's simpler WISC CPU/16 took under a hundred packages with memory across two boards and averaged three 280 ns cycles per instruction.
- **Gate-array capacity over time:** Commercial arrays provided about 1,200 to 1,500 gates in 1980, 4,000 gates in Ferranti and Mostek arrays by 1983 to 1985, and nearly 8,000 gates in HP's 1985 CPU array. Chuck Moore's Novix raised \$1 million in nominal 1983 dollars and implemented the 1985 NC4016 on a Mostek `MKGD02TG` 3 µm CMOS 4,000-gate array rather than full-custom silicon. The 16-bit CPU spans several gate arrays in 1980, two in 1983 and one by 1985 by the count of `gates`.
- **Full-custom NMOS schedule and respin risk:** Hand-drawn 5 µm NMOS required transistor ratio sizing and manual polygon layout across every wafer layer. Intel's 1978 8086 took 4 architects and 12 layout specialists over two years (~15 to 30 man-years). A logic bug on a full-custom NMOS chip cost 12 to 20 weeks and a new multi-layer wafer run. A ULA metal-mask revision took 3 to 4 weeks and £2,000 to £3,000 (\$3,000 to \$5,000 in nominal 1980 to 1982 dollars).

### Four 40-pin ULA masks against five full-custom NMOS designs

An 8-ULA 16-bit system requires only 4 distinct metal masks across 4 slice ULAs, 1 control ULA, 1 video and ring host ULA, and 2 peripheral controller ULAs. The table below compares those 4 ULA masks in nominal 1979 to 1982 US dollars against 5 separate full-custom NMOS chip designs and a discrete `Am2901` and TTL board:

| Metric | 4 ULA masks (8 ICs) | 5 full-custom NMOS | Am2901 + TTL board |
|---|---|---|---|
| Upfront NRE | \$60,000 to \$120,000 turnkey (~\$135,000 owning Ferranti's CAD station) | \$1.25M to \$2.5M+ | \$0 chip NRE (multi-layer PCB NRE only) |
| Team and schedule | 1 to 2 engineers, ~6 months | 15 to 25 engineers and drafters, ~2+ years | 1 to 2 engineers, 3 to 6 months |
| Silicon @ 1,000 systems | \$80 to \$120 in ULAs + \$60 to \$120 amortized NRE (\$140 to \$240 total) | commercial foundries refused 1,000-unit runs (\$1,250 to \$2,500+ NRE alone) | \$350 to \$600+ (4 `Am2901` slices cost \$80 to \$100 before PROMs and ~150 TTL DIPs) |
| Silicon @ 100,000 systems | \$20 to \$32 in ULAs (slice ULA reaches 400,000-unit volume) | \$15 to \$30 in ICs + \$12 to \$25 amortized NRE (\$27 to \$55 total) | uncompetitive on board area, power and assembly |
| 32-bit upgrade NRE | \$0 (8 copies of the same slice ULA) | \$1M to \$3M+ and 2 to 3 years for new 32-bit silicon | wider multi-layer PCB and double the slice TTL |

- **Volume multiplication from identical slices:** Every 25,000 16-bit systems consume 100,000 slice ULAs and 50,000 peripheral controller ULAs. Both masks reach high-volume ULA pricing (\$2 to \$4 per plastic 40-pin DIP in nominal 1980 to 1982 dollars) at a quarter to half the system volume a single-use custom chip needs.
- **No crossover penalty at 100,000 systems:** Five full-custom NMOS chips do not beat the 8-ULA chipset on total amortized cost per machine even at 100,000 systems. A 1984 to 1985 revision can collapse the 5 CPU ULAs onto one 4,000- to 8,000-gate CMOS gate array from the same gate-level logic without hand-drawn NMOS masks.
- **Zero-NRE width scaling:** Widening a full-custom 16-bit NMOS processor to 32 bits required a new multi-year VLSI design (68000 to 68020, 8086 to 80386). Widening the ULA workstation to 32 bits or 64 bits places 8 or 16 copies of the existing 4-bit slice ULA on the board with zero new mask NRE.

## Devices

The Forth operating system asks minimal services from peripheral hardware (`MODEL.md`, Other devices). The block layer calls one word to read a 1,024-byte block and one word to write a block, with the drive number encoded in the top four bits of the block number. The desktop calls one polling word that passes keyboard and pointer events to `on-event`.

### What the devices speak

- **Shugart 8-inch floppy drives:** The 50-pin Shugart ribbon grounds every odd pin and assigns 19 signals across the 25 even pins: four drive selects, step, direction, head load, side select, write gate, write data, read data, index, track 00, write protect, ready, disk changed, two-sided, door lock and reduced write current. Write data and read data stream raw MFM flux transitions. The remaining 17 lines use logic levels or step pulses. External controller logic locates sectors, times head steps and encodes or decodes MFM data. Many 8-inch drives run AC spindle motors alongside DC logic supplies.
- **1KB sectors matching Forth blocks:** Standard double-density 8-inch formats organize 77 tracks of eight 1,024-byte sectors (616 blocks per side) so one physical sector equals one Forth block.
- **Keyboards and mice:** Early keyboards and mice use simple clocked serial or quadrature lines (PS/2 Set-2 clock and data, Apple ADB, or 5-wire Gray-code quadrature). USB devices require a host stack for bus enumeration, descriptors, hubs and device classes.

### Three ways to reach a device

Three peripheral architectures partition work differently between the main CPU's 4KB ROM and external hardware:

| Approach | In main CPU ROM | Outside main CPU |
|---|---|---|
| Bus floppy controller IC or RTL | track seeking, sector headers and transfer timing | line drivers and terminators |
| SPI-attached USB host IC | USB host requests | external USB host chip |
| Intelligent serial loop (Atari SIO style) | one block and event frame protocol | dedicated controller at each peripheral |

Joe Decuir's 1978 Atari SIO bus links an Atari computer to daisy-chained peripherals over one serial cable. The host drives a `COMMAND` line low and sends a five-byte command frame (device ID, command byte, two parameter bytes and checksum). The addressed peripheral replies and streams the data payload. Atari's 810 disk drive runs its own 6507 microprocessor and `FD1771` floppy controller inside the drive enclosure.

An intelligent peripheral bus gives Hexaforth six advantages:

- Block-level peripheral controllers match `'blk-read` and `'blk-write` directly. The 16-bit block number already encodes the target drive.
- The 4KB boot ROM driver stays small. `examine` prints each ROM driver's size. `port-disk.fs` and `forth/ring-disk.fs` deal in whole blocks and take a fraction of the space of `virtio-disk.fs`. `check` prints free ROM bytes for every machine target.
- A diskless board already loads its image over the console byte stream (`ipl` in `nuc.fs`), alongside the serial block harness in `bench/tb-disk.fs` and `rtl/tb.cpp`.
- Parcel and byte protocols stay identical across 16-bit, 32-bit and 64-bit host cells.
- A program on an attached host computer can emulate every peripheral over a serial link before physical peripheral controllers exist.
- Drive-specific track, sector and MFM timing stays inside the drive controller. Shugart's 1979 SASI block controller architecture (later standardized as SCSI) made the same split.

Floppy throughput determines the bus floor. Atari SIO ran at 19,200 bits per second. Eight 1,024-byte sectors pass under an 8-inch floppy head in one revolution (166.7 ms at 360 RPM) and stream raw sector data at over 390,000 bits per second. A peripheral link that streams full tracks without missed revolutions must exceed ~50 KB/s.

### A chip on the board

SPI suits on-board flash or SD storage chips selected by dedicated chip-select lines under host-driven clock pulses:

- A cell-wide shift register, bit counter and clock divider implement an SPI master behind two device cells.
- SPI devices shift the most significant bit of each byte first. Hexaforth stores cells little-endian in memory. Exposing the same shift register at two device-cell addresses (one straight through and one byte-swapped in wiring) lets Forth block transfers move whole cells without software byte swapping.

### What the Verilog has for a device

`rtl/hexaforth.v` brings the latched device cell address `ioa` (port `0xc0`) and the device read and write strobes (port `0xc1`) out on `dev_addr`, `dev_re`, `dev_we`, `dev_wdata`, `dev_rdata`, `dev_rready` and `dev_wready`. `rtl/soc.v` connects those ports and the CPU console ports (`0xf1`, `0xe0` and `0xe1`) to `rtl/hf_ring_host.v`. `rtl/hf_ring_host.v` maps device cells `$5f0` through `$5f7` inside the `$0000` through `$3fff` byte device window clear of virtio slot headers.

### The 16-bit parcel ring in Verilog

`rtl/soc.v` connects the host adapter and four peripheral stations in a unidirectional 16-bit cut-through parcel loop (`gates` reports each module):

- Every hop has 16 data bits, an end-of-frame `last` bit, `valid` and `ready`. The first parcel of every frame has `{dst[3:0], src[3:0], op[7:0]}`.
- `rtl/hf_ring_host.v` sends an `OP_ENUM` (`0x01`) frame with payload `1` on reset. Each station's `rtl/hf_ring_tap.v` latches `my_id` from that payload, forwards `my_id + 1`, and passes frames addressed to other stations in one registered hop.
- Every station uses `rtl/hf_ring_tap.v`. A 16-bit Hexaforth controller CPU can replace any RTL state-machine station without changes to the ring wires, other stations, or the Forth drivers (`forth/ring.fs`, `forth/ring-disk.fs`, `forth/virtio-input.fs`).

| Station | Module | Kind | Pins and role |
|---|---|---|---|
| 0 (host) | `rtl/hf_ring_host.v` | host | bridges ports `0xf1`, `0xe0` and `0xe1` (`OP_PUTC`, `OP_KEY` and 16-slot `OP_CREDIT`), queues `OP_EVENT` triples at `$5f6` and `$5f7`, and buffers replies in a 1,024-parcel FIFO at `$5f0` through `$5f5` |
| 1 | `rtl/hf_ring_term.v` | 1 | bridges console frames to `tx_*` and `rx_*` |
| 2 | `rtl/hf_ring_disk.v` | 2 | answers `OP_SIZE` (`0x30`), `OP_READ` (`0x31`) and `OP_WRITE` (`0x33`) with 512-parcel (1,024-byte) block transfers on `disk_*` |
| 3 | `rtl/hf_ring_kbd.v` | 3 | decodes 11-bit PS/2 Set-2 frames (`$F0` break and `$E0` extended codes) on `ps2_clk` and `ps2_data` into `OP_EVENT` (`0x20`) key events |
| 4 | `rtl/hf_ring_mouse.v` | 3 | decodes 5-wire quadrature Gray-code steps on `mx_a`, `mx_b`, `my_a`, `my_b` and `m_btn` into `0` through `32767` coordinates and `OP_EVENT` frames |

## A controller for each device

Atari's 810 and Commodore's 1541 disk drives each embedded an 8-bit microprocessor inside the drive. A Hexaforth peripheral station can use a 16-bit Hexaforth CPU configured as an embedded controller with 2,048 bytes of ROM, 2,048 bytes of static RAM, 32-cell stacks, GPIO device pins and a parcel-ring tap:

| Part | Configuration |
|---|---|
| CPU | 16-bit Hexaforth ISA (parallel `rtl/hexaforth.v` on FPGA, or the 40-pin nibble-serial ULA with external `2114A` SRAMs on a 1980 board) |
| ROM | 1,024 instructions (2,048 bytes) from address zero (`KROM_BYTES / 2`), all on page 0 for single-instruction calls |
| RAM | 1,024 cells (2,048 bytes) from `VAR_BASE`, all reachable by single-instruction variable fetches and stores |
| Stacks | `DEPTH = 32`, addressed by the low five bits of the depth pointer (`SB`) below the five top-of-stack flip-flops |
| Device pins | memory-mapped device cells exposing 16 GPIO levels and 16 direction bits per port |
| Ring link | `rtl/hf_ring_tap.v` (16-bit parallel in `rtl/soc.v`, or 10-pin 2-bit serial on the 40-pin ULA) |

`cross.fs` compiles controller firmware images starting at `main` and `quit`. `vm.c` executes those firmware images directly. Controller firmware omits the interactive Forth interpreter and dictionary because the kernel ROM and dictionary exceed 2KB (`examine-16`).

### What it adds up to

- `gates` synthesizes the 16-bit CPU core with and without the hardware multiplier, excluding external or block memories.
- The 2,048-byte controller RAM totals 16,384 bits (twice the 8,192 bits of the workstation's two 256-cell stacks) and dominates an integrated controller's die area or occupies two external `2114A` `1,024` by 4 static RAMs.
- Two 32-cell 16-bit stacks total 1,024 bits.
- Contemporary single-chip microcontrollers integrated comparable ROM and far less RAM. Motorola's `6801` provided 2,048 bytes of ROM, 128 bytes of RAM and 29 I/O lines. Intel's 1980 `8051` provided 4,096 bytes of ROM, 128 bytes of RAM and 32 I/O lines.
- Half of the controller's 1,024-cell RAM buffers one 512-cell (1,024-byte) disk block so the ring and the rotating disk decouple cleanly. Keyboard and mouse controllers need only a small fraction of that RAM.

### The pins and the data line

Shugart's 8-inch floppy bus uses 19 active signals. Those 19 signals fit inside the 19 device I/O pins of the 40-pin peripheral ULA and well below the 29 I/O lines of a 40-pin `6801`. Software-driven GPIO pins handle low-rate control signals and pulses (drive select, step, direction, head load and write gate).

Raw double-density MFM bit cells arrive in under 3 µs (~1 µs per instruction at 1.2 MHz) and outrun bit-banged software polling. A 16-bit hardware shift register beside the GPIO pins groups incoming flux bits into 16-bit cells every ~41 µs (as the `FD1771` byte-framed MFM data for the 6507 in Atari's 810 drive).

### A toolkit in ROM, a personality in RAM

Shared controller ROM can provide parcel-ring framing and pin primitives while downloadable RAM code supplies the drive, keyboard or serial personality:

- Code executing from `VAR_BASE` (page 2 on the 16-bit address map) calls both page-0 ROM words and same-page RAM personality words in a single instruction.
- `cross.fs` already builds split ROM-plus-RAM images (`BOOT=on`, `mkdisk --boot`).
- Commodore's 1982 1541 drive used the same pattern on a 6502 with 16KB of ROM and 2KB of RAM via host memory-write and memory-execute commands.
- Buffering one 512-cell disk block in the 1,024-cell RAM leaves 512 cells (1,024 bytes) for the personality code and its variables.

Cold power-on starts with code only in ROM while the boot disk resides behind the drive controller. One of three ROM placements bootstraps block 0:

| Boot ROM placement | Consequence |
|---|---|
| Boot drive controller ROM | The boot drive's controller ROM includes Shugart track-0 seek and sector-read primitives alongside the ring toolkit under `MODEL.md`'s host boot contract. Either the boot drive has a distinct ROM or every controller ROM includes those floppy primitives |
| Main CPU ROM | The main CPU ROM transmits the floppy personality over the ring at reset. That placement couples the host ROM to drive mechanics and consumes scarce bytes in the 4KB host ROM (`check`) |
| Dedicated ring boot-ROM station | A small ROM-only ring station broadcasts controller personalities (and can also feed a diskless host CPU via `ipl`) at the cost of one extra ring tap |

The main CPU loads remaining peripheral personalities from disk files once the boot drive serves blocks. Station 1 (`rtl/hf_ring_term.v`) serves the early boot console throughout bootstrap.

### The ring

Each station has one parcel link in and one parcel link out (`rtl/hf_ring_tap.v`). Hewlett-Packard's early-1980s HP-IL instrument loop used the same ring topology ("messages are passed from one device to the next until they return to the originator"):

- Point-to-point unidirectional links have one sender and one receiver per wire and avoid shared tri-state buses and backplane address decoding.
- Each station's tap forwards frames addressed to other stations in one clock cycle and injects local frames between passing frames.
- Every station tap remains clocked so frames traverse the closed loop.
- `rtl/hf_ring_host.v` bridges console ports `0xf1`, `0xe0` and `0xe1` directly to station 1 (`rtl/hf_ring_term.v`) in hardware so the 4KB ROM console operates before any Forth ring driver loads.

## To be decided

- Task stack slice sizes remain open if `STACK_CELLS` grows beyond 256 cells.
- `rtl/hexaforth.v` still fixes its depth registers at eight bits rather than sizing them from `DEPTH`.
- The 40-pin peripheral controller ULA still needs a fixed pinout for its 19 GPIO and MFM shift-register lines.
- The Shugart track-and-sector bootstrap still needs an assigned home among the three boot ROM placements above.
- Firmware cycle measurements will determine whether peripheral controller CPUs omit the hardware multiplier.

## Where the figures are from

- Philip Koopman, *Stack Computers: the new wave* (1989): the WISC CPU/16 (4.2), the Novix NC4016 (4.4), the Harris RTX 2000 (4.5) and stack depth measurements (6.4): <https://users.ece.cmu.edu/~koopman/stack_computers/contents.html>
- James Bowman, *J1: a small Forth CPU core for FPGAs*: <https://www.excamera.com/files/j1.pdf>
- The FORTH-83 Standard, 7.2: <https://www.complang.tuwien.ac.at/forth/fth83std/FORTH83.TXT>
- Forth 2012, Usage requirements: <https://forth-standard.org/standard/usage>
- Gforth's manual, Invoking Gforth: <https://www.complang.tuwien.ac.at/forth/gforth/Docs-html/Invoking-Gforth.html>
- GreenArrays' stacks: <https://colorforth.github.io/stack.htm>
- The 2114A: <https://arcarc.xmission.com/Web%20Archives/ionpool.net%20(Dec-31-2020)/arcade/tech/2114A_SRAM.html>
- The 2148: <https://www.computerwoche.de/article/2881222/neues-ram-in-hmos-technologie.html>
- The ECP5's block RAM, as Yosys maps a memory to it: `techlibs/ecp5/brams.txt` of Yosys
- Packages (`40`-pin plastic DIP vs `64`-pin ceramic `MC68000L`, `MC68000P` and pin-grid arrays): <https://en.wikipedia.org/wiki/Dual_in-line_package>, <https://en.wikipedia.org/wiki/Motorola_68000>, <https://en.wikipedia.org/wiki/Motorola_68020> and <https://en.wikipedia.org/wiki/I386>
- The Am2901: <https://www.righto.com/2020/04/inside-am2901-amds-1970s-bit-slice.html>
- The Lilith: <https://en.wikipedia.org/wiki/Lilith_(computer)>
- Gate arrays, Ferranti's prices and HP's comparison: <https://en.wikipedia.org/wiki/Gate_array>
- The ZX81's array and the ZX Spectrum's `5C` and `6C` ULAs: <https://en.wikipedia.org/wiki/ZX81> and <https://en.wikipedia.org/wiki/Uncommitted_logic_array>
- British prices of 1980: the advertisements of *Practical Electronics*, October 1980, *Everyday Electronics*, September 1980, and *Electronics Today International*, January 1980 (worldradiohistory.com)
- US prices of 1980 (`74LS00`, `2114`, `Am2901`): Jameco Electronics and Quest Electronics advertisements in *Byte*, May 1980: <https://archive.org/details/byte-magazine-1980-05>
- US gate-array NRE, small-lot unit prices and full-custom MOS-LSI NRE and man-years: Computer History Museum oral histories of Robert Lipp (California Devices Inc., 2007) and Rob Walker (LSI Logic, 2005), and Carver Mead and Lynn Conway, *Introduction to VLSI Systems* (Addison-Wesley, 1980): <https://www.computerhistory.org/collections/catalog/102658152>
- The 8086 design and layout team: <https://en.wikipedia.org/wiki/Intel_8086>
- The Novix NC4016 Mostek `MKGD02TG` 4,000-gate CMOS array and seed funding: <https://en.wikipedia.org/wiki/Novix_NC4016>
- The 8-inch drive's connector, its AC motor, and the 50 connector pins: <https://en.wikipedia.org/wiki/Shugart_bus> and <https://old.pinouts.ru/HD/8InchDisk_pinout.shtml>
- The 8-inch formats and the drive's speed: <https://en.wikipedia.org/wiki/List_of_floppy_disk_formats>
- SIO: <https://en.wikipedia.org/wiki/Atari_SIO>
- The Atari 810: <https://en.wikipedia.org/wiki/Atari_810>
- SASI: <https://en.wikipedia.org/wiki/Shugart_Associates_System_Interface>
- The 6801: <https://en.wikipedia.org/wiki/Motorola_6801>
- The 8051: <https://en.wikipedia.org/wiki/MCS-51>
- The 1541: <https://en.wikipedia.org/wiki/Commodore_1541>, and its user's guide of 1982, Programming the disk controller: <https://archive.org/details/Commodore_1541_Disk_Drive_Users_Guide_1982-09_Commodore>
- HP-IL: <https://en.wikipedia.org/wiki/HP-IL>
