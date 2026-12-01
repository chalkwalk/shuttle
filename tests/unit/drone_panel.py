# SPDX-License-Identifier: MIT
"""The panel with drones near the top (the owner's five drones at 88 %, 2026-11-30: the panel
10.8 s behind and no governor cut): a new song, drone on T1-T5 (choir 100, stack 100, breath 50),
then N inserts (arguments: N, default 1, and the insert, default chorus). Turns encoder 3 on
VOICE in bursts and prints the panel's ui avg/max (max: the last 8-16 s) and row 14 (the governor
says "slow panel: no voice to cut" when it has nothing to end). A measurement, not pass/fail.
PLAY=1 runs the transport for the turns. Ends stopped, quiet."""
import os, sys, time
from shuttle import u, row, r15, load, new_song, finish, playing

NREVERB = int(sys.argv[1]) if len(sys.argv) > 1 else 1
FX = sys.argv[2] if len(sys.argv) > 2 else "chorus"


def show(tag):
    b = r15()
    print("%-24s %s | a%d ui avg %d max %d | %s | %s" % (tag, row(0), b[0], b[2], b[3], row(14), row(11).split(" v")[-1]), flush=True)


new_song()
for t in range(1, 6):
    u.focus(t)
    load("VOICE", "drone")
    for name, v in (("choir", 100), ("stack", 100), ("breath", 50)):
        try: u.set("VOICE", name, v)
        except SystemExit as e: print("  %s:" % name, e)
    time.sleep(1.5); show("T%d drone" % t)
for t in range(1, 1 + NREVERB):
    u.focus(t)
    try: load("INSERT", FX); time.sleep(4); show("T%d %s" % (t, FX))
    except SystemExit as e: print("  %s:" % FX, e)
if os.environ.get("PLAY"):                     # PLAY=1: the transport running (the floor skips downbeats)
    playing(True)
u.focus(5); u.stage("VOICE"); time.sleep(20)    # (two windows of the ui max: none with the load in it)
show("settled")
for gap in (0.5, 0.25):
    for i in range(16): u.turn("3", -3 if i % 2 == 0 else 3); time.sleep(gap)
    time.sleep(1); show("turns gap %.2f" % gap)
finish()
