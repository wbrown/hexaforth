// ula_video.v - 40-pin plastic DIP CRT Video & System Timing ULA (38 signal
// pins plus VCC and GND, zero internal RAM blocks, zero multipliers, zero
// transparent latches).
//
// ula_video fits a <1,000-gate 1979 single-layer-metal 40-pin ULA (CDI
// HCS-1200 or Ferranti 5C and 5R/RA class).  Pin ntsc selects one of two
// raster standards without Forth or framebuffer changes:
//   - ntsc = 0: 22.25 kHz progressive 704 x 370 @ 60.15 Hz TTL CRT monitor
//               from a 15.6672 MHz crystal (3.92 MHz CPU at DIV = 4).
//   - ntsc = 1: 15.734 kHz RS-170 interlaced 910 x 525i (59.94 Hz field and
//               29.97 Hz frame, 455-dot half-line VSYNC interlace) monochrome
//               composite monitor from a 14.31818 MHz (4 x fSC) crystal
//               (3.58 MHz CPU at DIV = 4).  The 512 x 342 active area is
//               centered inside title-safe overscan.
//
// ula_video drives row, column and HBLANK RAS# refresh addresses on
// va_mux[6:0] and v_bank.  Two 74LS245 transceivers isolate upper 64KB VRAM
// ($8000..$FFFF) so CRT scanout does not steal lower-64KB CPU cycles.
// HBLANK lref_n refreshes all 128 MK4116 rows inside 2.0 ms (3 rows per
// HBLANK = 1.92 ms when ntsc = 0; 5 rows per HBLANK = 1.63 ms across all four
// banks when ntsc = 1).
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//   16  vd[15:0]                       16-bit VRAM pixel data input bus
//    8  va_mux[6:0], v_bank            7-bit row/col/refresh mux + upper bank
//    3  lbank_busy, ubank_busy[1:0]    74LS175 lower & upper RAS# busy sense
//    1  ntsc                           0 = 22.25 kHz 370p60, 1 = RS-170 525i
//    3  ale, v_wait_n, lref_n          ALE, CRT active#, HBLANK refresh#
//    4  hsync, vsync, vde, vid_px      sync and 1-bit monochrome video out
//    3  dot_clk, clk_out, rst_n        crystal input, system clock out, reset#

module ula_video #(
    parameter DIV     = 4,
    parameter PIX_DIV = 1
) (
    input  wire        dot_clk,
    output wire        clk_out,
    input  wire        rst_n,

    input  wire        ntsc,
    input  wire [15:0] vd,
    output wire [6:0]  va_mux,
    output wire        v_bank,
    input  wire        lbank_busy,
    input  wire [1:0]  ubank_busy,
    output wire        ale,
    output wire        v_wait_n,
    output wire        lref_n,

    output reg         hsync,
    output reg         vsync,
    output reg         vde,
    output wire        vid_px
);
    localparam MUX13 = (DIV >= 13);
    localparam [3:0] DIV_LAST = DIV - 1;
    localparam [3:0] CLK_FALL = MUX13 ? 4'd4 : ((DIV / 2) - 1);

    reg [3:0] div_cnt;
    reg       clk_reg;
    reg       pix_tog;
    reg       rst_d;
    assign clk_out = clk_reg;

    wire sys_end  = (div_cnt == DIV_LAST);
    wire pix_step = (PIX_DIV == 1) ? 1'b1 : pix_tog;

    // ------------ 370p60 TTL & RS-170 525i scanout + HBLANK RAS# refresh
    // vy advances at hx_pre0 (32 dots before active pixel 0) so vy and field
    // directly address both col-0 prefetch and cols 1..31 without extra muxes.
    reg [9:0]  hx;
    reg [8:0]  vy;
    reg        field;
    reg        line_act;
    reg [15:0] vbuf;
    reg [15:0] sr;
    reg [4:0]  req_col;
    reg        want_vbuf;
    reg        v_wait_q;

    reg [6:0]  ref_row;
    reg        want_lref;
    reg        lref_q;

    wire [9:0] hx_last   = ntsc ? 10'd909 : 10'd703;
    wire [9:0] hx_pre0   = ntsc ? 10'd878 : 10'd672;
    wire [8:0] vy_last   = ntsc ? (field ? 9'd261 : 9'd262) : 9'd369;
    wire       vy_wrap   = (vy == vy_last);
    wire [8:0] vy_next   = vy_wrap ? 9'd0 : (vy + 9'd1);
    wire       nxt_field = ntsc && (vy_wrap ? !field : field);

    wire [8:0] nxt_fby   = ntsc ? {vy_next[7:0], nxt_field} : vy_next;
    wire       nxt_act   = (!ntsc || !vy_next[8]) && (nxt_fby < 9'd342);
    wire [8:0] fb_y      = ntsc ? {vy[7:0], field} : vy;

    wire v_phase13    = MUX13 && v_wait_q && (div_cnt >= 4'd1) && (div_cnt <= 4'd4);
    wire v_steal      = !MUX13 && v_wait_q;
    wire lref_phase13 = MUX13 && lref_q   && (div_cnt >= 4'd1) && (div_cnt <= 4'd4);
    wire lref_steal   = !MUX13 && lref_q;
    wire lref_bus     = MUX13 ? lref_phase13 : lref_steal;

    wire ale_vid13 = v_phase13 && (div_cnt <= 4'd2);
    wire ale_cpu13 = (div_cnt == 4'd5) || (div_cnt == 4'd6);
    wire ale_norm  = (div_cnt == 4'd1);
    assign ale     = rst_n && (MUX13 ? (ale_vid13 || ale_cpu13) : ale_norm);

    wire v_bank_hit = ubank_busy[req_col[0]];

    wire v_latch_edge = MUX13 ? (v_phase13    && (div_cnt == 4'd4))
                              : (v_steal      && (div_cnt == DIV_LAST));
    wire lref_end     = MUX13 ? (lref_phase13 && (div_cnt == 4'd4))
                              : (lref_steal   && (div_cnt == DIV_LAST));

    wire [6:0] v_row = {fb_y[2:0], req_col[4:1]};
    wire [6:0] v_col = {1'b0, fb_y[8:3]};

    assign va_mux   = lref_bus ? ref_row : (ale ? v_row : v_col);
    assign v_bank   = req_col[0];
    assign vid_px   = vde ? sr[0] : 1'b0;
    assign v_wait_n = !(v_wait_q || (MUX13 && v_phase13));
    assign lref_n   = !lref_bus;

    wire ref_3      = (hx[9:7] == 3'b100) && (hx[6:5] != 2'b11);
    wire ref_5      = ntsc && ((hx[9:5] == 5'b10011) || (hx[9:5] == 5'b10100));
    wire hblank_ref = (ref_3 || ref_5) && (hx[4:0] == 5'b10000);

    // HSYNC: 528..639 (7.15 us) in 370p60; 640..703 (4.47 us RS-170) in 525i.
    // VSYNC: 3.000 lines (344..346 in 370p60; 216..218 in 525i).  In 525i,
    // VSYNC rises at hx = 185 before even field 0 and at hx = 640 before odd
    // field 1 for an exact 262.5-line (238,875-dot) half-line interlace.
    wire hs_prog = (hx[9:7] == 3'b100) && (hx[6:4] != 3'd0);
    wire hs_ntsc = (hx[9:6] == 4'd10);
    wire vs_edge = (ntsc && field) ? (hx == 10'd185) : (hx == 10'd640);
    wire vs_win  = (vy[8:7] == {~ntsc, ntsc}) && (vy[6:3] == 4'b1011) &&
                   !vy[2] && !(vy[1] & vy[0]);

    always @(posedge dot_clk) begin
        if (!rst_n) begin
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
            hx        <= ntsc ? 10'd840 : 10'd640;
            vy        <= ntsc ? 9'd261  : 9'd369;
            field     <= ntsc;
            line_act  <= 1'b0;
            want_vbuf <= 1'b0;
            v_wait_q  <= 1'b0;
            ref_row   <= 7'd0;
            want_lref <= 1'b0;
            lref_q    <= 1'b0;
            hsync     <= 1'b0;
            vsync     <= 1'b0;
            vde       <= 1'b0;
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

            if (div_cnt == 4'd0) begin
                v_wait_q <= want_vbuf && (MUX13 || !v_bank_hit);
                lref_q   <= want_lref && !want_vbuf && (MUX13 || !lbank_busy);
            end

            if (v_latch_edge) begin
                want_vbuf <= 1'b0;
                if (MUX13) v_wait_q <= 1'b0;
            end

            if (lref_end) begin
                want_lref <= 1'b0;
                ref_row   <= ref_row + 7'd1;
                if (MUX13) lref_q <= 1'b0;
            end

            if (pix_step) begin
                if (hx == hx_last) begin
                    hx  <= 10'd0;
                    vde <= line_act;
                    if (line_act) begin
                        want_vbuf <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                    end
                end else begin
                    hx <= hx + 10'd1;
                    if (hx == 10'd511) vde <= 1'b0;

                    if (hblank_ref) begin
                        want_lref <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) lref_q <= 1'b1;
                    end

                    if (hx == hx_pre0) begin
                        vy       <= vy_next;
                        field    <= nxt_field;
                        line_act <= nxt_act;
                        if (nxt_act) begin
                            want_vbuf <= 1'b1;
                            if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                        end
                    end else if (vde && (hx != 10'd511) &&
                                 (hx[3:0] == 4'd15) && (hx[8:4] < 5'd30)) begin
                        want_vbuf <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                    end
                end

                hsync <= ntsc ? hs_ntsc : hs_prog;
                if (vs_edge) vsync <= vs_win;
            end
        end
    end

    // Unreset pixel/prefetch data registers (always loaded before vde asserts).
    wire [15:0] vbuf_now = v_latch_edge ? vd : vbuf;
    always @(posedge dot_clk) begin
        if (v_latch_edge) vbuf <= vd;

        if (rst_n && pix_step) begin
            if (hx == hx_last) begin
                if (line_act) begin
                    sr      <= vbuf_now;
                    req_col <= 5'd1;
                end
            end else if (hx == hx_pre0) begin
                req_col <= 5'd0;
            end else if (vde && (hx != 10'd511)) begin
                if (hx[3:0] == 4'd15) begin
                    sr <= vbuf_now;
                    if (hx[8:4] < 5'd30)
                        req_col <= hx[8:4] + 5'd2;
                end else begin
                    sr <= {1'b0, sr[15:1]};
                end
            end
        end
    end
endmodule
