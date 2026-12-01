# SPDX-License-Identifier: MIT
"""Does KEEP stop the music? A new song, wavetable holding a chord (latched) on T1, playing; the
interface's inputs 1-2 (the unit; never the mics on 3-4) recorded while KEEP saves. Prints each
gap: a run of near-silence inside the chord (over 0.5 ms below -60 dBFS), its time and length.
The music froze on a save (the user, 2026-11-21): KEEP playing now writes the file at the stop.
PASS (W12): sound throughout, no gap, and once stopped the song is saved (no `*` on row 0)."""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, row, load, latch, playing, new_song, finish, OUT, TOOLS

new_song()
u.focus(1); load("VOICE", "wavetable")
playing(True); latch([0, 4, 7, 11]); time.sleep(2)
path = os.path.join(OUT, "keep_gap.wav")
p = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "6",
                      "--wav", path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1.5)
u.down("KEEP"); time.sleep(0.5); u.up("KEEP")           # (a save is a hold: 2026-12-01)
time.sleep(1.0)
said = row(14)
p.wait()
w = wave.open(path); sr = w.getframerate()
sw = w.getsampwidth()
x = np.frombuffer(w.readframes(w.getnframes()), dtype={2: np.int16, 4: np.int32}[sw]).reshape(-1, 2).astype(float) / 2.0 ** (8 * sw - 1)
a = np.abs(x).max(axis=1)
quiet = a < 1e-3
gaps, i, n = [], 0, len(a)
lo, hi = int(0.3 * sr), n - int(0.3 * sr)
while i < n:
    if quiet[i]:
        j = i
        while j < n and quiet[j]: j += 1
        if j - i > sr * 0.0005 and i > lo and j < hi:
            gaps.append((i / sr, (j - i) / sr * 1000))
        i = j
    else:
        i += 1
print("level: rms %.4f; said: %s" % (float(np.sqrt((x ** 2).mean())), said))
print("gaps: " + (", ".join("at %.3f s %.1f ms" % g for g in gaps) if gaps else "none"))
playing(False); time.sleep(3)
top = row(0)
print("stopped:", row(14), "|", top)
rms = float(np.sqrt((x ** 2).mean()))
finish()
bad = [w for w, b in (("silent", rms < 0.002), ("gaps", gaps), ("unsaved after the stop", "*" in top.split()[0])) if b]
print("PASS: keep_gap" if not bad else "FAIL: keep_gap " + ", ".join(bad))
