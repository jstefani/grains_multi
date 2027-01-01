# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Helpers for driving the simavr harness and analysing its output."""
import os, subprocess, wave, tempfile, itertools
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
HEX = os.environ.get("GRAINS_HEX") or os.path.join(HERE, "..", "build", "grains_multi.hex")
HARNESS = os.path.join(HERE, "build", "harness")
FS = 16e6 / 510
TMP = tempfile.mkdtemp(prefix="grains_")
# mode name -> fixed mode id (what the firmware stores in EEPROM)
MODES = {"chaos": 1, "fm": 2, "fmlock": 3, "euclid": 4, "terrain": 5,
         "pluck": 6, "noise": 7, "melody": 8, "logistic": 9, "cym": 10,
         "supersaw": 11, "vowel": 12, "chord": 13, "clapbell": 14, "bytebeat": 15,
         "pwmsaw": 16, "westcoast": 18, "trishape": 19, "wavegrains": 21, "kick": 22,
         "chord2": 23, "vowel2": 24, "wavechord": 25, "reso": 26, "drum": 27, "metal": 28, "zap": 29, "sub": 30}
# test names of the modes in the default MODE_LIST, in order
DEFAULT_MODES = "chord supersaw vowel terrain pwmsaw trishape westcoast wavegrains pluck bytebeat fm fmlock noise clapbell"
HAVE_909 = os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tr909_data.h"))
if HAVE_909: DEFAULT_MODES += " cym"          # the optional sample mode
DEFAULT_MODES += " kick"
DEFAULT_MODES += " chord2 vowel2 wavechord reso drum metal zap sub"               # bank 3: variants of the modes above
EE_MAGIC = 0x48

_n = itertools.count()

def ee_file(mode=None, name=None):
    name = name or "ee%d.bin" % next(_n)
    b = bytearray([0xFF] * 1024)
    if mode is not None:
        b[0] = EE_MAGIC; b[1] = MODES.get(mode, mode)
    p = os.path.join(TMP, name)
    open(p, "wb").write(b)
    return p

def run(mode, secs, *events, clock=None, ee=None, wav=None, image=None):
    """Returns (samples uint8 array, stats dict, eeprom bytes)."""
    ee = ee or ee_file(mode)
    wav = wav or os.path.join(TMP, "out%d.wav" % next(_n))
    cmd = [HARNESS, image or HEX, wav, str(secs), "ee=" + ee]
    if clock: cmd.append("clock=" + clock)
    cmd += list(events)
    out = subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
    stats = {k: float(v.rstrip('%')) for k, v in (kv.split("=") for kv in out.split())}
    w = wave.open(wav); x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.uint8); w.close()
    return x, stats, open(ee, "rb").read()

def freq(x, lo=10, hi=12000):
    """Dominant frequency by interpolated FFT peak."""
    y = x.astype(float) - np.mean(x)
    n = len(y)
    sp = np.abs(np.fft.rfft(y * np.hanning(n), 8 * n))
    f = np.fft.rfftfreq(8 * n, 1 / FS)
    m = (f >= lo) & (f <= hi)
    return f[m][np.argmax(sp[m])]

def seg(x, t0, t1):
    return x[int(t0 * FS):int(t1 * FS)]
