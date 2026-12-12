// Tests of the custom dot4 / dot4u instructions on the modified CVE2 core.
//   1. directed values            2. random operands vs the C model
//   3. every rd x rs1 x rs2 register combination (run from RAM; reduced set unless FULL_SWEEP)
//   4. illegal encodings in custom-1 and other custom opcodes must trap and must not write rd
//   5. hazards: operand from load / mul / div, result used by the next instruction, store, chains
//   6. performance: instruction latency and an int8 dot-product kernel against plain C
#include "soc.h"
#include "dot4.h"
#include "test_util.h"

static void test_directed(void) {
  static const struct { uint32_t a, b; int32_t s, u; } t[] = {
    {0x00000000, 0x00000000, 0, 0},
    {0x01010101, 0x01010101, 4, 4},
    {0x02030405, 0x01010101, 14, 14},
    {0xffffffff, 0x01010101, -4, 1020},          // int8(-1)*1 *4  vs uint8(255)*1 *4
    {0x80808080, 0x80808080, 65536, -65536},     // (-128)(-128)*4 vs 128*(-128)*4  (0x80 as uint8 = 128)
    {0xffffffff, 0x80808080, 512, -130560},      // (-1)(-128)*4 vs 255*(-128)*4 (most negative result)
    {0x7f7f7f7f, 0x7f7f7f7f, 64516, 64516},
    {0x80808080, 0x7f7f7f7f, -65024, 65024},
    {0xff00ff00, 0x0100ff01, 0, 0},
  };
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
    CHECK(dot4_ref(t[i].a, t[i].b) == t[i].s, "table error (ref) dot4 %u", i);
    CHECK(dot4u_ref(t[i].a, t[i].b) == t[i].u, "table error (ref) dot4u %u", i);
    int32_t s = dot4_hw(t[i].a, t[i].b), u = dot4u_hw(t[i].a, t[i].b);
    CHECK(s == t[i].s, "dot4(%08x,%08x) = %d expected %d", t[i].a, t[i].b, s, t[i].s);
    CHECK(u == t[i].u, "dot4u(%08x,%08x) = %d expected %d", t[i].a, t[i].b, u, t[i].u);
  }
  printf("  directed values done\n");
}

static void test_random(void) {
  int n = 0;
  for (int i = 0; i < 1500; i++) {
    uint32_t a = rnd(), b = rnd();
    CHECK(dot4_hw(a, b) == dot4_ref(a, b), "dot4 rnd %08x %08x", a, b);
    CHECK(dot4u_hw(a, b) == dot4u_ref(a, b), "dot4u rnd %08x %08x", a, b);
    n += 2;
  }
  // every byte pair in lane 0, other lanes carrying random data
  for (int x = 0; x < 256; x++)
    for (int w = 0; w < 256; w += 17) {
      uint32_t a = (rnd() & ~0xffu) | x, b = (rnd() & ~0xffu) | w;
      CHECK(dot4_hw(a, b) == dot4_ref(a, b), "dot4 lane0 %08x %08x", a, b);
      CHECK(dot4u_hw(a, b) == dot4u_ref(a, b), "dot4u lane0 %08x %08x", a, b);
      n += 2;
    }
  printf("  %d random operations done\n", n);
}

static void test_registers(void) {
  static const uint32_t va[4] = {0x01020304, 0xfffefdfc, 0x80ff7f01, 0x55aa33cc};
  static const uint32_t vb[4] = {0x7f80ff01, 0x0a0b0c0d, 0xf0f1f2f3, 0x99887766};
  int combos = 0;
  for (int rd = 0; rd < 32; rd++)
    for (int rs1 = 0; rs1 < 32; rs1++)
      for (int rs2 = 0; rs2 < 32; rs2++) {
#ifndef FULL_SWEEP
        // reduced set (keeps the instruction trace small): rd x rs1 with rs2 = rd+1, rs1 x rs2 with
        // rd = 11, rd x rs2 with rs1 = 10
        if (!(rs2 == ((rd + 1) & 31) || rd == 11 || rs1 == 10)) continue;
#endif
        uint32_t v1 = (rs1 == 0) ? 0 : va[(rd + rs1) & 3];
        uint32_t v2 = (rs2 == 0) ? 0 : (rs2 == rs1 ? v1 : vb[(rd + 2 * rs2) & 3]);
        uint32_t x1 = v1, x2 = (rs2 == rs1) ? v1 : v2;
        uint32_t pc;
        uint32_t got = jit_exec2(enc_r(0x2b, 0, 0, rd, rs1, rs2), rd, rs1, v1, rs2, v2, 0xdeadbeef, &pc);
        uint32_t exp = (rd == 0) ? 0 : (uint32_t)dot4_ref(x1, x2);
        CHECK(got == exp, "dot4 x%d,x%d,x%d: got %08x expected %08x", rd, rs1, rs2, got, exp);
        got = jit_exec2(enc_r(0x2b, 1, 0, rd, rs1, rs2), rd, rs1, v1, rs2, v2, 0xdeadbeef, &pc);
        exp = (rd == 0) ? 0 : (uint32_t)dot4u_ref(x1, x2);
        CHECK(got == exp, "dot4u x%d,x%d,x%d: got %08x expected %08x", rd, rs1, rs2, got, exp);
        combos += 2;
      }
  // compiler-assigned registers: rd = rs1, rd = rs2, rs1 = rs2, rd = x0
  uint32_t a = 0x01020304, b = 0xff01fe02, e = (uint32_t)dot4_ref(a, b), v;
  v = a; __asm__ volatile(".insn r 0x2b, 0, 0, %0, %0, %1" : "+r"(v) : "r"(b));
  CHECK(v == e, "rd = rs1");
  v = b; __asm__ volatile(".insn r 0x2b, 0, 0, %0, %1, %0" : "+r"(v) : "r"(a));
  CHECK(v == e, "rd = rs2");
  v = a; __asm__ volatile(".insn r 0x2b, 0, 0, %0, %0, %0" : "+r"(v));
  CHECK(v == (uint32_t)dot4_ref(a, a), "rd = rs1 = rs2");
  uint32_t keep = 12345;
  __asm__ volatile(".insn r 0x2b, 0, 0, x0, %0, %0" :: "r"(keep));
  CHECK(keep == 12345, "rd = x0 changed a source");
  printf("  %d rd/rs1/rs2 combinations done\n", combos);
}

static void test_illegal(void) {
  uint32_t count = 0;
  for (int f7 = 0; f7 < 128; f7++)
    for (int f3 = 0; f3 < 8; f3++) {
      if (f7 == 0 && f3 < 2) continue;                       // the two legal encodings
      if (f7 == 0 && f3 >= 2 && f3 <= 5) continue;           // satclamp encodings are legal in the combined core
#ifdef FULL_SWEEP
      for (int rs2 = 0; rs2 < 32; rs2++) { run_illegal(enc_r(0x2b, f3, f7, 11, 10, rs2), "custom-1"); count++; }
#else
      run_illegal(enc_r(0x2b, f3, f7, 11, 10, (f7 + f3) & 31), "custom-1"); count++;
#endif
    }
  // the same field pattern in the other custom opcodes (custom-0, custom-2, custom-3) is illegal too
  static const uint32_t other[] = {0x0b, 0x5b, 0x7b};
  for (unsigned i = 0; i < 3; i++)
    for (int f3 = 0; f3 < 2; f3++) { run_illegal(enc_r(other[i], f3, 0, 11, 10, 12), "custom-n"); count++; }
  printf("  %u illegal encodings trap correctly\n", count);
}

static volatile uint32_t mem_cell;

static void test_hazards(void) {
  uint32_t a, b, r;
  for (int i = 0; i < 50; i++) {
    a = rnd(); b = rnd();
    int32_t e = dot4_ref(a, b);
    // result consumed by the very next instruction
    __asm__ volatile(".insn r 0x2b, 0, 0, %0, %1, %2\n\taddi %0, %0, 7" : "=&r"(r) : "r"(a), "r"(b));
    CHECK((int32_t)r == e + 7, "dot4;addi");
    __asm__ volatile(".insn r 0x2b, 0, 0, %0, %1, %2\n\tslli %0, %0, 3" : "=&r"(r) : "r"(a), "r"(b));
    CHECK((int32_t)r == e * 8, "dot4;slli");
    // chained: result feeds the next dot4 as operand
    __asm__ volatile(".insn r 0x2b, 0, 0, %0, %1, %2\n\t.insn r 0x2b, 1, 0, %0, %0, %2" : "=&r"(r) : "r"(a), "r"(b));
    CHECK((int32_t)r == dot4u_ref((uint32_t)e, b), "dot4;dot4u chain");
    // load -> dot4 and dot4 -> store -> load
    mem_cell = a;
    __asm__ volatile("lw %0, 0(%1)\n\t.insn r 0x2b, 0, 0, %0, %0, %2" : "=&r"(r) : "r"(&mem_cell), "r"(b) : "memory");
    CHECK((int32_t)r == e, "lw;dot4");
    mem_cell = 0;
    __asm__ volatile(".insn r 0x2b, 0, 0, %0, %2, %3\n\tsw %0, 0(%1)" : "=&r"(r) : "r"(&mem_cell), "r"(a), "r"(b) : "memory");
    CHECK((int32_t)mem_cell == e, "dot4;sw");
    // neighbouring multi-cycle instructions: operand from mul / divu, result into mul
    uint32_t d = (rnd() & 0xffff) | 1;
    __asm__ volatile("divu %0, %1, %3\n\t.insn r 0x2b, 0, 0, %0, %0, %2" : "=&r"(r) : "r"(a), "r"(b), "r"(d));
    CHECK((int32_t)r == dot4_ref(a / d, b), "divu;dot4");
    __asm__ volatile("mul %0, %1, %3\n\t.insn r 0x2b, 0, 0, %0, %0, %2" : "=&r"(r) : "r"(a), "r"(b), "r"(d));
    CHECK((int32_t)r == dot4_ref(a * d, b), "mul;dot4");
    __asm__ volatile(".insn r 0x2b, 0, 0, %0, %1, %2\n\tmul %0, %0, %3" : "=&r"(r) : "r"(a), "r"(b), "r"(d));
    CHECK((int32_t)r == e * (int32_t)d, "dot4;mul");
    // branch on the result
    int taken = 0;
    __asm__ volatile(".insn r 0x2b, 0, 0, %0, %2, %3\n\tbltz %0, 1f\n\tli %1, 0\n\tj 2f\n1:\tli %1, 1\n2:" : "=&r"(r), "=&r"(taken) : "r"(a), "r"(b));
    CHECK(taken == (e < 0), "dot4;bltz");
  }
  printf("  hazard tests done\n");
}

#define N 256
static int8_t va8[N] __attribute__((aligned(4)));
static int8_t vb8[N] __attribute__((aligned(4)));

__attribute__((noinline)) static int32_t dot_sw(const int8_t *a, const int8_t *b, int n) {
  int32_t s = 0;
  for (int i = 0; i < n; i++) s += a[i] * b[i];
  return s;
}
__attribute__((noinline)) static int32_t dot_hw(const int8_t *a, const int8_t *b, int n) {
  int32_t s = 0;
  const uint32_t *pa = (const uint32_t *)a, *pb = (const uint32_t *)b;
  for (int i = 0; i < n / 4; i++) s += dot4_hw(pa[i], pb[i]);
  return s;
}
__attribute__((noinline)) static int32_t dotu_sw(const uint8_t *a, const int8_t *b, int n) {
  int32_t s = 0;
  for (int i = 0; i < n; i++) s += a[i] * b[i];
  return s;
}
__attribute__((noinline)) static int32_t dotu_hw(const uint8_t *a, const int8_t *b, int n) {
  int32_t s = 0;
  const uint32_t *pa = (const uint32_t *)a, *pb = (const uint32_t *)b;
  for (int i = 0; i < n / 4; i++) s += dot4u_hw(pa[i], pb[i]);
  return s;
}

static void test_perf(void) {
  for (int i = 0; i < N; i++) { va8[i] = (int8_t)rnd(); vb8[i] = (int8_t)rnd(); }

  // latency of one instruction: 64 dependent dot4 in a row, minus the counter-read cost
  uint32_t c0, c1, base0, base1, y = 0x01020304, b = 0x01010101;
  base0 = cycles(); base1 = cycles();
  c0 = cycles();
  __asm__ volatile(".rept 64\n\t.insn r 0x2b, 0, 0, %0, %0, %1\n\t.endr" : "+r"(y) : "r"(b));
  c1 = cycles();
  uint32_t lat100 = (c1 - c0 - (base1 - base0)) * 100 / 64;
  printf("  dot4 latency (dependent chain): %u.%02u cycles per instruction\n", lat100 / 100, lat100 % 100);

  c0 = cycles(); int32_t s1 = dot_sw(va8, vb8, N); c1 = cycles(); uint32_t sw = c1 - c0;
  c0 = cycles(); int32_t s2 = dot_hw(va8, vb8, N); c1 = cycles(); uint32_t hw = c1 - c0;
  CHECK(s1 == s2, "kernel results differ %d %d", s1, s2);
  c0 = cycles(); int32_t s3 = dotu_sw((const uint8_t *)va8, vb8, N); c1 = cycles(); uint32_t swu = c1 - c0;
  c0 = cycles(); int32_t s4 = dotu_hw((const uint8_t *)va8, vb8, N); c1 = cycles(); uint32_t hwu = c1 - c0;
  CHECK(s3 == s4, "unsigned kernel results differ %d %d", s3, s4);
  printf("  PERF int8 dot product of %d elements, plain C (-O2) vs dot4:\n", N);
  printf("  PERF   signed:   sw %u cycles (%u.%02u per MAC), hw %u cycles (%u.%02u per MAC), speed-up %u.%02ux\n",
         sw, sw / N, (sw * 100 / N) % 100, hw, hw / N, (hw * 100 / N) % 100, sw / hw, (sw * 100 / hw) % 100);
  printf("  PERF   unsigned: sw %u cycles, hw %u cycles, speed-up %u.%02ux\n", swu, hwu, swu / hwu, (swu * 100 / hwu) % 100);
}

int main(void) {
  printf("hw_dot4: tests of the custom dot4 / dot4u instructions\n");
  test_directed();
  test_random();
  test_registers();
  test_illegal();
  test_hazards();
  test_perf();
  if (errors) { printf("hw_dot4: FAILED (%u errors)\n", errors); return 1; }
  printf("hw_dot4: PASSED\n");
  return 0;
}
