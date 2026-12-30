# Acknowledgements

## How this was made

The firmware, its tests and its documentation were written with an AI coding assistant, Claude
(Anthropic), working in Claude Code. A human set the goals, chose the modes and their controls,
flashed builds to a real module, listened, and sent back what was wrong. Several design changes
came straight from that: the way modes are selected was reworked three times in response to how it
felt on the panel, and two finished modes (a trigger sequencer and a pitch-CV generator) were
switched off in the default build once it became clear the module's output cannot hold a level.

Because nobody can hear a simulation, correctness rests on two things: an automated test suite
that runs the real compiled firmware in an AVR simulator, and ears on hardware. The first is
thorough; the second is still catching up on the newer modes.

## Code

Most of this firmware was written for this project. Three modes are adapted from other people's
published GRAINS firmwares, and the rest of the work below was studied, ported as an algorithm, or
is used as a tool.

- **Kassen Oud's GRAINS firmwares: "PWM-SAW", "Tri-Shape2" and "West Coast Osc"**
  (GPL-2.0-or-later). The PWM-SAW, TRI-SHAPE and WEST COAST modes are adapted from these: the
  signal path of each is his, re-expressed for this firmware's interrupt structure, with a 32-bit
  phase accumulator, pitch moved from IN 3 to IN 1, and a restart on IN 3 added. His sources are
  well worth reading; they are written to teach.
- **Super Synthesis 2OPFM**, by Chris McDowell. The FM and FM-LOCK modes follow its voice
  structure: a modulator phase-modulating a carrier, one decay envelope scaling the carrier and,
  squared, the modulation depth, with both phases reset on a trigger. The algorithm was
  re-implemented in 8/16-bit fixed point for the AVR; the original is floating point on an STM32.
  The 2OPFM firmware is released under CC0.
  <https://github.com/supersynthesis/eurorack>
- **Ginko Synthese GRAINS**, by Jan Willem Hagenbeek. The hardware this runs on, the pin
  assignments (published on the product page), and the idea of a small module with swappable
  firmware. The stock firmwares were read to understand the hardware; none of their code is used.
  <https://www.ginkosynthese.com/>
- **Auduino**, by Peter Knight (Tinker.it), on which the original GRAINS firmware is based. The
  VOWEL mode re-implements its technique of restarting short decaying grains once per pitch period.
- **"Wavegrains" for GRAINS**, by Janne G:son Berg. The idea behind the WAVEGRAINS mode: a bank
  of very short wavetables, mostly random, with a sweep between neighbours. Only the idea is used;
  the code and the tables here were written for this project.
- **simavr**, by Michel Pollet and contributors (GPL-3.0). The simulator the test suite runs on.
  It is not included; `sim/build.sh` downloads it. `sim/harness.c` links against it.
  <https://github.com/buserror/simavr>
- **avr-gcc, avr-libc, avrdude and the Arduino AVR toolchain**, used to build and flash.

## Ideas

- **Euclidean rhythms**: Godfried Toussaint, "The Euclidean Algorithm Generates Traditional
  Musical Rhythms" (2005), after E. Bjorklund.
- **Turing Machine**: Tom Whitwell, Music Thing Modular. The looping shift register with a
  lock / random / inverted-lock control used by EUCLID and MELODY.
- **Karplus-Strong string synthesis**: Kevin Karplus and Alex Strong (1983). PLUCK.
- **Lorenz system**: Edward Lorenz (1963). CHAOS.
- **Logistic map**: popularised by Robert May (1976). LOGISTIC.
- **State-variable filter**: the digital form described by Hal Chamberlin, *Musical Applications
  of Microprocessors*. NOISE and CLAPBELL.
- **Wave-terrain synthesis**: Rich Gold, Yasuhiro Mitsuhashi and others. TERRAIN.
- **Bytebeat**: Ville-Matias Heikkilä (viznut) and the many people who posted formulas in response
  to his 2011 articles. The eight formulas in BYTEBEAT are adapted from widely circulated ones of
  that period, with a knob-controlled constant added to each. If one of them is yours and you
  would like to be named, please open an issue.
  <http://countercomplex.blogspot.com/2011/10/algorithmic-symphonies-from-one-line-of.html>
- **Supersaw**: the Roland JP-8000 oscillator, as an idea. SUPERSAW.
- **TR-808 and TR-909**: Roland. CLAPBELL imitates the general approach of the 808's clap and
  cowbell circuits (noise bursts; two detuned squares through a band-pass) and is not a model of
  them.

## The 909 mode

- The sample data (`tr909_data.h`, `tools/tr909_src/`) is Roland's, from the TR-909's cymbal and
  hi-hat ROMs. It is not ours and is not covered by this project's licence.
- **Colin Fraser** documented the 909's sample playback and published the ROM contents he
  extracted while building his own 808/909 clone; the WAV files here are his. His description (6-bit data, one ROM shared by
  both hi-hats, the envelope applied afterwards by a VCA) is what the mode is built on.
  <http://www.colinfraser.com/tr909/my909.htm>

## Trademarks

GRAINS and Ginko Synthese, Roland, TR-808, TR-909 and JP-8000, Super Synthesis and 2OPFM, Music
Thing Modular and Turing Machine, and Arduino are names or trademarks of their respective owners.
This project is independent of all of them.
