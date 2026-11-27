# SPDX-License-Identifier: MIT
"""The rack is Shuttle: no RACK path or RACK_/rack_ name in the sources, and no "rack" on the screen.

Checks every tracked C, C++, header, Python, shell and JavaScript file outside vendored code
(modules/*/mi/, hako/) for "RACK, RACK/, RACK_ and identifiers starting rack_; and the string
literals of what the screen shows (everything under app/) for the word rack.
Prints `ok rename.py` or one `FAIL file:line: text` per hit."""
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SRC = (".c", ".h", ".cpp", ".cc", ".py", ".sh", ".mjs", ".js", ".html")
SCREEN = "app/"                                 # what the app shows comes from its string literals
NAME = re.compile(r'"RACK|RACK/|\bRACK_|\brack_[A-Za-z0-9_]')
STRING = re.compile(r'"(?:[^"\\\n]|\\.)*"')
WORD = re.compile(r"\brack\b", re.I)


def files():
    out = subprocess.run(["git", "-C", ROOT, "ls-files", "--cached", "--others", "--exclude-standard"],
                         capture_output=True, text=True, check=True).stdout.split()
    for f in out:
        if f.startswith("hako/") or "/mi/" in f or f in ("tests/host/rename.py", "tools/convert_rack.py", "tests/host/convert_test.py",
                                                         "tests/host/release.py"):
            continue
        if f.endswith(SRC) and os.path.isfile(os.path.join(ROOT, f)):
            yield f


bad = 0
for f in files():
    for n, line in enumerate(open(os.path.join(ROOT, f), errors="replace"), 1):
        hit = NAME.search(line)
        if not hit and f.startswith(SCREEN):
            hit = next((s for s in STRING.findall(line) if WORD.search(s)), None)
        if hit:
            bad += 1
            if bad <= 40:
                print("FAIL %s:%d: %s" % (f, n, line.strip()[:100]))
splash = open(os.path.join(ROOT, "app/splash.h")).read()   # "Shuttle" large, "on Hako" small
if '"ELZ_1"' in splash or '"on Hako"' not in splash:
    bad += 1
    print("FAIL app/splash.h: the splash should say Shuttle, on Hako (not ELZ_1)")
if bad:
    print("FAIL rename.py: %d lines" % bad)
    sys.exit(1)
print("ok rename.py")
