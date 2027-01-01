// hf_ring_tap.v - shared cut-through tap for each station on the 16-bit ring.
//
// Each link carries 16-bit parcels with an end-of-frame bit `last`.  The
// first parcel of a frame holds `{dst[3:0], src[3:0], op[7:0]}`.
//
// Frames addressed to `my_id` divert into `rx_*` for the station's device
// logic.  Frames addressed to another station pass straight through to
// `out_*` in one registered hop.  An `OP_ENUM` frame (`dst = 15, op = 1`)
// latches `my_id` from its payload parcel and forwards `my_id + 1` to the
// next station.  Outgoing frames on `tx_*` wait for an inter-frame gap and
// hold bypass traffic until `tx_last` completes.

module hf_ring_tap #(
    parameter [3:0] DEF_ID = 4'd1
) (
    input  wire        clk,
    input  wire        rst,

    input  wire        in_valid,
    output reg         in_ready,
    input  wire        in_last,
    input  wire [15:0] in_data,

    output reg         out_valid,
    input  wire        out_ready,
    output reg         out_last,
    output reg  [15:0] out_data,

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

    reg [1:0] rstate;
    reg       tsend;

    wire pipe_free = !out_valid || out_ready;
    wire rx_free   = !rx_valid  || rx_ready;
    wire is_enum   = (in_data[15:12] == 4'hf) && (in_data[7:0] == 8'h01);
    wire for_me    = !is_enum && (in_data[15:12] == my_id);

    reg        load_out, next_out_last;
    reg [15:0] next_out_data;
    reg        load_rx;

    always @* begin
        in_ready      = 1'b0;
        tx_ready      = 1'b0;
        load_out      = 1'b0;
        next_out_last = 1'b0;
        next_out_data = 16'd0;
        load_rx       = 1'b0;

        // An incoming frame addressed to this station drains into rx_* even
        // while tsend owns out_*.
        if (rstate == R_MINE) begin
            in_ready = rx_free;
            load_rx  = in_valid && rx_free;
        end else if (rstate == R_IDLE && in_valid && for_me) begin
            in_ready = rx_free;
            load_rx  = rx_free;
        end

        // Arbitration for out_*.
        if (tsend) begin
            tx_ready      = pipe_free;
            load_out      = tx_valid && pipe_free;
            next_out_last = tx_last;
            next_out_data = tx_data;
        end else if (rstate == R_PASS) begin
            in_ready      = pipe_free;
            load_out      = in_valid && pipe_free;
            next_out_last = in_last;
            next_out_data = in_data;
        end else if (rstate == R_ENUM) begin
            in_ready      = pipe_free;
            load_out      = in_valid && pipe_free;
            next_out_last = in_last;
            next_out_data = in_data + 16'd1;
        end else begin
            // rstate is R_IDLE or R_MINE, and tsend is low.
            if (rstate == R_IDLE && in_valid && !for_me) begin
                in_ready      = pipe_free;
                load_out      = pipe_free;
                next_out_last = in_last;
                next_out_data = in_data;
            end else if (tx_valid) begin
                tx_ready      = pipe_free;
                load_out      = pipe_free;
                next_out_last = tx_last;
                next_out_data = tx_data;
            end
        end
    end

    always @(posedge clk) begin
        if (rst) begin
            my_id     <= DEF_ID;
            rstate    <= R_IDLE;
            tsend     <= 1'b0;
            out_valid <= 1'b0;
            out_last  <= 1'b0;
            out_data  <= 16'd0;
            rx_valid  <= 1'b0;
            rx_last   <= 1'b0;
            rx_data   <= 16'd0;
        end else begin
            if (load_out) begin
                out_valid <= 1'b1;
                out_last  <= next_out_last;
                out_data  <= next_out_data;
            end else if (out_ready) begin
                out_valid <= 1'b0;
            end

            if (load_rx) begin
                rx_valid <= 1'b1;
                rx_last  <= in_last;
                rx_data  <= in_data;
            end else if (rx_ready) begin
                rx_valid <= 1'b0;
            end

            if (in_valid && in_ready) begin
                case (rstate)
                    R_IDLE: begin
                        if (!in_last) begin
                            if (is_enum)     rstate <= R_ENUM;
                            else if (for_me) rstate <= R_MINE;
                            else             rstate <= R_PASS;
                        end
                    end
                    R_ENUM: begin
                        my_id <= in_data[3:0];
                        if (in_last) rstate <= R_IDLE;
                    end
                    default: begin
                        if (in_last) rstate <= R_IDLE;
                    end
                endcase
            end

            if (tx_valid && tx_ready) begin
                tsend <= !tx_last;
            end
        end
    end
endmodule
