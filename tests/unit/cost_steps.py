# SPDX-License-Identifier: MIT
"""The real total vs the audio's share, step by step: stopped, playing, then wavetable 8 voices
with a latched 7-note chord on T2-T5. Each step prints: needed % (row 0), audio and screen %
(row 15), overruns/s, late blocks, the panel's max, the lab-seen time of a VOICE turn. Then
page changes with row 16. Changes the current song: start from a new one. Ends stopped."""
import time
from shuttle import u, row, r0, r15, load, latch, playing, finish

CHORD = [0, 4, 7, 11, 14, 17, 21]


def step(tag):
    time.sleep(2)
    t0 = time.time(); tot, late, _ = r0(); b0 = r15()
    time.sleep(3); tot2, late2, _ = r0(); b1 = r15(); dt = time.time() - t0
    u.stage("VOICE"); time.sleep(0.3)
    lat = []; c0 = r15()
    for i in range(6):
        v0 = u.rows().get(9); t1 = time.time(); u.turn("3", -5 if i % 2 == 0 else 5)
        while u.rows().get(9) == v0 and time.time() - t1 < 4: pass
        lat.append(time.time() - t1)
    c1 = r15()
    print("%-12s needed %3d%% (%3d%%) audio %3d%% screen %3d%% | overruns %5.0f/s late %d | panel max %d ms (gaps+%d) | lab-seen %.0f-%.0f ms | %s"
          % (tag, tot, tot2, b1[0], b1[1], (b1[5] - b0[5]) / dt, late2, c1[3], c1[4] - c0[4],
             min(lat) * 1000, max(lat) * 1000, row(14)), flush=True)


playing(False); step("stopped")
playing(True); step("playing")
for t in (2, 3, 4, 5):
    u.focus(t)
    try: load("VOICE", "wavetable")
    except SystemExit as e: print("  load:", e)
    try: u.set("MIX", "voices", 8)
    except SystemExit as e: print("  voices:", e)
    latch(CHORD)
    step("T%d wavetable" % t)
for pg in ("MIX", "SOURCE", "INSERT", "VOICE", "MIX"):
    u.stage(pg); time.sleep(1.5)
    print("page %-7s row 3 %s | row 16 %s" % (pg, row(3), row(16)), flush=True)
finish()
