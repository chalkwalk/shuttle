#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A release: the zip owners copy by hand, and the files Hako's Apps page installs from.

    tools/release.py --version 1.0 [--out work/release] [--site work/site/run]

Takes what `make app modules font` built (work/app/SHUTTLE.APP, work/modules/*.MOD,
work/gm/tiny/GM.FNT) and the demo songs (songs/demo/), and writes:
- OUT/shuttle-VERSION.zip: SHUTTLE/ (SHUTTLE.APP, MODULES/, GM.FNT, DATA/PATCH/ with the demos),
  with INSTALL.TXT, LICENSE and THIRDPARTY.md beside it;
- SITE/: SHUTTLE/ as files and catalogue.json naming them (tools/catalogue.py), for the site.

INSTALL.TXT gives the room SHUTTLE/ takes and the room a unit has, measured on a disk image made
like the unit's (FAT16, 16321 sectors) with Hako's files (hako/work/disk: `make -C hako disk`),
with and without the stock synth's file (Sonicware's v7.0 ELZ_1.bin, 3,065,929 bytes; only its
size is used here)."""
import argparse
import glob
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from catalogue import catalogue, write  # noqa: E402

STOCK_BYTES = 3065929           # STOCK/ELZ_1.BIN, Sonicware's v7.0, the version STOCK is tested with
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", PATH=os.environ.get("PATH", "") + ":/usr/sbin:/sbin")
ABOUT = "the five-track groovebox: sounds, sequencers, a looper, scenes; plays from the unit's disk"


def sh(*args):
    return subprocess.run(args, check=True, env=ENV, capture_output=True, text=True).stdout


def free_bytes(img):
    m = re.search(r"([\d ]+) bytes free", sh("mdir", "-i", img, "::"))
    return int(m[1].replace(" ", ""))


def room(tmp, hako_disk, shuttle):
    """bytes free on a disk like the unit's: with Hako's files; with STOCK's file too; with SHUTTLE/ too"""
    img = os.path.join(tmp, "unit.img")
    with open(img, "wb") as f:
        f.truncate(16321 * 512)
    sh("mkfs.fat", "-F", "16", "-s", "2", "-S", "512", "-r", "512", "-h", "63", "-n", "ELZ_1", img)
    sh("mcopy", "-s", "-i", img, *sorted(glob.glob(os.path.join(hako_disk, "*"))), "::/")
    hako = free_bytes(img)
    stock = os.path.join(tmp, "ELZ_1.BIN")
    with open(stock, "wb") as f:
        f.truncate(STOCK_BYTES)
    if not os.path.isdir(os.path.join(hako_disk, "STOCK")):
        sh("mmd", "-i", img, "::STOCK")
    sh("mcopy", "-i", img, stock, "::STOCK/ELZ_1.BIN")
    with_stock = free_bytes(img)
    sh("mcopy", "-s", "-i", img, shuttle, "::/")
    return hako, with_stock, free_bytes(img)


def kb(b):
    return "{:,}".format((b + 1023) // 1024)


INSTALL = """Shuttle {version}, for the Sonicware ELZ_1 with Hako
==================================================

Shuttle is an app for Hako (https://hako.chalkwalkmusic.com): it runs on an ELZ_1 that has Hako
installed. Install Hako first.

The easy way: Hako's Apps page (https://hako.chalkwalkmusic.com/apps/) in Chrome or Edge, with the
unit on USB showing the launcher's menu. It can try Shuttle without writing anything, or install it.

By hand, from this zip:
1. On the unit, go to the launcher's menu (three quick clicks of the power button from an app).
   While it shows, the unit is a USB disk for the computer.
2. Copy the SHUTTLE folder from this zip to the root of the unit's disk. If an older Shuttle is
   there, replace its files: your songs in SHUTTLE/DATA/PATCH/ keep their own names, which the
   demo songs (DE000001.CFG and on) never use.
3. Eject the disk on the computer. SHUTTLE is in the menu; OK starts it.

Room on the unit's 8 MB disk (measured on a disk made like the unit's):
- SHUTTLE/ takes {need} KB.
- Free with Hako's files: {hako} KB; with Hako and the stock synth's file, {stock} KB.
- Free after Shuttle too: {after} KB.
A recorded GM font (about 2.2 MB more than the one here) needs some of that: see the manual.

The manual: https://shuttle.chalkwalkmusic.com
Shuttle is free software under the MIT licence (LICENSE); what it uses from others, and their
licences, is in THIRDPARTY.md. Not by, affiliated with or supported by Sonicware.
"""


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], epilog=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "work", "release"))
    ap.add_argument("--site", default=os.path.join(ROOT, "work", "site", "run"))
    ap.add_argument("--hako-disk", default=os.path.join(ROOT, "hako", "work", "disk"))
    a = ap.parse_args(argv)
    inputs = [os.path.join(ROOT, p) for p in ("work/app/SHUTTLE.APP", "work/gm/tiny/GM.FNT", "LICENSE", "THIRDPARTY.md")]
    mods = sorted(glob.glob(os.path.join(ROOT, "work", "modules", "*.MOD")))
    spec = importlib.util.spec_from_file_location("shelved", os.path.join(ROOT, "tools", "shelved.py"))
    sh = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sh)
    off = set(sh.shelved())                 # shelved: not on the unit (tools/shelved.py)
    mods = [m for m in mods if os.path.basename(m)[:-4].lower() not in off]
    demos = sorted(glob.glob(os.path.join(ROOT, "songs", "demo", "*.CFG")))
    missing = [p for p in inputs if not os.path.exists(p)] + ([] if mods else ["work/modules/*.MOD"])
    if missing or not os.path.isdir(a.hako_disk):
        sys.exit("release.py: missing %s (make app modules font; make -C hako disk)" % (missing or [a.hako_disk]))

    tmp = tempfile.mkdtemp(dir=os.environ.get("TMPDIR"))
    try:
        sh_dir = os.path.join(tmp, "SHUTTLE")
        for d in ("MODULES", "DATA/PATCH"):
            os.makedirs(os.path.join(sh_dir, d))
        shutil.copyfile(inputs[0], os.path.join(sh_dir, "SHUTTLE.APP"))
        shutil.copyfile(inputs[1], os.path.join(sh_dir, "GM.FNT"))
        for m in mods:
            shutil.copyfile(m, os.path.join(sh_dir, "MODULES", os.path.basename(m).upper()))
        for d in demos:
            shutil.copyfile(d, os.path.join(sh_dir, "DATA", "PATCH", os.path.basename(d)))
        hako, stock, after = room(tmp, a.hako_disk, sh_dir)
        need = (stock - 1023) // 1024 * 1024 - (after - 1023) // 1024 * 1024   # what installing it took on
        # the image: whole clusters and its folders' entries, not its bytes (said as the two KB figures' difference)
        install = INSTALL.format(version=a.version, need=kb(need), hako=kb(hako - 1023), stock=kb(stock - 1023),
                                 after=kb(after - 1023))

        os.makedirs(a.out, exist_ok=True)
        zpath = os.path.join(a.out, "shuttle-%s.zip" % a.version)
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("INSTALL.TXT", install)
            z.write(inputs[2], "LICENSE")
            z.write(inputs[3], "THIRDPARTY.md")
            for b, dirs, fs in os.walk(sh_dir):
                dirs.sort()
                for f in sorted(fs):
                    p = os.path.join(b, f)
                    z.write(p, os.path.relpath(p, tmp).replace(os.sep, "/"))

        if os.path.isdir(os.path.join(a.site, "SHUTTLE")):
            shutil.rmtree(os.path.join(a.site, "SHUTTLE"))
        os.makedirs(a.site, exist_ok=True)
        shutil.copytree(sh_dir, os.path.join(a.site, "SHUTTLE"))
        out = []                    # paths the launcher refuses (tools/catalogue.py): none, said if any
        cat = catalogue(a.site, "SHUTTLE", "Shuttle", a.version, ABOUT, needs_files=True, left_out=out)
        for p in out:
            os.remove(os.path.join(a.site, p))
        write(a.site, cat)
    finally:
        shutil.rmtree(tmp)
    print("wrote %s: SHUTTLE/ %s KB; free with Hako and STOCK %s KB, after Shuttle %s KB" % (zpath, kb(need), kb(stock - 1023), kb(after - 1023)))
    print("wrote %s/catalogue.json: %d files%s" % (a.site, len(cat["files"]),
                                                  "; left out, paths the launcher refuses: %d" % len(out) if out else ""))


if __name__ == "__main__":
    main()
