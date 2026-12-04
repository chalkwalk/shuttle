# SPDX-License-Identifier: MIT
"""Modules in states on the unit (docs/design/2026-12-04-modules-in-states-design.md): a state keeps
which module VOICE holds. A new song, T1: hold in SOURCE with a chord, wavetable in VOICE, playing;
KEEP + state 1; fm loaded in VOICE; KEEP + state 2. Then state 1 and state 2 launched now, three times
each way: VOICE's row names the state's module each time, no "no module room", no late block, and the
chord never drops (read from outside on inputs 1-2 only: tools/listen.py; 3-4 are microphones and
are never kept): no 20 ms window under -50 dBFS from the first launch to the last. Ends stopped, quiet."""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, r0, load, hold, playing, TOOLS, OUT
from lab_tracks import state_key

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def launch_now(n):
    u.scoped(lambda: (u.key(state_key(n)), u.key(state_key(n)))); time.sleep(1.0)


new_song()
u.focus(1); load("VOICE", "wavetable")
playing(True)
hold([0, 4, 7]); time.sleep(1.0)
u.store(state_key(1)); time.sleep(0.6)
load("VOICE", "fm"); time.sleep(1.0)
u.store(state_key(2)); time.sleep(0.6)
check("state 2 kept with fm", "fm" in row(3).split(), row(3))

wav = os.path.join(OUT, "state_modules.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "18",
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1.5)
t0 = time.time()
late0 = r0()[1]
for i in range(3):
    launch_now(1)
    check("state 1: wavetable", "wavetable" in row(3).split() and "no module room" not in row(14), row(3) + " | " + row(14))
    launch_now(2)
    check("state 2: fm", "fm" in row(3).split() and "no module room" not in row(14), row(3) + " | " + row(14))
span = time.time() - t0
late1 = r0()[1]
rec.wait(timeout=30)
check("no late block across the switches", late1 == late0, "%d -> %d" % (late0, late1))

sys.path.insert(0, TOOLS)
import listen                                # noqa: E402
x, rate = listen.read_wav(wav)
seg = x[int(1.5 * rate):int((1.5 + span) * rate)]
w = int(0.02 * rate)
rms = [float(np.sqrt(np.mean(seg[k:k + w] ** 2))) for k in range(0, len(seg) - w, w)]
low = 20 * np.log10(max(min(rms) if rms else 0.0, 1e-9))
mid = 20 * np.log10(max(float(np.median(rms)) if rms else 0.0, 1e-9))
print("     the chord: median %.1f dBFS, lowest 20 ms %.1f dBFS over %.1f s" % (mid, low, span), flush=True)
check("the chord sounds", mid > -40, "%.1f dBFS" % mid)
check("no gap at a switch", low > -50, "%.1f dBFS" % low)

playing(False); time.sleep(0.5)
finish()
print(("PASS" if not fails else "FAIL") + ": state_modules" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
