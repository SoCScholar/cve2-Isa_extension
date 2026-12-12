#!/usr/bin/env python3
"""Draw the isqrt waveform figure from a VCD written by the testbench (+waves=...).
usage: plot_waves.py build/hw_isqrt.vcd report/waves.png [x_value_of_operand]
Finds the first isqrt instruction with a non-trivial operand (default: first with isqrt_en_dec
and a result >= 100) and plots the cycles around it."""
import sys, re
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

vcd, png = sys.argv[1], sys.argv[2]
CORE = "TOP.tb_top.u_core.u_cve2_top.u_cve2_core."
WANT = {  # label -> (scope suffix, name)
  "clk":        ("", "clk_i"),
  "instr (ID)": ("id_stage_i", "instr_rdata_i"),
  "isqrt_en":   ("ex_block_i.isqrt_i", "en_i"),
  "op_a":       ("ex_block_i.isqrt_i", "op_a_i"),
  "state":      ("ex_block_i.isqrt_i", "state_q"),
  "cnt":        ("ex_block_i.isqrt_i", "cnt_q"),
  "rem":        ("ex_block_i.isqrt_i", "rem_q"),
  "root":       ("ex_block_i.isqrt_i", "root_q"),
  "valid_o":    ("ex_block_i.isqrt_i", "valid_o"),
  "stall_id":   ("id_stage_i", "stall_id"),
  "rf_we":      ("id_stage_i", "rf_we_id_o"),
  "rf_wdata":   ("id_stage_i", "rf_wdata_id_o"),
}
ids, scope = {}, []
want_by_path = {CORE + s + "." + n: k for k, (s, n) in WANT.items() if s}
want_by_path["TOP.tb_top.clk_i"] = "clk"
with open(vcd) as f:
    for line in f:
        line = line.strip()
        if line.startswith("$scope"): scope.append(line.split()[2])
        elif line.startswith("$upscope"): scope.pop()
        elif line.startswith("$var"):
            p = line.split(); path = ".".join(scope) + "." + p[4]
            if path in want_by_path: ids.setdefault(p[3], []).append(want_by_path[path])
        elif line.startswith("$enddefinitions"): break
    # value-change parse
    t = 0; cur = {}; hist = {k: [] for k in WANT}
    def snap():
        for k in WANT: hist[k].append((t, cur.get(k, 0)))
    for line in f:
        line = line.strip()
        if not line: continue
        if line[0] == "#": t = int(line[1:]); continue
        if line[0] == "b":
            v, i = line[1:].split(); val = int(v, 2) if set(v) <= set("01") else 0
        elif line[0] in "01xz": val = int(line[0]) if line[0] in "01" else 0; i = line[1:]
        else: continue
        for k in ids.get(i, []):
            cur[k] = val; hist[k].append((t, val))

# locate an isqrt with a large operand: valid_o rising edges
vt = [t for (t, v), (t0, v0) in zip(hist["valid_o"][1:], hist["valid_o"]) if v == 1 and v0 == 0]
pick = None
for t in vt:
    rt = [v for tt, v in hist["root"] if tt <= t][-1]
    if rt >= 200: pick = t; break
pick = pick or vt[0]
t1 = pick + 30; t0 = pick - 180 - 10 * 17      # window: ~19 cycles before valid .. 3 after
t0 = pick - 10 * 18
def val_at(k, t):
    r = 0
    for tt, v in hist[k]:
        if tt <= t: r = v
        else: break
    return r
ticks = list(range(int(t0 // 10) * 10, int(t1), 10))
cycles = [x for x in ticks if (x // 5) % 2 == 0]
fig, axs = plt.subplots(len(WANT) - 1, 1, figsize=(10, 6.2), sharex=True)
names = [k for k in WANT if k != "clk"]
for ax, k in zip(axs, names):
    pts = [(tt, v) for tt, v in hist[k] if t0 <= tt <= t1]
    pts = [(t0, val_at(k, t0))] + pts + [(t1, val_at(k, t1))]
    xs, ys = [], []
    for (a, va), (b, vb) in zip(pts, pts[1:]):
        xs += [a, b]; ys += [va, va]
    width1 = k in ("isqrt_en", "valid_o", "stall_id", "rf_we")
    if width1:
        ax.step(xs, ys, where="post", color="tab:blue", lw=1)
        ax.set_ylim(-0.3, 1.3); ax.set_yticks([])
    else:
        ax.set_yticks([]); ax.set_ylim(0, 1)
        segs = [(a, b, va) for (a, va), (b, vb) in zip(pts, pts[1:])]
        for a, b, va in segs:
            ax.plot([a, b], [0.15, 0.15], color="tab:blue", lw=1); ax.plot([a, b], [0.85, 0.85], color="tab:blue", lw=1)
            ax.plot([a, a], [0.15, 0.85], color="tab:blue", lw=1)
            if b - a >= 20:
                txt = f"0x{va:x}" if k not in ("state", "cnt") else str(va)
                ax.text((a + b) / 2, 0.5, txt, ha="center", va="center", fontsize=6)
    ax.set_ylabel(k, rotation=0, ha="right", va="center", fontsize=7)
    for sp in ("top", "right"): ax.spines[sp].set_visible(False)
    for x in cycles: ax.axvline(x, color="0.9", lw=0.5, zorder=0)
axs[-1].set_xlim(t0, t1)
axs[-1].set_xticks(cycles[::2]); axs[-1].set_xticklabels([f"{(x - cycles[0]) // 10}" for x in cycles[::2]], fontsize=7)
axs[-1].set_xlabel("clock cycles (window start = 0)", fontsize=8)
plt.tight_layout(h_pad=0.1)
plt.savefig(png, dpi=200)
print("picked valid edge at", pick)
