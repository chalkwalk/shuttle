# SPDX-License-Identifier: MIT
"""SYNC IN on the unit (2026-11-24). Pulses come in on AUX IN's tip, as Sonicware's manual says (a
volca's mono cable): the codec's left ADC, Shuttle's left (a loopback from the headphone jack's
tip proved which; audio_hw.h swaps the DMA's words, whose even one is the right). The audio interface's outputs 1-2 are cabled to AUX IN: output 1 (the
black plug) to the tip, output 2 (red) to the ring.

  S1  the set's `clock` SYNC, pulses (2 a beat, the default `in ppq`) at 97.3 BPM on output 1
      only: the transport starts and the tempo reads 97.3.
  S2  no pulses for 2 s: it stops.
  S3  the same pulses on output 2 only (the ring): nothing starts.
  S4  `aux` on T1 with the clock on SYNC: pulses on the tip and a 543.2109 Hz tone on the ring.
      The line outs (inputs 1-2) carry the tone on both sides (AUX is mono from the ring, as
      stock) and no pulse.

Pulses are 129 frames long (a stock pulse) at -12 dBFS, positive. The `clock` setting is put back
as it was. `clk out` is never touched: SYNC OUT is the headphones (HANDOFF 4).
Uses a new song; ends stopped.
"""
import os, subprocess, sys, time, wave
import numpy as np
from shuttle import u, new_song, finish, load, playing, TOOLS, OUT
import listen

BPM, PPQ, FS, HZ = 97.3, 2, 48000, 543.2109
fails = []


def check(what, ok, got):
    print(("ok  " if ok else "FAIL") + " " + what + ": " + str(got), flush=True)
    if not ok:
        fails.append(what)


def play(side, secs, tone_side=None):
    """a stereo WAV played into AUX IN in the background: pulses on one side (0 output 1, the tip;
    1 output 2, the ring), and a -20 dBFS tone on the other if asked"""
    x = np.zeros((int(secs * FS), 2), np.int32)
    step = 60.0 / BPM / PPQ * FS
    t = 0.0
    while int(t) + 129 < len(x):
        x[int(t):int(t) + 129, side] = int(0.25 * 2**31)
        t += step
    if tone_side is not None:
        x[:, tone_side] = (0.1 * 2**31 * np.sin(2 * np.pi * HZ * np.arange(len(x)) / FS)).astype(np.int32)
    path = os.path.join(OUT, "sync_in-%d%s.wav" % (side, "" if tone_side is None else "t"))
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(4); w.setframerate(FS); w.writeframes(x.tobytes())
    return subprocess.Popen([sys.executable, os.path.join(TOOLS, "aux_play.py"), path])


def clock(want):
    u.set("SET", "clock", want)
    u.out_of_set()


os.makedirs(OUT, exist_ok=True)
new_song()
was = "int"                                 # a new song's clock
clock("SYNC")
try:
    p = play(0, 7.0)
    time.sleep(5.0)
    s = u.state()
    check("S1 pulses on output 1 (the tip): the transport runs", s["running"], s)
    check("S1 the tempo reads %.1f" % BPM, abs(s["bpm"] - BPM) < 0.6, s["bpm"])
    p.wait(); time.sleep(3.0)
    s = u.state()
    check("S2 no pulses for 2 s: stopped", not s["running"], s)
    p = play(1, 6.0)
    time.sleep(4.5)
    s = u.state()
    check("S3 pulses on output 2 (the ring): nothing starts", not s["running"], s)
    p.wait(); time.sleep(2.5)

    u.focus(1); load("VOICE", "aux")
    p = play(0, 8.0, tone_side=1)
    time.sleep(3.0)
    w = os.path.join(OUT, "sync_in-mono.wav")
    subprocess.run([sys.executable, os.path.join(TOOLS, "listen.py"), "--use", "1,2", "--seconds", "4",
                    "--wav", w], stdout=subprocess.DEVNULL, check=True)
    p.wait()
    x, fs = listen.read_wav(w)
    lev, rest = [], []
    for c in (0, 1):
        m = x[:, c] - x[:, c].mean()
        n = np.arange(len(m))
        a = np.c_[np.sin(2 * np.pi * HZ * n / fs), np.cos(2 * np.pi * HZ * n / fs)]
        k = np.linalg.lstsq(a, m, rcond=None)[0]
        lev.append(float(np.hypot(*k))), rest.append(float(np.abs(m - a @ k).max()))
    check("S4 SYNC IN: AUX's ring on both sides", min(lev) > 0.01 and abs(lev[0] - lev[1]) < 0.3 * max(lev),
          "L %.3f R %.3f" % tuple(lev))
    check("S4 SYNC IN: no pulse in the audio", max(rest) < 0.02, "rest %.3f %.3f" % tuple(rest))
    playing(False)
finally:
    clock(was)
finish()
print(("FAIL: " + "; ".join(fails)) if fails else "PASS: sync_in", flush=True)
sys.exit(1 if fails else 0)
