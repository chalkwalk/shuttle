# SPDX-License-Identifier: MIT
"""Load to a target and look at the panel there (PERFORMANCE_REVIEW hoop 10): on the current
song, while playing, each track in turn gets wavetable, 8 voices and a latched 7-note chord, plus
an insert, until row 0 reads >= TARGET % (argument, default 88). Then turns encoder 3 on VOICE,
in bursts, and prints the panel's ui avg/max and the overruns. NOSTOP=1 leaves it playing (to
stack another scenario on it). Changes the current song: start from a new one."""
import os, sys, time
from shuttle import u, row, r0, r15, load, latch, playing, finish

TARGET = int(sys.argv[1]) if len(sys.argv) > 1 else 88
CHORD = [0, 4, 7, 11, 14, 17, 21]


def show(tag):
    b = r15()
    print("%-22s %s | ov %d | ui max %d | %s" % (tag, row(0), b[5], b[3], row(14)), flush=True)


playing(True); show("start")
for t in range(1, 6):
    if r0()[0] >= TARGET:
        break
    u.focus(t)
    load("VOICE", "wavetable")
    try: u.set("MIX", "voices", 8)
    except SystemExit as e: print("  voices:", e)
    latch(CHORD); time.sleep(1.5); show("T%d wavetable chord" % t)
    if r0()[0] >= TARGET:
        break
    for fx in ("reverb", "resonator", "tape"):
        try:
            t0 = time.time(); load("INSERT", fx); show("T%d %s %.1fs" % (t, fx, time.time() - t0)); break
        except SystemExit as e: print("  insert %s:" % fx, e)
u.stage("VOICE"); time.sleep(0.5)
for gap in (0.25, 0.1):
    c0 = r15()
    for i in range(20): u.turn("3", -5 if i % 2 == 0 else 5); time.sleep(gap)
    time.sleep(1); c1 = r15(); show("turns gap %.2f" % gap)
    print("   ui avg %d ms, meant gaps +%d" % (c1[2], c1[4] - c0[4]))
if not os.environ.get("NOSTOP"):
    finish()
