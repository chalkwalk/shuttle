# SPDX-License-Identifier: MIT
"""R3 on the unit (docs/ux/PLAN.md 10.6, CUJ.md): a controller plays a track, over USB MIDI (lab's
port, as a keyboard's would come). A new song, wavetable on T1 (in ch 1):
- velocity: a note at 120, then the same at 25: the hard one at least 6 dB louder;
- pressure: cutoff touched on VOICE, then MIX's `press to` a detent (the knob touched last: cutoff);
  a note held with channel pressure 0, then 127: brighter (its spectral centroid up by a quarter);
- MPE: then T2 (wavetable) set to in ch MPE, a note on member channel 3: it sounds. (A track in MPE
  takes every channel's notes, by design: so it is set only for this; the first try played T2 all
  along.)
Read on inputs 1-2 only (tools/listen.py; 3-4 are microphones and are never kept). Ends stopped,
everything set back (press to none, T2's in ch 2), quiet.
"""
import os, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, load, TOOLS, OUT

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def send(*b):
    u.port.send(bytes(b))


new_song()
u.focus(2); load("VOICE", "wavetable")    # (MPE only for its own note at the end: a track in MPE takes
u.focus(1); load("VOICE", "wavetable")    # every channel's notes, T1's too, by design)
# wavetable as polysaw was here before 2026-11-23: a rich wave that holds still (the basic bank's
# top, no scan: at its start it is near a sine, and the scan envelope darkens a held note) under a
# filter at 2 kHz (wavetable's opens at 8: pressure would have nothing to open)
u.set("VOICE", "position", 100, tol=2); u.set("VOICE", "scan env", 0, tol=2)
u.set("VOICE", "cutoff", 2000, tol=150)


def pressure_pair(name):
    """a held note, pressure 0 then 127, recorded alone: the two windows' centroids"""
    w = os.path.join(OUT, name + ".wav")
    r = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "5",
                          "--wav", w], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2.0)
    send(0xD0, 0); send(0x90, 45, 100); time.sleep(1.4)
    send(0xD0, 127); time.sleep(1.2); send(0xD0, 0); send(0x80, 45, 0)
    r.wait(timeout=20)
    sys.path.insert(0, TOOLS)
    import listen
    y, fs = listen.read_wav(w)
    def cen(a, b):
        q = y[int((a + 2.0) * fs):int((b + 2.0) * fs)]
        q = q.mean(axis=1) if q.ndim > 1 else q
        f = np.abs(np.fft.rfft(q * np.hanning(len(q))))
        return float((f * np.fft.rfftfreq(len(q), 1.0 / fs)).sum() / max(f.sum(), 1e-12))
    return cen(0.4, 1.3), cen(1.8, 2.5)


p0, p1 = pressure_pair("controller-none")         # pressure with press to none: wavetable's own
print("     pressure with press to none: %.0f -> %.0f Hz" % (p0, p1), flush=True)
knob = "cutoff"
c = u.find("VOICE", knob)                        # cutoff touched (a detent and back): the last knob
u.turn(c[knob][0], 1); time.sleep(0.2); u.turn(c[knob][0], -1); time.sleep(0.3)
c = u.find("MIX", "press to")
u.turn(c["press to"][0], 1); time.sleep(0.5)
aimed = u.cells().get("press to", ("", "?"))[1]
check("press to: the knob touched last", aimed == knob, "%s (touched %s)" % (aimed, knob))
u.stage("VOICE"); time.sleep(0.3)

SECS = 11
wav = os.path.join(OUT, "controller.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", str(SECS),
                        "--wav", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(2.0)
t0 = time.time()
win = {}


def note(name, ch, n, vel, secs, during=None):
    a = time.time() - t0
    send(0x90 | ch, n, vel)
    if during:
        during()
    time.sleep(secs)
    send(0x80 | ch, n, 0)
    win[name] = (a + 0.3, time.time() - t0 - 0.05)
    time.sleep(0.6)


note("hard", 0, 57, 120, 1.2)
note("soft", 0, 57, 25, 1.2)
send(0xD0, 0)
note("no pressure", 0, 45, 100, 1.4)
a = time.time() - t0
send(0x90, 45, 100); time.sleep(0.2); send(0xD0, 127); time.sleep(1.2); send(0xD0, 0); send(0x80, 45, 0)
win["full pressure"] = (a + 0.5, time.time() - t0 - 0.05)
time.sleep(0.6)
rec.wait(timeout=SECS + 10)
u.focus(2); u.set("MIX", "in ch", "MPE"); u.focus(1)
wav2 = os.path.join(OUT, "controller-mpe.wav")
rec = subprocess.Popen([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "5",
                        "--wav", wav2], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(2.0)
t0 = time.time()
win2 = {"quiet": (0.0, 0.8)}
time.sleep(1.0)
a = time.time() - t0
send(0x92, 57, 100); time.sleep(1.2); send(0x82, 57, 0)
win2["MPE ch 3"] = (a + 0.3, time.time() - t0 - 0.05)
rec.wait(timeout=20)

sys.path.insert(0, TOOLS)
import listen                                    # noqa: E402
x, rate = listen.read_wav(wav)
x2, _ = listen.read_wav(wav2)


def db2(k):
    a, b = win2[k]
    s = x2[int((a + 2.0) * rate):int((b + 2.0) * rate)]
    return 20 * np.log10(max(float(np.sqrt(np.mean(s ** 2))) if len(s) else 0.0, 1e-9))


def seg(k):
    a, b = win[k]
    return x[int((a + 2.0) * rate):int((b + 2.0) * rate)]


def db(k):
    s = seg(k)
    return 20 * np.log10(max(float(np.sqrt(np.mean(s ** 2))) if len(s) else 0.0, 1e-9))


def centroid(k):
    s = seg(k)
    s = s.mean(axis=1) if s.ndim > 1 else s
    f = np.abs(np.fft.rfft(s * np.hanning(len(s))))
    hz = np.fft.rfftfreq(len(s), 1.0 / rate)
    return float((f * hz).sum() / max(f.sum(), 1e-12))


print("     " + ", ".join("%s %.1f dB" % (k, db(k)) for k in win), flush=True)
check("velocity: 120 at least 6 dB over 25", db("hard") > db("soft") + 6, "%.1f / %.1f dB" % (db("hard"), db("soft")))
c0, c1 = centroid("no pressure"), centroid("full pressure")
check("pressure aimed at cutoff opens it (centroid up a quarter, more than with none)",
      c1 > 1.25 * c0 and c1 / c0 > 1.15 * (p1 / p0) and db("full pressure") > -50,
      "%.0f -> %.0f Hz (with none %.0f -> %.0f)" % (c0, c1, p0, p1))
check("MPE: a member channel's note sounds on T2", db2("MPE ch 3") > db2("quiet") + 20 and db2("MPE ch 3") > -45,
      "%.1f dB (quiet %.1f)" % (db2("MPE ch 3"), db2("quiet")))

u.focus(1)
c = u.find("MIX", "press to")
u.turn(c["press to"][0], -1); time.sleep(0.4)
check("press to back to none", u.cells().get("press to", ("", "?"))[1] == "none", u.cells().get("press to"))
u.focus(2); u.set("MIX", "in ch", "ch 2"); u.focus(1)
send(0xB0, 123, 0)
finish()
print(("PASS" if not fails else "FAIL") + ": controller" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
