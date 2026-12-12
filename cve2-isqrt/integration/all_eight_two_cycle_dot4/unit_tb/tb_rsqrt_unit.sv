// Stand-alone test of cve2_rsqrt.
//   * the reference is written independently: the table is recomputed here with real arithmetic ($sqrt),
//     the leading one is found with a different method
//   * exhaustive for every input below 2^24, every cell boundary of every octave (+-1), random inputs
//     of every magnitude, the relative error against the true value is checked on every operation
module tb_rsqrt_unit;
  logic [31:0] a, r;
  cve2_rsqrt dut (.a_i(a), .result_o(r));

  int tab [0:127];
  longint checks = 0, errors = 0;
  real worst = 0.0; longint worst_x = 0;

  function automatic logic [31:0] ref_f(input logic [31:0] x);
    int n, p, e, f;
    longint unsigned m;
    if (x == 0) return 32'hffffffff;
    n = 0;
    for (int b = 31; b >= 0; b--) if (x[b] && n == 0) n = b;     // n stays 0 for x == 1 as well
    if (x[0] && x == 1) n = 0;
    p = n % 2; e = n / 2;
    m = {32'h0, x} << (31 - n);
    f = (m >> 25) & 63;
    return 32'(longint'(tab[p * 64 + f]) << (22 - e));
  endfunction

  task automatic check(input logic [31:0] x);
    real exact, err;
    a = x; #1; checks++;
    if (r !== ref_f(x)) begin
      errors++;
      if (errors < 10) $display("ERROR x=%0d (%08x) got %08x expected %08x", x, x, r, ref_f(x));
    end
    if (x != 0) begin
      exact = 4294967296.0 / $sqrt(real'(x));
      err = (real'(r) > exact ? real'(r) - exact : exact - real'(r)) / exact;
      if (err > worst) begin worst = err; worst_x = x; end
      if (err > 0.005) begin
        errors++;
        if (errors < 10) $display("ERROR accuracy x=%0d: result %0d exact %f rel.err %f", x, r, exact, err);
      end
    end
  endtask

  initial begin
    real t;
    for (int p = 0; p < 2; p++)
      for (int f = 0; f < 64; f++) begin
        t = (p == 0) ? 1.0 + (f + 0.5) / 64.0 : 2.0 + 2.0 * (f + 0.5) / 64.0;
        tab[p * 64 + f] = int'($floor(1024.0 / $sqrt(t) + 0.5));
      end
    check(32'h0);
    for (longint x = 1; x < (1 << 24); x++) check(x[31:0]);
    $display("exhaustive part done: %0d checks", checks);
    // every cell boundary of every octave, +-2
    for (int n = 0; n < 32; n++)
      for (int f = 0; f <= 64; f++)
        for (int d = -2; d <= 2; d++) begin
          longint x = (longint'(1) << n) + ((longint'(1) << n) * f) / 64 + d;
          if (x >= 1 && x < (longint'(1) << 32)) check(x[31:0]);
        end
    // powers of two and their neighbours
    for (int n = 0; n < 32; n++) begin
      check(32'(longint'(1) << n)); check(32'((longint'(1) << n) - 1)); check(32'((longint'(1) << n) + 1));
    end
    check(32'hffffffff); check(32'hfffffffe);
    for (int i = 0; i < 4000000; i++) check($urandom() >> ($urandom() % 32));
    $display("checks: %0d, errors: %0d, worst relative error %f %% at x=%0d", checks, errors, worst * 100.0, worst_x);
    if (errors == 0) $display("RSQRT UNIT TEST PASSED"); else $display("RSQRT UNIT TEST FAILED");
    $finish;
  end
endmodule
