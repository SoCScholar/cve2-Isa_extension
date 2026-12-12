// Tests of the custom rsqrt instruction on the modified CVE2 core.
//   1. directed values + accuracy      2. bit-exact against the C model of the same algorithm
//   3. every rd x rs1 register combination from RAM   4. illegal encodings must trap
//   5. hazards     6. one / two Newton-Raphson steps on top of the estimate   7. performance
#include "soc.h"
#include "rsqrt.h"
#include "test_util.h"

// error limit 0.5 %  <=>  |x*y^2/2^32 - 2^32| <= 2^32 / 99
#define DEV_LIMIT ((1ull << 32) / 99)

static void check_one(uint32_t x) {
  uint32_t h = rsqrt_hw(x), s = rsqrt_sw(x);
  CHECK(h == s, "rsqrt(%u) hw %08x model %08x", x, h, s);
  if (x) CHECK(rsqrt_dev(x, h) <= DEV_LIMIT, "rsqrt(%u) = %u too inaccurate", x, h);
}

static void test_directed(void) {
  CHECK(rsqrt_hw(0) == 0xffffffffu, "rsqrt(0)");
  CHECK(rsqrt_hw(1) == 0xff000000u, "rsqrt(1) = %08x", rsqrt_hw(1));          // ~2^32 (1020 << 22)
  CHECK(rsqrt_hw(4) == 0x7f800000u, "rsqrt(4) = %08x", rsqrt_hw(4));          // ~2^31
  CHECK(rsqrt_hw(16) == 0x3fc00000u, "rsqrt(16)");
  CHECK(rsqrt_hw(0x40000000u) == 0x0001fe00u, "rsqrt(2^30) = %08x", rsqrt_hw(0x40000000u));
  static const uint32_t pts[] = {1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 100, 255, 256, 1000, 4095, 4096, 65535, 65536, 65537,
                                 1000000, 0x7fffffff, 0x80000000u, 0xfffffffeu, 0xffffffffu};
  for (unsigned i = 0; i < sizeof(pts) / sizeof(pts[0]); i++) check_one(pts[i]);
  for (int n = 0; n < 32; n++) { check_one(1u << n); check_one((1u << n) - 1); check_one((1u << n) + 1); check_one((1u << n) | ((1u << n) >> 1)); }
  printf("  directed values done\n");
}

static void test_cells(void) {
  // the function is monotone inside a cell, so the first and last value of every cell cover it
  int n = 0;
  for (int e = 0; e < 32; e++)
    for (int f = 0; f < 64; f++) {
      uint32_t lo = (1u << e) + (uint32_t)(((uint64_t)(1u << e) * f) >> 6);
      uint32_t hi = (1u << e) + (uint32_t)(((uint64_t)(1u << e) * (f + 1)) >> 6) - 1;
      if (e < 6) { lo = (1u << e); hi = lo; }                        // small octaves have fewer than 64 values
      check_one(lo); check_one(hi); n += 2;
    }
  printf("  %d cell boundaries done\n", n);
}

static void test_random(void) {
  int n = 0;
  for (int i = 0; i < 4000; i++) { check_one(rnd() >> (rnd() % 32)); n++; }
  printf("  %d random operations done\n", n);
}

static void test_registers(void) {
  int combos = 0;
  static const uint32_t vals[4] = {1, 123456789, 0xffffffffu, 1000};
  for (int rd = 0; rd < 32; rd++)
    for (int rs1 = 0; rs1 < 32; rs1++) {
      uint32_t v1 = rs1 ? vals[(rd + rs1) & 3] : 0, pc;
      uint32_t got = jit_exec2(enc_r(0x0b, 1, 0, rd, rs1, 0), rd, rs1, v1, 0, 0, 0xdeadbeef, &pc);
      uint32_t e = rd == 0 ? 0 : rsqrt_sw(v1);
      CHECK(got == e, "rsqrt x%d,x%d: got %08x expected %08x", rd, rs1, got, e);
      combos++;
    }
  uint32_t v = 1000; __asm__ volatile(".insn r 0x0b, 1, 0, %0, %0, x0" : "+r"(v)); CHECK(v == rsqrt_sw(1000), "rd = rs1");
  uint32_t k = 777; __asm__ volatile(".insn r 0x0b, 1, 0, x0, %0, x0" :: "r"(k)); CHECK(k == 777, "rd = x0");
  printf("  %d register combinations done\n", combos);
}

static void test_illegal(void) {
  uint32_t count = 0;
  for (int f7 = 0; f7 < 128; f7++)
    for (int f3 = 0; f3 < 8; f3++) {
      if (f7 == 0 && f3 <= 1) continue;   // f3 = 1 rsqrt, f3 = 0 isqrt are legal here
#ifdef FULL_SWEEP
      for (int rs2 = 0; rs2 < 32; rs2++) { run_illegal(enc_r(0x0b, f3, f7, 11, 10, rs2), "custom-0"); count++; }
#else
      run_illegal(enc_r(0x0b, f3, f7, 11, 10, (f7 + f3) & 31), "custom-0"); count++;
#endif
    }
  for (int rs2 = 1; rs2 < 32; rs2++) {                                  // legal opcode, but rs2 must be 0
#ifndef FULL_SWEEP
    if (rs2 != 1 && rs2 != 2 && rs2 != 16 && rs2 != 31) continue;
#endif
    run_illegal(enc_r(0x0b, 1, 0, 11, 10, rs2), "rsqrt rs2!=0"); count++;
  }
  static const uint32_t other[] = {0x2b, 0x5b, 0x7b};
  for (unsigned i = 1; i < 3; i++) { run_illegal(enc_r(other[i], 1, 0, 11, 10, 0), "custom-n"); count++; }   // 0x2b f3=1 is dot4u here
  printf("  %u illegal encodings trap correctly\n", count);
}

static volatile uint32_t mem_cell;
static void test_hazards(void) {
  for (int i = 0; i < 40; i++) {
    uint32_t a = rnd() >> (rnd() % 32), r, d = (rnd() & 0xff) | 1, e = rsqrt_sw(a);
    __asm__ volatile(".insn r 0x0b, 1, 0, %0, %1, x0\n\taddi %0, %0, 5" : "=&r"(r) : "r"(a));
    CHECK(r == e + 5, "rsqrt;addi");
    __asm__ volatile(".insn r 0x0b, 1, 0, %0, %1, x0\n\tsrli %0, %0, 3\n\t.insn r 0x0b, 1, 0, %0, %0, x0" : "=&r"(r) : "r"(a));
    CHECK(r == rsqrt_sw(e >> 3), "rsqrt;srli;rsqrt");
    mem_cell = a;
    __asm__ volatile("lw %0, 0(%1)\n\t.insn r 0x0b, 1, 0, %0, %0, x0" : "=&r"(r) : "r"(&mem_cell) : "memory");
    CHECK(r == e, "lw;rsqrt");
    mem_cell = 0;
    __asm__ volatile(".insn r 0x0b, 1, 0, %0, %2, x0\n\tsw %0, 0(%1)" : "=&r"(r) : "r"(&mem_cell), "r"(a) : "memory");
    CHECK(mem_cell == e, "rsqrt;sw");
    __asm__ volatile("divu %0, %1, %2\n\t.insn r 0x0b, 1, 0, %0, %0, x0" : "=&r"(r) : "r"(a), "r"(d));
    CHECK(r == rsqrt_sw(a / d), "divu;rsqrt");
    __asm__ volatile("mul %0, %1, %2\n\t.insn r 0x0b, 1, 0, %0, %0, x0" : "=&r"(r) : "r"(a), "r"(d));
    CHECK(r == rsqrt_sw(a * d), "mul;rsqrt");
    __asm__ volatile(".insn r 0x0b, 1, 0, %0, %1, x0\n\tmul %0, %0, %2" : "=&r"(r) : "r"(a), "r"(d));
    CHECK(r == e * d, "rsqrt;mul");
  }
  printf("  hazard tests done\n");
}

static void test_newton(void) {
  // one and two Newton-Raphson steps on top of the hardware estimate
  uint64_t w1 = 0, w2 = 0; uint32_t nsamp = 0;
  for (int i = 0; i < 400; i++) {
    uint32_t x = (rnd() >> (rnd() % 31)) | 1;
    uint32_t y0 = rsqrt_hw(x), y1 = rsqrt_nr(x, y0), y2 = rsqrt_nr(x, y1);
    uint64_t d0 = rsqrt_dev(x, y0), d1 = rsqrt_dev(x, y1), d2 = rsqrt_dev(x, y2);
    if (d1 > w1) w1 = d1;
    if (d2 > w2) w2 = d2;
    CHECK(d1 <= (1ull << 32) / 8000, "NR1 x=%u dev %u", x, (uint32_t)d1);
    CHECK(d1 <= d0 || d0 < 100, "NR1 did not improve x=%u", x);
    nsamp++;
  }
  printf("  Newton-Raphson on %u values: worst deviation after 1 step 2^32/%u, after 2 steps 2^32/%u (estimate alone: 2^32/99 allowed)\n",
         nsamp, (uint32_t)((1ull << 32) / (w1 ? w1 : 1)), (uint32_t)((1ull << 32) / (w2 ? w2 : 1)));
}

#define N 256
static uint32_t xs[N];
__attribute__((noinline)) static uint32_t k_sw(void) { uint32_t s = 0; for (int i = 0; i < N; i++) s += rsqrt_sw(xs[i]); return s; }
__attribute__((noinline)) static uint32_t k_hw(void) { uint32_t s = 0; for (int i = 0; i < N; i++) s += rsqrt_hw(xs[i]); return s; }
__attribute__((noinline)) static uint32_t k_sw_nr(void) { uint32_t s = 0; for (int i = 0; i < N; i++) s += rsqrt_nr(xs[i] | 1, rsqrt_sw(xs[i] | 1)); return s; }
__attribute__((noinline)) static uint32_t k_hw_nr(void) { uint32_t s = 0; for (int i = 0; i < N; i++) s += rsqrt_nr(xs[i] | 1, rsqrt_hw(xs[i] | 1)); return s; }

static void test_perf(void) {
  for (int i = 0; i < N; i++) xs[i] = rnd() >> (rnd() % 32);
  uint32_t b0 = cycles(), b1 = cycles(), c0, c1, y = 1000;
  c0 = cycles();
  __asm__ volatile(".rept 64\n\t.insn r 0x0b, 1, 0, %0, %0, x0\n\t.endr" : "+r"(y));
  c1 = cycles();
  uint32_t l = (c1 - c0 - (b1 - b0)) * 100 / 64;
  printf("  rsqrt latency (dependent chain): %u.%02u cycles per instruction\n", l / 100, l % 100);
  c0 = cycles(); uint32_t a = k_sw(); c1 = cycles(); uint32_t sw = c1 - c0;
  c0 = cycles(); uint32_t b = k_hw(); c1 = cycles(); uint32_t hw = c1 - c0;
  CHECK(a == b, "kernel sums differ");
  printf("  PERF rsqrt of %d values (loop included): software model %u cycles (%u per value), instruction %u cycles (%u per value), speed-up %u.%02ux\n",
         N, sw, sw / N, hw, hw / N, sw / hw, (sw * 100 / hw) % 100);
  c0 = cycles(); a = k_sw_nr(); c1 = cycles(); sw = c1 - c0;
  c0 = cycles(); b = k_hw_nr(); c1 = cycles(); hw = c1 - c0;
  CHECK(a == b, "NR kernel sums differ");
  printf("  PERF same with one Newton-Raphson step: software %u cycles (%u per value), instruction %u cycles (%u per value), speed-up %u.%02ux\n",
         sw, sw / N, hw, hw / N, sw / hw, (sw * 100 / hw) % 100);
}

int main(void) {
  printf("hw_rsqrt: tests of the custom rsqrt instruction\n");
  test_directed(); test_cells(); test_random(); test_registers(); test_illegal(); test_hazards(); test_newton(); test_perf();
  if (errors) { printf("hw_rsqrt: FAILED (%u errors)\n", errors); return 1; }
  printf("hw_rsqrt: PASSED\n");
  return 0;
}
