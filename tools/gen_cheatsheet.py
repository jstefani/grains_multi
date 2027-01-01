#!/usr/bin/env python3
# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes CHEATSHEET.html (one landscape Letter page).  Print it to PDF with
Chrome:  chrome --headless --no-pdf-header-footer --print-to-pdf=CHEATSHEET.pdf CHEATSHEET.html
Edit the MODES list below when the firmware's mode list changes."""
import os
MODES = [
 ("CHORD", "5 voices", [("P1", "root", "1 V/oct."),
   ("P2", "chord, 12 zones", "oct · 5th · sus2 · sus4 · min · maj · m7 · 7 · maj7 · m9 · maj9 · dim7"),
   ("P3", "wave", "Sine · triangle · saw · square."),
   ("IN 3", "inversion", "Each trigger: next inversion.")], "Saw into a filter. Clock IN 3 for movement."),
 ("SUPERSAW", "5 saws", [("P1", "pitch", "1 V/oct."),
   ("P2", "detune", "Unison → wide."),
   ("P3", "mix", "One saw → all five."),
   ("IN 3", "restart", "Hard attack.")], "P3 CW, P2 10–11 o'clock, into a filter."),
 ("VOWEL", "formant voice", [("P1", "pitch", "1 V/oct."),
   ("P2", "vowel", "A · E · I · O · U, blending."),
   ("P3", "size", "Noon natural. CCW dark, CW bright."),
   ("IN 3", "size CV", "Adds to P3.")], "Low pitch, LFO into IN 2."),
 ("TERRAIN", "folding osc", [("P1", "pitch", "1 V/oct."),
   ("P2", "fold", "Sine → bright."),
   ("P3", "colour", "Lower half phase. Upper half ratio 1×–5×."),
   ("IN 3", "hard sync", "")], "Envelope into IN 2."),
 ("PWM-SAW", "saw + noise", [("P1", "pitch", "1 V/oct."),
   ("P2", "PWM", "Plain saw → chopped."),
   ("P3", "noise", "Saw → white noise."),
   ("IN 3", "restart", "")], "Hoover: LFO into IN 2, P2 at noon."),
 ("TRI-SHAPE", "bent triangle", [("P1", "pitch", "1 V/oct."),
   ("P2", "fold", "Triangle → folded, bright."),
   ("P3", "phase distortion", "Toward a sync sweep."),
   ("IN 3", "restart", "")], "Sweep P3 with P2 at 9 o'clock."),
 ("WEST COAST", "ring mod + fold", [("P1", "pitch", "1 V/oct."),
   ("P2", "fold", ""),
   ("P3", "interval", "Second osc: unison → 2 octaves up, locked."),
   ("IN 3", "restart", "")], "P2 past noon, P3 around 10 o'clock."),
 ("WAVEGRAINS", "32 wavetables", [("P1", "pitch", "1 V/oct."),
   ("P2", "sweep", "Toward the next table."),
   ("P3", "table", "Square at CCW, sine at ¼, saw at noon."),
   ("IN 3", "restart", "")], "Step through P3, then LFO into IN 2."),
 ("PLUCK", "string", [("P1", "pitch", "1 V/oct."),
   ("P2", "brightness", "Dull → bright, noisy attack."),
   ("P3", "sustain", "Muted → long. Full CW rings on."),
   ("IN 3", "pluck", "")], "Bass: P1 low, P2 10, P3 1 o'clock."),
 ("BYTEBEAT", "formula music", [("P1", "speed", "Pitch and tempo together."),
   ("P2", "formula", "8 zones."),
   ("P3", "number", "Changes the tune. Silent? Keep turning."),
   ("IN 3", "restart", "")], "Pick with P2, sweep P3 slowly."),
 ("FM", "drum voice", [("P1", "pitch", "1 V/oct."),
   ("P2", "timbre, 8 zones", "0.5 sub · 1 kick · 2 woody · 3 nasal · 5 glassy · 1.41 metal · 3.5 bell · 7.13 hat. FM peaks mid-zone."),
   ("P3", "decay", "Below noon adds pitch drop. Full CW drone."),
   ("IN 3", "trigger", "")], "Kick: P1 low, P2 mid zone 2, P3 10 o'clock."),
 ("FM-LOCK", "divider", [("P1, P2", "", "As FM."),
   ("P3", "decay = division", "Triggers ignored until the hit fades: longer decay skips more clocks."),
   ("IN 3", "clock", "")], "16ths in, sweep P3."),
 ("NOISE", "snare / hat / sine", [("P1", "tune", "Tone pitch and noise band."),
   ("P2", "mix", "CCW sine only → CW noise only."),
   ("P3", "decay", "Full CW: always on."),
   ("IN 3", "trigger", "")], "Sine osc: P2 CCW, P3 CW. Hat: P1, P2 CW, P3 min."),
 ("CLAPBELL", "clap / cowbell", [("P1", "tone / pitch", ""),
   ("P2", "which", "Lower half clap (spacing). Upper half cowbell (interval)."),
   ("P3", "decay", ""),
   ("IN 3", "trigger", "")], "Clap: P2 9 o'clock. Cowbell: P2 2 o'clock."),
 ("909", "hats / ride / crash", [("P1", "sound", "Closed hat · open hat · ride · crash. Read at the trigger."),
   ("P2", "decay", "Full CW: held."),
   ("P3", "tune", "Noon = original."),
   ("IN 3", "trigger", "New hit cuts the old.")], "Stepped CV into IN 1 plays a hat pattern."),
 ("KICK", "bass drum", [("P1", "tune", "Resting pitch, 1 V/oct."),
   ("P2", "punch", "How high each hit starts."),
   ("P3", "decay", "Full CW: held, a sine."),
   ("IN 3", "trigger", "")], "P1 9 o'clock, P2 noon, P3 10 o'clock."),
 ("CHORD 2", "as CHORD", [("P2", "chord, 12 zones", "5ths · 4ths · add9 · m add9 · 6 · m6 · 7sus4 · maj7#11 · m11 · aug · whole tone · cluster"),
   ("P1, P3, IN 3", "", "As CHORD.")], "Open on the left, dense on the right."),
 ("VOWEL 2", "as VOWEL", [("", "", "Formants follow the pitch: same as VOWEL at C3, transposed elsewhere."),
   ("All controls", "", "As VOWEL.")], "A resonant oscillator with five timbres."),
 ("WAVECHORD", "CHORD + tables", [("P1", "root", "1 V/oct."),
   ("P2", "chord", "The 12 of CHORD."),
   ("P3", "table", "The 32 of WAVEGRAINS. No sweep."),
   ("IN 3", "inversion", "")], "Step P3 through the tables."),
 ("RESO", "as NOISE", [("P1", "tune", "Where the noise sits."),
   ("P2", "resonance", "Plain band → ringing peak. Noise only."),
   ("P3", "decay", "Full CW: always on."),
   ("IN 3", "trigger", "")], "Wind: P3 CW, P2 2 o'clock, LFO into IN 1."),
 ("DRUM", "as PLUCK", [("P1", "size", "Pitch at low P2; then size and length."),
   ("P2", "string → drum", "CCW string · a little: rattle · CW noise burst."),
   ("P3", "sustain", ""),
   ("IN 3", "hit", "")], "Best in the first third of P2."),
 ("METAL", "as FM", [("P2", "timbre, 8 zones", "1.19 · 1.63 · 2.09 · 2.41 · 2.76 · 3.14 · 4.23 · 5.43. None harmonic."),
   ("P1, P3, IN 3", "", "As FM.")], "Bells and gongs: long P3."),
 ("ZAP", "as KICK", [("P2", "drop", "Up to 4 octaves, over 90 ms."),
   ("P1, P3, IN 3", "", "As KICK.")], "Syndrum, laser, tom."),
 ("SUB", "as KICK", [("", "", "No click: 3 ms swell, no restart of the sine."),
   ("P2", "drop", "Up to 1 octave, gentle."),
   ("P1, P3, IN 3", "", "As KICK.")], "P1 9, P2 10, P3 12 o'clock."),
]
def card(i, m):
    t, sub, rows, tr = m
    h = '<div class="mode"><h3>%d %s <small>%s</small></h3>' % (i % 8 + 1, t, sub)
    for k, e, txt in rows:
        h += '<div class="row"><span class="k">%s%s</span> %s</div>' % (k, (' <em>%s</em>' % e) if e else '', txt)
    return h + '<div class="try">%s</div></div>' % tr
BANKS = ("Bank 1 <em>oscillators · P1 in its left third · low tone</em>", "Bank 2 <em>triggered voices · P1 in its middle third · middle tone</em>",
         "Bank 3 <em>variants of the modes above · P1 in its right third · high tone</em>")
cards = "\n".join('<div class="bank">%s</div>\n<div class="modes">\n%s\n</div>' % (BANKS[b], "\n".join(card(i, m) for i, m in enumerate(MODES) if i // 8 == b))
                  for b in range((len(MODES) + 7) // 8))
html = '''<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>GRAINS Multi cheat sheet</title>
<style>
  @page { size: letter landscape; margin: 6mm 7mm; }
  * { box-sizing: border-box; }
  html { -webkit-print-color-adjust: exact; print-color-adjust: exact; }
  body { margin: 0; font: 7.6pt/1.18 "Helvetica Neue", Helvetica, Arial, sans-serif; color: #111; }
  .page { width: 265mm; margin: 0 auto; }
  header { display: flex; align-items: baseline; justify-content: space-between; border-bottom: 2px solid #111; padding-bottom: 1px; }
  h1 { font-size: 14pt; margin: 0; }
  header span { font-size: 8pt; color: #444; }
  .top { border: 1px solid #111; border-radius: 3px; padding: 1mm 2mm; margin: 1.5mm 0 1mm; }
  .steps { display: flex; gap: 5mm; flex-wrap: wrap; }
  .steps b { margin-right: 1mm; }
  .strip { display: grid; margin-top: 1.2mm; border: 1px solid #111; }
  .strip div { text-align: center; padding: .5mm 0; border-right: 1px solid #111; font-size: 6.3pt; font-weight: 700; }
  .strip div:last-child { border-right: 0; }
  .strip div.b2 { border-left: 2px solid #111; }
  .bank { font-weight: 700; font-size: 9pt; text-transform: uppercase; letter-spacing: .04em; margin: 1.2mm 0 .6mm; }
  .bank em { font-style: normal; font-weight: 400; text-transform: none; letter-spacing: 0; color: #444; margin-left: 2mm; }
  .strip b { display: block; font-size: 9pt; }
  .scale { display: flex; justify-content: space-between; font-size: 6.6pt; color: #444; margin-top: .4mm; }
  .modes { display: grid; grid-template-columns: repeat(8, 1fr); gap: 1.5mm; }
  .mode { border: 1px solid #111; border-radius: 3px; overflow: hidden; display: flex; flex-direction: column; }
  .mode h3 { margin: 0; padding: .8mm 1.5mm; background: #111; color: #fff; font-size: 9pt; white-space: nowrap; }
  .mode h3 small { display: block; font-weight: 400; font-size: 7pt; opacity: .85; }
  .row { padding: .55mm 1.5mm; border-top: 1px solid #ccc; }
  .mode h3 + .row { border-top: 0; }
  .k { font-weight: 700; font-size: 7.7pt; letter-spacing: .03em; text-transform: uppercase; }
  .k em { font-style: normal; font-weight: 400; text-transform: none; letter-spacing: 0; color: #444; }
  .try { background: #eee; margin-top: auto; padding: .5mm 1.5mm; border-top: 1px solid #111; font-size: 7.2pt; }
  footer { display: grid; grid-template-columns: repeat(4, 1fr); gap: 4mm; margin-top: 1.5mm; border-top: 1px solid #111; padding-top: .8mm; font-size: 7.2pt; }
</style></head><body><div class="page">
  <header><h1>GRAINS Multi</h1>
    <span>P1 = knob 1 / IN 1 &nbsp;·&nbsp; P2 = knob 2 / IN 2 &nbsp;·&nbsp; P3 = knob 3 (no jack) &nbsp;·&nbsp; IN 3 = gate (no knob) &nbsp;·&nbsp; with a CV patched, the knob is its attenuator</span></header>
  <div class="top">
    <div class="steps"><span><b>Change mode:</b></span><span><b>Open:</b> shake P3, three wide swings back and forth.</span><span><b>P1 = bank</b> (tone) · <b>P2 = mode</b> (1–8 beeps)</span><span><b>P3 fully CCW = go</b>, and save.</span></div>
    <div class="scale"><span>You hear the bank's tone, then 1–8 beeps: the mode's number in that bank.</span><span>Untouched for 15 s = cancel.</span></div>
  </div>
%s
  <footer><span><b>Pitch CV:</b> P1 fully CW. 0 V = C1, 5 V = C6.</span><span><b>No sound?</b> Bank 2 (but BYTEBEAT) and RESO to SUB wait for a trigger at IN 3.</span><span><b>Output</b> is for audio: it cannot hold a CV or drive triggers reliably.</span><span><b>Tuner:</b> a separate build, <code>make TUNER=1</code>.</span></footer>
</div></body></html>
''' % cards
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "CHEATSHEET.html")
open(out, "w").write(html)
print("wrote", os.path.normpath(out))
