#!/usr/bin/env python3
"""Draw report/fig_cpu.pdf (CPU block diagram) and report/fig_unit.pdf (isqrt unit block diagram).
Needs rsvg-convert (librsvg2-bin)."""
import subprocess, sys
from html import escape as E
COL = dict(
    gray=("#EFEFEF", "#5E5E5E", "#2C2C2C"), pur=("#EEEDFE", "#534AB7", "#26215C"),
    cor=("#FAECE7", "#993C1D", "#4A1B0C"), amb=("#FAEEDA", "#BA7517", "#412402"),
    blu=("#E6F1FB", "#185FA5", "#042C53"), wht=("#FFFFFF", "#5E5E5E", "#2C2C2C"))
class Svg:
    def __init__(s, w, h):
        s.w, s.h, s.o = w, h, []
    def box(s, x, y, w, h, t1, t2="", c="gray", dash=False, lw=1.5, title_top=False, extra=None):
        f, st, tx = COL[c]
        d = ' stroke-dasharray="6 4"' if dash else ""
        s.o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="{f}" stroke="{st}" stroke-width="{lw}"{d}/>')
        cx = x + w / 2
        lines = [t2] if isinstance(t2, str) and t2 else list(t2 or [])
        if title_top:
            s.o.append(f'<text x="{x+10}" y="{y+20}" font-size="16" font-weight="bold" fill="{tx}">{E(t1)}</text>')
            return
        n = 1 + len(lines); y0 = y + h / 2 - (n - 1) * 10
        s.o.append(f'<text x="{cx}" y="{y0}" font-size="15" font-weight="bold" fill="{tx}" text-anchor="middle" dominant-baseline="central">{E(t1)}</text>')
        for i, l in enumerate(lines):
            s.o.append(f'<text x="{cx}" y="{y0+20*(i+1)}" font-size="13" fill="{tx}" text-anchor="middle" dominant-baseline="central">{E(l)}</text>')
    def text(s, x, y, t, size=13, anchor="start", c="#2C2C2C", bold=False):
        s.o.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{c}" text-anchor="{anchor}"{" font-weight=\"bold\"" if bold else ""}>{E(t)}</text>')
    def arrow(s, pts, c="#5E5E5E", dash=False, w=1.8):
        d = ' stroke-dasharray="6 4"' if dash else ""
        p = " ".join(f"{x},{y}" for x, y in pts[:-1])
        (x0, y0), (x1, y1) = pts[-2], pts[-1]
        # shorten the last segment so the head sits on the target
        s.o.append(f'<polyline points="{" ".join(f"{x},{y}" for x,y in pts)}" fill="none" stroke="{c}" stroke-width="{w}"{d} marker-end="url(#a{c[1:]})"/>')
        s.marks = getattr(s, "marks", set()) | {c}
    def circle(s, cx, cy, r, t, c="gray"):
        f, st, tx = COL[c]
        s.o.append(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{f}" stroke="{st}" stroke-width="1.5"/>')
        s.o.append(f'<text x="{cx}" y="{cy}" font-size="15" font-weight="bold" fill="{tx}" text-anchor="middle" dominant-baseline="central">{E(t)}</text>')
    def save(s, name):
        defs = "".join(f'<marker id="a{c[1:]}" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="7" markerHeight="7" orient="auto"><path d="M1 1L9 5L1 9z" fill="{c}"/></marker>' for c in getattr(s, "marks", {"#5E5E5E"}))
        svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="{s.w}" height="{s.h}" viewBox="0 0 {s.w} {s.h}" font-family="DejaVu Sans, Arial, sans-serif"><defs>{defs}</defs><rect width="100%" height="100%" fill="white"/>' + "".join(s.o) + "</svg>"
        open(f"/tmp/{name}.svg", "w").write(svg)
        subprocess.run(["rsvg-convert", "-f", "pdf", "-o", f"report/{name}.pdf", f"/tmp/{name}.svg"], check=True)
        subprocess.run(["rsvg-convert", "-z", "1", "-o", f"/tmp/{name}.png", f"/tmp/{name}.svg"], check=True)

NEW = "#993C1D"; G = "#5E5E5E"
# ------------------------------------------------------------------ CPU
f = Svg(1000, 560)
f.box(20, 55, 120, 56, "Instruction", ["memory"], "blu")
f.box(160, 30, 630, 112, "IF stage", "", "wht", title_top=True)
f.box(190, 62, 150, 56, "Prefetch buffer", ["(keeps filling)"])
f.box(380, 62, 150, 56, "Compressed", ["decoder"])
f.arrow([(140, 83), (190, 90)]); f.arrow([(340, 90), (380, 90)])
f.box(160, 160, 630, 362, "ID/EX stage (decode, execute, write back)", "", "wht", title_top=True)
f.arrow([(455, 118), (455, 150), (245, 150), (245, 190)])
f.box(185, 190, 130, 48, "Decoder", ["+ isqrt, custom-0"], "amb")
f.box(185, 275, 130, 80, "Register file", ["rs1, rs2 read", "rd write"])
f.box(185, 390, 130, 60, "ID controller", ["stall, retire"], "amb")
f.box(400, 190, 150, 48, "ALU", "")
f.box(400, 262, 150, 48, "Mul / div", ["(RV32MFast)"])
f.box(400, 334, 150, 48, "LSU", ["to data bus"])
f.box(400, 396, 150, 62, "isqrt unit", ["NEW"], "cor", lw=2.5)
f.box(640, 190, 70, 268, "result", ["mux"], "amb")
# operand + control bus
f.arrow([(315, 214), (362, 214)], w=1.4); f.arrow([(315, 315), (362, 315)], w=1.4)
f.o.append(f'<line x1="362" y1="214" x2="362" y2="416" stroke="{G}" stroke-width="1.8"/>')
for y in (214, 286, 358):
    f.arrow([(362, y), (400, y)], w=1.4)
f.arrow([(362, 416), (400, 416)], c=NEW, w=2.2)
f.o.append(f'<line x1="362" y1="410" x2="362" y2="416" stroke="{NEW}" stroke-width="2.2"/>')
# unit results to mux
for y in (214, 286, 358):
    f.arrow([(550, y), (640, y)], w=1.4)
f.arrow([(550, 416), (640, 416)], c=NEW, w=2.2)
# valid -> controller
f.arrow([(400, 440), (315, 440)], c=NEW, w=2.2, dash=True)
f.text(325, 434, "valid_o", 13, c=NEW, bold=True)
# write back
f.arrow([(710, 324), (762, 324), (762, 495), (170, 495), (170, 335), (185, 335)], w=1.8)
f.text(420, 488, "write back: rf_wdata, rf_we", 13)
f.text(372, 206, "", 13)
# legend
f.o.append(f'<rect x="20" y="532" width="22" height="14" rx="3" fill="#FAECE7" stroke="{NEW}" stroke-width="2"/>')
f.text(48, 544, "new unit", 13)
f.o.append('<rect x="130" y="532" width="22" height="14" rx="3" fill="#FAEEDA" stroke="#BA7517" stroke-width="1.5"/>')
f.text(158, 544, "modified block", 13)
f.o.append('<rect x="290" y="532" width="22" height="14" rx="3" fill="#EFEFEF" stroke="#5E5E5E" stroke-width="1.5"/>')
f.text(318, 544, "unchanged", 13)
f.text(430, 544, "dashed = valid back to the ID controller; the bus carries rs1 and the decoded controls", 13)
f.text(810, 185, "Added signals:", 13, bold=True)
f.text(810, 205, "isqrt_en (dynamic)", 13, c=NEW, bold=True)
f.text(810, 223, "isqrt_sel (static)", 13, c=NEW, bold=True)
f.text(810, 245, "rs1 = op_a_i", 13)
f.text(810, 263, "valid_o -> ex_valid", 13)
f.text(810, 281, "result_o -> result mux", 13)
f.save("fig_cpu")

# ------------------------------------------------------------------ unit
u = Svg(1000, 520)
u.box(190, 6, 120, 32, "op_a_i (rs1)", "", "blu")
u.box(20, 60, 130, 56, "x_q", ["32b operand bits"], "pur")
u.box(20, 150, 130, 56, "rem_q", ["17b remainder"], "pur")
u.box(20, 240, 130, 56, "root_q", ["16b result"], "pur")
u.box(190, 60, 120, 56, "mux x", ["rs1 or x_q"])
u.box(190, 150, 120, 56, "mux rem", ["0 or rem_q"])
u.box(190, 240, 120, 56, "mux root", ["0 or root_q"])
u.arrow([(250, 38), (250, 60)])
for y in (88, 178, 268):
    u.arrow([(150, y), (190, y)])
u.text(190, 318, "select: first_cycle = (state_q == IDLE)  ->  rs1, 0, 0", 13)
u.box(350, 60, 150, 56, "rem_sh (19b)", ["{rem, x[31:30]}"])
u.box(350, 240, 150, 56, "trial (19b)", ["{0, root, 01}"])
u.arrow([(310, 78), (350, 78)]); u.arrow([(310, 178), (330, 178), (330, 100), (350, 100)])
u.arrow([(310, 268), (350, 268)])
u.box(560, 140, 150, 70, "subtract", ["diff = rem_sh - trial"], "cor")
u.arrow([(500, 88), (530, 88), (530, 160), (560, 160)])
u.arrow([(500, 268), (530, 268), (530, 192), (560, 192)])
u.box(750, 150, 90, 50, "ge", ["~diff[19]"])
u.arrow([(710, 175), (750, 175)])
u.box(860, 85, 135, 150, "next state", ["rem: diff if ge", "else rem_sh", "root: {root, ge}", "x: x << 2"], "pur")
u.arrow([(840, 175), (860, 175)])
u.arrow([(425, 60), (425, 40), (927, 40), (927, 85)], dash=True)
u.text(520, 34, "rem_sh (kept when ge = 0)", 12)
u.arrow([(927, 235), (927, 330), (85, 330), (85, 296)])
u.text(300, 350, "written back to x_q, rem_q, root_q while en_i & ~done_q", 13)
# fsm
u.text(20, 395, "Control: 2-state FSM, 4-bit counter, done_q", 15, bold=True)
u.circle(80, 450, 32, "IDLE", "blu"); u.circle(300, 450, 32, "BUSY", "amb")
u.arrow([(112, 440), (268, 440)]); u.text(120, 428, "en_i & ~done_q  (cnt := N-2)", 12)
u.arrow([(268, 462), (112, 462)]); u.text(128, 488, "cnt = 0 or en_i low", 12)
u.box(400, 396, 590, 80, "IterPerCycle = 2 (default)", ["a second copy of the compare / subtract / select logic is chained", "behind the first (uses x_cur[29:28], x << 4); N = 8 cycles"], "cor", dash=True)
u.box(400, 484, 590, 32, "result_o = {16'b0, root_q}        valid_o = done_q & en_i", "", "blu")
u.save("fig_unit")

# ------------------------------------------------------------------ 1 bit vs 2 bits per clock
c = Svg(1000, 300)
c.text(20, 28, "IterPerCycle = 1: one answer bit per clock cycle", 16, bold=True)
c.box(20, 45, 170, 70, "registers", ["x_q, rem_q, root_q"], "pur")
c.box(290, 45, 230, 70, "step: bit k", ["subtract + select"], "cor")
c.box(620, 45, 170, 70, "registers", ["new values"], "pur")
c.arrow([(190, 80), (290, 80)]); c.arrow([(520, 80), (620, 80)])
c.text(810, 74, "one carry chain", 14); c.text(810, 94, "-> 16 clocks + 1", 14)
c.text(20, 168, "IterPerCycle = 2: two answer bits per clock cycle", 16, bold=True)
c.box(20, 185, 130, 70, "registers", ["x_q, rem_q, root_q"], "pur")
c.box(215, 185, 190, 70, "step A: bit k", ["subtract + select"], "cor")
c.box(470, 185, 190, 70, "step B: bit k+1", ["subtract + select"], "cor")
c.box(725, 185, 130, 70, "registers", ["new values"], "pur")
c.arrow([(150, 220), (215, 220)]); c.arrow([(405, 220), (470, 220)]); c.arrow([(660, 220), (725, 220)])
c.text(870, 214, "two carry", 14); c.text(870, 232, "chains in", 14); c.text(870, 250, "series", 14)
c.text(20, 282, "Same clock edge at both ends: step B must wait for step A's result, so the path is about twice as long, but 8 clocks + 1 are enough.", 13)
c.save("fig_bits")

# ------------------------------------------------------------------ 19-bit subtract on CARRY4
k = Svg(1000, 330)
k.text(20, 26, "rem_sh - trial = rem_sh + (not trial) + 1, 20 bit positions = 5 x CARRY4", 16, bold=True)
names = ["bits 0-3", "bits 4-7", "bits 8-11", "bits 12-15", "bits 16-19"]
for i, n in enumerate(names):
    x0 = 70 + i * 180
    k.box(x0, 50, 150, 56, "4 LUTs", ["a xor (not b)"], "gray")
    k.box(x0, 150, 150, 60, "CARRY4", [n], "cor")
    k.box(x0, 255, 150, 40, "diff " + n.replace("bits ", ""), "", "pur")
    k.arrow([(x0 + 75, 106), (x0 + 75, 150)])
    k.arrow([(x0 + 75, 210), (x0 + 75, 255)])
    if i < 4:
        k.arrow([(x0 + 150, 180), (x0 + 180, 180)], c="#993C1D", w=2.4)
k.text(8, 150, "carry-in", 12); k.text(8, 166, "= 1", 12)
k.arrow([(30, 180), (70, 180)], c="#993C1D", w=2.4)
k.arrow([(940, 180), (985, 180)], c="#993C1D", w=2.4)
k.text(895, 124, "carry out =", 12); k.text(895, 140, "no borrow", 12); k.text(895, 156, "-> ge = 1", 12)
k.text(70, 322, "The carry travels along the dedicated fast carry wire, not through the normal routing; the LUTs only compute a xor (not b).", 13)
k.save("fig_carry")
