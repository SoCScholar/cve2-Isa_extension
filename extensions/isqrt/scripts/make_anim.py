#!/usr/bin/env python3
"""Render docs/anim/isqrt_steps.gif: cycle-by-cycle view of cve2_isqrt (operand from argv, default 1000000)."""
import sys, glob
from PIL import Image, ImageDraw, ImageFont
op = int(sys.argv[1]) if len(sys.argv) > 1 else 1000000
out = sys.argv[2] if len(sys.argv) > 2 else "docs/anim/isqrt_steps.gif"
def font(sz, bold=False):
    for p in glob.glob("/usr/share/fonts/**/DejaVuSans%s.ttf" % ("-Bold" if bold else ""), recursive=True):
        return ImageFont.truetype(p, sz)
    return ImageFont.load_default()
F, FB, FS = font(15), font(15, True), font(13)
steps = []; x = 0; rem = 0; root = 0
for c in range(16):
    first = c == 0
    xc = op if first else x; rc = 0 if first else rem; tc = 0 if first else root
    pair = (xc >> 30) & 3; sh = rc*4 + pair; tr = tc*4 + 1; df = sh - tr; ge = df >= 0
    steps.append(dict(c=c, xc=xc, pair=pair, rc=rc, tc=tc, sh=sh, tr=tr, df=df, ge=ge))
    x = (xc << 2) & 0xffffffff; rem = df if ge else sh; root = tc*2 + int(ge)
final = root
assert final == int(op**0.5) or final*final <= op < (final+1)**2
W, H = 900, 520
BG, INK, MUT = (255,255,255), (30,30,30), (110,110,110)
PUR, PURL = (83,74,183), (238,237,254)
COR, CORL = (153,60,29), (250,236,231)
GRY, GRYL = (94,94,94), (239,239,239)
BLU, BLUL = (24,95,165), (230,241,251)
def box(d, xy, fill, line, t1, t2):
    d.rounded_rectangle(xy, 8, fill=fill, outline=line, width=2)
    cx = (xy[0]+xy[2])//2
    d.text((cx, xy[1]+16), t1, font=FB, fill=line, anchor="mm")
    d.text((cx, xy[1]+40), t2, font=F, fill=INK, anchor="mm")
def arrow(d, pts):
    d.line(pts, fill=MUT, width=2)
    (x0,y0),(x1,y1) = pts[-2], pts[-1]
    d.polygon([(x1,y1),(x1-9,y1-5),(x1-9,y1+5)], fill=MUT)
def frame(c):
    im = Image.new("RGB", (W, H), BG); d = ImageDraw.Draw(im)
    d.text((20, 16), "cve2_isqrt: isqrt(%d)   one result bit per clock" % op, font=FB, fill=INK)
    d.text((W-20, 16), "cycle %d / 16" % c, font=FB, fill=BLU, anchor="ra")
    s = steps[c] if c < 16 else None
    if s:
        xs = "0x%08x  pair=%s" % (s["xc"], format(s["pair"], "02b"))
        rs = str(s["rc"]) + (" (forced 0)" if c == 0 else "")
        ts = str(s["tc"]) + (" (forced 0)" if c == 0 else "")
        shs, trs = str(s["sh"]), str(s["tr"])
        dfs = "%d - %d = %d" % (s["sh"], s["tr"], s["df"])
        ges = "1 (yes)" if s["ge"] else "0 (no)"
        st = "BUSY" if c else "IDLE"
        cnt = str(14-(c-1)) if c else "-"
        bits = format(s["tc"], "0%db" % c) if c else ""
        info = ("Iteration %d of 16: shift in pair %s -> %d; trial %d. " % (c+1, format(s["pair"], "02b"), s["sh"], s["tr"])
                + ("Big enough: rem = %d, new root bit = 1." % s["df"] if s["ge"] else "Too small: keep rem = %d, new root bit = 0." % s["sh"]))
        status = "%s   cnt=%s   done_q=0   valid_o=0" % (st, cnt)
    else:
        xs, rs, ts = "shifted out", "%d = rs1 - root^2" % rem, str(final)
        shs = trs = "-"; dfs = "idle"; ges = "-"
        bits = format(final, "016b")
        info = "valid_o = 1: result %d goes to rd, stall released, next instruction starts in cycle 17." % final
        status = "IDLE   done_q=1   valid_o=1"
    box(d, (20,60,230,130), PURL, PUR, "x_q (operand bits)", xs)
    box(d, (20,160,230,230), PURL, PUR, "rem_q (remainder)", rs)
    box(d, (20,260,230,330), PURL, PUR, "root_q (result so far)", ts)
    box(d, (320,60,520,130), GRYL, GRY, "rem*4 + next pair", shs)
    box(d, (320,260,520,330), GRYL, GRY, "trial = root*4 + 1", trs)
    box(d, (610,160,760,230), CORL, COR, "subtract", dfs)
    box(d, (800,160,880,230), BLUL if (s and s["ge"]) else GRYL, BLU if (s and s["ge"]) else GRY, "ge", ges)
    arrow(d, [(230,95),(320,95)])
    arrow(d, [(230,195),(275,195),(275,115),(320,115)])
    arrow(d, [(230,295),(320,295)])
    arrow(d, [(520,95),(565,95),(565,180),(610,180)])
    arrow(d, [(520,295),(565,295),(565,210),(610,210)])
    arrow(d, [(760,195),(800,195)])
    d.text((20, 360), "root bits decided so far (MSB first)", font=FS, fill=MUT)
    for i in range(16):
        x0 = 20 + i*52
        known = i < len(bits)
        d.rounded_rectangle((x0, 380, x0+46, 416), 5, fill=BLUL if known else BG, outline=BLU if known else (200,200,200), width=1)
        d.text((x0+23, 398), bits[i] if known else ".", font=FB, fill=BLU if known else MUT, anchor="mm")
    d.rounded_rectangle((20, 436, W-20, 476), 8, fill=GRYL)
    d.text((32, 456), info, font=F, fill=INK, anchor="lm")
    d.text((20, 494), status, font=FS, fill=MUT)
    return im
frames = [frame(c) for c in range(17)]
dur = [900]*16 + [2600]
frames[0].save(out, save_all=True, append_images=frames[1:], duration=dur, loop=0, optimize=False)
print("wrote", out, len(frames), "frames, final root", final)
