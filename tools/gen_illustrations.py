#!/usr/bin/env python3
# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws one small illustration per mode into img/*.svg, plus img/overview.svg.
They are sketches of what each mode does, built from simplified versions of the
same maths, not measurements.  Each has its own dark panel so it looks the
same on light and dark pages.  Usage: python3 tools/gen_illustrations.py"""
import math, os, random

W, H = 720, 200
BG, INK, DIM, ACC = "#16181d", "#f1eee6", "#565d6b", "#ff8a3d"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "img")

def poly(pts, color=INK, w=2.6, op=1.0, glow=True, dash=None):
    d = "M" + " L".join("%.0f %.1f" % p for p in pts)
    s = ""
    if glow:
        s += '<path d="%s" fill="none" stroke="%s" stroke-width="%.1f" stroke-opacity="%.2f" stroke-linecap="round" stroke-linejoin="round"/>' % (d, color, w * 3.2, 0.13 * op)
    s += '<path d="%s" fill="none" stroke="%s" stroke-width="%.1f" stroke-opacity="%.2f" stroke-linecap="round" stroke-linejoin="round"%s/>' % (
        d, color, w, op, (' stroke-dasharray="%s"' % dash) if dash else "")
    return s

def curve(f, x0=40, x1=W - 40, n=360, yc=H / 2, amp=62, **kw):
    return poly([(x0 + (x1 - x0) * i / n, yc - amp * f(i / n)) for i in range(n + 1)], **kw)

def rect(x, y, w, h, color=INK, op=1.0, r=1.5):
    return '<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" rx="%.1f" fill="%s" fill-opacity="%.2f"/>' % (x, y, w, h, r, color, op)

def line(x0, y0, x1, y1, color=DIM, w=1.2, op=1.0, dash=None):
    return '<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="%s" stroke-width="%.1f" stroke-opacity="%.2f" stroke-linecap="round"%s/>' % (
        x0, y0, x1, y1, color, w, op, (' stroke-dasharray="%s"' % dash) if dash else "")

def text(x, y, s, size=30, color=DIM, op=1.0, anchor="middle", weight=700):
    return '<text x="%.1f" y="%.1f" font-family="Helvetica Neue, Helvetica, Arial, sans-serif" font-size="%d" font-weight="%d" fill="%s" fill-opacity="%.2f" text-anchor="%s">%s</text>' % (
        x, y, size, weight, color, op, anchor, s)

def frame(body, baseline=True):
    s = '<rect width="%d" height="%d" rx="16" fill="%s"/>' % (W, H, BG)
    if baseline: s += line(40, H / 2, W - 40, H / 2, DIM, 1, 0.45, "2 7")
    return s + body

saw = lambda p: 2 * (p % 1) - 1
tri = lambda p: 1 - 4 * abs((p % 1) - 0.5) if True else 0
def fold(v):
    while abs(v) > 1: v = (2 - v) if v > 1 else (-2 - v)
    return v

def chord():
    s = ""
    for k, (ratio, op, col) in enumerate([(2 ** (14 / 12), .35, INK), (2 ** (10 / 12), .45, INK), (2 ** (7 / 12), .6, INK), (2 ** (3 / 12), .8, INK), (1, 1, ACC)]):
        s += curve(lambda t, r=ratio: math.sin(2 * math.pi * 3 * r * t), yc=44 + k * 28, amp=13, color=col, op=op, w=2.2, glow=(k == 4))
    return frame(s, baseline=False)

def supersaw():
    s = ""
    for d, op in ((-.045, .3), (-.02, .45), (.024, .45), (.045, .3)):
        s += curve(lambda t, d=d: saw(4 * (1 + d) * t + .5), amp=58, color=INK, op=op, w=1.8, glow=False)
    return frame(s + curve(lambda t: saw(4 * t + .5), amp=58, color=ACC))

def vowel():
    s = ""
    forms = [(730, 1090), (530, 1840), (270, 2290), (570, 840), (300, 870)]
    for k, (ch, (f1, f2)) in enumerate(zip("AEIOU", forms)):
        x0 = 40 + k * 128
        s += text(x0 + 64, 148, ch, 124, DIM, 0.5)
        def g(t, f1=f1, f2=f2):
            p = (t * 3) % 1
            return 0.62 * math.exp(-p * 5) * math.sin(2 * math.pi * p * f1 / 90) + 0.38 * math.exp(-p * 7) * math.sin(2 * math.pi * p * f2 / 90)
        s += curve(g, x0=x0 + 4, x1=x0 + 124, n=200, amp=56, color=ACC if k == 0 else INK, w=2.0, glow=(k == 0))
    return frame(s, baseline=False)

def terrain():
    s = ""
    for cx, cy in ((250, 100), (470, 100)):
        for r in range(1, 6):
            s += '<ellipse cx="%d" cy="%d" rx="%d" ry="%d" fill="none" stroke="%s" stroke-width="1.3" stroke-opacity="%.2f"/>' % (cx, cy, r * 34, r * 15, DIM, 0.95 - r * 0.13)
    orbit = [(360 + 215 * math.sin(2 * math.pi * t / 400), 100 + 62 * math.sin(2 * math.pi * 2 * t / 400 + 0.6)) for t in range(401)]
    s += poly(orbit, color=ACC, w=2.8)
    s += '<circle cx="%.1f" cy="%.1f" r="5.5" fill="%s"/>' % (orbit[60][0], orbit[60][1], INK)
    return frame(s, baseline=False)

def pwmsaw():
    # a saw, held at the centre line for a growing part of each half-cycle
    s, n = "", 5
    for k in range(n):
        x0 = 40 + k * 128; gap = 0.05 + 0.085 * k
        pts = []
        for half in range(2):
            a, b = half * 0.5, half * 0.5 + 0.5
            g1 = a + gap
            pts += [(x0 + 128 * a, 100), (x0 + 128 * g1, 100), (x0 + 128 * g1, 100 - 60 * (2 * g1 - 1)), (x0 + 128 * b, 100 - 60 * (2 * b - 1))]
        pts.append((x0 + 128, 100))
        s += poly(pts, color=ACC if k == 2 else INK, w=2.6, glow=(k == 2))
    return frame(s)

def trishape():
    return frame(curve(lambda t: fold(tri(5 * t + .25) * (1 + 3.4 * t ** 1.6)), amp=60, color=INK)
                 + curve(lambda t: tri(5 * t + .25), amp=60, color=DIM, op=.7, w=1.4, glow=False, dash="3 6"))

def westcoast():
    a = lambda t: math.sin(2 * math.pi * 2 * t)
    b = lambda t: math.sin(2 * math.pi * 2 * 3.5 * t)
    return frame(curve(a, amp=60, color=DIM, op=.85, w=1.5, glow=False)
                 + curve(b, amp=60, color=DIM, op=.5, w=1.2, glow=False, dash="2 5")
                 + curve(lambda t: fold(1.9 * a(t) * b(t)), amp=60, color=ACC))

def wavegrains():
    random.seed(7)
    s, bw = "", 640 / 48
    tabs = [[random.uniform(-1, 1) for _ in range(16)] for _ in range(3)]
    for j, tab in enumerate(tabs):
        for i, v in enumerate(tab):
            x = 40 + (j * 16 + i) * bw
            h = abs(v) * 62
            s += rect(x + 1.2, 100 - h if v > 0 else 100, bw - 2.4, max(h, 2), ACC if j == 1 else INK, 0.95 if j == 1 else 0.7)
    return frame(s)

def pluck():
    s = '<circle cx="46" cy="100" r="6" fill="%s"/><circle cx="674" cy="100" r="6" fill="%s"/>' % (INK, INK)
    for k, op in enumerate((.9, .5, .3, .18)):
        amp = 62 * (0.62 ** k)
        for sign in (1, -1):
            s += curve(lambda t, a=amp, sg=sign: sg * a / 62 * math.sin(math.pi * t) * (1 + 0.25 * math.sin(3 * math.pi * t) * (k == 0)),
                       x0=46, x1=674, amp=62, color=ACC if (k == 0 and sign == 1) else INK, op=op, w=2.4 if k == 0 else 1.6, glow=(k == 0 and sign == 1))
    return frame(s)

def bytebeat():
    s, cols, rows, c = "", 64, 16, 10
    for y in range(rows):
        for x in range(cols):
            t = x + 64 * y
            v = (t * 5 & (t >> 7)) | (t * 3 & (t >> 10)) | (x & y)
            if x & y == 0:
                s += rect(40 + x * c + 0.8, 20 + y * c + 0.8, c - 1.6, c - 1.6, ACC if (x ^ y) % 7 == 0 else INK, 0.9 if (x ^ y) % 7 == 0 else 0.62, 1)
    return frame(s, baseline=False)

def fm():
    def f(t):
        e = math.exp(-t * 4.2)
        return e * math.sin(2 * math.pi * (9 * t + 2.2 * e * e) + 3.2 * e * e * math.sin(2 * math.pi * 9 * t))
    env = curve(lambda t: math.exp(-t * 4.2), amp=62, color=DIM, w=1.3, glow=False, dash="3 6") + curve(lambda t: -math.exp(-t * 4.2), amp=62, color=DIM, w=1.3, glow=False, dash="3 6")
    return frame(env + curve(f, amp=62, color=ACC, n=640))

def fmlock():
    s = ""
    for k in range(16):
        x = 60 + k * 40; hit = k % 3 == 0
        s += line(x, 178, x, 160, ACC if hit else DIM, 3.2 if hit else 2.2, 1 if hit else .8)
        if hit:
            pts = [(x + i * 1.1, 92 - 58 * math.exp(-i / 34) * math.sin(i / 5.5)) for i in range(104) if x + i * 1.1 <= W - 40]
            if len(pts) > 30: s += poly(pts, color=INK, w=2.3)
    return frame(s + line(40, 150, W - 40, 150, DIM, 1, .45, "2 7"), baseline=False)

def noise():
    random.seed(3)
    pts = [(40 + 640 * i / 520, 100 - 64 * math.exp(-i / 520 * 4.5) * random.uniform(-1, 1)) for i in range(521)]
    return frame(poly(pts, color=INK, w=1.5, glow=False)
                 + curve(lambda t: math.exp(-t * 4.5), amp=64, color=ACC, w=2.2) + curve(lambda t: -math.exp(-t * 4.5), amp=64, color=ACC, w=2.2, op=.55, glow=False))

def clapbell():
    random.seed(11)
    pts = []
    for i in range(300):
        t = i / 300
        e = (1 - (t * 9 % 1)) if t < 1 / 3 else math.exp(-(t - 1 / 3) * 6)
        pts.append((40 + 300 * t, 100 - 62 * e * random.uniform(-1, 1)))
    s = poly(pts, color=INK, w=1.5, glow=False)
    sq = lambda p: 1 if (p % 1) < .5 else -1
    s += curve(lambda t: math.exp(-t * 3.2) * 0.5 * (sq(11 * t) + sq(16.3 * t)), x0=380, x1=680, n=600, amp=60, color=ACC, w=2.0)
    return frame(s + line(360, 40, 360, 160, DIM, 1, .5, "2 7"))

def m909():
    s = ""
    cx = 150
    s += line(cx, 60, cx, 176, DIM, 3, .9) + line(cx - 34, 176, cx + 34, 176, DIM, 3, .9)
    s += '<ellipse cx="%d" cy="78" rx="92" ry="13" fill="%s" fill-opacity="0.95"/>' % (cx, INK)
    s += '<ellipse cx="%d" cy="96" rx="92" ry="13" fill="none" stroke="%s" stroke-width="2.6"/>' % (cx, ACC)
    s += '<circle cx="%d" cy="64" r="6" fill="%s"/>' % (cx, ACC)
    random.seed(909)
    levels = [round(random.uniform(-1, 1) * 31) / 31 for _ in range(96)]          # 6-bit steps
    pts = []
    for i, v in enumerate(levels):
        e = math.exp(-i / 96 * 2.4)
        x = 290 + i * 4.1; y = 100 - 60 * e * v
        pts += [(x, y), (x + 4.1, y)]
    s += poly(pts, color=INK, w=1.7, glow=False)
    return frame(s + line(270, 100, W - 40, 100, DIM, 1, .45, "2 7"), baseline=False)

def kick():
    def g(t):
        ph = 2 * math.pi * (5 * t + 4 * 5 * 0.07 * (1 - math.exp(-t / 0.07)))
        return math.exp(-t * 3.4) * math.sin(ph)
    return frame(curve(lambda t: math.exp(-t * 3.4), amp=64, color=INK, w=1.6, op=.5, glow=False)
                 + curve(g, n=720, amp=64, color=ACC))

MODES = [("chord", "CHORD", chord), ("supersaw", "SUPERSAW", supersaw), ("vowel", "VOWEL", vowel), ("terrain", "TERRAIN", terrain),
         ("pwmsaw", "PWM-SAW", pwmsaw), ("trishape", "TRI-SHAPE", trishape), ("westcoast", "WEST COAST", westcoast), ("wavegrains", "WAVEGRAINS", wavegrains),
         ("pluck", "PLUCK", pluck), ("bytebeat", "BYTEBEAT", bytebeat), ("fm", "FM", fm), ("fmlock", "FM-LOCK", fmlock),
         ("noise", "NOISE", noise), ("clapbell", "CLAPBELL", clapbell), ("909", "909", m909), ("kick", "KICK", kick),
         # bank 3: variants, shown in the overview with the picture of the mode they come from (no file of their own)
         (None, "CHORD 2", chord), (None, "VOWEL 2", vowel), (None, "WAVECHORD", wavegrains), (None, "RESO", noise),
         (None, "DRUM", pluck), (None, "METAL", fm), (None, "ZAP", kick), (None, "SUB", kick)]

def svg(body, w=W, h=H):
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" role="img">%s</svg>\n' % (w, h, w, h, body)

if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    cells = ""
    for i, (fn, name, draw) in enumerate(MODES):
        body = draw()
        if fn: open(os.path.join(OUT, fn + ".svg"), "w").write(svg('<title>%s</title>' % name + body))
        col, row = i % 4, i // 4
        bank = i // 8
        top = 16 + (bank + 1) * 26 + row * 106            # a caption line above each bank
        if i % 8 == 0:
            cells += '<text x="20" y="%d" font-family="Helvetica Neue, Helvetica, Arial, sans-serif" font-size="14" font-weight="700" fill="#c8ccd4">BANK %d  <tspan font-weight="400" fill="#8a909c">%s</tspan></text>' % (
                top - 8, bank + 1, ("oscillators", "triggered voices", "variants")[bank])
        cells += '<g transform="translate(%d %d) scale(0.33)">%s</g>' % (16 + col * 250, top, body)
        cells += '<text x="%d" y="%d" font-family="Helvetica Neue, Helvetica, Arial, sans-serif" font-size="13" font-weight="700" fill="#8a909c">%d  %s</text>' % (
            16 + col * 250 + 4, top + 86, i % 8 + 1, name)
    ow, oh = 16 + 4 * 250 - 12 + 16, 16 + 3 * 26 + 6 * 106 + 8
    open(os.path.join(OUT, "overview.svg"), "w").write(svg('<title>The twenty-four modes</title><rect width="%d" height="%d" rx="14" fill="#0e1013"/>' % (ow, oh) + cells, ow, oh))
    print("wrote %d illustrations and overview.svg to %s" % (sum(1 for m in MODES if m[0]), os.path.normpath(OUT)))
