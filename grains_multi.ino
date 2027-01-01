/*
 * grains_multi - multi-mode firmware for the Ginko Synthese GRAINS
 * (Arduino Nano / ATmega328P @ 16 MHz).  See README.md and USER_GUIDE.md.
 *
 * Copyright (C) 2026 the grains_multi authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option)
 * any later version.  It is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General
 * Public License (LICENSE) for more details.
 *
 * The PWM-SAW, TRI-SHAPE and WEST COAST modes are adapted from GRAINS
 * firmwares by Kassen Oud, released under GPL-2.0-or-later.
 *
 * Not affiliated with or endorsed by Ginko Synthese, Roland, or Super
 * Synthesis.  Sources of the ideas used here are in ACKNOWLEDGEMENTS.md.
 *
 * Which modes are built, and their order on P3, is set by MODE_LIST below.
 * Each mode is one self-contained block further down (state, audio handler,
 * control routine, init, and a one-line descriptor); the core never names a
 * mode.  A mode that is not in the list costs no flash and no RAM.
 *
 * Hardware:  IN1+P1 -> A2    IN2+P2 -> A1    IN3 -> A3    P3 -> A0
 *            OUT    <- D11 (OC2A, Timer2 phase-correct PWM, 31372.5 Hz)
 *
 * The sketch supplies its own main(): nothing from the Arduino core is linked
 * (no Timer0 millis, no Serial, no analogRead).  Builds in the Arduino IDE
 * (board "Arduino Nano") or with the Makefile (plain avr-gcc).
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <avr/eeprom.h>
#include <util/atomic.h>
#include <util/delay_basic.h>
#include <string.h>
#include <stdint.h>

/* The build optimises for size (-Os).  Only the audio handlers, where cycles
 * matter, are compiled for speed: see AUDIO_ISR. */
#define FAST __attribute__((optimize("O2")))

/* -------------------------------------------------------------- mode list */

/* The modes in this build, in their order on P3 (beep 1, 2, 3 ...).  Delete
 * or comment out a line to leave a mode out; reorder lines to reorder the
 * knob.  Approximate cost of each is noted.  The stored mode survives edits
 * here because the EEPROM holds a mode's fixed id, not its position.
 * Can also be set from the build: -D'MODE_LIST(X)=MODE_fm(X) MODE_euclid(X)' */
#ifndef MODE_LIST
#define MODE_LIST(X) \
  /* bank 1: oscillators */ \
  MODE_chord(X)      /* five-voice chords, four waveforms  0.7 KB           */ \
  MODE_supersaw(X)   /* five detuned saws                  0.6 KB           */ \
  MODE_vowel(X)      /* formant voice                      0.8 KB           */ \
  MODE_terrain(X)    /* wave-terrain oscillator            0.7 KB           */ \
  MODE_pwmsaw(X)     /* PWM saw + noise                    0.4 KB           */ \
  MODE_trishape(X)   /* phase-distorted, folded triangle   0.5 KB           */ \
  MODE_westcoast(X)  /* synced sine pair, ring mod, fold   0.6 KB           */ \
  MODE_wavegrains(X) /* 32 stepped wavetables              0.9 KB           */ \
  /* bank 2: triggered voices */ \
  MODE_pluck(X)      /* Karplus-Strong string              1.1 KB + 1 KB RAM */ \
  MODE_bytebeat(X)   /* one-line formula audio             0.9 KB           */ \
  MODE_fm(X)         /* 2-op FM drum voice                 0.9 KB           */ \
  MODE_fm_lock(X)    /* ... ignoring triggers while it rings (needs no more) */ \
  MODE_noise(X)      /* noise / tone percussion, sine osc  1.0 KB           */ \
  MODE_clapbell(X)   /* hand clap and cowbell              1.1 KB           */ \
  MODE_m909(X)       /* TR-909 hats and cymbals, 16 KB.  Skipped if         */ \
                     /* tr909_data.h is deleted (see README).                */ \
  MODE_kick(X)       /* sine kick / bass drum              0.5 KB           */ \
  /* bank 3: variants.  Each reuses the code of a mode above and needs it. */ \
  MODE_chord2(X)     /* CHORD with twelve other chords                      */ \
  MODE_vowel2(X)     /* VOWEL with formants that follow the pitch           */ \
  MODE_wavechord(X)  /* CHORD played with the WAVEGRAINS tables             */ \
  MODE_reso(X)       /* NOISE with a resonant filter                        */ \
  MODE_drum(X)       /* PLUCK as a Karplus-Strong drum                      */ \
  MODE_metal(X)      /* FM with eight inharmonic ratios                     */ \
  MODE_zap(X)        /* KICK with a wide, slow drop                         */ \
  MODE_sub(X)        /* KICK with a soft attack: no click                   */
/* The default list is audio only.  In the source but not listed, because the
 * stock GRAINS output is AC-coupled (a series capacitor) and control signals
 * do not survive it well:
 *   MODE_chaos(X)    Lorenz attractor, LFO to audio rate (1.7 KB).  Fine as a
 *                    noise source; as a slow CV it sags.
 *   MODE_logistic(X) clocked logistic-map CV (0.6 KB).  Held values sag.
 *   MODE_euclid(X)   Euclidean x Turing trigger sequencer (0.9 KB).  Its
 *                    pulses drift below a receiving module's threshold.
 *   MODE_melody(X)   clocked, quantised pitch CV (0.8 KB).  Notes sag.
 * Add them to the list if your module's output capacitor has been bridged. */
#endif

/* ------------------------------------------------------------------ config */

#define ADC_PRESCALE_BITS (_BV(ADPS2) | _BV(ADPS0)) /* /32: 500 kHz, ~26 us/conv */
#define CTL_DIV        16      /* control rate = 15625 / 16 = 977 Hz (Timer1 ticks) */
#define CTL_HZ         977
/* Mode selection opens on a shake of P3: WIGGLE_HITS arrivals in alternating
 * outer quarters of its travel, each within WIGGLE_GAP of the one before. */
#define WIGGLE_LO      256               /* P3 below this (raw ADC) = low side   */
#define WIGGLE_HI      768               /* P3 above this           = high side  */
#define WIGGLE_HITS    6                 /* three times back and forth           */
#define WIGGLE_GAP     (CTL_HZ * 6 / 10) /* longest pause between arrivals: 0.6 s */
#define BANK_SIZE      8                 /* modes per bank: P1 picks the bank, P2 the mode */
#ifndef ENABLE_TUNE_MODE
#define ENABLE_TUNE_MODE 0               /* 1: calibration build, starts in the tuner instead
                                            of the stored mode (or: make TUNER=1)          */
#endif

#define VOCT_SPAN      5120    /* pitch units (1/1024 oct) across the full ADC range:
                                  5 V = 5 octaves.  Trim this for 1 V/oct scale.   */
#define FM_LOCK_LEVEL  0x2000  /* FM-LOCK: retrigger allowed below this env level  */
#define RHO_MIN        (15 * 256)        /* Lorenz rho range 15..48, Q8.8          */
#define RHO_SPAN       (33 * 256)
#define MELODY_OCT     13107   /* MELODY: 16-bit output units per octave.  65536 / 5
                                  assumes OUT spans exactly 0..5 V; trim so that
                                  octaves from MELODY are in tune on a given module. */
#define PLUCK_N        1024    /* PLUCK delay line (bytes of RAM), power of two    */
#define EUC_MIN_PULSE  314     /* EUCLID: shortest output pulse in samples (10 ms).
                                  Longer clock pulses are followed as they are.    */

#define EE_MAGIC_ADDR  ((uint8_t *)0)
#define EE_MODE_ADDR   ((uint8_t *)1)
#define EE_MAGIC       0x48    /* layout 2: EE_MODE holds a mode id */

/* ADC channel numbers */
#define CH_POT3 0   /* A0: P3                    */
#define CH_IN2  1   /* A1: IN2 through P2        */
#define CH_IN1  2   /* A2: IN1 through P1        */
#define CH_IN3  3   /* A3: IN3 direct (also read digitally as gate/clock/sync) */

#define GATE_IN() (PINC & _BV(PC3))

/* ------------------------------------------------------------------ tables */

// 256-entry signed sine, +-127
static const int8_t sine_tab[256] PROGMEM = {
  0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,
  49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,
  90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,
  117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,
  127,127,127,127,126,126,126,125,125,124,123,122,122,121,120,118,
  117,116,115,113,112,111,109,107,106,104,102,100,98,96,94,92,
  90,88,85,83,81,78,76,73,71,68,65,63,60,57,54,51,
  49,46,43,40,37,34,31,28,25,22,19,16,12,9,6,3,
  0,-3,-6,-9,-12,-16,-19,-22,-25,-28,-31,-34,-37,-40,-43,-46,
  -49,-51,-54,-57,-60,-63,-65,-68,-71,-73,-76,-78,-81,-83,-85,-88,
  -90,-92,-94,-96,-98,-100,-102,-104,-106,-107,-109,-111,-112,-113,-115,-116,
  -117,-118,-120,-121,-122,-122,-123,-124,-125,-125,-126,-126,-126,-127,-127,-127,
  -127,-127,-127,-127,-126,-126,-126,-125,-125,-124,-123,-122,-122,-121,-120,-118,
  -117,-116,-115,-113,-112,-111,-109,-107,-106,-104,-102,-100,-98,-96,-94,-92,
  -90,-88,-85,-83,-81,-78,-76,-73,-71,-68,-65,-63,-60,-57,-54,-51,
  -49,-46,-43,-40,-37,-34,-31,-28,-25,-22,-19,-16,-12,-9,-6,-3,
};

// expo_tab[i] = 17488.813 * 2^(i/64)  (phase increment >> 8 for octave 0, base 32.7032 Hz)
static const uint16_t expo_tab[65] PROGMEM = {
  17489,17679,17872,18066,18263,18462,18663,18866,
  19072,19279,19489,19702,19916,20133,20352,20574,
  20798,21024,21253,21485,21719,21955,22194,22436,
  22680,22927,23177,23429,23684,23942,24203,24466,
  24733,25002,25274,25550,25828,26109,26393,26681,
  26971,27265,27562,27862,28166,28472,28782,29096,
  29413,29733,30057,30384,30715,31049,31387,31729,
  32075,32424,32777,33134,33495,33859,34228,34601,
  34978,
};


/* Optional 1 V/oct correction: signed offsets in pitch units (1/1024 octave,
 * ~1.17 cent) at 17 points across the IN1 ADC range (every 64 counts = 0.3125 V),
 * linearly interpolated.  Use a tuner build (ENABLE_TUNE_MODE) to measure and
 * fill this in if the input network / clamping diodes of a module bend the
 * scale. */
static const int8_t cal_tab[17] PROGMEM = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

/* ------------------------------------------------------- mode-local state */

/* All mode state shares one block of RAM: a union of the state structs of the
 * modes in MODE_LIST, defined after the modes.  A mode reaches its own struct
 * with ST(Type); the address is a link-time constant, so this costs nothing. */
union ModeState;
extern union ModeState st;
#define ST(T) (*(T *)(void *)&st)
/* The same for an audio handler, through the Y register: every access to the
 * state is then a 2-byte instruction instead of a 4-byte one.  Costs two
 * registers to save; worth it in all but the smallest handlers. */
#define ST_Y(T, s) T *s##_y = &ST(T); __asm__ __volatile__("" : "+y"(s##_y)); T &s = *s##_y

/* 32-bit values with direct access to their upper parts (no shifts needed) */
union Q32 {
  int32_t l;
  struct { uint16_t lo; int16_t hi; };
  struct { uint8_t b0, b1, b2; int8_t b3; };
};
union U32 {
  uint32_t l;
  struct { uint16_t lo, hi; };
  struct { uint8_t b0, b1, b2, b3; };
};

/* ---------------------------------------------------------- hardware layer */

static volatile uint16_t g_adc[4];        /* latest raw conversions            */
static uint16_t          g_pot[3];        /* smoothed A0..A2, 0..65472         */
/* Variant of the running mode, from its descriptor.  Several entries of the
 * mode list can share one mode's handler, control routine, init and state and
 * differ only in this number (0 = the plain mode); the mode's control routine
 * and init read it.  That is how the third bank is built. */
static uint8_t           g_var;
static uint8_t           g_out;           /* next PWM value (audio modes)      */

/* Each mode's audio routine is compiled as a complete interrupt handler
 * ("signal" function: saves exactly the registers it uses, ends in reti).
 * The real Timer2 vector is a 9-instruction stub that jumps through g_audio,
 * so dispatch costs ~25 cycles instead of a full call-clobbered register save. */
#define AUDIO_ISR(name) \
  extern "C" void __vector_##name(void) __attribute__((signal)) FAST; \
  void __vector_##name(void)

/* Same, compiled for size: for handlers with cycles to spare. */
#define AUDIO_ISR_SMALL(name) \
  extern "C" void __vector_##name(void) __attribute__((signal)); \
  void __vector_##name(void)

AUDIO_ISR(silence) {}

extern "C" { void (*volatile g_audio)(void) __attribute__((used)) = __vector_silence; }

/* One interrupt per PWM period (31372.5 Hz).  OCR2A is double-buffered in
 * phase-correct mode, so jitter inside the handler never reaches the output.
 * The handler's reti returns here with interrupts enabled; the cli is the one
 * instruction guaranteed to run before anything pending, so nothing can nest. */
ISR(TIMER2_OVF_vect, ISR_NAKED) {
  __asm__ __volatile__(
    "push r30\n"
    "push r31\n"
    "lds  r30, g_audio\n"
    "lds  r31, g_audio+1\n"
    "icall\n"
    "cli\n"
    "pop  r31\n"
    "pop  r30\n"
    "reti\n");
}

/* Background ADC.  Every control tick (977 Hz) kicks off one burst; each
 * conversion-complete interrupt stores its result and starts the next channel
 * (A0 -> A1 -> A2 -> ground -> A3), then the chain rests until the next tick.
 * The handler picks the mux itself (no ADATE), so a late interrupt can never
 * slip the channel order, and the ADC costs ~2 % CPU instead of ~15 % flat out.
 *
 * The ground conversion before A3 is there for IN3, which has no path to
 * ground when nothing is plugged in: a pulled cable would leave the pin
 * holding its last level on stray capacitance, and a "high" could last
 * indefinitely.  Sampling ground first empties the ADC's sample capacitor, so
 * connecting it to A3 drains a floating pin within a few ticks, while a driven
 * pin is topped up by its source at once.  Nothing is ever driven onto the pin.
 * Interrupts stay off for the ~10 us the capacitor is connected, so the audio
 * handler never reads IN3 during the brief dip this causes on a real gate. */
ISR(ADC_vect) {
  uint8_t m = ADMUX & 0x0F;
  if (m == 0x0F) {                             /* ground done: now A3 */
    ADMUX = _BV(REFS0) | 3;
    ADCSRA |= _BV(ADSC);
    _delay_loop_1(50);
    return;
  }
  g_adc[m] = ADC;
  if (m == 3) { ADMUX = _BV(REFS0); return; }  /* burst complete */
  ADMUX = _BV(REFS0) | (m == 2 ? 0x0F : m + 1);
  ADCSRA |= _BV(ADSC);
}

static void hw_init(void) {
  /* D11 (PB3) = PWM out, D13 (PB5) = LED (off).  Pull-ups on unused pins. */
  DDRB  = _BV(PB3) | _BV(PB5);
  PORTB = (uint8_t)~(_BV(PB3) | _BV(PB5));
  DDRD  = 0;
  PORTD = 0xFF;
  DDRC  = 0;
  PORTC = _BV(PC4) | _BV(PC5);
  DIDR0 = _BV(ADC0D) | _BV(ADC1D) | _BV(ADC2D);   /* A3 stays digital too */
  PRR   = _BV(PRTWI) | _BV(PRTIM0) | _BV(PRSPI) | _BV(PRUSART0);

  /* Timer1: free-running 15625 Hz counter, the control-rate time base */
  TCCR1A = 0;
  TCCR1B = _BV(CS12) | _BV(CS10);

  /* Timer2: phase-correct 8-bit PWM on OC2A, no prescaler -> 31372.5 Hz */
  OCR2A  = 0;
  TCCR2A = _BV(COM2A1) | _BV(WGM20);
  TCCR2B = _BV(CS20);
  TIMSK2 = _BV(TOIE2);

  /* ADC: AVcc reference, interrupt driven */
  ADMUX  = _BV(REFS0);
  ADCSRA = _BV(ADEN) | _BV(ADIE) | ADC_PRESCALE_BITS;
}

static uint16_t adc_raw(uint8_t ch) {
  uint16_t v;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { v = g_adc[ch]; }
  return v;
}

/* Block until the next control tick. */
static void ctl_wait(void) {
  static uint8_t last;
  while ((uint8_t)(TCNT1L - last) < CTL_DIV) {}
  last = TCNT1L;
  ADCSRA |= _BV(ADSC);        /* next ADC burst (the previous one finished long ago) */
}

/* One-pole smoothing of the three pot/CV channels, once per control tick. */
static void pots_update(void) {
  for (uint8_t i = 0; i < 3; i++) {
    uint16_t s = g_pot[i];
    g_pot[i] = s - (s >> 3) + (adc_raw(i) << 3);
  }
}

static void pots_seed(void) {
  for (uint8_t i = 0; i < 3; i++) g_pot[i] = adc_raw(i) << 6;
}

/* ----------------------------------------------------------- math helpers */

#define INL static inline __attribute__((always_inline))

/* Makes the compiler forget what it holds in registers.  Placed between the
 * stages of an audio handler it keeps register use (and with it the handler's
 * push/pop overhead, which costs more than the DSP itself) low. */
#define BARRIER() __asm__ __volatile__("" ::: "memory")

/* Forces a value to be fully computed at this point.  Put it before an
 * ATOMIC_BLOCK for anything slow (a division, a 32-bit multiply): otherwise the
 * compiler is free to move the computation inside the block, where it would
 * hold interrupts off and drop audio samples. */
#define DONE(v) __asm__ __volatile__("" :: "r"(v))

INL int16_t  mul_s8_u8(int8_t a, uint8_t b)    { return (int16_t)a * (int16_t)b; }
INL int16_t  mul_s8_s8(int8_t a, int8_t b)     { return (int16_t)a * (int16_t)b; }
INL uint16_t mul_u8_u8(uint8_t a, uint8_t b)   { return (uint16_t)a * (uint16_t)b; }
INL int32_t  mul_s16_s16(int16_t a, int16_t b) { return (int32_t)a * (int32_t)b; }
INL int32_t  mul_s16_u16(int16_t a, uint16_t b){ return (int32_t)a * (int32_t)(uint32_t)b; }
INL uint32_t mul_u16_u16(uint16_t a, uint16_t b){ return (uint32_t)a * (uint32_t)b; }
INL uint16_t mulhi(uint16_t a, uint16_t b)     { return (uint16_t)(mul_u16_u16(a, b) >> 16); }
/* (d * k) >> 8 for signed 16-bit d, without a 32-bit multiply */
INL int16_t  mulq(int16_t d, uint8_t k) {
  return mul_s8_u8((int8_t)(d >> 8), k) + (int16_t)(mul_u8_u8((uint8_t)d, k) >> 8);
}
/* 16 x 8 -> 24-bit unsigned product */
INL uint32_t mul_u16_u8(uint16_t a, uint8_t b) {
  return (uint32_t)mul_u8_u8((uint8_t)a, b) + ((uint32_t)mul_u8_u8((uint8_t)(a >> 8), b) << 8);
}
INL uint16_t lfsr_step(uint16_t r) {
  r ^= r << 7; r ^= r >> 9; r ^= r << 8;
  return r;
}
INL int8_t   sine8(uint8_t i) { return (int8_t)pgm_read_byte(&sine_tab[i]); }

/* Audio handlers start with OUT_LATCH(): the sample computed during the
 * previous interrupt goes to the PWM at a fixed point right after the timer
 * overflow, long before the mid-period OCR2A update.  Output timing is then
 * independent of how long (or how variably) the handler runs. */
#define OUT_LATCH() (OCR2A = g_out)

/* 16-bit signed sample -> 8-bit PWM with first-order error feedback, so the
 * quantisation noise of quiet tails is pushed up toward the output filter. */
INL void out16(int16_t o, uint8_t &err) {
  uint16_t acc = (uint16_t)((uint16_t)o + 0x8000u) + err;
  err = (uint8_t)acc;
  g_out = (uint8_t)(acc >> 8);
}

/* 2^(f/1024) mantissa, 17489..34977, f = 0..1023 (table + linear interp). */
static uint16_t expo_mant(uint16_t f) {
  uint8_t i = f >> 4;
  uint16_t a = pgm_read_word(&expo_tab[i]);
  uint16_t b = pgm_read_word(&expo_tab[i + 1]);
  return a + (((uint16_t)(b - a) * (uint8_t)(f & 15)) >> 4);
}

/* Exponential control: q in 1/1024 octaves, result = 2^(q/1024) scaled so that
 * q = top_oct*1024 gives ~17489; never returns 0. */
static uint16_t expo_ctl(uint16_t q, uint8_t top_oct) {
  uint8_t oct = q >> 10;
  uint16_t v = expo_mant(q & 1023);
  if (oct < top_oct) v >>= (uint8_t)(top_oct - oct);
  else v <<= (uint8_t)(oct - top_oct);
  return v ? v : 1;
}

/* Smoothed IN1 reading -> pitch in 1/1024 octaves above C1 (1 V/oct). */
static uint16_t cv_pitch(uint16_t s) {
  int16_t p = (int16_t)mulhi(s, VOCT_SPAN);
  uint8_t i = s >> 12;
  uint8_t f = (uint8_t)(s >> 5) & 0x7F;
  int8_t a = (int8_t)pgm_read_byte(&cal_tab[i]);
  int8_t b = (int8_t)pgm_read_byte(&cal_tab[i + 1]);
  p += a + (int16_t)(((int16_t)(b - a) * (int16_t)f) >> 7);
  return p < 0 ? 0 : (uint16_t)p;
}

/* Pitch (1/1024 oct above C1) -> 32-bit phase increment. */
static uint32_t pitch_inc(uint16_t p) {
  return ((uint32_t)expo_mant(p & 1023) << 8) << (uint8_t)(p >> 10);
}

/* P3 as a decay control: envelope rate for 10 ms .. 4 s, 0 = hold (fully CW). */
static uint16_t decay_rate(uint16_t p3) {
  if ((p3 >> 6) > 1000) return 0;
  return expo_ctl(mulhi(65535u - p3, 9113), 7);              /* 134 .. 65240 */
}

/* Which of `zones` equal parts a 10-bit knob value is in, keeping the current
 * answer until the knob is clearly (8 counts) inside another part. */
static uint8_t knob_zone(uint16_t p, uint8_t zones, uint8_t cur) {
  uint8_t lo = (uint8_t)(((p > 8 ? p - 8 : 0) * zones) >> 10);
  uint8_t hi = (uint8_t)(((p < 1015 ? p + 8 : 1023) * zones) >> 10);
  if (cur < lo || cur == 0xFF) return cur == 0xFF ? (uint8_t)((p * zones) >> 10) : lo;
  if (cur > hi) return hi;
  return cur;
}

/* Seed for a mode's noise generator: knob positions and the time.  Called from
 * a mode's init, right after pots_seed(), so g_pot holds the readings << 6. */
static uint16_t noise_seed(void) {
  return ((g_pot[0] >> 6) ^ (g_pot[1] >> 1) ^ (g_pot[2] << 4) ^ TCNT1L) | 1;
}

/* ================================================================== CHAOS
 * Lorenz system, sigma = 10, beta = 8/3, rho from IN2.
 * State is Q8.24; its top 16 bits (Q8.8) feed the derivative, computed in
 * Q13.2.  One Euler step is split over two samples (two alternating
 * handlers: derivatives + output, then integration), so the attractor runs
 * at 15.7 kHz.
 *   IN1/P1  step size dt (exponential, ~14 octaves: minutes-long LFO .. audio)
 *   IN2/P2  rho 15..48 (below ~24.7 it spirals into a fixed point: "ping")
 *   P3      output: x<>y morph | y<>z morph | sample&hold of x (rate).
 *           Every axis is scaled to the attractor's size at the current rho,
 *           so the output uses nearly the full range at any setting.
 *   IN3     rising edge restarts the orbit from the seed point
 */
struct ChaosState {
  Q32      x, y, z;          /* Q8.24                                         */
  int16_t  dx, dy, dz;       /* derivatives, Q13.2                            */
  uint16_t dt;               /* step = dt / 2^20 time units                   */
  int16_t  rho;              /* Q8.8                                          */
  uint16_t sh_period, sh_count;
  int16_t  zc;               /* centre of the z swing, Q8.8                   */
  uint8_t  wa, wb;           /* output weights of the two blended axes        */
  uint8_t  zone;
  int8_t   held;
  uint8_t  reset, gate_prev, err;
};

INL void chaos_seed(void) {
  ST(ChaosState).x.l = (int32_t)1 << 24;
  ST(ChaosState).y.l = (int32_t)1 << 24;
  ST(ChaosState).z.l = (int32_t)1 << 24;
}

/* Weighted Q8.8 state values (v * w / 256, summed) -> 16-bit output sample. */
INL int16_t chaos_out(int16_t t) {
  if (t > 2032) t = 2032;
  if (t < -2032) t = -2032;
  return (int16_t)(t << 4);
}

extern "C" void __vector_chaos_b(void) __attribute__((signal)) FAST;

/* sample A: derivatives and output */
AUDIO_ISR(chaos) {
  OUT_LATCH();
  ChaosState &s = ST(ChaosState);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) s.reset = 1;
  s.gate_prev = g;

  int16_t d = s.y.hi - s.x.hi;
  d >>= 3;
  s.dx = d + (d >> 2);                                      /* 10 (y - x)     */
  BARRIER();
  s.dy = (int16_t)((mul_s16_s16(s.x.hi, s.rho - s.z.hi) << 2) >> 16)
         - (s.y.hi >> 6);                                   /* x (rho-z) - y  */
  BARRIER();
  int16_t t = s.z.hi >> 5;                                  /* z/24 ~ beta z  */
  int16_t bz = t;
  t >>= 2; bz += t;
  t >>= 2; bz += t;
  s.dz = (int16_t)((mul_s16_s16(s.x.hi, s.y.hi) << 2) >> 16) - bz;  /* x y - beta z */
  BARRIER();

  /* output: wa and wb already hold blend position x axis gain */
  if (s.zone == 2) {
    if (s.sh_count == 0) {
      s.held = (int8_t)(chaos_out(mulq(s.x.hi, s.wa)) >> 8);
      s.sh_count = s.sh_period;
    } else s.sh_count--;
    out16((int16_t)((uint16_t)(uint8_t)s.held << 8), s.err);
  } else {
    int16_t va = s.x.hi, vb = s.y.hi;
    if (s.zone == 1) { va = vb; vb = s.z.hi - s.zc; }
    out16(chaos_out(mulq(va, s.wa) + mulq(vb, s.wb)), s.err);
  }
  g_audio = __vector_chaos_b;
}

/* sample B: integration */
AUDIO_ISR(chaos_b) {
  OUT_LATCH();
  ChaosState &s = ST(ChaosState);
  s.x.l += mul_s16_u16(s.dx, s.dt);
  BARRIER();
  s.y.l += mul_s16_u16(s.dy, s.dt);
  BARRIER();
  s.z.l += mul_s16_u16(s.dz, s.dt);
  BARRIER();
  /* Restart from the seed on a trigger, if the state leaves the plausible
   * region (blow-up), or if it is caught at the origin, which exact Lorenz
   * leaves but quantised derivatives cannot (all three round to zero). */
  if (s.reset || (uint8_t)(s.x.b3 + 64) > 127 || (uint8_t)(s.y.b3 + 96) > 191
      || (uint8_t)(s.z.b3 + 8) > 127
      || (!(s.dx | s.dy | s.dz) && (uint8_t)(s.x.b3 + 1) < 2)) {
    s.reset = 0;
    chaos_seed();
  }
  g_audio = __vector_chaos;
}

static void chaos_ctl(void) {
  uint16_t dt  = expo_ctl(mulhi(g_pot[CH_IN1], 14740), 14);      /* 1 .. ~22700 */
  int16_t  rho = RHO_MIN + (int16_t)mulhi(g_pot[CH_IN2], RHO_SPAN);
  uint16_t a   = g_pot[CH_POT3] >> 6;
  uint8_t zone, mix = 0;
  uint16_t shp = 0;
  if (a < 341)      { zone = 0; mix = (uint8_t)((a * 3) >> 2); }
  else if (a < 682) { zone = 1; mix = (uint8_t)(((a - 341) * 3) >> 2); }
  else              { zone = 2; shp = expo_ctl((a - 682) * 42, 14); }
  /* The attractor grows with rho.  Scale each axis by its measured extent
   * (linear fits over rho = 15..48) so the output fills about 95 % of the
   * range at every setting, and centre z on the middle of its swing:
   *   |x| <= 0.53 rho + 4.7    |y| <= 1.01 rho - 0.9    z = (0.99 rho - 2.8) +- (0.99 rho - 3.7) */
  uint16_t r = (uint16_t)rho;
  uint16_t ex = mulhi(r, 34603) + 1210;
  uint16_t ey = r + (r >> 6) - 221;
  uint16_t ez = r - (r >> 7) - 950;
  uint8_t gx = (uint8_t)(61440u / (ex >> 3));
  uint8_t gy = (uint8_t)(61440u / (ey >> 3));
  uint8_t gz = (uint8_t)(61440u / (ez >> 3));
  /* blend: zone 0 fades x -> y, zone 1 fades y -> (z - centre), zone 2 is x alone */
  uint8_t wa = gx, wb = 0;
  if (zone == 0)      { wa = (uint8_t)(mul_u8_u8(gx, (uint8_t)(255 - mix)) >> 8); wb = (uint8_t)(mul_u8_u8(gy, mix) >> 8); }
  else if (zone == 1) { wa = (uint8_t)(mul_u8_u8(gy, (uint8_t)(255 - mix)) >> 8); wb = (uint8_t)(mul_u8_u8(gz, mix) >> 8); }
  int16_t zc = (int16_t)(r - (r >> 7) - 713);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(ChaosState).wa = wa; ST(ChaosState).wb = wb;
    ST(ChaosState).zc = zc;
    ST(ChaosState).dt = dt; ST(ChaosState).rho = rho;
    ST(ChaosState).zone = zone; ST(ChaosState).sh_period = shp;
  }
}

static void chaos_init(uint8_t gate) {
  chaos_seed();
  ST(ChaosState).gate_prev = gate;
}
#define MODE_chaos(X) X(1, chaos, ChaosState, __vector_chaos, chaos_ctl, chaos_init, 0)

/* ===================================================================== FM
 * 2-operator FM drum voice after the Super Synthesis 2OPFM: the modulator
 * phase-modulates the carrier, one exponential-decay envelope scales the
 * carrier (env) and the modulation depth (env^2), phases reset on trigger.
 *   IN1/P1  carrier pitch, 1 V/oct, C1..C6
 *   IN2/P2  8 ratio "lobes" (0.5 1 2 3 5 1.41 3.5 7.13); inside each lobe the
 *           FM index rises to its centre and falls back to 0, so ratio changes
 *           always happen at index 0 (click-free under CV)
 *   P3      decay 10 ms .. 4 s; fully CW = drone (envelope held open).
 *           Below noon it also adds a pitch drop that follows env^2 (up to
 *           one octave at CCW): short hits get the drum sweep, long ones don't.
 *   IN3     trigger (rising edge)
 * Variants:
 *   FM-LOCK  triggers are ignored while the voice still rings.
 *   METAL    eight other ratios, none of them harmonic (1.19 1.63 2.09 2.41
 *            2.76 3.14 4.23 5.43): bells, gongs, clangs.
 */
struct FmState {
  U32      ph1, ph2;
  uint32_t inc1, inc2;
  U32      env;              /* top 16 bits = level                           */
  uint16_t rate;
  uint8_t  index;
  uint8_t  lock;
  uint8_t  gate_prev, err;
};

enum { FM_PLAIN, FM_LOCK, FM_METAL };
/* FM modulator:carrier ratios, Q8.8, one per "lobe" of P2; METAL uses the second row */
static const uint16_t fm_ratio_tab[16] PROGMEM = {
  128 /*0.5*/, 256 /*1*/, 512 /*2*/, 768 /*3*/, 1280 /*5*/,
  362 /*1.414*/, 896 /*3.5*/, 1825 /*7.13*/,
  305 /*1.19*/, 417 /*1.63*/, 535 /*2.09*/, 617 /*2.41*/, 707 /*2.76*/,
  804 /*3.14*/, 1083 /*4.23*/, 1390 /*5.43*/,
};

AUDIO_ISR(fm) {
  OUT_LATCH();
  ST_Y(FmState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev && (!s.lock || s.env.hi < FM_LOCK_LEVEL)) {
    s.ph1.l = 0; s.ph2.l = 0;
    s.env.l = 0xFFFFFFFFul;
  }
  s.gate_prev = g;
  BARRIER();
  uint8_t e8 = s.env.b3;
  {                                                         /* exponential decay: */
    uint16_t r = s.rate;                                    /* env -= level * rate */
    uint16_t lo = mul_u8_u8(e8, (uint8_t)r), hi = mul_u8_u8(e8, (uint8_t)(r >> 8));
    s.env.l -= (uint32_t)lo + ((uint32_t)hi << 8);
  }
  BARRIER();
  s.ph2.l += s.inc2;
  BARRIER();
  int8_t  m  = sine8(s.ph2.b3);
  uint8_t ma = (uint8_t)(mul_u8_u8((uint8_t)(mul_u8_u8(e8, e8) >> 8), s.index) >> 8);
  uint16_t pm = (uint16_t)mul_s8_u8(m, ma) << 2;            /* up to +-2 cycles  */
  s.ph1.l += s.inc1;
  BARRIER();
  out16(mul_s8_u8(sine8((uint8_t)((uint16_t)(s.ph1.hi + pm) >> 8)), e8), s.err);
}

static void fm_ctl(void) {
  uint32_t inc1 = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint16_t a1 = g_pot[CH_IN2] >> 6;
  uint8_t pos = a1 & 127;
  if (pos > 63) pos = 127 - pos;
  uint32_t inc2 = (inc1 >> 8) * pgm_read_word(&fm_ratio_tab[(uint8_t)(a1 >> 7) + (g_var == FM_METAL ? 8 : 0)]);
  uint16_t p3 = g_pot[CH_POT3];
  uint16_t rate = decay_rate(p3);
  uint16_t a0 = p3 >> 6;
  if (a0 < 512) {
    /* pitch sweep, applied here at control rate (977 Hz) so it costs the
     * audio handler nothing: both operators rise by sweep * env^2 */
    uint8_t e8 = ST(FmState).env.b3;
    uint8_t k = (uint8_t)(mul_u8_u8((uint8_t)(mul_u8_u8(e8, e8) >> 8), (uint8_t)((511 - a0) >> 1)) >> 8);
    inc1 += (inc1 >> 8) * k;
    inc2 += (inc2 >> 8) * k;
  }
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(FmState).inc1 = inc1; ST(FmState).inc2 = inc2;
    ST(FmState).index = pos << 2;
    ST(FmState).rate = rate;
    if (!rate) ST(FmState).env.l = 0xFFFFFFFFul;                  /* envelope held open */
  }
}

static void fm_init(uint8_t gate) {
  ST(FmState).lock = g_var == FM_LOCK;
  ST(FmState).gate_prev = gate;
}
#define MODE_fm(X)      X(2,  fm,      FmState, __vector_fm, fm_ctl, fm_init, FM_PLAIN)
#define MODE_fm_lock(X) X(3,  fm_lock, FmState, __vector_fm, fm_ctl, fm_init, FM_LOCK)
#define MODE_metal(X)   X(28, metal,   FmState, __vector_fm, fm_ctl, fm_init, FM_METAL)

/* ================================================================= EUCLID
 * Euclidean rhythm E(k, n) with a Turing-machine register of the same length
 * that can punch a looping variation out of it.
 *   IN3     clock (rising edge).  On a hit OUT goes high and follows the clock
 *           pulse: it stays high as long as the clock does, and never less
 *           than 10 ms (EUC_MIN_PULSE), so short clock pulses still fire
 *           drum modules while longer ones give gates.
 *   IN2/P2  fill k: 0 .. n hits, spread as evenly as possible
 *   P3      length n: 1 .. 16 steps
 *   IN1/P1  variation, five zones:
 *             0-12 %   plain Euclidean (and the register is refilled)
 *            12-30 %   locked: the current variation loops unchanged
 *            30-70 %   mutating, from rarely to always (random at noon)
 *            70-88 %   locked, register inverted on every pass
 *            88-100 %  plain Euclidean, inverted (rests become hits)
 *   OUT     0 V / full scale
 * A clock pause of more than 4.2 s rewinds pattern and register to step 1.
 * After a clock edge further edges are ignored for 1 ms (bounce / ringing).
 */
struct EucState {
  uint16_t sr;               /* Turing register, low `len` bits               */
  uint16_t mask;             /* Euclidean pattern, bit i = step i             */
  uint16_t lenmask, top;     /* (1 << len) - 1 and 1 << (len - 1)             */
  uint16_t lfsr;
  uint16_t counter;          /* samples since the last clock                  */
  uint8_t  slow;             /* counter wraps (2.09 s each) since last clock  */
  uint8_t  step;             /* 0 .. len-1                                    */
  uint8_t  len, fill;        /* n and k                                       */
  uint8_t  prob, flags;
  uint16_t hold;             /* samples of minimum pulse still to run         */
  uint8_t  on, rearm;
  uint8_t  gate_prev;
};
#define EUC_PLAIN 1          /* ignore (and refill) the register */
#define EUC_INV   2          /* with EUC_PLAIN: play the rests   */

AUDIO_ISR_SMALL(euc) {
  EucState &s = ST(EucState);
  if (++s.counter == 0 && s.slow != 255) s.slow++;
  uint8_t g = GATE_IN();
  if (s.rearm) s.rearm--;
  else if (g && !s.gate_prev) {
    s.rearm = 32;
    uint16_t r = lfsr_step(s.lfsr + s.counter);   /* clock jitter feeds the RNG */
    if (!r) r = 0xACE1;
    s.lfsr = r;
    uint16_t sr = s.sr & s.lenmask;
    uint8_t step = s.step;
    if (s.slow >= 2) {                        /* long pause: rewind to step 1 */
      while (++step < s.len) sr = ((sr << 1) | ((sr & s.top) ? 1 : 0)) & s.lenmask;
      step = s.len - 1;
    }
    s.counter = 0;
    s.slow = 0;
    if (++step >= s.len) step = 0;
    s.step = step;
    uint8_t bit = (sr & s.top) ? 1 : 0;
    if (s.prob == 255 || (uint8_t)r < s.prob) bit ^= 1;
    sr = ((sr << 1) | bit) & s.lenmask;
    uint8_t hit = (s.mask & ((uint16_t)1 << step)) ? 1 : 0;
    if (s.flags & EUC_PLAIN) {
      sr = s.lenmask;
      if (s.flags & EUC_INV) hit ^= 1;
    } else hit &= bit;
    s.sr = sr;
    if (hit) { OCR2A = 255; s.on = 1; s.hold = EUC_MIN_PULSE; }
    else     { OCR2A = 0;   s.on = 0; }
  }
  s.gate_prev = g;
  if (s.on) {                                 /* follow the clock pulse, >= 10 ms */
    if (s.hold) s.hold--;
    else if (!g) { OCR2A = 0; s.on = 0; }
  }
}

static void euc_ctl(void) {
  EucState &s = ST(EucState);
  uint8_t n = knob_zone(g_pot[CH_POT3] >> 6, 16, s.len ? s.len - 1 : 0xFF) + 1;   /* 1 .. 16 */
  uint8_t k = knob_zone(g_pot[CH_IN2] >> 6, n + 1, s.len ? s.fill : 0xFF);        /* 0 .. n  */
  uint16_t mask = 0, bit = 1;
  uint8_t acc = 0;                             /* acc = (i * k) mod n; hit when acc < k */
  for (uint8_t i = 0; i < n; i++, bit <<= 1) {
    if (acc < k) mask |= bit;
    acc += k;
    if (acc >= n) acc -= n;
  }
  uint16_t top = (uint16_t)1 << (n - 1);
  uint16_t a = g_pot[CH_IN1] >> 6;
  uint8_t prob = 0, flags = 0;
  if (a < 123) flags = EUC_PLAIN;
  else if (a < 307) prob = 0;
  else if (a < 717) prob = (uint8_t)(((a - 307) * 159) >> 8);     /* 0 .. 254 */
  else if (a < 901) prob = 255;
  else flags = EUC_PLAIN | EUC_INV;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    s.len = n; s.fill = k; s.mask = mask;
    s.top = top; s.lenmask = top | (top - 1);
    s.prob = prob; s.flags = flags;
  }
}

static void euc_init(uint8_t gate) {
  EucState &s = ST(EucState);
  s.sr = 0xFFFF;
  s.step = 0xFF;                    /* first clock lands on step 0 */
  s.lfsr = noise_seed();
  s.gate_prev = gate;
}
#define MODE_euclid(X) X(4, euclid, EucState, __vector_euc, euc_ctl, euc_init, 0)

/* ================================================================ TERRAIN
 * Wave-terrain oscillator.  Two phase accumulators drive an orbit
 *     x = (R0 + R) sin(t1)        y = R sin(t2 + phi)
 * over the factored surface  z(x, y) = sin(x) cos(y), all from the sine LUT.
 * At R = 0 the output is a (slightly rounded) sine; raising R folds it.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  orbit radius / fold depth
 *   P3      lower half: X/Y phase offset 0..90 deg at ratio 1:1
 *           upper half: Y:X frequency ratio 1..5, sticky at integers
 *   IN3     hard sync (rising edge resets both phases)
 */
struct TerrState {
  U32      ph1, ph2;
  uint32_t inc1, inc2;
  uint8_t  phi, gx, gy;
  uint8_t  gate_prev, err;
};

AUDIO_ISR(terr) {
  OUT_LATCH();
  ST_Y(TerrState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) { s.ph1.l = 0; s.ph2.l = 0; }
  s.gate_prev = g;
  BARRIER();
  s.ph2.l += s.inc2;
  BARRIER();
  s.ph1.l += s.inc1;
  BARRIER();
  int8_t u = sine8(s.ph1.b3);
  int8_t v = sine8((uint8_t)(s.ph2.b3 + s.phi));
  /* x lookup with linear interpolation: 8.8 table phase */
  uint16_t xi = (uint16_t)mul_s8_u8(u, s.gx) << 2;
  uint8_t i = (uint8_t)(xi >> 8);
  int8_t a = sine8(i);
  int8_t b = sine8((uint8_t)(i + 1));
  int16_t zx = (int16_t)((uint16_t)(uint8_t)a << 8) + mul_s8_u8((int8_t)(b - a), (uint8_t)xi);
  uint8_t yi = (uint8_t)(((uint16_t)mul_s8_u8(v, s.gy) << 2) >> 8);
  int8_t zy = sine8((uint8_t)(yi + 64));
  /* zx (s8.8) * zy (s8) >> 7 */
  int16_t p = mul_s8_s8((int8_t)(zx >> 8), zy) + (mul_s8_u8(zy, (uint8_t)zx) >> 8);
  out16((int16_t)(p << 1), s.err);
}

static void terr_set(uint32_t inc1, uint16_t ratio, uint8_t phi, uint8_t r) {
  uint32_t inc2 = (inc1 >> 8) * ratio;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(TerrState).inc1 = inc1; ST(TerrState).inc2 = inc2;
    ST(TerrState).phi = phi;
    ST(TerrState).gx = 32 + (uint8_t)(mul_u8_u8(r, 223) >> 8);
    ST(TerrState).gy = r;
  }
}

static void terr_ctl(void) {
  uint16_t a = g_pot[CH_POT3] >> 6;
  uint16_t ratio = 256;
  uint8_t phi = 64;
  if (a < 512) phi = (uint8_t)(a >> 3);
  else {
    uint16_t r = 256 + ((a - 512) << 1);       /* 1.0 .. 4.99, Q8.8 */
    uint8_t f = (uint8_t)r;
    ratio = r & 0xFF00;
    if (f >= 224) ratio += 256;                /* plateau around each integer */
    else if (f >= 32) ratio += (uint8_t)(((uint16_t)(f - 32) * 85) >> 6);
  }
  terr_set(pitch_inc(cv_pitch(g_pot[CH_IN1])), ratio, phi, (uint8_t)(g_pot[CH_IN2] >> 8));
}

static void terr_init(uint8_t gate) {
  ST(TerrState).gate_prev = gate;
}
#define MODE_terrain(X) X(5, terrain, TerrState, __vector_terr, terr_ctl, terr_init, 0)

/* ================================================================== PLUCK
 * Karplus-Strong string.  A trigger fills one period of the delay line with
 * a ramp plus noise (half as much noise again as ramp when P2 is fully
 * bright); after that the line recirculates through a symmetric 3-tap low-pass (constant delay, so damping never detunes), a linear-
 * interpolated fractional tap for fine pitch, and a small loss.  The line is
 * 8-bit: writes are rounded stochastically, biased slightly toward zero, so
 * quiet tails keep decaying and always reach true silence.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  brightness (CCW soft and dull, CW bright with a noisy attack)
 *   P3      sustain (CCW short .. CW long; fully CW = no loss)
 *   IN3     pluck (rising edge)
 * Variant:
 *   DRUM  the Karplus-Strong drum: each sample going round the loop has a
 *         chance of being turned upside down, which breaks the pitch up into
 *         noise.  P2 sets that chance, 0 (a string) .. 1 in 2 (a drum with no
 *         pitch left).  The flips also shorten the sound, more so at a high
 *         P1, so P1 becomes the size of the drum.  Brightness is fixed.
 */
struct PluckState {
  uint16_t w;                /* write index                                   */
  uint16_t len;              /* loop delay, whole samples                     */
  uint8_t  frac;             /* ... plus frac/256                             */
  uint8_t  damp;             /* loop filter [c, 1-2c, c], c = damp/256        */
  uint8_t  loss;             /* per-pass loss, /4096                          */
  uint8_t  flip;             /* DRUM: chance of a sign flip in the loop, /256 */
  uint16_t exc;              /* excitation samples still to write             */
  uint16_t lfsr;
  uint16_t rnd;              /* rounding dither                               */
  U32      ph;               /* excitation ramp                               */
  uint32_t inc;
  uint8_t  gate_prev, err;
  int8_t   buf[PLUCK_N];
};

AUDIO_ISR(pluck) {
  OUT_LATCH();
  ST_Y(PluckState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) { s.exc = s.len; s.ph.l = 0x80000000ul; }
  s.gate_prev = g;
  uint16_t w = s.w;
  int16_t y;
  if (s.exc) {
    s.exc--;
    uint16_t r = lfsr_step(s.lfsr);
    s.lfsr = r;
    s.ph.l += s.inc;
    /* The exciter: one cycle of a falling ramp (a strong fundamental, always
     * at full strength) plus noise (bite and body; every pluck comes out a
     * little different).  P2 adds the noise: none when dull, 1.5 times the
     * ramp when bright.  The two are summed at half scale and clipped, since
     * together they can exceed full scale. */
    y = mul_s8_u8((int8_t)(r >> 8), (uint8_t)(252 - 4 * s.damp)) >> 3;
    y += (y << 1) - (int16_t)((int16_t)(int8_t)s.ph.b3 << 6);
    if (y > 16383) y = 16383;
    if (y < -16383) y = -16383;
    y <<= 1;
  } else {
    uint16_t r = (w - s.len) & (PLUCK_N - 1);
    int8_t s0 = s.buf[(r + 1) & (PLUCK_N - 1)];
    int8_t s1 = s.buf[r];
    int8_t s2 = s.buf[(r - 1) & (PLUCK_N - 1)];
    int8_t s3 = s.buf[(r - 2) & (PLUCK_N - 1)];
    uint8_t c = s.damp;
    int16_t fa = (int16_t)((uint16_t)(uint8_t)s1 << 8)
               + (int16_t)((int16_t)(s0 + s2 - 2 * s1) * (int16_t)c);
    int16_t fb = (int16_t)((uint16_t)(uint8_t)s2 << 8)
               + (int16_t)((int16_t)(s1 + s3 - 2 * s2) * (int16_t)c);
    y = fa + (int16_t)(mulq((fb >> 1) - (fa >> 1), s.frac) << 1);
    y -= mulq(y, s.loss) >> 4;
    if ((uint8_t)(s.rnd >> 8) < s.flip) y = -y;
  }
  BARRIER();
  {
    uint16_t d = s.rnd * 25173u + 13849u;                   /* dither, 0..223/256 LSB */
    s.rnd = d;
    uint8_t dz = (uint8_t)(d >> 8);
    dz -= dz >> 3;
    int8_t q;
    if (y >= 0) q = (int8_t)((uint16_t)(y + dz) >> 8);
    else        q = (int8_t)-(int8_t)((uint16_t)(dz - y) >> 8);
    s.buf[w] = q;
  }
  s.w = (w + 1) & (PLUCK_N - 1);
  out16(y, s.err);
}

static void pluck_ctl(void) {
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint32_t l = 0xFFFFFFFFul / (inc >> 8);                   /* period, 8.8 samples */
  uint16_t len = (uint16_t)(l >> 8);
  if (len > PLUCK_N - 4) len = PLUCK_N - 4;
  uint16_t p3 = g_pot[CH_POT3];
  uint16_t loss = 0;
  if ((p3 >> 6) <= 1000) {
    loss = expo_ctl(mulhi(65535u - p3, 8192), 14);          /* 1 .. 255 */
    if (loss > 255) loss = 255;
  }
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(PluckState).len = len; ST(PluckState).frac = (uint8_t)l;
    ST(PluckState).inc = inc;
    uint8_t p2 = (uint8_t)(g_pot[CH_IN2] >> 8);
    if (g_var) { ST(PluckState).flip = p2 >> 1; p2 = 160; }
    ST(PluckState).damp = (uint8_t)((uint8_t)~p2 >> 2);     /* 0 .. 63 */
    ST(PluckState).loss = (uint8_t)loss;
  }
}

static void pluck_init(uint8_t gate) {
  ST(PluckState).lfsr = noise_seed();
  ST(PluckState).gate_prev = gate;
}
#define MODE_pluck(X) X(6,  pluck, PluckState, __vector_pluck, pluck_ctl, pluck_init, 0)
#define MODE_drum(X)  X(27, drum,  PluckState, __vector_pluck, pluck_ctl, pluck_init, 1)

/* ================================================================== NOISE
 * Noise / tone percussion: a sine "body" and band-passed noise share one
 * decay envelope.  The noise band sits three octaves above the body pitch.
 *   IN1/P1  tune: body C1..C6, noise band 260 Hz .. ~5.6 kHz
 *   IN2/P2  mix: CCW body only .. CW noise only
 *   P3      decay 10 ms .. 4 s; fully CW = held open (noise source)
 * With P2 fully CCW and P3 fully CW this is a plain 1 V/oct sine oscillator.
 *   IN3     trigger (rising edge)
 * Variant:
 *   RESO  noise only, and P2 is the resonance of its filter instead of the
 *         mix: from the plain band (CCW) to a ringing, whistling peak at the
 *         pitch of P1 + 3 octaves (CW).  Shakers, wind, zaps.
 */
struct NoiseState {
  U32      ph;
  uint32_t inc;
  U32      env;
  uint16_t rate;
  int16_t  low, band;        /* state-variable filter                         */
  uint16_t lfsr;
  uint8_t  f, mix, gain;
  uint8_t  damp;             /* filter damping, /256: 128 = the plain band    */
  uint8_t  drive;            /* noise level into the filter                   */
  uint8_t  gate_prev, err;
};

AUDIO_ISR(noise) {
  OUT_LATCH();
  ST_Y(NoiseState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) { s.ph.l = 0; s.env.l = 0xFFFFFFFFul; }
  s.gate_prev = g;
  BARRIER();
  uint8_t e8 = s.env.b3;
  s.env.l -= mul_u16_u8(s.rate, e8);
  BARRIER();
  s.ph.l += s.inc;
  BARRIER();
  uint16_t r = s.lfsr * 25173u + 13849u;                    /* LCG: cheap white noise */
  s.lfsr = r;
  /* state-variable filter, band-pass output.  Damping 0.5 (RESO: less), and
   * the noise goes in quieter the less damping there is, to keep the level. */
  uint8_t f = s.f;
  int16_t band = s.band;
  int16_t low = s.low + (int16_t)(mulq(band, f) << 1);
  int16_t high = (mul_s8_u8((int8_t)(r >> 8), s.drive) >> 3) - low
               - mul_s8_u8((int8_t)(band >> 8), s.damp);    /* top byte of band is enough here */
  band += (int16_t)(mulq(high, f) << 1);
  s.low = low;
  s.band = band;
  band = mulq(band, s.gain);                                /* level make-up */
  if (band > 1023) band = 1023;
  if (band < -1023) band = -1023;
  int8_t nz = (int8_t)(band >> 3);
  uint8_t m = s.mix;
  int8_t o = (int8_t)((int16_t)(mul_s8_u8(sine8(s.ph.b3), (uint8_t)(255 - m)) + mul_s8_u8(nz, m)) >> 8);
  out16(mul_s8_u8(o, e8), s.err);
}

static void noise_ctl(void) {
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint16_t f = mulhi((uint16_t)(inc >> 16), 6434);          /* 2 pi 8 fc / fs, Q1.7 */
  if (f < 3) f = 3;
  if (f > 150) f = 150;
  /* band-pass noise power falls with the band's width: make up ~1/sqrt(f) */
  uint16_t gain = 40;
  for (uint16_t ff = f; ff < 128 && gain < 255; ff <<= 1) gain = (gain * 181) >> 7;
  if (gain > 255) gain = 255;
  uint16_t rate = decay_rate(g_pot[CH_POT3]);
  /* mix, with flat ends: the first 6 % is the sine alone (a clean sine
   * oscillator when P3 holds the envelope open), the last 6 % noise alone */
  uint16_t a = g_pot[CH_IN2] >> 6;
  uint8_t mix = a < 64 ? 0 : a > 960 ? 255 : (uint8_t)(((a - 64) * 73) >> 8);
  uint8_t damp = 128, drive = 255;
  if (g_var) {                                              /* RESO */
    mix = 255;
    damp = 134 - (uint8_t)(a >> 3);                         /* 134 .. 7 */
    drive = (uint8_t)(((uint16_t)(damp + 32) * 393) >> 8);  /* ~ sqrt of the damping: 255 .. 60 */
    if (f > 110) f = 110;                                   /* stays stable with little damping */
  }
  ST(NoiseState).damp = damp; ST(NoiseState).drive = drive;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(NoiseState).inc = inc; ST(NoiseState).f = (uint8_t)f;
    ST(NoiseState).gain = (uint8_t)gain;
    ST(NoiseState).mix = mix;
    ST(NoiseState).rate = rate;
    if (!rate) ST(NoiseState).env.l = 0xFFFFFFFFul;
  }
}

static void noise_init(uint8_t gate) {
  ST(NoiseState).lfsr = noise_seed();
  ST(NoiseState).gate_prev = gate;
}
#define MODE_noise(X) X(7,  noise, NoiseState, __vector_noise, noise_ctl, noise_init, 0)
#define MODE_reso(X)  X(26, reso,  NoiseState, __vector_noise, noise_ctl, noise_init, 1)

/* ================================================================= MELODY
 * Turing-machine melody.  Each clock rotates the 16-bit register (mutating it
 * as in EUCLID); its low byte picks a note from a scale table.  The output is
 * a pitch CV: 16-bit value, noise-shaped onto the 8-bit PWM, 1 V/oct if
 * MELODY_OCT matches the module's output swing.
 *   IN3     clock (rising edge)
 *   IN1/P1  first 12 %: loop locked | rising to random at noon | last 12 %:
 *           locked, inverted each pass
 *   IN2/P2  range: one note .. 4 octaves
 *   P3      scale: chromatic, major, minor, major pent., minor pent., root+fifth
 *   OUT     0 V = lowest note
 */
/* MELODY scales: semitone offsets, and where each scale starts in the list */
static const uint8_t scale_notes[] PROGMEM = {
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,     /* chromatic        */
  0, 2, 4, 5, 7, 9, 11,                     /* major            */
  0, 2, 3, 5, 7, 8, 10,                     /* natural minor    */
  0, 2, 4, 7, 9,                            /* major pentatonic */
  0, 3, 5, 7, 10,                           /* minor pentatonic */
  0, 7,                                     /* root + fifth     */
};
static const uint8_t scale_start[7] PROGMEM = { 0, 12, 19, 26, 31, 36, 38 };
#define MELODY_STEPS 48

struct MelState {
  uint16_t sr, lfsr;
  uint16_t target;           /* output, 16-bit                                */
  uint8_t  prob, nsteps, tick;
  uint8_t  scale;
  uint8_t  gate_prev, err;
  uint16_t tab[MELODY_STEPS];
};

AUDIO_ISR(melody) {
  OUT_LATCH();
  MelState &s = ST(MelState);
  s.tick++;
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) {
    uint16_t r = lfsr_step(s.lfsr + s.tick);
    if (!r) r = 0xACE1;
    s.lfsr = r;
    uint16_t sr = s.sr;
    uint8_t bit = (sr & 0x8000) ? 1 : 0;
    if (s.prob == 255 || (uint8_t)r < s.prob) bit ^= 1;
    sr = (sr << 1) | bit;
    s.sr = sr;
    s.target = s.tab[(uint8_t)(mul_u8_u8((uint8_t)sr, s.nsteps) >> 8)];
  }
  s.gate_prev = g;
  out16((int16_t)(s.target - 0x8000u), s.err);
}

/* P1 as the Turing "lock" control: flip probability, 0 = locked, 255 = always. */
static uint8_t turing_prob(uint16_t a) {
  if (a < 123) return 0;                       /* wide end zones: a knob that */
  if (a > 900) return 255;                     /* stops short of its ends still locks */
  return (uint8_t)(((a - 123) * 84) >> 8);
}

static void melody_ctl(void) {
  uint8_t sc = (uint8_t)(((g_pot[CH_POT3] >> 6) * 6) >> 10);
  uint8_t a = pgm_read_byte(&scale_start[sc]);
  uint8_t len = pgm_read_byte(&scale_start[sc + 1]) - a;
  if (sc != ST(MelState).scale) {                    /* rebuild the note table */
    ST(MelState).scale = sc;
    uint8_t deg = 0, oct = 0;
    for (uint8_t i = 0; i < MELODY_STEPS; i++) {
      uint8_t semi = oct + pgm_read_byte(&scale_notes[a + deg]);
      uint16_t v = (uint16_t)(((uint32_t)semi * MELODY_OCT) / 12);
      DONE(v);
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { ST(MelState).tab[i] = v; }
      if (++deg == len) { deg = 0; oct += 12; }
    }
  }
  uint8_t n = 1 + (uint8_t)(((g_pot[CH_IN2] >> 6) * (uint16_t)(len * 4)) >> 10);
  if (n > MELODY_STEPS) n = MELODY_STEPS;
  ST(MelState).nsteps = n;
  ST(MelState).prob = turing_prob(g_pot[CH_IN1] >> 6);
}

static void melody_init(uint8_t gate) {
  MelState &s = ST(MelState);
  s.lfsr = noise_seed();
  s.sr = lfsr_step(s.lfsr ^ 0x5A5A);
  s.scale = 0xFF;                   /* forces the note table to be built */
  s.gate_prev = gate;
}
#define MODE_melody(X) X(8, melody, MelState, __vector_melody, melody_ctl, melody_init, 0)

/* =============================================================== LOGISTIC
 * Logistic map  x <- r x (1 - x), one iteration per clock: the textbook
 * route from a steady value through period 2, 4, 8 ... into chaos.
 *   IN3     clock (rising edge)
 *   IN2/P2  r 2.9 .. 4.0 (steady | two values | four | ... | chaos from ~60 %)
 *   IN1/P1  slew: CCW stepped .. CW glide of about a second
 *   P3      output level
 *   OUT     0 V .. level.  The band the map occupies at the current r is
 *           stretched to the whole range, so low r is as loud as chaos.
 */
struct LogiState {
  uint16_t x, r;             /* x Q0.16, r Q2.14                              */
  uint16_t lo, gain;         /* output = (x - lo) * gain / 4096               */
  uint16_t target, k;
  U32      cur;
  uint8_t  level;
  uint8_t  gate_prev, err;
};

AUDIO_ISR(logi) {
  OUT_LATCH();
  LogiState &s = ST(LogiState);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) {
    uint16_t x = s.x;
    uint16_t t = mulhi(x, (uint16_t)~x);                    /* x (1 - x), <= 1/4 */
    x = (uint16_t)((mul_u16_u16(t, s.r) << 2) >> 16);       /* r is Q2.14        */
    if (x < 32) x = 32;                                     /* 0 would be a trap */
    s.x = x;
    /* stretch the band the map lives in at this r to the full output range */
    uint32_t p = mul_u16_u16(x > s.lo ? x - s.lo : 0, s.gain);
    s.target = p >= 0x10000000ul ? 0xFFFF : (uint16_t)((p << 4) >> 16);
  }
  s.gate_prev = g;
  BARRIER();
  int16_t d = (int16_t)((s.target >> 1) - (s.cur.hi >> 1));
  s.cur.l += (uint32_t)mul_s16_u16(d, s.k) << 1;
  BARRIER();
  uint8_t lv = s.level;
  uint16_t v = mul_u8_u8(s.cur.b3, lv) + (mul_u8_u8(s.cur.b2, lv) >> 8);
  out16((int16_t)(v - 0x8000u), s.err);
}

static void logi_ctl(void) {
  uint16_t p1 = g_pot[CH_IN1];
  uint16_t k = (p1 >> 6) < 16 ? 0xFFFF : expo_ctl(mulhi(65535u - p1, 15300), 14);
  uint16_t r = 47514u + mulhi(g_pot[CH_IN2], 18021);
  /* Once settled, x stays inside [r^2 (4 - r) / 16, r / 4].  That band is
   * narrow at low r (0.58 .. 0.73 at r = 2.9), so scale it to full range.
   * In Q0.16, r / 4 is r itself and r^2 / 16 is mulhi(r, r). */
  uint16_t lo = (uint16_t)(mul_u16_u16(mulhi(r, r), (uint16_t)(0u - r)) >> 14);
  uint16_t gain = (uint16_t)(0x0FFFF000ul / (uint16_t)(r - lo));
  DONE(lo); DONE(gain);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(LogiState).lo = lo; ST(LogiState).gain = gain;
    ST(LogiState).k = k; ST(LogiState).r = r;
    ST(LogiState).level = (uint8_t)(g_pot[CH_POT3] >> 8);
  }
}

static void logi_init(uint8_t gate) {
  ST(LogiState).x = 19661;                                  /* x0 = 0.3 */
  ST(LogiState).gate_prev = gate;
}
#define MODE_logistic(X) X(9, logistic, LogiState, __vector_logi, logi_ctl, logi_init, 0)

/* ==================================================================== 909
 * The sample data (tr909_data.h) is Roland's, not covered by the GPL above.
 * TR-909 hi-hats, ride and crash: excerpts of the original 6-bit ROM data.
 * As in the 909 the samples are only texture; the envelope is applied here.
 * The start of each sound plays as recorded, then (except the closed hat) its
 * second half loops back and forth for as long as the envelope lasts.  Our
 * sample rate is within 2 % of the 909's, so at noon they play 1:1.
 *   IN3     trigger.  The sound is chosen 1.3 ms later, so a CV that changes
 *           together with the trigger is read at its new value.
 *   IN1/P1  sound: closed hat | open hat | ride | crash
 *   IN2/P2  decay 10 ms .. 4 s; fully CW = held
 *   P3      tune, one octave either side of the original at noon
 * One voice: any new hit cuts the previous one (closed chokes open).
 * Needs tr909_data.h (tools/gen_tr909.py); if that file is deleted the mode
 * is left out of the build.
 */
#if __has_include("tr909_data.h")
#include "tr909_data.h"

struct CymState {
  U32      pos;              /* sample position, 16.16                        */
  uint32_t inc;              /* playback speed, 16.16                         */
  U32      env;
  uint16_t rate;
  uint16_t base, len, loop;  /* current sound: data offset, length, loop start */
  uint8_t  dir, playing;
  uint8_t  pend;             /* samples until a received trigger takes effect */
  uint8_t  gate_prev, err;
};

AUDIO_ISR(cym) {
  OUT_LATCH();
  ST_Y(CymState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) s.pend = 40;
  s.gate_prev = g;
  if (s.pend && --s.pend == 0) {
    const uint16_t *t = tr909_tab[(uint8_t)(g_adc[CH_IN1] >> 8) & 3];
    s.base = pgm_read_word(&t[0]);
    s.len  = pgm_read_word(&t[1]);
    s.loop = pgm_read_word(&t[2]);
    s.pos.l = 0;
    s.dir = 0;
    s.playing = 1;
    s.env.l = 0xFFFFFFFFul;
  }
  BARRIER();
  uint8_t e8 = s.env.b3;
  s.env.l -= mul_u16_u8(s.rate, e8);
  BARRIER();
  int8_t smp = 0;
  if (s.playing) {
    uint16_t i = s.pos.hi;
    const uint8_t *p = tr909_data + s.base + (i >> 2) * 3;  /* 4 samples in 3 bytes */
    uint8_t v;
    switch (i & 3) {
      case 0:  v = pgm_read_byte(p) >> 2; break;
      case 1:  v = (uint8_t)((pgm_read_byte(p) & 3) << 4) | (pgm_read_byte(p + 1) >> 4); break;
      case 2:  v = (uint8_t)((pgm_read_byte(p + 1) & 15) << 2) | (pgm_read_byte(p + 2) >> 6); break;
      default: v = pgm_read_byte(p + 2) & 63; break;
    }
    smp = (int8_t)((uint8_t)(v << 2) - 128);
    BARRIER();
    if (!s.dir) {
      s.pos.l += s.inc;
      if (s.pos.hi >= s.len) {
        if (s.loop) { s.dir = 1; s.pos.hi = s.len - 1; }
        else s.playing = 0;
      }
    } else {
      s.pos.l -= s.inc;
      if (s.pos.hi < s.loop) { s.dir = 0; s.pos.hi = s.loop; }
    }
  }
  out16(mul_s8_u8(smp, e8), s.err);
}

static void cym_ctl(void) {
  uint16_t q = mulhi(g_pot[CH_POT3], 2052);                 /* 0 .. 2 octaves */
  uint32_t m = (uint32_t)expo_mant(q & 1023) << (uint8_t)(q >> 10);
  uint32_t inc = (m << 1) - (m >> 3);                       /* 0.5 .. 2.0, 16.16 */
  uint16_t rate = decay_rate(g_pot[CH_IN2]);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(CymState).inc = inc;
    ST(CymState).rate = rate;
    if (!rate) ST(CymState).env.l = 0xFFFFFFFFul;
  }
}

static void cym_init(uint8_t gate) {
  ST(CymState).gate_prev = gate;
}
#define MODE_m909(X) X(10, m909, CymState, __vector_cym, cym_ctl, cym_init, 0)
#else
#define MODE_m909(X)                /* tr909_data.h not present: mode left out */
#endif

/* =============================================================== SUPERSAW
 * Five sawtooth oscillators: one at the pitch, four detuned around it.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  detune: unison .. about +-50 cents
 *   P3      mix: the centre saw alone .. all five
 *   IN3     rising edge restarts all five in phase (a hard attack)
 */
struct SawState {
  U32      ph[5];
  uint32_t inc[5];
  uint8_t  wc, ws;           /* weights of the centre saw and of the sides    */
  uint8_t  gate_prev, err;
};
static const int8_t saw_spread[4] PROGMEM = { -8, -3, 4, 8 };

AUDIO_ISR(ssaw) {
  OUT_LATCH();
  ST_Y(SawState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) memset(s.ph, 0, sizeof s.ph);
  s.gate_prev = g;
  int16_t sides = 0;
  for (uint8_t i = 1; i < 5; i++) {
    BARRIER();
    s.ph[i].l += s.inc[i];
    sides += (int8_t)s.ph[i].b3;
  }
  BARRIER();
  s.ph[0].l += s.inc[0];
  out16(mul_s8_u8((int8_t)s.ph[0].b3, s.wc) + mulq(sides << 6, s.ws), s.err);
}

static void ssaw_ctl(void) {
  uint32_t v[5];
  v[0] = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint32_t delta = (v[0] >> 13) * (uint8_t)(g_pot[CH_IN2] >> 8);    /* up to 3.1 % */
  for (uint8_t i = 0; i < 4; i++)
    v[i + 1] = v[0] + (((int32_t)delta * (int8_t)pgm_read_byte(&saw_spread[i])) >> 3);
  /* side weight 0 .. 204 (= the centre's 51 once divided by 4 in the handler),
   * centre 255 .. 51: the peak level stays the same across the mix */
  uint8_t ws = (uint8_t)(mul_u8_u8((uint8_t)(g_pot[CH_POT3] >> 8), 205) >> 8);
  DONE(v[4]);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    memcpy(ST(SawState).inc, v, sizeof v);
    ST(SawState).ws = ws;
    ST(SawState).wc = 255 - ws;
  }
}

/* All five start in phase.  (Evenly spread phases would cancel every harmonic
 * that is not a multiple of five while the detune is at zero.) */
static void ssaw_init(uint8_t gate) {
  ST(SawState).gate_prev = gate;
}
#define MODE_supersaw(X) X(11, supersaw, SawState, __vector_ssaw, ssaw_ctl, ssaw_init, 0)

/* ================================================================== VOWEL
 * Formant voice in the manner of the original GRAINS: every pitch period
 * restarts two short decaying sine bursts ("grains") tuned to the first two
 * formants of a vowel.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  vowel: A - E - I - O - U, morphing between them
 *   P3      formant shift: half .. double, noon = natural (voice size)
 *   IN3     CV added to P3, 0..5 V = the whole range (read as a voltage here,
 *           not as a gate; unpatched it reads 0 and P3 works alone)
 * Variant:
 *   VOWEL 2  the formants follow the pitch instead of staying put: the same
 *            as VOWEL at C3, and the whole sound is transposed from there.
 *            Less a voice, more a resonant oscillator with five timbres.
 */
struct VowelState {
  U32      ph;
  uint32_t inc;
  uint16_t g1, g2, f1, f2;   /* grain phases and rates                        */
  uint16_t a1, a2;           /* grain amplitudes                              */
  uint16_t cv;               /* smoothed IN3, 0..8184 (ISR does not touch it) */
  uint8_t  err;
};
/* first and second formant of A E I O U, in units of 10 Hz */
static const uint8_t vowel_tab[5][2] PROGMEM = {
  { 73, 109 }, { 53, 184 }, { 27, 229 }, { 57, 84 }, { 30, 87 },
};

AUDIO_ISR(vowel) {
  OUT_LATCH();
  ST_Y(VowelState, s);
  uint16_t before = s.ph.hi;
  s.ph.l += s.inc;
  if (s.ph.hi < before) { s.g1 = 0; s.g2 = 0; s.a1 = 0xFFFF; s.a2 = 0xFFFF; }
  BARRIER();
  s.g1 += s.f1;
  uint8_t a = (uint8_t)(s.a1 >> 8);
  int16_t o = mul_s8_u8(sine8((uint8_t)(s.g1 >> 8)), a) >> 1;
  s.a1 -= (uint16_t)a << 1;                                 /* tau 128 samples */
  BARRIER();
  s.g2 += s.f2;
  a = (uint8_t)(s.a2 >> 8);
  o += mul_s8_u8(sine8((uint8_t)(s.g2 >> 8)), a) >> 1;
  s.a2 -= (uint16_t)a * 3;                                  /* tau 85 samples  */
  out16(o, s.err);
}

static void vowel_ctl(void) {
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint16_t pos = g_pot[CH_IN2] >> 6;                        /* 0..1023 over 4 morphs */
  uint8_t seg = pos >> 8, fr = (uint8_t)pos;
  uint16_t cv = ST(VowelState).cv;
  cv += adc_raw(CH_IN3) - (cv >> 3);                        /* same smoothing as the pots */
  ST(VowelState).cv = cv;
  uint16_t size = (g_pot[CH_POT3] >> 6) + (cv >> 3);        /* P3 + IN3, 10 bits each */
  uint8_t p3 = size > 1023 ? 255 : (uint8_t)(size >> 2);
  uint16_t shift = p3 < 128 ? 128 + p3 : 256 + ((uint16_t)(p3 - 128) << 1);   /* x0.5 .. x2, Q8 */
  uint16_t f[2];
  for (uint8_t k = 0; k < 2; k++) {
    uint8_t x = pgm_read_byte(&vowel_tab[seg][k]), y = pgm_read_byte(&vowel_tab[seg + 1][k]);
    uint16_t hz10 = ((uint16_t)x << 8) + (int16_t)(y - x) * (int16_t)fr;      /* 10 Hz, Q8 */
    /* 10 Hz -> phase step (VOWEL 2: as a multiple of the pitch, equal at C3), then shift */
    uint32_t r = (uint32_t)mulhi(hz10, g_var ? (uint16_t)(inc >> 16) * 20 : 5348) * shift;
    f[k] = (r >> 24) ? 0xFFFF : (uint16_t)(r >> 8);
  }
  DONE(f[1]);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ST(VowelState).inc = inc; ST(VowelState).f1 = f[0]; ST(VowelState).f2 = f[1];
  }
}

static void vowel_init(uint8_t) {}
#define MODE_vowel(X)  X(12, vowel,  VowelState, __vector_vowel, vowel_ctl, vowel_init, 0)
#define MODE_vowel2(X) X(24, vowel2, VowelState, __vector_vowel, vowel_ctl, vowel_init, 1)

/* ================================================================== CHORD
 * Five voices from one pitch.  Chords with fewer than five notes double the
 * root an octave below; voices are detuned by a few cents so it never sounds
 * static.
 *   IN1/P1  root pitch, 1 V/oct, C1..C6
 *   IN2/P2  chord, 12 zones: octaves, fifth, sus2, sus4, minor, major,
 *           minor 7, dominant 7, major 7, minor 9, major 9, diminished 7
 *   P3      waveform, 4 zones: sine, triangle, saw, square
 *   IN3     each rising edge steps to the next inversion (root, 1st, 2nd, 3rd)
 * Variants:
 *   CHORD 2     twelve other chords on P2: fifths, fourths, add 9, minor
 *               add 9, 6, minor 6, 7 sus 4, major 7 #11, minor 11, augmented,
 *               whole tones, semitone cluster.
 *   WAVECHORD   the chords of CHORD played with the WAVEGRAINS tables: P3
 *               picks one of the 32 (no sweep between them here).
 */
struct ChordState {
  uint16_t ph[5];            /* 16-bit phases: 0.5 Hz steps, which here just  */
  uint16_t inc[5];           /* adds to the detune; five 32-bit ones don't fit */
  uint8_t  wave, chord, inv;
  uint8_t  tab;              /* WAVECHORD: wave is a wavetable number         */
  uint8_t  gate_prev, err;
};
enum { CHORD_PLAIN, CHORD_2, CHORD_WAVE };
static const int8_t chord_tab[24][5] PROGMEM = {
  { 0, 12, 24, -12, 0 },   { 0, 7, 12, 19, -12 },   { 0, 2, 7, 12, -12 },    { 0, 5, 7, 12, -12 },
  { 0, 3, 7, 12, -12 },    { 0, 4, 7, 12, -12 },    { 0, 3, 7, 10, -12 },    { 0, 4, 7, 10, -12 },
  { 0, 4, 7, 11, -12 },    { 0, 3, 7, 10, 14 },     { 0, 4, 7, 11, 14 },     { 0, 3, 6, 9, -12 },
  /* CHORD 2 */
  { 0, 7, 14, 21, -12 },   { 0, 5, 10, 15, 20 },    { 0, 4, 7, 14, -12 },    { 0, 3, 7, 14, -12 },
  { 0, 4, 7, 9, -12 },     { 0, 3, 7, 9, -12 },     { 0, 5, 7, 10, -12 },    { 0, 4, 7, 11, 18 },
  { 0, 3, 7, 10, 17 },     { 0, 4, 8, 12, -12 },    { 0, 2, 4, 6, 8 },       { 0, 1, 2, 3, 4 },
};
extern const uint8_t wavegrains_tab[32][16] PROGMEM;      /* defined with WAVEGRAINS */
static const int8_t chord_detune[5] PROGMEM = { 0, 3, -3, 2, -2 };   /* 1/1024 octave */

AUDIO_ISR(chord) {
  OUT_LATCH();
  ChordState &s = ST(ChordState);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) s.inv = (s.inv + 1) & 3;
  s.gate_prev = g;
  uint8_t w = s.wave, tab = s.tab;
  int16_t sum = 0;
  for (uint8_t i = 0; i < 5; i++) {
    BARRIER();
    s.ph[i] += s.inc[i];
    uint8_t b = (uint8_t)(s.ph[i] >> 8);
    int8_t v;
    if (tab) v = (int8_t)(pgm_read_byte(&wavegrains_tab[w & 31][b >> 4]) - 128);
    else if (w == 0) v = sine8(b);
    else if (w == 1) { uint8_t t = b << 1; if (b & 0x80) t = ~t; v = (int8_t)(t - 128); }
    else if (w == 2) v = (int8_t)b;
    else v = (b & 0x80) ? -127 : 127;
    sum += v;
  }
  out16(sum * 51, s.err);
}

static void chord_ctl(void) {
  ChordState &s = ST(ChordState);
  uint8_t knob_ch = knob_zone(g_pot[CH_IN2] >> 6, 12, s.chord), ch = knob_ch;
  uint8_t wave = knob_zone(g_pot[CH_POT3] >> 6, s.tab ? 32 : 4, s.wave);
  if (g_var == CHORD_2) ch += 12;
  int16_t p = (int16_t)cv_pitch(g_pot[CH_IN1]);
  uint8_t inv = s.inv;
  uint16_t v[5];
  for (uint8_t i = 0; i < 5; i++) {
    int8_t semi = (int8_t)pgm_read_byte(&chord_tab[ch][i]);
    if (i < inv && semi >= 0) semi += 12;                   /* inversion: lowest notes up */
    int16_t q = p + (((int16_t)semi * 683) >> 3) + (int8_t)pgm_read_byte(&chord_detune[i]);
    if (q < 0) q += 1024;                                   /* no room below C1: fold up */
    v[i] = (uint16_t)((pitch_inc((uint16_t)q) + 0x8000) >> 16);
  }
  DONE(v[4]);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    memcpy(s.inc, v, sizeof v);
    s.wave = wave;
  }
  s.chord = knob_ch;
}

static void chord_init(uint8_t gate) {
  ChordState &s = ST(ChordState);
  s.chord = s.wave = 0xFF;          /* knob zones not chosen yet */
  s.tab = g_var == CHORD_WAVE;
  s.gate_prev = gate;
}
#define MODE_chord(X)     X(13, chord,     ChordState, __vector_chord, chord_ctl, chord_init, CHORD_PLAIN)
#define MODE_chord2(X)    X(23, chord2,    ChordState, __vector_chord, chord_ctl, chord_init, CHORD_2)
#define MODE_wavechord(X) X(25, wavechord, ChordState, __vector_chord, chord_ctl, chord_init, CHORD_WAVE)

/* =============================================================== CLAPBELL
 * The two drum sounds the other modes cannot make.  Lower half of P2: a hand
 * clap (three quick noise bursts, then a tail).  Upper half: an 808-style
 * cowbell (two detuned squares).  Both go through one band-pass filter and
 * share one decay envelope.
 *   IN1/P1  clap: tone (filter 0.5 .. 5 kHz) | cowbell: pitch (260 Hz .. 1 kHz)
 *   IN2/P2  0-50 %: clap, burst spacing loose (15 ms) .. tight (5 ms)
 *           50-100 %: cowbell, interval between the two tones 1.3 .. 1.8
 *   P3      decay 10 ms .. 4 s
 *   IN3     trigger (rising edge)
 */
struct ClapState {
  U32      env;
  uint16_t rate;
  int16_t  low, band;
  uint16_t lfsr;
  uint16_t ph1, ph2, inc1, inc2;
  uint16_t bph, binc;        /* burst ramp                                    */
  uint8_t  bursts;
  uint8_t  f, gain, bell;
  uint8_t  gate_prev, err;
};

AUDIO_ISR(clap) {
  OUT_LATCH();
  ST_Y(ClapState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) {
    s.env.l = 0xFFFFFFFFul;
    s.bph = 0; s.bursts = 3;
    s.ph1 = 0; s.ph2 = 0;
  }
  s.gate_prev = g;
  BARRIER();
  uint8_t e8 = s.env.b3;
  s.env.l -= mul_u16_u8(s.rate, e8);
  BARRIER();
  int16_t in;
  if (s.bell) {
    s.ph1 += s.inc1;
    s.ph2 += s.inc2;
    in = ((s.ph1 & 0x8000) ? 2000 : -2000) + ((s.ph2 & 0x8000) ? 2000 : -2000);
  } else {
    uint16_t r = s.lfsr * 25173u + 13849u;
    s.lfsr = r;
    in = (int16_t)(int8_t)(r >> 8) << 5;
    if (s.bursts) {                           /* each burst: a falling ramp */
      uint16_t b = s.bph;
      s.bph = b + s.binc;
      if (s.bph < b) s.bursts--;
      e8 = (uint8_t)~(uint8_t)(b >> 8);
    }
  }
  BARRIER();
  uint8_t f = s.f;
  int16_t band = s.band;
  int16_t low = s.low + (int16_t)(mulq(band, f) << 1);
  int16_t high = in - low - (band >> 1);
  band += (int16_t)(mulq(high, f) << 1);
  s.low = low;
  s.band = band;
  band = mulq(band, s.gain);
  if (band > 1023) band = 1023;
  if (band < -1023) band = -1023;
  out16(mul_s8_u8((int8_t)((int16_t)(band << 5) >> 8), e8), s.err);
}

static void clap_ctl(void) {
  uint16_t p2 = g_pot[CH_IN2] >> 6;
  uint8_t p1 = (uint8_t)(g_pot[CH_IN1] >> 8);
  uint8_t bell = p2 >= 512, f, gain;
  uint16_t inc1 = 0, inc2 = 0, binc = 0;
  if (bell) {
    uint16_t q = mulhi(g_pot[CH_IN1], 2052);                /* 2 octaves */
    inc1 = (uint16_t)(((uint32_t)expo_mant(q & 1023) << (uint8_t)(q >> 10)) >> 5);
    inc2 = inc1 + (uint16_t)(((uint32_t)inc1 * (uint8_t)(77 + ((p2 - 512) >> 2))) >> 8);
    f = (uint8_t)(((uint32_t)inc1 * 151) >> 12);            /* band-pass near 3 x pitch */
    gain = 80;
  } else {
    f = 12 + (p1 >> 1);
    binc = 139 + (p2 >> 1);
    gain = 110;
  }
  uint16_t rate = decay_rate(g_pot[CH_POT3]);
  if (!rate) rate = 134;                                    /* no drone here: longest decay */
  DONE(inc2); DONE(f);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ClapState &s = ST(ClapState);
    s.bell = bell; s.f = f; s.gain = gain;
    s.inc1 = inc1; s.inc2 = inc2; s.binc = binc;
    s.rate = rate;
  }
}

static void clap_init(uint8_t gate) {
  ST(ClapState).lfsr = noise_seed();
  ST(ClapState).gate_prev = gate;
}
#define MODE_clapbell(X) X(14, clapbell, ClapState, __vector_clap, clap_ctl, clap_init, 0)

/* =============================================================== BYTEBEAT
 * One-line formula music: a counter t runs up and a short integer formula
 * turns it into 8-bit audio.  Rhythm, melody and noise all fall out of t.
 *   IN1/P1  speed of t, 2 kHz .. 31 kHz (pitch and tempo together)
 *   IN2/P2  formula, 8 zones
 *   P3      a constant inside the formula (changes the tune)
 *   IN3     rising edge restarts t
 */
struct ByteState {
  U32      t;
  uint16_t acc, rate;
  uint8_t  form, p;
  uint8_t  gate_prev;
};

AUDIO_ISR_SMALL(bbeat) {
  OUT_LATCH();
  ST_Y(ByteState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) { s.t.l = 0; s.acc = 0; }
  s.gate_prev = g;
  uint16_t a = s.acc;
  s.acc = a + s.rate;
  if (s.acc >= a) return;                     /* t did not advance: output holds */
  s.t.l++;
  BARRIER();
  uint16_t t = s.t.lo;                        /* t         */
  uint16_t t8 = (uint16_t)(s.t.l >> 8);       /* t >> 8    */
  uint8_t th = s.t.b2;                        /* t >> 16   */
  uint8_t p = s.p;
  uint16_t o;
  switch (s.form) {
    case 0:  o = t * (p & (t8 >> 2)); break;
    case 1:  o = (t * ((p & 7) + 1)) & t8; break;
    case 2:  o = ((t * 5) & (t >> 7)) | ((t * 3) & (t8 >> 2)); o ^= (t8 >> 4) & p; break;
    case 3:  o = ((t >> 6) | t | t8) * ((p >> 4) + 2) + ((t8 >> 3) & 7); break;
    case 4:  o = t * ((t8 >> 3) & t8 & p & (t >> 3)); break;
    case 5:  o = (((t * 9) & (t >> 4)) | ((t * 5) & (t >> 7)) | ((t * 3) & (t8 >> 2))) - 1; o ^= p & th; break;
    case 6:  o = t * (((t8 >> 4) | t8) & p & (t >> 4)); break;
    default: o = ((t * ((t >> 5) | t8)) >> (th & 7)) & (p | 0x0F); break;
  }
  g_out = (uint8_t)o;
}

static void bbeat_ctl(void) {
  ByteState &s = ST(ByteState);
  uint16_t q = mulhi(g_pot[CH_IN1], 4096);                  /* 4 octaves */
  uint32_t r = ((uint32_t)expo_mant(q & 1023) << (uint8_t)(q >> 10)) >> 2;
  uint16_t rate = r > 0xFFFF ? 0xFFFF : (uint16_t)r;
  uint8_t form = knob_zone(g_pot[CH_IN2] >> 6, 8, s.form);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { s.rate = rate; }
  s.form = form;
  s.p = (uint8_t)(g_pot[CH_POT3] >> 8);
}

static void bbeat_init(uint8_t gate) {
  ST(ByteState).form = 0xFF;
  ST(ByteState).gate_prev = gate;
}
#define MODE_bytebeat(X) X(15, bytebeat, ByteState, __vector_bbeat, bbeat_ctl, bbeat_init, 0)

/* ================================================================ PWM-SAW
 * After "PWM-SAW" for the GRAINS by Kassen Oud (GPL-2.0-or-later): a sawtooth
 * chopped to zero twice per cycle by a variable-width pulse, as the Juno-2's
 * "PWM saw" does, with single-sample smoothing of the edges, mixed with white
 * noise.  Adapted to this framework's controls and a 32-bit phase.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  PWM amount
 *   P3      saw .. noise
 *   IN3     rising edge restarts the cycle
 */
struct PwmSawState {
  U32      ph;
  uint32_t inc;
  uint16_t mod, rnd;
  uint8_t  mix_a, mix_b, cut, last_cut;
  uint8_t  gate_prev;
};
INL uint16_t xs_rng(uint16_t &r) { r ^= r << 13; r ^= r >> 9; r ^= r << 7; return r; }

AUDIO_ISR_SMALL(pwmsaw) {
  OUT_LATCH();
  ST_Y(PwmSawState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) s.ph.l = 0;
  s.gate_prev = g;
  uint16_t before = s.ph.hi;
  s.ph.l += s.inc;
  uint16_t p = s.ph.hi, out;
  s.cut = (p & 0x7FFF) < s.mod;
  if (p < before) out = 32768u;                               /* wrap: one mid-level sample */
  else if (s.cut != s.last_cut) { out = p >> 1; s.last_cut = s.cut; }
  else if (s.cut) out = 0;
  else out = p;
  out = mul_u8_u8((uint8_t)(out >> 8), s.mix_a) + mul_u8_u8((uint8_t)(xs_rng(s.rnd) >> 8), s.mix_b);
  g_out = (uint8_t)(out >> 8);
}
static void pwmsaw_ctl(void) {
  PwmSawState &s = ST(PwmSawState);
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint8_t mb = (uint8_t)(g_pot[CH_POT3] >> 8);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { s.inc = inc; s.mod = (g_pot[CH_IN2] >> 6) << 5; }
  s.mix_b = mb; s.mix_a = 255 - mb;
}
static void pwmsaw_init(uint8_t gate) { ST(PwmSawState).rnd = 1; ST(PwmSawState).gate_prev = gate; }
#define MODE_pwmsaw(X) X(16, pwmsaw, PwmSawState, __vector_pwmsaw, pwmsaw_ctl, pwmsaw_init, 0)

/* ============================================================== TRI-SHAPE
 * After "Tri-Shape2" for the GRAINS by Kassen Oud (GPL-2.0-or-later): a
 * triangle whose phase is bent (a blend of phase distortion and hard sync),
 * then amplified and folded back at the rails, more on one half-cycle than
 * the other so the bass survives, with a touch of smoothing.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  wave folding
 *   P3      phase distortion / sync sweep
 *   IN3     rising edge restarts the cycle
 */
struct TriState {
  U32      ph;
  uint32_t inc;
  uint16_t wrap, last;
  uint8_t  pd, gate_prev;
};
AUDIO_ISR(trishape) {
  OUT_LATCH();
  ST_Y(TriState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) s.ph.l = 0;
  s.gate_prev = g;
  uint16_t before = s.ph.hi;
  s.ph.l += s.inc;
  uint8_t wrapped = s.ph.hi < before;
  uint16_t tp = s.ph.b3;
  uint16_t df = (uint16_t)(tp * s.pd) >> 8;
  tp = (uint16_t)(3 * tp * df) + (uint16_t)(tp * (uint8_t)(255 - s.pd));
  tp += 16383;
  uint8_t flip = (tp & 0x8000) != 0;
  uint16_t out = (tp & 0x3FFF) >> 7;
  if (tp & 0x4000) out = 127 - out;
  uint16_t half = s.wrap >> 1;
  if (half < 64) half = 64;
  out *= flip ? s.wrap : half;
  out >>= 6;
  if (out & 0xFF00) {                                         /* folded past the centre line */
    if (out & 0x0100) flip = !flip;
    out &= 0x00FF;
  }
  if (out > 127) out = 127 - (out & 0x7F);
  if (out > 127) out = 127;
  if (flip) out = 127 - out;
  else out += 127;
  if (!wrapped) out = (out + s.last + s.last + s.last) >> 2;
  else out = (out + s.last) >> 1;
  s.last = out;
  g_out = (uint8_t)out;
}
static void trishape_ctl(void) {
  TriState &s = ST(TriState);
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint16_t w = 64 + (g_pot[CH_IN2] >> 7);
  if (w > 511) w = 511;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { s.inc = inc; s.wrap = w; }
  s.pd = (uint8_t)(g_pot[CH_POT3] >> 8);
}
static void trishape_init(uint8_t gate) { ST(TriState).last = 127; ST(TriState).gate_prev = gate; }
#define MODE_trishape(X) X(19, trishape, TriState, __vector_trishape, trishape_ctl, trishape_init, 0)

/* ============================================================= WEST COAST
 * After "West Coast Osc" for the GRAINS by Kassen Oud (GPL-2.0-or-later):
 * two parabolic "sines", the second hard-synced to the first at an adjustable
 * interval above it, ring-modulate each other; the product is then folded,
 * asymmetrically.
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  wave folding
 *   P3      interval of the second oscillator, unison .. two octaves up
 *   IN3     rising edge restarts the cycle
 */
struct WestState {
  U32      ph;
  uint32_t inc;
  uint16_t off_cur, off_meas, wrap, neg_wrap;
  uint8_t  gate_prev;
};
INL uint16_t west_sine(uint16_t ph) {                         /* half a parabola per half-cycle, 0..255 */
  uint16_t v = (uint16_t)(ph << 1) >> 8;
  v *= (~v) & 255;
  return (uint16_t)(v << 2) >> 8;
}
AUDIO_ISR(westcoast) {
  OUT_LATCH();
  ST_Y(WestState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) s.ph.l = 0;
  s.gate_prev = g;
  s.ph.l += s.inc;
  uint16_t ph = s.ph.hi;
  if (s.off_cur < s.off_meas) s.off_cur++;                    /* glide, so the interval never clicks */
  else if (s.off_cur > s.off_meas) s.off_cur--;
  uint16_t mv = west_sine(ph);
  uint8_t pol = (ph & 0x8000) != 0;
  uint16_t sp = (uint16_t)((mul_u16_u16(ph, s.off_cur) >> 8) + ph);
  uint16_t sv = west_sine(sp);
  pol ^= (sp & 0x8000) != 0;
  mv = (uint16_t)(mv * sv) >> 8;
  mv >>= 1;
  mv *= pol ? s.wrap : s.neg_wrap;
  mv = (uint16_t)(mv << 2) >> 8;
  if (mv & 0xFF00) {
    if (mv & 0x0100) pol = !pol;
    mv &= 0x00FF;
  }
  if (mv > 127) mv = 127 - (mv & 0x7F);
  g_out = pol ? (uint8_t)(127 - mv) : (uint8_t)(128 + mv);
}
static void westcoast_ctl(void) {
  WestState &s = ST(WestState);
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  uint16_t w = 64 + (g_pot[CH_IN2] >> 7);
  if (w > 511) w = 511;
  uint16_t nw = w >> 1;
  if (nw < 64) nw = 64;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    s.inc = inc; s.off_meas = g_pot[CH_POT3] >> 6; s.wrap = w; s.neg_wrap = nw;
  }
}
static void westcoast_init(uint8_t gate) { ST(WestState).off_cur = 1; ST(WestState).gate_prev = gate; }
#define MODE_westcoast(X) X(18, westcoast, WestState, __vector_westcoast, westcoast_ctl, westcoast_init, 0)

/* ============================================================= WAVEGRAINS
 * A bank of 32 very short wavetables, 16 steps each, most of them random
 * shapes: stepped, buzzy, each with its own fixed spectrum.  The idea is
 * Janne G:son Berg's "Wavegrains" firmware for the GRAINS; the code and the
 * tables here are our own (tools/gen_wavetables.py).
 *   IN1/P1  pitch, 1 V/oct, C1..C6
 *   IN2/P2  sweep from the chosen table toward the next
 *   P3      table, 32 zones (landmarks: square at the start, sine a quarter
 *           of the way, saw at noon, a high square at three quarters)
 *   IN3     rising edge restarts the cycle
 */
/* 32 wavetables of 16 steps, generated by tools/gen_wavetables.py */
extern const uint8_t wavegrains_tab[32][16] PROGMEM = {
  {255,255,255,255,255,255,255,255,0,0,0,0,0,0,0,0},
  {77,126,227,167,231,226,238,146,118,88,74,0,84,57,32,148},
  {251,123,76,0,177,27,66,119,86,251,152,213,56,223,194,18},
  {145,13,0,187,216,123,191,72,103,197,151,185,166,173,24,127},
  {63,165,204,86,95,53,134,209,118,12,68,146,235,218,87,0},
  {67,21,99,213,85,238,255,128,31,211,241,164,62,99,136,81},
  {120,48,23,68,109,0,150,255,185,90,181,148,226,191,158,227},
  {57,201,229,221,177,59,0,109,107,155,158,224,50,103,59,68},
  {128,176,218,245,255,245,218,176,128,79,37,10,0,10,37,79},
  {189,7,248,168,177,255,159,109,0,71,205,59,214,4,175,215},
  {82,206,231,189,109,32,26,27,152,227,255,130,84,46,81,52},
  {96,25,94,37,245,191,255,173,52,184,131,246,213,226,159,230},
  {255,180,67,251,190,41,209,222,207,28,67,18,202,39,79,104},
  {136,172,127,17,49,38,161,255,150,86,40,224,246,206,33,103},
  {201,0,171,205,193,60,2,100,57,85,154,19,122,204,234,77},
  {175,0,158,122,43,59,203,184,243,32,95,44,177,237,83,149},
  {0,17,34,51,68,85,102,119,136,153,170,187,204,221,238,255},
  {106,227,183,39,9,81,177,192,192,154,137,221,199,175,23,255},
  {21,221,255,230,186,65,230,155,136,59,134,35,229,155,5,37},
  {123,174,249,72,80,114,150,172,159,19,27,172,255,216,90,20},
  {255,244,231,102,12,25,70,13,13,22,143,219,160,10,209,217},
  {242,151,0,63,103,55,118,229,59,140,214,97,235,121,113,224},
  {75,222,188,142,160,53,0,81,92,140,148,200,132,29,97,84},
  {0,240,11,114,120,224,6,108,153,221,243,165,96,204,75,174},
  {255,255,0,0,255,255,0,0,255,255,0,0,255,255,0,0},
  {170,160,244,101,11,119,210,224,103,71,90,166,255,99,49,78},
  {219,232,252,213,42,237,180,199,0,138,15,10,22,95,209,204},
  {255,191,201,102,77,240,24,101,238,165,73,214,210,96,47,178},
  {73,162,179,204,157,91,68,97,158,139,179,134,90,10,0,97},
  {84,197,0,50,187,5,6,252,215,60,180,152,159,226,180,239},
  {0,195,184,40,186,77,29,131,229,69,208,134,84,204,60,201},
  {163,106,183,158,255,213,202,228,212,83,24,3,2,62,138,174},
};
struct WaveGrState {
  uint16_t ph, inc;
  uint8_t  step, tab_a, tab_b, sweep;
  uint8_t  gate_prev;
};
AUDIO_ISR_SMALL(wavegrains) {
  OUT_LATCH();
  ST_Y(WaveGrState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) { s.ph = 0; s.step = 0; }
  s.gate_prev = g;
  s.ph += s.inc;
  if (s.ph < s.inc) s.step = (s.step + 1) & 15;
  uint8_t a = pgm_read_byte(&wavegrains_tab[s.tab_a][s.step]);
  uint8_t b = pgm_read_byte(&wavegrains_tab[s.tab_b][s.step]);
  uint8_t sw = s.sweep;
  g_out = (uint8_t)((mul_u8_u8(a, (uint8_t)(255 - sw)) + mul_u8_u8(b, sw)) >> 8);
}
static void wavegrains_ctl(void) {
  WaveGrState &s = ST(WaveGrState);
  uint32_t r = pitch_inc(cv_pitch(g_pot[CH_IN1])) >> 12;      /* 16 steps per cycle */
  uint16_t inc = r > 0xFFFF ? 0xFFFF : (uint16_t)r;
  uint8_t t = knob_zone(g_pot[CH_POT3] >> 6, 32, s.tab_a);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { s.inc = inc; }
  s.tab_a = t; s.tab_b = (t + 1) & 31;
  s.sweep = (uint8_t)(g_pot[CH_IN2] >> 8);
}
static void wavegrains_init(uint8_t gate) { ST(WaveGrState).tab_a = 0xFF; ST(WaveGrState).gate_prev = gate; }
#define MODE_wavegrains(X) X(21, wavegrains, WaveGrState, __vector_wavegrains, wavegrains_ctl, wavegrains_init, 0)

/* =================================================================== KICK
 * Bass drum: a sine whose pitch drops onto its resting note while it decays.
 *   IN1/P1  tune: the resting pitch, 1 V/oct, C1..C6
 *   IN2/P2  punch: how far above that pitch each hit starts (0 .. 3 octaves;
 *           the drop itself always takes about 30 ms)
 *   P3      decay 10 ms .. 4 s; fully CW = held open (a sine oscillator)
 *   IN3     trigger (rising edge)
 * Variants:
 *   ZAP  the hit starts up to 4 octaves up and takes ~90 ms to come down:
 *        syndrum, laser, tom.
 *   SUB  no click at all: the level rises over 3 ms instead of jumping, the
 *        sine is not restarted (a new hit swells from wherever it is), and
 *        the drop is at most one octave over ~90 ms.
 */
struct KickState {
  __uint24 ph, cur;          /* phase and its step now, 24 bits (0.002 Hz)    */
  U32      env;
  uint16_t rate;
  uint8_t  drop;             /* pitch envelope: 255 at a hit, falls to 0      */
  uint8_t  soft;             /* SUB: hits fade in and do not restart the sine */
  uint8_t  rise;             /* SUB: the level is on its way up               */
  uint8_t  gate_prev, err;
};
enum { KICK_PLAIN, KICK_ZAP, KICK_SUB };

/* The handler only plays the sine and restarts the envelopes.  The pitch drop
 * is stepped by the control routine: 1 ms steps are far shorter than the drop,
 * and the handler stays small. */
AUDIO_ISR_SMALL(kick) {
  OUT_LATCH();
  ST_Y(KickState, s);
  uint8_t g = GATE_IN();
  if (g && !s.gate_prev) {
    s.drop = 255;
    if (s.soft) s.rise = 1;
    else { s.ph = 0; s.env.hi = 0xFFFF; }
  }
  s.gate_prev = g;
  uint8_t e8 = s.env.b3;
  if (s.rise) {
    uint16_t e = s.env.hi + 768;                            /* full level in 85 samples */
    if (e < 768) { e = 0xFFFF; s.rise = 0; }
    s.env.hi = e;
  } else s.env.l -= mul_u16_u8(s.rate, e8);
  s.ph += s.cur;
  out16(mul_s8_u8(sine8((uint8_t)(s.ph >> 16)), e8), s.err);
}

static void kick_ctl(void) {
  KickState &s = ST(KickState);
  U32 cur;
  cur.l = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  /* a hit starts up to 7 x the resting frequency above it (3 octaves up);
   * ZAP 15 x (4 octaves), SUB 1 x (one octave) */
  uint8_t d = s.drop, far = 7, slow = 3;
  if (g_var) { slow = 5; far = g_var == KICK_ZAP ? 15 : 1; }
  cur.hi += mulhi(mulhi(cur.hi * far, g_pot[CH_IN2]), (uint16_t)d << 8);
  uint16_t rate = decay_rate(g_pot[CH_POT3]);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    s.cur = (__uint24)(cur.l >> 8); s.rate = rate;
    /* tau 8 ms (variants 32 ms); unless a hit just came */
    if (s.drop == d) s.drop = d - (uint8_t)((d + (uint8_t)((1 << slow) - 1)) >> slow);
    if (!rate) s.env.hi = 0xFFFF;
  }
}

static void kick_init(uint8_t gate) {
  ST(KickState).gate_prev = gate;
  ST(KickState).soft = g_var == KICK_SUB;
}
#define MODE_kick(X) X(22, kick, KickState, __vector_kick, kick_ctl, kick_init, KICK_PLAIN)
#define MODE_zap(X)  X(29, zap,  KickState, __vector_kick, kick_ctl, kick_init, KICK_ZAP)
#define MODE_sub(X)  X(30, sub,  KickState, __vector_kick, kick_ctl, kick_init, KICK_SUB)

/* ================================================================== TUNER
 * Not a selectable mode and not in a normal build.  Built with
 * ENABLE_TUNE_MODE 1, the module starts in it instead of the stored mode and
 * plays a plain sine following IN1, for checking 1 V/oct and trimming
 * VOCT_SPAN / cal_tab.  (Mode selection still works from there.)
 */
struct TuneState {
  U32      ph;
  uint32_t inc;
  uint8_t  err;
};

#if ENABLE_TUNE_MODE
AUDIO_ISR(tune) {
  OUT_LATCH();
  TuneState &s = ST(TuneState);
  s.ph.l += s.inc;
  out16((int16_t)((uint16_t)(uint8_t)sine8(s.ph.b3) << 8), s.err);
}

static void tune_ctl(void) {
  uint32_t inc = pitch_inc(cv_pitch(g_pot[CH_IN1]));
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { ST(TuneState).inc = inc; }
}

static void tune_init(uint8_t) {}
#endif

/* ========================================================== mode registry
 * Everything below is generated from MODE_LIST: the shared state union, the
 * mode count, and the table the core dispatches through.
 */
struct BeepState {
  uint16_t ph, inc;
  uint8_t  on;
};

#define X(id, name, type, isr, ctl, init, var) type name;
union ModeState {
  MODE_LIST(X)
  TuneState tune_;
  BeepState beep_;
};
#undef X
union ModeState st;

struct ModeDef {
  void (*isr)(void);
  void (*ctl)(void);
  void (*init)(uint8_t gate);
  uint8_t id;                       /* fixed per mode, stored in EEPROM */
  uint8_t var;                      /* variant: see g_var */
};
#define X(id, name, type, isr, ctl, init, var) { isr, ctl, init, id, var },
static const ModeDef mode_tab[] PROGMEM = { MODE_LIST(X) };
#undef X
enum { NUM_MODES = sizeof mode_tab / sizeof mode_tab[0] };
static_assert(NUM_MODES >= 1, "MODE_LIST is empty");
static_assert(NUM_MODES <= 3 * BANK_SIZE, "more than three banks of modes: the bank tone would go too high");

/* ============================================================ mode switch */

static void (*g_ctl)(void);         /* control routine of the running mode */

/* Leave the running mode cleanly and start another: output to zero, all
 * phase accumulators / envelopes / edge detectors cleared. */
static void mode_run(void (*isr)(void), void (*ctl)(void), void (*init)(uint8_t)) {
  cli();
  g_audio = __vector_silence;       /* touches nothing: st can be cleared with */
  OCR2A = 0;                        /* interrupts running                      */
  g_out = 128;
  sei();
  memset(&st, 0, sizeof st);
  pots_seed();
  init(GATE_IN());                  /* a gate already high is not an edge */
  g_ctl = ctl;
  ctl();
  cli();
  g_audio = isr;
  sei();
}

static void mode_start(uint8_t m) {
  const ModeDef *d = &mode_tab[m];
  g_var = pgm_read_byte(&d->var);
  mode_run((void (*)(void))pgm_read_ptr(&d->isr), (void (*)(void))pgm_read_ptr(&d->ctl),
           (void (*)(uint8_t))pgm_read_ptr(&d->init));
}

static uint8_t mode_id(uint8_t m) { return pgm_read_byte(&mode_tab[m].id); }

/* Position of the mode with this id in the build, or 0 if it is not built. */
static uint8_t mode_by_id(uint8_t id) {
  for (uint8_t m = 0; m < NUM_MODES; m++)
    if (mode_id(m) == id) return m;
  return 0;
}

/* ------------------------------------------------------- mode selection
 * One way in, at any time: shake P3, three times back and forth between its
 * lower and upper quarters without pausing.  P3 has no jack, so no CV, gate or
 * floating input can do this; and no single reading can, only full swings.
 * Then:
 *   P1 picks the bank (banks of BANK_SIZE modes).  A change of bank sounds one
 *      long tone, an octave higher for each bank.
 *   P2 picks the mode within the bank, announced by 1 .. BANK_SIZE short beeps.
 *   P3 turned fully counter-clockwise confirms: the mode starts and is saved.
 * Safeguards against getting here by accident: P3 must first be seen away
 * from its end stop, at least a second after entry, before fully CCW counts as
 * a confirmation; and if the selection has not changed for 15 s the screen
 * closes and the previous mode resumes.
 */
AUDIO_ISR(beep) {
  BeepState &s = ST(BeepState);
  OUT_LATCH();
  if (s.on) {
    s.ph += s.inc;
    g_out = (uint8_t)(128 + (sine8((uint8_t)(s.ph >> 8)) >> 2));
  } else g_out = 128;
}

static uint8_t select_mode(uint8_t cur) {
  cli();
  g_audio = __vector_silence;
  sei();
  memset(&st, 0, sizeof st);
  cli();
  g_out = 128;
  g_audio = __vector_beep;
  sei();
  uint8_t cand = 0xFF, bank = 0xFF, mz = 0xFF, beeps = 0, tone = 0, armed = 0;
  uint16_t t = 0, age = 0, idle = 0;
  for (;;) {
    ctl_wait();
    /* confirm: P3 fully CCW, once it has been seen off the end stop */
    uint16_t a = adc_raw(CH_POT3);
    if (age < CTL_HZ) age++;
    else if (a > 100) armed = 1;
    else if (armed && a < 24) return cand;
    uint8_t b = knob_zone(adc_raw(CH_IN1), (NUM_MODES + BANK_SIZE - 1) / BANK_SIZE, bank);
    mz = knob_zone(adc_raw(CH_IN2), BANK_SIZE, mz);
    uint8_t z = b * BANK_SIZE + mz;
    if (z >= NUM_MODES) z = NUM_MODES - 1;           /* last bank may be short */
    if (b != bank) { bank = b; tone = 1; t = 0; }
    if (z != cand) { cand = z; beeps = z % BANK_SIZE + 1; idle = 0; if (!tone) t = 0; }
    else if (++idle > 15 * CTL_HZ) return cur;       /* abandoned: back to where we were */
    /* announcer: a 250 ms bank tone if the bank changed, then the count */
    if (tone) {
      if (t == 0) { ST(BeepState).inc = (uint16_t)689 << bank; ST(BeepState).on = 1; }   /* 330 Hz, 660, 1320 */
      if (t == 250) ST(BeepState).on = 0;
      if (++t >= 400) { tone = 0; t = 0; }
    } else if (beeps) {
      if (t == 0) { ST(BeepState).inc = 1838; ST(BeepState).on = 1; }                    /* 880 Hz */
      if (t == 59) ST(BeepState).on = 0;
      if (++t >= 157) { t = 0; beeps--; }
    }
  }
}

int main(void) {
  hw_init();
  sei();
  for (uint8_t i = 0; i < 100; i++) ctl_wait();      /* ~100 ms: rails and ADC settle */

  uint8_t mode = 0;
  if (eeprom_read_byte(EE_MAGIC_ADDR) == EE_MAGIC)
    mode = mode_by_id(eeprom_read_byte(EE_MODE_ADDR));
#if ENABLE_TUNE_MODE
  mode_run(__vector_tune, tune_ctl, tune_init);
#else
  mode_start(mode);
#endif

  /* While a mode plays, watch P3 for the selection shake. */
  uint8_t side = 0, hits = 0;   /* last outer quarter P3 was in (1 low, 2 high); arrivals so far */
  uint16_t gap = 0;             /* ticks since the last arrival */
  for (;;) {
    ctl_wait();
    pots_update();
    g_ctl();
    uint16_t a = adc_raw(CH_POT3);
    uint8_t z = a < WIGGLE_LO ? 1 : a > WIGGLE_HI ? 2 : 0;
    if (hits && ++gap > WIGGLE_GAP) hits = 0;          /* paused: start over */
    if (!z || z == side) continue;
    side = z;
    gap = 0;
    if (++hits == WIGGLE_HITS) {
      uint8_t sel = select_mode(mode);
      eeprom_update_byte(EE_MODE_ADDR, mode_id(sel));       /* update: writes only if the */
      eeprom_update_byte(EE_MAGIC_ADDR, EE_MAGIC);          /* byte differs, so only on a change */
      mode = sel;
      mode_start(mode);
      hits = 0;
    }
  }
}
