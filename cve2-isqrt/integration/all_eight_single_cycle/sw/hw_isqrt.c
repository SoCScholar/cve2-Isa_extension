// Tests of the custom isqrt instruction on the modified CVE2 core, and speed-up measurement.
//
//   1. directed values and exact boundaries (k^2-1, k^2, k^2+k, k^2+2k)
//   2. random operands of all magnitudes against the C reference model
//   3. every rd x rs1 register combination (incl. rd = rs1, rd = x0, rs1 = x0), run from RAM
//   4. illegal encodings in custom-0 (other funct3 / funct7 / rs2) and other custom opcodes
//      must raise an illegal-instruction exception and must not write rd
//   5. hazards / forwarding / neighbouring multi-cycle instructions (mul, div, load, store, branch)
//   6. performance: latency of the instruction and speed-up over the software version
//
// -DFULL_SWEEP makes (2) and (4) exhaustive over all k / all 32767 illegal encodings (slow;
// use with the tracer disabled, see "make full").
#include "soc.h"
#include "isqrt.h"

extern volatile uint32_t trap_count, last_mcause, last_mepc, last_mtval;
extern volatile int expect_illegal;
extern uint32_t jit_run(uint32_t *buf);
extern char jit_return[];

static uint32_t errors;
static uint32_t rng = 0x2545F491;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

#define CHECK(cond, ...) do { if (!(cond)) { errors++; if (errors < 20) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } } while (0)

// ---------------------------------------------------------------------------------------------
// 1. directed and boundary tests
// ---------------------------------------------------------------------------------------------
static void test_directed(void) {
  static const struct { uint32_t x, r; } t[] = {
    {0, 0}, {1, 1}, {2, 1}, {3, 1}, {4, 2}, {8, 2}, {9, 3}, {15, 3}, {16, 4}, {17, 4},
    {99, 9}, {100, 10}, {255, 15}, {256, 16}, {65535, 255}, {65536, 256}, {1000000, 1000},
    {0x7fffffff, 46340}, {0x80000000u, 46340}, {0x80000001u, 46340},
    {0xfffe0000u, 65534}, {0xfffe0001u, 65535}, {0xffff0000u, 65535}, {0xffffffffu, 65535},
  };
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
    uint32_t r = isqrt_hw(t[i].x);
    CHECK(r == t[i].r, "isqrt(%u) = %u, expected %u", t[i].x, r, t[i].r);
  }
  printf("  directed values done\n");
}

static void check_k(uint32_t k) {
  uint32_t kk = k * k;
  CHECK(isqrt_hw(kk) == k,                    "isqrt(k^2) k=%u", k);
  if (k) CHECK(isqrt_hw(kk - 1) == k - 1,     "isqrt(k^2-1) k=%u", k);
  CHECK(isqrt_hw(kk + k) == k,                "isqrt(k^2+k) k=%u", k);
  CHECK(isqrt_hw(kk + 2 * k) == k,            "isqrt(k^2+2k) k=%u", k);   // (k+1)^2 - 1
}

static void test_boundaries(void) {
#ifdef FULL_SWEEP
  for (uint32_t k = 0; k < 65536; k++) check_k(k);
  printf("  boundaries: all 65536 k done\n");
#else
  for (uint32_t k = 0; k < 2048; k++) check_k(k);
  for (uint32_t k = 63488; k < 65536; k++) check_k(k);
  for (int i = 0; i < 2048; i++) check_k(rnd() & 0xffff);
  printf("  boundaries: 6144 values of k done\n");
#endif
}

// ---------------------------------------------------------------------------------------------
// 2. random operands
// ---------------------------------------------------------------------------------------------
static void test_random(void) {
  int n = 4000;
  for (int i = 0; i < n; i++) {
    uint32_t x = rnd() >> (rnd() & 31);       // all magnitudes, 0 .. 2^32-1
    uint32_t r = isqrt_hw(x);
    CHECK(r == isqrt_ref(x), "random isqrt(%u) = %u, expected %u", x, r, isqrt_ref(x));
  }
  printf("  %d random operands done\n", n);
}

// ---------------------------------------------------------------------------------------------
// 3./4. run arbitrary encodings from RAM
// ---------------------------------------------------------------------------------------------
static uint32_t jit_buf[16] __attribute__((aligned(16)));

static uint32_t enc_lui(int rd, uint32_t imm20)        { return (imm20 << 12) | (rd << 7) | 0x37; }
static uint32_t enc_addi(int rd, int rs1, int32_t imm) { return ((imm & 0xfff) << 20) | (rs1 << 15) | (rd << 7) | 0x13; }
static uint32_t enc_jal0(int32_t off) {
  uint32_t o = (uint32_t)off;
  return (((o >> 20) & 1) << 31) | (((o >> 1) & 0x3ff) << 21) | (((o >> 11) & 1) << 20) |
         (((o >> 12) & 0xff) << 12) | 0x6f;
}
static int emit_li(int n, int rd, uint32_t val) {
  if (rd == 0) { jit_buf[n++] = enc_addi(0, 0, 0); jit_buf[n++] = enc_addi(0, 0, 0); return n; }
  uint32_t hi = (val + 0x800) >> 12;
  int32_t lo = (int32_t)(val - (hi << 12));
  jit_buf[n++] = enc_lui(rd, hi & 0xfffff);
  jit_buf[n++] = enc_addi(rd, rd, lo);
  return n;
}
static uint32_t custom0(int rd, int rs1, int rs2, int f3, int f7) {
  return ((uint32_t)f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | 0x0b;
}

// buf: [li rs1,val] [li rd,sentinel] insn [addi a0,rd,0] [jal x0, jit_return]. Returns the value of rd
// after insn. *insn_pc receives the address of insn.
static uint32_t jit_exec(uint32_t insn, int rd, int rs1, uint32_t val, uint32_t sentinel,
                         uint32_t *insn_pc) {
  int n = 0;
  n = emit_li(n, rs1, val);
  if (rd != rs1) n = emit_li(n, rd, sentinel);
  *insn_pc = (uint32_t)&jit_buf[n];
  jit_buf[n++] = insn;
  jit_buf[n++] = enc_addi(10, rd, 0);
  jit_buf[n] = enc_jal0((int32_t)((uint32_t)jit_return - (uint32_t)&jit_buf[n]));
  return jit_run(jit_buf);
}

static void test_registers(void) {
  static const uint32_t vals[8] = {0, 1, 0x30000, 1000000, 0x7fffffff, 0x80000000u, 0xfffe0001u, 0xffffffffu};
  int combos = 0;
  for (int rd = 0; rd < 32; rd++) {
    for (int rs1 = 0; rs1 < 32; rs1++) {
      uint32_t val = (rs1 == 0) ? 0 : vals[(rd + 3 * rs1) & 7];
      uint32_t pc;
      uint32_t got = jit_exec(custom0(rd, rs1, 0, 0, 0), rd, rs1, val, 0xdeadbeef, &pc);
      uint32_t exp = (rd == 0) ? 0 : isqrt_ref(val);
      CHECK(got == exp, "isqrt x%d, x%d (val %u): got %u expected %u", rd, rs1, val, got, exp);
      combos++;
    }
  }
  // inline asm checks of rd = rs1 and rd = x0 with the compiler's registers
  uint32_t v = 1000000;
  __asm__ volatile(".insn r 0x0b, 0, 0, %0, %0, x0" : "+r"(v));
  CHECK(v == 1000, "rd = rs1: %u", v);
  uint32_t keep = 12345;
  __asm__ volatile(".insn r 0x0b, 0, 0, x0, %0, x0" :: "r"(keep));
  CHECK(keep == 12345, "rd = x0 changed rs1");
  printf("  all %d rd/rs1 combinations done\n", combos);
}

static void run_illegal(uint32_t insn, const char *what) {
  uint32_t pc, before = trap_count;
  expect_illegal = 1;
  uint32_t got = jit_exec(insn, 11, 10, 0x12345678, 0x0badf00d, &pc);   // rd = a1, rs1 = a0
  expect_illegal = 0;
  CHECK(trap_count == before + 1, "%s insn 0x%08x did not trap", what, insn);
  CHECK(last_mcause == 2, "%s insn 0x%08x mcause %u", what, insn, last_mcause);
  CHECK(last_mepc == pc, "%s insn 0x%08x mepc 0x%08x expected 0x%08x", what, insn, last_mepc, pc);
  CHECK(last_mtval == insn, "%s insn 0x%08x mtval 0x%08x", what, insn, last_mtval);
  CHECK(got == 0x0badf00d, "%s insn 0x%08x modified rd (%08x)", what, insn, got);
}

static void test_illegal(void) {
  uint32_t count = 0;
#ifdef FULL_SWEEP
  for (int f7 = 0; f7 < 128; f7++)
    for (int rs2 = 0; rs2 < 32; rs2++)
      for (int f3 = 0; f3 < 8; f3++) {
        if (f7 == 0 && rs2 == 0 && f3 <= 1) continue;   // f3 = 1 is rsqrt in the all-in-one core
        run_illegal(custom0(11, 10, rs2, f3, f7), "custom-0"); count++;
      }
#else
  for (int f3 = 2; f3 < 8; f3++) { run_illegal(custom0(11, 10, 0, f3, 0), "funct3"); count++; }
  for (int b = 0; b < 7; b++)    { run_illegal(custom0(11, 10, 0, 0, 1 << b), "funct7"); count++; }
  for (int b = 0; b < 5; b++)    { run_illegal(custom0(11, 10, 1 << b, 0, 0), "rs2"); count++; }
  for (int i = 0; i < 200; i++) {
    int f3 = rnd() & 7, rs2 = rnd() & 31, f7 = rnd() & 127;
    if (f7 == 0 && rs2 == 0 && f3 <= 1) continue;
    run_illegal(custom0(11, 10, rs2, f3, f7), "random"); count++;
  }
#endif
  // other custom opcodes with the isqrt field pattern are still illegal
  static const uint32_t other[] = {0x5b, 0x7b};   // 0x2b is dot4/satclamp in the all-in-one core
  for (unsigned i = 0; i < 2; i++) { run_illegal(custom0(11, 10, 0, 0, 0) - 0x0b + other[i], "custom-n"); count++; }
  printf("  %u illegal encodings trap correctly\n", count);
}

// ---------------------------------------------------------------------------------------------
// 5. hazards and neighbours
// ---------------------------------------------------------------------------------------------
static volatile uint32_t mem_cell;

static void test_hazards(void) {
  uint32_t x, r, a, b;

  // dependent chain 0xffffffff -> 65535 -> 255 -> 15
  x = 0xffffffffu;
  r = isqrt_hw(isqrt_hw(isqrt_hw(x)));
  CHECK(r == 15, "chain %u", r);

  // result consumed by the very next instruction
  for (int i = 0; i < 50; i++) {
    x = rnd();
    uint32_t e = isqrt_ref(x);
    __asm__ volatile(".insn r 0x0b, 0, 0, %0, %1, x0\n\taddi %0, %0, 7" : "=&r"(r) : "r"(x));
    CHECK(r == e + 7, "isqrt;addi");
    __asm__ volatile(".insn r 0x0b, 0, 0, %0, %1, x0\n\tslli %0, %0, 3" : "=&r"(r) : "r"(x));
    CHECK(r == e << 3, "isqrt;slli");
  }

  // load -> isqrt (operand comes straight from a load), isqrt -> store -> load
  for (int i = 0; i < 50; i++) {
    x = rnd();
    mem_cell = x;
    __asm__ volatile("lw %0, 0(%1)\n\t.insn r 0x0b, 0, 0, %0, %0, x0" : "=&r"(r) : "r"(&mem_cell) : "memory");
    CHECK(r == isqrt_ref(x), "lw;isqrt");
    mem_cell = 0;
    __asm__ volatile(".insn r 0x0b, 0, 0, %0, %2, x0\n\tsw %0, 0(%1)" : "=&r"(r) : "r"(&mem_cell), "r"(x) : "memory");
    CHECK(mem_cell == isqrt_ref(x), "isqrt;sw");
  }

  // neighbouring multi-cycle instructions: mul, div, rem around isqrt (operand from div/mul)
  for (int i = 0; i < 50; i++) {
    a = rnd() | 1; b = (rnd() & 0xffff) | 1;
    uint32_t q = a / b, m = a * b;
    __asm__ volatile("divu %0, %1, %2\n\t.insn r 0x0b, 0, 0, %0, %0, x0" : "=&r"(r) : "r"(a), "r"(b));
    CHECK(r == isqrt_ref(q), "divu;isqrt");
    __asm__ volatile("mul %0, %1, %2\n\t.insn r 0x0b, 0, 0, %0, %0, x0" : "=&r"(r) : "r"(a), "r"(b));
    CHECK(r == isqrt_ref(m), "mul;isqrt");
    __asm__ volatile(".insn r 0x0b, 0, 0, %0, %1, x0\n\tdivu %0, %2, %0" : "=&r"(r) : "r"(b), "r"(a));
    CHECK(r == a / isqrt_ref(b), "isqrt;divu (b=%u)", b);
    __asm__ volatile(".insn r 0x0b, 0, 0, %0, %1, x0\n\tmul %0, %0, %0" : "=&r"(r) : "r"(a));
    CHECK(r == isqrt_ref(a) * isqrt_ref(a), "isqrt;mul");
  }

  // isqrt as branch operand, branch taken and not taken, isqrt as first insn after a taken branch
  uint32_t acc = 0, exp = 0;
  for (int i = 0; i < 100; i++) {
    x = rnd() >> (rnd() & 31);
    r = isqrt_hw(x);
    if (r & 1) acc += r; else acc ^= r;
    uint32_t e = isqrt_ref(x);
    if (e & 1) exp += e; else exp ^= e;
  }
  CHECK(acc == exp, "branch dependent accumulation");

  // back-to-back independent isqrt instructions
  uint32_t r1, r2, r3, r4;
  __asm__ volatile(".insn r 0x0b, 0, 0, %0, %4, x0\n\t.insn r 0x0b, 0, 0, %1, %5, x0\n\t"
                   ".insn r 0x0b, 0, 0, %2, %6, x0\n\t.insn r 0x0b, 0, 0, %3, %7, x0"
                   : "=&r"(r1), "=&r"(r2), "=&r"(r3), "=&r"(r4)
                   : "r"(100u), "r"(101u), "r"(0xffffffffu), "r"(0u));
  CHECK(r1 == 10 && r2 == 10 && r3 == 65535 && r4 == 0, "back-to-back %u %u %u %u", r1, r2, r3, r4);

  // retired instruction count: one isqrt counts as exactly one instruction (compare with a nop)
  uint32_t n0, n1, q0, q1;
  __asm__ volatile("csrr %0, minstret\n\tnop\n\tcsrr %1, minstret" : "=&r"(n0), "=&r"(n1));
  __asm__ volatile("csrr %0, minstret\n\t.insn r 0x0b, 0, 0, %2, %2, x0\n\tcsrr %1, minstret"
                   : "=&r"(q0), "=&r"(q1), "+r"(a));
  CHECK(q1 - q0 == n1 - n0, "minstret: isqrt delta %u, nop delta %u", q1 - q0, n1 - n0);
  printf("  hazard / forwarding / neighbour tests done\n");
}

// ---------------------------------------------------------------------------------------------
// 6. performance
// ---------------------------------------------------------------------------------------------
__attribute__((noinline)) static uint32_t isqrt_sw(uint32_t x) { return isqrt_ref(x); }

static void test_perf(void) {
  const int N = 256;
  uint32_t xs[N];
  for (int i = 0; i < N; i++) xs[i] = rnd() >> (i & 15);

  // latency of the instruction: 16 back-to-back dependent isqrt, minus two csr reads
  uint32_t c0, c1, base0, base1, y = 0xfffe0001u;
  base0 = cycles(); base1 = cycles();
  c0 = cycles();
  __asm__ volatile(
    ".rept 16\n\t.insn r 0x0b, 0, 0, %0, %0, x0\n\t.endr" : "+r"(y));
  c1 = cycles();
  uint32_t csr_cost = base1 - base0;
  uint32_t lat = (c1 - c0 - csr_cost) / 16;
  printf("  isqrt latency (back-to-back): %u cycles per instruction\n", lat);

  // hardware loop: the loop body is load + isqrt + accumulate + loop control
  uint32_t sink = 0;
  c0 = cycles();
  for (int i = 0; i < N; i++) sink += isqrt_hw(xs[i]);
  c1 = cycles();
  uint32_t hw_cyc = (c1 - c0) / N;
  // software loop with the same body
  uint32_t sink2 = 0;
  c0 = cycles();
  for (int i = 0; i < N; i++) sink2 += isqrt_sw(xs[i]);
  c1 = cycles();
  uint32_t sw_cyc = (c1 - c0) / N;
  CHECK(sink == sink2, "perf loops disagree");
  printf("  PERF loop of %d operands (load, isqrt, accumulate, loop control):\n", N);
  printf("  PERF   hw %u cycles/iteration, sw %u cycles/iteration, speed-up %u.%02ux\n",
         hw_cyc, sw_cyc, sw_cyc / hw_cyc, (sw_cyc * 100 / hw_cyc) % 100);
  printf("  PERF   instruction alone: %u cycles; software call %u cycles (incl. call/loop) -> %u.%02ux\n",
         lat, sw_cyc, sw_cyc / lat, (sw_cyc * 100 / lat) % 100);
}

int main(void) {
  printf("hw_isqrt: tests of the isqrt custom instruction\n");
  test_directed();
  test_boundaries();
  test_random();
  test_registers();
  test_illegal();
  test_hazards();
  test_perf();
  if (errors) { printf("hw_isqrt: FAILED (%u errors)\n", errors); return 1; }
  printf("hw_isqrt: PASSED\n");
  return 0;
}
