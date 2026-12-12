// Two-cycle packed int8 dot product (custom dot4 / dot4u), used in place of the single-cycle ALU unit.
// Cycle 1: the four 9x8 products are computed and registered. Cycle 2: the registered products are added.
// The instruction uses the same multi-cycle stall mechanism as isqrt (en_i held high until valid_o).
module cve2_dot4_2c (
  input  logic        clk_i,
  input  logic        rst_ni,
  input  logic        en_i,
  input  logic [31:0] a_i,
  input  logic [31:0] b_i,
  input  logic        a_unsigned_i,
  output logic        valid_o,
  output logic [31:0] result_o
);
  logic signed [8:0]  a_ext [4];
  logic signed [7:0]  b_s   [4];
  logic signed [16:0] prod_d [4];
  logic signed [16:0] prod_q [4];
  logic               phase_q;           // 0: first cycle (products being computed), 1: second cycle

  for (genvar i = 0; i < 4; i++) begin : g_lane
    assign a_ext[i]  = a_unsigned_i ? {1'b0, a_i[8*i +: 8]} : {a_i[8*i+7], a_i[8*i +: 8]};
    assign b_s[i]    = b_i[8*i +: 8];
    assign prod_d[i] = a_ext[i] * b_s[i];
  end

  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      phase_q <= 1'b0;
      for (int i = 0; i < 4; i++) prod_q[i] <= '0;
    end else if (!en_i) begin
      phase_q <= 1'b0;
    end else if (!phase_q) begin
      phase_q <= 1'b1;
      for (int i = 0; i < 4; i++) prod_q[i] <= prod_d[i];
    end else begin
      phase_q <= 1'b0;                  // second cycle: instruction retires
    end
  end

  logic signed [18:0] sum;
  assign sum      = 19'(prod_q[0]) + 19'(prod_q[1]) + 19'(prod_q[2]) + 19'(prod_q[3]);
  assign valid_o  = en_i & phase_q;
  assign result_o = {{13{sum[18]}}, sum};
endmodule
