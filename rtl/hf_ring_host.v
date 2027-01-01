// hf_ring_host.v - master adapter between the CPU and the 16-bit parcel ring.
//
// Station 0 on the ring.  On reset (or a write to device cell 0), sends an
// OP_ENUM (0x01) frame around the loop to number all stations and records
// the station count.
//
// Console characters written to port 0xf1 leave as OP_PUTC (0x10) frames to
// TERM_ID.  OP_KEY (0x11) frames arriving for station 0 enter a 16-byte
// console queue that answers ports 0xe0 and 0xe1; popping a byte sends a
// 1-parcel OP_CREDIT (0x12) frame back to TERM_ID so console input never
// blocks other traffic on the ring.
//
// All other frames addressed to station 0 enter either the input event
// queue (OP_EVENT 0x20, behind device cells 0x5f6 and 0x5f7) or the
// 1,024-parcel reply FIFO behind device cells 0x5f0..0x5f5 (ports 0xc0 and
// 0xc1), inside the 0..0x3fff device window and clear of virtio slot headers:
//     0x5f0  RING-ID         read: {station_cnt[3:0], enum_done, 11'h267}; write: re-enumerate
//     0x5f1  RING-STAT       read: bit 0 rx_valid, bit 1 rx_last, bit 2 rx_cell,
//                                  bit 3 tx_ready, bits 15..4 queued parcel count
//     0x5f2  RING-WORD       read/write one 16-bit parcel (last = 0 on write)
//     0x5f3  RING-LAST       read/write one 16-bit parcel (last = 1 on write)
//     0x5f4  RING-CELL       read/write one W-bit cell as W/16 parcels (last = 0)
//     0x5f5  RING-LAST-CELL  read/write one W-bit cell (last = 1 on final parcel)
//     0x5f6  RING-EV?        read: true when 3 event words (type, code, value) wait
//     0x5f7  RING-EV         read: pop one 16-bit event word

module hf_ring_host #(
    parameter W = 64,
    parameter [3:0] TERM_ID = 4'd1
) (
    input  wire         clk,
    input  wire         rst,

    // Console interface to hexaforth.v (ports 0xf1, 0xe0, 0xe1).
    input  wire         cpu_tx_valid,
    input  wire [7:0]   cpu_tx_data,
    output wire         cpu_tx_ready,
    output wire         cpu_rx_valid,
    output wire [7:0]   cpu_rx_data,
    input  wire         cpu_rx_ready,

    // Device cell interface to hexaforth.v (ports 0xc0, 0xc1).
    input  wire [W-1:0] dev_addr,
    input  wire         dev_re,
    input  wire         dev_we,
    input  wire [W-1:0] dev_wdata,
    output reg  [W-1:0] dev_rdata,
    output reg          dev_rready,
    output reg          dev_wready,

    // Ring link out (to first station) and in (from last station).
    output reg          out_valid,
    input  wire         out_ready,
    output reg          out_last,
    output reg  [15:0]  out_data,

    input  wire         in_valid,
    output reg          in_ready,
    input  wire         in_last,
    input  wire [15:0]  in_data
);
    localparam NP = W / 16;

    // ------------------------------------------------- incoming ring demux
    localparam H_IDLE = 3'd0,
               H_ENUM = 3'd1,
               H_KEY  = 3'd2,
               H_DEV  = 3'd3,
               H_EV   = 3'd4;
    reg [2:0] rx_mode;
    reg       rx_drop;
    reg [3:0] station_cnt;
    reg       enum_done;

    // 16-byte console RX queue.
    reg [7:0] con_q [0:15];
    reg [3:0] con_w, con_r;
    reg [4:0] con_cnt;
    assign cpu_rx_valid = (con_cnt != 5'd0);
    assign cpu_rx_data  = con_q[con_r];

    // 256-word input event RX queue (holds up to 85 3-word events).
    reg [15:0] evf [0:255];
    reg [7:0]  ev_w, ev_r;
    reg [8:0]  ev_cnt;

    // 1,024-parcel device RX block RAM FIFO + 4-slot staging registers.
    reg [16:0] rxf [0:1023];
    reg [9:0]  rxf_w, rxf_r;
    reg [10:0] rxf_cnt;
    reg [16:0] rxf_q;
    reg        rxf_qv;

    reg [15:0] stg_d [0:3];
    reg        stg_l [0:3];
    reg [2:0]  stg_cnt;

    wire is_enum_hdr = (in_data[15:12] == 4'hf) && (in_data[7:0] == 8'h01);
    wire is_key_hdr  = (in_data[15:12] == 4'd0) && (in_data[7:0] == 8'h11);
    wire is_ev_hdr   = (in_data[15:12] == 4'd0) && (in_data[7:0] == 8'h20);
    wire is_dev_hdr  = (in_data[15:12] == 4'd0) && (in_data[7:0] != 8'h11) &&
                       (in_data[7:0] != 8'h20);

    wire con_space = (con_cnt < 5'd16);
    wire ev_room   = (ev_cnt <= 9'd252);
    wire ev_space  = (ev_cnt < 9'd256);
    wire rxf_space = (rxf_cnt < 11'd1024);

    reg con_push, ev_push, rxf_push;
    always @* begin
        in_ready = 1'b1;
        con_push = 1'b0;
        ev_push  = 1'b0;
        rxf_push = 1'b0;

        if (rx_drop) begin
            in_ready = 1'b1;
        end else begin
            case (rx_mode)
                H_IDLE: begin
                    if (in_valid) begin
                        if (is_enum_hdr || is_key_hdr || is_ev_hdr) begin
                            in_ready = 1'b1;
                        end else if (is_dev_hdr) begin
                            in_ready = rxf_space;
                            rxf_push = rxf_space;
                        end else begin
                            in_ready = 1'b1;
                        end
                    end
                end
                H_ENUM: in_ready = 1'b1;
                H_KEY: begin
                    in_ready = 1'b1;
                    con_push = in_valid && con_space;
                end
                H_EV: begin
                    in_ready = 1'b1;
                    ev_push  = in_valid && ev_space;
                end
                H_DEV: begin
                    in_ready = rxf_space;
                    rxf_push = in_valid && rxf_space;
                end
                default: in_ready = 1'b1;
            endcase
        end
    end

    // Staging consumption by CPU reads (device cells 0x5f0..0x5f7).
    localparam [W-1:0] RING_BASE = 'h5f0;
    wire        addr_low = (dev_addr[W-1:3] == RING_BASE[W-1:3]);
    wire [2:0]  reg_sel  = dev_addr[2:0];
    wire [2:0]  pop_n    = (!dev_re || !addr_low) ? 3'd0 :
                           (reg_sel == 3'd2 || reg_sel == 3'd3) ? 3'd1 :
                           (reg_sel == 3'd4 || reg_sel == 3'd5) ? NP[2:0] : 3'd0;
    wire [2:0]  after_pop  = stg_cnt - pop_n;
    wire        stg_take_q = rxf_qv && (after_pop < NP[2:0]);
    wire        rxf_pull   = (rxf_cnt != 11'd0) && (!rxf_qv || stg_take_q);

    // ------------------------------------------------ outgoing ring arbiter
    wire pipe_free = !out_valid || out_ready;

    reg        enum_req;
    reg        enum_step;
    reg        putc_step;
    reg [7:0]  putc_byte;
    reg [4:0]  credit_pend;
    reg        dev_open;
    reg [W-1:0] tx_buf;
    reg [2:0]  tx_left;
    reg        tx_close;

    wire tx_idle = !enum_req && !enum_step && !putc_step && (tx_left == 3'd0);
    assign cpu_tx_ready = tx_idle && (credit_pend == 5'd0) && !dev_open && pipe_free;

    wire cred_send = (tx_left == 3'd0) && !enum_step && !putc_step &&
                     !(enum_req && !dev_open) && (credit_pend != 5'd0) &&
                     !dev_open && pipe_free;

    reg        load_out, next_last;
    reg [15:0] next_data;

    always @* begin
        load_out  = 1'b0;
        next_last = 1'b0;
        next_data = 16'd0;

        if (tx_left != 3'd0) begin
            load_out  = pipe_free;
            next_last = tx_close && (tx_left == 3'd1);
            next_data = tx_buf[15:0];
        end else if (enum_step) begin
            load_out  = pipe_free;
            next_last = 1'b1;
            next_data = 16'd1;
        end else if (putc_step) begin
            load_out  = pipe_free;
            next_last = 1'b1;
            next_data = {8'd0, putc_byte};
        end else if (enum_req && !dev_open) begin
            load_out  = pipe_free;
            next_last = 1'b0;
            next_data = {4'hf, 4'd0, 8'h01};
        end else if (credit_pend != 5'd0 && !dev_open) begin
            load_out  = pipe_free;
            next_last = 1'b1;
            next_data = {TERM_ID, 4'd0, 8'h12};
        end else if (cpu_tx_valid && !dev_open) begin
            load_out  = pipe_free;
            next_last = 1'b0;
            next_data = {TERM_ID, 4'd0, 8'h10};
        end
    end

    // ----------------------------------------- device cell read/ready muxes
    wire [11:0] total_rx = {1'b0, rxf_cnt} + {11'd0, rxf_qv} + {9'd0, stg_cnt};
    wire [15:0] stat_w   = {total_rx, tx_idle, (stg_cnt == NP[2:0]),
                            (stg_cnt != 3'd0 && stg_l[0]), (stg_cnt != 3'd0)};

    wire [W-1:0] cell_assembled;
    generate
        if (W == 16) begin : cell16
            assign cell_assembled = stg_d[0];
        end else if (W == 32) begin : cell32
            assign cell_assembled = {stg_d[1], stg_d[0]};
        end else begin : cell64
            assign cell_assembled = {stg_d[3], stg_d[2], stg_d[1], stg_d[0]};
        end
    endgenerate

    // Write readiness: wait when TX shifter or console/enum packet is mid-flight.
    wire wr_can = tx_idle;

    always @* begin
        dev_rdata  = {W{1'b0}};
        dev_rready = 1'b1;
        dev_wready = 1'b1;

        if (addr_low) begin
            case (reg_sel)
                3'd0: begin
                    dev_rdata[15:0] = {station_cnt, enum_done, 11'h267};
                    dev_wready      = wr_can && !dev_open;
                end
                3'd1: begin
                    dev_rdata[15:0] = stat_w;
                end
                3'd2, 3'd3: begin
                    dev_rdata[15:0] = stg_d[0];
                    dev_rready      = (stg_cnt >= 3'd1);
                    dev_wready      = wr_can;
                end
                3'd4, 3'd5: begin
                    dev_rdata  = cell_assembled;
                    dev_rready = (stg_cnt == NP[2:0]);
                    dev_wready = wr_can;
                end
                3'd6: begin
                    dev_rdata = (ev_cnt >= 9'd3) ? {W{1'b1}} : {W{1'b0}};
                end
                3'd7: begin
                    dev_rdata[15:0] = evf[ev_r];
                    dev_rready      = (ev_cnt != 9'd0);
                end
                default: ;
            endcase
        end
    end

    // Staging next values after pop_n and optional stg_take_q.
    reg [15:0] sh_d [0:3];
    reg        sh_l [0:3];
    integer ka, kc;
    always @* begin
        for (ka = 0; ka < 4; ka = ka + 1) begin
            sh_d[ka] = 16'd0;
            sh_l[ka] = 1'b0;
        end
        if (pop_n == 3'd0) begin
            for (ka = 0; ka < 4; ka = ka + 1) begin
                sh_d[ka] = stg_d[ka];
                sh_l[ka] = stg_l[ka];
            end
        end else if (pop_n == 3'd1 && NP > 1) begin
            sh_d[0] = stg_d[1];  sh_l[0] = stg_l[1];
            sh_d[1] = stg_d[2];  sh_l[1] = stg_l[2];
            sh_d[2] = stg_d[3];  sh_l[2] = stg_l[3];
        end
        if (stg_take_q) begin
            sh_d[after_pop[1:0]] = rxf_q[15:0];
            sh_l[after_pop[1:0]] = rxf_q[16];
        end
    end

    wire con_pop = cpu_rx_ready && (con_cnt != 5'd0);
    wire ev_pop  = dev_re && addr_low && (reg_sel == 3'd7) && (ev_cnt != 9'd0);

    always @(posedge clk) begin
        if (rxf_push) rxf[rxf_w] <= {in_last, in_data};
        if (rxf_pull) rxf_q <= rxf[rxf_r];
        if (ev_push)  evf[ev_w] <= in_data;
    end

    always @(posedge clk) begin
        if (rst) begin
            rx_mode     <= H_IDLE;
            rx_drop     <= 1'b0;
            station_cnt <= 4'd0;
            enum_done   <= 1'b0;
            con_w       <= 4'd0;
            con_r       <= 4'd0;
            con_cnt     <= 5'd0;
            ev_w        <= 8'd0;
            ev_r        <= 8'd0;
            ev_cnt      <= 9'd0;
            rxf_w       <= 10'd0;
            rxf_r       <= 10'd0;
            rxf_cnt     <= 11'd0;
            rxf_qv      <= 1'b0;
            stg_cnt     <= 3'd0;
            for (kc = 0; kc < 4; kc = kc + 1) begin
                stg_d[kc] <= 16'd0;
                stg_l[kc] <= 1'b0;
            end
            out_valid   <= 1'b0;
            out_last    <= 1'b0;
            out_data    <= 16'd0;
            enum_req    <= 1'b1;
            enum_step   <= 1'b0;
            putc_step   <= 1'b0;
            putc_byte   <= 8'd0;
            credit_pend <= 5'd0;
            dev_open    <= 1'b0;
            tx_buf      <= {W{1'b0}};
            tx_left     <= 3'd0;
            tx_close    <= 1'b0;
        end else begin
            // Incoming ring framing.
            if (in_valid && in_ready) begin
                if (rx_drop) begin
                    if (in_last) rx_drop <= 1'b0;
                end else begin
                    case (rx_mode)
                        H_IDLE: begin
                            if (!in_last) begin
                                if (is_enum_hdr)             rx_mode <= H_ENUM;
                                else if (is_key_hdr)         rx_mode <= H_KEY;
                                else if (is_ev_hdr && ev_room) rx_mode <= H_EV;
                                else if (is_dev_hdr)         rx_mode <= H_DEV;
                                else                         rx_drop <= 1'b1;
                            end
                        end
                        H_ENUM: begin
                            station_cnt <= in_data[3:0] - 4'd1;
                            enum_done   <= 1'b1;
                            if (in_last) rx_mode <= H_IDLE;
                        end
                        default: begin
                            if (in_last) rx_mode <= H_IDLE;
                        end
                    endcase
                end
            end

            // Console RX queue and terminal flow-control credits.
            if (con_push) begin
                con_q[con_w] <= in_data[7:0];
                con_w        <= con_w + 4'd1;
            end
            if (con_pop) begin
                con_r <= con_r + 4'd1;
            end
            case ({con_push, con_pop})
                2'b10: con_cnt <= con_cnt + 5'd1;
                2'b01: con_cnt <= con_cnt - 5'd1;
                default: ;
            endcase
            case ({con_pop, cred_send})
                2'b10: credit_pend <= credit_pend + 5'd1;
                2'b01: credit_pend <= credit_pend - 5'd1;
                default: ;
            endcase

            // Input event RX queue.
            if (ev_push) ev_w <= ev_w + 8'd1;
            if (ev_pop)  ev_r <= ev_r + 8'd1;
            case ({ev_push, ev_pop})
                2'b10: ev_cnt <= ev_cnt + 9'd1;
                2'b01: ev_cnt <= ev_cnt - 9'd1;
                default: ;
            endcase

            // Device RX block RAM FIFO pointers and staging registers.
            if (rxf_push) rxf_w <= rxf_w + 10'd1;
            if (rxf_pull) rxf_r <= rxf_r + 10'd1;
            case ({rxf_push, rxf_pull})
                2'b10: rxf_cnt <= rxf_cnt + 11'd1;
                2'b01: rxf_cnt <= rxf_cnt - 11'd1;
                default: ;
            endcase
            if (rxf_pull)        rxf_qv <= 1'b1;
            else if (stg_take_q) rxf_qv <= 1'b0;

            for (kc = 0; kc < 4; kc = kc + 1) begin
                stg_d[kc] <= sh_d[kc];
                stg_l[kc] <= sh_l[kc];
            end
            stg_cnt <= after_pop + {2'd0, stg_take_q};

            // Outgoing ring pipeline register.
            if (load_out) begin
                out_valid <= 1'b1;
                out_last  <= next_last;
                out_data  <= next_data;
            end else if (out_ready) begin
                out_valid <= 1'b0;
            end

            // Outgoing ring state updates.
            if (tx_left != 3'd0) begin
                if (pipe_free) begin
                    tx_buf  <= tx_buf >> 16;
                    tx_left <= tx_left - 3'd1;
                end
            end else if (enum_step) begin
                if (pipe_free) enum_step <= 1'b0;
            end else if (putc_step) begin
                if (pipe_free) putc_step <= 1'b0;
            end else if (enum_req && !dev_open) begin
                if (pipe_free) begin
                    enum_req  <= 1'b0;
                    enum_step <= 1'b1;
                end
            end else if (credit_pend != 5'd0 && !dev_open) begin
                // 1-parcel OP_CREDIT frame sent via load_out; credit_pend updated above.
            end else if (cpu_tx_valid && !dev_open) begin
                if (pipe_free) begin
                    putc_byte <= cpu_tx_data;
                    putc_step <= 1'b1;
                end
            end

            // Device cell writes from CPU.
            if (dev_we && addr_low) begin
                case (reg_sel)
                    3'd0: begin
                        enum_req  <= 1'b1;
                        enum_done <= 1'b0;
                    end
                    3'd2: begin
                        tx_buf          <= {W{1'b0}};
                        tx_buf[15:0]    <= dev_wdata[15:0];
                        tx_left         <= 3'd1;
                        tx_close        <= 1'b0;
                        dev_open        <= 1'b1;
                    end
                    3'd3: begin
                        tx_buf          <= {W{1'b0}};
                        tx_buf[15:0]    <= dev_wdata[15:0];
                        tx_left         <= 3'd1;
                        tx_close        <= 1'b1;
                        dev_open        <= 1'b0;
                    end
                    3'd4: begin
                        tx_buf   <= dev_wdata;
                        tx_left  <= NP[2:0];
                        tx_close <= 1'b0;
                        dev_open <= 1'b1;
                    end
                    3'd5: begin
                        tx_buf   <= dev_wdata;
                        tx_left  <= NP[2:0];
                        tx_close <= 1'b1;
                        dev_open <= 1'b0;
                    end
                    default: ;
                endcase
            end
        end
    end
endmodule
