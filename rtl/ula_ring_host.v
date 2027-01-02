// ula_ring_host.v - 40-pin plastic DIP 2-Bit Parcel Ring Host & Console Bridge
// ULA (38 signal pins plus VCC and GND, zero internal RAM blocks, zero
// multipliers, zero transparent latches).
//
// Fits a <1,000-gate 1979 single-layer-metal 40-pin ULA (CDI HCS-1200 /
// Ferranti 5C class).  Acts as Station 0 on the 10-pin 2-bit parcel ring,
// enumerating peripheral stations on reset, bridging console ports 0xe0/0xe1/
// 0xf1 with automatic OP_KEY_CREDIT flow control, transferring 16-bit device
// parcels at $05f0..$05f5, and streaming incoming OP_EVENT frames ($05f6..
// $05f7) through one external 2114A 1,024x4 static RAM + 74LS393 FIFO counter
// pair across a 4-pin di-bit port (ed[1:0], ev_we, ev_re).
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//   16  ad[15:0]                       multiplexed address and data bus
//    4  hcmd[3:0]                      board 74LS138 decoded host command
//    2  io_wait_n, rx_avail            CPU I/O wait# and live console key?
//    5  rout_d[1:0], rout_last, rout_valid, rout_ready
//    5  rin_d[1:0], rin_last, rin_valid, rin_ready
//    4  ed[1:0], ev_we, ev_re          external 2114A + 74LS393 event FIFO
//    2  clk, rst_n                     system clock and reset#

module ula_ring_host #(
    parameter [3:0] TERM_ID = 4'd1
) (
    input  wire        clk,
    input  wire        rst_n,

    inout  wire [15:0] ad,
    input  wire [3:0]  hcmd,
    output wire        io_wait_n,
    output wire        rx_avail,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output wire        rin_ready,

    inout  wire [1:0]  ed,
    output wire        ev_we,
    output wire        ev_re
);
    localparam [3:0] CMD_IDLE    = 4'd0,
                     CMD_CON_RD  = 4'd1, // port 0xe0
                     CMD_ID_RD   = 4'd2, // $05f0 RING-ID
                     CMD_DEV_RD  = 4'd3, // $05f2..$05f5 RING-WORD/LAST/CELL
                     CMD_EVS_RD  = 4'd4, // $05f6 RING-EVSTAT
                     CMD_EVW_RD  = 4'd5, // $05f7 RING-EVWORD
                     CMD_ZERO_RD = 4'd6, // unmapped DEV# read -> 0x0000
                     CMD_CON_WR  = 4'd8, // port 0xf1
                     CMD_ENUM_WR = 4'd9, // $05f0 re-enumerate
                     CMD_DEV_WR  = 4'd10,// $05f2 / $05f4 (last = 0)
                     CMD_LAST_WR = 4'd11;// $05f3 / $05f5 (last = 1)

    localparam [2:0] H_IDLE = 3'd0,
                     H_ENUM = 3'd1,
                     H_KEY  = 3'd2,
                     H_DEV  = 3'd3,
                     H_EV   = 3'd4,
                     H_DROP = 3'd5;

    localparam [1:0] TX_IDLE  = 2'd0,
                     TX_ONE   = 2'd1,
                     TX_ENUM0 = 2'd2,
                     TX_PUTC0 = 2'd3;

    (* fsm_encoding = "none" *) reg [2:0] rx_mode;
    reg [3:0]  station_cnt /* verilator public_flat_rd */;
    reg        enum_done   /* verilator public_flat_rd */;

    reg [15:0] rin_sr;
    reg [2:0]  rin_cnt;
    reg        dev_rx_v;

    reg [7:0]  con_q0, con_q1;
    reg        con_v0, con_v1;
    assign rx_avail = con_v0;

    reg [5:0]  ev_rem;

    (* fsm_encoding = "none" *) reg [1:0] tx_st;
    reg [15:0] rout_sr;
    reg [2:0]  rout_cnt;

    reg        enum_req;
    reg        cred0, cred1;
    reg        dev_open;

    wire       rout_busy  = (tx_st != TX_IDLE);
    wire       is_putc0   = (tx_st == TX_PUTC0);
    wire       is_enum0   = (tx_st == TX_ENUM0);
    wire       putc_hold  = is_putc0 && (rout_cnt == 3'd7) && (hcmd != CMD_CON_WR);
    assign     rout_valid = rout_busy && !putc_hold;
    assign     rout_d     = rout_sr[1:0];
    assign     rout_last  = (tx_st == TX_ONE) && !dev_open && (rout_cnt == 3'd7);

    wire        rbeat7    = (rin_cnt == 3'd7);
    wire [15:0] rpkt      = {rin_d, rin_sr[15:2]};
    wire        is_h0     = (rpkt[15:12] == 4'd0);
    wire        is_enum_h = (rpkt[15:12] == 4'hf) && (rpkt[7:4] == 4'h0);
    wire        is_key_h  = is_h0 && (rpkt[7:4] == 4'h1);
    wire        is_ev_h   = is_h0 && (rpkt[7:4] == 4'h2);
    wire        is_dev_h  = is_h0 && !is_key_h && !is_ev_h;

    wire sr_free = !rout_busy && (rout_cnt == 3'd0);
    wire tx_idle = sr_free && !enum_req;
    wire wr_can  = tx_idle && (dev_open || !cred0);
    wire ev_has3 = (ev_rem[5:2] != 4'd0) || (&ev_rem[1:0]);

    wire con_pop = (hcmd == CMD_CON_RD) && con_v0;
    wire dev_pop = (hcmd == CMD_DEV_RD) && dev_rx_v;
    assign rin_ready = !dev_rx_v || dev_pop;

    wire ring_beat     = rin_valid && rin_ready;
    wire want_dev_push = (rx_mode == H_DEV) || ((rx_mode == H_IDLE) && is_dev_h);
    wire con_push      = rbeat7 && ring_beat && (rx_mode == H_KEY) && (!con_v1 || con_pop);
    wire dev_push      = rbeat7 && ring_beat && want_dev_push;

    // External 2114A di-bit event FIFO streaming & on-demand word assembly.
    wire ev_in_act  = ring_beat && (rx_mode == H_EV);
    wire ev_w_done  = ev_in_act && rbeat7;
    wire ev_rd_step = (hcmd == CMD_EVW_RD) && !rout_busy && !ev_in_act && (ev_rem != 6'd0);
    wire ev_pop     = ev_rd_step && (rout_cnt == 3'd7);

    assign ev_we = rst_n && ev_in_act;
    assign ev_re = rst_n && ev_rd_step;
    assign ed    = ev_we ? rin_d : 2'bz;

    wire tx_shift_act = rout_busy && !putc_hold && rout_ready;
    wire tx_beat7     = tx_shift_act && (rout_cnt == 3'd7);
    wire putc_start   = (hcmd == CMD_CON_WR) && wr_can && !dev_open;
    wire putc_done    = is_putc0 && tx_beat7;

    reg [15:0] io_rdata;
    reg        io_ready;
    always @* begin
        io_rdata = 16'd0;
        io_ready = 1'b1;
        case (hcmd)
            CMD_CON_RD: begin
                io_rdata = {8'd0, con_q0};
                io_ready = con_v0;
            end
            CMD_ID_RD:  io_rdata = {station_cnt, enum_done, 11'h267};
            CMD_DEV_RD: begin
                io_rdata = rin_sr;
                io_ready = dev_rx_v;
            end
            CMD_EVS_RD: io_rdata = {16{ev_has3}};
            CMD_EVW_RD: begin
                io_rdata = {ed, rout_sr[15:2]};
                io_ready = ev_pop;
            end
            CMD_CON_WR:  io_ready = putc_done;
            CMD_ENUM_WR: io_ready = wr_can && !dev_open;
            CMD_DEV_WR,
            CMD_LAST_WR: io_ready = wr_can;
            default: ;
        endcase
    end

    wire is_host_rd  = !hcmd[3] && (hcmd[2:0] != 3'd0);
    assign ad        = (rst_n && is_host_rd) ? io_rdata : 16'bz;
    assign io_wait_n = io_ready;

    wire enum_wr    = (hcmd == CMD_ENUM_WR) && wr_can && !dev_open;
    wire dev_wr     = ((hcmd == CMD_DEV_WR) || (hcmd == CMD_LAST_WR)) && wr_can;
    wire enum_start = sr_free && !dev_wr && !putc_start && enum_req && !dev_open;
    wire cred_fire  = tx_idle && !dev_open && cred0 &&
                      (hcmd != CMD_EVW_RD) && !putc_start && !dev_wr && !enum_wr;

    // Flat TX / event shifter muxing (eliminates nested 16-bit priority muxes).
    wire        tx_p1    = tx_beat7 && (is_enum0 || is_putc0);
    wire        sr_load  = tx_p1 || (!rout_busy && (dev_wr || putc_start || enum_start || cred_fire));
    wire        sr_shift = !sr_load && (tx_shift_act || ev_rd_step);
    wire [1:0]  sr_in2   = rout_busy ? 2'b00 : ed;

    wire [15:0] const_pkt = (enum_start || is_enum0) ? { {4{enum_start}}, 11'd0, 1'b1 } :
                                                       { TERM_ID, 7'd0, 3'b100, cred_fire, 1'b0 };
    wire [15:0] sr_ld_val = dev_wr    ? ad :
                            putc_done ? {8'd0, ad[7:0]} : const_pkt;

    // Control registers with synchronous reset (19 FFs).
    always @(posedge clk) begin
        if (!rst_n) begin
            rx_mode   <= H_IDLE;
            enum_done <= 1'b0;
            rin_cnt   <= 3'd0;
            con_v0    <= 1'b0;
            con_v1    <= 1'b0;
            ev_rem    <= 6'd0;
            dev_rx_v  <= 1'b0;
            tx_st     <= TX_IDLE;
            rout_cnt  <= 3'd0;
            enum_req  <= 1'b1;
            cred0     <= 1'b0;
            cred1     <= 1'b0;
            dev_open  <= 1'b0;
        end else begin
            if (ring_beat) begin
                rin_cnt <= rin_cnt + 3'd1;
                if (rbeat7) begin
                    case (rx_mode)
                        H_IDLE: begin
                            if (!rin_last) begin
                                if (is_enum_h)                       rx_mode <= H_ENUM;
                                else if (is_key_h)                   rx_mode <= H_KEY;
                                else if (is_ev_h && !(&ev_rem[5:2])) rx_mode <= H_EV;
                                else if (is_dev_h)                   rx_mode <= H_DEV;
                                else                                 rx_mode <= H_DROP;
                            end
                        end
                        H_ENUM: begin
                            enum_done <= 1'b1;
                            if (rin_last) rx_mode <= H_IDLE;
                        end
                        default: begin
                            if (rin_last) rx_mode <= H_IDLE;
                        end
                    endcase
                end
            end

            con_v0 <= con_push || (con_v0 && (!con_pop || con_v1));
            con_v1 <= con_push ? (con_v0 && !con_pop) : (con_v1 && !con_pop);

            cred0 <= con_pop ? 1'b1 : (cred_fire ? cred1 : cred0);
            cred1 <= con_pop ? (cred0 && !cred_fire) : (cred_fire ? 1'b0 : cred1);

            case ({ev_w_done, ev_pop})
                2'b10: ev_rem <= ev_rem + 6'd1;
                2'b01: ev_rem <= ev_rem - 6'd1;
                default: ;
            endcase

            if (dev_push)     dev_rx_v <= 1'b1;
            else if (dev_pop) dev_rx_v <= 1'b0;

            if (enum_wr) begin
                enum_req  <= 1'b1;
                enum_done <= 1'b0;
            end else if (enum_start) begin
                enum_req  <= 1'b0;
            end

            if (tx_shift_act || ev_rd_step)
                rout_cnt <= rout_cnt + 3'd1;

            if (rout_busy) begin
                if (tx_beat7)
                    tx_st <= (is_enum0 || is_putc0) ? TX_ONE : TX_IDLE;
            end else if (putc_start) begin
                tx_st <= TX_PUTC0;
            end else if (enum_start) begin
                tx_st <= TX_ENUM0;
            end else if (dev_wr || cred_fire) begin
                tx_st <= TX_ONE;
            end

            if (!rout_busy && dev_wr)
                dev_open <= (hcmd == CMD_DEV_WR);
        end
    end

    // Unreset shift/buffer data registers (54 FFs).
    always @(posedge clk) begin
        if (ring_beat) begin
            rin_sr <= rpkt;
            if (rbeat7 && (rx_mode == H_ENUM))
                station_cnt <= rpkt[3:0] - 4'd1;
        end

        if (con_push && (!con_v0 || (con_pop && !con_v1)))
            con_q0 <= rpkt[7:0];
        else if (con_pop)
            con_q0 <= con_q1;

        if (con_push)
            con_q1 <= rpkt[7:0];

        if (sr_load)
            rout_sr <= sr_ld_val;
        else if (sr_shift)
            rout_sr <= {sr_in2, rout_sr[15:2]};
    end
endmodule
