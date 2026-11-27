#!/usr/bin/env python3
"""depth.py: where each parameter lives, as a player must remember and reach it (the review
2026-11-19, 2.2: the cost model counted presses, not what must be remembered).

For every module (work/host/modcheck --depth) and Shuttle's two lists (app/main.c):

  depth    what must be recalled to address it: 0 on page 1 of its stage; +1 on a later page;
           +1 inside a pick page (the choice on encoder 1 as well as the page); the track's MIX
           list +2 (its page, then the line), the set's list +3 (the set, its MIX, the line)
  taps     stage taps from page 1 to its page (the pages in order)
  detents  encoder 1 from its first choice (a pick page), or TYPE from the list's top line

A report to judge by, not a budget: what should be enforced stays in tools/budget.py.

    python3 tools/depth.py [--modcheck PATH] [--top N] [--module NAME]
"""
import argparse
import os
import re
import subprocess
import sys
from collections import defaultdict

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))


def module_rows(modcheck):
    try:
        out = subprocess.run([modcheck, "--depth"], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        sys.exit("%s --depth: %s (build it: make work/host/modcheck)" % (modcheck, e))
    rows = []
    for line in out.splitlines():
        p = line.split(None, 4)
        if len(p) == 5 and p[0] == "depth" and p[1] != "seq":     # (seq's steps are values Shuttle draws, not knobs)
            page, choice = int(p[2]), int(p[3])
            if page < 0:
                rows.append(dict(module=p[1], name=p[4], page=None))
                continue
            rows.append(dict(module=p[1], name=p[4], page=page, choice=choice,
                             depth=(page > 1) + (choice >= 0), taps=page - 1, detents=max(choice, 0)))
    return rows


def shuttle_rows(main_c):
    """the track's MIX list and the set's list: each line's place"""
    src = open(main_c).read()
    rows = []
    for arr, where, depth in (("track_list", "track MIX list", 2), ("set_list", "the set's list", 3)):
        m = re.search(r"static const uint8_t %s\[\] = \{(.*?)\};" % arr, src, re.S)
        if not m:
            continue
        body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
        for i, x in enumerate(re.findall(r"X_\w+", body)):
            rows.append(dict(module=where, name=x[2:].lower(), page=2, choice=-1, depth=depth, taps=1, detents=i))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--modcheck", default=os.path.join(ROOT, "work/host/modcheck"))
    ap.add_argument("--top", type=int, default=15, help="the deepest addresses to list")
    ap.add_argument("--module", help="every parameter of one module (or 'track MIX list')")
    a = ap.parse_args()
    rows = module_rows(a.modcheck) + shuttle_rows(os.path.join(ROOT, "app/main.c"))
    if a.module:
        for r in rows:
            if r["module"] == a.module:
                print("%-16s page %s  choice %s  depth %s  taps %s  detents %s" % (
                    r["name"], r["page"] or "-", r.get("choice", "-"), r.get("depth", "-"),
                    r.get("taps", "-"), r.get("detents", "-")))
        return
    per = defaultdict(list)
    for r in rows:
        per[r["module"]].append(r)
    print("| module | params | page 1 | deeper | picked | off the pages | mean depth | max taps + detents |")
    print("|---|---|---|---|---|---|---|---|")
    for m, rs in sorted(per.items(), key=lambda kv: -sum(r.get("depth", 0) for r in kv[1]) / len(kv[1])):
        on = [r for r in rs if r["page"]]
        p1 = sum(1 for r in on if r["depth"] == 0)
        picked = sum(1 for r in on if r["choice"] >= 0)
        mean = sum(r["depth"] for r in on) / len(on) if on else 0
        reach = max((r["taps"] + r["detents"] for r in on), default=0)
        print("| %s | %d | %d | %d | %d | %d | %.2f | %d |" % (m, len(rs), p1, len(on) - p1, picked,
                                                             len(rs) - len(on), mean, reach))
    deep = sorted((r for r in rows if r["page"]), key=lambda r: (-r["depth"], -(r["taps"] + r["detents"])))
    print("\nThe deepest %d addresses (depth, then taps + detents):\n" % a.top)
    for r in deep[:a.top]:
        print("- %s: %s (depth %d, %d taps, %d detents)" % (r["module"], r["name"], r["depth"], r["taps"], r["detents"]))


if __name__ == "__main__":
    main()
