# SPDX-License-Identifier: MIT
"""A MIDI source's cost: lab row 13's m (the SOURCE slot over all tracks, peak, tenths of a %
of a block) and row 0's needed %, playing, for nothing, 1-3 seqs; then a new song with hold
in SOURCE (a latched chord) and euclid in MIDI FX on 1-3 tracks. Uses two new songs. Argument: a tag for the lines."""
import re, sys, time
from shuttle import u, hold, playing, new_song, finish

tag = sys.argv[1] if len(sys.argv) > 1 else ""


def show(what):
    time.sleep(2); ms, tot = [], []
    for _ in range(6):
        r = u.rows(); a = re.search(r"slot m(\d+)", r.get(13, "")); b = re.search(r"(\d+)% late", r.get(0, ""))
        if a: ms.append(int(a[1]))
        if b: tot.append(int(b[1]))
        time.sleep(0.5)
    print("%-6s %-22s sources %5.1f %% of a block (peak)   needed %3d %%"
          % (tag, what, max(ms) / 10, max(tot)), flush=True)


new_song(); playing(True); show("nothing")
for t in (1, 2, 3):
    u.focus(t); u.load("SOURCE", "seq"); show("%d seq" % t)
new_song(); playing(True); show("nothing")
for t in (1, 2, 3):
    u.focus(t); u.load("MFX", "euclid"); hold([0, 4, 7]); show("%d hold + euclid, chord held" % t)
finish()
