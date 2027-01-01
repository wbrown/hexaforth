// ula_periph.v - 40-pin plastic DIP Nibble-Serial 16-Bit Hexaforth Peripheral
// Controller ULA (38 signal pins plus VCC and GND, zero internal RAM blocks,
// zero hardware multipliers, zero transparent latches).
//
// Executes the 16-bit Hexaforth instruction set (MODEL.md, vm_step.h) 4 bits
// per clock through a 4-bit adder and logic ALU, keeping T and R on-chip and
// storing deeper stack cells in external 2114A static RAM alongside page-0
// 2716 ROM ($0000..$03ff) and VAR_BASE 2114A RAM ($2000..$23ff) across a
// 7-pin multiplexed nibble bus (nad[3:0], nph[1:0], nrw).
//
// Integrates the 10-pin 2-bit cut-through parcel ring tap (ula_ring_tap2.v),
// 19 individually direction-controlled GPIO lines (open-drain capable for
// Shugart floppy, SASI/SCSI, IEEE-488, Centronics and PS/2 buses), a 16-bit
// hardware serial shift register (8N1 async UART, 11-bit PS/2 clocked serial
// or 16-bit MFM/synchronous serial), and two 8-bit Gray-code quadrature pulse
// accumulators.
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//    2  clk, rst_n
//    5  rin_d[1:0], rin_last, rin_valid, rin_ready
//    5  rout_d[1:0], rout_last, rout_valid, rout_ready
//    7  nad[3:0], nph[1:0], nrw         multiplexed 4-bit memory & stack bus
//   19  gpio[18:0]                      bidirectional / open-drain device I/O

module ula_periph (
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

    inout  wire [3:0]  nad,
    output reg  [1:0]  nph,
    output reg         nrw,

    inout  wire [18:0] gpio
);
    wire rst = !rst_n;

    // ---------------------------------------- 10-pin 2-bit parcel ring tap
    wire        tap_rx_valid;
    wire        tap_rx_ready;
    wire        tap_rx_last;
    wire [15:0] tap_rx_data;

    wire        tap_tx_valid;
    wire        tap_tx_ready;
    wire        tap_tx_last;
    wire [15:0] tap_tx_data;
    wire [3:0]  my_id;

    ula_ring_tap2 #(.DEF_ID(4'd1)) ring_tap (
        .clk(clk),
        .rst(rst),
        .rin_d(rin_d),
        .rin_last(rin_last),
        .rin_valid(rin_valid),
        .rin_ready(rin_ready),
        .rout_d(rout_d),
        .rout_last(rout_last),
        .rout_valid(rout_valid),
        .rout_ready(rout_ready),
        .rx_valid(tap_rx_valid),
        .rx_ready(tap_rx_ready),
        .rx_last(tap_rx_last),
        .rx_data(tap_rx_data),
        .tx_valid(tap_tx_valid),
        .tx_ready(tap_tx_ready),
        .tx_last(tap_tx_last),
        .tx_data(tap_tx_data),
        .my_id(my_id)
    );

    // ------------------------------- 19-pin GPIO, shift register & quadrature
    reg  [18:0] gpio_out;
    reg  [18:0] gpio_oe;
    reg  [1:0]  ser_mode;
    reg         quad_en;
    reg         am_arm;
    reg  [7:0]  baud_div;

    reg  [15:0] sr_rx_sh;
    reg  [15:0] sr_rx_buf;
    reg         sr_rx_full;
    reg  [7:0]  sr_rx_hold;
    reg         sr_rx_hfull;
    reg  [4:0]  sr_rx_cnt;
    reg  [7:0]  sr_rx_baud;
    reg         rx_par;

    reg  [15:0] sr_tx_sh;
    reg         sr_tx_busy;
    reg  [4:0]  sr_tx_cnt;
    reg  [7:0]  sr_tx_baud;

    reg  [2:0]  c_sync;
    reg  [1:0]  d_sync;

    reg  [1:0]  mxa_s, mxb_s, mya_s, myb_s, btn_s;
    reg  [1:0]  qx_prev, qy_prev;
    reg  [7:0]  qdx, qdy;
    reg         btn_head, btn_tail;
    reg  [1:0]  btn_cnt;
    reg  [15:0] tmr;

    wire [18:0] gpio_pin = gpio;
    wire [18:0] eff_oe;
    wire [18:0] eff_out;

    assign eff_oe[0]     = (ser_mode == 2'b00) ? 1'b0 : gpio_oe[0];
    assign eff_out[0]    = gpio_out[0];
    assign eff_oe[1]     = (ser_mode == 2'b00) ? 1'b1 : gpio_oe[1];
    assign eff_out[1]    = (ser_mode == 2'b00) ? (sr_tx_busy ? sr_tx_sh[0] : 1'b1) : gpio_out[1];
    assign eff_oe[2]     = (ser_mode == 2'b00) ? 1'b1 :
                           (ser_mode == 2'b10 && sr_tx_busy) ? 1'b1 : gpio_oe[2];
    assign eff_out[2]    = (ser_mode == 2'b00) ? !sr_rx_full :
                           (ser_mode == 2'b10 && sr_tx_busy) ? sr_tx_sh[0] : gpio_out[2];
    assign eff_oe[18:3]  = gpio_oe[18:3];
    assign eff_out[18:3] = gpio_out[18:3];

    genvar gi;
    generate
        for (gi = 0; gi < 19; gi = gi + 1) begin : gp_pad
            assign gpio[gi] = (rst_n && eff_oe[gi]) ? eff_out[gi] : 1'bz;
        end
    endgenerate

    wire sclk_fall = c_sync[2] && !c_sync[1];
    wire sdat_sync = d_sync[1];
    wire uart_rxd  = (baud_div == 8'd0) ? gpio_pin[0] : c_sync[1];

    wire [1:0] x_now   = {mxa_s[1], mxb_s[1]};
    wire [1:0] y_now   = {mya_s[1], myb_s[1]};
    wire       x_step  = quad_en && (^(qx_prev ^ x_now));
    wire       x_dir   = qx_prev[1] ^ x_now[0];
    wire       y_step  = quad_en && (^(qy_prev ^ y_now));
    wire       y_dir   = qy_prev[1] ^ y_now[0];
    wire       quad_nz = (qdx != 8'd0) || (qdy != 8'd0);
    wire       b_now   = btn_s[1];
    wire       b_edge  = quad_en && (b_now != btn_tail);
    wire       btn_nz  = (btn_cnt != 2'd0);

    wire       rx_done00 = (ser_mode == 2'b00) && (sr_rx_cnt == 5'd9) &&
                           (sr_rx_baud == 8'd0) && uart_rxd;
    wire       rx_done01 = (ser_mode == 2'b01) && sclk_fall &&
                           (sr_rx_cnt == 5'd10) && sdat_sync &&
                           ((^sr_rx_sh[7:0] ^ rx_par) == 1'b1);
    wire       rx_push8  = rx_done00 || rx_done01;

    // ----------------------------------------- CPU registers & state encoding
    localparam [1:0] SP_MEM = 2'b00,
                     SP_DST = 2'b10,
                     SP_RST = 2'b11;

    localparam [2:0] AS_PC    = 3'd0,
                     AS_VADDR = 3'd1,
                     AS_T     = 3'd2,
                     AS_OPA   = 3'd3,
                     AS_STK   = 3'd4;

    localparam [4:0] S_FETCH      = 5'd0,
                     S_LATCH_IR   = 5'd1,
                     S_DECODE     = 5'd2,
                     S_VAR_RD     = 5'd3,
                     S_VAR_DONE   = 5'd4,
                     S_POP_T      = 5'd5,
                     S_CALL_DONE  = 5'd6,
                     S_IN_MEM_DONE= 5'd7,
                     S_NEED_N     = 5'd8,
                     S_SIDE_N     = 5'd9,
                     S_SIDE_DONE  = 5'd10,
                     S_ALU_RUN    = 5'd11,
                     S_ALU_NIB    = 5'd12,
                     S_SHIFT      = 5'd13,
                     S_MUL_CHK    = 5'd14,
                     S_MUL_ADD    = 5'd15,
                     S_LOAD_DONE  = 5'd16,
                     S_IO_RD      = 5'd17,
                     S_PUSH_D     = 5'd18,
                     S_PUSH_R     = 5'd19,
                     S_OUT_MUX    = 5'd20,
                     S_IO_WR      = 5'd21,
                     S_SP_SET     = 5'd22,
                     S_SP_LOAD    = 5'd23,
                     S_RES_D      = 5'd24,
                     S_RES_DLAT   = 5'd25,
                     S_RES_R      = 5'd26,
                     S_RES_RLAT   = 5'd27,
                     S_LIT_DONE   = 5'd28,
                     S_BUS_SP     = 5'd29,
                     S_BUS_ADDR   = 5'd30,
                     S_BUS_DATA   = 5'd31;

    (* fsm_encoding = "none" *) reg [4:0] state     /* verilator public_flat_rd */;
    (* fsm_encoding = "none" *) reg [4:0] ret_state;
    reg        halted_q  /* verilator public_flat_rd */;
    reg        exec_q    /* verilator public_flat_rd */;
    (* fsm_encoding = "none" *) reg [2:0] bus_asrc;
    reg        bus_wr_q;
    (* fsm_encoding = "none" *) reg [1:0] bus_space;
    reg [7:0]  stk_idx;

    reg [15:0] pc  /* verilator public_flat_rd */;
    reg [15:0] T   /* verilator public_flat_rd */;
    reg [15:0] R   /* verilator public_flat_rd */;
    reg [7:0]  dsp /* verilator public_flat_rd */;
    reg [7:0]  rsp /* verilator public_flat_rd */;
    reg [3:0]  ioa;
    reg [15:0] ir  /* verilator public_flat_rd */;

    reg [15:0] op_a; // holds IN (or lit16 / multiplicand)
    reg [15:0] op_b; // unified nibble-bus shift register, N, and multiplier Q
    reg [15:0] res;  // holds OUT (and running product)
    reg [1:0]  nib;
    reg        carry_q;
    reg        eq_q;
    reg [5:0]  sh_cnt;

    reg [3:0]  nad_out;
    reg        nad_oe;
    assign nad = nad_oe ? nad_out : 4'bz;

    // ----------------------------------------- instruction fields & 4-bit ALU
    wire        is_lit  = ir[15];
    wire [1:0]  lshift  = ir[13:12];
    wire        is_var  = is_lit && (lshift == 2'd3);
    wire [15:0] vaddr   = {4'h2, ir[11:0]};
    wire [15:0] lit16   = (lshift == 2'd0) ? {4'h0, ir[11:0]} :
                          (lshift == 2'd1) ? {ir[3:0], 12'h000} : 16'h0000;

    wire [1:0]  op_type = ir[14:13];
    wire        ret_bit = ir[12];
    wire [1:0]  in_mux  = ir[11:10];
    wire [1:0]  out_mux = ir[9:8];
    wire [3:0]  alu_op  = ir[7:4];
    wire [1:0]  dfield  = ir[3:2];
    wire [1:0]  rfield  = ir[1:0];

    wire [7:0]  d_delta = (dfield == 2'd1) ? 8'h01 :
                          (dfield == 2'd3) ? 8'hff :
                          (dfield == 2'd2) ? 8'hfe : 8'h00;
    wire [7:0]  r_delta = (rfield == 2'd1) ? 8'h01 :
                          (rfield == 2'd3) ? 8'hff :
                          (rfield == 2'd2) ? 8'hfe : 8'h00;

    wire        d_neg   = dfield[1];
    wire        r_neg   = rfield[1];

    wire [15:0] pc_inc  = pc + 16'd1;
    wire [15:0] br_tgt  = ir[12] ? {pc[15:12], ir[11:0]} : {4'h0, ir[11:0]};
    wire        c_swap  = (alu_op == 4'd1);
    wire        c_t2n   = (alu_op == 4'd1) || (alu_op == 4'd2);
    wire        op_uses_n = (alu_op == 4'd1) ||
                            ((alu_op >= 4'd3) && (alu_op <= 4'd7)) ||
                            ((alu_op >= 4'd9) && (alu_op <= 4'd11));

    // 4-bit ALU: op_a is IN (or lit16), b_src is T (lit_add) or op_b (N).
    // During S_MUL_ADD, res shifts right 4 bits per nibble so res[3:0] is the
    // current product nibble.
    wire [15:0] b_src = is_lit ? T : op_b;

    wire [3:0] a_nib_sel = (nib == 2'd0) ? op_a[3:0]  :
                           (nib == 2'd1) ? op_a[7:4]  :
                           (nib == 2'd2) ? op_a[11:8] : op_a[15:12];
    wire [3:0] b_raw_sel = (state == S_MUL_ADD) ? res[3:0] :
                           (nib == 2'd0) ? b_src[3:0]  :
                           (nib == 2'd1) ? b_src[7:4]  :
                           (nib == 2'd2) ? b_src[11:8] : b_src[15:12];

    wire       is_cmp_nib = !is_lit && (state == S_ALU_NIB) &&
                            ((alu_op == 4'd9) || (alu_op == 4'd10) || (alu_op == 4'd11));
    wire [3:0] add_rhs    = is_cmp_nib ? ~a_nib_sel : a_nib_sel;
    wire [4:0] add5       = {1'b0, b_raw_sel} + {1'b0, add_rhs} + {4'd0, carry_q};
    wire       eq_next    = eq_q && (b_raw_sel == a_nib_sel);
    wire       ult_flag   = !add5[4];
    wire       slt_flag   = (b_raw_sel[3] ^ a_nib_sel[3]) ? b_raw_sel[3] : ult_flag;
    wire       cmp_flag   = (alu_op == 4'd9)  ? eq_next :
                            (alu_op == 4'd10) ? slt_flag : ult_flag;

    reg [3:0] alu_nib;
    always @* begin
        if (is_lit || (state == S_MUL_ADD)) begin
            alu_nib = add5[3:0];
        end else begin
            case (alu_op)
                4'd3:    alu_nib = add5[3:0];
                4'd4:    alu_nib = a_nib_sel & b_raw_sel;
                4'd5:    alu_nib = a_nib_sel | b_raw_sel;
                4'd6:    alu_nib = a_nib_sel ^ b_raw_sel;
                4'd8:    alu_nib = ~a_nib_sel;
                default: alu_nib = add5[3:0];
            endcase
        end
    end

    reg [15:0] cur_baddr;
    always @* begin
        case (bus_asrc)
            AS_PC:    cur_baddr = pc;
            AS_VADDR: cur_baddr = vaddr;
            AS_T:     cur_baddr = T;
            AS_OPA:   cur_baddr = op_a;
            default:  cur_baddr = {8'h00, stk_idx};
        endcase
    end

    wire [3:0] addr_nib = (nib == 2'd3) ? cur_baddr[15:12] :
                          (nib == 2'd2) ? cur_baddr[11:8]  :
                          (nib == 2'd1) ? cur_baddr[7:4]   : cur_baddr[3:0];

    always @* begin
        nph     = 2'b11;
        nrw     = 1'b1;
        nad_oe  = 1'b0;
        nad_out = 4'h0;

        if (!halted_q) begin
            case (state)
                S_BUS_SP: begin
                    nph     = 2'b11;
                    nrw     = 1'b0;
                    nad_oe  = 1'b1;
                    nad_out = {2'b00, bus_space};
                end
                S_BUS_ADDR: begin
                    nph     = nib[1] ? 2'b10 : 2'b01;
                    nrw     = nib[0];
                    nad_oe  = 1'b1;
                    nad_out = addr_nib;
                end
                S_BUS_DATA: begin
                    nph     = 2'b00;
                    nrw     = !bus_wr_q;
                    nad_oe  = bus_wr_q;
                    nad_out = op_b[3:0];
                end
                default: ;
            endcase
        end
    end

    wire [7:0] dsp_m1 = dsp - 8'd1;
    wire [7:0] dsp_m2 = dsp - 8'd2;
    wire [7:0] rsp_m1 = rsp - 8'd1;

    wire io_rd_active  = !halted_q && (state == S_IO_RD);
    wire io_wr_active  = !halted_q && (state == S_IO_WR);
    wire rd_small      = (op_a[15:8] == 8'h00);
    wire wr_small      = (T[15:8] == 8'h00);

    wire pop_uart_rx   = io_rd_active && rd_small &&
                         ((op_a[7:0] == 8'he0 && sr_rx_full) ||
                          (op_a[7:0] == 8'hc1 && ioa == 4'h9 && sr_rx_full));
    wire want_ring_rx  = io_rd_active && rd_small &&
                         (op_a[7:0] == 8'hc1) && (ioa == 4'h1);
    wire pop_qdx       = io_rd_active && rd_small &&
                         (op_a[7:0] == 8'hc1) && (ioa == 4'ha);
    wire pop_qdy       = io_rd_active && rd_small &&
                         (op_a[7:0] == 8'hc1) && (ioa == 4'hb);
    wire pop_btn       = io_rd_active && rd_small &&
                         (op_a[7:0] == 8'hc1) && (ioa == 4'hd);

    wire start_uart_tx = io_wr_active && wr_small && (T[7:0] == 8'hf1) && !sr_tx_busy;
    wire start_ser_tx  = io_wr_active && wr_small && (T[7:0] == 8'hc1) && (ioa == 4'h9) && !sr_tx_busy;
    wire wr_ser_cfg    = io_wr_active && wr_small && (T[7:0] == 8'hc1) && (ioa == 4'h8);
    wire want_ring_tx  = io_wr_active && wr_small && (T[7:0] == 8'hc1) &&
                         ((ioa == 4'h2) || (ioa == 4'h3));

    assign tap_rx_ready = want_ring_rx;
    assign tap_tx_valid = want_ring_tx;
    assign tap_tx_last  = (ioa == 4'h3);
    assign tap_tx_data  = res;

    // ------------------------------------------------- sequential logic
    always @(posedge clk) begin
        if (rst) begin
            state      <= S_FETCH;
            ret_state  <= S_LATCH_IR;
            halted_q   <= 1'b0;
            exec_q     <= 1'b0;
            bus_asrc   <= AS_PC;
            bus_wr_q   <= 1'b0;
            bus_space  <= SP_MEM;
            stk_idx    <= 8'd0;

            pc         <= {nad, pc[15:4]};
            T          <= 16'h0000;
            R          <= 16'h0000;
            dsp        <= 8'd0;
            rsp        <= 8'd0;
            ioa        <= 4'd0;
            ir         <= 16'h0000;
            op_a       <= 16'h0000;
            op_b       <= 16'h0000;
            res        <= 16'h0000;
            nib        <= 2'd0;
            carry_q    <= 1'b0;
            eq_q       <= 1'b0;
            sh_cnt     <= 6'd0;

            gpio_out    <= 19'd0;
            gpio_oe     <= 19'd0;
            ser_mode    <= (gpio_pin[18:17] == 2'b00) ? 2'b00 : 2'b11;
            quad_en     <= 1'b0;
            am_arm      <= 1'b0;
            baud_div    <= 8'd0;
            sr_rx_sh    <= 16'h0000;
            sr_rx_buf   <= 16'h0000;
            sr_rx_full  <= 1'b0;
            sr_rx_hold  <= 8'h00;
            sr_rx_hfull <= 1'b0;
            sr_rx_cnt   <= 5'd0;
            sr_rx_baud  <= 8'd0;
            rx_par      <= 1'b0;
            sr_tx_sh    <= 16'hffff;
            sr_tx_busy  <= 1'b0;
            sr_tx_cnt   <= 5'd0;
            sr_tx_baud  <= 8'd0;
            c_sync      <= 3'b111;
            d_sync      <= 2'b11;
            mxa_s       <= 2'd0;
            mxb_s       <= 2'd0;
            mya_s       <= 2'd0;
            myb_s       <= 2'd0;
            btn_s       <= 2'd0;
            qx_prev     <= 2'd0;
            qy_prev     <= 2'd0;
            qdx         <= 8'd0;
            qdy         <= 8'd0;
            btn_head    <= 1'b0;
            btn_tail    <= 1'b0;
            btn_cnt     <= 2'd0;
            tmr         <= 16'd0;
        end else begin
            exec_q  <= 1'b0;
            tmr     <= tmr + 16'd1;

            c_sync  <= {c_sync[1:0], gpio_pin[0]};
            d_sync  <= {d_sync[0],   gpio_pin[1]};
            mxa_s   <= {mxa_s[0],    gpio_pin[2]};
            mxb_s   <= {mxb_s[0],    gpio_pin[3]};
            mya_s   <= {mya_s[0],    gpio_pin[4]};
            myb_s   <= {myb_s[0],    gpio_pin[5]};
            btn_s   <= {btn_s[0],    gpio_pin[6]};
            qx_prev <= x_now;
            qy_prev <= y_now;

            if (pop_qdx) begin
                qdx <= x_step ? (x_dir ? 8'h01 : 8'hff) : 8'h00;
            end else if (x_step) begin
                if (x_dir && qdx != 8'h7f)       qdx <= qdx + 8'd1;
                else if (!x_dir && qdx != 8'h80) qdx <= qdx - 8'd1;
            end

            if (pop_qdy) begin
                qdy <= y_step ? (y_dir ? 8'h01 : 8'hff) : 8'h00;
            end else if (y_step) begin
                if (y_dir && qdy != 8'h7f)       qdy <= qdy + 8'd1;
                else if (!y_dir && qdy != 8'h80) qdy <= qdy - 8'd1;
            end

            if (!wr_ser_cfg) begin
                case ({pop_btn, b_edge})
                    2'b10: begin
                        if (btn_cnt == 2'd2) begin
                            btn_head <= ~btn_head;
                            btn_cnt  <= 2'd1;
                        end else if (btn_cnt == 2'd1) begin
                            btn_cnt  <= 2'd0;
                        end
                    end
                    2'b01: begin
                        if (btn_cnt == 2'd0) begin
                            btn_head <= b_now;
                            btn_tail <= b_now;
                            btn_cnt  <= 2'd1;
                        end else if (btn_cnt == 2'd1) begin
                            btn_tail <= b_now;
                            btn_cnt  <= 2'd2;
                        end
                    end
                    2'b11: begin
                        btn_tail <= b_now;
                        if (btn_cnt == 2'd1)
                            btn_head <= b_now;
                        else if (btn_cnt == 2'd2)
                            btn_head <= ~btn_head;
                    end
                    default: ;
                endcase

                case ({pop_uart_rx, rx_push8})
                    2'b10: begin
                        if (ser_mode != 2'b10 && sr_rx_hfull) begin
                            sr_rx_buf   <= {8'd0, sr_rx_hold};
                            sr_rx_hfull <= 1'b0;
                        end else begin
                            sr_rx_full  <= 1'b0;
                            sr_rx_hfull <= 1'b0;
                        end
                    end
                    2'b01: begin
                        if (!sr_rx_full) begin
                            sr_rx_buf   <= {8'd0, sr_rx_sh[7:0]};
                            sr_rx_full  <= 1'b1;
                        end else begin
                            sr_rx_hold  <= sr_rx_sh[7:0];
                            sr_rx_hfull <= 1'b1;
                        end
                    end
                    2'b11: begin
                        if (ser_mode != 2'b10 && sr_rx_hfull) begin
                            sr_rx_buf  <= {8'd0, sr_rx_hold};
                            sr_rx_hold <= sr_rx_sh[7:0];
                        end else begin
                            sr_rx_buf  <= {8'd0, sr_rx_sh[7:0]};
                            sr_rx_full <= 1'b1;
                        end
                    end
                    default: ;
                endcase
            end

            if (wr_ser_cfg) begin
                ser_mode    <= res[1:0];
                quad_en     <= res[2];
                am_arm      <= res[3];
                baud_div    <= res[11:4];
                sr_rx_cnt   <= 5'd0;
                sr_rx_baud  <= 8'd0;
                sr_rx_full  <= 1'b0;
                sr_rx_hfull <= 1'b0;
                if (ser_mode != res[1:0]) begin
                    sr_tx_busy <= 1'b0;
                    sr_tx_cnt  <= 5'd0;
                end
                if (!res[2]) begin
                    qdx     <= 8'd0;
                    qdy     <= 8'd0;
                    btn_cnt <= 2'd0;
                end else if (!quad_en) begin
                    btn_s    <= {2{gpio_pin[6]}};
                    btn_tail <= gpio_pin[6];
                    btn_head <= 1'b0;
                    btn_cnt  <= 2'd0;
                end
            end else begin
                case (ser_mode)
                    2'b00: begin
                        if (sr_rx_cnt == 5'd0) begin
                            if (!uart_rxd) begin
                                if (baud_div == 8'd0) begin
                                    sr_rx_cnt  <= 5'd1;
                                    sr_rx_baud <= 8'd0;
                                end else if (sr_rx_baud == {1'b0, baud_div[7:1]}) begin
                                    sr_rx_cnt  <= 5'd1;
                                    sr_rx_baud <= baud_div;
                                end else begin
                                    sr_rx_baud <= sr_rx_baud + 8'd1;
                                end
                            end else begin
                                sr_rx_baud <= 8'd0;
                            end
                        end else if (sr_rx_baud != 8'd0) begin
                            sr_rx_baud <= sr_rx_baud - 8'd1;
                        end else if (sr_rx_cnt <= 5'd8) begin
                            sr_rx_sh[7:0] <= {uart_rxd, sr_rx_sh[7:1]};
                            sr_rx_cnt     <= sr_rx_cnt + 5'd1;
                            sr_rx_baud    <= baud_div;
                        end else begin
                            sr_rx_cnt  <= 5'd0;
                            sr_rx_baud <= 8'd0;
                        end
                    end

                    2'b01: begin
                        if (sclk_fall) begin
                            sr_rx_baud <= 8'd0;
                            if (sr_rx_cnt == 5'd0) begin
                                if (!sdat_sync) sr_rx_cnt <= 5'd1;
                            end else if (sr_rx_cnt <= 5'd8) begin
                                sr_rx_sh[7:0] <= {sdat_sync, sr_rx_sh[7:1]};
                                sr_rx_cnt     <= sr_rx_cnt + 5'd1;
                            end else if (sr_rx_cnt == 5'd9) begin
                                rx_par    <= sdat_sync;
                                sr_rx_cnt <= 5'd10;
                            end else begin
                                sr_rx_cnt <= 5'd0;
                            end
                        end else if (c_sync[1] && sr_rx_cnt != 5'd0) begin
                            if (sr_rx_baud == 8'hff) begin
                                sr_rx_cnt  <= 5'd0;
                                sr_rx_baud <= 8'd0;
                            end else begin
                                sr_rx_baud <= sr_rx_baud + 8'd1;
                            end
                        end
                    end

                    2'b10: begin
                        if (sclk_fall && !sr_tx_busy) begin
                            sr_rx_sh <= {sdat_sync, sr_rx_sh[15:1]};
                            if (am_arm) begin
                                if (({sdat_sync, sr_rx_sh[15:1]} == 16'ha1fe) ||
                                    ({sdat_sync, sr_rx_sh[15:1]} == 16'ha1fb)) begin
                                    am_arm     <= 1'b0;
                                    sr_rx_cnt  <= 5'd0;
                                    sr_rx_buf  <= {sdat_sync, sr_rx_sh[15:1]};
                                    sr_rx_full <= 1'b1;
                                end
                            end else if (sr_rx_cnt == 5'd15) begin
                                sr_rx_cnt  <= 5'd0;
                                sr_rx_buf  <= {sdat_sync, sr_rx_sh[15:1]};
                                sr_rx_full <= 1'b1;
                            end else begin
                                sr_rx_cnt <= sr_rx_cnt + 5'd1;
                            end
                        end
                    end

                    default: ;
                endcase

                if (start_uart_tx || (start_ser_tx && ser_mode == 2'b00)) begin
                    sr_tx_sh   <= {6'h3f, 1'b1, res[7:0], 1'b0};
                    sr_tx_cnt  <= 5'd10;
                    sr_tx_baud <= baud_div;
                    sr_tx_busy <= 1'b1;
                end else if (start_ser_tx && ser_mode == 2'b10) begin
                    sr_tx_sh   <= res;
                    sr_tx_cnt  <= 5'd16;
                    sr_tx_busy <= 1'b1;
                end else if (sr_tx_busy) begin
                    if (ser_mode == 2'b00) begin
                        if (sr_tx_baud != 8'd0) begin
                            sr_tx_baud <= sr_tx_baud - 8'd1;
                        end else if (sr_tx_cnt == 5'd1) begin
                            sr_tx_busy <= 1'b0;
                            sr_tx_cnt  <= 5'd0;
                        end else begin
                            sr_tx_sh   <= {1'b1, sr_tx_sh[15:1]};
                            sr_tx_cnt  <= sr_tx_cnt - 5'd1;
                            sr_tx_baud <= baud_div;
                        end
                    end else if (ser_mode == 2'b10 && sclk_fall) begin
                        if (sr_tx_cnt == 5'd1) begin
                            sr_tx_busy <= 1'b0;
                            sr_tx_cnt  <= 5'd0;
                        end else begin
                            sr_tx_sh  <= {1'b0, sr_tx_sh[15:1]};
                            sr_tx_cnt <= sr_tx_cnt - 5'd1;
                        end
                    end
                end
            end

            // --------------- Nibble-serial 16-bit Hexaforth CPU (vm_step.h)
            if (!halted_q) begin
                case (state)
                    S_FETCH: begin
                        bus_wr_q  <= 1'b0;
                        bus_space <= SP_MEM;
                        bus_asrc  <= AS_PC;
                        ret_state <= S_LATCH_IR;
                        state     <= S_BUS_SP;
                    end

                    S_LATCH_IR: begin
                        ir <= op_b;
                        if (op_b == 16'h0000) begin
                            halted_q <= 1'b1;
                        end else begin
                            exec_q <= 1'b1;
                            state  <= S_DECODE;
                        end
                    end

                    S_DECODE: begin
                        if (is_var) begin
                            if (!ir[14]) begin
                                // Variable fetch: push old T first if dsp >= 1.
                                if (dsp >= 8'd1) begin
                                    bus_wr_q  <= 1'b1;
                                    bus_space <= SP_DST;
                                    bus_asrc  <= AS_STK;
                                    stk_idx   <= dsp_m1;
                                    op_b      <= T;
                                    ret_state <= S_VAR_RD;
                                    state     <= S_BUS_SP;
                                end else begin
                                    state <= S_VAR_RD;
                                end
                            end else begin
                                // Variable store: write T to [vaddr], then pop T.
                                bus_wr_q  <= 1'b1;
                                bus_space <= SP_MEM;
                                bus_asrc  <= AS_VADDR;
                                op_b      <= T;
                                pc        <= pc_inc;
                                dsp       <= dsp_m1;
                                if (dsp >= 8'd2) begin
                                    stk_idx   <= dsp_m2;
                                    ret_state <= S_POP_T;
                                end else begin
                                    ret_state <= S_FETCH;
                                end
                                state <= S_BUS_SP;
                            end
                        end else if (is_lit) begin
                            if (!ir[14]) begin
                                res <= lit16;
                                if (dsp >= 8'd1) begin
                                    bus_wr_q  <= 1'b1;
                                    bus_space <= SP_DST;
                                    bus_asrc  <= AS_STK;
                                    stk_idx   <= dsp_m1;
                                    op_b      <= T;
                                    ret_state <= S_LIT_DONE;
                                    state     <= S_BUS_SP;
                                end else begin
                                    T     <= lit16;
                                    dsp   <= 8'd1;
                                    pc    <= pc_inc;
                                    state <= S_FETCH;
                                end
                            end else begin
                                op_a    <= lit16;
                                carry_q <= 1'b0;
                                nib     <= 2'd0;
                                state   <= S_ALU_NIB;
                            end
                        end else if (op_type == 2'd0) begin
                            pc    <= br_tgt;
                            state <= S_FETCH;
                        end else if (op_type == 2'd1) begin
                            pc  <= (T == 16'd0) ? br_tgt : pc_inc;
                            dsp <= dsp_m1;
                            if (dsp >= 8'd2) begin
                                bus_wr_q  <= 1'b0;
                                bus_space <= SP_DST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= dsp_m2;
                                ret_state <= S_RES_DLAT;
                                state     <= S_BUS_SP;
                            end else begin
                                state <= S_FETCH;
                            end
                        end else if (op_type == 2'd2) begin
                            if (rsp >= 8'd1) begin
                                bus_wr_q  <= 1'b1;
                                bus_space <= SP_RST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= rsp_m1;
                                op_b      <= R;
                                ret_state <= S_CALL_DONE;
                                state     <= S_BUS_SP;
                            end else begin
                                R     <= pc_inc;
                                rsp   <= 8'd1;
                                pc    <= br_tgt;
                                state <= S_FETCH;
                            end
                        end else begin
                            // ALU instruction: resolve IN into op_a first.
                            case (in_mux)
                                2'd0: begin
                                    if (dsp >= 8'd2) begin
                                        bus_wr_q  <= 1'b0;
                                        bus_space <= SP_DST;
                                        bus_asrc  <= AS_STK;
                                        stk_idx   <= dsp_m2;
                                        ret_state <= S_IN_MEM_DONE;
                                        state     <= S_BUS_SP;
                                    end else begin
                                        op_a  <= 16'h0000;
                                        op_b  <= 16'h0000;
                                        state <= S_SIDE_N;
                                    end
                                end
                                2'd1: begin
                                    op_a  <= T;
                                    state <= op_uses_n ? S_NEED_N : S_SIDE_N;
                                end
                                2'd2: begin
                                    bus_wr_q  <= 1'b0;
                                    bus_space <= SP_MEM;
                                    bus_asrc  <= AS_T;
                                    ret_state <= S_IN_MEM_DONE;
                                    state     <= S_BUS_SP;
                                end
                                2'd3: begin
                                    op_a  <= R;
                                    state <= op_uses_n ? S_NEED_N : S_SIDE_N;
                                end
                            endcase
                        end
                    end

                    S_VAR_RD: begin
                        bus_wr_q  <= 1'b0;
                        bus_space <= SP_MEM;
                        bus_asrc  <= AS_VADDR;
                        ret_state <= S_VAR_DONE;
                        state     <= S_BUS_SP;
                    end

                    S_VAR_DONE: begin
                        T     <= op_b;
                        dsp   <= dsp + 8'd1;
                        pc    <= pc_inc;
                        state <= S_FETCH;
                    end

                    S_LIT_DONE: begin
                        T     <= res;
                        dsp   <= dsp + 8'd1;
                        pc    <= pc_inc;
                        state <= S_FETCH;
                    end

                    S_POP_T: begin
                        bus_wr_q  <= 1'b0;
                        bus_space <= SP_DST;
                        bus_asrc  <= AS_STK;
                        ret_state <= S_RES_DLAT;
                        state     <= S_BUS_SP;
                    end

                    S_CALL_DONE: begin
                        R     <= pc_inc;
                        rsp   <= rsp + 8'd1;
                        pc    <= br_tgt;
                        state <= S_FETCH;
                    end

                    S_IN_MEM_DONE: begin
                        op_a <= op_b;
                        if (in_mux != 2'd0 && op_uses_n)
                            state <= S_NEED_N;
                        else
                            state <= S_SIDE_N;
                    end

                    S_NEED_N: begin
                        if (dsp >= 8'd2) begin
                            bus_wr_q  <= 1'b0;
                            bus_space <= SP_DST;
                            bus_asrc  <= AS_STK;
                            stk_idx   <= dsp_m2;
                            ret_state <= S_SIDE_N;
                            state     <= S_BUS_SP;
                        end else begin
                            op_b  <= 16'h0000;
                            state <= S_SIDE_N;
                        end
                    end

                    // Handle ALU_T_N (T->DS[SP-2]) and ALU_SWAP_IN (T<->DS[SP-2]).
                    S_SIDE_N: begin
                        if (c_t2n) begin
                            res <= op_b; // save old N across stack write
                            if (dsp >= 8'd2) begin
                                bus_wr_q  <= 1'b1;
                                bus_space <= SP_DST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= dsp_m2;
                                op_b      <= T;
                                ret_state <= S_SIDE_DONE;
                                state     <= S_BUS_SP;
                            end else begin
                                if (c_swap) T <= op_b;
                                res   <= op_a;
                                state <= S_PUSH_D;
                            end
                        end else begin
                            state <= S_ALU_RUN;
                        end
                    end

                    S_SIDE_DONE: begin
                        if (c_swap) T <= res;
                        res   <= op_a;
                        state <= S_PUSH_D;
                    end

                    S_ALU_RUN: begin
                        // op_a holds IN, op_b holds N.
                        case (alu_op)
                            4'd0: begin
                                res   <= op_a;
                                state <= S_PUSH_D;
                            end
                            4'd3, 4'd4, 4'd5, 4'd6, 4'd8: begin
                                carry_q <= 1'b0;
                                eq_q    <= 1'b1;
                                nib     <= 2'd0;
                                state   <= S_ALU_NIB;
                            end
                            4'd7: begin
                                res   <= 16'h0000;
                                state <= S_MUL_CHK;
                            end
                            4'd9, 4'd10, 4'd11: begin
                                carry_q <= 1'b1;
                                eq_q    <= 1'b1;
                                nib     <= 2'd0;
                                state   <= S_ALU_NIB;
                            end
                            4'd12, 4'd13: begin
                                res    <= op_a;
                                sh_cnt <= T[5:0];
                                state  <= S_SHIFT;
                            end
                            4'd14: begin
                                bus_wr_q  <= 1'b0;
                                bus_space <= SP_MEM;
                                bus_asrc  <= AS_OPA;
                                ret_state <= S_LOAD_DONE;
                                state     <= S_BUS_SP;
                            end
                            default: begin
                                state <= S_IO_RD;
                            end
                        endcase
                    end

                    S_LOAD_DONE: begin
                        res   <= op_b;
                        state <= S_PUSH_D;
                    end

                    S_ALU_NIB: begin
                        res     <= {alu_nib, res[15:4]};
                        carry_q <= add5[4];
                        eq_q    <= eq_next;
                        if (nib != 2'd3) begin
                            nib <= nib + 2'd1;
                        end else begin
                            nib <= 2'd0;
                            if (is_lit) begin
                                T     <= {alu_nib, res[15:4]};
                                pc    <= pc_inc;
                                state <= S_FETCH;
                            end else begin
                                if (is_cmp_nib)
                                    res <= {16{cmp_flag}};
                                state <= S_PUSH_D;
                            end
                        end
                    end

                    S_SHIFT: begin
                        if ((sh_cnt == 6'd0) || (res == 16'h0000)) begin
                            state <= S_PUSH_D;
                        end else begin
                            sh_cnt <= sh_cnt - 6'd1;
                            res    <= (alu_op == 4'd12) ? {1'b0, res[15:1]} : {res[14:0], 1'b0};
                        end
                    end

                    S_MUL_CHK: begin
                        if (op_b == 16'h0000 || op_a == 16'h0000) begin
                            state <= S_PUSH_D;
                        end else if (!op_b[0]) begin
                            op_a <= {op_a[14:0], 1'b0};
                            op_b <= {1'b0, op_b[15:1]};
                        end else begin
                            carry_q <= 1'b0;
                            nib     <= 2'd0;
                            state   <= S_MUL_ADD;
                        end
                    end

                    S_MUL_ADD: begin
                        res     <= {alu_nib, res[15:4]};
                        carry_q <= add5[4];
                        if (nib != 2'd3) begin
                            nib <= nib + 2'd1;
                        end else begin
                            nib   <= 2'd0;
                            op_a  <= {op_a[14:0], 1'b0};
                            op_b  <= {1'b0, op_b[15:1]};
                            state <= S_MUL_CHK;
                        end
                    end

                    S_IO_RD: begin
                        if (rd_small && op_a[7:0] == 8'he0 && !sr_rx_full) begin
                            // Wait for UART RX byte.
                        end else if (want_ring_rx && !tap_rx_valid) begin
                            // Wait for incoming ring parcel.
                        end else begin
                            res <= 16'h0000;
                            if (rd_small) begin
                                case (op_a[7:0])
                                    8'he0: res <= sr_rx_buf;
                                    8'he1: res <= {16{sr_rx_full}};
                                    8'he2: res <= tmr;
                                    8'hd0: res <= {8'h00, dsp};
                                    8'hd1: res <= {8'h00, rsp};
                                    8'hc1: begin
                                        case (ioa)
                                            4'h0: res <= {my_id, 9'd0, tap_tx_ready, tap_rx_last, tap_rx_valid};
                                            4'h1: res <= tap_rx_data;
                                            4'h4: res <= gpio_pin[15:0];
                                            4'h5: res <= gpio_oe[15:0];
                                            4'h6: res <= {13'd0, gpio_pin[18:16]};
                                            4'h7: res <= {13'd0, gpio_oe[18:16]};
                                            4'h8: res <= {11'd0, am_arm, btn_nz, quad_nz, sr_tx_busy, sr_rx_full};
                                            4'h9: res <= sr_rx_buf;
                                            4'ha: res <= {{8{qdx[7]}}, qdx};
                                            4'hb: res <= {{8{qdy[7]}}, qdy};
                                            4'hc: res <= tmr;
                                            4'hd: res <= {15'd0, btn_head};
                                            default: res <= 16'h0000;
                                        endcase
                                    end
                                    default: res <= 16'h0000;
                                endcase
                            end
                            state <= S_PUSH_D;
                        end
                    end

                    // vm_step.h lines 108..119: RETURN(R), SP += dstack,
                    // if (dstack > 0) DS(SP-2) = T.
                    S_PUSH_D: begin
                        pc  <= ret_bit ? R : pc_inc;
                        dsp <= dsp + d_delta;
                        if (dfield == 2'd1 && dsp >= 8'd1) begin
                            bus_wr_q  <= 1'b1;
                            bus_space <= SP_DST;
                            bus_asrc  <= AS_STK;
                            stk_idx   <= dsp_m1;
                            op_b      <= T;
                            ret_state <= S_PUSH_R;
                            state     <= S_BUS_SP;
                        end else begin
                            state <= S_PUSH_R;
                        end
                    end

                    // RSP += rstack; if (rstack > 0) RS(RSP-2) = R.
                    S_PUSH_R: begin
                        rsp <= rsp + r_delta;
                        if (rfield == 2'd1 && rsp >= 8'd1) begin
                            bus_wr_q  <= 1'b1;
                            bus_space <= SP_RST;
                            bus_asrc  <= AS_STK;
                            stk_idx   <= rsp_m1;
                            op_b      <= R;
                            ret_state <= S_OUT_MUX;
                            state     <= S_BUS_SP;
                        end else begin
                            state <= S_OUT_MUX;
                        end
                    end

                    // vm_step.h lines 121..145: out_mux routing.
                    S_OUT_MUX: begin
                        case (out_mux)
                            2'd0: begin // OUTPUT_T
                                T     <= res;
                                state <= S_RES_R;
                            end
                            2'd1: begin // OUTPUT_R
                                R <= res;
                                if (d_neg && dsp >= 8'd1) begin
                                    bus_wr_q  <= 1'b0;
                                    bus_space <= SP_DST;
                                    bus_asrc  <= AS_STK;
                                    stk_idx   <= dsp_m1;
                                    ret_state <= S_RES_DLAT;
                                    state     <= S_BUS_SP;
                                end else begin
                                    state <= S_FETCH;
                                end
                            end
                            2'd2: begin // OUTPUT_IO_T
                                state <= S_IO_WR;
                            end
                            2'd3: begin // OUTPUT_MEM_T
                                bus_wr_q  <= 1'b1;
                                bus_space <= SP_MEM;
                                bus_asrc  <= AS_T;
                                op_b      <= res;
                                ret_state <= S_RES_D;
                                state     <= S_BUS_SP;
                            end
                        endcase
                    end

                    S_IO_WR: begin
                        if (wr_small && T[7:0] == 8'hf1 && sr_tx_busy) begin
                            // Wait for UART TX.
                        end else if (want_ring_tx && !tap_tx_ready) begin
                            // Wait for ring TX.
                        end else if (wr_small && T[7:0] == 8'hc1 &&
                                     (ioa == 4'h9) && sr_tx_busy) begin
                            // Wait for serial TX.
                        end else if (wr_small && T[7:0] == 8'hd0) begin
                            // IO_SP (vm.c line 387): flush T if !d_neg, set SP=OUT, load T.
                            if (!d_neg && dsp >= 8'd1) begin
                                bus_wr_q  <= 1'b1;
                                bus_space <= SP_DST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= dsp_m1;
                                op_b      <= T;
                                ret_state <= S_SP_SET;
                                state     <= S_BUS_SP;
                            end else begin
                                state <= S_SP_SET;
                            end
                        end else if (wr_small && T[7:0] == 8'hd1) begin
                            // IO_RSP (vm.c line 393): flush R if !r_neg, set RSP=OUT, load R.
                            if (!r_neg && rsp >= 8'd1) begin
                                bus_wr_q  <= 1'b1;
                                bus_space <= SP_RST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= rsp_m1;
                                op_b      <= R;
                                ret_state <= S_SP_SET;
                                state     <= S_BUS_SP;
                            end else begin
                                state <= S_SP_SET;
                            end
                        end else begin
                            if (wr_small) begin
                                case (T[7:0])
                                    8'hc0: ioa <= res[3:0];
                                    8'hc1: begin
                                        case (ioa)
                                            4'h4: gpio_out[15:0]  <= res;
                                            4'h5: gpio_oe[15:0]   <= res;
                                            4'h6: gpio_out[18:16] <= res[2:0];
                                            4'h7: gpio_oe[18:16]  <= res[2:0];
                                            default: ;
                                        endcase
                                    end
                                    default: ;
                                endcase
                            end
                            state <= S_RES_D;
                        end
                    end

                    S_SP_SET: begin
                        if (T[0] == 1'b0) begin // 0xd0: IO_SP
                            dsp <= res[7:0];
                            if (res[7:0] >= 8'd1) begin
                                bus_wr_q  <= 1'b0;
                                bus_space <= SP_DST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= res[7:0] - 8'd1;
                                ret_state <= S_SP_LOAD;
                                state     <= S_BUS_SP;
                            end else begin
                                state <= S_RES_R;
                            end
                        end else begin // 0xd1: IO_RSP
                            rsp <= res[7:0];
                            if (res[7:0] >= 8'd1) begin
                                bus_wr_q  <= 1'b0;
                                bus_space <= SP_RST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= res[7:0] - 8'd1;
                                ret_state <= S_SP_LOAD;
                                state     <= S_BUS_SP;
                            end else begin
                                state <= S_RES_D;
                            end
                        end
                    end

                    S_SP_LOAD: begin
                        if (T[0] == 1'b0) begin
                            T     <= op_b;
                            state <= S_RES_R;
                        end else begin
                            R     <= op_b;
                            // Do not re-run S_RES_R after IO_RSP just set R;
                            // only resolve_dstack if d_neg!
                            if (d_neg && dsp >= 8'd1) begin
                                bus_wr_q  <= 1'b0;
                                bus_space <= SP_DST;
                                bus_asrc  <= AS_STK;
                                stk_idx   <= dsp_m1;
                                ret_state <= S_RES_DLAT;
                                state     <= S_BUS_SP;
                            end else begin
                                state <= S_FETCH;
                            end
                        end
                    end

                    S_RES_D: begin
                        if (d_neg && dsp >= 8'd1) begin
                            bus_wr_q  <= 1'b0;
                            bus_space <= SP_DST;
                            bus_asrc  <= AS_STK;
                            stk_idx   <= dsp_m1;
                            ret_state <= S_RES_DLAT;
                            state     <= S_BUS_SP;
                        end else begin
                            state <= S_RES_R;
                        end
                    end

                    S_RES_DLAT: begin
                        T <= op_b;
                        if (!is_lit && op_type == 2'd3 && out_mux != 2'd1 &&
                            !(out_mux == 2'd2 && wr_small && T[7:0] == 8'hd1))
                            state <= S_RES_R;
                        else
                            state <= S_FETCH;
                    end

                    S_RES_R: begin
                        if (r_neg && rsp >= 8'd1) begin
                            bus_wr_q  <= 1'b0;
                            bus_space <= SP_RST;
                            bus_asrc  <= AS_STK;
                            stk_idx   <= rsp_m1;
                            ret_state <= S_RES_RLAT;
                            state     <= S_BUS_SP;
                        end else begin
                            state <= S_FETCH;
                        end
                    end

                    S_RES_RLAT: begin
                        R     <= op_b;
                        state <= S_FETCH;
                    end

                    S_BUS_SP: begin
                        nib   <= (cur_baddr[15:8] != 8'h00) ? 2'd3 :
                                 (cur_baddr[7:4]  != 4'h0)  ? 2'd1 : 2'd0;
                        state <= S_BUS_ADDR;
                    end

                    S_BUS_ADDR: begin
                        if (nib != 2'd0) begin
                            nib <= nib - 2'd1;
                        end else begin
                            nib   <= 2'd0;
                            state <= S_BUS_DATA;
                        end
                    end

                    S_BUS_DATA: begin
                        op_b <= {bus_wr_q ? 4'h0 : nad, op_b[15:4]};
                        if (nib != 2'd3) begin
                            nib <= nib + 2'd1;
                        end else begin
                            nib   <= 2'd0;
                            state <= ret_state;
                        end
                    end
                endcase
            end
        end
    end
endmodule
