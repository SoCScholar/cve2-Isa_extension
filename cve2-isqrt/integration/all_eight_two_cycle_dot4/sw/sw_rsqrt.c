// Software-only check (unmodified core): the C model against the true value, plus its cycle cost.
#include "soc.h"
#include "rsqrt.h"
#include "test_util.h"
#define DEV_LIMIT ((1ull << 32) / 99)
int main(void) {
  printf("sw_rsqrt: C model accuracy\n");
  CHECK(rsqrt_sw(0) == 0xffffffffu, "rsqrt(0)");
  uint64_t worst = 0;
  for (int i = 0; i < 2000; i++) {
    uint32_t x = (rnd() >> (rnd() % 32)) | 1, y = rsqrt_sw(x);
    uint64_t d = rsqrt_dev(x, y); if (d > worst) worst = d;
    CHECK(d <= DEV_LIMIT, "rsqrt_sw(%u) too inaccurate", x);
    uint32_t y1 = rsqrt_nr(x, y);
    CHECK(rsqrt_dev(x, y1) <= (1ull << 32) / 8000, "NR step x=%u", x);
  }
  volatile uint32_t in = 123456789, sink;
  uint32_t b0 = cycles(), b1 = cycles();
  uint32_t c0 = cycles(); sink = rsqrt_sw(in); uint32_t c1 = cycles(); (void)sink;
  printf("  one software rsqrt (call + normalise + lookup): about %u cycles\n", c1 - c0 - (b1 - b0));
  if (errors) { printf("sw_rsqrt: FAILED (%u errors)\n", errors); return 1; }
  printf("sw_rsqrt: PASSED\n");
  return 0;
}
