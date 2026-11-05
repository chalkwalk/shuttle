# SPDX-License-Identifier: MIT
"""wavetable's acoustic banks on the unit (2026-11-15): a new song, T1 VOICE wavetable; each of the
five banks made from the GM font (piano, string, choir, reed, brass) is chosen while a note
holds, so the old bank plays while the new one is made over about 1700 blocks. Then a phrase
at position 0, 50 and 100, recorded from the interface's inputs 1-2 only (tools/listen.py) to
work/scenarios/acoustic-<bank>-<pos>.wav, for listening. Checks the bank names (not
"no font"), each take isn't silent, and no block was late. Uses a new song; ends stopped.
"""
import os, subprocess, sys, time
from shuttle import u, down, up, new_song, finish, row, r0, OUT, REPO

fails = []
new_song(); u.focus(1)
u.load("VOICE", "wavetable"); time.sleep(0.5)
u.set("VOICE", "scan env", 0); u.set("VOICE", "sustain", 100)
late0 = r0()[1]
for bank in ("piano", "string", "choir", "reed", "brass"):
    down(12)                                # a note through the change: the old bank meanwhile
    u.set("VOICE", "bank", bank); time.sleep(3.0)
    up(12); time.sleep(0.5)
    got = row(14)
    print(bank, "|", got, flush=True)
    if "no font" in got:
        fails.append(bank + ": no font")
    for pos in (0, 50, 100):
        u.set("VOICE", "position", pos); time.sleep(0.3)
        wav = os.path.join(OUT, "acoustic-%s-%d.wav" % (bank, pos))
        rec = subprocess.Popen([sys.executable, os.path.join(REPO, "tools", "listen.py"), "--use", "1,2",
                                "--seconds", "4", "--wav", wav], stdout=subprocess.PIPE, text=True)
        time.sleep(0.5)
        for n in (12, 16, 19):
            down(n); time.sleep(0.5); up(n); time.sleep(0.25)
        out = rec.communicate(timeout=30)[0]
        print("  %3d%% |" % pos, " ".join(out.split())[:140], flush=True)
        if "rms" in out and ("rms 0.0000" in out or "-inf" in out):
            fails.append("%s %d silent" % (bank, pos))
late1 = r0()[1]
print("late %d -> %d" % (late0, late1))
if late1 != late0:
    fails.append("late blocks")
finish()
print(("PASS" if not fails else "FAIL") + ": acoustic_wt" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
