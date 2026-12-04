# SPDX-License-Identifier: MIT
"""tools/latch_to_hold.py on a made-up song: a latch ("H j notes" lines, before 2026-12-03) becomes
the hold module in SOURCE, frozen with pass on; a MIDI FX-able source (euclid) moves to the first
free MIDI FX slot and first in the order, with its values, saved data and bypass; a seq source
can't have hold before it, so its latch is dropped and said; no H line is left; a second run
changes nothing."""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TOOL = os.path.join(ROOT, "tools", "latch_to_hold.py")
bad = n = 0


def check(ok, what):
    global bad, n
    n += 1
    if not ok:
        bad += 1
        print("FAIL latch_to_hold:", what)


SONG = """F 2
N Test Song
M 80 4 100
S 0 0 0 0 0 0 0 0 0 0 0
A 0
T 0 80 0 10 1 3 42 1 1 0
B 1
F 0 1 2
K 1
C 0 1 80 100
H 0 57 60
c 0 0 10 1 8 7 0 16 11 0 2
c 0 1 5
C 1 0 80 100
H 1 62
c 1 0 10 1 8 7 0 16 11 0 1
0 euclid 10 1 8 7 0 16 11 0 1
n 0 mode|octaves|pat steps|pat beats|pat offset|rhy steps|rhy beats|rhy offset|rate
1 wavedrum 5
n 1 tone
4 scale 2 0
n 4 root|scale
T 1 80 0 10 2 3 42 1 2 0
B 0
F 0 1 2
K 0
C 0 0 80 100
H 0 48
1 pd 3
n 1 ratio
T 2 80 0 10 3 3 42 1 3 0
B 0
F 0 1 2
K 0
C 0 0 80 100
H 0 60
c 0 0 64
0 seq 64
n 0 length
1 acid 1
n 1 wave
"""

V = lambda note: note * 128 + 100     # a set slot: note, velocity 100


def lines(txt, track):
    """the lines of track `track`"""
    out, t = [], None
    for l in txt.split("\n"):
        if l.startswith("T "):
            t = int(l.split()[1])
        if t == track:
            out.append(l)
    return out


with tempfile.TemporaryDirectory() as d:
    p = os.path.join(d, "SONG.CFG")
    with open(p, "w") as f:
        f.write(SONG)
    r = subprocess.run([sys.executable, "-I", TOOL, p], capture_output=True, text=True)
    check(r.returncode == 0, "exit %d: %s" % (r.returncode, r.stderr))
    out = open(p).read()
    check(os.path.exists(p + ".BAK") and open(p + ".BAK").read() == SONG, "no .BAK of the song as it was")
    check("\nH " not in out, "an H line left")
    t0 = lines(out, 0)
    check("0 hold 1 1 1 %d %d" % (V(57), V(60)) + " 0" * 14 in t0 or "0 hold 1 1 1 %d" % V(62) + " 0" * 15 in t0,
          "T1: no hold line in SOURCE: %s" % [l for l in t0 if l.startswith("0 ")])
    check("0 hold 1 1 1 %d" % V(62) + " 0" * 15 in t0, "T1: the live hold isn't state 1's (its K): %s"
          % [l for l in t0 if l.startswith("0 ")])
    check("5 euclid 10 1 8 7 0 16 11 0 1" in t0, "T1: euclid not in the first free MIDI FX (5): %s"
          % [l for l in t0 if l[:2] in ("4 ", "5 ", "6 ")])
    check("n 5 mode|octaves|pat steps|pat beats|pat offset|rhy steps|rhy beats|rhy offset|rate" in t0, "T1: euclid's names")
    check("F 1 0 2" in t0, "T1: euclid not first in the MIDI FX order: %s" % [l for l in t0 if l.startswith("F ")])
    check("4 scale 2 0" in t0, "T1: scale moved")
    check("c 0 5 10 1 8 7 0 16 11 0 2" in t0 and "c 1 5 10 1 8 7 0 16 11 0 1" in t0, "T1: the states' euclid values")
    check("c 0 0 1 1 1 %d %d" % (V(57), V(60)) + " 0" * 14 in t0, "T1: state 0's hold values")
    check("c 1 0 1 1 1 %d" % V(62) + " 0" * 15 in t0, "T1: state 1's hold values")
    check("n 0 freeze|pass|restart|" + "|".join("note %d" % k for k in range(1, 17)) in t0, "T1: hold's names")
    check("B %d" % (32 << 1) in t0 and "C 0 %d 80 100" % (32 << 1) in t0, "T1: SOURCE's bypass not moved to MIDI FX 2's bit")
    t1 = lines(out, 1)
    check("0 hold 1 1 1 %d" % V(48) + " 0" * 15 in t1, "T2: no hold in the empty SOURCE: %s" % t1)
    check("c 0 0 1 1 1 %d" % V(48) + " 0" * 15 in t1, "T2: state 0's hold values")
    t2 = lines(out, 2)
    check("0 seq 64" in t2 and not any(l.startswith("0 hold") for l in t2), "T3: seq replaced")
    check("T3" in r.stdout and "seq" in r.stdout and "dropped" in r.stdout, "T3 skipped unsaid: %r" % r.stdout)
    r2 = subprocess.run([sys.executable, "-I", TOOL, p], capture_output=True, text=True)
    check(r2.returncode == 0 and open(p).read() == out, "a second run changed the song")

print("PASS: latch_to_hold: %d checks" % n if not bad else "FAILED: latch_to_hold: %d of %d" % (bad, n))
sys.exit(1 if bad else 0)
