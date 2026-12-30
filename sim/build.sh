#!/bin/sh
# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the simulator harness.  Needs a simavr checkout in ./simavr
# (git clone --depth 1 https://github.com/buserror/simavr.git) and the avr-libc
# headers from the Arduino toolchain.  No libelf required (firmware is loaded from .hex).
set -e
cd "$(dirname "$0")"
[ -d simavr ] || git clone --depth 1 https://github.com/buserror/simavr.git
S=simavr/simavr
AVRINC=$(ls -d "$HOME"/Library/Arduino15/packages/arduino/tools/avr-gcc/*/avr/include | head -1)
mkdir -p build/inc/avr
cp "$AVRINC/avr/iom328p.h" build/inc/avr/
# phase-correct PWM: overflow every 510 timer clocks, not 256
cp $S/sim/avr_timer.c build/avr_timer.c
python3 - <<'PY'
import re
p='build/avr_timer.c'; s=open(p).read()
old="""		case avr_timer_wgm_fc_pwm:
			avr_timer_configure(p, p->cs_div_value, p->wgm_op_mode_size, reset);"""
new="""		case avr_timer_wgm_fc_pwm:
			avr_timer_configure(p, p->cs_div_value, p->wgm_op_mode_size * 2 - 1, reset);"""
assert old in s
open(p,'w').write(s.replace(old,new))
PY
cat > build/inc/sim_core_config.h <<'H'
#define CONFIG_SIMAVR_VERSION "local"
H
cat > build/inc/sim_core_decl.h <<'H'
#include "sim_avr.h"
extern avr_kind_t mega328;
static avr_kind_t * avr_kind[] = { &mega328, NULL };
H
cat > build/stubs.c <<'H'
/* symbols only needed by simavr's ELF loader path */
const char *sim_default_mcu = "atmega328p";
int elf_read_firmware(const char *f, void *fw) { (void)f; (void)fw; return -1; }
H
SRCS=""
for f in $S/sim/*.c; do
  case "$f" in */run_avr.c|*/sim_elf.c|*/sim_dwarf.c|*/avr_timer.c) ;; *) SRCS="$SRCS $f";; esac
done
cc -O2 -w -std=gnu99 -Ibuild/inc -I$S/sim -I$S/cores -I$S/sim/avr \
  harness.c build/avr_timer.c $SRCS $S/cores/sim_mega328.c $S/cores/sim_megax8.c build/stubs.c -o build/harness
echo built build/harness
