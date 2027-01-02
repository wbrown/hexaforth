// ttl_parts.v - discrete 1979-1980 board components accompanying the 40-pin
// ULA chipset:
//
//   ttl_2148       Intel 2148 1,024 x 4 asynchronous static RAM (18-pin DIP)
//   ttl_74ls193    74LS193 4-bit synchronous presettable up/down counter
//   ttl_74s373     74S373 octal transparent D-type latch
//   ttl_stack_dec  discrete 74LS gate/decoder glue decoding ctl[10:0] into
//                  stack SRAM WE# and 74LS193 up/down/load# strobes
//   ula_cpu_bus    scalable W-bit (16, 32 or 64) bit-sliced CPU board
//                  wiring W/4 ula_slice4 DIPs, 1 ula_ctrl DIP, 2*(W/4)
//                  ttl_2148 stack SRAMs and 4 ttl_74ls193 counters onto a
//                  multiplexed AD[W-1:0] bus

module ttl_2148 (
    input  wire       clk,
    input  wire [9:0] addr,
    inout  wire [3:0] data,
    input  wire       cs_n,
    input  wire       we_n
);
    reg [3:0] m [0:1023] /* verilator public_flat_rd */;

    assign data = (!cs_n && we_n) ? m[addr] : 4'bz;

    always @(posedge clk) begin
        if (!cs_n && !we_n)
            m[addr] <= data;
    end
endmodule

module ttl_74ls193 (
    input  wire       clk,
    input  wire       clr,
    input  wire       load_n,
    input  wire       up,
    input  wire       down,
    input  wire [3:0] d,
    output reg  [3:0] q,
    output wire       co_n,
    output wire       bo_n
);
    assign co_n = !(up   && (q == 4'hf));
    assign bo_n = !(down && (q == 4'h0));

    always @(posedge clk) begin
        if (clr)          q <= 4'd0;
        else if (!load_n) q <= d;
        else if (up)      q <= q + 4'd1;
        else if (down)    q <= q - 4'd1;
    end
endmodule

module ttl_74s373 (
    input  wire       dot_clk,
    input  wire       rst,
    input  wire       le,
    input  wire [7:0] d,
    output reg  [7:0] q
);
    always @(posedge dot_clk) begin
        if (rst)     q <= 8'd0;
        else if (le) q <= d;
    end
endmodule

// Discrete 2114A 1,024x4 asynchronous static RAM + two 74LS393 dual 4-bit
// ripple counters forming the 1,024-dibit event FIFO attached to the 4-pin
// event port (ed[1:0], ev_we, ev_re) of ula_ring_host.v.
module ttl_ev_fifo (
    input  wire       clk,
    input  wire       rst_n,
    inout  wire [1:0] ed,
    input  wire       ev_we,
    input  wire       ev_re
);
    reg [1:0] m [0:1023];
    reg [9:0] wptr;
    reg [9:0] rptr;

    assign ed = (!ev_we) ? m[rptr] : 2'bz;

    always @(posedge clk) begin
        if (!rst_n) begin
            wptr <= 10'd0;
            rptr <= 10'd0;
        end else if (ev_we) begin
            m[wptr] <= ed;
            wptr    <= wptr + 10'd1;
        end else if (ev_re) begin
            rptr    <= rptr + 10'd1;
        end
    end
endmodule

// Decodes stack SRAM WE# and 74LS193 counter strobes directly from ctl[10:0]
// so ula_ctrl needs zero separate stack-counter package pins.
module ttl_stack_dec (
    input  wire        dot_clk,
    input  wire        sys_clk,
    input  wire        rst_n,
    input  wire        ale,
    input  wire [10:0] ctl,

    output wire        ds_we_n,
    output wire        ds_up,
    output wire        ds_dn,
    output wire        ds_load_n,

    output wire        rs_we_n,
    output wire        rs_up,
    output wire        rs_dn,
    output wire        rs_load_n
);
    wire is_fast = ctl[10];
    wire is_pdmv = !ctl[10] && ctl[8];
    wire is_p0   = (ctl[10:7] == 4'b0000);

    wire d_push  = (is_fast && (ctl[8:7] == 2'd1)) ||
                   (is_pdmv && (ctl[3:2] == 2'd1));
    wire d_pop   = (is_fast && ctl[8]) ||
                   (is_pdmv && ctl[3]) ||
                   (is_p0 && ((ctl[6:4] == 3'd5) ||
                              (ctl[6:0] == 7'h19) ||
                              (ctl[6:0] == 7'h1a) ||
                              ((ctl[6:4] == 3'd7) && ctl[0])));
    wire d_load  = is_p0 && ((ctl[6:0] == 7'h1c) || (ctl[6:0] == 7'h34));

    wire r_push  = (is_pdmv && (ctl[1:0] == 2'd1)) ||
                   (is_p0 && (ctl[6:4] == 3'd6));
    wire r_pop   = (is_fast && ctl[6]) ||
                   (is_pdmv && ctl[1]) ||
                   (is_p0 && ((ctl[6:0] == 7'h1b) ||
                              ((ctl[6:4] == 3'd7) && ctl[1])));
    wire r_load  = is_p0 && ((ctl[6:0] == 7'h1d) || (ctl[6:0] == 7'h35));

    reg armed;
    reg d_we_act;
    reg r_we_act;
    reg pend_d_dn;
    reg pend_r_dn;

    wire step_now = rst_n && !sys_clk && !ale && !armed;
    wire post_now = rst_n &&  sys_clk &&  armed;

    assign ds_up     = step_now && d_push;
    assign ds_load_n = !(step_now && d_load);
    assign ds_dn     = post_now && pend_d_dn;
    assign ds_we_n   = !(rst_n && d_we_act);

    assign rs_up     = step_now && r_push;
    assign rs_load_n = !(step_now && r_load);
    assign rs_dn     = post_now && pend_r_dn;
    assign rs_we_n   = !(rst_n && r_we_act);

    always @(posedge dot_clk) begin
        if (!rst_n) begin
            armed     <= 1'b0;
            d_we_act  <= 1'b0;
            r_we_act  <= 1'b0;
            pend_d_dn <= 1'b0;
            pend_r_dn <= 1'b0;
        end else if (step_now) begin
            armed     <= 1'b1;
            d_we_act  <= d_push;
            r_we_act  <= r_push;
            pend_d_dn <= d_pop;
            pend_r_dn <= r_pop;
        end else if (post_now) begin
            armed     <= 1'b0;
            d_we_act  <= 1'b0;
            r_we_act  <= 1'b0;
            pend_d_dn <= 1'b0;
            pend_r_dn <= 1'b0;
        end
    end
endmodule

// Complete bit-sliced CPU board assembly (W = 16, 32 or 64):
//   - NS = W/4 identical 40-pin ula_slice4 DIPs
//   - 1 40-pin ula_ctrl DIP
//   - 2*NS discrete ttl_2148 1Kx4 stack SRAMs
//   - 4 discrete ttl_74ls193 4-bit up/down counters (8-bit da and ra)
//   - ttl_stack_dec 74LS board decoder
module ula_cpu_bus #(
    parameter W = 16
) (
    input  wire         dot_clk,
    input  wire         sys_clk,
    input  wire         rst_n,

    inout  wire [W-1:0] ad,
    input  wire         ale,
    input  wire         wait_n,
    output wire         dev_n,
    output wire         we_n,
    output wire [10:0]  ctl_out,
    output wire [15:0]  ioa_out
);
    localparam NS = W / 4;

    wire [10:0] ctl;
    assign ctl_out = ctl;

    wire        flag_bus;
    wire [NS:0] c_chain;
    wire [NS:0] p_chain;
    wire [NS:0] z_chain;
    wire [NS:0] shl_chain;
    wire [NS:0] shr_chain;
    wire [NS-1:0] cmp_vec;

    // Adder carry-in on slice 0 is 1 during subtraction comparisons (=, <, u<).
    wire is_sub = (ctl[10] || (!ctl[10] && ctl[9] && !ctl[8])) &&
                  (ctl[5:4] == 2'b10) && (ctl[3:2] != 2'b11);

    assign c_chain[0]    = is_sub;
    assign p_chain[0]    = 1'b1;
    assign z_chain[NS]   = 1'b1;
    assign shl_chain[0]  = 1'b0;
    assign shr_chain[NS] = 1'b0;

    wire ds_we_n, ds_up, ds_dn, ds_load_n;
    wire rs_we_n, rs_up, rs_dn, rs_load_n;

    ttl_stack_dec sdec (
        .dot_clk(dot_clk),
        .sys_clk(sys_clk),
        .rst_n(rst_n),
        .ale(ale),
        .ctl(ctl),
        .ds_we_n(ds_we_n), .ds_up(ds_up), .ds_dn(ds_dn), .ds_load_n(ds_load_n),
        .rs_we_n(rs_we_n), .rs_up(rs_up), .rs_dn(rs_dn), .rs_load_n(rs_load_n)
    );

    // Four discrete 74LS193 4-bit up/down counters (two per stack -> 8-bit da, ra).
    wire [7:0] da, ra;
    wire       da_co0_n, da_bo0_n, da_co1_n, da_bo1_n;
    wire       ra_co0_n, ra_bo0_n, ra_co1_n, ra_bo1_n;

    ttl_74ls193 da_lo (
        .clk(dot_clk), .clr(1'b0), .load_n(ds_load_n),
        .up(ds_up), .down(ds_dn), .d(ad[3:0]),
        .q(da[3:0]), .co_n(da_co0_n), .bo_n(da_bo0_n)
    );
    ttl_74ls193 da_hi (
        .clk(dot_clk), .clr(1'b0), .load_n(ds_load_n),
        .up(!da_co0_n), .down(!da_bo0_n), .d(ad[7:4]),
        .q(da[7:4]), .co_n(da_co1_n), .bo_n(da_bo1_n)
    );

    ttl_74ls193 ra_lo (
        .clk(dot_clk), .clr(1'b0), .load_n(rs_load_n),
        .up(rs_up), .down(rs_dn), .d(ad[3:0]),
        .q(ra[3:0]), .co_n(ra_co0_n), .bo_n(ra_bo0_n)
    );
    ttl_74ls193 ra_hi (
        .clk(dot_clk), .clr(1'b0), .load_n(rs_load_n),
        .up(!ra_co0_n), .down(!ra_bo0_n), .d(ad[7:4]),
        .q(ra[7:4]), .co_n(ra_co1_n), .bo_n(ra_bo1_n)
    );

    // Discrete 74LS374 16-bit I/O address latch (port 0xc0) and 74LS283 +
    // 74LS244 stack depth readback buffers (ports 0xd0 = da + 3, 0xd1 = ra + 2).
    reg        c0_wr_lat;
    reg        sp_rd_lat;
    reg        sp_rd_d1;
    reg [15:0] ioa_reg;
    assign ioa_out = ioa_reg;

    always @(posedge dot_clk) begin
        if (!rst_n) begin
            c0_wr_lat <= 1'b0;
            sp_rd_lat <= 1'b0;
            sp_rd_d1  <= 1'b0;
        end else if (ale) begin
            c0_wr_lat <= wait_n && !dev_n && !we_n && (ad == {{(W-8){1'b0}}, 8'hc0});
            sp_rd_lat <= wait_n && !dev_n &&  we_n &&
                         ((ad == {{(W-8){1'b0}}, 8'hd0}) || (ad == {{(W-8){1'b0}}, 8'hd1}));
            sp_rd_d1  <= ad[0];
        end
    end

    always @(posedge sys_clk) begin
        if (!rst_n)
            ioa_reg <= 16'd0;
        else if (!ale && wait_n && c0_wr_lat)
            ioa_reg <= ad[15:0];
    end

    wire [7:0] dsp_val /* verilator public_flat_rd */ = da + 8'd3;
    wire [7:0] rsp_val /* verilator public_flat_rd */ = ra + 8'd2;
    wire       drv_sp  = rst_n && !ale && sp_rd_lat;

    assign ad = drv_sp ? {{(W-8){1'b0}}, (sp_rd_d1 ? rsp_val : dsp_val)} : {W{1'bz}};

    // One 40-pin Workstation Control ULA.
    ula_ctrl ctrl_ula (
        .clk(sys_clk),
        .rst_n(rst_n),
        .ad(ad[15:0]),
        .ale(ale),
        .wait_n(wait_n),
        .dev_n(dev_n),
        .we_n(we_n),
        .ctl(ctl),
        .z_all(z_chain[0]),
        .cmp_msb(cmp_vec[NS-1]),
        .q0_in(shr_chain[0]),
        .flag_out(flag_bus)
    );

    // NS identical 40-pin 4-bit Datapath Slice ULAs, each with two 2148 1Kx4 SRAMs.
    genvar k;
    generate
        for (k = 0; k < NS; k = k + 1) begin : slices
            wire [3:0] ds_bus;
            wire [3:0] rs_bus;

            ula_slice4 slice_ula (
                .clk(sys_clk),
                .rst_n(rst_n),
                .low12(k < 3 ? 1'b1 : 1'b0),
                .ad(ad[4*k+3 : 4*k]),
                .ds(ds_bus),
                .rs(rs_bus),
                .ctl(ctl),
                .cin(c_chain[k]),
                .cout(c_chain[k+1]),
                .pcin(p_chain[k]),
                .pcout(p_chain[k+1]),
                .zin(z_chain[k+1]),
                .zout(z_chain[k]),
                .sh_lin(shl_chain[k]),
                .sh_lout(shl_chain[k+1]),
                .sh_rin(shr_chain[k+1]),
                .sh_rout(shr_chain[k]),
                .cmp_out(cmp_vec[k]),
                .flag_in(flag_bus)
            );

            ttl_2148 d_sram (
                .clk(sys_clk),
                .addr({2'b00, da}),
                .data(ds_bus),
                .cs_n(1'b0),
                .we_n(ds_we_n)
            );

            ttl_2148 r_sram (
                .clk(sys_clk),
                .addr({2'b00, ra}),
                .data(rs_bus),
                .cs_n(1'b0),
                .we_n(rs_we_n)
            );
        end
    endgenerate

    // On 32-bit and 64-bit boards, external 74S374 instruction latch + 74LS244
    // buffers steer shifted literals (<<12 and <<24) onto AD[W-1:16] during
    // internal literal transfer cycles (ctl == 11'h017 && !ale) while pulling
    // unused upper AD bits to 0 during internal/vaddr transfers.
    generate
        if (W > 16) begin : wide_glue
            reg [15:0] ext_ir;
            reg        int_lat;
            reg [15:0] int_tag;

            wire ctl_fetches_ins =
                (ctl == 11'h014) ||
                (ctl[10] && ctl[9]) ||
                ((ctl[10:8] == 3'b001) && ctl[7]) ||
                ((ctl[10:7] == 4'b0000) && (ctl[6:4] >= 3'd4) && ctl[3]);

            always @(posedge dot_clk) begin
                if (!rst_n) begin
                    int_lat <= 1'b0;
                    int_tag <= 16'd0;
                end else if (ale) begin
                    int_lat <= wait_n && ((ctl == 11'h00d) || (ctl == 11'h00c) || (ctl == 11'h000));
                    int_tag <= ad[15:0];
                end
            end

            always @(posedge sys_clk) begin
                if (!rst_n) ext_ir <= 16'd0;
                else if (ctl_fetches_ins) ext_ir <= ad[15:0];
            end

            wire is_llit_cyc  = !ale && (ctl == 11'h017) && int_lat && (int_tag[15:4] == 12'hff1);
            wire is_boot_cyc  = !ale && ((ctl == 11'h01c) || (ctl == 11'h01d));
            wire is_vaddr_ale = ale && wait_n && (ctl == 11'h00c);
            wire is_int_ale   = ale && wait_n && (ctl == 11'h00d);

            wire [W-1:16] llit_hi;
            if (W == 32) begin : llit32
                assign llit_hi = (int_tag[3:0] == 4'h1) ? {8'd0, ext_ir[11:4]} :
                                 (int_tag[3:0] == 4'h2) ? {ext_ir[7:0], 8'd0} : 16'd0;
            end else begin : llit64
                assign llit_hi = (int_tag[3:0] == 4'h1) ? {{(W-24){1'b0}}, ext_ir[11:4]} :
                                 (int_tag[3:0] == 4'h2) ? {{(W-36){1'b0}}, ext_ir[11:0], 8'd0} :
                                 {(W-16){1'b0}};
            end

            assign ad[W-1:16] = (is_vaddr_ale || is_int_ale || is_boot_cyc) ? {(W-16){1'b0}} :
                                is_llit_cyc ? llit_hi : {(W-16){1'bz}};
        end
    endgenerate
endmodule

// Standalone multiplexed-bus test board for differential verification of the
// bit-sliced 40-pin ULA CPU (ula_cpu_bus) at W = 16 (4 slices), 32 (8 slices)
// and 64 (16 slices) against vm.c (rtl/tb_ula.cpp).
module ula_test_board #(
    parameter W = 64
) (
    input  wire         dot_clk,
    input  wire         rst,
    input  wire [W-1:0] start_pc,

    output wire [W-1:0] mem_addr,
    output wire [1:0]   mem_slot,
    output wire         mem_re,
    input  wire [W-1:0] mem_rdata,
    output wire         mem_we,
    output wire [W-1:0] mem_wdata,

    output wire         tx_valid,
    output wire [7:0]   tx_data,
    input  wire         tx_ready,
    input  wire         rx_valid,
    input  wire [7:0]   rx_data,
    output wire         rx_ready,

    input  wire [W-1:0] msecs,
    output wire         sys_tick_out,
    output wire         cpu_exec_out,
    output wire         halted
);
    localparam ISB = (W == 64) ? 2 : (W == 32) ? 1 : 0;
    localparam [1:0] SLOTS = (1 << ISB) - 1;
    localparam [1:0] W_STRAP = (W == 16) ? 2'd0 : (W == 32) ? 2'd1 : 2'd2;

    wire rst_n = !rst;

    reg [1:0] div_cnt;
    reg       clk_reg;
    reg       rst_d;
    wire      sys_clk  = clk_reg;
    wire      sys_tick = (div_cnt == 2'd3);
    assign    sys_tick_out = sys_tick;

    always @(posedge dot_clk) begin
        if (rst) begin
            if (!rst_d) begin
                rst_d   <= 1'b1;
                div_cnt <= 2'd0;
                clk_reg <= 1'b0;
            end else if (sys_tick) begin
                div_cnt <= 2'd0;
                clk_reg <= 1'b1;
            end else begin
                div_cnt <= div_cnt + 2'd1;
                if (div_cnt == 2'd1) clk_reg <= 1'b0;
            end
        end else begin
            rst_d <= 1'b0;
            if (sys_tick) begin
                div_cnt <= 2'd0;
                clk_reg <= 1'b1;
            end else begin
                div_cnt <= div_cnt + 2'd1;
                if (div_cnt == 2'd1) clk_reg <= 1'b0;
            end
        end
    end

    wire         ale = rst_n && (div_cnt == 2'd1);
    wire [W-1:0] ad;
    wire         dev_n;
    wire         we_n;
    wire [10:0]  ctl;

    // Reset start_pc and S_BOOT0 width strap resistors on AD.
    reg boot0_active;
    always @(posedge sys_clk) begin
        if (rst) boot0_active <= 1'b1;
        else     boot0_active <= 1'b0;
    end
    wire [W-1:0] strap_word = {{(W-16){1'b0}}, W_STRAP, 14'd0};
    assign ad = rst          ? start_pc :
                boot0_active ? strap_word : {W{1'bz}};

    // 74S373 transparent bus latches (G = ALE).
    reg [W-1:0] ma_q;
    reg         dev_lat_n;
    reg         we_lat_n;
    reg         int_lat;
    reg         ins_lat;
    always @(posedge dot_clk) begin
        if (rst) begin
            ma_q      <= {W{1'b0}};
            dev_lat_n <= 1'b1;
            we_lat_n  <= 1'b1;
            int_lat   <= 1'b0;
            ins_lat   <= 1'b0;
        end else if (ale) begin
            ma_q      <= ad;
            dev_lat_n <= dev_n;
            we_lat_n  <= we_n;
            int_lat   <= (ctl == 11'h00d);
            ins_lat   <= (ctl >= 11'h001) && (ctl <= 11'h005);
        end
    end

    wire io_sp_sel  = !dev_lat_n &&  we_lat_n &&
                      ((ma_q == {{(W-8){1'b0}}, 8'hd0}) || (ma_q == {{(W-8){1'b0}}, 8'hd1}));
    wire io_rx_sel  = !dev_lat_n &&  we_lat_n && (ma_q == {{(W-8){1'b0}}, 8'he0});
    wire io_key_sel = !dev_lat_n &&  we_lat_n && (ma_q == {{(W-8){1'b0}}, 8'he1});
    wire io_ms_sel  = !dev_lat_n &&  we_lat_n && (ma_q == {{(W-8){1'b0}}, 8'he2});
    wire io_tx_sel  = !dev_lat_n && !we_lat_n && (ma_q == {{(W-8){1'b0}}, 8'hf1});
    wire io_zero_rd = !dev_lat_n &&  we_lat_n &&
                      !io_sp_sel && !io_rx_sel && !io_key_sel && !io_ms_sel;

    wire wait_n = (rst || ale) ? 1'b1 :
                  io_rx_sel ? rx_valid :
                  io_tx_sel ? tx_ready : 1'b1;

    wire data_ph = !rst && !boot0_active && !ale;
    wire ram_oe  = data_ph && dev_lat_n &&  we_lat_n && !int_lat;
    wire ram_we  = data_ph && dev_lat_n && !we_lat_n;

    assign mem_addr  = ins_lat ? (ma_q >> ISB) : ma_q;
    assign mem_slot  = ins_lat ? (ma_q[1:0] & SLOTS) : 2'd0;
    assign mem_re    = ram_oe;
    assign mem_we    = ram_we && sys_tick;
    assign mem_wdata = ad;

    assign ad = (data_ph && ram_oe)     ? mem_rdata :
                (data_ph && io_ms_sel)  ? msecs :
                (data_ph && io_key_sel) ? {W{rx_valid}} :
                (data_ph && io_rx_sel)  ? {{(W-8){1'b0}}, rx_data} :
                (data_ph && io_zero_rd) ? {W{1'b0}} : {W{1'bz}};

    assign tx_valid = !rst && !ale && io_tx_sel && tx_ready && sys_tick;
    assign tx_data  = ad[7:0];
    assign rx_ready = !rst && !ale && io_rx_sel && rx_valid && sys_tick;

    wire [15:0] unused_ioa;
    ula_cpu_bus #(.W(W)) cpu_bus (
        .dot_clk(dot_clk),
        .sys_clk(sys_clk),
        .rst_n(rst_n),
        .ad(ad),
        .ale(ale),
        .wait_n(wait_n),
        .dev_n(dev_n),
        .we_n(we_n),
        .ctl_out(ctl),
        .ioa_out(unused_ioa)
    );

    wire is_exec_ctl =
        ctl[10] ||
        (ctl[10:8] == 3'b001) ||
        (ctl == 11'h019) ||
        ((ctl[10:7] == 4'b0000) && (ctl[6:4] >= 3'd4) && (ctl[6:4] <= 3'd6));

    assign cpu_exec_out = !rst && !ale && is_exec_ctl && sys_tick;
    assign halted       = !rst && !ale && (ctl == 11'h01f);
endmodule

// Discrete 74LS138 + 74LS173 + 2-bit nibble counter + 2716 ROM / 2114A SRAM
// memory and stack subsystem on ula_periph.v's 7-pin nibble bus (nad[3:0],
// nph[1:0], nrw).
//
// When SMALL_MAP = 1 (the 1979 peripheral controller board), page-0 addresses
// ($0000..$03ff) read the 1,024-cell (2KB) 2716 boot ROM, VAR_BASE addresses
// ($2000..$23ff) read and write 1,024 cells (2KB, four 2114A 1Kx4 SRAMs) of
// variable/patch/sector RAM, and dstack/rstack use 128 cells each inside one
// 2114A 1Kx4 stack SRAM.  When SMALL_MAP = 0 (ula_periph_test_board), all
// 65,536 main-memory cells and 256-cell stacks are populated for full
// differential and session testing against vm.c.
module ttl_periph_mem #(
    parameter SMALL_MAP = 1,
    parameter ROM_INIT  = ""
) (
    input  wire        clk,
    input  wire        rst_n,
    input  wire [15:0] start_pc,
    inout  wire [3:0]  nad,
    input  wire [1:0]  nph,
    input  wire        nrw
);
    localparam MEM_N = SMALL_MAP ? 1024 : 65536;
    localparam STK_N = SMALL_MAP ? 128  : 256;

    reg [15:0] rom_m [0:1023]      /* verilator public_flat_rd */;
    reg [15:0] ram_m [0:MEM_N-1]   /* verilator public_flat_rd */;
    reg [15:0] dst_m [0:STK_N-1]   /* verilator public_flat_rd */;
    reg [15:0] rst_m [0:STK_N-1]   /* verilator public_flat_rd */;

    initial begin
        if (ROM_INIT != "") $readmemh(ROM_INIT, rom_m);
    end

    reg [1:0]  rst_nib;
    reg [1:0]  space;
    reg [15:0] addr;
    reg [1:0]  nib_cnt;

    wire [2:0] cmd = {nph, nrw};
    wire       is_rd = rst_n && (cmd == 3'b001);
    wire       is_wr = rst_n && (cmd == 3'b000);

    reg [15:0] rd_word;
    always @* begin
        if (space == 2'b10) begin
            rd_word = dst_m[SMALL_MAP ? addr[6:0] : addr[7:0]];
        end else if (space == 2'b11) begin
            rd_word = rst_m[SMALL_MAP ? addr[6:0] : addr[7:0]];
        end else if (SMALL_MAP) begin
            if (!addr[13])
                rd_word = rom_m[addr[9:0]];
            else
                rd_word = ram_m[addr[9:0]];
        end else begin
            rd_word = ram_m[addr];
        end
    end

    wire [3:0] rd_nib = (nib_cnt == 2'd0) ? rd_word[3:0]  :
                        (nib_cnt == 2'd1) ? rd_word[7:4]  :
                        (nib_cnt == 2'd2) ? rd_word[11:8] : rd_word[15:12];

    wire [3:0] rst_pc_nib = (rst_nib == 2'd0) ? start_pc[3:0]  :
                            (rst_nib == 2'd1) ? start_pc[7:4]  :
                            (rst_nib == 2'd2) ? start_pc[11:8] : start_pc[15:12];

    assign nad = !rst_n ? rst_pc_nib :
                 is_rd  ? rd_nib     : 4'bz;

    wire [15:0] wr_mask = ~(16'h000f << (nib_cnt * 4));
    wire [15:0] wr_ins  = ({12'd0, nad} << (nib_cnt * 4));

    always @(posedge clk) begin
        if (!rst_n) begin
            rst_nib <= rst_nib + 2'd1;
            space   <= 2'b00;
            addr    <= 16'h0000;
            nib_cnt <= 2'd0;
        end else begin
            rst_nib <= 2'd0;
            case (cmd)
                3'b110: begin
                    space   <= nad[1:0];
                    addr    <= 16'h0000;
                    nib_cnt <= 2'd0;
                end
                3'b101: addr[15:12] <= nad;
                3'b100: addr[11:8]  <= nad;
                3'b011: addr[7:4]   <= nad;
                3'b010: begin
                    addr[3:0] <= nad;
                    nib_cnt   <= 2'd0;
                end
                3'b001: begin
                    nib_cnt <= nib_cnt + 2'd1;
                end
                3'b000: begin
                    nib_cnt <= nib_cnt + 2'd1;
                    if (space == 2'b10) begin
                        dst_m[SMALL_MAP ? addr[6:0] : addr[7:0]] <=
                            (dst_m[SMALL_MAP ? addr[6:0] : addr[7:0]] & wr_mask) | wr_ins;
                    end else if (space == 2'b11) begin
                        rst_m[SMALL_MAP ? addr[6:0] : addr[7:0]] <=
                            (rst_m[SMALL_MAP ? addr[6:0] : addr[7:0]] & wr_mask) | wr_ins;
                    end else if (SMALL_MAP) begin
                        if (addr[13])
                            ram_m[addr[9:0]] <= (ram_m[addr[9:0]] & wr_mask) | wr_ins;
                    end else begin
                        ram_m[addr] <= (ram_m[addr] & wr_mask) | wr_ins;
                    end
                end
                default: ;
            endcase
        end
    end
endmodule

// Pin-level verification harness for ula_periph.v: connects only to the 40
// package pins of ula_periph (clk, rst_n, 10-pin 2-bit ring, 7-pin nibble
// memory bus, and 19-pin gpio).
module ula_periph_test_board (
    input  wire        clk,
    input  wire        rst,
    input  wire [15:0] start_pc,

    input  wire        uart_rxd_in,
    output wire        uart_txd_out,
    output wire        uart_rts_out,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output wire        rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    input  wire [15:0] gpio_drv,
    input  wire [15:0] gpio_drv_en,
    output wire [18:0] gpio_obs
);
    wire        rst_n = !rst;
    wire [3:0]  nad;
    wire [1:0]  nph;
    wire        nrw;
    wire [18:0] gpio;

    // GPIO[0] is UART RXD in default mode 00; GPIO[18:3] can be driven by testbench.
    assign gpio[0] = uart_rxd_in;
    genvar k;
    generate
        for (k = 3; k < 19; k = k + 1) begin : tb_gp
            assign gpio[k] = gpio_drv_en[k - 3] ? gpio_drv[k - 3] : 1'bz;
        end
    endgenerate

    assign uart_txd_out = gpio[1];
    assign uart_rts_out = gpio[2];
    assign gpio_obs     = gpio;

    ttl_periph_mem #(.SMALL_MAP(0)) pmem (
        .clk(clk),
        .rst_n(rst_n),
        .start_pc(start_pc),
        .nad(nad),
        .nph(nph),
        .nrw(nrw)
    );

    ula_periph dut (
        .clk(clk),
        .rst_n(rst_n),
        .rin_d(rin_d),
        .rin_last(rin_last),
        .rin_valid(rin_valid),
        .rin_ready(rin_ready),
        .rout_d(rout_d),
        .rout_last(rout_last),
        .rout_valid(rout_valid),
        .rout_ready(rout_ready),
        .nad(nad),
        .nph(nph),
        .nrw(nrw),
        .gpio(gpio)
    );
endmodule

// Production 1979 peripheral station subassembly: one 40-pin ula_periph DIP
// paired with one 2KB 2716 page-0 EPROM and 2KB + stack 2114A static RAMs
// across the 7-pin multiplexed nibble bus (SMALL_MAP = 1).
module ula_periph_station #(
    parameter ROM_INIT = ""
) (
    input  wire        clk,
    input  wire        rst_n,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output wire        rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    inout  wire [18:0] gpio
);
    wire [3:0] nad;
    wire [1:0] nph;
    wire       nrw;

    ttl_periph_mem #(
        .SMALL_MAP(1),
        .ROM_INIT(ROM_INIT)
    ) pmem (
        .clk(clk),
        .rst_n(rst_n),
        .start_pc(16'h0000),
        .nad(nad),
        .nph(nph),
        .nrw(nrw)
    );

    ula_periph dut (
        .clk(clk),
        .rst_n(rst_n),
        .rin_d(rin_d),
        .rin_last(rin_last),
        .rin_valid(rin_valid),
        .rin_ready(rin_ready),
        .rout_d(rout_d),
        .rout_last(rout_last),
        .rout_valid(rout_valid),
        .rout_ready(rout_ready),
        .nad(nad),
        .nph(nph),
        .nrw(nrw),
        .gpio(gpio)
    );
endmodule

// Four-station 2-bit parcel ring verification board running one identical
// 2KB Forth peripheral ROM (forth/periph.fs) across four strapped ula_periph
// stations:
//   Station 1 (strap 00): 8N1 RS-232 UART console
//   Station 2 (strap 01): 19-wire Shugart SA850 8-inch floppy
//   Station 3 (strap 10): PS/2 Set-2 keyboard + 5-wire quadrature mouse
//   Station 4 (strap 11): unstrapped 19-pin GPIO station for live hot-patching
module ula_periph_ring_board #(
    parameter ROM_INIT = ""
) (
    input  wire        clk,
    input  wire        rst,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output wire        rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    // Station 1: RS-232 UART pins
    input  wire        uart_rxd,
    output wire        uart_txd,
    output wire        uart_rts,

    // Station 2: 19-wire Shugart SA850 8-inch floppy cable
    input  wire        flp_rclk,
    input  wire        flp_rdata,
    output wire        flp_wdata,
    output wire [8:0]  flp_ctrl,
    input  wire        flp_trk00_n,
    input  wire        flp_index_n,
    input  wire        flp_ready_n,
    input  wire        flp_wprot_n,

    // Station 3: PS/2 keyboard + 5-wire quadrature mouse
    input  wire        ps2_clk,
    input  wire        ps2_data,
    input  wire        mx_a,
    input  wire        mx_b,
    input  wire        my_a,
    input  wire        my_b,
    input  wire        m_btn,

    // Station 4: unstrapped general-purpose 17-pin external connector
    input  wire [16:0] ext_drv,
    input  wire [16:0] ext_drv_en,
    output wire [16:0] ext_obs
);
    wire rst_n = !rst;

    wire [1:0] r12_d, r23_d, r34_d;
    wire       r12_l, r23_l, r34_l;
    wire       r12_v, r23_v, r34_v;
    wire       r12_r, r23_r, r34_r;

    wire [18:0] gp1, gp2, gp3, gp4;

    // Station 1 cable straps (00) + UART lines
    assign gp1[18:17] = 2'b00;
    assign gp1[0]     = uart_rxd;
    assign uart_txd   = gp1[1];
    assign uart_rts   = gp1[2];

    // Station 2 cable straps (01) + 19-wire Shugart SA850 lines
    assign gp2[18:17] = 2'b01;
    assign gp2[0]     = flp_rclk;
    assign gp2[1]     = flp_rdata;
    assign flp_wdata  = gp2[2];
    assign flp_ctrl   = gp2[11:3];
    assign gp2[12]    = flp_trk00_n;
    assign gp2[13]    = flp_index_n;
    assign gp2[14]    = flp_ready_n;
    assign gp2[15]    = flp_wprot_n;
    assign gp2[16]    = 1'b1;

    // Station 3 cable straps (10) + PS/2 + 5-wire quadrature mouse
    assign gp3[18:17] = 2'b10;
    assign gp3[0]     = ps2_clk;
    assign gp3[1]     = ps2_data;
    assign gp3[2]     = mx_a;
    assign gp3[3]     = mx_b;
    assign gp3[4]     = my_a;
    assign gp3[5]     = my_b;
    assign gp3[6]     = m_btn;

    // Station 4 cable straps (11) + unstrapped external bus
    assign gp4[18:17] = 2'b11;
    genvar i;
    generate
        for (i = 0; i < 17; i = i + 1) begin : s4_gp
            assign gp4[i] = ext_drv_en[i] ? ext_drv[i] : 1'bz;
        end
    endgenerate
    assign ext_obs = gp4[16:0];

    ula_periph_station #(.ROM_INIT(ROM_INIT)) st1 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(rin_d), .rin_last(rin_last), .rin_valid(rin_valid), .rin_ready(rin_ready),
        .rout_d(r12_d), .rout_last(r12_l), .rout_valid(r12_v), .rout_ready(r12_r),
        .gpio(gp1)
    );

    ula_periph_station #(.ROM_INIT(ROM_INIT)) st2 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(r12_d), .rin_last(r12_l), .rin_valid(r12_v), .rin_ready(r12_r),
        .rout_d(r23_d), .rout_last(r23_l), .rout_valid(r23_v), .rout_ready(r23_r),
        .gpio(gp2)
    );

    ula_periph_station #(.ROM_INIT(ROM_INIT)) st3 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(r23_d), .rin_last(r23_l), .rin_valid(r23_v), .rin_ready(r23_r),
        .rout_d(r34_d), .rout_last(r34_l), .rout_valid(r34_v), .rout_ready(r34_r),
        .gpio(gp3)
    );

    ula_periph_station #(.ROM_INIT(ROM_INIT)) st4 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(r34_d), .rin_last(r34_l), .rin_valid(r34_v), .rin_ready(r34_r),
        .rout_d(rout_d), .rout_last(rout_last), .rout_valid(rout_valid), .rout_ready(rout_ready),
        .gpio(gp4)
    );
endmodule

// 1979 ~950-gate single-layer-metal 40-pin ULA peripheral station board:
//   - 1 x ula_hf8_ctl (842 gates, 40-pin DIP): 16-bit instruction fetch/control
//   - 1 x ula_hf8_dp  (939 gates, 40-pin DIP): 8-bit parallel ALU, T/B, page
//   - 1 x ula_ring_io (985 gates, 40-pin DIP): 2-bit ring tap + UART/PS2/MFM
//   - 2 x ttl_74ls193 4-bit up/down stack counters + 74LS257/74LS244 mux
//   - 1 x 74LS374 octal output latch (pout[7:0])
//   - 1 x 2716 2Kx8 EPROM ($000..$7FF) + 4 x 2114A 1Kx4 SRAMs ($800..$FFF)
module ula_station8 #(
    parameter ROM_INIT = ""
) (
    input  wire       clk,
    input  wire       rst_n,

    input  wire [1:0] rin_d,
    input  wire       rin_last,
    input  wire       rin_valid,
    output wire       rin_ready,

    output wire [1:0] rout_d,
    output wire       rout_last,
    output wire       rout_valid,
    input  wire       rout_ready,

    input  wire [1:0] strap,
    inout  wire [7:0] gpio,
    output wire [7:0] pout
);
    wire [3:0] ma_hi /* verilator split_var */;
    wire [7:0] ma_lo /* verilator split_var */;
    wire [7:0] md    /* verilator split_var */;
    wire       rom_ce_n, ram0_ce_n, ram1_ce_n, mwe_n;
    wire       io_cs_n, io_wait_n;
    wire [7:0] uop   /* verilator split_var */;
    wire       t_zero, t_bit7;
    wire       d_up, d_dn, r_up, r_dn, stk_oe_n, stk_rsel;
    wire       lat_we_n, lat_oe_n;

    wire [3:0] da, ra;
    wire       da_co_n, da_bo_n, ra_co_n, ra_bo_n;

    ttl_74ls193 da_cnt (
        .clk(clk), .clr(!rst_n), .load_n(1'b1),
        .up(d_up), .down(d_dn), .d(4'd0),
        .q(da), .co_n(da_co_n), .bo_n(da_bo_n)
    );

    ttl_74ls193 ra_cnt (
        .clk(clk), .clr(!rst_n), .load_n(1'b1),
        .up(r_up), .down(r_dn), .d(4'd0),
        .q(ra), .co_n(ra_co_n), .bo_n(ra_bo_n)
    );

    // Discrete 74LS257 + 74LS244 stack address driver ($800..$81E DS, $820..$83F RS).
    assign ma_hi = !stk_oe_n ? 4'h8 : 4'bz;
    assign ma_lo = !stk_oe_n ? {2'b00, stk_rsel, (stk_rsel ? ra : da), (stk_rsel && uop[0])} : 8'bz;

    // 2716 2Kx8 EPROM ($000..$7FF) and four 2114A 1Kx4 SRAMs ($800..$BFF, $C00..$FFF).
    reg [7:0] rom_m  [0:2047] /* verilator public_flat_rd */;
    reg [7:0] ram0_m [0:1023] /* verilator public_flat_rd */;
    reg [7:0] ram1_m [0:1023] /* verilator public_flat_rd */;

    reg [15:0] rom_init16 [0:1023];
    integer bi;
    initial begin
        for (bi = 0; bi < 1024; bi = bi + 1) begin
            rom_init16[bi] = 16'h0000;
            ram0_m[bi]     = 8'h00;
            ram1_m[bi]     = 8'h00;
        end
        if (ROM_INIT != "") $readmemh(ROM_INIT, rom_init16);
        for (bi = 0; bi < 1024; bi = bi + 1) begin
            rom_m[bi * 2]     = rom_init16[bi][7:0];
            rom_m[bi * 2 + 1] = rom_init16[bi][15:8];
        end
    end

    assign md = (!rom_ce_n)           ? rom_m[{ma_hi[2:0], ma_lo}]  : 8'bz;
    assign md = (!ram0_ce_n && mwe_n) ? ram0_m[{ma_hi[1:0], ma_lo}] : 8'bz;
    assign md = (!ram1_ce_n && mwe_n) ? ram1_m[{ma_hi[1:0], ma_lo}] : 8'bz;

    always @(posedge clk) begin
        if (!ram0_ce_n && !mwe_n) ram0_m[{ma_hi[1:0], ma_lo}] <= md;
        if (!ram1_ce_n && !mwe_n) ram1_m[{ma_hi[1:0], ma_lo}] <= md;
    end

    // Discrete 74LS374 octal output latch clocked by lat_we_n.
    reg [7:0] lat_q;
    always @(posedge clk) begin
        if (!rst_n)        lat_q <= 8'hff;
        else if (!lat_we_n) lat_q <= md;
    end
    assign pout = !lat_oe_n ? lat_q : 8'hff;

    ula_hf8_ctl ctl_ula (
        .clk(clk), .rst_n(rst_n),
        .ma_hi(ma_hi), .ma_lo(ma_lo), .md(md),
        .rom_ce_n(rom_ce_n), .ram0_ce_n(ram0_ce_n), .ram1_ce_n(ram1_ce_n), .mwe_n(mwe_n),
        .io_cs_n(io_cs_n), .io_wait_n(io_wait_n),
        .uop(uop), .t_zero(t_zero), .t_bit7(t_bit7)
    );

    ula_hf8_dp dp_ula (
        .clk(clk), .rst_n(rst_n),
        .ma_hi(ma_hi), .ma_lo(ma_lo), .md(md),
        .uop(uop), .t_zero(t_zero), .t_bit7(t_bit7),
        .d_up(d_up), .d_dn(d_dn), .r_up(r_up), .r_dn(r_dn),
        .stk_oe_n(stk_oe_n), .stk_rsel(stk_rsel)
    );

    ula_ring_io rio_ula (
        .clk(clk), .rst_n(rst_n),
        .rin_d(rin_d), .rin_last(rin_last), .rin_valid(rin_valid), .rin_ready(rin_ready),
        .rout_d(rout_d), .rout_last(rout_last), .rout_valid(rout_valid), .rout_ready(rout_ready),
        .md(md), .io_a(ma_lo[2:0]), .io_cs_n(io_cs_n), .mwe_n(mwe_n), .io_wait_n(io_wait_n),
        .lat_we_n(lat_we_n), .lat_oe_n(lat_oe_n),
        .strap(strap), .gpio(gpio)
    );
endmodule

// Four-station 2-bit parcel ring verification board populated with four
// identical 1979 ~950-gate ula_station8 boards running forth/periph8.fs.
module ula_station8_ring_board #(
    parameter ROM_INIT = ""
) (
    input  wire        clk,
    input  wire        rst,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output wire        rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    // Station 1 (strap 00): RS-232 UART pins
    input  wire        uart_rxd,
    output wire        uart_txd,
    output wire        uart_rts,

    // Station 2 (strap 01): 19-wire Shugart SA850 8-inch floppy cable
    input  wire        flp_rclk,
    input  wire        flp_rdata,
    output wire        flp_wdata,
    output wire [8:0]  flp_ctrl,
    input  wire        flp_trk00_n,
    input  wire        flp_index_n,
    input  wire        flp_ready_n,
    input  wire        flp_wprot_n,

    // Station 3 (strap 10): PS/2 keyboard + 5-wire quadrature mouse
    input  wire        ps2_clk,
    input  wire        ps2_data,
    input  wire        mx_a,
    input  wire        mx_b,
    input  wire        my_a,
    input  wire        my_b,
    input  wire        m_btn,

    // Station 4 (strap 11): unstrapped external connector (8-bit latch + 8-pin GPIO)
    input  wire [16:0] ext_drv,
    input  wire [16:0] ext_drv_en,
    output wire [16:0] ext_obs
);
    wire rst_n = !rst;

    wire [1:0] r12_d, r23_d, r34_d;
    wire       r12_l, r23_l, r34_l;
    wire       r12_v, r23_v, r34_v;
    wire       r12_r, r23_r, r34_r;

    wire [7:0] gp1, gp2, gp3, gp4;
    wire [7:0] po1, po2, po3, po4;

    // Station 1: strap 00 (UART)
    assign gp1[0]   = uart_rxd;
    assign gp1[7:3] = 5'b11111;
    assign uart_txd = gp1[1];
    assign uart_rts = gp1[2];

    // Station 2: strap 01 (19-wire Shugart SA850)
    assign gp2[0]   = flp_rclk;
    assign gp2[1]   = flp_rdata;
    assign flp_wdata = gp2[2];
    assign gp2[3]   = flp_trk00_n;
    assign gp2[4]   = flp_index_n;
    assign gp2[5]   = flp_ready_n;
    assign gp2[6]   = flp_wprot_n;
    assign flp_ctrl = {po2, gp2[7]};

    // Station 3: strap 10 (PS/2 Set-2 keyboard + 5-wire quadrature mouse)
    assign gp3[0]   = ps2_clk;
    assign gp3[1]   = ps2_data;
    assign gp3[2]   = mx_a;
    assign gp3[3]   = mx_b;
    assign gp3[4]   = my_a;
    assign gp3[5]   = my_b;
    assign gp3[6]   = m_btn;
    assign gp3[7]   = 1'b1;

    // Station 4: strap 11 (unstrapped external parallel + status bus)
    assign gp4[2:0] = 3'b111;
    assign gp4[7]   = 1'b1;
    genvar si;
    generate
        for (si = 0; si < 4; si = si + 1) begin : s4_in
            assign gp4[3 + si] = ext_drv_en[11 + si] ? ext_drv[11 + si] : 1'b1;
        end
    endgenerate
    assign ext_obs = {2'b11, gp4[6:3], po4, gp4[2:0]};

    ula_station8 #(.ROM_INIT(ROM_INIT)) st1 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(rin_d), .rin_last(rin_last), .rin_valid(rin_valid), .rin_ready(rin_ready),
        .rout_d(r12_d), .rout_last(r12_l), .rout_valid(r12_v), .rout_ready(r12_r),
        .strap(2'b00), .gpio(gp1), .pout(po1)
    );

    ula_station8 #(.ROM_INIT(ROM_INIT)) st2 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(r12_d), .rin_last(r12_l), .rin_valid(r12_v), .rin_ready(r12_r),
        .rout_d(r23_d), .rout_last(r23_l), .rout_valid(r23_v), .rout_ready(r23_r),
        .strap(2'b01), .gpio(gp2), .pout(po2)
    );

    ula_station8 #(.ROM_INIT(ROM_INIT)) st3 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(r23_d), .rin_last(r23_l), .rin_valid(r23_v), .rin_ready(r23_r),
        .rout_d(r34_d), .rout_last(r34_l), .rout_valid(r34_v), .rout_ready(r34_r),
        .strap(2'b10), .gpio(gp3), .pout(po3)
    );

    ula_station8 #(.ROM_INIT(ROM_INIT)) st4 (
        .clk(clk), .rst_n(rst_n),
        .rin_d(r34_d), .rin_last(r34_l), .rin_valid(r34_v), .rin_ready(r34_r),
        .rout_d(rout_d), .rout_last(rout_last), .rout_valid(rout_valid), .rout_ready(rout_ready),
        .strap(2'b11), .gpio(gp4), .pout(po4)
    );
endmodule

