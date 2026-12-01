# SPDX-License-Identifier: MIT
"""A1, A2, A9 on the unit with AUX IN fed (the interface's outputs 1-2 cabled to it, 2026-11-23):
tones played by tools/aux_play.py at -20 dBFS, what comes back recorded on inputs 1-2 (listen.py;
never the mics on 3-4). Each part a new song with a looper on T1 hearing AUX, stopped:
- A1: REC, a 1 kHz tone, REC: the take plays the tone on with the input quiet; REC, 1.5 kHz over a
  loop, REC: both play; BACK (TRACKS + NO): the 1.5 kHz layer gone, the take on.
- A2: a 443.2109 Hz tone with nothing armed, then KEEP + REC: the last bars kept play it.
- A9: `start` at -36 dB; REC arms and waits 2 s of quiet (the status says so); a 661.2345 Hz tone of
  1 s; REC: the take began with the sound, so it is shorter than the time since the press by
  the quiet (aplay's start-up adds quiet before the tone, so the tone's share is checked loosely).
- AUX through `aux`: a steady tone on each side (543.2109 Hz left, 387.6543 Hz right) for 4 s: no
  bad sample on either output (each fitted to its sine; a block read after the DMA had begun writing
  it again put the future's sample in the right channel, about 47 a second, 2026-11-24).
Ends stopped, quiet."""
import os, re, subprocess, sys, time
import numpy as np
from shuttle import u, new_song, finish, row, load, TOOLS, OUT

sys.path.insert(0, TOOLS)
import listen                               # noqa: E402

fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def bad_samples(m, fs, hz, w=2400):
    """samples of m off a fitted sine near hz by over 15 % of the peak, a run counted once"""
    t, out = np.arange(w), []
    for s in range(0, len(m) - w, w):
        seg, best = m[s:s + w], None
        for f in np.linspace(hz - 0.3, hz + 0.3, 13):
            a = np.c_[np.sin(2 * np.pi * f * t / fs), np.cos(2 * np.pi * f * t / fs), np.ones(w)]
            r = seg - a @ np.linalg.lstsq(a, seg, rcond=None)[0]
            if best is None or (r ** 2).sum() < (best ** 2).sum():
                best = r
        for k in np.where(np.abs(best) > 0.15 * np.abs(seg).max())[0]:
            if not out or s + k - out[-1] > 20:
                out.append(s + k)
    return out


def tone(hz, secs, delay=0.0, wait=True):
    cmd = [sys.executable, os.path.join(TOOLS, "aux_play.py"), "--tone", str(hz), "--seconds", str(secs),
           "--delay", str(delay)]
    return subprocess.run(cmd) if wait else subprocess.Popen(cmd)


def hear(secs, name):
    """(the 20 ms frames' levels in dBFS, the strongest frequency) of inputs 1-2 over secs s"""
    w = os.path.join(OUT, "looper_aux-%s.wav" % name)
    subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", str(secs),
                    "--wav", w], stdout=subprocess.DEVNULL, check=True)
    x, fs = listen.read_wav(w)
    m = x.mean(axis=1)
    hop = fs // 50
    lv = np.array([20 * np.log10(max(float(np.sqrt((m[i:i + hop] ** 2).mean())), 1e-9)) for i in range(0, len(m) - hop, hop)])
    f = np.abs(np.fft.rfft(m * np.hanning(len(m))))
    hear.band = lambda hz: 20 * np.log10(f[np.abs(np.fft.rfftfreq(len(m), 1.0 / fs) - hz) < 15].max() / f.max())
    return lv, float(np.fft.rfftfreq(len(m), 1.0 / fs)[f.argmax()])


def looper():
    new_song()
    u.focus(1); load("VOICE", "looper")


# A1: a free take of AUX
looper()
u.tap("REC"); time.sleep(0.2)
tone(1012.3457, 1.5)
u.tap("REC"); time.sleep(0.5)
said = row(14)
u.tap("REC"); time.sleep(0.3)               # (the dub it went on into, ended: it plays)
check("A1: REC, a tone, REC: the take kept, dubbing on; REC: it plays", "DUB" in said and "REC off" in row(14), said + " -> " + row(14))
lv, hz = hear(3, "a1")
check("A1: the take plays the tone, the input quiet", (lv > -40).mean() > 0.4 and abs(hz - 1012.3457) < 20,
      "%.0f %% of it sounding, at %.0f Hz" % (100 * (lv > -40).mean(), hz))
u.tap("REC"); time.sleep(0.2)
check("A1: REC overdubs", "DUBBING" in row(14) or "DUB" in row(14), row(14))
tone(1498.7654, 2.6)                             # (over a whole loop of 2.1 s)
u.tap("REC"); time.sleep(0.5)
lv, hz = hear(3, "a1-dub")
b = hear.band(1498.7654)
check("A1: the dub plays over the take", "REC off" in row(14) and b > -12 and hear.band(1012.3457) > -12,
      "1498.7654 Hz at %.0f dB, 1012.3457 Hz at %.0f dB of the strongest; %s" % (b, hear.band(1012.3457), row(14)))
u.down("TRACKS"); time.sleep(0.05); u.tap("NO"); time.sleep(0.05); u.up("TRACKS"); time.sleep(0.3)
said = row(14)
lv, hz = hear(3, "a1-back")
b = hear.band(1498.7654)
check("A1: BACK takes the dub off, the take plays on", "last layer back" in said and b < -30 and abs(hz - 1012.3457) < 20,
      "%s; 1498.7654 Hz at %.0f dB, the strongest %.0f Hz" % (said, b, hz))

# A2: the last bars, after the fact
looper()
tone(443.2109, 2.0)
time.sleep(0.3)
u.down("KEEP"); time.sleep(0.05); u.tap("REC"); time.sleep(0.05); u.up("KEEP"); time.sleep(0.6)
said = row(14)
lv, hz = hear(5, "a2")
check("A2: KEEP + REC kept the last bars", "PLAY" in said, said)
check("A2: they play the tone", (lv > -40).mean() > 0.2 and abs(hz - 443.2109) < 10,
      "%.0f %% sounding, at %.0f Hz" % (100 * (lv > -40).mean(), hz))

# A9: the take from the first sound
looper()
u.set("VOICE", "start", "-36 dB")
u.tap("REC"); t_arm = time.time(); time.sleep(2.0)
waited = row(14)
check("A9: armed, waiting through the quiet", "waits for -36 dB" in waited, waited)
tone(661.2345, 1.0)
began = row(14)
time.sleep(0.3)
since = time.time() - t_arm
u.tap("REC"); time.sleep(0.5)
said = row(14)
u.tap("REC"); time.sleep(0.3)               # (the dub, ended)
lv, hz = hear(4, "a9")
share = (lv > -40).mean()
m = re.search(r"([0-9.]+)s", said)
took = float(m.group(1)) if m else 99
check("A9: the sound began the take: shorter by the 2 s of quiet than the time since REC",
      "DUB" in said and took < since - 1.5, "%s -> %s; the take %.1f s, REC %.1f s before" % (began, said, took, since))
check("A9: the take plays the tone", share > 0.3 and abs(hz - 661.2345) < 15, "%.0f %% sounding, at %.0f Hz" % (100 * share, hz))

# AUX through plain `aux`: a steady tone on each side, not one bad sample (a driver change clicked
# every 0.13 s, 2026-11-24; and the right channel took the next block's sample, about 47 a second,
# till audio_input copied its block). Two tones, so a slip between the channels shows too.
HZ = (543.2109, 387.6543)
new_song()
u.focus(1); load("VOICE", "aux")
p = tone("%s,%s" % HZ, 6.0, wait=False)
time.sleep(0.7)
w = os.path.join(OUT, "looper_aux-thru.wav")
subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "4", "--wav", w],
               stdout=subprocess.DEVNULL, check=True)
p.wait()
x, fs = listen.read_wav(w)
bad = [bad_samples(x[:, c], fs, HZ[c]) for c in (0, 1)]
check("AUX through `aux`: no bad sample on either side in 4 s",
      np.abs(x[:, 0]).max() > 0.02 and np.abs(x[:, 1]).max() > 0.02
      and len(bad[0]) + len(bad[1]) == 0,
      "left %d, right %d (first %s), peaks %.3f %.3f" % (len(bad[0]), len(bad[1]), (bad[0] + bad[1])[:3],
                                                         np.abs(x[:, 0]).max(), np.abs(x[:, 1]).max()))

finish()
print(("PASS" if not fails else "FAIL") + ": looper_aux" + ("" if not fails else " " + ", ".join(fails)))
sys.exit(1 if fails else 0)
