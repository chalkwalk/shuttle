# SPDX-License-Identifier: MIT
"""A state launched on the bar into another module, on the unit: a known failure, open (2026-12-05;
.autonomy/PLAN.md, Questions). A new song, T1 wavetable with hold's chord, playing; state 1 and 2
kept; T1 bounced in place (state 1 the loop). Then state 2 (wavetable, from its park) and state 1
(the loop) each cued with one tap and launched on the bar, three times each way: the late counter
after each. Found 3 of 3: each launch into wavetable is a late block at x.1.01, the audio pass
4.95 ms with a load's window open (tools/latelog.py); each into the loop none. A double tap (now)
makes none. Not in SUITE while open; bounce_states fails when its double tap meets the bar.
Prints PASS or the failures. Ends stopped."""
import sys, time
from shuttle import u, new_song, finish, row, r0, load, hold, playing, lab_tracks
from lab_tracks import state_key

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def bounce_key():                            # KEEP + black 1: T1 bounced (in place), or the end
    u.down("KEEP"); time.sleep(0.05)
    lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_DOWN, lab_tracks.track_key(1)); time.sleep(0.08)
    lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_UP, lab_tracks.track_key(1)); time.sleep(0.08)
    u.up("KEEP")


new_song()
u.focus(1); load("VOICE", "wavetable")
playing(True)
hold([0, 4, 7]); time.sleep(1.0)
u.store(state_key(1)); time.sleep(0.6)
u.store(state_key(2)); time.sleep(0.6)
bounce_key(); time.sleep(3.0)
bounce_key()
t = time.time()
while time.time() - t < 8 and "loop" not in row(3).split():
    time.sleep(0.2)
check("T1 plays the loop", "loop" in row(3).split(), row(3))
u.store(state_key(1)); time.sleep(0.6)
for i in range(3):
    for n, mod in (2, "wavetable"), (1, "loop"):
        a = r0()[1]
        u.scoped(lambda: u.key(state_key(n))); time.sleep(2.5)     # cued: launched on the bar
        b = r0()[1]
        check("cued state %d (%s): no late block" % (n, mod), b == a and mod in row(3).split(), "%d -> %d, %s" % (a, b, row(3)))
playing(False); time.sleep(0.5)
finish()
print(("PASS" if not fails else "FAIL") + ": state_cued" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
