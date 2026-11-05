# SPDX-License-Identifier: MIT
"""MPE per track, heard: T2 wavetable with in ch MPE, T1 focused and empty. Notes on MIDI channels
1 and 3 (a member channel, bent before its note) must sound, from T2. Records inputs 1-2 of the
interface (the unit; never the mics on 3-4) to OUT and prints the RMS of quiet vs the notes.
Sets T2's in ch back to ch 2 at the end. Changes the current song: start from a new one."""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, row, OUT, TOOLS


def rms(name, play):
    path = os.path.join(OUT, name)
    p = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "2",
                          "--wav", path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.4); play(); p.wait()
    w = wave.open(path)
    a = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2)[:, 1].astype(float)
    return float(np.sqrt((a ** 2).mean())) / 32768


def notes():
    u.port.send(bytes([0xE2, 0x00, 0x50]))      # member channel 3: bend up, before its note
    u.port.send(bytes([0x92, 57, 100])); u.port.send(bytes([0x90, 64, 100]))
    time.sleep(1.0)
    u.port.send(bytes([0x82, 57, 0])); u.port.send(bytes([0x80, 64, 0]))


print(row(0))
u.focus(2); u.load("VOICE", "wavetable"); u.set("MIX", "in ch", "MPE")
print("T2 in ch:", u.cells().get("in ch"))
u.focus(1)
quiet = rms("mpe-none.wav", lambda: None)
loud = rms("mpe-t2.wav", notes)
print("rms: nothing %.5f, MPE notes %.5f (%s)" % (quiet, loud, "PASS" if loud > 4 * quiet + 1e-4 else "FAIL"))
u.focus(2); u.set("MIX", "in ch", "ch 2"); u.focus(1)
u.port.send(bytes([0xB0, 123, 0]))
print("end", row(0))
