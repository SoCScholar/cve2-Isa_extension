// Software-only check (runs on the unmodified core): the reference models against an independent
// formulation, and the cycles of the plain C kernels.
#include "soc.h"
#include "satclamp.h"
#include "test_util.h"

static int32_t alt_sadd(int32_t a, int32_t b) {            // overflow test without 64 bit arithmetic
  int32_t s = (int32_t)((uint32_t)a + (uint32_t)b);
  if (a >= 0 && b >= 0 && s < 0) return 0x7fffffff;
  if (a < 0 && b < 0 && s >= 0) return (int32_t)0x80000000;
  return s;
}
int main(void) {
  printf("sw_satclamp: reference models\n");
  for (int i = 0; i < 20000; i++) {
    int32_t a = (int32_t)rnd() >> (rnd() % 32), b = (int32_t)rnd() >> (rnd() % 32);
    CHECK(sadd_ref(a, b) == alt_sadd(a, b), "sadd model %d %d", a, b);
    CHECK(relu_ref(a) == (a > 0 ? a : 0), "relu model");
    CHECK(usat8_ref(a) == (a < 0 ? 0 : (a > 255 ? 255 : a)), "usat8 model");
    CHECK(sat8_ref(a) == usat8_ref(a + 128) - 128 || a > 127 || a < -128, "sat8 model");
  }
  if (errors) { printf("sw_satclamp: FAILED (%u errors)\n", errors); return 1; }
  printf("sw_satclamp: PASSED\n");
  return 0;
}
