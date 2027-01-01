// ula_ctrl.v - 40-pin plastic DIP Workstation Control ULA (38 signal pins
// plus VCC and GND, zero internal RAM blocks, zero multipliers, zero latches).
//
// Sequences the bit-sliced CPU array (4, 8 or 16 copies of ula_slice4.v)
// across the shared multiplexed AD bus: latches 16-bit instructions from
// AD[15:0], drives 1-cycle broadcast control words onto ctl[10:0] for common
// Forth primitives, sequences single-bank 2148 stack POP2 refills, 1-bit
// shifts, shift-and-add multiplies, variable addresses, long literals, port
// reads/writes and cooperative task-switch stack-depth loads.
//
// Pin budget (38 signal pins + VCC + GND = 40 pins):
//   16  ad[15:0]                       multiplexed instruction / address / data bus
//    5  ale, wait_n, rx_avail, dev_n, we_n
//   11  ctl[10:0]                      broadcast control bus to ula_slice4 & 74LS193
//    3  z_all, cmp_msb, q0_in          feedback from slice array
//    1  flag_out                       comparison / branch / key? flag to slice array
//    2  clk, rst_n

module ula_ctrl (
    input  wire        clk,
    input  wire        rst_n,

    inout  wire [15:0] ad,
    input  wire        ale,
    input  wire        wait_n,
    input  wire        rx_avail,
    output wire        dev_n,
    output wire        we_n,

    output reg  [10:0] ctl,

    input  wire        z_all,
    input  wire        cmp_msb,
    input  wire        q0_in,
    output reg         flag_out
);
    // -------------------------------------------------------- state registers
    localparam S_BOOT0   = 4'd0,
               S_BOOT1   = 4'd1,
               S_BOOT2   = 4'd2,
               S_RUN     = 4'd3,
               S_SH_STEP = 4'd4,
               S_MUL_STP = 4'd5,
               S_IO_RD   = 4'd6,
               S_IO_WR1  = 4'd7,
               S_IO_WR2  = 4'd8,
               S_IO_BUSW = 4'd9,
               S_PD_EX   = 4'd10,
               S_SP      = 4'd11,
               S_RSP     = 4'd12,
               S_FLUSH   = 4'd13,
               S_HALT    = 4'd14;

    reg [3:0]  state /* verilator public_flat_rd */;
    reg [1:0]  w_strap;     // 00: 16-bit, 01: 32-bit, 10: 64-bit (latched in S_BOOT0)
    reg [15:0] ir    /* verilator public_flat_rd */;
    reg        have_cur /* verilator public_flat_rd */;

    reg        have_a;
    reg        have_b;
    reg        have_slow;
    reg        have_pop2;
    reg        have_io_in;

    reg [5:0]  sh_cnt;
    reg [7:0]  io_port;
    reg        io_small;

    reg [7:0]  dsp /* verilator public_flat_rd */;
    reg [7:0]  rsp /* verilator public_flat_rd */;
    reg [7:0]  newdepth;
    reg [2:0]  dstep;

    reg        we_q /* verilator public_flat_rd */;
    reg        we_is_var;
    reg [15:0] we_vaddr;

    // -------------------------------------------------------- instruction decode
    wire        is_lit   = ir[15];
    wire        is_var   = is_lit && (ir[13:12] == 2'd3);
    wire        is_vf    = is_var && !ir[14];
    wire        is_vs    = is_var &&  ir[14];
    wire        is_slit  = is_lit && (ir[13:12] == 2'd0);
    wire        is_llit  = is_lit && (ir[13:12] == 2'd1 || ir[13:12] == 2'd2);

    wire [15:0] vaddr16  = (w_strap == 2'd0) ? {4'b0010, ir[11:0]} :
                           (w_strap == 2'd1) ? {4'b0001, ir[11:0]} :
                                               {3'b000, ir[11], ~ir[11], ir[10:0]};

    wire [1:0]  op_type  = ir[14:13];
    wire        is_ubr   = !is_lit && (op_type == 2'd0);
    wire        is_zbr   = !is_lit && (op_type == 2'd1);
    wire        is_call  = !is_lit && (op_type == 2'd2);
    wire        is_alu   = !is_lit && (op_type == 2'd3);

    wire        ret      = ir[12];
    wire [1:0]  in_mux   = ir[11:10];
    wire [1:0]  out_mux  = ir[9:8];
    wire [3:0]  alu_op   = ir[7:4];
    wire [1:0]  dfield   = ir[3:2];
    wire [1:0]  rfield   = ir[1:0];

    wire        need_a    = (is_alu && (in_mux == 2'd2)) || is_vf;
    wire        need_b    = (is_alu && (alu_op == 4'd14)) || is_llit;
    wire        is_shift  = is_alu && ((alu_op == 4'd12) || (alu_op == 4'd13));
    wire        is_mul    = is_alu && (alu_op == 4'd7);
    wire        is_io_rd  = is_alu && (alu_op == 4'd15);
    wire        is_io_wr  = is_alu && (out_mux == 2'd2);
    wire        need_pop2 = is_alu && ((dfield == 2'd2) || (rfield == 2'd2));

    // Check whether {out_mux, dfield, rfield, ret} fits in route16.
    reg        has_fast_route;
    reg [3:0]  fast_route;
    always @* begin
        has_fast_route = 1'b1;
        fast_route     = 4'd0;
        case ({ret, out_mux, dfield, rfield})
            7'b0_00_00_00: fast_route = 4'd0;
            7'b0_00_01_00: fast_route = 4'd1;
            7'b0_00_11_00: fast_route = 4'd2;
            7'b0_00_01_11: fast_route = 4'd3;
            7'b1_00_00_11: fast_route = 4'd4;
            7'b1_00_01_11: fast_route = 4'd5;
            7'b1_00_11_11: fast_route = 4'd6;
            7'b0_01_11_01: fast_route = 4'd7;
            7'b0_01_00_01: fast_route = 4'd8;
            7'b0_01_00_00: fast_route = 4'd9;
            7'b0_11_11_00: fast_route = 4'd10;
            7'b0_11_00_00: fast_route = 4'd11;
            7'b1_11_11_11: fast_route = 4'd12;
            7'b0_00_11_11: fast_route = 4'd13;
            7'b0_00_00_11: fast_route = 4'd14;
            7'b0_00_00_01: fast_route = 4'd15;
            default:       has_fast_route = 1'b0;
        endcase
    end

    // Map alu_op to op4 (0..14).
    reg [3:0] alu_op4;
    reg       has_fast_op;
    always @* begin
        has_fast_op = 1'b1;
        case (alu_op)
            4'd0:  alu_op4 = 4'd0;
            4'd1:  alu_op4 = 4'd1;
            4'd2:  alu_op4 = 4'd2;
            4'd3:  alu_op4 = 4'd3;
            4'd4:  alu_op4 = 4'd4;
            4'd5:  alu_op4 = 4'd5;
            4'd6:  alu_op4 = 4'd6;
            4'd8:  alu_op4 = 4'd7;
            4'd9:  alu_op4 = 4'd8;
            4'd10: alu_op4 = 4'd9;
            4'd11: alu_op4 = 4'd10;
            4'd7, 4'd12, 4'd13: alu_op4 = 4'd11; // acc
            4'd14, 4'd15: begin alu_op4 = 4'd12; has_fast_op = 1'b0; end // b_val
            default: alu_op4 = 4'd0;
        endcase
    end

    wire can_fast_alu = is_alu && !is_io_wr && has_fast_route && has_fast_op;
    wire enter_sp_w   = is_io_wr && io_small &&
                        ((io_port == 8'hd0) || (io_port == 8'hd1));

    // -------------------------------------------------------- sequencing
    wire bus_free = !we_q && wait_n;
    wire is_halt_ins = (state == S_RUN) && have_cur && (ir == 16'd0);

    reg        do_fetch_ins;
    reg        do_mem_a;
    reg        do_mem_b;
    reg        do_int_bus;
    reg [15:0] int_ale_tag;
    reg        do_ext_io;
    reg        do_ext_io_we;
    reg [15:0] ext_io_addr;
    reg        ext_io_use_ioa;

    reg [10:0] data_ctl;
    reg [10:0] ale_ctl;
    reg        ctrl_ad_oe;
    reg [15:0] ctrl_ad_val;

    wire [15:0] llit_lo16 = (ir[13:12] == 2'd1) ? {ir[3:0], 12'd0} : 16'd0;

    always @* begin
        do_fetch_ins   = 1'b0;
        do_mem_a       = 1'b0;
        do_mem_b       = 1'b0;
        do_int_bus     = 1'b0;
        int_ale_tag    = 16'hff00;
        do_ext_io      = 1'b0;
        do_ext_io_we   = 1'b0;
        ext_io_addr    = 16'h0000;
        ext_io_use_ioa = 1'b0;
        data_ctl       = 11'h010; // CTL_NOP
        ctrl_ad_oe     = 1'b0;
        ctrl_ad_val    = 16'd0;

        case (state)
            S_BOOT0: begin
                data_ctl = 11'h010;
            end
            S_BOOT1: begin
                do_int_bus  = 1'b1;
                data_ctl    = 11'h01c; // CTL_LOAD_DSP (-4 = 0xfc)
                ctrl_ad_oe  = !ale;
                ctrl_ad_val = 16'h00fc;
            end
            S_BOOT2: begin
                do_int_bus  = 1'b1;
                data_ctl    = 11'h01d; // CTL_LOAD_RSP (-3 = 0xfd)
                ctrl_ad_oe  = !ale;
                ctrl_ad_val = 16'h00fd;
            end

            S_RUN: begin
                if (!have_cur) begin
                    if (bus_free) begin
                        do_fetch_ins = 1'b1;
                        data_ctl     = 11'h014; // CTL_FETCH
                    end
                end else if (is_halt_ins) begin
                    data_ctl = 11'h011; // CTL_FLUSH before S_HALT
                end else if (need_a && !have_a) begin
                    if (bus_free) begin
                        do_mem_a = 1'b1;
                        data_ctl = 11'h015; // CTL_LATCH_A
                    end
                end else if (is_llit && !have_b) begin
                    if (bus_free) begin
                        do_int_bus  = 1'b1;
                        int_ale_tag = {12'hff1, 2'b00, ir[13:12]};
                        data_ctl    = 11'h017; // CTL_LATCH_B
                        ctrl_ad_oe  = !ale;
                        ctrl_ad_val = llit_lo16;
                    end
                end else if (!is_llit && need_b && !have_b) begin
                    if (bus_free) begin
                        do_mem_b = 1'b1;
                        data_ctl = 11'h017; // CTL_LATCH_B
                    end
                end else if (is_shift && !have_slow) begin
                    if (bus_free) begin
                        do_int_bus = 1'b1;
                        data_ctl   = 11'h020 | {9'd0, in_mux}; // CTL_LOAD_SH
                    end
                end else if (is_mul && !have_slow) begin
                    data_ctl = 11'h028 | {9'd0, in_mux}; // CTL_LOAD_MUL
                end else if (is_io_rd && !have_io_in) begin
                    if (bus_free) begin
                        do_int_bus = 1'b1;
                        data_ctl   = 11'h030 | {9'd0, in_mux}; // CTL_IO_CHK_IN
                    end
                end else if (is_io_wr) begin
                    if (bus_free) begin
                        do_int_bus = 1'b1;
                        data_ctl   = 11'h034 | {10'd0, (alu_op == 4'd1)}; // CTL_IO_CHK_PORT
                    end
                end else if (need_pop2 && !have_pop2) begin
                    data_ctl = 11'h018 | {9'd0, (rfield == 2'd2), (dfield == 2'd2)}; // CTL_POP2_PRE
                end else if (is_slit) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = (ir[14] ? 11'h042 : 11'h040) | {10'd0, bus_free};
                end else if (is_llit) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = (ir[14] ? 11'h04a : 11'h048) | {10'd0, bus_free};
                end else if (is_vs) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = 11'h044 | {10'd0, bus_free};
                end else if (is_vf) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = 11'h046 | {10'd0, bus_free};
                end else if (is_ubr) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = 11'h050 | {9'd0, ir[12], bus_free};
                end else if (is_zbr) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = 11'h054 | {9'd0, ir[12], bus_free};
                end else if (is_call) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = 11'h058 | {9'd0, ir[12], bus_free};
                end else if (can_fast_alu) begin
                    do_fetch_ins = bus_free;
                    data_ctl     = {alu_op4 + 4'd4, in_mux, bus_free, fast_route};
                end else begin
                    // Load predecode into slices, then execute in S_PD_EX.
                    data_ctl = 11'h080 | {4'd0, ret, alu_op4, in_mux};
                end
            end

            S_SH_STEP: begin
                data_ctl = (alu_op == 4'd12) ? 11'h024 : 11'h025;
            end

            S_MUL_STP: begin
                data_ctl = q0_in ? 11'h02d : 11'h02c;
            end

            S_IO_RD: begin
                if (!io_small) begin
                    data_ctl = 11'h039; // CTL_ZERO_B
                end else begin
                    case (io_port)
                        8'he1: data_ctl = 11'h03a; // b_val <= {4{rx_avail}}
                        8'hd0, 8'hd1: begin
                            if (bus_free) begin
                                do_int_bus  = 1'b1;
                                int_ale_tag = {8'hff, io_port};
                                data_ctl    = 11'h016; // CTL_LATCH_B_LO12
                                ctrl_ad_oe  = !ale;
                                ctrl_ad_val = {8'd0, io_port[0] ? rsp : dsp};
                            end
                        end
                        8'he2: begin
                            if (bus_free) begin
                                do_int_bus  = 1'b1;
                                int_ale_tag = 16'hffe2;
                                data_ctl    = 11'h017; // CTL_LATCH_B (board drives msecs)
                            end
                        end
                        8'he0: begin
                            if (!we_q) begin
                                do_ext_io    = 1'b1;
                                do_ext_io_we = 1'b0;
                                ext_io_addr  = 16'hffe0;
                                data_ctl     = wait_n ? 11'h016 : 11'h010;
                            end
                        end
                        8'hc1: begin
                            if (!we_q) begin
                                do_ext_io      = 1'b1;
                                do_ext_io_we   = 1'b0;
                                ext_io_use_ioa = 1'b1;
                                data_ctl       = wait_n ? 11'h017 : 11'h010;
                            end
                        end
                        default: data_ctl = 11'h039;
                    endcase
                end
            end

            S_IO_WR1: begin
                // Load pd into slices before inspecting/routing OUT to port.
                data_ctl = 11'h080 | {4'd0, ret, alu_op4, in_mux};
            end

            S_IO_WR2: begin
                if (io_small && (io_port == 8'hc0)) begin
                    data_ctl = 11'h036; // CTL_LATCH_IOA_PD
                end else if (io_small && ((io_port == 8'hd0) || (io_port == 8'hd1) ||
                                          (io_port == 8'hf1) || (io_port == 8'hc1))) begin
                    if (bus_free) begin
                        do_int_bus = 1'b1;
                        data_ctl   = 11'h037; // CTL_DRIVE_OUT_PD
                    end
                end else begin
                    data_ctl = 11'h010;
                end
            end

            S_IO_BUSW: begin
                if (!we_q) begin
                    do_ext_io      = 1'b1;
                    do_ext_io_we   = 1'b1;
                    ext_io_addr    = 16'hfff1;
                    ext_io_use_ioa = (io_port == 8'hc1);
                    data_ctl       = 11'h038; // CTL_IO_WR_DATA
                end
            end

            S_PD_EX: begin
                if (need_pop2 && !have_pop2) begin
                    data_ctl = 11'h018 | {9'd0, (rfield == 2'd2), (dfield == 2'd2)};
                end else begin
                    do_fetch_ins = bus_free && !enter_sp_w;
                    data_ctl     = 11'h100 | {4'd0, do_fetch_ins, out_mux, dfield, rfield};
                end
            end

            S_SP: begin
                if (dstep < 3'd3) begin
                    data_ctl = 11'h060; // CTL_SP_PUSH
                end else if (dstep == 3'd3) begin
                    if (bus_free) begin
                        do_int_bus  = 1'b1;
                        data_ctl    = 11'h01c; // CTL_LOAD_DSP
                        ctrl_ad_oe  = !ale;
                        ctrl_ad_val = {8'd0, newdepth - 8'd1};
                    end
                end else begin
                    data_ctl = 11'h061; // CTL_SP_POP
                end
            end

            S_RSP: begin
                if (dstep < 3'd2) begin
                    data_ctl = 11'h062; // CTL_RSP_PUSH
                end else if (dstep == 3'd2) begin
                    if (bus_free) begin
                        do_int_bus  = 1'b1;
                        data_ctl    = 11'h01d; // CTL_LOAD_RSP
                        ctrl_ad_oe  = !ale;
                        ctrl_ad_val = {8'd0, newdepth - 8'd1};
                    end
                end else begin
                    data_ctl = 11'h063; // CTL_RSP_POP
                end
            end

            S_FLUSH: data_ctl = 11'h011;
            S_HALT:  data_ctl = 11'h01f;
            default: data_ctl = 11'h010;
        endcase

        // ALE phase address selection.
        ale_ctl = 11'h000;
        if (ale && wait_n) begin
            if (we_q) begin
                if (we_is_var) begin
                    ale_ctl     = 11'h000;
                    ctrl_ad_oe  = 1'b1;
                    ctrl_ad_val = we_vaddr;
                end else begin
                    ale_ctl = 11'h006; // CTL_ALE_WADDR
                end
            end else if (do_ext_io) begin
                if (ext_io_use_ioa) begin
                    ale_ctl = 11'h007; // CTL_ALE_IOA
                end else begin
                    ale_ctl     = 11'h000;
                    ctrl_ad_oe  = 1'b1;
                    ctrl_ad_val = ext_io_addr;
                end
            end else if (do_mem_a) begin
                if (is_vf) begin
                    ale_ctl     = 11'h00c; // CTL_ALE_VADDR
                    ctrl_ad_oe  = 1'b1;
                    ctrl_ad_val = vaddr16;
                end else begin
                    ale_ctl = 11'h005; // CTL_ALE_T
                end
            end else if (do_mem_b) begin
                ale_ctl = 11'h008 | {9'd0, in_mux}; // CTL_ALE_IN
            end else if (do_fetch_ins) begin
                if (!have_cur) begin
                    ale_ctl = 11'h001; // CTL_ALE_FPC
                end else if (is_ubr || is_call || is_zbr) begin
                    ale_ctl = ir[12] ? 11'h003 : 11'h002;
                end else if (is_alu && ret) begin
                    ale_ctl = 11'h004; // CTL_ALE_R
                end else begin
                    ale_ctl = 11'h001; // CTL_ALE_FPC
                end
            end else if (state != S_BOOT0) begin
                // Idle or internal bus cycle: disable external RAM OE.
                ale_ctl     = 11'h00d; // CTL_ALE_INT
                ctrl_ad_oe  = 1'b1;
                ctrl_ad_val = int_ale_tag;
            end
        end

        ctl = ale ? ale_ctl : data_ctl;

        // Comparison / branch / port 0xe1 boolean flag broadcast.
        if (ale && wait_n && (ale_ctl == 11'h002 || ale_ctl == 11'h003)) begin
            flag_out = is_zbr ? z_all : 1'b1;
        end else if ((data_ctl >= 11'h054) && (data_ctl <= 11'h057)) begin
            flag_out = z_all;
        end else if (is_alu && (alu_op == 4'd15)) begin
            flag_out = rx_avail;
        end else if (is_alu && (alu_op == 4'd9)) begin
            flag_out = z_all;
        end else begin
            flag_out = cmp_msb;
        end
    end

    wire vid_ale = ale && !wait_n;
    assign dev_n = vid_ale ? 1'b1 : (do_ext_io ? 1'b0 : 1'b1);
    assign we_n  = vid_ale ? 1'b1 : (we_q ? 1'b0 : (do_ext_io ? !do_ext_io_we : 1'b1));
    assign ad    = (rst_n && ctrl_ad_oe) ? ctrl_ad_val : 16'bz;

    // -------------------------------------------------------- sequential logic
    wire is_exec_ctl =
        (data_ctl[10:9] != 2'b00) ||
        (data_ctl[10:7] == 4'h2) ||
        ((data_ctl >= 11'h040) && (data_ctl <= 11'h05b));

    wire [7:0] d_delta =
        (is_slit || is_llit) ? (ir[14] ? 8'd0 : 8'd1) :
        is_vf                ? 8'd1  :
        (is_vs || is_zbr)    ? 8'hff :
        is_alu               ? ((dfield == 2'd1) ? 8'd1 :
                                (dfield == 2'd3) ? 8'hff :
                                (dfield == 2'd2) ? 8'hfe : 8'd0) : 8'd0;

    wire [7:0] r_delta =
        is_call ? 8'd1 :
        is_alu  ? ((rfield == 2'd1) ? 8'd1 :
                   (rfield == 2'd3) ? 8'hff :
                   (rfield == 2'd2) ? 8'hfe : 8'd0) : 8'd0;

    always @(posedge clk) begin
        if (!rst_n) begin
            state      <= S_BOOT0;
            w_strap    <= 2'd0;
            ir         <= 16'd0;
            have_cur   <= 1'b0;
            have_a     <= 1'b0;
            have_b     <= 1'b0;
            have_slow  <= 1'b0;
            have_pop2  <= 1'b0;
            have_io_in <= 1'b0;
            sh_cnt     <= 6'd0;
            io_port    <= 8'd0;
            io_small   <= 1'b0;
            dsp        <= 8'd0;
            rsp        <= 8'd0;
            newdepth   <= 8'd0;
            dstep      <= 3'd0;
            we_q       <= 1'b0;
            we_is_var  <= 1'b0;
            we_vaddr   <= 16'd0;
        end else begin
            // Registered single-port RAM store tracking.
            if (is_exec_ctl && ((is_alu && (out_mux == 2'd3)) || is_vs)) begin
                we_q      <= 1'b1;
                we_is_var <= is_vs;
                we_vaddr  <= vaddr16;
            end else begin
                we_q      <= 1'b0;
                we_is_var <= 1'b0;
            end

            // Stack depth updates on normal instruction execution.
            if (is_exec_ctl) begin
                dsp <= dsp + d_delta;
                rsp <= rsp + r_delta;
                have_a     <= 1'b0;
                have_b     <= 1'b0;
                have_slow  <= 1'b0;
                have_pop2  <= 1'b0;
                have_io_in <= 1'b0;
            end

            // Instruction prefetch latch.
            if (do_fetch_ins) begin
                ir       <= ad;
                have_cur <= 1'b1;
            end else if (is_exec_ctl) begin
                have_cur <= 1'b0;
            end

            case (state)
                S_BOOT0: begin
                    w_strap <= ad[15:14];
                    state   <= S_BOOT1;
                end
                S_BOOT1: state <= S_BOOT2;
                S_BOOT2: state <= S_RUN;

                S_RUN: begin
                    if (is_halt_ins) begin
                        state <= S_HALT;
                    end else if (data_ctl == 11'h015) begin
                        have_a <= 1'b1;
                    end else if (data_ctl == 11'h017) begin
                        have_b <= 1'b1;
                    end else if ((data_ctl >= 11'h020) && (data_ctl <= 11'h023)) begin
                        sh_cnt <= ad[5:0];
                        if (ad[5:0] == 6'd0) have_slow <= 1'b1;
                        else                 state     <= S_SH_STEP;
                    end else if ((data_ctl >= 11'h028) && (data_ctl <= 11'h02b)) begin
                        state <= S_MUL_STP;
                    end else if ((data_ctl >= 11'h030) && (data_ctl <= 11'h033)) begin
                        io_port  <= ad[7:0];
                        io_small <= z_all && (ad[15:8] == 8'd0);
                        state    <= S_IO_RD;
                    end else if ((data_ctl == 11'h034) || (data_ctl == 11'h035)) begin
                        io_port  <= ad[7:0];
                        io_small <= z_all && (ad[15:8] == 8'd0);
                        state    <= S_IO_WR1;
                    end else if ((data_ctl >= 11'h018) && (data_ctl <= 11'h01b)) begin
                        have_pop2 <= 1'b1;
                    end else if (data_ctl[10:7] == 4'h1) begin
                        state <= S_PD_EX;
                    end
                end

                S_SH_STEP: begin
                    if ((sh_cnt == 6'd1) || z_all) begin
                        sh_cnt    <= 6'd0;
                        have_slow <= 1'b1;
                        state     <= S_RUN;
                    end else begin
                        sh_cnt <= sh_cnt - 6'd1;
                    end
                end

                S_MUL_STP: begin
                    if (z_all) begin
                        have_slow <= 1'b1;
                        state     <= S_RUN;
                    end
                end

                S_IO_RD: begin
                    if ((data_ctl == 11'h039) || (data_ctl == 11'h03a) ||
                        (data_ctl == 11'h016) || (data_ctl == 11'h017)) begin
                        have_io_in <= 1'b1;
                        state      <= S_RUN;
                    end
                end

                S_IO_WR1: state <= S_IO_WR2;

                S_IO_WR2: begin
                    if (io_small && (io_port == 8'hc0)) begin
                        state <= S_PD_EX;
                    end else if (io_small && ((io_port == 8'hd0) || (io_port == 8'hd1))) begin
                        if (data_ctl == 11'h037) begin
                            newdepth <= ad[7:0];
                            state    <= S_PD_EX;
                        end
                    end else if (io_small && ((io_port == 8'hf1) || (io_port == 8'hc1))) begin
                        if (data_ctl == 11'h037) state <= S_IO_BUSW;
                    end else begin
                        state <= S_PD_EX;
                    end
                end

                S_IO_BUSW: begin
                    if (!we_q && wait_n) state <= S_PD_EX;
                end

                S_PD_EX: begin
                    if ((data_ctl >= 11'h018) && (data_ctl <= 11'h01b)) begin
                        have_pop2 <= 1'b1;
                    end else begin
                        if (is_io_wr && io_small && (io_port == 8'hd0)) begin
                            dstep <= 3'd0;
                            state <= S_SP;
                        end else if (is_io_wr && io_small && (io_port == 8'hd1)) begin
                            dstep <= 3'd0;
                            state <= S_RSP;
                        end else begin
                            state <= S_RUN;
                        end
                    end
                end

                S_SP: begin
                    if ((dstep != 3'd3) || (data_ctl == 11'h01c)) begin
                        dstep <= dstep + 3'd1;
                        if (dstep == 3'd3) dsp <= newdepth;
                        if (dstep == 3'd6) state <= S_RUN;
                    end
                end

                S_RSP: begin
                    if ((dstep != 3'd2) || (data_ctl == 11'h01d)) begin
                        dstep <= dstep + 3'd1;
                        if (dstep == 3'd2) rsp <= newdepth;
                        if (dstep == 3'd4) state <= S_RUN;
                    end
                end

                S_FLUSH: state <= S_HALT;
                default: ;
            endcase
        end
    end
endmodule
