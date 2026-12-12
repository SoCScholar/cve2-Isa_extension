// Tests of the custom relu / sat8 / usat8 / sadd instructions on the modified CVE2 core.
//   1. boundary values       2. random operands vs the C model
//   3. every rd x rs1 (x rs2) register combination run from RAM
//   4. illegal encodings: unused funct3, funct7 != 0, rs2 != 0 on the unary ops, other custom opcodes
//   5. hazards (load, mul, divu neighbours, branch on result)   6. performance vs plain C
#include "soc.h"
#include "satclamp.h"
#include "test_util.h"

typedef int32_t (*u1)(int32_t);
static int32_t hw_op(int k, int32_t a) { switch (k) { case 0: return relu_hw(a); case 1: return sat8_hw(a); default: return usat8_hw(a); } }
static int32_t ref_op(int k, int32_t a) { switch (k) { case 0: return relu_ref(a); case 1: return sat8_ref(a); default: return usat8_ref(a); } }
static const char *nm[3] = {"relu", "sat8", "usat8"};

static void test_boundaries(void) {
  static const int32_t pts[] = {0, 1, -1, 2, -2, 126, 127, 128, 129, -127, -128, -129, 254, 255, 256, 257, -255, -256,
                                32767, 32768, -32768, -32769, 65535, 65536, 0x7ffffffe, 0x7fffffff,
                                (int32_t)0x80000000, (int32_t)0x80000001};
  const int n = sizeof(pts) / sizeof(pts[0]);
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < n; i++)
      CHECK(hw_op(k, pts[i]) == ref_op(k, pts[i]), "%s(%d) = %d expected %d", nm[k], pts[i], hw_op(k, pts[i]), ref_op(k, pts[i]));
  // spot values written out by hand
  CHECK(relu_hw(-5) == 0 && relu_hw(5) == 5, "relu hand values");
  CHECK(sat8_hw(300) == 127 && sat8_hw(-300) == -128 && sat8_hw(-128) == -128 && sat8_hw(127) == 127, "sat8 hand values");
  CHECK(usat8_hw(300) == 255 && usat8_hw(-3) == 0 && usat8_hw(255) == 255 && usat8_hw(0) == 0, "usat8 hand values");
  CHECK(sadd_hw(0x7fffffff, 1) == 0x7fffffff, "sadd +overflow");
  CHECK(sadd_hw((int32_t)0x80000000, -1) == (int32_t)0x80000000, "sadd -overflow");
  CHECK(sadd_hw(0x7fffffff, (int32_t)0x80000000) == -1, "sadd max + min");
  CHECK(sadd_hw(100, -300) == -200, "sadd plain");
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++)
      CHECK(sadd_hw(pts[i], pts[j]) == sadd_ref(pts[i], pts[j]), "sadd(%d,%d) = %d expected %d", pts[i], pts[j], sadd_hw(pts[i], pts[j]), sadd_ref(pts[i], pts[j]));
  printf("  boundary values done\n");
}

static void test_random(void) {
  int n = 0;
  for (int i = 0; i < 3000; i++) {
    int32_t a = (int32_t)rnd(), b = (int32_t)rnd();
    if (i & 1) a >>= (rnd() % 32);                      // many small values near the 8 bit limits
    if (i & 2) b = -a + ((int32_t)(rnd() % 5) - 2);     // sums close to zero
    for (int k = 0; k < 3; k++) { CHECK(hw_op(k, a) == ref_op(k, a), "%s(%d)", nm[k], a); n++; }
    CHECK(sadd_hw(a, b) == sadd_ref(a, b), "sadd(%d,%d)", a, b); n++;
  }
  printf("  %d random operations done\n", n);
}

static void test_registers(void) {
  int combos = 0;
  static const int32_t vals[4] = {300, -300, 100, (int32_t)0x7ffffff0};
  for (int rd = 0; rd < 32; rd++)
    for (int rs1 = 0; rs1 < 32; rs1++) {
      int32_t v1 = rs1 ? vals[(rd + rs1) & 3] : 0;
      uint32_t pc;
      for (int f3 = 2; f3 <= 4; f3++) {
        uint32_t got = jit_exec2(enc_r(0x2b, f3, 0, rd, rs1, 0), rd, rs1, v1, 0, 0, 0xdeadbeef, &pc);
        int32_t e = rd == 0 ? 0 : ref_op(f3 - 2, v1);
        CHECK(got == (uint32_t)e, "%s x%d,x%d: got %08x expected %08x", nm[f3 - 2], rd, rs1, got, e);
        combos++;
      }
      for (int rs2 = 0; rs2 < 32; rs2 += 1) {
#ifndef FULL_SWEEP
        if (!(rs2 == ((rd + 1) & 31) || rd == 11 || rs1 == 10)) continue;
#endif
        int32_t v2 = rs2 ? (rs2 == rs1 ? v1 : vals[(rd + 2 * rs2 + 1) & 3]) : 0;
        uint32_t got = jit_exec2(enc_r(0x2b, 5, 0, rd, rs1, rs2), rd, rs1, v1, rs2, v2, 0xdeadbeef, &pc);
        int32_t e = rd == 0 ? 0 : sadd_ref(v1, v2);
        CHECK(got == (uint32_t)e, "sadd x%d,x%d,x%d: got %08x expected %08x", rd, rs1, rs2, got, e);
        combos++;
      }
    }
  int32_t v = 300; __asm__ volatile(".insn r 0x2b, 3, 0, %0, %0, x0" : "+r"(v)); CHECK(v == 127, "sat8 rd=rs1");
  v = 0x7fffffff; __asm__ volatile(".insn r 0x2b, 5, 0, %0, %0, %0" : "+r"(v)); CHECK(v == 0x7fffffff, "sadd rd=rs1=rs2");
  int32_t k = 12345; __asm__ volatile(".insn r 0x2b, 3, 0, x0, %0, x0" :: "r"(k)); CHECK(k == 12345, "rd=x0");
  printf("  %d register combinations done\n", combos);
}

static void test_illegal(void) {
  uint32_t count = 0;
  for (int f7 = 0; f7 < 128; f7++)
    for (int f3 = 0; f3 < 8; f3++) {
      if (f7 == 0 && f3 >= 2 && f3 <= 5) continue;              // legal when rs2 is right (below)
      if (f7 == 0 && f3 < 2) continue;                           // dot4 encodings are legal in the combined core
#ifdef FULL_SWEEP
      for (int rs2 = 0; rs2 < 32; rs2++) { run_illegal(enc_r(0x2b, f3, f7, 11, 10, rs2), "custom-1"); count++; }
#else
      run_illegal(enc_r(0x2b, f3, f7, 11, 10, (f7 + f3) & 31), "custom-1"); count++;
#endif
    }
  // unary operations require rs2 == 0
  for (int f3 = 2; f3 <= 4; f3++)
    for (int rs2 = 1; rs2 < 32; rs2++) {
#ifndef FULL_SWEEP
      if (rs2 != 1 && rs2 != 2 && rs2 != 16 && rs2 != 31) continue;
#endif
      run_illegal(enc_r(0x2b, f3, 0, 11, 10, rs2), "unary rs2!=0"); count++;
    }
  static const uint32_t other[] = {0x0b, 0x5b, 0x7b};
  for (unsigned i = 0; i < 3; i++)
    for (int f3 = 2; f3 <= 5; f3++) { run_illegal(enc_r(other[i], f3, 0, 11, 10, 0), "custom-n"); count++; }
  printf("  %u illegal encodings trap correctly\n", count);
}

static volatile int32_t mem_cell;
static void test_hazards(void) {
  for (int i = 0; i < 40; i++) {
    int32_t a = (int32_t)rnd() >> (rnd() % 28), b = (int32_t)rnd() >> (rnd() % 28), r, d = (int32_t)(rnd() % 1000) + 1;
    __asm__ volatile(".insn r 0x2b, 3, 0, %0, %1, x0\n\taddi %0, %0, 1" : "=&r"(r) : "r"(a));
    CHECK(r == sat8_ref(a) + 1, "sat8;addi");
    __asm__ volatile(".insn r 0x2b, 2, 0, %0, %1, x0\n\t.insn r 0x2b, 3, 0, %0, %0, x0\n\t.insn r 0x2b, 4, 0, %0, %0, x0" : "=&r"(r) : "r"(a));
    CHECK(r == usat8_ref(sat8_ref(relu_ref(a))), "relu;sat8;usat8 chain");
    mem_cell = a;
    __asm__ volatile("lw %0, 0(%1)\n\t.insn r 0x2b, 5, 0, %0, %0, %2" : "=&r"(r) : "r"(&mem_cell), "r"(b) : "memory");
    CHECK(r == sadd_ref(a, b), "lw;sadd");
    __asm__ volatile(".insn r 0x2b, 5, 0, %0, %2, %3\n\tsw %0, 0(%1)" : "=&r"(r) : "r"(&mem_cell), "r"(a), "r"(b) : "memory");
    CHECK(mem_cell == sadd_ref(a, b), "sadd;sw");
    __asm__ volatile("div %0, %1, %2\n\t.insn r 0x2b, 3, 0, %0, %0, x0" : "=&r"(r) : "r"(a), "r"(d));
    CHECK(r == sat8_ref(a / d), "div;sat8");
    __asm__ volatile("mul %0, %1, %2\n\t.insn r 0x2b, 2, 0, %0, %0, x0" : "=&r"(r) : "r"(a), "r"(d));
    CHECK(r == relu_ref(a * d), "mul;relu");
    __asm__ volatile(".insn r 0x2b, 4, 0, %0, %1, x0\n\tmul %0, %0, %2" : "=&r"(r) : "r"(a), "r"(d));
    CHECK(r == usat8_ref(a) * d, "usat8;mul");
    int taken;
    __asm__ volatile(".insn r 0x2b, 3, 0, %0, %2, x0\n\taddi %0, %0, -127\n\tbgtz %0, 1f\n\tli %1, 0\n\tj 2f\n1:\tli %1, 1\n2:" : "=&r"(r), "=&r"(taken) : "r"(a));
    CHECK(taken == (sat8_ref(a) - 127 > 0), "sat8;branch");
  }
  printf("  hazard tests done\n");
}

#define N 512
static int32_t acc[N], outv[N];
__attribute__((noinline)) static void requant_sw(const int32_t *in, int32_t *out, int n) {
  for (int i = 0; i < n; i++) { int32_t v = in[i]; if (v < 0) v = 0; if (v > 255) v = 255; out[i] = v; }       // relu + clamp to uint8
}
__attribute__((noinline)) static void requant_hw(const int32_t *in, int32_t *out, int n) {
  for (int i = 0; i < n; i++) out[i] = usat8_hw(in[i]);
}
__attribute__((noinline)) static int32_t sum_sw(const int32_t *in, int n) {
  int32_t s = 0; for (int i = 0; i < n; i++) s = sadd_ref(s, in[i]); return s;
}
__attribute__((noinline)) static int32_t sum_hw(const int32_t *in, int n) {
  int32_t s = 0; for (int i = 0; i < n; i++) s = sadd_hw(s, in[i]); return s;
}

static void test_perf(void) {
  for (int i = 0; i < N; i++) acc[i] = (int32_t)(rnd() >> (rnd() % 20)) * ((i & 1) ? 1 : -1);
  uint32_t c0, c1, b0, b1;
  b0 = cycles(); b1 = cycles();
  uint32_t y = 77;
  c0 = cycles();
  __asm__ volatile(".rept 64\n\t.insn r 0x2b, 3, 0, %0, %0, x0\n\t.endr" : "+r"(y));
  c1 = cycles();
  uint32_t l = (c1 - c0 - (b1 - b0)) * 100 / 64;
  printf("  sat8 latency (dependent chain): %u.%02u cycles per instruction\n", l / 100, l % 100);

  c0 = cycles(); requant_sw(acc, outv, N); c1 = cycles(); uint32_t sw = c1 - c0; uint32_t chk = 0; for (int i = 0; i < N; i++) chk += outv[i];
  c0 = cycles(); requant_hw(acc, outv, N); c1 = cycles(); uint32_t hw = c1 - c0; uint32_t chk2 = 0; for (int i = 0; i < N; i++) chk2 += outv[i];
  CHECK(chk == chk2, "requant kernels differ");
  printf("  PERF relu+clamp to uint8, %d values: plain C %u cycles (%u.%02u per value), usat8 %u cycles (%u.%02u per value), speed-up %u.%02ux\n",
         N, sw, sw / N, (sw * 100 / N) % 100, hw, hw / N, (hw * 100 / N) % 100, sw / hw, (sw * 100 / hw) % 100);
  c0 = cycles(); int32_t s1 = sum_sw(acc, N); c1 = cycles(); sw = c1 - c0;
  c0 = cycles(); int32_t s2 = sum_hw(acc, N); c1 = cycles(); hw = c1 - c0;
  CHECK(s1 == s2, "saturating sums differ");
  printf("  PERF saturating sum of %d values: plain C (64 bit compare) %u cycles (%u.%02u per add), sadd %u cycles (%u.%02u per add), speed-up %u.%02ux\n",
         N, sw, sw / N, (sw * 100 / N) % 100, hw, hw / N, (hw * 100 / N) % 100, sw / hw, (sw * 100 / hw) % 100);
}

int main(void) {
  printf("hw_satclamp: tests of relu / sat8 / usat8 / sadd\n");
  test_boundaries(); test_random(); test_registers(); test_illegal(); test_hazards(); test_perf();
  if (errors) { printf("hw_satclamp: FAILED (%u errors)\n", errors); return 1; }
  printf("hw_satclamp: PASSED\n");
  return 0;
}
