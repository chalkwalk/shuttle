# SPDX-License-Identifier: MIT
"""euclid in MIDI FX: a new song, T1 wavetable, a chord latched on the keys, then euclid in
MIDI FX (its rhythm over the chord), playing; the VOICE slot's cost (lab row 13's e) shows
notes coming, and a screenshot of the MIDI FX page (its rings). Uses a new song."""
import re, time
from shuttle import u, latch, playing, new_song, finish, row, OUT
import lab


def voice(what):
    best = 0
    for _ in range(8):
        m = re.search(r"slot m\d+ e(\d+)", row(13))
        best = max(best, int(m[1])) if m else best
        time.sleep(0.25)
    print("%-30s voice %4.1f %% | %s | %s" % (what, best / 10, row(0), row(14)), flush=True)


new_song(); u.focus(1)
u.load("VOICE", "wavetable"); time.sleep(0.5)
playing(True); latch([12, 16, 19]); time.sleep(1); voice("chord latched, no MIDI FX")
u.load("MFX", "euclid"); time.sleep(2); voice("euclid in MIDI FX")
u.stage("MFX"); time.sleep(1.5)
lab.shot(u.port, OUT + "/mfx_euclid.png")
print("shot:", OUT + "/mfx_euclid.png")
finish()
