// End-to-end benchmark: a small int8 multi-layer perceptron (128 -> 128 -> RMS-normalise -> 64 -> 12), the
// size class of keyword-spotting classifiers. Weights are pseudo-random: this measures the execution of
// the integer kernels, not accuracy. Three implementations of the identical network (bit-identical output):
//   plain : straightforward C, -O2 (byte loads, if/else clamps, 64-bit saturating add)
//   opt   : hand-optimised C (word loads with byte extraction, branch-free clamp and saturating add)
//   hw    : dot4u / sadd / usat8 / rsqrt instructions
// All three use the same RV32M mulh for the fixed-point rescale and the same rsqrt table algorithm.
#include "soc.h"
#include "dot4.h"
#include "satclamp.h"
#include "rsqrt.h"
#include "test_util.h"

#define IN 128
#define H1 128
#define H2 64
#define OUT 12

static int8_t  w1[H1][IN] __attribute__((aligned(4)));
static int8_t  w2[H2][H1] __attribute__((aligned(4)));
static int8_t  w3[OUT][H2] __attribute__((aligned(4)));
static int32_t b1[H1], b2[H2], b3[OUT];
static uint8_t xin[IN] __attribute__((aligned(4))), a1[H1] __attribute__((aligned(4))), a2[H2] __attribute__((aligned(4)));
static int32_t logits[OUT];

static inline int32_t rescale(int32_t acc) { return (int32_t)(((int64_t)acc * 0x10000000) >> 32) >> 3; }   // mulh + shift

// ---------------- kernels -------------------------------------------------------------------------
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

#define DEFINE_NET(NAME, DOT, SADD, CLAMP, RSQ)                                                                   \
  static uint32_t NAME(uint32_t *lay) {                                                                           \
    uint32_t c0, c1, c2, c3;                                                                                      \
    c0 = cycles();                                                                                                \
    for (int o = 0; o < H1; o++) a1[o] = (uint8_t)CLAMP(rescale(SADD(DOT(xin, w1[o], IN), b1[o])));               \
    c1 = cycles();                                                                                                \
    uint32_t ss = 0; for (int i = 0; i < H1; i++) ss += (uint32_t)a1[i] * a1[i];                                  \
    uint32_t inv = RSQ(ss | 1);                                                                                   \
    for (int i = 0; i < H1; i++) a1[i] = (uint8_t)CLAMP((int32_t)(((uint64_t)((uint32_t)a1[i] * 255u) * inv) >> 32)); \
    c2 = cycles();                                                                                                \
    for (int o = 0; o < H2; o++) a2[o] = (uint8_t)CLAMP(rescale(SADD(DOT(a1, w2[o], H1), b2[o])));                \
    for (int o = 0; o < OUT; o++) logits[o] = SADD(DOT(a2, w3[o], H2), b3[o]);                                    \
    c3 = cycles();                                                                                                \
    lay[0] = c1 - c0; lay[1] = c2 - c1; lay[2] = c3 - c2;                                                         \
    uint32_t h = 0; for (int o = 0; o < OUT; o++) h = h * 31u + (uint32_t)logits[o];                              \
    return h;                                                                                                     \
  }

static inline int32_t clamp_plain(int32_t v) { if (v < 0) v = 0; if (v > 255) v = 255; return v; }
static inline int32_t sadd_plain(int32_t a, int32_t b) { return sadd_ref(a, b); }
static inline int32_t sadd_hw_i(int32_t a, int32_t b) { return sadd_hw(a, b); }
static inline int32_t usat8_hw_i(int32_t v) { return usat8_hw(v); }

DEFINE_NET(net_plain, dot_plain, sadd_plain, clamp_plain, rsqrt_sw)
DEFINE_NET(net_opt,   dot_opt,   sadd_opt,   usat8_opt,   rsqrt_sw)
DEFINE_NET(net_hw,    dot_hw,    sadd_hw_i,  usat8_hw_i,  rsqrt_hw)

int main(void) {
  printf("mlp_bench: int8 MLP %d-%d-norm-%d-%d, %d MACs per inference\n", IN, H1, H2, OUT, IN * H1 + H1 * H2 + H2 * OUT);
  for (int o = 0; o < H1; o++) { for (int i = 0; i < IN; i++) w1[o][i] = (int8_t)(rnd() >> 24) >> 2; b1[o] = (int32_t)(rnd() >> 20) - 2048; }
  for (int o = 0; o < H2; o++) { for (int i = 0; i < H1; i++) w2[o][i] = (int8_t)(rnd() >> 24) >> 2; b2[o] = (int32_t)(rnd() >> 20) - 2048; }
  for (int o = 0; o < OUT; o++) { for (int i = 0; i < H2; i++) w3[o][i] = (int8_t)(rnd() >> 24) >> 2; b3[o] = (int32_t)(rnd() >> 20) - 2048; }
  uint32_t lp[3], lo[3], lh[3];
  uint32_t hp = 0, ho = 0, hh = 0, tp = 0, to = 0, th = 0;
  for (int rep = 0; rep < 3; rep++) {                      // 3 different inputs
    for (int i = 0; i < IN; i++) xin[i] = (uint8_t)(rnd() >> 24);
    uint32_t t0 = cycles(); uint32_t p = net_plain(lp); uint32_t t1 = cycles();
    uint32_t o = net_opt(lo);  uint32_t t2 = cycles();
    uint32_t h = net_hw(lh);   uint32_t t3 = cycles();
    CHECK(p == o && p == h, "outputs differ: plain %08x opt %08x hw %08x", p, o, h);
    tp += t1 - t0; to += t2 - t1; th += t3 - t2; hp ^= p; ho ^= o; hh ^= h;
  }
  printf("  MLP inference (average of 3 inputs), cycles:\n");
  printf("  PERF plain C: %u   optimised C: %u   custom instructions: %u\n", tp / 3, to / 3, th / 3);
  printf("  PERF speed-up of the instructions: %u.%02ux vs plain, %u.%02ux vs optimised C\n", tp / th, (tp * 100 / th) % 100, to / th, (to * 100 / th) % 100);
  printf("  PERF per layer (last input) plain / opt / hw: L1 %u/%u/%u  norm %u/%u/%u  L2+L3 %u/%u/%u\n", lp[0], lo[0], lh[0], lp[1], lo[1], lh[1], lp[2], lo[2], lh[2]);
  if (errors) { printf("mlp_bench: FAILED (%u errors)\n", errors); return 1; }
  printf("mlp_bench: PASSED\n");
  return 0;
}
