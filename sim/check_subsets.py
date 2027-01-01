#!/usr/bin/env python3
# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the firmware with several different mode lists and run the tests that
apply to each, to show that any subset compiles, links without the others'
code and data, and still works.  Usage: python3 sim/check_subsets.py"""
import os, subprocess, sys, re
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE)
# Makefile names -> test names
T = {"fm_lock": "fmlock", "m909": "cym"}
SETS = ["chord supersaw vowel terrain pwmsaw trishape westcoast wavegrains pluck bytebeat fm fm_lock noise clapbell m909 kick chord2 vowel2 wavechord reso drum metal zap sub",
        "chaos fm fm_lock euclid terrain pluck noise melody logistic supersaw vowel chord clapbell bytebeat",
        "fm fm_lock noise clapbell m909 kick reso metal zap sub",
        "euclid melody logistic",
        "pwmsaw trishape westcoast wavegrains",
        "pluck"]
if not os.path.exists(os.path.join(ROOT, "tr909_data.h")):      # optional sample data not present
    SETS = [x for x in SETS if "m909" not in x]
fails = 0
for i, modes in enumerate(SETS):
    out = os.path.join(ROOT, "build", "subset%d" % i)
    r = subprocess.run(["make", "-C", ROOT, "MODES=" + modes, "OUT=" + out], capture_output=True, text=True)
    if r.returncode:
        print("BUILD FAILED: %s\n%s" % (modes, r.stderr[-800:])); fails += 1; continue
    text, data, bss = map(int, re.findall(r"^\s*(\d+)\s+(\d+)\s+(\d+)", r.stdout, re.M)[-1])
    env = dict(os.environ, GRAINS_HEX=os.path.join(out, "grains_multi.hex"),
               GRAINS_MODES=" ".join(T.get(m, m) for m in modes.split()))
    t = subprocess.run([sys.executable, os.path.join(HERE, "run_tests.py")], capture_output=True, text=True, env=env)
    summary = t.stdout.strip().splitlines()[-1]
    bad = [l for l in t.stdout.splitlines() if l.startswith("FAIL")]
    fails += len(bad)
    print("%-66s flash %5d  ram %4d  %s" % (modes, text + data, data + bss, summary))
    for l in bad: print("   " + l)

# a stored mode that is not in the build falls back to the first mode in the list
from simlib import run, ee_file, seg, freq, FS
os.environ["GRAINS_HEX"] = os.path.join(ROOT, "build", "subset%d" % SETS.index("euclid melody logistic"), "grains_multi.hex")
import simlib; simlib.HEX = os.environ["GRAINS_HEX"]
x, _, e = run(None, 2.0, "0:a0=128", "0:a1=1023", "0:a2=0", clock="100,50,300", ee=ee_file("pluck"))
ok = set(np.unique(seg(x, 0.3, 2.0))) == {0, 255} and e[1] == 6
print("%-66s %s" % ("stored mode not in this build -> first mode (euclid), EEPROM kept", "PASS" if ok else "FAIL"))
fails += not ok
sys.exit(1 if fails else 0)
