#!/usr/bin/env python3
# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regression tests: run the real firmware image in simavr and check what
comes out of OCR2A.  Usage: sim/build.sh && make && python3 sim/run_tests.py"""
import sys, os, shutil, subprocess
from concurrent.futures import ThreadPoolExecutor
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib import run, ee_file, freq, seg, FS, TMP, DEFAULT_MODES, MODES

C1 = 32.7032
results = []
def check(name, ok, detail=""):
    results.append((name, bool(ok), detail))

def envelope(x, win):
    y = np.abs(x.astype(float) - 128)
    n = len(y) // win
    return y[:n * win].reshape(n, win).max(axis=1)

def uniq(name):
    return os.path.join(TMP, name)

# ------------------------------------------------------------------ terrain
def t_terrain_pitch():
    worst = 0
    for a2 in (0, 205, 409, 614, 818, 1023):
        x, st, _ = run("terrain", 1.2, "0:a0=0", "0:a1=0", f"0:a2={a2}", wav=uniq(f"tp{a2}.wav"))
        f = freq(seg(x, 0.4, 1.2))
        exp = C1 * 2 ** (a2 * 5 / 1024)
        worst = max(worst, abs(1200 * np.log2(f / exp)))
    # the simulated ADC truncates (up to 2 counts = 12 cents low)
    check("terrain: 1 V/oct over 5 octaves", worst < 15, "worst error %.1f cents" % worst)

def t_terrain_fold():
    cents = []
    for a1 in (0, 400, 1023):
        x, st, _ = run("terrain", 1.0, "0:a0=0", f"0:a1={a1}", "0:a2=409", wav=uniq(f"tf{a1}.wav"))
        y = seg(x, 0.3, 1.0).astype(float) - 128
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
        f = np.fft.rfftfreq(len(y), 1 / FS)
        cents.append((sp * f).sum() / sp.sum())
        last = (y, st)
    check("terrain: radius raises brightness", cents[0] < cents[1] < cents[2],
          "centroid %.0f / %.0f / %.0f Hz" % tuple(cents))
    x0, _, _ = run("terrain", 0.8, "0:a0=256", "0:a1=0", "0:a2=409", wav=uniq("tfa.wav"))
    x1, _, _ = run("terrain", 0.8, "0:a0=256", "0:a1=1023", "0:a2=409", wav=uniq("tfb.wav"))
    check("terrain: full-scale output at R=0 and R=max", np.ptp(seg(x0, 0.3, 0.8)) > 240 and np.ptp(seg(x1, 0.3, 0.8)) > 240)
    check("terrain: ISR fits", last[1]["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (last[1]["audio_isr_max"], last[1]["isr_load"]))

def t_terrain_ratio_sync():
    x1, _, _ = run("terrain", 1.0, "0:a0=0", "0:a1=600", "0:a2=409", wav=uniq("tr1.wav"))
    x3, _, _ = run("terrain", 1.0, "0:a0=768", "0:a1=600", "0:a2=409", wav=uniq("tr3.wav"))
    a, b = seg(x1, 0.4, 0.9), seg(x3, 0.4, 0.9)
    check("terrain: P3 ratio changes the timbre", np.abs(np.abs(np.fft.rfft(a - 128.0)) - np.abs(np.fft.rfft(b - 128.0))).max() > 1000)
    # hard sync: 200 Hz clock on IN3 forces a 200 Hz period on a ~130 Hz tone
    xs, _, _ = run("terrain", 1.0, "0:a0=0", "0:a1=300", "0:a2=409", clock="5,50,0", wav=uniq("ts.wav"))
    y = seg(xs, 0.4, 1.0).astype(float) - 128
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))); f = np.fft.rfftfreq(len(y), 1 / FS)
    strong = f[sp > sp.max() * 0.2]
    check("terrain: IN3 hard sync", np.all(np.abs(strong / 200 - np.round(strong / 200)) < 0.03),
          "partials at multiples of 200 Hz")

# ----------------------------------------------------------------------- fm
def t_fm_env():
    taus = []
    for a0, secs in ((0, 1.0), (400, 1.5), (800, 6.0)):
        x, st, _ = run("fm", secs, f"0:a0={a0}", "0:a1=130", "0:a2=614", "300:g=1", "320:g=0", wav=uniq(f"fe{a0}.wav"))
        pre = seg(x, 0.15, 0.299)
        e = envelope(x[int(0.3 * FS):], 63)
        below = np.where(e < e.max() / np.e)[0]
        taus.append(below[0] * 63 / FS)
        if a0 == 400:
            check("fm: silent (mid-scale) until triggered", pre.min() == 128 and pre.max() == 128)
            check("fm: trigger opens the envelope fully", e[:4].max() > 120, "peak %d" % e[:4].max())
            f = freq(seg(x, 0.5, 0.7))                  # after the attack sweep has gone
            exp = C1 * 2 ** (614 * 5 / 1024)
            early = freq(seg(x, 0.3, 0.33), lo=100)
            check("fm: short decays get a pitch drop", 1.04 < early / f < 1.3, "attack %.0f Hz -> %.0f Hz" % (early, f))
            check("fm: carrier pitch", abs(1200 * np.log2(f / exp)) < 25, "%.1f Hz vs %.1f" % (f, exp))
            check("fm: decays back to silence", np.ptp(seg(x, 1.3, 1.5)) <= 2)
            check("fm: ISR fits", st["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    check("fm: P3 sets decay 10 ms .. seconds", taus[0] < 0.02 and 0.05 < taus[1] < 0.2 and 0.7 < taus[2] < 1.5,
          "tau %.3f / %.3f / %.3f s" % tuple(taus))

def t_fm_drone_ratios():
    x, _, _ = run("fm", 1.0, "0:a0=1020", "0:a1=130", "0:a2=614", wav=uniq("fd0.wav"))
    y = seg(x, 0.3, 1.0)
    check("fm: P3 full CW = drone", np.ptp(y) > 250)
    f0 = C1 * 2 ** (614 * 5 / 1024)
    def partials(a1):
        x, _, _ = run("fm", 1.0, "0:a0=1020", f"0:a1={a1}", "0:a2=614", wav=uniq(f"fd{a1}.wav"))
        y = seg(x, 0.3, 1.0).astype(float) - 128
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))); f = np.fft.rfftfreq(len(y), 1 / FS)
        fs = f[(sp > sp.max() * 0.25) & (f > 20)]
        return fs / f0 / 0.9966        # simulated ADC reads one count low
    p1 = partials(192)      # ratio 1 lobe centre: harmonics of f0
    check("fm: ratio 1:1 gives harmonic sidebands", len(p1) > 3 and np.all(np.abs(p1 - np.round(p1)) < 0.08))
    p2 = partials(320)      # ratio 2: odd harmonics only
    odd = np.round(p2) % 2 == 1
    check("fm: ratio 2:1 gives odd harmonics", len(p2) > 3 and np.all(odd) and np.all(np.abs(p2 - np.round(p2)) < 0.08))
    p0 = partials(256)      # lobe boundary: index 0 -> pure carrier
    check("fm: index is 0 at lobe boundaries", np.all(np.abs(p0 - 1) < 0.05))

def t_fm_metal():
    # METAL: the same voice with eight inharmonic ratios.  With ratio r the sidebands sit at |1 +- n r| times the carrier.
    # (P2 a little way into each lobe and a low carrier: few sidebands, none of them near the Nyquist frequency)
    f0 = C1 * 2 ** (409 * 5 / 1024) * 0.9966
    ok = True; detail = []
    for lobe, r in ((0, 305 / 256), (3, 617 / 256), (7, 1390 / 256)):
        x, _, _ = run("metal", 1.0, "0:a0=1020", f"0:a1={lobe * 128 + 14}", "0:a2=409", wav=uniq(f"fmm{lobe}.wav"))
        sp, f = spectrum(seg(x, 0.3, 1.0))
        ps = f[(sp > sp.max() * 0.25) & (f > 20)] / f0
        want = np.array([abs(1 + n * r) for n in range(-8, 9)])
        off = np.array([np.abs(want - p).min() for p in ps])
        inharmonic = np.any(np.abs(ps - np.round(ps)) > 0.1)
        ok &= len(ps) > 6 and np.all(off < 0.08) and inharmonic
        detail.append("%.2f: %d partials" % (r, len(ps)))
    check("metal: P2 picks inharmonic ratios, sidebands where that ratio puts them", ok, ", ".join(detail))
    x, _, _ = run("metal", 1.5, "0:a0=400", "0:a1=448", "0:a2=614", "300:g=1", "320:g=0", wav=uniq("fmmt.wav"))
    check("metal: silent until triggered, then decays to silence", np.ptp(seg(x, 0.15, 0.299)) == 0 and np.ptp(seg(x, 0.3, 0.35)) > 150 and np.ptp(seg(x, 1.3, 1.5)) <= 2)

def t_fm_no_sweep_when_long():
    x, _, _ = run("fm", 1.5, "0:a0=600", "0:a1=130", "0:a2=614", "300:g=1", "320:g=0", wav=uniq("fns.wav"))
    a, b = freq(seg(x, 0.3, 0.36), lo=100), freq(seg(x, 0.6, 0.8), lo=100)
    check("fm: no pitch drop above noon on P3", abs(a / b - 1) < 0.01, "%.1f vs %.1f Hz" % (a, b))

def t_fm_lock():
    counts = {}
    for mode in ("fm", "fmlock"):
        x, _, _ = run(mode, 2.35, "0:a0=600", "0:a1=130", "0:a2=614", clock="100,20,300", wav=uniq(mode + ".wav"))
        e = envelope(x[int(0.29 * FS):], 157)           # 5 ms windows
        counts[mode] = int(np.sum((e[1:] > 120) & (e[:-1] < 112)) + (e[0] > 120))
    check("fm: every trigger retriggers", counts["fm"] in (20, 21), "%d hits from 21 clocks" % counts["fm"])
    check("fm-lock: triggers ignored while ringing", 2 <= counts["fmlock"] <= 5, "%d hits from 21 clocks" % counts["fmlock"])

# ------------------------------------------------------------------- euclid
def euclid(k, n=16):
    return [(i * k) % n < k for i in range(n)]

def clock_hits(x, n, period=0.1, start=0.3, at=0.004):
    return [bool(x[int((start + i * period + at) * FS)] > 128) for i in range(n)]

def P3_len(n):  return (n - 1) * 64 + 32            # knob value for length n
def P2_fill(k, n): return int((k + 0.5) * 1024 / (n + 1))
def pat(h): return "".join("x" if v else "." for v in h)

def t_euclid_patterns():
    ok = True; detail = ""
    for n, k in ((16, 0), (16, 3), (16, 5), (16, 16), (8, 3), (8, 5), (12, 5), (7, 4), (5, 2), (1, 1), (13, 13)):
        x, st, _ = run("euclid", 0.4 + 0.02 * 3 * n, f"0:a0={P3_len(n)}", f"0:a1={P2_fill(k, n)}", "0:a2=0",
                       clock="20,50,300", wav=uniq(f"eu{n}_{k}.wav"))
        got = clock_hits(x, 3 * n, period=0.02)
        if got != euclid(k, n) * 3:
            ok = False; detail += " E(%d,%d) got %s" % (k, n, pat(got))
        if set(np.unique(x[int(0.2 * FS):])) - {0, 255}: ok = False; detail += " non-binary output"
    check("euclid: plays E(k,n) for any length", ok, detail or "E(3,8) = " + pat(euclid(3, 8)) + ", E(5,12) = " + pat(euclid(5, 12)))
    check("euclid: ISR fits", st["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))

def high_runs(x):
    d = np.diff((x > 128).astype(int))
    up, dn = np.where(d == 1)[0], np.where(d == -1)[0]
    if len(dn) and len(up) and dn[0] < up[0]: dn = dn[1:]
    n = min(len(up), len(dn))
    return up[:n], (dn[:n] - up[:n]) / FS

def t_euclid_gate():
    for duty, want, name in ((50, 0.050, "50 % clock gives 50 ms gates"), (20, 0.020, "20 % clock gives 20 ms gates"),
                             (0.5, 0.010, "a 0.5 ms clock pulse still gives a 10 ms trigger")):
        x, _, _ = run("euclid", 2.0, "0:a0=1010", "0:a1=1023", "0:a2=0", clock="100,%s,300" % duty, wav=uniq(f"eg{duty}.wav"))
        up, w = high_runs(x[int(0.25 * FS):])
        check("euclid: output follows the clock pulse: " + name, len(w) >= 16 and np.all(np.abs(w - want) < 0.0004),
              "%d pulses of %.2f ms" % (len(w), 1000 * np.median(w)))
    # a bouncing clock edge (three rises within 0.6 ms) must count as one step
    ev = []
    for i in range(16):
        t = 300 + 100 * i
        ev += [f"{t}:g=1", f"{t}.2:g=0", f"{t}.3:g=1", f"{t}.5:g=0", f"{t}.6:g=1", f"{t + 40}:g=0"]
    x, _, _ = run("euclid", 2.0, "0:a0=480", "0:a1=600", "0:a2=0", *ev, wav=uniq("ebounce.wav"))   # n = 8, k = 5
    got = [bool(x[int((0.3 + 0.1 * i + 0.004) * FS)] > 128) for i in range(16)]
    check("euclid: a bouncing clock edge is one step", got == euclid(5, 8) * 2, pat(got))

def t_euclid_turing():
    n, k = 16, 16
    base = ["0:a0=1010", "0:a1=1023"]
    # mutate at noon, lock, then back to CCW
    x, _, _ = run("euclid", 0.4 + 0.02 * 400, *base, "0:a2=512", "2400:a2=200", "5400:a2=0", clock="20,50,300", wav=uniq("etur.wav"))
    h = clock_hits(x, 400, period=0.02)
    rnd = h[:96]
    dens = sum(rnd) / len(rnd)
    check("euclid: P1 at noon mutates the register", 0.25 < dens < 0.9 and rnd[:16] != rnd[16:32] != rnd[32:48],
          "density %.2f  %s" % (dens, pat(rnd[:48])))
    lock = h[112:240]                                   # 2.54 s .. 5.1 s
    check("euclid: the locked zone repeats the variation", all(lock[:16] == lock[i:i + 16] for i in range(16, 112, 16)) and 0 < sum(lock[:16]) < 16, pat(lock[:16]))
    check("euclid: P1 fully CCW restores the plain pattern", all(h[260:400]), "%d of 140 hits" % sum(h[260:400]))
    # a knob that does not reach zero must still be 'plain' and must not erode
    x, _, _ = run("euclid", 0.4 + 0.02 * 800, *base, "0:a2=90", clock="20,50,300", wav=uniq("eerode.wav"))
    h = clock_hits(x, 800, period=0.02)
    check("euclid: pattern does not erode when P1 rests at 9 %", all(h), "%d of 800 hits" % sum(h))
    x, _, _ = run("euclid", 0.4 + 0.02 * 64, *base, "0:a2=800", clock="20,50,300", wav=uniq("einv.wav"))
    got = clock_hits(x, 64, period=0.02)
    check("euclid: inverted-lock zone flips the loop each pass", got == ([False] * 16 + [True] * 16) * 2, pat(got[:32]))
    x, _, _ = run("euclid", 0.4 + 0.02 * 32, "0:a0=480", f"0:a1={P2_fill(3, 8)}", "0:a2=1000", clock="20,50,300", wav=uniq("epinv.wav"))
    got = clock_hits(x, 16, period=0.02)
    check("euclid: P1 fully CW plays the rests", got == [not v for v in euclid(3, 8)] * 2, pat(got))
    # length also sets the loop length of the variation
    x, _, _ = run("euclid", 0.4 + 0.02 * 200, f"0:a0={P3_len(7)}", "0:a1=1023", "0:a2=512", "1500:a2=200", clock="20,50,300", wav=uniq("e7.wav"))
    h = clock_hits(x, 200, period=0.02)[80:]
    check("euclid: a locked variation loops over the pattern length", all(h[:7] == h[i:i + 7] for i in range(7, 112, 7)) and 0 < sum(h[:7]) < 7, pat(h[:14]))

def t_euclid_reset():
    def gates(times):
        ev = []
        for t in times: ev += ["%d:g=1" % t, "%d:g=0" % (t + 40)]
        return ev
    p = euclid(5)
    first = [300 + 100 * i for i in range(5)]
    for pause, name, exp in ((5000, "long", (p * 2)[:20]), (1500, "short", (p * 3)[5:25])):
        second = [first[-1] + pause + 100 * i for i in range(20)]
        x, _, _ = run("euclid", (second[-1] + 200) / 1000, "0:a0=1010", "0:a1=320", "0:a2=0", *gates(first + second), wav=uniq("ers%s.wav" % name))
        got = [bool(x[int((t + 4) / 1000 * FS)] > 128) for t in second]
        if name == "long":
            check("euclid: a 4.2 s clock pause rewinds to step 1", got == exp, pat(got))
        else:
            check("euclid: a short pause just continues", got == exp, pat(got))
    # the rewind also realigns a locked variation
    x, _, _ = run("euclid", 9.5, "0:a0=1010", "0:a1=1023", "0:a2=512", "1000:a2=200",
                  *sum((["%d:g=1" % t, "%d:g=0" % (t + 8)] for t in [300 + 20 * i for i in range(100)] + [7400 + 20 * i for i in range(48)]), []),
                  wav=uniq("ersv.wav"))
    a = [bool(x[int((300 + 20 * i + 4) / 1000 * FS)] > 128) for i in range(100)]
    b = [bool(x[int((7400 + 20 * i + 4) / 1000 * FS)] > 128) for i in range(48)]
    loop = a[48:64]                                     # steps 0..15 of a pass once locked
    check("euclid: the rewind restarts a locked variation from its step 1",
          b[:16] == loop and b[16:32] == loop and 0 < sum(loop) < 16 and a[64:80] == loop, pat(b[:16]))

# -------------------------------------------------------------------- pluck
def period(x):
    y = x.astype(float) - x.mean(); n = len(y)
    ac = np.fft.irfft(np.abs(np.fft.rfft(y, 2 * n)) ** 2)[:n // 2]
    i = 20 + int(np.argmax(ac[20:2000]))
    for dv in (5, 4, 3, 2):
        j = int(round(i / dv))
        if j > 20:
            jj = j - 2 + int(np.argmax(ac[j - 2:j + 3]))
            if ac[jj] > 0.85 * ac[i]: i = jj; break
    a, b, c = ac[i - 1], ac[i], ac[i + 1]
    return i + 0.5 * (a - c) / (a - 2 * b + c)

def centroid(y):
    y = y.astype(float) - np.mean(y)
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
    return (sp * np.fft.rfftfreq(len(y), 1 / FS)).sum() / sp.sum()

def t_pluck():
    worst = 0
    for a2 in (205, 409, 614, 818, 1023):
        x, st, _ = run("pluck", 1.6, "0:a0=1010", "0:a1=900", f"0:a2={a2}", "300:g=1", "320:g=0", wav=uniq(f"pl{a2}.wav"))
        f = FS / period(seg(x, 0.6, 1.5))
        worst = max(worst, abs(1200 * np.log2(f / (C1 * 2 ** (a2 * 5 / 1024)))))
    check("pluck: 1 V/oct", worst < 15, "worst error %.1f cents" % worst)
    check("pluck: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    check("pluck: silent until plucked", np.ptp(seg(x, 0.15, 0.299)) == 0)
    check("pluck: full-level attack", np.ptp(seg(x, 0.3, 0.35)) > 60)
    def tail(a0, a1=800):
        x, _, _ = run("pluck", 4.0, f"0:a0={a0}", f"0:a1={a1}", "0:a2=614", "300:g=1", "320:g=0", wav=uniq(f"pt{a0}_{a1}.wav"))
        return x
    xs, xl = tail(300), tail(900)
    check("pluck: P3 sets sustain", np.ptp(seg(xs, 1.0, 1.1)) < 12 and np.ptp(seg(xl, 1.0, 1.1)) > 40,
          "p-p after 0.7 s: %d short, %d long" % (np.ptp(seg(xs, 1.0, 1.1)), np.ptp(seg(xl, 1.0, 1.1))))
    check("pluck: the tail reaches true silence", np.ptp(seg(xs, 3.0, 4.0)) == 0)
    cd, cb = centroid(seg(tail(900, 0), 0.31, 0.45)), centroid(seg(tail(900, 1023), 0.31, 0.45))
    check("pluck: P2 sets brightness", cb > 1.15 * cd, "centroid %.0f vs %.0f Hz" % (cd, cb))
    # the exciter at full brightness is the ramp plus 1.5 times as much noise.  The ramp is the same in
    # every pluck and the noise is not, so the difference of two plucks' first periods is the noise alone.
    def first_periods(a1):
        x, _, _ = run("pluck", 1.2, "0:a0=900", f"0:a1={a1}", "0:a2=205", "300:g=1", "320:g=0", "800:g=1", "820:g=0", wav=uniq(f"px{a1}.wav"))
        n = int(FS / (C1 * 2)) - 8
        k = int(np.argmax(np.abs(seg(x, 0.299, 0.31).astype(int) - 128) > 2)) + int(0.299 * FS)   # where the first pluck starts
        return [x[j:j + n].astype(float) - 128 for j in (k, k + int(round(0.5 * FS)))]         # the second, 0.5 s later (+-1 sample)
    a, b = first_periods(1023); ramp, ramp2 = first_periods(0)
    ratio = (a - b).std() / 2 ** 0.5 / ramp.std()
    check("pluck: P2 fully CW adds 1.5 times as much noise as ramp to the pluck", 1.3 < ratio < 1.9 and np.median(np.abs(ramp - ramp2)) < 2, "noise / ramp = %.2f" % ratio)

def t_pluck_drum():
    # DRUM: P2 fully CCW is still a string at the pitch of P1; turned up, the pitch breaks up into noise
    def tail(a1):
        x, st, _ = run("drum", 1.2, "0:a0=900", f"0:a1={a1}", "0:a2=409", "300:g=1", "320:g=0", wav=uniq(f"pd{a1}.wav"))
        y = seg(x, 0.31, 0.38).astype(float) - 128
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
        return sp.max() / sp.sum(), np.ptp(y), x, st
    s_peak, s_pp, xs, st = tail(0)
    d_peak, d_pp, xd, _ = tail(1023)
    f = FS / period(seg(xs, 0.5, 1.1))
    check("drum: P2 CCW is a string in tune", abs(1200 * np.log2(f / (C1 * 4))) < 15 and s_peak > 0.05, "%.1f Hz" % f)
    check("drum: P2 CW turns it into a short burst of unpitched noise", d_peak < s_peak / 5 and d_pp > 60 and np.ptp(seg(xd, 0.6, 0.7)) <= 2 < np.ptp(seg(xs, 0.6, 0.7)), "strongest partial holds %.1f %% of the power (string: %.0f %%)" % (100 * d_peak, 100 * s_peak))
    check("drum: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    x, _, _ = run("drum", 4.0, "0:a0=300", "0:a1=1023", "0:a2=409", "300:g=1", "320:g=0", wav=uniq("pdt.wav"))
    check("drum: silent until hit, and the tail reaches true silence", np.ptp(seg(x, 0.15, 0.299)) == 0 and np.ptp(seg(x, 3.0, 4.0)) == 0)

# -------------------------------------------------------------------- noise
def t_noise():
    x, st, _ = run("noise", 1.5, "0:a0=400", "0:a1=1023", "0:a2=800", "300:g=1", "320:g=0", wav=uniq("nz.wav"))
    check("noise: silent until triggered, then decays to silence",
          np.ptp(seg(x, 0.15, 0.299)) == 0 and np.ptp(seg(x, 0.3, 0.35)) > 150 and np.ptp(seg(x, 1.3, 1.5)) <= 2)
    check("noise: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    x, _, _ = run("noise", 1.0, "0:a0=1020", "0:a1=0", "0:a2=614", wav=uniq("nzb.wav"))
    f = freq(seg(x, 0.3, 1.0)); exp = C1 * 8
    check("noise: P2 CCW is the pitched body", abs(1200 * np.log2(f / exp)) < 25 and np.ptp(seg(x, 0.3, 1.0)) > 240, "%.1f Hz" % f)
    # as a sine oscillator: held open, P2 resting a little above zero must still be pure
    worst = 1.0
    for a2 in (205, 614, 1023):
        x, _, _ = run("noise", 1.3, "0:a0=1020", "0:a1=50", f"0:a2={a2}", wav=uniq(f"nzs{a2}.wav"))
        y = seg(x, 0.3, 1.3).astype(float) - 128
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
        k = int(np.argmax(sp)); worst = min(worst, sp[k - 3:k + 4].sum() / sp.sum())
    check("noise: P2 CCW + P3 CW is a clean sine oscillator", worst > 0.995 and np.ptp(y) > 240,
          "%.2f %% of the power outside the fundamental at worst" % (100 * (1 - worst)))
    cs, lv = [], []
    for a2 in (0, 500, 1023):
        x, _, _ = run("noise", 1.0, "0:a0=1020", "0:a1=1023", f"0:a2={a2}", wav=uniq(f"nzc{a2}.wav"))
        y = seg(x, 0.3, 1.0).astype(float)
        sp = np.abs(np.fft.rfft((y - y.mean()) * np.hanning(len(y)))) ** 2
        cs.append(centroid(y)); lv.append(y.std())
        peak = sp.max() / sp.sum()
    check("noise: P2 CW is noise, band follows P1", cs[0] < cs[1] < cs[2] and peak < 0.02, "centroid %.0f / %.0f / %.0f Hz" % tuple(cs))
    check("noise: level stays usable across the tune range", min(lv) > 30 and max(lv) < 3 * min(lv), "rms %.0f / %.0f / %.0f" % tuple(lv))

def t_kick():
    x, st, _ = run("kick", 1.5, "0:a0=400", "0:a1=800", "0:a2=205", "300:g=1", "320:g=0", wav=uniq("kk.wav"))
    check("kick: silent until triggered, then decays to silence",
          np.ptp(seg(x, 0.15, 0.299)) == 0 and np.ptp(seg(x, 0.3, 0.35)) > 150 and np.ptp(seg(x, 1.3, 1.5)) <= 2)
    check("kick: ISR fits", st["audio_isr_max"] < 400 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    # held open (P3 fully CW) it is a sine at the resting pitch, whatever the punch
    x, _, _ = run("kick", 1.3, "0:a0=1020", "0:a1=1023", "0:a2=614", wav=uniq("kks.wav"))
    y = seg(x, 0.3, 1.3).astype(float) - 128
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
    k = int(np.argmax(sp)); f = freq(seg(x, 0.3, 1.3)); exp = C1 * 8
    check("kick: P1 sets the resting pitch, a clean sine when held open",
          abs(1200 * np.log2(f / exp)) < 25 and sp[k - 3:k + 4].sum() / sp.sum() > 0.995 and np.ptp(y) > 240, "%.1f Hz" % f)
    # punch: the hit starts high and drops onto the resting pitch (C3, 131 Hz) within ~30 ms
    def cycles(a1, t0, t1):
        x, _, _ = run("kick", 0.8, "0:a0=1020", f"0:a1={a1}", "0:a2=409", "300:g=1", "320:g=0", wav=uniq(f"kkp{a1}.wav"))
        y = seg(x, t0, t1).astype(int) - 128
        return np.sum((y[1:] >= 0) & (y[:-1] < 0)) / (t1 - t0)
    soft, hard, late = cycles(0, 0.3, 0.33), cycles(1023, 0.3, 0.33), cycles(1023, 0.5, 0.8)
    check("kick: P2 sets how far above the resting pitch a hit starts", soft < 180 and hard > 2 * soft and abs(late - C1 * 4) < 5,
          "first 30 ms average %.0f Hz soft, %.0f Hz hard; %.0f Hz afterwards" % (soft, hard, late))

def t_kick_variants():
    def hit(mode, a1, *more, a0=700):
        x, _, _ = run(mode, 0.9, f"0:a0={a0}", f"0:a1={a1}", "0:a2=205", "300:g=1", "320:g=0", *more, wav=uniq(f"kv{mode}{a1}{a0}{len(more)}.wav"))
        return x
    def avg_hz(x, t0, t1):
        y = seg(x, t0, t1).astype(int) - 128
        return np.sum((y[1:] >= 0) & (y[:-1] < 0)) / (t1 - t0)
    # ZAP: the hit starts much higher than KICK's and is still coming down when KICK has landed
    # (held open, so that the level does not get in the way of counting cycles)
    k, z = hit("kick", 1023, a0=1020), hit("zap", 1023, a0=1020)
    f = [avg_hz(z, 0.3, 0.33), avg_hz(k, 0.3, 0.33), avg_hz(z, 0.33, 0.36), avg_hz(k, 0.33, 0.36), avg_hz(z, 0.5, 0.8)]
    check("zap: starts higher than KICK, drops for longer, lands on the same pitch", f[0] > 2 * f[1] and f[2] > 2 * f[3] and abs(f[4] - C1 * 2) < 5,
          "first 30 ms %.0f vs %.0f Hz, next 30 ms %.0f vs %.0f Hz, then %.0f Hz" % tuple(f))
    # SUB: no step in the waveform, neither at a hit nor at a second hit while the first still rings
    again = ("450:g=1", "470:g=0")
    step = lambda x: int(np.abs(np.diff(seg(x, 0.29, 0.6).astype(int))).max())
    x = hit("sub", 1023, *again)
    ks, ss = step(hit("kick", 1023, *again)), step(x)
    check("sub: no click: the waveform never jumps, even when hit again while ringing", ss <= 8 and ks > 2 * ss, "largest sample-to-sample step %d (KICK: %d)" % (ss, ks))
    check("sub: the level swells over ~3 ms and the hit decays to silence",
          np.ptp(seg(x, 0.3, 0.3008)) < 40 and np.ptp(seg(x, 0.303, 0.33)) > 150 and np.ptp(seg(hit("sub", 0, a0=400), 0.8, 0.9)) <= 2)
    x, _, _ = run("sub", 1.3, "0:a0=1020", "0:a1=0", "0:a2=614", wav=uniq("kvs.wav"))
    f = freq(seg(x, 0.3, 1.3))
    check("sub: P1 sets the resting pitch", abs(1200 * np.log2(f / (C1 * 8))) < 25, "%.1f Hz" % f)

def t_noise_reso():
    x, st, _ = run("reso", 1.5, "0:a0=400", "0:a1=800", "0:a2=800", "300:g=1", "320:g=0", wav=uniq("nr.wav"))
    check("reso: silent until triggered, then decays to silence",
          np.ptp(seg(x, 0.15, 0.299)) == 0 and np.ptp(seg(x, 0.3, 0.35)) > 100 and np.ptp(seg(x, 1.3, 1.5)) <= 2)
    check("reso: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 82, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    def band(a1, a2):
        x, _, _ = run("reso", 1.0, "0:a0=1020", f"0:a1={a1}", f"0:a2={a2}", wav=uniq(f"nr{a1}_{a2}.wav"))
        y = seg(x, 0.3, 1.0).astype(float) - 128
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2; f = np.fft.rfftfreq(len(y), 1 / FS)
        c = (sp * f).sum() / sp.sum()
        return c, ((sp * (f - c) ** 2).sum() / sp.sum()) ** 0.5, y.std()
    wide, narrow = band(0, 409), band(1023, 409)
    check("reso: P2 narrows the noise to a peak, at a similar level", narrow[1] < 0.5 * wide[1] and 0.5 < narrow[2] / wide[2] < 2,
          "bandwidth %.0f -> %.0f Hz, rms %.0f -> %.0f" % (wide[1], narrow[1], wide[2], narrow[2]))
    lo, hi = band(1023, 0), band(1023, 818)
    check("reso: the peak follows P1", lo[0] < 500 and hi[0] > 8 * lo[0], "centroid %.0f and %.0f Hz" % (lo[0], hi[0]))
    lv = [band(1023, a2)[2] for a2 in (0, 409, 818, 1023)]
    check("reso: stays stable and usable across the tune range at full resonance", min(lv) > 25 and max(lv) < 3 * min(lv), "rms %.0f / %.0f / %.0f / %.0f" % tuple(lv))

# ------------------------------------------------------------------- melody
SEMI = 13107 / 12
def notes(x, n, period=0.1, start=0.3):
    out = []
    for i in range(n):
        t = start + i * period
        out.append(np.mean(seg(x, t + 0.01, t + period - 0.005).astype(float)) * 256 / SEMI)
    return np.array(out)

def t_melody():
    x, st, _ = run("melody", 5.2, "0:a0=0", "0:a1=1023", "0:a2=0", clock="100,50,300", wav=uniq("mel.wav"))
    n = notes(x, 48)
    check("melody: notes sit on the semitone grid", np.all(np.abs(n - np.round(n)) < 0.12) and n.max() <= 47.2 and len(set(np.round(n))) >= 4,
          "worst %.3f semitone, notes %s" % (np.abs(n - np.round(n)).max(), " ".join("%d" % v for v in np.round(n[:16]))))
    r = np.round(n)
    check("melody: locked loop repeats every 16 steps", np.all(r[:16] == r[16:32]) and np.all(r[:16] == r[32:48]))
    check("melody: ISR fits", st["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    for a0, name, allowed in ((256, "major", {0, 2, 4, 5, 7, 9, 11}), (780, "minor pentatonic", {0, 3, 5, 7, 10}), (1023, "root+fifth", {0, 7})):
        x, _, _ = run("melody", 3.6, f"0:a0={a0}", "0:a1=1023", "0:a2=512", clock="100,50,300", wav=uniq(f"mel{a0}.wav"))
        r = np.round(notes(x, 32)).astype(int)
        check("melody: %s scale" % name, set(r % 12) <= allowed and len(set(r)) >= 2, "pitch classes %s" % sorted(set(r % 12)))
    check("melody: P1 centre keeps mutating", not np.all(r[:16] == r[16:32]))
    x, _, _ = run("melody", 2.0, "0:a0=0", "0:a1=0", "0:a2=512", clock="100,50,300", wav=uniq("mel1.wav"))
    check("melody: P2 CCW is a single note", np.ptp(seg(x, 0.3, 2.0)) <= 1)

# ----------------------------------------------------------------- logistic
def t_logistic():
    def steps(a1, a2=0, a0=1023, n=60):
        x, st, _ = run("logistic", 0.35 + n * 0.05, f"0:a0={a0}", f"0:a1={a1}", f"0:a2={a2}", clock="50,50,300", wav=uniq(f"lg{a1}_{a2}_{a0}.wav"))
        return np.array([np.mean(seg(x, 0.3 + i * 0.05 + 0.02, 0.3 + i * 0.05 + 0.045).astype(float)) for i in range(n)]) / 255, x, st
    v, x, st = steps(0)
    # output = (x - lo) / (hi - lo) with lo = r^2 (4 - r) / 16, hi = r / 4
    def norm(xv, r): lo = r * r * (4 - r) / 16; return (xv - lo) / (r / 4 - lo)
    check("logistic: r = 2.9 settles on 1 - 1/r", abs(v[-1] - norm(1 - 1 / 2.9, 2.9)) < 0.03 and np.ptp(v[-8:]) < 0.01,
          "%.3f of full scale (theory %.3f)" % (v[-1], norm(1 - 1 / 2.9, 2.9)))
    check("logistic: ISR fits", st["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    v, _, _ = steps(279)                       # r = 3.2: period 2 between 0.513 and 0.799
    lo, hi = sorted(v[-2:])
    check("logistic: r = 3.2 alternates between two values, now full swing", lo < 0.04 and hi > 0.95 and abs(v[-1] - v[-3]) < 0.01, "%.3f / %.3f of full scale" % (lo, hi))
    sw = []
    for a1 in (350, 500, 650, 800):             # across the period-doubling range
        vv, _, _ = steps(a1)
        sw.append(np.ptp(vv[20:]))
    check("logistic: output swing is near full at every r past the first split", min(sw) > 0.85, "swings " + " ".join("%.2f" % q for q in sw))
    v, x, _ = steps(1023)
    check("logistic: r = 4 is chaotic", len(set(np.round(v[10:], 2))) > 25 and v.max() > 0.9 and v.min() < 0.1)
    check("logistic: stepped output at P1 CCW", np.sum(np.abs(np.diff(seg(x, 1.0, 3.0).astype(int))) > 1) <= 41)
    v2, x2, _ = steps(1023, a2=900)
    check("logistic: P1 adds slew", np.abs(np.diff(seg(x2, 1.0, 3.0).astype(int))).max() <= 2 and np.ptp(seg(x2, 1.0, 3.0)) > 20)
    v3, _, _ = steps(1023, a0=512)
    check("logistic: P3 scales the output", 0.4 < v3.max() / v.max() < 0.6, "%.2f" % (v3.max() / v.max()))

# ---------------------------------------------------------------- new voices
def spectrum(y):
    y = y.astype(float) - np.mean(y)
    return np.abs(np.fft.rfft(y * np.hanning(len(y)))), np.fft.rfftfreq(len(y), 1 / FS)

def has_partial(sp, f, hz, tol=0.012, rel=0.08):
    m = (f > hz * (1 - tol)) & (f < hz * (1 + tol))
    return sp[m].max() > rel * sp.max()

def t_supersaw():
    f0 = C1 * 2 ** (614 * 5 / 1024) * 0.9966
    x, st, _ = run("supersaw", 1.5, "0:a0=0", "0:a1=0", "0:a2=614", wav=uniq("ss0.wav"))
    sp, f = spectrum(seg(x, 0.4, 1.5))
    check("supersaw: P3 CCW is one saw at the pitch", abs(f[np.argmax(sp)] / f0 - 1) < 0.01 and all(has_partial(sp, f, f0 * k, rel=0.5 / k / 2) for k in (2, 3, 4))
          and np.ptp(seg(x, 0.4, 1.5)) > 240, "%.1f Hz" % f[np.argmax(sp)])
    check("supersaw: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    def width(a1):
        x, _, _ = run("supersaw", 2.5, "0:a0=1023", f"0:a1={a1}", "0:a2=614", wav=uniq(f"ssw{a1}.wav"))
        sp, f = spectrum(seg(x, 0.4, 2.5)); m = (f > f0 * 0.9) & (f < f0 * 1.1)
        p = sp[m] ** 2; c = (p * f[m]).sum() / p.sum()
        return np.sqrt((p * (f[m] - c) ** 2).sum() / p.sum()) / f0
    w0, w1, w2 = width(0), width(400), width(1023)
    check("supersaw: P2 spreads the five saws", w0 < 0.002 and w0 < w1 < w2 and 0.012 < w2 < 0.04, "spread %.2f / %.2f / %.2f %% of pitch" % (100 * w0, 100 * w1, 100 * w2))
    x, _, _ = run("supersaw", 1.2, "0:a0=1023", "0:a1=600", "0:a2=614", "500:g=1", "520:g=0", "800:g=1", "820:g=0", wav=uniq("sss.wav"))
    a = x[int(0.5 * FS):][:3200].astype(int); b = x[int(0.8 * FS):][:3200].astype(int)
    d = min(np.abs(a[8 + k:8 + k + 2500] - b[8:8 + 2500]).max() for k in range(-6, 7))
    check("supersaw: IN3 restarts the saws in phase", d <= 2, "max difference %d LSB between two retriggered attacks" % d)

def t_vowel():
    def env(a1, a0=512, a2=205):
        x, st, _ = run("vowel", 2.0, f"0:a0={a0}", f"0:a1={a1}", f"0:a2={a2}", wav=uniq(f"vw{a1}_{a0}_{a2}.wav"))
        sp, f = spectrum(seg(x, 0.4, 2.0))
        return sp, f, x, st
    f0 = C1 * 2 ** (409 * 5 / 1024) * 0.9966
    sp, f, x, st = env(0, a2=409)
    P = period(seg(x, 0.5, 1.9))
    check("vowel: pitch follows IN1", abs(1200 * np.log2(FS / P / f0)) < 15, "%.1f Hz" % (FS / P))
    check("vowel: ISR fits", st["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    # at a low pitch (65 Hz) the harmonics sample the formant shape densely: the strongest
    # harmonic below / above the midpoint of the two formants must sit on each formant
    ok = True; detail = []
    for a1, name, want in ((0, "A", (730, 1090)), (256, "E", (530, 1840)), (512, "I", (270, 2290)), (768, "O", (570, 840)), (1023, "U", (300, 870))):
        sp, f, _, _ = env(a1)
        mid = (want[0] * want[1]) ** 0.5
        lo = f[np.argmax(np.where((f > 120) & (f < mid), sp, 0))]; hi = f[np.argmax(np.where((f >= mid) & (f < 3500), sp, 0))]
        good = abs(lo - want[0]) < 75 + 0.08 * want[0] and abs(hi - want[1]) < 75 + 0.08 * want[1]
        ok &= good; detail.append("%s %.0f/%.0f" % (name, lo, hi))
    check("vowel: P2 sets the two formants of A E I O U", ok, ", ".join(detail) + " Hz")
    c = []
    for a0 in (0, 512, 1023):
        sp, f, _, _ = env(0, a0, a2=409); c.append((sp ** 2 * f).sum() / (sp ** 2).sum())
    check("vowel: P3 shifts the formants down and up", c[0] < 0.75 * c[1] and c[2] > 1.3 * c[1], "centroid %.0f / %.0f / %.0f Hz" % tuple(c))
    # IN3 is a CV added to P3: the same sum gives the same voice, and it stops at the top of the range
    def cen(a0, a3):
        x, _, _ = run("vowel", 2.0, f"0:a0={a0}", "0:a1=0", "0:a2=409", f"0:a3={a3}", wav=uniq(f"vwcv{a0}_{a3}.wav"))
        sp, f = spectrum(seg(x, 0.4, 2.0)); return (sp ** 2 * f).sum() / (sp ** 2).sum()
    d = [cen(0, 512), cen(0, 1023), cen(300, 212), cen(1023, 1023)]
    check("vowel: IN3 adds to P3 as a size CV", abs(d[0] / c[1] - 1) < 0.03 and abs(d[1] / c[2] - 1) < 0.03 and abs(d[2] / c[1] - 1) < 0.03 and abs(d[3] / c[2] - 1) < 0.03,
          "centroid %.0f / %.0f / %.0f / %.0f Hz against P3 alone %.0f / %.0f" % (d[0], d[1], d[2], d[3], c[1], c[2]))

def t_vowel2():
    # VOWEL 2: the formants of "A" (730 / 1090 Hz at C3) move with the pitch
    ok = True; detail = []
    for a2, k in ((409, 1.0), (205, 0.5), (103, 0.5 ** 1.5)):
        x, st, _ = run("vowel2", 2.0, "0:a0=512", "0:a1=0", f"0:a2={a2}", wav=uniq(f"v2{a2}.wav"))
        sp, f = spectrum(seg(x, 0.4, 2.0))
        want = (730 * k, 1090 * k); mid = (want[0] * want[1]) ** 0.5; f0 = C1 * 2 ** (a2 * 5 / 1024)
        lo = f[np.argmax(np.where((f > 1.5 * f0) & (f < mid), sp, 0))]; hi = f[np.argmax(np.where((f >= mid) & (f < 3 * want[1]), sp, 0))]
        ok &= abs(lo - want[0]) < 0.6 * f0 + 0.08 * want[0] and abs(hi - want[1]) < 0.6 * f0 + 0.08 * want[1]
        detail.append("%.0f/%.0f at %.0f Hz" % (lo, hi, f0))
    check("vowel 2: formants follow the pitch (730/1090 Hz at C3)", ok, ", ".join(detail))
    P = period(seg(x, 0.5, 1.9))
    check("vowel 2: pitch follows IN1", abs(1200 * np.log2(FS / P / (C1 * 2 ** (103 * 5 / 1024) * 0.9966))) < 25, "%.1f Hz" % (FS / P))
    x, _, _ = run("vowel2", 1.0, "0:a0=1023", "0:a1=512", "0:a2=1023", wav=uniq("v2top.wav"))
    check("vowel 2: still sounds at the very top (formant rates clamp instead of wrapping)", np.ptp(seg(x, 0.4, 1.0)) > 60)

CHORDS = {"major": (5, [-12, 0, 4, 7, 12]), "minor 9": (9, [0, 3, 7, 10, 14]), "dominant 7": (7, [-12, 0, 4, 7, 10])}
def t_chord():
    f0 = C1 * 2 ** (614 * 5 / 1024) * 0.9966
    for name, (zone, semis) in CHORDS.items():
        a1 = int((zone + 0.5) * 1024 / 12)
        x, st, _ = run("chord", 2.0, "0:a0=0", f"0:a1={a1}", "0:a2=614", wav=uniq(f"ch{zone}.wav"))
        sp, f = spectrum(seg(x, 0.4, 2.0))
        want = all(has_partial(sp, f, f0 * 2 ** (n / 12)) for n in semis)
        others = [n for n in range(-12, 16) if all(abs(n - q) > 0 for q in semis)]
        none = not any(has_partial(sp, f, f0 * 2 ** (n / 12), tol=0.008, rel=0.3) for n in others)
        check("chord: %s has exactly its notes" % name, want and none, "semitones " + " ".join(str(n) for n in semis))
    check("chord: ISR fits", st["audio_isr_max"] < 420 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    c = []
    for a0 in (100, 380, 640, 900):                 # sine, triangle, saw, square
        x, _, _ = run("chord", 1.2, f"0:a0={a0}", "0:a1=469", "0:a2=409", wav=uniq(f"chw{a0}.wav"))
        y = seg(x, 0.4, 1.2); c.append(centroid(y)); pp = np.ptp(y)
    check("chord: P3 picks sine, triangle, saw, square", c[0] < c[1] < c[2] and c[0] < c[3] and c[2] > 2 * c[0] and pp > 100,
          "centroid %.0f / %.0f / %.0f / %.0f Hz" % tuple(c))
    # inversion: one trigger lifts the root an octave (major, sine)
    x, _, _ = run("chord", 2.4, "0:a0=0", "0:a1=469", "0:a2=614", "1300:g=1", "1320:g=0", wav=uniq("chi.wav"))
    spa, f = spectrum(seg(x, 0.4, 1.25)); spb, _ = spectrum(seg(x, 1.4, 2.25))
    def lvl(sp, hz): m = (f > hz * 0.988) & (f < hz * 1.012); return sp[m].max() / sp.max()
    check("chord: IN3 steps the inversion", lvl(spa, f0) > 0.3 and lvl(spb, f0) < 0.08 and lvl(spb, f0 * 2) > 0.3,
          "root %.2f -> %.2f, octave %.2f -> %.2f" % (lvl(spa, f0), lvl(spb, f0), lvl(spa, f0 * 2), lvl(spb, f0 * 2)))

def t_chord_variants():
    f0 = C1 * 2 ** (614 * 5 / 1024) * 0.9966
    def notes_ok(mode, zone, semis, a0):
        x, st, _ = run(mode, 2.0, f"0:a0={a0}", "0:a1=%d" % int((zone + 0.5) * 1024 / 12), "0:a2=614", wav=uniq(f"cv{mode}{zone}.wav"))
        sp, f = spectrum(seg(x, 0.4, 2.0))
        want = all(has_partial(sp, f, f0 * 2 ** (n / 12)) for n in semis)
        others = [n for n in range(-12, 22) if all(abs(n - q) > 0 for q in semis)]
        return want and not any(has_partial(sp, f, f0 * 2 ** (n / 12), tol=0.008, rel=0.3) for n in others), st
    # CHORD 2: the second set of twelve chords
    for name, zone, semis in (("fourths", 1, [0, 5, 10, 15, 20]), ("minor add 9", 3, [-12, 0, 3, 7, 14]), ("whole tones", 10, [0, 2, 4, 6, 8])):
        ok, _ = notes_ok("chord2", zone, semis, 0)
        check("chord 2: %s has exactly its notes" % name, ok, "semitones " + " ".join(str(n) for n in semis))
    # WAVECHORD: CHORD's own chords; P3 picks a WAVEGRAINS table (table 8 is its sine)
    ok, st = notes_ok("wavechord", 5, [-12, 0, 4, 7, 12], int(8.5 * 32))
    check("wavechord: plays CHORD's chords (major, with the sine table)", ok)
    check("wavechord: ISR fits", st["audio_isr_max"] < 420 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    c = []
    for tab in (8, 16, 0):                          # sine, saw, square
        x, _, _ = run("wavechord", 1.2, "0:a0=%d" % int((tab + 0.5) * 32), "0:a1=469", "0:a2=409", wav=uniq(f"cvw{tab}.wav"))
        y = seg(x, 0.4, 1.2); c.append(centroid(y)); pp = np.ptp(y)
    check("wavechord: P3 picks the wavetable", c[1] > 1.5 * c[0] and c[2] > 1.5 * c[0] and pp > 100, "centroid %.0f (sine) / %.0f (saw) / %.0f (square) Hz" % tuple(c))

def t_clapbell():
    x, st, _ = run("clapbell", 1.5, "0:a0=500", "0:a1=100", "0:a2=600", "300:g=1", "320:g=0", wav=uniq("clap.wav"))
    check("clap: silent until triggered, decays to silence", np.ptp(seg(x, 0.15, 0.299)) == 0 and np.ptp(seg(x, 0.3, 0.4)) > 120 and np.ptp(seg(x, 1.3, 1.5)) <= 2)
    check("clapbell: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    e = envelope(x[int(0.3 * FS):int(0.36 * FS)], 31)          # 1 ms steps
    sm = np.convolve(e, np.ones(3) / 3, "same")
    dips = [i for i in range(2, len(sm) - 2) if sm[i] < sm[i - 2] * 0.6 and sm[i] < sm[i + 2] * 0.6]
    groups = 1 + sum(1 for a, b in zip(dips, dips[1:]) if b - a > 3) if dips else 0
    check("clap: three bursts before the tail", groups in (2, 3), "%d gaps in the first 60 ms" % groups)
    sp, f = spectrum(seg(x, 0.3, 0.6))
    check("clap: noise, not a tone", sp.max() ** 2 / (sp ** 2).sum() < 0.03)
    x, _, _ = run("clapbell", 1.5, "0:a0=400", "0:a1=700", "0:a2=512", "300:g=1", "320:g=0", wav=uniq("bell.wav"))
    sp, f = spectrum(seg(x, 0.3, 0.6))
    lo = f[np.argmax(np.where((f > 400) & (f < 650), sp, 0))]
    hi = f[np.argmax(np.where((f > 650) & (f < 1000), sp, 0))]
    check("cowbell: two square tones about a fifth apart", has_partial(sp, f, lo, rel=0.15) and has_partial(sp, f, hi, rel=0.15)
          and 1.4 < hi / lo < 1.6 and np.ptp(seg(x, 0.3, 0.4)) > 120 and np.ptp(seg(x, 1.3, 1.5)) <= 2, "%.0f Hz and %.0f Hz (ratio %.2f)" % (lo, hi, hi / lo))

def t_bytebeat():
    outs = []
    for z in range(8):
        a1 = int((z + 0.5) * 128)
        x, st, _ = run("bytebeat", 3.0, "0:a0=600", f"0:a1={a1}", "0:a2=512", wav=uniq(f"bb{z}.wav"))
        outs.append(seg(x, 0.3, 3.0))
    alive = [len(np.unique(o)) > 8 and o.std() > 8 for o in outs]
    distinct = all(not np.array_equal(outs[i], outs[j]) for i in range(8) for j in range(i))
    check("bytebeat: all eight formulas make sound and differ", all(alive) and distinct, "std " + " ".join("%.0f" % o.std() for o in outs))
    check("bytebeat: ISR fits", st["audio_isr_max"] < 400, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    def changes(a2):
        x, _, _ = run("bytebeat", 1.5, "0:a0=600", "0:a1=200", f"0:a2={a2}", wav=uniq(f"bbs{a2}.wav"))
        return np.count_nonzero(np.diff(seg(x, 0.5, 1.5).astype(int)))
    c0, c1 = changes(0), changes(1023)
    check("bytebeat: P1 sets the speed", c1 > 4 * c0, "%d vs %d output changes per second" % (c0, c1))
    x, _, _ = run("bytebeat", 1.4, "0:a0=600", "0:a1=200", "0:a2=512", "500:g=1", "520:g=0", "900:g=1", "920:g=0", wav=uniq("bbr.wav"))
    a = x[int(0.5 * FS):][:9200].astype(int); b = x[int(0.9 * FS):][:9200].astype(int)
    d = min(np.abs(a[12 + k:12 + k + 8000] - b[12:12 + 8000]).max() for k in range(-8, 9))
    check("bytebeat: IN3 restarts the tune", d == 0)
    x2, _, _ = run("bytebeat", 3.0, "0:a0=200", "0:a1=200", "0:a2=512", wav=uniq("bbp.wav"))
    check("bytebeat: P3 changes the tune", not np.array_equal(seg(x2, 0.3, 3.0), outs[1]))

def t_ports():
    """PWM-SAW, TRI-SHAPE, WEST COAST, WAVEGRAINS in our layout: pitch on IN1, timbre on P2 / IN2 and P3"""
    for m in ("pwmsaw", "trishape", "westcoast", "wavegrains"):
        worst = 0
        for a2 in (205, 409, 614, 818):
            x, st, _ = run(m, 1.4, "0:a0=300", "0:a1=300", f"0:a2={a2}", wav=uniq(f"po{m}{a2}.wav"))
            f = FS / period(seg(x, 0.5, 1.3))
            worst = max(worst, abs(1200 * np.log2(f / (C1 * 2 ** (a2 * 5 / 1024)))))
        check("%s: 1 V/oct on IN1" % m, worst < 15, "worst error %.1f cents" % worst)
        check("%s: ISR fits" % m, st["audio_isr_max"] < 400 and st["isr_load"] < 75, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
        check("%s: uses the output range" % m, np.ptp(seg(x, 0.5, 1.3)) > 150, "p-p %d" % np.ptp(seg(x, 0.5, 1.3)))
        def spec(a0, a1):
            x, _, _ = run(m, 1.0, f"0:a0={a0}", f"0:a1={a1}", "0:a2=409", wav=uniq(f"ps{m}{a0}_{a1}.wav"))
            sp, f = spectrum(seg(x, 0.4, 1.0)); return sp / sp.sum()
        base, k2, k3 = spec(100, 100), spec(100, 900), spec(900, 100)
        check("%s: knob 2 and knob 3 each change the sound" % m, np.abs(base - k2).sum() > 0.2 and np.abs(base - k3).sum() > 0.2,
              "spectral change %.2f and %.2f" % (np.abs(base - k2).sum(), np.abs(base - k3).sum()))
        x, _, _ = run(m, 1.2, "0:a0=300", "0:a1=300", "0:a2=409", "500:g=1", "520:g=0", "800:g=1", "820:g=0", wav=uniq(f"py{m}.wav"))
        a = x[int(0.5 * FS):][:3200].astype(int); b = x[int(0.8 * FS):][:3200].astype(int)
        d = min(np.mean(np.abs(a[8 + k:8 + k + 2500] - b[8:8 + 2500]) > 2) for k in range(-6, 7))
        if m != "pwmsaw":          # its noise generator is not restarted
            check("%s: IN3 restarts the cycle" % m, d < 0.01, "%.1f %% of samples differ between two restarts" % (100 * d))
    # the wavetable landmarks: table 0 is a square, table 16 (noon) a saw
    x, _, _ = run("wavegrains", 1.0, "0:a0=10", "0:a1=0", "0:a2=409", wav=uniq("wgsq.wav"))
    y = seg(x, 0.5, 1.0)
    check("wavegrains: first table is a square", set(np.unique(y)) <= {0, 255} or len(np.unique(y)) <= 3)
    x, _, _ = run("wavegrains", 1.0, "0:a0=528", "0:a1=0", "0:a2=409", wav=uniq("wgsaw.wav"))
    check("wavegrains: table at noon is a 16-step saw", len(np.unique(seg(x, 0.5, 1.0))) == 16)

# ---------------------------------------------------------------------- 909
def rom(fn, start, n):
    import wave
    w = wave.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "tr909_src", fn))
    b = np.frombuffer(w.readframes(w.getnframes()), dtype=np.uint8)[start:start + n].astype(int)
    return np.minimum(63, (b + 2) >> 2) * 4 - 128

def t_909():
    src = {"closed hat": rom("r909hh.wav", 24576, 3584), "open hat": rom("r909hh.wav", 0, 8192),
           "ride": rom("r909rd.wav", 0, 4608), "crash": rom("r909cr.wav", 0, 5120)}
    names = list(src)
    ok, detail = True, []
    for z, name in enumerate(names):
        sel = 128 + 256 * z
        x, st, _ = run("cym", 1.6, "0:a0=512", "0:a1=1020", f"0:a2={sel}", "300:g=1", "320:g=0", wav=uniq(f"cy{z}.wav"))
        t0 = int(0.3 * FS)
        y = x[t0:t0 + 700].astype(float) - 128
        best = {}
        for n2 in names:
            ref = src[n2][:500].astype(float)
            best[n2] = max(np.corrcoef(y[l:l + 500], ref)[0, 1] for l in range(15, 70))
        got = max(best, key=best.get)
        detail.append("%s %.3f" % (name, best[name]))
        if got != name or best[name] < 0.97: ok = False
        if name == "closed hat":
            check("909: closed hat is a one-shot", np.ptp(seg(x, 0.5, 1.6)) == 0 and np.ptp(seg(x, 0.15, 0.299)) == 0)
        if name == "open hat":
            check("909: looped sounds sustain when held", seg(x, 1.2, 1.6).std() > 8, "rms %.0f a second after the hit" % seg(x, 1.2, 1.6).std())
            check("909: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    check("909: P1 picks the sound and it matches the ROM data", ok, "correlation " + ", ".join(detail))
    x, _, _ = run("cym", 1.2, "0:a0=512", "0:a1=350", "0:a2=900", "300:g=1", "320:g=0", wav=uniq("cyd.wav"))
    check("909: P2 sets decay", seg(x, 0.3, 0.33).std() > 15 and np.ptp(seg(x, 1.0, 1.2)) <= 2)
    cs = []
    for a0 in (0, 512, 1023):
        x, _, _ = run("cym", 0.7, f"0:a0={a0}", "0:a1=1020", "0:a2=900", "300:g=1", "320:g=0", wav=uniq(f"cyt{a0}.wav"))
        cs.append(centroid(seg(x, 0.32, 0.45)))
    check("909: P3 tunes it down and up", cs[0] < 0.75 * cs[1] and cs[2] > 1.15 * cs[1], "centroid %.0f / %.0f / %.0f Hz" % tuple(cs))
    # sound follows a CV that changes together with the trigger; a closed hat chokes an open one
    x, _, _ = run("cym", 1.2, "0:a0=512", "0:a1=1020", "0:a2=400", "300:g=1", "320:g=0", "600:a2=100", "600:g=1", "620:g=0", wav=uniq("cych.wav"))
    y = x[int(0.6 * FS):][:700].astype(float) - 128
    c = max(np.corrcoef(y[l:l + 500], src["closed hat"][:500])[0, 1] for l in range(15, 70))
    check("909: CV stepped with the trigger selects the new sound", c > 0.97, "correlation %.3f" % c)
    check("909: closed hat chokes the open hat", seg(x, 0.4, 0.59).std() > 8 and np.ptp(seg(x, 0.8, 1.2)) == 0)

# -------------------------------------------------------------------- chaos
def t_chaos_basic():
    x, st, _ = run("chaos", 8.0, "0:a0=0", "0:a1=700", "0:a2=1000", wav=uniq("c1.wav"))
    y = seg(x, 0.3, 8.0).astype(float)
    pos = np.mean(y > 128)
    sp = np.abs(np.fft.rfft((y - y.mean()) * np.hanning(len(y)))) ** 2
    peak = sp.max() / sp.sum()
    check("chaos: orbit visits both lobes", 0.2 < pos < 0.8 and y.std() > 20, "x>0 %.0f%% of the time, std %.0f" % (100 * pos, y.std()))
    check("chaos: broadband (not periodic)", peak < 0.05, "strongest bin holds %.1f%% of the power" % (100 * peak))
    check("chaos: ISR fits", st["audio_isr_max"] < 450 and st["isr_load"] < 80, "max %d cycles, load %.0f%%" % (st["audio_isr_max"], st["isr_load"]))
    check("chaos: no dropped samples", st["samples"] > 8.0 * FS - 30 and st["period_max"] < 1020,
          "longest gap between audio interrupts %d cycles (510 nominal)" % st["period_max"])
    def zc(a2, secs):
        x, _, _ = run("chaos", secs, "0:a0=0", "0:a1=700", f"0:a2={a2}", wav=uniq(f"cz{a2}.wav"))
        y = seg(x, 0.3, secs).astype(int)
        side = np.where(y > 160, 1, np.where(y < 96, -1, 0))        # lobe, with hysteresis
        side = side[side != 0]
        return np.sum((side[1:] == 1) & (side[:-1] == -1)) / (secs - 0.3)
    hi, lo = zc(1000, 6.0), zc(800, 30.0)       # 200 counts = 2.81 octaves = x7
    check("chaos: P1 sets the speed exponentially", 4 < hi / max(lo, 1e-9) < 12, "%.1f vs %.1f lobe switches/s" % (hi, lo))

def t_chaos_rho_reset():
    x, _, _ = run("chaos", 3.0, "0:a0=0", "0:a1=0", "0:a2=1000", wav=uniq("cr0.wav"))
    check("chaos: low rho spirals into a fixed point", np.ptp(seg(x, 2.5, 3.0)) <= 3 and np.ptp(seg(x, 0.1, 0.4)) > 20,
          "p-p %d early, %d late" % (np.ptp(seg(x, 0.1, 0.4)), np.ptp(seg(x, 2.5, 3.0))))
    # rho = 15, beta = 2.625: x* = +-sqrt(beta (rho - 1)) = +-6.06; output gain there is 120 LSB per 12.65 units
    rest = abs(float(np.mean(seg(x, 2.5, 3.0))) - 128) * 12.65 / 120
    check("chaos: fixed point sits where Lorenz says", abs(rest - 6.06) < 0.35, "|x*| = %.2f (theory 6.06)" % rest)
    x, _, _ = run("chaos", 2.0, "0:a0=0", "0:a1=700", "0:a2=950", "600:g=1", "620:g=0", "1200:g=1", "1220:g=0", wav=uniq("crr.wav"))
    a = x[int(0.6 * FS) + 4:][:12000].astype(int); b = x[int(1.2 * FS) + 4:][:12000].astype(int)
    best = min(np.abs(a[s:s + 11000] - b[:11000]).max() for s in range(0, 8))
    check("chaos: IN3 trigger restarts the same orbit", best <= 2, "max difference %d LSB over 350 ms" % best)
    x, _, _ = run("chaos", 4.0, "0:a0=0", "0:a1=1023", "0:a2=1023", wav=uniq("cmax.wav"))
    y = seg(x, 0.3, 4.0).astype(float)
    sp = np.abs(np.fft.rfft((y - y.mean()) * np.hanning(len(y)))) ** 2
    check("chaos: still chaotic at maximum speed and rho", y.std() > 25 and sp.max() / sp.sum() < 0.05,
          "std %.0f, strongest bin %.1f%%" % (y.std(), 100 * sp.max() / sp.sum()))
    worst = 0
    for a1 in (0, 100, 200):                    # the origin must never trap the orbit for good
        x, _, _ = run("chaos", 3.0, "0:a0=0", f"0:a1={a1}", "0:a2=900", wav=uniq(f"cor{a1}.wav"))
        worst = max(worst, np.sum(np.abs(seg(x, 2.0, 3.0).astype(int) - 128) < 8))
    check("chaos: low rho settles on a lobe, not at the origin", worst == 0)

def t_chaos_range():
    worst = (999, ""); clip = 0
    for a1 in (350, 700, 1023):
        for a0, axis in ((0, "x"), (340, "y"), (681, "z")):
            x, _, _ = run("chaos", 6.0, f"0:a0={a0}", f"0:a1={a1}", "0:a2=1000", wav=uniq(f"crg{a1}_{a0}.wav"))
            y = seg(x, 0.5, 6.0)
            pp = int(np.ptp(y)); clip = max(clip, float(np.mean((y <= 1) | (y >= 254))))
            if pp < worst[0]: worst = (pp, "%s at P2 %d %%" % (axis, a1 * 100 // 1023))
    check("chaos: every axis fills the output range at any P2", worst[0] >= 190 and clip < 0.02,
          "smallest swing %d of 255 (%s), worst clipping %.2f %% of samples" % (worst[0], worst[1], 100 * clip))

def t_chaos_output_modes():
    x, _, _ = run("chaos", 2.0, "0:a0=511", "0:a1=700", "0:a2=900", wav=uniq("cy.wav"))
    check("chaos: y/z morph zone is alive", seg(x, 0.3, 2.0).std() > 10)
    x, _, _ = run("chaos", 3.0, "0:a0=900", "0:a1=700", "0:a2=900", wav=uniq("csh.wav"))
    y = seg(x, 0.5, 3.0).astype(int)
    jumps = np.where(np.abs(np.diff(y)) > 2)[0]
    gaps = np.diff(jumps) / FS
    check("chaos: P3 top zone = stepped sample & hold", 5 < len(jumps) < 2000 and np.median(gaps) > 0.002,
          "%d steps, median hold %.1f ms" % (len(jumps), 1000 * np.median(gaps)))

# ------------------------------------------------------------ mode select
def beeps_before(x, t_end, window=1.2):
    y = np.abs(seg(x, t_end - window, t_end).astype(int) - 128)
    e = y[:len(y) // 157 * 157].reshape(-1, 157).max(axis=1) > 20
    return int(np.sum(e[1:] & ~e[:-1]) + e[0])

def beeps_ended(x, t0, t1):
    """beeps finishing between t0 and t1 (a beep cut short by a new choice never finishes)"""
    y = np.abs(seg(x, t0, t1).astype(int) - 128)
    e = y[:len(y) // 157 * 157].reshape(-1, 157).max(axis=1) > 20
    return int(np.sum(~e[1:] & e[:-1]))

NMODES = len(DEFAULT_MODES.split())
def knob_for(window, pos=0.5):
    """P3 reading that sits at `pos` (0..1) inside window `window` (0-based) of a bank"""
    return int((window + pos) * 1024 / BANK)

BANK = 8
def beep_groups(x, t0, t1):
    """(low, high) beeps that finish between t0 and t1, told apart by the pitch of their last 30 ms
    (a beep already sounding when the choice changes carries on at the new pitch)"""
    y = seg(x, t0, t1).astype(int) - 128
    on = np.abs(y) > 10
    w = 40; act = np.convolve(on, np.ones(w), "same") > 0
    dn = np.where(np.diff(act.astype(int)) == -1)[0]
    lo = hi = 0
    n = int(0.03 * FS)
    for e in dn:
        b = y[max(0, e - 20 - n):e - 20]
        if len(b) < n // 2: continue
        f = np.sum((b[1:] >= 0) & (b[:-1] < 0)) / (len(b) / FS)
        if 350 < f < 560: lo += 1
        elif 700 < f < 1100: hi += 1
    return lo, hi

def announce(mode_index):
    """beeps expected for a 0-based mode position: (low beeps, high beeps); the bank is not beeped"""
    return (0, mode_index % BANK + 1)

def t_boot_no_change():
    ee = ee_file(None, "blank.bin")
    x, _, e = run(None, 4.0, "0:a0=1020", "0:a1=130", "0:a2=409", ee=ee, wav=uniq("b0.wav"))
    check("boot: untouched P3 never writes the EEPROM", e[0] == 0xFF and e[1] == 0xFF)
    first = DEFAULT_MODES.split()[0]
    check("boot: blank EEPROM starts the first mode in the list (%s), which sounds at once" % first, np.ptp(seg(x, 0.5, 4.0)) > 100)
    # there is no power-up gesture: knob 3 turned right after power-up, or later, is just knob 3
    for tag, mv in (("early", "500-560:a0=100~900"), ("late", "3500-4000:a0=100~900")):
        ee = ee_file("terrain", tag + ".bin")
        x, _, e = run(None, 6.0, "0:a0=100", "0:a1=0", "0:a2=409", mv, ee=ee, wav=uniq("b1%s.wav" % tag))
        f = freq(seg(x, 5.0, 6.0))
        check("boot: knob 3 turned %s after power-up is just knob 3" % tag, e[1] == 5 and abs(f - C1 * 4) < 3 and np.ptp(seg(x, 1.0, 6.0)) > 200)

def bursts(x, t0, t1):
    """tones finishing between t0 and t1 as (frequency, seconds) pairs"""
    y = seg(x, t0, t1).astype(int) - 128
    on = np.abs(y) > 10
    act = np.convolve(on, np.ones(40), "same") > 0
    d = np.diff(act.astype(int)); up = np.where(d == 1)[0]; dn = np.where(d == -1)[0]
    out = []
    for e in dn:
        u = up[up < e]
        st = u[-1] if len(u) else 0
        b = y[max(st, e - 20 - int(0.03 * FS)):e - 20]
        if len(b) < 200: continue
        out.append((np.sum((b[1:] >= 0) & (b[:-1] < 0)) / (len(b) / FS), (e - st) / FS))
    return out

NBANKS = (NMODES + BANK - 1) // BANK
TERR = DEFAULT_MODES.split().index("terrain") if "terrain" in DEFAULT_MODES.split() else 0   # its place in bank 1
def bank_knob(b): return int((b + 0.5) * 1024 / NBANKS)
def heard(x, t0, t1):
    """(bank tones as bank numbers, number of count beeps) between t0 and t1"""
    bs = bursts(x, t0, t1)
    tones = [int(round(np.log2(f / 330.0))) for f, dur in bs if dur > 0.15]
    return tones, sum(1 for f, dur in bs if dur < 0.12 and 700 < f < 1100)

def shake(t_end, first="hi", n=6, step=200, lo=100, hi=900):
    """knob 3 jumping between its outer quarters: n arrivals `step` ms apart, the last at t_end ms"""
    v = (hi, lo) if first == "hi" else (lo, hi)
    return ["%d:a0=%d" % (t_end - (n - 1 - i) * step, v[i % 2]) for i in range(n)]

SEL = ["0:a0=30"] + shake(3000) + ["3060:a0=600"]    # soon after power-up: knob 3 shaken, then left mid-travel
def is_terrain(y, f0):
    """TERRAIN at this pitch: loud, and all strong partials are multiples of f0 (the fold can bury the fundamental)"""
    sp, f = spectrum(y)
    strong = f[sp > 0.3 * sp.max()]
    return np.ptp(y) > 60 and len(strong) > 0 and np.all(np.abs(strong / f0 - np.round(strong / f0)) < 0.06)

def t_boot_select():
    names = DEFAULT_MODES.split()
    f_terr = C1 * 2 ** ((bank_knob(0) - 1) * 5 / 1024)    # in TERRAIN knob 1 is pitch
    ee = ee_file(None, "sel.bin")
    x, _, e = run(None, 8.5, *SEL, "0:a1=%d" % knob_for(TERR), "0:a2=%d" % bank_knob(0), "6000:a0=0", ee=ee, wav=uniq("b2.wav"))
    check("select: knob 1 left + knob 2 on TERRAIN's window + knob 3 to CCW stores it", e[0] == 0x48 and e[1] == MODES["terrain"], "eeprom %02x %02x" % (e[0], e[1]))
    tones, count = heard(x, 3.07, 5.95)
    check("select: announced by a low bank tone and its number of beeps", tones == [0] and count == TERR + 1, "bank tones %s, %d beeps" % (tones, count))
    check("select: the chosen mode starts when knob 3 reaches CCW", is_terrain(seg(x, 6.5, 8.5), f_terr) and np.ptp(seg(x, 6.1, 6.3)) > 60)
    x, _, e2 = run(None, 2.0, "0:a0=300", "0:a1=600", "0:a2=%d" % bank_knob(0), ee=ee, wav=uniq("b3.wav"))
    check("select: mode persists over a power cycle", e2[1] == MODES["terrain"] and is_terrain(seg(x, 0.5, 2.0), f_terr))
    ee = ee_file(None, "last.bin")
    x, _, e = run(None, 8.5, *SEL, "0:a1=1010", "0:a2=%d" % bank_knob(NBANKS - 1), "7000:a0=0", ee=ee, wav=uniq("b9.wav"))
    tones, count = heard(x, 3.07, 6.95)
    check("select: knobs 1 and 2 fully CW select the last mode (%d, %s)" % (NMODES, names[-1]),
          e[1] == MODES[names[-1]] and tones == [NBANKS - 1] and count == (NMODES - 1) % BANK + 1, "mode id %d, bank tones %s, %d beeps" % (e[1], tones, count))
    # a shake that ends on the CCW end stop must not count as a confirmation
    ee = ee_file("fm", "acc.bin")
    x, _, e = run(None, 7.5, "0:a0=600", *shake(3000, lo=0), "0:a1=%d" % knob_for(TERR), "0:a2=%d" % bank_knob(0), ee=ee, wav=uniq("b5.wav"))
    check("select: a shake ending fully CCW does not confirm anything", e[1] == MODES["fm"])

RT = ["0:a0=100"] + shake(6500) + ["6560:a0=600"]   # running: knob 3 shaken, then left mid-travel
def t_runtime_select():
    names = DEFAULT_MODES.split()
    f_terr = C1 * 2 ** ((bank_knob(0) - 1) * 5 / 1024)
    ee = ee_file("fm", "rt.bin")
    x, _, e = run(None, 11.0, *RT, "0:a1=%d" % knob_for(TERR), "0:a2=%d" % bank_knob(0), "9000:a0=0", ee=ee, wav=uniq("rt.wav"))
    tones, count = heard(x, 6.59, 8.95)
    check("runtime select: shake knob 3, choose, knob 3 to CCW -> stored and running",
          e[1] == MODES["terrain"] and is_terrain(seg(x, 9.5, 11.0), f_terr) and tones == [0] and count == TERR + 1,
          "eeprom id %d, bank tones %s, %d beeps" % (e[1], tones, count))
    # once confirmed, knob 3 is an ordinary control again; only another shake reopens the selection
    ee = ee_file("fm", "rte.bin")
    # FM-LOCK is the target: it stays silent without triggers, so any tone heard later is the selection screen
    fl = names.index("fmlock")
    x, _, e = run(None, 26.0, *RT, "0:a1=%d" % knob_for(fl % BANK), "0:a2=%d" % bank_knob(fl // BANK), "9000:a0=0",
                  "13000-13060:a0=0~700", "15000:a0=300",                   # ordinary turns: must stay in the mode
                  *shake(20500), "20560:a0=800",                            # a second shake: opens again
                  ee=ee, wav=uniq("rte.wav"))
    quiet_after_confirm = heard(x, 12.9, 19.4)
    reopened = heard(x, 20.5, 24.0)
    check("runtime select: after confirming, ordinary knob 3 turns do not reopen it",
          e[1] == MODES["fmlock"] and quiet_after_confirm == ([], 0), "tones heard afterwards: %s" % (quiet_after_confirm,))
    check("runtime select: a second shake opens it again", reopened[0] == [fl // BANK] and reopened[1] == fl % BANK + 1, "bank tones %s, %d beeps" % reopened)
    # turning knob 2, then knob 1, re-announces
    ee = ee_file("fm", "rtc.bin")
    x, _, e = run(None, 13.0, *RT, "0:a1=%d" % knob_for(1), "0:a2=%d" % bank_knob(0), "8000-8060:a1=%d~%d" % (knob_for(1), knob_for(3)),
                  "9500-9560:a2=%d~%d" % (bank_knob(0), bank_knob(NBANKS - 1)), "12000:a0=0", ee=ee, wav=uniq("rtc.wav"))
    h1, h2, h3 = heard(x, 6.59, 7.95), heard(x, 8.08, 9.45), heard(x, 9.58, 11.95)
    want = min((NBANKS - 1) * BANK + 3, NMODES - 1)
    check("runtime select: knob 2 re-counts, knob 1 sounds the bank tone and re-counts",
          h1 == ([0], 2) and h2 == ([], 4) and h3 == ([NBANKS - 1], want % BANK + 1) and e[1] == MODES[names[want]],
          "heard %s, %s, %s; ended on %s" % (h1, h2, h3, names[want]))
    # abandoned: no change for 15 s -> the previous mode resumes, nothing stored
    ee = ee_file("fm", "rtd.bin")
    x, _, e = run(None, 24.0, "0:a0=1020", *shake(6500, first="lo"), "7000:a0=1020", "0:a1=130", "0:a2=409", ee=ee, wav=uniq("rtd.wav"))
    check("runtime select: untouched for 15 s, it closes and the previous mode resumes", e[1] == MODES["fm"] and np.ptp(seg(x, 12.0, 20.0)) <= 1
          and np.ptp(seg(x, 22.5, 24.0)) > 100, "FM droning again by 22.5 s")
    # everything short of the full shake is just knob 3.  FM with knob 3 fully CW drones at a known
    # pitch; an opened selection would still be on screen (silent or beeping) when these runs end.
    def stays_fm(name, tag, secs, *ev, **kw):
        ee = ee_file("fm", tag + ".bin")
        x, _, e = run(None, secs, "0:a0=1020", "0:a1=130", "0:a2=409", *ev, ee=ee, wav=uniq(tag + ".wav"), **kw)
        f = freq(seg(x, secs - 1.5, secs))
        check("runtime select: " + name, e[1] == MODES["fm"] and abs(f - C1 * 4) < 3, "still FM, %.1f Hz" % f)
    stays_fm("one swing short of the shake does nothing", "rt2", 8.0, *shake(5000, first="lo", n=5), "6000:a0=1020")
    stays_fm("swings with pauses between them do nothing", "rt3", 12.0, *shake(9000, first="lo", n=8, step=800), "9800:a0=1020")
    stays_fm("a shake that stays inside the middle half does nothing", "rt5", 8.0, *shake(5000, first="lo", lo=300, hi=720), "6000:a0=1020")
    stays_fm("IN3 held high, then knob 3 turned, does nothing", "rt6", 10.0, "4000:g=1", "6500-6560:a0=1020~600", "7500:a0=1020")
    ee = ee_file("fm", "rt4.bin")
    x, _, e = run(None, 9.0, "0:a0=900", "0:a1=130", "0:a2=409", "4000-8000:a0=900~100", ee=ee, clock="500,50,3500", wav=uniq("rt4.wav"))
    hits = [np.ptp(seg(x, 3.5 + 0.5 * i, 3.5 + 0.5 * i + 0.05)) > 100 for i in range(10)]
    check("runtime select: a clock with knob 3 moving never enters selection", e[1] == MODES["fm"] and all(hits), "FM still fires on all 10 clocks")

def t_floating_in3():
    # pulling the cable leaves IN3 floating, and a floating pin can stay "high".  The firmware drains
    # it, so the next gate is seen as a new rising edge: FM must fire on the second gate too.
    x, _, e = run("fm", 4.0, "0:a0=500", "0:a1=130", "0:a2=409", "1000:g=1", "1100:g=2", "3000:g=1", "3100:g=2", wav=uniq("fl2.wav"))
    first, before, second = np.ptp(seg(x, 1.0, 1.05)), np.ptp(seg(x, 2.8, 2.99)), np.ptp(seg(x, 3.0, 3.05))
    check("floating IN3: a pin left floating high is drained, so the next gate still triggers",
          first > 100 and second > 100 and before < second / 2, "peak-to-peak %d, then %d before and %d at the second gate" % (first, before, second))

def t_tuner():
    # the tuner is a separate build (make TUNER=1) that starts in it; a normal build has no way in
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    out = os.path.join(root, "build", "tuner")
    subprocess.run(["make", "-C", root, "TUNER=1", "OUT=" + out], capture_output=True, text=True, check=True)
    x, _, e = run(None, 3.0, "0:a0=500", "0:a1=900", "0:a2=614", ee=ee_file(None), wav=uniq("tuc.wav"), image=os.path.join(out, "grains_multi.hex"))
    f = freq(seg(x, 0.5, 3.0)); exp = C1 * 8
    y = seg(x, 0.5, 3.0).astype(float) - 128
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
    check("tuner build: plain sine at the IN1 pitch from power-up, EEPROM untouched",
          abs(1200 * np.log2(f / exp)) < 25 and sp.max() / sp.sum() > 0.3 and np.ptp(y) > 240 and e[0] == 0xFF, "%.1f Hz" % f)
    ee = ee_file("fm", "tune.bin")
    x, _, e = run(None, 4.0, "0:a0=1020", "0:a1=130", "0:a2=409", "0:g=1", ee=ee, wav=uniq("tu.wav"))
    f = freq(seg(x, 2.5, 4.0))
    check("normal build: IN3 held high through power-up just runs the stored mode", e[1] == MODES["fm"] and abs(f - C1 * 4) < 3, "still FM, %.1f Hz" % f)

def t_no_dropped_samples():
    # the main loop must never hold interrupts off for a whole sample period
    built = os.environ.get("GRAINS_MODES")
    names = (built or DEFAULT_MODES).split()
    worst = (0, ""); short = 0
    for m in names:
        for a in (200, 800):
            x, st, _ = run(m, 2.0, f"0:a0={a}", f"0:a1={1000 - a}", f"0:a2={a}", clock="30,50,300", wav=uniq(f"nd{m}{a}.wav"))
            if st["period_max"] > worst[0]: worst = (int(st["period_max"]), m)
            short = max(short, 2.0 * FS - st["samples"])
    check("all modes: no dropped samples", worst[0] < 1020 and short < 30,
          "longest gap between audio interrupts %d cycles (%s); 510 nominal, 1020 would lose a sample" % worst)

TESTS = [t_terrain_pitch, t_terrain_fold, t_terrain_ratio_sync, t_fm_env, t_fm_drone_ratios, t_fm_metal, t_fm_lock,
         t_fm_no_sweep_when_long, t_euclid_patterns, t_euclid_gate, t_euclid_turing, t_euclid_reset,
         t_pluck, t_pluck_drum, t_noise, t_noise_reso, t_kick, t_kick_variants, t_melody, t_logistic, t_909, t_supersaw, t_vowel, t_vowel2, t_chord, t_chord_variants, t_clapbell, t_bytebeat, t_ports, t_chaos_basic, t_chaos_rho_reset,
         t_chaos_output_modes, t_chaos_range, t_boot_no_change, t_boot_select, t_runtime_select, t_floating_in3, t_tuner, t_no_dropped_samples]

# which mode(s) a test needs; "full" = the default list in its default order
NEEDS = {t_terrain_pitch: "terrain", t_terrain_fold: "terrain", t_terrain_ratio_sync: "terrain",
         t_fm_env: "fm", t_fm_drone_ratios: "fm", t_fm_metal: "metal", t_fm_lock: "fm fmlock", t_fm_no_sweep_when_long: "fm",
         t_euclid_patterns: "euclid", t_euclid_gate: "euclid", t_euclid_turing: "euclid", t_euclid_reset: "euclid",
         t_ports: "pwmsaw trishape westcoast wavegrains", t_supersaw: "supersaw", t_vowel: "vowel", t_vowel2: "vowel2", t_chord: "chord", t_chord_variants: "chord2 wavechord", t_clapbell: "clapbell", t_bytebeat: "bytebeat",
         t_pluck: "pluck", t_pluck_drum: "drum", t_noise: "noise", t_noise_reso: "reso", t_kick: "kick", t_kick_variants: "kick zap sub", t_melody: "melody", t_logistic: "logistic", t_909: "cym",
         t_chaos_basic: "chaos", t_chaos_rho_reset: "chaos", t_chaos_output_modes: "chaos", t_chaos_range: "chaos",
         t_boot_no_change: "full", t_boot_select: "full", t_runtime_select: "full", t_floating_in3: "fm", t_tuner: "full", t_no_dropped_samples: ""}

if __name__ == "__main__":
    only = sys.argv[1:]
    tests = [t for t in TESTS if not only or any(o in t.__name__ for o in only)]
    env = os.environ.get("GRAINS_MODES")        # set when testing a build with another mode list
    built = set((env or DEFAULT_MODES).split())
    tests = [t for t in tests if (NEEDS[t] == "full" and env is None) or (NEEDS[t] != "full" and set(NEEDS[t].split()) <= built)]
    def guarded(t):
        try: t()
        except Exception as ex:
            check(t.__name__ + " (crashed)", False, repr(ex))
    with ThreadPoolExecutor(max_workers=6) as pool:
        list(pool.map(guarded, tests))
    fails = 0
    for name, ok, detail in sorted(results):
        print("%s  %s%s" % ("PASS" if ok else "FAIL", name, ("  [" + detail + "]") if detail else ""))
        fails += not ok
    print("\n%d checks, %d failed" % (len(results), fails))
    shutil.rmtree(TMP, ignore_errors=True)
    sys.exit(1 if fails else 0)
