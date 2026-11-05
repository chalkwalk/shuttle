# SPDX-License-Identifier: MIT
"""Late blocks per page change, on whatever set is loaded (e.g. after user_set.py): 30 page
changes across the tracks while playing; prints where the late counter moved. Ends stopped."""
import time
from shuttle import u, row, playing, finish

playing(True); time.sleep(2)
l0 = u.state()["late"]; hits = []
seq = [(1, "SOURCE"), (2, "VOICE"), (3, "MFX"), (4, "VOICE"), (5, "MIX"), (1, "VOICE")]
for i in range(30):
    t, s = seq[i % len(seq)]
    a = u.state()["late"]
    u.focus(t); u.stage(s); time.sleep(1.0)
    b = u.state()["late"]
    if b != a:
        hits.append("T%d %s (+%d) %s" % (t, s, b - a, row(16)))
print("late %d -> %d over 30 page changes; at:\n  %s" % (l0, u.state()["late"], "\n  ".join(hits) or "none"))
print(row(15), "|", row(16))
finish()
