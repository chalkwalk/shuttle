#!/usr/bin/env python3
"""tools/tinygm.py's font: made, levelled and packed under 100 KB (makefont.py), and every program
and kit key sounds through tsf as the unit plays it (tools/tsfrender.c): finite, heard, not over
6 dB above full scale, a held note's tail gone after its release.
    tinygm_check.py OUTDIR"""
import os, subprocess, sys
import numpy as np

here = os.path.dirname(os.path.abspath(__file__))
tools = os.path.join(here, "..", "..", "tools")
out = sys.argv[1]
sf2, fnt, render = (os.path.join(out, n) for n in ("tiny.sf2", "TINY.FNT", "tsfrender"))
subprocess.run([sys.executable, os.path.join(tools, "tinygm.py"), sf2], check=True, capture_output=True)
subprocess.run([sys.executable, os.path.join(tools, "makefont.py"), sf2, fnt], check=True, capture_output=True)
size = os.path.getsize(fnt)
assert size < 100000, "tiny GM.FNT is %d bytes, over 100 KB" % size
subprocess.run(["cc", "-O2", "-w", "-o", render, os.path.join(tools, "tsfrender.c"), "-lm"], check=True)


def play(prog, drums, lines, secs):
    r = subprocess.run([render, sf2, str(prog), str(drums), str(secs)], input=lines.encode(), capture_output=True, check=True)
    return np.frombuffer(r.stdout, dtype=np.float32).reshape(-1, 2).astype(np.float64)


def db(x):
    return 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)


for p in range(128):
    x = play(p, 0, "0 1.0 40 100\n1.2 1.0 76 100\n", 6.0)
    assert np.isfinite(x).all(), "program %d: not finite" % (p + 1)
    assert db(x[:48000]) > -50 and db(x[57600:105600]) > -50, "program %d: not heard" % (p + 1)
    assert np.abs(x).max() < 2.0, "program %d: peak %.2f" % (p + 1, np.abs(x).max())
    assert db(x[-9600:]) < -60, "program %d: still sounding 3.8 s after its release (%.1f dB)" % (p + 1, db(x[-9600:]))
for k in range(35, 82):
    x = play(0, 1, "0 0.3 %d 100\n" % k, 1.0)
    assert np.isfinite(x).all() and db(x[:24000]) > -50, "kit key %d: not heard" % k
print("PASS: tinygm: %d bytes packed, 128 programs and kit keys 35-81 heard, finite, bounded, released" % size)
