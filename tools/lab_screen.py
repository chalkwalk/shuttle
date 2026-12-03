#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Screen v2's captures (docs/design/2026-12-02-screen-v2-plan.md): drive Shuttle on the unit into
a few named states, take a screenshot of each, and optionally build a blind round of them against
an earlier capture's (blindweb's make_round.py), so the owner judges each stage from the panel.

  tools/lab_screen.py OUT [--against PREV] [--round NAME] [--host] [--states menus --no-capture]

--host draws the same states on the computer instead (tools/hostrack/screen_shots.c: app/main.c
and app/screen.h as on the unit, a demo song with material), for when the unit is away; the
pixels are the screen code's, the panel's own look (its gamma, its viewing angle) is not.

OUT and PREV are folders (a bare name is taken under /home/programming/shuttle-blind/);
--round writes the round to /home/programming/shuttle-blind/NAME. Uses a new song (songs are
scratch); ends stopped. Shuttle must be running on the unit (RAM-run or installed).
"""
import argparse, json, os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "tests", "unit"))
BLIND = "/home/programming/shuttle-blind"

# what each state shows, for the round's questions
STATES = [
    ("playing-dub", "playing, T1 dubbing over its loop (REC's circle large and blue), T2 muted"),
    ("half", "half select on (TRACKS held, T1 tapped twice), playing"),
    ("stopped-replace", "stopped, REC set to replace (NO then REC): the circle small and red"),
    ("tracks", "TRACKS held: the tracks' columns"),
    ("message", "a message showing (KEEP tapped: 'hold it')"),
    ("mix", "the track's MIX page"),
    ("euclid", "euclid on SOURCE, playing: its rings"),
    ("lanes", "lanes on SOURCE, playing: its rows"),
    ("seq", "seq on SOURCE, playing: its steps"),
    ("seq2", "seq2 on SOURCE, a key held: its roll"),
    ("env", "wavetable's envelope page on VOICE, a note held"),
    ("busy", "a busy song (CPU 72 %, set by hand on the computer): the side strips"),
]


def folder(p):
    return p if os.sep in p else os.path.join(BLIND, p)


def capture(out):
    from shuttle import u, down, up, playing, new_song, finish, row, lab, load
    from lab_tracks import track_key
    os.makedirs(out, exist_ok=True)

    def shot(name):
        time.sleep(0.6)                     # the screen's pieces catch up
        lab.shot(u.port, os.path.join(out, name + ".png"))
        print("shot", name, "|", row(14), flush=True)

    def rec():
        u.tap("REC"), time.sleep(0.15)

    new_song(), u.focus(1)
    u.load("VOICE", "wavetable"), u.load("SOURCE", "seq"), time.sleep(0.5)
    u.focus(2), u.load("VOICE", "fm"), u.focus(1), time.sleep(0.3)
    playing(False), time.sleep(0.3)
    rec()                                   # armed: the first key starts the clock and the take
    down(12), time.sleep(0.3), up(12), time.sleep(0.3)
    for n in (16, 19):
        down(n), time.sleep(0.12), up(n), time.sleep(0.2)
    rec(), time.sleep(2.4)                  # ends with its bar; seq dubs on
    u.key(track_key(2)), time.sleep(0.2)    # T2 muted
    down(14), time.sleep(0.2)               # a key held while dubbing: lit
    shot("playing-dub")
    up(14), time.sleep(0.1)
    rec(), time.sleep(2.4)                  # dubbing ends at the grid
    u.scoped(lambda: (u.key(track_key(1)), time.sleep(0.1), u.key(track_key(1))))
    shot("half")
    u.scoped(lambda: (u.key(track_key(1)), time.sleep(0.1), u.key(track_key(1))))
    playing(False), time.sleep(0.3)
    u.tap("NO"), time.sleep(0.05), rec()    # NO then REC: replace
    rec()                                   # (REC again: armed would start a take; back to idle)
    shot("stopped-replace")
    u.tap("NO"), time.sleep(0.05), rec(), rec()     # back to dub
    u.down("TRACKS"), time.sleep(0.5)
    shot("tracks")
    u.up("TRACKS"), time.sleep(0.2)
    u.tap("KEEP"), time.sleep(0.1)
    shot("message")
    u.stage("MIX"), time.sleep(0.3)
    shot("mix")
    playing(True)                           # the modules' pictures (stage 5), T1 playing
    for name in ("euclid", "lanes", "seq", "seq2"):
        load("SOURCE", name), time.sleep(0.6)
        if name == "seq2":                  # a key held, lit on its roll
            down(16), time.sleep(0.3)
        shot(name)
        if name == "seq2":
            up(16)
    load("VOICE", "wavetable"), u.find("VOICE", "attack")    # (polysaw till 2026-12-03: shelved, not in the list)
    down(14), time.sleep(0.3)               # a note held: where it is on the envelope
    shot("env")
    up(14)
    finish()                                # (no busy state here: the host's, by hand)


def capture_host(out):
    import subprocess
    from PIL import Image
    repo = os.path.dirname(HERE)
    env = dict(os.environ, TMPDIR=os.path.join(repo, "work", "tmp"))
    subprocess.run(["make", "-j4", "work/host/screen_shots"], cwd=repo, env=env, check=True,
                   stdout=subprocess.DEVNULL)
    img = os.path.join(repo, "work", "tmp", "dbg", "s.img")
    if not os.path.exists(img):
        sys.exit("lab_screen: no %s (tests/host/run.sh makes it)" % img)
    os.makedirs(out, exist_ok=True)
    subprocess.run([os.path.join(repo, "work", "host", "screen_shots"), img,
                    os.path.join(repo, "songs", "demo", "DE000001.CFG"), out], check=True)
    for st, _ in STATES:
        ppm = os.path.join(out, st + ".ppm")
        if os.path.exists(ppm):
            im = Image.open(ppm)            # 3x, pixels kept square (as the mocks)
            im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(os.path.join(out, st + ".png"))
            os.remove(ppm)


def make_round(prev, out, name, only=None, host=False, states=None):
    where = "drawn on the computer (the screen code's pixels, not the panel's look)" if host else "captured on the unit"
    spec = dict(title="Shuttle screen v2: " + name,
                brief="The panel as it is now (" + os.path.basename(out) + ") against before (" +
                      os.path.basename(prev) + "), " + where + ". Say which you would rather "
                      "have, and note anything that reads badly.",
                columns=["rather have", "note"], pairs=[])
    for st, what in states or STATES:
        if only and st not in only:
            continue
        a, b = os.path.join(prev, st + ".png"), os.path.join(out, st + ".png")
        if os.path.exists(a) and os.path.exists(b):
            if open(a, "rb").read() == open(b, "rb").read():
                continue                    # unchanged by this stage: nothing to judge
            spec["pairs"].append(dict(a=a, b=b, a_label="before", b_label="now", question=what))
    path = os.path.join(out, "spec.json")
    json.dump(spec, open(path, "w"), indent=1)
    dest = os.path.join(BLIND, name)
    os.system("python3 /home/programming/blindweb/make_round.py %s %s" % (path, dest))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--against")
    ap.add_argument("--round")
    ap.add_argument("--no-capture", action="store_true", help="only build the round")
    ap.add_argument("--only", help="the states to put in the round, comma separated")
    ap.add_argument("--host", action="store_true", help="draw on the computer, not the unit")
    ap.add_argument("--states", choices=["screen", "menus"], default="screen",
                    help="the round's states: this tool's, or tools/lab_menus.py's (with --no-capture)")
    a = ap.parse_args()
    out = folder(a.out)
    if a.host:
        capture_host(out)
    elif not a.no_capture:
        capture(out)
    if a.against and a.round:
        states = None
        if a.states == "menus":
            import lab_menus
            states = lab_menus.STATES
        make_round(folder(a.against), out, a.round, a.only.split(",") if a.only else None, a.host, states)


if __name__ == "__main__":
    main()
