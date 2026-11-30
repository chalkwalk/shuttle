# SPDX-License-Identifier: MIT
"""T3 on the unit (docs/ux/PLAN.md 10.7, CUJ.md): over the budget, the question, and the governor
at the edge. A new song; fm, fm and wavetable with 8 voices on T2, T3 and T4 (about 63 % of the
75 % budget with the rest of a new song); T5 set to 8 voices, then blow chosen on its VOICE (26 %
at 8, 5 % at 1): Shuttle asks (`over: [limit Nv] OK / NO`). Rebalanced 2026-11-30 when the
modules got faster: four tracks of wavetable then fitted. NO calls it off (T5's VOICE stays
empty); chosen again, OK takes the limit (loaded, voices N < 8). Then an 8-note chord latched on
each of T2-T5 and 8 bars played: the estimate kept the set under the budget, so no late block; if
one comes, the governor must have said so (`late: Tn to N voice(s)`, or `slow panel: ...`). Ends stopped, quiet.
"""
import sys, time
from shuttle import u, new_song, finish, row, r0, load, latch, playing

fails = []
CHORD = [0, 2, 4, 5, 7, 9, 11, 12]          # eight white keys: C major up an octave
T5 = "blow"


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def voice_row():
    u.stage("VOICE"); time.sleep(0.3)
    return row(3)


new_song()
for t, e in ((2, "fm"), (3, "fm"), (4, "wavetable")):
    u.focus(t); load("VOICE", e); u.set("MIX", "voices", 8, tol=0.1)
    print("     T%d: %s | %s" % (t, row(0), row(14)), flush=True)
u.focus(5); u.set("MIX", "voices", 8, tol=0.1)
u.load("VOICE", T5); time.sleep(0.5)
asked = row(14)
check("asked over the budget", asked.startswith("over:") and "limit" in asked, asked)
u.tap("NO"); time.sleep(0.5)
check("NO: not loaded", T5 not in voice_row() and not row(14).startswith("over:"), row(3) + " | " + row(14))
u.load("VOICE", T5); time.sleep(0.5)
asked = row(14)
check("asked again", asked.startswith("over:"), asked)
u.tap("OK"); time.sleep(0.8)
c = u.find("MIX", "voices")
n = float(c["voices"][1].split()[0])
check("OK: loaded with the limit", T5 in voice_row() and n < 8, "%s, voices %g" % (row(3), n))

for t in (2, 3, 4, 5):
    u.focus(t); latch(CHORD); time.sleep(0.3)
late0 = r0()[1]
playing(True)
bpm = u.state()["bpm"]
time.sleep(8 * 4 * 60.0 / bpm)
st = row(0) + " | " + row(14)
late1 = r0()[1]
playing(False)
check("8 bars at the edge: no late block, or the governor said so",
      late1 == late0 or "late: T" in st or "slow panel" in st, "%d -> %d  (%s)" % (late0, late1, st))
for t in (2, 3, 4, 5):                      # the latches let go (OK with nothing waiting)
    u.focus(t); u.tap("OK"); time.sleep(0.2)
finish()
print(("PASS" if not fails else "FAIL") + ": over_budget" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
