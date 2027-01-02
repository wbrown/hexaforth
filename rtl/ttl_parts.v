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

// Decodes stack SRAM WE# and 74LS193 counter strobes directly from ctl[10:0]
// so ula_ctrl needs zero separate stack-counter package pins.
module ttl_stack_dec (
    input  wire        clk,
    input  wire        rst_n,
    input  wire [10:0] ctl,

    output reg         ds_we_n,
    output reg         ds_up,
    output reg         ds_dn,
    output reg         ds_load_n,

    output reg         rs_we_n,
    output reg         rs_up,
    output reg         rs_dn,
    output reg         rs_load_n
);
    localparam KEEP = 3'd0,
               PUSH = 3'd1,
               POP1 = 3'd2,
               POP2_PRE  = 3'd3,
               POP2_EXEC = 3'd4,
               LOAD_PTR  = 3'd5,
               FLUSH_BUF = 3'd6,
               IDLE_HOLD = 3'd7;

    reg d_pend /* verilator public_flat_rd */;
    reg r_pend /* verilator public_flat_rd */;

    reg [2:0] dop, rop;

    always @* begin
        dop = IDLE_HOLD;
        rop = IDLE_HOLD;

        if (ctl[10:9] != 2'b00) begin
            // Fast 1-cycle ALU execution: route16 in ctl[3:0].
            rop = KEEP;
            case (ctl[3:0])
                4'd0:  begin dop = KEEP; rop = KEEP; end
                4'd1:  begin dop = PUSH; rop = KEEP; end
                4'd2:  begin dop = POP1; rop = KEEP; end
                4'd3:  begin dop = PUSH; rop = POP1; end
                4'd4:  begin dop = KEEP; rop = POP1; end
                4'd5:  begin dop = PUSH; rop = POP1; end
                4'd6:  begin dop = POP1; rop = POP1; end
                4'd7:  begin dop = POP1; rop = PUSH; end
                4'd8:  begin dop = KEEP; rop = PUSH; end
                4'd9:  begin dop = KEEP; rop = KEEP; end
                4'd10: begin dop = POP1; rop = KEEP; end
                4'd11: begin dop = KEEP; rop = KEEP; end
                4'd12: begin dop = POP1; rop = POP1; end
                4'd13: begin dop = POP1; rop = POP1; end
                4'd14: begin dop = KEEP; rop = POP1; end
                4'd15: begin dop = KEEP; rop = PUSH; end
            endcase
        end else if (ctl[10:7] == 4'h2) begin
            // CTL_PD_EXEC: dd = ctl[3:2], rr = ctl[1:0].
            case (ctl[3:2])
                2'd0: dop = KEEP;
                2'd1: dop = PUSH;
                2'd2: dop = POP2_EXEC;
                2'd3: dop = POP1;
            endcase
            case (ctl[1:0])
                2'd0: rop = KEEP;
                2'd1: rop = PUSH;
                2'd2: rop = POP2_EXEC;
                2'd3: rop = POP1;
            endcase
        end else if (ctl[10:7] == 4'h0) begin
            case (ctl[6:0])
                7'h11: begin dop = FLUSH_BUF; rop = FLUSH_BUF; end
                7'h18: begin dop = IDLE_HOLD; rop = IDLE_HOLD; end
                7'h19: begin dop = POP2_PRE;  rop = IDLE_HOLD; end
                7'h1a: begin dop = IDLE_HOLD; rop = POP2_PRE;  end
                7'h1b: begin dop = POP2_PRE;  rop = POP2_PRE;  end
                7'h1c: begin dop = LOAD_PTR;  rop = IDLE_HOLD; end
                7'h1d: begin dop = IDLE_HOLD; rop = LOAD_PTR;  end

                7'h40, 7'h41: begin dop = PUSH; rop = KEEP; end // LIT_PUSH
                7'h42, 7'h43: begin dop = KEEP; rop = KEEP; end // LIT_ADD
                7'h44, 7'h45: begin dop = POP1; rop = KEEP; end // VAR_ST
                7'h46, 7'h47: begin dop = PUSH; rop = KEEP; end // VAR_LD
                7'h48, 7'h49: begin dop = PUSH; rop = KEEP; end // LLIT_PUSH
                7'h4a, 7'h4b: begin dop = KEEP; rop = KEEP; end // LLIT_ADD
                7'h50, 7'h51, 7'h52, 7'h53: begin dop = KEEP; rop = KEEP; end // UBR
                7'h54, 7'h55, 7'h56, 7'h57: begin dop = POP1; rop = KEEP; end // ZBR
                7'h58, 7'h59, 7'h5a, 7'h5b: begin dop = KEEP; rop = PUSH; end // CALL

                7'h60: begin dop = PUSH;      rop = IDLE_HOLD; end // SP_PUSH
                7'h61: begin dop = POP1;      rop = IDLE_HOLD; end // SP_POP
                7'h62: begin dop = IDLE_HOLD; rop = PUSH;      end // RSP_PUSH
                7'h63: begin dop = IDLE_HOLD; rop = POP1;      end // RSP_POP
                default: ;
            endcase
        end

        ds_we_n   = 1'b1;
        ds_up     = 1'b0;
        ds_dn     = 1'b0;
        ds_load_n = 1'b1;
        case (dop)
            KEEP, FLUSH_BUF: if (d_pend) ds_we_n = 1'b0;
            PUSH:            begin if (d_pend) ds_we_n = 1'b0; ds_up = 1'b1; end
            POP1, POP2_PRE, POP2_EXEC: ds_dn = 1'b1;
            LOAD_PTR:        begin if (d_pend) ds_we_n = 1'b0; ds_load_n = 1'b0; end
            default: ;
        endcase

        rs_we_n   = 1'b1;
        rs_up     = 1'b0;
        rs_dn     = 1'b0;
        rs_load_n = 1'b1;
        case (rop)
            KEEP, FLUSH_BUF: if (r_pend) rs_we_n = 1'b0;
            PUSH:            begin if (r_pend) rs_we_n = 1'b0; rs_up = 1'b1; end
            POP1, POP2_PRE, POP2_EXEC: rs_dn = 1'b1;
            LOAD_PTR:        begin if (r_pend) rs_we_n = 1'b0; rs_load_n = 1'b0; end
            default: ;
        endcase
    end

    always @(posedge clk) begin
        if (!rst_n) begin
            d_pend <= 1'b0;
            r_pend <= 1'b0;
        end else begin
            case (dop)
                PUSH: d_pend <= 1'b1;
                KEEP, FLUSH_BUF, POP1, POP2_PRE, POP2_EXEC, LOAD_PTR: d_pend <= 1'b0;
                default: ;
            endcase
            case (rop)
                PUSH: r_pend <= 1'b1;
                KEEP, FLUSH_BUF, POP1, POP2_PRE, POP2_EXEC, LOAD_PTR: r_pend <= 1'b0;
                default: ;
            endcase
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
    input  wire         rx_avail,
    output wire         dev_n,
    output wire         we_n,
    output wire [10:0]  ctl_out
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
    wire is_fast_sub = (ctl[10:7] == 4'hc) || (ctl[10:7] == 4'hd) || (ctl[10:7] == 4'he);
    reg [3:0] pd_op_mirror;
    always @(posedge sys_clk) begin
        if (!rst_n) pd_op_mirror <= 4'd0;
        else if (ctl[10:7] == 4'h1) pd_op_mirror <= ctl[5:2];
    end
    wire is_pd_phase = (ctl[10:7] == 4'h2) || (ctl == 11'h036) || (ctl == 11'h037);
    wire is_pd_sub   = is_pd_phase && ((pd_op_mirror == 4'd8) || (pd_op_mirror == 4'd9) || (pd_op_mirror == 4'd10));

    assign c_chain[0]   = is_fast_sub || is_pd_sub;
    assign p_chain[0]   = 1'b1;
    assign z_chain[NS]  = 1'b1;
    assign shl_chain[0] = 1'b0;
    assign shr_chain[NS] = 1'b0;

    wire ds_we_n, ds_up, ds_dn, ds_load_n;
    wire rs_we_n, rs_up, rs_dn, rs_load_n;

    ttl_stack_dec sdec (
        .clk(sys_clk),
        .rst_n(rst_n),
        .ctl(ctl),
        .ds_we_n(ds_we_n), .ds_up(ds_up), .ds_dn(ds_dn), .ds_load_n(ds_load_n),
        .rs_we_n(rs_we_n), .rs_up(rs_up), .rs_dn(rs_dn), .rs_load_n(rs_load_n)
    );

    // Four discrete 74LS193 4-bit up/down counters (two per stack -> 8-bit da, ra).
    wire [7:0] da, ra;
    wire       da_co0_n, da_bo0_n, da_co1_n, da_bo1_n;
    wire       ra_co0_n, ra_bo0_n, ra_co1_n, ra_bo1_n;

    ttl_74ls193 da_lo (
        .clk(sys_clk), .clr(1'b0), .load_n(ds_load_n),
        .up(ds_up), .down(ds_dn), .d(ad[3:0]),
        .q(da[3:0]), .co_n(da_co0_n), .bo_n(da_bo0_n)
    );
    ttl_74ls193 da_hi (
        .clk(sys_clk), .clr(1'b0), .load_n(ds_load_n),
        .up(!da_co0_n), .down(!da_bo0_n), .d(ad[7:4]),
        .q(da[7:4]), .co_n(da_co1_n), .bo_n(da_bo1_n)
    );

    ttl_74ls193 ra_lo (
        .clk(sys_clk), .clr(1'b0), .load_n(rs_load_n),
        .up(rs_up), .down(rs_dn), .d(ad[3:0]),
        .q(ra[3:0]), .co_n(ra_co0_n), .bo_n(ra_bo0_n)
    );
    ttl_74ls193 ra_hi (
        .clk(sys_clk), .clr(1'b0), .load_n(rs_load_n),
        .up(!ra_co0_n), .down(!ra_bo0_n), .d(ad[7:4]),
        .q(ra[7:4]), .co_n(ra_co1_n), .bo_n(ra_bo1_n)
    );

    // One 40-pin Workstation Control ULA.
    ula_ctrl ctrl_ula (
        .clk(sys_clk),
        .rst_n(rst_n),
        .ad(ad[15:0]),
        .ale(ale),
        .wait_n(wait_n),
        .rx_avail(rx_avail),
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
                ((ctl[10:9] != 2'b00) && ctl[4]) ||
                ((ctl[10:7] == 4'h2) && ctl[6]) ||
                ((ctl >= 11'h040) && (ctl <= 11'h05b) && ctl[0]);

            always @(posedge dot_clk) begin
                if (!rst_n) begin
                    int_lat <= 1'b0;
                    int_tag <= 16'd0;
                end else if (ale && wait_n) begin
                    int_lat <= (ctl == 11'h00d) || (ctl == 11'h00c) || (ctl == 11'h000);
                    int_tag <= ad[15:0];
                end
            end

            always @(posedge sys_clk) begin
                if (!rst_n) ext_ir <= 16'd0;
                else if (ctl_fetches_ins) ext_ir <= ad[15:0];
            end

            wire is_llit_cyc = !ale && (ctl == 11'h017) && int_lat && (int_tag[15:4] == 12'hff1);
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

            assign ad[W-1:16] = (is_vaddr_ale || is_int_ale) ? {(W-16){1'b0}} :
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
            ins_lat   <= (ctl >= 11'h001) && (ctl <= 11'h004);
        end
    end

    wire io_rx_sel = !dev_lat_n &&  we_lat_n && (ma_q[15:0] == 16'hffe0);
    wire io_tx_sel = !dev_lat_n && !we_lat_n && (ma_q[15:0] == 16'hfff1);
    wire io_other_rd = !dev_lat_n && we_lat_n && (ma_q[15:0] != 16'hffe0);
    wire wait_n = rst ? 1'b1 :
                  io_rx_sel ? rx_valid :
                  io_tx_sel ? tx_ready : 1'b1;

    wire ram_oe   = !rst && !boot0_active && !ale && dev_lat_n &&  we_lat_n && !int_lat;
    wire ram_we   = !rst && !boot0_active && !ale && dev_lat_n && !we_lat_n;
    wire msecs_oe = !rst && !boot0_active && !ale && dev_lat_n &&  we_lat_n &&  int_lat && (ma_q[15:0] == 16'hffe2);
    wire io_rd_oe = !rst && !boot0_active && !ale && (io_rx_sel || io_other_rd);

    assign mem_addr  = ins_lat ? (ma_q >> ISB) : ma_q;
    assign mem_slot  = ins_lat ? (ma_q[1:0] & SLOTS) : 2'd0;
    assign mem_re    = ram_oe;
    assign mem_we    = ram_we && sys_tick;
    assign mem_wdata = ad;

    wire [W-1:0] io_rd_word = io_rx_sel ? {{(W-8){1'b0}}, rx_data} : {W{1'b0}};
    assign ad = ram_oe   ? mem_rdata :
                msecs_oe ? msecs :
                io_rd_oe ? io_rd_word : {W{1'bz}};

    assign tx_valid = !rst && !ale && io_tx_sel && tx_ready && sys_tick;
    assign tx_data  = ad[7:0];
    assign rx_ready = !rst && !ale && io_rx_sel && rx_valid && sys_tick;

    ula_cpu_bus #(.W(W)) cpu_bus (
        .dot_clk(dot_clk),
        .sys_clk(sys_clk),
        .rst_n(rst_n),
        .ad(ad),
        .ale(ale),
        .wait_n(wait_n),
        .rx_avail(rx_valid),
        .dev_n(dev_n),
        .we_n(we_n),
        .ctl_out(ctl)
    );

    wire is_exec_ctl =
        (ctl[10:9] != 2'b00) ||
        (ctl[10:7] == 4'h2) ||
        ((ctl >= 11'h040) && (ctl <= 11'h05b));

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

