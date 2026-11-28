#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The modules' memory on the unit, from the app's link map: what is left between the end of
Shuttle's own memory (__app_end, and 1 MB of heap, rounded to a MB as app/main.c does) and the
crash snapshots below the GM tables (SNAP_FLAG). Fails under the floor.

    tools/appmem.py [work/app/app.map] [--floor MB]

Why: on 2026-11-27 Shuttle's own buffers grew by 5 MB (eight copies of a song as text, each sized
for the largest song there can be) and the modules lost it unseen: a new song's fifth wavetable
found no room, found only on the unit a day later. The host tests give modules 19 MB, so only
this sees it. 16 MB: each song's share at its 3 MB cap (app/deck.h: a quarter of the room left
once the images and the kept blocks, 3.5 MB at the start, are in)."""
import argparse
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))


def define(src, name):
    m = re.search(r"#define\s+%s\s+\(?([^/\n]+?)\)?\s*(/\*|$)" % name, src, re.M)
    if not m:
        sys.exit("appmem: no #define %s in app/main.c" % name)
    return m[1].strip()


def snap_flag(src):
    gm = int(define(src, "GM_TABLES").rstrip("u"), 16)
    slot = int(define(src, "SNAP_SLOT").rstrip("u"), 16)
    if not re.search(r"#define\s+SNAP_FLAG\s+\(GM_TABLES - 2 \* SNAP_SLOT - 0x1000u\)", src):
        sys.exit("appmem: SNAP_FLAG is not GM_TABLES - 2 * SNAP_SLOT - 0x1000 any more: update tools/appmem.py")
    return gm - 2 * slot - 0x1000


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("map", nargs="?", default=os.path.join(ROOT, "work", "app", "app.map"))
    ap.add_argument("--floor", type=float, default=16.0, help="MB at least (16)")
    a = ap.parse_args(argv)
    m = re.search(r"^\s+0x([0-9a-f]+)\s+__app_end = \.", open(a.map).read(), re.M)
    if not m:
        sys.exit("appmem: no __app_end in %s" % a.map)
    end = int(m[1], 16)
    low = (end + 0x1FFFFF) & ~0xFFFFF
    top = snap_flag(open(os.path.join(ROOT, "app", "main.c")).read())
    mb = (top - low) / (1 << 20)
    ok = mb >= a.floor
    print("%s appmem: the modules' memory %.1f MB (Shuttle ends at %#x, the snapshots begin at %#x; floor %.0f MB)"
          % ("ok" if ok else "FAIL", mb, end, top, a.floor))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
