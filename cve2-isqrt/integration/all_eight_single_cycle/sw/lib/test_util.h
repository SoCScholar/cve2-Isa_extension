// Shared helpers for the extension tests: error counting, random numbers, and a tiny "JIT" that
// assembles one instruction (any register numbers) into RAM and executes it, to test every
// rd / rs1 / rs2 combination and illegal encodings.
#ifndef TEST_UTIL_H
#define TEST_UTIL_H
#include <stdint.h>
#include "soc.h"

extern volatile uint32_t trap_count, last_mcause, last_mepc, last_mtval;
extern volatile int expect_illegal;
extern uint32_t jit_run(uint32_t *buf);
extern char jit_return[];

static uint32_t errors;
static uint32_t rng = 0x2545F491;
static inline uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

#define CHECK(cond, ...) do { if (!(cond)) { errors++; if (errors < 20) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t jit_buf[24] __attribute__((aligned(16)));

static inline uint32_t enc_lui(int rd, uint32_t imm20)        { return (imm20 << 12) | (rd << 7) | 0x37; }
static inline uint32_t enc_addi(int rd, int rs1, int32_t imm) { return ((imm & 0xfff) << 20) | (rs1 << 15) | (rd << 7) | 0x13; }
static inline uint32_t enc_jal0(int32_t off) {
  uint32_t o = (uint32_t)off;
  return (((o >> 20) & 1) << 31) | (((o >> 1) & 0x3ff) << 21) | (((o >> 11) & 1) << 20) |
         (((o >> 12) & 0xff) << 12) | 0x6f;
}
static inline int emit_li(int n, int rd, uint32_t val) {
  if (rd == 0) { jit_buf[n++] = enc_addi(0, 0, 0); jit_buf[n++] = enc_addi(0, 0, 0); return n; }
  uint32_t hi = (val + 0x800) >> 12;
  int32_t lo = (int32_t)(val - (hi << 12));
  jit_buf[n++] = enc_lui(rd, hi & 0xfffff);
  jit_buf[n++] = enc_addi(rd, rd, lo);
  return n;
}
// R-type word: opcode, funct3, funct7, rd, rs1, rs2
static inline uint32_t enc_r(uint32_t opc, int f3, int f7, int rd, int rs1, int rs2) {
  return ((uint32_t)f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opc;
}

// Runs: [li rs1,v1] [li rs2,v2 (if different register)] [li rd,sentinel (if rd is neither)] insn
//       [addi a0,rd,0] [jal x0, jit_return]. Returns rd after insn. *insn_pc = address of insn.
static inline uint32_t jit_exec2(uint32_t insn, int rd, int rs1, uint32_t v1, int rs2, uint32_t v2,
                                 uint32_t sentinel, uint32_t *insn_pc) {
  int n = 0;
  n = emit_li(n, rs1, v1);
  if (rs2 != rs1) n = emit_li(n, rs2, v2);
  if (rd != rs1 && rd != rs2) n = emit_li(n, rd, sentinel);
  *insn_pc = (uint32_t)&jit_buf[n];
  jit_buf[n++] = insn;
  jit_buf[n++] = enc_addi(10, rd, 0);
  jit_buf[n] = enc_jal0((int32_t)((uint32_t)jit_return - (uint32_t)&jit_buf[n]));
  return jit_run(jit_buf);
}

// Executes an encoding that must raise an illegal-instruction exception (rd = a1, rs1 = a0, rs2 = a2)
// and checks mcause / mepc / mtval and that rd is untouched.
static inline void run_illegal(uint32_t insn, const char *what) {
  uint32_t pc, before = trap_count;
  expect_illegal = 1;
  uint32_t got = jit_exec2(insn, 11, 10, 0x12345678, 12, 0x9abcdef0, 0x0badf00d, &pc);
  expect_illegal = 0;
  CHECK(trap_count == before + 1, "%s insn 0x%08x did not trap", what, insn);
  CHECK(last_mcause == 2, "%s insn 0x%08x mcause %u", what, insn, last_mcause);
  CHECK(last_mepc == pc, "%s insn 0x%08x mepc 0x%08x expected 0x%08x", what, insn, last_mepc, pc);
  CHECK(last_mtval == insn, "%s insn 0x%08x mtval 0x%08x", what, insn, last_mtval);
  CHECK(got == 0x0badf00d, "%s insn 0x%08x modified rd (%08x)", what, insn, got);
}
#endif
