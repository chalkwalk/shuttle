# SPDX-License-Identifier: MIT
"""tools/convert_rack.py on made-up disks: the rack's RACK/DATA/ becomes SHUTTLE/DATA/ (RACK.CFG as
SHUTTLE.CFG, RACKSET.CFG as SET.CFG, the songs and the rest as they were), the source untouched,
a second run the same bytes, a file already in SHUTTLE/DATA/ that differs kept and named."""
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TOOL = os.path.join(ROOT, "tools", "convert_rack.py")
bad = n = 0


def check(ok, what):
    global bad, n
    n += 1
    if not ok:
        bad += 1
        print("FAIL convert:", what)


def tree(d):
    """{relative path: sha256} of every file under d"""
    out = {}
    for base, _, files in os.walk(d):
        for f in files:
            p = os.path.join(base, f)
            out[os.path.relpath(p, d)] = hashlib.sha256(open(p, "rb").read()).hexdigest()
    return out


def put(d, files):
    for name, data in files.items():
        os.makedirs(os.path.dirname(os.path.join(d, name)), exist_ok=True)
        open(os.path.join(d, name), "wb").write(data)


def run(*args):
    return subprocess.run([sys.executable, "-I", TOOL] + list(args), capture_output=True, text=True)


tmp = tempfile.mkdtemp(dir=os.environ.get("TMPDIR"))
src, dst = os.path.join(tmp, "old"), os.path.join(tmp, "new")
SONG = b"F 2\nN Faded Wire\nS 0 0 0 0 0 0 0 0 0 0 0\nS 1 1 1 1 1 0 0 0 0 0 0\n"
put(src, {"RACK/DATA/RACK.CFG": b"F 2\nI 00000002\n", "RACK/DATA/RACKSET.CFG": b"R 1 2 3".ljust(512),
          "RACK/DATA/PATCH/00000002.CFG": SONG, "RACK/DATA/PATCH/00000001.CFG": b"F 2\nN Mellow Quartz\n",
          "RACK/DATA/SONGS.IDX": bytes(range(256)) * 4, "RACK/DATA/HERO/P11.TAK": b"take",
          "RACK/RACK.APP": b"the old app", "RACK/MODULES/ACID.MOD": b"a module", "OTHER.TXT": b"not ours"})
before = tree(src)

r = run(src, dst)
check(r.returncode == 0, "the first run: %s %s" % (r.stdout, r.stderr))
got = tree(dst)
want = {"SHUTTLE/DATA/SHUTTLE.CFG", "SHUTTLE/DATA/SET.CFG", "SHUTTLE/DATA/PATCH/00000002.CFG",
        "SHUTTLE/DATA/PATCH/00000001.CFG", "SHUTTLE/DATA/SONGS.IDX", "SHUTTLE/DATA/HERO/P11.TAK"}
check(set(got) == want, "the files written: %s" % sorted(got))
check(got.get("SHUTTLE/DATA/PATCH/00000002.CFG") == before["RACK/DATA/PATCH/00000002.CFG"], "a song's bytes as they were")
check(got.get("SHUTTLE/DATA/SHUTTLE.CFG") == before["RACK/DATA/RACK.CFG"], "RACK.CFG as SHUTTLE.CFG")
check(got.get("SHUTTLE/DATA/SET.CFG") == before["RACK/DATA/RACKSET.CFG"], "RACKSET.CFG as SET.CFG")
check(tree(src) == before, "the source untouched")

r = run(src, dst)
check(r.returncode == 0 and tree(dst) == got, "a second run: the same bytes (%s)" % r.stdout.strip())

open(os.path.join(dst, "SHUTTLE/DATA/PATCH/00000001.CFG"), "wb").write(b"F 2\nN Mellow Quartz, newer\n")
r = run(src, dst)
check(r.returncode == 0 and open(os.path.join(dst, "SHUTTLE/DATA/PATCH/00000001.CFG"), "rb").read().endswith(b"newer\n")
      and "00000001.CFG" in r.stdout, "a newer file in SHUTTLE/DATA kept and named: %s" % r.stdout.strip())

r = run(os.path.join(tmp, "nothing"), dst)
check(r.returncode != 0 and "RACK/DATA" in r.stdout + r.stderr, "no RACK/DATA: refused, saying where it looked")

both = os.path.join(tmp, "both")          # one disk with RACK/ and SHUTTLE/: only SHUTTLE/DATA written
put(both, {"RACK/DATA/RACK.CFG": b"F 2\n", "RACK/DATA/PATCH/00000003.CFG": SONG, "SHUTTLE/SHUTTLE.APP": b"app"})
was = {k: v for k, v in tree(both).items() if not k.startswith("SHUTTLE/DATA/")}
r = run(both, both)
now = tree(both)
check(r.returncode == 0 and {k: v for k, v in now.items() if not k.startswith("SHUTTLE/DATA/")} == was
      and "SHUTTLE/DATA/PATCH/00000003.CFG" in now, "RACK/ and SHUTTLE/ on one disk: only SHUTTLE/DATA/ written")

shutil.rmtree(tmp)
print("%s convert_test.py: %d checks" % ("FAIL" if bad else "ok", n))
sys.exit(bad != 0)
