#!/bin/sh
# SPDX-License-Identifier: MIT
# Shuttle's host tests: the modules relocated and unpacked as the unit does it, each module's DSP,
# the app on the computer (tools/hostrack) booted from a FAT image, every module through modcheck,
# the screen, the songs. Hako's own tests (hako/tests/host) prove the SDK: USB, the flash, FAT.
#   tests/host/run.sh
#
# It proves the sources as they are now, or says it didn't: it builds what it tests through make,
# a failure stops it, and a missing piece is a failure. The last line is the verdict; trust nothing
# else. Without a toolchain, name what to leave out, and the verdict says so:
#   HOST_TEST_SKIP="web webkeys" tests/host/run.sh    (shuttle: GCC for C6x; web: emcc; webkeys: Chrome; gm: numpy, flac)
set -eu
PATH=$PATH:/usr/sbin:/sbin                  # sfdisk, mkfs.fat, fsck.fat (cron has no sbin)
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
SDK="-I$root/hako/sdk -I$root/msdk"           # Hako's SDK and the module SDK
expect=73                                   # PASS lines of a full run: never lower it to get a pass

skipping() { case " ${HOST_TEST_SKIP:-} " in *" $1 "*) return 0;; esac; return 1; }

if [ -z "${RUN_SH_INNER:-}" ]; then
    mkdir -p "$root/work/tmp"
    TMPDIR=${TMPDIR:-$root/work/tmp}; export TMPDIR
    top=$TMPDIR/shuttle_run.$$
    mkdir -p "$top"
    trap 'rm -rf "$top"' EXIT
    targets=
    skipping shuttle || targets="$targets app modules work/host/shuttle_test work/host/modcheck work/host/song_render work/host/bounce_render"
    skipping web || targets="$targets web"
    skipping release || targets="$targets release-inputs"
    if ! make -C "$root" -j4 $targets > "$top/make.log" 2>&1; then
        grep -E 'error|\*\*\*' "$top/make.log" | tail -20
        echo "FAILED: the build did not finish, so nothing was tested (make$targets)"
        exit 1
    fi
    { r=0; RUN_SH_INNER=1 sh "$0" "$@" || r=$?; echo "$r" > "$top/rc"; } 2>&1 | tee "$top/log"
    rc=$(cat "$top/rc")
    pass=$(grep -c '^PASS' "$top/log" || true)
    fail=$(grep -c '^FAIL' "$top/log" || true)
    skip=$(grep -c '^SKIP' "$top/log" || true)
    if [ "$rc" != 0 ] || [ "$fail" != 0 ]; then
        echo "FAILED: $pass passed, then a failure (exit $rc)"
        exit 1
    fi
    if [ "$skip" != 0 ]; then
        echo "NOT A FULL RUN: $pass passed, $skip left out:" $(grep '^SKIP' "$top/log" | cut -d' ' -f2)
        exit 0
    fi
    if [ "$pass" -lt "$expect" ]; then
        echo "FAILED: only $pass tests ran, $expect expected"
        exit 1
    fi
    echo "ALL PASS: $pass tests, built from these sources"
    exit 0
fi

out=$TMPDIR/shuttle_test.$$
mkdir -p "$out"
trap 'rm -rf "$out"' EXIT
# A test's last n lines, and its exit code too (a plain `| tail` would hide that).
last() {
    n=$1; shift
    "$@" > "$out/last.txt" || { cat "$out/last.txt"; exit 1; }
    tail -n "$n" "$out/last.txt"
}
# Something a test needs is not there: a failure, unless left out by name.
missing() {
    if skipping "$1"; then echo "SKIP: $1 ($2)"; else echo "FAIL: $1 is not built ($2)"; exit 1; fi
}

# modules: msdk/modload.h relocates each to the third link's base, and the result must be the
# image the linker made there (make gmods: what the disk holds; TI's builds went 2026-11-28)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/mod_test" "$here/mod_test.c"
for set in modules:shuttle:modules; do
    d=${set%%:*}; key=${set#*:}; key=${key%%:*}; target=${set##*:}
    mods=$(ls "$here"/../../work/$d/*.MOD 2>/dev/null || true)
    if [ -n "$mods" ] && ! skipping $key; then
        for m in $mods; do
            name=$(basename "$m" .MOD)
            "$out/mod_test" "$m" 0x3C470000 "$out/$name.img"
            python3 -c "import sys;sys.path.insert(0,sys.argv[1]);import mkmod;_,i=mkmod.image(sys.argv[2]);open(sys.argv[3],'wb').write(i)" \
                "$here/../../tools" "$here/../../work/$d/$name/0x3C470000.out" "$out/$name.want"
            cmp "$out/$name.img" "$out/$name.want" || { echo "FAIL: module $name ($d) relocated"; exit 1; }
        done
        echo "PASS: modules ($d) relocated by modload.h equal their links:" $(for m in $mods; do basename "$m"; done)
    else
        missing $key "make $target"
    fi
done

# the modules as kept on the disk (LZ4, format 2: hako/tools/hako/lz4.py, hako/sdk/lz4.h, msdk/modpack.h): each
# unpacks to its CRC, cut short or damaged is refused, never written past its room; the apps too
gmods=$(ls "$here"/../../work/modules/*.MOD 2>/dev/null || true)
if [ -n "$gmods" ] && ! skipping shuttle; then
    gcc -O1 -Wall -Wno-unused-function -Wno-unused-variable $SDK -o "$out/lz4_test" "$here/lz4_test.c"
    gapps=""                                    # and the app as the disk keeps it (hako pack --lz4)
    if [ -f "$root/work/app/app.out" ]; then
        python3 -I "$root/hako/tools/bin/hako" pack --lz4 "$root/work/app/app.out" "$out/SHUTTLE.APP" > /dev/null && gapps="$out/SHUTTLE.APP"
    fi
    last 1 "$out/lz4_test" $gmods $gapps
else
    missing shuttle "make gmods"
fi

# the modules' DSP on the host
m="$here/../../modules"
for x in polysaw delay arp; do
    gcc -O2 -Wall -c $SDK -Dmodule_desc=${x}_desc -o "$out/$x.o" "$m/$x/$x.c"
done
g++ -O2 -Wall -fno-exceptions -fno-rtti -c $SDK -Dmodule_desc=fm2_desc -o "$out/fm2.o" "$m/fm2/fm2.cpp"
g++ -O2 -Wall $SDK -x c -o "$out/modules_test.o" -c "$here/modules_test.c"
g++ -o "$out/modules_test" "$out/modules_test.o" "$out/polysaw.o" "$out/delay.o" "$out/arp.o" "$out/fm2.o" -lm
"$out/modules_test"

# the effects chorus, drive, tape, grains, filter
for x in chorus drive tape grains filter; do
    gcc -O2 -Wall -c $SDK -Dmodule_desc=${x}_desc -o "$out/$x.o" "$m/$x/$x.c"
done
gcc -O2 -Wall $SDK -o "$out/fx_test" "$here/fx_test.c" "$out/chorus.o" "$out/drive.o" "$out/tape.o" \
    "$out/grains.o" "$out/filter.o" -lm
"$out/fx_test"

# the drum kit (modules/drums, on macro's vendored drums)
g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $SDK -I"$m/macro/mi" -DTEST -Dmodule_desc=drums_desc \
    -o "$out/drums_test" "$here/drums_test.cpp" "$m/drums/drums.cpp" "$m/drums/sine_lut.cpp" \
    "$m/macro/mi/stmlib/dsp/units.cc" "$m/macro/mi/stmlib/utils/random.cc" -lm
"$out/drums_test"

# the four-operator FM engine (modules/fm)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/fm_test" "$here/fm_test.c" -lm
"$out/fm_test"

# polysaw's filter (modules/polysaw)
# the packed font's decoder against the flac tool, if the tool is there (no font in git: a
# signal made here, loud and quiet blocks, through the same packer)
if command -v flac >/dev/null && python3 -c "import numpy" 2>/dev/null; then
    python3 - "$out" <<'P'
import struct, sys
import numpy as np
o = sys.argv[1]
t = np.arange(40000)
s = (9000 * np.sin(t * 0.03) + 4000 * np.sin(t * 0.21) + 800 * np.random.default_rng(1).normal(size=len(t)))
s[12000:20000] *= 0.002
s = s.astype("<i2")
s.tofile(o + "/flac.raw")
b = s.tobytes()
d = b"RIFF" + struct.pack("<I", 0) + b"sfbk" + b"pad" + b"." + b"smpl" + struct.pack("<I", len(b)) + b + b"tail"
open(o + "/flac.sf2", "wb").write(d)
P
    python3 "$here/../../tools/packfont.py" --snr 0 "$out/flac.sf2" "$out/flac.fnt" >/dev/null
    gcc -std=gnu11 -O2 -w -o "$out/flac_test" "$here/flac_test.c"
    "$out/flac_test" "$out/flac.fnt" "$out/flac.raw"
fi
# modules/gm and our own GM font (tools/tinygm.py: made here, so every checkout has one; the
# GM.FNT a release ships, since 2026-11-19 the only font gm has): under 100 KB, every program and
# kit key heard through tsf; gm without a font (silent, "no GM.FNT"), then with it packed as it
# ships; its levels as levelfont.py wrote them. Needs numpy and flac (makefont.py packs with it).
if command -v flac >/dev/null && python3 -c "import numpy" 2>/dev/null; then
    mkdir -p "$out/tinygm"
    python3 "$here/tinygm_check.py" "$out/tinygm"
    gcc -std=gnu11 -O2 -w $SDK -I"$here/../../modules/gm" -o "$out/gm_test" "$here/gm_test.c" -lm
    "$out/gm_test" "$out/tinygm/TINY.FNT"
    python3 "$here/../../tools/levelfont.py" "$out/tinygm/tiny.sf2" "$out/tinygm/tiny-lev.sf2" > "$out/tinygm/levels.txt"
    gcc -std=gnu11 -O2 -w $SDK -I"$here/../../modules/gm" -o "$out/gm_level_test" "$here/gm_level_test.c" -lm
    "$out/gm_level_test" "$out/tinygm/tiny-lev.sf2"
else
    missing gm "numpy and flac (apt install python3-numpy flac)"
fi
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/polysaw_test" "$here/polysaw_test.c" -lm
"$out/polysaw_test"

# the acid bass engine (modules/acid)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/acid_test" "$here/acid_test.c" -lm
"$out/acid_test"

# blown pipes (modules/blow)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/blow_test" "$here/blow_test.c" -lm
"$out/blow_test"

# the wavetable engine (modules/wavetable)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/wavetable_test" "$here/wavetable_test.c" -lm
"$out/wavetable_test"

# the modal resonator (modules/modal: its vendored resonator, macro's stmlib)
g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $SDK -I"$m/modal" -I"$m/modal/mi" -I"$m/macro/mi" -DTEST \
    -Dmodule_desc=modal_desc -o "$out/modal_test" "$here/modal_test.cpp" "$m/modal/modal.cpp" "$m/modal/luts.cpp" -lm
"$out/modal_test"

# the scale quantiser (modules/scale), against chalkwalk-music's Scale.h when it is beside us
cw="$here/../../../chalkwalk-music/include"
gcc -O2 -Wall -c $SDK -Dmodule_desc=scale_desc -o "$out/scale.o" "$m/scale/scale.c"
g++ -std=c++17 -O2 -Wall $SDK $( [ -f "$cw/chalkwalk/music/Scale.h" ] && echo -DCHALKWALK_SCALE -I"$cw" ) \
    -o "$out/scale_test" "$here/scale_test.cpp" "$out/scale.o"
"$out/scale_test"

# accents and thinning by the place in the bar (modules/metric), against chalkwalk-music's
# MetricGrid.h, AccentVel.h and Density.h when it is beside us
gcc -O2 -Wall -c $SDK -Dmodule_desc=metric_desc -o "$out/metric.o" "$m/metric/metric.c"
g++ -std=c++17 -O2 -Wall $SDK $( [ -f "$cw/chalkwalk/music/Density.h" ] && echo -DCHALKWALK_METRIC -I"$cw" ) \
    -o "$out/metric_test" "$here/metric_test.cpp" "$out/metric.o"
"$out/metric_test"

# the melody generator (modules/melody), its note choice against chalkwalk-music's Melody.h and
# NoteStrength.h when it is beside us
gcc -O2 -Wall -c $SDK -Dmodule_desc=melody_desc -o "$out/melody.o" "$m/melody/melody.c"
g++ -std=c++17 -O2 -Wall $SDK $( [ -f "$cw/chalkwalk/music/Melody.h" ] && echo -DCHALKWALK_MELODY -I"$cw" ) \
    -o "$out/melody_test" "$here/melody_test.cpp" "$out/melody.o"
"$out/melody_test"

# the step sequencer (modules/seq): playing, recording, TAP, ties, slides, key mode
gcc -O1 -Wall $SDK -Dmodule_desc=seq_desc -o "$out/seq_test" "$here/seq_test.c" "$m/seq/seq.c"
"$out/seq_test"

# the piano roll's sequencer (modules/seq2): a first take sets the length, timing as played, quantize
gcc -O1 -Wall $SDK -Dmodule_desc=seq2_desc -o "$out/seq2_test" "$here/seq2_test.c" "$m/seq2/seq2.c"
"$out/seq2_test"

# the master section (app/master.h): EQ bands, compressor, soft limiter, off untouched
gcc -O1 -Wall -o "$out/master_test" "$here/master_test.c" -lm
"$out/master_test"

# the modules on the host's timeline: playing on in place, Song Position, the patch's meter
for t in seq euclid metric; do
    gcc -O1 -Wall -c $SDK -Dmodule_desc=${t}_desc -o "$out/tl_$t.o" "$m/$t/$t.c"
done
gcc -O1 -Wall $SDK -o "$out/timeline_test" "$here/timeline_test.c" "$out/tl_seq.o" "$out/tl_euclid.o" "$out/tl_metric.o"
"$out/timeline_test"

# the looping random sequencer (modules/turing)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/turing_test" "$here/turing_test.c"
"$out/turing_test"

# chords from single notes (modules/chord)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/chord_test" "$here/chord_test.c"
"$out/chord_test"

# the Euclidean arpeggiator (modules/euclid)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/euclid_test" "$here/euclid_test.c"
"$out/euclid_test"
# the notes held: latch, freeze, pass, restart (modules/hold)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/hold_test" "$here/hold_test.c"
"$out/hold_test"
# Euclidean drum lanes (modules/lanes)
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/lanes_test" "$here/lanes_test.c"
"$out/lanes_test"
# the vary MIDI FX: chance, skip, ratchets, octave, velocity, the loop's dice
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/vary_test" "$here/vary_test.c"
"$out/vary_test"
# the accent MIDI FX: velocity from the metre, the phrase, runs, repeats, chords; keep adds or replaces
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/accent_test" "$here/accent_test.c"
"$out/accent_test"
# glide and one-voice legato in the modules' own voices (wavetable, fm, fm2)
for gm in wavetable/wavetable.c fm/fm.c; do
    gcc -O1 -Wall -Wno-unused-function $SDK "-DGLIDE_MODULE=\"../../modules/$gm\"" -o "$out/glide_test" "$here/glide_test.c" -lm
    "$out/glide_test"
done
g++ -O1 -w $SDK -x c++ "-DGLIDE_MODULE=\"../../modules/fm2/fm2.cpp\"" -o "$out/glide_test" "$here/glide_test.c" -lm
"$out/glide_test"
gcc -O1 -std=gnu11 -w $SDK -o "$out/drone_test" "$here/drone_test.c" -lm
"$out/drone_test"
gcc -O1 -std=gnu11 -w $SDK -o "$out/wind_test" "$here/wind_test.c" -lm
"$out/wind_test"
for wx in rain surf fire; do                 # (not $m: the paths further down use it)
    gcc -O1 -std=gnu11 -w $SDK "-DMODC=\"../../modules/$wx/$wx.c\"" "-DNAME=\"$wx\"" -o "$out/${wx}_test" "$here/weather_test.c" -lm
    "$out/${wx}_test"
done
# weather: the four as one engine (its elements linked twice: as it runs them, and as themselves)
for wx in wind rain surf fire; do
    gcc -O1 -std=gnu11 -w $SDK -c "$here/../../modules/weather/el_$wx.c" -o "$out/el_$wx.o"
    gcc -O1 -std=gnu11 -w $SDK "-Dmodule_desc=ref_${wx}_desc" -c "$here/../../modules/$wx/$wx.c" -o "$out/ref_$wx.o"
done
gcc -O1 -std=gnu11 -w $SDK -o "$out/weathermix_test" "$here/weathermix_test.c" "$out"/el_*.o "$out"/ref_*.o -lm
"$out/weathermix_test"
gcc -O1 -std=gnu11 -w $SDK -o "$out/organism_test" "$here/organism_test.c" -lm
"$out/organism_test"
gcc -O1 -std=gnu11 -w $SDK -o "$out/resonator_test" "$here/resonator_test.c" -lm
"$out/resonator_test"

# Shuttle's screen through sdk/fb.h
gcc -O1 -Wall -Wno-unused-function -Wno-unknown-pragmas $SDK -I"$here/../../app" \
    -o "$out/screen_test" "$here/screen_test.c" -lm
last 1 "$out/screen_test"
gcc -O1 -Wall -Wno-unused-function -Wno-unknown-pragmas -DFB_DMA $SDK -I"$here/../../app" \
    -o "$out/screen_test_dma" "$here/screen_test.c" -lm
last 1 "$out/screen_test_dma"

# Shuttle itself on the computer (tools/hostrack, make work/host/shuttle_test), booted from
# a FAT image holding the GCC-built modules (make gmods)
rt="$here/../../work/host/shuttle_test"
if [ -x "$rt" ] && ls "$here/../../work/modules/"*.MOD >/dev/null 2>&1 && ! skipping shuttle; then
    dd if=/dev/zero of="$out/shuttle.img" bs=512 count=16321 status=none
    mkfs.fat -F 16 -s 2 -S 512 -r 512 -n ELZ_1 "$out/shuttle.img" >/dev/null
    MTOOLS_SKIP_CHECK=1 mmd -i "$out/shuttle.img" ::SHUTTLE ::SHUTTLE/MODULES
    MTOOLS_SKIP_CHECK=1 mcopy -i "$out/shuttle.img" "$here/../../work/modules/"*.MOD ::SHUTTLE/MODULES/
    MTOOLS_SKIP_CHECK=1 mcopy -i "$out/shuttle.img" "$here/../../work/gm/tiny/GM.FNT" ::SHUTTLE/    # as a release's disk
    last 1 "$rt" "$out/shuttle.img"
    dd if=/dev/zero of="$out/empty.img" bs=512 count=16321 status=none   # Shuttle's folder, no modules
    mkfs.fat -F 16 -s 2 -S 512 -r 512 -n ELZ_1 "$out/empty.img" >/dev/null
    MTOOLS_SKIP_CHECK=1 mmd -i "$out/empty.img" ::SHUTTLE ::SHUTTLE/MODULES
    last 1 "$rt" --empty "$out/empty.img"
    python3 -I "$here/demos.py" "$rt"       # songs/demo: load, sound, scenes; a module not there
    python3 -I "$here/renders.py" "$out/shuttle.img" || exit 1   # song_render, bounce_render
else
    missing shuttle "make work/host/shuttle_test gmods"
fi
# every module through the checks any module must pass (tests/host/modcheck.c); warnings shown
mc="$here/../../work/host/modcheck"
if [ -x "$mc" ] && ! skipping shuttle; then
    "$mc" > "$out/modcheck.log" || { grep '^FAIL' "$out/modcheck.log"; echo "FAIL: modcheck"; exit 1; }
    echo "PASS: modcheck: $(tail -1 "$out/modcheck.log") (descriptors, create, finite and bounded at the defaults, minimums and maximums, MIDI out)"
    # the saturation budget (docs/ux/PLAN.md section 3, phase 8): a count over its budget fails;
    # the two over today wait on the user's call and are held at today's value (tools/budget.py)
    python3 "$here/../../tools/budget.py" --enforce --modcheck "$mc" > "$out/budget.log" \
        || { cat "$out/budget.log"; echo "FAIL: budget"; exit 1; }
    echo "PASS: budget: $(grep -c ' ok$' "$out/budget.log") counts within, held for the user: $(sed -n 's/^budget: held at today.s count for the user.s call: //p' "$out/budget.log")"
    python3 -I "$here/../../tools/depth.py" --modcheck "$mc" > "$out/depth.log" && grep -q "^| lanes |" "$out/depth.log" \
        || { cat "$out/depth.log"; echo "FAIL: depth"; exit 1; }
    echo "PASS: depth: every parameter's address (a report, not a budget: $out/depth.log)"
    python3 -I "$here/../../tools/vocab.py" --test > "$out/vocab.log" || { cat "$out/vocab.log"; echo "FAIL: vocab"; exit 1; }
    echo "PASS: vocab: perform.py's gestures matched to the grammar's rows (a scripted journey)"
else
    missing shuttle "make work/host/modcheck"
fi
python3 -I "$here/rename.py" > "$out/rename.log" || { cat "$out/rename.log"; exit 1; }
echo "PASS: rename: no RACK path or rack_ name in the sources, none on the screen, the splash Shuttle on Hako"
python3 -I "$here/convert_test.py" > "$out/convert.log" || { cat "$out/convert.log"; exit 1; }
echo "PASS: convert: the rack's data to SHUTTLE/DATA, the source untouched, a second run the same, newer files kept"
python3 -I "$here/songs_test.py"                # tools/songs.py on a folder
python3 -I "$here/latch_to_hold_test.py"        # tools/latch_to_hold.py: a latch to hold
python3 -I "$here/overlay.py" > "$out/overlay.log" || { cat "$out/overlay.log"; exit 1; }
echo "PASS: overlay: five pieces, each control's hole and legends in one, apart on one Letter page; the sheet over two"
if ! skipping release; then                     # tools/release.py: the zip and the catalogue
    python3 -I "$here/release.py" > "$out/release.log" || { cat "$out/release.log"; exit 1; }
    echo "PASS: release: SHUTTLE/ and three files in the zip, its room measured and fitting, the catalogue file for file"
else
    echo "SKIP: release (HOST_TEST_SKIP)"
fi

if [ -f "$here/../../work/web/shuttle.js" ] && command -v node >/dev/null && ! skipping web; then
    node "$here/web_test.mjs" "$here/../../work/web"
else
    missing web "make web, node"
fi
if [ -f "$here/../../work/web/demo.txt" ] && command -v google-chrome >/dev/null && ! skipping webkeys; then
    node "$here/../../tools/hostrack/web/keys_test.mjs" "$here/../../work/web" > "$out/webkeys.log" 2>&1 \
        || { cat "$out/webkeys.log"; echo "FAIL: webkeys"; exit 1; }
    echo "PASS: webkeys: the demo walked by the computer's keys in headless Chrome (play, the set, load behind, the cut, back)"
else
    missing webkeys "make web, google-chrome (or HOST_TEST_SKIP=webkeys)"
fi

# the sample pool (app/pool.h, docs/BOUNCE.md): chunks, names, fragmentation
gcc -O1 -Wall -Wno-unused-function -I"$here/../../app" -o "$out/pool_test" "$here/pool_test.c" -lm
"$out/pool_test"

# the songs' texts in one space (app/texts.h)
gcc -O1 -Wall -Wno-unused-function -I"$here/../../app" -o "$out/texts_test" "$here/texts_test.c"
"$out/texts_test"

# the modules' memory on the unit, from the link map (tools/appmem.py: lost unseen once, 2026-11-27)
if [ -f "$here/../../work/app/app.map" ] && ! skipping shuttle; then
    python3 -I "$here/../../tools/appmem.py" > "$out/appmem.log" || { cat "$out/appmem.log"; exit 1; }
    echo "PASS: appmem: $(sed 's/^ok appmem: //' "$out/appmem.log")"
else
    missing appmem "make app"
fi

# the panel's grammar (sdk/ui.h, docs/ux/PLAN.md section 2): every row of ui_grammar[] played
gcc -O1 -Wall -Wno-unused-function $SDK -o "$out/ui_test" "$here/ui_test.c"
"$out/ui_test"

# Shuttle's voice allocation
gcc -O1 -Wall -Wno-unused-function -I"$here/../../app" -o "$out/voices_test" "$here/voices_test.c"
"$out/voices_test"

# the macro module (vendored MIT C++, modules/macro/mi) on the host: its 24 models
g++ -O2 -w -DTEST -fno-exceptions $SDK -I"$m/macro/mi" -o "$out/macro_test" \
    "$here/macro_test.cpp" "$m/macro/macro.cpp" $(find "$m/macro/mi" -name '*.cc') -lm
last 2 "$out/macro_test"

# macro's models as poly engines (modules/macro/poly.h), each against macro's model
g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $SDK -I"$m/macro/mi" -DTEST -Dmodule_desc=macro_desc \
    -c "$m/macro/macro.cpp" -o "$out/macro_desc.o"
mkdir -p "$out/plaits_mi"
for f in $(find "$m/macro/mi" -name '*.cc'); do
    g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti -c -I"$m/macro/mi" -DTEST -o "$out/plaits_mi/$(basename "$f").o" "$f"
done
for pm in pd:1 fold:9 speech:15 chiptune:7 terrain:5 mallet:20 pluck:19; do
    p=${pm%:*}
    # each levelled to -24 LUFS apart from macro (docs/LEVELS.md): 20 log10(POLY_GAIN / macro's model_gain)
    case $p in pd) t=-6.02;; fold) t=-6.02;; terrain) t=-6.09;; chiptune) t=3.84;; speech) t=2.96;; mallet) t=2.34;; pluck) t=-7.36;; *) t=0;; esac
    g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti $SDK -I"$m/macro/mi" -I"$m/macro" -DTEST \
        -Dmodule_desc=${p}_desc -DPOLY_UNDER_TEST=${p}_desc $([ $p = chiptune ] && echo -DPOLY_PITCH_ONLY) $([ $p = speech ] && echo -DPOLY_NO_GLIDE_TEST -DPOLY_NO_SUSTAIN_TEST -DPOLY_BANK_TEST) $([ $p = mallet ] && echo -DPOLY_HARMONICS_0 -DPOLY_RING_S=2 -DPOLY_NO_GLIDE_TEST) $([ $p = pluck ] && echo -DPOLY_RING_S=2) -DPOLY_TRIM_DB=$t -DPOLY_MODEL=${pm#*:} -o "$out/poly_$p" \
        "$here/poly_test.cpp" "$m/$p/$p.cpp" "$out/macro_desc.o" "$out"/plaits_mi/*.o -lm
    last 3 "$out/poly_$p"
done

# pluck's string staged (a sub-block's reads first, then the filters) against the plain loop: the same to the
# bit; and the strike's filter left out under its floor, against plaits' (floor 0): 200 dB under the sound
for v in exact:"-DPLUCK_STRIKE_FLOOR=0.0f" staged: plain:-DPLUCK_NO_STAGE; do
    g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti -I"$m/macro/mi" -I"$m/pluck" $SDK -DTEST -DPLUCK_TEST \
        ${v#*:} -o "$out/pluck_${v%%:*}" "$here/pluck_test.cpp" "$out"/plaits_mi/*.o -lm
done
"$out/pluck_exact" write "$out/pluck_exact.raw" > "$out/pluck_exact.txt" &&
"$out/pluck_staged" against "$out/pluck_exact.raw" > "$out/pluck_staged.txt" &&
"$out/pluck_plain" > "$out/pluck_plain.txt" || { echo "FAIL: pluck_test"; cat "$out"/pluck_*.txt; exit 1; }
db=$(sed -n 's/.*reference: \(-*[0-9.]*\) dB/\1/p' "$out/pluck_staged.txt")
if [ "$(head -1 "$out/pluck_staged.txt")" != "$(head -1 "$out/pluck_plain.txt")" ] ||
   ! grep -q "sub-blocks: [1-9]" "$out/pluck_staged.txt" || ! grep -q "sub-blocks: 0$" "$out/pluck_plain.txt" ||
   ! grep -q "left out: [1-9]" "$out/pluck_staged.txt" || ! awk "BEGIN { exit !($db < -200) }"; then
    echo "FAIL: pluck's staged string differs from the plain loop (or never staged), or the strike's floor is heard:"
    cat "$out/pluck_staged.txt" "$out/pluck_plain.txt"; exit 1
fi
echo "  pluck's staged string as the plain loop, to the bit; the strike's floor $db dB under the sound:$(grep -h "left out\|staged sub" "$out/pluck_staged.txt" | cut -d: -f2 | paste -sd/)"

# mallet's engine, laid out for the chip, against plaits' ModalEngine
g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti -I"$m/macro/mi" -I"$m/mallet" $SDK -DTEST -o "$out/mallet_test" \
    "$here/mallet_test.cpp" "$out"/plaits_mi/*.o -lm
last 1 "$out/mallet_test"

# the song names: the word lists and the short form (app/names.h)
gcc -O1 -Wall -Wno-unused-function -I"$here/../../app" -o "$out/names_test" "$here/names_test.c"
last 1 "$out/names_test"
gcc -O2 -Wall -Wno-unused-function -I"$here/../../app" -o "$out/cfgnum_test" "$here/cfgnum_test.c" -lm
last 1 "$out/cfgnum_test"
# the cost table: app/COSTS.CFG (tools/bench.py's) and its copy compiled in (app/cost.h)
last 1 python3 -I "$here/costs_check.py"

# the reverb module (vendored MIT C++, modules/reverb/mi)
g++ -O2 -w -DTEST -fno-exceptions $SDK -I"$m/reverb/mi" -o "$out/reverb_test" \
    "$here/reverb_test.cpp" "$m/reverb/reverb.cpp" -lm
last 1 "$out/reverb_test"

# Any other test here that is self-contained (it #includes what it tests, as weathermix_test.c
# includes weather.c): built alone and run, with nothing to add to this file (the review 4.3). A
# test that needs more (other objects, flags) is built above, by name, and so skipped here.
for f in "$here"/*_test.c "$here"/*_test.cpp; do
    [ -f "$f" ] || continue
    b=$(basename "$f"); s=${b%.*}
    # built above by name: the name as a whole word on a line that is not a comment (a bare grep
    # also matched comments and longer names, and skipped such a test silently)
    grep -v '^[[:space:]]*#' "$0" | grep -qE "(^|[^A-Za-z0-9_])$s([^A-Za-z0-9_]|$)" && continue
    case $f in
    *.c)   gcc -std=gnu11 -O2 -Wall $SDK -o "$out/$s" "$f" -lm ;;
    *)     g++ -std=gnu++17 -O2 -Wall -fno-exceptions -fno-rtti $SDK -o "$out/$s" "$f" -lm ;;
    esac
    last 1 "$out/$s"
done
