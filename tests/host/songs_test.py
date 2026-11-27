#!/usr/bin/env python3
"""tools/songs.py on a folder (--dir): songs named by name, short form or id; rename writes the
index's record too; a name (or short form) is one song's; copy takes the next id; delete and
restore go through PATCH/TRASH/; backup takes the index.   python3 tests/host/songs_test.py"""
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SONGS = os.path.join(HERE, "../../tools/songs.py")


def fail(s):
    print("FAIL: songs.py: " + s)
    sys.exit(1)


def run(d, *args, ok=True):
    r = subprocess.run([sys.executable, SONGS, "--dir", d] + list(args), capture_output=True, text=True)
    if (r.returncode == 0) != ok:
        fail("%s: exit %d: %s%s" % (" ".join(args), r.returncode, r.stdout, r.stderr))
    return r.stdout + r.stderr


def song(path, name, sid):
    with open(path, "w", newline="\n") as f:
        f.write("F 2\nN %s\nI %s\nM 80 4 120\nT 0\n1 fm 1 2\n" % (name, sid))


with tempfile.TemporaryDirectory() as d:
    data = os.path.join(d, "SHUTTLE/DATA")
    patch = os.path.join(data, "PATCH")
    os.makedirs(patch)
    song(os.path.join(patch, "00000001.CFG"), "Faded Wire", "00000001")
    song(os.path.join(patch, "00000002.CFG"), "Amber Fox", "00000002")
    with open(os.path.join(patch, "P05.CFG"), "w") as f:     # an old song, not yet renamed by Shuttle
        f.write("F 2\nN Blue Sky\nM 80 4 90\n")
    idx = bytearray(64 * 512)
    idx[:12] = b"SIDX" + struct.pack("<II", 3, 2)
    for n, (sid, ld, sv, name) in enumerate([(1, 3, 1, b"Faded Wire"), (2, 2, 2, b"Amber Fox")], 1):
        o = 512 + n * 32
        idx[o:o + 12] = struct.pack("<III", sid, ld, sv)
        idx[o + 12:o + 28] = name.ljust(16, b"\0")
    open(os.path.join(data, "SONGS.IDX"), "wb").write(idx)
    open(os.path.join(data, "SHUTTLE.CFG"), "w").write("F 2\nI 00000002\n")
    open(os.path.join(data, "SETLIST.CFG"), "w").write("FaWi\n")      # (the old set list: list A)
    os.makedirs(os.path.join(data, "LISTS"))
    open(os.path.join(data, "LISTS", "C.CFG"), "w").write("# tonight\nFaded Wire  # first\n")

    out = run(d, "list").splitlines()
    if not (out[0].split()[:3] == ["FaWi", "Faded", "Wire"] and out[1].startswith("*AmFo") and "[lists AC]" in out[0]
            and any("P05" in ln and "BlSk" in ln for ln in out)):
        fail("list (last loaded first, the loaded one marked, its lists by short form and name, an old song):\n" + "\n".join(out))
    if "fm" not in run(d, "show", "fawi") or "00000001" not in run(d, "show", "00000001"):
        fail("show by short form, by id")
    if "taken" not in run(d, "rename", "FaWi", "Amble Fog", ok=False):
        fail("a taken short form (AmFo) not refused")
    run(d, "rename", "Faded Wire", "Calm Moon")
    b = open(os.path.join(data, "SONGS.IDX"), "rb").read()
    if b[512 + 32 + 12:512 + 32 + 21] != b"Calm Moon" or "N Calm Moon" not in open(os.path.join(patch, "00000001.CFG")).read():
        fail("rename: the file and the index's record")
    if open(os.path.join(data, "SETLIST.CFG")).read() != "Calm Moon\n":   # (it was "FaWi")
        fail("rename: SETLIST.CFG still says " + repr(open(os.path.join(data, "SETLIST.CFG")).read()))
    if open(os.path.join(data, "LISTS", "C.CFG")).read() != "# tonight\nCalm Moon  # first\n":
        fail("rename: list C still says " + repr(open(os.path.join(data, "LISTS", "C.CFG")).read()))
    if "loaded" not in run(d, "rename", "AmFo", "Deep Sea", ok=False):
        fail("the loaded song renamed without --force")
    out = run(d, "copy", "CaMo", "Dark Sun")
    t = open(os.path.join(patch, "00000004.CFG")).read()
    if "00000004" not in out or "N Dark Sun" not in t or "I 00000004" not in t or t.count("\nN ") != 1:
        fail("copy: a new id past the counter (3), its name and I line: " + out + t)
    run(d, "copy", "CaMo", "Dark Sun", ok=False)              # (taken now)
    run(d, "delete", "DaSu")
    if os.path.exists(os.path.join(patch, "00000004.CFG")) or not os.path.exists(os.path.join(patch, "TRASH/00000004.CFG")):
        fail("delete: to the trash under its id")
    if "DaSu" not in run(d, "trash"):
        fail("trash: not listed")
    if "00000005" not in run(d, "copy", "CaMo", "Eerie Sky"):
        fail("copy: an id in the trash taken again")
    run(d, "restore", "00000004.CFG")
    if not os.path.exists(os.path.join(patch, "00000004.CFG")):
        fail("restore")
    bk = os.path.join(d, "bk")
    run(d, "backup", bk)
    if not all(os.path.exists(os.path.join(bk, f)) for f in ("SONGS.IDX", "SHUTTLE.CFG", "00000001.CFG", "P05.CFG")):
        fail("backup: " + str(os.listdir(bk)))
print("PASS: songs.py: by name, short form or id; rename into the index; names one song's; copy a new id; "
      "the trash; backup with the index")
