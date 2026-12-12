// isqrt custom instruction (custom-0, opcode 0x0b):  rd = floor(sqrt(rs1)), rs1 unsigned
//   | funct7=0 | rs2=0 | rs1 | funct3=0 | rd | 0001011 |
#ifndef ISQRT_H
#define ISQRT_H
#include <stdint.h>

// Hardware instruction
static inline uint32_t isqrt_hw(uint32_t x) {
  uint32_t r;
  __asm__ volatile(".insn r 0x0b, 0, 0, %0, %1, x0" : "=r"(r) : "r"(x));
  return r;
}

// C reference model: bitwise (digit-by-digit) integer square root
static inline uint32_t isqrt_ref(uint32_t x) {
  uint32_t res = 0, bit = 1u << 30;
  while (bit > x) bit >>= 2;
  while (bit) {
    if (x >= res + bit) { x -= res + bit; res = (res >> 1) + bit; }
    else                { res >>= 1; }
    bit >>= 2;
  }
  return res;
}
#endif
