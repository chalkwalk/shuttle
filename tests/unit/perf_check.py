# SPDX-License-Identifier: MIT
"""The performance check, pass or fail: the user's set (user_set.py, ~3.5 min) and 30 page
changes on it (page_lates.py, ~40 s); PASS if neither made a late block and no knob turn took
over a second to show. Run it on a RAM-run build before installing, beside lab_tracks.py.
Writes both outputs to work/scenarios/perf-<time>-*.txt. Its last line is the result."""
import os, re, subprocess, sys, time

here = os.path.dirname(os.path.abspath(__file__))
out = os.environ.get("OUT", os.path.join(os.path.dirname(os.path.dirname(here)), "work", "scenarios"))
os.makedirs(out, exist_ok=True)
stamp = time.strftime("%H%M")
bad = []


def run(name, timeout):
    p = subprocess.run([sys.executable, os.path.join(here, name)], capture_output=True, text=True, timeout=timeout)
    text = p.stdout + p.stderr
    open(os.path.join(out, "perf-%s-%s.txt" % (stamp, name[:-3])), "w").write(text)
    if p.returncode:
        bad.append("%s exited %d: %s" % (name, p.returncode, text.strip().splitlines()[-1:]))
    return text


t = run("user_set.py", 600)
lates = [int(m) for m in re.findall(r"late (\d+) \|", t)]
if lates and lates[-1] > lates[0]:
    bad.append("user_set: late %d -> %d" % (lates[0], lates[-1]))
ui_max = [int(m) for m in re.findall(r"ui\d+/(\d+)", t)]
if ui_max and ui_max[-1] > ui_max[0] and ui_max[-1] > 1000:     # (row 15's max is since the start:
    bad.append("user_set: a turn took %d ms to show" % ui_max[-1])  # only one new in this run counts)
print("user_set:", (t.strip().splitlines() or ["?"])[-1], flush=True)
t = run("page_lates.py", 240)
m = re.search(r"late (\d+) -> (\d+) over", t)
if not m or m[2] != m[1]:
    bad.append("page changes: " + (m[0] if m else "no result"))
print("page_lates:", (t.strip().splitlines() or ["?"])[0], flush=True)
print("FAIL: " + "; ".join(bad) if bad else "PASS: no late block, no turn over 1 s")
