// ula_slice4.v - 40-pin plastic DIP 4-bit Datapath Slice ULA (38 signal pins
// plus VCC and GND, zero internal RAM blocks, zero multipliers, zero latches).
//
// Four identical copies build a 16-bit Hexaforth CPU, eight build a 32-bit
// CPU, and sixteen build a 64-bit CPU.  Each slice holds 4 bits of T, N, s3,
// dwbuf, R, r2, rwbuf, pc, fpc, a_val, b_val, ioa, waddr, wdata, ir_nib, acc
// and mq, plus a 4-bit adder, bitwise logic, ripple carry/PC/zero chains,
// 1-bit left/right shift chains, and two dedicated 4-bit ports to external
// 2148 1Kx4 stack SRAMs.
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//    4  ad[3:0]                        multiplexed main memory / literal / IO bus
//    4  ds[3:0]                        external 2148 data-stack SRAM nibble
//    4  rs[3:0]                        external 2148 return-stack SRAM nibble
//   11  ctl[10:0]                      broadcast control bus from ula_ctrl
//    2  cin, cout                      adder ripple carry chain
//    2  pcin, pcout                    fetch-PC +1 ripple carry chain
//    2  zin, zout                      ripple zero-detect chain (MSB -> LSB)
//    4  sh_lin, sh_lout, sh_rin, sh_rout  1-bit left/right shift & multiply chains
//    1  cmp_out                        signed/unsigned comparison flag from MSB slice
//    1  flag_in                        boolean flag broadcast from ula_ctrl
//    1  low12                          strap: 1 on slices 0..2 (bits 0..11), 0 above
//    2  clk, rst_n

module ula_slice4 (
    input  wire        clk,
    input  wire        rst_n,
    input  wire        low12,

    inout  wire [3:0]  ad,
    inout  wire [3:0]  ds,
    inout  wire [3:0]  rs,

    input  wire [10:0] ctl,

    input  wire        cin,
    output wire        cout,
    input  wire        pcin,
    output wire        pcout,
    input  wire        zin,
    output wire        zout,

    input  wire        sh_lin,
    output wire        sh_lout,
    input  wire        sh_rin,
    output wire        sh_rout,

    output wire        cmp_out,
    input  wire        flag_in
);
    // -------------------------------------------------------- 4-bit registers
    reg [3:0] T     /* verilator public_flat_rd */;
    reg [3:0] N     /* verilator public_flat_rd */;
    reg [3:0] s3    /* verilator public_flat_rd */;
    reg [3:0] dwbuf /* verilator public_flat_rd */;
    reg [3:0] d_pop_q;
    reg       d_pend;

    reg [3:0] R     /* verilator public_flat_rd */;
    reg [3:0] r2    /* verilator public_flat_rd */;
    reg [3:0] rwbuf /* verilator public_flat_rd */;
    reg [3:0] r_pop_q;
    reg       r_pend;

    reg [3:0] pc;
    reg [3:0] fpc;
    reg [3:0] ir_nib;
    reg [3:0] a_val;
    reg [3:0] b_val;
    reg [3:0] ioa;
    reg [3:0] waddr;
    reg [3:0] wdata;
    reg       we_local;

    reg [3:0] acc;
    reg [3:0] mq;
    reg       mul_mode;
    reg [6:0] pd;

    // -------------------------------------------------------- control decode
    wire is_fast_alu = (ctl[10:9] != 2'b00);
    wire is_pd_load  = (ctl[10:7] == 4'h1);
    wire is_pd_exec  = (ctl[10:7] == 4'h2);
    wire is_page0    = (ctl[10:7] == 4'h0);
    wire is_ale_code = is_page0 && (ctl[6:4] == 3'd0);

    wire is_pd_use   = is_pd_exec || (ctl == 11'h036) || (ctl == 11'h037);

    wire [1:0] act_in_mux = is_fast_alu ? ctl[6:5] :
                            is_pd_use   ? pd[1:0]  : ctl[1:0];

    wire [3:0] act_op4    = is_fast_alu ? (ctl[10:7] - 4'd4) : pd[5:2];

    wire [3:0] in_val = (act_in_mux == 2'd0) ? N :
                        (act_in_mux == 2'd1) ? T :
                        (act_in_mux == 2'd2) ? a_val : R;

    // -------------------------------------------------------- 4-bit adder
    wire is_lit_add  = (ctl == 11'h042) || (ctl == 11'h043);
    wire is_llit_add = (ctl == 11'h04a) || (ctl == 11'h04b);
    wire is_mul_add  = (ctl == 11'h02d);

    wire is_sub_op = (is_fast_alu || is_pd_use) &&
                     ((act_op4 == 4'd8) || (act_op4 == 4'd9) || (act_op4 == 4'd10));

    wire [3:0] add_a = (is_lit_add || is_llit_add) ? T :
                       is_mul_add                  ? acc : N;
    wire [3:0] add_b = is_lit_add  ? (low12 ? ir_nib : 4'd0) :
                       is_llit_add ? b_val :
                       is_mul_add  ? b_val :
                       is_sub_op   ? ~in_val : in_val;

    wire [4:0] sum = {1'b0, add_a} + {1'b0, add_b} + {4'd0, cin};
    assign cout = sum[4];

    wire ult = !sum[4];
    wire slt = (N[3] ^ in_val[3]) ? N[3] : ult;
    assign cmp_out = (act_op4 == 4'd9) ? slt : ult;

    // -------------------------------------------------------- ALU output mux
    reg [3:0] alu_out;
    always @* begin
        case (act_op4)
            4'd0, 4'd1, 4'd2: alu_out = in_val;
            4'd3:             alu_out = sum[3:0];
            4'd4:             alu_out = in_val & N;
            4'd5:             alu_out = in_val | N;
            4'd6:             alu_out = in_val ^ N;
            4'd7:             alu_out = ~in_val;
            4'd8, 4'd9, 4'd10, 4'd14: alu_out = {4{flag_in}};
            4'd11:            alu_out = acc;
            4'd12:            alu_out = b_val;
            4'd13:            alu_out = low12 ? b_val : 4'd0;
            default:          alu_out = in_val;
        endcase
    end

    wire c_swap = (act_op4 == 4'd1);
    wire c_t2n  = (act_op4 == 4'd1) || (act_op4 == 4'd2);
    wire [3:0] t1 = c_swap ? N : T;
    wire [3:0] n1 = c_t2n  ? T : N;

    // -------------------------------------------------------- shift & zero chains
    wire is_mul_step = (ctl == 11'h02c) || (ctl == 11'h02d);
    assign sh_lout = mul_mode ? b_val[3] : acc[3];
    assign sh_rout = mul_mode ? mq[0]    : acc[0];

    reg [3:0] z_nib;
    always @* begin
        if ((ctl == 11'h002) || (ctl == 11'h003) ||
            ((ctl >= 11'h054) && (ctl <= 11'h057))) begin
            z_nib = T;
        end else if ((ctl == 11'h024) || (ctl == 11'h025)) begin
            z_nib = acc;
        end else if (is_mul_step) begin
            z_nib = mq;
        end else if ((ctl >= 11'h030) && (ctl <= 11'h033)) begin
            z_nib = low12 ? 4'd0 : in_val;
        end else if ((ctl == 11'h034) || (ctl == 11'h035)) begin
            z_nib = low12 ? 4'd0 : (ctl[0] ? N : T);
        end else begin
            z_nib = N ^ in_val;
        end
    end
    assign zout = zin && (z_nib == 4'd0);

    // -------------------------------------------------------- route16 & PC decode
    reg       f_ret;
    reg [1:0] f_om, f_dd, f_rr;
    always @* begin
        f_ret = 1'b0;  f_om = 2'd0;  f_dd = 2'd0;  f_rr = 2'd0;
        case (ctl[3:0])
            4'd0:  begin f_om = 2'd0; f_dd = 2'd0; f_rr = 2'd0; end
            4'd1:  begin f_om = 2'd0; f_dd = 2'd1; f_rr = 2'd0; end
            4'd2:  begin f_om = 2'd0; f_dd = 2'd3; f_rr = 2'd0; end
            4'd3:  begin f_om = 2'd0; f_dd = 2'd1; f_rr = 2'd3; end
            4'd4:  begin f_om = 2'd0; f_dd = 2'd0; f_rr = 2'd3; f_ret = 1'b1; end
            4'd5:  begin f_om = 2'd0; f_dd = 2'd1; f_rr = 2'd3; f_ret = 1'b1; end
            4'd6:  begin f_om = 2'd0; f_dd = 2'd3; f_rr = 2'd3; f_ret = 1'b1; end
            4'd7:  begin f_om = 2'd1; f_dd = 2'd3; f_rr = 2'd1; end
            4'd8:  begin f_om = 2'd1; f_dd = 2'd0; f_rr = 2'd1; end
            4'd9:  begin f_om = 2'd1; f_dd = 2'd0; f_rr = 2'd0; end
            4'd10: begin f_om = 2'd3; f_dd = 2'd3; f_rr = 2'd0; end
            4'd11: begin f_om = 2'd3; f_dd = 2'd0; f_rr = 2'd0; end
            4'd12: begin f_om = 2'd3; f_dd = 2'd3; f_rr = 2'd3; f_ret = 1'b1; end
            4'd13: begin f_om = 2'd0; f_dd = 2'd3; f_rr = 2'd3; end
            4'd14: begin f_om = 2'd0; f_dd = 2'd0; f_rr = 2'd3; end
            4'd15: begin f_om = 2'd0; f_dd = 2'd0; f_rr = 2'd1; end
        endcase
    end

    wire       alu_exec = is_fast_alu || is_pd_exec;
    wire       e_ret    = is_fast_alu ? f_ret    : pd[6];
    wire [1:0] e_om     = is_fast_alu ? f_om     : ctl[5:4];
    wire [1:0] e_dd     = is_fast_alu ? f_dd     : ctl[3:2];
    wire [1:0] e_rr     = is_fast_alu ? f_rr     : ctl[1:0];
    wire       e_issue  = is_fast_alu ? ctl[4]   : ctl[6];

    wire [3:0] top_ds = d_pend ? dwbuf : ds;
    wire [3:0] top_rs = r_pend ? rwbuf : rs;

    reg [3:0] alu_t_next, alu_n_next, alu_r_next;
    always @* begin
        case (e_dd)
            2'd1: begin
                alu_n_next = c_swap ? N : T;
                alu_t_next = c_swap ? N : T;
            end
            2'd3: begin
                alu_t_next = c_t2n ? T : N;
                alu_n_next = s3;
            end
            2'd2: begin
                alu_t_next = s3;
                alu_n_next = d_pop_q;
            end
            default: begin
                alu_t_next = c_swap ? N : T;
                alu_n_next = c_t2n  ? T : N;
            end
        endcase
        if (e_om == 2'd0) alu_t_next = alu_out;

        case (e_rr)
            2'd3:    alu_r_next = r2;
            2'd2:    alu_r_next = r_pop_q;
            default: alu_r_next = R;
        endcase
        if (e_om == 2'd1) alu_r_next = alu_out;
    end

    wire [3:0] br_tgt_p0 = low12 ? ir_nib : 4'd0;
    wire [3:0] br_tgt_pg = low12 ? ir_nib : pc;
    wire [3:0] br_tgt    = ctl[1] ? br_tgt_pg : br_tgt_p0;

    wire is_ubr  = is_page0 && (ctl[6:2] == 5'b10100); // 0x050..0x053
    wire is_zbr  = is_page0 && (ctl[6:2] == 5'b10101); // 0x054..0x057
    wire is_call = is_page0 && (ctl[6:2] == 5'b10110); // 0x058..0x05b
    wire is_non_alu_exec = is_page0 && (ctl >= 11'h040) && (ctl <= 11'h05b);

    wire exec_now  = alu_exec || is_non_alu_exec;
    wire issue_now = alu_exec ? e_issue :
                     is_non_alu_exec ? ctl[0] : (ctl == 11'h014);

    wire jump_now  = (alu_exec && e_ret) || is_ubr || is_call || (is_zbr && flag_in);
    wire [3:0] pc_next = (alu_exec && e_ret) ? R :
                         (is_ubr || is_call || (is_zbr && flag_in)) ? br_tgt : fpc;

    wire [3:0] fetch_base = (exec_now && jump_now) ? pc_next : fpc;
    wire [4:0] fpc_inc    = {1'b0, fetch_base} + {4'd0, pcin};
    assign pcout = fpc_inc[4];

    // -------------------------------------------------------- stack SRAM buses
    localparam ST_IDLE  = 3'd0,
               ST_KEEP  = 3'd1,
               ST_PUSH  = 3'd2,
               ST_POP1  = 3'd3,
               ST_POP2P = 3'd4,
               ST_POP2E = 3'd5,
               ST_LOAD  = 3'd6,
               ST_FLUSH = 3'd7;

    reg [2:0] dop, rop;
    always @* begin
        dop = ST_IDLE;
        rop = ST_IDLE;
        if (alu_exec) begin
            case (e_dd)
                2'd0: dop = ST_KEEP;
                2'd1: dop = ST_PUSH;
                2'd2: dop = ST_POP2E;
                2'd3: dop = ST_POP1;
            endcase
            case (e_rr)
                2'd0: rop = ST_KEEP;
                2'd1: rop = ST_PUSH;
                2'd2: rop = ST_POP2E;
                2'd3: rop = ST_POP1;
            endcase
        end else if (is_page0) begin
            case (ctl[6:0])
                7'h11: begin dop = ST_FLUSH; rop = ST_FLUSH; end
                7'h19: begin dop = ST_POP2P; rop = ST_IDLE;  end
                7'h1a: begin dop = ST_IDLE;  rop = ST_POP2P; end
                7'h1b: begin dop = ST_POP2P; rop = ST_POP2P; end
                7'h1c: begin dop = ST_LOAD;  rop = ST_IDLE;  end
                7'h1d: begin dop = ST_IDLE;  rop = ST_LOAD;  end

                7'h40, 7'h41: begin dop = ST_PUSH; rop = ST_KEEP; end
                7'h42, 7'h43: begin dop = ST_KEEP; rop = ST_KEEP; end
                7'h44, 7'h45: begin dop = ST_POP1; rop = ST_KEEP; end
                7'h46, 7'h47: begin dop = ST_PUSH; rop = ST_KEEP; end
                7'h48, 7'h49: begin dop = ST_PUSH; rop = ST_KEEP; end
                7'h4a, 7'h4b: begin dop = ST_KEEP; rop = ST_KEEP; end
                7'h50, 7'h51, 7'h52, 7'h53: begin dop = ST_KEEP; rop = ST_KEEP; end
                7'h54, 7'h55, 7'h56, 7'h57: begin dop = ST_POP1; rop = ST_KEEP; end
                7'h58, 7'h59, 7'h5a, 7'h5b: begin dop = ST_KEEP; rop = ST_PUSH; end

                7'h60: begin dop = ST_PUSH; rop = ST_IDLE; end
                7'h61: begin dop = ST_POP1; rop = ST_IDLE; end
                7'h62: begin dop = ST_IDLE; rop = ST_PUSH; end
                7'h63: begin dop = ST_IDLE; rop = ST_POP1; end
                default: ;
            endcase
        end
    end

    wire ds_drv = d_pend && ((dop == ST_KEEP) || (dop == ST_PUSH) ||
                             (dop == ST_LOAD) || (dop == ST_FLUSH));
    wire rs_drv = r_pend && ((rop == ST_KEEP) || (rop == ST_PUSH) ||
                             (rop == ST_LOAD) || (rop == ST_FLUSH));

    assign ds = (rst_n && ds_drv) ? dwbuf : 4'bz;
    assign rs = (rst_n && rs_drv) ? rwbuf : 4'bz;

    // -------------------------------------------------------- AD[3:0] driver
    reg        ad_oe;
    reg [3:0]  ad_val;
    always @* begin
        ad_oe  = 1'b0;
        ad_val = 4'd0;
        if (is_ale_code) begin
            case (ctl[3:0])
                4'h1: begin ad_oe = 1'b1; ad_val = fpc; end
                4'h2: begin ad_oe = 1'b1; ad_val = flag_in ? br_tgt_p0 : fpc; end
                4'h3: begin ad_oe = 1'b1; ad_val = flag_in ? br_tgt_pg : fpc; end
                4'h4: begin ad_oe = 1'b1; ad_val = R; end
                4'h5: begin ad_oe = 1'b1; ad_val = T; end
                4'h6: begin ad_oe = 1'b1; ad_val = waddr; end
                4'h7: begin ad_oe = 1'b1; ad_val = ioa; end
                4'h8, 4'h9, 4'ha, 4'hb: begin ad_oe = 1'b1; ad_val = in_val; end
                default: ad_oe = 1'b0;
            endcase
        end else if (we_local) begin
            ad_oe  = 1'b1;
            ad_val = wdata;
        end else if ((ctl >= 11'h020) && (ctl <= 11'h023)) begin
            ad_oe  = 1'b1;
            ad_val = T;
        end else if ((ctl >= 11'h030) && (ctl <= 11'h033)) begin
            ad_oe  = 1'b1;
            ad_val = in_val;
        end else if ((ctl == 11'h034) || (ctl == 11'h035)) begin
            ad_oe  = 1'b1;
            ad_val = ctl[0] ? N : T;
        end else if (ctl == 11'h037) begin
            ad_oe  = 1'b1;
            ad_val = alu_out;
        end else if (ctl == 11'h038) begin
            ad_oe  = 1'b1;
            ad_val = wdata;
        end
    end
    assign ad = (rst_n && ad_oe) ? ad_val : 4'bz;

    // -------------------------------------------------------- sequential state
    wire [3:0] d_push_in = alu_exec ? n1 : N;

    wire new_store = (alu_exec && (e_om == 2'd3)) ||
                     (ctl == 11'h044) || (ctl == 11'h045);

    always @(posedge clk) begin
        if (!rst_n) begin
            T        <= 4'd0;
            N        <= 4'd0;
            s3       <= 4'd0;
            dwbuf    <= 4'd0;
            d_pop_q  <= 4'd0;
            d_pend   <= 1'b0;
            R        <= 4'd0;
            r2       <= 4'd0;
            rwbuf    <= 4'd0;
            r_pop_q  <= 4'd0;
            r_pend   <= 1'b0;
            pc       <= ad;
            fpc      <= ad;
            ir_nib   <= 4'd0;
            a_val    <= 4'd0;
            b_val    <= 4'd0;
            ioa      <= 4'd0;
            waddr    <= 4'd0;
            wdata    <= 4'd0;
            we_local <= 1'b0;
            acc      <= 4'd0;
            mq       <= 4'd0;
            mul_mode <= 1'b0;
            pd       <= 7'd0;
        end else if (!is_ale_code) begin
            we_local <= new_store;
            if (alu_exec && (e_om == 2'd3)) begin
                waddr <= t1;
                wdata <= alu_out;
            end else if ((ctl == 11'h044) || (ctl == 11'h045)) begin
                wdata <= T;
            end else if (ctl == 11'h037) begin
                wdata <= alu_out;
            end

            // Stack tails.
            case (dop)
                ST_PUSH:  begin dwbuf <= s3; s3 <= d_push_in; d_pend <= 1'b1; end
                ST_POP1:  begin s3 <= top_ds; d_pend <= 1'b0; end
                ST_POP2P: begin d_pop_q <= top_ds; d_pend <= 1'b0; end
                ST_POP2E: begin s3 <= ds; d_pend <= 1'b0; end
                ST_KEEP, ST_LOAD, ST_FLUSH: d_pend <= 1'b0;
                default: ;
            endcase

            case (rop)
                ST_PUSH:  begin rwbuf <= r2; r2 <= R; r_pend <= 1'b1; end
                ST_POP1:  begin r2 <= top_rs; r_pend <= 1'b0; end
                ST_POP2P: begin r_pop_q <= top_rs; r_pend <= 1'b0; end
                ST_POP2E: begin r2 <= rs; r_pend <= 1'b0; end
                ST_KEEP, ST_LOAD, ST_FLUSH: r_pend <= 1'b0;
                default: ;
            endcase

            // Fetch PC & instruction immediate nibble.
            if (issue_now) begin
                ir_nib <= ad;
                fpc    <= fpc_inc[3:0];
            end else if (exec_now) begin
                fpc    <= fetch_base;
            end

            // Instruction execution & staging updates.
            if (alu_exec) begin
                pc <= pc_next;
                T  <= alu_t_next;
                N  <= alu_n_next;
                R  <= alu_r_next;
            end else if (is_pd_load) begin
                pd <= ctl[6:0];
            end else if (is_page0) begin
                case (ctl[6:0])
                    7'h15: a_val <= ad;
                    7'h16: b_val <= low12 ? ad : 4'd0;
                    7'h17: b_val <= ad;

                    7'h20, 7'h21, 7'h22, 7'h23: begin
                        acc      <= in_val;
                        mul_mode <= 1'b0;
                    end
                    7'h24: acc <= {sh_rin, acc[3:1]};
                    7'h25: acc <= {acc[2:0], sh_lin};

                    7'h28, 7'h29, 7'h2a, 7'h2b: begin
                        acc      <= 4'd0;
                        mq       <= in_val;
                        b_val    <= N;
                        mul_mode <= 1'b1;
                    end
                    7'h2c: begin
                        b_val <= {b_val[2:0], sh_lin};
                        mq    <= {sh_rin, mq[3:1]};
                    end
                    7'h2d: begin
                        acc   <= sum[3:0];
                        b_val <= {b_val[2:0], sh_lin};
                        mq    <= {sh_rin, mq[3:1]};
                    end

                    7'h36: ioa   <= alu_out;
                    7'h39: b_val <= 4'd0;
                    7'h3a: b_val <= {4{flag_in}};

                    7'h40, 7'h41: begin pc <= fpc; N <= T; T <= low12 ? ir_nib : 4'd0; end
                    7'h42, 7'h43: begin pc <= fpc; T <= sum[3:0]; end
                    7'h44, 7'h45: begin pc <= fpc; T <= N; N <= s3; end
                    7'h46, 7'h47: begin pc <= fpc; N <= T; T <= a_val; end
                    7'h48, 7'h49: begin pc <= fpc; N <= T; T <= b_val; end
                    7'h4a, 7'h4b: begin pc <= fpc; T <= sum[3:0]; end

                    7'h50, 7'h51, 7'h52, 7'h53: pc <= br_tgt;
                    7'h54, 7'h55, 7'h56, 7'h57: begin pc <= pc_next; T <= N; N <= s3; end
                    7'h58, 7'h59, 7'h5a, 7'h5b: begin pc <= br_tgt; R <= fpc; end

                    7'h60: N <= T;
                    7'h61: begin T <= N; N <= s3; end
                    7'h63: R <= r2;
                    default: ;
                endcase
            end
        end
    end
endmodule
