// ula_hf8_ctl.v - 40-pin plastic DIP 8-Bit Hexaforth Peripheral Control and
// Program Counter ULA (38 signal pins plus VCC and GND, zero internal RAM
// blocks, zero hardware multipliers, zero transparent latches).
//
// Executes unmodified 16-bit Hexaforth instructions across an 8-bit memory
// bus paired with ula_hf8_dp.v and two discrete 74LS193 4-bit stack counters.

module ula_hf8_ctl (
    input  wire       clk,
    input  wire       rst_n,

    inout  wire [3:0] ma_hi,
    output wire [7:0] ma_lo,
    inout  wire [7:0] md,
    output wire       rom_ce_n,
    output wire       ram0_ce_n,
    output wire       ram1_ce_n,
    output wire       mwe_n,

    output wire       io_cs_n,
    input  wire       io_wait_n,

    output wire [7:0] uop,
    input  wire       t_zero,
    input  wire       t_bit7
);
    localparam [3:0] S_F0    = 4'd0,
                     S_F1    = 4'd1,
                     S_LIT   = 4'd2,
                     S_VAR   = 4'd3,
                     S_POP_T = 4'd4,
                     S_CALL  = 4'd5,
                     S_SW    = 4'd6,
                     S_IN    = 4'd7,
                     S_ALU   = 4'd8,
                     S_SHF   = 4'd9,
                     S_RET   = 4'd10,
                     S_DPUSH = 4'd11,
                     S_OUT   = 4'd12,
                     S_POP2  = 4'd13;

    (* fsm_encoding = "none" *) reg [3:0] state /* verilator public_flat_rd */;
    reg        sub_ph;
    reg        halted_q /* verilator public_flat_rd */;
    reg [10:0] pc       /* verilator public_flat_rd */;
    reg [7:0]  ir_lo;
    reg [4:0]  ir_hi;

    wire       ret_bit    = ir_hi[4];
    wire [1:0] in_mux     = ir_hi[3:2];
    wire [1:0] out_mux    = ir_hi[1:0];
    wire [3:0] alu_op     = ir_lo[7:4];
    wire [1:0] dfield     = ir_lo[3:2];
    wire [1:0] rfield     = ir_lo[1:0];
    wire       is_shift   = (alu_op == 4'd12) || (alu_op == 4'd13);
    wire       want_dpush = (dfield == 2'd1);
    wire       want_rup   = !want_dpush && (rfield == 2'd1);
    wire       r_noop     = (in_mux == 2'd3) && (alu_op == 4'd0) && (rfield == 2'd0);
    wire       d_pop2     = (dfield == 2'd2);

    reg        ctl_ma_oe;
    reg [11:0] ctl_ma_out;
    reg        ctl_md_oe;
    reg [7:0]  ctl_md_out;
    reg        bus_we;
    reg        bus_io;
    reg  [3:0] uop_hi;
    reg  [2:0] uop_mid;
    reg        uop_b0;
    assign uop = {uop_hi, uop_mid, uop_b0};

    // uop[7:4], uop[0] and all bus address/write enables depend strictly on
    // registered state (never on combinational md or io_wait_n).
    always @* begin
        ctl_ma_oe  = 1'b0;
        ctl_ma_out = {pc, (state == S_F1)};
        ctl_md_oe  = 1'b0;
        ctl_md_out = sub_ph ? {5'd0, pc[10:8]} : pc[7:0];
        bus_we     = 1'b0;
        bus_io     = 1'b0;
        uop_hi     = 4'h0;
        uop_b0     = 1'b0;

        if (rst_n && !halted_q) begin
            case (state)
                S_F0: begin
                    ctl_ma_oe = 1'b1;
                    uop_b0    = 1'b1;
                end

                S_F1: ctl_ma_oe = 1'b1;

                S_LIT: begin
                    bus_we = 1'b1;
                    uop_hi = 4'h5; // DS <= T, T <= B
                end

                S_VAR: begin
                    if (!ir_hi[3] && !sub_ph) begin
                        bus_we = 1'b1;
                        uop_hi = 4'h5; // DS <= T
                    end else begin
                        ctl_ma_oe  = 1'b1;
                        ctl_ma_out = {1'b1, ir_hi[2:0], ir_lo};
                        bus_we     = ir_hi[3];
                        uop_hi     = ir_hi[3] ? 4'h4 : 4'h0;
                        uop_b0     = !ir_hi[3];
                    end
                end

                S_POP_T: uop_hi = 4'h2;

                S_CALL: begin
                    bus_we    = 1'b1;
                    ctl_md_oe = 1'b1;
                    uop_hi    = 4'h3;
                    uop_b0    = sub_ph;
                end

                S_SW: begin
                    if (alu_op == 4'd2) begin
                        if ((in_mux == 2'd0) && !sub_ph) begin
                            uop_hi = 4'h2; // B <= DS[da]
                        end else begin
                            bus_we = 1'b1;
                            uop_hi = 4'h5; // DS[da] <= T
                        end
                    end else if (!sub_ph) begin
                        uop_hi = 4'h2;
                        uop_b0 = (in_mux == 2'd1);
                    end else begin
                        bus_we = 1'b1;
                        uop_hi = 4'h5;
                        uop_b0 = (in_mux == 2'd1); // 1: DS <= B, 0: DS <= T, T <= B
                    end
                end

                S_IN: uop_hi = (in_mux == 2'd2) ? 4'h7 : ((in_mux == 2'd3) ? 4'h3 : 4'h2);

                S_ALU: begin
                    if (alu_op == 4'd15) begin
                        bus_io = !t_bit7;
                        uop_hi = 4'h6;
                        uop_b0 = !ret_bit && want_rup;
                    end else begin
                        uop_hi = {2'b10,
                                  (!is_shift && !ret_bit && want_dpush),
                                  (!is_shift && !ret_bit && want_rup)};
                        uop_b0 = alu_op[0];
                    end
                end

                S_SHF: if (!t_zero) uop_b0 = alu_op[0];

                S_RET: begin
                    uop_hi = 4'h3;
                    uop_b0 = sub_ph;
                end

                S_DPUSH: begin
                    bus_we = 1'b1;
                    uop_hi = 4'h5;
                end

                S_OUT: begin
                    if (out_mux == 2'd0) begin
                        uop_hi = 4'h1;
                        uop_b0 = rfield[1];
                    end else if (out_mux == 2'd1) begin
                        if (r_noop) begin
                            uop_hi = 4'h1;
                            uop_b0 = rfield[1];
                        end else begin
                            bus_we = 1'b1;
                            uop_hi = 4'hc;
                            uop_b0 = sub_ph;
                        end
                    end else if (out_mux == 2'd2) begin
                        bus_io = !t_bit7;
                        bus_we = !t_bit7;
                        uop_hi = 4'hd;
                        uop_b0 = rfield[1];
                    end else begin
                        bus_we = 1'b1;
                        uop_hi = 4'he;
                        uop_b0 = rfield[1];
                    end
                end

                S_POP2: uop_hi = 4'h1;

                default: ;
            endcase
        end
    end

    // Only uop[3:1] observes md (during S_F1) and io_wait_n (during I/O cycles).
    always @* begin
        uop_mid = 3'd0;
        if (rst_n && !halted_q) begin
            case (state)
                S_F1: begin
                    if ({md, ir_lo} != 16'h0000) begin
                        if (md[7]) begin
                            if (md[5:4] == 2'b11) begin
                                if (!md[6]) uop_mid = 3'd3; // $Bxxx: d_up
                            end else if (!md[6]) begin
                                uop_mid = 3'd3;             // $80xx: d_up
                            end else if (md[5:4] == 2'b00) begin
                                uop_mid = 3'd4;             // $C0xx: T <= T + B
                            end
                        end else if (md[6:5] == 2'b10) begin
                            uop_mid = 3'd5;                 // scall: r_up
                        end else if ((md[6:5] == 2'b11) && (md[3:2] == 2'd1)) begin
                            uop_mid = 3'd1;                 // T->IN: B <= T
                        end
                    end
                end

                S_LIT: uop_mid = 3'd1; // T <= B

                S_VAR: if (ir_hi[3] == 1'b0 && sub_ph) uop_mid = 3'd1; // 8'h03: T <= md

                S_POP_T: uop_mid = 3'd1; // T <= md, d_dn

                S_SW: if ((alu_op == 4'd1) && sub_ph && (in_mux != 2'd1)) uop_mid = 3'd1; // T <= B

                S_IN: if (in_mux == 2'd3) uop_mid = 3'd1; // RS: B <= md

                S_ALU: begin
                    if (alu_op == 4'd15)
                        uop_mid = {1'b0, (t_bit7 || io_wait_n), (!ret_bit && want_dpush)};
                    else
                        uop_mid = alu_op[3:1];
                end

                S_SHF: begin
                    if (!t_zero)                    uop_mid = 3'd2;
                    else if (!ret_bit && want_dpush) uop_mid = 3'd3;
                    else if (!ret_bit && want_rup)  uop_mid = 3'd5;
                end

                S_RET: begin
                    if (sub_ph && want_dpush)     uop_mid = 3'd2;
                    else if (sub_ph && want_rup)  uop_mid = 3'd3;
                end

                S_DPUSH: if (rfield == 2'd1) uop_mid = 3'd2; // r_up

                S_OUT: begin
                    if (out_mux == 2'd0) begin
                        uop_mid = {2'b10, dfield[1]};
                    end else if (out_mux == 2'd1) begin
                        if (r_noop)      uop_mid = {2'b00, d_pop2};
                        else if (sub_ph) uop_mid = {1'b1, d_pop2, rfield[1]};
                    end else if (out_mux == 2'd2) begin
                        uop_mid = {1'b0, (t_bit7 || io_wait_n), d_pop2};
                    end else begin
                        uop_mid = {2'b01, d_pop2};
                    end
                end

                S_POP2: uop_mid = 3'd1; // d_dn

                default: ;
            endcase
        end
    end

    assign ma_hi = (rst_n && !halted_q && ctl_ma_oe) ? ctl_ma_out[11:8] : 4'bz;
    assign ma_lo = (rst_n && !halted_q && ctl_ma_oe) ? ctl_ma_out[7:0]  : 8'bz;
    assign md    = (rst_n && !halted_q && ctl_md_oe) ? ctl_md_out       : 8'bz;

    wire   mem_cyc   = ctl_ma_oe ||
                       (state == S_LIT) || (state == S_VAR) || (state == S_POP_T) ||
                       (state == S_CALL) || (state == S_SW) ||
                       (state == S_IN) ||
                       ((state == S_ALU) && (alu_op != 4'd15)) ||
                       (state == S_RET) || (state == S_DPUSH) ||
                       ((state == S_OUT) && ((out_mux == 2'd3) || ((out_mux == 2'd1) && !r_noop)));
    wire   mem_act   = rst_n && !halted_q && mem_cyc;
    assign rom_ce_n  = !(mem_act && !bus_we && !ma_hi[3]);
    assign ram0_ce_n = !(mem_act && (ma_hi[3:2] == 2'b10));
    assign ram1_ce_n = !(mem_act && (ma_hi[3:2] == 2'b11));
    assign io_cs_n   = !(rst_n && !halted_q && bus_io);
    assign mwe_n     = !(rst_n && !halted_q && bus_we);

    wire [3:0] after_alu = want_dpush ? S_DPUSH : S_OUT;

    always @(posedge clk) begin
        if (!rst_n) begin
            state    <= S_F0;
            sub_ph   <= 1'b0;
            halted_q <= 1'b0;
            pc       <= 11'd0;
        end else if (!halted_q) begin
            case (state)
                S_F0: state <= S_F1;

                S_F1: begin
                    sub_ph <= 1'b0;
                    if ({md, ir_lo} == 16'h0000) begin
                        halted_q <= 1'b1;
                    end else if (!md[7] && (md[6:5] == 2'b00)) begin
                        pc    <= {md[2:0], ir_lo};
                        state <= S_F0;
                    end else if (!md[7] && (md[6:5] == 2'b01)) begin
                        pc    <= t_zero ? {md[2:0], ir_lo} : (pc + 11'd1);
                        state <= S_POP_T;
                    end else begin
                        pc <= pc + 11'd1;
                        if (md[7]) begin
                            if (md[5:4] == 2'b11) state <= S_VAR;
                            else if (!md[6])      state <= S_LIT;
                            else                  state <= S_F0;
                        end else if (md[6:5] == 2'b10) begin
                            state <= S_CALL;
                        end else if ((ir_lo[7:4] == 4'd1) || (ir_lo[7:4] == 4'd2)) begin
                            state <= S_SW;
                        end else if (md[3:2] == 2'd1) begin
                            state <= S_ALU;
                        end else begin
                            state <= S_IN;
                        end
                    end
                end

                S_LIT, S_POP_T: state <= S_F0;

                S_VAR: begin
                    if (ir_hi[3])      state  <= S_POP_T;
                    else if (!sub_ph)  sub_ph <= 1'b1;
                    else begin         sub_ph <= 1'b0; state <= S_F0; end
                end

                S_CALL: begin
                    if (!sub_ph) begin
                        sub_ph <= 1'b1;
                    end else begin
                        sub_ph <= 1'b0;
                        pc     <= {ir_hi[2:0], ir_lo};
                        state  <= S_F0;
                    end
                end

                S_SW: begin
                    if (((alu_op == 4'd1) || (in_mux == 2'd0)) && !sub_ph) begin
                        sub_ph <= 1'b1;
                    end else begin
                        sub_ph <= 1'b0;
                        state  <= ((in_mux == 2'd0) || (in_mux == 2'd1)) ? S_ALU : S_IN;
                    end
                end

                S_IN: state <= S_ALU;

                S_ALU: begin
                    if ((alu_op != 4'd15) || t_bit7 || io_wait_n)
                        state <= is_shift ? S_SHF : (ret_bit ? S_RET : after_alu);
                end

                S_SHF: if (t_zero) state <= ret_bit ? S_RET : after_alu;

                S_RET: begin
                    if (!sub_ph) begin
                        pc[7:0] <= md;
                        sub_ph  <= 1'b1;
                    end else begin
                        pc[10:8] <= md[2:0];
                        sub_ph   <= 1'b0;
                        state    <= after_alu;
                    end
                end

                S_DPUSH: state <= S_OUT;

                S_OUT: begin
                    if ((out_mux == 2'd1) && !r_noop && !sub_ph) begin
                        sub_ph <= 1'b1;
                    end else if ((out_mux == 2'd2) && !t_bit7 && !io_wait_n) begin
                        // wait on external I/O device
                    end else begin
                        sub_ph <= 1'b0;
                        if (out_mux == 2'd0)
                            state <= d_pop2 ? S_POP2 : S_F0;
                        else
                            state <= dfield[1] ? S_POP_T : S_F0;
                    end
                end

                S_POP2: state <= S_F0;

                default: state <= S_F0;
            endcase
        end
    end

    always @(posedge clk) begin
        if (rst_n && !halted_q) begin
            if (state == S_F0) ir_lo <= md;
            if (state == S_F1) ir_hi <= {md[4], (md[7] ? md[6] : md[3]), md[2:0]};
        end
    end
endmodule
