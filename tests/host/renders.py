# SPDX-License-Identifier: MIT
"""The computer's renders (tools/hostrack): song_render plays a song file's scenes, and an
arrangement, as the unit mixes them; bounce_render plays a set with a bounce and without. Each
WAV has the length asked for (within a block and the tails) and is not silent.

    tests/host/renders.py DISK.img          (after `make work/host/song_render work/host/bounce_render`)"""
import os
import subprocess
import sys
import tempfile
import wave

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
HOST = os.path.join(ROOT, "work", "host")
disk = sys.argv[1]
bad = []


def check(ok, what):
    if not ok:
        bad.append(what)
        print("FAIL renders:", what)


def level(path):
    """(seconds, peak of 24-bit stereo, 0..1)"""
    w = wave.open(path)
    raw = w.readframes(w.getnframes())
    peak = max(abs(int.from_bytes(raw[i:i + 3], "little", signed=True)) for i in range(0, len(raw), 3 * 97))
    return w.getnframes() / w.getframerate(), peak / float(1 << 23)


tmp = tempfile.mkdtemp(dir=os.environ.get("TMPDIR"))
song = os.path.join(ROOT, "songs", "demo", "DE000001.CFG")
for exe in ("song_render", "bounce_render"):
    check(os.access(os.path.join(HOST, exe), os.X_OK), "work/host/%s built" % exe)
if not bad:
    out = os.path.join(tmp, "scenes.wav")
    r = subprocess.run([os.path.join(HOST, "song_render"), disk, song, out, "1:2", "2:2"], capture_output=True, text=True)
    check(r.returncode == 0 and os.path.exists(out), "song_render ran: %s" % (r.stdout + r.stderr)[-400:])
    if os.path.exists(out):
        secs, peak = level(out)
        check(4 <= secs <= 4.5 and peak > 0.01, "two scenes of 2 s: %.2f s, peak %.3f" % (secs, peak))
    arr = os.path.join(tmp, "arr.txt")
    open(arr, "w").write("# a short arrangement\nbar 1 scene 1\nbar 2 scene 2\nend 3 1 1\n")
    out = os.path.join(tmp, "arr.wav")
    r = subprocess.run([os.path.join(HOST, "song_render"), disk, song, out, "-a", arr], capture_output=True, text=True)
    check(r.returncode == 0 and os.path.exists(out), "song_render -a ran: %s" % (r.stdout + r.stderr)[-400:])
    if os.path.exists(out):
        secs, peak = level(out)
        check(secs > 3 and peak > 0.01, "the arrangement: %.2f s, peak %.3f" % (secs, peak))
    out = os.path.join(tmp, "bounce.wav")
    r = subprocess.run([os.path.join(HOST, "bounce_render"), disk, "6", "live", out], capture_output=True, text=True)
    check(r.returncode == 0 and os.path.exists(out), "bounce_render ran: %s" % (r.stdout + r.stderr)[-400:])
    if os.path.exists(out):
        secs, peak = level(out)
        check(15 <= secs <= 17 and peak > 0.01, "set 6 live, 16 s: %.2f s, peak %.3f" % (secs, peak))
subprocess.run(["rm", "-r", tmp])
print("FAIL: renders" if bad else "PASS: renders: song_render's scenes and an arrangement, bounce_render's set 6, each its length and sounding")
sys.exit(1 if bad else 0)
