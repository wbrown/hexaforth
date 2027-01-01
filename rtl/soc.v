// soc.v - the synthesisable machine: CPU, memory, millisecond clock, raster
// video scanout, and the 16-bit parcel ring with terminal, disk, PS/2
// keyboard and quadrature mouse stations.

module soc #(
    parameter W           = 64,                 // cell width: 64, 32 or 16
    parameter AB          = 14,                 // log2 of the memory size in cells
    parameter DEPTH       = 256,                // cells in each stack
    parameter INIT        = "",                 // memory image: a hex file, a cell on each line
    parameter LAT         = 1,                  // memory read latency: 1, or 2 with a registered output
    parameter MSEC        = 1200,               // cycles of clk in a millisecond: 1200 is 1.2 MHz
    parameter DISP_W      = (W == 16 ? 512 : 768),
    parameter DISP_H      = (W == 16 ? 342 : 576),
    parameter [W-1:0] DISP_BASE = (W == 64 ? 'h4000 : 'h8000),
    parameter SINGLE_PORT = 0,                  // 1 models a single-port RAM chip shared by scanout, stores and fetches
    parameter MUXED       = 0,                  // 1 when a slow clock period fits CPU and scanout in separate phases
    parameter VNUM        = 1,                  // dot rate numerator relative to clk
    parameter VDEN        = 1,                  // dot rate denominator relative to clk
    parameter INPUT       = 1                   // 1 attaches the PS/2 keyboard and quadrature mouse stations to the ring
) (
    input  wire        clk,
    input  wire        rst,

    // Serial console pins (driven by station 1 on the ring).
    output wire        tx_valid,
    output wire [7:0]  tx_data,
    input  wire        tx_ready,
    input  wire        rx_valid,
    input  wire [7:0]  rx_data,
    output wire        rx_ready,

    // Raster video scanout pins.
    output wire        hsync,
    output wire        vsync,
    output wire        vde,
    output wire        vid_px,

    // PS/2 keyboard pins (station 3 on the ring).
    input  wire        ps2_clk,
    input  wire        ps2_data,

    // 5-wire quadrature mouse pins (station 4 on the ring).
    input  wire        mx_a,
    input  wire        mx_b,
    input  wire        my_a,
    input  wire        my_b,
    input  wire        m_btn,

    // External block drive interface (station 2 on the ring).
    output wire [15:0] disk_blk,
    input  wire [15:0] disk_blocks,
    output wire        disk_rd,
    output wire [8:0]  disk_word,
    input  wire [15:0] disk_rdata,
    input  wire        disk_rvalid,
    output wire        disk_we,
    output wire [15:0] disk_wdata,

    output wire        halted
);
    wire [W-1:0] raddr, rdata, rpre, dwdata;
    wire [W-1:0] waddr /* verilator public_flat_rd */;
    wire [W-1:0] vaddr;
    wire [W-1:0] vdata /* verilator public_flat_rd */;
    wire [1:0]   rslot;
    wire         rok;
    wire         we /* verilator public_flat_rd */;
    wire         vreq /* verilator public_flat_rd */;

    wire [W-1:0] dev_addr, dev_wdata, dev_rdata;
    wire         dev_re, dev_we, dev_rready, dev_wready;

    wire         cpu_tx_valid, cpu_tx_ready, cpu_rx_valid, cpu_rx_ready;
    wire [7:0]   cpu_tx_data, cpu_rx_data;

    // On 1W+1R block RAM (SINGLE_PORT=0), stores use the write port in
    // parallel and scanout borrows the read port during vreq.  On a
    // single-port RAM chip at full memory rate (SINGLE_PORT=1, MUXED=0),
    // both scanout reads and CPU stores steal the port (vreq || we).  In a
    // two-phase 1.2 MHz cycle (SINGLE_PORT=1, MUXED=1), phase 0 serves
    // scanout without stalling the CPU and phase 1 serves the CPU's read
    // or store.
    wire         cpu_exec /* verilator public_flat_rd */;
    wire         rbusy /* verilator public_flat_rd */ = SINGLE_PORT ? (MUXED ? we : (vreq || we)) : vreq;
    wire         mem_vreq = vreq;

    // The milliseconds since rst, which port 0xe2 reads, and the cycles of
    // the one under way.
    reg [W-1:0]            msecs;
    reg [$clog2(MSEC)-1:0] part;
    always @(posedge clk) begin
        if (rst) begin
            msecs <= 0;  part <= 0;
        end else if (part == MSEC - 1) begin
            msecs <= msecs + 1;  part <= 0;
        end else
            part <= part + 1;
    end

    hexaforth #(.W(W), .DEPTH(DEPTH), .LAT(LAT)) cpu (
        .clk(clk), .rst(rst), .start_pc({W{1'b0}}),
        .raddr(raddr), .rslot(rslot), .rok(rok), .rdata(rdata), .rpre(rpre),
        .rbusy(rbusy),
        .waddr(waddr), .we(we), .dwdata(dwdata),
        .dev_addr(dev_addr), .dev_re(dev_re), .dev_we(dev_we),
        .dev_wdata(dev_wdata), .dev_rdata(dev_rdata),
        .dev_rready(dev_rready), .dev_wready(dev_wready),
        .tx_valid(cpu_tx_valid), .tx_data(cpu_tx_data), .tx_ready(cpu_tx_ready),
        .rx_valid(cpu_rx_valid), .rx_data(cpu_rx_data), .rx_ready(cpu_rx_ready),
        .msecs(msecs), .halted(halted),
        .dbg_t(), .dbg_n(), .dbg_r(), .dbg_dsp(), .dbg_rsp(), .dbg_exec(cpu_exec));

    hf_mem #(.W(W), .AB(AB), .INIT(INIT), .LAT(LAT), .MUXED(MUXED)) mem (
        .clk(clk),
        .raddr(raddr), .rslot(rslot), .rok(rok), .rdata(rdata), .rpre(rpre),
        .waddr(waddr), .we(we), .wdata(dwdata),
        .vaddr(vaddr), .vreq(mem_vreq), .vdata(vdata));

    hf_video #(
        .W(W), .DISP_W(DISP_W), .DISP_H(DISP_H), .DISP_BASE(DISP_BASE),
        .VNUM(VNUM), .VDEN(VDEN)
    ) video (
        .clk(clk), .rst(rst),
        .vaddr(vaddr), .vreq(vreq), .vdata(vdata),
        .hsync(hsync), .vsync(vsync), .vde(vde), .vid_px(vid_px));

    // The 16-bit parcel ring: host -> term -> disk -> kbd -> mouse -> host.
    wire        r0_v, r0_r, r0_l, r1_v, r1_r, r1_l, r2_v, r2_r, r2_l;
    wire        r3_v, r3_r, r3_l, r4_v, r4_r, r4_l;
    wire [15:0] r0_d, r1_d, r2_d, r3_d, r4_d;

    hf_ring_host #(.W(W), .TERM_ID(4'd1)) ring_host (
        .clk(clk), .rst(rst),
        .cpu_tx_valid(cpu_tx_valid), .cpu_tx_data(cpu_tx_data), .cpu_tx_ready(cpu_tx_ready),
        .cpu_rx_valid(cpu_rx_valid), .cpu_rx_data(cpu_rx_data), .cpu_rx_ready(cpu_rx_ready),
        .dev_addr(dev_addr), .dev_re(dev_re), .dev_we(dev_we),
        .dev_wdata(dev_wdata), .dev_rdata(dev_rdata),
        .dev_rready(dev_rready), .dev_wready(dev_wready),
        .out_valid(r0_v), .out_ready(r0_r), .out_last(r0_l), .out_data(r0_d),
        .in_valid(r4_v),  .in_ready(r4_r),  .in_last(r4_l),  .in_data(r4_d));

    hf_ring_term #(.DEF_ID(4'd1)) ring_term (
        .clk(clk), .rst(rst),
        .in_valid(r0_v),  .in_ready(r0_r),  .in_last(r0_l),  .in_data(r0_d),
        .out_valid(r1_v), .out_ready(r1_r), .out_last(r1_l), .out_data(r1_d),
        .uart_tx_valid(tx_valid), .uart_tx_data(tx_data), .uart_tx_ready(tx_ready),
        .uart_rx_valid(rx_valid), .uart_rx_data(rx_data), .uart_rx_ready(rx_ready));

    hf_ring_disk #(.DEF_ID(4'd2)) ring_disk (
        .clk(clk), .rst(rst),
        .in_valid(r1_v),  .in_ready(r1_r),  .in_last(r1_l),  .in_data(r1_d),
        .out_valid(r2_v), .out_ready(r2_r), .out_last(r2_l), .out_data(r2_d),
        .disk_blk(disk_blk), .disk_blocks(disk_blocks),
        .disk_rd(disk_rd), .disk_word(disk_word),
        .disk_rdata(disk_rdata), .disk_rvalid(disk_rvalid),
        .disk_we(disk_we), .disk_wdata(disk_wdata));

    generate
        if (INPUT) begin : with_input
            hf_ring_kbd #(.DEF_ID(4'd3)) ring_kbd (
                .clk(clk), .rst(rst),
                .in_valid(r2_v),  .in_ready(r2_r),  .in_last(r2_l),  .in_data(r2_d),
                .out_valid(r3_v), .out_ready(r3_r), .out_last(r3_l), .out_data(r3_d),
                .ps2_clk(ps2_clk), .ps2_data(ps2_data));

            hf_ring_mouse #(.DEF_ID(4'd4)) ring_mouse (
                .clk(clk), .rst(rst),
                .in_valid(r3_v),  .in_ready(r3_r),  .in_last(r3_l),  .in_data(r3_d),
                .out_valid(r4_v), .out_ready(r4_r), .out_last(r4_l), .out_data(r4_d),
                .mx_a(mx_a), .mx_b(mx_b), .my_a(my_a), .my_b(my_b), .m_btn(m_btn));
        end else begin : headless
            assign r4_v = r2_v;
            assign r2_r = r4_r;
            assign r4_l = r2_l;
            assign r4_d = r2_d;
        end
    endgenerate
endmodule
