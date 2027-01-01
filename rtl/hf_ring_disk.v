// hf_ring_disk.v - block disk station on the 16-bit parcel ring.
//
// Serves 1,024-byte blocks (512 words of 16 bits) across up to 16 drives.
// A 16-bit block number holds the drive in bits 15..12 and the block in
// bits 11..0 (MODEL.md, vm_constants.h).  Answers OP_INFO (0x02) with kind
// 2, OP_SIZE (0x30) with the drive's block count, OP_READ (0x31) with
// OP_DATA (0x32) and 512 words, and OP_WRITE (0x33) with OP_OK (0x34).

module hf_ring_disk #(
    parameter [3:0] DEF_ID = 4'd2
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

    output reg  [15:0] disk_blk,
    input  wire [15:0] disk_blocks,
    output wire        disk_rd,
    output reg  [8:0]  disk_word,
    input  wire [15:0] disk_rdata,
    input  wire        disk_rvalid,
    output reg         disk_we,
    output reg  [15:0] disk_wdata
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

    localparam S_IDLE    = 4'd0,
               S_INFO_H  = 4'd1,
               S_INFO_D  = 4'd2,
               S_SIZE_A  = 4'd3,
               S_SIZE_H  = 4'd4,
               S_SIZE_D  = 4'd5,
               S_READ_A  = 4'd6,
               S_READ_H  = 4'd7,
               S_READ_D  = 4'd8,
               S_WR_BLK  = 4'd9,
               S_WR_DAT  = 4'd10,
               S_OK_H    = 4'd11,
               S_OK_D    = 4'd12,
               S_SKIP    = 4'd13;

    reg [3:0] state;
    reg [3:0] reply_dst;

    assign disk_rd = (state == S_READ_D);

    always @* begin
        rx_r       = 1'b0;
        tx_v       = 1'b0;
        tx_l       = 1'b0;
        tx_d       = 16'd0;
        disk_we    = 1'b0;
        disk_wdata = rx_d;

        case (state)
            S_IDLE:   rx_r = 1'b1;
            S_SIZE_A: rx_r = 1'b1;
            S_READ_A: rx_r = 1'b1;
            S_WR_BLK: rx_r = 1'b1;
            S_WR_DAT: begin
                rx_r    = 1'b1;
                disk_we = rx_v;
            end
            S_SKIP:   rx_r = 1'b1;

            S_INFO_H: begin tx_v = 1'b1; tx_l = 1'b0; tx_d = {reply_dst, my_id, 8'h02}; end
            S_INFO_D: begin tx_v = 1'b1; tx_l = 1'b1; tx_d = 16'd2; end
            S_SIZE_H: begin tx_v = 1'b1; tx_l = 1'b0; tx_d = {reply_dst, my_id, 8'h30}; end
            S_SIZE_D: begin tx_v = 1'b1; tx_l = 1'b1; tx_d = disk_blocks; end
            S_READ_H: begin tx_v = 1'b1; tx_l = 1'b0; tx_d = {reply_dst, my_id, 8'h32}; end
            S_READ_D: begin
                tx_v = disk_rvalid;
                tx_l = (disk_word == 9'd511);
                tx_d = disk_rdata;
            end
            S_OK_H:   begin tx_v = 1'b1; tx_l = 1'b0; tx_d = {reply_dst, my_id, 8'h34}; end
            S_OK_D:   begin tx_v = 1'b1; tx_l = 1'b1; tx_d = 16'd0; end
            default: ;
        endcase
    end

    always @(posedge clk) begin
        if (rst) begin
            state     <= S_IDLE;
            reply_dst <= 4'd0;
            disk_blk  <= 16'd0;
            disk_word <= 9'd0;
        end else begin
            case (state)
                S_IDLE: if (rx_v) begin
                    reply_dst <= rx_d[11:8];
                    case (rx_d[7:0])
                        8'h02: state <= rx_l ? S_INFO_H : S_SKIP;
                        8'h30: state <= rx_l ? S_SIZE_H : S_SIZE_A;
                        8'h31: state <= rx_l ? S_IDLE   : S_READ_A;
                        8'h33: state <= rx_l ? S_IDLE   : S_WR_BLK;
                        default: state <= rx_l ? S_IDLE : S_SKIP;
                    endcase
                end
                S_SIZE_A: if (rx_v) begin
                    disk_blk <= rx_d;
                    state    <= rx_l ? S_SIZE_H : S_SKIP;
                end
                S_READ_A: if (rx_v) begin
                    disk_blk  <= rx_d;
                    disk_word <= 9'd0;
                    state     <= rx_l ? S_READ_H : S_SKIP;
                end
                S_WR_BLK: if (rx_v) begin
                    disk_blk  <= rx_d;
                    disk_word <= 9'd0;
                    state     <= rx_l ? S_OK_H : S_WR_DAT;
                end
                S_WR_DAT: if (rx_v) begin
                    disk_word <= disk_word + 9'd1;
                    if (rx_l) state <= S_OK_H;
                end
                S_SKIP: if (rx_v && rx_l) state <= S_IDLE;

                S_INFO_H: if (tx_r) state <= S_INFO_D;
                S_INFO_D: if (tx_r) state <= S_IDLE;
                S_SIZE_H: if (tx_r) state <= S_SIZE_D;
                S_SIZE_D: if (tx_r) state <= S_IDLE;
                S_READ_H: if (tx_r) state <= S_READ_D;
                S_READ_D: if (disk_rvalid && tx_r) begin
                    if (disk_word == 9'd511) state <= S_IDLE;
                    else disk_word <= disk_word + 9'd1;
                end
                S_OK_H: if (tx_r) state <= S_OK_D;
                S_OK_D: if (tx_r) state <= S_IDLE;
                default: state <= S_IDLE;
            endcase
        end
    end
endmodule
