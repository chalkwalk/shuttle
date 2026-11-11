#!/usr/bin/env python3
"""A soundfont made into the unit's GM.FNT in one step, our way: levelled (levelfont.py: each
program at the engines' level, its gain in the font's "ELZg" chunk), then packed (packfont.py: each
block keeps only the bits it needs for 48 dB of SNR, which no one told apart from the original in a
blind round, then FLAC). We don't ship a font (its licence is its maker's), so this is how a player
makes one from a font of their own.

    makefont.py FONT.sf2 [GM.FNT] [--snr 48] [--no-level]

Then copy GM.FNT to the root of the unit's disk; Shuttle expands it at start-up (modules/gm).
TimGM6mb: 5.97 MB as .sf2, 2.30 MB as GM.FNT.
"""
import argparse
import os
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("font", help="the soundfont (.sf2)")
    ap.add_argument("out", nargs="?", default="GM.FNT", help="what to write (GM.FNT)")
    ap.add_argument("--snr", type=float, default=48, help="dB of SNR each block keeps (0: lossless)")
    ap.add_argument("--no-level", action="store_true", help="the programs' levels as the font's maker set them")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        src = a.font
        if not a.no_level:
            src = os.path.join(tmp, "levelled.sf2")
            subprocess.run([sys.executable, os.path.join(here, "levelfont.py"), a.font, src], check=True)
        subprocess.run([sys.executable, os.path.join(here, "packfont.py"), src, a.out, "--snr", str(a.snr)], check=True)
    print(f"{a.out}: {os.path.getsize(a.out) / 1e6:.2f} MB from {os.path.getsize(a.font) / 1e6:.2f} MB; "
          "copy it to the root of the unit's disk")


if __name__ == "__main__":
    main()
