# SPDX-License-Identifier: MIT
"""seq's first take on the unit (PLAN 2.4): a new song, T1 wavetable from an empty seq, playing;
REC waits for the grid and the take begins on it; a few keys, REC ends it with its bar; the
length (row 14's word and the SOURCE page's length) shows the bars recorded, and the loop plays
on. Uses a new song."""
import time
from shuttle import u, down, up, playing, new_song, finish, row


def tap(n, hold=0.15):
    down(n); time.sleep(hold); up(n)


new_song(); u.focus(1)
u.load("VOICE", "wavetable"); u.load("SOURCE", "seq"); time.sleep(0.5)
playing(True); time.sleep(1.0)
u.tap("REC"); print("REC:", row(14), flush=True)
time.sleep(2.0)                             # the grid (a bar) has come
for n in (12, 16, 19, 24):                  # four notes about half a second apart
    tap(n); time.sleep(0.35)
    print("   ", row(14), flush=True)
time.sleep(1.5)                             # into the next bar or so
u.tap("REC"); print("REC:", row(14), flush=True)
time.sleep(3)
print("after:", row(14), "| length", u.cells().get("length"), flush=True)
u.stage("SOURCE"); time.sleep(0.5)
c = u.find("SOURCE", "length"); print("SOURCE length:", c.get("length"), flush=True)
finish()
