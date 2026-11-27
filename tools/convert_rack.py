#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The rack's songs and settings as Shuttle's: RACK/DATA/ on an old disk (or a copy of it) into
SHUTTLE/DATA/, once, on the computer. Shuttle reads only SHUTTLE/; it never looks at RACK/.

    tools/convert_rack.py SRC DST

SRC is a disk's root or a copy of it, holding RACK/DATA/; DST a disk's root (the unit's disk
mounted from the launcher's menu, or a folder). RACK.CFG becomes SHUTTLE.CFG and RACKSET.CFG
SET.CFG; the songs (PATCH/), the index, the takes and the rest are copied as they are: their
contents never named the folder. Nothing is deleted, the source is only read, and a run again
writes the same bytes. A file already in SHUTTLE/DATA/ that differs (newer work there) is kept and
named; the rack's app and modules are not copied (Shuttle has its own)."""
import argparse
import os
import shutil
import sys

RENAME = {"RACK.CFG": "SHUTTLE.CFG", "RACKSET.CFG": "SET.CFG"}


def plan(src):
    """[(source path, path under SHUTTLE/DATA)] for every file under src/RACK/DATA"""
    data = os.path.join(src, "RACK", "DATA")
    out = []
    for base, dirs, files in os.walk(data):
        dirs.sort()
        rel = os.path.relpath(base, data)
        for f in sorted(files):
            name = RENAME.get(f.upper(), f) if rel == "." else f
            out.append((os.path.join(base, f), os.path.normpath(os.path.join(rel, name))))
    return out


def same(a, b):
    with open(a, "rb") as x, open(b, "rb") as y:
        return x.read() == y.read()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], epilog=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("src", help="a disk's root (or a copy) with RACK/DATA/")
    ap.add_argument("dst", help="a disk's root: SHUTTLE/DATA/ is written there")
    a = ap.parse_args(argv)
    if not os.path.isdir(os.path.join(a.src, "RACK", "DATA")):
        print("no RACK/DATA/ in %s: nothing to convert" % a.src)
        return 1
    out = os.path.join(a.dst, "SHUTTLE", "DATA")
    wrote = kept = had = 0
    for s, rel in plan(a.src):
        d = os.path.join(out, rel)
        if os.path.exists(d):
            if same(s, d):
                had += 1
            else:
                kept += 1
                print("kept SHUTTLE/DATA/%s: it differs from the rack's (newer work there?)" % rel.replace(os.sep, "/"))
            continue
        os.makedirs(os.path.dirname(d), exist_ok=True)
        shutil.copyfile(s, d)
        wrote += 1
    print("SHUTTLE/DATA: %d written, %d already there, %d kept as they were" % (wrote, had, kept))
    return 0


if __name__ == "__main__":
    sys.exit(main())
