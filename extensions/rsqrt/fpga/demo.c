// FPGA demo firmware: sums rsqrt() over 4096 values and checks the accuracy of every result with a
// square-root-free test. LED0 running, LED1 correct, LED2 wrong, LED3 finished (0xb = pass).
#include <stdint.h>
#include "rsqrt.h"
#define LED (*(volatile uint32_t *)0x10000000)
uint32_t trap_handler(uint32_t c, uint32_t pc, uint32_t v) { (void)c; (void)pc; (void)v; LED = 0x4; for (;;) { } }
int main(void) {
  LED = 1;
  uint32_t s = 99; int bad = 0;
  for (int i = 0; i < 4096; i++) {
    s = s * 1664525u + 1013904223u;
    uint32_t x = (s >> ((s >> 5) & 31)) | 1;
#ifdef USE_SW
    uint32_t y = rsqrt_sw(x);
#else
    uint32_t y = rsqrt_hw(x);
#endif
    if (rsqrt_dev(x, y) > (1ull << 32) / 99) bad++;
  }
  LED = bad ? 0xd : 0xb;
  return 0;
}
