#!/usr/bin/env python3
"""Pack a soundfont for the unit's disk: modules/gm expands it into RAM when it first loads.

    packfont.py FONT.sf2 OUT.FNT [--snr 48]

Each block of 4096 samples keeps only the bits it needs for noise SNR dB under that block (0 for
lossless), then FLAC, which the unit decodes (modules/gm/flac.h). Holds, in order:
    "GMFN", font length, offset of the samples, their bytes, FLAC bytes (little-endian words)
    the font without its samples
    FLAC frames, no metadata
"""
import argparse
import os
import struct
import subprocess
import tempfile

import numpy as np

BLOCK = 4096


def chunk_smpl(b):
    o = b.find(b"smpl")
    return o + 8, struct.unpack("<I", b[o + 4:o + 8])[0]


def reduce(s, snr):
    y = s.copy()
    for i in range(0, len(s), BLOCK):
        c = s[i:i + BLOCK]
        r = max(1.0, float(np.sqrt((c.astype(float) ** 2).mean())))
        step = r * 10 ** (-snr / 20) * np.sqrt(12)
        sh = int(np.clip(np.floor(np.log2(max(step, 1))), 0, 10))
        if sh:
            y[i:i + BLOCK] = np.clip(((c + (1 << (sh - 1))) >> sh) << sh, -32768, 32767)
    return y


def frames(path):
    """The FLAC file's frames: past "fLaC" and the metadata blocks."""
    b = open(path, "rb").read()
    o = 4
    while True:
        last, n = b[o] & 0x80, int.from_bytes(b[o + 1:o + 4], "big")
        o += 4 + n
        if last:
            return b[o:]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("font")
    ap.add_argument("out")
    ap.add_argument("--snr", type=float, default=48)                   # 2026-11-06: no difference heard down to 48 (gm-snr-1)
    a = ap.parse_args()
    b = open(a.font, "rb").read()
    off, size = chunk_smpl(b)
    s = np.frombuffer(b, "<i2", size // 2, off).astype(np.int32)
    y = reduce(s, a.snr) if a.snr else s
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as d:
        y.astype("<i2").tofile(d + "/s.raw")
        subprocess.run(["flac", "-f", "-s", "-8", "-b", str(BLOCK), "--endian=little", "--sign=signed",
                        "--channels=1", "--bps=16", "--sample-rate=48000", "--force-raw-format",
                        "--no-seektable", "--no-padding", d + "/s.raw", "-o", d + "/s.flac"], check=True)
        f = frames(d + "/s.flac")
    rest = b[:off] + b[off + size:]
    with open(a.out, "wb") as o:
        o.write(b"GMFN" + struct.pack("<IIII", len(b), off, size, len(f)) + rest + f)
    print("%s: %d bytes (%d of tables, %d of samples, from %d)" % (a.out, 20 + len(rest) + len(f), len(rest),
                                                                   len(f), len(b)))


if __name__ == "__main__":
    main()
