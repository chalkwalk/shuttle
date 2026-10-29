#!/usr/bin/env python3
"""Listen to the unit: record its line out through an audio interface (or read a WAV) and
report, per channel, the level, the dominant frequency, and pulses (for SYNC OUT).

    listen.py --use 1,2 [--device hw:CARD=U192k,DEV=0] [--channels 4] [--seconds 5] [--wav OUT.wav]
    listen.py --file IN.wav

On this machine the Behringer UMC404HD (ALSA name U192k: named, as card numbers move;
4 inputs, S32_LE, 44.1-192 kHz). Inputs
1-2 are normally another synth and **3-4 are microphones**. The device can only be opened
with all its channels, so the recording is streamed into memory and every channel not
named in --use is dropped there, before anything is analysed or written: microphone audio
is never kept. Only record when the unit is wired in and its owner has said which inputs.
"""
import argparse
import os
import subprocess
import sys
import wave

import numpy as np


def read_wav(path):
    with wave.open(path, "rb") as w:
        return read_wave(w)


def read_wave(w):
    n, ch, width, rate = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
    raw = w.readframes(n)
    dtype = {2: np.int16, 4: np.int32}[width]
    x = np.frombuffer(raw, dtype=dtype).reshape(-1, ch).astype(np.float64)
    return x / float(2 ** (8 * width - 1)), rate


def dominant(x, rate):
    """Frequency of the largest FFT peak (Hann window, parabolic interpolation), in Hz."""
    if len(x) < 1024:
        return 0.0
    win = np.hanning(len(x))
    spec = np.abs(np.fft.rfft((x - x.mean()) * win))
    k = int(np.argmax(spec[1:])) + 1
    if 1 <= k < len(spec) - 1:
        a, b, c = np.log(spec[k - 1:k + 2] + 1e-12)
        k = k + 0.5 * (a - c) / (a - 2 * b + c)
    return k * rate / len(x)


def pulses(x, rate):
    """Rising edges through half the peak; returns (count, median interval in ms)."""
    peak = np.max(np.abs(x))
    if peak < 0.01:
        return 0, 0.0
    hi = np.abs(x) > peak / 2
    edges = np.flatnonzero(hi[1:] & ~hi[:-1])
    # one edge per pulse: ignore edges within 5 ms of the last
    kept = []
    for e in edges:
        if not kept or e - kept[-1] > rate * 0.005:
            kept.append(e)
    if len(kept) < 2:
        return len(kept), 0.0
    return len(kept), float(np.median(np.diff(kept))) * 1000.0 / rate


def db(v):
    return 20 * np.log10(max(v, 1e-12))


def report(x, rate):
    print("%d frames at %d Hz, %.2f s" % (len(x), rate, len(x) / rate))
    for c in range(x.shape[1]):
        s = x[:, c]
        rms, peak = float(np.sqrt(np.mean(s ** 2))), float(np.max(np.abs(s)))
        line = "ch %d: rms %6.1f dBFS  peak %6.1f dBFS" % (c + 1, db(rms), db(peak))
        if peak > 0.001:
            line += "  f %8.1f Hz" % dominant(s, rate)
            n, ms = pulses(s, rate)
            crest = peak / rms if rms else 0
            if n >= 2 and crest > 3:        # pulse-like: high crest factor
                line += "  pulses %d every %.1f ms (%.1f BPM at 2 per beat)" % (n, ms, 30000.0 / ms)
        else:
            line += "  silent"
        print(line)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--file")
    ap.add_argument("--device", default=os.environ.get("LISTEN_DEVICE", "hw:CARD=U192k,DEV=0"))   # (film.py: shared)
    ap.add_argument("--channels", type=int, default=4)
    ap.add_argument("--rate", type=int, default=48000)
    ap.add_argument("--seconds", type=int, default=5)
    ap.add_argument("--use", help="the input channels to keep, e.g. 1,2 (required to record)")
    ap.add_argument("--wav", help="write the kept channels here")
    a = ap.parse_args(argv)
    if a.file:
        x, rate = read_wav(a.file)
    else:
        if not a.use:
            raise SystemExit("--use is required: name the inputs the unit is wired to (never the microphones)")
        keep = [int(c) - 1 for c in a.use.split(",")]
        if any(c < 0 or c >= a.channels for c in keep):
            raise SystemExit("--use: channels are 1..%d" % a.channels)
        p = subprocess.Popen(["arecord", "-q", "-t", "wav", "-D", a.device, "-f", "S32_LE",
                              "-r", str(a.rate), "-c", str(a.channels), "-d", str(a.seconds), "-"],
                             stdout=subprocess.PIPE)
        with wave.open(p.stdout, "rb") as w:
            w._nframes = a.seconds * a.rate     # a pipe has no length in its header
            x, rate = read_wave(w)
        p.wait()
        x = x[:, keep]                      # the other channels are dropped here, in memory
        if a.wav:
            with wave.open(a.wav, "wb") as w:
                w.setnchannels(len(keep))
                w.setsampwidth(4)
                w.setframerate(rate)
                w.writeframes((np.clip(x, -1, 1 - 2 ** -31) * 2 ** 31).astype("<i4").tobytes())
        print("kept inputs %s of %d" % (a.use, a.channels))
    report(x, rate)


if __name__ == "__main__":
    main(sys.argv[1:])
