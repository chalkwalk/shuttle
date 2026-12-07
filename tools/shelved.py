#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The shelved modules (docs/CURATION.md), read from Shuttle's own list (`shelved[]` in
app/modfiles.h), so there is one list. Printed one a line; `make install` and tools/release.py
leave these off the unit (the owner, 2026-12-07: the unit's disk was full with a recorded GM
font, and a shelved module is never offered there). Build them all the same: the web build,
the host tests and an install by hand still use them.

    shelved.py          the names, one a line
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))


def shelved(root=os.path.dirname(HERE)):
    text = open(os.path.join(root, "app", "modfiles.h")).read()
    m = re.search(r"shelved\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        raise SystemExit("shelved.py: no shelved[] in app/modfiles.h")
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)    # (its comments say why, in words)
    return re.findall(r'"([a-z0-9_]+)"', body)


if __name__ == "__main__":
    print("\n".join(shelved()))
