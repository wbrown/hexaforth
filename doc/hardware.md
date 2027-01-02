# The machine as hardware

This document examines the machine as 1980-era chips: stack depth across Forth systems, stack placement in registers or external SRAM, video scanout and memory contention, package pin counts, 4-bit slice gate arrays, component and mask costs in nominal 1979 to 1982 currency, the 16-bit parcel ring, and peripheral controllers built from the same instruction set. `rtl/soc.v` implements raster video scanout, memory contention and the 16-bit parcel ring in Verilog. `rtl/soc_ula.v` simulates the 1979 16-bit multiplexed-bus workstation board built from seven under-1,000-gate single-layer-metal 40-pin ULA designs: four 4-bit Datapath Slice ULAs (`rtl/ula_slice4.v`), one Control ULA (`rtl/ula_ctrl.v`), discrete `2148` stack SRAMs, `74LS193` stack counters and `74S373` address latches (`rtl/ttl_parts.v`), single-port 128KB memory, one CRT Video and System Timing ULA (`rtl/ula_video.v`), one 2-Bit Parcel Ring Host ULA (`rtl/ula_ring_host.v`) paired with one discrete `2114A` event FIFO, and three 8-bit Hexaforth peripheral station boards (`ula_station8` in `rtl/ttl_parts.v`: `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v` and `rtl/ula_ring_io.v`) running one shared 2KB Forth ROM (`forth/periph8.fs`). `rtl/tb_ula.cpp` tests the 40-pin slice and control ULAs at 16-bit (4 slices), 32-bit (8 slices) and 64-bit (16 slices) against `vm.c`. `doc/counterfactual_history.md` examines the 1978 to 1985 historical context behind those hardware and software choices. `MODEL.md` defines the machine.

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
| 4-bit slice | `W / 4` (4, 8 or 16) | 4 bits of `T`, `N`, `R`, `pc`, `ir_nib`, `A` and `B`, input mux, adder and bitwise logic, and 4 lines each for data-stack RAM, return-stack RAM and multiplexed main memory |
| Control | 1 | instruction register, 11-bit direct-field broadcast control bus, memory and multi-cycle waits, stack-switch sequencing, and `DEV#` I/O bus strobes |
| Stack SRAM | `2 * (W / 4)` | one `1,024` by 4 static RAM chip (`2148` or `2114A`) per stack per slice |

Hexaforth's architecture simplifies bit-slicing in three ways:

- **The instruction is the control word:** Every slice receives the same 16 instruction lines and decodes its own local mux selects combinationally (`dec` in `rtl/hexaforth.v`). Broadcasting those 16 lines eliminates microcode ROMs and wide control buses.
- **Width scales by chip count:** The same 4-bit slice chip builds 16-bit (4 slices), 32-bit (8 slices) and 64-bit (16 slices) machines for each value of `W` in `rtl/hexaforth.v`.
- **Byte- and nibble-wide RAM matches the slices:** Standard 4-bit static RAMs (`2148`, `2114A`) wire 1:1 to each 4-bit slice without cross-board data routing.

Five signals cross between adjacent slices:

- **Adder carry:** Each 4-bit slice computes internal carry-lookahead propagate and generate terms (`add_p` and `add_g` in `rtl/ula_slice4.v`). Incoming `cin` crosses two NAND levels to `cout`. Carry ripples across the four slice packages (or through an external `74S182` look-ahead generator) for `+`, `<`, `u<` and literal addition.
- **Zero detect:** Open-drain or wired-AND lines combine slice zero flags for `=` and conditional jumps (`0branch`).
- **Comparison flag:** The top slice's comparison result broadcasts back to all slices so true fills every bit with `1`.
- **Shifted literals:** Each slice selects its 4-bit window of the 12-bit immediate shifted by 0, 12 or 24 bits directly from the broadcast instruction lines.
- **Program counter carry:** Carry links the 4-bit `pc` incrementers across slices. Calls and returns transfer `pc` and `R` locally inside each slice.

Two operations span the whole cell width:

- **Variable shifts:** A monolithic CPU barrel-shifts in one extra cycle. Bit-sliced chips either shift one bit per clock across neighbour pins, step 4 bits per clock across a nibble ring, or use external combinatorial shifters.
- **Multiplication:** Bit-sliced chips step shift-and-add multiplication one bit per clock (matching `um*`) or omit hardware multiply (`gates` reports the CPU with and without the multiplier).

Pad crossings and ripple carry lengthen the clock period relative to a single-chip CPU. Single-clock instructions still execute in one clock.

### Fitting a 40-pin ULA family

An unmultiplexed 4-bit slice of `rtl/hexaforth.v` totals roughly 56 raw signals. An unmultiplexed 8-bit slice totals roughly 71 raw signals. Multiplexing the main-memory address and data pins and reading each external `2148` stack RAM once per cycle with one extra cycle on two-cell drops fits a 4-bit slice inside a 40-pin plastic DIP. Gate arrays from 1978 to 1985 spanned three density tiers inside 40-pin packages (`gates` in `README.md` reports every module):

- **1978 to 1979 single-layer-metal ULAs (~900 to 1,000 usable gates):** Early single-metal bipolar and CMOS arrays such as California Devices `HCS-1200`, Interdesign `M`-series and Ferranti `5C` (`5C102E`) routed power and signals on one metal mask over polysilicon or diffused underpasses. Routing congestion capped random logic near eighty percent of raw cells (~900 to 1,000 usable gates in a 40-pin plastic DIP). All seven 1979 workstation and peripheral station ULA masks in `rtl/soc_ula.v` stay under 1,000 gates each (`rtl/ula_slice4.v`, `rtl/ula_ctrl.v`, `rtl/ula_video.v`, `rtl/ula_ring_host.v`, `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v` and `rtl/ula_ring_io.v`).
- **1980 to 1982 two-layer-metal arrays (2,000 to 4,000 usable gates):** Two-layer-metal routing in Ferranti `FAB-2` `R`-series, Fujitsu `C-2000` and Mostek `MKGD02TG` arrays raised usable density to 2,000 to 4,000 gates and merged paired 1979 host or station ULAs onto fewer packages.
- **1983 to 1985 CMOS gate arrays (8,000 to 10,000 gates):** Larger two-metal CMOS arrays such as HP's 1985 CPU array and LSI Logic's `LSI-5000` series fit the entire 16-bit workstation CPU (`rtl/hexaforth.v`) or collapse an entire 16-bit nibble-serial peripheral station onto one 40-pin chip (`rtl/ula_periph.v`).

The target `board` runs `util/board_svg.c` against Yosys's synthesis reports and writes `doc/ula-board.svg` for the 16-bit main board (`rtl/soc_ula.v`) and its three strapped peripheral cards (`ula_station8` in `rtl/ttl_parts.v`):

![The 1979 16-bit 40-pin ULA workstation main board and three strapped 2-bit parcel ring peripheral cards](ula-board.svg)

| ULA mask | Copies (16-bit) | Role inside 40 pins |
|---|---|---|
| 4-bit slice | 4 (8 at 32b, 16 at 64b) | 1979 single-metal 4-bit slice of `T`, `N`, `R`, `pc`, `ir_nib` (shared as multiplier `mq`), `A` and `B`, input mux, quadrant-aligned adder with 4-bit internal carry-lookahead, open-collector wired-AND zero output, 1-bit shift and multiply chains, and multiplexed `AD`, `DS` and `RS` ports (`rtl/ula_slice4.v`, `0` RAM blocks, 37 signal pins plus 1 `NC`, `VCC` and `GND` checked by `gates`) |
| Control | 1 | 1979 single-metal instruction register, 11-bit direct-field broadcast control bus, two-cycle `POP2` stack refills, multi-cycle shift, multiply and stack-switch sequencing, variable addresses, and `DEV#` and `WE#` strobes (`rtl/ula_ctrl.v`, `0` RAM blocks, 37 signal pins plus 1 `NC`, `VCC` and `GND` checked by `gates`) |
| CRT video and clock | 1 | 1979 single-metal dot crystal divider (`15.6672 MHz` or `14.31818 MHz`, `CLK` out at `÷4`, `÷6` or `÷13`, or `÷4` from `31.3344 MHz` with `PIX_DIV=2`), `ntsc` raster strap, `ALE`, 7-bit `va_mux[6:0]` row/col/refresh mux, `v_bank`, lower and upper `RAS#` precharge sense (`lbank_busy`, `ubank_busy[1:0]`), `v_wait_n`, 3- or 5-row/HBLANK `lref_n` refresh, and 512 by 342 progressive `370p60` or RS-170 `525i` interlaced scanout on `vd[15:0]` (`rtl/ula_video.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| 2-bit ring host | 1 | 1979 single-metal 10-pin 2-bit parcel ring host (`Station 0`), 2-byte console bridge with `OP_CREDIT`, device parcel shifter (`$05f0..$05f5`), and 4-pin di-bit streamer to one external `2114A` and `74LS393` event FIFO (`rtl/ula_ring_host.v`, `rtl/ula_ring_tap2.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| 8-bit station ctl | 1 per station | 1979 single-metal 16-bit instruction fetch and control ULA with 11-bit `pc`, single-instruction `VAR_BASE` variable decode, branches, calls and returns (`rtl/ula_hf8_ctl.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| 8-bit station ALU | 1 per station | 1979 single-metal 8-bit parallel datapath ULA with `T`, `B`, single-cycle 8-bit ALU, `page` register on port `$80`, and `74LS193` stack counter controls (`rtl/ula_hf8_dp.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| 2-bit ring and I/O | 1 per station | 1979 single-metal 10-pin 2-bit cut-through ring tap (`ring_sr`), unified 8-bit UART, PS/2 and IBM `$A1FE`/`$A1FB` MFM floppy serializer, `74LS374` strobes and 8 GPIO pins (`rtl/ula_ring_io.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |
| Single-chip station | 1 per station (1984) | consolidated nibble-serial (4 bits per clock) 16-bit Hexaforth peripheral SoC with 7-pin memory bus, 10-pin 2-bit ring tap, 19 GPIO lines, 16-bit serializer and quadrature counters (`rtl/ula_periph.v`, `0` RAM blocks, 38 signal pins plus `VCC` and `GND` checked by `gates`) |

- **Bit-sliced CPU timing (`bench-ula`):** `rtl/ula_slice4.v` keeps `T` and `N` on the slice above `d_sram` and `R` on the slice above `r_sram`. External `ttl_stack_dec` decode logic steps the four `74LS193` counters and writes the `2148` stack SRAMs in one cycle. Two-cell drops (`POP2`) and non-fast destination writes take one extra cycle. Shifts and shift-and-add multiplies step across 1-bit neighbour pins without hardware `$mul` blocks and terminate early when the remaining bits reach zero. `bench-ula` measures `bench/draw.fs` and `bench/view.fs` across the 16-bit and 32-bit bit-sliced CPUs and the full `rtl/soc_ula.v` board (`README.md`).

- **Ring throughput at 10 pins:** The 2-bit parcel link transfers one 16-bit parcel every 8 clocks (`301 KB/s` at `1.205 MHz`, `653 KB/s` at `2.61 MHz`, `980 KB/s` at `3.92 MHz` and `1.96 MB/s` at `7.83 MHz`) and preserves `$5f0` through `$5f7` and the Forth ring drivers unchanged.
- **Two under-1,000-gate companion ULAs:** Splitting raster scanout (`rtl/ula_video.v`) from the 2-bit parcel ring host (`rtl/ula_ring_host.v`) and streaming `OP_EVENT` di-bits through one external `2114A` static RAM (`1,024` by 4) and two `74LS393` counters keeps both companion chips under 1,000 gates (`0` internal RAM blocks, `0` transparent latches, at most 38 signal pins).
- **Broadcast control word without microcode:** An `Am2901` bit-slice CPU required an external microcode sequencer and 48- to 80-bit microcode PROMs because encoded opcodes do not map directly to datapath muxes. Each Hexaforth slice receives the 16-bit instruction directly and decodes its own mux selects in combinational logic without microcode ROM.

### Propagation delay and DRAM cycle-time budget

`rtl/ula_video.v` divides the `15.6672 MHz` dot crystal (`63.83 ns` per tick) by `DIV` (`4`, `6` or `13`, or `4` from `31.3344 MHz` with `PIX_DIV=2`). A `DIV=4` (`3.9168 MHz`, `255.3 ns`) cycle clocks `ir`, `pc`, `T`, `N` and `R` on dot tick `0` and pulses `ALE` high across dot tick `1` (`63.8` to `127.7 ns`). The `74S373` bus latches are transparent while `ALE` is high (`7 ns` propagation, as on Intel's `8086`). `MA[15:0]` flows straight through `74S373` and `74LS157` to assert `RAS#` around `80 ns` into the cycle and leaves roughly `175 ns` before the next `sys_clk` edge for `150 ns` DRAM `t_RAC` (`MK4116-2`, `Intel 2117-2` or `4164-15`) or `100 ns` DRAM `t_RAC` (`Intel 2118-3`). Falling `ALE` at `127.7 ns` freezes `MA[15:0]` while the slices switch to the `127.7 ns` ALU and data phase (`255.3 ns` at `DIV=6`, or `446.8 ns` in `DIV=13` two-phase mode).

The longest combinational path across the five 40-pin CPU packages runs during `=`, `<` and `u<` after `ALE` falls. `ir`, `T`, `N` and `R` settled two dot ticks earlier at `sys_clk` rise. Falling `ALE` switches the `ctl[10:0]` output mux (`2` NAND levels plus 1 pad hop), selects `in_val` and evaluates `Slice 0` carry-generate (`9` NAND levels plus 1 pad hop), skips `Slice 1` and `Slice 2` through two-gate internal carry-lookahead (`2` NAND levels plus 1 pad hop each), evaluates `Slice 3` `cmp_out` (`5` NAND levels plus 1 pad hop), routes `flag_out` through `rtl/ula_ctrl.v` (`2` NAND levels plus 1 pad hop), and steers `flag_in` through the `T` input mux (`3` NAND levels). The table below sums those 25 dynamic two-input NAND gate delays and 6 TTL pad crossings beside DRAM or SRAM access and cycle limits across 1979 to 1983 array tiers (`bench-ula` in `README.md`):

| Array and RAM tier | Gate (ns) | Pad hop (ns) | 5-ULA (ns) | tRAC/tRC (ns) | Clock (MHz) |
|---|---|---|---|---|---|
| 1979 5 µm CMOS (`CDI HCS-1200`, `Interdesign MCE`) + `64` `MK4116-3` | 12 to 15 | 35 to 40 | 510 to 615 | 200 / 375 | 1.21 |
| 1979 Ferranti `ULA5R`/`RA` bipolar + `64` `MK4116-3` (non-interleaved) | 2.5 | 8 to 10 | 111 to 123 | 200 / 375 | 2.61 |
| 1979 Ferranti `ULA5R`/`RA` bipolar + `64` `MK4116-2` (split `MA[15]` + `MA[0]`) | 2.5 | 8 to 10 | 111 to 123 | 150 / 320 | 3.92 |
| 1979 Ferranti `ULA5R`/`RA` bipolar + `64` `Intel 2118-3` (`+5V` HMOS) | 2.5 | 8 to 10 | 111 to 123 | 100 / 235 | 3.92 |
| 1981 Ferranti `FAB-2` `R`-series bipolar + `16` `4164-15` | 2.5 | 8 to 10 | 111 to 123 | 150 / 260 | 3.92 |
| 1983 2 to 3 µm two-metal `HCMOS` array + `16` `55` to `70 ns` SRAM | 1.5 to 2.0 | 6 to 8 | 74 to 98 | 55 to 70 | 7.83 |

- **Bipolar speed-power options in 1979:** Ferranti's Collector Diffusion Isolation process offered low-power `C`/`RC` cells (`15` to `20 ns` per gate), medium-speed `5C`/`RB` cells (`7.5` to `8.0 ns` per gate at `100` to `250 µW`) and high-speed `RA` cells (`2.5 ns` per gate at `300 µW`, `~0.3 W` per 989-gate 40-pin plastic DIP, `8` to `10 ns` per Schottky TTL pad hop). High-speed `RA` cells close the `127.7 ns` post-`ALE` ALU window at `3.9168 MHz` (`DIV=4`, `255.3 ns` cycle) in `111` to `123 ns` (`~91 ns` with one external `74S182` carry-lookahead chip across the four slices).

### Split VRAM bus, bank interleaving and 1979 RAM choices

Semiconductor catalogs of 1978 and 1979 offered four main-memory tiers for a 128KB (`65,536`-cell) 16-bit workstation (nominal 1979 US dollars for a 1,000-workstation, 64,000-DRAM OEM order):

| 1979 RAM part | Supply and org | tRAC/tRC (ns) | 128KB DIPs | Board clock (MHz) | 1979 RAM @ 1k (\$) |
|---|---|---|---|---|---|
| Mostek `MK4116-3` | `16K` by 1 (`+12/+5/-5V`) | 200 / 375 | 64 | 2.61 | 380 to 500 |
| Mostek `MK4116-2` / `Intel 2117-2` | `16K` by 1 (`+12/+5/-5V`) | 150 / 320 | 64 | 3.92 | 415 to 575 |
| Intel `2118-3` (*AP-67*) | `16K` by 1 (single `+5V`) | 100 / 235 | 64 | 3.92 | 750 to 1,150 |
| Intel `2147-3` / `2147` | `4K` by 1 (`+5V` SRAM) | 55 to 70 | 256 | 7.83 | 2,500+ |

- **Split 64KB Fast-RAM and 64KB VRAM buses (`SPLIT_VRAM=1, BANK_ILV=1` in `rtl/soc_ula.v`):** A 16-bit data bus activates sixteen `1`-bit DRAM chips in parallel. A 1984 Macintosh 128K builds 128KB from sixteen `64K` by 1 `4164-15` chips in one 16-bit bank and cannot separate CPU RAM from video RAM without doubling RAM chip count. A 1979 128KB board already populates sixty-four `16K` by 1 `MK4116-2` chips (`150 ns` `t_RAC`, `320 ns` `t_RC`, `100 ns` `t_RP`) across four 16-bit banks (`RAS0#..RAS3#`). Partitioning those four banks on `MA[15]` creates two independent 64KB (32-chip) 16-bit buses on `doc/ula-board.svg`. Each 64KB bus interleaves two 16-chip banks on `MA[0]` (`510.6 ns` minimum same-bank `t_RC` at `3.92 MHz`). Lower Banks 0 and 1 (`$0000..$7FFF`) connect directly to `AD[15:0]` for Forth code, `VAR_BASE` variables and dictionary headers without CRT scanout steals. Upper Banks 2 and 3 (`$8000..$FFFF`) connect to `VD[15:0]` behind two `74LS245` octal transceivers and two `74LS157` address muxes for the `$8000..$AABF` framebuffer and `$AAC0..$FFFF` cell heap. `rtl/ula_video.v` scans the display over `VD[15:0]` and `va_mux[6:0]` and stalls the CPU only when a CPU `$8000..$FFFF` access coincides with a CRT word fetch (`bench-ula` and `ula-boot-time` in `README.md`).
- **Unified four-way `MA[1:0]` interleaving (`SPLIT_VRAM=0, BANK_ILV=1`):** Omitting the two `74LS245` transceivers and two upper `74LS157` muxes saves four 74LS packages (about \$4 in 1979) and stripes all 64 `MK4116-2` chips across `MA[1:0]` on `AD[15:0]`. One `74LS175` quad flip-flop and one `74LS153` mux keep each active bank busy for one `sys_clk` cycle (`100 ns` `t_RP`) and assert `WAIT#` on back-to-back same-bank hits. Unified four-way interleaving exposes `$0000..$7FFF` code and variable fetches to active-frame CRT steals (`bench-ula` and `ula-boot-time` in `README.md`).
- **Sequential access locality in Hexaforth:** Straight-line instruction fetches (`pc`, `pc+1`), horizontal CRT scanout (`vaddr`, `vaddr+1`), pattern fills, region scrolls and dither rows alternate `MA[0]` even and odd banks without same-bank precharge waits. Kernel ROM fetches (`$0000..$07FF`), multi-cycle shifts, multiplies and `DEV#` I/O cycles leave the DRAM banks idle and precharge active banks in parallel.
- **Single-supply `Intel 2118-3` and static `Intel 2147` tradeoffs:** Intel's 1979 `2118-3` (`100 ns` `t_RAC`, `235 ns` `t_RC`) fits the identical 16-pin footprint on a single `+5V` supply and runs `DIV=4` (`3.92 MHz`, `255.3 ns`) without bank-precharge wait states at roughly \$335 to \$575 higher 1979 RAM cost. Intel's `55` to `70 ns` `2147` HMOS static RAM (`4K` by 1, 1977 to 1979) runs at `7.83 MHz` and requires 256 packages across two memory cards for 128KB. Eight `70 ns` `2148` (`1K` by 4) static RAMs implement the 1KB stacks on the 1979 main board, whereas 128KB of single-board static RAM waited for 1983 to 1984 `8K` by 8 parts.
- **CRT scanout and HBLANK `RAS#` refresh across all 64 `MK4116-2` DRAMs:** `MK4116` specifies 128 row refreshes across `A[6:0]` every `2.0 ms`. Eight active CRT scanlines (`359.5 µs`) sweep all 128 row addresses (`{vy[2:0], col[4:1]}`) across Upper Banks 2 and 3. The longest refresh gap across the 28-line vertical blanking interval is `42` scanlines (`1.89 ms`). `rtl/ula_video.v` also strobes three `RAS#`-only refresh rows on `lref_n` during horizontal blanking (`hx` = `528`, `560` and `592`) and refreshes all 128 rows of Lower Banks 0 and 1 every `42.67` scanlines (`1.92 ms`). `rtl/ula_video.v` strobes five `RAS#`-only refresh rows per `63.56 µs` horizontal blanking interval in RS-170 `525i` mode (`hx` = `528`, `560`, `592`, `624` and `656`) across all four `MK4116-2` banks and refreshes all 128 rows every `25.6` lines (`1.63 ms`) throughout active video and vertical blanking.

### Progressive TTL and RS-170 525i monochrome composite CRT output

Pin `ntsc` on `rtl/ula_video.v` selects between a `22.25 kHz` progressive TTL CRT monitor and a `15.734 kHz` RS-170 interlaced monochrome composite CRT monitor without software or framebuffer changes:

| Standard | Crystal (MHz) | CPU ÷4 (MHz) | Line (kHz) | Raster | Active (px) |
|---|---|---|---|---|---|
| `370p60` TTL (`ntsc=0`) | 15.6672 | 3.9168 | 22.25 | `704 × 370p` @ `60.15 Hz` | `512 × 342` |
| RS-170 `525i` (`ntsc=1`) | 14.31818 | 3.5795 | 15.734 | `910 × 525i` @ `59.94 Hz` | `512 × 342` |

- **Monochrome composite bandwidth without NTSC chroma artifacts:** Colour NTSC places a `3.579545 MHz` chroma subcarrier inside the video passband (`227.5` cycles per `63.56 µs` line) and smears single-pixel `70 ns` edges past `40` text columns. Omitting the colourburst on `csync_n` disables the monitor's chroma trap. Commodity 1979 monochrome composite monitors provide `12` to `18 MHz` of video bandwidth and `750` to `1,000` TV lines of center resolution (`Sanyo VM-4209` and `VM-4512`, `Hitachi VM-900`, `Leedex Video 100` and `NEC JB-1201M`). Those monitors resolve the full `14.31818 MHz` (`69.84 ns`) pixel stream across `75 Ω` coax for `64` columns in `forth/mono.fs`'s `8`-pixel font or `85` columns in a `6`-pixel font.
- **Half-line `262.5`-line RS-170 interlace and `75 Ω` passive mixer:** `rtl/ula_video.v` scans `910` dots per line (`4` times `227.5` subcarrier cycles, or `63.556 µs`) across `263` lines in even field 0 and `262` lines in odd field 1. `vsync` rises at dot `185` (with `hsync` low) before even field 0 and at dot `640` (with `hsync` high, `455` dots later) before odd field 1. Each field spans `238,875` dot clocks (`262.500` lines) and places odd scanlines halfway between even scanlines (`verilog-ula-video-16-ntsc`). One XNOR gate in `rtl/soc_ula.v` combines `hsync` and `vsync` onto `csync_n`. Three passive resistors sum `vid_px` (`~470 Ω`) and `csync_n` (`~1 kΩ`) into a `75 Ω` monitor load to produce a `1.0 Vpp` RS-170 waveform (`0 V` sync tip, `0.3 V` blanking and `1.0 V` peak white) on an RCA or BNC jack without a DAC.
- **Paper-white `P4` and long-persistence `P39` phosphors on a black-on-white desktop:** Commodity 1978 to 1979 monochrome composite monitors derived from CCTV preview tubes and shipped with `P4` paper-white phosphor as standard (`Leedex Video 100`, `Sanyo VM-4209` and `VM-4512`, and `Hitachi VM-900`). Green and amber phosphors suited dark-background text terminals with under `10%` lit screen area (`P31`, `P39` and `P3`). `P4` paper-white phosphor matches a black-ink-on-white-paper desktop with roughly `80%` lit screen area, proportional fonts, gray patterns and Atkinson dithers. An interlaced `525i` raster refreshes each scanline at `29.97 Hz` and leaves subtle `30 Hz` interline shimmer on single-pixel horizontal title-bar stripes on `P4` white. Apple later chose custom `22 kHz` progressive `P4` chassis on the 1983 Lisa and 1984 Macintosh to eliminate that shimmer. Long-persistence `P39` green phosphor damps `30 Hz` shimmer further (`~150` to `200 ms` `Zn2SiO4:Mn,As` decay to `10%`) and adds a green background and motion trails. `rtl/tb_sdl.cpp` defaults `verilog-ula-demo-ntsc-16` and `verilog-ula-demo-boot-ntsc-16` to `P4` paper-white and cycles across `P4` white, `P3` amber, `digital` and `P39` green (`--phosphor` and `F11`).
- **Halved active VRAM scanout rate in `525i`:** Each `59.94 Hz` interlaced field scans `171` active lines and reads `327,992` VRAM words per second (half of `370p60`'s `658,282` words per second). Five HBLANK `RAS#` refreshes per `63.56 µs` line add `11,907` lower-bus refresh cycles per second over `370p60` and keep total QuickDraw clocks slightly below `370p60` at the `3.5795 MHz` CPU clock (`bench-ula` in `README.md`).

## What the chips cost

Discrete TTL has zero mask cost before the first machine and a high parts and assembly cost on every machine. Full-custom NMOS has a high design and mask cost before the first machine and a low unit cost only in mass production. An uncommitted logic array or gate array customizes only the final one or two metal interconnect layers on stockpiled base wafers and starts to save money against discrete TTL at about 1,000 pieces.

All prices in the three tables and notes below are in nominal 1979 to 1982 US dollars or British pounds, unadjusted for inflation (`£1` traded between `\$1.75` and `\$2.35` across 1979 to 1982):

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

### Seven 40-pin ULA masks against five full-custom NMOS designs

A 16-bit workstation with three peripheral stations uses seven distinct single-layer-metal 40-pin ULA masks under 1,000 gates each across 4 slice ULAs, 1 control ULA, 1 CRT video ULA, 1 2-bit ring host ULA, and 3 copies each of the three peripheral station ULAs (16 total 40-pin ULAs per system). The table below compares that 7-mask 1979 ULA chipset in nominal 1979 to 1982 US dollars against 5 separate full-custom NMOS chip designs and a discrete `Am2901` and TTL board:

| Metric | 7 ULA masks | 5 custom NMOS | Am2901 + TTL |
|---|---|---|---|
| Upfront NRE | \$70,000 to \$160,000 turnkey (~\$150,000 owning Ferranti's CAD station) | \$1.25M to \$2.5M+ | \$0 chip NRE (multi-layer PCB NRE only) |
| Team and schedule | 1 to 2 engineers, ~6 months | 15 to 25 engineers and drafters, ~2+ years | 1 to 2 engineers, 3 to 6 months |
| Silicon @ 1,000 systems | \$125 to \$190 in ULAs + \$70 to \$160 amortized NRE (\$195 to \$350 total) | commercial foundries refused 1,000-unit runs (\$1,250 to \$2,500+ NRE alone) | \$350 to \$600+ (4 `Am2901` slices cost \$80 to \$100 before PROMs and ~150 TTL DIPs) |
| Silicon @ 100,000 systems | \$32 to \$52 in ULAs (slice ULA at 400,000 units; station ULAs at 300,000 each) | \$15 to \$30 in ICs + \$12 to \$25 amortized NRE (\$27 to \$55 total) | uncompetitive on board area, power and assembly |
| 32-bit upgrade NRE | \$0 (8 copies of the same slice ULA) | \$1M to \$3M+ and 2 to 3 years for new 32-bit silicon | wider multi-layer PCB and double the slice TTL |

- **Volume multiplication from identical slices and stations:** Every 25,000 16-bit systems consume 100,000 slice ULAs and 75,000 copies each of `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v` and `rtl/ula_ring_io.v`. All four repeated masks reach high-volume ULA pricing (\$2 to \$4 per plastic 40-pin DIP in nominal 1980 to 1982 dollars) at a quarter to a third of the system volume a single-use custom chip needs.
- **No crossover penalty at 100,000 systems:** Five full-custom NMOS chips do not beat the ULA chipset on total amortized cost per machine even at 100,000 systems. A 1984 to 1985 revision can collapse the host CPU ULAs onto one 4,000- to 8,000-gate CMOS gate array and each station onto one `rtl/ula_periph.v` gate array from the same gate-level logic without hand-drawn NMOS masks.
- **Zero-NRE width scaling:** Widening a full-custom 16-bit NMOS processor to 32 bits required a new multi-year VLSI design (68000 to 68020, 8086 to 80386). Widening the ULA workstation to 32 bits or 64 bits places 8 or 16 copies of the existing 4-bit slice ULA on the board with zero new mask NRE.

### Complete 1979 workstation bill of materials

`rtl/soc_ula.v`, `rtl/ttl_parts.v` and `util/board_svg.c` enumerate every package across the 16-bit main PCB and the three strapped `ula_station8` peripheral cards. The table below prices the complete four-board electronics set and OEM peripherals in nominal US dollars for a 1,000-system 1979 startup run (`64` `4116` `16K` by 1 DRAMs and `2716` EPROMs) and a 25,000-system 1982 volume run (`16` `4164-15` `64K` by 1 DRAMs and `2316E` mask ROMs):

| Subsystem | Parts across 4 PCBs | 1979 @ 1k (\$) | 1982 @ 25k (\$) |
|---|---|---|---|
| 40-pin ULAs + NRE | `16` single-metal 40-pin DIPs across 7 masks (`4` `ula_slice4`, `1` `ula_ctrl`, `1` `ula_video`, `1` `ula_ring_host`, `3` each of `ula_hf8_ctl`, `ula_hf8_dp`, `ula_ring_io`) | 200 to 350 | 45 to 75 |
| 128KB main + CRT RAM | `64` `MK4116-2` (`16K` by 1, 150 ns, split `MA[15]` + `MA[0]`; or `MK4116-3` 200 ns) in 1979; `16` `4164-15` (`64K` by 1, 150 ns) in 1982 | 380 to 575 | 80 to 110 |
| Stack + station SRAM | `8` `2148` or `2114L-2` (`1K` by 4) stack SRAMs + `13` `2114A-2` (`1` host event FIFO + `12` across 3 stations) | 85 to 185 | 40 to 65 |
| Firmware ROMs | `5` `2K` by 8 ROMs (`2` host 4KB kernel + `3` shared `periph8` images): `2716` UV-EPROM in 1979; `2316E` mask ROM in 1982 | 75 to 125 | 20 to 30 |
| TTL, drivers + PCBs | `3` `74S373`, `10` `74LS193`, `5` `74LS374`, `4` `74LS157`, `2` `74LS245`, `1` `74LS138`, `1` `74LS175`, `1` `74LS153`, `1` `74LS244`, `2` `74LS393`, `74LS` glue, `MC1488`/`1489`, `7438`, `15.6672 MHz` crystal, 10-pin IDC cables, 4 FR-4 PCBs | 75 to 120 | 55 to 85 |
| 4-PCB electronics | complete 16-bit 128KB CPU, CRT video, 2-bit ring and 3 Forth peripheral controllers | 815 to 1,355 | 240 to 365 |
| OEM peripherals | 12- to 15-inch TTL or RS-170 `P4` monochrome CRT (\$110 to \$175), Shugart `SA800`/`SA850` 8-inch drive (\$280 to \$450, or 5.25-inch `SA400` at \$175), keyboard + quadrature mouse (\$90 to \$160), PSU + enclosure (\$110 to \$180) | 590 to 965 | 430 to 680 |
| Turnkey workstation | complete self-hosted bitmapped workstation ready to ship | 1,405 to 2,320 | 670 to 1,045 |

- **DRAM dominates the 1979 electronics bill:** Four 16-chip banks of `16K` by 1 `MK4116-2` DRAMs split across `MA[15]` (`32` Fast-RAM chips on `AD[15:0]` and `32` VRAM chips behind two `74LS245` transceivers and four `74LS157` muxes) provide 128KB at `3.92 MHz` on `doc/ula-board.svg`. Those 64 DRAMs (64,000 chips across a 1,000-unit run) account for nearly half of the 1979 four-board cost and cost more than all 16 forty-pin ULAs and their amortized seven-mask NRE combined. Single-supply `64K` by 1 `4164-15` DRAMs collapse that 128KB array to 16 packages in a single unified bank by 1981 to 1982.
- **Stack SRAM speed grade tracks clock choice:** Standard 200 ns `2114L-2` static RAMs serve the 256-cell stacks at the `2.61 MHz` (`383 ns`) and `3.92 MHz` (`255 ns`) DRAM clocks at the low end of the SRAM range. Fast 70 ns `2148` HMOS static RAMs support the `7.8336 MHz` (`128 ns`) board at the high end.
- **Workstation pricing five years before the Macintosh:** A \$1,405 to \$2,320 turnkey manufacturing cost in 1979 supports a \$3,995 to \$4,995 list price at a 2.2- to 2.5-times OEM hardware margin. Contemporary Alto, PERQ and Star bitmapped workstations sold for \$18,000 to \$32,000. Apple's 1983 Lisa sold for \$9,995.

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

Atari's 810 and Commodore's 1541 disk drives each embedded an 8-bit microprocessor inside the drive. The repository implements two 40-pin ULA peripheral station designs. Both designs execute unmodified 16-bit Hexaforth control words from a 2,048-byte `2716` EPROM with 2,048 bytes of external `2114A` static RAM:

| Part | 1979 3-ULA 8-bit | 1984 1-ULA 16-bit |
|---|---|---|
| CPU ULAs | `rtl/ula_hf8_ctl.v` + `rtl/ula_hf8_dp.v` (8-bit parallel ALU executing 16-bit instructions) | `rtl/ula_periph.v` (nibble-serial 16-bit ALU stepping 4 bits per clock) |
| Ring and I/O ULA | `rtl/ula_ring_io.v` (10-pin 2-bit ring tap, 8-bit UART/PS/2/MFM shifter, `74LS374` strobes, 8 GPIO pins) | integrated on `rtl/ula_periph.v` (`rtl/ula_ring_tap2.v`, 16-bit shifter, 19 GPIO lines, quadrature counters) |
| ROM | one `2716` `2,048` by 8 EPROM (`$000..$7ff`, `forth/periph8.fs`, `periph8-rom`) | one `2716` 2KB EPROM (`$0000..$03ff`, `forth/periph.fs`, `periph-rom`) |
| RAM | four `2114A` `1,024` by 4 static RAMs (`$800..$bff` stacks, variables and hot-patches; `$c00..$fff` 1KB sector buffer) | four `2114A` static RAMs at `VAR_BASE` (`$2000..$23ff`) plus one `2114A` stack SRAM (`ttl_periph_mem`) |
| Stacks | `T` and `B` on `rtl/ula_hf8_dp.v` above 16-byte `DS` and 16-entry 11-bit `RS` in `$800..$83f` via two `74LS193` counters | `T` and `R` on `rtl/ula_periph.v` above 128-cell external `2114A` data and return stacks |

`forth/cross.fs` compiles both controller firmware images starting at `main` and `quit`. `forth/periph8.fs` filters `util/fuse.h`'s symbolic peephole superoptimizer (`hf8-fuse`, `hf8-two` and `hf8-lit`). Sixteen-bit control-word fusion then emits legal 8-bit-cell instructions without an 8-bit opcode design. Controller firmware omits the interactive Forth interpreter and dictionary. The kernel ROM and dictionary exceed 2KB (`examine-16`).

### What it adds up to

- `gates` synthesizes `rtl/ula_hf8_ctl.v`, `rtl/ula_hf8_dp.v` and `rtl/ula_ring_io.v` under 1,000 gates each with zero internal RAM blocks, zero `$mul` arrays, zero transparent latches and 38 signal pins plus `VCC` and `GND` (`README.md`). All three masks fit 1978 to 1979 single-layer-metal 40-pin ULAs (`CDI HCS-1200`, Ferranti `5C` and `5R`/`RA`). The combined two-chip 8-bit parallel Hexaforth CPU uses under a fifth of the gates of a Z80 (`tv80`) and completes 8-bit ALU instructions in 3 to 4 clocks (~0.7 MIPS at 2.61 MHz or ~1.0 MIPS at 3.92 MHz).
- `rtl/ula_ring_io.v` fits inside one single-layer-metal 40-pin ULA by sharing one 16-bit shift register (`ring_sr`) across incoming headers, `OP_ENUM` station numbering and outgoing frames, forwarding passing payload parcels combinationally in `R_PASS`, and sharing one 8-bit serial shift register across 8N1 UART, 11-bit PS/2 and double-buffered IBM `$A1FE`/`$A1FB` MFM floppy transfers.
- `gates` synthesizes the single-chip 16-bit nibble-serial consolidation design (`rtl/ula_periph.v`) with zero internal RAM blocks and zero `$mul` arrays for mid-1980s 10,000-gate CMOS arrays (`README.md`).
- The 2,048-byte controller RAM totals 16,384 bits across four external `2114A` `1,024` by 4 static RAMs. `ula_station8` maps its 16-entry data and return stacks into the bottom 64 bytes of those four `2114A` chips (`$800..$83f`) and does not need a fifth SRAM chip.
- Contemporary single-chip microcontrollers integrated comparable ROM and far less RAM. Motorola's `6801` provided 2,048 bytes of ROM, 128 bytes of RAM and 29 I/O lines. Intel's 1980 `8051` provided 4,096 bytes of ROM, 128 bytes of RAM and 32 I/O lines.
- Half of the controller's 2KB RAM buffers one 1,024-byte disk block (`$c00..$fff` on `ula_station8`, `$2200..$23ff` on `rtl/ula_periph.v`). That 1KB buffer decouples the ring from the rotating disk.

### Speed against 8-bit controllers

`ula_station8` executes 8-bit parallel ALU operations in 3 to 4 clocks (`250,000` to `330,000` Forth operations per second at `1.0 MHz`, or ~1.0 MIPS at `3.92 MHz`). `rtl/ula_periph.v` executes native 16-bit cell operations 4 bits per clock (`README.md`, `verilog-cases-ula-periph`, `verilog-session-ula-periph`, `verilog-rom-ula-hf8`). Subroutine returns fold into the preceding ALU instruction at zero extra clocks on both designs. The table below compares both peripheral Hexaforth designs against contemporary 8-bit microprocessors and 40-pin microcontrollers with every chip clocked at 1.0 MHz (`1 µs` per clock):

| Chip | Clocks / op | Width | 16b add+store (µs) | Forth (words/s) |
|---|---|---|---|---|
| `ula_station8` (2 CPU ULAs) | 3 to 4 | 8-bit (16b ISA) | ~28 (byte pairs) | 250,000 to 330,000 |
| `ula_periph` (1 SoC ULA) | 13 to 32 | 16-bit | ~90 (4 Forth ops) | 39,400 to 51,300 |
| Intel `8048` (1976) | 15 or 30 (`÷15`) | 8-bit (64B RAM) | ~300+ (banked 8b) | does not fit Forth |
| Intel `8051` (1980) | 12 to 48 (`÷12`) | 8-bit (`DPTR` 16b) | ~180 to 216 (`MOVX`) | ~2,500 to 4,000 |
| RCA `1802` (1976) | 16 or 24 (`÷8`) | 8-bit (16b regs) | ~160 to 200 | ~4,000 to 6,000 |
| Zilog `Z80` (1976) | 4 to 23 | 8-bit (`HL`/`DE`) | 73 (hand ASM) | ~6,500 to 10,000 |
| MOS `6502` (1975) | 2 to 7 | 8-bit (256B stack) | 26 (ZP) / 34 (abs) | ~5,000 to 7,500 |

- **Against 40-pin 8-bit microcontrollers (`8048`, `8051`, `1802`):** Contemporary 40-pin microcontrollers divided the oscillator clock by 8 to 15 per 8-bit machine cycle. `rtl/ula_periph.v` steps one 4-bit nibble on every clock edge (`13` clocks for `1+` and roughly 18 to 25 clocks for a 16-bit variable access or ALU instruction) and completes 16-bit operations in roughly half the clocks of an `8051` or `1802` at the same crystal frequency.
- **Against 1 MHz `6502` and `Z80` Forth and drive firmware:** Indirect-threaded `FIG-Forth` on a `6502` or `Z80` took 100 to 200 clocks per word inside `NEXT`, `DOCOL` and software stack indexing. `rtl/ula_periph.v` executes compiled Forth at 1 MHz five to eight times faster than a 1 MHz `6502` or `Z80` running `FIG-Forth` and within roughly twenty percent of hand-written 1 MHz `Z80` assembly on 16-bit memory loops. The 512-word sector loop in `forth/periph.fs` takes about 175 clocks per 16-bit word (~11 KB/s at 1 MHz), compared with 0.4 KB/s on Commodore's 1 MHz `6502` 1541 drive and 1.5 KB/s on Atari's 500 kHz `6507` 810 drive.
- **Clock headroom on 200 ns static RAM:** A 1 MHz `6502` required memory access within one ~450 ns clock phase. `rtl/ula_periph.v` has a 4-bit on-chip carry chain and transfers one nibble per clock across external `2114A` static RAMs. Standard 1979 200 ns `2114A-2` parts run `rtl/ula_periph.v` at the workstation board's 2.6112 MHz and 3.9168 MHz DRAM clocks (`15.6672 MHz ÷ 6` and `÷ 4`). The 3.92 MHz clock delivers 155,000 to 200,000 16-bit Forth instructions per second and streams double-density 8-inch Shugart sectors at roughly 43 KB/s.

### The pins and the data line

Shugart's 8-inch floppy bus uses 19 active signals. `ula_station8` drives those 19 signals across an external `74LS374` octal output latch plus the 8 GPIO pins and serial shift pins of `rtl/ula_ring_io.v`. `rtl/ula_periph.v` integrates all 19 signals directly inside its 19 device I/O pins (below the 29 I/O lines of a 40-pin `6801`). Software-driven output bits handle low-rate control signals and pulses (drive select, step, direction, head load and write gate).

Raw double-density MFM bit cells arrive in under 3 µs (~1 µs per instruction at 1.2 MHz) and outrun bit-banged software polling. The 8-bit shift register in `rtl/ula_ring_io.v` groups incoming flux bits into double-buffered bytes every 16 µs (`forth/periph8.fs`), and the 16-bit shift register in `rtl/ula_periph.v` groups incoming flux bits into 16-bit cells every ~32 µs (`forth/periph.fs`). Western Digital's `FD1771` byte-framed MFM data the same way for the `6507` in Atari's 810 drive.

### A toolkit in ROM, a personality in RAM

`forth/periph8.fs` (`periph8-rom`) and `forth/periph.fs` (`periph-rom`) each compile one universal 2KB page-0 ROM for every station on the ring. External `2114A` static RAM stores dispatch vectors, downloadable hot-patches and the 1KB sector buffer:

- Every station runs the identical `2716` ROM and reads two cable-strap pins (`strap[1:0]` on `rtl/ula_ring_io.v` or `gpio[18:17]` on `rtl/ula_periph.v`) on reset to initialize its power-on baseline personality (`00` 8N1 RS-232 UART console, `01` 19-wire Shugart SA850 8-inch floppy, `10` PS/2 Set-2 keyboard and 5-wire quadrature mouse, or `11` unstrapped parallel and GPIO controller).
- Four RAM dispatch vectors (`'on-frame`, `'on-idle`, `'read-sect` and `'write-sect`) route ring frames, idle polling and sector transfers through RAM.
- Both ROMs answer `OP_POKE` (`0x04`) and `OP_CALL` (`0x05`) ring frames directly from ROM. The booted host writes compiled 16-bit Forth instructions into `2114A` RAM (`$880..$bff` on `ula_station8` or `$2040..$21ff` on `rtl/ula_periph.v`) and calls RAM entry points to repoint dispatch vectors or activate new peripheral personalities without resetting the station (`verilog-rom-ula-hf8`, `verilog-rom-ula-periph`, `rtl/tb_periph_rom.cpp`).
- Commodore's 1982 1541 drive used the same pattern on a 6502 with 16KB of ROM and 2KB of RAM via host memory-write and memory-execute commands.
- Buffering one 1,024-byte disk block in the upper half of RAM (`$c00` through `$fff` on `ula_station8`, `$2200` through `$23ff` on `rtl/ula_periph.v`) leaves 1,024 bytes (`$800` through `$bff` or `$2000` through `$21ff`) for station variables, the PS/2 FIFO and downloadable personality code.

Cold power-on starts with code only in ROM while the boot disk resides behind the drive controller. One of three ROM placements bootstraps block 0:

| Boot ROM placement | Consequence |
|---|---|
| Boot drive controller ROM | The boot drive's controller ROM includes Shugart track-0 seek and sector-read primitives alongside the ring toolkit under `MODEL.md`'s host boot contract. Either the boot drive has a distinct ROM or every controller ROM includes those floppy primitives |
| Main CPU ROM | The main CPU ROM transmits the floppy personality over the ring at reset. That placement couples the host ROM to drive mechanics and consumes scarce bytes in the 4KB host ROM (`check`) |
| Dedicated ring boot-ROM station | A small ROM-only ring station broadcasts controller personalities (and can also feed a diskless host CPU via `ipl`) at the cost of one extra ring tap |

The main CPU loads remaining peripheral personalities from disk files once the boot drive serves blocks. Station 1 serves the early boot console throughout bootstrap (`rtl/hf_ring_term.v` on `rtl/soc.v` and `st1_uart` on `rtl/soc_ula.v`).

### What peripheral stations cost against 1979 alternatives

Advertisements in *Byte* from 1979 and 1980 establish nominal US component prices for contemporary peripheral controllers:

- Western Digital's `FD1791` (`WD1791`) double-density floppy controller IC sold for \$35 to \$59 as a bare chip without sector RAM, DMA or an analog data separator (~\$25 to \$35 in 1,000-piece OEM lots, or \$219 on an assembled S-100 card).
- Intel's `8257` DMA controller sold for \$18 to \$25 and prevented `FD1791` byte overruns every 16 µs during graphics and video refresh.
- Intel's `8748` UV-EPROM 8-bit microcontroller sold for \$50 to \$60 in small runs before committing to a mask-ROM `8048` (~\$8 to \$12 in 5,000-piece lots plus a \$3,000 to \$5,000 mask charge per firmware revision).
- Intel's `8251A` UART, `8253` baud timer and `8255A` parallel interface sold for \$18 to \$26 combined.
- Intel's `2716` 2KB EPROM dropped from \$25 to \$38 in early 1979 to \$9 to \$15 by 1980. Mask-programmed `2316` 2KB ROMs cost \$3 to \$5 in 3,000-piece lots. Commodity `2114A` `1,024` by 4 static RAMs cost \$4 to \$6 retail (~\$3.00 to \$3.50 OEM).

The table below compares whole-workstation peripheral I/O BOM costs (8-inch double-density floppy, keyboard and quadrature mouse, and RS-232 console) in nominal 1979 to 1981 US dollars across 1,000-system and 25,000-system runs:

| Approach | Chip NRE (\$k) | 1k run (\$) | 25k run (\$) | Host impact | New bus support |
|---|---|---|---|---|---|
| Bit-banged TTL (Disk II style) | 0 | 20 to 30 | 15 to 22 | halts tasks and mouse during disk I/O | none |
| Main-bus LSI (`FD1791`, `8257`, `8251A`, `8748`/`8048`) | 0 to 4 | 95 to 155 | 55 to 80 | DMA contends with RAM; bloats 4KB ROM | new \$200+ card per bus |
| `6502` or `Z80` per device (1541 / 810 style) | 0 | 160 to 260 | 95 to 140 | none on fast links; 16KB ROM per drive | separate 8-bit codebase |
| Three 1979 `ula_station8` boards (`forth/periph8.fs`) | 30 to 54 | 115 to 165 | 48 to 72 | zero DMA stalls; 97-line Forth host driver | live `OP_POKE`/`OP_CALL` |
| Three single-chip `ula_periph` stations (`forth/periph.fs`) | 15 to 30 | 85 to 120 | 38 to 55 | zero DMA stalls; 97-line Forth host driver | live `OP_POKE`/`OP_CALL` |

- **Eight-fold smaller peripheral ROM:** Commodore's `6502`-based 1541 drive required 16KB of ROM (eight `2716` equivalents) for 8-bit machine code. Dense 16-bit Forth control words fit the ring monitor, UART, Shugart SA850 floppy, PS/2 keyboard and quadrature mouse drivers into one 2KB `2716` (`forth/periph8.fs`, `forth/periph.fs`, `README.md`) and save \$20 to \$50 of 1979 ROM silicon per workstation.
- **Three-fold volume multiplication on every station ULA and one ROM:** Every workstation uses three identical peripheral stations and three copies of the same 2KB ROM image. A 1,000-workstation startup batch consumes 3,000 copies of each station ULA and 3,000 identical ROMs and crosses `2316` mask-ROM minimum quantities immediately. A 25,000-workstation run reaches 75,000-piece pricing on every station chip.
- **Avoiding the \$60 `8748` EPROM penalty and mask-ROM respins:** Harvard-architecture `8048` and `8051` microcontrollers cannot execute downloaded patches from internal data RAM. Every `ula_station8` and `ula_periph` station boots from its shared 2KB ROM and accepts live `OP_POKE` and `OP_CALL` patches into external `2114A` RAM from the boot floppy at \$0 hardware respin cost.
- **Replacing a 100-pin backplane with a 10-pin ring header:** External peripherals (SASI hard disks, IEEE-488 instruments, Centronics printers or RS-422 LAN taps) daisy-chain onto the 10-pin 2-bit ring outside the enclosure without a multi-slot backplane or card cage.

### The ring

Each station has one parcel link in and one parcel link out (`rtl/hf_ring_tap.v`). Hewlett-Packard's early-1980s HP-IL instrument loop used the same ring topology ("messages are passed from one device to the next until they return to the originator"):

- Point-to-point unidirectional links have one sender and one receiver per wire and avoid shared tri-state buses and backplane address decoding.
- Each station's tap forwards frames addressed to other stations in one clock cycle and injects local frames between passing frames.
- Every station tap remains clocked so frames traverse the closed loop.
- `rtl/hf_ring_host.v` bridges console ports `0xf1`, `0xe0` and `0xe1` directly to station 1 (`rtl/hf_ring_term.v`) in hardware so the 4KB ROM console operates before any Forth ring driver loads.

### Taking the 2-bit ring outside the box

Each ULA's 10-pin ring interface (`rtl/ula_ring_tap2.v`) has five outgoing lines and five incoming lines (`D[1:0]`, `LAST` and `VALID` forward plus `READY` upstream) timed to a shared board `CLK`. Extending a ring hop outside the workstation enclosure forwards `CLK` alongside those five signals (`6` signals per hop) and crosses between separately AC-powered 1979 drive or instrument cabinets. Two 1979 cabling tiers cover short desk-side ribbons and room-scale differential cables (nominal 1979 to 1981 US dollars):

| Tier | Cable and plug | 1979 drivers | 3.92 MHz hop (m) | 7.83 MHz hop (m) | Port cost (\$) |
|---|---|---|---|---|---|
| Desk-side ribbon | 14-wire `28 AWG` IDC ribbon, odd wires `GND`, `220/330 Ω` termination | `74LS244` and Schmitt `74LS240` | 1.5 to 2.0 | ~0.5 | 2 to 3 |
| External bus | 6-pair `24–26 AWG` `100–120 Ω` shielded twisted pair on `DA-15` D-sub | `AM26LS31` and `AM26LS32` RS-422 | 15 to 20 | 6 to 8 (30+ w/ skid) | 8 to 12 |

- **Ground-offset immunity across AC cabinets:** External 1979 8-inch Shugart enclosures ran 115V AC induction spindle motors on separate power cords and shifted chassis ground potential relative to the host. Single-ended TTL cables radiate RF and glitch on ground bounce past a few feet at 3.92 to 7.83 MHz. AMD's 1977 `AM26LS31` and `AM26LS32` quad RS-422 drivers and receivers cost \$2.50 to \$3.50 per package, tolerate ±7V of common-mode ground offset, and drive `120 Ω` terminated twisted pairs at up to 10 Mbps over 12 meters or more.
- **Forward skew and `READY` round-trip flight time:** Forwarding `CLK` source-synchronously on a twisted pair beside `D[1:0]`, `LAST` and `VALID` keeps pair-to-pair skew below roughly 0.5 ns per meter. The upstream `READY` handshake determines the synchronous hop length. Copper adds roughly 5 ns per meter in each direction (`10 ns/m` round-trip) on top of roughly 45 ns of `AM26LS31` driver, `AM26LS32` receiver and ULA setup delay. A 3.92 MHz clock (`255 ns` period) leaves 210 ns of flight budget for 15 to 20 meters per hop. A 7.83 MHz clock (`128 ns` period) leaves 83 ns for 6 to 8 meters per hop synchronously, or over 30 meters when a two-flip-flop skid latch registers `READY`.
- **Loop-heal bypass for unplugged or powered-off enclosures:** An open tap breaks a closed ring. Rear `DA-15` ring ports keep the loop closed with either a passive loopback cap on the final `RING OUT` jack or a \$1.50 `5V` reed relay (or `AM26LS32` fail-safe mux) keyed to the external peripheral's `+5V_SENSE` pin. HP-IL and IBM `8228` Token Ring hubs used the same automatic bypass switch.

## To be decided

- Task stack slice sizes remain open if `STACK_CELLS` grows beyond 256 cells.
- `rtl/hexaforth.v` still fixes its depth registers at eight bits rather than sizing them from `DEPTH`.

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
- The ZX81's array, the ZX Spectrum's `5C` and `6C` ULAs, and Ferranti's CDI `RA` (`2.5 ns`), `RB` (`7.5 ns`) and `RC` (`15` to `20 ns`) speed-power options: <https://en.wikipedia.org/wiki/ZX81>, <https://en.wikipedia.org/wiki/Uncommitted_logic_array> and <https://archive.org/details/FerrantiQ.RefULA1984>
- Mostek `MK4116` (`16K` by 1 DRAM: `MK4116-2` `150 ns` / `320 ns` / `170 ns` page mode, `MK4116-3` `200 ns` / `375 ns`, and 128-row `2 ms` refresh): *Mostek Memory Data Book and Designer's Guide* (1980): <https://archive.org/details/mostek-memory-data-book-and-designers-guide-1980>
- Intel `2117-2` (`150 ns` / `320 ns`), `2118-3` (`100 ns` / `235 ns` single-`+5V` `16K` by 1 HMOS DRAM) and `2147` (`55` to `70 ns` `4K` by 1 HMOS static RAM), and Three Rivers PERQ four-bank `4116` interleaving: *1979 Intel Component Data Catalog*, Section 3 (<https://archive.org/details/intel-databooks-1979-component-data-catalog>) and <https://en.wikipedia.org/wiki/PERQ>
- British prices of 1980: the advertisements of *Practical Electronics*, October 1980, *Everyday Electronics*, September 1980, and *Electronics Today International*, January 1980 (worldradiohistory.com)
- US prices of 1979 to 1980 (`74LS00`, `2114`, `Am2901`, `FD1791`/`WD1791`, `8251`, `8257`, `8748`, `2716`): Jameco Electronics, Jade Computer Products and Quest Electronics advertisements in *Byte*, 1979 and May 1980: <https://archive.org/details/byte-magazine-1980-05>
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
- RS-422 (`AM26LS31`, `AM26LS32`, 10 Mbps differential twisted-pair signaling): <https://en.wikipedia.org/wiki/RS-422>
- EIA RS-170 / NTSC `525i` (`14.31818 MHz` = `4 × 3.579545 MHz`, `262.5` lines per `59.94 Hz` field) and JEDEC/TEPAC CRT phosphors (`P4`, `P3` and long-persistence `P39` `Zn2SiO4:Mn,As`): <https://en.wikipedia.org/wiki/NTSC> and <https://en.wikipedia.org/wiki/Phosphor#Standard_phosphor_types>
