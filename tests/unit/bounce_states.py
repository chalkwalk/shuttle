# SPDX-License-Identifier: MIT
"""A bounce in place among states, on the unit (docs/BOUNCE.md, States and scenes; the host's
bounce_states_test): a new song, T1 wavetable with hold's chord, playing; KEEP + state 1 and
state 2. KEEP + black 1 bounces T1 in place, again ends it on a bar; the loop kept in state 1.
Then state 2 (the synth, from its park) and state 1 (the loop) launched now (early in a bar), three times each way:
VOICE's row names the state's module, no "no module room", no late block, and no gap in the sound
(inputs 1-2 only: tools/listen.py). Ends stopped, quiet."""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, r0, load, hold, playing, lab_tracks, TOOLS, OUT
from lab_tracks import state_key

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def wait_msg(text, secs):
    t = time.time()
    while time.time() - t < secs:
        if text in row(14):
            break
        time.sleep(0.2)
    return row(14)


def bounce_key():                            # KEEP + black 1: T1 bounced (in place), or the end
    u.down("KEEP"); time.sleep(0.05)
    lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_DOWN, lab_tracks.track_key(1)); time.sleep(0.08)
    lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_UP, lab_tracks.track_key(1)); time.sleep(0.08)
    u.up("KEEP")


def launch_now(n):                          # early in a bar: a double tap across a bar line is a
    u.gap()                                 # cued launch, and one into wavetable is a late block
    u.scoped(lambda: (u.key(state_key(n)), u.key(state_key(n)))); time.sleep(0.3)   # (state_cued.py, open)


new_song()
u.focus(1); load("VOICE", "wavetable")
playing(True)
hold([0, 4, 7]); time.sleep(1.0)
u.store(state_key(1)); time.sleep(0.6)
u.store(state_key(2)); time.sleep(0.6)

late0 = r0()[1]
bounce_key()
m = wait_msg("bar", 5)
check("armed and recording", "bounce" in m or "bar" in m, m)
time.sleep(2.5)
bounce_key()
t = time.time()                             # (the swap's message soon gives way to the loop's cost line)
while time.time() - t < 8 and "loop" not in row(3).split():
    time.sleep(0.2)
check("T1 plays the loop", "loop" in row(3).split(), row(3) + " | " + row(14))
time.sleep(1.0)
check("no late block at the bounce", r0()[1] == late0, "%d -> %d" % (late0, r0()[1]))
u.store(state_key(1)); time.sleep(0.6)
u.find_bar()                                # (where the bars fall, for launch_now)

wav = os.path.join(OUT, "bounce_states.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "30",
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1.5)
t0 = time.time()
late0 = r0()[1]
for i in range(3):
    launch_now(2)
    check("state 2: wavetable", "wavetable" in row(3).split() and "no module room" not in row(14), row(3) + " | " + row(14))
    launch_now(1)
    check("state 1: the loop", "loop" in row(3).split() and "no module room" not in row(14), row(3) + " | " + row(14))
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
print("     the sound: median %.1f dBFS, lowest 20 ms %.1f dBFS over %.1f s" % (mid, low, span), flush=True)
check("it sounds", mid > -40, "%.1f dBFS" % mid)
check("no gap at a switch", low > -50, "%.1f dBFS" % low)

playing(False); time.sleep(0.5)
finish()
print(("PASS" if not fails else "FAIL") + ": bounce_states" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
