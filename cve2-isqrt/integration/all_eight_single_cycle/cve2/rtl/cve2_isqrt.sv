// Copyright (c) 2026 the isqrt-cve2 authors
// Licensed under the Apache License, Version 2.0, see LICENSE for details.
// SPDX-License-Identifier: Apache-2.0

// Integer square root unit for the custom isqrt instruction.
//
//   rd = floor(sqrt(rs1)),  rs1 unsigned 32 bit, result 0..65535
//
// Algorithm: classic digit-by-digit (restoring) square root. Parameter IterPerCycle selects how many
// result bits are produced per clock cycle: 1 -> 17 cycles per instruction (short path, 109 LUT),
// 2 -> 9 cycles per instruction (two chained subtractors, about +35 LUT, roughly twice the
// combinational path). The timing description below is for IterPerCycle = 1; with 2 the "cycle k"
// steps below handle two iterations each (cycles 0..7), valid_o is in cycle 8 and the next
// instruction starts in cycle 9.
// Starting with rem = 0 and root = 0, for each of the 16 bit pairs of the operand (MSB pair first):
//
//     rem  = (rem << 2) | next two operand bits
//     trial = (root << 2) | 1                         // = 4*root + 1
//     if (rem >= trial) { rem -= trial; root = (root << 1) | 1 }
//     else              {               root =  root << 1       }
//
// After 16 iterations root = floor(sqrt(operand)) and rem = operand - root^2.
// The loop invariant is rem <= 2*root, so rem needs 17 bits (+2 for the shifted-in pair = 19 bits
// for the comparison / subtraction).
//
// Timing of one instruction (operation starts in the first cycle the instruction is in ID/EX
// with en_i high, cycle 0):
//   cycle 0       : first iteration is computed directly from op_a_i (no separate load cycle)
//   cycles 1..15  : iterations 2..16
//   cycle 16      : result register is final, valid_o = 1; the ID stage retires the instruction
//                   and the register file is written at the end of this cycle.
// => 17 cycles from entering ID/EX to the next instruction entering ID/EX.
//
// Control: a 2-state FSM (IDLE/BUSY) plus a 4-bit iteration counter. The result is taken from a
// register (root_q), so there is no long combinational path from the iteration logic into the
// register file write port. If en_i drops while BUSY (instruction flushed / abandoned) the unit
// returns to IDLE and the operation is simply restarted when the instruction is re-executed.
// No clock gating is needed: the data registers are only enabled while en_i is high.

module cve2_isqrt #(
  // Result bits computed per clock cycle: 1 (17 cycles/instr) or 2 (9 cycles/instr, two chained
  // subtractors, longer combinational path). Must divide 16.
  parameter int unsigned IterPerCycle = 2
) (
  input  logic        clk_i,
  input  logic        rst_ni,

  input  logic        en_i,        // dynamic enable: a valid isqrt instruction is being executed
  input  logic [31:0] op_a_i,      // rs1 (held stable by the ID stage while the instruction stalls)

  output logic        valid_o,     // result_o is final (high for exactly one cycle per operation)
  output logic [31:0] result_o     // floor(sqrt(op_a_i)), zero extended
);

  typedef enum logic [1:0] {
    ISQRT_IDLE = 2'b01,
    ISQRT_BUSY = 2'b10
  } isqrt_state_e;

  localparam int unsigned NumGroups = 16 / IterPerCycle;  // clock cycles of computation

  isqrt_state_e state_q, state_d;
  logic [3:0]   cnt_q, cnt_d;       // number of iterations still to do after the current one - 1
  logic         done_q;             // result is final and presented this cycle
  logic [31:0]  x_q;                // remaining operand bits, next bit pair in x_q[31:30]
  logic [16:0]  rem_q;              // running remainder (<= 2*root, 17 bits)
  logic [15:0]  root_q;             // partial / final root

  logic         first_cycle;        // IDLE with en_i: take operands from op_a_i
  logic [31:0]  x_cur;
  logic [16:0]  rem_cur;
  logic [15:0]  root_cur;
  logic [18:0]  rem_sh;             // (rem << 2) | next two operand bits
  logic [18:0]  trial;              // 4*root + 1
  logic [19:0]  diff;               // rem_sh - trial, MSB set when rem_sh < trial
  logic         ge;

  assign first_cycle = (state_q == ISQRT_IDLE);

  // Operand muxes: in the first cycle the iteration starts from the operand, afterwards from the
  // registers.
  assign x_cur    = first_cycle ? op_a_i : x_q;
  assign rem_cur  = first_cycle ? 17'd0  : rem_q;
  assign root_cur = first_cycle ? 16'd0  : root_q;

  assign rem_sh = {rem_cur, x_cur[31:30]};
  assign trial  = {1'b0, root_cur, 2'b01};
  assign diff   = {1'b0, rem_sh} - {1'b0, trial};
  assign ge     = ~diff[19];

  // Result of the first bit of this cycle
  logic [16:0]  rem_1;
  logic [15:0]  root_1;
  assign rem_1  = ge ? diff[16:0] : rem_sh[16:0];
  assign root_1 = {root_cur[14:0], ge};

  // Optional second bit in the same cycle (IterPerCycle == 2): a second subtractor chained
  // behind the first one
  logic [18:0]  rem_sh2, trial2;
  logic [19:0]  diff2;
  logic         ge2;
  logic [16:0]  rem_2;
  logic [15:0]  root_2;
  assign rem_sh2 = {rem_1, x_cur[29:28]};
  assign trial2  = {1'b0, root_1, 2'b01};
  assign diff2   = {1'b0, rem_sh2} - {1'b0, trial2};
  assign ge2     = ~diff2[19];
  assign rem_2   = ge2 ? diff2[16:0] : rem_sh2[16:0];
  assign root_2  = {root_1[14:0], ge2};

  logic [16:0]  rem_nxt;
  logic [15:0]  root_nxt;
  logic [31:0]  x_nxt;
  if (IterPerCycle == 2) begin : g_two
    assign rem_nxt  = rem_2;
    assign root_nxt = root_2;
    assign x_nxt    = {x_cur[27:0], 4'b0000};
  end else begin : g_one
    assign rem_nxt  = rem_1;
    assign root_nxt = root_1;
    assign x_nxt    = {x_cur[29:0], 2'b00};
  end

  // FSM / counter
  always_comb begin
    state_d = state_q;
    cnt_d   = cnt_q;

    unique case (state_q)
      ISQRT_IDLE: begin
        // done_q is high in the cycle in which the finished result is presented; the instruction
        // retires in that cycle, so no new operation may start then.
        if (en_i & ~done_q) begin
          state_d = ISQRT_BUSY;
          cnt_d   = 4'(NumGroups - 2);  // groups 2..N-1 use cnt N-2..1, group N uses cnt 0
        end
      end
      ISQRT_BUSY: begin
        if (!en_i) begin
          state_d = ISQRT_IDLE;     // abandoned
        end else if (cnt_q == 4'd0) begin
          state_d = ISQRT_IDLE;     // last iteration is computed in this cycle
        end
        cnt_d = cnt_q - 4'd1;
      end
      default: state_d = ISQRT_IDLE;
    endcase
  end

  // The last iteration (cnt_q == 0 in BUSY) is registered into root_q; the result is presented in
  // the following cycle, in which the unit is back in IDLE but done_q is set.
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      state_q <= ISQRT_IDLE;
      cnt_q   <= 4'd0;
      done_q  <= 1'b0;
    end else begin
      state_q <= state_d;
      cnt_q   <= cnt_d;
      // done_q is set after the last iteration and cleared one cycle later, or when abandoned
      done_q  <= en_i & (state_q == ISQRT_BUSY) & (cnt_q == 4'd0);
    end
  end

  // Datapath registers: only updated while an operation is running
  always_ff @(posedge clk_i or negedge rst_ni) begin
    if (!rst_ni) begin
      x_q    <= '0;
      rem_q  <= '0;
      root_q <= '0;
    end else if (en_i & ~done_q) begin
      x_q    <= x_nxt;
      rem_q  <= rem_nxt;
      root_q <= root_nxt;
    end
  end

  assign valid_o  = done_q & en_i;
  assign result_o = {16'b0, root_q};

  // rem_sh[18:17] are always zero by the invariant rem <= 2*root, they are only needed for the
  // comparison.
  logic unused_rem_hi;
  assign unused_rem_hi = ^{diff[19:17], rem_sh[18:17], diff2[19:17], rem_sh2[18:17], rem_2, root_2,
                           rem_1, root_1, x_nxt, ge2};

endmodule
