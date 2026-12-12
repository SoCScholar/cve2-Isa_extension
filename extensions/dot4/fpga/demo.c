// FPGA demo firmware: 64 int8 dot products of 256 elements each with dot4 (hardware), checked against an
// independent plain-C checksum. LED0 = running, LED1 = result correct, LED2 = wrong, LED3 = finished
// (final value 0xb = pass). Built twice: with the instruction (default) and with plain C (-DUSE_SW)
// so that the same top level can be synthesised for the unmodified and the modified core.
#include <stdint.h>
#include "dot4.h"
#define LED (*(volatile uint32_t *)0x10000000)
#define N 256
static int8_t va[N] __attribute__((aligned(4))), vb[N] __attribute__((aligned(4)));

uint32_t trap_handler(uint32_t c, uint32_t pc, uint32_t v) { (void)c; (void)pc; (void)v; LED = 0x4; for (;;) { } }

int main(void) {
  LED = 1;
  uint32_t s = 12345;
  int32_t sum = 0, ref = 0;
  for (int round = 0; round < 64; round++) {
    for (int i = 0; i < N; i++) { s = s * 1664525u + 1013904223u; va[i] = (int8_t)(s >> 24); vb[i] = (int8_t)(s >> 16); }
#ifdef USE_SW
    for (int i = 0; i < N; i++) sum += va[i] * vb[i];
#else
    for (int i = 0; i < N; i += 4) sum += dot4_hw(*(uint32_t *)&va[i], *(uint32_t *)&vb[i]);
#endif
    for (int i = 0; i < N; i++) ref += (int32_t)va[i] * (int32_t)vb[i];   // independent check
  }
  LED = (sum == ref) ? 0xb : 0xd;
  return 0;
}
