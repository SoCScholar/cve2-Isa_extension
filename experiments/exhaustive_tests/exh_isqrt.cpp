// Exhaustive 2^32 test of the iterative isqrt unit (clocked). Operations run one after another; each is
// started with en_i high and held until valid_o. Reference: integer square root by floating point + fix-up.
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <verilated.h>
#include "Vcve2_isqrt.h"
static inline uint32_t ref_isqrt(uint32_t x) { uint32_t r = (uint32_t)sqrt((double)x); while ((uint64_t)r * r > x) r--; while ((uint64_t)(r + 1) * (r + 1) <= x) r++; return r; }
int main(int argc, char** argv) {
  Verilated::commandArgs(argc, argv);
  uint64_t start = argc > 1 ? strtoull(argv[1], 0, 10) : 0, end = argc > 2 ? strtoull(argv[2], 0, 10) : (1ull << 32);
  Vcve2_isqrt* t = new Vcve2_isqrt;
  auto tick = [&]() { t->clk_i = 1; t->eval(); t->clk_i = 0; t->eval(); };
  t->rst_ni = 0; t->en_i = 0; t->op_a_i = 0; t->clk_i = 0; t->eval(); tick(); tick(); t->rst_ni = 1; tick();
  uint64_t errors = 0, ops = 0; int latency = -1;
  for (uint64_t xx = start; xx < end; xx++) {
    t->op_a_i = (uint32_t)xx; t->en_i = 1; int cyc = 0;
    do { tick(); cyc++; } while (!t->valid_o && cyc < 40);
    if (latency < 0) latency = cyc;
    if (cyc != latency) { if (errors++ < 10) printf("LAT x=%llu cyc=%d\n", (unsigned long long)xx, cyc); }
    if (t->result_o != ref_isqrt((uint32_t)xx)) { if (errors++ < 10) printf("ERR x=%llu got %u exp %u\n", (unsigned long long)xx, t->result_o, ref_isqrt((uint32_t)xx)); }
    ops++; t->en_i = 0; tick();
  }
  printf("isqrt: inputs [%llu,%llu): %llu ops, latency %d cycles, %llu errors\n", (unsigned long long)start, (unsigned long long)end, (unsigned long long)ops, latency, (unsigned long long)errors);
  printf(errors ? "FAILED\n" : "PASSED\n");
  return errors != 0;
}
