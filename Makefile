# Copyright (C) 2026 the grains_multi authors
# SPDX-License-Identifier: GPL-3.0-or-later
# Plain avr-gcc build (no Arduino core).  `make`, `make size`, `make flash PORT=/dev/cu.usbserial-XXXX`
# Uses the avr-gcc and avrdude that the Arduino IDE installs.  Default path is
# macOS; on Linux set TOOLS=$(HOME)/.arduino15/packages/arduino/tools, or
# point GCCBIN / AVRDUDE_DIR at any avr-gcc 7+ and avrdude.
TOOLS ?= $(HOME)/Library/Arduino15/packages/arduino/tools
GCCBIN ?= $(firstword $(wildcard $(TOOLS)/avr-gcc/*/bin))
AVRDUDE_DIR ?= $(firstword $(wildcard $(TOOLS)/avrdude/*))
CXX = $(GCCBIN)/avr-g++
OBJCOPY = $(GCCBIN)/avr-objcopy
SIZE = $(GCCBIN)/avr-size
OBJDUMP = $(GCCBIN)/avr-objdump
PORT ?= /dev/ttyUSB0       # macOS: /dev/cu.usbserial-XXXX   Windows: COM3
# old-bootloader Nanos (most clones): 57600.  New bootloader: 115200.
BAUD ?= 57600

CXXFLAGS = -mmcu=atmega328p -DF_CPU=16000000UL -Os -std=gnu++11 -Wall -Wextra -Wno-unused-function \
  -ffunction-sections -fdata-sections -fno-exceptions -fno-threadsafe-statics -flto
LDFLAGS = -Wl,--gc-sections -flto

# Optional: choose the modes from the command line instead of editing the list
# in the sketch, e.g.  make MODES="fm fm_lock euclid m909"
ifdef MODES
CXXFLAGS += '-DMODE_LIST(X)=$(foreach m,$(MODES),MODE_$(m)(X))'
endif
# Calibration build: starts in the tuner (plain sine following IN 1).  make TUNER=1
ifeq ($(TUNER),1)
CXXFLAGS += -DENABLE_TUNE_MODE=1
endif
OUT ?= build

all: $(OUT)/grains_multi.hex size

$(OUT)/grains_multi.elf: grains_multi.ino $(wildcard *.h) Makefile FORCE
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -x c++ grains_multi.ino -o $@

$(OUT)/grains_multi.hex: $(OUT)/grains_multi.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@
	$(OBJDUMP) -d -C $< > $(OUT)/grains_multi.lst

size: $(OUT)/grains_multi.elf
	$(SIZE) $<

FORCE:

flash: $(OUT)/grains_multi.hex
	$(AVRDUDE_DIR)/bin/avrdude -C $(AVRDUDE_DIR)/etc/avrdude.conf -p atmega328p -c arduino \
	  -P $(PORT) -b $(BAUD) -D -U flash:w:$<:i

clean:
	rm -rf build

.PHONY: all size flash clean FORCE
