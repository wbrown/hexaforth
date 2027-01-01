// hf_ring_term.v - serial terminal station on the 16-bit parcel ring.
//
// Bridges OP_PUTC (0x10) frames from the ring to the byte stream tx_*, and
// forwards incoming bytes on rx_* to station 0 as OP_KEY (0x11) frames under
// 16-byte OP_CREDIT (0x12) flow control.  Answers OP_INFO (0x02) with kind 1.

module hf_ring_term #(
    parameter [3:0] DEF_ID = 4'd1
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

    output reg         uart_tx_valid,
    output reg  [7:0]  uart_tx_data,
    input  wire        uart_tx_ready,

    input  wire        uart_rx_valid,
    input  wire [7:0]  uart_rx_data,
    output reg         uart_rx_ready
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

    localparam RX_HDR = 2'd0, RX_PUTC = 2'd1, RX_SKIP = 2'd2;
    reg [1:0] rx_state;
    reg       info_pend;
    reg [3:0] info_dst;

    localparam TX_IDLE = 2'd0, TX_INFO = 2'd1, TX_KEY = 2'd2;
    reg [1:0] tx_state;
    reg [7:0] key_hold;
    reg [4:0] credits;

    always @* begin
        rx_r          = 1'b0;
        uart_tx_valid = 1'b0;
        uart_tx_data  = rx_d[7:0];

        if (rx_v) begin
            case (rx_state)
                RX_HDR: begin
                    if (rx_d[7:0] == 8'h02) rx_r = !info_pend;
                    else                    rx_r = 1'b1;
                end
                RX_PUTC: begin
                    uart_tx_valid = 1'b1;
                    rx_r          = uart_tx_ready;
                end
                default: rx_r = 1'b1;
            endcase
        end
    end

    always @* begin
        tx_v          = 1'b0;
        tx_l          = 1'b0;
        tx_d          = 16'd0;
        uart_rx_ready = 1'b0;

        case (tx_state)
            TX_IDLE: begin
                if (info_pend) begin
                    tx_v = 1'b1;
                    tx_l = 1'b0;
                    tx_d = {info_dst, my_id, 8'h02};
                end else if (uart_rx_valid && credits != 5'd0) begin
                    tx_v          = 1'b1;
                    tx_l          = 1'b0;
                    tx_d          = {4'd0, my_id, 8'h11};
                    uart_rx_ready = tx_r;
                end
            end
            TX_INFO: begin
                tx_v = 1'b1;
                tx_l = 1'b1;
                tx_d = 16'd1;
            end
            TX_KEY: begin
                tx_v = 1'b1;
                tx_l = 1'b1;
                tx_d = {8'd0, key_hold};
            end
            default: ;
        endcase
    end

    wire cred_inc = rx_v && rx_r && (rx_state == RX_HDR) && (rx_d[7:0] == 8'h12);
    wire cred_dec = (tx_state == TX_IDLE) && !info_pend && uart_rx_valid &&
                    (credits != 5'd0) && tx_r;

    always @(posedge clk) begin
        if (rst) begin
            rx_state  <= RX_HDR;
            info_pend <= 1'b0;
            info_dst  <= 4'd0;
            tx_state  <= TX_IDLE;
            key_hold  <= 8'd0;
            credits   <= 5'd16;
        end else begin
            case ({cred_inc, cred_dec})
                2'b10: credits <= credits + 5'd1;
                2'b01: credits <= credits - 5'd1;
                default: ;
            endcase
            if (rx_v && rx_r) begin
                case (rx_state)
                    RX_HDR: begin
                        if (rx_d[7:0] == 8'h02) begin
                            info_pend <= 1'b1;
                            info_dst  <= rx_d[11:8];
                        end
                        if (!rx_l) begin
                            rx_state <= (rx_d[7:0] == 8'h10) ? RX_PUTC : RX_SKIP;
                        end
                    end
                    default: begin
                        if (rx_l) rx_state <= RX_HDR;
                    end
                endcase
            end

            case (tx_state)
                TX_IDLE: begin
                    if (info_pend && tx_r) begin
                        tx_state <= TX_INFO;
                    end else if (!info_pend && uart_rx_valid && credits != 5'd0 && tx_r) begin
                        key_hold <= uart_rx_data;
                        tx_state <= TX_KEY;
                    end
                end
                TX_INFO: begin
                    if (tx_r) begin
                        info_pend <= 1'b0;
                        tx_state  <= TX_IDLE;
                    end
                end
                TX_KEY: begin
                    if (tx_r) tx_state <= TX_IDLE;
                end
                default: tx_state <= TX_IDLE;
            endcase
        end
    end
endmodule
