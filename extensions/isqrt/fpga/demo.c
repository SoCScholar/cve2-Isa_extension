// FPGA demo firmware: sums isqrt() over 4096 values and compares with an independent checksum.
// LED0 = running, LED1 = result correct, LED2 = result wrong, LED3 = finished (final value 0xb = pass).
// Built twice: with the isqrt instruction (default) and with the software routine (-DUSE_SW_ISQRT)
// so that the same top level can be synthesised for the unmodified and the modified core.
#include <stdint.h>
#include "isqrt.h"
#define LED (*(volatile uint32_t *)0x10000000)

__attribute__((noinline)) static uint32_t sw_isqrt(uint32_t x) { return isqrt_ref(x); }

// minimal runtime hooks required by crt0.S
uint32_t trap_handler(uint32_t c, uint32_t pc, uint32_t v) { (void)c; (void)pc; (void)v; LED = 0x4; for (;;) { } }

int main(void) {
  LED = 1;
  uint32_t sum = 0, ref = 0;
  for (uint32_t i = 0; i < 4096; i++) {
    uint32_t x = i * 1000003u;                 // spread over the whole 32 bit range
#ifdef USE_SW_ISQRT
    sum += sw_isqrt(x);
#else
    sum += isqrt_hw(x);
#endif
    // independent reference: binary search on the root
    uint32_t lo = 0, hi = 65535;
    while (lo < hi) { uint32_t m = (lo + hi + 1) >> 1; if ((uint64_t)m * m <= x) lo = m; else hi = m - 1; }
    ref += lo;
  }
  LED = (sum == ref) ? 0xb : 0xd;   // running + correct + finished, or running + wrong + finished
  return 0;
}
