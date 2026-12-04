# SPDX-License-Identifier: MIT
"""The record act on the unit (PLAN 2.4, Shuttle's REC and seq's record seam): a new song, T1
wavetable from an empty seq, stopped. REC arms, REC again calls it off; armed, the first key starts
the clock and the first take; REC ends it with its bar, and seq dubs on. Playing: NO held + REC
replaces as it passes, again dubs (2026-12-01); REC dubs at once over a loop, a replace waits for the grid; NO held wipes what passes, let go alone gives it back (D22); NO + a key takes that note out;
DUBBING | ends at grid. Then, idle and playing: REC waits for the grid, OK starts it now. Prints the status line at each step and checks the words. Uses a new song;
ends stopped.
"""
import sys, time
from shuttle import u, down, up, playing, new_song, finish, row

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + got, flush=True)
    if not ok:
        fails.append(what)


def rec():
    u.tap("REC"); time.sleep(0.15)


new_song(); u.focus(1)
u.load("VOICE", "wavetable"); u.load("SOURCE", "seq"); time.sleep(0.5)
playing(False); time.sleep(0.3)
rec()
check("stopped: armed", "ARMED | PLAY or" in row(14), row(14))
rec()
check("again: off", "REC off" in row(14), row(14))
rec()
down(12); t0 = time.time(); time.sleep(0.15)
bar = 4 * 60.0 / float(row(0).split()[1])     # the bar lines from the key (row 0: song, tempo, ...)


def mid_bar():
    """wait for the middle of a bar, so a status read is never a bar line's."""
    n = (time.time() - t0) / bar
    time.sleep(max(0.0, (int(n) + (1.5 if n % 1 > 0.5 else 0.5)) * bar + t0 - time.time()))


check("a key starts the take", "RECORDING | REC: end at bar" in row(14), row(14))
up(12); time.sleep(0.3)
for n in (16, 19):
    down(n); time.sleep(0.12); up(n); time.sleep(0.2)
mid_bar(); rec()
check("REC: ends with its bar", "ends with the bar" in row(14), row(14))
time.sleep(2.2)                             # a bar at 120 BPM is 2 s: the take has closed
check("the take kept, a dub on", "DUBBING | REC: end" in row(14), row(14))
u.down("NO"); time.sleep(0.05); rec(); u.up("NO"); time.sleep(0.3)  # NO held + REC: replace <-> dub (2026-12-01)
check("NO + REC: it replaces as it passes", "REPLACING | REC: end" in row(14) or "REC: replace" in row(14), row(14))
u.down("NO"); time.sleep(0.05); rec(); u.up("NO"); time.sleep(0.3)
check("NO + REC again: it dubs", "DUBBING | REC: end" in row(14) or "REC: dub" in row(14), row(14))
u.down("NO"); time.sleep(0.8)
check("NO held: wipe", "wipe: what passes" in row(14), row(14))
u.up("NO"); time.sleep(0.2)
check("let go, nothing else: a tap, the wipe given back (D22)", "nothing to call off" not in row(14), row(14))
u.down("NO"); time.sleep(0.05); down(12); time.sleep(0.2)
check("NO + a key: that note out", " out" in row(14), row(14))
up(12); time.sleep(0.05); u.up("NO"); time.sleep(0.2)
mid_bar(); rec()
check("REC: ends at the grid", "DUBBING | ends at grid" in row(14), row(14))
time.sleep(2.2)
check("ended", "REC off" in row(14), row(14))
mid_bar(); rec()                            # playing, idle, a loop there: a dub starts at once (ac876db)
check("playing: a dub at once", "DUBBING | REC: end" in row(14), row(14))
mid_bar(); rec(); time.sleep(2.2)
check("ended again", "REC off" in row(14), row(14))
u.down("NO"); time.sleep(0.05); rec(); u.up("NO"); time.sleep(0.3)
mid_bar(); rec()                            # a replace waits for the grid (it wipes)
check("playing, replace: at the grid", "ARMED | at the grid" in row(14), row(14))
u.tap("OK"); time.sleep(0.15)
check("OK: now", "REPLACING" in row(14), row(14))
mid_bar(); rec(); time.sleep(2.2)
u.down("NO"); time.sleep(0.05); rec(); u.up("NO"); time.sleep(0.3)    # (dub again, as every start)
finish()
print(("PASS" if not fails else "FAIL") + ": rec_gesture" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
