// ula_video.v - 40-pin plastic DIP CRT Video & System Timing ULA (25 signal
// pins plus 13 NC, VCC and GND, zero internal RAM blocks, zero multipliers,
// zero transparent latches).
//
// Fits a <1,000-gate 1979 single-layer-metal 40-pin ULA (CDI HCS-1200 /
// Ferranti 5C class).  Divides the crystal input (dot_clk) by DIV onto
// clk_out (DIV = 4 for 3.92 MHz DRAM from a 15.6672 MHz crystal or 7.83 MHz
// SRAM with PIX_DIV = 2 from a 31.3344 MHz crystal; DIV = 13 for 1.205 MHz
// two-phase DRAM from 15.6672 MHz), generates ALE and v_wait_n across the
// shared 16-bit multiplexed AD[15:0] bus, and scans the 512 by 342 monochrome
// display from 0x8000 in main memory onto hsync, vsync, vde and vid_px at
// 60.15 Hz.
//
// Pin budget (25 signal pins + 13 NC + VCC + GND = 40 pins):
//   16  ad[15:0]                  multiplexed address and data bus
//    2  ale, v_wait_n             bus address latch enable and DMA wait#
//    4  hsync, vsync, vde, vid_px 512 by 342 @ 60.15 Hz CRT video
//    3  dot_clk, clk_out, rst_n   crystal input, system clock out, reset#

module ula_video #(
    parameter DIV     = 4,
    parameter PIX_DIV = 1
) (
    input  wire        dot_clk,
    output wire        clk_out,
    input  wire        rst_n,

    inout  wire [15:0] ad,
    output wire        ale,
    output wire        v_wait_n,

    output reg         hsync,
    output reg         vsync,
    output reg         vde,
    output wire        vid_px
);
    localparam MUX13 = (DIV >= 13);
    localparam [3:0] DIV_LAST = DIV - 1;
    localparam [3:0] CLK_FALL = MUX13 ? 4'd4 : 4'd1;

    reg [3:0] div_cnt;
    reg       clk_reg;
    reg       pix_tog;
    reg       rst_d;
    assign clk_out = clk_reg;

    wire sys_end  = (div_cnt == DIV_LAST);
    wire pix_step = (PIX_DIV == 1) ? 1'b1 : pix_tog;

    // ----------------------------------- 512 x 342 @ 60.15 Hz video scanout
    reg [9:0]  hx;
    reg [8:0]  vy;
    reg [15:0] vbuf;
    reg [15:0] sr;
    reg [8:0]  req_vy;
    reg [4:0]  req_col;
    reg        want_vbuf;
    reg        v_wait_q;

    wire [8:0]  vy_next = (vy == 9'd369) ? 9'd0 : (vy + 9'd1);
    wire [15:0] vaddr   = {2'b10, req_vy, req_col};

    wire v_phase13 = MUX13 && v_wait_q && (div_cnt >= 4'd1) && (div_cnt <= 4'd4);
    wire v_steal   = !MUX13 && v_wait_q;
    wire v_bus     = MUX13 ? v_phase13 : v_steal;

    wire ale_vid13 = v_phase13 && (div_cnt <= 4'd2);
    wire ale_cpu13 = (div_cnt == 4'd5) || (div_cnt == 4'd6);
    wire ale_norm  = (div_cnt == 4'd1);
    assign ale     = rst_n && (MUX13 ? (ale_vid13 || ale_cpu13) : ale_norm);

    wire v_latch_edge = MUX13 ? (v_phase13 && (div_cnt == 4'd4))
                              : (v_steal   && (div_cnt == 4'd3));

    assign vid_px   = vde ? sr[0] : 1'b0;
    assign ad       = (rst_n && v_bus && ale) ? vaddr : 16'bz;
    assign v_wait_n = !(v_wait_q || (MUX13 && v_phase13));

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

            if (div_cnt == 4'd0)
                v_wait_q <= want_vbuf;

            if (v_latch_edge) begin
                want_vbuf <= 1'b0;
                if (MUX13) v_wait_q <= 1'b0;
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
        if (v_latch_edge) vbuf <= ad;

        if (rst_n && pix_step) begin
            if (hx == 10'd703) begin
                if (vy_next < 9'd342) begin
                    sr      <= v_latch_edge ? ad : vbuf;
                    req_vy  <= vy_next;
                    req_col <= 5'd1;
                end
            end else if ((hx == 10'd672) && (vy_next < 9'd342)) begin
                req_vy  <= vy_next;
                req_col <= 5'd0;
            end else if ((vy < 9'd342) && (hx < 10'd511)) begin
                if (hx[3:0] == 4'd15) begin
                    sr <= v_latch_edge ? ad : vbuf;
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
