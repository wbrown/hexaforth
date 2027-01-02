// ula_ctrl.v - 40-pin plastic DIP Workstation Control ULA (37 signal pins
// plus 1 NC, VCC and GND, zero internal RAM blocks, zero multipliers, zero
// transparent latches).
//
// Fits a <1,000-gate 1979 single-layer-metal 40-pin ULA (CDI HCS-1200 /
// Ferranti 5C class).  Sequences the bit-sliced CPU array (4, 8 or 16 copies
// of ula_slice4.v) across the shared multiplexed AD bus using direct-field
// 11-bit broadcast control words and DEV# I/O bus cycles.

module ula_ctrl (
    input  wire        clk,
    input  wire        rst_n,

    inout  wire [15:0] ad,
    input  wire        ale,
    input  wire        wait_n,
    output wire        dev_n,
    output wire        we_n,

    output wire [10:0] ctl,

    input  wire        z_all,
    input  wire        cmp_msb,
    input  wire        q0_in,
    output wire        flag_out
);
    localparam [3:0] S_BOOT0   = 4'd0,
                     S_BOOT1   = 4'd1,
                     S_BOOT2   = 4'd2,
                     S_RUN     = 4'd3,
                     S_SH_STEP = 4'd4,
                     S_MUL_STP = 4'd5,
                     S_IO_WR1  = 4'd6,
                     S_IO_BUSW = 4'd7,
                     S_PD_EX   = 4'd8,
                     S_POP2    = 4'd9,
                     S_STK     = 4'd10,
                     S_HALT    = 4'd11;

    (* fsm_encoding = "none" *) reg [3:0] state;
    reg        have_cur;
    reg        have_a;
    reg        have_op;

    reg [1:0]  w_strap;
    reg [15:0] ir;
    reg [5:0]  sh_cnt;
    reg        enter_sp_w;
    reg        is_d0;

    // -------------------------------------------------------- instruction decode
    wire        is_lit  = ir[15];
    wire        is_var  = is_lit && (ir[13:12] == 2'd3);
    wire        is_vf   = is_var && !ir[14];
    wire        is_vs   = is_var &&  ir[14];
    wire        is_slit = is_lit && (ir[13:12] == 2'd0);
    wire        is_llit = is_lit && (ir[13:12] != 2'd0) && !is_var;

    wire [15:0] vaddr16 = (w_strap == 2'd0) ? {4'b0010, ir[11:0]} :
                          (w_strap == 2'd1) ? {4'b0001, ir[11:0]} :
                                              {3'b000, ir[11], ~ir[11], ir[10:0]};

    wire [1:0]  op_type = ir[14:13];
    wire        is_ubr  = !is_lit && (op_type == 2'd0);
    wire        is_zbr  = !is_lit && (op_type == 2'd1);
    wire        is_call = !is_lit && (op_type == 2'd2);
    wire        is_alu  = !is_lit && (op_type == 2'd3);

    wire        ret     = ir[12];
    wire [1:0]  in_mux  = ir[11:10];
    wire [1:0]  out_mux = ir[9:8];
    wire [3:0]  alu_op  = ir[7:4];
    wire [1:0]  dfield  = ir[3:2];
    wire [1:0]  rfield  = ir[1:0];

    wire        need_a    = (is_alu && (in_mux == 2'd2)) || is_vf;
    wire        need_b    = (is_alu && (alu_op == 4'd14)) || is_llit;
    wire        is_shift  = is_alu && ((alu_op == 4'd12) || (alu_op == 4'd13));
    wire        is_mul    = is_alu && (alu_op == 4'd7);
    wire        is_io_rd  = is_alu && (alu_op == 4'd15);
    wire        is_io_wr  = is_alu && (out_mux == 2'd2);
    wire        is_alu_st = is_alu && (out_mux == 2'd3);
    wire        need_pop2 = is_alu && ((dfield == 2'd2) || (rfield == 2'd2));

    wire [1:0] eff_in_mux = (is_mul || is_shift) ? 2'd2 : in_mux;
    reg  [3:0] alu_op4;
    always @* begin
        case (alu_op)
            4'd0, 4'd7, 4'd12, 4'd13: alu_op4 = 4'd0;
            4'd1:                     alu_op4 = 4'd1;
            4'd2:                     alu_op4 = 4'd2;
            4'd3:                     alu_op4 = 4'd12;
            4'd4:                     alu_op4 = 4'd4;
            4'd5:                     alu_op4 = 4'd5;
            4'd6:                     alu_op4 = 4'd6;
            4'd8:                     alu_op4 = 4'd7;
            4'd9:                     alu_op4 = 4'd8;
            4'd10:                    alu_op4 = 4'd9;
            4'd11:                    alu_op4 = 4'd10;
            default:                  alu_op4 = 4'd3;
        endcase
    end

    wire can_fast_alu = is_alu && (out_mux == 2'd0) &&
                        (rfield == (ret ? 2'd3 : 2'd0));

    // Flat S_RUN stage decode.
    wire in_run      = (state == S_RUN);
    wire is_halt_ins = in_run && have_cur && (ir == 16'd0);
    wire r_act       = in_run && have_cur && (ir != 16'd0);

    wire want_a      = need_a && !have_a;
    wire want_op     = (need_b || is_shift || is_mul || is_io_rd) && !have_op;
    wire r_rdy       = r_act && !want_a && !want_op;

    wire stg_fetch0  = in_run && !have_cur;
    wire stg_mem_a   = r_act && want_a;
    wire stg_llit_b  = r_act && !want_a && !have_op && is_llit;
    wire stg_mem_b   = r_act && !want_a && !have_op && !is_llit && need_b;
    wire stg_sh      = r_act && !want_a && !have_op && is_shift;
    wire stg_mul     = r_act && !want_a && !have_op && is_mul;
    wire stg_ird     = r_act && !want_a && !have_op && is_io_rd;
    wire stg_iwr     = r_rdy && is_io_wr;
    wire stg_eval_b  = r_rdy && is_alu && !is_io_wr && !can_fast_alu;

    wire run_vs      = in_run && have_cur && is_vs;
    wire pd_st       = (state == S_PD_EX) && is_alu_st;
    wire do_mem_we   = run_vs || pd_st;

    wire act_latch_a  = stg_mem_a && wait_n;
    wire act_latch_b  = (stg_llit_b || stg_mem_b || stg_ird) && wait_n;
    wire act_load_sh  = stg_sh    && wait_n;
    wire act_load_mul = stg_mul;
    wire act_io_wr    = stg_iwr   && wait_n;

    wire io_wr_ext    = (state == S_IO_BUSW);
    wire do_ext_io    = stg_ird || io_wr_ext;
    wire do_ext_io_we = io_wr_ext;

    wire run_fast_1   = r_rdy && (is_slit || is_llit || is_vf || can_fast_alu);
    wire run_br_c     = r_rdy && (is_ubr || is_zbr || is_call);
    wire run_fast_ex  = run_fast_1 || run_br_c;
    wire run_vs_ex    = r_rdy && is_vs && wait_n;
    wire pd_ex_fire   = (state == S_PD_EX) && (!is_alu_st || wait_n);
    wire act_exec     = run_fast_ex || run_vs_ex || pd_ex_fire;

    wire do_fetch_ins = wait_n && (
                        stg_fetch0 ||
                        (run_fast_ex && !(is_alu && need_pop2)) ||
                        (pd_ex_fire && !is_alu_st && !need_pop2 && !enter_sp_w) ||
                        ((state == S_POP2) && !enter_sp_w));

    wire [1:0] fast_dd  = is_lit ? ((is_vf || !ir[14]) ? 2'd1 : 2'd0) : dfield;
    wire       fast_ret = !is_lit && ret;
    wire [3:0] fast_op4 = is_slit ? (ir[14] ? 4'd13 : 4'd11) :
                          is_llit ? (ir[14] ? 4'd14 : 4'd3)  :
                          is_vf   ? 4'd0                     : alu_op4;
    wire [1:0] fast_in  = is_vf ? 2'd2 : (is_lit ? 2'd1 : eff_in_mux);

    reg [10:0] data_ctl;
    always @* begin
        data_ctl = 11'h010;
        case (state)
            S_BOOT1: data_ctl = 11'h01c;
            S_BOOT2: data_ctl = 11'h01d;

            S_RUN: begin
                if (stg_fetch0 && wait_n) data_ctl = 11'h014;
                else if (act_latch_a)     data_ctl = 11'h015;
                else if (act_latch_b)     data_ctl = 11'h017;
                else if (act_load_sh)     data_ctl = {9'h008, in_mux};
                else if (act_load_mul)    data_ctl = {9'h00a, in_mux};
                else if (act_io_wr)       data_ctl = {9'h00c, 1'b0, (alu_op != 4'd1)};
                else if (run_vs_ex)       data_ctl = 11'h019;
                else if (stg_eval_b)      data_ctl = {5'b01000, alu_op4, eff_in_mux};
                else if (run_br_c)        data_ctl = {4'h0, 1'b1, op_type, wait_n, ir[12], 2'b01};
                else if (run_fast_1)      data_ctl = {1'b1, do_fetch_ins, fast_dd, fast_ret, fast_op4, fast_in};
            end

            S_SH_STEP: data_ctl = (alu_op == 4'd12) ? 11'h03a : 11'h03e;
            S_MUL_STP: data_ctl = q0_in ? 11'h02e : 11'h02c;
            S_IO_WR1:  data_ctl = {5'b01000, alu_op4, eff_in_mux};
            S_IO_BUSW: if (wait_n) data_ctl = 11'h036;

            S_PD_EX:   if (pd_ex_fire)
                           data_ctl = {3'b001, do_fetch_ins, ret, out_mux, dfield, rfield};

            S_POP2:    data_ctl = {7'h07, do_fetch_ins,
                                   ((rfield == 2'd2) && (out_mux != 2'd1)),
                                   (rfield == 2'd2), (dfield == 2'd2)};

            S_STK: begin
                if (sh_cnt[2])      data_ctl = is_d0 ? 11'h324 : 11'h321;
                else if (sh_cnt[1]) data_ctl = sh_cnt[0] ? (wait_n ? (is_d0 ? 11'h034 : 11'h035) : 11'h010)
                                                         : (is_d0 ? 11'h01a : 11'h01b);
                else                data_ctl = is_d0 ? 11'h32c : 11'h323;
            end

            S_HALT:  data_ctl = 11'h01f;
            default: ;
        endcase
    end

    // Separate flat ALE decode (during DEV# cycles slices drive port address).
    wire is_vaddr_cyc = run_vs || (stg_mem_a && is_vf);
    wire is_br_fetch  = do_fetch_ins && have_cur && in_run &&
                        (is_ubr || is_zbr || is_call);
    wire is_ret_fetch = do_fetch_ins && have_cur &&
                        (in_run || (state == S_PD_EX)) && is_alu && ret;

    reg [3:0] ale_lo4;
    always @* begin
        if (do_mem_we)         ale_lo4 = run_vs ? 4'hc : 4'h9;
        else if (stg_ird)      ale_lo4 = {2'b10, in_mux};   // slices drive port in_val
        else if (io_wr_ext)    ale_lo4 = 4'h9;              // slices drive port T (= t1)
        else if (stg_mem_a)    ale_lo4 = is_vf ? 4'hc : 4'h9;
        else if (stg_mem_b)    ale_lo4 = {2'b10, in_mux};
        else if (do_fetch_ins) ale_lo4 = (!have_cur || (state == S_POP2)) ? 4'h2 :
                                         is_ret_fetch ? 4'h3 :
                                         (is_br_fetch && ir[12]) ? 4'h5 : 4'h1;
        else                   ale_lo4 = (state == S_BOOT0) ? 4'h0 : 4'hd;
    end

    assign ctl = ale ? (wait_n ? {7'd0, ale_lo4} : 11'h000) : data_ctl;

    // Minimal AD[15:0] driver (only vaddr16, llit_lo16, boot 00fd/00fe, and int tag).
    wire [7:0]  tag_lo8     = (state == S_BOOT1) ? 8'hfd :
                              (state == S_BOOT2) ? 8'hfe :
                              stg_llit_b         ? {6'b000100, ir[13:12]} : 8'h00;
    wire        is_boot12   = (state == S_BOOT1) || (state == S_BOOT2);
    wire        ale_drv_v   = ale && wait_n && is_vaddr_cyc;
    wire        ale_drv_tag = ale && wait_n && (ale_lo4 == 4'hd);
    wire        dat_drv_ll  = !ale && act_latch_b && stg_llit_b;
    wire        dat_drv_bt  = !ale && is_boot12;
    wire [15:0] llit_lo16   = (ir[13:12] == 2'd1) ? {ir[3:0], 12'd0} : 16'd0;

    wire ctrl_ad_oe = ale_drv_v || ale_drv_tag || dat_drv_ll || dat_drv_bt;
    wire [15:0] ctrl_ad_val = ale_drv_v  ? vaddr16   :
                              dat_drv_ll ? llit_lo16 :
                              {(is_boot12 ? 8'h00 : 8'hff), tag_lo8};

    assign ad = (rst_n && ctrl_ad_oe) ? ctrl_ad_val : 16'bz;

    wire vid_ale = ale && !wait_n;
    assign dev_n = vid_ale ? 1'b1 : !do_ext_io;
    assign we_n  = vid_ale ? 1'b1 : !(do_mem_we || do_ext_io_we);

    assign flag_out = (ale && wait_n) ? (is_br_fetch && (!is_zbr || z_all)) :
                      (in_run && is_zbr) ? z_all :
                      (is_alu && (alu_op == 4'd9)) ? z_all : cmp_msb;

    wire stk_hold = (sh_cnt[2:0] == 3'd3) && !wait_n;

    // -------------------------------------------------------- sequential logic
    always @(posedge clk) begin
        if (!rst_n) begin
            state      <= S_BOOT0;
            have_cur   <= 1'b0;
            have_a     <= 1'b0;
            have_op    <= 1'b0;
            enter_sp_w <= 1'b0;
        end else begin
            if (act_io_wr)
                enter_sp_w <= z_all && (ad[15:1] == 15'h0068);
            else if (state == S_STK)
                enter_sp_w <= 1'b0;
            if (act_exec) begin
                have_a  <= 1'b0;
                have_op <= 1'b0;
            end else begin
                if (act_latch_a) have_a <= 1'b1;
                if (act_latch_b ||
                    (act_load_sh && (ad[5:0] == 6'd0)) ||
                    ((state == S_SH_STEP) && ((sh_cnt == 6'd1) || z_all)) ||
                    ((state == S_MUL_STP) && z_all))
                    have_op <= 1'b1;
            end

            if (do_fetch_ins)
                have_cur <= 1'b1;
            else if ((act_exec && !(is_alu && need_pop2)) || (state == S_POP2))
                have_cur <= 1'b0;

            case (state)
                S_BOOT0: state <= S_BOOT1;
                S_BOOT1: state <= S_BOOT2;
                S_BOOT2: state <= S_RUN;

                S_RUN: begin
                    if (is_halt_ins)                           state <= S_HALT;
                    else if (act_load_sh && (ad[5:0] != 6'd0)) state <= S_SH_STEP;
                    else if (act_load_mul)                     state <= S_MUL_STP;
                    else if (act_io_wr)                        state <= S_IO_WR1;
                    else if (stg_eval_b)                       state <= S_PD_EX;
                    else if (act_exec && is_alu && need_pop2)  state <= S_POP2;
                end

                S_SH_STEP: if ((sh_cnt == 6'd1) || z_all) state <= S_RUN;
                S_MUL_STP: if (z_all)                     state <= S_RUN;

                S_IO_WR1:  state <= enter_sp_w ? S_PD_EX : S_IO_BUSW;
                S_IO_BUSW: if (wait_n) state <= S_PD_EX;

                S_PD_EX: begin
                    if (pd_ex_fire) begin
                        if (need_pop2)       state <= S_POP2;
                        else if (enter_sp_w) state <= S_STK;
                        else                 state <= S_RUN;
                    end
                end

                S_POP2: state <= enter_sp_w ? S_STK : S_RUN;

                S_STK: if (!sh_cnt[2] && !sh_cnt[1] && (sh_cnt[0] == !is_d0)) state <= S_RUN;
                default: ;
            endcase
        end
    end

    always @(posedge clk) begin
        if (state == S_BOOT0) w_strap <= ad[15:14];
        if (do_fetch_ins)     ir      <= ad;

        if (act_io_wr) is_d0 <= !ad[0];

        if (act_load_sh)
            sh_cnt <= ad[5:0];
        else if (((state == S_PD_EX) && !need_pop2) || (state == S_POP2))
            sh_cnt <= is_d0 ? 6'd5 : 6'd4;
        else if ((state == S_SH_STEP) || ((state == S_STK) && !stk_hold))
            sh_cnt <= sh_cnt - 6'd1;
    end
endmodule
