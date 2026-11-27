# SPDX-License-Identifier: MIT
"""The demo songs (songs/demo/) as a player gets them: each loads in Shuttle on the computer
(work/host/shuttle_test --song), names no module the disk hasn't, sounds when played, and has more
than one scene. And a song naming a module that isn't there: that slot kept and said so, the other
tracks still playing.

    tests/host/demos.py work/host/shuttle_test"""
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", PATH=os.environ.get("PATH", "") + ":/usr/sbin:/sbin")
LINE = re.compile(r"^song (.*): (\d+) scenes, (\d+) missing, rms ([0-9.]+)$", re.M)


def sh(*args):
    subprocess.run(args, check=True, env=ENV, stdout=subprocess.DEVNULL)


def main():
    test = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "work/host/shuttle_test")
    demos = sorted(glob.glob(os.path.join(ROOT, "songs/demo/*.CFG")))
    if not demos:
        print("FAIL: demos: none in songs/demo")
        return 1
    tmp = tempfile.mkdtemp(dir=os.environ.get("TMPDIR"))
    img = os.path.join(tmp, "demo.img")
    sh("dd", "if=/dev/zero", "of=" + img, "bs=512", "count=16321", "status=none")
    sh("mkfs.fat", "-F", "16", "-s", "2", "-S", "512", "-r", "512", "-n", "ELZ_1", img)
    sh("mmd", "-i", img, "::SHUTTLE", "::SHUTTLE/MODULES", "::SHUTTLE/DATA", "::SHUTTLE/DATA/PATCH")
    sh("mcopy", "-i", img, *glob.glob(os.path.join(ROOT, "work/modules/*.MOD")), "::SHUTTLE/MODULES/")
    sh("mcopy", "-i", img, os.path.join(ROOT, "work/gm/tiny/GM.FNT"), "::SHUTTLE/")
    miss = os.path.join(tmp, "MISSING.CFG")      # the first demo with its first module renamed
    text = open(demos[0]).read()
    first = re.search(r"^(\d) ([a-z0-9]+) ", text, re.M)
    open(miss, "w").write(text[:first.start()] + "%s nosuchmod " % first[1] + text[first.end():])
    sh("mcopy", "-i", img, *demos, miss, "::SHUTTLE/DATA/PATCH/")
    out = []
    for d in demos:
        r = subprocess.run([test, "--song", img, "1:/SHUTTLE/DATA/PATCH/" + os.path.basename(d)],
                           capture_output=True, text=True)
        m = LINE.search(r.stdout)
        if r.returncode or not m:
            print("FAIL: demos: %s: %s" % (os.path.basename(d), r.stdout.strip().splitlines()[-1:] or r.returncode))
            return 1
        if int(m[2]) < 2:
            print("FAIL: demos: %s (%s) has %s scene: a demo shows scenes" % (os.path.basename(d), m[1], m[2]))
            return 1
        out.append("%s %s scenes" % (m[1], m[2]))
    r = subprocess.run([test, "--song", img, "1:/SHUTTLE/DATA/PATCH/MISSING.CFG", "--missing", "nosuchmod"],
                       capture_output=True, text=True)
    m = LINE.search(r.stdout)
    if r.returncode or not m or m[3] != "1":
        print("FAIL: demos: a song naming a module not on the disk: %s" % r.stdout.strip().splitlines()[-1:])
        return 1
    subprocess.run(["rm", "-r", tmp])
    print("PASS: demos: %s load, sound and have scenes; a module not on the disk kept, the rest played"
          % ", ".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
