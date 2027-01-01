// hf_mem.v - the machine's memory: an array of cells with one write port
// and one read port (one pseudo-dual-port block RAM array on an FPGA).
//
// An address is the number of a cell.  A read gives the whole cell in the
// next cycle, or in the one after with LAT = 2.
//
// When MUXED is 0, the single read port serves video scanout when vreq is
// high and serves CPU fetches and data reads otherwise; the arbiter holds
// CPU reads off during vreq.  When MUXED is 1 (two 416 ns memory phases
// inside one 833 ns 1.2 MHz clock), phase 0 serves video scanout and
// phase 1 serves the CPU's single-port read or write.
//
// The CPU's read serves instructions and data alike.  An instruction is 16
// bits, so a cell wider than that holds several, the first in the low bits.
// rslot says which is wanted, and it arrives in the low 16 bits of the
// data in place of what was there; for a read of data rslot is zero and
// the cell arrives as it is.
//
// Only the low AB bits of an address are used, so an address past the end
// wraps.  rok low makes a read return zero.  A read sees the memory as it
// was before a write in the same cycle.

module hf_mem #(
    parameter W     = 64,           // cell width
    parameter AB    = 14,           // log2 of the size in cells
    parameter INIT  = "",           // if set, a hex file with a cell on each line
    parameter LAT   = 1,            // cycles from address to data: 1, or 2 with
                                    // the output registered
    parameter MUXED = 0             // 1 models two memory phases per slow clk
) (
    input  wire        clk,
    input  wire [W-1:0] raddr,
    input  wire [1:0]  rslot,
    input  wire        rok,
    output wire [W-1:0] rdata,
    output wire [W-1:0] rpre,       // rdata before the output register
    input  wire [W-1:0] waddr,
    input  wire        we,
    input  wire [W-1:0] wdata,
    input  wire [W-1:0] vaddr,
    input  wire        vreq,
    output wire [W-1:0] vdata
);
    reg [W-1:0] m [0:(1<<AB)-1] /* verilator public_flat_rd */;
    reg [W-1:0] q_raw;
    reg [1:0]   slot_q;
    reg         rok_q;
    initial if (INIT != "") $readmemh(INIT, m);

    generate
        if (MUXED) begin : two_phase
            reg [W-1:0] vq;
            always @(posedge clk) begin
                if (vreq) vq <= m[vaddr[AB-1:0]];
                if (we)   m[waddr[AB-1:0]] <= wdata;
                else      q_raw <= m[raddr[AB-1:0]];
                slot_q <= rslot;
                rok_q  <= rok;
            end
            assign vdata = vq;
        end else begin : one_read
            wire [AB-1:0] rd_addr = vreq ? vaddr[AB-1:0] : raddr[AB-1:0];
            always @(posedge clk) begin
                if (we) m[waddr[AB-1:0]] <= wdata;
                q_raw  <= m[rd_addr];
                slot_q <= rslot;
                rok_q  <= rok;
            end
            assign vdata = q_raw;
        end
    endgenerate

    wire [W-1:0] q = rok_q ? q_raw : {W{1'b0}};

    wire [W-1:0] rd1;
    generate
        if (W == 16) begin : one
            assign rd1 = q;
        end else begin : several
            wire [W-1:0] down = q >> {slot_q, 4'b0000};
            assign rd1 = {q[W-1:16], down[15:0]};
        end
    endgenerate
    assign rpre = rd1;
    generate
        if (LAT == 2) begin : outreg
            reg [W-1:0] rd2;
            always @(posedge clk) rd2 <= rd1;
            assign rdata = rd2;
        end else begin : direct
            assign rdata = rd1;
        end
    endgenerate
endmodule
