# SPDX-License-Identifier: MIT
"""tools/release.py: the release zip and the catalogue Hako's Apps page installs from.

The zip holds SHUTTLE/ (SHUTTLE.APP, MODULES/, GM.FNT, DATA/PATCH/ with the demo songs) and three
files beside it (INSTALL.TXT, LICENSE, THIRDPARTY.md), nothing else; INSTALL.TXT says how much room
the folder takes and how much a unit with Hako and the stock synth has, measured, and the one fits
the other. catalogue.json names SHUTTLE/'s files, file for file, by sha256, and the files are beside
it for the page to fetch. No path says RACK.

    tests/host/release.py            (after `make app modules font`)"""
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
bad = n = 0


def check(ok, what):
    global bad, n
    n += 1
    if not ok:
        bad += 1
        print("FAIL release:", what)


tmp = tempfile.mkdtemp(dir=os.environ.get("TMPDIR"))
r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "release.py"), "--version", "9.9.9",
                    "--out", os.path.join(tmp, "release"), "--site", os.path.join(tmp, "run")],
                   cwd=ROOT, capture_output=True, text=True)
check(r.returncode == 0, "release.py ran: %s %s" % (r.stdout[-300:], r.stderr[-600:]))
zpath = os.path.join(tmp, "release", "shuttle-9.9.9.zip")
if r.returncode or not os.path.exists(zpath):
    print("FAIL release.py: %d checks, %d bad" % (n, bad + 1))
    sys.exit(1)

z = zipfile.ZipFile(zpath)
names = [i.filename for i in z.infolist() if not i.is_dir()]
top = sorted(x for x in names if "/" not in x)
check(top == ["INSTALL.TXT", "LICENSE", "THIRDPARTY.md"], "the files beside SHUTTLE/: %s" % top)
inside = [x for x in names if "/" in x]
check(all(x.startswith("SHUTTLE/") for x in inside), "everything else in SHUTTLE/: %s" % [x for x in inside if not x.startswith("SHUTTLE/")][:5])
check("SHUTTLE/SHUTTLE.APP" in names and "SHUTTLE/GM.FNT" in names, "SHUTTLE.APP and GM.FNT")
mods = [x for x in names if re.fullmatch(r"SHUTTLE/MODULES/[A-Z0-9_-]{1,15}\.MOD", x)]
shelf = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "shelved.py")], capture_output=True,
                       text=True).stdout.split()
want = sorted("SHUTTLE/MODULES/" + m.upper() for m in os.listdir(os.path.join(ROOT, "work", "modules"))
              if m.endswith(".MOD") and m[:-4] not in shelf)     # the shelved: not on the unit (CURATION.md)
check(sorted(mods) == want and len(want) >= 30 and len(shelf) >= 5, "the modules: %d of %d (%d shelved)" % (len(mods), len(want), len(shelf)))
demos = sorted(x for x in names if x.startswith("SHUTTLE/DATA/PATCH/"))
check(demos == ["SHUTTLE/DATA/PATCH/" + d for d in sorted(os.listdir(os.path.join(ROOT, "songs", "demo"))) if d.endswith(".CFG")],
      "the demo songs: %s" % demos)
check(not [x for x in names if "RACK" in x.upper()], "no RACK path")
check(z.read("SHUTTLE/SHUTTLE.APP")[:4] == b"eapp", "SHUTTLE.APP is an app (hako pack)")

text = z.read("INSTALL.TXT").decode()
total = sum(z.getinfo(x).file_size for x in inside)
m = re.search(r"SHUTTLE/ takes ([\d,]+) KB", text)
room = re.search(r"with Hako and the stock synth's file, ([\d,]+) KB", text)
after = re.search(r"Free after Shuttle too: ([\d,]+) KB", text)
num = lambda x: int(x[1].replace(",", ""))
check(m and room and after and num(m) == num(room) - num(after) and num(m) > (total + 1023) // 1024,
      "INSTALL.TXT gives SHUTTLE/'s room on the disk, in whole clusters and its folders (what installing it takes): "
      "%s, free %s, after %s, %d bytes of files" % (m and m[0], room and room[0], after and after[0], total))
check(room and m and int(m[1].replace(",", "")) <= int(room[1].replace(",", "")),
      "it fits the room INSTALL.TXT gives: %s, %s" % (m and m[0], room and room[0]))

cat = json.load(open(os.path.join(tmp, "run", "catalogue.json")))
check(cat.get("folder") == "SHUTTLE" and cat.get("app") == "SHUTTLE.APP" and cat.get("version") == "9.9.9"
      and cat.get("needs_files") is True, "the catalogue's head: %s" % {k: cat.get(k) for k in ("folder", "app", "version", "needs_files")})
listed = {f["path"]: f for f in cat.get("files", [])}


def launcher_takes(p):
    """Hako's sdk/appsysex.h asx_path_ok (launcher 8): NAME.APP, or folders then FILE.EXT, 128 bytes at most."""
    w = r"[A-Z0-9_-]"
    return len(p) <= 128 and bool(re.fullmatch(r"%s{1,8}\.APP|(%s{1,8}/)+%s{1,15}\.%s{1,3}" % (w, w, w, w), p))


sys.path.insert(0, os.path.join(ROOT, "tools"))
from catalogue import launcher_takes as takes          # noqa: E402
long = "SHUTTLE/DATA/HERO/" + "A" * 11 + ".TAK"       # 33 bytes: FILE_LONG's, not FILE's
check(takes(long) and not takes("SHUTTLE/" + "AAAAAAAA/" * 13 + "XY.SND"), "tools/catalogue.py: 128 bytes at most")
check(all(launcher_takes(p) for p in inside), "every path one the launcher takes: %s" % [p for p in inside if not launcher_takes(p)][:5])
check(sorted(listed) == sorted(inside), "the catalogue names SHUTTLE/'s files, the demo songs too: %s" % sorted(set(listed) ^ set(inside))[:5])
same = all(hashlib.sha256(z.read(p)).hexdigest() == f["sha256"] and z.getinfo(p).file_size == f["size"]
           for p, f in listed.items() if p in names)
check(same, "each by sha256 and size")
check(cat.get("bytes") == total, "bytes: %s, %d" % (cat.get("bytes"), total))
here = all(os.path.exists(os.path.join(tmp, "run", f["url"])) and not f["url"].startswith(("/", "http"))
           and hashlib.sha256(open(os.path.join(tmp, "run", f["url"]), "rb").read()).hexdigest() == f["sha256"]
           for f in listed.values())
check(here, "each file beside the catalogue at its relative url")

subprocess.run(["rm", "-r", tmp])
print("%s release.py: %d checks" % ("FAIL" if bad else "ok", n))
sys.exit(bad != 0)
