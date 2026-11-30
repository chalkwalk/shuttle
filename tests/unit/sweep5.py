# SPDX-License-Identifier: MIT
"""Five tracks playing, the engines swept in context (the owner, 2026-11-29: five tracks of audio
without the panel becoming unusably slow; which engine costs what in a real set).

A new song, playing at 120: T1 drums (euclid over three latched drum keys), T2 a bed (a latched
chord), T3 bass (arp over a latched fifth), T4 chords (a latched four-note chord), T5 lead (arp
over a latched triad). The baseline is the cheapest engine of each slot (app/COSTS.CFG); then each
slot's options in turn, the others at the baseline, the slot back after. Each step: total needed %,
audio %, late blocks and governor cuts in its window, and the panel: its own timings (row 15's ui avg / max) and a VOICE knob
turned six times, the time until the lab sees it on the screen. A measurement, not pass/fail: a table in work/scenarios/.
Ends stopped, quiet. SWEEP_SLOTS=3,4 sweeps only those."""
import os, re, time
from shuttle import u, row, r0, r15, load, latch, playing, new_song, finish, OUT

SLOTS = [  # (track, role, baseline, options, keys latched, MIDI effect)
    (1, "drums",  "wavedrum", ["drums", "sampler"],                                            [0, 2, 4],      "euclid"),
    (2, "bed",    "wind",     ["drone", "weather", "organism", "rain", "surf", "fire", "grains"], [0, 7, 12],    None),
    (3, "bass",   "polysaw",  ["acid", "chiptune", "wavetable", "fm2", "fm", "pluck", "pd"],    [0, 7],         "arp"),
    (4, "chords", "polysaw",  ["fm2", "wavetable", "fold", "gm", "pd", "blow", "fm", "mallet", "modal"], [12, 16, 19, 23], None),
    (5, "lead",   "polysaw",  ["chiptune", "wavetable", "fm2", "pd", "pluck", "mallet", "blow", "fm"], [24, 28, 31], "arp"),
]
want = os.environ.get("SWEEP_SLOTS")
log = open(os.path.join(OUT, "sweep5.txt"), "a")


def out(s):
    print(s, flush=True)
    log.write(s + "\n"); log.flush()


def measure(tag, t):
    time.sleep(3)
    t0 = time.time(); _, late0, _ = r0(); cuts = 0; aud = []; scr = []; uimax = 0; uiavg = []
    while time.time() - t0 < 4:
        b = r15()
        aud.append(b[0]); scr.append(b[1]); uiavg.append(b[2]); uimax = max(uimax, b[3])
        cuts += row(14).startswith("late") or row(14).startswith("slow panel")
        time.sleep(0.2)
    tot, late1, _ = r0()
    u.focus(t); u.stage("VOICE"); time.sleep(0.3)
    lat = []
    for i in range(6):
        v0 = u.rows().get(9); t1 = time.time(); u.turn("3", -5 if i % 2 == 0 else 5)
        while u.rows().get(9) == v0 and time.time() - t1 < 4:
            pass
        lat.append(time.time() - t1)
    lat.sort()
    out("%-24s needed %3d%%  audio %3d%%  screen %3d%%  late +%-3d gov %-2d  ui %2d / %3d ms  lab-seen %4.0f ms  %s"
        % (tag, tot, sorted(aud)[len(aud) // 2], sorted(scr)[len(scr) // 2], late1 - late0, cuts,
           sorted(uiavg)[len(uiavg) // 2], uimax, lat[3] * 1000, row(14)[:40]))


out("--- sweep5 %s, %s" % (time.strftime("%Y-%m-%d %H:%M"), u.hello() if hasattr(u, "hello") else ""))
new_song()
for t, role, base, opts, keys, mfx in SLOTS:
    u.focus(t)
    load("VOICE", base)
    if mfx:
        u.load("MFX", mfx); time.sleep(0.5)
    latch(keys)
playing(True)
measure("baseline", 4)
for t, role, base, opts, keys, mfx in SLOTS:
    if want and str(t) not in want.split(","):
        continue
    for o in opts:
        u.focus(t)
        try:
            load("VOICE", o)
        except SystemExit as e:
            out("T%d %s %s: not loaded (%s)" % (t, role, o, e)); continue
        measure("T%d %-6s %s" % (t, role, o), t)
    u.focus(t); load("VOICE", base)
measure("baseline again", 4)
finish()
