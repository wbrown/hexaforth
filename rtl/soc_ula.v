// soc_ula.v - 1979 16-bit workstation board simulation: four <1,000-gate
// 40-pin 4-bit Datapath Slice ULAs (ula_slice4.v), one <1,000-gate 40-pin
// Control ULA (ula_ctrl.v), eight 2148 1Kx4 stack SRAMs, four 74LS193 stack
// counters, 74S373 transparent bus latches, single-port 128KB main memory
// (4KB 2716 boot ROM + RAM), one <1,000-gate 40-pin CRT Video & System Timing
// ULA (ula_video.v), one <1,000-gate 40-pin 2-Bit Parcel Ring Host ULA
// (ula_ring_host.v) backed by one discrete 2114A + 74LS393 event FIFO, and
// three 1979 <1,000-gate 8-bit Hexaforth peripheral station boards
// (ula_station8: ula_hf8_ctl + ula_hf8_dp + ula_ring_io) running one identical
// 2KB 2716 Forth EPROM (forth/periph8.fs).
//
// Top-level clk is the 15.6672 MHz dot crystal feeding ula_video.v.
// ula_video.v divides dot_clk by DIV (4 or 13) onto clk_out and communicates
// with the 5-ULA bit-sliced CPU, ula_ring_host.v and single-port RAM strictly
// across the shared 16-bit multiplexed AD[15:0] bus and 40-pin DIP boundaries.

module ula_sram16 #(
    parameter AB        = 16,
    parameter ROM_CELLS = 0,
    parameter INIT      = ""
) (
    input  wire        clk,
    input  wire [15:0] lo_addr,
    inout  wire [15:0] ad_data,
    input  wire        lo_oe,
    input  wire        lo_we,
    input  wire [14:0] hi_addr,
    output wire [15:0] vd_out,
    input  wire        hi_oe,
    input  wire        hi_we,
    input  wire        ls245_b2a
);
    reg [15:0] m [0:(1<<AB)-1] /* verilator public_flat_rd */;
    initial if (INIT != "") $readmemh(INIT, m);

    wire [15:0] hi_full = {1'b1, hi_addr};
    assign vd_out  = hi_oe ? m[hi_full[AB-1:0]] : 16'hffff;
    assign ad_data = lo_oe     ? m[lo_addr[AB-1:0]] :
                     ls245_b2a ? vd_out             : 16'bz;

    always @(posedge clk) begin
        if (lo_we && (ROM_CELLS == 0 || lo_addr[AB-1:0] >= ROM_CELLS))
            m[lo_addr[AB-1:0]] <= ad_data;
        if (hi_we)
            m[hi_full[AB-1:0]] <= ad_data;
    end
endmodule

// Testbench wire adapter between top-level byte-stream tx_*/rx_* signals and
// Station 1's physical 8N1 RS-232 serial pins (rxd, txd, rts).
module ula_rs232_wire (
    input  wire       clk,
    input  wire       rst,

    input  wire       uart_txd,
    output reg        uart_rxd,
    input  wire       uart_rts,

    output reg        tx_pend,
    output reg  [7:0] tx_data,
    input  wire       tx_ready,

    input  wire       rx_valid,
    input  wire [7:0] rx_data,
    output wire       rx_take
);
    reg [3:0] utx_st;
    reg [7:0] utx_sh;
    reg [3:0] urx_st;
    reg [7:0] urx_sh;

    assign rx_take = !rst && (urx_st == 4'd0) && rx_valid && uart_rts;

    always @(posedge clk) begin
        if (rst) begin
            utx_st   <= 4'd0;
            utx_sh   <= 8'd0;
            tx_pend  <= 1'b0;
            tx_data  <= 8'd0;
            urx_st   <= 4'd0;
            urx_sh   <= 8'd0;
            uart_rxd <= 1'b1;
        end else begin
            if (tx_pend && tx_ready)
                tx_pend <= 1'b0;

            if (utx_st == 4'd0) begin
                if (!uart_txd) utx_st <= 4'd1;
            end else if (utx_st <= 4'd8) begin
                utx_sh <= {uart_txd, utx_sh[7:1]};
                utx_st <= utx_st + 4'd1;
            end else begin
                if (uart_txd) begin
                    tx_data <= utx_sh;
                    tx_pend <= 1'b1;
                end
                utx_st <= 4'd0;
            end

            if (urx_st == 4'd0) begin
                if (rx_valid && uart_rts) begin
                    urx_sh   <= rx_data;
                    uart_rxd <= 1'b0;
                    urx_st   <= 4'd1;
                end else begin
                    uart_rxd <= 1'b1;
                end
            end else if (urx_st <= 4'd8) begin
                uart_rxd <= urx_sh[0];
                urx_sh   <= {1'b1, urx_sh[7:1]};
                urx_st   <= urx_st + 4'd1;
            end else if (urx_st == 4'd9) begin
                uart_rxd <= 1'b1;
                urx_st   <= 4'd10;
            end else begin
                uart_rxd <= 1'b1;
                urx_st   <= 4'd0;
            end
        end
    end
endmodule

// Behavioral 19-wire Shugart SA850 8-inch double-sided MFM floppy media
// surface connecting Station 2's physical cable pins to top-level disk_*
// image storage in tb_soc.cpp and tb_sdl.cpp.
module ula_shugart_drive (
    input  wire        clk,
    input  wire        rst,

    output reg         flp_rclk,
    output reg         flp_rdata,
    input  wire        flp_wdata,
    input  wire        flp_wgate_n,
    input  wire        flp_step_n,
    input  wire        flp_dir_out,
    input  wire        flp_side_n,
    input  wire [3:0]  flp_ds_n,
    output wire        flp_trk00_n,
    output wire        flp_index_n,
    output wire        flp_ready_n,
    output wire        flp_wprot_n,

    output wire [15:0] disk_blk,
    input  wire [15:0] disk_blocks,
    output wire        disk_rd,
    output wire [8:0]  disk_word,
    input  wire [15:0] disk_rdata,
    input  wire        disk_rvalid,
    output reg         raw_disk_we,
    output reg  [15:0] disk_wdata
);
    localparam [9:0] SECT_WORDS = 10'd524;
    localparam [3:0] HALF_LAST  = 4'd6; // 7 clocks/half-bit = 14 clocks/bit

    reg [7:0]  cyl [0:3];
    reg        prev_step_n;
    reg [3:0]  div_cnt;
    reg [3:0]  r_bit;
    reg [2:0]  trk_sec;
    reg [9:0]  sec_wi;
    reg [15:0] cur_word;

    reg [7:0]  id_cyl;
    reg        id_side;
    reg [2:0]  id_sec;

    reg        w_active;
    reg        w_synced;
    reg [15:0] w_sr;
    reg [3:0]  w_bit;
    reg [9:0]  w_cnt;
    reg [8:0]  w_word_q;

    wire       sel_valid = (flp_ds_n != 4'hf);
    wire [1:0] sel       = !flp_ds_n[0] ? 2'd0 :
                           !flp_ds_n[1] ? 2'd1 :
                           !flp_ds_n[2] ? 2'd2 : 2'd3;
    wire       side      = !flp_side_n;
    wire [7:0] cur_cyl   = cyl[sel];

    wire [2:0] log_sec   = trk_sec * 3'd3; // 3:1 sector interleave
    wire [11:0] rd_blk12 = {cur_cyl, side, log_sec};
    wire [11:0] wr_blk12 = {id_cyl, id_side, id_sec};
    assign disk_blk = sel_valid ? {2'b00, sel, (w_active ? wr_blk12 : rd_blk12)} : 16'hf000;

    wire ready = sel_valid && (disk_blocks != 16'd0);
    assign flp_ready_n = !ready;
    assign flp_trk00_n = !(sel_valid && (cur_cyl == 8'd0));
    assign flp_wprot_n = 1'b1;
    assign flp_index_n = !((trk_sec == 3'd0) && (sec_wi == 10'd0));

    wire in_read_data = ready && !w_active && (sec_wi >= 10'd8) && (sec_wi < 10'd520);
    wire [9:0] rd_wi  = sec_wi - 10'd8;
    assign disk_rd    = in_read_data;
    assign disk_word  = w_active ? w_word_q : (in_read_data ? rd_wi[8:0] : 9'd0);

    wire [15:0] next_word =
        !ready            ? 16'h0000 :
        (sec_wi == 10'd1) ? 16'ha1fe :
        (sec_wi == 10'd2) ? {cur_cyl, side, 4'd0, log_sec} :
        (sec_wi == 10'd7) ? 16'ha1fb :
        in_read_data      ? disk_rdata : 16'h0000;

    wire hold_rclk = !flp_rclk && (r_bit == 4'd0) && in_read_data && !disk_rvalid;
    wire [15:0] w_next = {flp_wdata, w_sr[15:1]};

    always @(posedge clk) begin
        if (rst) begin
            cyl[0]      <= 8'd2;
            cyl[1]      <= 8'd1;
            cyl[2]      <= 8'd0;
            cyl[3]      <= 8'd0;
            prev_step_n <= 1'b1;
            div_cnt     <= 4'd0;
            flp_rclk    <= 1'b1;
            flp_rdata   <= 1'b1;
            r_bit       <= 4'd0;
            trk_sec     <= 3'd0;
            sec_wi      <= 10'd0;
            cur_word    <= 16'd0;
            id_cyl      <= 8'd0;
            id_side     <= 1'b0;
            id_sec      <= 3'd0;
            w_active    <= 1'b0;
            w_synced    <= 1'b0;
            w_sr        <= 16'd0;
            w_bit       <= 4'd0;
            w_cnt       <= 10'd0;
            w_word_q    <= 9'd0;
            raw_disk_we <= 1'b0;
            disk_wdata  <= 16'd0;
        end else begin
            raw_disk_we <= 1'b0;

            if (prev_step_n && !flp_step_n && sel_valid) begin
                if (flp_dir_out) begin
                    if (cur_cyl != 8'd0) cyl[sel] <= cur_cyl - 8'd1;
                end else begin
                    if (cur_cyl < 8'd76) cyl[sel] <= cur_cyl + 8'd1;
                end
            end
            prev_step_n <= flp_step_n;

            if (flp_wgate_n) begin
                if (w_active) begin
                    w_active <= 1'b0;
                    w_synced <= 1'b0;
                    trk_sec  <= trk_sec + 3'd1;
                    sec_wi   <= 10'd0;
                    r_bit    <= 4'd0;
                end
            end else if (ready) begin
                w_active <= 1'b1;
            end

            if (div_cnt < HALF_LAST) begin
                div_cnt <= div_cnt + 4'd1;
            end else if (!hold_rclk) begin
                div_cnt <= 4'd0;
                if (!flp_rclk) begin
                    flp_rclk <= 1'b1;
                    if (r_bit == 4'd0) begin
                        if (sec_wi == 10'd1) begin
                            id_cyl  <= cur_cyl;
                            id_side <= side;
                            id_sec  <= log_sec;
                        end
                        cur_word  <= next_word;
                        flp_rdata <= next_word[0];
                    end else begin
                        flp_rdata <= cur_word[r_bit];
                    end

                    if (w_active) begin
                        w_sr <= w_next;
                        if (!w_synced) begin
                            if (w_next == 16'ha1fb) begin
                                w_synced <= 1'b1;
                                w_bit    <= 4'd0;
                                w_cnt    <= 10'd0;
                            end
                        end else if (w_bit == 4'd15) begin
                            w_bit <= 4'd0;
                            if ((w_cnt < 10'd512) && sel_valid) begin
                                w_word_q    <= w_cnt[8:0];
                                disk_wdata  <= w_next;
                                raw_disk_we <= 1'b1;
                            end
                            if (w_cnt == 10'd511)
                                w_synced <= 1'b0;
                            w_cnt <= w_cnt + 10'd1;
                        end else begin
                            w_bit <= w_bit + 4'd1;
                        end
                    end
                end else begin
                    flp_rclk <= 1'b0;
                    if (r_bit == 4'd15) begin
                        r_bit <= 4'd0;
                        if (sec_wi == (SECT_WORDS - 10'd1)) begin
                            sec_wi  <= 10'd0;
                            trk_sec <= trk_sec + 3'd1;
                        end else begin
                            sec_wi <= sec_wi + 10'd1;
                        end
                    end else begin
                        r_bit <= r_bit + 4'd1;
                    end
                end
            end
        end
    end
endmodule

module soc_ula #(
    parameter AB         = 16,
    parameter DEPTH      = 256,
    parameter ROM_CELLS  = 0,
    parameter INIT       = "",
    parameter PERIPH_ROM = "",
    parameter LAT        = 1,
    parameter DIV        = 4,
    parameter PIX_DIV    = 1,
    parameter BANK_ILV   = 0,
    parameter SPLIT_VRAM = 0,
    parameter NTSC       = 0,
    parameter MSEC       = 3917,
    parameter INPUT      = 1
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
    output wire        csync_n,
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
    wire [15:0] vd_bus;
    wire [6:0]  va_mux;
    wire        v_bank;
    wire        ale;
    wire        dev_n;
    wire        we_n;
    wire        v_wait_n;
    wire        lref_n;
    wire        io_wait_n;
    wire        dram_wait_n;
    wire        wait_n = ((SPLIT_VRAM != 0) ? 1'b1 : v_wait_n) && io_wait_n && dram_wait_n;
    wire        rx_avail;
    wire        ntsc_strap = (NTSC != 0);
    assign      csync_n    = !(hsync ^ vsync);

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

    // 40-pin bit-sliced CPU subsystem (4 x ula_slice4 + 1 x ula_ctrl +
    // 8 x 2148 stack SRAMs + 4 x 74LS193 stack counters).
    wire [10:0] ctl;
    wire [15:0] ioa_out;
    reg         boot0_active;
    always @(posedge sys_clk) begin
        if (rst) boot0_active <= 1'b1;
        else     boot0_active <= 1'b0;
    end
    assign ad = (rst || (boot0_active && !ale)) ? 16'h0000 : 16'bz;

    ula_cpu_bus #(.W(16)) cpu_bus (
        .dot_clk(dot_clk),
        .sys_clk(sys_clk),
        .rst_n(rst_n),
        .ad(ad),
        .ale(ale),
        .wait_n(wait_n),
        .dev_n(dev_n),
        .we_n(we_n),
        .ctl_out(ctl),
        .ioa_out(ioa_out)
    );

    // External 74S373 transparent address/control latches (G = ALE).
    wire [15:0] ma_q;
    wire [7:0]  ctrl_lat_q;
    wire        int_cyc = (ctl == 11'h00d);

    ttl_74s373 ma_lo (
        .dot_clk(dot_clk), .rst(rst), .le(ale), .d(ad[7:0]),  .q(ma_q[7:0])
    );
    ttl_74s373 ma_hi (
        .dot_clk(dot_clk), .rst(rst), .le(ale), .d(ad[15:8]), .q(ma_q[15:8])
    );
    ttl_74s373 bus_lat (
        .dot_clk(dot_clk), .rst(rst), .le(ale),
        .d({5'd0, int_cyc, dev_n, we_n}),
        .q(ctrl_lat_q)
    );
    wire we_lat_n  = rst ? 1'b1 : ctrl_lat_q[0];
    wire dev_lat_n = rst ? 1'b1 : ctrl_lat_q[1];
    wire int_lat   = rst ? 1'b0 : ctrl_lat_q[2];

    // 128KB main memory (4KB 2716 boot ROM + 64 x MK4116-2, Intel 2118-3,
    // MK4116-3, 16 x 4164-15 or SRAM):
    //   - When SPLIT_VRAM = 1, the 64 MK4116-2 chips partition along MA[15]
    //     into two independent 64KB (32-chip) buses, each 2-way interleaved
    //     on MA[0]: Lower 64KB (0x0000..0x7FFF, code + VAR_BASE + headers) on
    //     AD[15:0] with 3-row/HBLANK RAS#-only refresh (lref_n), and Upper
    //     64KB (0x8000..0xFFFF, 512x342 framebuffer + heap) on VD[15:0] behind
    //     two 74LS245 transceivers and two 74LS157 CRT/CPU address muxes so
    //     CRT scanout steals CPU cycles only on 0x8000..0xFFFF accesses.
    //   - When SPLIT_VRAM = 0, all 128KB shares AD[15:0] (optional 4-way
    //     MA[1:0] interleave when BANK_ILV = 1).
    reg [6:0] v_row_lat;
    always @(posedge dot_clk) begin
        if (rst)                   v_row_lat <= 7'd0;
        else if (!v_wait_n && ale) v_row_lat <= va_mux;
    end
    wire [14:0] crt_hi_addr = {va_mux, v_row_lat, v_bank};

    wire data_ph    = !rst && !boot0_active && !ale;
    wire raw_ram_oe = data_ph && dev_lat_n &&  we_lat_n && !int_lat;
    wire raw_ram_we = data_ph && dev_lat_n && !we_lat_n;
    wire hits_dram  = (ROM_CELLS == 0) ? 1'b1 : ((ma_q >= ROM_CELLS) || !we_lat_n);
    wire dram_req   = (raw_ram_oe || raw_ram_we) && hits_dram;

    reg [3:0] bank_busy;
    wire cpu_hi_req = (SPLIT_VRAM != 0) && dram_req &&  ma_q[15];
    wire cpu_lo_req = (SPLIT_VRAM != 0) && dram_req && !ma_q[15];
    wire hi_busy    = !v_wait_n || (ntsc_strap && !lref_n) || ((BANK_ILV != 0) && bank_busy[{1'b1, ma_q[0]}]);
    wire lo_busy    = !lref_n   || ((BANK_ILV != 0) && bank_busy[{1'b0, ma_q[0]}]);

    wire dram_hit_busy = (SPLIT_VRAM != 0)
        ? ((cpu_hi_req && hi_busy) || (cpu_lo_req && lo_busy))
        : ((BANK_ILV != 0) && v_wait_n && dram_req && bank_busy[ma_q[1:0]]);
    assign dram_wait_n = !dram_hit_busy;

    wire cpu_bus_ok = (SPLIT_VRAM != 0) || v_wait_n;
    wire cpu_ram_oe = raw_ram_oe && dram_wait_n && cpu_bus_ok;
    wire cpu_ram_we = raw_ram_we && dram_wait_n && cpu_bus_ok;
    wire dram_fired = dram_req   && dram_wait_n && cpu_bus_ok;

    always @(posedge sys_clk) begin
        if (rst) begin
            bank_busy <= 4'b0000;
        end else if (SPLIT_VRAM != 0) begin
            if (!lref_n)
                bank_busy[1:0] <= (BANK_ILV != 0) ? 2'b11 : 2'b00;
            else if ((BANK_ILV != 0) && dram_fired && !ma_q[15])
                bank_busy[1:0] <= ma_q[0] ? 2'b10 : 2'b01;
            else
                bank_busy[1:0] <= 2'b00;

            if (!v_wait_n)
                bank_busy[3:2] <= (BANK_ILV != 0) ? (v_bank ? 2'b10 : 2'b01) : 2'b00;
            else if (ntsc_strap && !lref_n)
                bank_busy[3:2] <= (BANK_ILV != 0) ? 2'b11 : 2'b00;
            else if ((BANK_ILV != 0) && dram_fired && ma_q[15])
                bank_busy[3:2] <= ma_q[0] ? 2'b10 : 2'b01;
            else
                bank_busy[3:2] <= 2'b00;
        end else if (BANK_ILV != 0) begin
            if (!v_wait_n)
                bank_busy <= (4'b0001 << {v_row_lat[0], v_bank});
            else if (dram_fired)
                bank_busy <= (4'b0001 << ma_q[1:0]);
            else
                bank_busy <= 4'b0000;
        end else begin
            bank_busy <= 4'b0000;
        end
    end

    wire io_act   = data_ph && cpu_bus_ok && !dev_lat_n;
    wire sp_rd    = io_act &&  we_lat_n && (ma_q[15:1] == 15'h0068);
    wire key_oe   = io_act &&  we_lat_n && (ma_q == 16'h00e1);
    wire msecs_oe = io_act &&  we_lat_n && (ma_q == 16'h00e2);

    assign ad = key_oe   ? {16{rx_avail}} :
                msecs_oe ? msecs : 16'bz;

    wire is_ring_c1 = (ma_q == 16'h00c1) && (ioa_out[15:3] == 13'h00be);
    reg [3:0] hcmd;
    always @* begin
        hcmd = 4'd0;
        if (io_act) begin
            if (we_lat_n) begin
                if (ma_q == 16'h00e0) begin
                    hcmd = 4'd1; // CMD_CON_RD
                end else if (is_ring_c1) begin
                    case (ioa_out[2:0])
                        3'd0: hcmd = 4'd2; // CMD_ID_RD
                        3'd1: hcmd = 4'd6; // CMD_ZERO_RD
                        3'd6: hcmd = 4'd4; // CMD_EVS_RD
                        3'd7: hcmd = 4'd5; // CMD_EVW_RD
                        default: hcmd = 4'd3; // CMD_DEV_RD ($05f2..$05f5)
                    endcase
                end else if (!sp_rd && !key_oe && !msecs_oe) begin
                    hcmd = 4'd6; // CMD_ZERO_RD
                end
            end else if (ma_q == 16'h00f1) begin
                hcmd = 4'd8; // CMD_CON_WR
            end else if (is_ring_c1) begin
                if (ioa_out[2:0] == 3'd0)
                    hcmd = 4'd9; // CMD_ENUM_WR
                else if ((ioa_out[2:0] >= 3'd2) && (ioa_out[2:0] <= 3'd5))
                    hcmd = ioa_out[0] ? 4'd11 : 4'd10; // CMD_LAST_WR : CMD_DEV_WR
            end
        end
    end

    wire        uni_crt_oe  = (SPLIT_VRAM == 0) && !v_wait_n && !ale;
    wire [15:0] lo_addr_mux = uni_crt_oe ? {1'b1, crt_hi_addr} : ma_q;
    wire        lo_oe_mux   = (SPLIT_VRAM != 0) ? (cpu_ram_oe && !ma_q[15])
                                                : (uni_crt_oe || cpu_ram_oe);
    wire        lo_we_mux   = (SPLIT_VRAM != 0) ? (cpu_ram_we && !ma_q[15])
                                                : cpu_ram_we;
    wire [14:0] hi_addr_mux = (!v_wait_n) ? crt_hi_addr : ma_q[14:0];
    wire        hi_oe_mux   = (SPLIT_VRAM != 0) && ((!v_wait_n && !ale) || (cpu_ram_oe && ma_q[15]));
    wire        hi_we_mux   = (SPLIT_VRAM != 0) && (cpu_ram_we && ma_q[15]);
    wire        ls245_b2a   = (SPLIT_VRAM != 0) && (cpu_ram_oe && ma_q[15]);
    wire [15:0] video_vd_in = (SPLIT_VRAM != 0) ? vd_bus : ad;

    ula_sram16 #(.AB(AB), .ROM_CELLS(ROM_CELLS), .INIT(INIT)) mem (
        .clk(sys_clk),
        .lo_addr(lo_addr_mux),
        .ad_data(ad),
        .lo_oe(lo_oe_mux),
        .lo_we(lo_we_mux),
        .hi_addr(hi_addr_mux),
        .vd_out(vd_bus),
        .hi_oe(hi_oe_mux),
        .hi_we(hi_we_mux),
        .ls245_b2a(ls245_b2a)
    );

    wire is_exec_ctl =
        ctl[10] ||
        (ctl[10:8] == 3'b001) ||
        (ctl == 11'h019) ||
        ((ctl[10:7] == 4'b0000) && (ctl[6:4] >= 3'd4) && (ctl[6:4] <= 3'd6));

    wire cpu_v_stolen = (SPLIT_VRAM == 0) && !v_wait_n;
    wire mem_stolen   = (dev_lat_n && !we_lat_n && dram_wait_n && cpu_bus_ok) ||
                        cpu_v_stolen || !dram_wait_n;

    wire cpu_exec   /* verilator public_flat_rd */ = !rst && !ale && is_exec_ctl && sys_tick;
    wire rbusy      /* verilator public_flat_rd */ = mem_stolen && sys_tick;
    wire we         /* verilator public_flat_rd */ = cpu_ram_we && sys_tick;
    wire [15:0] waddr /* verilator public_flat_rd */ = ma_q;
    wire key_polled /* verilator public_flat_rd */ = io_act && we_lat_n &&
                                                     ((ma_q == 16'h00e0) || (ma_q == 16'h00e1));
    assign halted = !rst && !ale && (ctl == 11'h01f);

    // 10-pin 2-bit parcel ring links:
    //   ring_host_ula -> st1 (UART) -> st2 (Shugart SA850) -> [st3 (PS/2+mouse)] -> ring_host_ula.
    wire [1:0] r0_d, r1_d, r2_d, r3_d;
    wire       r0_l, r0_v, r0_r;
    wire       r1_l, r1_v, r1_r;
    wire       r2_l, r2_v, r2_r;
    wire       r3_l, r3_v, r3_r;

    // 40-pin <1,000-gate CRT Video & System Timing ULA (ula_video.v).
    wire       lbank_busy_pin  = ntsc_strap ? (|bank_busy) : (bank_busy[0] | bank_busy[1]);
    wire [1:0] ubank_busy_pins = (SPLIT_VRAM != 0)
        ? bank_busy[3:2]
        : {bank_busy[3] | bank_busy[1], bank_busy[2] | bank_busy[0]};

    ula_video #(.DIV(DIV), .PIX_DIV(PIX_DIV)) video_ula (
        .dot_clk(dot_clk),
        .clk_out(sys_clk),
        .rst_n(rst_n),
        .ntsc(ntsc_strap),
        .vd(video_vd_in),
        .va_mux(va_mux),
        .v_bank(v_bank),
        .lbank_busy(lbank_busy_pin),
        .ubank_busy(ubank_busy_pins),
        .ale(ale),
        .v_wait_n(v_wait_n),
        .lref_n(lref_n),
        .hsync(hsync),
        .vsync(vsync),
        .vde(vde),
        .vid_px(vid_px)
    );

    // 40-pin <1,000-gate 2-Bit Parcel Ring Host ULA (ula_ring_host.v) paired
    // with one external 2114A 1,024x4 SRAM + 74LS393 event FIFO.
    wire [1:0] ev_d;
    wire       ev_we, ev_re;

    ttl_ev_fifo ev_fifo (
        .clk(sys_clk),
        .rst_n(rst_n),
        .ed(ev_d),
        .ev_we(ev_we),
        .ev_re(ev_re)
    );

    ula_ring_host #(.TERM_ID(4'd1)) ring_host_ula (
        .clk(sys_clk),
        .rst_n(rst_n),
        .ad(ad),
        .hcmd(hcmd),
        .io_wait_n(io_wait_n),
        .rx_avail(rx_avail),
        .rout_d(r0_d), .rout_last(r0_l), .rout_valid(r0_v), .rout_ready(r0_r),
        .rin_d(r3_d),  .rin_last(r3_l),  .rin_valid(r3_v),  .rin_ready(r3_r),
        .ed(ev_d),
        .ev_we(ev_we),
        .ev_re(ev_re)
    );

    wire term_tx_pend, term_rx_take, raw_disk_we;
    assign tx_valid = term_tx_pend && sys_tick;
    assign rx_ready = term_rx_take && sys_tick;
    assign disk_we  = raw_disk_we  && sys_tick;

    // Station 1 (strap 00): 1979 ~950-gate 8-bit Hexaforth RS-232 UART station.
    wire [7:0] gp1, po1;
    wire       uart_rxd;
    assign gp1[0]   = uart_rxd;
    assign gp1[7:3] = 5'b11111;

    ula_station8 #(.ROM_INIT(PERIPH_ROM)) st1_uart (
        .clk(sys_clk), .rst_n(rst_n),
        .rin_d(r0_d),  .rin_last(r0_l),  .rin_valid(r0_v),  .rin_ready(r0_r),
        .rout_d(r1_d), .rout_last(r1_l), .rout_valid(r1_v), .rout_ready(r1_r),
        .strap(2'b00), .gpio(gp1), .pout(po1)
    );

    ula_rs232_wire rs232_wire (
        .clk(sys_clk), .rst(rst),
        .uart_txd(gp1[1]), .uart_rxd(uart_rxd), .uart_rts(gp1[2]),
        .tx_pend(term_tx_pend), .tx_data(tx_data), .tx_ready(tx_ready),
        .rx_valid(rx_valid), .rx_data(rx_data), .rx_take(term_rx_take)
    );

    // Station 2 (strap 01): 1979 ~950-gate 8-bit Hexaforth Shugart SA850 station.
    wire [7:0] gp2, po2;
    wire       flp_rclk, flp_rdata, flp_trk00_n, flp_index_n, flp_ready_n, flp_wprot_n;
    assign gp2[0] = flp_rclk;
    assign gp2[1] = flp_rdata;
    assign gp2[3] = flp_trk00_n;
    assign gp2[4] = flp_index_n;
    assign gp2[5] = flp_ready_n;
    assign gp2[6] = flp_wprot_n;

    ula_station8 #(.ROM_INIT(PERIPH_ROM)) st2_disk (
        .clk(sys_clk), .rst_n(rst_n),
        .rin_d(r1_d),  .rin_last(r1_l),  .rin_valid(r1_v),  .rin_ready(r1_r),
        .rout_d(r2_d), .rout_last(r2_l), .rout_valid(r2_v), .rout_ready(r2_r),
        .strap(2'b01), .gpio(gp2), .pout(po2)
    );

    ula_shugart_drive shugart_media (
        .clk(sys_clk), .rst(rst),
        .flp_rclk(flp_rclk),
        .flp_rdata(flp_rdata),
        .flp_wdata(gp2[2]),
        .flp_wgate_n(gp2[7]),
        .flp_step_n(po2[0]),
        .flp_dir_out(po2[1]),
        .flp_side_n(po2[2]),
        .flp_ds_n(po2[7:4]),
        .flp_trk00_n(flp_trk00_n),
        .flp_index_n(flp_index_n),
        .flp_ready_n(flp_ready_n),
        .flp_wprot_n(flp_wprot_n),
        .disk_blk(disk_blk), .disk_blocks(disk_blocks),
        .disk_rd(disk_rd), .disk_word(disk_word),
        .disk_rdata(disk_rdata), .disk_rvalid(disk_rvalid),
        .raw_disk_we(raw_disk_we), .disk_wdata(disk_wdata)
    );

    wire unused_station_lat = &{1'b0, po1, po2[3]};

    // Station 3 (strap 10): 1979 ~950-gate 8-bit Hexaforth PS/2 + quadrature mouse station.
    generate
        if (INPUT) begin : with_input
            wire [7:0] gp3, po3;
            assign gp3[0] = ps2_clk;
            assign gp3[1] = ps2_data;
            assign gp3[2] = mx_a;
            assign gp3[3] = mx_b;
            assign gp3[4] = my_a;
            assign gp3[5] = my_b;
            assign gp3[6] = m_btn;
            assign gp3[7] = 1'b1;

            ula_station8 #(.ROM_INIT(PERIPH_ROM)) st3_input (
                .clk(sys_clk), .rst_n(rst_n),
                .rin_d(r2_d),  .rin_last(r2_l),  .rin_valid(r2_v),  .rin_ready(r2_r),
                .rout_d(r3_d), .rout_last(r3_l), .rout_valid(r3_v), .rout_ready(r3_r),
                .strap(2'b10), .gpio(gp3), .pout(po3)
            );
            wire unused_po3 = &{1'b0, po3, unused_station_lat};
`ifndef SYNTHESIS
            reg st3_vec_said;
            wire st3_hdr_hit = (st3_input.rio_ula.rstate == 2'd0) &&
                               (st3_input.rio_ula.rmode == 2'd0) &&
                               st3_input.rio_ula.rin_valid &&
                               st3_input.rio_ula.rin_ready &&
                               (st3_input.rio_ula.ring_cnt == 3'd7) &&
                               st3_input.rio_ula.for_me;
            always @(posedge sys_clk) begin
                if (rst) begin
                    st3_vec_said <= 1'b0;
                end else if (boot_log) begin
                    if (!st3_vec_said && (st3_input.ram0_m[10'h048] == 8'd3)) begin
                        st3_vec_said <= 1'b1;
                        $display("[ula-ring] station #3 strap 10: 2716 ROM -> 2114A RAM vectors ready (kind 3, PS/2 + quadrature mouse)");
                    end
                    if (st3_hdr_hit) begin
                        if (st3_input.rio_ula.pkt_data[7:0] == 8'h04)
                            $display("[ula-ring] station #3 OP_POKE: loading Forth patch into 2114A RAM");
                        else if (st3_input.rio_ula.pkt_data[7:0] == 8'h05)
                            $display("[ula-ring] station #3 OP_CALL: executing 2114A RAM personality");
                    end
                end
            end
`endif
        end else begin : headless
            assign r3_d = r2_d;
            assign r3_l = r2_l;
            assign r3_v = r2_v;
            assign r2_r = r3_r;
            wire unused_headless = &{1'b0, ps2_clk, ps2_data, mx_a, mx_b, my_a, my_b, m_btn, unused_station_lat};
        end
    endgenerate

`ifndef SYNTHESIS
    reg        boot_log /* verilator public_flat_rw */ = 1'b0;
    reg        enum_said;
    reg        st1_vec_said;
    reg        st2_vec_said;
    reg        probe2_said;
    reg        trk00_said;
    reg        console_started;
    reg [15:0] boot_sects;

    wire st1_hdr_hit = (st1_uart.rio_ula.rstate == 2'd0) &&
                       (st1_uart.rio_ula.rmode == 2'd0) &&
                       st1_uart.rio_ula.rin_valid &&
                       st1_uart.rio_ula.rin_ready &&
                       (st1_uart.rio_ula.ring_cnt == 3'd7) &&
                       st1_uart.rio_ula.for_me;
    wire st2_hdr_hit = (st2_disk.rio_ula.rstate == 2'd0) &&
                       (st2_disk.rio_ula.rmode == 2'd0) &&
                       st2_disk.rio_ula.rin_valid &&
                       st2_disk.rio_ula.rin_ready &&
                       (st2_disk.rio_ula.ring_cnt == 3'd7) &&
                       st2_disk.rio_ula.for_me;

    always @(posedge sys_clk) begin
        if (rst) begin
            enum_said       <= 1'b0;
            st1_vec_said    <= 1'b0;
            st2_vec_said    <= 1'b0;
            probe2_said     <= 1'b0;
            trk00_said      <= 1'b0;
            console_started <= 1'b0;
            boot_sects      <= 16'd0;
        end else if (boot_log) begin
            if (term_tx_pend) console_started <= 1'b1;

            if (!enum_said && ring_host_ula.enum_done) begin
                enum_said <= 1'b1;
                $display("[ula-ring] OP_ENUM complete: %0d stations numbered on 10-pin 2-bit parcel ring",
                         ring_host_ula.station_cnt);
            end
            if (!st1_vec_said && (st1_uart.ram0_m[10'h048] == 8'd1)) begin
                st1_vec_said <= 1'b1;
                $display("[ula-ring] station #1 strap 00: 2716 ROM -> 2114A RAM vectors ready (kind 1, 8N1 RS-232 UART)");
            end
            if (!st2_vec_said && (st2_disk.ram0_m[10'h048] == 8'd2)) begin
                st2_vec_said <= 1'b1;
                $display("[ula-ring] station #2 strap 01: 2716 ROM -> 2114A RAM vectors ready (kind 2, 19-wire Shugart SA850)");
            end

            if (st1_hdr_hit) begin
                if (st1_uart.rio_ula.pkt_data[7:0] == 8'h04)
                    $display("[ula-ring] station #1 OP_POKE: loading Forth patch into 2114A RAM");
                else if (st1_uart.rio_ula.pkt_data[7:0] == 8'h05)
                    $display("[ula-ring] station #1 OP_CALL: executing 2114A RAM personality");
            end

            if (st2_hdr_hit) begin
                if (!probe2_said && (st2_disk.rio_ula.pkt_data[7:0] == 8'h02)) begin
                    probe2_said <= 1'b1;
                    $display("[ula-boot] host 4KB ROM discovered station #2 via OP_INFO (kind 2)");
                end else if (st2_disk.rio_ula.pkt_data[7:0] == 8'h04) begin
                    $display("[ula-ring] station #2 OP_POKE: loading Forth patch into 2114A RAM");
                end else if (st2_disk.rio_ula.pkt_data[7:0] == 8'h05) begin
                    $display("[ula-ring] station #2 OP_CALL: executing 2114A RAM personality");
                end else if (!console_started && (st2_disk.rio_ula.pkt_data[7:0] == 8'h31)) begin
                    if (boot_sects == 16'd0)
                        $display("[ula-boot] station #2 reading block 0 directory index over MFM...");
                    else if ((boot_sects & 16'd7) == 16'd0)
                        $display("[ula-boot] station #2 streaming binary nucleus over 2-bit ring: %0d sectors", boot_sects);
                    boot_sects <= boot_sects + 16'd1;
                end
            end

            if (probe2_said && !trk00_said && !flp_trk00_n) begin
                trk00_said <= 1'b1;
                $display("[ula-boot] station #2 Shugart head recalibrated to TRK00#");
            end
        end
    end
`endif
endmodule
