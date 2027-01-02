// ula_slice4.v - 40-pin plastic DIP 4-bit Datapath Slice ULA (37 signal pins
// plus 1 NC, VCC and GND, zero internal RAM blocks, zero multipliers, zero
// latches).
//
// Fits a <1,000-gate 1979 single-layer-metal 40-pin ULA (CDI HCS-1200 /
// Ferranti 5C class).  Four identical copies build a 16-bit Hexaforth CPU,
// eight build a 32-bit CPU, and sixteen build a 64-bit CPU.  Each slice holds
// seven 4-bit registers: T, N, R, pc, ir_nib (shared as the right-shifting
// multiplier), A (memory/shift/multiply accumulator) and B (secondary operand,
// shifted multiplicand and stack-depth staging).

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
    output wire        zout,

    input  wire        sh_lin,
    output wire        sh_lout,
    input  wire        sh_rin,
    output wire        sh_rout,

    output wire        cmp_out,
    input  wire        flag_in
);
    // ------------------------------------------------- seven 4-bit registers
    reg [3:0] T      /* verilator public_flat_rd */;
    reg [3:0] N      /* verilator public_flat_rd */;
    reg [3:0] R      /* verilator public_flat_rd */;
    reg [3:0] pc     /* verilator public_flat_rd */;
    reg [3:0] ir_nib;
    reg [3:0] A;
    reg [3:0] B;
    reg       mul_mode;

    // --------------------------------------------------- direct-field decode
    wire       is_fast_alu = ctl[10];
    wire       is_eval_b   = !ctl[10] && ctl[9] && !ctl[8];   // 11'h200..23f
    wire       is_pd_or_mv = !ctl[10] && ctl[8];              // 11'h1xx or 11'h3xx
    wire       is_pd_exec  = is_pd_or_mv && !ctl[9];          // 11'h1xx
    wire       is_page0    = (ctl[10:7] == 4'b0000);
    wire [2:0] p0_hi       = ctl[6:4];

    wire       is_p0_1     = is_page0 && (p0_hi == 3'd1);
    wire       is_p0_2     = is_page0 && (p0_hi == 3'd2);
    wire       is_p0_3     = is_page0 && (p0_hi == 3'd3);

    wire       is_ubr      = is_page0 && (p0_hi == 3'd4);
    wire       is_zbr      = is_page0 && (p0_hi == 3'd5);
    wire       is_call     = is_page0 && (p0_hi == 3'd6);
    wire       is_pop2     = is_page0 && (p0_hi == 3'd7);
    wire       is_br_c     = is_ubr || is_zbr || is_call;
    wire       is_var_st   = is_p0_1 && (ctl[3:0] == 4'h9);
    wire       is_dpop_p0  = is_zbr || is_var_st;

    wire [1:0] act_in_mux  = ctl[1:0];
    wire [3:0] act_op4     = (is_pd_or_mv || is_dpop_p0) ? 4'd3 : ctl[5:2];

    wire [3:0] in_val = (act_in_mux == 2'd0) ? N :
                        (act_in_mux == 2'd1) ? T :
                        (act_in_mux == 2'd2) ? A : R;

    wire [3:0] ir_imm = low12 ? ir_nib : 4'd0;

    // -------------------------------------------------------- 4-bit adder
    // Quadrant-aligned op4[3:2]:
    //   00: 0=in, 1=swap_in, 2=t2n_in, 3=B
    //   01: 4=and, 5=or, 6=xor, 7=not
    //   10: 8=eq, 9=slt, 10=ult, 11=ir_imm
    //   11: 12=N+in, 13=ir_imm+in, 14=B+in
    wire is_load_sh  = is_p0_2 && !ctl[3] && !ctl[2];         // 020..023
    wire is_load_mul = is_p0_2 &&  ctl[3] && !ctl[2];         // 028..02b
    wire is_mul_step = is_p0_2 &&  ctl[3] &&  ctl[2];         // 02c (sh), 02e (add, in_val=A)
    wire is_mul_add  = is_mul_step && ctl[1];

    wire is_add_q    = is_fast_alu && (act_op4[3:2] == 2'b11);
    wire is_lit_add  = is_add_q && act_op4[0];
    wire is_llit_add = is_add_q && act_op4[1];

    wire is_sub_op   = (is_fast_alu || is_eval_b) &&
                       (act_op4[3:2] == 2'b10) && (act_op4[1:0] != 2'b11);

    wire [3:0] add_a = is_lit_add                 ? ir_imm :
                       (is_llit_add || is_mul_add) ? B     : N;
    wire [3:0] add_b = in_val ^ {4{is_sub_op}};

    wire [3:0] add_p = add_a ^ add_b;
    wire [3:0] add_g = add_a & add_b;
    wire       c1    = add_g[0] | (add_p[0] & cin);
    wire       c2    = add_g[1] | (add_p[1] & add_g[0]) | (add_p[1] & add_p[0] & cin);
    wire       c3    = add_g[2] | (add_p[2] & add_g[1]) | (add_p[2] & add_p[1] & add_g[0]) |
                       (add_p[2] & add_p[1] & add_p[0] & cin);
    wire       p_all = &add_p;
    wire       g_all = add_g[3] | (add_p[3] & add_g[2]) | (add_p[3] & add_p[2] & add_g[1]) |
                       (add_p[3] & add_p[2] & add_p[1] & add_g[0]);
    wire [3:0] sum_lo = add_p ^ {c3, c2, c1, cin};
    wire       c_out  = g_all | (p_all & cin);
    assign cout = c_out;

    wire ult = !c_out;
    wire slt = (N[3] ^ in_val[3]) ? N[3] : ult;
    assign cmp_out = (act_op4[1:0] == 2'b01) ? slt : ult;

    // -------------------------------------------------------- ALU output mux
    reg [3:0] alu_out;
    always @* begin
        case (act_op4[3:2])
            2'b00: alu_out = (act_op4[1:0] == 2'b11) ? B : in_val;
            2'b01: case (act_op4[1:0])
                       2'b00: alu_out = in_val & N;
                       2'b01: alu_out = in_val | N;
                       2'b10: alu_out = in_val ^ N;
                       2'b11: alu_out = ~in_val;
                   endcase
            2'b10: alu_out = (act_op4[1:0] == 2'b11) ? ir_imm : {4{flag_in}};
            2'b11: alu_out = sum_lo;
        endcase
    end

    wire is_op_q0 = (act_op4[3:2] == 2'b00);
    wire c_swap   = is_op_q0 && (act_op4[1:0] == 2'b01);
    wire c_t2n    = is_op_q0 && (act_op4[1] ^ act_op4[0]);
    wire [3:0] t1 = c_swap ? N : T;
    wire [3:0] n1 = c_t2n  ? T : N;

    // -------------------------------------------------- shift & zero chains
    assign sh_lout = mul_mode ? B[3]      : A[3];
    assign sh_rout = mul_mode ? ir_nib[0] : A[0];

    wire is_io_chk   = is_p0_3 && !ctl[3] && !ctl[2];         // 030..033
    wire [3:0] z_nib = is_mul_step          ? ir_nib :
                       is_sub_op            ? sum_lo :
                       (is_io_chk && low12) ? 4'd0   : in_val;
    assign zout = (z_nib == 4'd0);

    // --------------------------------------------- direct execution & single PC
    wire       alu_stk  = is_fast_alu || is_pd_or_mv || is_dpop_p0;
    wire       alu_exec = is_fast_alu || is_pd_exec;
    wire       e_ret    = ctl[6];
    wire [1:0] e_om     = is_fast_alu ? 2'd0 : (is_dpop_p0 ? 2'd2 : ctl[5:4]);
    wire [1:0] e_dd     = is_fast_alu ? ctl[8:7] : (is_dpop_p0 ? 2'd3 : ctl[3:2]);
    wire [1:0] e_rr     = is_fast_alu ? {2{ctl[6]}} : (is_dpop_p0 ? 2'd0 : ctl[1:0]);
    wire       e_issue  = is_fast_alu ? ctl[9] : ctl[7];

    reg [3:0] alu_t_next, alu_n_next;
    always @* begin
        case (e_dd)
            2'd1: begin alu_t_next = t1; alu_n_next = t1; end
            2'd3: begin alu_t_next = n1; alu_n_next = ds; end
            2'd2: begin alu_t_next = ds; alu_n_next = N;  end
            default: begin alu_t_next = t1; alu_n_next = n1; end
        endcase
        if (e_om == 2'd0) alu_t_next = alu_out;
    end
    wire [3:0] alu_r_next = (e_om == 2'd1) ? alu_out :
                            (e_rr == 2'd3) ? rs      : R;

    wire [4:0] pc_inc = {1'b0, pc} + {4'd0, pcin};
    assign pcout = pc_inc[4];

    wire [3:0] br_tgt = ctl[2] ? (low12 ? ir_nib : pc) : ir_imm;

    wire exec_now  = alu_exec || is_br_c || is_var_st;
    wire issue_now = alu_exec ? e_issue :
                     (is_br_c || is_pop2) ? ctl[3] :
                     (is_p0_1 && (ctl[3:0] == 4'h4));

    wire [3:0] next_pc = (alu_exec && e_ret) ? R :
                         (is_ubr || is_call || (is_zbr && flag_in)) ? br_tgt : pc_inc[3:0];

    // -------------------------------------------------------- stack SRAM buses
    wire ds_push = alu_stk && (e_dd == 2'd1);
    wire rs_push = (alu_stk && (e_rr == 2'd1)) || is_call;

    assign ds = (rst_n && ds_push) ? n1 : 4'bz;
    assign rs = (rst_n && rs_push) ? R  : 4'bz;

    // -------------------------------------------------------- AD[3:0] driver
    wire is_ale     = is_page0 && (p0_hi == 3'd0);
    wire ad_is_next = is_ale && !ctl[3] && !ctl[1] && ctl[0]; // 001, 005
    wire ad_is_pc   = is_ale && (ctl[3:0] == 4'h2);           // 002
    wire ad_is_b    = (is_pd_exec && (e_om == 2'd3)) ||
                      (is_p0_3 && !ctl[3] && ctl[2]);         // 034, 035, 036
    wire ad_is_t    = is_load_sh;                             // 020..023
    wire ad_is_in   = (is_ale && ((ctl[3:2] == 2'b10) || (ctl[2:0] == 3'b011))) || // 003, 008..00b
                      is_var_st || is_io_chk;

    wire       ad_oe  = ad_is_next || ad_is_pc || ad_is_b || ad_is_t || ad_is_in;
    wire [3:0] ad_val = ad_is_next ? (flag_in ? br_tgt : pc_inc[3:0]) :
                        ad_is_pc   ? pc :
                        ad_is_b    ? B  :
                        ad_is_t    ? T  : in_val;
    assign ad = (rst_n && ad_oe) ? ad_val : 4'bz;

    // -------------------------------------------------------- sequential state
    always @(posedge clk) begin
        if (!rst_n)        pc <= ad;
        else if (exec_now) pc <= next_pc;
    end

    wire is_sh_p3 = is_p0_3 && ctl[3]; // 03a (shr, !ctl[2]), 03e (shl, ctl[2])

    always @(posedge clk) begin
        if (is_load_mul)      mul_mode <= 1'b1;
        else if (is_load_sh)  mul_mode <= 1'b0;

        if (issue_now)        ir_nib <= ad;
        else if (is_load_mul) ir_nib <= in_val;
        else if (is_mul_step) ir_nib <= {sh_rin, ir_nib[3:1]};

        if (alu_stk) begin
            T <= alu_t_next;
            N <= alu_n_next;
        end else if (is_eval_b) begin
            T <= t1;
            N <= n1;
        end else if (is_pop2 && ctl[0]) begin
            N <= ds;
        end

        if (alu_stk)                R <= alu_r_next;
        else if (is_pop2 && ctl[2]) R <= rs;
        else if (is_call)           R <= pc_inc[3:0];

        if (is_eval_b)                          B <= alu_out;
        else if (is_p0_1 && (ctl[3:0] == 4'h7)) B <= ad;
        else if (is_load_mul)                   B <= N;
        else if (is_mul_step)                   B <= {B[2:0], sh_lin};

        if (is_p0_1 && (ctl[3:0] == 4'h5)) A <= ad;
        else if (is_load_sh)               A <= in_val;
        else if (is_sh_p3)                 A <= ctl[2] ? {A[2:0], sh_lin} : {sh_rin, A[3:1]};
        else if (is_load_mul)              A <= 4'd0;
        else if (is_mul_add)               A <= sum_lo;
    end
endmodule
