#!/usr/bin/env python3
# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate the PROGMEM tables used by grains_multi.ino (prints C to stdout)."""
import math

FS = 16e6 / 510.0          # Timer2 phase-correct PWM sample rate (31372.55 Hz)
BASE_HZ = 32.7032          # C1: pitch at 0 V on IN1

def rows(vals, per=12, fmt="%d"):
    out = []
    for i in range(0, len(vals), per):
        out.append("  " + ",".join(fmt % v for v in vals[i:i + per]) + ",")
    return "\n".join(out)

print("// 256-entry signed sine, +-127")
print("static const int8_t sine_tab[256] PROGMEM = {")
print(rows([round(127 * math.sin(2 * math.pi * i / 256)) for i in range(256)], 16))
print("};\n")

# one octave of 32-bit phase increments, >>8, 64 steps (+1 guard) for interpolation
c = BASE_HZ * 2**32 / FS / 256.0
print("// expo_tab[i] = %.3f * 2^(i/64)  (phase increment >> 8 for octave 0, base %.4f Hz)" % (c, BASE_HZ))
print("static const uint16_t expo_tab[65] PROGMEM = {")
print(rows([round(c * 2 ** (i / 64)) for i in range(65)], 8))
print("};\n")

print("// Euclidean patterns E(k,16), k = 0..16; bit i = step i")
masks = []
for k in range(17):
    m = 0
    for i in range(16):
        if (i * k) % 16 < k:
            m |= 1 << i
    masks.append(m)
print("static const uint16_t euclid_tab[17] PROGMEM = {")
print(rows(masks, 6, "0x%04X"))
print("};")
