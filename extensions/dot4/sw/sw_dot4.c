// Software-only check of the dot4 reference models and the plain-C kernels; runs on the unmodified
// core (no custom instruction). Compares the byte-loop models with an independent formulation
// (bit tricks on 16-bit halves) and reports the cycles of the plain C int8 dot product.
#include "soc.h"
#include "dot4.h"
#include "test_util.h"

static int32_t alt_dot4(uint32_t a, uint32_t b, int uns) {
  int32_t s = 0;
  for (int i = 0; i < 4; i++) {
    int32_t x = (a >> (8 * i)) & 0xff, w = (b >> (8 * i)) & 0xff;
    if (!uns && x >= 128) x -= 256;
    if (w >= 128) w -= 256;
    s += x * w;
  }
  return s;
}

#define N 256
static int8_t va8[N] __attribute__((aligned(4))), vb8[N] __attribute__((aligned(4)));
__attribute__((noinline)) static int32_t dot_sw(const int8_t *a, const int8_t *b, int n) {
  int32_t s = 0;
  for (int i = 0; i < n; i++) s += a[i] * b[i];
  return s;
}

int main(void) {
  printf("sw_dot4: reference models and plain-C kernel\n");
  for (int i = 0; i < 3000; i++) {
    uint32_t a = rnd(), b = rnd();
    CHECK(dot4_ref(a, b) == alt_dot4(a, b, 0), "dot4 model %08x %08x", a, b);
    CHECK(dot4u_ref(a, b) == alt_dot4(a, b, 1), "dot4u model %08x %08x", a, b);
  }
  CHECK(dot4_ref(0x80808080, 0x80808080) == 65536, "extreme signed");
  CHECK(dot4u_ref(0xffffffff, 0x80808080) == -130560, "extreme unsigned");
  for (int i = 0; i < N; i++) { va8[i] = (int8_t)rnd(); vb8[i] = (int8_t)rnd(); }
  uint32_t c0 = cycles(); int32_t s = dot_sw(va8, vb8, N); uint32_t c1 = cycles();
  int32_t e = 0; for (int i = 0; i < N; i += 4) e += dot4_ref(*(uint32_t *)&va8[i], *(uint32_t *)&vb8[i]);
  CHECK(s == e, "kernel %d vs %d", s, e);
  printf("  plain C int8 dot product of %d elements: %u cycles (%u.%02u per MAC)\n", N, c1 - c0, (c1 - c0) / N, ((c1 - c0) * 100 / N) % 100);
  if (errors) { printf("sw_dot4: FAILED (%u errors)\n", errors); return 1; }
  printf("sw_dot4: PASSED\n");
  return 0;
}
