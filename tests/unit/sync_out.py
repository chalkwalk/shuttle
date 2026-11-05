# SPDX-License-Identifier: MIT
"""SYNC OUT on the unit (2026-11-24): the pulses stay off the line outs, the music stays on them.

  O1  clk out off: a 543.2109 Hz tone into AUX output 1, through T1's `aux`, is on line out L only.
  O2  clk out SYNC, playing: both line outs carry the tone (mono, about half), and no pulse. The
      pulses go to the left DAC, which SYNC OUT's routing sends to the headphone jack's tip alone
      (Sonicware's V2 manual supplement 6.3); the line outs are recorded on inputs 1-2.
  O3  switching clk out to SYNC and back: the codec answers (no "did not answer") and no block is
      late (back-to-back I2C writes hung every other one before; sdk/audio_hw.h).

Not in the suite: it switches SYNC OUT, the headphone jack's tip, where pulses are loud
(HANDOFF section 4). Run it only with the user's OK and no headphones worn:
    SYNC_OUT_OK=1 python3 tests/unit/sync_out.py
Uses a new song; ends stopped with clk out off.
"""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, load, playing, row, r0, TOOLS, OUT
import listen, perform

if os.environ.get("SYNC_OUT_OK") != "1":
    raise SystemExit("sync_out switches SYNC OUT (the headphones' tip): set SYNC_OUT_OK=1 with the user's OK")
HZ = 543.2109
fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def rec(tag, secs=4):
    w = os.path.join(OUT, "sync_out-%s.wav" % tag)
    t = subprocess.Popen([sys.executable, os.path.join(TOOLS, "aux_play.py"), "--tone", "%s,0" % HZ,
                          "--seconds", str(secs + 2), "--db", "-20"])
    time.sleep(0.5)
    subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", str(secs),
                    "--wav", w], stdout=subprocess.DEVNULL, check=True)
    t.wait()
    x, fs = listen.read_wav(w)
    res = []
    for c in (0, 1):
        m = x[:, c] - x[:, c].mean()
        n = np.arange(len(m))
        a = np.c_[np.sin(2 * np.pi * HZ * n / fs), np.cos(2 * np.pi * HZ * n / fs)]
        k = np.linalg.lstsq(a, m, rcond=None)[0]
        r = m - a @ k
        res.append((float(np.hypot(*k)), float(np.abs(r).max())))   # (the tone's level, the rest's peak)
    return res


def clk_out(want):
    u.set("SET", "clk out", want, first=1 if want == "SYNC" else -1)
    got = u.cells().get("clk out", ("", "?"))[1]
    msg = row(14)
    u.out_of_set()
    return got, msg


os.makedirs(OUT, exist_ok=True)
new_song()
u.focus(1); load("VOICE", "aux")
(l, lr), (r, rr) = rec("off")
check("O1 clk out off: the tone on line out L only", l > 0.02 and r < 0.005 and max(lr, rr) < 0.02,
      "L %.3f R %.3f, rest %.3f %.3f" % (l, r, lr, rr))
late0 = r0()[1]
try:
    got, msg = clk_out("SYNC")
    check("O3 clk out SYNC: the codec answered", got == "SYNC" and "did not answer" not in msg, "%s | %s" % (got, msg))
    time.sleep(1.0)
    perform.transport(u); time.sleep(1.0)
    (l, lr), (r, rr) = rec("sync")
    playing(False)
    check("O2 SYNC OUT, playing: the tone on both line outs", l > 0.02 and r > 0.02 and abs(l - r) < 0.3 * l,
          "L %.3f R %.3f" % (l, r))
    check("O2 SYNC OUT, playing: no pulse on the line outs", max(lr, rr) < 0.02, "rest %.3f %.3f" % (lr, rr))
finally:
    got, msg = clk_out("off")
check("O3 clk out off again: the codec answered", got == "off" and "did not answer" not in msg, "%s | %s" % (got, msg))
check("O3 no late block from the switches", r0()[1] == late0, "late %d -> %d" % (late0, r0()[1]))
finish()
print(("FAIL: " + "; ".join(fails)) if fails else "PASS: sync_out", flush=True)
sys.exit(1 if fails else 0)
