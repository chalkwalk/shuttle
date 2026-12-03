#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Screen v2 stage 6's audit (docs/design/2026-12-02-screen-v2-stage6-plan.md): drive Shuttle on
the unit to each kind of host menu and take a screenshot of it, so the owner can see the kinds side
by side and say which look each kind should take.

  tools/lab_menus.py [OUT]

OUT defaults to /home/programming/shuttle-blind/screen-v2-menus. Uses a new song (songs are
scratch); ends stopped. Shuttle must be running on the unit (RAM-run or installed). A state that
can't be reached is reported and skipped, not fatal.
"""
import os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "tests", "unit"))

# name, what it shows (for the audit's table)
STATES = [
    ("picker", "the module picker: SELECT turned on an empty VOICE (the modules, the lit one's licence, what it does)"),
    ("songs", "the set's SONG pressed again: its pages as a list of names"),
    ("set-song-2", "the set's SONG, page 1: the song list"),
    ("set-mix", "the set's MIX: its list (encoders 1-4's lines numbered)"),
    ("master", "the set's INSERT: the master's page"),
    ("track-mix", "a track's MIX page (the four levels)"),
    ("source", "a sampler's SOURCE page: its lines (name and value)"),
    ("grid", "fm's matrix page: a grid of amounts"),
]


def capture(out):
    from shuttle import u, down, up, playing, new_song, finish, row, lab, load
    import perform
    os.makedirs(out, exist_ok=True)

    def shot(name):
        time.sleep(0.8)                     # the screen's pieces catch up
        lab.shot(u.port, os.path.join(out, name + ".png"))
        print("shot", name, "|", row(14), flush=True)

    def tap_n(b, n):
        for _ in range(n):
            u.tap(b), time.sleep(0.25)

    steps = {
        "picker": lambda: (u.stage("VOICE"), u.turn("TYPE", 2), time.sleep(0.4), shot("picker"),
                           u.tap("NO"), time.sleep(0.3)),
        "songs": lambda: (u.stage("SET"), u.tap(perform.SET_STAGE["SONG"]), shot("songs")),
        "set-song-2": lambda: (u.tap(perform.SET_STAGE["SONG"]), shot("set-song-2")),
        "set-mix": lambda: (u.tap(perform.SET_STAGE["MIX"]), shot("set-mix")),
        "master": lambda: (u.tap(perform.SET_STAGE["INSERT"]), shot("master"), u.out_of_set()),
        "track-mix": lambda: (u.stage("MIX"), shot("track-mix")),
        "source": lambda: (load("VOICE", "sampler"), tap_n(perform.STAGE["VOICE"], 4), shot("source")),
        "grid": lambda: (load("VOICE", "fm"), tap_n(perform.STAGE["VOICE"], 1), shot("grid")),
    }
    new_song(), u.focus(1)
    for st, _ in STATES:
        try:
            steps[st]()
        except (SystemExit, Exception) as e:     # one state's trouble doesn't lose the others
            print("skipped", st, "|", e, flush=True)
            try:
                u.out_of_set()
            except (SystemExit, Exception):
                pass
    finish()


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "/home/programming/shuttle-blind/screen-v2-menus"
    capture(out)


if __name__ == "__main__":
    main()
