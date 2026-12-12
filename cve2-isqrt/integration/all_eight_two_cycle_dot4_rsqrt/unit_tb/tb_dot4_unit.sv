// Stand-alone test of cve2_dot4 against a straightforward reference model (Verilator).
//  - every (a, b) byte pair in every lane, both modes, the other lanes zero  (2 x 4 x 65536 cases)
//  - every (a, b) byte pair in lane 0 with random other lanes                (checks lane isolation)
//  - extreme patterns and 2 million random 32-bit operand pairs per mode
module tb_dot4_unit;
  logic [31:0] a, b, y;
  logic        u;
  cve2_dot4 dut (.a_i(a), .b_i(b), .a_unsigned_i(u), .result_o(y));

  function automatic int ref_dot(input logic [31:0] ra, input logic [31:0] rb, input bit uns);
    int s = 0;
    for (int i = 0; i < 4; i++) begin
      int x, w;
      x = uns ? int'(unsigned'(ra[8*i +: 8])) : int'($signed(ra[8*i +: 8]));
      w = int'($signed(rb[8*i +: 8]));
      s += x * w;
    end
    return s;
  endfunction

  int unsigned errors = 0, checks = 0;
  task automatic check(input logic [31:0] ta, input logic [31:0] tb_, input bit uns);
    a = ta; b = tb_; u = uns; #1;
    checks++;
    if (int'(y) !== ref_dot(ta, tb_, uns)) begin
      errors++;
      if (errors < 10) $display("FAIL a=%08x b=%08x uns=%0d got %0d expected %0d", ta, tb_, uns, int'(y), ref_dot(ta, tb_, uns));
    end
  endtask

  initial begin
    // 1. every byte pair in every lane, other lanes zero
    for (int uns = 0; uns < 2; uns++)
      for (int lane = 0; lane < 4; lane++)
        for (int x = 0; x < 256; x++)
          for (int w = 0; w < 256; w++)
            check(32'(x) << (8*lane), 32'(w) << (8*lane), uns[0]);
    $display("lane sweep done: %0d checks", checks);
    // 2. lane isolation: lane 0 swept, other lanes random
    for (int uns = 0; uns < 2; uns++)
      for (int x = 0; x < 256; x++)
        for (int w = 0; w < 256; w++)
          check(($urandom() & 32'hffffff00) | 32'(x), ($urandom() & 32'hffffff00) | 32'(w), uns[0]);
    // 3. extremes
    begin
      logic [7:0] ext [6] = '{8'h00, 8'h01, 8'h7f, 8'h80, 8'hff, 8'hfe};
      for (int uns = 0; uns < 2; uns++)
        for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++)
          check({4{ext[i]}}, {4{ext[j]}}, uns[0]);
    end
    // 4. random
    for (int uns = 0; uns < 2; uns++)
      for (int n = 0; n < 2000000; n++)
        check($urandom(), $urandom(), uns[0]);
    $display("checks: %0d, errors: %0d", checks, errors);
    if (errors == 0) $display("DOT4 UNIT TEST PASSED"); else $display("DOT4 UNIT TEST FAILED");
    $finish;
  end
endmodule
