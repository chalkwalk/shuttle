# SPDX-License-Identifier: MIT
"""W14 on the unit (docs/CUJ.md): make a beat. A new song; T1's VOICE `drums`, its SOURCE `lanes`,
PLAY: a beat at once, heard on the interface's inputs 1-2 (the unit; never the mics on 3-4) with
attacks through the bar; lanes' first page is play (rate, gate, accent; the rhythm table next, since
the module pages of 2026-12-06). Stopped,
BACK takes the SOURCE swap back (`-`). Then the same with `wavedrum`. Ends stopped, quiet."""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, new_song, finish, row, load, playing, OUT, TOOLS

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def listen(secs, name):
    """(rms, attacks a second) of inputs 1-2 over secs s"""
    path = os.path.join(OUT, name)
    subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", str(secs),
                    "--wav", path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    w = wave.open(path); sw = w.getsampwidth(); sr = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype={2: np.int16, 4: np.int32}[sw]).reshape(-1, 2)
    x = x.astype(float).mean(axis=1) / 2.0 ** (8 * sw - 1)
    hop = sr // 100                         # 10 ms frames: an attack is a frame 4x louder than the last 50 ms
    e = np.array([np.sqrt((x[i:i + hop] ** 2).mean()) for i in range(0, len(x) - hop, hop)])
    hits = sum(1 for i in range(5, len(e)) if e[i] > 0.003 and e[i] > 4 * e[i - 5:i].mean())
    return float(np.sqrt((x ** 2).mean())), hits / secs


def back():
    u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(0.8)


new_song()
for kit in ("drums", "wavedrum"):
    u.focus(1); load("VOICE", kit); load("SOURCE", "lanes")
    check("%s: SOURCE lanes, VOICE %s" % (kit, kit), "lanes" in row(1) and kit in row(3), row(1) + " | " + row(3))
    cells = u.cells()
    check("%s: lanes' first page, play" % kit,
          all(any(k.startswith(n) for k in cells) for n in ("rate", "gate", "accent")), sorted(cells))
    playing(True); time.sleep(1.0)
    rms, rate = listen(4, "lanes_beat-%s.wav" % kit)
    check("%s: a beat heard at once" % kit, rms > 0.003 and rate >= 2, "rms %.4f, %.1f attacks/s" % (rms, rate))
    playing(False); time.sleep(0.5)
    back()
    check("%s: BACK, the SOURCE swap taken back" % kit, "lanes" not in row(1), row(1) + " | " + row(14))

finish()
print(("PASS" if not fails else "FAIL") + ": lanes_beat" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
