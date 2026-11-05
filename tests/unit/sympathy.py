# SPDX-License-Identifier: MIT
"""Sympathetic strings on the unit (2026-11-15): a new song, T1 VOICE pluck into INSERT resonator,
a few notes under each of the new chords (scale, harmon, harm key), recorded from the interface's
inputs 1-2 only (tools/listen.py) to work/scenarios/sympathy-<chord>.wav, for listening. Checks the
take isn't silent and no block was late. Uses a new song; ends stopped.
"""
import os, subprocess, sys, time
from shuttle import u, down, up, new_song, finish, row, r0, OUT, REPO

fails = []
new_song(); u.focus(1)
u.load("VOICE", "pluck"); u.load("INSERT", "resonator"); time.sleep(0.5)
u.set("INSERT", "decay", 8.0); u.set("INSERT", "mix", 60)
late0 = r0()[1]
for chord in ("scale", "harmon", "harm key"):
    u.set("INSERT", "chord", chord); time.sleep(1.5)
    wav = os.path.join(OUT, "sympathy-%s.wav" % chord.replace(" ", "_"))
    rec = subprocess.Popen([sys.executable, os.path.join(REPO, "tools", "listen.py"), "--use", "1,2",
                            "--seconds", "9", "--wav", wav], stdout=subprocess.PIPE, text=True)
    time.sleep(0.8)
    for n in (12, 16, 19, 14, 21):          # a phrase, a note at a time, the strings ringing on
        down(n); time.sleep(0.25); up(n); time.sleep(0.9)
    out = rec.communicate(timeout=30)[0]
    print(chord, "|", " ".join(out.split())[:160], flush=True)
    if "rms" in out and ("rms 0.0000" in out or "-inf" in out):
        fails.append(chord + " silent")
late1 = r0()[1]
print("late %d -> %d" % (late0, late1))
if late1 != late0:
    fails.append("late blocks")
finish()
print(("PASS" if not fails else "FAIL") + ": sympathy" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
