#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Measure what each module costs on the unit (docs/PERFORM.md, cost): Shuttle running (`make run`
or installed), a new song, T1 focused at 8 voices; each engine loaded into T1's VOICE by name and played with
0, 1, 2, 4 and 8 notes, struck again and again (attacks cost most); each effect loaded into T1's
INSERT with polysaw playing four notes. It reads Shuttle's per-slot peaks (lab row 13: the most
cycles a block over the last 0.7-1.4 s, tenths of a % of a block) and prints COSTS.CFG lines:

    E name base v1 v2 v4 v8         an engine: tenths of a % with 0, 1, 2, 4, 8 notes
    S name base v1 v2 v4 v8         the same notes struck once, into silence: the strike's peak
    H name base v1 v2 v4 v8         the same notes held, 2.6 s after the strike: what they cost
                                    ringing (a decaying engine: what is left of them)
    F name cost                     an effect
    M name v0 v1 ...                a mono engine by its first parameter, four notes

    tools/bench.py [--engines a,b] [--effects c,d] [--models macro] [--out FILE]

The notes go in as USB MIDI on T1's channel (1), written on the lab's own port, all of a strike in
one write as a keyboard's chord comes (so its note-ons share a block); --keys plays them on the
unit's keys through lab instead (one event at a time: a strike spread over a few blocks).
Taking turns on the unit is Hako's (HAKO_LOCK): a whole table is about 25 minutes, so take the
device first (`devlease busy elz1 30`) or run it in parts with --engines / --effects.

E is what Shuttle's table uses: playing, each strike over the last one's release, so n notes
are up to 2n voices and an engine's voice limit flattens it (fm: 6, so 4 notes and 8 cost the
same). S and H take it apart: S - H is the strike's own cost (note-on set-up, an attack), H per
note the voice's, E - S the tails (2026-11-06). Shuttle reads E, M and F lines only: they go into
app/COSTS.CFG by hand, and the same lines into app/cost.h's costs_cfg (the host suite checks the two
agree). Before 2026-11-30 this drove the panel of the old layout through elz_1's lab.py and played
with amidi, a second process on the unit's port."""
import argparse
import os
import re
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tests", "unit"))

ENGINES = ("polysaw,wavetable,fm2,fm,acid,modal,drums,gm,pd,fold,speech,chiptune,terrain,mallet,pluck,"
           "drone,wind,rain,surf,fire,organism,weather,macro,blow,wavedrum,sampler")
EFFECTS = "delay,reverb,chorus,drive,tape,grains,filter,resonator"
CHORD = [48, 55, 60, 64, 67, 71, 74, 76]    # MIDI notes; as keys, semitones over the lowest
ALL = range(36, 90)

sh = None                                   # tests/unit/shuttle, imported in main (it connects)
keys = False


def send(on=(), off=()):
    """note-offs then note-ons, as one MIDI write on channel 1 (or as lab key events)"""
    if keys:
        for n in off:
            sh.up(n - CHORD[0])
        for n in on:
            sh.down(n - CHORD[0])
        return
    b = bytearray()
    for n in off:
        b += bytes((0x80, n, 0))
    for n in on:
        b += bytes((0x90, n, 100))
    if b:
        sh.u.port.send(bytes(b))


def all_off():
    """every note the bench plays, off (keys: the chord's; MIDI: CC 123 too), then time for releases"""
    if keys:
        send(off=CHORD)
    else:
        send(off=ALL)
        sh.u.port.send(bytes((0xB0, 123, 0)))
    time.sleep(3)


def slots():
    m = re.search(r"slot m(\d+) e(\d+) a(\d+) b(\d+) x(\d+)", sh.row(13))
    return dict(zip("meabx", map(int, m.groups()))) if m else None


def read(key, n=3, gap=0.3):
    best = 0
    for _ in range(n):
        s = slots()
        if s:
            best = max(best, s[key])
        time.sleep(gap)
    return best


def peak(notes, key, secs=2.5):
    """strike the notes again and again for secs; the slot's peak (tenths of a %)"""
    end = time.time() + secs
    while time.time() < end:
        send(on=notes, off=notes)
        time.sleep(0.25)
    return read(key)


def measure(notes, key):
    """(strike, held, again) for these notes: one strike from silence, read at once; the same
    held 2.6 s, read once the strike is out of the window; then struck again and again"""
    all_off()
    if not notes:
        v = peak([], key)
        return v, v, v
    send(on=notes)
    t0 = time.time()
    time.sleep(0.2)
    strike = read(key, gap=0.2)
    time.sleep(max(0, 2.6 - (time.time() - t0)))
    s = slots()
    held = s[key] if s else 0
    again = peak(notes, key)
    all_off()
    return strike, held, again


def load(stage, name):
    try:
        sh.load(stage, name)
    except SystemExit as e:                 # (perform's load: "no NAME in STAGE's TYPE list")
        print("# %s: %s" % (name, e), flush=True)
        return False
    time.sleep(0.5)
    return True


def main():
    global sh, keys
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engines", default=ENGINES)
    ap.add_argument("--effects", default=EFFECTS)
    ap.add_argument("--models", default="")
    ap.add_argument("--keys", action="store_true", help="play on the unit's keys (lab), not USB MIDI")
    ap.add_argument("--out")
    a = ap.parse_args()
    keys = a.keys
    import shuttle
    sh = shuttle
    print("# tools/bench.py %s, %s" % (time.strftime("%Y-%m-%d %H:%M"), "keys" if keys else "MIDI ch 1"), flush=True)
    sh.new_song()
    sh.u.focus(1)
    sh.u.set("MIX", "voices", 8, tol=0.1)   # (a new song's 4 flattened 8 notes to 4: polysaw 85, not 186)
    lines = []
    for e in filter(None, a.engines.split(",")):
        if not load("VOICE", e):
            continue
        r = [measure(CHORD[:n], "e") for n in (0, 1, 2, 4, 8)]
        for k, tag in ((2, "E"), (0, "S"), (1, "H")):
            lines.append("%s %s %s" % (tag, e, " ".join(str(x[k]) for x in r)))
            print(lines[-1], flush=True)
    for e in filter(None, a.models.split(",")):
        if not load("VOICE", e):
            continue
        for _ in range(5):                  # its first page: a module with pages may show
            if "model" in sh.u.cells():     # another (macro's [env]: 2026-11-02)
                break
            sh.u.stage("VOICE")             # again: the next page
            time.sleep(0.5)
        else:
            print("# %s: no model page" % e, flush=True)
            continue
        enc = sh.u.cells()["model"][0]
        sh.u.turn(enc, -40)
        time.sleep(0.5)
        v, seen = [], None
        while sh.u.cells().get("model") != seen:
            seen = sh.u.cells().get("model")
            v.append(peak(CHORD[:4], "e", 3.0))
            all_off()
            sh.u.turn(enc, 1)
            time.sleep(0.3)
        lines.append("M %s %s" % (e, " ".join(map(str, v))))
        print(lines[-1], flush=True)
    if a.effects:
        load("VOICE", "polysaw")
        for f in filter(None, a.effects.split(",")):
            if not load("INSERT", f):
                continue
            all_off()
            lines.append("F %s %d" % (f, peak(CHORD[:4], "a")))
            print(lines[-1], flush=True)
    all_off()
    sh.finish()
    if a.out:
        with open(a.out, "w") as f:
            f.write("# tools/bench.py %s: tenths of a %% of a 64-frame block, peaks\n" % time.strftime("%Y-%m-%d")
                    + "\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
