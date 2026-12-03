#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The picker's shapes side by side (the owner, 2026-12-03): for each value of the set's `picker`
setting, a screenshot of the module list on an empty VOICE at a few modules (descriptions of
different lengths). Shuttle must be running on the unit; uses a new song (songs are scratch).

  tools/lab_picker.py [OUT]       OUT defaults to /home/programming/shuttle-blind/picker-shapes

Files: OUT/<shape>-<n>.png, n the SELECT detents from "-". Ends on the shape it began with.
"""
import os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "tests", "unit"))

SHAPES = ["fixed", "centred", "anchored", "follows", "fixed box", "centred box", "anchored box", "follows box"]
AT = [2, 3, 8]                              # detents from "-" (slowly: one module each)


def set_shape(u, want):
    """the set's MIX list to `picker`, its encoder turned to the shape named; back out of the set"""
    c = u.find("SET MIX", "picker")
    if not c:
        raise SystemExit("no picker line on the set's MIX list")
    short = [x[:10] for x in SHAPES]        # (the lab's line cuts a value at 10)
    enc, val = c["picker"]
    for _ in range(16):
        if val == want[:10]:
            break
        u.turn(enc, 1 if short.index(want[:10]) > short.index(val) else -1), time.sleep(0.3)
        enc, val = u.cells().get("picker", (enc, val))
    u.out_of_set()
    if val != want[:10]:
        raise SystemExit("picker: %s, not %s" % (val, want))
    return val


def main():
    from shuttle import u, new_song, finish, lab
    out = sys.argv[1] if len(sys.argv) > 1 else "/home/programming/shuttle-blind/picker-shapes"
    os.makedirs(out, exist_ok=True)
    new_song(), u.focus(1)
    first = u.find("SET MIX", "picker")["picker"][1]
    first = next(x for x in SHAPES if x[:10] == first)
    u.out_of_set()
    for sh in SHAPES:
        set_shape(u, sh)
        u.stage("VOICE")
        done = 0
        for n in AT:
            while done < n:                 # a hand's pace: fast turns move five a detent
                u.turn("TYPE", 1), time.sleep(0.35)
                done += 1
            time.sleep(0.8)                 # the screen's pieces catch up
            lab.shot(u.port, os.path.join(out, "%s-%d.png" % (sh.replace(" ", "-"), n)))
            print("shot", sh, n, flush=True)
        u.tap("NO"), time.sleep(0.3)
    set_shape(u, first)
    finish()


if __name__ == "__main__":
    main()
