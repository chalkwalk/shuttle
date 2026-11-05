# SPDX-License-Identifier: MIT
"""vary in MIDI FX: a new song, T1 wavetable, vary loaded; a chord latched with chance 0 (the
VOICE slot's cost, lab row 13's e, stays at the engine's idle: no notes through), then chance 100
with every note ratcheting (notes through), and a screenshot of the MIDI FX page. Uses a new song."""
import re, time
from shuttle import u, latch, playing, new_song, finish, row, OUT
import lab


def voice(what):
    best = 0
    for _ in range(8):
        m = re.search(r"slot m\d+ e(\d+)", row(13))
        best = max(best, int(m[1])) if m else best
        time.sleep(0.25)
    print("%-34s voice %4.1f %% | %s | %s" % (what, best / 10, row(0), row(14)), flush=True)
    return best


new_song(); u.focus(1)
u.load("VOICE", "wavetable"); time.sleep(0.5)
u.load("MFX", "vary"); time.sleep(1.5)
playing(True)
u.set("MFX", "chance", 0, tol=2)
latch([12, 16, 19]); time.sleep(1)
none = voice("vary chance 0, chord latched")
u.tap("OK"); time.sleep(0.8)
u.set("MFX", "chance", 100, tol=2)
u.set("MFX", "repeat", 100, tol=2)
latch([12, 16, 19]); time.sleep(1)
some = voice("vary chance 100, repeat 100")
u.stage("MFX"); time.sleep(1.5)
lab.shot(u.port, OUT + "/mfx_vary.png")
print("shot:", OUT + "/mfx_vary.png")
print("PASS" if some > none + 20 else "FAIL", ": voice %d with notes, %d without" % (some, none))
finish()
