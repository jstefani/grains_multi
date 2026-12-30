# Ideas for later

Things discussed and deliberately not built yet. Nothing here is in the firmware.

## KIT: a monophonic mini drum machine

**Status:** brainstormed, shelved. Revisit once the set of drum modes has settled.

### What it is

One mode that plays several drums from a single trigger input, each with its own saved settings.

### How it would work

Every mode's control routine reads three numbers (knob 1, 2, 3 from `g_pot[]`). KIT feeds a drum
those numbers from a saved preset instead of from the knobs. The drum's audio handler and control
routine run unchanged. A kit slot is four bytes in EEPROM: the mode id and three knob values.

So any trigger-driven mode can be a kit voice with no per-drum code: FM, NOISE, CLAPBELL, 909,
PLUCK, and ROUNDHOUSE if it is kept. Non-drum modes would work in a slot too.

### Playing

| Control | Function |
|---|---|
| IN 3 | Trigger |
| IN 1 (knob 1 fully CW), or knob 1 alone | Drum select; level read just after the trigger |
| Knob 2 / IN 2 | Offset on each drum's saved value (noon = as saved) |
| Knob 3 | Offset on each drum's saved knob-3 value (noon = as saved) |

### Configuring a slot

The drum's own mode is the config mode: all three knobs are live there.

1. In the drum's normal mode, dial in the sound.
2. Open the mode selection in the usual way (hold IN 3 high for 2 s, then turn knob 3). The
   firmware snapshots the three knobs at the 2-second mark, before anything moves.
3. In the selection, knob 1 gets one more bank position past the last real bank: "store". There,
   knob 2 picks the kit slot (1 to 7 beeps).
4. Turn knob 3 fully counter-clockwise, as for any selection: the snapshot is saved to that slot
   and the drum mode resumes.

(When this was first sketched the selection used knob 2 for banks and knob 3 for the mode, and
ended when IN 3 was released. The steps above are restated for the selection as it is now.)

### Implementation notes

- A wrapper needs to hold the gate back from the voice until it has read the select CV and
  swapped voices, or the outgoing drum fires for up to 1 ms on the new hit. Simplest: make
  `GATE_IN()` AND the pin with a mask byte that KIT clears and sets.
- On a slot change, do the equivalent of `mode_run()` for the new voice, with its `gate_prev`
  left at 0 so it sees the edge on its first sample.
- The 909 handler reads `g_adc[CH_IN1]` directly for its sound select; in KIT that must come
  from the preset.
- Swapping to PLUCK clears its 1 KB delay line, which adds about 0.4 ms.

### Trade-offs accepted in discussion

- Monophonic: each hit cuts the previous one.
- About 1 ms from trigger to sound, with up to 1 ms of variation.
- No per-hit pitch CV unless IN 2 is assigned to offset knob 1 instead of knob 2.
- Seven zones on a 5 V select CV are 0.7 V each; four would be 1.25 V each.

### Cost

Roughly 500 to 700 bytes of flash, no extra CPU while a drum sounds. Does not fit the private
(909) build without freeing space, for example by dropping the 909 crash. Fits the public build.

### Open choices

1. Slots: 7 (one bank on knob 3) or 4 (easier CV zones). Leaning 7.
2. IN 2: offset each drum's knob 2 (timbre) or knob 1 (pitch). Leaning pitch.

### Related small idea

Accent from trigger height: IN 3's voltage is readable as well as its edge, so a taller trigger
could hit harder. A few bytes per drum mode; independent of KIT.
