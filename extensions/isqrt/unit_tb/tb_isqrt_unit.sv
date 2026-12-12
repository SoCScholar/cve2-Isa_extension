// Stand-alone self-checking test of cve2_isqrt (not part of tb/).
//  - all 65536 square-root boundaries (k^2-1, k^2, k^2+k, k^2+2k), 1M random operands
//  - back-to-back operations with en_i held high, valid_o exactly 16 cycles after the start
//  - operation abandoned (en_i dropped) at every possible cycle, then restarted with new operand
module tb_isqrt_unit;
  logic clk = 0, rst_n = 0, en = 0;
  logic [31:0] op, res;
  logic valid;
  always #5 clk = ~clk;

  parameter int IPC = 2;  // result bits per cycle of the DUT (1 or 2)
  cve2_isqrt #(.IterPerCycle(IPC)) dut (.clk_i(clk), .rst_ni(rst_n), .en_i(en), .op_a_i(op), .valid_o(valid), .result_o(res));

  int unsigned errors = 0, ops = 0;

  function automatic logic [31:0] ref_sqrt(logic [31:0] x);
    logic [31:0] lo = 0, hi = 65535, mid;
    while (lo < hi) begin
      mid = (lo + hi + 1) >> 1;
      if ((64'(mid) * 64'(mid)) <= 64'(x)) lo = mid; else hi = mid - 1;
    end
    return lo;
  endfunction

  // Run one operation with en held high; the id stage keeps en high until valid
  task automatic run_op(input logic [31:0] x);
    int unsigned cyc = 0;
    // If en_i was already high (we are in the valid cycle of the previous operation) the new
    // operation starts one cycle later, i.e. 17 cycles per instruction back-to-back.
    int unsigned expect_cyc = (16 / IPC) + (en ? 1 : 0);
    op = x; en = 1;
    do begin
      @(posedge clk); #1;      // sample after the edge (state of the cycle that just started)
      cyc++;
    end while (!valid && cyc < 40);
    if (cyc != expect_cyc) begin errors++; $display("FAIL latency x=%0d cyc=%0d", x, cyc); end
    if (res !== ref_sqrt(x)) begin errors++; if (errors < 20) $display("FAIL x=%0d got %0d exp %0d", x, res, ref_sqrt(x)); end
    ops++;
    // the instruction retires in the valid cycle: en stays high for it, then next op / idle
  endtask

  initial begin
    repeat (3) @(posedge clk);
    rst_n = 1;
    @(posedge clk); #1;

    for (int unsigned k = 0; k < 65536; k++) begin
      logic [31:0] kk = k * k;
      run_op(kk);
      if (k != 0) run_op(kk - 1);
      run_op(kk + k);
      run_op(kk + 2 * k);
    end
    $display("boundaries done, ops=%0d errors=%0d", ops, errors);

    for (int unsigned i = 0; i < 1000000; i++) run_op($urandom() >> ($urandom() & 31));
    $display("random done, ops=%0d errors=%0d", ops, errors);

    // abandon after n cycles for n = 1..20, then run a fresh operation
    for (int n = 1; n <= 20; n++) begin
      op = $urandom(); en = 1;
      repeat (n) @(posedge clk);
      #1 en = 0;
      @(posedge clk); #1;
      if (valid) begin errors++; $display("FAIL valid after abandon n=%0d", n); end
      run_op($urandom());
      en = 0; @(posedge clk); #1;
    end
    $display("abandon tests done, ops=%0d errors=%0d", ops, errors);

    if (errors == 0) $display("UNIT TEST PASSED (%0d operations)", ops);
    else             $display("UNIT TEST FAILED (%0d errors)", errors);
    $finish;
  end
endmodule
