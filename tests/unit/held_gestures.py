# SPDX-License-Identifier: MIT
"""T2 on the unit (docs/ux/PLAN.md 10.7, CUJ.md): the gestures of W and B made while a chord is held,
and none cuts it or leaves it hanging. A new song, fm on T1 and wavetable on T2, a chord held on
T1's keys; then, a few seconds each: the stages tapped and their pages, the knobs turned, the SET face and back (TRACKS tapped), a mute and back on T2, PLAY
and stop, NO tapped, a state kept (KEEP + black 6) and launched (TRACKS + black 6), the set and back,
the octave and the transpose (UP / DOWN, TRACKS + UP / DOWN), OK tapped (keys + OK was the latch
until hold took its place, 2026-12-03: now it does nothing, so the chord must still end with the
keys, checked by "none hung"). The focus (TRACKS + a track's button) ends the keys' notes on
purpose (keys_end): checked as that, against T2's words, for the user to decide; the chord is then
pressed again.

Read from outside: the line out on inputs 1-2 only (tools/listen.py; 3-4 are microphones and are
never kept). Each gesture's window must stay above a third of the chord's level before the
gestures (none cut); half a second after the keys are let go the level must be under -50 dBFS (none
hung). Uses a new song; ends stopped.
"""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, load, K, TOOLS, OUT
import lab, lab_tracks, perform

fails = []
CHORD = (21, 24, 28)                        # A, C, E above C3 (perform.KEYS)


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


new_song()
u.focus(2); load("VOICE", "wavetable")
u.focus(1); load("VOICE", "fm")
u.stage("VOICE"); time.sleep(0.3)

SECS = 75
wav = os.path.join(OUT, "held_gestures.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", str(SECS),
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(2.0)
t0 = time.time()
marks = []                                   # (name, start, end) in seconds from t0


def mark(name, fn, hold=1.0):
    a = time.time() - t0
    fn()
    time.sleep(hold)
    marks.append((name, a, time.time() - t0))


time.sleep(1.0)
for n in CHORD:
    lab.event(u.port, lab_tracks.EV_KEY_DOWN, K[n])
time.sleep(1.5)
marks.append(("the chord alone", 1.2, time.time() - t0))
mark("stages tapped", lambda: [u.tap(perform.STAGE[s]) for s in ("SOURCE", "MFX", "VOICE", "INSERT", "MIX", "VOICE")])
mark("VOICE's pages", lambda: [u.tap(perform.STAGE["VOICE"]) for _ in range(3)])
mark("knobs 2-4 turned", lambda: [u.turn(e, d) for e in ("2", "3", "4") for d in (2, -2)])
# The focus ends the keys' notes on purpose (keys_end: their releases would come to another track
# and leave them hanging, JOURNAL 2026-11-06), against T2's "none cut": the user's call. Checked as
# what it is, then the chord pressed again for the rest.
fa = time.time() - t0
u.scoped(lambda: u.tap(lab_tracks.TRACK[1])); u.scoped(lambda: u.tap(lab_tracks.TRACK[0]))
time.sleep(1.0)
focus_win = (fa + 0.6, time.time() - t0)
for n in CHORD:
    lab.event(u.port, lab_tracks.EV_KEY_UP, K[n])
time.sleep(0.3)
for n in CHORD:
    lab.event(u.port, lab_tracks.EV_KEY_DOWN, K[n])
time.sleep(1.2)
mark("the SET face and back", lambda: (u.latch(), time.sleep(0.3), u.latch()))
mark("T2 muted and back (now)", lambda: (u.latch(), time.sleep(0.3),
                                        u.key(lab_tracks.track_key(2)), u.key(lab_tracks.track_key(2)), time.sleep(0.6),
                                        u.key(lab_tracks.track_key(2)), u.key(lab_tracks.track_key(2)), time.sleep(0.6),
                                        u.latch()))
mark("PLAY and stop", lambda: (perform.transport(u), time.sleep(1.5), perform.transport(u)))
mark("NO tapped", lambda: u.tap("NO"))
mark("OK tapped (keys + OK: free)", lambda: u.tap("OK"))
mark("a state kept", lambda: u.store(lab_tracks.state_key(1)))
mark("the state launched", lambda: u.scoped(lambda: u.key(lab_tracks.state_key(1))), hold=2.5)
mark("the set and back", lambda: (u.into_set(), time.sleep(0.5), u.out_of_set()))
mark("octave up and down", lambda: (u.tap("UP"), time.sleep(0.4), u.tap("DOWN")))
mark("transpose up and down", lambda: (u.scoped(lambda: u.tap("UP")), time.sleep(0.4),
                                       u.scoped(lambda: u.tap("DOWN"))))
off_at = time.time() - t0
for n in CHORD:
    lab.event(u.port, lab_tracks.EV_KEY_UP, K[n])
time.sleep(max(0, SECS - (time.time() - t0) - 0.5) if SECS - (time.time() - t0) < 6 else 4)
rec.wait(timeout=SECS + 10)

sys.path.insert(0, TOOLS)
import listen                                # noqa: E402
x, rate = listen.read_wav(wav)
start = 2.0                                  # the recording began about 2 s before t0


def level(a, b):
    i, j = int((a + start) * rate), int((b + start) * rate)
    seg = x[max(0, i):max(i + 1, j)]
    return float(np.sqrt(np.mean(seg ** 2))) if len(seg) else 0.0


def db(v):
    return 20 * np.log10(max(v, 1e-9))


ref = level(*marks[0][1:])
print("     the chord alone: %.1f dBFS" % db(ref), flush=True)
check("the chord sounds", db(ref) > -40, "%.1f dBFS" % db(ref))
check("focus T2 and back ends the held chord (keys_end, by design)", db(level(*focus_win)) < -50,
      "%.1f dBFS" % db(level(*focus_win)))
for name, a, b in marks[1:]:
    lv = level(a + 0.2, b)
    check("held through: " + name, lv > ref / 3, "%.1f dBFS (chord %.1f)" % (db(lv), db(ref)))
tail = level(off_at + 0.5, off_at + 2.0)
check("nothing hangs after the keys go", db(tail) < -50, "%.1f dBFS" % db(tail))
finish()
print(("PASS" if not fails else "FAIL") + ": held_gestures" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
