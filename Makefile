# DSiFin - Jellyfin client for Nintendo DSi
# Copyright (C) 2026 DSiFin contributors
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, version 3 of the License.
# This program is distributed in the hope that it will be useful,
# licensed under the GNU GPL v3; see COPYING.
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.

ifeq ($(strip $(DEVKITPRO)),)
ifneq ($(filter test clean,$(MAKECMDGOALS)),)
# Host tests and clean do not need the ARM toolchain.
else
$(error Set DEVKITPRO to your devkitPro installation)
endif
endif
ifeq ($(strip $(DEVKITARM)),)
DEVKITARM := $(DEVKITPRO)/devkitARM
endif

TARGET      := dsifin
BUILD       := build
SOURCES     := $(wildcard source/*.c)
OBJECTS     := $(patsubst source/%.c,$(BUILD)/%.o,$(SOURCES))
DEPS        := $(OBJECTS:.o=.d)

LIBNDS      := $(DEVKITPRO)/libnds
CALICO      := $(DEVKITPRO)/calico
NDSTOOL     := $(DEVKITPRO)/tools/bin/ndstool
ARM7_ELF    := $(CALICO)/bin/ds7_maine.elf
GAME_ICON   := $(CALICO)/share/nds-icon.bmp
HOSTCC      ?= cc
CC          := $(DEVKITARM)/bin/arm-none-eabi-gcc

ARCH        := -march=armv5te -mtune=arm946e-s -mthumb
CPPFLAGS    := -D__NDS__ -DARM9 -Iinclude -I$(LIBNDS)/include -I$(CALICO)/include
CFLAGS      := $(ARCH) -std=gnu11 -O2 -g -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS     := -specs=$(CALICO)/share/ds9.specs $(ARCH) -Wl,-Map,$(TARGET).map
LIBPATHS    := -L$(CALICO)/lib -L$(LIBNDS)/lib
LIBS        := -ldswifi9 -lfat -lnds9 -lcalico_ds9

.PHONY: all clean test run
all: $(TARGET).nds

$(TARGET).nds: $(TARGET).elf
	$(NDSTOOL) -c $@ -h 0x4000 -u 00030004 \
		-9 $< -7 $(ARM7_ELF) -b $(GAME_ICON) \
		"DSiFin;Jellyfin client;GNU GPL v3" \
		-g DSIF 01 DSiFin 0

$(TARGET).elf: $(OBJECTS)
	$(CC) $(LDFLAGS) $(LIBPATHS) -o $@ $^ $(LIBS)

$(BUILD)/%.o: source/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

# Host-side tests deliberately do not include libnds or dswifi.
test: $(BUILD)/test_http_parser $(BUILD)/test_json $(BUILD)/test_jellyfin_urls
	$(BUILD)/test_http_parser
	$(BUILD)/test_json
	$(BUILD)/test_jellyfin_urls

$(BUILD)/test_http_parser: tests/test_http_parser.c source/http_parser.c
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -Iinclude $^ -o $@

$(BUILD)/test_json: tests/test_json.c source/json.c
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -Iinclude $^ -o $@

$(BUILD)/test_jellyfin_urls: tests/test_jellyfin_urls.c source/jellyfin.c source/json.c
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -Iinclude $^ -o $@

run: $(TARGET).nds
	flatpak run net.kuribo64.melonDS $(CURDIR)/$(TARGET).nds

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).nds $(TARGET).map

-include $(DEPS)
