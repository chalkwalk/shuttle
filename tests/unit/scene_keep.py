# SPDX-License-Identifier: MIT
"""B2, B3, B11 on the unit (docs/CUJ.md; the scene store, docs/ux/PLAN.md D30): a scene keeps what
you hear. A new song, wavetable on T1 and fm on T2, playing. KEEP + scene key 1: stored, named on
the status line. T1's cutoff turned, KEEP + OK: the scene playing updated, no new scene. Turned
again, not kept: launching scene 1 (a double tap: now) brings back the kept value, and BACK the
tweak. KEEP + scene key 2: a second scene; KEEP + scene key 1 then asks (`over scene 1`): NO keeps
nothing, asked again and OK keeps it. Ends stopped, quiet."""
import sys, time
from shuttle import u, new_song, finish, row, load, playing
from lab_tracks import scene_key

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def cutoff():
    return u.find("VOICE", "cutoff")["cutoff"][1]


def keep_ok():
    u.down("KEEP"); time.sleep(0.05); u.tap("OK"); time.sleep(0.05); u.up("KEEP"); time.sleep(0.6)


def launch_now(n):
    u.scoped(lambda: (u.key(scene_key(n)), u.key(scene_key(n)))); time.sleep(0.8)


def back():
    u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(0.8)


new_song()
u.focus(2); load("VOICE", "fm")
u.focus(1); load("VOICE", "wavetable")
playing(True); time.sleep(0.5)

u.store(scene_key(1)); time.sleep(0.6)
said = row(14)
check("KEEP + scene key 1: stored, the tracks named", "scene 1 stored" in said and "T1" in said and "T2" in said, said)
check("scene 1 playing", " St1 " in row(0), row(0))

c = u.find("VOICE", "cutoff")
u.turn(c["cutoff"][0], -6); time.sleep(0.4)
kept = cutoff()
keep_ok()
said = row(14)
check("a tweak, KEEP + OK: the scene playing updated", "scene 1 stored" in said and "T1" in said, said)

u.turn(c["cutoff"][0], -6); time.sleep(0.4)
tweak = cutoff()
launch_now(1)
now = cutoff()
check("the tweak not kept: the scene again brings the kept value", now == kept and tweak != kept,
      "kept %s, tweaked %s, now %s" % (kept, tweak, now))
back()
now = cutoff()
check("BACK: the tweak again", now == tweak, "%s (tweak %s) | %s" % (now, tweak, row(14)))

u.turn(c["cutoff"][0], 6); time.sleep(0.4)
u.store(scene_key(2)); time.sleep(0.6)
said = row(14)
check("KEEP + scene key 2: a second scene", "scene 2 stored" in said and " St2 " in row(0), said + " | " + row(0))
u.store(scene_key(1)); time.sleep(0.6)
said = row(14)
check("KEEP + scene key 1 (not playing): asked first", "over sc" in said, said)
u.tap("NO"); time.sleep(0.5)
check("NO: nothing kept", "stored" not in row(14) and " St2 " in row(0), row(14) + " | " + row(0))
u.store(scene_key(1)); time.sleep(0.6)
said = row(14)
u.tap("OK"); time.sleep(0.6)
check("asked again, OK: kept", "over sc" in said and "scene 1 stored" in row(14), said + " -> " + row(14))

finish()
print(("PASS" if not fails else "FAIL") + ": scene_keep" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
