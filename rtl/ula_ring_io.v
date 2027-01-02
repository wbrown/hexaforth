// ula_ring_io.v - 40-pin plastic DIP 2-Bit Parcel Ring and Serial/MFM
// Companion ULA (36 signal pins plus VCC and GND, zero internal RAM blocks,
// zero hardware multipliers, zero transparent latches).
//
// Fits a ~950-gate 1979 single-layer-metal ULA by sharing one 16-bit parcel
// shift register (`ring_sr`) across incoming headers, `OP_ENUM` station
// numbering, and outgoing frames (`tx_lock`), with zero-buffer cut-through
// wire-through on `R_PASS` payload parcels and one unified 8-bit serial /
// PS/2 / IBM `$A1FE`/`$A1FB` MFM shift register.

module ula_ring_io (
    input  wire        clk,
    input  wire        rst_n,

    input  wire [1:0]  rin_d,
    input  wire        rin_last,
    input  wire        rin_valid,
    output reg         rin_ready,

    output wire [1:0]  rout_d,
    output wire        rout_last,
    output wire        rout_valid,
    input  wire        rout_ready,

    inout  wire [7:0]  md,
    input  wire [2:0]  io_a,
    input  wire        io_cs_n,
    input  wire        mwe_n,
    output reg         io_wait_n,

    output wire        lat_we_n,
    output reg         lat_oe_n,
    input  wire [1:0]  strap,
    inout  wire [7:0]  gpio
);
    wire io_rd = rst_n && !io_cs_n &&  mwe_n;
    wire io_wr = rst_n && !io_cs_n && !mwe_n;

    assign lat_we_n = !(io_wr && (io_a == 3'd3));

    // ---------------------- 2-bit cut-through parcel ring (single ring_sr)
    localparam [1:0] R_IDLE = 2'd0,
                     R_PASS = 2'd1,
                     R_MINE = 2'd2,
                     R_ENUM = 2'd3;

    localparam [1:0] RM_COLLECT = 2'd0,
                     RM_RX_HOLD = 2'd1,
                     RM_TX      = 2'd2,
                     RM_TX_LAST = 2'd3;

    (* fsm_encoding = "none" *) reg [1:0] rstate;
    (* fsm_encoding = "none" *) reg [1:0] rmode;
    reg [3:0]  my_id;
    reg [15:0] ring_sr;
    reg [2:0]  ring_cnt;
    reg        rx_last_q;
    reg        byte_hi;
    reg        tx_lock;

    wire       out_shifting = rmode[1];
    wire       rx_full      = (rmode == RM_RX_HOLD);
    wire       wire_pass    = (rstate == R_PASS) && (rmode == RM_COLLECT);

    assign     rout_valid   = out_shifting ? 1'b1 : (wire_pass ? rin_valid : 1'b0);
    assign     rout_d       = out_shifting ? ring_sr[1:0] : rin_d;
    assign     rout_last    = out_shifting ? ((rmode == RM_TX_LAST) && (ring_cnt == 3'd7)) :
                                             (wire_pass && rin_last);

    wire        beat7       = (ring_cnt == 3'd7);
    wire [15:0] pkt_data    = {rin_d, ring_sr[13:0]};
    wire        is_enum     = (pkt_data[15:12] == 4'hf) && (pkt_data[7:0] == 8'h01);
    wire        for_me      = !is_enum && (pkt_data[15:12] == my_id);

    wire        claim_req   = io_wr && (io_a == 3'd0);
    wire        can_claim   = (rstate == R_IDLE) && (rmode == RM_COLLECT) && (ring_cnt == 3'd0);
    wire        cpu_rx_req  = io_rd && (io_a == 3'd1);
    wire        cpu_tx_req  = io_wr && ((io_a == 3'd1) || (io_a == 3'd2));
    wire        tx_can      = (rmode == RM_COLLECT) && (tx_lock || can_claim);

    always @* begin
        if (wire_pass)
            rin_ready = rout_ready;
        else if (rmode != RM_COLLECT || tx_lock || (claim_req && can_claim) || (cpu_tx_req && can_claim))
            rin_ready = 1'b0;
        else
            rin_ready = 1'b1;
    end

    // ---------------- Unified 8-bit Serial/PS2/MFM shifter and 8-pin GPIO
    (* fsm_encoding = "none" *) reg [1:0] ser_mode;
    reg       wgate_n;
    reg       wgate_oe;
    reg       am_arm;
    reg       c_prev;

    reg [7:0] ser_sh;
    reg [7:0] sr_rx_buf;
    reg       sr_rx_full;
    reg       rx_par;
    reg [3:0] ser_cnt;
    reg       ser_tx;

    wire [7:0] gpio_pin = gpio;
    wire       tx_busy  = ser_tx && (ser_cnt != 4'd0);

    assign gpio[0]   = 1'bz;
    assign gpio[1]   = (rst_n && (ser_mode == 2'b00)) ?
                       ((ser_tx && ser_cnt == 4'd10) ? 1'b0 : tx_busy ? ser_sh[0] : 1'b1) : 1'bz;
    wire sclk_fall  = c_prev && !gpio_pin[0];
    wire sdat_in    = gpio_pin[1];
    wire ser_rd_req = io_rd && (io_a == 3'd6);
    wire ser_wr_req = io_wr && (io_a == 3'd6);

    assign gpio[2]   = (rst_n && (ser_mode == 2'b00)) ?
                       (!lat_oe_n && !sr_rx_full && !tx_busy && (ser_cnt == 4'd0) && !ser_wr_req) :
                       (rst_n && (ser_mode == 2'b10) && tx_busy) ? ser_sh[0] : 1'bz;
    assign gpio[6:3] = 4'bz;
    assign gpio[7]   = (rst_n && wgate_oe) ? wgate_n : 1'bz;

    wire ser_tx_hold = (ser_mode == 2'b10) ? (tx_busy && sr_rx_full) :
                       (tx_busy || (!ser_tx && ((ser_cnt != 4'd0) || !gpio_pin[0]) && (ser_mode == 2'b00)));

    always @* begin
        io_wait_n = 1'b1;
        if (cpu_rx_req && !rx_full)         io_wait_n = 1'b0;
        else if (cpu_tx_req && !tx_can)     io_wait_n = 1'b0;
        else if (ser_rd_req && !sr_rx_full) io_wait_n = 1'b0;
        else if (ser_wr_req && ser_tx_hold) io_wait_n = 1'b0;
    end

    wire tx_act = tx_busy || ((ser_mode == 2'b10) && ser_tx && sr_rx_full);
    reg [7:0] rd_byte;
    always @* begin
        case (io_a[1:0])
            2'd0: rd_byte = io_a[2] ? {gpio_pin[7:2], tx_act, sr_rx_full} :
                                      {my_id, strap[1], tx_lock, rx_last_q, rx_full};
            2'd1: rd_byte = ring_sr[7:0];
            default: rd_byte = io_a[2] ? sr_rx_buf : {6'd0, strap};
        endcase
    end

    assign md = io_rd ? rd_byte : 8'bz;

    wire pop_ser_rx  = ser_rd_req && sr_rx_full;
    wire push_ser_tx = ser_wr_req && io_wait_n;
    wire wr_cfg      = io_wr && (io_a == 3'd5);

    wire [15:0] mfm_w = {sdat_in, ser_sh[6:0], sr_rx_buf};
    wire mfm_am_hit   = (ser_mode == 2'b10) && sclk_fall && !tx_busy && am_arm &&
                        ((mfm_w == 16'ha1fe) || (mfm_w == 16'ha1fb));

    always @(posedge clk) begin
        if (!rst_n) begin
            rstate     <= R_IDLE;
            rmode      <= RM_COLLECT;
            my_id      <= 4'd1;
            ring_sr    <= 16'd0;
            ring_cnt   <= 3'd0;
            rx_last_q  <= 1'b0;
            byte_hi    <= 1'b0;
            tx_lock    <= 1'b0;

            lat_oe_n   <= 1'b1;
            wgate_n    <= 1'b1;
            wgate_oe   <= 1'b0;
            ser_mode   <= 2'b00;
            am_arm     <= 1'b0;
            c_prev     <= 1'b1;
            ser_sh     <= 8'd0;
            sr_rx_buf  <= 8'd0;
            sr_rx_full <= 1'b0;
            rx_par     <= 1'b0;
            ser_cnt    <= 4'd0;
            ser_tx     <= 1'b0;
        end else begin
            c_prev <= gpio_pin[0];

            // ---------------- Single-register 2-bit parcel ring tap
            if (claim_req && can_claim) begin
                tx_lock <= md[0];
                byte_hi <= 1'b0;
            end

            if (out_shifting) begin
                if (rout_ready) begin
                    if (beat7) begin
                        ring_cnt <= 3'd0;
                        rmode    <= RM_COLLECT;
                        if (rmode == RM_TX_LAST) tx_lock <= 1'b0;
                    end else begin
                        ring_sr  <= {2'b00, ring_sr[15:2]};
                        ring_cnt <= ring_cnt + 3'd1;
                    end
                end
            end else if (rx_full) begin
                if (cpu_rx_req) begin
                    if (!byte_hi) begin
                        ring_sr[7:0] <= ring_sr[15:8];
                        byte_hi      <= 1'b1;
                    end else begin
                        byte_hi <= 1'b0;
                        rmode   <= RM_COLLECT;
                    end
                end
            end else if (wire_pass) begin
                if (rin_valid && rout_ready && rin_last)
                    rstate <= R_IDLE;
            end else if (cpu_tx_req && tx_can) begin
                tx_lock <= 1'b1;
                if (!byte_hi) begin
                    ring_sr[7:0] <= md;
                    byte_hi      <= 1'b1;
                end else begin
                    ring_sr[15:8] <= md;
                    byte_hi       <= 1'b0;
                    ring_cnt      <= 3'd0;
                    rmode         <= (io_a == 3'd2) ? RM_TX_LAST : RM_TX;
                end
            end else if (rin_valid && rin_ready) begin
                if (!beat7) begin
                    ring_sr[13:0] <= {rin_d, ring_sr[13:2]};
                    ring_cnt      <= ring_cnt + 3'd1;
                end else begin
                    ring_cnt <= 3'd0;
                    if ((rstate == R_MINE) || ((rstate == R_IDLE) && for_me)) begin
                        ring_sr   <= pkt_data;
                        rx_last_q <= rin_last;
                        byte_hi   <= 1'b0;
                        rmode     <= RM_RX_HOLD;
                        rstate    <= rin_last ? R_IDLE : R_MINE;
                    end else if (rstate == R_ENUM) begin
                        my_id   <= pkt_data[3:0];
                        ring_sr <= {12'd0, pkt_data[3:0] + 4'd1};
                        rmode   <= rin_last ? RM_TX_LAST : RM_TX;
                        if (rin_last) rstate <= R_IDLE;
                    end else begin
                        ring_sr <= pkt_data;
                        rmode   <= rin_last ? RM_TX_LAST : RM_TX;
                        if (!rin_last)
                            rstate <= is_enum ? R_ENUM : R_PASS;
                    end
                end
            end

            // ---------------- Latch OE, WGATE# and unified serial shifter
            if (io_wr && (io_a == 3'd4)) begin
                lat_oe_n <= !md[0];
                wgate_oe <= md[1];
                wgate_n  <= md[2];
            end

            if (wr_cfg) begin
                ser_mode   <= md[1:0];
                am_arm     <= md[3];
                ser_cnt    <= 4'd0;
                ser_tx     <= 1'b0;
                sr_rx_full <= 1'b0;
            end else begin
                if (pop_ser_rx) sr_rx_full <= 1'b0;

                if (push_ser_tx && !tx_busy) begin
                    ser_sh  <= md;
                    ser_tx  <= 1'b1;
                    ser_cnt <= (ser_mode == 2'b00) ? 4'd10 : 4'd8;
                    if (ser_mode == 2'b10) sr_rx_full <= 1'b0;
                end else begin
                    if (push_ser_tx && tx_busy && (ser_mode == 2'b10)) begin
                        sr_rx_buf  <= md;
                        sr_rx_full <= 1'b1;
                    end
                    if (tx_busy) begin
                        if (ser_mode == 2'b00) begin
                            if (ser_cnt == 4'd10) begin
                                ser_cnt <= 4'd9;
                            end else if (ser_cnt == 4'd1) begin
                                ser_cnt <= 4'd0;
                                ser_tx  <= 1'b0;
                            end else begin
                                ser_sh  <= {1'b1, ser_sh[7:1]};
                                ser_cnt <= ser_cnt - 4'd1;
                            end
                        end else if ((ser_mode == 2'b10) && sclk_fall) begin
                            if (ser_cnt == 4'd1) begin
                                if (sr_rx_full) begin
                                    ser_sh     <= sr_rx_buf;
                                    sr_rx_full <= 1'b0;
                                    ser_cnt    <= 4'd8;
                                end else begin
                                    ser_cnt <= 4'd0;
                                    ser_tx  <= 1'b0;
                                end
                            end else begin
                                ser_sh  <= {1'b0, ser_sh[7:1]};
                                ser_cnt <= ser_cnt - 4'd1;
                            end
                        end
                    end else begin
                    case (ser_mode)
                        2'b00: begin
                            if (ser_cnt == 4'd0) begin
                                if (!gpio_pin[0]) ser_cnt <= 4'd1;
                            end else if (ser_cnt <= 4'd8) begin
                                ser_sh  <= {gpio_pin[0], ser_sh[7:1]};
                                ser_cnt <= ser_cnt + 4'd1;
                            end else begin
                                if (gpio_pin[0]) begin
                                    sr_rx_buf  <= ser_sh;
                                    sr_rx_full <= 1'b1;
                                end
                                ser_cnt <= 4'd0;
                            end
                        end

                        2'b01: begin
                            if (sclk_fall) begin
                                if (ser_cnt == 4'd0) begin
                                    if (!sdat_in) ser_cnt <= 4'd1;
                                end else if (ser_cnt <= 4'd8) begin
                                    ser_sh  <= {sdat_in, ser_sh[7:1]};
                                    ser_cnt <= ser_cnt + 4'd1;
                                end else if (ser_cnt == 4'd9) begin
                                    rx_par  <= sdat_in;
                                    ser_cnt <= 4'd10;
                                end else begin
                                    if ((^ser_sh ^ rx_par) && sdat_in) begin
                                        sr_rx_buf  <= ser_sh;
                                        sr_rx_full <= 1'b1;
                                    end
                                    ser_cnt <= 4'd0;
                                end
                            end
                        end

                         2'b10: begin
                            if (sclk_fall) begin
                                if (am_arm) begin
                                    if (mfm_am_hit) begin
                                        am_arm     <= 1'b0;
                                        ser_cnt    <= 4'd0;
                                        sr_rx_full <= 1'b1;
                                    end else begin
                                        ser_sh[6:0] <= {sdat_in, ser_sh[6:1]};
                                        sr_rx_buf   <= {ser_sh[0], sr_rx_buf[7:1]};
                                    end
                                end else if (ser_cnt == 4'd7) begin
                                    sr_rx_buf  <= {sdat_in, ser_sh[6:0]};
                                    ser_cnt    <= 4'd0;
                                    sr_rx_full <= 1'b1;
                                end else begin
                                    ser_sh[6:0] <= {sdat_in, ser_sh[6:1]};
                                    ser_cnt     <= ser_cnt + 4'd1;
                                end
                            end
                        end

                        default: ;
                    endcase
                    end
                end
            end
        end
    end
endmodule
