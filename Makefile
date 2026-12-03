# wolf3d-jag top-level Makefile
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Toolchain: see docs/BUILDING.md. Override JAGTC to point at another prefix.

JAGTC   ?= $(HOME)/jaguar/toolchain
JCROSS  := $(JAGTC)/bin/m68k-elf-
JCC     := $(JCROSS)gcc
JOBJCOPY:= $(JCROSS)objcopy
RMAC    := $(JAGTC)/bin/rmac

# FLOORS=1: textured floor and ceiling (Wolf4SDL's USE_FLOORCEILINGTEX), one
# texture each per level from FLOORCEIL (LEVEL FLOOR CEILING per line).
# Built in build/floors, so the plain build and its tests are untouched.
FLOORS  ?=
# FLOORHALF (with FLOORS=1): 1 (default) draws floor/ceiling at half
# horizontal resolution on the GPU fast path; FLOORHALF=0 draws at full
# resolution, built in build/floors-full
FLOORHALF ?= 1
ifeq ($(FLOORS),1)
ifeq ($(FLOORHALF),1)
BUILD   := build/floors
RMAC_EXTRA := -dFLOOR_HALF
else
BUILD   := build/floors-full
endif
FEATURE_CFLAGS := -DUSE_FLOORCEILINGTEX
FLOORCEIL ?= $(abspath tools/mkpak/floorceil-wl1.txt)
# IMPORT_WALLS: wall textures from other data, VSWAP:FROM=TO ... (into empty
# wall pages; e.g. your own art for floors and ceilings)
IMPORT_WALLS ?=
else
BUILD   := build
endif

JCFLAGS := -m68000 -O2 -fomit-frame-pointer -ffreestanding -nostdlib \
           -Wall -Wextra -std=gnu99
JLDFLAGS:= -nostdlib -T src/jag/rom.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments
JLIBS   := -lgcc

# game data for packs and ROMs (lower-case file names, gitignored)
DATA    ?= data/wl1

# ---- host builds (Linux) -------------------------------------------------

# Game sources: everything in src/ except optional upstream extras that the
# port does not build and the OPL emulator (host only, not used).
GAME_SRCS := $(filter-out src/opl3.c src/wl_atmos.c \
               src/wl_cloudsky.c src/wl_dir3dspr.c \
               src/wl_parallax.c src/wl_shade.c, $(wildcard src/*.c))
ifneq ($(FLOORS),1)
GAME_SRCS := $(filter-out src/wl_floorceiling.c, $(GAME_SRCS))
endif

HOSTCC      ?= gcc
HOSTCXX     ?= g++
HOSTCFLAGS  := -std=gnu99 -O2 -g -Wall -Wpointer-arith -Wreturn-type -Wwrite-strings \
               -Wno-missing-braces -Isrc -DWOLF_GEN_TABLES
HOSTCFLAGS  += $(HOST_EXTRA) $(FEATURE_CFLAGS)
SDL_CFLAGS  := $(shell pkg-config --cflags sdl2)
SDL_LIBS    := $(shell pkg-config --libs sdl2)

# SANITIZE=1: ASan + UBSan. shift-base is left out: upstream game code
# left-shifts negative fixed-point values (wl_state.c), which GCC defines as
# a two's-complement shift on all our targets.
ifeq ($(SANITIZE),1)
HOSTCFLAGS  += -fsanitize=address,undefined -fno-sanitize=shift-base \
               -fno-omit-frame-pointer
HOSTLDFLAGS += -fsanitize=address,undefined
endif

# trig/projection tables generated on the host (src/wl_mathtab.c)
GEN_TABLES := $(BUILD)/gen/wl_tables.c
$(BUILD)/mktables: tools/mktables.c src/wl_mathtab.c src/wl_mathtab.h src/wl_def.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -std=gnu99 -O2 -Isrc $(filter %.c,$^) -lm -o $@
$(GEN_TABLES): $(BUILD)/mktables
	@mkdir -p $(dir $@)
	$< > $@

HOST_OBJS     := $(GAME_SRCS:src/%.c=$(BUILD)/host/%.o) $(BUILD)/host/gen/wl_tables.o
SDL_OBJS      := $(BUILD)/host/host/plat_sdl.o $(BUILD)/host/host/plat_files.o \
                 $(BUILD)/host/host/plat_walls.o $(BUILD)/host/host/plat_raycast.o \
                 $(BUILD)/host/host/plat_floor.o
HEADLESS_OBJS := $(BUILD)/host/host/plat_headless.o $(BUILD)/host/host/plat_files.o \
                 $(BUILD)/host/host/plat_walls.o $(BUILD)/host/host/plat_raycast.o \
                 $(BUILD)/host/host/plat_floor.o

$(BUILD)/host/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -MMD -c $< -o $@

$(BUILD)/host/gen/wl_tables.o: $(GEN_TABLES)
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -c $< -o $@

# only the SDL backend may see SDL headers
$(BUILD)/host/host/plat_sdl.o: HOSTCFLAGS += $(SDL_CFLAGS)

-include $(HOST_OBJS:.o=.d) $(SDL_OBJS:.o=.d) $(HEADLESS_OBJS:.o=.d)

## host: game for Linux with SDL2 (run it from the data directory)
host: $(BUILD)/wolf3d-host
$(BUILD)/wolf3d-host: $(HOST_OBJS) $(SDL_OBJS)
	$(HOSTCC) $(HOSTLDFLAGS) $^ $(SDL_LIBS) -lm -o $@

## host-console: the host game with the console menus (CONSOLE_UI) -> build/console
host-console:
	$(MAKE) BUILD=build/console HOST_EXTRA=-DCONSOLE_UI build/console/wolf3d-host

## host-headless: no window/sound, virtual clock, for demo checksums
host-headless: $(BUILD)/wolf3d-headless
$(BUILD)/wolf3d-headless: $(HOST_OBJS) $(HEADLESS_OBJS)
	$(HOSTCC) $(HOSTLDFLAGS) $^ -lm -o $@

## host-be: big-endian headless build (m68k Linux, runs under qemu-m68k)
BECC     ?= m68k-linux-gnu-gcc
QEMU_M68K ?= qemu-m68k -L /usr/m68k-linux-gnu
# the 68881 computes in extended precision; the Jaguar (soft-float) and x86-64
# do not. Standard C precision makes the float code round like the targets.
BEFLAGS  ?= -fexcess-precision=standard
BE_OBJS  := $(GAME_SRCS:src/%.c=$(BUILD)/be/%.o) $(BUILD)/be/host/plat_headless.o \
            $(BUILD)/be/host/plat_files.o $(BUILD)/be/host/plat_walls.o $(BUILD)/be/host/plat_raycast.o $(BUILD)/be/host/plat_floor.o \
            $(BUILD)/be/gen/wl_tables.o

$(BUILD)/be/gen/wl_tables.o: $(GEN_TABLES)
	@mkdir -p $(dir $@)
	$(BECC) $(filter-out -fsanitize% -fno-sanitize%,$(HOSTCFLAGS)) $(BEFLAGS) -c $< -o $@

$(BUILD)/be/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(BECC) $(filter-out -fsanitize% -fno-sanitize%,$(HOSTCFLAGS)) $(BEFLAGS) -MMD -c $< -o $@

-include $(BE_OBJS:.o=.d)

host-be: $(BUILD)/wolf3d-be
$(BUILD)/wolf3d-be: $(BE_OBJS)
	$(BECC) $^ -lm -o $@

## host-be-test: demos on big-endian m68k must match the reference hashes
host-be-test: host-be
	RUNNER="$(QEMU_M68K)" tests/demo-check.sh $(BUILD)/wolf3d-be

## test-demos: built-in demos must match the reference hashes
test-demos: host-headless
	tests/demo-check.sh $(BUILD)/wolf3d-headless

## test-unit: unit tests (save-data format)
test-unit: $(BUILD)/savedata_test
	$(BUILD)/savedata_test
$(BUILD)/savedata_test: tests/savedata_test.c src/savedata.c src/savedata.h
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -DCONSOLE_UI $< -o $@

## test-ui: console menus and Continue on the headless build (scripted input)
test-ui:
	$(MAKE) BUILD=build/console HOST_EXTRA=-DCONSOLE_UI build/console/wolf3d-headless
	tests/ui-check.sh build/console/wolf3d-headless

## demo-check / demo-check-be: the plan's names for test-demos / host-be-test
demo-check: test-demos
demo-check-be: host-be-test

## test: every host check (unit, demos x86 + big-endian, raycast, packs, UI)
test: test-unit test-demos test-raycast test-pak host-be-test test-ui
	@echo "OK: all host tests passed"

## test-raycast: plat_raycast must match the original AsmRefresh around
## simulated moving pushwalls (E1M1)
test-raycast: host-headless
	mkdir -p $(BUILD)/raytest-cfg
	cd $(DATA) && $(abspath $(BUILD)/wolf3d-headless) --raytest --configdir $(abspath $(BUILD)/raytest-cfg)/

.PHONY: rom test test-unit test-ui demo-check demo-check-be jag-eetest host-console all jag-hello host host-headless host-be host-be-test test-demos test-raycast \
        pak pak-host test-pak romtest jag-boot jag-crashtest jag jag-align jag-memtest jag-profile jag-demotest jag-raycheck jag-fast jag-raytest clean
all: jag-hello host host-headless

# ---- asset pack (step 05) -------------------------------------------------

# chunk constants of the variant selected in src/version.h
$(BUILD)/gfxinfo: tools/mkpak/gfxinfo.c src/version.h src/wl_def.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -std=gnu99 -Isrc $(FEATURE_CFLAGS) $< -o $@
$(BUILD)/gfxinfo.json: $(BUILD)/gfxinfo
	$< > $@

# AdLib sound effects rendered to PCM with the DOSBox OPL emulator (step 13)
$(BUILD)/adlib2pcm: tools/adlib2pcm/adlib2pcm.cpp tools/adlib2pcm/dbopl.cpp tools/adlib2pcm/dbopl.h
	@mkdir -p $(dir $@)
	$(HOSTCXX) -O2 -std=c++11 -w tools/adlib2pcm/adlib2pcm.cpp tools/adlib2pcm/dbopl.cpp -o $@
$(BUILD)/adlibpcm.bin: $(BUILD)/adlib2pcm $(BUILD)/gfxinfo.json $(wildcard $(DATA)/audio*)
	$< $(DATA)/audiohed.$$(python3 -c "import json;print(json.load(open('$(BUILD)/gfxinfo.json'))['variant'])") \
	   $(DATA)/audiot.$$(python3 -c "import json;print(json.load(open('$(BUILD)/gfxinfo.json'))['variant'])") \
	   $$(python3 -c "import json;i=json.load(open('$(BUILD)/gfxinfo.json'));print(i['STARTADLIBSOUNDS'], i['STARTDIGISOUNDS']-i['STARTADLIBSOUNDS'])") $@

# music rendered to IMA ADPCM with the same tool (step 14)
$(BUILD)/musicpcm.bin: $(BUILD)/adlib2pcm $(BUILD)/gfxinfo.json $(wildcard $(DATA)/audio*)
	$< music $(DATA)/audiohed.$$(python3 -c "import json;print(json.load(open('$(BUILD)/gfxinfo.json'))['variant'])") \
	   $(DATA)/audiot.$$(python3 -c "import json;print(json.load(open('$(BUILD)/gfxinfo.json'))['variant'])") \
	   $$(python3 -c "import json;i=json.load(open('$(BUILD)/gfxinfo.json'));print(i['STARTMUSIC'], i['NUMSNDCHUNKS']-i['STARTMUSIC'])") $@

MKPAK := python3 tools/mkpak/mkpak.py --info $(BUILD)/gfxinfo.json --data $(DATA) --adlibpcm $(BUILD)/adlibpcm.bin --musicpcm $(BUILD)/musicpcm.bin \
         $(if $(wildcard $(FLOORCEIL)),--floorceil $(FLOORCEIL)) \
         $(foreach w,$(IMPORT_WALLS),--import-wall $(w))

## pak: big-endian asset pack for the Jaguar (and the m68k QEMU build)
pak: $(BUILD)/assets-be.pak
$(BUILD)/assets-be.pak: $(BUILD)/gfxinfo.json $(BUILD)/adlibpcm.bin $(BUILD)/musicpcm.bin tools/mkpak/mkpak.py $(wildcard $(DATA)/*) $(wildcard $(FLOORCEIL))
	$(MKPAK) --endian big -o $@

## pak-host: little-endian pack for x86 host builds (--pak option)
pak-host: $(BUILD)/assets-le.pak
$(BUILD)/assets-le.pak: $(BUILD)/gfxinfo.json $(BUILD)/adlibpcm.bin $(BUILD)/musicpcm.bin tools/mkpak/mkpak.py $(wildcard $(DATA)/*) $(wildcard $(FLOORCEIL))
	$(MKPAK) --endian little -o $@

## test-pak: demos from packs only (no data files): x86 and big-endian m68k
test-pak: host-headless host-be $(BUILD)/assets-le.pak $(BUILD)/assets-be.pak
	@mkdir -p $(BUILD)/empty
	GAMEARGS="--pak $(abspath $(BUILD)/assets-le.pak)" \
	    tests/demo-check.sh $(BUILD)/wolf3d-headless $(BUILD)/empty
	RUNNER="$(QEMU_M68K)" GAMEARGS="--pak $(abspath $(BUILD)/assets-be.pak)" \
	    tests/demo-check.sh $(BUILD)/wolf3d-be $(BUILD)/empty

## jag-hello: step 01 smoke-test ROM (solid background colour)
jag-hello: $(BUILD)/hello.j64

$(BUILD)/jag/%.o: src/jag/%.S
	@mkdir -p $(dir $@)
	$(JCC) $(JCFLAGS) -c $< -o $@

$(BUILD)/jag/%.o: src/jag/%.c
	@mkdir -p $(dir $@)
	$(JCC) $(JCFLAGS) $(JAG_EXTRA) -c $< -o $@

$(BUILD)/jag/%.o: src/jag/%.s
	@mkdir -p $(dir $@)
	$(RMAC) -fe $(RMAC_EXTRA) $< -o $@ >/dev/null

$(BUILD)/hello.elf: $(BUILD)/jag/crt0.o $(BUILD)/jag/hello/hello.o \
                    $(BUILD)/jag/hello/hello_gpu.o src/jag/rom.ld
	$(JCC) $(JCFLAGS) $(JLDFLAGS) $(filter %.o,$^) $(JLIBS) -o $@

# the asset pack, embedded with .incbin (src/jag/pak.S)
$(BUILD)/jag/pak.o: src/jag/pak.S $(BUILD)/assets-be.pak
	@mkdir -p $(dir $@)
	$(JCC) $(JCFLAGS) -DPAKFILE='"$(abspath $(BUILD)/assets-be.pak)"' -c $< -o $@

## jag-boot: step 06 bootstrap test (tic/VBL counters, newlib, GPU round trip)
## jag-crashtest: same, triggers an address error after 3 s (crash screen)
JAG_SYS_OBJS := $(BUILD)/jag/crt0.o $(BUILD)/jag/vectors.o $(BUILD)/jag/jag_sys.o \
                $(BUILD)/jag/jag_con.o $(BUILD)/jag/jag_font.o $(BUILD)/jag/jag_syscalls.o \
                $(BUILD)/jag/jag_input.o
JAG_LIBS := -lc -lgcc

jag-align: $(BUILD)/align.j64
$(BUILD)/align.elf: $(JAG_SYS_OBJS) $(BUILD)/jag/align/align.o src/jag/rom.ld
	$(JCC) $(JCFLAGS) $(JLDFLAGS) $(filter %.o,$^) $(JAG_LIBS) -o $@

jag-boot: $(BUILD)/boot.j64
jag-crashtest: $(BUILD)/crashtest.j64

$(BUILD)/boot.elf: $(JAG_SYS_OBJS) $(BUILD)/jag/boot/boot.o $(BUILD)/jag/boot/boot_gpu.o src/jag/rom.ld
	$(JCC) $(JCFLAGS) $(JLDFLAGS) $(filter %.o,$^) $(JAG_LIBS) -o $@

$(BUILD)/jag/boot/boot-crash.o: src/jag/boot/boot.c
	@mkdir -p $(dir $@)
	$(JCC) $(JCFLAGS) -DCRASHTEST -c $< -o $@

$(BUILD)/crashtest.elf: $(JAG_SYS_OBJS) $(BUILD)/jag/boot/boot-crash.o $(BUILD)/jag/boot/boot_gpu.o src/jag/rom.ld
	$(JCC) $(JCFLAGS) $(JLDFLAGS) $(filter %.o,$^) $(JAG_LIBS) -o $@

## jag: the game for the Jaguar -> build/wolf3d.j64 (data from $(DATA))
JAG_GAME_OBJS := $(GAME_SRCS:src/%.c=$(BUILD)/jaggame/%.o) $(BUILD)/jaggame/gen/wl_tables.o \
                 $(BUILD)/jag/plat_jag.o $(BUILD)/jag/jag_eeprom.o $(BUILD)/jag/gpu_walls.o $(BUILD)/jag/dsp_sound.o $(BUILD)/jaggame/host/plat_raycast.o \
                 $(BUILD)/jaggame/host/plat_floor.o
JAG_GAME_CFLAGS := $(JCFLAGS) $(JAG_EXTRA) $(FEATURE_CFLAGS) -DJAGUAR -DWOLF_GEN_TABLES -Isrc -Wno-missing-braces -Wno-format \
                   -Wno-sign-compare -Wno-unused-parameter -Wno-implicit-fallthrough \
                   -Wno-missing-field-initializers -Wno-unused-but-set-variable -Wno-type-limits

$(BUILD)/jaggame/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(JCC) $(JAG_GAME_CFLAGS) -MMD -c $< -o $@

$(BUILD)/jaggame/gen/wl_tables.o: $(GEN_TABLES)
	@mkdir -p $(dir $@)
	$(JCC) $(JAG_GAME_CFLAGS) -c $< -o $@

-include $(JAG_GAME_OBJS:.o=.d)

jag: $(BUILD)/wolf3d.j64

## rom: the game ROM from your own data, DATA=path/to/game/files (any case)
## -> build/wolf3d-<variant>.j64 (tools/checkdata.py checks the version)
rom:
	@variant=$$(python3 tools/checkdata.py "$(DATA)" $(BUILD)/data) || exit 1; \
	 $(MAKE) --no-print-directory DATA=$(BUILD)/data \
	     $(if $(filter 1,$(FLOORS)),FLOORCEIL=$(abspath $(FLOORCEIL))) \
	     $(if $(IMPORT_WALLS),IMPORT_WALLS="$(foreach w,$(IMPORT_WALLS),$(abspath $(firstword $(subst :, ,$(w)))):$(lastword $(subst :, ,$(w))))") \
	     $(BUILD)/wolf3d.j64 && \
	 cp $(BUILD)/wolf3d.j64 $(BUILD)/wolf3d-$$variant.j64 && \
	 echo "ROM: $(BUILD)/wolf3d-$$variant.j64 (contains your game data: do not share it)"

## jag-profile: frame-time breakdown drawn in the 3D view (build/profile)
jag-profile:
	$(MAKE) BUILD=build/profile JAG_EXTRA=-DWOLF_PROFILE build/profile/wolf3d.j64

## jag-demotest: plays the built-in demos and compares every frame's game
## state with tests/demo-hashes-wl1.txt on the Jaguar (build/demotest)
jag-demotest:
	$(MAKE) BUILD=build/demotest JAG_EXTRA=-DJAG_DEMOTEST \
	    JAG_EXTRA_OBJS=build/demotest/jaggame/gen/demoref.o build/demotest/wolf3d.j64

$(BUILD)/gen/demoref.c: tests/demo-hashes-wl1.txt
	@mkdir -p $(dir $@)
	awk 'BEGIN { n = 0; print "#include <stdint.h>"; print "const uint32_t demoref[] = {" } \
	     /^demo/ { d = $$2; start[d] = n } /^[0-9]/ { printf "0x%s,\n", $$2; view[n] = $$3; n++ } \
	     /^end/ { frames[$$2] = $$4 } \
	     END { print "};"; print "const uint32_t demoref_view[] = {"; \
	           for (i = 0; i < n; i++) printf "0x%s,\n", view[i]; print "};"; printf "const uint32_t demoref_start[4] = { %d, %d, %d, %d };\n", start[0], start[1], start[2], start[3]; \
	           printf "const uint32_t demoref_frames[4] = { %d, %d, %d, %d };\n", frames[0], frames[1], frames[2], frames[3] }' $< > $@
$(BUILD)/jaggame/gen/demoref.o: $(BUILD)/gen/demoref.c
	@mkdir -p $(dir $@)
	$(JCC) $(JAG_GAME_CFLAGS) -c $< -o $@

## jag-raycheck: runs the GPU raycast and the C reference every frame and
## stops with the first difference (build/rccheck)
jag-raycheck:
	$(MAKE) BUILD=build/rccheck JAG_EXTRA=-DJAG_RAYCAST_CHECK build/rccheck/wolf3d.j64

## jag-raytest: compares the GPU raycast with AsmRefresh around simulated
## moving pushwalls, result on screen (build/raytest)
jag-raytest:
	$(MAKE) BUILD=build/raytest JAG_EXTRA="-DJAG_RAYTEST -DJAG_FASTSTART" build/raytest/wolf3d.j64

## jag-fast: the game without intro/title screens, straight into the demos
## (for slow, accurate emulators such as JagMCP) -> build/fast
jag-fast:
	$(MAKE) BUILD=build/fast JAG_EXTRA=-DJAG_FASTSTART build/fast/wolf3d.j64

## jag-eetest: writes, reads back and restores the cartridge EEPROM, result
## on screen (build/eetest)
jag-eetest:
	$(MAKE) BUILD=build/eetest JAG_EXTRA="-DJAG_EETEST -DJAG_FASTSTART" build/eetest/wolf3d.j64

## jag-memtest: loads every map and shows free RAM (BUILD dir build/memtest)
jag-memtest:
	$(MAKE) BUILD=build/memtest JAG_EXTRA=-DMEMTEST build/memtest/wolf3d.j64
$(BUILD)/wolf3d.elf: $(JAG_SYS_OBJS) $(JAG_GAME_OBJS) $(JAG_EXTRA_OBJS) $(BUILD)/jag/pak.o src/jag/rom.ld
	$(JCC) $(JCFLAGS) $(JLDFLAGS) $(filter %.o,$^) -lc -lm -lgcc -o $@
	@$(JCROSS)size $@

## romtest: ROM with the asset pack; green screen = pack found and valid
romtest: $(BUILD)/romtest.j64
$(BUILD)/romtest.elf: $(BUILD)/jag/crt0.o $(BUILD)/jag/romtest/romtest.o \
                      $(BUILD)/jag/pak.o src/jag/rom.ld
	$(JCC) $(JCFLAGS) $(JLDFLAGS) $(filter %.o,$^) $(JLIBS) -o $@

# ROM image: binary from $800000, padded with $FF to 1, 2, 4 or 6 MB
$(BUILD)/%.j64: $(BUILD)/%.elf
	$(JOBJCOPY) -O binary --gap-fill 0xff $< $@
	@size=$$(stat -c %s $@); \
	 for mb in 1 2 4 6; do pad=$$((mb * 1048576)); [ $$size -le $$pad ] && break; done; \
	 [ $$size -le $$pad ] || { echo "$@: $$size bytes is larger than 6 MB"; exit 1; }; \
	 head -c $$((pad - size)) /dev/zero | tr '\0' '\377' >> $@; \
	 echo "$@: $$size bytes, padded to $$((pad / 1048576)) MB"

clean:
	rm -rf $(BUILD)
