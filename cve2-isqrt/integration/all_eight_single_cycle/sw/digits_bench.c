// Handwritten-digit classification (scikit-learn digits, 8x8) with an int8 MLP 64 -> norm -> 64 -> 32 -> 10.
// Same network in three implementations (plain C, hand-optimised C, custom instructions); all three must
// give exactly the labels predicted by the integer-exact Python model, and the accuracy is reported.
#include "soc.h"
#include "dot4.h"
#include "satclamp.h"
#include "rsqrt.h"
#include "test_util.h"
#include "digits_data.h"

#define IN 64
#define H1 64
#define H2 32
#define OUT 10
static uint8_t x0[IN] __attribute__((aligned(4))), x1[H1] __attribute__((aligned(4))), x2[H2] __attribute__((aligned(4)));
static int32_t logits[OUT];

static inline int32_t rescale(int32_t acc, int32_t m, int sh) { return (int32_t)(((int64_t)acc * m) >> 32) >> sh; }
static inline int32_t dot_plain(const uint8_t *x, const int8_t *w, int n) { int32_t s = 0; for (int i = 0; i < n; i++) s += x[i] * w[i]; return s; }
static inline int32_t dot_opt(const uint8_t *x, const int8_t *w, int n) {
  const uint32_t *px = (const uint32_t *)x, *pw = (const uint32_t *)w; int32_t s = 0;
  for (int i = 0; i < n / 4; i++) {
    uint32_t a = px[i], b = pw[i];
    s += (int32_t)(a & 0xff) * (int8_t)b + (int32_t)((a >> 8) & 0xff) * (int8_t)(b >> 8) +
         (int32_t)((a >> 16) & 0xff) * (int8_t)(b >> 16) + (int32_t)(a >> 24) * (int8_t)(b >> 24);
  }
  return s;
}
static inline int32_t dot_hw(const uint8_t *x, const int8_t *w, int n) {
  const uint32_t *px = (const uint32_t *)x, *pw = (const uint32_t *)w; int32_t s = 0;
  for (int i = 0; i < n / 4; i++) s += dot4u_hw(px[i], pw[i]);
  return s;
}
static inline int32_t sadd_opt(int32_t a, int32_t b) {
  int32_t s = (int32_t)((uint32_t)a + (uint32_t)b), ovf = ((a ^ s) & (b ^ s)) >> 31, sat = (a >> 31) ^ 0x7fffffff;
  return s ^ ((s ^ sat) & ovf);
}
static inline int32_t usat8_opt(int32_t x) { x &= ~(x >> 31); int32_t t = x - 255; return 255 + (t & (t >> 31)); }
static inline int32_t clamp_plain(int32_t v) { if (v < 0) v = 0; if (v > 255) v = 255; return v; }
static inline int32_t sadd_plain(int32_t a, int32_t b) { return sadd_ref(a, b); }
static inline int32_t sadd_hw_i(int32_t a, int32_t b) { return sadd_hw(a, b); }
static inline int32_t usat8_hw_i(int32_t v) { return usat8_hw(v); }

#define DEFINE_NET(NAME, DOT, SADD, CLAMP, RSQ)                                                                   \
  static int NAME(const uint8_t *pix) {                                                                           \
    uint32_t ss = 0; for (int i = 0; i < IN; i++) ss += (uint32_t)pix[i] * pix[i];                                \
    uint32_t inv = RSQ(ss | 1);                                                                                   \
    for (int i = 0; i < IN; i++) x0[i] = (uint8_t)CLAMP((int32_t)(((uint64_t)((uint32_t)pix[i] * KSCALE) * inv) >> 32)); \
    for (int o = 0; o < H1; o++) x1[o] = (uint8_t)CLAMP(rescale(SADD(DOT(x0, w1 + o * IN, IN), b1[o]), MUL0, SH0)); \
    for (int o = 0; o < H2; o++) x2[o] = (uint8_t)CLAMP(rescale(SADD(DOT(x1, w2 + o * H1, H1), b2[o]), MUL1, SH1)); \
    int best = 0;                                                                                                 \
    for (int o = 0; o < OUT; o++) { logits[o] = SADD(DOT(x2, w3 + o * H2, H2), b3[o]); if (logits[o] > logits[best]) best = o; } \
    return best;                                                                                                  \
  }

DEFINE_NET(net_plain, dot_plain, sadd_plain, clamp_plain, rsqrt_sw)
DEFINE_NET(net_opt,   dot_opt,   sadd_opt,   usat8_opt,   rsqrt_sw)
DEFINE_NET(net_hw,    dot_hw,    sadd_hw_i,  usat8_hw_i,  rsqrt_hw)

static uint8_t pixbuf[IN] __attribute__((aligned(4)));
int main(void) {
  printf("digits_bench: int8 MLP 64-norm-64-32-10 on %d test images of the scikit-learn digits set\n", NIMG);
  uint32_t tp = 0, to = 0, th = 0, ok_p = 0, ok_o = 0, ok_h = 0, mism = 0;
  for (int k = 0; k < NIMG; k++) {
    for (int i = 0; i < IN; i++) pixbuf[i] = img[k * IN + i];
    uint32_t t0 = cycles(); int p = net_plain(pixbuf); uint32_t t1 = cycles();
    int o = net_opt(pixbuf);  uint32_t t2 = cycles();
    int h = net_hw(pixbuf);   uint32_t t3 = cycles();
    tp += t1 - t0; to += t2 - t1; th += t3 - t2;
    ok_p += (p == label[k]); ok_o += (o == label[k]); ok_h += (h == label[k]);
    if (p != expect[k] || o != expect[k] || h != expect[k]) { mism++; CHECK(0, "image %d: plain %d opt %d hw %d expected %d", k, p, o, h, expect[k]); }
  }
  printf("  correct labels on the core: plain %u / optimised %u / instructions %u of %d; label mismatches against the Python model: %u\n", ok_p, ok_o, ok_h, NIMG, mism);
  printf("  PERF cycles per image: plain C %u, optimised C %u, custom instructions %u (%u.%02ux vs optimised C)\n", tp / NIMG, to / NIMG, th / NIMG, (to * 100 + th / 2) / th / 100, ((to * 100 + th / 2) / th) % 100);
  if (errors) { printf("digits_bench: FAILED\n"); return 1; }
  printf("digits_bench: PASSED\n");
  return 0;
}
