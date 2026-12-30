/* Copyright (C) 2026 the grains_multi authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Links against simavr (GPL-3.0, (C) Michel Pollet and contributors). */
/*
 * simavr harness for grains_multi: runs the real .hex on a simulated
 * ATmega328P, drives the pots / CV / gate from a scripted scenario, records
 * OCR2A once per audio interrupt to a WAV file and reports interrupt timing.
 *
 *   harness fw.hex out.wav seconds [ee=file] [clock=period_ms[,duty%[,start_ms]]] [t_ms:name=value ...]
 *       names: a0 a1 a2 a3 (ADC counts 0..1023; a3 also drives the digital pin)
 *              g (IN3: 0 low, 1 high, 2 = unplugged / floating)   ramp events:  t0-t1:a2=v0~v1
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim_avr.h"
#include "sim_hex.h"
#include "avr_adc.h"
#include "avr_ioport.h"
#include "avr_eeprom.h"

extern avr_kind_t mega328;

#define OCR2A_ADDR 0xB3
#define VEC_T2OVF 9
#define VEC_ADC 21
#define MAXS (31373 * 120)

static avr_t *avr;
static uint8_t *samples;
static uint32_t nsamples;
static avr_cycle_count_t t_start[2], t_max[2], t_sum[2], t_n[2];
static avr_cycle_count_t last_ovf, min_period = ~0ull, max_period;

static void run_hook(struct avr_irq_t *irq, uint32_t value, void *param) {
  int i = (int)(intptr_t)param;
  (void)irq;
  if (value) {
    t_start[i] = avr->cycle;
    if (i == 0) {
      if (last_ovf) {
        avr_cycle_count_t p = avr->cycle - last_ovf;
        if (p < min_period) min_period = p;
        if (p > max_period) max_period = p;
      }
      last_ovf = avr->cycle;
    }
  } else {
    avr_cycle_count_t d = avr->cycle - t_start[i];
    if (d > t_max[i]) t_max[i] = d;
    t_sum[i] += d; t_n[i]++;
    if (i == 0 && nsamples < MAXS) samples[nsamples++] = avr->data[OCR2A_ADDR];
  }
}

typedef struct { double t0, t1; int ch; double v0, v1; } ev_t;
static ev_t evs[512]; static int nev;
static double cur[5]; static int applied[5] = { -1, -1, -1, -1, -1 };
static int clock_gate = -1;

static void set_adc(int ch, int counts) {
  avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_ADC_GETIRQ, ADC_IRQ_ADC0 + ch), (counts * 5000 + 512) / 1024);
}
/* IN3: 0 / 1 = driven low / high by a source; 2 = cable pulled, pin floating.
 * A floating pin keeps whatever level it last had (its stray capacitance),
 * until the firmware itself drives the pin. */
static int gate_floating, adc_was_gnd;

/* The firmware samples its internal ground reference just before IN3.  That
 * empties the ADC's sample capacitor, which then drains the stray charge of
 * a floating IN3 pin when it is connected to it.  (On the chip this takes a
 * few samples; here one is enough.)  A driven pin is unaffected. */
static void adc_trigger_hook(struct avr_irq_t *irq, uint32_t value, void *param) {
  union { avr_adc_mux_t mux; uint32_t v; } e = { .v = value };
  (void)irq; (void)param;
  if (e.mux.kind == ADC_MUX_REF && e.mux.src == 0) { adc_was_gnd = 1; return; }
  if (e.mux.kind == ADC_MUX_SINGLE && e.mux.src == 3 && adc_was_gnd && gate_floating)
    avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('C'), 3), 0);
  adc_was_gnd = 0;
}

static void set_gate(int g) {
  gate_floating = g == 2;
  avr_ioport_external_t ext = { .name = 'C', .mask = g == 2 ? 0 : (1 << 3), .value = g == 1 ? (1 << 3) : 0 };
  avr_ioctl(avr, AVR_IOCTL_IOPORT_SET_EXTERNAL('C'), &ext);
  if (g != 2) avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ('C'), 3), g);
}

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage\n"); return 1; }
  double secs = atof(argv[3]);
  const char *eefile = NULL;
  double ck_per = 0, ck_duty = 50, ck_start = 0;
  for (int i = 4; i < argc; i++) {
    char *a = argv[i];
    if (!strncmp(a, "ee=", 3)) { eefile = a + 3; continue; }
    if (!strncmp(a, "clock=", 6)) { sscanf(a + 6, "%lf,%lf,%lf", &ck_per, &ck_duty, &ck_start); continue; }
    ev_t e; char name[8]; memset(&e, 0, sizeof e);
    if (sscanf(a, "%lf-%lf:%7[a-z0-9]=%lf~%lf", &e.t0, &e.t1, name, &e.v0, &e.v1) == 5) {}
    else if (sscanf(a, "%lf:%7[a-z0-9]=%lf", &e.t0, name, &e.v0) == 3) { e.t1 = e.t0; e.v1 = e.v0; }
    else { fprintf(stderr, "bad arg %s\n", a); return 1; }
    e.ch = name[0] == 'g' ? 4 : name[1] - '0';
    evs[nev++] = e;
  }

  avr = mega328.make();
  avr_init(avr);
  avr->frequency = 16000000;
  avr->vcc = avr->avcc = avr->aref = 5000;
  avr->log = LOG_ERROR;
  uint32_t size, start;
  uint8_t *fw = read_ihex_file(argv[1], &size, &start);
  if (!fw) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
  memcpy(avr->flash + start, fw, size);
  avr->codeend = avr->flashend;

  uint8_t ee[1024]; memset(ee, 0xFF, sizeof ee);
  if (eefile) { FILE *f = fopen(eefile, "rb"); if (f) { fread(ee, 1, 1024, f); fclose(f); } }
  avr_eeprom_desc_t d = { .ee = ee, .offset = 0, .size = 1024 };
  avr_ioctl(avr, AVR_IOCTL_EEPROM_SET, &d);

  samples = malloc(MAXS);
  avr_irq_register_notify(avr->interrupts.vector[0]->irq, NULL, NULL); /* placate */
  for (int i = 0; i < avr->interrupts.vector_count; i++) {
    avr_int_vector_t *v = avr->interrupts.vector[i];
    if (v->vector == VEC_T2OVF) avr_irq_register_notify(v->irq + AVR_INT_IRQ_RUNNING, run_hook, (void *)0);
    if (v->vector == VEC_ADC) avr_irq_register_notify(v->irq + AVR_INT_IRQ_RUNNING, run_hook, (void *)1);
  }

  avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_ADC_GETIRQ, ADC_IRQ_OUT_TRIGGER), adc_trigger_hook, NULL);

  avr_cycle_count_t end = (avr_cycle_count_t)(secs * 16e6), next = 0;
  while (avr->cycle < end) {
    if (avr->cycle >= next) {            /* scenario update every 0.1 ms */
      double t = avr->cycle / 16000.0;
      next = avr->cycle + 1600;
      for (int i = 0; i < nev; i++) {
        ev_t *e = &evs[i];
        if (t < e->t0) continue;
        if (t >= e->t1) cur[e->ch] = e->v1;
        else cur[e->ch] = e->v0 + (e->v1 - e->v0) * (t - e->t0) / (e->t1 - e->t0);
      }
      for (int c = 0; c < 4; c++) {
        int v = (int)(cur[c] + 0.5);
        if (v != applied[c]) { applied[c] = v; set_adc(c, v); if (c == 3 && !ck_per) set_gate(v > 512); }
      }
      int g = cur[4] > 1.5 ? 2 : cur[4] > 0.5;
      if (ck_per > 0) {
        double ph = t - ck_start;
        g = ph >= 0 && (ph - ck_per * (long)(ph / ck_per)) < ck_per * ck_duty / 100.0;
      }
      if (g != clock_gate) { clock_gate = g; set_gate(g == 2 ? 2 : (g || applied[3] > 512)); }
    }
    int state = avr_run(avr);
    if (state == cpu_Done || state == cpu_Crashed) { fprintf(stderr, "cpu stopped (%d)\n", state); break; }
  }

  FILE *f = fopen(argv[2], "wb");
  uint32_t sr = 31373, hdr[11] = { 0x46464952, 36 + nsamples, 0x45564157, 0x20746d66, 16,
    0x00010001, sr, sr, 0x00080001, 0x61746164, nsamples };
  fwrite(hdr, 4, 11, f); fwrite(samples, 1, nsamples, f); fclose(f);

  if (eefile) {
    avr_eeprom_desc_t g = { .ee = NULL, .offset = 0, .size = 1024 };
    avr_ioctl(avr, AVR_IOCTL_EEPROM_GET, &g);
    FILE *e = fopen(eefile, "wb"); fwrite(g.ee, 1, 1024, e); fclose(e);
  }
  double total = (double)avr->cycle;
  printf("samples=%u audio_isr_max=%llu audio_isr_avg=%.1f adc_isr_max=%llu adc_isr_avg=%.1f "
         "adc_rate=%.0f isr_load=%.1f%% period_min=%llu period_max=%llu\n",
         nsamples, (unsigned long long)t_max[0], t_n[0] ? (double)t_sum[0] / t_n[0] : 0,
         (unsigned long long)t_max[1], t_n[1] ? (double)t_sum[1] / t_n[1] : 0,
         t_n[1] / (total / 16e6), 100.0 * (t_sum[0] + t_sum[1] + 8.0 * (t_n[0] + t_n[1])) / total,
         (unsigned long long)min_period, (unsigned long long)max_period);
  return 0;
}
