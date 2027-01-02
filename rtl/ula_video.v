// ula_video.v - 40-pin plastic DIP CRT Video & System Timing ULA (38 signal
// pins plus VCC and GND, zero internal RAM blocks, zero multipliers, zero
// transparent latches).
//
// Fits a <1,000-gate 1979 single-layer-metal 40-pin ULA (CDI HCS-1200 /
// Ferranti 5C and 5R/RA class).  Divides the crystal input (dot_clk) by DIV
// onto clk_out (DIV = 4 for 3.92 MHz split-bus or 4-bank interleaved MK4116-2,
// Intel 2118-3 or 4164-15 DRAM from a 15.6672 MHz crystal, DIV = 6 for
// 2.61 MHz MK4116-3 DRAM, DIV = 4 with PIX_DIV = 2 for 7.83 MHz SRAM from a
// 31.3344 MHz crystal, or DIV = 13 for 1.205 MHz two-phase DRAM), pulses ALE
// on dot tick 1 into transparent 74S373 latches, drives row/col multiplexed
// CRT and HBLANK refresh addresses on va_mux[6:0] + v_bank so the upper 64KB
// VRAM bus (0x8000..0xFFFF) isolates behind two 74LS245 transceivers without
// stealing lower-64KB CPU code or VAR_BASE cycles, refreshes all 128 lower-bank
// MK4116 rows every 1.92 ms (3 rows per HBLANK on lref_n), and scans 512 by 342
// monochrome video onto hsync, vsync, vde and vid_px at 60.15 Hz.
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//   16  vd[15:0]                  16-bit VRAM pixel data input bus
//    8  va_mux[6:0], v_bank       7-bit row/col/refresh mux + upper bank select
//    4  bank_busy[3:0]            74LS175 4-bank RAS# precharge busy sense
//    3  ale, v_wait_n, lref_n     address latch enable, CRT active#, refresh#
//    4  hsync, vsync, vde, vid_px 512 by 342 @ 60.15 Hz CRT video
//    3  dot_clk, clk_out, rst_n   crystal input, system clock out, reset#

module ula_video #(
    parameter DIV        = 4,
    parameter PIX_DIV    = 1,
    parameter SPLIT_VRAM = 1
) (
    input  wire        dot_clk,
    output wire        clk_out,
    input  wire        rst_n,

    input  wire [15:0] vd,
    output wire [6:0]  va_mux,
    output wire        v_bank,
    input  wire [3:0]  bank_busy,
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

    // ------------------- 512 x 342 @ 60.15 Hz scanout & HBLANK RAS# refresh
    reg [9:0]  hx;
    reg [8:0]  vy;
    reg [15:0] vbuf;
    reg [15:0] sr;
    reg [8:0]  req_vy;
    reg [4:0]  req_col;
    reg        want_vbuf;
    reg        v_wait_q;

    reg [6:0]  ref_row;
    reg        want_lref;
    reg        lref_q;

    wire [8:0] vy_next = (vy == 9'd369) ? 9'd0 : (vy + 9'd1);

    wire v_phase13    = MUX13 && v_wait_q && (div_cnt >= 4'd1) && (div_cnt <= 4'd4);
    wire v_steal      = !MUX13 && v_wait_q;
    wire lref_phase13 = MUX13 && lref_q   && (div_cnt >= 4'd1) && (div_cnt <= 4'd4);
    wire lref_steal   = !MUX13 && lref_q;
    wire lref_bus     = MUX13 ? lref_phase13 : lref_steal;

    wire ale_vid13 = v_phase13 && (div_cnt <= 4'd2);
    wire ale_cpu13 = (div_cnt == 4'd5) || (div_cnt == 4'd6);
    wire ale_norm  = (div_cnt == 4'd1);
    assign ale     = rst_n && (MUX13 ? (ale_vid13 || ale_cpu13) : ale_norm);

    wire [1:0] v_bank_idx = SPLIT_VRAM ? {1'b1, req_col[0]} : req_col[1:0];
    wire       v_bank_hit = bank_busy[v_bank_idx];
    wire       lbank_busy = bank_busy[0] | bank_busy[1];

    wire v_latch_edge = MUX13 ? (v_phase13    && (div_cnt == 4'd4))
                              : (v_steal      && (div_cnt == DIV_LAST));
    wire lref_end     = MUX13 ? (lref_phase13 && (div_cnt == 4'd4))
                              : (lref_steal   && (div_cnt == DIV_LAST));

    wire [6:0] v_row = {req_vy[2:0], req_col[4:1]};
    wire [6:0] v_col = {1'b0, req_vy[8:3]};

    assign va_mux   = lref_bus ? ref_row : (ale ? v_row : v_col);
    assign v_bank   = req_col[0];
    assign vid_px   = vde ? sr[0] : 1'b0;
    assign v_wait_n = !(v_wait_q || (MUX13 && v_phase13));
    assign lref_n   = !lref_bus;

    // Three HBLANK RAS#-only refresh triggers per scanline (hx = 528, 560, 592)
    // refresh 128 lower-bank MK4116 rows every 42.67 lines (1.92 ms < 2.0 ms).
    wire hblank_ref = (hx[9:7] == 3'b100) && (hx[6:5] != 2'b11) && (hx[4:0] == 5'b10000);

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
            hx        <= 10'd640;
            vy        <= 9'd369;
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
                if (hx == 10'd703) begin
                    hx  <= 10'd0;
                    vy  <= vy_next;
                    vde <= (vy_next < 9'd342);
                    if (vy_next < 9'd342) begin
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

                    if ((hx == 10'd672) && (vy_next < 9'd342)) begin
                        want_vbuf <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                    end else if ((vy < 9'd342) && (hx < 10'd511) &&
                                 (hx[3:0] == 4'd15) && (hx[8:4] < 5'd30)) begin
                        want_vbuf <= 1'b1;
                        if (MUX13 && (div_cnt == 4'd0)) v_wait_q <= 1'b1;
                    end
                end

                hsync <= (hx >= 10'd527) && (hx < 10'd639);
                vsync <= (((hx == 10'd703) ? vy_next : vy) >= 9'd343) &&
                         (((hx == 10'd703) ? vy_next : vy) <  9'd346);
            end
        end
    end

    // Unreset pixel/prefetch data registers (always loaded before vde asserts).
    always @(posedge dot_clk) begin
        if (v_latch_edge) vbuf <= vd;

        if (rst_n && pix_step) begin
            if (hx == 10'd703) begin
                if (vy_next < 9'd342) begin
                    sr      <= v_latch_edge ? vd : vbuf;
                    req_vy  <= vy_next;
                    req_col <= 5'd1;
                end
            end else if ((hx == 10'd672) && (vy_next < 9'd342)) begin
                req_vy  <= vy_next;
                req_col <= 5'd0;
            end else if ((vy < 9'd342) && (hx < 10'd511)) begin
                if (hx[3:0] == 4'd15) begin
                    sr <= v_latch_edge ? vd : vbuf;
                    if (hx[8:4] < 5'd30) begin
                        req_vy  <= vy;
                        req_col <= hx[8:4] + 5'd2;
                    end
                end else begin
                    sr <= {1'b0, sr[15:1]};
                end
            end
        end
    end
endmodule
