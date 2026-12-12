// satclamp custom instructions (custom-1, opcode 0x2b), R-type, funct7 = 0:
//   relu   rd, rs1        funct3=010  rd = max(rs1, 0)             (rs2 field must be 0)
//   sat8   rd, rs1        funct3=011  rd = clamp(rs1, -128, 127)   (rs2 field must be 0)
//   usat8  rd, rs1        funct3=100  rd = clamp(rs1, 0, 255)      (rs2 field must be 0)
//   sadd   rd, rs1, rs2   funct3=101  rd = signed saturating rs1 + rs2
#ifndef SATCLAMP_H
#define SATCLAMP_H
#include <stdint.h>

static inline int32_t relu_hw(int32_t a)  { int32_t r; __asm__ volatile(".insn r 0x2b, 2, 0, %0, %1, x0" : "=r"(r) : "r"(a)); return r; }
static inline int32_t sat8_hw(int32_t a)  { int32_t r; __asm__ volatile(".insn r 0x2b, 3, 0, %0, %1, x0" : "=r"(r) : "r"(a)); return r; }
static inline int32_t usat8_hw(int32_t a) { int32_t r; __asm__ volatile(".insn r 0x2b, 4, 0, %0, %1, x0" : "=r"(r) : "r"(a)); return r; }
static inline int32_t sadd_hw(int32_t a, int32_t b) { int32_t r; __asm__ volatile(".insn r 0x2b, 5, 0, %0, %1, %2" : "=r"(r) : "r"(a), "r"(b)); return r; }

// C reference models (what a compiler would produce for the plain-C version)
static inline int32_t relu_ref(int32_t a)  { return a < 0 ? 0 : a; }
static inline int32_t sat8_ref(int32_t a)  { return a > 127 ? 127 : (a < -128 ? -128 : a); }
static inline int32_t usat8_ref(int32_t a) { return a > 255 ? 255 : (a < 0 ? 0 : a); }
static inline int32_t sadd_ref(int32_t a, int32_t b) {
  int64_t s = (int64_t)a + (int64_t)b;
  return s > 2147483647LL ? 2147483647 : (s < -2147483648LL ? (int32_t)0x80000000 : (int32_t)s);
}
#endif
