#!/usr/bin/env python3
"""Level a soundfont for modules/gm: one gain a program and one for the kit, so every sound starts
at the engines' level (docs/LEVELS.md) rather than where the font's maker left it. The samples
are untouched: the gains go in a chunk of the font's INFO list ("ELZg", modules/gm/gmlevel.h),
which gm reads and other players skip. sendfont.py and packfont.py carry it as they are.

    levelfont.py FONT.sf2 OUT.sf2 [--target -27.4] [--kit-target -31.3] [--peak -3]

Each program is measured by tools/fontlevel.c (gm's own tsf.h, on the host, far faster than
real time: the whole of TimGM6mb in 7 s): a representative level, the integrated loudness of
notes over five octaves at three velocities, so key zones and velocity layers all count. It is
raised or lowered to the target, but never past --peak dBFS (as macro's models: docs/LEVELS.md),
and by no more than 24 dB either way. Then measured again with the gains applied, and printed.

The targets put gm where the engines are: those are at -24 LUFS by docs/LEVELS.md's measure
(one note at velocity 100, its loudest 400 ms). On TimGM6mb, that measure reads a median 3.4 dB
above this one (the velocities 32 and 76 are quieter), so -27.4 here; for the kit 7.3 dB (its
sounds die away fast), so its kick and snare land at the -24 drums are at."""
import argparse
import os
import struct
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
exe = os.path.join(root, "work", "host", "fontlevel")


def build():
    src = [os.path.join(here, "fontlevel.c"), os.path.join(root, "modules", "gm", "tsf.h"),
           os.path.join(root, "modules", "gm", "gmlevel.h")]
    if not os.path.exists(exe) or os.path.getmtime(exe) < max(map(os.path.getmtime, src)):
        os.makedirs(os.path.dirname(exe), exist_ok=True)
        subprocess.run(["gcc", "-O2", "-w", "-o", exe, src[0], "-lm"], check=True)


def measure(path, apply=False):
    r = subprocess.run([exe, path] + (["apply"] if apply else []), check=True, capture_output=True, text=True)
    m = {}
    for line in r.stdout.split("\n"):
        w = line.split()
        if len(w) == 4:
            m[int(w[0])] = (float(w[1]), float(w[2]))
    return m


def with_levels(b, lv):
    """The font with its INFO list holding ELZg = lv (any ELZg before it taken out)."""
    out, o = bytearray(b[:12]), 12
    chunk = b"ELZg" + struct.pack("<I", 2 * len(lv)) + struct.pack("<%dh" % len(lv), *lv)
    while o + 8 <= len(b):
        cid, sz = b[o:o + 4], struct.unpack("<I", b[o + 4:o + 8])[0]
        end = o + 8 + sz + (sz & 1)
        if cid == b"LIST" and b[o + 8:o + 12] == b"INFO":
            body, q = bytearray(b"INFO"), o + 12
            while q + 8 <= o + 8 + sz:
                c, s = b[q:q + 4], struct.unpack("<I", b[q + 4:q + 8])[0]
                if c != b"ELZg":
                    body += b[q:q + 8 + s + (s & 1)]
                q += 8 + s + (s & 1)
            body += chunk
            out += b"LIST" + struct.pack("<I", len(body)) + body
        else:
            out += b[o:end]
        o = end
    out[4:8] = struct.pack("<I", len(out) - 8)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("font")
    ap.add_argument("out")
    ap.add_argument("--target", type=float, default=-27.4)
    ap.add_argument("--kit-target", type=float, default=-31.3)
    ap.add_argument("--peak", type=float, default=-3.0)
    a = ap.parse_args()
    build()
    before = measure(a.font)
    lv = [0] * 129
    for p, (l, pk) in before.items():
        g = min((a.kit_target if p == 128 else a.target) - l, a.peak - pk)
        lv[p] = int(round(max(-24.0, min(24.0, g)) * 100))
    with open(a.font, "rb") as f:
        b = f.read()
    with open(a.out, "wb") as f:
        f.write(with_levels(b, lv))
    after = measure(a.out, apply=True)
    for p in sorted(before):
        print("%3d %6.1f -> %6.1f LUFS  (%+5.1f dB)  peak %6.1f" % (p, before[p][0], after[p][0], lv[p] / 100,
                                                                    after[p][1]))
    a_l = [after[p][0] for p in after if p < 128]
    b_l = [before[p][0] for p in before if p < 128]
    print("programs before: %.1f to %.1f LUFS; after: %.1f to %.1f (target %.1f); %d held back by the peak" % (
        min(b_l), max(b_l), min(a_l), max(a_l), a.target,
        sum(1 for p in before if p < 128 and a.target - before[p][0] > a.peak - before[p][1])))


if __name__ == "__main__":
    main()
