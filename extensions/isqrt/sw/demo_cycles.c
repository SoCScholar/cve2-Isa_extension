// Cycle count of the FPGA demo workload (4096 square roots + binary-search reference), measured
// in the simulator for both the isqrt instruction and the software routine.
#include <stdint.h>
#include "soc.h"
#include "isqrt.h"

__attribute__((noinline)) static uint32_t sw_isqrt(uint32_t x) { return isqrt_ref(x); }

static uint32_t run(int use_hw, uint32_t *sum_out, uint32_t *ref_out) {
  uint32_t sum = 0, ref = 0;
  uint32_t c0 = cycles();
  for (uint32_t i = 0; i < 4096; i++) {
    uint32_t x = i * 1000003u;
    sum += use_hw ? isqrt_hw(x) : sw_isqrt(x);
    uint32_t lo = 0, hi = 65535;
    while (lo < hi) { uint32_t m = (lo + hi + 1) >> 1; if ((uint64_t)m * m <= x) lo = m; else hi = m - 1; }
    ref += lo;
  }
  uint32_t c1 = cycles();
  *sum_out = sum; *ref_out = ref;
  return c1 - c0;
}

int main(void) {
  uint32_t s, r;
  uint32_t hw = run(1, &s, &r); int ok_hw = (s == r);
  uint32_t sw = run(0, &s, &r); int ok_sw = (s == r);
  printf("demo workload (4096 roots + reference search)\n");
  printf("  hardware isqrt: %u cycles, %s\n", hw, ok_hw ? "correct" : "WRONG");
  printf("  software isqrt: %u cycles, %s\n", sw, ok_sw ? "correct" : "WRONG");
  printf("  speed-up x100: %u\n", (sw * 100) / hw);
  exit((ok_hw && ok_sw) ? 0 : 1);
}
