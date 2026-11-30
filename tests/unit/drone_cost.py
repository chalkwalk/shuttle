# SPDX-License-Identifier: MIT
"""drone's cost on the unit by its settings (the owner, 2026-11-30: "drone seems very expensive"):
a new song, drone on T1 alone, the audio's share (row 15) and needed % (row 0) at each setting,
stopped (drone sounds with no notes). A measurement, not pass/fail. Ends stopped, quiet."""
import time
from shuttle import u, r0, r15, new_song, load, finish


def at(tag):
    time.sleep(3)
    a = [r15()[0] for _ in range(5)]
    print("%-28s audio %3d%% (of 5 reads: %s)  needed %3d%%" % (tag, sorted(a)[2], a, r0()[0]), flush=True)


new_song()
u.focus(1)
at("empty song")
load("VOICE", "drone")
at("drone, as loaded")
for choir, stack, breath in ((0, 0, 0), (50, 0, 0), (100, 0, 0), (100, 100, 0), (50, 100, 0), (0, 0, 50), (50, 0, 50)):
    u.set("VOICE", "choir", choir); u.set("VOICE", "stack", stack); u.set("VOICE", "breath", breath)
    at("choir %d stack %d breath %d" % (choir, stack, breath))
finish()
