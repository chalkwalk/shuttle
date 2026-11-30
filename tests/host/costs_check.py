# SPDX-License-Identifier: MIT
"""app/COSTS.CFG (tools/bench.py's table, what is measured) and app/cost.h's costs_cfg (the same
lines compiled in) must hold the same rows: the table is copied by hand, and a row changed in one
alone left Shuttle's governor on the old cost. Rows are compared as sets of (kind, name) -> numbers,
so their order and COSTS.CFG's comments are free. `costs_check.py [CFG COST_H]` (both default to
the repository's)."""
import os
import re
import sys

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
cfg_path = sys.argv[1] if len(sys.argv) > 2 else os.path.join(root, "app", "COSTS.CFG")
h_path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, "app", "cost.h")


def rows(text, where):
    out = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        f = line.split()
        if f[0] not in ("E", "F", "M") or len(f) < 3:
            sys.exit("FAIL: %s: not a cost row: %r" % (where, line))
        key = (f[0], f[1])
        if key in out:
            sys.exit("FAIL: %s: %s %s twice" % (where, *key))
        out[key] = [int(x) for x in f[2:]]
    return out


cfg = rows(open(cfg_path).read(), "COSTS.CFG")
h = open(h_path).read()
m = re.search(r"costs_cfg\[\]\s*=\s*(?:/\*.*?\*/\s*)?((?:\"(?:[^\"\\]|\\.)*\"\s*)+);", h, re.S)
if not m:
    sys.exit("FAIL: no costs_cfg string in " + h_path)
text = "".join(re.findall(r"\"((?:[^\"\\]|\\.)*)\"", m.group(1))).replace("\\n", "\n")
comp = rows(text, "cost.h")
bad = []
for k in sorted(set(cfg) | set(comp)):
    if cfg.get(k) != comp.get(k):
        bad.append("%s %s: COSTS.CFG %s, cost.h %s" % (k[0], k[1], cfg.get(k), comp.get(k)))
if bad:
    print("\n".join(bad))
    sys.exit("FAIL: app/COSTS.CFG and app/cost.h's costs_cfg differ (%d rows)" % len(bad))
print("costs: COSTS.CFG and cost.h agree, %d rows" % len(cfg))
