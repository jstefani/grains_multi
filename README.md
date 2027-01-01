# grains_multi

A multi-mode firmware for the [Ginko Synthese GRAINS](https://www.ginkosynthese.com/) Eurorack module
(Arduino Nano, ATmega328P). Twenty-four sound modes in one flash: eight oscillators, eight triggered
voices and eight variants of those, chosen with the knobs at any time and remembered.

![The twenty-four modes](img/overview.svg)

| Bank | Mode | Name | What it is |
|---|---|------|------------|
| 1 | 1 | CHORD | Five-voice chords, 12 types, four waveforms, inversions |
| 1 | 2 | SUPERSAW | Five detuned sawtooth oscillators |
| 1 | 3 | VOWEL | Two-formant voice, A-E-I-O-U |
| 1 | 4 | TERRAIN | Wave-terrain / phase-folding oscillator with hard sync |
| 1 | 5 | PWM-SAW | Sawtooth with Juno-style PWM chop, and noise |
| 1 | 6 | TRI-SHAPE | Phase-distorted, folded triangle |
| 1 | 7 | WEST COAST | Synced sine pair, ring-modulated and folded |
| 1 | 8 | WAVEGRAINS | 32 stepped wavetables with a sweep between neighbours |
| 2 | 1 | PLUCK | Karplus-Strong plucked string |
| 2 | 2 | BYTEBEAT | Eight one-line formula tunes |
| 2 | 3 | FM | 2-operator FM drum voice |
| 2 | 4 | FM-LOCK | The same voice, ignoring triggers while it rings: a clock divider you set by ear |
| 2 | 5 | NOISE | Noise / tone percussion (snare, hat); also a plain sine oscillator |
| 2 | 6 | CLAPBELL | Hand clap and cowbell |
| 2 | 7 | 909 | TR-909 hats, ride and crash from the original 6-bit sample data |
| 2 | 8 | KICK | Sine bass drum with a pitch drop; also a plain sine oscillator |
| 3 | 1 | CHORD 2 | CHORD with twelve other chords: fifths, fourths, add 9, clusters |
| 3 | 2 | VOWEL 2 | VOWEL with formants that follow the pitch |
| 3 | 3 | WAVECHORD | CHORD's chords played with the WAVEGRAINS tables |
| 3 | 4 | RESO | NOISE with a resonant filter: shakers, wind, zaps |
| 3 | 5 | DRUM | PLUCK as a Karplus-Strong drum |
| 3 | 6 | METAL | FM with eight inharmonic ratios: bells, gongs |
| 3 | 7 | ZAP | KICK with a wide, slow pitch drop: syndrum, laser, tom |
| 3 | 8 | SUB | KICK with no click: a soft, deep bass drum |

Bank 3 costs almost no flash: each of its modes reuses the code of a mode in bank 1 or 2 and
changes a few parameters.

Four more modes are in the source but switched off, because of the output limitation described
under Hardware: CHAOS (a Lorenz attractor), LOGISTIC (a clocked chaotic CV), EUCLID (a Euclidean
trigger sequencer with a Turing-machine variation) and MELODY (a quantised pitch CV).

Pitched modes track 1 V/oct over five octaves (C1–C6).

- **[USER_GUIDE.md](USER_GUIDE.md)**: how to play every mode.
- **[CHEATSHEET.pdf](CHEATSHEET.pdf)**: one printable page.
- **[DESIGN.md](DESIGN.md)**: how it works, how to add or remove modes, how it is tested.
- **[ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md)**: where the ideas came from.

## Status

This is a hobby project. It runs on a real GRAINS and has been played there, but most of the
verification is automatic: the compiled firmware is run in a cycle-accurate AVR simulator and
111 checks are made on what comes out (pitch, timing, patterns, interrupt load, dropped samples).
Several of the newer modes have had little listening time. Expect rough edges, and please report them.

It was written with an AI coding assistant (Claude, by Anthropic), directed and tested on hardware
by a human. See [ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md).

## Hardware

Any GRAINS built on an Arduino Nano with the standard wiring:

| Panel | Nano pin |
|---|---|
| IN 1 through knob 1 | A2 |
| IN 2 through knob 2 | A1 |
| IN 3 (no knob) | A3 |
| Knob 3 (no jack) | A0 |
| OUT | D11 (filtered PWM) |

No hardware changes are needed.

**One limitation to know about.** The GRAINS output is made for audio. On the module this was
developed on it passes sound but does not hold a steady voltage, consistent with a capacitor in
series with the output:

- Slow CVs sag toward 0 V within a second or so.
- Gates and triggers are not dependable either. Wide pulses arrive at reduced height, and an input
  that draws current only while the signal is high (many trigger inputs do) gradually charges the
  capacitor, so the pulses drift below its threshold: the receiving module responds at first and
  then stops until the cable is replugged.

So the default build is audio only. CHAOS, LOGISTIC, EUCLID and MELODY are complete and tested but
left out of the mode list. On a module whose output capacitor has been bridged they should work as
intended; add `MODE_chaos(X)`, `MODE_logistic(X)`, `MODE_euclid(X)` or `MODE_melody(X)` to the list.

## Install

You need a USB cable for the Nano and the free [Arduino IDE](https://www.arduino.cc/en/software).

1. Take the module out of the case, or at least unplug its power ribbon. The Nano is powered over USB while flashing.
2. Download this repository and open `grains_multi.ino` in the Arduino IDE.
3. Tools → Board → Arduino AVR Boards → **Arduino Nano**.
4. Tools → Processor → **ATmega328P**. If the upload fails with "not in sync", choose **ATmega328P (Old Bootloader)** instead; most clone Nanos need it.
5. Tools → Port → the Nano's serial port.
6. Upload.

To go back to another firmware, upload it the same way. Nothing is changed permanently.

### Command line

    make                              # builds build/grains_multi.hex
    make flash PORT=/dev/ttyUSB0      # BAUD=115200 for new-bootloader Nanos (default 57600)

The Makefile uses the avr-gcc and avrdude installed by the Arduino IDE; see the comments at its top
for paths on your system.

## First steps

1. Power up. The module starts in mode 1 (CHORD) and plays a chord straight away: knob 1 is the pitch, knob 2 the chord, knob 3 the waveform.
2. To change mode, at any time **shake knob 3**: three quick, wide swings back and forth. Knob 1 now picks the bank (a low, middle or high tone), knob 2 the mode within it (1–8 beeps). **Turn knob 3 fully counter-clockwise** to start that mode and save it.
3. Read the [user guide](USER_GUIDE.md) for what each knob does in each mode.

## Choosing which modes are built

Near the top of `grains_multi.ino` is one list:

    #define MODE_LIST(X) \
      MODE_chaos(X)     \
      MODE_fm(X)        \
      ...

Delete a line and that mode is gone from the build, with its code, tables and RAM. The order of the
lines is the order on the knobs. From the command line: `make MODES="fm fm_lock noise clapbell"`.
The default build nearly fills the chip (30.4 KB of 30.7 KB), 16 KB of it the 909 samples; without
the 909 mode it is 13.5 KB, which leaves room to add your own. [DESIGN.md](DESIGN.md) shows how.

## The 909 mode and its sample data

The 909 mode (bank 2, mode 7) plays the TR-909's hi-hats, ride and crash from excerpts of the original 6-bit ROM
samples. The three ROM dumps are in `tools/tr909_src/` as 8-bit WAV files, as published by Colin
Fraser, and `tools/gen_tr909.py` converts them into `tr909_data.h`, which is also included.

**That sample data is Roland's, not ours, and is not covered by this project's licence.** The
GPL below applies to the code only. If you would rather not carry the data, delete `tr909_data.h`
(and `tools/tr909_src/`): the mode is then left out automatically and the firmware builds as the
other fourteen modes.

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE). Copyright (C) 2026 the grains_multi authors. This covers
the code and documentation, not the TR-909 sample data (`tr909_data.h`, `tools/tr909_src/`), which
is Roland's; see above.

The PWM-SAW, TRI-SHAPE and WEST COAST modes are adapted from GRAINS firmwares by Kassen Oud,
which he released under GPL-2.0-or-later; they are included here under the later version, as that
licence allows. Details and all other credits are in [ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md).

This project is not affiliated with or endorsed by Ginko Synthese, Roland, Super Synthesis or any
other company or person named here. Product names are used only to say what the firmware runs on
or was inspired by.
