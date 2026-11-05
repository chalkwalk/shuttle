# SPDX-License-Identifier: MIT
"""Note onsets in a recorded wav (e.g. from listen.py --wav): prints the intervals between
attacks in ms, to check a sequencer's or clock's timing by ear's proxy. Needs no unit.
    python3 tests/unit/onsets.py take1.wav [take2.wav ...]"""
import sys, wave
import numpy as np

for f in sys.argv[1:]:
    w = wave.open(f); n = w.getnframes(); sr = w.getframerate(); ch = w.getnchannels(); sw = w.getsampwidth()
    x = np.frombuffer(w.readframes(n), dtype={2: np.int16, 4: np.int32}[sw]).reshape(-1, ch)[:, 0].astype(float)
    env = np.abs(x); k = int(sr * 0.002); env = np.convolve(env, np.ones(k) / k, 'same')
    th = 0.3 * env.max(); on = []; last = -1e9
    for i in np.flatnonzero((env[1:] >= th) & (env[:-1] < th)):
        if i - last > 0.055 * sr: on.append(i); last = i
    d = np.diff(on) / sr * 1000
    print(f.split('/')[-1], 'intervals ms:', ' '.join('%.0f' % v for v in d[:16]))
