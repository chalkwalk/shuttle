# SPDX-License-Identifier: MIT
"""The panel's velocity on the unit (GOALS P12): a new song, T1 wavetable, stopped. A chord of three
keys at `key vel` 100, recorded from inputs 1-2 only (tools/listen.py; 3-4 are microphones), then the
set's list `key vel` turned down to about 30 and the chord again: quieter. `key vel` set back to 100
after (it is one of Shuttle's settings, SET.CFG). Prints PASS or the failures."""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, load, chord, TOOLS, OUT

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


sys.path.insert(0, TOOLS)
import listen                                # noqa: E402


def take(tag):
    """the chord, recorded: its loudest 20 ms in dBFS"""
    wav = os.path.join(OUT, "key_vel_%s.wav" % tag)
    rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "3",
                            "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.8)
    chord([0, 4, 7], 0.4)
    rec.wait(timeout=20)
    x, rate = listen.read_wav(wav)
    w = int(0.02 * rate)
    rms = [float(np.sqrt(np.mean(x[k:k + w] ** 2))) for k in range(0, len(x) - w, w)]
    return 20 * np.log10(max(max(rms) if rms else 0.0, 1e-9))


def key_vel(want):
    """the set's list `key vel` turned to `want` (read back); out of the set after"""
    c = u.find("SET MIX", "key vel")
    if not c:
        raise SystemExit("no key vel on the set's list")
    enc = c["key vel"][0]
    for _ in range(12):
        v = round(float(u.cells()["key vel"][1].split()[0]))
        if v == want:
            break
        u.turn(enc, max(-10, min(10, want - v))), time.sleep(0.3)
    v = round(float(u.cells()["key vel"][1].split()[0]))
    u.out_of_set(), time.sleep(0.3)
    return v


new_song()
u.focus(1); load("VOICE", "wavetable")
time.sleep(0.5)
check("key vel 100 at first", key_vel(100) == 100, "")
loud = take("100")
got = key_vel(30)
check("key vel turned down", abs(got - 30) <= 5, got)
soft = take("30")
print("     the chord: %.1f dBFS at 100, %.1f dBFS at %d" % (loud, soft, got), flush=True)
check("it sounds at 100", loud > -40, "%.1f dBFS" % loud)
check("quieter at %d" % got, soft < loud - 3, "%.1f < %.1f - 3" % (soft, loud))
check("key vel back to 100", key_vel(100) == 100, "")
finish()
print(("PASS" if not fails else "FAIL") + ": key_vel" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
