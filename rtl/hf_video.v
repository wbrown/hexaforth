// hf_video.v - monochrome 1-bit raster video scanout from main memory.
//
// Walks the display bitmap from DISP_BASE (MODEL.md, vm_constants.h), reads
// one W-bit cell every W active pixels, and shifts out one pixel per dot on
// vid_px alongside hsync, vsync and vde.  DISP_LEFT_LOW is 1, so bit 0 of
// each cell leaves the shift register first.  vid_px is 1 for a set bit
// (black ink when DISP_INK_BLACK is 1) and 0 during blanking.
//
// Default raster timings match the 16-bit machine's 512 by 342 display at
// 60.15 Hz (704 by 370 total dots, 15.6672 MHz dot rate) and the 32-bit and
// 64-bit machines' 768 by 576 display at 60 Hz (960 by 600 total dots,
// 34.56 MHz dot rate).
//
// When VNUM equals VDEN, clk is the dot clock and vid_px shifts out every
// pixel serially.  Setting VNUM and VDEN to the ratio of the dot clock to a
// slower memory clock advances the raster at physical frame rate so vreq
// steals the exact active scanout cycles from single-port memory.

module hf_video #(
    parameter W         = 16,
    parameter DISP_W    = (W == 16 ? 512 : 768),
    parameter DISP_H    = (W == 16 ? 342 : 576),
    parameter [W-1:0] DISP_BASE = (W == 64 ? 'h4000 : 'h8000),
    parameter H_FP      = (DISP_W == 512 ? 16  : 32),
    parameter H_SYNC    = (DISP_W == 512 ? 112 : 96),
    parameter H_BP      = 64,
    parameter V_FP      = (DISP_H == 342 ? 1   : 3),
    parameter V_SYNC    = (DISP_H == 342 ? 3   : 4),
    parameter V_BP      = (DISP_H == 342 ? 24  : 17),
    parameter VNUM      = 1,
    parameter VDEN      = 1
) (
    input  wire         clk,
    input  wire         rst,
    output wire [W-1:0] vaddr,
    output wire         vreq,
    input  wire [W-1:0] vdata,
    output reg          hsync,
    output reg          vsync,
    output reg          vde,
    output wire         vid_px
);
    localparam LOGW    = (W == 64 ? 6 : W == 32 ? 5 : 4);
    localparam [W-1:0] STRIDE = DISP_W / W;
    localparam H_TOTAL = DISP_W + H_FP + H_SYNC + H_BP;
    localparam V_TOTAL = DISP_H + V_FP + V_SYNC + V_BP;

    reg [10:0]  hx /* verilator public_flat_rd */;
    reg [10:0]  vy /* verilator public_flat_rd */;
    reg [W-1:0] row_base;
    reg [W-1:0] sr;
    reg         load_1, vde_1, hs_1, vs_1;

    wire active    = (hx < DISP_W) && (vy < DISP_H);
    wire hsync_raw = (hx >= DISP_W + H_FP) && (hx < DISP_W + H_FP + H_SYNC);
    wire vsync_raw = (vy >= DISP_H + V_FP) && (vy < DISP_H + V_FP + V_SYNC);
    wire [10-LOGW:0] col = hx[10:LOGW];

    assign vaddr = row_base + {{(W-(11-LOGW)){1'b0}}, col};

    generate
        if (VNUM == VDEN) begin : dot_clock
            assign vreq = !rst && active && (hx[LOGW-1:0] == {LOGW{1'b0}});

            always @(posedge clk) begin
                if (rst) begin
                    hx <= 0;
                    vy <= 0;
                    row_base <= DISP_BASE;
                    sr <= 0;
                    load_1 <= 0;
                    vde_1 <= 0;  hs_1 <= 0;  vs_1 <= 0;
                    vde <= 0;    hsync <= 0; vsync <= 0;
                end else begin
                    if (hx == H_TOTAL - 1) begin
                        hx <= 0;
                        if (vy == V_TOTAL - 1) begin
                            vy <= 0;
                            row_base <= DISP_BASE;
                        end else begin
                            vy <= vy + 11'd1;
                            if (vy + 11'd1 < DISP_H)
                                row_base <= row_base + STRIDE;
                            else
                                row_base <= DISP_BASE;
                        end
                    end else begin
                        hx <= hx + 11'd1;
                    end

                    load_1 <= vreq;
                    vde_1  <= active;
                    hs_1   <= hsync_raw;
                    vs_1   <= vsync_raw;

                    if (load_1)
                        sr <= vdata;
                    else if (vde)
                        sr <= {1'b0, sr[W-1:1]};
                    else
                        sr <= 0;

                    vde   <= vde_1;
                    hsync <= hs_1;
                    vsync <= vs_1;
                end
            end
        end else begin : mem_clock
            // Fractional dot advance when clk is slower than the external
            // pixel shift clock (VNUM > VDEN) or asynchronous to it.
            localparam [10:0] WHOLE = VNUM / VDEN;
            localparam [31:0] FRAC  = VNUM % VDEN;
            reg [31:0] acc;
            reg [10-LOGW:0] prev_col;
            reg        prev_act;
            wire [31:0] fsum   = acc + FRAC;
            wire        fcarry = fsum >= VDEN;
            wire [10:0] step   = WHOLE + {10'd0, fcarry};
            wire [10:0] rem_x  = H_TOTAL[10:0] - hx;
            wire        wrap_x = step >= rem_x;
            wire [10:0] next_hx = wrap_x ? (step - rem_x) : (hx + step);

            assign vreq = !rst && active && (!prev_act || (col != prev_col));

            always @(posedge clk) begin
                if (rst) begin
                    acc <= 0;
                    hx <= 0;
                    vy <= 0;
                    row_base <= DISP_BASE;
                    prev_col <= 0;
                    prev_act <= 0;
                    sr <= 0;
                    load_1 <= 0;
                    vde_1 <= 0;  hs_1 <= 0;  vs_1 <= 0;
                    vde <= 0;    hsync <= 0; vsync <= 0;
                end else begin
                    acc <= fcarry ? (fsum - VDEN) : fsum;
                    prev_col <= col;
                    prev_act <= active;
                    hx <= next_hx;
                    if (wrap_x) begin
                        if (vy == V_TOTAL - 1) begin
                            vy <= 0;
                            row_base <= DISP_BASE;
                        end else begin
                            vy <= vy + 11'd1;
                            if (vy + 11'd1 < DISP_H)
                                row_base <= row_base + STRIDE;
                            else
                                row_base <= DISP_BASE;
                        end
                    end

                    load_1 <= vreq;
                    vde_1  <= active;
                    hs_1   <= hsync_raw;
                    vs_1   <= vsync_raw;
                    if (load_1) sr <= vdata;
                    vde   <= vde_1;
                    hsync <= hs_1;
                    vsync <= vs_1;
                end
            end
        end
    endgenerate

    assign vid_px = vde ? sr[0] : 1'b0;
endmodule
