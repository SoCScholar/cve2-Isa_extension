// Exhaustive 2^32 test of the combinational one-input units (Verilator C++ harness, independent C reference).
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <verilated.h>
#ifdef RSQRT
#include "Vcve2_rsqrt.h"
typedef Vcve2_rsqrt Top;
#else
#include "Vcve2_satclamp.h"
typedef Vcve2_satclamp Top;
#endif
int main(int argc, char** argv) {
  Verilated::commandArgs(argc, argv);
  Top* t = new Top;
  uint64_t errors = 0, checks = 0;
#ifdef RSQRT
  int tab[128];
  for (int p = 0; p < 2; p++) for (int f = 0; f < 64; f++) {
    double tt = p == 0 ? 1.0 + (f + 0.5) / 64.0 : 2.0 + 2.0 * (f + 0.5) / 64.0;
    tab[p * 64 + f] = (int)floor(1024.0 / sqrt(tt) + 0.5);
  }
  double worst = 0; uint32_t worst_x = 0;
  for (uint64_t xx = 0; xx < (1ull << 32); xx++) {
    uint32_t x = (uint32_t)xx;
    t->a_i = x; t->eval();
    uint32_t ref;
    if (x == 0) ref = 0xffffffffu;
    else {
      int n = 31 - __builtin_clz(x), p = n & 1, e = n >> 1;
      uint64_t m = (uint64_t)x << (31 - n);
      int f = (m >> 25) & 63;
      ref = (uint32_t)((uint64_t)tab[p * 64 + f] << (22 - e));
    }
    checks++;
    if (t->result_o != ref) { if (errors++ < 10) printf("ERR x=%u got %u exp %u\n", x, t->result_o, ref); }
    if (x) {
      double ex = 4294967296.0 / sqrt((double)x), r = (double)t->result_o;
      double er = fabs(r - ex) / ex;
      if (er > worst) { worst = er; worst_x = x; }
      if (er > 0.005) { if (errors++ < 10) printf("ACC x=%u err=%f\n", x, er); }
    }
  }
  printf("rsqrt: %llu inputs, %llu errors, worst relative error %.4f %% at x=%u\n", (unsigned long long)checks, (unsigned long long)errors, worst * 100, worst_x);
#else
  for (uint64_t xx = 0; xx < (1ull << 32); xx++) {
    int32_t x = (int32_t)(uint32_t)xx;
    for (int op = 0; op < 3; op++) {
      t->a_i = (uint32_t)x; t->b_i = 0; t->sum_i = (uint32_t)x; t->op_i = op; t->eval();
      int32_t ref = op == 0 ? (x < 0 ? 0 : x) : op == 1 ? (x < -128 ? -128 : x > 127 ? 127 : x) : (x < 0 ? 0 : x > 255 ? 255 : x);
      checks++;
      if ((int32_t)t->result_o != ref) { if (errors++ < 10) printf("ERR op=%d x=%d got %d exp %d\n", op, x, (int32_t)t->result_o, ref); }
    }
  }
  printf("satclamp relu/sat8/usat8: %llu checks (2^32 inputs x 3 ops), %llu errors\n", (unsigned long long)checks, (unsigned long long)errors);
#endif
  printf(errors ? "FAILED\n" : "PASSED\n");
  return errors != 0;
}
