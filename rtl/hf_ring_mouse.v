// hf_ring_mouse.v - 5-wire quadrature mouse station on the 16-bit parcel ring.
//
// Decodes two quadrature axes (mx_a, mx_b and my_a, my_b) and a button
// (m_btn).  Accumulates pointer coordinates clamped to 0..32767, matching
// forth/wm.fs.  Once quadrature edges settle for SETTLE clocks, sends
// OP_EVENT (0x20) frames for each changed axis (type 3, code 0 or 1)
// followed by an end-of-report sync frame (type 0, code 0, value 0).
// Button transitions send type 1, code 0x0110 after any pending motion.
// Answers OP_INFO (0x02) with kind 3.

module hf_ring_mouse #(
    parameter [3:0]  DEF_ID = 4'd4,
    parameter [14:0] STEP   = 15'd16,
    parameter [3:0]  SETTLE = 4'd8
) (
    input  wire        clk,
    input  wire        rst,

    input  wire        in_valid,
    output wire        in_ready,
    input  wire        in_last,
    input  wire [15:0] in_data,

    output wire        out_valid,
    input  wire        out_ready,
    output wire        out_last,
    output wire [15:0] out_data,

    input  wire        mx_a,
    input  wire        mx_b,
    input  wire        my_a,
    input  wire        my_b,
    input  wire        m_btn
);
    wire        rx_v, rx_l, tx_r;
    reg         rx_r, tx_v, tx_l;
    wire [15:0] rx_d;
    reg  [15:0] tx_d;
    wire [3:0]  my_id;

    hf_ring_tap #(.DEF_ID(DEF_ID)) tap (
        .clk(clk), .rst(rst),
        .in_valid(in_valid), .in_ready(in_ready), .in_last(in_last), .in_data(in_data),
        .out_valid(out_valid), .out_ready(out_ready), .out_last(out_last), .out_data(out_data),
        .rx_valid(rx_v), .rx_ready(rx_r), .rx_last(rx_l), .rx_data(rx_d),
        .tx_valid(tx_v), .tx_ready(tx_r), .tx_last(tx_l), .tx_data(tx_d),
        .my_id(my_id)
    );

    reg [1:0] xa_s, xb_s, ya_s, yb_s, bt_s;
    reg [1:0] x_prev, y_prev;
    reg [14:0] pos_x, pos_y, sent_x, sent_y;
    reg        sent_btn;
    reg [3:0]  quiet;

    wire [1:0] x_now = {xa_s[1], xb_s[1]};
    wire [1:0] y_now = {ya_s[1], yb_s[1]};
    wire       b_now = bt_s[1];

    wire x_step = ^(x_prev ^ x_now);
    wire x_dir  = x_prev[1] ^ x_now[0];
    wire y_step = ^(y_prev ^ y_now);
    wire y_dir  = y_prev[1] ^ y_now[0];

    reg       rx_in_frame;
    reg       info_pend;
    reg [3:0] info_dst;

    localparam M_IDLE = 3'd0,
               M_INFO = 3'd1,
               M_EV1  = 3'd2,
               M_EV2  = 3'd3,
               M_EV3  = 3'd4;

    reg [2:0]  mstate;
    reg [15:0] ev_type, ev_code, ev_val;
    reg        need_syn;

    wire settled = (quiet == SETTLE);
    wire x_diff  = (pos_x != sent_x);
    wire y_diff  = (pos_y != sent_y);
    wire b_diff  = (b_now != sent_btn);
    wire want_ev = (settled && (x_diff || y_diff)) || need_syn ||
                   (!x_diff && !y_diff && !need_syn && b_diff);

    always @* begin
        rx_r = !info_pend || rx_in_frame;
        tx_v = 1'b0;
        tx_l = 1'b0;
        tx_d = 16'd0;

        case (mstate)
            M_IDLE: begin
                if (info_pend) begin
                    tx_v = 1'b1; tx_l = 1'b0; tx_d = {info_dst, my_id, 8'h02};
                end else if (want_ev) begin
                    tx_v = 1'b1; tx_l = 1'b0; tx_d = {4'd0, my_id, 8'h20};
                end
            end
            M_INFO: begin tx_v = 1'b1; tx_l = 1'b1; tx_d = 16'd3; end
            M_EV1:  begin tx_v = 1'b1; tx_l = 1'b0; tx_d = ev_type; end
            M_EV2:  begin tx_v = 1'b1; tx_l = 1'b0; tx_d = ev_code; end
            M_EV3:  begin tx_v = 1'b1; tx_l = 1'b1; tx_d = ev_val; end
            default: ;
        endcase
    end

    always @(posedge clk) begin
        if (rst) begin
            xa_s        <= 2'd0;
            xb_s        <= 2'd0;
            ya_s        <= 2'd0;
            yb_s        <= 2'd0;
            bt_s        <= 2'd0;
            x_prev      <= 2'd0;
            y_prev      <= 2'd0;
            pos_x       <= 15'd0;
            pos_y       <= 15'd0;
            sent_x      <= 15'd0;
            sent_y      <= 15'd0;
            sent_btn    <= 1'b0;
            quiet       <= 4'd0;
            rx_in_frame <= 1'b0;
            info_pend   <= 1'b0;
            info_dst    <= 4'd0;
            mstate      <= M_IDLE;
            ev_type     <= 16'd0;
            ev_code     <= 16'd0;
            ev_val      <= 16'd0;
            need_syn    <= 1'b0;
        end else begin
            xa_s <= {xa_s[0], mx_a};
            xb_s <= {xb_s[0], mx_b};
            ya_s <= {ya_s[0], my_a};
            yb_s <= {yb_s[0], my_b};
            bt_s <= {bt_s[0], m_btn};

            x_prev <= x_now;
            y_prev <= y_now;

            if (x_step) begin
                if (x_dir) pos_x <= (pos_x >= 15'h7fff - STEP) ? 15'h7fff : (pos_x + STEP);
                else       pos_x <= (pos_x <= STEP)            ? 15'd0    : (pos_x - STEP);
            end
            if (y_step) begin
                if (y_dir) pos_y <= (pos_y >= 15'h7fff - STEP) ? 15'h7fff : (pos_y + STEP);
                else       pos_y <= (pos_y <= STEP)            ? 15'd0    : (pos_y - STEP);
            end

            if (x_step || y_step) quiet <= 4'd0;
            else if (quiet != SETTLE) quiet <= quiet + 4'd1;

            if (rx_v && rx_r) begin
                if (!rx_in_frame && rx_d[7:0] == 8'h02) begin
                    info_pend <= 1'b1;
                    info_dst  <= rx_d[11:8];
                end
                rx_in_frame <= !rx_l;
            end

            case (mstate)
                M_IDLE: begin
                    if (info_pend && tx_r) begin
                        mstate <= M_INFO;
                    end else if (!info_pend && want_ev && tx_r) begin
                        mstate <= M_EV1;
                        if (settled && x_diff) begin
                            ev_type  <= 16'd3;
                            ev_code  <= 16'd0;
                            ev_val   <= {1'b0, pos_x};
                            sent_x   <= pos_x;
                            need_syn <= 1'b1;
                        end else if (settled && y_diff) begin
                            ev_type  <= 16'd3;
                            ev_code  <= 16'd1;
                            ev_val   <= {1'b0, pos_y};
                            sent_y   <= pos_y;
                            need_syn <= 1'b1;
                        end else if (need_syn) begin
                            ev_type  <= 16'd0;
                            ev_code  <= 16'd0;
                            ev_val   <= 16'd0;
                            need_syn <= 1'b0;
                        end else begin
                            ev_type  <= 16'd1;
                            ev_code  <= 16'h0110;
                            ev_val   <= {15'd0, b_now};
                            sent_btn <= b_now;
                        end
                    end
                end
                M_INFO: if (tx_r) begin info_pend <= 1'b0; mstate <= M_IDLE; end
                M_EV1:  if (tx_r) mstate <= M_EV2;
                M_EV2:  if (tx_r) mstate <= M_EV3;
                M_EV3:  if (tx_r) mstate <= M_IDLE;
                default: mstate <= M_IDLE;
            endcase
        end
    end
endmodule
