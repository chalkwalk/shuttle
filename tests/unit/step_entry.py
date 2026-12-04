# SPDX-License-Identifier: MIT
"""E1, E3 and E4 on the unit (docs/ux/PLAN.md 10.3, CUJ.md): a phrase entered step by step, stopped. A new song,
seq on T1's SOURCE, its step page, REC lit: a key writes step 1, a chord step 2, encoder 1 moves past
step 3 (a rest), a key step 4; REC again (unlit), then a key only sounds (E4: audition). The result
is read from outside: T1's MIDI out on `source` sends what the seq plays, so a bar played must bring
those notes in that order: one, three together, a gap, one, and nothing of the auditioned key.
Then E3: the edit page's length (encoder 4) doubled and halved back, read from the screen.
Uses a new song; ends stopped.
"""
import sys, time
from perform import STAGE
from shuttle import u, new_song, finish, row, playing, load, K, capture, messages, notes
import perform

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


new_song()
u.focus(1); load("VOICE", "wavetable")
load("SOURCE", "seq")
u.play([0, [4, 7, 11], None, 2])            # C, a chord E G B, a rest, D (semitones above C3)
u.key(K[9], 0.2)                            # REC unlit now: A auditioned, not written
u.set("MIX", "midi out", "source")
u.set("MIX", "out ch", 2)
u.out_of_set()
bpm = u.state()["bpm"]
bar = 4 * 60.0 / bpm
t0 = time.time()
# 0.75 of a bar: the five notes come in its first quarter; the window starts when PLAY's press
# returns, a little after the bar did, so 0.95 took in the loop's first note again (2026-11-23)
m = messages(capture(bar * 0.75, lambda: perform.transport(u)))
playing(False)
on, _ = notes(m, 2)
pitches = [x[1] for x in on]
print("     notes out:", pitches, flush=True)
check("five notes in the bar", len(on) == 5, len(on))
if len(on) == 5:
    base = pitches[0]
    rel = [p - base for p in pitches]
    check("C, then E G B together, then D", rel[0] == 0 and sorted(rel[1:4]) == [4, 7, 11] and rel[4] == 2, rel)
check("the auditioned A not written", not any(p - (pitches[0] if pitches else 0) == 9 for p in pitches), pitches)
# E3: the phrase's length on the edit page's encoder 4: up doubles (the steps copied on), down halves
c = u.find("SOURCE", "kind")                # (seq's own page has a length too, the take's (8302496):
for _ in range(8):                          # the edit page is the one with kind beside it)
    if "kind" in c and "length" in c:
        break
    u.tap(STAGE["SOURCE"]); time.sleep(0.15); c = u.cells()
n0 = c["length"][1]
u.turn(c["length"][0], 1); time.sleep(0.4)
n1 = u.cells().get("length", ("", "?"))[1]
u.turn(c["length"][0], -1); time.sleep(0.4)
n2 = u.cells().get("length", ("", "?"))[1]
try:
    ok = float(n1.split()[0]) == 2 * float(n0.split()[0]) and n2 == n0
except ValueError:
    ok = False
check("E3: encoder 4 doubles the length, and halves it back", ok, "%s -> %s -> %s" % (n0, n1, n2))
u.set("MIX", "midi out", "keys")
u.set("MIX", "out ch", 1)
finish()
print(("PASS" if not fails else "FAIL") + ": step_entry" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
