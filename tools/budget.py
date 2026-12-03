#!/usr/bin/env python3
"""The saturation budget (docs/ux/PLAN.md section 3, PRINCIPLES §18): what the panel asks a
player to remember, counted from the grammar table and the pages, against the budget.

    tools/budget.py                      the grammar in msdk/ui.h (ui_grammar[])
    tools/budget.py --grammar tools/grammar_before.txt    the old build's, kept as a table
    tools/budget.py --enforce            exit 1 when a count is over (phase 8: the host suite),
                                         but for the counts held for the user's call (HELD_*)

A grammar is a table, a row a meaning: control | with | where | form | meaning | window | flags
(tools/grammar_before.txt says what each field holds). In msdk/ui.h the same seven fields are
the strings of a row of ui_grammar[]. The modules' pages come from work/host/modcheck --pages
(built by `make work/host/modcheck` or tests/host/run.sh); Shuttle's own pages from the page
name tables in app/main.c.

The counts:
  shifts            buttons held to change what other controls do ("shift:X" in `with`), and NO
                    held, which changes six (counted since the user's call, 2026-11-27: the
                    review's 16; its rows stay "a thing held" in the cells)
  gesture forms     distinct `form`s
  timing windows    distinct `window`s (a time the player must feel)
  busiest control   cells: table 2.7's columns a control fills (alone, a thing held, each shift
                    held), the count PLAN.md's budget of 4 is written for; meanings: its rows (each
                    outcome, as the review counted "about 20" for today's OK), shown, not budgeted
  module pages      the most pages of four knobs in one module (seq: Shuttle's SEQ_PAGES)
  shuttle pages        the track MIX's pages + the set's, lists not counted
  exceptions        rows flagged `exception`, and NAMED: the rules' exceptions the user chose,
                    which live in Shuttle's code, not in a grammar row
  keys not notes    rows flagged `key` with nothing physically held (`with` empty)
"""
import argparse
import os
import re
import subprocess
import sys
from collections import Counter, defaultdict

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FIELDS = ("control", "with", "where", "form", "meaning", "window", "flags")

BUDGET = [  # (name, budget) in PLAN.md section 3's order
    ("shifts", 3),                          # TRACKS, KEEP and NO (the user, 2026-11-27)
    ("gesture forms", 6),
    ("timing windows", 1),
    ("cells of the busiest control", 4),
    ("meanings of the busiest control", None),
    ("pages in a module", 5),               # (PLAN said 4; the user made it 5, 2026-11-18)
    ("pages of a Shuttle face", 5),            # each of a track's MIX and the set's (the user, 2026-11-18)
    ("named exceptions", 3),
    ("keys not notes, nothing held", 1),    # the latched SET face's black keys, the grid: TRACKS held
                                            # without holding it, its LED lit (A4, the owner 2026-12-01)
]

# Over budget and held at what they are while the cut is made, so --enforce fails on any rise but not
# on today's count. A module not named here keeps the budget. Lower a number when its pages are cut;
# remove a line when it is within budget.
HELD_MODULES = {"wavedrum": 6}               # its shape page: the user, 2026-11-19 (weather went to a pick page, 2026-11-18)

# Exceptions to the rules the user chose and wants kept, counted against the budget with the grammar's
# flagged rows (it counted 0 of 3 while these were in the code: the review 2026-11-19). A new one
# needs the user and a line here; one taken out, its line out.
NAMED = [
    ("SELECT on the set's INSERT", "the EQ's low band, its fifth knob, where SELECT chooses a module elsewhere (D28)"),
    ("a track's level past 100", "a bigger share: the other tracks give way, BACK puts them back (PERFORM, from playing)"),
    ("the focus", "ends the keys' held notes, where held notes otherwise survive (CUJ T2, the user's call)"),
]


def rows_from_text(path):
    rows = []
    for n, line in enumerate(open(path), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        f = [x.strip() for x in line.split("|")]
        if len(f) != len(FIELDS):
            sys.exit("%s:%d: %d fields, not %d" % (path, n, len(f), len(FIELDS)))
        rows.append(dict(zip(FIELDS, f)))
    return rows


def rows_from_c(path):
    src = open(path).read()
    m = re.search(r"ui_grammar\[\]\s*=\s*\{(.*?)\n\};", src, re.S)
    if not m:
        return None
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    rows = []
    for r in re.finditer(r"\{([^{}]*)\}", body):
        f = re.findall(r'"((?:[^"\\]|\\.)*)"', r.group(1))
        if len(f) != len(FIELDS):
            sys.exit("%s: a ui_grammar row of %d strings, not %d: %s" % (path, len(f), len(FIELDS), r.group(0)))
        rows.append(dict(zip(FIELDS, f)))
    return rows


def flags(r):
    return set(r["flags"].replace(",", " ").split())


def module_pages(modcheck, main_c):
    try:
        out = subprocess.run([modcheck, "--pages"], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        sys.exit("%s --pages: %s (build it: make work/host/modcheck)" % (modcheck, e))
    pages = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3 and p[0] == "pages":
            pages[p[1]] = int(p[2])
    m = re.search(r"#define SEQ_PAGES\s+(\d+)", open(main_c).read())
    if m and "seq" in pages:                 # Shuttle draws seq's pages itself (its steps are values)
        pages["seq"] = int(m.group(1))
    return pages


def shuttle_pages(main_c):
    """the track MIX's pages and the set's: the entries of their page-name tables."""
    src = open(main_c).read()
    out = {}
    for name in ("mix_page_name", "set_page_name"):
        m = re.search(r"\b%s\[\]\s*=\s*\{(.*?)\};" % name, src, re.S)
        if m:
            out[name.split("_")[0]] = len(re.findall(r'"[^"]*"', re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)))
    return out


def count(rows, mods, shuttle):
    shifts = sorted({r["with"][6:] for r in rows if r["with"].startswith("shift:")}
                    | {"NO" for r in rows if r["with"] == "NO" and r["control"] != "NO"})
    forms = Counter(r["form"] for r in rows)
    windows = Counter(r["window"] for r in rows if r["window"])
    per = defaultdict(list)
    for r in rows:
        per[r["control"]].append(r)
    busiest = sorted(per.items(), key=lambda kv: -len(kv[1]))
    cells = {k: {"alone" if not r["with"] else r["with"] if r["with"].startswith("shift:") else "held" for r in v}
             for k, v in per.items()}
    cbusy = sorted(cells.items(), key=lambda kv: -len(kv[1]))
    mod_max = max(mods.values()) if mods else 0
    exceptions = [r for r in rows if "exception" in flags(r)] + [{"control": n, "meaning": m} for n, m in NAMED]
    keys = [r for r in rows if "key" in flags(r) and not r["with"]]
    c = {
        "shifts": (len(shifts), ", ".join(shifts)),
        "gesture forms": (len(forms), ", ".join("%s %d" % kv for kv in forms.most_common())),
        "timing windows": (len(windows), ", ".join(sorted(windows))),
        "cells of the busiest control": (len(cbusy[0][1]) if cbusy else 0,
                                         ", ".join("%s %d" % (k, len(v)) for k, v in cbusy[:6])),
        "meanings of the busiest control": (len(busiest[0][1]) if busiest else 0,
                                            ", ".join("%s %d" % (k, len(v)) for k, v in busiest[:6])),
        "pages in a module": (mod_max, ", ".join("%s %d" % kv for kv in sorted(mods.items(), key=lambda kv: -kv[1]) if kv[1] > 5)),
        "pages of a Shuttle face": (max(shuttle.values()) if shuttle else 0, ", ".join("%s %d" % kv for kv in shuttle.items())),
        "named exceptions": (len(exceptions), "; ".join("%s: %s" % (r["control"], r["meaning"]) for r in exceptions)),
        "keys not notes, nothing held": (len(keys), "; ".join("%s (%s): %s" % (r["control"], r["where"], r["meaning"]) for r in keys)),
    }
    return c, len(rows), mods


def held_over(c, mods):
    """What --enforce fails on: a count over budget, but for a module in HELD_MODULES (a rise in it
    fails, today's value is reported as held)."""
    bad, held = [], []
    for name, limit in BUDGET:
        v = c[name][0]
        if limit is None or v <= limit:
            continue
        if name == "pages in a module":
            rose = ["%s %d" % (m, n) for m, n in sorted(mods.items()) if n > max(limit, HELD_MODULES.get(m, limit))]
            (bad if rose else held).append(name + (" (" + ", ".join(rose) + ")" if rose else ""))
        else:
            bad.append(name)
    return bad, held


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--grammar", help="a table file (default: msdk/ui.h's ui_grammar[])")
    ap.add_argument("--modcheck", default=os.path.join(ROOT, "work/host/modcheck"))
    ap.add_argument("--main", default=os.path.join(ROOT, "app/main.c"))
    ap.add_argument("--enforce", action="store_true", help="exit 1 when a count is over its budget")
    a = ap.parse_args()
    if a.grammar:
        rows, src = rows_from_text(a.grammar), a.grammar
    else:
        src = os.path.join(ROOT, "msdk/ui.h")
        rows = rows_from_c(src)
        if rows is None:
            sys.exit("%s has no ui_grammar[] table yet: give --grammar" % src)
    c, n, mods = count(rows, module_pages(a.modcheck, a.main), shuttle_pages(a.main))
    over = []
    print("budget: %s, %d meanings" % (os.path.relpath(src, ROOT), n))
    for name, limit in BUDGET:
        v, detail = c[name]
        if limit is None:
            print("  %-34s %3d  (shown, no budget)" % (name, v))
        else:
            if v > limit:
                over.append(name)
            print("  %-34s %3d  budget %d  %s" % (name, v, limit, "OVER" if v > limit else "ok"))
        if detail:
            print("      " + detail)
    print("budget: %s" % ("within" if not over else "over: " + ", ".join(over)))
    bad, held = held_over(c, mods)
    if held:
        print("budget: held at today's count for the user's call: " + ", ".join(held))
    if bad:
        print("budget: OVER, not held: " + ", ".join(bad))
    return 1 if a.enforce and bad else 0


if __name__ == "__main__":
    sys.exit(main())
