# SPDX-License-Identifier: MIT
"""T4 on the unit (docs/ux/PLAN.md 10.7, CUJ.md): a crash mid-set, and what comes back. A new song
with wavetable on T1 and drone on T2, the tempo turned, T2's VOICE page 1 knob 1 turned (all
unsaved), playing; then `lab.py hang` (the app stuck in a loop: the soft restart, sdk/rescue.h,
brings the launcher back), and Shuttle again: the same build from RAM (UNIT_APP, as
tools/unit_suite.sh gives it) or the installed SHUTTLE.APP. Checks: the launcher came back by itself,
Shuttle says the set is back after a crash, and the song, tempo and modules are the ones before.
The set comes from the crash copy in RAM (app/snapshot.h: a pass every 4 s), so the script
waits 10 s after the last change. Ends stopped.
"""
import os, sys, time
from shuttle import u, new_song, finish, row, playing, load, lab_run as lab

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def modules():
    seen = {}
    for t in (1, 2):
        u.focus(t); u.stage("VOICE"); time.sleep(0.3)
        seen[t] = row(3)                    # the VOICE row: the focused track's module
    return seen


new_song()
u.focus(1); load("VOICE", "wavetable")
u.focus(2); load("VOICE", "drone")
u.down("PLAY"); time.sleep(0.05); u.turn("1", -9); time.sleep(0.05); u.up("PLAY"); time.sleep(0.3)
mods = modules()
check("set up: wavetable on T1, drone on T2", "wavetable" in mods[1] and "drone" in mods[2],
      mods)
playing(True)
before = u.state()
print("before:", before, flush=True)
time.sleep(10)                              # two passes of the crash copy

lab("hang", timeout=30)
time.sleep(7)
r = lab("recover", timeout=90)
check("the launcher came back by itself", r.returncode == 0 and "launcher" in r.stdout, r.stdout.strip()[-60:])
app = os.environ.get("UNIT_APP")
r = lab("run", app) if app else lab("open", "SHUTTLE")
check("Shuttle started again", r.returncode == 0, r.returncode)
for _ in range(30):
    try:
        after = u.state()
        break
    except SystemExit:
        time.sleep(1)
else:
    raise SystemExit("FAIL: Shuttle did not come back")
msg = ""
for _ in range(20):                         # said once the first pass of the new copy is whole
    msg = row(14)
    if "crash" in msg:
        break
    time.sleep(0.5)
after = u.state()
print("after: ", after, flush=True)
check("it says the set is back", "back after a crash" in msg, msg)
check("the same song", after["patch"] == before["patch"], "%s -> %s" % (before["patch"], after["patch"]))
check("the tempo kept", abs(after["bpm"] - before["bpm"]) < 0.05, "%.1f -> %.1f" % (before["bpm"], after["bpm"]))
mods = modules()
check("wavetable on T1, drone on T2 again", "wavetable" in mods[1] and "drone" in mods[2],
      mods)
finish()
print(("PASS" if not fails else "FAIL") + ": crash_back" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
