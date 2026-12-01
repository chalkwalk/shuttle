# SPDX-License-Identifier: MIT
"""The user's set (2026-11-04), built in a new song, then played and looked at.

T1 seq -> acid; T2 euclid chordN -> drums, C D E F latched; T3 seq (4 three-note chords, a bar
each) -> arp -> fm; T4 seq (4 four-note chords, 2 bars each) -> wavetable (A 1 s, D 2 s, S 30 %,
R 0.5 s, 8 voices); T5 fm played live by this script. Then: CPU and lates while playing, turns
on T5's VOICE, page changes, seq's steps shown, screenshots. Ends stopped, notes off.
The late blocks of P8-3 (period 8) were found with it.
"""
import os, time
from shuttle import u, row, status, down, up, load, playing, new_song, finish, OUT, lab


new_song()

# T1: acid from a 16-step seq, two octaves down
u.focus(1); load("VOICE", "acid"); load("SOURCE", "seq")
u.tap("DOWN"); u.tap("DOWN"); time.sleep(0.2)
u.play([9, None, 9, 21, None, 9, None, 7, 9, None, 12, None, 7, None, 4, 7])    # step entry, REC
u.tap("UP"); u.tap("UP")
status("T1 seq -> acid")

# T2: drums from euclid chordN, C D E F latched
u.focus(2); load("VOICE", "drums"); load("SOURCE", "euclid")
u.set("SOURCE", "mode", "chordN")
for n in (0, 2, 4, 5): down(n)
u.tap("OK"); time.sleep(0.1)
for n in (0, 2, 4, 5): up(n)
status("T2 euclid chordN -> drums")

# T3: fm, seq of four 3-note chords a bar each, through arp
u.focus(3); load("VOICE", "fm"); load("SOURCE", "seq"); load("MFX", "arp")
u.set("SOURCE", "step len", "1/1"); u.set("SOURCE", "rec gate", "full")
u.play([[21, 24, 28], [17, 21, 24], [12, 16, 19], [19, 23, 26]])   # Am F C G, around C4
u.set("SOURCE", "length", 4, tol=0.1)
status("T3 seq chords -> arp -> fm")

# T4: wavetable pad, seq of four 4-note chords, 2 bars each
u.focus(4); load("VOICE", "wavetable")
u.set("VOICE", "attack", 1000, tol=40); u.set("VOICE", "decay", 2000, tol=80)
u.set("VOICE", "sustain", 30, tol=1); u.set("VOICE", "release", 500, tol=20)
u.set("MIX", "voices", 8)
load("SOURCE", "seq")
u.set("SOURCE", "step len", "2/1"); u.set("SOURCE", "rec gate", "full")
u.play([[9, 12, 16, 19], [5, 9, 12, 16], [0, 4, 7, 12], [7, 11, 14, 17]])  # Am7 Fmaj7 C G7
u.set("SOURCE", "length", 4, tol=0.1)
status("T4 seq chords -> wavetable")

# T5: fm, two voices, played live below
u.focus(5); load("VOICE", "fm"); u.set("MIX", "voices", 2)
status("T5 fm loaded")

playing(True)
PHRASE = [(24, 0.25), (26, 0.25), (28, 0.5), (31, 0.25), (28, 0.25), (26, 0.5), (24, 1.0)]


def phrase():
    for n, d in PHRASE:
        down(n); time.sleep(d * 0.9); up(n); time.sleep(d * 0.1)


for i in range(4):
    phrase()
    status("playing, T5 live, phrase %d" % (i + 1))

# turns on T5's VOICE while playing: how long they take to reach the panel
u.stage("VOICE"); time.sleep(0.5)
c0 = status("T5 VOICE, before turns")
for i in range(12):
    u.turn("3", -4 if i % 2 == 0 else 4); time.sleep(0.4)
    if i % 4 == 3: phrase()
c1 = status("T5 VOICE, 12 turns")
if c0 and c1:
    print("   12 turns: ui avg %d ms, max %d ms (row 15 no longer counts panel updates)" % (c1[2], c1[3]), flush=True)

# page changes on each track, then seq's steps shown on T1
for t, s in ((1, "SOURCE"), (2, "VOICE"), (3, "MFX"), (4, "VOICE"), (5, "MIX"), (1, "VOICE")):
    u.focus(t); u.stage(s); time.sleep(1.2)
    status("T%d %s" % (t, s))
u.focus(1); u.stage("SOURCE"); time.sleep(0.3)
for _ in range(4):                          # its grid page, the steps playing
    if "kind" in u.cells():
        break
    u.tap("OSCILLATOR"); time.sleep(0.3)
time.sleep(1.5)
lab.shot(u.port, os.path.join(OUT, "user_set-steps.png"))
status("T1 SOURCE steps (shot)")
u.focus(4); u.stage("VOICE"); time.sleep(1.5)
lab.shot(u.port, os.path.join(OUT, "user_set-t4.png"))
status("T4 VOICE (shot)")
time.sleep(8)
status("8 s later")
finish()
