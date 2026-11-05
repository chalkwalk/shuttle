# SPDX-License-Identifier: MIT
"""W10, B7, M2's bypass and M5 on the unit (docs/ux/PLAN.md 10, CUJ.md), read from the screen:
- W10: the SET face, encoder 1 turns T2's level down and back; TYPE turns T1's (read on T1's MIX).
- B7: the SET face, T2's button held + OK: `T2 solo`, again: `solo off`; the SOUND face, VOICE held
  + OK: VOICE's row says BYPASS, again: it doesn't.
- M2: the set's INSERT held + OK: `master bypassed`, again: `master on`.
- M5: the set's SONG, its feel & name page: the first word's encoder (3 since the page budget) gives the name a first word; a detent and back, the
  same word (the round has no "none": a name given stays).
Uses a new song; ends stopped, nothing left soloed or bypassed.
"""
import sys, time
from shuttle import u, new_song, finish, row
import lab_tracks, perform

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def held_ok(button):
    u.down(button); time.sleep(0.15); u.tap("OK"); time.sleep(0.15); u.up(button); time.sleep(0.4)


def lvl(c, name):
    return float(c.get(name, ("", "nan"))[1].split()[0])


new_song()

# W10: the five levels on the SET face
u.out_of_set(); u.tap("TRACKS"); time.sleep(0.6)
a = lvl(u.cells(), "T2")
u.turn("1", -5); time.sleep(0.4)
b = lvl(u.cells(), "T2")
u.turn("1", 5); time.sleep(0.4)
c = lvl(u.cells(), "T2")
check("W10: encoder 1 is T2's level, and back", b < a and c == a, "%g -> %g -> %g" % (a, b, c))
u.turn("TYPE", -5); time.sleep(0.4)
u.tap("TRACKS"); time.sleep(0.6)
u.focus(1)
t1 = lvl(u.find("MIX", "level"), "level")
check("W10: TYPE is T1's level", t1 < 100, "T1 level %g" % t1)
u.set("MIX", "level", 100, tol=0.1)

# B7: solo a track (the SET face), bypass a stage (the SOUND face)
u.tap("TRACKS"); time.sleep(0.6)
held_ok(lab_tracks.TRACK[1])
check("B7: T2 held + OK solos it", "T2 solo" in row(14), row(14))
held_ok(lab_tracks.TRACK[1])
check("B7: again, solo off", "solo off" in row(14), row(14))
u.tap("TRACKS"); time.sleep(0.6)
u.stage("VOICE"); time.sleep(0.3)
held_ok(perform.STAGE["VOICE"])
check("B7: VOICE held + OK bypasses it", row(3).endswith("BYPASS"), row(3))
held_ok(perform.STAGE["VOICE"])
check("B7: again, back", not row(3).endswith("BYPASS"), row(3))

# M2: the master's bypass
u.into_set(); time.sleep(0.3)
held_ok(perform.SET_STAGE["INSERT"])
check("M2: the set's INSERT held + OK bypasses the master", "master bypassed" in row(14), row(14))
held_ok(perform.SET_STAGE["INSERT"])
check("M2: again, the master on", "master on" in row(14), row(14))

# M5: the song's name
e, w = u.find("SET SONG", "word 1")["word 1"]      # (the encoder it is on: 3 since 2026-11-18)
u.turn(e, 1); time.sleep(0.4)
w1 = u.cells().get("word 1", ("", "?"))[1]
check("M5: the first word's encoder names the song", w1 not in ("-", w, "?") and "*" in row(0).split()[0], "%s -> %s (%s)" % (w, w1, row(0)))
u.turn(e, 1); time.sleep(0.4)
w2 = u.cells().get("word 1", ("", "?"))[1]
u.turn(e, -1); time.sleep(0.4)
w3 = u.cells().get("word 1", ("", "?"))[1]
# (round its list: no "none" in the round, so a name once given stays; a detent back is the word before)
check("M5: a detent and back, the same word", w2 != w1 and w3 == w1, "%s -> %s -> %s" % (w1, w2, w3))
u.out_of_set()

finish()
print(("PASS" if not fails else "FAIL") + ": set_face" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
