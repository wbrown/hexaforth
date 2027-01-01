// ula_ring_tap2.v - shared cut-through tap for each station on the 10-pin
// 2-bit parcel ring.
//
// Each link has two data lines, an end-of-frame bit `last`, `valid` and
// `ready` (five pins in and five pins out).  One 16-bit parcel travels LSB
// first across eight beats, with `last` asserted on beat 7 of the final
// parcel of a frame.  The first parcel of a frame has `{dst[3:0], src[3:0],
// op[7:0]}`.
//
// Frames addressed to `my_id` divert into `rx_*` for the station's device
// logic.  Frames addressed to another station pass through to `out_sr` at one
// parcel per eight clocks.  An `OP_ENUM` frame (`dst = 15, op = 1`) latches
// `my_id` from its payload parcel and forwards `my_id + 1` to the next
// station.  Outgoing frames on `tx_*` wait for an inter-frame gap and hold
// bypass traffic until `tx_last` loads into `out_sr`.

module ula_ring_tap2 #(
    parameter [3:0] DEF_ID = 4'd1
) (
    input  wire        clk,
    input  wire        rst,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output reg         rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    output reg         rx_valid,
    input  wire        rx_ready,
    output reg         rx_last,
    output reg  [15:0] rx_data,

    input  wire        tx_valid,
    output reg         tx_ready,
    input  wire        tx_last,
    input  wire [15:0] tx_data,

    output reg  [3:0]  my_id
);
    localparam R_IDLE = 2'd0,
               R_PASS = 2'd1,
               R_MINE = 2'd2,
               R_ENUM = 2'd3;

    reg [1:0]  rstate;
    reg        tsend;

    reg [13:0] in_sr;
    reg [2:0]  in_cnt;

    reg [15:0] out_sr;
    reg        out_last_q;
    reg [2:0]  out_cnt;
    reg        out_busy;

    assign rout_valid = out_busy;
    assign rout_d     = out_sr[1:0];
    assign rout_last  = out_last_q && (out_cnt == 3'd7);

    wire        beat7     = (in_cnt == 3'd7);
    wire        pkt_valid = beat7 && rin_valid;
    wire [15:0] pkt_data  = {rin_d, in_sr};
    wire        pkt_last  = rin_last;

    wire pipe_free = !out_busy || ((out_cnt == 3'd7) && rout_ready);
    wire rx_free   = !rx_valid || rx_ready;
    wire is_enum   = (pkt_data[15:12] == 4'hf) && (pkt_data[7:0] == 8'h01);
    wire for_me    = !is_enum && (pkt_data[15:12] == my_id);

    reg        pkt_ready;
    reg        load_out, next_out_last;
    reg [15:0] next_out_data;
    reg        load_rx;

    always @* begin
        pkt_ready     = 1'b0;
        tx_ready      = 1'b0;
        load_out      = 1'b0;
        next_out_last = 1'b0;
        next_out_data = 16'd0;
        load_rx       = 1'b0;

        if (rstate == R_MINE) begin
            pkt_ready = rx_free;
            load_rx   = pkt_valid && rx_free;
        end else if (rstate == R_IDLE && pkt_valid && for_me) begin
            pkt_ready = rx_free;
            load_rx   = rx_free;
        end

        if (tsend) begin
            tx_ready      = pipe_free;
            load_out      = tx_valid && pipe_free;
            next_out_last = tx_last;
            next_out_data = tx_data;
        end else if (rstate == R_PASS) begin
            pkt_ready     = pipe_free;
            load_out      = pkt_valid && pipe_free;
            next_out_last = pkt_last;
            next_out_data = pkt_data;
        end else if (rstate == R_ENUM) begin
            pkt_ready     = pipe_free;
            load_out      = pkt_valid && pipe_free;
            next_out_last = pkt_last;
            next_out_data = pkt_data + 16'd1;
        end else begin
            if (rstate == R_IDLE && pkt_valid && !for_me) begin
                pkt_ready     = pipe_free;
                load_out      = pipe_free;
                next_out_last = pkt_last;
                next_out_data = pkt_data;
            end else if (tx_valid && (rstate != R_IDLE || in_cnt == 3'd0)) begin
                tx_ready      = pipe_free;
                load_out      = pipe_free;
                next_out_last = tx_last;
                next_out_data = tx_data;
            end
        end

        rin_ready = beat7 ? pkt_ready : 1'b1;
    end

    always @(posedge clk) begin
        if (rst) begin
            my_id      <= DEF_ID;
            rstate     <= R_IDLE;
            tsend      <= 1'b0;
            in_sr      <= 14'd0;
            in_cnt     <= 3'd0;
            out_sr     <= 16'd0;
            out_last_q <= 1'b0;
            out_cnt    <= 3'd0;
            out_busy   <= 1'b0;
            rx_valid   <= 1'b0;
            rx_last    <= 1'b0;
            rx_data    <= 16'd0;
        end else begin
            if (rin_valid && rin_ready) begin
                if (!beat7) begin
                    in_sr  <= {rin_d, in_sr[13:2]};
                    in_cnt <= in_cnt + 3'd1;
                end else begin
                    in_cnt <= 3'd0;
                    case (rstate)
                        R_IDLE: begin
                            if (!pkt_last) begin
                                if (is_enum)     rstate <= R_ENUM;
                                else if (for_me) rstate <= R_MINE;
                                else             rstate <= R_PASS;
                            end
                        end
                        R_ENUM: begin
                            my_id <= pkt_data[3:0];
                            if (pkt_last) rstate <= R_IDLE;
                        end
                        default: begin
                            if (pkt_last) rstate <= R_IDLE;
                        end
                    endcase
                end
            end

            if (load_out) begin
                out_sr     <= next_out_data;
                out_last_q <= next_out_last;
                out_cnt    <= 3'd0;
                out_busy   <= 1'b1;
            end else if (out_busy && rout_ready) begin
                if (out_cnt == 3'd7) begin
                    out_busy <= 1'b0;
                    out_cnt  <= 3'd0;
                end else begin
                    out_sr  <= {2'b00, out_sr[15:2]};
                    out_cnt <= out_cnt + 3'd1;
                end
            end

            if (load_rx) begin
                rx_valid <= 1'b1;
                rx_last  <= pkt_last;
                rx_data  <= pkt_data;
            end else if (rx_ready) begin
                rx_valid <= 1'b0;
            end

            if (tx_valid && tx_ready) begin
                tsend <= !tx_last;
            end
        end
    end
endmodule
