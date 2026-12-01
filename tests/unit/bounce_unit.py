# SPDX-License-Identifier: MIT
"""The bounce on the unit (docs/BOUNCE.md), by the panel as a player does it, in a scratch song:
two drones on T1 and T2, TRACKS + button 1 held + button 2 (a key group), KEEP + black 1 arms;
KEEP + black 1 again ends it on a bar; the loop on T2, in place (D16: the group's highest track). Then the tempo lock (PLAY held + REC taps
ask, NO keeps it), KEEP's question (no USB stick: NO saves nothing), the CPU and late blocks with the loop
playing, and BACK (TRACKS + NO) to before the bounce. Recorded from inputs 1-2 only (tools/listen.py) across the
swap: the level either side and the largest step. Prints PASS or the failures; stopped after.

    python3 tests/unit/bounce_unit.py"""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, row, load, playing, new_song, finish, OUT, TOOLS, lab_tracks

fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        fails.append(what)


def wait_msg(text, secs):
    t = time.time()
    while time.time() - t < secs:
        m = row(14)
        if text in m:
            return m
        time.sleep(0.2)
    return row(14)


def lates(tag):
    """the late count now, and row 16's cause when it grew"""
    global last_late
    r = u.rows()
    n = int(r.get(0, "").split("late")[-1].split()[0])
    print("  [%-14s late %d%s]" % (tag, n, "  " + r.get(16, "").strip() if n != last_late else ""), flush=True)
    last_late = n
    return n


last_late = -1


def black_down(t): lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_DOWN, lab_tracks.track_key(t)); time.sleep(0.08)
def black_up(t): lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_UP, lab_tracks.track_key(t)); time.sleep(0.08)


new_song()
u.focus(1); load("VOICE", "drone")
u.focus(2); load("VOICE", "organism")
u.focus(1)
playing(True); time.sleep(3)
base = u.state()
lates("set")
print("set: %s" % row(0), flush=True)

wav = os.path.join(OUT, "bounce_unit.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "22",
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
t0 = time.time()
time.sleep(2)

u.down("TRACKS"); time.sleep(0.05)          # a key group, T1+T2
u.down(lab_tracks.TRACK[0]); time.sleep(0.08); u.tap(lab_tracks.TRACK[1]); time.sleep(0.08); u.up(lab_tracks.TRACK[0])
u.up("TRACKS"); time.sleep(0.1)
u.down("KEEP"); time.sleep(0.05); black_down(1); black_up(1); u.up("KEEP")     # KEEP + black 1: the bounce
m = wait_msg("bounce T1+T2", 2)
check(m.startswith("bounce T1+T2 > T2"), "armed: " + m)
lates("armed")
m = wait_msg("bar 1", 5)
check("bar" in m and "at the bar" not in m, "recording: " + m)
lates("recording")
time.sleep(2.5)
u.down("KEEP"); time.sleep(0.05); black_down(1); black_up(1); u.up("KEEP")     # again: the end
m = wait_msg("the last", 2)
check("the last" in m, "ending: " + m)
m = wait_msg("RAM only", 6)
t_swap = time.time() - t0
check("T2:" in m and "RAM only" in m, "swapped, the song's first: " + m)
lates("swapped")
time.sleep(1)

u.focus(2); time.sleep(0.3)
check("loop RAM" in row(3), "T2's box: " + row(3))
cpu, late = None, None
time.sleep(4)                               # the loop playing a while: the cost and the lates
s = u.state()
cpu = int(row(0).split("%")[0].split()[-1])
check(s["running"] and s["late"] == base["late"], "no late block with the loop (%d -> %d), cpu %d%%" % (base["late"], s["late"], cpu))

lates("loop playing")
u.down("PLAY"); time.sleep(0.05)            # the tempo tapped: the loops' lock asks
for _ in range(4):
    u.tap("REC"); time.sleep(0.35)
u.up("PLAY")
m = wait_msg("tempo locked", 2)
check(m.startswith("tempo locked by loops"), "the taps ask: " + m)
u.tap("NO"); time.sleep(0.4)
check(abs(u.state()["bpm"] - base["bpm"]) < 0.2, "NO kept the tempo (%.1f)" % u.state()["bpm"])

u.down("KEEP"); time.sleep(0.5); u.up("KEEP"); time.sleep(0.1)           # no USB stick here: asked (with one, LOOPS/ on it)
m = row(14)
check(m.startswith("no stick: save without loop T2?"), "KEEP asks: " + m)
u.tap("NO"); time.sleep(0.4)
check("save without" not in row(14) and "saved" not in row(14), "NO: not saved: " + row(14))

rec.wait()
u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(3)   # BACK: before the arm
m = row(14)
u.focus(2); time.sleep(0.3)
check("loop" not in row(3), "BACK took the loop off T2: " + row(3) + " | " + m)
u.focus(1); time.sleep(0.3)
check("drone" in row(3), "T1's drone back: " + row(3))
finish()

w = wave.open(wav); sw = w.getsampwidth()
x = np.frombuffer(w.readframes(w.getnframes()), dtype={2: np.int16, 4: np.int32}[sw]).reshape(-1, 2)
x = x.astype(float) / 2.0 ** (8 * sw - 1)
rate = w.getframerate()
mono = x.mean(axis=1)


def db(a): return 20 * np.log10(np.sqrt(np.mean(a * a)) + 1e-12)


print("recorded %.1f s; the swap seen on the screen %.1f s in (a bar or less after it happened)" % (len(mono) / rate, t_swap))
for a in np.arange(max(0, t_swap - 5), min(len(mono) / rate - 0.5, t_swap + 4), 0.5):
    seg = mono[int(a * rate):int((a + 0.5) * rate)]
    st = np.max(np.abs(np.diff(seg))) if len(seg) > 1 else 0
    print("  %5.1f s  %6.1f dBFS  largest step %.4f" % (a, db(seg), st))
steps = np.abs(np.diff(mono))
lo = int(max(0, t_swap - 5) * rate)
typ = np.percentile(steps[lo:], 99.99)
print("largest step overall %.4f, 99.99th percentile %.4f" % (steps[lo:].max(), typ))
check(steps[lo:].max() < 4 * typ + 0.002, "no click across the swap")
print("PASS" if not fails else "FAILED: %d (%s)" % (len(fails), "; ".join(fails)))
