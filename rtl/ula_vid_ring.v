// ula_vid_ring.v - 40-pin plastic DIP Video and 2-bit Parcel Ring Companion
// ULA (38 signal pins plus VCC and GND, zero internal RAM blocks).
//
// Divides the crystal input (dot_clk) by DIV onto clk_out (DIV = 4 for
// 3.92 MHz DRAM from a 15.6672 MHz crystal or 7.83 MHz SRAM with PIX_DIV = 2
// from a 31.3344 MHz crystal; DIV = 13 for 1.205 MHz two-phase DRAM from
// 15.6672 MHz), scans the 512 by 342 monochrome display from 0x8000 in main
// memory onto hsync, vsync, vde and vid_px at 60.15 Hz, and hosts the 10-pin
// 2-bit parcel ring across the shared 16-bit multiplexed AD[15:0] bus.
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//   16  ad[15:0]                       multiplexed address and data bus
//    5  ale, dev_n, we_n, wait_n, rx_avail
//    4  hsync, vsync, vde, vid_px      512 by 342 @ 60.15 Hz CRT video
//    5  rout_d[1:0], rout_last, rout_valid, rout_ready
//    5  rin_d[1:0], rin_last, rin_valid, rin_ready
//    3  dot_clk, clk_out, rst_n
//
// I/O map when dev_n is low during ALE:
//   0x05f0..0x05f7  parcel-ring host cells (forth/ring.fs, forth/ring-disk.fs)
//   0xffe0          console RX byte pop (port 0xe0)
//   0xfff1          console TX byte push (port 0xf1)
// rx_avail outputs live console RX status directly for port 0xe1 (key?).

module ula_vid_ring #(
    parameter       DIV     = 4,
    parameter       PIX_DIV = 1,
    parameter [3:0] TERM_ID = 4'd1
) (
    input  wire        dot_clk,
    output wire        clk_out,
    input  wire        rst_n,

    inout  wire [15:0] ad,
    output wire        ale,
    input  wire        dev_n,
    input  wire        we_n,
    output wire        wait_n,
    output wire        rx_avail,

    output reg         hsync,
    output reg         vsync,
    output reg         vde,
    output wire        vid_px,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output reg         rin_ready
);
    wire rst = !rst_n;

    // ---------------------------------------- crystal divider and bus phases
    // Keep ale = 0 across both div_cnt == DIV_LAST and div_cnt == 0 so AD[15:0]
    // data and wait_n remain stable across posedge clk_out:
    //   DIV = 4:  div_cnt 0 hold, 1 CPU ALE, 2..3 CPU data (clk_out high 0..1)
    //   DIV = 13: div_cnt 0 hold, 1..2 video ALE, 3..4 video data (clk_out
    //             high 0..4), 5..6 CPU ALE, 7..12 CPU data (clk_out low 5..12)
    localparam MUX13 = (DIV >= 13);
    localparam [3:0] DIV_LAST = DIV - 1;
    localparam [3:0] CLK_FALL = MUX13 ? 4'd4 : 4'd1;

    reg [3:0] div_cnt;
    reg       clk_reg;
    reg       pix_tog;
    reg       rst_d;
    assign clk_out = clk_reg;

    wire sys_end  = (div_cnt == DIV_LAST);
    wire pix_step = (PIX_DIV == 1) ? 1'b1 : pix_tog;

    // ----------------------------------- 512 x 342 @ 60.15 Hz video scanout
    reg [9:0]  hx;
    reg [8:0]  vy;
    reg [15:0] vbuf;
    reg [15:0] sr;
    reg [8:0]  req_vy;
    reg [4:0]  req_col;
    reg        want_vbuf;

    wire [8:0]  vy_next = (vy == 9'd369) ? 9'd0 : (vy + 9'd1);
    wire [15:0] vaddr   = {2'b10, req_vy, req_col};

    // Registered CPU I/O selection and cycle-steal wait flag, held stable
    // across sys_end and posedge clk_out and updated at div_cnt == 0.
    reg       io_sel_q;
    reg       io_we_q;
    reg       io_con_q;
    reg       io_ring_q;
    reg [2:0] io_reg_q;
    reg       io_f1_q;
    reg       v_wait_q;

    wire v_phase13 = MUX13 && v_wait_q && (div_cnt >= 4'd1) && (div_cnt <= 4'd4);
    wire v_steal   = !MUX13 && v_wait_q;
    wire v_bus     = MUX13 ? v_phase13 : v_steal;

    wire ale_vid13 = v_phase13 && (div_cnt <= 4'd2);
    wire ale_cpu13 = (div_cnt == 4'd5) || (div_cnt == 4'd6);
    wire ale_norm  = (div_cnt == 4'd1);
    assign ale     = !rst && (MUX13 ? (ale_vid13 || ale_cpu13) : ale_norm);

    wire ale_fall_cpu = MUX13 ? (div_cnt == 4'd6) : (div_cnt == 4'd1);
    wire v_latch_edge = MUX13 ? (v_phase13 && (div_cnt == 4'd4))
                              : (v_steal && (div_cnt == 4'd3));

    assign vid_px = vde ? sr[0] : 1'b0;

    wire [15:0] ad_pins = ad;

    always @(posedge dot_clk) begin
        if (rst) begin
            if (!rst_d) begin
                rst_d   <= 1'b1;
                div_cnt <= 4'd0;
                clk_reg <= 1'b0;
            end else if (sys_end) begin
                div_cnt <= 4'd0;
                clk_reg <= 1'b1;
            end else begin
                div_cnt <= div_cnt + 4'd1;
                if (div_cnt == CLK_FALL)
                    clk_reg <= 1'b0;
            end
            pix_tog   <= 1'b0;
            hx        <= 10'd640;
            vy        <= 9'd369;
            vbuf      <= 16'd0;
            sr        <= 16'd0;
            req_vy    <= 9'd0;
            req_col   <= 5'd0;
            want_vbuf <= 1'b0;
            hsync     <= 1'b0;
            vsync     <= 1'b0;
            vde       <= 1'b0;
            io_sel_q  <= 1'b0;
            io_we_q   <= 1'b0;
            io_con_q  <= 1'b0;
            io_ring_q <= 1'b0;
            io_reg_q  <= 3'd0;
            io_f1_q   <= 1'b0;
            v_wait_q  <= 1'b0;
        end else begin
            rst_d   <= 1'b0;
            pix_tog <= !pix_tog;

            if (sys_end) begin
                div_cnt <= 4'd0;
                clk_reg <= 1'b1;
            end else begin
                div_cnt <= div_cnt + 4'd1;
                if (div_cnt == CLK_FALL)
                    clk_reg <= 1'b0;
            end

            // Clear per-cycle I/O select one dot_clk after posedge clk_out,
            // claim video phase/cycle-steal at start of cycle, and latch new
            // CPU I/O decode at ALE fall.
            if (div_cnt == 4'd0) begin
                io_sel_q <= 1'b0;
                v_wait_q <= MUX13 ? want_vbuf : (want_vbuf && !(dev_n && !we_n));
            end else if (ale_fall_cpu) begin
                io_sel_q  <= !dev_n && !v_bus;
                io_we_q   <= !we_n;
                io_con_q  <= (ad_pins[15:5] == 11'h7ff);
                io_ring_q <= (ad_pins[15:3] == 13'h0be);
                io_reg_q  <= ad_pins[2:0];
                io_f1_q   <= (ad_pins[4:0] == 5'h11);
            end

            if (v_latch_edge) begin
                vbuf      <= ad_pins;
                want_vbuf <= 1'b0;
                if (MUX13) v_wait_q <= 1'b0;
            end

            if (pix_step) begin
                if (hx == 10'd703) begin
                    hx  <= 10'd0;
                    vy  <= vy_next;
                    vde <= (vy_next < 9'd342);
                    if (vy_next < 9'd342) begin
                        sr        <= v_latch_edge ? ad_pins : vbuf;
                        req_vy    <= vy_next;
                        req_col   <= 5'd1;
                        want_vbuf <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                    end
                end else begin
                    hx <= hx + 10'd1;
                    if (hx == 10'd511) vde <= 1'b0;

                    if ((hx == 10'd672) && (vy_next < 9'd342)) begin
                        req_vy    <= vy_next;
                        req_col   <= 5'd0;
                        want_vbuf <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                    end else if ((vy < 9'd342) && (hx < 10'd511)) begin
                        if (hx[3:0] == 4'd15) begin
                            sr <= v_latch_edge ? ad_pins : vbuf;
                            if (hx[8:4] < 5'd30) begin
                                req_vy    <= vy;
                                req_col   <= hx[8:4] + 5'd2;
                                want_vbuf <= 1'b1;
                                if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                            end
                        end else begin
                            sr <= {1'b0, sr[15:1]};
                        end
                    end
                end

                hsync <= (hx >= 10'd527) && (hx < 10'd639);
                vsync <= (((hx == 10'd703) ? vy_next : vy) >= 9'd343) &&
                         (((hx == 10'd703) ? vy_next : vy) <  9'd346);
            end
        end
    end

    // ----------------------------- 2-bit parcel ring host (clk_out domain)
    localparam H_IDLE = 3'd0,
               H_ENUM = 3'd1,
               H_KEY  = 3'd2,
               H_DEV  = 3'd3,
               H_EV1  = 3'd4,
               H_EV2  = 3'd5,
               H_EV3  = 3'd6;

    reg [2:0]  rx_mode;
    reg        rx_drop;
    reg [3:0]  station_cnt;
    reg        enum_done;

    reg [13:0] rin_sr;
    reg [2:0]  rin_cnt;

    reg [7:0]  con_q0, con_q1;
    reg [1:0]  con_cnt;
    assign rx_avail = (con_cnt != 2'd0);

    reg [23:0] evq0, evq1, evq2, evq3;
    reg [2:0]  ev_cnt;
    reg [1:0]  ev_word;
    reg [1:0]  ev_in_type;
    reg [6:0]  ev_in_code;

    reg [15:0] dev_rx_d;
    reg        dev_rx_l;
    reg        dev_rx_v;

    reg [15:0] rout_sr;
    reg        rout_l;
    reg [2:0]  rout_cnt;
    reg        rout_busy;

    reg        enum_req;
    reg        enum_step;
    reg        putc_step;
    reg [7:0]  putc_byte;
    reg [1:0]  credit_pend;
    reg        dev_open;

    assign rout_valid = rout_busy;
    assign rout_d     = rout_sr[1:0];
    assign rout_last  = rout_l && (rout_cnt == 3'd7);

    wire        rbeat7    = (rin_cnt == 3'd7);
    wire [15:0] rpkt      = {rin_d, rin_sr};
    wire        is_enum_h = (rpkt[15:12] == 4'hf) && (rpkt[7:0] == 8'h01);
    wire        is_key_h  = (rpkt[15:12] == 4'd0) && (rpkt[7:0] == 8'h11);
    wire        is_ev_h   = (rpkt[15:12] == 4'd0) && (rpkt[7:0] == 8'h20);
    wire        is_dev_h  = (rpkt[15:12] == 4'd0) && !is_key_h && !is_ev_h;

    wire tx_idle  = !rout_busy && !enum_req && !enum_step && !putc_step;
    wire wr_can   = tx_idle && (dev_open || (credit_pend == 2'd0));

    wire [15:0] ev_type_w = {14'd0, evq0[23:22]};
    wire [15:0] ev_code_w = (evq0[21:15] == 7'h7f) ? 16'h0110 : {9'd0, evq0[21:15]};
    wire [15:0] ev_val_w  = {1'b0, evq0[14:0]};
    wire [15:0] ev_cur_w  = (ev_word == 2'd0) ? ev_type_w :
                            (ev_word == 2'd1) ? ev_code_w : ev_val_w;

    wire [15:0] stat_w = {11'd0, dev_rx_v, tx_idle, dev_rx_v,
                          (dev_rx_v && dev_rx_l), dev_rx_v};

    reg [15:0] io_rdata;
    reg        io_ready;
    always @* begin
        io_rdata = 16'd0;
        io_ready = 1'b1;
        if (io_sel_q) begin
            if (io_con_q) begin
                if (io_we_q && io_f1_q) begin
                    io_ready = wr_can && !dev_open;
                end else if (!io_we_q && !io_f1_q) begin
                    io_rdata = {8'd0, con_q0};
                    io_ready = (con_cnt != 2'd0);
                end
            end else if (io_ring_q) begin
                case (io_reg_q)
                    3'd0: begin
                        io_rdata = {station_cnt, enum_done, 11'h267};
                        if (io_we_q) io_ready = wr_can && !dev_open;
                    end
                    3'd1: io_rdata = stat_w;
                    3'd2, 3'd3, 3'd4, 3'd5: begin
                        io_rdata = dev_rx_d;
                        io_ready = io_we_q ? wr_can : dev_rx_v;
                    end
                    3'd6: io_rdata = (ev_cnt != 3'd0) ? 16'hffff : 16'h0000;
                    3'd7: begin
                        io_rdata = ev_cur_w;
                        io_ready = (ev_cnt != 3'd0);
                    end
                endcase
            end
        end
    end

    wire con_pop = io_sel_q && !io_we_q && io_con_q && !io_f1_q && (con_cnt != 2'd0);
    wire con_wr  = io_sel_q &&  io_we_q && io_con_q &&  io_f1_q && wr_can && !dev_open;
    wire dev_pop = io_sel_q && !io_we_q && io_ring_q &&
                   (io_reg_q >= 3'd2) && (io_reg_q <= 3'd5) && dev_rx_v;
    wire dev_wr  = io_sel_q &&  io_we_q && io_ring_q &&
                   (io_reg_q >= 3'd2) && (io_reg_q <= 3'd5) && wr_can;
    wire enum_wr = io_sel_q &&  io_we_q && io_ring_q &&
                   (io_reg_q == 3'd0) && wr_can && !dev_open;
    wire ev_step = io_sel_q && !io_we_q && io_ring_q &&
                   (io_reg_q == 3'd7) && (ev_cnt != 3'd0);
    wire ev_pop  = ev_step && (ev_word == 2'd2);

    wire dev_space     = !dev_rx_v || dev_pop;
    wire want_dev_push = (rx_mode == H_DEV) || ((rx_mode == H_IDLE) && is_dev_h);

    always @* begin
        rin_ready = 1'b1;
        if (rbeat7 && !rx_drop && want_dev_push)
            rin_ready = dev_space;
    end

    wire ad_vid_oe = v_bus && ale;
    wire ad_io_oe  = !v_bus && !ale && io_sel_q && !io_we_q;
    assign ad      = ad_vid_oe ? vaddr : (ad_io_oe ? io_rdata : 16'bz);

    wire v_act_wait = MUX13 && v_phase13;
    wire io_wait    = io_sel_q && !io_ready;
    assign wait_n   = !(v_wait_q || v_act_wait || io_wait);

    wire con_push = rbeat7 && rin_valid && rin_ready && !rx_drop &&
                    (rx_mode == H_KEY) && (con_cnt < 2'd2);
    wire dev_push = rbeat7 && rin_valid && rin_ready && !rx_drop &&
                    want_dev_push;
    wire ev_push  = rbeat7 && rin_valid && rin_ready && !rx_drop &&
                    (rx_mode == H_EV3) && ((ev_cnt < 3'd4) || ev_pop);
    wire [23:0] ev_packed = {ev_in_type, ev_in_code, rpkt[14:0]};

    wire cred_fire = !rout_busy && !enum_step && !putc_step && !enum_req &&
                     !dev_open && (credit_pend != 2'd0) && !con_wr && !dev_wr && !enum_wr;

    always @(posedge clk_out) begin
        if (rst) begin
            rx_mode     <= H_IDLE;
            rx_drop     <= 1'b0;
            station_cnt <= 4'd0;
            enum_done   <= 1'b0;
            rin_sr      <= 14'd0;
            rin_cnt     <= 3'd0;
            con_q0      <= 8'd0;
            con_q1      <= 8'd0;
            con_cnt     <= 2'd0;
            evq0        <= 24'd0;
            evq1        <= 24'd0;
            evq2        <= 24'd0;
            evq3        <= 24'd0;
            ev_cnt      <= 3'd0;
            ev_word     <= 2'd0;
            ev_in_type  <= 2'd0;
            ev_in_code  <= 7'd0;
            dev_rx_d    <= 16'd0;
            dev_rx_l    <= 1'b0;
            dev_rx_v    <= 1'b0;
            rout_sr     <= 16'd0;
            rout_l      <= 1'b0;
            rout_cnt    <= 3'd0;
            rout_busy   <= 1'b0;
            enum_req    <= 1'b1;
            enum_step   <= 1'b0;
            putc_step   <= 1'b0;
            putc_byte   <= 8'd0;
            credit_pend <= 2'd0;
            dev_open    <= 1'b0;
        end else begin
            if (rin_valid && rin_ready) begin
                if (!rbeat7) begin
                    rin_sr  <= {rin_d, rin_sr[13:2]};
                    rin_cnt <= rin_cnt + 3'd1;
                end else begin
                    rin_cnt <= 3'd0;
                    if (rx_drop) begin
                        if (rin_last) rx_drop <= 1'b0;
                    end else begin
                        case (rx_mode)
                            H_IDLE: begin
                                if (!rin_last) begin
                                    if (is_enum_h)     rx_mode <= H_ENUM;
                                    else if (is_key_h) rx_mode <= H_KEY;
                                    else if (is_ev_h && ((ev_cnt < 3'd4) || ev_pop))
                                                       rx_mode <= H_EV1;
                                    else if (is_dev_h) rx_mode <= H_DEV;
                                    else               rx_drop <= 1'b1;
                                end
                            end
                            H_ENUM: begin
                                station_cnt <= rpkt[3:0] - 4'd1;
                                enum_done   <= 1'b1;
                                if (rin_last) rx_mode <= H_IDLE;
                            end
                            H_EV1: begin
                                ev_in_type <= rpkt[1:0];
                                rx_mode    <= rin_last ? H_IDLE : H_EV2;
                            end
                            H_EV2: begin
                                ev_in_code <= (rpkt == 16'h0110) ? 7'h7f : rpkt[6:0];
                                rx_mode    <= rin_last ? H_IDLE : H_EV3;
                            end
                            default: begin
                                if (rin_last) rx_mode <= H_IDLE;
                            end
                        endcase
                    end
                end
            end

            if (con_push && con_pop) begin
                if (con_cnt == 2'd1) con_q0 <= rpkt[7:0];
                else begin con_q0 <= con_q1; con_q1 <= rpkt[7:0]; end
            end else if (con_push) begin
                if (con_cnt == 2'd0) con_q0 <= rpkt[7:0];
                else                 con_q1 <= rpkt[7:0];
                con_cnt <= con_cnt + 2'd1;
            end else if (con_pop) begin
                con_q0  <= con_q1;
                con_cnt <= con_cnt - 2'd1;
            end

            case ({con_pop, cred_fire})
                2'b10: credit_pend <= credit_pend + 2'd1;
                2'b01: credit_pend <= credit_pend - 2'd1;
                default: ;
            endcase

            if (ev_step) begin
                ev_word <= (ev_word == 2'd2) ? 2'd0 : (ev_word + 2'd1);
            end
            if (ev_push && ev_pop) begin
                case (ev_cnt)
                    3'd1: evq0 <= ev_packed;
                    3'd2: begin evq0 <= evq1; evq1 <= ev_packed; end
                    3'd3: begin evq0 <= evq1; evq1 <= evq2; evq2 <= ev_packed; end
                    default: begin evq0 <= evq1; evq1 <= evq2; evq2 <= evq3; evq3 <= ev_packed; end
                endcase
            end else if (ev_push) begin
                case (ev_cnt)
                    3'd0: evq0 <= ev_packed;
                    3'd1: evq1 <= ev_packed;
                    3'd2: evq2 <= ev_packed;
                    default: evq3 <= ev_packed;
                endcase
                ev_cnt <= ev_cnt + 3'd1;
            end else if (ev_pop) begin
                evq0   <= evq1;
                evq1   <= evq2;
                evq2   <= evq3;
                ev_cnt <= ev_cnt - 3'd1;
            end

            if (dev_push) begin
                dev_rx_d <= rpkt;
                dev_rx_l <= rin_last;
                dev_rx_v <= 1'b1;
            end else if (dev_pop) begin
                dev_rx_v <= 1'b0;
            end

            if (enum_wr) begin
                enum_req  <= 1'b1;
                enum_done <= 1'b0;
            end

            if (rout_busy) begin
                if (rout_ready) begin
                    if (rout_cnt == 3'd7) begin
                        if (enum_step) begin
                            rout_sr   <= 16'd1;
                            rout_l    <= 1'b1;
                            rout_cnt  <= 3'd0;
                            enum_step <= 1'b0;
                        end else if (putc_step) begin
                            rout_sr   <= {8'd0, putc_byte};
                            rout_l    <= 1'b1;
                            rout_cnt  <= 3'd0;
                            putc_step <= 1'b0;
                        end else begin
                            rout_busy <= 1'b0;
                            rout_cnt  <= 3'd0;
                        end
                    end else begin
                        rout_sr  <= {2'b00, rout_sr[15:2]};
                        rout_cnt <= rout_cnt + 3'd1;
                    end
                end
            end else if (dev_wr) begin
                rout_sr   <= ad_pins;
                rout_l    <= io_reg_q[0];
                rout_cnt  <= 3'd0;
                rout_busy <= 1'b1;
                dev_open  <= !io_reg_q[0];
            end else if (con_wr) begin
                rout_sr   <= {TERM_ID, 4'd0, 8'h10};
                rout_l    <= 1'b0;
                rout_cnt  <= 3'd0;
                rout_busy <= 1'b1;
                putc_byte <= ad_pins[7:0];
                putc_step <= 1'b1;
            end else if (enum_req && !dev_open) begin
                rout_sr   <= {4'hf, 4'd0, 8'h01};
                rout_l    <= 1'b0;
                rout_cnt  <= 3'd0;
                rout_busy <= 1'b1;
                enum_req  <= 1'b0;
                enum_step <= 1'b1;
            end else if (cred_fire) begin
                rout_sr   <= {TERM_ID, 4'd0, 8'h12};
                rout_l    <= 1'b1;
                rout_cnt  <= 3'd0;
                rout_busy <= 1'b1;
            end
        end
    end
endmodule
