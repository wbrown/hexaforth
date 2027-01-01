// hf_ring_kbd.v - PS/2 Set-2 keyboard station on the 16-bit parcel ring.
//
// Receives 11-bit PS/2 frames on ps2_clk and ps2_data, checks start, odd
// parity and stop bits, translates Set-2 make, break (0xf0) and extended
// (0xe0) scancodes into the key codes of forth/keymap.fs and forth/wm.fs,
// and emits 4-parcel OP_EVENT (0x20) frames of type 1.  Answers OP_INFO
// (0x02) with kind 3.

module hf_ring_kbd #(
    parameter [3:0] DEF_ID = 4'd3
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

    input  wire        ps2_clk,
    input  wire        ps2_data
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

    // PS/2Set-2 scancode to Linux keycode (forth/keymap.fs, forth/wm.fs).
    function [6:0] keycode(input ext, input [7:0] sc);
        begin
            keycode = 7'd0;
            if (ext) begin
                case (sc)
                    8'h5a: keycode = 7'd96;     // keypad enter
                    8'h14: keycode = 7'd97;     // right ctrl
                    8'h4a: keycode = 7'd98;     // keypad /
                    8'h6c: keycode = 7'd102;    // home
                    8'h75: keycode = 7'd103;    // up
                    8'h7d: keycode = 7'd104;    // page up
                    8'h6b: keycode = 7'd105;    // left
                    8'h74: keycode = 7'd106;    // right
                    8'h69: keycode = 7'd107;    // end
                    8'h72: keycode = 7'd108;    // down
                    8'h7a: keycode = 7'd109;    // page down
                    8'h71: keycode = 7'd111;    // delete
                    default: keycode = 7'd0;
                endcase
            end else begin
                case (sc)
                    8'h76: keycode = 7'd1;      // escape
                    8'h16: keycode = 7'd2;      // 1
                    8'h1e: keycode = 7'd3;      // 2
                    8'h26: keycode = 7'd4;      // 3
                    8'h25: keycode = 7'd5;      // 4
                    8'h2e: keycode = 7'd6;      // 5
                    8'h36: keycode = 7'd7;      // 6
                    8'h3d: keycode = 7'd8;      // 7
                    8'h3e: keycode = 7'd9;      // 8
                    8'h46: keycode = 7'd10;     // 9
                    8'h45: keycode = 7'd11;     // 0
                    8'h4e: keycode = 7'd12;     // -
                    8'h55: keycode = 7'd13;     // =
                    8'h66: keycode = 7'd14;     // backspace
                    8'h0d: keycode = 7'd15;     // tab
                    8'h15: keycode = 7'd16;     // q
                    8'h1d: keycode = 7'd17;     // w
                    8'h24: keycode = 7'd18;     // e
                    8'h2d: keycode = 7'd19;     // r
                    8'h2c: keycode = 7'd20;     // t
                    8'h35: keycode = 7'd21;     // y
                    8'h3c: keycode = 7'd22;     // u
                    8'h43: keycode = 7'd23;     // i
                    8'h44: keycode = 7'd24;     // o
                    8'h4d: keycode = 7'd25;     // p
                    8'h54: keycode = 7'd26;     // [
                    8'h5b: keycode = 7'd27;     // ]
                    8'h5a: keycode = 7'd28;     // enter
                    8'h14: keycode = 7'd29;     // left ctrl
                    8'h1c: keycode = 7'd30;     // a
                    8'h1b: keycode = 7'd31;     // s
                    8'h23: keycode = 7'd32;     // d
                    8'h2b: keycode = 7'd33;     // f
                    8'h34: keycode = 7'd34;     // g
                    8'h33: keycode = 7'd35;     // h
                    8'h3b: keycode = 7'd36;     // j
                    8'h42: keycode = 7'd37;     // k
                    8'h4b: keycode = 7'd38;     // l
                    8'h4c: keycode = 7'd39;     // ;
                    8'h52: keycode = 7'd40;     // '
                    8'h0e: keycode = 7'd41;     // `
                    8'h12: keycode = 7'd42;     // left shift
                    8'h5d: keycode = 7'd43;     // \
                    8'h1a: keycode = 7'd44;     // z
                    8'h22: keycode = 7'd45;     // x
                    8'h21: keycode = 7'd46;     // c
                    8'h2a: keycode = 7'd47;     // v
                    8'h32: keycode = 7'd48;     // b
                    8'h31: keycode = 7'd49;     // n
                    8'h3a: keycode = 7'd50;     // m
                    8'h41: keycode = 7'd51;     // ,
                    8'h49: keycode = 7'd52;     // .
                    8'h4a: keycode = 7'd53;     // /
                    8'h59: keycode = 7'd54;     // right shift
                    8'h7c: keycode = 7'd55;     // keypad *
                    8'h29: keycode = 7'd57;     // space
                    8'h6c: keycode = 7'd71;     // keypad 7
                    8'h75: keycode = 7'd72;     // keypad 8
                    8'h7d: keycode = 7'd73;     // keypad 9
                    8'h7b: keycode = 7'd74;     // keypad -
                    8'h6b: keycode = 7'd75;     // keypad 4
                    8'h73: keycode = 7'd76;     // keypad 5
                    8'h74: keycode = 7'd77;     // keypad 6
                    8'h79: keycode = 7'd78;     // keypad +
                    8'h69: keycode = 7'd79;     // keypad 1
                    8'h72: keycode = 7'd80;     // keypad 2
                    8'h7a: keycode = 7'd81;     // keypad 3
                    8'h70: keycode = 7'd82;     // keypad 0
                    8'h71: keycode = 7'd83;     // keypad .
                    default: keycode = 7'd0;
                endcase
            end
        end
    endfunction

    // 2-FF synchroniser and 11-bit PS/2 shifter.
    reg [2:0] c_sync;
    reg [1:0] d_sync;
    reg [3:0] bit_cnt;
    reg [7:0] byte_sr;
    reg       par_bit;
    reg [11:0] idle_cnt;
    reg       seen_f0, seen_e0;

    // 8-entry event queue: {press, keycode[6:0]}.
    reg [7:0] q [0:7];
    reg [2:0] qw, qr;
    reg [3:0] qcnt;

    reg       rx_in_frame;
    reg       info_pend;
    reg [3:0] info_dst;

    localparam TX_IDLE = 3'd0, TX_INFO = 3'd1,
               TX_EV1  = 3'd2, TX_EV2  = 3'd3, TX_EV3 = 3'd4;
    reg [2:0] tx_state;
    reg [7:0] ev_cur;

    wire ps2_fall = c_sync[2] && !c_sync[1];
    wire ps2_bit  = d_sync[1];

    always @* begin
        rx_r = !info_pend || rx_in_frame;
        tx_v = 1'b0;
        tx_l = 1'b0;
        tx_d = 16'd0;

        case (tx_state)
            TX_IDLE: begin
                if (info_pend) begin
                    tx_v = 1'b1; tx_l = 1'b0; tx_d = {info_dst, my_id, 8'h02};
                end else if (qcnt != 0) begin
                    tx_v = 1'b1; tx_l = 1'b0; tx_d = {4'd0, my_id, 8'h20};
                end
            end
            TX_INFO: begin tx_v = 1'b1; tx_l = 1'b1; tx_d = 16'd3; end
            TX_EV1:  begin tx_v = 1'b1; tx_l = 1'b0; tx_d = 16'd1; end
            TX_EV2:  begin tx_v = 1'b1; tx_l = 1'b0; tx_d = {9'd0, ev_cur[6:0]}; end
            TX_EV3:  begin tx_v = 1'b1; tx_l = 1'b1; tx_d = {15'd0, ev_cur[7]}; end
            default: ;
        endcase
    end

    wire       pop_ev   = (tx_state == TX_IDLE) && !info_pend && (qcnt != 0) && tx_r;
    wire [6:0] mapped   = keycode(seen_e0, byte_sr);
    wire       frame_ok = ps2_fall && (bit_cnt == 4'd10) && ps2_bit &&
                          ((^byte_sr ^ par_bit) == 1'b1);
    wire       is_code  = frame_ok && (byte_sr != 8'hf0) && (byte_sr != 8'he0);
    wire       push_ev  = is_code && (mapped != 7'd0);
    wire [7:0] push_val = {!seen_f0, mapped};
    wire       do_push  = push_ev && (qcnt < 4'd8 || pop_ev);

    always @(posedge clk) begin
        if (rst) begin
            c_sync      <= 3'b111;
            d_sync      <= 2'b11;
            bit_cnt     <= 4'd0;
            byte_sr     <= 8'd0;
            par_bit     <= 1'b0;
            idle_cnt    <= 12'd0;
            seen_f0     <= 1'b0;
            seen_e0     <= 1'b0;
            qw          <= 3'd0;
            qr          <= 3'd0;
            qcnt        <= 4'd0;
            rx_in_frame <= 1'b0;
            info_pend   <= 1'b0;
            info_dst    <= 4'd0;
            tx_state    <= TX_IDLE;
            ev_cur      <= 8'd0;
        end else begin
            c_sync <= {c_sync[1:0], ps2_clk};
            d_sync <= {d_sync[0],   ps2_data};

            if (ps2_fall) begin
                idle_cnt <= 12'd0;
                if (bit_cnt == 4'd0) begin
                    if (!ps2_bit) bit_cnt <= 4'd1;
                end else if (bit_cnt <= 4'd8) begin
                    byte_sr <= {ps2_bit, byte_sr[7:1]};
                    bit_cnt <= bit_cnt + 4'd1;
                end else if (bit_cnt == 4'd9) begin
                    par_bit <= ps2_bit;
                    bit_cnt <= 4'd10;
                end else begin
                    bit_cnt <= 4'd0;
                    if (ps2_bit && ((^byte_sr ^ par_bit) == 1'b1)) begin
                        if (byte_sr == 8'hf0) begin
                            seen_f0 <= 1'b1;
                        end else if (byte_sr == 8'he0) begin
                            seen_e0 <= 1'b1;
                        end else begin
                            seen_f0 <= 1'b0;
                            seen_e0 <= 1'b0;
                        end
                    end
                end
            end else if (c_sync[1] && bit_cnt != 4'd0) begin
                if (idle_cnt == 12'hfff) begin
                    bit_cnt  <= 4'd0;
                    idle_cnt <= 12'd0;
                end else begin
                    idle_cnt <= idle_cnt + 12'd1;
                end
            end

            if (do_push) begin
                q[qw] <= push_val;
                qw    <= qw + 3'd1;
            end
            if (pop_ev) begin
                ev_cur <= q[qr];
                qr     <= qr + 3'd1;
            end
            case ({do_push, pop_ev})
                2'b10: qcnt <= qcnt + 4'd1;
                2'b01: qcnt <= qcnt - 4'd1;
                default: ;
            endcase

            if (rx_v && rx_r) begin
                if (!rx_in_frame && rx_d[7:0] == 8'h02) begin
                    info_pend <= 1'b1;
                    info_dst  <= rx_d[11:8];
                end
                rx_in_frame <= !rx_l;
            end

            case (tx_state)
                TX_IDLE: begin
                    if (info_pend && tx_r) tx_state <= TX_INFO;
                    else if (!info_pend && qcnt != 0 && tx_r) tx_state <= TX_EV1;
                end
                TX_INFO: if (tx_r) begin info_pend <= 1'b0; tx_state <= TX_IDLE; end
                TX_EV1:  if (tx_r) tx_state <= TX_EV2;
                TX_EV2:  if (tx_r) tx_state <= TX_EV3;
                TX_EV3:  if (tx_r) tx_state <= TX_IDLE;
                default: tx_state <= TX_IDLE;
            endcase
        end
    end
endmodule
