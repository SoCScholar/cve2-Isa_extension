// rsqrt custom instruction (custom-0, opcode 0x0b), R-type, funct3 = 001, funct7 = 0, rs2 field = 0:
//   rsqrt rd, rs1   rd = approx(2^32 / sqrt(rs1)),  rs1 unsigned;  rs1 == 0 gives 0xFFFFFFFF
//   maximum relative error 0.425 %   (about 7.9 correct bits)
#ifndef RSQRT_H
#define RSQRT_H
#include <stdint.h>

static inline uint32_t rsqrt_hw(uint32_t x) {
  uint32_t r;
  __asm__ volatile(".insn r 0x0b, 1, 0, %0, %1, x0" : "=r"(r) : "r"(x));
  return r;
}

// The same 128 entry table that the hardware uses: T[p*64+f] = round(1024 / sqrt(t_mid)).
static const uint16_t rsqrt_tab[128] = {
  1020, 1012, 1005, 997, 990, 983, 976, 969, 962, 956, 949, 943, 937, 931, 925, 919,
  913, 907, 902, 896, 891, 886, 881, 876, 871, 866, 861, 856, 852, 847, 843, 838,
  834, 830, 825, 821, 817, 813, 809, 805, 801, 798, 794, 790, 786, 783, 779, 776,
  772, 769, 766, 762, 759, 756, 753, 749, 746, 743, 740, 737, 734, 731, 728, 725,
  721, 716, 710, 705, 700, 695, 690, 685, 680, 676, 671, 667, 662, 658, 654, 650,
  646, 642, 638, 634, 630, 626, 623, 619, 616, 612, 609, 606, 602, 599, 596, 593,
  590, 587, 584, 581, 578, 575, 572, 569, 567, 564, 561, 559, 556, 554, 551, 549,
  546, 544, 541, 539, 537, 534, 532, 530, 528, 526, 523, 521, 519, 517, 515, 513
};

// Software model of exactly the same algorithm (what you would run without the instruction).
static inline uint32_t rsqrt_sw(uint32_t x) {
  if (x == 0) return 0xffffffffu;
  uint32_t n = 0, v = x;                           // n = index of the leading one (binary search)
  if (v >> 16) { n += 16; v >>= 16; }
  if (v >> 8)  { n += 8;  v >>= 8;  }
  if (v >> 4)  { n += 4;  v >>= 4;  }
  if (v >> 2)  { n += 2;  v >>= 2;  }
  if (v >> 1)  { n += 1; }
  uint32_t m = x << (31 - n);
  uint32_t f = (m >> 25) & 63;
  return (uint32_t)rsqrt_tab[((n & 1) << 6) | f] << (22 - (n >> 1));
}

// One Newton-Raphson step on an estimate y ~ 2^32/sqrt(x):  y' = y * (3 - x*y^2/2^64) / 2
// (about 14 correct bits after one step, about 28 after two; integer arithmetic only)
static inline uint32_t rsqrt_nr(uint32_t x, uint32_t y) {
  uint64_t y2 = (uint64_t)y * y;                                          // ~ 2^64 / x
  uint64_t s  = (y2 >> 32) * x + ((((uint64_t)(uint32_t)y2) * x) >> 32);  // x*y^2 / 2^32, ~ 2^32
  int64_t  d  = (int64_t)(1ull << 32) - (int64_t)s;                       // small, signed
  return (uint32_t)((int64_t)y + (((int64_t)y * d) >> 33));
}

// Accuracy check without a square root: s = x*y^2/2^32 should be 2^32*(1 +- 2*err); returns |s - 2^32|.
static inline uint64_t rsqrt_dev(uint32_t x, uint32_t y) {
  uint64_t y2 = (uint64_t)y * y;
  uint64_t s  = (y2 >> 32) * x + ((((uint64_t)(uint32_t)y2) * x) >> 32);
  return s > (1ull << 32) ? s - (1ull << 32) : (1ull << 32) - s;
}
#endif
