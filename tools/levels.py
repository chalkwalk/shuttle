#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""How loud each engine is at its defaults, rendered by deskrack: the loudest 400 ms, K-weighted
(the "momentary loudness" of ITU-R BS.1770, which treats a held chord and a struck bell alike).

  make work/host/deskrack && python3 tools/levels.py [--engines a,b]

The target and the trims it suggests are in docs/LEVELS.md."""
import argparse, os, subprocess, sys, tempfile, wave
import numpy as np
from scipy import signal

ENGINES = "polysaw,wavetable,fm2,fm,acid,modal,mallet,pluck,drums,macro,gm,drone,wind,rain,surf,fire,organism,weather,blow,chiptune,pd,wavedrum,terrain,speech"
DRUM_NOTES = [36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47]       # C kick .. B top tom: drums.cpp's map
PITCHED = [[36], [48], [60], [72], [84], [60, 64, 67]]
RATE = 48000


def kweight(x):
    # BS.1770's two stages at 48 kHz: a shelf, then a high-pass.
    x = signal.lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285],
                       [1, -1.69065929318241, 0.73248077421585], x, axis=0)
    return signal.lfilter([1, -2, 1], [1, -1.99004745483398, 0.99007225036621], x, axis=0)


def render(engine, notes, sets=()):
    with tempfile.NamedTemporaryFile(suffix=".wav") as f:
        cmd = ["work/host/deskrack", "-s", "voice=" + engine, "-n", ",".join(map(str, notes)),
               "-t", "1.5", "-l", "2.5"]
        for s in sets:
            cmd += ["-v", s]
        subprocess.run(cmd + [f.name], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        with wave.open(f.name) as w:
            n, ch, sw = w.getnframes(), w.getnchannels(), w.getsampwidth()
            raw = w.readframes(n)
    a = np.frombuffer(raw, {2: "<i2", 4: "<i4"}[sw]).reshape(-1, ch).astype(float) / (2 ** (8 * sw - 1))
    return a


def lufs(a):
    """The loudest 400 ms window, stepped by 100 ms, in LUFS."""
    k = kweight(a)
    p = (k ** 2).sum(axis=1)
    c = np.concatenate(([0], np.cumsum(p)))
    win, hop = int(0.4 * RATE), int(0.1 * RATE)
    if len(p) < win:
        return -99.0
    e = (c[win::hop] - c[:-win:hop]) / win
    return -0.691 + 10 * np.log10(e.max() + 1e-12)


def peak(a):
    return 20 * np.log10(np.abs(a).max() + 1e-9)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engines", default=ENGINES)
    ap.add_argument("-v", action="append", default=[], help="a deskrack -v setting")
    a = ap.parse_args()
    print("%-10s %6s %6s %6s %6s %6s %6s %6s   %s" % ("engine", "C2", "C3", "C4", "C5", "C6", "mean", "chord", "peak dBFS"))
    for e in a.engines.split(","):
        if e in ("drums", "wavedrum"):
            r = [(n, render(e, [n], a.v)) for n in DRUM_NOTES]
            print("%-10s %s  peak %.1f" % (e, " ".join("%d:%.1f" % (n, lufs(x)) for n, x in r),
                                         max(peak(x) for _, x in r)))
            continue
        r = [render(e, n, a.v) for n in PITCHED]
        l = [lufs(x) for x in r]
        print("%-10s %s %6.1f %6.1f   %.1f" % (e, " ".join("%6.1f" % x for x in l[:5]), sum(l[:5]) / 5, l[5],
                                              max(peak(x) for x in r)))


if __name__ == "__main__":
    main()
