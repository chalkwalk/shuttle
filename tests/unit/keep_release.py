# SPDX-License-Identifier: MIT
"""KEEP and the picker on the unit, as changed on 2026-12-04 (docs/ux/PLAN.md, KEEP; docs/MANUAL.md):
- the picker: VOICE's TYPE turned to fm (the four-line description, shot to OUT/keep_release_picker.png),
  TRACKS tapped by mistake keeps the pick (the band still "OK loads it"), OK loads it;
- KEEP held alone: at 0.4 s the band says "let go: save", the release saves;
- KEEP held past 0.4 s, then a state key: that state kept, no save;
- TRACKS + KEEP (either first) held past 0.4 s: no "let go", no save; with a scene key, the scene kept.
A new song, stopped (a save writes at once); forgotten at the end. Prints PASS or the failures."""
import os, sys, time
from shuttle import u, new_song, finish, row, lab, TOOLS, OUT
from lab_tracks import state_key, scene_key

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


new_song()

u.stage("VOICE")                            # the picker: TYPE alone, OK loads
for _ in range(60):
    u.turn("TYPE", 1); time.sleep(0.12)
    if "fm" in row(3).split():
        break
check("the picker on fm", "fm" in row(3).split(), row(3))
time.sleep(0.8)
lab.shot(u.port, os.path.join(OUT, "keep_release_picker.png"))
u.tap("TRACKS"); time.sleep(0.4)
said = row(3) + " | " + row(14)
check("TRACKS tapped: the pick kept", "fm" in said.split() and "OK loads it" in said, said)
u.tap("OK"); time.sleep(1.0)
check("OK loads it", "fm" in row(3).split() and "TRACKS" not in row(14), row(3) + " | " + row(14))

u.down("KEEP"); time.sleep(0.1)
said = row(14)
check("KEEP at 0.1 s: not ready", "let go" not in said, said)
time.sleep(0.4)
check("KEEP past 0.4 s: let go to save", "let go: save" in row(14), row(14))
u.up("KEEP"); time.sleep(1.0)
check("let go: saved", row(14).startswith("saved"), row(14))

u.down("KEEP"); time.sleep(0.6)
u.key(state_key(2)); time.sleep(0.1)
u.up("KEEP"); time.sleep(0.6)
check("KEEP held, then state key 2: the state kept, no save", "saved" not in row(14) and "2" in row(14), row(14))

u.down("TRACKS"); time.sleep(0.05); u.down("KEEP"); time.sleep(0.6)
check("TRACKS then KEEP: no let go", "let go" not in row(14), row(14))
u.key(scene_key(2)); time.sleep(0.1)
u.up("KEEP"); time.sleep(0.05); u.up("TRACKS"); time.sleep(0.6)
check("TRACKS + KEEP + scene key 2: the scene kept, no save", "scene 2" in row(14) and "saved" not in row(14), row(14))

u.down("KEEP"); time.sleep(0.05); u.down("TRACKS"); time.sleep(0.6)
check("KEEP then TRACKS: no let go", "let go" not in row(14), row(14))
u.up("TRACKS"); time.sleep(0.05); u.up("KEEP"); time.sleep(0.8)
check("KEEP then TRACKS, let go: no save", "saved" not in row(14), row(14))

finish()
print(("PASS" if not fails else "FAIL") + ": keep_release" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
