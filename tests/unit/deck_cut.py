# SPDX-License-Identifier: MIT
"""The second deck on the unit (docs/design/2026-11-26-second-deck-design.md): song A
playing, song B loaded behind it (the set's SONG, TYPE to it, OK), then cut on the grid (OK
again), and back and forth with BACK (TRACKS held + NO), six cuts in all. Counts the late blocks (lab
text row 0's `late N`) for the load behind and for each cut; the old song's tails ring on, so a
cut should cost nothing either. Neither song is saved or changed.

    python3 tests/unit/deck_cut.py ["Song A" "Song B"]   (default: Faded Wire, Mellow Quartz)

Prints each step and PASS, or the failures: the load behind +0, a cut at most +1. Ends stopped.
Row 0 names the song the list is on, so cut 1 shows B before it lands. (TRACKS + OK was the cut
until 2026-12-01; it is the set now, B1, and the cut back is BACK.)"""
import sys
import time
from shuttle import u, row, r0, playing, perform

A, B = (sys.argv[1], sys.argv[2]) if len(sys.argv) > 2 else ("Faded Wire", "Mellow Quartz")
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        fails.append(what)


def pick(name):
    """The set's SONG page, TYPE to the song (row 14 names the one the list is on)."""
    u.stage("SET")
    u.tap(perform.SET_STAGE["SONG"])
    time.sleep(0.3)
    for _ in range(12):
        if name in row(14):
            break
        u.turn("TYPE", 1)
        time.sleep(0.3)
    return name in row(14)


def wait_for(rows, word, secs):
    end = time.time() + secs
    while time.time() < end:
        if any(word in row(n) for n in rows):
            return True
        time.sleep(0.1)
    return False


playing(False)
check(pick(A), "%s in the list" % A)
u.tap("OK")
time.sleep(4)
u.out_of_set()
playing(True)
time.sleep(4)
print("playing:", row(0))
late = r0()[1]
check(pick(B), "%s in the list" % B)
time.sleep(1.5)
t0 = time.time()
if "ready" in row(14):                      # (behind already, from a run before: OK would cut)
    print("behind already (%s)" % row(14))
else:
    u.tap("OK")
    ready = wait_for([14], "ready", 10)   # (or a governor's word over it: 10 s is plenty)
    print("built behind in %.1f s (%s)" % (time.time() - t0, row(14)))
check(r0()[1] - late == 0, "the load behind: late +%d" % (r0()[1] - late))
names = [B, A]
short = [B[:2] + B.split()[-1][:2], A[:2] + A.split()[-1][:2]]   # (names.h's short form: MeQu)
for i in range(6):
    late = r0()[1]
    if i == 0:
        u.tap("OK")                         # OK again: the cut
    else:
        u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS")   # BACK: back (again: forth)
    time.sleep(0.3)
    said = row(14)                          # (what the press said: a cut refused names why)
    got = wait_for([0], short[i % 2], 10)   # (the grid: up to 2 bars at 95 BPM is 5 s; row 0 names the
                                            # list's song: before cut 1 already B)
    time.sleep(3)
    d = r0()[1] - late
    check(got and d <= 1, "cut %d to %s: late +%d   (%s; the press: %s)" % (i + 1, names[i % 2], d, row(0), said.strip()))
    time.sleep(1)
u.out_of_set()
playing(False)
print("PASS" if not fails else "FAILED: " + "; ".join(fails))
