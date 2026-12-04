# SPDX-License-Identifier: MIT
"""Modules in states, a scene at a time, on the unit (docs/design/2026-12-04-modules-in-states-design.md):
three tracks switching their VOICE in one block. A new song, T1-T3: hold in SOURCE with notes,
wavetable in VOICE, KEEP + state 1; fm in VOICE, KEEP + state 2. Scene 2 is the three in state 2,
scene 1 the three in state 1. Then scene 1 and scene 2 launched now, three times each way: each
track's VOICE row names its module, no "no module room", no late block, and T1's chord never
drops (read on inputs 1-2 only: tools/listen.py; 3-4 are microphones and are never kept): no 20 ms
window under -50 dBFS. The panic at the end makes no late block (hold on three tracks).
Ends stopped, quiet."""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, r0, load, hold, playing, TOOLS, OUT
from lab_tracks import state_key, scene_key

fails = []
NOTES = {1: [0, 4, 7], 2: [12], 3: [19]}    # (T2, T3 one note each: the sound moderate)


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def now(k):
    u.scoped(lambda: (u.key(k), u.key(k))); time.sleep(1.0)


def voices(name):
    """each track's VOICE names `name`: T1-T3 focused in turn, read, T1 again"""
    got = []
    for t in (1, 2, 3):
        u.focus(t)
        got.append(row(3))
    u.focus(1)
    return all(name in r.split() for r in got), " / ".join(got)


new_song()
for t in (1, 2, 3):
    u.focus(t); load("VOICE", "wavetable")
    if t == 1:
        playing(True)
    hold(NOTES[t]); time.sleep(0.5)
    u.store(state_key(1)); time.sleep(0.4)
    load("VOICE", "fm"); time.sleep(0.6)
    u.store(state_key(2)); time.sleep(0.4)
u.focus(1)
u.store(scene_key(2)); time.sleep(0.4)      # (each track in state 2 now)
check("scene 2 stored", "scene 2 stored" in row(14), row(14))
for t in (1, 2, 3):
    u.focus(t); u.scoped(lambda: (u.key(state_key(1)), u.key(state_key(1)))); time.sleep(0.6)
u.focus(1)
u.store(scene_key(1)); time.sleep(0.4)
ok, got = voices("wavetable")
check("scene 1: wavetable on the three", ok, got)

wav = os.path.join(OUT, "scene_modules.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "18",
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1.5)
t0 = time.time()
late0 = r0()[1]
for i in range(3):
    now(scene_key(2))
    check("scene 2: no module room said", "no module room" not in row(14), row(14))
    now(scene_key(1))
span = time.time() - t0
late1 = r0()[1]
rec.wait(timeout=30)
check("no late block across the scene switches", late1 == late0, "%d -> %d" % (late0, late1))
now(scene_key(2))
ok, got = voices("fm")
check("scene 2: fm on the three", ok, got)

sys.path.insert(0, TOOLS)
import listen                                # noqa: E402
x, rate = listen.read_wav(wav)
seg = x[int(1.5 * rate):int((1.5 + span) * rate)]
w = int(0.02 * rate)
rms = [float(np.sqrt(np.mean(seg[k:k + w] ** 2))) for k in range(0, len(seg) - w, w)]
low = 20 * np.log10(max(min(rms) if rms else 0.0, 1e-9))
mid = 20 * np.log10(max(float(np.median(rms)) if rms else 0.0, 1e-9))
print("     the chords: median %.1f dBFS, lowest 20 ms %.1f dBFS over %.1f s" % (mid, low, span), flush=True)
check("the chords sound", mid > -40, "%.1f dBFS" % mid)
check("no gap at a switch", low > -50, "%.1f dBFS" % low)

playing(False); time.sleep(0.5)
late2 = r0()[1]
finish()                                    # (the panic: three holds' 128 offs each made late blocks
late3 = r0()[1]                             # before hold kept its set by note, 2026-12-04)
check("no late block at the panic, hold on three tracks", late3 == late2, "%d -> %d" % (late2, late3))
print(("PASS" if not fails else "FAIL") + ": scene_modules" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
