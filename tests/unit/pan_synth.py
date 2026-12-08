# SPDX-License-Identifier: MIT
"""Left is left, with only the unit's output on the interface's inputs 1-2 (L on 1, R on 2): a held
note on T1's VOICE `wavetable`, MIX pan -100 then +100, recorded each time. stereo.py checks the
same with a tone into AUX IN, which needs the interface's outputs cabled there too; this one
doesn't (2026-12-07: the headphone out on inputs 1-2, AUX IN not fed).

  N1  pan -100: input 1 only.
  N2  pan +100: input 2 only.

Uses a new song; leaves pan at 0; ends stopped.
"""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, down, up, new_song, finish, load, TOOLS, OUT
import listen

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def hear(tag):
    w = os.path.join(OUT, "pan_synth-%s.wav" % tag)
    rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "2",
                            "--wav", w], stdout=subprocess.DEVNULL)
    time.sleep(0.3)
    down(12); time.sleep(1.2); up(12)
    rec.wait(timeout=30)
    x, fs = listen.read_wav(w)
    return float(np.abs(x[:, 0]).max()), float(np.abs(x[:, 1]).max())


os.makedirs(OUT, exist_ok=True)
new_song()
u.focus(1); load("VOICE", "wavetable"); time.sleep(0.5)
u.set("MIX", "pan", -100); time.sleep(0.3)
l, r = hear("left")
check("N1 pan -100: input 1 (L) only", l > 0.02 and r < 0.1 * l, "L %.3f R %.3f" % (l, r))
u.set("MIX", "pan", 100); time.sleep(0.3)
l, r = hear("right")
check("N2 pan +100: input 2 (R) only", r > 0.02 and l < 0.1 * r, "L %.3f R %.3f" % (l, r))
u.set("MIX", "pan", 0)
finish()
print(("FAIL: " + "; ".join(fails)) if fails else "PASS: pan_synth", flush=True)
sys.exit(1 if fails else 0)
