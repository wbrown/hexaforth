// ula_hf8_dp.v - 40-pin plastic DIP 8-Bit Hexaforth Peripheral Datapath,
// ALU, Page and Stack-Strobe ULA (38 signal pins plus VCC and GND, zero
// internal RAM blocks, zero hardware multipliers, zero transparent latches).

module ula_hf8_dp (
    input  wire       clk,
    input  wire       rst_n,

    output wire [3:0] ma_hi,
    output wire [7:0] ma_lo,
    inout  wire [7:0] md,

    input  wire [7:0] uop,
    output wire       t_zero,
    output wire       t_bit7,

    output reg        d_up,
    output reg        d_dn,
    output reg        r_up,
    output reg        r_dn,
    output wire       stk_oe_n,
    output wire       stk_rsel
);
    reg [7:0] T    /* verilator public_flat_rd */;
    reg [7:0] B    /* verilator public_flat_rd */;
    reg [3:0] page /* verilator public_flat_rd */;

    assign t_zero = (T == 8'd0);
    assign t_bit7 = T[7];

    // All bus drivers (stk_oe_n, stk_rsel, ma_hi, ma_lo, md) depend ONLY on
    // uop[7:4] and uop[0], never on uop[3:1].
    wire [3:0] uh     = uop[7:4];
    wire       b0     = uop[0];
    wire       is_alu = (uh[3:2] == 2'b10);

    assign stk_oe_n = !(rst_n && (is_alu || (uh == 4'h2) || (uh == 4'h3) ||
                                  (uh == 4'h5) || (uh == 4'hc)));
    assign stk_rsel = (uh == 4'h3) || (uh == 4'hc);

    wire use_page = (uh == 4'h7) || (uh == 4'he);
    wire dp_ma_oe = rst_n && (use_page || (((uh == 4'h6) || (uh == 4'hd)) && !T[7]));
    assign ma_hi  = dp_ma_oe ? (use_page ? page : 4'h0) : 4'bz;
    assign ma_lo  = dp_ma_oe ? T                        : 8'bz;

    wire dp_md_oe = rst_n && ((uh == 4'h4) || (uh == 4'h5) || (uh == 4'hc) ||
                              (uh == 4'he) || ((uh == 4'hd) && !T[7]));
    wire [7:0] md_out = (uh == 4'h4) ? T :
                        (uh == 4'h5) ? (b0 ? B : T) :
                        (uh == 4'hc) ? (b0 ? {5'd0, page[2:0]} : B) : B;
    assign md = dp_md_oe ? md_out : 8'bz;

    wire [2:0] um = uop[3:1];
    always @* begin
        d_up = 1'b0;
        d_dn = 1'b0;
        r_up = 1'b0;
        r_dn = 1'b0;

        if (rst_n) begin
            if (is_alu) begin
                d_up = uh[1];
                r_up = uh[0];
            end else begin
                case (uh)
                    4'h0: begin
                        d_up = (um == 3'd3) && !b0;
                        r_up = (um == 3'd5) && !b0;
                    end
                    4'h1: begin
                        d_dn = um[0];
                        r_dn = b0;
                    end
                    4'h2: d_dn = (um == 3'd1);
                    4'h3: begin
                        d_up = (um == 3'd2) && b0;
                        r_up = (um == 3'd3) && b0;
                    end
                    4'h5: r_up = (um == 3'd2);
                    4'h6: if (um[1]) begin
                        d_up = um[0];
                        r_up = b0;
                    end
                    4'hc: if (um[2]) begin
                        d_dn = um[1];
                        r_dn = um[0];
                    end
                    4'hd, 4'he: if (um[1]) begin
                        d_dn = um[0];
                        r_dn = b0;
                    end
                    default: ;
                endcase
            end
        end
    end

    // 8-bit single-cycle combinational ALU (`T + B` on lit_add, else `md op B`).
    wire       lit_add  = (uh == 4'h0) && (um == 3'd4) && !b0;
    wire [3:0] alu_cmd  = {um, b0};
    wire       is_sub   = is_alu &&
                          ((alu_cmd == 4'd9) || (alu_cmd == 4'd10) || (alu_cmd == 4'd11));
    wire [7:0] lhs      = lit_add ? T : md;
    wire [7:0] rhs      = is_sub ? ~B : B;
    wire [8:0] add9     = {1'b0, lhs} + {1'b0, rhs} + {8'd0, is_sub};

    wire       eq_flag  = (add9[7:0] == 8'd0);
    wire       ult_flag = !add9[8];
    wire       slt_flag = (lhs[7] ^ B[7]) ? lhs[7] : ult_flag;
    wire       cmp_bit  = (alu_cmd == 4'd9)  ? eq_flag  :
                          (alu_cmd == 4'd10) ? slt_flag : ult_flag;

    reg [7:0] alu_res;
    always @* begin
        if (lit_add) begin
            alu_res = add9[7:0];
        end else begin
            case (alu_cmd)
                4'd3:               alu_res = add9[7:0];
                4'd4:               alu_res = md & B;
                4'd5:               alu_res = md | B;
                4'd6:               alu_res = md ^ B;
                4'd8:               alu_res = ~B;
                4'd9, 4'd10, 4'd11: alu_res = {8{cmp_bit}};
                4'd12, 4'd13:       alu_res = (T[5:3] != 3'd0) ? 8'd0 : B;
                default:            alu_res = B;
            endcase
        end
    end

    always @(posedge clk) begin
        if (!rst_n) begin
            T    <= 8'd0;
            B    <= 8'd0;
            page <= 4'd0;
        end else if (lit_add) begin
            T <= alu_res;
        end else if (is_alu) begin
            B <= alu_res;
            if ((alu_cmd == 4'd12) || (alu_cmd == 4'd13))
                T <= {5'd0, (T[5:3] != 3'd0) ? 3'd0 : T[2:0]};
        end else begin
            case (uh)
                4'h0: begin
                    case ({um, b0})
                        4'h1: B <= md;
                        4'h2: B <= T;
                        4'h3: T <= md;
                        4'h4: if (!t_zero) begin B <= {1'b0, B[7:1]}; T[2:0] <= T[2:0] - 3'd1; end
                        4'h5: if (!t_zero) begin B <= {B[6:0], 1'b0}; T[2:0] <= T[2:0] - 3'd1; end
                        default: ;
                    endcase
                end
                4'h1: if (um[2]) T <= B;
                4'h2: begin
                    if (b0 || (um == 3'd1)) T <= md;
                    else                    B <= md;
                end
                4'h3: if ((um == 3'd1) && !b0) B <= md;
                4'h5: if (um == 3'd1) T <= B;
                4'h6: if (um[1]) B <= T[7] ? {4'd0, page} : md;
                4'h7: B <= md;
                4'hd: if (um[1] && T[7]) page <= B[3:0];
                default: ;
            endcase
        end
    end
endmodule
