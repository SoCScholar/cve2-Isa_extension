// Stand-alone test of cve2_satclamp: boundary values around every threshold, all 16-bit
// patterns of the unary operations, random 32 bit operands, and corner cases of the saturating add
// (compared with a 33 bit reference computation).
module tb_satclamp_unit;
  logic [31:0] a, b, r;
  logic [1:0]  op;
  cve2_satclamp dut (.a_i(a), .b_i(b), .sum_i(a + b), .op_i(op), .result_o(r));

  longint checks = 0, errors = 0;

  function automatic logic [31:0] ref_f(input logic [31:0] x, input logic [31:0] y, input logic [1:0] o);
    longint sx, sy, s;
    sx = $signed(x); sy = $signed(y);
    case (o)
      2'd0: ref_f = (sx < 0) ? 32'd0 : x;
      2'd1: ref_f = (sx > 127) ? 32'd127 : (sx < -128) ? 32'hffffff80 : x;
      2'd2: ref_f = (sx > 255) ? 32'd255 : (sx < 0) ? 32'd0 : x;
      default: begin
        s = sx + sy;
        ref_f = (s > 64'sd2147483647) ? 32'h7fffffff : (s < -64'sd2147483648) ? 32'h80000000 : s[31:0];
      end
    endcase
  endfunction

  task automatic check(input logic [31:0] x, input logic [31:0] y, input logic [1:0] o);
    a = x; b = y; op = o; #1;
    checks++;
    if (r !== ref_f(x, y, o)) begin
      errors++;
      if (errors < 10) $display("ERROR op=%0d a=%08x b=%08x got %08x expected %08x", o, x, y, r, ref_f(x, y, o));
    end
  endtask

  initial begin
    // every 16-bit pattern as sign-extended and as zero-extended value, all unary ops
    for (int v = 0; v < 65536; v++)
      for (int o = 0; o < 3; o++) begin
        check({{16{v[15]}}, v[15:0]}, 32'h0, o[1:0]);
        check({16'h0, v[15:0]}, 32'h0, o[1:0]);
      end
    // the thresholds and their neighbours, in all upper-bit contexts
    begin
      logic [31:0] pts [0:23];
      pts = '{32'h0, 32'h1, 32'hffffffff, 32'h7f, 32'h80, 32'hff, 32'h100, 32'hffffff80, 32'hffffff7f,
              32'hffffff00, 32'hfffffeff, 32'h7fffffff, 32'h80000000, 32'h80000001, 32'h7ffffffe,
              32'h00007fff, 32'h00008000, 32'hffff8000, 32'hffff7fff, 32'h000000fe, 32'h0000007e,
              32'hffffff81, 32'hffffff01, 32'h00010000};
      for (int i = 0; i < 24; i++)
        for (int j = 0; j < 24; j++)
          for (int o = 0; o < 4; o++) check(pts[i], pts[j], o[1:0]);
    end
    // random
    for (int i = 0; i < 2000000; i++) begin
      logic [31:0] x, y;
      x = $urandom(); y = $urandom();
      case ($urandom() % 4)
        0: ;
        1: begin x = {{24{x[7]}}, x[7:0]};  end                  // small values: near the 8 bit limits
        2: begin x = x >> ($urandom() % 32); y = y >> ($urandom() % 32); end
        3: begin y = ~x + ($urandom() % 5) - 2; end              // sum close to zero
      endcase
      check(x, y, $urandom());
    end
    $display("checks: %0d, errors: %0d", checks, errors);
    if (errors == 0) $display("SATCLAMP UNIT TEST PASSED"); else $display("SATCLAMP UNIT TEST FAILED");
    $finish;
  end
endmodule
