// Copyright (c) 2026 the cve2-isqrt authors
// Licensed under the Apache License, Version 2.0, see LICENSE for details.
// SPDX-License-Identifier: Apache-2.0

// Packed 8-bit dot product for the custom dot4 / dot4u instructions.
//
//   dot4  rd, rs1, rs2 :  rd = sum_{i=0..3} int8(rs1[8i+7:8i]) * int8(rs2[8i+7:8i])
//   dot4u rd, rs1, rs2 :  rd = sum_{i=0..3} uint8(rs1[8i+7:8i]) * int8(rs2[8i+7:8i])
//
// (dot4u is the usual "unsigned activations x signed weights" case of quantised neural networks.)
// The unit is purely combinational: it sits next to the adder / shifter inside the ALU and produces
// its result in the same clock cycle as an add (no stall, one cycle per instruction).
//
//   rs1 bytes --+--> [ 8x8 mult ] x4 --+
//               |                      +--> 4-input adder tree --> sign extension --> rd
//   rs2 bytes --+                      |
//
// Ranges: |product| <= 128*128 = 16384 (dot4) or 255*128 = 32640 (dot4u); four products fit in
// 18 bits signed, so the sum never overflows 32 bits.

module cve2_dot4 (
  input  logic [31:0] a_i,           // rs1: four bytes
  input  logic [31:0] b_i,           // rs2: four signed bytes
  input  logic        a_unsigned_i,  // 1: rs1 bytes are unsigned (dot4u), 0: signed (dot4)
  output logic [31:0] result_o
);

  logic signed [8:0]  a_ext [4];     // rs1 byte extended to 9 bits (signed or zero extended)
  logic signed [7:0]  b_s   [4];     // rs2 byte, signed
  logic signed [16:0] prod  [4];     // 9 x 8 bit signed product
  logic signed [18:0] sum;

  for (genvar i = 0; i < 4; i++) begin : g_lane
    assign a_ext[i] = a_unsigned_i ? {1'b0, a_i[8*i +: 8]} : {a_i[8*i+7], a_i[8*i +: 8]};
    assign b_s[i]   = b_i[8*i +: 8];
    assign prod[i]  = a_ext[i] * b_s[i];
  end

  assign sum      = 19'(prod[0]) + 19'(prod[1]) + 19'(prod[2]) + 19'(prod[3]);
  assign result_o = {{13{sum[18]}}, sum};

endmodule
