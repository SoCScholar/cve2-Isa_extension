// dot4 / dot4u custom instructions (custom-1, opcode 0x2b), R-type, funct7 = 0:
//   dot4  rd, rs1, rs2   funct3=000  rd = sum_i int8(rs1.b[i])  * int8(rs2.b[i])
//   dot4u rd, rs1, rs2   funct3=001  rd = sum_i uint8(rs1.b[i]) * int8(rs2.b[i])
#ifndef DOT4_H
#define DOT4_H
#include <stdint.h>

static inline int32_t dot4_hw(uint32_t a, uint32_t b) {
  int32_t r;
  __asm__ volatile(".insn r 0x2b, 0, 0, %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}
static inline int32_t dot4u_hw(uint32_t a, uint32_t b) {
  int32_t r;
  __asm__ volatile(".insn r 0x2b, 1, 0, %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}

// C reference models (written differently from the hardware: byte loop with sign handling)
static inline int32_t dot4_ref(uint32_t a, uint32_t b) {
  int32_t s = 0;
  for (int i = 0; i < 4; i++) s += (int32_t)(int8_t)(a >> (8 * i)) * (int32_t)(int8_t)(b >> (8 * i));
  return s;
}
static inline int32_t dot4u_ref(uint32_t a, uint32_t b) {
  int32_t s = 0;
  for (int i = 0; i < 4; i++) s += (int32_t)(uint8_t)(a >> (8 * i)) * (int32_t)(int8_t)(b >> (8 * i));
  return s;
}
#endif
