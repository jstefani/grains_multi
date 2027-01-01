# Design notes

How `grains_multi` works, how to change what it contains, and how it is tested.

## Constraints

ATmega328P at 16 MHz: 30,720 bytes of flash (with the bootloader), 2 KB of RAM, no FPU, an 8×8
hardware multiplier. One 8-bit PWM output. Three knobs, two of them with CV inputs, one gate input.
At the 31,372.5 Hz sample rate there are 510 CPU cycles per sample.

| Build | Flash | RAM |
|---|---|---|
| default (24 modes) | 30.4 KB | 1069 B |
| default without the 909 mode | 13.5 KB | 1069 B |
| fm, fm_lock, noise, clapbell | 6.1 KB | 50 B |
| pwmsaw, trishape, westcoast, wavegrains | 5.3 KB | 37 B |
| pluck only | 3.9 KB | 1067 B |

1024 bytes of the RAM figure is PLUCK's delay line.

## Architecture

**Audio.** Timer2 runs phase-correct 8-bit PWM on D11 with no prescaler, which gives 31,372.5 Hz
and one overflow interrupt per period. The interrupt vector is a nine-instruction stub that jumps
through a function pointer to the current mode's handler. Each handler is compiled as a complete
interrupt routine (`signal` attribute), so it saves only the registers it actually uses; a plain
function-pointer call from an ISR would save every call-clobbered register and cost about 80
cycles. Handlers begin by latching the sample computed during the previous interrupt
(`OUT_LATCH`), so output timing does not depend on how long the arithmetic takes. Audio modes
quantise a 16-bit sample to the 8-bit PWM with first-order error feedback.

**Controls.** Timer1 free-runs as a time base; the main loop ticks at 977 Hz. Each tick starts one
ADC burst (A0, A1, A2, ground, A3; prescaler 32, chained by the conversion-complete interrupt), smooths
the three knob/CV values, and calls the mode's control routine, which computes parameters and
writes them to the handler's state inside a short interrupts-off block. There is no `analogRead`
and no heavy arithmetic in any interrupt. IN 3 is read as a digital pin inside the audio
interrupt, so triggers, clocks and sync are accurate to one sample (32 µs).

**State.** All mode state lives in one union generated from the mode list. Switching mode stops
audio, zeroes the output and the union, runs the new mode's init, then starts its handler.

**Mode selection.** There is one entry gesture, available at any time. The stored mode runs from
power-up while the main loop watches knob 3 for a shake: `WIGGLE_HITS` (6) arrivals in alternating
outer quarters of its travel (below `WIGGLE_LO`, above `WIGGLE_HI`), each within `WIGGLE_GAP`
(0.6 s) of the one before. Knob 3 is the only control with no jack behind it, so no CV, gate,
clock or floating input can produce the gesture, and it needs no voltage source. It takes full
swings across half the travel, so no single noisy reading and no reading taken while the rails
settle can open the selection, and there is no armed state that could linger. A pause resets the
count, so slow sweeps never add up. In the
selection the modes are in banks of `BANK_SIZE` (8): knob 1 picks
the bank (a change sounds one long tone, an octave higher per bank), knob 2 picks the mode in it
(announced by 1–8 short beeps), and knob 3 turned fully counter-clockwise confirms. Two
safeguards cover accidental entry: knob 3 must be seen away from its end stop, at least a second after entry, before fully CCW counts; and if the selection has not
changed for 15 s it closes and the previous mode resumes with nothing stored.
The EEPROM holds a fixed id per mode, not a list position, so the remembered mode survives changes
to the mode list. Nothing is written unless the mode actually changes. A plain sine tuner exists
only as a separate build (`ENABLE_TUNE_MODE`, `make TUNER=1`) that starts in it; a normal build
has no gesture that depends on IN 3, so nothing patched there can change what the module runs.

**The floating IN 3.** IN 3 has no path to ground when nothing is plugged in, so after a cable is
pulled the pin can go on reading high on its own stray capacitance, and the modes could see a
stuck gate. The ADC burst therefore converts the internal ground
reference immediately before A3. That empties the ADC's sample capacitor, and connecting it to A3
then drains a floating pin within a few ticks, while a driven pin is topped up by its source at
once. Nothing is ever driven onto the pin. Interrupts stay off for the ~10 µs the capacitor is
connected so that the audio handler never reads IN 3 during the small dip this causes on a real
gate. This also keeps an open IN 3 from producing phantom triggers in the modes.

**Size and speed.** The build optimises for size. Only the audio handlers are compiled for speed
(`AUDIO_ISR`); two with cycles to spare are compiled for size (`AUDIO_ISR_SMALL`). No Arduino core
code is linked: the sketch supplies its own `main()`.

**Shared tables** (in flash): a 256-entry sine, a 65-entry exponential used for pitch, decay times
and rates, and a 17-point 1 V/oct correction table (`cal_tab`, all zeros by default).
`tools/gen_tables.py` regenerates the first two.

The pictures in `img/` used by the README and user guide come from `tools/gen_illustrations.py`
(sketches from simplified versions of each mode's maths, not measurements).

## The mode list

    #define MODE_LIST(X) \
      MODE_chaos(X)     \
      MODE_fm(X)        \
      ...

- Removing a line removes the mode's code, private tables and RAM from the build.
- Line order is knob order and beep count.
- `make MODES="euclid logistic"` overrides the list without editing the file.
- Up to 24 modes (three banks of eight); the build stops with a message above that, or if the
  list is empty.
- The banks are simply the list cut into eights. Leaving a mode out moves every later mode up one
  place, across the bank boundaries too.
- The default list is audio only. `MODE_chaos(X)`, `MODE_logistic(X)`, `MODE_euclid(X)` and
  `MODE_melody(X)` exist in the source but are not listed: control voltages and triggers need a
  DC-coupled output (see the README). `MODE_m909(X)` expands to nothing if
  `tr909_data.h` is deleted.

### Variants (the third bank)

A descriptor's last argument is a variant number. When a mode starts it is copied to `g_var`, and
the mode's control routine and init may read it. Several entries of the list can therefore share
one handler, control routine, init and state struct, and differ only in that number:

    #define MODE_kick(X) X(22, kick, KickState, __vector_kick, kick_ctl, kick_init, KICK_PLAIN)
    #define MODE_zap(X)  X(29, zap,  KickState, __vector_kick, kick_ctl, kick_init, KICK_ZAP)

A variant costs its 8-byte table entry plus whatever its few branches cost; the eight modes of
bank 3 together take about 600 bytes. Handlers do not read `g_var` themselves: the init or control
routine turns it into a field of the state (a flag, a table offset, a coefficient), so a handler
pays for a variant only where it has to. Each variant has its own EEPROM id. A variant needs its
parent's code but not its parent's entry in the list.

- **CHORD 2** offsets into a second half of the chord table. **WAVECHORD** makes CHORD's handler
  read a WAVEGRAINS table instead of computing a waveform.
- **VOWEL 2** scales the formant table by the pitch instead of by a constant.
- **RESO** lowers the damping of NOISE's filter. The damping term uses only the top byte of the
  band state (one multiply instead of two), and the noise is fed in quieter as the damping falls,
  roughly as its square root, so the filter state stays in range and the level holds.
- **DRUM** is the drum of the Karplus-Strong paper: a sample going round the loop is negated with
  a probability set by knob 2.
- **METAL** offsets into a second half of the FM ratio table. **FM-LOCK** is a variant too.
- **ZAP** and **SUB** change the depth and rate of KICK's pitch drop; SUB also replaces the jump
  of the envelope with a 3 ms ramp and leaves the phase alone on a trigger.

### Adding a mode

Copy a small one (LOGISTIC is the shortest) and provide:

    struct MyState { ... uint8_t gate_prev, err; };       // private state, zeroed on entry
    AUDIO_ISR(my) { OUT_LATCH(); ST_Y(MyState, s); ... out16(sample, s.err); }
    static void my_ctl(void)  { ... }                      // 977 Hz: read g_pot[], set parameters
    static void my_init(uint8_t gate) { ST(MyState).gate_prev = gate; }
    #define MODE_my(X) X(31, my, MyState, __vector_my, my_ctl, my_init, 0)   // 31 = a new, unused id; 0 = no variant

then add `MODE_my(X)` to `MODE_LIST`. Rules that keep it working:

- `ST_Y(MyState, s)` gives the handler its state through the Y register, so that each access is a
  2-byte instruction instead of a 4-byte one. It saved 15 % of the size of most handlers. In a very
  small handler plain `MyState &s = ST(MyState);` can come out smaller; try both.
- No division, no 32-bit multiplies and no `analogRead` in the handler. Use the `mul_*` helpers;
  they compile to the hardware multiplier.
- Keep the handler under about 400 cycles. The simulator reports the maximum per mode.
- `BARRIER()` between stages of a handler stops the compiler holding everything in registers; the
  push/pop of those registers can otherwise cost more than the DSP.
- Write multi-byte parameters from the control routine inside `ATOMIC_BLOCK`. Put `DONE(value)`
  before that block for anything slow to compute, or the compiler may move the computation inside
  it and hold interrupts off long enough to drop samples. The "no dropped samples" test catches
  this.
- Give knobs that select from a list flat ends and a little hysteresis (`knob_zone`). Real pots do
  not reach exactly zero.

## Notes on individual modes

- **CHAOS (not in the default list).** Lorenz with σ = 10, β ≈ 8/3, ρ from 15 to 48. State is Q8.24; derivatives are
  computed in Q13.2 from its top 16 bits. One Euler step is split over two samples (derivatives
  and output, then integration), so the attractor runs at 15.7 kHz. The step size is the speed
  control, about 14 octaves. Each axis is scaled by the attractor's measured extent at the current
  ρ, so every output fills most of the range. A trigger, a blow-up, or capture at the origin
  (which quantised derivatives cannot leave) restarts from a fixed seed.
- **FM / FM-LOCK.** Modulator phase-modulates the carrier by up to ±2 cycles. Eight ratio "lobes"
  on knob 2; inside each the index rises to the middle and falls back to zero, so the ratio only
  changes where the index is zero. Knob 3 below noon adds a pitch drop following the squared
  envelope, applied at control rate. FM-LOCK accepts a trigger only once the envelope is below 1/8.
- **EUCLID (not in the default list).** E(k, n) is computed, not tabled, and masked by a Turing register of the same length.
  A variation can only remove hits. The first 12 % of knob 1 bypasses and refills the register, so
  the plain pattern is always recoverable and a knob that stops short of zero cannot erode it. On a
  hit the output follows the clock pulse, with a 10 ms minimum (`EUC_MIN_PULSE`). Clock edges
  within 1 ms of the last are ignored. A 4.2 s pause rewinds pattern and register.
- **TERRAIN.** Orbit `x = (R0 + R) sin(t1)`, `y = R sin(t2 + φ)` over the surface
  `sin(x) cos(y)`, all from the sine table, with linear interpolation on the x lookup.
- **PLUCK.** A trigger writes one period of exciter into a 1024-byte delay line: a falling ramp at
  full strength (a reliable fundamental, which pure noise does not give) plus noise, from none when
  dull to as much as the ramp when bright. The line
  then recirculates through a symmetric 3-tap low-pass (constant delay, so damping does not
  detune), a linear-interpolated fractional tap, and a small loss. The line is 8-bit: writes are
  rounded stochastically with a slight bias toward zero, so tails decay smoothly and end in true
  silence rather than a stuck low-level tone.
- **NOISE.** A sine "body" and band-passed noise (Chamberlin state-variable filter, three octaves
  above the body) share one envelope. The mix knob has flat ends; fully to the sine side with the
  envelope held open it is a clean sine oscillator.
- **LOGISTIC (not in the default list).** `x ← r x (1 − x)` once per clock, r from 2.9 to 4. Once settled, x stays inside
  `[r²(4 − r)/16, r/4]`; that band is stretched to the full output range.
- **SUPERSAW.** Four side saws at −3.1, −1.2, +1.6 and +3.1 % times the detune setting. All five
  start, and restart on IN 3, in phase: evenly spread phases would cancel every harmonic that is
  not a multiple of five at zero detune.
- **VOWEL.** Each pitch period restarts two decaying sine grains at the vowel's first two
  formants, as the original GRAINS firmware does. IN 3 is read as a voltage here (the A3 result
  of the ADC burst, smoothed like the pots) and added to knob 3, so the formant shift has a CV.
- **CHORD.** Five voices with 16-bit phase accumulators (0.48 Hz steps) so they fit the cycle
  budget; the pitch error of a few cents merges with a deliberate ±3/1024-octave detune.
- **CLAPBELL.** One band-pass and one envelope serve both sounds. The clap is a falling ramp
  restarted three times before the tail; the cowbell is two squares.
- **PWM-SAW, TRI-SHAPE, WEST COAST.** Adapted from Kassen Oud's GRAINS firmwares. Each keeps his
  signal path and 8-bit arithmetic, on a 32-bit phase accumulator, and writes the PWM value
  directly (no dither). PWM-SAW gates the saw to zero twice per cycle and smooths each edge with
  one intermediate sample; TRI-SHAPE blends phase distortion with sync and folds asymmetrically;
  WEST COAST ring-modulates two parabolic sines, the second derived from the first's phase.
- **WAVEGRAINS.** 32 tables of 16 steps in flash (`tools/gen_wavetables.py`), stepped by a 16-bit
  accumulator running at 16 times the pitch, with a linear blend toward the next table.
- **BYTEBEAT.** A 32-bit counter advanced by a rate accumulator; eight formulas in 16-bit
  arithmetic, each with one knob-controlled constant.
- **KICK.** A sine with a 24-bit phase. The audio handler only plays it and restarts the
  envelopes on a trigger; the pitch drop is stepped by the control routine (1 ms steps against a
  drop of 30 ms or more), which keeps the handler small.
- **909.** Excerpts of the TR-909 cymbal ROMs kept at their original 6 bits and packed
  four samples to three bytes. The start of each sound plays as recorded (verified bit-exact in
  the simulator); after that its second half loops back and forth under the firmware's own
  envelope. The sound is chosen 1.3 ms after the trigger so that a CV stepped together with the
  trigger is read at its new value.

## Calibration

`VOCT_SPAN` (default 5120: five octaves across the full ADC range) sets the 1 V/oct scale.
`cal_tab` adds a 17-point correction in 1/1024-octave units if a module's input network bends
the scale. Use the tuner build (`make TUNER=1`) with a tuner on the output, measure at
0, 1, 2, 3 and 4 V, adjust, and reflash. The 10-bit ADC resolves 5.9 cents per step.

## Tests

    sim/build.sh                   # once: fetches simavr and builds the harness
    make && python3 sim/run_tests.py
    python3 sim/check_subsets.py   # builds several mode lists and tests each

`sim/harness.c` loads the real `.hex` into simavr's ATmega328P, drives the ADC channels and the
gate pin from a scripted scenario, records OCR2A once per audio interrupt into a WAV file, and
reports interrupt timing. `sim/run_tests.py` runs scenarios and checks the audio with NumPy: pitch
against 1 V/oct, envelopes, chord tones note by note, formant
positions, the Lorenz and logistic fixed points against theory, EEPROM behaviour, the mode-select
gesture, the cycle count of every handler, and that no mode ever drops a sample.
`python3 sim/run_tests.py pluck` runs a subset. Tests only run for modes that are in the build;
`check_subsets.py` is what exercises EUCLID and MELODY, by building lists that include them.

To listen to a mode without hardware:

    sim/build/harness build/grains_multi.hex out.wav 5 ee=mode.bin clock=125,50,300 0:a0=600 0:a1=600 0:a2=600

(see the header of `sim/harness.c`; the EEPROM file is 1024 bytes with byte 0 = 0x48 and byte 1 =
the mode id).

Requirements: a C compiler, Python 3 with NumPy, git, and the avr-libc headers from the Arduino
toolchain (`sim/build.sh` looks in the Arduino IDE's package folder on macOS; edit `AVRINC` there
for other systems). simavr's phase-correct PWM timing is patched by the build script so that the
overflow period is 510 cycles, as on the real chip.

What the simulator cannot tell you: how anything sounds, how the analogue inputs behave near their
limits, and what the output stage does. Its ADC also reads up to two counts low, so pitch is
verified to about 12 cents, not better.

## Things worth checking on a module

- That an open IN 3 reads low. The ground conversion described above should guarantee it; if a
  module still shows phantom triggers with nothing in IN 3, a resistor from the pin to ground
  settles it.
- The 1 V/oct scale near 5 V, where the input clamping diodes start to conduct.
- Crosstalk between knobs at ADC prescaler 32. If knob 2 nudges pitch, change
  `ADC_PRESCALE_BITS` to `_BV(ADPS2) | _BV(ADPS1)` (prescaler 64).
- Whether the output holds DC. On the development module it does not: held CVs sag, and trigger
  pulses drift below the threshold of inputs that load the signal only while it is high.
