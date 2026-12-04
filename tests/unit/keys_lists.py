# SPDX-License-Identifier: MIT
"""B5, B10, M3, R4 and R5 on the unit (docs/ux/PLAN.md 10, CUJ.md), read from the screen:
- B5: TRACKS held + T1's button held, T2's tapped: `keys: T1+T2`; a chord held + OK: nothing (the
  latch's gesture, freed when hold took its place); focus T2: the group ends (`T2`).
- B10: TRACKS + UP: `transpose +1` (row 12 `tr +1`); TRACKS + DOWN: back to 0.
- M3: from T3, the set's SEND A, chorus chosen (row 6 says it); BACK (TRACKS + NO) puts reverb
  back (`back: SEND A reverb`), BACK again swaps chorus forward (`forward: SEND A chorus`), BACK
  once more: reverb.
- R4: T1's MIX list, the `bend` line: encoder 1 a detent up and back, the value moves and returns.
- R5: a knob touched on VOICE, then the list's `lfo1 to` a detent: it offers that knob; back: none.
Uses a new song; ends stopped, nothing transposed or left changed.
"""
import sys, time
from shuttle import u, new_song, finish, row, load, down, up
import lab, lab_tracks

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def back():
    u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(1.0)


def send_a():
    return row(6).split()[1] if len(row(6).split()) > 1 else ""


new_song()
u.focus(2); load("VOICE", "wavetable")
u.focus(1); load("VOICE", "wavetable")

# B5: a key group; keys + OK does nothing (free since hold, 2026-12-03)
u.down("TRACKS"); time.sleep(0.1)                # (the stage buttons pick tracks; the low black keys mute)
u.down(lab_tracks.TRACK[0]); time.sleep(0.15)
u.tap(lab_tracks.TRACK[1]); time.sleep(0.15)
u.up(lab_tracks.TRACK[0]); time.sleep(0.05)
u.up("TRACKS"); time.sleep(0.4)
check("B5: TRACKS + T1 held + T2: a key group", "keys: T1+T2" in row(14), row(14))
was = row(14)
for n in (9, 12, 16): down(n)
u.tap("OK"); time.sleep(0.4)                     # (keys + OK was the latch; hold took its place)
now = row(14)
for n in (9, 12, 16): up(n)
check("B5: keys held + OK: free (nothing said)", now == was and "latch" not in now, was + " -> " + now)
u.focus(2); time.sleep(0.3)
check("B5: a focus ends the group", row(14).startswith("T2") and "T2" in row(12), row(14) + " | " + row(12))
u.focus(1)

# B10: transpose the set
u.scoped(lambda: u.tap("UP")); time.sleep(0.4)
check("B10: TRACKS + UP: transpose +1", "transpose +1" in row(14) and "tr +1" in row(12), row(14) + " | " + row(12))
u.scoped(lambda: u.tap("DOWN")); time.sleep(0.4)
check("B10: TRACKS + DOWN: back", "tr +0" in row(12), row(12))

# M3: a send's effect changed, BACK, BACK again; from T3, as BACK once took the focused track's slot
# (T3's FX B, empty) for the send's (T1's), and gave back nothing
u.focus(3)
u.stage("SEND"); time.sleep(0.3)
was = send_a()
load("SEND", "chorus"); time.sleep(0.5)
check("M3: SEND A, chorus chosen", send_a() == "chorus", row(6))
u.out_of_set(); back()
check("M3: BACK puts the send back", send_a() == was and ("back: SEND A " + was) in row(14),
      "%s (was %s) | %s" % (row(6), was, row(14)))
back()
check("M3: BACK again swaps chorus forward", send_a() == "chorus" and "forward: SEND A chorus" in row(14),
      row(6) + " | " + row(14))
back()
check("M3: and back once more", send_a() == was, row(6) + " | " + row(14))

# R4: a set-and-forget line on T1's MIX list
u.focus(1)
c = u.find("MIX", "bend")
v0 = c["bend"][1]
u.turn(c["bend"][0], 1); time.sleep(0.4)
v1 = u.cells().get("bend", ("", "?"))[1]
u.turn(c["bend"][0], -1); time.sleep(0.4)
v2 = u.cells().get("bend", ("", "?"))[1]
check("R4: the list's bend line, a detent and back", v1 != v0 and v2 == v0, "%s -> %s -> %s" % (v0, v1, v2))

# R5: aim the LFO: a knob touched on VOICE (wavetable's first), then the list's `lfo1 to` a detent:
# the knob touched last is its first offer; back a detent: none
u.stage("VOICE"); time.sleep(0.3)
knob = next(iter(u.cells()))
u.turn("1", 1); time.sleep(0.2); u.turn("1", -1); time.sleep(0.3)
c = u.find("MIX", "lfo1 to")
t0 = c["lfo1 to"][1]
u.turn(c["lfo1 to"][0], 1); time.sleep(0.5)
t1, said = u.cells().get("lfo1 to", ("", "?"))[1], row(14)
u.turn(c["lfo1 to"][0], -1); time.sleep(0.5)
t2 = u.cells().get("lfo1 to", ("", "?"))[1]
check("R5: lfo1 to offers the knob touched last (%s), then back to none" % knob,
      t0 == "none" and t1 != "none" and knob[:5] in (t1 + " " + said) and t2 == "none",
      "%s -> %s (%s) -> %s" % (t0, t1, said, t2))

finish()
print(("PASS" if not fails else "FAIL") + ": keys_lists" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
