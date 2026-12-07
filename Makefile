# SPDX-License-Identifier: MIT
# Shuttle: a five-track groovebox for the Sonicware ELZ_1, on Hako (hako/, a submodule).
#
#   make             the app and every module: work/app/APP.BIN, work/modules/NAME.MOD
#   make check       nothing built calls outside itself (`hako check`)
#   make test        the host tests (tests/host/run.sh): the last line must say ALL PASS
#   make install     the app and the modules onto the unit's disk, into SHUTTLE/ (over USB MIDI)
#   make run         the app from RAM (nothing written)
#   make clean
#
# The compiler is Hako's: hako/toolchain/build-gcc-tic6x.sh builds it into hako/third_party/tic6x;
# HAKO_GCC names another prefix. Builds use -j4 at most on a shared machine.

HAKO_GCC ?= hako/third_party/tic6x
GCC6X   := $(HAKO_GCC)/bin/tic6x-elf-gcc
AR6X    := $(HAKO_GCC)/bin/tic6x-elf-ar
HAKO    := python3 -I hako/tools/bin/hako
PY      := python3 -I
.SECONDEXPANSION:

ifeq ($(wildcard hako/sdk/app.h),)
$(error hako/ is empty: git submodule update --init)
endif
# Only a compiler with Hako's gcc-c6x-dp2-cost.patch in it: GCC 15 without it builds a Shuttle
# whose clock runs at audio rate, without a warning.
ifneq ($(wildcard $(GCC6X)),)
ifeq ($(shell $(GCC6X) --version | grep -q ': dp2' || grep -qs gcc-c6x-dp2-cost $(HAKO_GCC)/HAKO_PATCHES $(HAKO_GCC)/ELZ_PATCHES && echo ok),)
$(error $(GCC6X) lacks hako/toolchain/gcc-c6x-dp2-cost.patch: rebuild it with hako/toolchain/build-gcc-tic6x.sh)
endif
endif

.PHONY: all app modules check test install run clean font deskrack modcheck catalogue unit-test web release site-files release-inputs hako-disk site FORCE
all: app modules

# The app (app/): one program, linked where Hako's apps run. No -ffast-math: its NaN guard needs
# NaNs to be NaNs. Which build runs: `hako hello` prints it.
APP_BUILD := $(shell git describe --always --dirty 2>/dev/null || echo unknown)@$(shell date +%m-%d.%H:%M)
EXT_INC := -Ihako/sdk/usbhost -Ihako/sdk/ext/tinyusb/src -Ihako/sdk/ext/fatfs
CFLAGS6X := -march=c674x -O2 -std=gnu99 -Ihako/sdk -Imsdk $(EXT_INC) -ffunction-sections -fdata-sections \
            -DAPP_BUILD='"$(APP_BUILD)"'
LDFLAGS6X := -nostartfiles -T hako/sdk/gcc/app.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
             -Wl,--defsym=APP_ORIGIN=0xC1800000 -Wl,--defsym=APP_LENGTH=0x02700000
SDK_H := $(wildcard hako/sdk/*.h hako/sdk/gcc/* msdk/*.h)

USBHOST_SRC := $(addprefix hako/sdk/ext/tinyusb/src/,tusb.c common/tusb_fifo.c host/usbh.c host/hub.c \
               class/msc/msc_host.c class/midi/midi_host.c portable/mentor/musb/hcd_musb.c)
FATFS_SRC := hako/sdk/ext/fatfs/ff.c hako/sdk/ext/fatfs/ffunicode.c
work/lib/usbhost.a: $(USBHOST_SRC) $(wildcard hako/sdk/usbhost/*.h) hako/sdk/cc.h
work/lib/fatfs.a: $(FATFS_SRC) $(wildcard hako/sdk/ext/fatfs/*.h)
work/lib/%.a:
	@rm -rf work/lib/$* && mkdir -p work/lib/$*
	@for f in $(filter %.c,$^); do $(GCC6X) $(CFLAGS6X) -w -c $$f -o work/lib/$*/$$(echo $$f | tr / _ | sed 's/\.c$$/.o/') || exit 1; done
	$(AR6X) rcs $@ work/lib/$*/*.o

app: work/app/APP.BIN
work/app/APP.BIN: $(wildcard app/*.c app/*.h) $(SDK_H) work/lib/usbhost.a work/lib/fatfs.a hako/tools/hako/appfile.py
	@[ -x $(GCC6X) ] || { echo "no compiler at $(GCC6X): hako/toolchain/build-gcc-tic6x.sh"; exit 1; }
	@mkdir -p $(@D)
	$(GCC6X) $(CFLAGS6X) -Iapp -Wall -Wno-unused-function $(LDFLAGS6X) -o $(@D)/app.out -Wl,-Map=$(@D)/app.map \
	    hako/sdk/gcc/crt0.S hako/sdk/gcc/start.c $(wildcard app/*.c) work/lib/usbhost.a work/lib/fatfs.a -lm
	$(HAKO) pack $(@D)/app.out $@

# The modules (msdk/module.h, docs/MODULES.md): modules/NAME/*.c and *.cpp, each linked at three
# bases for tools/mkmod.py to find and check the relocations: work/modules/NAME.MOD
MODULES := $(notdir $(patsubst %/,%,$(wildcard modules/*/)))
MOD_BASES := 0x10000000 0x2A350000 0x3C470000
# A module with sources in subdirectories (vendored code) lists them: MOD_SRC_<name>, and its
# extra flags GMOD_FLAGS_<name>
MOD_SRC_macro := $(shell find modules/macro/mi -name '*.cc' 2>/dev/null)
# macro's models as poly engines (modules/macro/poly.h): each its own model's code, the tables
# it reads (the rest dropped: --gc-sections) and stmlib's
POLY_SRC := modules/macro/mi/plaits/resources.cc modules/macro/mi/stmlib/dsp/units.cc \
    modules/macro/mi/stmlib/utils/random.cc modules/macro/poly.h $(wildcard modules/macro/mi/plaits/dsp/*.h)
MOD_SRC_pd := $(POLY_SRC)
MOD_SRC_fold := $(POLY_SRC)
MOD_SRC_terrain := $(POLY_SRC)
MOD_SRC_chiptune := $(POLY_SRC) modules/macro/mi/plaits/dsp/chords/chord_bank.cc
MOD_SRC_mallet := $(POLY_SRC)
MOD_SRC_pluck := $(POLY_SRC) modules/macro/mi/plaits/dsp/physical_modelling/string_voice.cc \
    modules/macro/mi/plaits/dsp/physical_modelling/string.cc
MOD_SRC_speech := $(POLY_SRC) modules/macro/mi/plaits/dsp/engine/speech_engine.cc \
    $(wildcard modules/macro/mi/plaits/dsp/speech/*.cc)
MOD_SRC_drums := modules/macro/mi/stmlib/dsp/units.cc modules/macro/mi/stmlib/utils/random.cc   # macro's copy
MOD_SRC_modal :=                        # bank.h does the vendored resonator's work; luts.cpp its tables

# -fno-finite-math-only: fast maths, but a module's own isnan() / isfinite() still works
GMOD_CFLAGS := -march=c674x -O2 -ffast-math -fno-finite-math-only -msdata=none -fno-exceptions -fno-rtti \
               -Ihako/sdk -Imsdk -isystem hako/sdk/gcc
# -O3: 45.5 % of a block down to 42.1 on the unit, for 85 KB more on the disk (reverb: no gain)
GMOD_FLAGS_macro := -Imodules/macro/mi -DTEST -w -O3 -funroll-loops
POLY_FLAGS := -Imodules/macro/mi -Imodules/macro -DTEST -w -O3 -funroll-loops -ffunction-sections -fdata-sections
GMOD_FLAGS_pd := $(POLY_FLAGS)
GMOD_LD_pd := -Wl,--gc-sections
GMOD_OPT_pd := -fno-unroll-loops        # 2026-11-05: 157 -> 145 at four notes
GMOD_FLAGS_fold := $(POLY_FLAGS)
GMOD_LD_fold := -Wl,--gc-sections
GMOD_FLAGS_terrain := $(POLY_FLAGS)
GMOD_LD_terrain := -Wl,--gc-sections
GMOD_FLAGS_chiptune := $(POLY_FLAGS)
GMOD_LD_chiptune := -Wl,--gc-sections
GMOD_FLAGS_speech := $(POLY_FLAGS)
GMOD_LD_speech := -Wl,--gc-sections
GMOD_FLAGS_mallet := $(POLY_FLAGS)
GMOD_LD_mallet := -Wl,--gc-sections
GMOD_FLAGS_pluck := $(POLY_FLAGS)
GMOD_LD_pluck := -Wl,--gc-sections
GMOD_FLAGS_reverb := -Imodules/reverb/mi -DTEST -w
GMOD_FLAGS_drums := -Imodules/macro/mi -DTEST -w
GMOD_FLAGS_gm := -Imodules/gm -w
GMOD_FLAGS_modal := -Imodules/modal -Imodules/modal/mi -Imodules/macro/mi -DTEST -w
# Per module, from the sweep on the unit (elz_1's tools/sweep.py, not brought over): the fastest measured
GMOD_OPT_polysaw := -O3
GMOD_OPT_fm2 := -O3
GMOD_OPT_fm := -O3
GMOD_OPT_drive := -O3
GMOD_OPT_tape := -O3
GMOD_OPT_wavetable := -O3 -funroll-loops
GMOD_OPT_acid := -O3 -funroll-loops
GMOD_OPT_modal := -O3 -funroll-loops
GMOD_OPT_blow := -O3
GMOD_OPT_resonator := -O3 -funroll-loops
GMOD_OPT_chorus := -O3 -funroll-loops
GMOD_OPT_grains := -O3 -funroll-loops
GMOD_OPT_drums := -O3 -funroll-loops -fno-tree-vectorize
GMOD_OPT_drone := -O2 -funroll-loops
# hako/toolchain/gcc-c6x-sched.patch, where the compiler has it: -msms pipelines loops (surf
# -59 %, wind -16 % on top of the patch's default real latencies). acid and chorus run 5 and 4 %
# slower with those latencies, so not for them (pluck is 1 % slower either way). Measured on the
# unit 2026-11-30, output bit-identical.
ifneq ($(shell $(GCC6X) -msms -E -x c /dev/null 2>/dev/null && echo y),)
GMOD_CFLAGS += -msms
GMOD_OPT_acid += -mno-pre-latency
GMOD_OPT_chorus += -mno-pre-latency
# Register moves in pipelined loops (stock GCC's flag, off by default: without it a value used
# late in an iteration holds the next one back): surf -17 %, organism -13 %, wind -8 %,
# resonator -7 %, modal -5 %. Not for weather (+5 %) and rain (+1 %) with this toolchain; with the
# latch patch (work/gcc, next) they gain 1 and 5 %, and drone (+4 %) and fm2 (+2 %) lose.
# Unit, 2026-11-30, bit-identical.
GMOD_CFLAGS += -fmodulo-sched-allow-regmoves
GMOD_OPT_weather += -fno-modulo-sched-allow-regmoves
GMOD_OPT_rain += -fno-modulo-sched-allow-regmoves
endif
# hako/toolchain/gcc-sms.patch, where the compiler has it: the swing modulo scheduler empties a
# loop latch of register copies (a filter's rotated state), so the loop pipelines: fire -17 %,
# organism -14 %, fm -4 %, rain and weather -2 %, on by default. sms-mem-distance (off by default)
# works out which iterations' loads and stores of one array can meet: fire -21 % in all, but most
# others a little slower, so fire only. Unit, 2026-11-30, bit-identical.
ifneq ($(shell $(GCC6X) --param sms-mem-distance=1 -E -x c /dev/null 2>/dev/null && echo y),)
GMOD_OPT_fire += --param sms-mem-distance=1
endif
# a sweep (elz_1's tools/sweep.py) builds them elsewhere with flags of its own, last so they win
GMOD ?= work/modules
GMOD_EXTRA ?=
# A module built from another's sources by #include (weather's el_*.c) names them in MOD_DEP_<name>
MOD_DEP_weather := modules/wind/wind.c modules/rain/rain.c modules/surf/surf.c modules/fire/fire.c
MSDK := msdk/module.h msdk/modtime.h msdk/weather.h msdk/module.ld msdk/module_gcc.c tools/mkmod.py
$(GMOD)/%.MOD: Makefile $$(wildcard modules/%/*.c) $$(wildcard modules/%/*.cpp) $$(wildcard modules/%/*.h) $$(MOD_SRC_$$*) $$(MOD_DEP_$$*) $(MSDK)
	@[ -x $(GCC6X) ] || { echo "no compiler at $(GCC6X): hako/toolchain/build-gcc-tic6x.sh"; exit 1; }
	@rm -rf $(GMOD)/$* && mkdir -p $(GMOD)/$*
	@for f in $(filter %.c %.cpp %.cc,$(wildcard modules/$*/*.c) $(wildcard modules/$*/*.cpp) $(MOD_SRC_$*) msdk/module_gcc.c); do o=$(GMOD)/$*/$$(echo $$f | tr / _).o; \
	    case $$f in *.c) s="-std=gnu11";; *) s="-std=gnu++17";; esac; \
	    $(GCC6X) $(GMOD_CFLAGS) $$s $(GMOD_FLAGS_$*) $(GMOD_OPT_$*) $(GMOD_EXTRA) -MMD -MP -MT $@ -MF $$o.d -c $$f -o $$o || exit 1; done
	@for b in $(MOD_BASES); do $(GCC6X) -march=c674x -nostartfiles -static -Wl,--no-warn-rwx-segments \
	    -Wl,-T,msdk/module.ld -Wl,--defsym=MOD_BASE=$$b -Wl,-Map=$(GMOD)/$*/$$b.map \
	    $(GMOD_LD_$*) $(GMOD)/$*/*.o -lm -lgcc -o $(GMOD)/$*/$$b.out || exit 1; done
	$(PY) tools/mkmod.py $(MOD_BASES:%=$(GMOD)/$*/%.out) $@
modules: $(MODULES:%=$(GMOD)/%.MOD)
-include $(wildcard $(GMOD)/*/*.o.d)
$(GMOD)/fm2.MOD: modules/fm/fmx.h    # fm's engine, two operators

# Our own GM font (tools/tinygm.py, under 100 KB): gm has no font of its own and plays the one in
# SHUTTLE/GM.FNT; a release ships this one, the host programs read it too. A better one: the site's
# "a better GM font" page (tools/makefont.py FONT.sf2 GM.FNT).
HOST_GM_FNT := $(CURDIR)/work/gm/tiny/GM.FNT
font: work/gm/tiny/GM.FNT
work/gm/tiny/GM.FNT: tools/tinygm.py tools/levelfont.py tools/packfont.py tools/makefont.py
	@mkdir -p $(@D)
	$(PY) tools/tinygm.py work/gm/tiny/tiny.sf2
	$(PY) tools/makefont.py work/gm/tiny/tiny.sf2 $@

# Every module on the computer (tools/deskrack.c), each descriptor renamed NAME_desc;
# work/host/deskrack writes WAV files. The module list as a file, rewritten only when it changes.
RP := )
DESK_FLAGS = $(foreach m,$(MODULES),$(m)$(RP) fl='$(GMOD_FLAGS_$(m))';;)
HOST_INC := -Ihako/sdk -Imsdk
work/host/modules.list: FORCE
	@mkdir -p $(@D); echo '$(MODULES)' | cmp -s - $@ || echo '$(MODULES)' > $@
FORCE:
MOD_SOURCES = $(foreach m,$(MODULES),$(wildcard modules/$(m)/*.c modules/$(m)/*.cpp modules/$(m)/*.h)) $(MOD_SRC_macro) $(MOD_SRC_modal) $(POLY_SRC)
deskrack: work/host/deskrack
work/host/deskrack: work/host/modules.list tools/deskrack.c tools/hostfont.h msdk/gmram.h work/gm/tiny/GM.FNT $(MOD_SOURCES) msdk/module.h msdk/modtime.h hako/sdk/clock.h app/voices.h
	@rm -rf work/host/deskrack.d && mkdir -p work/host/deskrack.d
	@for m in $(MODULES); do case $$m in $(DESK_FLAGS) *$(RP) fl=;; esac; \
	    for f in modules/$$m/*.c modules/$$m/*.cpp; do [ -f $$f ] || continue; \
	    case $$f in *.c) cc="gcc -std=gnu11";; *) cc="g++ -std=gnu++17 -fno-exceptions -fno-rtti";; esac; \
	    $$cc -O2 -w $(HOST_INC) $$fl -DDESKRACK -Dmodule_desc=$${m}_desc -c $$f -o work/host/deskrack.d/$$m-$$(basename $$f).o || exit 1; done; done
	@for f in $(MOD_SRC_macro); do g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $(HOST_INC) $(GMOD_FLAGS_macro) \
	    -c $$f -o work/host/deskrack.d/macro-$$(echo $$f | tr / _).o || exit 1; done
	@for f in $(MOD_SRC_modal); do g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $(HOST_INC) $(GMOD_FLAGS_modal) \
	    -c $$f -o work/host/deskrack.d/modal-$$(echo $$f | tr / _).o || exit 1; done
	@{ for m in $(MODULES); do echo "extern const struct mod_desc $${m}_desc;"; done; \
	   printf 'static const struct mod_desc *const mods[] = {'; for m in $(MODULES); do printf ' &%s_desc,' $$m; done; \
	   echo ' };'; echo '#define NMODS (sizeof mods / sizeof mods[0])'; } > work/host/deskrack.d/deskrack_mods.h
	gcc -O2 -Wall -Wno-unused-function $(HOST_INC) -Iapp -Iwork/host/deskrack.d -DHOST_GM_FNT='"$(HOST_GM_FNT)"' -c tools/deskrack.c -o work/host/deskrack.d/deskrack.o
	g++ -o $@ work/host/deskrack.d/*.o -lm

# Every module through the checks any module must pass (tests/host/modcheck.c)
work/host/modcheck: tests/host/modcheck.c work/host/deskrack
	gcc -O2 -Wall $(HOST_INC) -Iwork/host/deskrack.d -DHOST_GM_FNT='"$(HOST_GM_FNT)"' -c tests/host/modcheck.c -o work/host/modcheck.o
	g++ -o $@ work/host/modcheck.o $(filter-out %/deskrack.o,$(wildcard work/host/deskrack.d/*.o)) -lm
modcheck: work/host/modcheck
	work/host/modcheck

# The app itself (app/main.c, unchanged) on the computer (tools/hostrack): the modules linked in
# as for deskrack, the disk a FAT image; tests/host/shuttle_test.c drives it
HOST_FATFS := hako/sdk/ext/fatfs
HOSTRACK_INC := -Itools/hostrack $(HOST_INC) -Iapp -I$(HOST_FATFS) -Iwork/host/deskrack.d
HOSTRACK_DEPS = tests/host/shuttle_test.c $(wildcard tools/hostrack/*.h app/*.h hako/sdk/*.h msdk/*.h) app/main.c work/host/deskrack
work/host/shuttle_test: $(HOSTRACK_DEPS)
	@mkdir -p work/host/hostrack.d
	gcc -O1 -I$(HOST_FATFS) -c $(HOST_FATFS)/ff.c -o work/host/hostrack.d/ff.o
	gcc -O1 -I$(HOST_FATFS) -c $(HOST_FATFS)/ffunicode.c -o work/host/hostrack.d/ffunicode.o
	gcc -O1 -g -Wall -Wno-unused-function $(HOSTRACK_INC) -DHOSTRACK_MODS='"deskrack_mods.h"' -c tests/host/shuttle_test.c -o work/host/hostrack.d/shuttle_test.o
	g++ -o $@ work/host/hostrack.d/*.o $(filter-out %/deskrack.o,$(wildcard work/host/deskrack.d/*.o)) -lm

# The computer's renders (tools/hostrack): song_render plays a song file's scenes or an arrangement
# as the unit mixes them; bounce_render a set with a bounce and without (docs/BOUNCE.md).
work/host/song_render work/host/bounce_render work/host/screen_shots: work/host/%: tools/hostrack/%.c work/host/shuttle_test
	@mkdir -p work/host/$*.d
	gcc -O1 -g -Wall -Wno-unused-function $(HOSTRACK_INC) -DHOSTRACK_MODS='"deskrack_mods.h"' -c $< -o work/host/$*.d/$*.o
	g++ -o $@ work/host/$*.d/$*.o work/host/hostrack.d/ff.o work/host/hostrack.d/ffunicode.o \
	    $(filter-out %/deskrack.o,$(wildcard work/host/deskrack.d/*.o)) -lm

# Shuttle in the browser (tools/hostrack/web.c, web/index.html): the same app and modules built by
# emcc, with a disk image of the modules and the font; the demo songs (songs/demo) put on the disk
# by the page on a first visit. Serve work/web/ (python3 -m http.server -d work/web).
work/web/shuttle.js: work/host/modules.list tools/hostrack/web.c $(HOSTRACK_DEPS) $(MOD_SOURCES)
	@rm -rf work/web/obj && mkdir -p work/web/obj
	@for m in $(MODULES); do case $$m in $(DESK_FLAGS) *$(RP) fl=;; esac; \
	    for f in modules/$$m/*.c modules/$$m/*.cpp; do [ -f $$f ] || continue; \
	    case $$f in *.c) cc="emcc -std=gnu11";; *) cc="em++ -std=gnu++17 -fno-exceptions -fno-rtti";; esac; \
	    $$cc -O2 -w $(HOST_INC) $$fl -DDESKRACK -Dmodule_desc=$${m}_desc -c $$f -o work/web/obj/$$m-$$(basename $$f).o || exit 1; done; done
	@for f in $(MOD_SRC_macro); do em++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $(HOST_INC) $(GMOD_FLAGS_macro) \
	    -c $$f -o work/web/obj/macro-$$(echo $$f | tr / _).o || exit 1; done
	@for f in $(MOD_SRC_modal); do em++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $(HOST_INC) $(GMOD_FLAGS_modal) \
	    -c $$f -o work/web/obj/modal-$$(echo $$f | tr / _).o || exit 1; done
	emcc -O2 -I$(HOST_FATFS) -c $(HOST_FATFS)/ff.c -o work/web/obj/ff.o
	emcc -O2 -I$(HOST_FATFS) -c $(HOST_FATFS)/ffunicode.c -o work/web/obj/ffunicode.o
	emcc -O2 -Wall -Wno-unused-function $(HOSTRACK_INC) -DHOSTRACK_MODS='"deskrack_mods.h"' -c tools/hostrack/web.c -o work/web/obj/web.o
	em++ -O2 -o $@ work/web/obj/*.o -sMODULARIZE -sEXPORT_NAME=Shuttle -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=64MB \
	    -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU16,HEAPF32,UTF8ToString,stringToUTF8,lengthBytesUTF8
work/web/disk.img: $(MODULES:%=$(GMOD)/%.MOD) work/gm/tiny/GM.FNT
	@mkdir -p work/web
	rm -f $@ && dd if=/dev/zero of=$@ bs=512 count=16321 status=none
	/usr/sbin/mkfs.fat -F 16 -s 2 -S 512 -r 512 -n ELZ_1 $@ >/dev/null
	MTOOLS_SKIP_CHECK=1 mmd -i $@ ::SHUTTLE ::SHUTTLE/MODULES ::SHUTTLE/DATA ::SHUTTLE/DATA/PATCH
	MTOOLS_SKIP_CHECK=1 mcopy -i $@ $(GMOD)/*.MOD ::SHUTTLE/MODULES/
	MTOOLS_SKIP_CHECK=1 mcopy -i $@ work/gm/tiny/GM.FNT ::SHUTTLE/
# the demo songs in web_files()'s form; SHUTTLE.CFG (what Shuttle loads at start) is the first demo
# with its id line
DEMOS := $(sort $(wildcard songs/demo/*.CFG))
work/web/demo.txt: $(DEMOS)
	@mkdir -p $(@D)
	@{ for f in $(DEMOS); do echo "== 1:/SHUTTLE/DATA/PATCH/$$(basename $$f)"; cat $$f; done; \
	   f=$(firstword $(DEMOS)); echo "== 1:/SHUTTLE/DATA/SHUTTLE.CFG"; \
	   sed "2a I $$(basename $$f .CFG)" $$f; } > $@
web: work/web/shuttle.js work/web/disk.img work/web/demo.txt
	cp tools/hostrack/web/index.html work/web/

# Nothing calls outside itself: the app, and each module's first link
check: app modules
	$(HAKO) check work/app/app.out $(MODULES:%=$(GMOD)/%/0x10000000.out)

test:
	tests/host/run.sh

# On the unit, over USB MIDI with the launcher's menu showing (Hako's `hako run` and `install`):
# run from RAM writes nothing; install writes SHUTTLE/SHUTTLE.APP (LZ4, as the launcher reads it),
# each module as SHUTTLE/MODULES/NAME.MOD and our GM font as SHUTTLE/GM.FNT, leaving the songs alone.
work/app/SHUTTLE.APP: work/app/APP.BIN
	$(HAKO) pack --lz4 work/app/app.out $@
run: work/app/APP.BIN
	$(HAKO) run work/app/APP.BIN
# GM_FNT: the font install writes, ours unless set. local.mk (not tracked) can set it for one
# checkout, so a recorded font (docs/GMFONT.md: GPL, never shipped) stays on that owner's unit;
# GM_FNT=none leaves the unit's font as it is.
-include local.mk
GM_FNT ?= work/gm/tiny/GM.FNT
# The modules install writes: all but the shelved (tools/shelved.py reads app/modfiles.h), which
# the picker never offers on the unit; one is still installed by hand, `hako install
# work/modules/NAME.MOD --as SHUTTLE/MODULES/NAME.MOD` (the owner, 2026-12-07: the disk was full).
ON_UNIT := $(filter-out $(shell python3 -I tools/shelved.py),$(MODULES))
install: work/app/SHUTTLE.APP modules $(filter-out none,$(GM_FNT))
	@for m in $(ON_UNIT); do n=$$(echo $$m | tr a-z A-Z); \
	    $(HAKO) install $(GMOD)/$$m.MOD --as SHUTTLE/MODULES/$$n.MOD || exit 1; done
	$(if $(filter-out none,$(GM_FNT)),$(HAKO) install $(GM_FNT) --as SHUTTLE/GM.FNT,@echo "GM.FNT: the unit's left as it is")
	$(HAKO) install work/app/SHUTTLE.APP

# A release (tools/release.py): work/release/shuttle-VERSION.zip for copying by hand, and
# work/site/run/ (catalogue.json and the files it names) for Hako's Apps page, published with the
# site. The room it takes is measured beside Hako's own files, so Hako's disk is built too.
VERSION ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo dev)
hako-disk:
	$(MAKE) -C hako -j4 disk > /dev/null
release-inputs: work/app/SHUTTLE.APP modules work/gm/tiny/GM.FNT hako-disk
release site-files: release-inputs
	python3 -I tools/release.py --version $(VERSION)

# The site (website/, Docusaurus): its pages from the repository's documents (tools/sitedocs.py),
# then built to website/build; Node 20 or later. CI publishes it with work/web at /try and
# work/site/run at /run (.github/workflows/deploy.yml).
site:
	python3 -I tools/sitedocs.py
	cd website && { [ -d node_modules ] || npm ci --no-audit --no-fund; } && npm run build

# docs/CATALOGUE.md, every module's text and parameters, from the modules themselves
catalogue: work/host/deskrack
	work/host/deskrack -C > docs/CATALOGUE.md

# The unit suite (tests/unit/SUITE) with Shuttle running on the unit: the last line ALL PASS
unit-test:
	$(HAKO) test $(addprefix tests/unit/,$(shell grep -v '^\#' tests/unit/SUITE))
	python3 tests/unit/perf_check.py

clean:
	rm -rf work/app work/lib work/modules work/host work/web work/release work/site
