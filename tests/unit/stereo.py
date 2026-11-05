# SPDX-License-Identifier: MIT
"""The stereo image on the unit (2026-11-24): left is left. The DMA's even word is the codec's right
channel; audio_hw.h swaps the words once each way, so apps fill and read (left, right). Before
that every pan was mirrored (as in the stock firmware) and AUX came through right only because it
was swapped twice. The line outs are recorded on inputs 1-2 (LINE OUT L on 1, R on 2, the user).

  P1  T1 `aux`, a 543.2109 Hz tone into AUX IN on both sides, MIX pan -100: LINE OUT L only.
  P2  pan +100: LINE OUT R only.
  P3  pan 0, the tone on AUX IN's left only (output 1, the tip): LINE OUT L only.

Uses a new song; leaves pan at 0; ends stopped.
"""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, load, TOOLS, OUT
import listen

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def hear(tag, tone):
    t = subprocess.Popen([sys.executable, os.path.join(TOOLS, "aux_play.py"), "--tone", tone,
                          "--seconds", "4", "--db", "-20"])
    time.sleep(0.8)
    w = os.path.join(OUT, "stereo-%s.wav" % tag)
    subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "2",
                    "--wav", w], stdout=subprocess.DEVNULL, check=True)
    t.wait()
    x, fs = listen.read_wav(w)
    return float(np.abs(x[:, 0]).max()), float(np.abs(x[:, 1]).max())


os.makedirs(OUT, exist_ok=True)
new_song()
u.focus(1); load("VOICE", "aux")
u.set("MIX", "pan", -100)
l, r = hear("left", "543.2109")
check("P1 pan -100: LINE OUT L only", l > 0.02 and r < 0.1 * l, "L %.3f R %.3f" % (l, r))
u.set("MIX", "pan", 100)
l, r = hear("right", "543.2109")
check("P2 pan +100: LINE OUT R only", r > 0.02 and l < 0.1 * r, "L %.3f R %.3f" % (l, r))
u.set("MIX", "pan", 0)
l, r = hear("auxl", "543.2109,0")
check("P3 AUX IN's left: LINE OUT L only", l > 0.02 and r < 0.1 * l, "L %.3f R %.3f" % (l, r))
finish()
print(("FAIL: " + "; ".join(fails)) if fails else "PASS: stereo", flush=True)
sys.exit(1 if fails else 0)
