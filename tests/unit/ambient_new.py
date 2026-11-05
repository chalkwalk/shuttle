# SPDX-License-Identifier: MIT
"""The three ambient additions of 2026-11-12 on the unit, each recorded (inputs 1-2 only) and its
slot's cost read (row 13): drone's `stack` (choir 100, stack 0 then 100), grains' `pitches`
(scale) and delay's `warp` (100) on an INSERT behind wavetable's chord. Prints level and cost."""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, row, load, latch, playing, new_song, finish, OUT, TOOLS, lab_tracks


def take(tag, secs=3):
    path = os.path.join(OUT, "ambient_%s.wav" % tag)
    subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", str(secs),
                    "--wav", path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    w = wave.open(path); sw = w.getsampwidth()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype={2: np.int16, 4: np.int32}[sw]).reshape(-1, 2)
    x = x.astype(float) / 2.0 ** (8 * sw - 1)
    rms = float(np.sqrt((x ** 2).mean()))
    time.sleep(1.5)                         # the slot peaks: over the last 0.7-1.4 s
    print("%-22s rms %6.1f dBFS | %s | %s" % (tag, 20 * np.log10(rms + 1e-12), row(13), row(0)), flush=True)


new_song()
u.focus(1); load("VOICE", "drone"); time.sleep(4)
take("drone")
u.set("VOICE", "choir", 100); time.sleep(2); take("drone choir 100")
u.set("VOICE", "stack", 100); time.sleep(2); take("drone choir+stack 100")
u.set("VOICE", "stack", 0)
new_song()
u.focus(1); load("VOICE", "wavetable"); load("INSERT", "grains")
u.set("INSERT", "mix", 100)
playing(True); latch([0, 4, 7]); time.sleep(2)
take("grains")
u.set("INSERT", "pitches", "scale"); time.sleep(2); take("grains scale")
u.set("INSERT", "pitches", "off"); u.set("INSERT", "mix", 0)
t = u.state()["focus"]                      # T1's send B (delay, in a new song) all the way up
u.scoped(lambda: (lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_DOWN, lab_tracks.track_key(t)), time.sleep(0.05),
                  u.turn("3", 400), time.sleep(0.05), lab_tracks.lab.event(u.port, lab_tracks.EV_KEY_UP, lab_tracks.track_key(t))))
time.sleep(2); take("delay")
u.stage("SEND"); time.sleep(0.3)
if "SENDB" not in row(6):                   # again: the other send
    u.stage("SEND"); time.sleep(0.3)
u.set("SEND", "warp", 100); time.sleep(2); take("delay warp 100")
finish()
