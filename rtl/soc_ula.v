// soc_ula.v - Phase 1 1979 16-bit board simulation: CPU, 74S373 transparent
// address latch, single-port 128KB main RAM, the 40-pin Video and 2-bit
// Parcel Ring Companion ULA (ula_vid_ring.v), and four 10-pin 2-bit parcel
// ring stations.
//
// Top-level clk is the 15.6672 MHz dot crystal feeding ula_vid_ring.v.
// ula_vid_ring.v divides dot_clk by DIV (2, 4 or 13) onto clk_out and
// communicates with the CPU and single-port RAM strictly across the shared
// 16-bit multiplexed AD[15:0] bus and its 40-pin DIP interface.

module ula_sram16 #(
    parameter AB        = 16,
    parameter ROM_CELLS = 0,
    parameter INIT      = ""
) (
    input  wire        clk,
    input  wire [15:0] addr,
    inout  wire [15:0] data,
    input  wire        oe,
    input  wire        we
);
    reg [15:0] m [0:(1<<AB)-1] /* verilator public_flat_rd */;
    initial if (INIT != "") $readmemh(INIT, m);

    assign data = oe ? m[addr[AB-1:0]] : 16'bz;

    always @(posedge clk) begin
        if (we && (ROM_CELLS == 0 || addr[AB-1:0] >= ROM_CELLS))
            m[addr[AB-1:0]] <= data;
    end
endmodule

// Adapter pairing a 10-pin 2-bit ring tap (ula_ring_tap2) with a 16-bit
// parallel station module while Phase 3 nibble-serial station ULAs are unbuilt.
module ula_tap2_bridge (
    input  wire        clk,
    input  wire        rst,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output reg         rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    output reg         p_out_valid,
    input  wire        p_out_ready,
    output reg         p_out_last,
    output reg  [15:0] p_out_data,

    input  wire        p_in_valid,
    output wire        p_in_ready,
    input  wire        p_in_last,
    input  wire [15:0] p_in_data
);
    reg [13:0] in_sr;
    reg [2:0]  in_cnt;

    reg [15:0] out_sr;
    reg        out_l;
    reg [2:0]  out_cnt;
    reg        out_busy;

    assign rout_valid = out_busy;
    assign rout_d     = out_sr[1:0];
    assign rout_last  = out_l && (out_cnt == 3'd7);

    wire beat7    = (in_cnt == 3'd7);
    wire p_rx_can = !p_out_valid || p_out_ready;
    assign p_in_ready = !out_busy || ((out_cnt == 3'd7) && rout_ready);

    always @* begin
        rin_ready = beat7 ? p_rx_can : 1'b1;
    end

    always @(posedge clk) begin
        if (rst) begin
            in_sr       <= 14'd0;
            in_cnt      <= 3'd0;
            p_out_valid <= 1'b0;
            p_out_last  <= 1'b0;
            p_out_data  <= 16'd0;
            out_sr      <= 16'd0;
            out_l       <= 1'b0;
            out_cnt     <= 3'd0;
            out_busy    <= 1'b0;
        end else begin
            if (rin_valid && rin_ready && beat7) begin
                in_cnt      <= 3'd0;
                p_out_valid <= 1'b1;
                p_out_last  <= rin_last;
                p_out_data  <= {rin_d, in_sr};
            end else begin
                if (rin_valid && rin_ready) begin
                    in_sr  <= {rin_d, in_sr[13:2]};
                    in_cnt <= in_cnt + 3'd1;
                end
                if (p_out_ready) begin
                    p_out_valid <= 1'b0;
                end
            end

            if (p_in_valid && p_in_ready) begin
                out_sr   <= p_in_data;
                out_l    <= p_in_last;
                out_cnt  <= 3'd0;
                out_busy <= 1'b1;
            end else if (out_busy && rout_ready) begin
                if (out_cnt == 3'd7) begin
                    out_busy <= 1'b0;
                    out_cnt  <= 3'd0;
                end else begin
                    out_sr  <= {2'b00, out_sr[15:2]};
                    out_cnt <= out_cnt + 3'd1;
                end
            end
        end
    end
endmodule

// 2-credit terminal station matching ula_vid_ring's 2-byte console queue.
module ula_term2 #(
    parameter [3:0] DEF_ID = 4'd1
) (
    input  wire       clk,
    input  wire       rst,

    input  wire [1:0] rin_d,
    input  wire       rin_last,
    input  wire       rin_valid,
    output wire       rin_ready,

    output wire [1:0] rout_d,
    output wire       rout_last,
    output wire       rout_valid,
    input  wire       rout_ready,

    output reg        uart_tx_valid,
    output reg  [7:0] uart_tx_data,
    input  wire       uart_tx_ready,

    input  wire       uart_rx_valid,
    input  wire [7:0] uart_rx_data,
    output reg        uart_rx_ready
);
    wire        rx_v, rx_l, tx_r;
    reg         rx_r, tx_v, tx_l;
    wire [15:0] rx_d;
    reg  [15:0] tx_d;
    wire [3:0]  my_id;

    ula_ring_tap2 #(.DEF_ID(DEF_ID)) tap (
        .clk(clk), .rst(rst),
        .rin_d(rin_d), .rin_last(rin_last), .rin_valid(rin_valid), .rin_ready(rin_ready),
        .rout_d(rout_d), .rout_last(rout_last), .rout_valid(rout_valid), .rout_ready(rout_ready),
        .rx_valid(rx_v), .rx_ready(rx_r), .rx_last(rx_l), .rx_data(rx_d),
        .tx_valid(tx_v), .tx_ready(tx_r), .tx_last(tx_l), .tx_data(tx_d),
        .my_id(my_id)
    );

    localparam RX_HDR = 2'd0, RX_PUTC = 2'd1, RX_SKIP = 2'd2;
    reg [1:0] rx_state;
    reg       info_pend;
    reg [3:0] info_dst;

    localparam TX_IDLE = 2'd0, TX_INFO = 2'd1, TX_KEY = 2'd2;
    reg [1:0] tx_state;
    reg [7:0] key_hold;
    reg [1:0] credits;

    always @* begin
        rx_r          = 1'b0;
        uart_tx_valid = 1'b0;
        uart_tx_data  = rx_d[7:0];
        if (rx_v) begin
            case (rx_state)
                RX_HDR:  rx_r = (rx_d[7:0] == 8'h02) ? !info_pend : 1'b1;
                RX_PUTC: begin uart_tx_valid = 1'b1; rx_r = uart_tx_ready; end
                default: rx_r = 1'b1;
            endcase
        end
    end

    always @* begin
        tx_v          = 1'b0;
        tx_l          = 1'b0;
        tx_d          = 16'd0;
        uart_rx_ready = 1'b0;
        case (tx_state)
            TX_IDLE: begin
                if (info_pend) begin
                    tx_v = 1'b1; tx_l = 1'b0; tx_d = {info_dst, my_id, 8'h02};
                end else if (uart_rx_valid && (credits != 2'd0)) begin
                    tx_v = 1'b1; tx_l = 1'b0; tx_d = {4'd0, my_id, 8'h11};
                    uart_rx_ready = tx_r;
                end
            end
            TX_INFO: begin tx_v = 1'b1; tx_l = 1'b1; tx_d = 16'd1; end
            TX_KEY:  begin tx_v = 1'b1; tx_l = 1'b1; tx_d = {8'd0, key_hold}; end
            default: ;
        endcase
    end

    wire cred_inc = rx_v && rx_r && (rx_state == RX_HDR) && (rx_d[7:0] == 8'h12);
    wire cred_dec = (tx_state == TX_IDLE) && !info_pend && uart_rx_valid &&
                    (credits != 2'd0) && tx_r;

    always @(posedge clk) begin
        if (rst) begin
            rx_state  <= RX_HDR;
            info_pend <= 1'b0;
            info_dst  <= 4'd0;
            tx_state  <= TX_IDLE;
            key_hold  <= 8'd0;
            credits   <= 2'd2;
        end else begin
            case ({cred_inc, cred_dec})
                2'b10: credits <= credits + 2'd1;
                2'b01: credits <= credits - 2'd1;
                default: ;
            endcase
            if (rx_v && rx_r) begin
                case (rx_state)
                    RX_HDR: begin
                        if (rx_d[7:0] == 8'h02) begin
                            info_pend <= 1'b1;
                            info_dst  <= rx_d[11:8];
                        end
                        if (!rx_l) rx_state <= (rx_d[7:0] == 8'h10) ? RX_PUTC : RX_SKIP;
                    end
                    default: if (rx_l) rx_state <= RX_HDR;
                endcase
            end
            case (tx_state)
                TX_IDLE: begin
                    if (info_pend && tx_r) tx_state <= TX_INFO;
                    else if (!info_pend && uart_rx_valid && (credits != 2'd0) && tx_r) begin
                        key_hold <= uart_rx_data;
                        tx_state <= TX_KEY;
                    end
                end
                TX_INFO: if (tx_r) begin info_pend <= 1'b0; tx_state <= TX_IDLE; end
                TX_KEY:  if (tx_r) tx_state <= TX_IDLE;
                default: tx_state <= TX_IDLE;
            endcase
        end
    end
endmodule

module soc_ula #(
    parameter AB        = 16,
    parameter DEPTH     = 256,
    parameter ROM_CELLS = 0,
    parameter INIT      = "",
    parameter LAT       = 1,
    parameter DIV       = 4,
    parameter PIX_DIV   = 1,
    parameter MSEC      = 3917,
    parameter INPUT     = 1
) (
    input  wire        clk,
    input  wire        rst,

    output wire        tx_valid,
    output wire [7:0]  tx_data,
    input  wire        tx_ready,
    input  wire        rx_valid,
    input  wire [7:0]  rx_data,
    output wire        rx_ready,

    output wire        hsync,
    output wire        vsync,
    output wire        vde,
    output wire        vid_px,

    input  wire        ps2_clk,
    input  wire        ps2_data,

    input  wire        mx_a,
    input  wire        mx_b,
    input  wire        my_a,
    input  wire        my_b,
    input  wire        m_btn,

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
    wire        dot_clk = clk;
    wire        sys_clk;
    wire        rst_n   = !rst;

    // 40-pin ULA external board wires.
    wire [15:0] ad;
    wire        ale;
    wire        dev_n;
    wire        we_n;
    wire        wait_n;
    wire        rx_avail;

    // Track dot_clk sub-phase aligned with ula_vid_ring's clk_out rising edge
    // so testbench strobes fire once per CPU sys_clk cycle.
    reg       rst_d;
    reg [3:0] sub_cnt;
    wire      sys_tick = (sub_cnt == (DIV - 1));
    always @(posedge dot_clk) begin
        if (rst) begin
            if (!rst_d) begin
                rst_d   <= 1'b1;
                sub_cnt <= 4'd0;
            end else if (sys_tick) begin
                sub_cnt <= 4'd0;
            end else begin
                sub_cnt <= sub_cnt + 4'd1;
            end
        end else begin
            rst_d <= 1'b0;
            if (sys_tick) sub_cnt <= 4'd0;
            else          sub_cnt <= sub_cnt + 4'd1;
        end
    end

    // Millisecond counter in CPU/control clock domain (port 0xe2).
    reg [15:0]             msecs;
    reg [$clog2(MSEC)-1:0] part;
    always @(posedge sys_clk) begin
        if (rst) begin
            msecs <= 16'd0;
            part  <= 0;
        end else if (part == MSEC - 1) begin
            msecs <= msecs + 16'd1;
            part  <= 0;
        end else begin
            part  <= part + 1;
        end
    end

    // CPU internal signals bridged solely onto the shared AD[15:0] bus.
    wire [15:0] cpu_raddr, cpu_dwdata, cpu_dev_addr, cpu_dev_wdata;
    wire [15:0] cpu_waddr /* verilator public_flat_rd */;
    wire [1:0]  cpu_rslot;
    wire        cpu_rok;
    wire        cpu_we /* verilator public_flat_rd */;
    wire        cpu_dev_re, cpu_dev_we;
    wire        cpu_tx_valid, cpu_rx_ready;
    wire [7:0]  cpu_tx_data;
    wire        raw_cpu_exec;

    // Peek at CPU I/O decode without modifying rtl/hexaforth.v: an I/O
    // request starts a DEV_N=0 cycle on AD[15:0] when no RAM store is landing.
    wire cpu_ready_w = cpu.ready && cpu.a_ok && cpu.b_ok && !cpu.want_slow;
    wire want_tx     = cpu_ready_w && cpu.tx_wr;
    wire want_rx     = cpu_ready_w && cpu.rx_rd;
    wire want_dev_r  = cpu_ready_w && cpu.dev_rd;
    wire want_dev_w  = cpu_ready_w && cpu.dev_wr;
    wire want_io     = want_tx || want_rx || want_dev_r || want_dev_w;
    wire want_io_we  = want_tx || want_dev_w;
    wire io_want     = want_io && !cpu_we;

    wire vid_ale     = ale && !wait_n;
    wire cpu_ale     = ale &&  wait_n;

    wire [15:0] io_addr_mux = want_tx ? 16'hfff1 :
                              want_rx ? 16'hffe0 : cpu_dev_addr;
    wire [15:0] io_data_mux = want_tx ? {8'd0, cpu_tx_data} : cpu_dev_wdata;

    assign dev_n = vid_ale ? 1'b1 : (io_want ? 1'b0 : 1'b1);
    assign we_n  = vid_ale ? 1'b1 : (cpu_we ? 1'b0 : (io_want ? !want_io_we : 1'b1));

    // External 74S373 transparent address/control latch (G = ALE) and CPU
    // write-data hold register.
    reg [15:0] ma_q;
    reg        dev_lat_n;
    reg        we_lat_n;
    reg [15:0] wdata_q;
    always @(posedge dot_clk) begin
        if (rst) begin
            ma_q      <= 16'd0;
            dev_lat_n <= 1'b1;
            we_lat_n  <= 1'b1;
            wdata_q   <= 16'd0;
        end else if (ale) begin
            ma_q      <= ad;
            dev_lat_n <= dev_n;
            we_lat_n  <= we_n;
            wdata_q   <= io_want ? io_data_mux : cpu_dwdata;
        end
    end
    wire        dev_bus_n = ale ? dev_n : dev_lat_n;
    wire        we_bus_n  = ale ? we_n  : we_lat_n;

    // CPU tri-state driver onto AD[15:0].
    wire        cpu_ad_oe  = cpu_ale || (!ale && !we_lat_n);
    wire [15:0] cpu_ad_val = ale ? (cpu_we ? cpu_waddr : (io_want ? io_addr_mux : cpu_raddr))
                                 : wdata_q;
    assign ad = cpu_ad_oe ? cpu_ad_val : 16'bz;

    // Single-port 128KB main memory (2716 boot ROM + 4164/HM6264 RAM):
    // 16-bit AD bus, zero extra ports.
    wire ram_oe = !ale && dev_lat_n &&  we_lat_n;
    wire ram_we = !ale && dev_lat_n && !we_lat_n;
    ula_sram16 #(.AB(AB), .ROM_CELLS(ROM_CELLS), .INIT(INIT)) mem (
        .clk(sys_clk),
        .addr(ma_q),
        .data(ad),
        .oe(ram_oe),
        .we(ram_we)
    );

    // CPU memory-read input latch on AD[15:0] (74S374 clocked on sys_clk).
    reg [15:0] q_raw;
    reg        rok_q;
    always @(posedge sys_clk) begin
        if (rst) begin
            q_raw <= 16'd0;
            rok_q <= 1'b0;
        end else begin
            q_raw <= ad;
            rok_q <= cpu_rok;
        end
    end
    wire [15:0] rpre_w = rok_q ? q_raw : 16'd0;
    reg  [15:0] rd2_q;
    always @(posedge sys_clk) rd2_q <= rpre_w;
    wire [15:0] cpu_rdata = (LAT == 2) ? rd2_q : rpre_w;

    wire io_done       = io_want && !dev_bus_n && wait_n;
    wire cpu_rbusy_in  = !dev_bus_n || !we_bus_n || !wait_n;
    wire mem_stolen    = dev_lat_n && (!we_lat_n || !wait_n);

    wire cpu_tx_rdy_in = want_tx    ? io_done : 1'b0;
    wire cpu_rx_val_in = want_rx    ? io_done : rx_avail;
    wire cpu_dev_rr_in = want_dev_r ? io_done : 1'b0;
    wire cpu_dev_wr_in = want_dev_w ? io_done : 1'b0;

    wire cpu_exec /* verilator public_flat_rd */ = raw_cpu_exec && sys_tick;
    wire rbusy    /* verilator public_flat_rd */ = mem_stolen && sys_tick;
    wire we       /* verilator public_flat_rd */ = cpu_we && sys_tick;
    wire [15:0] waddr /* verilator public_flat_rd */ = cpu_waddr;

    hexaforth #(.W(16), .DEPTH(DEPTH), .LAT(LAT)) cpu (
        .clk(sys_clk), .rst(rst), .start_pc(16'd0),
        .raddr(cpu_raddr), .rslot(cpu_rslot), .rok(cpu_rok),
        .rdata(cpu_rdata), .rpre(rpre_w),
        .rbusy(cpu_rbusy_in),
        .waddr(cpu_waddr), .we(cpu_we), .dwdata(cpu_dwdata),
        .dev_addr(cpu_dev_addr), .dev_re(cpu_dev_re), .dev_we(cpu_dev_we),
        .dev_wdata(cpu_dev_wdata), .dev_rdata(ad),
        .dev_rready(cpu_dev_rr_in), .dev_wready(cpu_dev_wr_in),
        .tx_valid(cpu_tx_valid), .tx_data(cpu_tx_data), .tx_ready(cpu_tx_rdy_in),
        .rx_valid(cpu_rx_val_in), .rx_data(ad[7:0]), .rx_ready(cpu_rx_ready),
        .msecs(msecs), .halted(halted),
        .dbg_t(), .dbg_n(), .dbg_r(), .dbg_dsp(), .dbg_rsp(), .dbg_exec(raw_cpu_exec)
    );

    // 10-pin 2-bit parcel ring links: host -> term -> disk -> kbd -> mouse -> host.
    wire [1:0] r0_d, r1_d, r2_d, r3_d, r4_d;
    wire       r0_l, r0_v, r0_r;
    wire       r1_l, r1_v, r1_r;
    wire       r2_l, r2_v, r2_r;
    wire       r3_l, r3_v, r3_r;
    wire       r4_l, r4_v, r4_r;

    // The 40-pin Video and 2-bit Parcel Ring Companion ULA.
    ula_vid_ring #(.DIV(DIV), .PIX_DIV(PIX_DIV), .TERM_ID(4'd1)) vid_ring_ula (
        .dot_clk(dot_clk),
        .clk_out(sys_clk),
        .rst_n(rst_n),
        .ad(ad),
        .ale(ale),
        .dev_n(dev_n),
        .we_n(we_n),
        .wait_n(wait_n),
        .rx_avail(rx_avail),
        .hsync(hsync),
        .vsync(vsync),
        .vde(vde),
        .vid_px(vid_px),
        .rout_d(r0_d), .rout_last(r0_l), .rout_valid(r0_v), .rout_ready(r0_r),
        .rin_d(r4_d),  .rin_last(r4_l),  .rin_valid(r4_v),  .rin_ready(r4_r)
    );

    wire term_tx_v, term_rx_r, raw_disk_we;
    assign tx_valid = term_tx_v && sys_tick;
    assign rx_ready = term_rx_r && sys_tick;
    assign disk_we  = raw_disk_we && sys_tick;

    ula_term2 #(.DEF_ID(4'd1)) ring_term (
        .clk(sys_clk), .rst(rst),
        .rin_d(r0_d),  .rin_last(r0_l),  .rin_valid(r0_v),  .rin_ready(r0_r),
        .rout_d(r1_d), .rout_last(r1_l), .rout_valid(r1_v), .rout_ready(r1_r),
        .uart_tx_valid(term_tx_v), .uart_tx_data(tx_data), .uart_tx_ready(tx_ready),
        .uart_rx_valid(rx_valid),  .uart_rx_data(rx_data), .uart_rx_ready(term_rx_r)
    );

    // Bridge remaining Phase 1 stations onto the 2-bit ring.
    wire        p1_v, p1_r, p1_l, p2_v, p2_r, p2_l;
    wire [15:0] p1_d, p2_d;
    wire        p3_v, p3_r, p3_l, p4_v, p4_r, p4_l;
    wire [15:0] p3_d, p4_d;

    ula_tap2_bridge disk_in_b (
        .clk(sys_clk), .rst(rst),
        .rin_d(r1_d), .rin_last(r1_l), .rin_valid(r1_v), .rin_ready(r1_r),
        .rout_d(r2_d), .rout_last(r2_l), .rout_valid(r2_v), .rout_ready(r2_r),
        .p_out_valid(p1_v), .p_out_ready(p1_r), .p_out_last(p1_l), .p_out_data(p1_d),
        .p_in_valid(p2_v),  .p_in_ready(p2_r),  .p_in_last(p2_l),  .p_in_data(p2_d)
    );

    hf_ring_disk #(.DEF_ID(4'd2)) ring_disk (
        .clk(sys_clk), .rst(rst),
        .in_valid(p1_v),  .in_ready(p1_r),  .in_last(p1_l),  .in_data(p1_d),
        .out_valid(p2_v), .out_ready(p2_r), .out_last(p2_l), .out_data(p2_d),
        .disk_blk(disk_blk), .disk_blocks(disk_blocks),
        .disk_rd(disk_rd), .disk_word(disk_word),
        .disk_rdata(disk_rdata), .disk_rvalid(disk_rvalid),
        .disk_we(raw_disk_we), .disk_wdata(disk_wdata)
    );

    generate
        if (INPUT) begin : with_input
            wire        pk_v, pk_r, pk_l;
            wire [15:0] pk_d;

            ula_tap2_bridge io_b (
                .clk(sys_clk), .rst(rst),
                .rin_d(r2_d), .rin_last(r2_l), .rin_valid(r2_v), .rin_ready(r2_r),
                .rout_d(r4_d), .rout_last(r4_l), .rout_valid(r4_v), .rout_ready(r4_r),
                .p_out_valid(p3_v), .p_out_ready(p3_r), .p_out_last(p3_l), .p_out_data(p3_d),
                .p_in_valid(p4_v),  .p_in_ready(p4_r),  .p_in_last(p4_l),  .p_in_data(p4_d)
            );

            hf_ring_kbd #(.DEF_ID(4'd3)) ring_kbd (
                .clk(sys_clk), .rst(rst),
                .in_valid(p3_v),  .in_ready(p3_r),  .in_last(p3_l),  .in_data(p3_d),
                .out_valid(pk_v), .out_ready(pk_r), .out_last(pk_l), .out_data(pk_d),
                .ps2_clk(ps2_clk), .ps2_data(ps2_data)
            );

            hf_ring_mouse #(.DEF_ID(4'd4)) ring_mouse (
                .clk(sys_clk), .rst(rst),
                .in_valid(pk_v),  .in_ready(pk_r),  .in_last(pk_l),  .in_data(pk_d),
                .out_valid(p4_v), .out_ready(p4_r), .out_last(p4_l), .out_data(p4_d),
                .mx_a(mx_a), .mx_b(mx_b), .my_a(my_a), .my_b(my_b), .m_btn(m_btn)
            );
        end else begin : headless
            assign r4_d = r2_d;
            assign r4_l = r2_l;
            assign r4_v = r2_v;
            assign r2_r = r4_r;
        end
    endgenerate
endmodule
