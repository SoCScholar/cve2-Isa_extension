// Software-only integer square root; runs on the unmodified core.
// Checks the result against an independent method (Newton iteration) and reports cycles/call.
#include "soc.h"
#include "isqrt.h"

// Bitwise software implementation (same algorithm as the C reference model, kept separate
// so the timing is not affected by the header).
__attribute__((noinline)) static uint32_t isqrt_sw(uint32_t x) { return isqrt_ref(x); }

// Independent check: Newton / integer binary search on the square
static uint32_t isqrt_check(uint32_t x) {
  uint32_t lo = 0, hi = 65535;
  while (lo < hi) {
    uint32_t mid = (lo + hi + 1) >> 1;
    if ((uint64_t)mid * mid <= x) lo = mid; else hi = mid - 1;
  }
  return lo;
}

int main(void) {
  uint32_t seed = 0x12345678, errors = 0;
  printf("sw_isqrt: software integer square root\n");

  static const uint32_t dir[] = {0, 1, 2, 3, 4, 15, 16, 17, 99, 100, 65535, 65536, 0x7fffffff,
                                 0x80000000u, 0xfffe0000u, 0xfffe0001u, 0xffffffffu};
  for (unsigned i = 0; i < sizeof(dir) / sizeof(dir[0]); i++) {
    if (isqrt_sw(dir[i]) != isqrt_check(dir[i])) { errors++; printf("FAIL x=%u\n", dir[i]); }
  }

  const int N = 256;
  uint32_t total = 0;
  for (int i = 0; i < N; i++) {
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    uint32_t x = seed >> (i & 15);          // spread over all magnitudes
    uint32_t c0 = cycles();
    uint32_t r = isqrt_sw(x);
    uint32_t c1 = cycles();
    total += c1 - c0;
    if (r != isqrt_check(x)) { errors++; printf("FAIL x=%u sw=%u\n", x, r); }
  }
  printf("sw_isqrt: %u calls, avg %u cycles/call (incl. call overhead)\n", N, total / N);
  printf(errors ? "sw_isqrt: FAILED (%u errors)\n" : "sw_isqrt: PASSED\n", errors);
  return errors != 0;
}
