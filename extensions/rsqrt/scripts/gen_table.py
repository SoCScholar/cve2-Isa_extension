#!/usr/bin/env python3
"""Generates the 128-entry reciprocal-square-root table (SystemVerilog + C) and prints the error analysis.
T[p][f] = round(1024 / sqrt(t_mid)),  t_mid = centre of cell f:
   p = 0 (even exponent):  t in [1,2),  cell width 1/64   -> t_mid = 1 + (f + 0.5)/64
   p = 1 (odd  exponent):  t in [2,4),  cell width 2/64   -> t_mid = 2 + 2*(f + 0.5)/64
"""
import math, sys
T = []
for p in (0, 1):
    for f in range(64):
        t = (1 + (f + .5) / 64) if p == 0 else (2 + 2 * (f + .5) / 64)
        T.append(round(1024 / math.sqrt(t)))
assert all(512 <= v < 1024 for v in T)

def model(x):
    if x == 0: return 0xFFFFFFFF
    n = x.bit_length() - 1
    p, e = n & 1, n >> 1
    m = (x << (31 - n)) & 0xFFFFFFFF
    f = (m >> 25) & 63
    return (T[p * 64 + f] << (22 - e)) & 0xFFFFFFFF

def exact(x):
    return 2**32 / math.sqrt(x)

if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'sv':
        for i, v in enumerate(T): print(f"      7'd{i}: tbl = 10'd{v};")
    elif len(sys.argv) > 1 and sys.argv[1] == 'c':
        print(', '.join(str(v) for v in T))
    else:
        worst = (0, 0)
        for n in range(32):
            lo, hi = 1 << n, (1 << (n + 1)) - 1
            xs = {lo, hi}
            # all cell boundaries and mid points inside this octave
            for f in range(65):
                xs.add(min(hi, lo + (lo * f) // 64)); xs.add(min(hi, lo + (lo * f) // 64 + 1)); xs.add(max(lo, lo + (lo * f) // 64 - 1))
            for x in xs:
                r = abs(model(x) - exact(x)) / exact(x)
                if r > worst[0]: worst = (r, x)
        print("max relative error %.4f %%  at x=%d" % (worst[0] * 100, worst[1]))
        print("min bits correct: %.2f" % -math.log2(worst[0]))
        print("x=1:", hex(model(1)), "x=4:", hex(model(4)), "x=0xffffffff:", hex(model(0xffffffff)))
