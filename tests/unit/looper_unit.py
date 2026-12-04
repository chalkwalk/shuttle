# SPDX-License-Identifier: MIT
"""The looper on the unit (2026-11-16): a new song, T1 VOICE looper. AUX IN isn't fed from the
interface here, so this checks the gestures, the takes' lengths and the cost, not the sound.
On the record seam (PLAN 2.4, phase 7: Shuttle's words, as for seq): stopped, REC records free, REC keeps
the take (about 2 s) and dubs on (a classic looper's way, the user 2026-11-23), REC plays, REC dubs, REC
plays, BACK (TRACKS + NO) undoes the dub, length x2 doubles it, x1/2
halves; speed x2, rev, x1/2, x1; bars 2 sets the tempo from it, and tapping the tempo (PLAY held +
REC) then meets the lock, NO calls the question off. Then take none, the clock running: REC arms for
the next bar, REC ends on the bar after it (whole bars). KEEP + REC, stopped and running: the last
bars kept after the fact. The VOICE box names the state (REC, DUB, arm). Prints the status
line at each step and checks the words; no late block. Uses a new song; ends stopped.
"""
import sys, time
from shuttle import u, playing, new_song, finish, row, r0

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + got, flush=True)
    if not ok:
        fails.append(what)


def box():                                  # the VOICE stage's row: the looper's state, loudly
    r = u.rows()                            # (once: each read of the rows takes a moment)
    return next((r.get(i, "") for i in range(1, 6) if "VOICE" in r.get(i, "")), "")


def rec_then(wait, what, word):
    u.tap("REC"); time.sleep(wait)
    check(what, word in row(14), row(14))


new_song(); u.focus(1)
u.load("VOICE", "looper"); time.sleep(0.5)
late0 = r0()[1]
u.tap("REC"); t0 = time.time()
b = box()                                   # (read within the take's 2 s)
check("the box says REC", " REC" in b, b)
time.sleep(max(0, 2.0 - (time.time() - t0)))
check("stopped: REC records free", "REC: record" in row(14) or "RECORDING | REC:" in row(14), row(14))
rec_then(0.3, "REC keeps the free take and dubs on", "DUB aux")
check("its length about 2 s (and the taps' lag)", any(("%.1fs" % (x / 10)) in row(14) for x in range(18, 31)), row(14))
b = box()
check("the box says DUB after the take", " DUB" in b, b)
rec_then(0.3, "REC ends that dub: it plays", "REC off")
u.tap("REC"); t0 = time.time()
b = box()
check("the box says DUB", " DUB" in b, b)
time.sleep(max(0, 1.0 - (time.time() - t0)))
check("REC overdubs", "REC: dub" in row(14) or "DUBBING | REC: end" in row(14), row(14))
rec_then(0.3, "REC plays", "REC off")
u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(0.3)
check("BACK: the dub undone", "last layer back" in row(14), row(14))
e = u.find("VOICE", "length")["length"][0]
u.turn(e, 1); time.sleep(0.8)              # x2: the take twice as long, length x1 again
check("length x2: longer", "longer" in row(14), row(14))
check("length x1 again after it", u.cells()["length"][1] == "x1", str(u.cells().get("length")))
u.turn(e, -1); time.sleep(0.6)             # (turned by hand: the looper sets it back itself)
check("length x1/2", u.cells()["length"][1] == "x1/2", str(u.cells().get("length")))
for sp in ("x2", "rev", "x1/2", "x1"):      # speed: each a moment, nothing late
    u.set("VOICE", "speed", sp); time.sleep(0.8)
check("speed back at x1", u.cells()["speed"][1] == "x1", str(u.cells().get("speed")))
u.set("VOICE", "bars", "2"); time.sleep(0.5)   # "this take is 2 bars": the tempo from it
check("bars 2: the tempo from the take", "2 bars: tempo" in row(14), row(14))
print("     " + row(0))
bpm = row(0).split()[1]
u.down("PLAY"); time.sleep(0.05)            # PLAY held + REC tapped: the take on the bars locks the tempo
for _ in range(3):
    u.tap("REC"); time.sleep(0.4)
u.up("PLAY"); time.sleep(0.1)
check("tapping meets the loops' lock", "tempo locked by loops" in row(14), row(14))
u.tap("NO"); time.sleep(0.3)                # (the question called off)
check("the tempo as it was", row(0).split()[1] == bpm, row(0))
u.set("VOICE", "take", "none", first=-1); time.sleep(3.0)
u.down("KEEP"); time.sleep(0.05); u.tap("REC"); u.up("KEEP"); time.sleep(0.3)  # what was just played, kept
check("stopped, KEEP + REC: kept after the fact", "PLAY aux" in row(14), row(14))
u.set("VOICE", "take", "none", first=-1); time.sleep(0.3)
playing(True); time.sleep(0.5)
u.tap("REC"); time.sleep(0.1)
b = box()
check("running: REC arms", "REC at the grid" in row(14) or "ARMED | at the grid" in row(14) or "on the bar  REC: the end" in row(14), row(14))
check("the box says arm or REC", " arm" in b or " REC" in b, b)
t0 = time.time()                            # (a REC just before a bar line: it began on that bar)
while "on the bar  REC: the end" not in row(14) and time.time() - t0 < 3:
    time.sleep(0.05)
check("the take began on a bar", "on the bar  REC: the end" in row(14), row(14))
time.sleep(0.5)                             # well inside the bar
rec_then(0.1, "REC: to the bar", "ends with the bar")
time.sleep(2.5)
check("ended on the bar, whole bars, dubbing on", "DUB aux" in row(14) and "bar" in row(14), row(14))
u.tap("REC"); time.sleep(2.5)               # (the dub ends on the grid)
check("REC: the dub ended, it plays", " play" in box(), box())
u.set("VOICE", "take", "none", first=-1); time.sleep(4.5)
u.down("KEEP"); time.sleep(0.05); u.tap("REC"); u.up("KEEP"); time.sleep(0.3)
check("running, KEEP + REC: the last bars kept", "PLAY aux" in row(14) and "bar" in row(14), row(14))
late1 = r0()[1]
check("no late block", late1 == late0, "%d -> %d" % (late0, late1))
finish()
print(("PASS" if not fails else "FAIL") + ": looper_unit" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
