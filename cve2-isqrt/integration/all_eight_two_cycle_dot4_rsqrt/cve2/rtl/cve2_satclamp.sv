// Saturation / clamp unit: four single-cycle operations used in quantised neural-network kernels.
//   relu  : max(x, 0)                     (signed x)
//   sat8  : clamp(x, -128, 127)           (signed x)   -> int8 range
//   usat8 : clamp(x, 0, 255)              (signed x)   -> uint8 range
//   sadd  : signed saturating a + b       (32 bit, clamps to INT32_MIN / INT32_MAX)
// Purely combinational: it is placed next to the ALU adder and the result goes through the ALU result
// multiplexer, so every operation takes one cycle like an ordinary ALU instruction.
module cve2_satclamp (
  input  logic [31:0] a_i,
  input  logic [31:0] b_i,
  input  logic [31:0] sum_i,       // a_i + b_i, taken from the ALU's existing adder (no second adder)
  input  logic [1:0]  op_i,        // 0 relu, 1 sat8, 2 usat8, 3 sadd
  output logic [31:0] result_o
);
  // ---- unary clamps: only look at the sign and at the upper bits -------------------------------
  logic neg;                       // x < 0
  logic hi_zero_s8;                // x[31:7]  all equal to the sign bit  -> fits in int8
  logic hi_zero_u8;                // x[31:8] == 0                         -> fits in uint8 (when x >= 0)
  assign neg        = a_i[31];
  assign hi_zero_s8 = (a_i[31:7] == 25'h0) || (a_i[31:7] == 25'h1ffffff);
  assign hi_zero_u8 = (a_i[31:8] == 24'h0);

  // ---- saturating add: overflow when both operands have the same sign and the sum differs ------
  logic [31:0] sum;
  logic        ovf;
  assign sum = sum_i;
  assign ovf = (a_i[31] == b_i[31]) && (sum[31] != a_i[31]);

  always_comb begin
    unique case (op_i)
      2'd0: result_o = neg ? 32'h0 : a_i;                                              // relu
      2'd1: result_o = hi_zero_s8 ? a_i : (neg ? 32'hffffff80 : 32'h0000007f);         // sat8
      2'd2: result_o = neg ? 32'h0 : (hi_zero_u8 ? a_i : 32'h000000ff);                // usat8
      2'd3: result_o = ovf ? (a_i[31] ? 32'h80000000 : 32'h7fffffff) : sum;            // sadd
      default: result_o = 32'h0;
    endcase
  end
endmodule
