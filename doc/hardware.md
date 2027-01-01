# The machine as hardware

What the machine would be made of, as chips: how deep its stacks are compared with other Forths', where a stack can be kept and what each place costs, video scanout and memory contention, how many pins it needs, how the CPU divides among several chips, what the parts cost, the 16-bit parcel ring, and a controller for each device that is this CPU again. `rtl/soc.v` implements the raster video scanout, memory contention and the 16-bit parcel ring in Verilog. The chip partitioning and CPU-based peripheral controllers below are hardware design notes. The machine stays as `MODEL.md` defines it.

Figures measured from the tree are printed by the targets this file names. A figure here either describes another machine or a part, with its source at the end, or follows from the machine's definition.

## How deep a stack is

Each stack is `STACK_CELLS` cells (`MODEL.md`), and the tasks share them. `spawn` gives a task a part of each stack, starting at the cell it is given. The main task starts at the bottom, and the viewer's tasks and the Forth window's task start further up (`view.fs`, `term.fs`), so a task can use only its part of a stack.

`memory-map-16`, and the same target for each other machine, prints what the system uses: the highest cell of each stack that a boot and the desktop reach, what the return stack held then, word by word, and how many files were being read. A file that is being read keeps cells on the return stack until it has been read, and a file read from inside another file keeps its own as well (`files.fs`). The question of depth came from those cells, because a dictionary with several chains would keep a head for each chain among them (`doc/dictionary.md`).

Other Forths:

| | Data stack | Return stack |
|---|---|---|
| Gforth, by default | 16K cells | 15K cells |
| Forth-83, the minimum a system is tested with | 64 bytes: 32 cells of 16 bits | 48 bytes: 24 cells |
| Forth 2012 | set by each system, which reports it (`STACK-CELLS`) | the same (`RETURN-STACK-CELLS`) |
| J1 | 33 | 32 |
| WISC CPU/16, built from TTL | 256 | 256 |
| Novix NC4016 | 256, in RAM off the chip | in RAM off the chip |
| Harris RTX 2000 | 256, on the chip | 256, on the chip |

- A Forth that is a program on a computer has thousands of cells. The Forths that are hardware have about 32, or 256.
- Koopman measured programs as they ran: "a stack size of 32 will eliminate stack buffer overflows for almost all programs". The deepest of them reached 52 cells of the data stack and 39 of the return stack. Those are running programs, and a system that compiles one file from inside another keeps more on its stacks than a running program does.
- GreenArrays' chips have circular stacks: when too much is pushed, the oldest cell is overwritten.

## Where the Verilog keeps a stack

In `rtl/hexaforth.v`:

- T, N and the cell under N are registers, and so are R and the cell under it.
- Below them, each stack is a memory of `DEPTH` cells. It is written at one address, from the register above it, and read asynchronously at two addresses, so an instruction that drops two cells takes two neighbouring cells from it in one cycle.
- The memory's addresses come from the depth, which is a register, so they are ready before the instruction is decoded. What is read goes only into the registers, which keeps the memory off the ALU's inputs and off an instruction's timing path.
- The depths are eight-bit registers whatever `DEPTH` is, and so are the depth a port is setting, the value a depth port returns, and what the test bench compares (`rtl/tb.cpp`), so a deeper stack takes more than a change to `DEPTH`.

`vm.c` and the AArch64 kernels keep a stack in the host's memory, and `STACK_CELLS` sets how much of it.

## What a deeper stack costs

The two stacks together are twice `STACK_CELLS` cells:

| Cell | Both stacks, 256 cells each | 512 cells each |
|---|---|---|
| 16 bits | 8,192 bits | 16,384 bits |
| 32 bits | 16,384 bits | 32,768 bits |
| 64 bits | 32,768 bits | 65,536 bits |

What that costs depends on where the stacks are kept.

- **In the FPGA's LUTs, as now.** On the ECP5 that `synth` places for, a memory that is read asynchronously is made of RAMs of 16 by 4 bits, six LUTs each, and a stack is built once for each address it is read at, which is twice, so the stacks' cells double when the depth doubles. `synth` prints the size of the whole system, and the first lines of nextpnr's log beside it (`nextpnr.log`) give how many of its LUTs are RAM. Those are the stacks' cells, and they are a large part of the whole system.
- **In the FPGA's block RAM.** A block is 512 cells of 36 bits, with one write address and one read address. A stack of up to 512 cells takes one block for cells of 16 or 32 bits and two for 64, for each address it is read at, so depth is free up to 512. A block is read on a clock, so it needs the address a cycle early. That address is the depth as it will be, which is the value going into the depth register, so the read can stay within the cycle, but a cell that is pushed down and needed back in the next cycle must then bypass the RAM. This comes from reading the Verilog, and has yet to be built.
- **On a chip, as RAM cells.** A static RAM cell is six transistors a bit, which is one and a half gates of four transistors, and a cell read at two addresses takes more. By that count the stacks at 256 cells are already larger than the CPU that `gates` counts, at every cell size, and at 512 cells they are twice that. The Novix's gate array was too small for its stacks in 1985. The RTX 2000 after it had them on the chip, 256 cells of 16 bits each.
- **On a chip, as flip-flops.** A flip-flop is four gates by the rule `gates` counts by, before the logic that selects a cell, which is several times the CPU at 256 cells. A stack this deep rules flip-flops out.
- **In RAM chips beside the CPU.** Depth is free up to a chip's capacity. The static RAM of 1980 is 1,024 by 4 bits: the 2114A, at 100 to 250 ns, and the 2148, new that year, at about 70 ns. One chip holds four bits of a stack 1,024 cells deep, so a stack takes one chip for every four bits of its cell, whether it is 256 cells deep or 1,024.

## A machine of 1980

In 1980 a stack this deep is RAM chips beside the CPU, and that can be done within the cycle. The arrangement is the Novix NC4016's of 1985, with the parts of five years earlier:

- the top of each stack in the CPU's registers, as in the Verilog
- the rest of each stack in its own static RAM, addressed by its depth

The Novix did everything except a fetch, a store and a long literal in one cycle, at up to 8 MHz, with its data stack on a bus of its own, read or written "in parallel with other operations".

The stack RAM fits in the cycle because of where the stack memory sits in the Verilog's cycle (above): its address is known as the cycle starts, its cell is needed only as the cycle ends, and the instruction's own path stays clear of it. A RAM chip of 1980 is asynchronous: an address goes in and the cell comes out, which is what the Verilog's stacks already do. The RAM only has to be as fast as the cycle, and the cycle is at least one read of the main memory, because an instruction is fetched in every cycle.

A cycle would be lost in three cases:

- **An instruction that drops two cells** (`!`, `2drop`) takes two cells from the stack's memory in one cycle, and one RAM gives one. Either the RAM is two banks, the even cells and the odd cells, which doubles the chips and adds a second data bus to the CPU's pins, or such an instruction takes one more cycle. A store took two cycles on the Novix.
- **RAM slower than the cycle.** `LAT` sets how many cycles the main memory takes to answer, and only the main memory has that setting.
- **Stacks kept in the main memory,** as the 8086 and the 68000 keep theirs. Every refill is then a read of memory, and a pop costs what `@` costs.

## Video scanout and memory contention

`rtl/hf_video.v` scans the monochrome 1-bit framebuffer from `DISP_BASE` in main memory and drives `hsync`, `vsync`, `vde` and `vid_px`:

- The 16-bit raster scans 512 by 342 active pixels inside a 704 by 370 frame at 60.15 Hz (15.6672 MHz dot rate, 32 cell reads per active line).
- The 32-bit and 64-bit rasters scan 768 by 576 active pixels inside a 960 by 600 frame at 60 Hz (34.56 MHz dot rate).
- `VNUM` and `VDEN` advance the horizontal counter by the dot-to-memory clock ratio with an accumulator when `clk` runs slower than the dot rate.
- `rtl/hf_mem.v` maps main memory to one pseudo-dual-port block RAM array (`1W + 1R`) on an FPGA (`SINGLE_PORT=0`). Stores use the write port in parallel with reads. Video scanout borrows the single read port for one clock every `W` active pixels (`vreq`), while `rbusy` holds CPU reads off for that cycle.
- `SINGLE_PORT=1` in `rtl/soc.v` models a single-port RAM array. At full memory speed (`MUXED=0`), `rbusy` holds CPU fetches and data reads off on every active scanout read and every store (`vreq || we`). At the 1.2 MHz floor (`MUXED=1`), two 416 ns memory phases fit inside one 833 ns clock period: phase 0 serves video scanout without stalling the CPU, and phase 1 serves the CPU's single-port read or store.
- `verilog-video-64`, `verilog-video-32`, `verilog-video-16` and `verilog-video-16-sp` reconstruct one frame from `hsync`, `vsync`, `vde` and `vid_px` and compare every pixel against `vm.c`. `bench-scanout` times `bench/draw.fs` and `bench/view.fs` under single-port contention (`gates` reports `hf-video-16`).

## Pins

With the stacks in RAM, the CPU has three buses, each a cell wide: one for each stack's RAM and one for the main memory's data. That is 48 data pins for 16-bit cells, 96 for 32 and 192 for 64. The memory's address and the two depths add more. For the 16-bit machine, whose memory is all that a cell can address, the total is about 80 pins before the clock, control, the console and power.

- All three buses can be in use in one cycle, so each needs its own pins. An instruction is fetched from the main memory in every cycle, and `>r` and `r>` use both stacks' memories in one cycle: one stack refills from its RAM as the other pushes down into its own.
- The depths can stay off the pins. The WISC CPU/16 kept each as an eight-bit counter beside its RAM, which leaves the CPU one line to count up and one to count down.
- The kernel's ROM uses pins that are already there. It is on the main memory's bus, or with `HF_KROM` it is logic inside the CPU.

Packages of the time:

| Processor | Year | Pins |
|---|---|---|
| 68000 | 1979 | 64 |
| 68020 | 1984 | 114 |
| Novix | 1985 | 121 |
| 80386 | 1985 | 132 |

By those counts:

- 16-bit cells fit one chip in 1980 only with the depths counted off the chip and the memory's address and data on the same pins, as on the 8086.
- 32-bit cells fit one chip from about 1984. In 1980 they are a board, or a set of chips.
- 64-bit cells need more pins than a processor of the 1980s had.

What a pin costs:

- **A package.** In 1980 the pins are along two sides, a tenth of an inch apart, and 64 of them are over three inches long. More pins need a grid of pins under the package, which came in the following years and costs more: the package, its socket, and the layers of board under it.
- **The edge of the die.** A pin is a pad, and pads go round the edge of the die. A pad is far bigger than a gate and stays that size as gates shrink, so the number of pins sets how small a die can be. A small CPU with many pins is a large die that is mostly empty.
- **A driver.** A signal that leaves the chip drives a trace and other chips, a load a hundred times a gate's, or more. Its driver is big and slow and takes power, and a bus of drivers switching together disturbs the chip's own supply.
- **Time.** A stack in RAM off the chip adds to the cycle the time out through a pad, the RAM's access time, and the time back in through a pad.
- **The board.** Every pin is a trace and a joint.

With three buses, then, it is the pads that set the chip's cost. Each way to reduce the pins costs something else: a bus shared between two uses costs cycles, and stacks on the chip cost transistors.

## Several chips

The CPU is divided across the cell, into slices of a few bits. Dividing it by the function of its parts saves few pins: a bus is a cell wide whatever is at the end of it, so a chip that holds one part of the CPU has nearly as many pins as a chip that holds all of it. A slice has the same pin count at every cell size. The Am2901 of 1975 divides a register machine this way, with four bits and 40 pins a chip, and the Lilith of 1980 was built from them.

| Part | How many | What is in it |
|---|---|---|
| A slice of four bits | one for every four bits of the cell | its bits of T, N and the cell under N, of R and the cell under it, and of the program counter; its bits of the choice of IN, the logic and the adders; and its lines of each bus: the two stacks' RAM, the memory's data and the memory's address |
| Control | one | when an instruction is done: the waits for memory, for a shift and for the console; the two depths, which are the stack RAMs' addresses; the ports |
| A stack's RAM | one chip of 1,024 by 4 bits for each slice | its four bits of every cell under the registers |

What the machine's own design provides:

- The instruction is the control word. Each slice reads the same 16 lines of the instruction and derives its own selects from the instruction's fields, as `dec` does in the Verilog. `dec` is a function of the instruction alone, so the instruction's 16 lines take the place of microcode and of a bus of control signals.
- Cells of 16, 32 and 64 bits use the same chips: 4, 8 or 16 slices, as the Verilog is one text with the parameter `W`.
- The RAM is already in slices.

What passes from slice to slice:

- The carry of the adder, which serves `+`, `<` and `u<`, and the carry of the add of a literal. It ripples, or a look-ahead chip takes it. The carry is what makes the cycle longer as the cell gets wider.
- "All zero", for `=` and for the T that a conditional jump tests. Each is a line that any slice can pull down.
- The flag, which goes back to every bit, because true is every bit set.
- A literal, which is 12 bits placed at bit 0, 12 or 24. Each slice takes its own part of the literal from the instruction's lines.
- The carry of the program counter's increment. The program counter is a cell (`MODEL.md`, Code), so each slice has its own bits of it and of R, and the two meet inside a slice at a call and a return.

What needs the whole cell:

- A shift by T. In one chip, the Verilog computes it in a cycle of its own. Across slices it takes one bit a cycle through the neighbouring slices, or a shifter that has the whole cell on its pins.
- The multiply. It is a step for each bit, as the kernel's `um*` is, or a chip of its own. `gates` also counts the CPU without it.

An instruction that takes one cycle still takes one cycle, but the cycle is longer, because the pads and the carry are in it. A shift and a multiply cost cycles in proportion to their size unless they have chips of their own.

Counting the Verilog's signals gives about 56 pins for a slice of four bits and about 71 for a slice of eight, so in a package of 1980 a slice is four bits. That figure is a count of signals only.

## What the chips cost

TTL is free before the first machine and costs a good deal for each machine. A custom chip costs a good deal before the first one and little for each. A source from 1981 has a gate array starting to save money after about a thousand pieces.

| | Before the first | Each |
|---|---|---|
| TTL, in British advertisements of 1980 | nothing | a package of gates 11p to 18p; a RAM of 1,024 by 4 bits, 300 ns, £2.50 to £3.00 |
| A gate array, Ferranti's in 1982 | £5,000 a design on Ferranti's design system, which cost £46,500, or £15,000 for Ferranti to do the design | £1 to £2 a chip in high volume |
| A chip designed from scratch, as the Z80 and the 68000 were | still to find | still to find |

- Besides its parts, TTL costs board area, power and joints. In 1984 HP had a gate array at a fifth of the space, a quarter of the power and half the cost of the discrete circuit it replaced, and the single array in Sinclair's ZX81 replaced 18 chips of the ZX80.
- What an array held: about 1,200 gates around 1980, 4,000 as Ferranti delivered them in 1983, and nearly 8,000 in an HP CPU in 1985. The Novix was one array of under 4,000 gates. By `gates`' count the 16-bit CPU is several arrays in 1980, two in 1983 and one by 1985.
- As TTL, a package holds from four gates to a few dozen, so the same CPU is somewhere between a hundred packages and several hundred. The WISC CPU/16, which is a simpler machine, was under a hundred packages with its memory, on two boards, and took three cycles of 280 ns for an instruction on average.

Still to find: American prices of 1980 for TTL and for the Am2901, the price of an array in small quantities, and the cost of a chip designed from scratch before the first one is made.

## Devices

The system asks little of a device (`MODEL.md`, Other devices). Of a disk it asks a word that reads a block of 1,024 bytes and a word that writes one, and a block's number carries the disk in its top four bits. Of a keyboard and a pointer it asks a word that passes their events to `on-event`. This section is about what could be on the far side of those words.

### What the devices speak

- **An 8-inch drive with Shugart's interface.** Its connector has 50 pins, and every odd one is a ground. Of the other 25, 19 are signals: four selects, step, direction, head load, side select, write gate, write data, read data, index, track 00, write protect, ready, disk changed, two-sided, door lock and reduced write current. The two data lines carry the bits as they are on the disk, and every other line is a level or a pulse. Something outside the drive finds the sectors, times the steps, and encodes and decodes the data. Many of these drives have an AC motor for the spindle, and take AC as well as DC.
- **A sector of that disk can be a block.** A common double-density format has 77 tracks of eight sectors, each 1,024 bytes, which is 616 blocks a side.
- **A keyboard and a mouse.** They are a few wires and a short protocol (PS/2, Apple's ADB), or they are USB, which needs a host: enumeration, descriptors, hubs and the classes of device.

### Three ways to reach one

| | What the machine's ROM knows | What is outside the machine |
|---|---|---|
| A controller on the machine's own bus: a floppy controller chip, or one in Verilog | tracks, sectors and the timing of a transfer | drivers and terminators |
| A USB host chip, reached over SPI | a USB host | the chip |
| A serial bus with a controller in each peripheral, as Atari's SIO is | one protocol: a command, then a block or an event | a controller with each device |

SIO, which Joe Decuir designed in 1978, joins an Atari computer to its peripherals with one serial cable that goes from device to device. The computer sends a command of five bytes (the device, the command, two bytes for the command, and a checksum) while it holds a line of its own, COMMAND, low. The device answers, and then sends or takes the data. Atari's 810 drive has a 6507 and an FD1771 floppy controller inside it.

What that arrangement gives this machine:

- The system's two words for a disk are what a controller that deals in blocks answers, and the block's number already says which disk.
- The ROM's driver stays small. `examine` prints each driver's size: `port-disk.fs`, whose controller deals in blocks, is a fraction of `virtio-disk.fs`, which knows its device's insides. The memory tables that `check` prints give how much of each ROM is free.
- The tree has the start of it. The Verilog test bench's disk is a command over the console's line, a character and eight bytes (`bench/tb-disk.fs`, `rtl/tb.cpp`), and a machine that has no disk reads its image from that line (`ipl`, `nuc.fs`).
- A driver for a byte line is the same at every cell size.
- A program on another computer can be the peripheral, over a serial cable, before any controller is built.
- The drive's difficulty stays with the drive. Shugart's own interface for a controller, SASI, of 1979 to 1981, put a controller between the drive and a computer that reads blocks. It became SCSI.

How fast it has to be: SIO officially ran at up to 19,200 bits a second. The eight sectors of a track pass the head in one turn, which is a sixth of a second at an 8-inch drive's 360 turns a minute. That is over 390,000 bits a second of data alone, and a bus that keeps up with the drive carries at least that.

### A chip on the board

SPI suits a chip on the same board, such as a card or a flash memory that holds the disk. It has a line to select each chip, where a bus has addresses, and the machine clocks every bit.

- The master is a shift register a cell wide, a counter and a clock divider, behind device cells.
- The register sends its top bit first, which is how such chips take a byte. A block's cells are wanted as memory holds them, lowest byte first. So the same register is two device cells: one as it is, and one with its bytes reversed, which is only wiring. The driver then moves a block a cell at a time and swaps nothing. The same holds for the receiver of any byte line.

### What the Verilog has for a device

`rtl/hexaforth.v` brings the latched device cell address `ioa` (port `0xc0`) and the device read and write strobes (port `0xc1`) out on `dev_addr`, `dev_re`, `dev_we`, `dev_wdata`, `dev_rdata`, `dev_rready` and `dev_wready`. `rtl/soc.v` connects those ports and the CPU console ports (`0xf1`, `0xe0` and `0xe1`) to `rtl/hf_ring_host.v`, which maps device cells `$5f0` through `$5f7` inside the `$0000` through `$3fff` byte device window and clear of virtio slot headers.

### The 16-bit parcel ring in Verilog

`rtl/soc.v` connects the host adapter and four peripheral stations in a unidirectional 16-bit cut-through parcel loop (`gates` reports each module):

- Every hop has 16 data bits, an end-of-frame `last` bit, `valid` and `ready`. The first parcel of every frame has `{dst[3:0], src[3:0], op[7:0]}`.
- `rtl/hf_ring_host.v` sends an `OP_ENUM` (`0x01`) frame with payload `1` on reset. Each station's `rtl/hf_ring_tap.v` latches `my_id` from that payload, forwards `my_id + 1`, and passes frames addressed to other stations in one registered hop.
- Every station uses `rtl/hf_ring_tap.v` so an RTL state-machine station can be replaced by a 16-bit Hexaforth controller CPU without changing the ring wires, other stations, or the Forth drivers (`forth/ring.fs`, `forth/ring-disk.fs`, `forth/virtio-input.fs`).

| Station | Module | Kind | External pins and role |
|---|---|---|---|
| 0 (host) | `rtl/hf_ring_host.v` | host | bridges ports `0xf1`, `0xe0` and `0xe1` (`OP_PUTC`, `OP_KEY` and 16-slot `OP_CREDIT`), queues `OP_EVENT` triples at `$5f6` and `$5f7`, and buffers replies in a 1,024-parcel FIFO at `$5f0` through `$5f5` |
| 1 | `rtl/hf_ring_term.v` | 1 | bridges console frames to `tx_*` and `rx_*` |
| 2 | `rtl/hf_ring_disk.v` | 2 | answers `OP_SIZE` (`0x30`), `OP_READ` (`0x31`) and `OP_WRITE` (`0x33`) with 512-parcel (1,024-byte) block transfers on `disk_*` |
| 3 | `rtl/hf_ring_kbd.v` | 3 | decodes 11-bit PS/2 Set-2 frames (`$F0` break and `$E0` extended codes) on `ps2_clk` and `ps2_data` into `OP_EVENT` (`0x20`) key events |
| 4 | `rtl/hf_ring_mouse.v` | 3 | decodes 5-wire quadrature Gray-code steps on `mx_a`, `mx_b`, `my_a`, `my_b` and `m_btn` into `0` through `32767` coordinates and `OP_EVENT` frames |

## A controller for each device

Atari's and Commodore's drives each had a processor of their own, and here that processor can be this CPU. The picture so far:

- ROM inside it, 2,048 bytes
- static RAM inside it, 2,048 bytes
- stacks of 32 cells
- pins for its device, each a level the program reads or sets
- lines like SIO's to the other controllers and to the main CPU, in a ring

In the machine's terms:

| Part | What it is |
|---|---|
| The CPU | `rtl/soc.v` with cells of 16 bits. The size of its memory and the depth of its stacks are parameters already |
| The ROM | 1,024 instructions from address zero, half of `KROM_BYTES`. All of it is on the kernel's page, so every call is one instruction |
| The RAM | 1,024 cells from `VAR_BASE`. The variable instruction reaches 4,096 cells from there, so every cell of the RAM is fetched or stored by one instruction |
| The stacks | `DEPTH` set to 32. Each stack's memory is addressed by the low bits of its depth (`SB`), so a shallower stack is the parameter alone. The cells kept in registers are beside the memory: three of the data stack and two of the return stack |
| The pins | device cells: sixteen pins to a cell, and one more cell for each sixteen pins' direction |
| The ring | `rtl/hf_ring_tap.v` on the 16-bit parcel ring. What a controller sends goes to the next station, and what it receives comes from the station before |

Its firmware is a program that `cross.fs` compiles, with `main` and `quit`, and the reference VM runs it. It has no prompt: the kernel is longer than this ROM, and the kernel's dictionary is longer than this RAM (`examine-16`).

### What it adds up to

- `gates` counts the CPU with 16-bit cells, with its multiplier and without, and leaves the stacks out.
- The RAM is 16,384 bits. That is twice the 16-bit machine's two stacks at 256 cells, which are already larger than that CPU (What a deeper stack costs, above), so the RAM is the largest part of a controller.
- The two stacks at 32 cells are 1,024 bits.
- Microcontrollers of the time have about that much ROM and far less RAM. Motorola's 6801 has 2,048 bytes of ROM, 128 bytes of RAM and 29 lines of I/O. Intel's 8051, of 1980, has 4K of ROM, 128 bytes of RAM and four ports of eight lines.
- The drive's controller has a use for the RAM. A block is 512 cells, half of it, and with a block held the ring can make the controller wait while the disk turns. A keyboard's controller uses a fraction of it.

### The pins, and the data line

The Shugart interface is 19 signals. A package of 1980 has 64 pins at the most (Pins, above), and the 6801 has 29 lines of I/O. The pins do the levels and the pulses: select, step, direction, head load and write gate.

The data line needs more than a pin. A bit on it lasts under three microseconds, by the rate above, and at the clock the README takes for the 16-bit machine an instruction takes about one. So the drive's controller has a shifter beside its pins, which takes the bits and hands the CPU a cell at a time, as the FD1771 handed the 810's 6507 a byte. A cell of 16 bits then arrives every 41 microseconds or sooner.

### A toolkit in ROM, a personality in RAM

The ROM can hold the words for the ring and for the pins, and the RAM the code that makes a controller a drive's or a keyboard's.

- Code in the RAM calls the ROM's words in one instruction, and its own words in one instruction. On the 16-bit machine `VAR_BASE` is where a page of code starts, and the ROM is on the kernel's page.
- `cross.fs` builds that shape now. The main machine is a ROM and an image that is loaded to a fixed address (`BOOT=on`, `mkdisk --boot`).
- Commodore's 1541 drive, of 1982, has a 6502, 16K of ROM and 2K of RAM, and the computer can write code into that RAM and run it (its memory-write and memory-execute commands).
- The RAM then holds code as well as data. In the drive's controller a block leaves 512 cells for the personality and its variables.

When the power comes on, the only code is in the ROMs, and the disk is behind a controller. So the code that reads the first block is in a ROM, in one of three places:

| Where | What follows |
|---|---|
| The boot drive's controller. Its ROM has the toolkit and the code that seeks and reads a sector, and the rest of its personality comes from the disk | The main machine does the same: its ROM has the driver for the disk it starts from (`MODEL.md`, Disk). The boot drive's controller has a ROM of its own, or every controller carries code that only one uses |
| The main CPU's ROM, which sends the personality round the ring | The main CPU's ROM is tied to the drive, and has little room (the memory tables that `check` prints) |
| A station of its own on the ring: a ROM that holds the personalities and sends each one out | The main ROM already waits to be loaded from its byte line when it has no disk (`ipl`), so the main CPU can be fed the same way. It is one more part |

Whichever it is, the main CPU loads the other controllers from files on the disk once it has the disk. Until then its console is the serial line, as it is during a boot now.

### The ring

Each station has one 16-bit parcel link in and one link out (`rtl/hf_ring_tap.v`). HP-IL, Hewlett-Packard's loop of the early 1980s, uses the same loop topology: "messages are passed from one device to the next until they return to the originator".

- Every link has one sender and one receiver, so no line is shared and no bus address is decoded across a backplane.
- A station's tap forwards frames for other stations in one clock cycle and injects its own frames between passing frames.
- Every station's tap must be clocked for a frame to travel round the loop.
- The serial terminal is station 1 on the ring (`rtl/hf_ring_term.v`), bridged in hardware by `rtl/hf_ring_host.v` so the main CPU's console ports work unchanged before any driver is loaded.

## To be decided

- Whether the stacks are made deeper, and how much of them each task gets.
- Whether the Verilog's depths follow `DEPTH`.
- Whether a stack becomes something the CPU reads at one address and on a clock, and what an instruction that drops two cells costs then.
- How many pins a controller CPU has for its device.
- Which ROM holds the Shugart track-and-sector code when a controller CPU replaces `rtl/hf_ring_disk.v`.
- Whether a controller's CPU has the multiplier.

## Where the figures are from

- Philip Koopman, *Stack Computers: the new wave* (1989): the WISC CPU/16 (4.2), the Novix NC4016 (4.4), the Harris RTX 2000 (4.5) and how deep a stack needs to be (6.4): <https://users.ece.cmu.edu/~koopman/stack_computers/contents.html>
- James Bowman, *J1: a small Forth CPU core for FPGAs*: <https://www.excamera.com/files/j1.pdf>
- The FORTH-83 Standard, 7.2: <https://www.complang.tuwien.ac.at/forth/fth83std/FORTH83.TXT>
- Forth 2012, Usage requirements: <https://forth-standard.org/standard/usage>
- Gforth's manual, Invoking Gforth: <https://www.complang.tuwien.ac.at/forth/gforth/Docs-html/Invoking-Gforth.html>
- GreenArrays' stacks: <https://colorforth.github.io/stack.htm>
- The 2114A: <https://arcarc.xmission.com/Web%20Archives/ionpool.net%20(Dec-31-2020)/arcade/tech/2114A_SRAM.html>
- The 2148: <https://www.computerwoche.de/article/2881222/neues-ram-in-hmos-technologie.html>
- The ECP5's block RAM, as Yosys maps a memory to it: `techlibs/ecp5/brams.txt` of Yosys
- Packages: Wikipedia, "Motorola 68000", "Motorola 68020" and "i386"
- The Am2901: <https://www.righto.com/2020/04/inside-am2901-amds-1970s-bit-slice.html>
- The Lilith: <https://en.wikipedia.org/wiki/Lilith_(computer)>
- Gate arrays, Ferranti's prices and HP's comparison: <https://en.wikipedia.org/wiki/Gate_array>
- The ZX81's array: <https://en.wikipedia.org/wiki/ZX81>
- Prices of 1980: the advertisements of *Practical Electronics*, October 1980, *Everyday Electronics*, September 1980, and *Electronics Today International*, January 1980 (worldradiohistory.com)
- The 8-inch drive's connector, its AC motor, and the 50 pins' signals: <https://en.wikipedia.org/wiki/Shugart_bus> and <https://old.pinouts.ru/HD/8InchDisk_pinout.shtml>
- The 8-inch formats and the drive's speed: <https://en.wikipedia.org/wiki/List_of_floppy_disk_formats>
- SIO: <https://en.wikipedia.org/wiki/Atari_SIO>
- The Atari 810: <https://en.wikipedia.org/wiki/Atari_810>
- SASI: <https://en.wikipedia.org/wiki/Shugart_Associates_System_Interface>
- The 6801: <https://en.wikipedia.org/wiki/Motorola_6801>
- The 8051: <https://en.wikipedia.org/wiki/MCS-51>
- The 1541: <https://en.wikipedia.org/wiki/Commodore_1541>, and its user's guide of 1982, Programming the disk controller: <https://archive.org/details/Commodore_1541_Disk_Drive_Users_Guide_1982-09_Commodore>
- HP-IL: <https://en.wikipedia.org/wiki/HP-IL>
