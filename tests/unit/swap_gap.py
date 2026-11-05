# SPDX-License-Identifier: MIT
"""Is a module load heard? In a new song, wavetable holds a chord (latched) on T1 while playing;
the interface's inputs 1-2 (the unit; never the mics on 3-4) are recorded while an insert is
loaded, swapped and removed. Prints each gap found: a run of near-silence inside the chord
(over 0.5 ms below -60 dBFS), with its time and length. Argument: the insert (default drive)."""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, row, load, latch, playing, new_song, finish, OUT, TOOLS

fx = sys.argv[1] if len(sys.argv) > 1 else "drive"
new_song()
u.focus(1); load("VOICE", "wavetable")
playing(True); latch([0, 4, 7, 11]); time.sleep(2)
path = os.path.join(OUT, "swap_gap.wav")
p = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "8",
                      "--wav", path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1.5)
t0 = time.time(); load("INSERT", fx); t1 = time.time() - t0
time.sleep(2.5)
p.wait()
w = wave.open(path); sr = w.getframerate()
sw = w.getsampwidth()                       # listen.py writes 32-bit now
x = np.frombuffer(w.readframes(w.getnframes()), dtype={2: np.int16, 4: np.int32}[sw]).reshape(-1, 2).astype(float) / 2.0 ** (8 * sw - 1)
a = np.abs(x).max(axis=1)
quiet = a < 1e-3
gaps, i, n = [], 0, len(a)
lo, hi = int(0.3 * sr), n - int(0.3 * sr)          # inside the take
while i < n:
    if quiet[i]:
        j = i
        while j < n and quiet[j]: j += 1
        if j - i > sr * 0.0005 and i > lo and j < hi:
            gaps.append((i / sr, (j - i) / sr * 1000))
        i = j
    else:
        i += 1
print("level: rms %.4f, the load took %.1f s of lab time" % (float(np.sqrt((x ** 2).mean())), t1))
print("gaps: " + (", ".join("at %.3f s %.1f ms" % g for g in gaps) if gaps else "none"))
print(row(0), "|", row(4))
finish()
