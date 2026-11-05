# SPDX-License-Identifier: MIT
"""Late blocks and lost voices at a module load while playing: on the loaded set (e.g. after
user_set.py), loads an insert on each track in turn and prints, per load, the late count's
change, lab row 11 (the load's own time: ld all, the last module's split) and row 16 (the late
cause), and the status message (the governor says "late: Tn to N voice(s)"). Argument: the
insert's name (default reverb). Changes the current song. Ends stopped."""
import sys, time
from shuttle import u, row, r0, load, playing, finish

fx = sys.argv[1] if len(sys.argv) > 1 else "reverb"
playing(True); time.sleep(2)
for t in range(1, 6):
    u.focus(t); time.sleep(0.5)
    a = r0()[1]
    try:
        load("INSERT", fx)
    except SystemExit as e:
        print("T%d: %s" % (t, e)); continue
    time.sleep(1.5)
    pct, b, _ = r0()
    print("T%d %s: late +%d at %d%% | %s | %s | %s" % (t, fx, b - a, pct, row(11), " ".join(row(16).split()[:2]), row(14)), flush=True)
finish()
