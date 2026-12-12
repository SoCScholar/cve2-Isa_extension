// FPGA demo firmware: requantises 4096 accumulator values (relu + clamp to 0..255 with usat8 and
// saturating sums with sadd), checks against an independent plain-C checksum.
// LED0 = running, LED1 = correct, LED2 = wrong, LED3 = finished (0xb = pass).
#include <stdint.h>
#include "satclamp.h"
#define LED (*(volatile uint32_t *)0x10000000)
uint32_t trap_handler(uint32_t c, uint32_t pc, uint32_t v) { (void)c; (void)pc; (void)v; LED = 0x4; for (;;) { } }

int main(void) {
  LED = 1;
  uint32_t s = 4242;
  int32_t sumh = 0, sums = 0;
  uint32_t ch = 0, cs = 0;
  for (int i = 0; i < 4096; i++) {
    s = s * 1664525u + 1013904223u;
    int32_t v = (int32_t)s >> ((s >> 3) & 15);
#ifdef USE_SW
    int32_t u = v < 0 ? 0 : (v > 255 ? 255 : v);
    int64_t t = (int64_t)sumh + v; sumh = t > 2147483647LL ? 2147483647 : (t < -2147483648LL ? (int32_t)0x80000000 : (int32_t)t);
#else
    int32_t u = usat8_hw(v);
    sumh = sadd_hw(sumh, v);
#endif
    ch += (uint32_t)u;
    int32_t w = v; if (w < 0) w = 0; if (w > 255) w = 255; cs += (uint32_t)w;                 // independent checks
    int64_t t2 = (int64_t)sums + v; sums = t2 > 2147483647LL ? 2147483647 : (t2 < -2147483648LL ? (int32_t)0x80000000 : (int32_t)t2);
  }
  LED = (ch == cs && sumh == sums) ? 0xb : 0xd;
  return 0;
}
