# SPDX-License-Identifier: MIT
"""A3 on the unit (docs/ux/PLAN.md 10.5, CUJ.md): another track's output recorded onto a free
track. A new song; drone on T1 (it sounds with no keys: hold's set is silent while stopped); a looper on T2 with `from` T1; REC (stopped:
a free take), 2 s, REC: it plays. Then, read from outside on inputs 1-2 only (tools/listen.py; 3-4
are microphones and are never kept): T1 muted now, the take alone must sound (within 12 dB of the
two together); T2 muted too, silence (under -50 dBFS): what sounded was T2's take of T1. Then
A9: a looper on T3 from T1, `start` at -36 dB, T1 quiet: REC arms and waits; a key on T1 begins the take. Ends stopped and
quiet, the mutes taken back.

    looper_from.py          `from` T1 (A3)
    looper_from.py set      `from` the set (A8: the other tracks' sum, before the sends' returns)
"""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, load, chord, TOOLS, OUT
import lab_tracks

fails = []
FROM = "set" if sys.argv[1:] == ["set"] else "T1"
NAME = "looper_from" + ("_set" if FROM == "set" else "")


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def mute_now(t):
    """the SET face latched, the track's low black key once (stopped there is no grid to wait for:
    each tap acts, and a second quick one would take it back), back to SOUND"""
    u.latch(); time.sleep(0.3)
    u.key(lab_tracks.track_key(t)); time.sleep(0.6)
    u.latch(); time.sleep(0.3)


new_song()
u.focus(1); load("VOICE", "drone"); time.sleep(4.0)       # (its swell in: up to 4 s)
u.focus(2); load("VOICE", "looper")
u.set("VOICE", "from", FROM)
check("from " + FROM, u.cells().get("from", ("", ""))[1] == FROM, str(u.cells().get("from")))
u.tap("REC"); time.sleep(2.0)
u.tap("REC"); time.sleep(0.5)
check("the take kept, dubbing on", "DUB" in row(14), row(14))
u.tap("REC"); time.sleep(0.3)               # (the dub ended: it plays)

wav = os.path.join(OUT, NAME + ".wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "16",
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(2.0)
t0 = time.time()
win = {}
time.sleep(2.0); win["both"] = (0.2, time.time() - t0)
mute_now(1); a = time.time() - t0; time.sleep(2.5); win["T1 muted: the take"] = (a + 0.3, time.time() - t0)
mute_now(2); a = time.time() - t0; time.sleep(2.5); win["T1 and T2 muted"] = (a + 0.5, time.time() - t0)
rec.wait(timeout=30)

sys.path.insert(0, TOOLS)
import listen                                # noqa: E402
x, rate = listen.read_wav(wav)


def db(a, b):
    seg = x[int((a + 2.0) * rate):int((b + 2.0) * rate)]
    return 20 * np.log10(max(float(np.sqrt(np.mean(seg ** 2))) if len(seg) else 0.0, 1e-9))


both, take, none = (db(*win[k]) for k in ("both", "T1 muted: the take", "T1 and T2 muted"))
print("     both %.1f, the take %.1f, both muted %.1f dBFS" % (both, take, none), flush=True)
check("T1 and its take sound", both > -40, "%.1f dBFS" % both)
check("T1 muted: its take sounds on T2", take > both - 12 and take > -45, "%.1f dBFS (both %.1f)" % (take, both))
check("T2 muted too: silence", none < -50, "%.1f dBFS" % none)
mute_now(1); mute_now(2)                     # the mutes back
u.focus(1); load("VOICE", "wavetable"); time.sleep(1.5)  # T1 quiet: a keyed voice, no keys

# A9 (2026-11-23): `start` at a level: REC arms and waits through the quiet; T1's sound begins it
u.focus(3); load("VOICE", "looper"); u.set("VOICE", "from", "T1"); u.set("VOICE", "start", "-36 dB")
u.tap("REC"); time.sleep(1.5)
waited = row(3) + " | " + row(14)
u.focus(1); chord([0], 0.6); time.sleep(0.4)
began = row(14)
u.focus(3); u.tap("REC"); time.sleep(0.8)
ended = row(14)
u.tap("REC"); time.sleep(0.3)               # (the dub it went on into, ended)
check("start at a level: armed through the quiet", "arm" in waited and "T3: sound" not in waited, waited)
check("start at a level: T1's sound began the take", "T3: sound" in began, began)
check("start at a level: REC ends it, it dubs on", "DUB" in ended, ended)
finish()
print(("PASS" if not fails else "FAIL") + ": " + NAME + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
