# GRAINS Multi: User Guide

Twenty-four sound modes in one firmware for the Ginko Synthese GRAINS: eight oscillators, eight triggered voices, and eight variants of those with altered controls. Pick a mode with the knobs; it is remembered.

## About the output

The GRAINS output is built for audio. It passes sound, but it does not hold a steady voltage: anything slow drifts back toward 0 V within a second or so, and trigger pulses from it are not dependable for driving other modules. That is the hardware (a capacitor in the output), not the firmware.

So this firmware is audio only: every mode is something to listen to. Modes that put out control voltages or triggers exist in the source but are switched off.

## Panel

| Panel | Role |
|---|---|
| IN 1 + P1 | CV input with attenuator. Nothing patched: P1 is a plain knob. |
| IN 2 + P2 | Same. |
| IN 3 | Gate / trigger input. No knob. Needs about 3 V to register. |
| P3 | Plain knob. No jack. |
| OUT | Audio (and modulation, see above). |

With a CV patched, the knob scales that CV. Fully CW passes it at full strength.

## Choosing a mode

The modes are in three banks of eight. **Knob 1 picks the bank, knob 2 picks the mode in it, and turning knob 3 fully counter-clockwise confirms.**

Modes are numbered 1 to 8 within their bank, the same number the module beeps: bank 2, mode 3 is the middle tone followed by three beeps.

| Knob 2 window | Beeps | Bank 1: oscillators (knob 1 in its left third, low tone) | Bank 2: triggered voices (knob 1 in its middle third, middle tone) | Bank 3: variants (knob 1 in its right third, high tone) |
|---|---|---|---|---|
| 1 (fully CCW) | 1 | 1 CHORD | 1 PLUCK | 1 CHORD 2 |
| 2 | 2 | 2 SUPERSAW | 2 BYTEBEAT | 2 VOWEL 2 |
| 3 | 3 | 3 VOWEL | 3 FM | 3 WAVECHORD |
| 4 | 4 | 4 TERRAIN | 4 FM-LOCK | 4 RESO |
| 5 | 5 | 5 PWM-SAW | 5 NOISE | 5 DRUM |
| 6 | 6 | 6 TRI-SHAPE | 6 CLAPBELL | 6 METAL |
| 7 | 7 | 7 WEST COAST | 7 909 | 7 ZAP |
| 8 (fully CW) | 8 | 8 WAVEGRAINS | 8 KICK | 8 SUB |

**To open the selection**, at any time: **shake knob 3**. Turn it quickly back and forth three times, each swing going past the 9 o'clock and 3 o'clock positions, without pausing for more than half a second. It does not need to reach the end stops. You hear the bank tone when the selection opens. Nothing needs to be patched.

**Then:**

1. Leave knob 3 somewhere away from fully counter-clockwise.
2. Set knob 1 for the bank. When the bank changes you hear one long tone: low for bank 1, an octave higher for bank 2, another octave higher for bank 3.
3. Set knob 2 for the mode. You hear 1 to 8 short beeps for its place in the bank.
4. **Turn knob 3 fully counter-clockwise.** The mode starts and is saved.

Once you have confirmed, the selection is closed and knob 3 is an ordinary control again. To open it another time, shake knob 3 again.

Things to know

- Only the shake opens the selection. Knob 3 has no jack, so no CV, gate or clock can do it, and neither can an ordinary turn, a slow sweep or a small wiggle around one spot.
- At power-up the last mode simply runs.
- Stop shaking when you hear the tone. If you carry on and hit the counter-clockwise end stop a second or more later, that counts as confirming.
- **Changed your mind, or got here by accident?** Leave the knobs alone. If the choice has not changed for 15 seconds, the selection closes and the mode you were in carries on. Nothing is saved.
- Sweeping knob 3 straight down to its end stop does not confirm. It has to be seen away from the end stop first, at least a second after the selection opened.
- **If CVs are patched into IN 1 or IN 2**, those knobs only scale the CV. Fully CCW still works (bank 1, mode 1 of the bank). For anything else, unplug them while choosing, or make sure the CV is high.
- All three knobs end up wherever you left them, so set them for the new mode afterwards. Knob 3 will be at minimum.
- Turn the volume down while selecting. The tones come out of OUT.

---

## Bank 1, mode 1: CHORD

![CHORD](img/chord.svg)

A whole chord from one pitch input.

| Control | Function |
|---|---|
| P1 / IN 1 | Root note. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Chord, 12 zones (below). |
| P3 | Waveform, 4 zones: sine, triangle, saw, square. |
| IN 3 | Each trigger moves to the next inversion: root position, 1st, 2nd, 3rd, and round again. |

| P2 zone | Chord | P2 zone | Chord |
|---|---|---|---|
| 1 | Octaves | 7 | Minor 7 |
| 2 | Fifth | 8 | Dominant 7 |
| 3 | Sus2 | 9 | Major 7 |
| 4 | Sus4 | 10 | Minor 9 |
| 5 | Minor | 11 | Major 9 |
| 6 | Major | 12 | Diminished 7 |

Chords with fewer than five notes add the root an octave below, for weight. The voices are very slightly detuned so the chord shimmers a little.

Things to try

- **Pad:** triangle or saw into a filter, slow attack.
- **Organ:** sine.
- **Chord sequence:** a stepped CV into IN 2 changes chord type; IN 1 moves the root.
- **Movement:** clock IN 3 to re-voice the chord in time.

Notes

- With five voices the level per note is lower than a single oscillator. That is normal.
- Saw and square get gritty in the top octave.
- Pitch is slightly coarser here than in the other modes (within a few cents), which blends into the built-in detune.

---

## Bank 1, mode 2: SUPERSAW

![SUPERSAW](img/supersaw.svg)

Five sawtooth oscillators stacked on one pitch: the big, wide synth sound.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Detune. CCW: all five in unison. CW: spread about half a semitone either side. |
| P3 | Mix. CCW: one plain saw. CW: all five at equal level. |
| IN 3 | Trigger restarts all five in step, for a hard, consistent attack on every note. |

Things to try

- **Plain saw oscillator:** P3 fully CCW.
- **Classic supersaw:** P3 fully CW, P2 at 10 to 11 o'clock. Run it into a filter.
- **Slow swirl:** P2 just above minimum.
- **Punchy bass:** send the note's gate to IN 3 as well.

---

## Bank 1, mode 3: VOWEL

![VOWEL](img/vowel.svg)

A voice-like tone, in the style of the original GRAINS firmware.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Vowel. Sweeps A, E, I, O, U, blending from one to the next. |
| P3 | Size. Noon is natural. CCW: larger, darker voice. CW: smaller, brighter. |
| IN 3 | Size CV, added to P3. 0 to 5 V covers the whole range. |

IN 3 has no attenuator: set the starting point with P3 and the CV moves the size up from there, stopping at the top of the range. With P3 fully CCW, 2.5 V is the natural size. Negative voltages do nothing. With nothing patched, P3 works alone.

Things to try

- **Talking bass:** low pitch, slow LFO or envelope into IN 2.
- **Choir-ish:** mid pitch, P3 slightly above noon.
- **Robot:** sequence IN 2 with a stepped CV.
- **Opening mouth:** P3 around 9 o'clock, an envelope into IN 3.

It sounds most like a voice in the lower two or three octaves.

---

## Bank 1, mode 4: TERRAIN

![TERRAIN](img/terrain.svg)

An oscillator whose tone goes from a sine to dense, folded harmonics.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Fold depth. CCW: near-sine. CW: bright and buzzy. |
| P3 | Colour (see below). |
| IN 3 | Hard sync. Each rising edge restarts the waveform. |

**P3, lower half:** shifts two internal waves against each other, 0 to 90 degrees. Changes the harmonic balance without changing pitch. Only audible with P2 turned up.

**P3, upper half:** sets the second wave to a multiple of the first, 1× to 5×. It snaps gently to whole numbers (stable, harmonic). Between them the tone beats and turns inharmonic.

Things to try

- **Filter-sweep substitute:** envelope into IN 2, P2 as depth.
- **Sync lead:** another oscillator's square into IN 3, sweep P1.
- **Level tip:** with P3 fully CCW the sound gets quieter as P2 goes up. Move P3 slightly off minimum to bring it back.

For pitch CV, set P1 fully CW and tune at the source.

---

## Bank 1, mode 5: PWM-SAW

![PWM-SAW](img/pwmsaw.svg)

A sawtooth with the Juno-style "PWM" chop, and noise on a crossfade. From plain saw to hoover.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | PWM amount. CCW: plain saw. Turning up cuts a wider and wider gap into each half of the wave. |
| P3 | Saw to noise. CCW: all saw. CW: all white noise. |
| IN 3 | Trigger restarts the wave. |

Things to try

- **Plain saw:** P2 and P3 fully CCW.
- **Hoover / PWM pad:** slow LFO into IN 2 with P2 around noon.
- **Breathy lead:** P3 at 9 to 10 o'clock.

After Kassen Oud's "PWM-SAW" firmware for the GRAINS.

---

## Bank 1, mode 6: TRI-SHAPE

![TRI-SHAPE](img/trishape.svg)

A triangle oscillator that can be bent and folded: soft and flutey at one end, hard and nasal at the other.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Wave folding. CCW: plain triangle. CW: folded several times, bright. |
| P3 | Phase distortion. Bends the triangle toward a sync-sweep sound. |
| IN 3 | Trigger restarts the wave. |

Things to try

- **Soft bass / flute:** P2 and P3 low.
- **Sync sweep:** sweep P3 with P2 around 9 o'clock.
- **Envelope into IN 2** for a filter-like attack.

The folding is stronger on one half of the wave than the other, which keeps the low end. It is a little quieter than the other oscillators when P2 is fully CCW.

After Kassen Oud's "Tri-Shape2" firmware for the GRAINS.

---

## Bank 1, mode 7: WEST COAST

![WEST COAST](img/westcoast.svg)

Two sine-like oscillators multiplied together and then folded: the classic "start simple and add harmonics" approach.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Wave folding. |
| P3 | Interval of the second oscillator above the first: unison at CCW, two octaves up at CW. It is locked to the first, so any setting stays in tune. |
| IN 3 | Trigger restarts the wave. |

Things to try

- **Mellow and hollow:** P2 low, sweep P3 slowly.
- **Bright and vocal:** P2 past noon, P3 around 10 o'clock.
- **Envelope or LFO into IN 2.**

It overlaps with TERRAIN, which also multiplies and folds two waves. The difference is that here the second oscillator is locked, so in-between settings of P3 give a steady buzz where TERRAIN beats and drifts.

After Kassen Oud's "West Coast Osc" firmware for the GRAINS.

---

## Bank 1, mode 8: WAVEGRAINS

![WAVEGRAINS](img/wavegrains.svg)

Thirty-two tiny wavetables, each only 16 steps long, most of them random shapes. Stepped, buzzy and digital, each with its own fixed colour.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Sweep from the chosen table toward the next one. |
| P3 | Table, 32 positions. |
| IN 3 | Trigger restarts the wave. |

Landmarks on P3 among the random tables: a square at fully CCW, a sine a quarter of the way up, a sawtooth at noon, a square two octaves up at three quarters.

Things to try

- **Find a colour:** step through P3 with P2 at CCW.
- **Movement:** LFO into IN 2 morphs between two neighbouring tables.
- **Chiptune:** the square and saw landmarks, sequenced.

The idea comes from Janne G:son Berg's "Wavegrains" firmware for the GRAINS. The tables here are different from that firmware's.

---

## Bank 2, mode 1: PLUCK

![PLUCK](img/pluck.svg)

A plucked string. One trigger in, one pluck out.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Brightness. CCW: soft and dull, like a thumb. CW: bright, with a strong burst of noise added to the pluck itself for a fuller, louder note with more bite, like a pick. |
| P3 | Sustain. CCW: short, muted. CW: long. Fully CW: rings almost indefinitely. |
| IN 3 | Pluck. |

High notes always die faster than low ones, as on a real string. A new pluck replaces the old note. With P2 turned up, no two plucks are quite the same, because the noise in each one is different.

Things to try

- **Bass:** P1 low, P2 at 10 o'clock, P3 at 1 o'clock.
- **Muted pluck / kalimba:** P2 low, P3 at 9 o'clock.
- **Drone string:** P3 fully CW, pluck once, then move P1.
- **Moving tone:** slow LFO into IN 2.

For pitch CV, set P1 fully CW and tune at the source.

---

## Bank 2, mode 2: BYTEBEAT

![BYTEBEAT](img/bytebeat.svg)

Formula music: a counter runs and a one-line calculation turns it into sound. Each formula is a complete little piece, with rhythm, melody and noise, in gloriously rough 8-bit.

| Control | Function |
|---|---|
| P1 / IN 1 | Speed. Changes pitch and tempo together. |
| P2 / IN 2 | Formula, 8 zones. |
| P3 | A number inside the formula. Changes the tune, sometimes drastically. |
| IN 3 | Trigger restarts the piece from the beginning. |

Things to try

- Pick a formula with P2, then sweep P3 slowly and stop where it sounds good.
- Trigger IN 3 every bar or two to keep it locked to your patch.
- Run it through a filter or a VCA with an envelope to tame it.
- Some P3 positions go silent or drone in some formulas. Keep turning.

---

## Bank 2, mode 3: FM

![FM](img/fm.svg)

A two-operator FM drum voice. One trigger in, one hit out.

| Control | Function |
|---|---|
| P1 / IN 1 | Pitch. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Timbre: 8 zones, one per FM ratio (see below). |
| P3 | Decay, 10 ms to 4 s. Fully CW: drone, always on. Below noon it also adds a pitch drop. |
| IN 3 | Trigger. |

**P3 and the pitch drop.** With P3 below noon, each hit starts higher and falls to the set pitch, the classic drum sweep. The shorter the decay, the bigger the drop, up to an octave at fully CCW. Above noon there is no drop, so long notes and bells stay in tune.

**P2 zones.** The knob is split into 8 equal zones. Inside each zone the FM amount starts at zero, peaks in the middle, and returns to zero. So the edge of every zone is a clean sine, and the middle is the brightest.

| Zone | Ratio | Sound |
|---|---|---|
| 1 | 0.5 | Sub, hollow |
| 2 | 1 | Classic kick / tom "pew" |
| 3 | 2 | Woody, square-ish |
| 4 | 3 | Bright, nasal |
| 5 | 5 | Thin, glassy |
| 6 | 1.41 | Metallic, clangy |
| 7 | 3.5 | Bell |
| 8 | 7.13 | Hi-hat, tin |

The FM amount follows the envelope, so every hit starts bright and mellows as it fades.

Starting points

- **Kick:** P1 low (8 o'clock), P2 middle of zone 2, P3 at 10 o'clock.
- **Tom:** same, P1 higher, P3 at 11 o'clock.
- **Hat:** P1 high, P2 middle of zone 8, P3 near minimum.
- **Bell:** P2 middle of zone 7, P3 at 2 o'clock.
- **FM oscillator:** P3 fully CW (drone), sequence IN 1, sweep IN 2 with an LFO.

For pitch CV, set P1 fully CW. There is no fine-tune knob; tune at the sequencer.

---

## Bank 2, mode 4: FM-LOCK

![FM-LOCK](img/fmlock.svg)

The same voice as FM with one change: **a new trigger is ignored until the current hit has faded** to about an eighth of its level.

Feed it a fast clock and P3 (decay) decides how many clock pulses are skipped. Short decay: every pulse plays. Longer: every 2nd, 3rd, 4th. It behaves as a clock divider you set by ear.

Drone (P3 fully CW) never fades, so nothing retriggers.

---

## Bank 2, mode 5: NOISE

![NOISE](img/noise.svg)

A noise drum: snares, hats, shakers. Complements the FM mode, which has no noise. It also doubles as a plain sine oscillator.

| Control | Function |
|---|---|
| P1 / IN 1 | Tune. Sets the pitch of the tonal part and, with it, how high the noise sits. |
| P2 / IN 2 | Mix. CCW: tone only. CW: noise only. |
| P3 | Decay, 10 ms to 4 s. Fully CW: always on (a noise source). |
| IN 3 | Trigger. |

Starting points

- **Snare:** P1 at 11 o'clock, P2 at 1 o'clock, P3 at 10 o'clock.
- **Closed hat:** P1 fully CW, P2 fully CW, P3 near minimum.
- **Open hat:** same, P3 at 11 o'clock.
- **Low thud:** P1 low, P2 CCW.
- **Filtered noise source:** P3 fully CW, P2 CW, sweep P1.

**As a sine oscillator.** P2 fully CCW and P3 fully CW gives a steady sine wave, 1 V/oct on IN 1, C1 at 0 V to C6 at 5 V. Set P1 fully CW for pitch CV and tune at the source.

- With P3 below maximum it becomes a sine with its own decay envelope, fired by IN 3: a simple pinged tone, or a sub kick at low pitch. Each trigger restarts the wave from zero, so there is no click.
- Bring P2 up slightly to add breath to the tone.
- It is an 8-bit sine: clean enough for a sub, a test tone or an FM source, not a hi-fi reference.

---

## Bank 2, mode 6: CLAPBELL

![CLAPBELL](img/clapbell.svg)

Two drum sounds the other modes cannot make: a hand clap and a cowbell. P2 chooses which.

| Control | Clap (P2 in the lower half) | Cowbell (P2 in the upper half) |
|---|---|---|
| P1 / IN 1 | Tone: dark to bright | Pitch |
| P2 / IN 2 | Burst spacing: loose (CCW) to tight (noon) | Interval between its two tones: narrow to wide |
| P3 | Decay | Decay |
| IN 3 | Trigger | Trigger |

Starting points

- **Clap:** P1 at noon, P2 at 9 o'clock, P3 at 11 o'clock.
- **Tight snap:** P2 just under noon, P3 at 9 o'clock.
- **Cowbell:** P1 at noon, P2 at 2 o'clock, P3 at 10 o'clock.
- **Agogo / metal ping:** cowbell with P1 high, P2 fully CW.

A CV on IN 2 that crosses the middle switches between clap and cowbell from hit to hit.

---

## Bank 2, mode 7: 909

![909](img/909.svg)

Hi-hats, ride and crash played from the TR-909's original 6-bit sample data.

| Control | Function |
|---|---|
| IN 3 | Trigger. |
| P1 / IN 1 | Sound, in four equal zones: closed hat, open hat, ride, crash. |
| P2 / IN 2 | Decay, 10 ms to 4 s. Fully CW: held. |
| P3 | Tune. Noon is the original pitch; an octave down at CCW, an octave up at CW. |

How it behaves

- One sound at a time. A new hit cuts the previous one, so a closed hat chokes an open hat, as on the real machine.
- The sound is chosen at the moment of the trigger. Send a stepped CV to IN 1 (P1 fully CW) to play a whole hat pattern from one trigger stream: roughly 0 V closed, 1.5 V open, 3 V ride, 4.5 V crash.
- The closed hat is short and ends by itself. The others ring for as long as P2 allows. A CV into IN 2 gives each hit its own length: short for a tight hat, long for an open one.
- Only the first part of each sound is the original recording (the full set is five times too big for the chip). After that the tail is a loop. Short and medium decays sound right; a very long ride or crash will sound more static than a real 909.

Starting points

All with P3 at noon (original pitch):

- **Closed hat:** P1 CCW, P2 at 9 o'clock.
- **Open hat:** P1 at 10 o'clock, P2 at noon.
- **Ride:** P1 at 2 o'clock, P2 at 1 o'clock.
- **Crash:** P1 CW, P2 at 2 to 3 o'clock.
- **Lo-fi trash:** any sound with P3 well below noon.

---

## Bank 2, mode 8: KICK

![KICK](img/kick.svg)

A bass drum: a sine that drops onto its resting note while it fades.

| Control | Function |
|---|---|
| IN 3 | Trigger. |
| P1 / IN 1 | Tune. The pitch the drum settles on. 1 V/oct, C1 at 0 V up to C6 at 5 V. |
| P2 / IN 2 | Punch. How far above that pitch each hit starts: none at CCW, three octaves at CW. The drop takes about 30 ms. |
| P3 | Decay, 10 ms to 4 s. Fully CW: held, a plain sine oscillator. |

Starting points

- **Kick:** P1 at 8 to 9 o'clock, P2 at noon, P3 at 10 o'clock.
- **Long 808-style boom:** P1 low, P2 at 10 o'clock, P3 at 2 o'clock. Sequence IN 1 for a bass line.
- **Tom:** P1 at 10 to 11 o'clock, P2 at 9 o'clock, P3 at 11 o'clock.
- **Zap:** P1 at noon or above, P2 fully CW, P3 short.

An envelope or accent CV into IN 2 makes some hits harder than others. With a new trigger the sine restarts from zero, so fast rolls stay even.

---

## Bank 3: variants

Each mode in bank 3 is one of the modes above with something changed. Only the differences are listed; everything else works as in the mode it comes from.

## Bank 3, mode 1: CHORD 2

CHORD with twelve other chords on P2.

| P2 zone | Chord | P2 zone | Chord |
|---|---|---|---|
| 1 | Stacked fifths | 7 | 7 sus 4 |
| 2 | Stacked fourths | 8 | Major 7 #11 |
| 3 | Add 9 | 9 | Minor 11 |
| 4 | Minor add 9 | 10 | Augmented |
| 5 | 6 | 11 | Whole tones |
| 6 | Minor 6 | 12 | Semitone cluster |

P1, P3 and IN 3 as in CHORD: root, waveform, next inversion. The zones run from open and consonant to dense and dissonant.

## Bank 3, mode 2: VOWEL 2

VOWEL with formants that follow the pitch instead of staying put. At C3 it sounds exactly like VOWEL; above and below, the whole sound is transposed. It is less a voice and more a resonant oscillator with five timbres, and it keeps its character over the whole pitch range.

P1, P2, P3 and IN 3 as in VOWEL: pitch, vowel, size, size CV.

## Bank 3, mode 3: WAVECHORD

The chords of CHORD, played with the wavetables of WAVEGRAINS.

| Control | Function |
|---|---|
| P1 / IN 1 | Root pitch, 1 V/oct. |
| P2 / IN 2 | Chord, the same twelve as CHORD. |
| P3 | Wavetable, 32 zones, the same tables in the same order as WAVEGRAINS. |
| IN 3 | Each trigger: next inversion. |

There is no sweep between neighbouring tables here: the tables change in steps.

## Bank 3, mode 4: RESO

NOISE with a resonant filter. It is noise only (no sine body), and P2 is the resonance instead of the mix.

| Control | Function |
|---|---|
| IN 3 | Trigger. |
| P1 / IN 1 | Tune: where the noise band sits, 260 Hz to about 4.8 kHz. |
| P2 / IN 2 | Resonance. CCW: the plain noise band of NOISE. CW: a narrow, ringing, whistling peak. |
| P3 | Decay, 10 ms to 4 s. Fully CW: always on. |

Starting points

- **Shaker:** P1 high, P2 at noon, P3 short.
- **Wind:** P3 fully CW, P2 at 2 o'clock, slow LFO into IN 1.
- **Zap:** P2 fully CW, P3 short, an envelope into IN 1.

## Bank 3, mode 5: DRUM

PLUCK turned into a drum. Each sample going round the string has a chance of being flipped upside down, which breaks the pitch up into noise.

| Control | Function |
|---|---|
| IN 3 | Hit. |
| P1 / IN 1 | Size. At low P2 it is still the pitch; as P2 rises it becomes how big and how long the drum is: low is large and long, high is small and short. |
| P2 / IN 2 | String to drum. Fully CCW: a plucked string. A little: a buzzing, rattling string. CW: a burst of noise with no pitch. |
| P3 | Sustain, as in PLUCK. With P2 turned up the sound is short whatever P3 says. |

Brightness is fixed. The most interesting sounds are in the first third of P2.

## Bank 3, mode 6: METAL

FM with eight other ratios on P2, none of them harmonic: 1.19, 1.63, 2.09, 2.41, 2.76, 3.14, 4.23, 5.43. Bells, gongs, clangs.

P1, P3 and IN 3 as in FM: pitch, decay (with pitch drop below noon, drone at fully CW), trigger. As in FM, the FM amount peaks in the middle of each P2 zone and is zero at its edges.

## Bank 3, mode 7: ZAP

KICK with a wider, slower drop: syndrum, laser, tom.

| Control | Function |
|---|---|
| P2 / IN 2 | How far above the resting pitch a hit starts: none at CCW, four octaves at CW. The drop takes about 90 ms. |

P1, P3 and IN 3 as in KICK: tune, decay, trigger.

## Bank 3, mode 8: SUB

KICK with no click. A deep, soft bass drum.

- The level swells over 3 ms instead of jumping.
- The sine is not restarted by a hit, so a new hit while the last one still rings is smooth too.
- P2 sets a gentle drop: at most one octave, over about 90 ms.

P1, P3 and IN 3 as in KICK: tune, decay, trigger.

Starting point: P1 at 8 to 9 o'clock, P2 at 10 o'clock, P3 at noon.

---

## Tuner

For checking pitch tracking. The tuner is not in the normal firmware: it is a separate calibration build. Build with `make TUNER=1` (or, in the Arduino IDE, change `#define ENABLE_TUNE_MODE 0` to `1` near the top of `grains_multi.ino`) and flash it. That build starts in the tuner at every power-up, in place of the stored mode, and plays a plain tone that follows IN 1. Nothing is saved. When you are done, flash the normal build again.

Expected: 0 V = C1 (32.7 Hz), 1 V = C2, 2 V = C3, 3 V = C4, 4 V = C5, with P1 fully CW.

### Trimming the 1 V/oct scale

If octaves come out too narrow or too wide on your module, two values near the top of `grains_multi.ino` correct it. Both need a rebuild and a reflash (see `README.md`).

You need a tuner that shows cents and a pitch CV source you trust.

**Measure with the module in the case, on its normal power.** The pitch scale depends on the supply voltage, and USB power reads differently. So each round is: flash the tuner build over USB, put the module back on its power, measure.

**Step 1: overall scale (`VOCT_SPAN`, default 5120).**

1. Flash the tuner build (above) and power up. P1 fully CW.
2. Send 1 V and note the pitch. Send 4 V and note the pitch. Stay away from 0 V and 5 V; the ends of the range are the least accurate.
3. Work out the distance between the two in cents. It should be 3600 (three octaves).
4. New value = current value × 3600 ÷ measured cents. Round to a whole number.
5. Change the `#define VOCT_SPAN` line, rebuild, flash, measure again.

Example: 1 V to 4 V measures 3565 cents, so octaves are narrow. 5120 × 3600 ÷ 3565 = 5170.

One step of `VOCT_SPAN` moves the top of the range by about 1.2 cents. Readings wobble by a few cents because the input resolves about 6 cents per step, so do not chase the last cent.

**Step 2: bends in the scale (`cal_tab`), only if needed.**

If the octaves are right in the middle but still drift toward the ends, fill in `cal_tab`. It holds 17 corrections, one for every 0.3125 V from 0 V to 5 V (entry 0 = 0 V, entry 8 = 2.5 V, entry 16 = 5 V). The firmware blends between neighbours.

1. Send the voltage for an entry and read how many cents the note is off.
2. Entry = error in cents ÷ 1.17, with the sign flipped: a sharp note gets a negative number, a flat note a positive one. Whole numbers, −127 to 127.
3. Leave entries at 0 where the note is already right. You do not have to measure all 17; every 1 V (entries 3, 6, 10, 13 are close) is a fair start.

Example: at 2.5 V the note is 7 cents sharp. Entry 8 = −6.

If every note is off by the same amount, that is not a scale problem. Tune at the CV source.

## Troubleshooting

| Symptom | Cause |
|---|---|
| No sound in PLUCK, FM, FM-LOCK, NOISE, CLAPBELL, 909, KICK, RESO, DRUM, METAL, ZAP or SUB | These wait for a trigger at IN 3 (FM, NOISE, KICK, RESO, METAL, ZAP and SUB: or turn P3 fully CW for a drone). |
| BYTEBEAT is silent | Some P3 positions are. Turn P3, or try another formula on P2. |
| Mode will not change | Shake knob 3 wider and faster: three times back and forth, past 9 and 3 o'clock each time, no pause longer than half a second. Then finish by turning knob 3 fully counter-clockwise. |
| The selection opens while playing | Knob 3 was swung widely back and forth three times in a row. Leave the knobs alone for 15 seconds and the mode carries on. |
| Stuck in the selection (beeps, no sound) | Turn knob 3 up a little, then fully counter-clockwise. Or leave everything alone for 15 seconds. |
| Cannot reach bank 2 or 3, or the mode you want | Something is patched into IN 1 or IN 2. Unplug it while choosing. |
| A plain tone plays instead of the mode | The tuner build is flashed. Flash the normal build (`make`, or `ENABLE_TUNE_MODE 0`). |
| Pitch is flat with CV patched | P1 is not fully CW. |
| Octaves get wider or narrower up the range | The scale needs trimming for your module. See "Trimming the 1 V/oct scale" under Tuner. |
| Notes slightly out of tune | The input resolves about 6 cents per step. Normal for this hardware. |
| Small thump at power-up | Normal. |

## Good to know

- Audio is 8-bit at 31 kHz. Quiet tails are gritty; that is the hardware.
- Knob and CV changes take a few milliseconds to land. Triggers, clock and sync are immediate.
- Building, flashing and technical details: see `README.md` and `DESIGN.md`.
