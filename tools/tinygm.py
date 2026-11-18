#!/usr/bin/env python3
"""A small General MIDI soundfont of our own (MIT, like the rest of our code): every sample is
computed here, nothing recorded. It's the backup GM.FNT for whoever hasn't a font of their own
(TimGM6mb, GPL, 2.3 MB): under 100 KB packed, 128 programs each with its own voice, and a kit.

    tinygm.py OUT.sf2          then makefont.py OUT.sf2 GM.FNT (levelled, packed)

Why it is small and still holds a note well: a recording looped short repeats audibly (a cut of
Fluid R3 to 2 MB lost 10 of 11 pairs to the whole font, gm-backup-2: its 0.2 s loops wobbled 5 times
a second), but a waveform made of steady partials repeats exactly, so a loop of a few cycles holds
forever with no seam. So:
- each wave is a sum of partials, looped over n cycles in L points (n and L chosen so the pitch is
  within a cent); a partial needn't be a harmonic, only a multiple of 1/n of the fundamental, so a
  bell's or a marimba's partials loop as cleanly as a saw's;
- each wave is made at two or three roots, its partials stopping short of the top at each, so no
  key aliases much (one sample stretched over five octaves would);
- a sound whose colour changes (a piano bright then mellow, a tine's ping) is two such loops
  layered, each with its own envelope: the change costs no samples;
- a pluck or a hammer has a short head (tens of ms) before its loop, in which its upper partials
  die away and a click of noise passes, joining the loop exactly;
- the kit: a kick, toms and a snare from falling sines with their heads; hats and cymbals a noise
  burst over a steady cluster of inharmonic partials (a cluster loops cleanly; noise wouldn't).
Rates: 22050 for the waves, the kit's low drums at 11025."""
import math
import struct
import sys

import numpy as np

NAME = b"elz_1 tiny GM"
SR = 22050
rng = np.random.default_rng(7)               # the same bytes every time


def hz(key):
    return 440.0 * 2 ** ((key - 69) / 12)


# ---------------------------------------------------------------- samples

class Sample:
    def __init__(self, name, pts, loop, root, corr, rate=SR):
        self.name, self.pts, self.loop, self.root, self.corr, self.rate = name, pts, loop, root, corr, rate


SAMPLES = []


def add_sample(name, x, loop, root, corr=0, rate=SR):
    peak = float(np.max(np.abs(x))) or 1.0
    pts = np.round(x / peak * 29000).astype(np.int16)
    SAMPLES.append(Sample(name, pts, loop, root, corr, rate))
    return len(SAMPLES) - 1


def loop_size(f, den=1, lo=None):
    """(L, n, f') : n cycles of f in L points, n a multiple of den, f' = n*SR/L within a cent"""
    lo = lo or max(160, int(math.ceil(SR / f * den)))
    best = None
    for L in range(lo, lo + 700):
        n = max(den, int(round(L * f / SR / den)) * den)
        e = abs(1200 * math.log2(n * SR / L / f))
        if best is None or e < best[0] - 1e-9:
            best = (e, L, n)
        if e < 0.3:
            break
    _, L, n = best
    return L, n, n * SR / L


def partials_sum(t, f, parts, fmax):
    """sum of a*sin(2 pi r f t + ph) over (r, a, ph) with r*f under fmax"""
    y = np.zeros_like(t)
    for r, a, ph in parts:
        if r * f < fmax and a:
            y += a * np.sin(2 * np.pi * r * f * t + ph)
    return y


def wave(name, spec, roots, den=1, head=None):
    """A looped wave at each root: [(sample index, root key)]. spec(f) -> [(ratio, amp, phase)];
    head: (seconds, extra(f) -> [(ratio, amp, phase, decay s)], noise amp, noise decay s, noise lowpass hz)"""
    out = []
    if head and roots == ROOTS:                 # a head costs: two roots, splits at 66
        roots = HEADR
    for root in roots:
        f = hz(root)
        L, n, fs = loop_size(f, den)
        fmax = min(0.42 * SR, 9500.0)
        parts = spec(f)
        if head:
            hs, extra, na, nd, nlp = head
            H = int(math.ceil(hs * SR / L)) * L
            t = np.arange(H + L) / SR
            y = partials_sum(t, fs, parts, fmax)
            w = np.clip(1 - np.arange(H + L) / H, 0, 1) ** 2        # 0 from the loop on: it joins exactly
            x = np.zeros_like(y)                                     # the head's own part
            for r, a, ph, d in extra(f):
                if r * fs < fmax:
                    x += a * np.exp(-t / d) * w * np.sin(2 * np.pi * r * fs * t + ph)
            if na:
                nz = rng.standard_normal(H + L)
                if nlp:
                    k = max(1, int(SR / nlp / 2))
                    nz = np.convolve(nz, np.ones(k) / k, "same") * math.sqrt(k)
                x += na * nz * np.exp(-t / nd) * w
            # The sample is scaled by its peak, so a head far above the loop leaves the note
            # quiet (gm-tiny-1: "a huge transient that eats all the headroom", the finger bass
            # and the nylon guitar). The head is held to HEAD_PEAK times the loop's peak.
            body = float(np.max(np.abs(y[H:]))) or 1.0
            if np.max(np.abs(y + x)) > HEAD_PEAK * body:     # the head's scale found by halving
                lo, hi = 0.0, 1.0
                for _ in range(20):
                    g = (lo + hi) / 2
                    lo, hi = (g, hi) if np.max(np.abs(y + g * x)) <= HEAD_PEAK * body else (lo, g)
                x *= lo
            y = y + x
            loop = (H, H + L)
        else:
            t = np.arange(L) / SR
            y = partials_sum(t, fs, parts, fmax)
            loop = (0, L)
        corr = int(round(1200 * math.log2(f / fs)))
        out.append((add_sample(b"%s %d" % (name, root), y, loop, root, corr), root))
    return out


def harm(fn, n=60):
    return lambda f: [(k, fn(k, f), 0.0) for k in range(1, n + 1)]


def formant(fr, bw):
    return lambda x: sum(math.exp(-((x - c) / b) ** 2) for c, b in zip(fr, bw))


def tilt(f, k, hi=3000.0):                    # a gentle fall above hi hz
    return 1.0 / (1.0 + (k * f / hi) ** 2)


HEAD_PEAK = 2.0                               # a head's peak at most this over its loop's (6 dB; tiny-1 had 11-15)
ROOTS = [42, 66, 90]                          # three zones: splits at 54 and 78
BASSR = [30, 54]
HIGHR = [66, 90]
HEADR = [54, 78]

saw = harm(lambda k, f: 1.0 / k)
square = harm(lambda k, f: (1.0 / k) if k % 2 else 0.0)
tri = harm(lambda k, f: ((-1) ** ((k - 1) // 2) / k ** 2) if k % 2 else 0.0, 15)
pulse = harm(lambda k, f: abs(math.sin(math.pi * k / 4)) / k)
sine = lambda f: [(1, 1.0, 0.0)]


def drawbar(bars):                            # Hammond feet 16, 5 1/3, 8, 4, 2 2/3, 2, 1 3/5, 1 1/3, 1
    rs = [0.5, 1.5, 1, 2, 3, 4, 5, 6, 8]
    return lambda f: [(r * 2, 10 ** ((b - 8) * 3 / 20) if b else 0, 0.0) for r, b in zip(rs, bars)]


W = {}
W["sine"] = wave(b"sine", sine, ROOTS)
W["tri"] = wave(b"tri", tri, ROOTS)
W["saw"] = wave(b"saw", saw, ROOTS)
W["square"] = wave(b"square", square, ROOTS)
W["pulse"] = wave(b"pulse", pulse, ROOTS)
W["warm"] = wave(b"warm", harm(lambda k, f: tilt(f, k, 900) / k ** 1.15, 40), ROOTS)   # (tiny-1 buzzed)
# piano: a hammer's spectrum (the 7th thin), a head with bright partials and a knock
piano_sp = harm(lambda k, f: tilt(f, k, 1800) / k ** 0.9 * (0.25 if k % 7 == 0 else 1), 40)
W["piano"] = wave(b"piano", piano_sp, ROOTS, head=(0.06, lambda f: [(k, 0.5 / k ** 0.6, 0.0, 0.03) for k in range(2, 30)],
                                                0.35, 0.008, 4000))
W["piano mellow"] = wave(b"pmel", harm(lambda k, f: tilt(f, k, 700) / k ** 1.5, 12), ROOTS)
# tine: a sine body and a ping at 7 and 14 (as an FM tine); bell partials need den 4
W["tine"] = wave(b"tine", lambda f: [(1, 1.0, 0.0), (2, 0.15, 0.0), (3, 0.05, 0.0)], ROOTS,
                 head=(0.04, lambda f: [(7, 0.3, 0.0, 0.02), (14, 0.15, 0.0, 0.01)], 0.05, 0.004, 3000))
W["bell"] = wave(b"bell", lambda f: [(1, 1.0, 0), (2, 0.6, 0), (2.75, 0.5, 0), (4.25, 0.35, 0), (5.5, 0.25, 0), (8.5, 0.15, 0)],
                 HIGHR, den=4)
W["mallet"] = wave(b"mallet", lambda f: [(1, 1.0, 0), (4, 0.35, 0), (10, 0.1, 0)], HIGHR,
                   head=(0.02, lambda f: [(9.75, 0.3, 0, 0.004)], 0.15, 0.002, 6000), den=4)
W["vibes"] = wave(b"vibes", lambda f: [(1, 1.0, 0), (4, 0.25, 0)], HIGHR,
                  head=(0.02, lambda f: [(10, 0.2, 0, 0.005)], 0.1, 0.002, 6000))
W["organ"] = wave(b"organ", drawbar([8, 8, 8, 0, 0, 0, 0, 0, 0]), ROOTS)
W["organ full"] = wave(b"organ2", drawbar([8, 0, 8, 8, 6, 8, 0, 4, 6]), ROOTS)
W["organ pipe"] = wave(b"pipeorg", drawbar([7, 0, 8, 6, 0, 5, 0, 0, 3]), ROOTS)
W["reed organ"] = wave(b"reedorg", harm(lambda k, f: tilt(f, k, 2500) / k ** 0.7 * (1 if k % 2 else 0.5)), ROOTS)
# plucked strings: the upper partials die fast in the head (as a string's do), a pick's click
pluck_head = lambda bright, ds: (0.05, lambda f: [(k, bright / k ** 0.5, 0.0, ds / k) for k in range(2, 40)], 0.25, 0.004, 5000)
W["nylon"] = wave(b"nylon", harm(lambda k, f: tilt(f, k, 900) / k ** 1.3, 20), ROOTS, head=pluck_head(0.6, 0.12))
W["steel"] = wave(b"steel", harm(lambda k, f: tilt(f, k, 1800) / k ** 1.0 * (0.4 if k % 5 == 0 else 1), 30), ROOTS,
                  head=pluck_head(0.8, 0.2))
W["eguitar"] = wave(b"egtr", harm(lambda k, f: tilt(f, k, 1500) / k ** 1.1, 30), ROOTS, head=pluck_head(0.5, 0.1))
W["dist"] = wave(b"dist", harm(lambda k, f: tilt(f, k, 2500) / k ** 0.6 * (1 if k % 2 else 0.6)), ROOTS)
W["bass"] = wave(b"bass", harm(lambda k, f: tilt(f, k, 600) / k ** 1.4, 16), BASSR, head=pluck_head(0.5, 0.08))
W["bass pick"] = wave(b"bpick", harm(lambda k, f: tilt(f, k, 1200) / k ** 1.1, 24), BASSR, head=pluck_head(0.9, 0.12))
W["slap"] = wave(b"slap", harm(lambda k, f: tilt(f, k, 900) / k ** 1.2, 20), BASSR,
                 head=(0.05, lambda f: [(k, 0.6 / k ** 0.3, 0.0, 0.02) for k in range(2, 40)], 0.5, 0.004, 7000))
W["synbass"] = wave(b"sbass", saw, BASSR)
W["sqbass"] = wave(b"sqbass", square, BASSR)
# bowed and blown: formants over the harmonics
W["strings"] = wave(b"strings", harm(lambda k, f: (formant([450, 1100, 2600], [300, 500, 900])(k * f) + 0.3) / k ** 1.1
                                     * tilt(f, k, 2500), 40), ROOTS)    # (tiny-1 buzzed: k^-0.8, 60 partials)
W["brass"] = wave(b"brass", harm(lambda k, f: (formant([1100, 2200], [700, 900])(k * f) + 0.4) / k ** 0.35), ROOTS)
W["reed"] = wave(b"reed", harm(lambda k, f: tilt(f, k, 2500) / k * (1 if k % 2 else 0.12)), ROOTS)
W["oboe"] = wave(b"oboe", harm(lambda k, f: (formant([1300, 3000], [500, 800])(k * f) + 0.08) / k ** 0.3), ROOTS)
W["sax"] = wave(b"sax", harm(lambda k, f: (formant([600, 1500, 2600], [400, 600, 800])(k * f) + 0.2) / k ** 0.7), ROOTS)
W["flute"] = wave(b"flute", lambda f: [(1, 1.0, 0), (2, 0.25, 0), (3, 0.08, 0), (4, 0.03, 0)], HIGHR)
W["aah"] = wave(b"aah", harm(lambda k, f: (formant([750, 1150, 2700], [130, 160, 250])(k * f) + 0.02) / k ** 0.3), ROOTS)
W["ooh"] = wave(b"ooh", harm(lambda k, f: (formant([320, 850, 2300], [100, 150, 250])(k * f) + 0.01) / k ** 0.3), ROOTS)
W["harmonica"] = wave(b"hca", harm(lambda k, f: (formant([1000, 2400], [500, 700])(k * f) + 0.1) / k ** 0.5 * (1 if k % 2 else 0.4)), ROOTS)
W["harpsi"] = wave(b"hpsi", harm(lambda k, f: 1.0 / k ** 0.5 * (0.2 if k % 4 == 0 else 1), 50), ROOTS,
                   head=(0.04, lambda f: [(k, 0.4, 0.0, 0.01) for k in range(3, 50)], 0.2, 0.003, 8000))
W["sitar"] = wave(b"sitar", harm(lambda k, f: (formant([1500, 3200], [500, 700])(k * f) + 0.15) / k ** 0.4, 40), ROOTS,
                  head=pluck_head(0.7, 0.15))
W["metal"] = wave(b"metal", lambda f: [(1, 1.0, 0), (1.5, 0.6, 0), (2.25, 0.5, 0), (3.75, 0.4, 0), (5.5, 0.3, 0)], ROOTS, den=4)

# the noise: one loop, 0.27 s, for breath, wind, the sea and the hats' and cymbals' bursts
NOISE = add_sample(b"noise", rng.standard_normal(6000), (0, 6000), 60)


def drum(name, dur, f0, f1, fall, decay, noise=0.0, ndecay=0.01, extra=(), rate=SR, root=60):
    t = np.arange(int(dur * rate)) / rate
    ph = 2 * np.pi * np.cumsum(f1 + (f0 - f1) * np.exp(-t / fall)) / rate
    y = np.sin(ph) * np.exp(-t / decay)
    for r, a, d in extra:
        y += a * np.sin(ph * r) * np.exp(-t / d)
    if noise:
        y += noise * rng.standard_normal(len(t)) * np.exp(-t / ndecay)
    y *= np.minimum(1, (len(t) - np.arange(len(t))) / (0.01 * rate))    # no click at its end
    return add_sample(name, y, None, root, 0, rate)


KICK = drum(b"kick", 0.35, 160, 48, 0.03, 0.12, 0.5, 0.004, extra=[(2, 0.35, 0.05), (3, 0.15, 0.03)], rate=11025, root=36)
TOM = drum(b"tom", 0.35, 160, 110, 0.06, 0.18, 0.2, 0.004, extra=[(1.5, 0.3, 0.05)], rate=11025, root=48)
SNARE = drum(b"snare", 0.22, 260, 180, 0.02, 0.06, 1.0, 0.06, extra=[(1.6, 0.4, 0.03)], root=60)


def cluster(name, freqs, dur_head, noise, nd, L=2205):
    """a steady inharmonic cluster (each partial a whole number of times in L: it loops cleanly)
    after a burst of noise in its head"""
    H = int(math.ceil(dur_head * SR / L)) * L
    t = np.arange(H + L) / SR
    y = np.zeros(H + L)
    for f in freqs:
        fr = round(f * L / SR) * SR / L
        y += np.sin(2 * np.pi * fr * t + rng.uniform(0, 2 * np.pi)) / math.sqrt(len(freqs))
    w = np.clip(1 - np.arange(H + L) / H, 0, 1) ** 2
    y += noise * rng.standard_normal(H + L) * np.exp(-t / nd) * w
    return add_sample(name, y, (H, H + L), 60)


CYMBAL = cluster(b"cymbal", rng.uniform(2500, 10500, 48), 0.08, 3.0, 0.12)     # (tiny-1: weak)
HAT = cluster(b"hat", [3150, 4220, 5470, 6650, 7300, 8020, 8880], 0.05, 2.5, 0.02)
CLAP = add_sample(b"clap", np.concatenate([rng.standard_normal(int(0.012 * SR)) * a for a in (0.6, 0, 0.8, 0, 1.0)] +
                                          [rng.standard_normal(int(0.1 * SR)) * np.exp(-np.arange(int(0.1 * SR)) / (0.03 * SR))]),
                  None, 60)

# ---------------------------------------------------------------- the programs

def tc(sec):
    return int(round(1200 * math.log2(max(sec, 0.001))))


def ac(f):                                    # absolute cents (8.176 Hz = 0)
    return int(round(1200 * math.log2(f / 8.176)))


G = dict(modLfoToPitch=5, vibLfoToPitch=6, modEnvToPitch=7, fc=8, q=9, modLfoToFc=10, modEnvToFc=11, modLfoToVol=13,
         pan=17, delayModLfo=21, freqModLfo=22, delayVib=23, freqVib=24, mAttack=26, mHold=27, mDecay=28, mSustain=29,
         mRelease=30, delay=33, attack=34, hold=35, decay=36, sustain=37, release=38, keyToDecay=40, keyrange=43, atten=48,
         coarse=51, fine=52, sample=53, modes=54, excl=57, root=58)


def L(w, a=0.005, d=None, s=0.0, r=0.2, **kw):
    """a layer: wave w; volume envelope attack a, decay d (s, to its sustain s dB down, or None: held), release r"""
    g = {"attack": tc(a), "release": tc(r)}
    if d is not None:
        g["decay"], g["sustain"] = tc(d), int(min(1000, s * 10)) if s else 1000
    elif s:
        g["sustain"] = int(s * 10)
    for k, v in kw.items():
        if k == "fc":
            g["fc"] = ac(v)
        elif k == "vib":                     # (depth cents, rate hz, delay s)
            g["vibLfoToPitch"], g["freqVib"], g["delayVib"] = v[0], ac(v[1]), tc(v[2])
        elif k == "trem":                    # (depth dB, rate hz)
            g["modLfoToVol"], g["freqModLfo"] = int(v[0] * 10), ac(v[1])
        elif k == "fenv":                    # filter env (cents up, attack, decay, sustain 0-1)
            g["modEnvToFc"], g["mAttack"], g["mDecay"], g["mSustain"] = v[0], tc(v[1]), tc(v[2]), int((1 - v[3]) * 1000)
        elif k == "penv":                    # pitch env (cents, attack, decay)
            g["modEnvToPitch"], g["mAttack"], g["mDecay"], g["mSustain"] = v[0], tc(v[1]), tc(v[2]), 1000
        elif k == "db":
            g["atten"] = int(-v * 10) if v < 0 else 0
        else:
            g[k] = v
    return (w, g)


# Decays are seconds to tsf's 80 dB fall; keyToDecay shortens them up the keys (a string's way).
PIANO = lambda **k: [L("piano", 0.001, 1.2, r=0.25, keyToDecay=30, **k), L("piano mellow", 0.001, 7, r=0.3, keyToDecay=30, db=-3)]
PLUCK = lambda w, d=3.0, **k: [L(w, 0.001, d, r=0.15, keyToDecay=25, **k)]
HELD = lambda w, a=0.01, r=0.15, **k: [L(w, a, r=r, **k)]
DETUNE = lambda w, a=0.1, r=0.4, c=7, **k: [L(w, a, r=r, fine=c, pan=-150, **k), L(w, a, r=r, fine=-c, pan=150, **k)]
VIB = (12, 5.2, 0.35)

P = [
    # piano
    PIANO(), PIANO(fc=7000), PIANO(fine=4) + [L("piano", 0.001, 1.2, r=0.25, fine=-6, db=-4)],
    PIANO(fine=10) + [L("piano", 0.001, 1.0, r=0.25, fine=-14, db=-2)],
    [L("tine", 0.001, 4, r=0.9, keyToDecay=20)], [L("tine", 0.001, 3, r=0.8), L("sine", 0.001, 5, r=0.8, coarse=12, db=-14)],
    [L("harpsi", 0.001, 3, r=0.08, keyToDecay=20)], [L("harpsi", 0.001, 1.5, r=0.05, fc=3500)],
    # chromatic percussion
    [L("bell", 0.001, 3, r=0.6, db=-4)], [L("bell", 0.001, 1.8, r=0.3, coarse=12)],
    [L("bell", 0.001, 6, r=2, trem=(0, 5))], [L("vibes", 0.001, 4, r=0.8, trem=(4, 5.5))],
    [L("mallet", 0.001, 0.8, r=0.3)], [L("mallet", 0.001, 0.5, r=0.2, fc=5000, coarse=-12)],
    [L("bell", 0.002, 9, r=3, coarse=-12)], [L("metal", 0.001, 2.5, r=0.4, fc=6000)],
    # organ
    [L("organ", 0.004, r=0.04)], [L("organ full", 0.002, r=0.03, trem=(1.5, 6.5))], [L("organ full", 0.002, r=0.04, fc=6000)],
    [L("organ pipe", 0.08, r=0.4)] + [L("organ pipe", 0.08, r=0.4, coarse=12, db=-8)], [L("reed organ", 0.06, r=0.2)],
    [L("reed organ", 0.05, r=0.15, vib=(10, 6, 0.1), fine=8), L("reed organ", 0.05, r=0.15, fine=-8, db=-3)],
    [L("harmonica", 0.03, r=0.1, vib=(15, 5, 0.3))], [L("reed organ", 0.04, r=0.2, fc=4500, trem=(2, 5))],
    # guitar
    PLUCK("nylon", 3), PLUCK("steel", 4), PLUCK("eguitar", 5, fc=5000), PLUCK("eguitar", 5),
    PLUCK("eguitar", 0.6, fc=3000), [L("dist", 0.003, 4, s=-12, r=0.15, fc=4000)], [L("dist", 0.002, 4, s=-9, r=0.15)],
    [L("sine", 0.001, 2, r=0.5, coarse=12), L("sine", 0.001, 1, r=0.5, coarse=24, db=-8)],
    # bass
    PLUCK("bass", 3), PLUCK("bass", 3, fc=2500), PLUCK("bass pick", 3), [L("bass", 0.002, 4, s=-20, r=0.1, fc=1800)],
    PLUCK("slap", 2), PLUCK("slap", 1.5, fc=5000),
    [L("synbass", 0.002, 2, s=-10, r=0.08, fc=400, fenv=(3600, 0.001, 0.25, 0.1))],
    [L("sqbass", 0.002, 2, s=-10, r=0.08, fc=600, fenv=(3000, 0.001, 0.4, 0.2))],
    # strings
    [L("strings", 0.12, r=0.3, vib=VIB)], [L("strings", 0.15, r=0.3, vib=(9, 5, 0.3))],
    [L("strings", 0.25, r=0.4, vib=(15, 5, 0.4), fc=4000)], [L("strings", 0.15, r=0.3, vib=(8, 4.5, 0.4), fc=2500, coarse=-12)],
    [L("strings", 0.03, 0.12, s=-6, r=0.2, trem=(10, 12))], [L("strings", 0.001, 0.25, r=0.15, fc=4000)],
    [L("nylon", 0.001, 4, r=1.5, keyToDecay=20, fc=6000)], [L("sine", 0.001, 1.6, r=0.5, penv=(-200, 0.001, 0.08), coarse=-12),
                                                             L("tom", 0.001, 1.5, r=0.5, db=-6)],
    # ensemble
    DETUNE("strings", 0.15, vib=(10, 5.2, 0.3)), DETUNE("strings", 0.35, 0.6, c=5, fc=3000),
    DETUNE("saw", 0.12, 0.4, c=9, fc=4000), DETUNE("saw", 0.3, 0.6, c=6, fc=2500),
    [L("aah", 0.15, r=0.4, vib=(12, 5, 0.35))], [L("ooh", 0.12, r=0.3, vib=(10, 5, 0.3))],
    [L("ooh", 0.06, r=0.25, fc=3000)], [L("strings", 0.001, 2, r=0.5), L("saw", 0.001, 3, r=0.8, db=-6, fc=2000)],
    # brass
    # (tiny-1: "not very brassy": the filter now starts darker and opens further, over ~90 ms)
    [L("brass", 0.04, r=0.15, vib=(8, 5, 0.4), fc=900, fenv=(4200, 0.09, 0.5, 0.45))],
    [L("brass", 0.05, r=0.15, fc=700, fenv=(3600, 0.1, 0.5, 0.4), coarse=-12)],
    [L("brass", 0.03, r=0.12, fc=1200, fenv=(2400, 0.05, 0.3, 0.4))], [L("brass", 0.04, r=0.15, fc=650, fenv=(3200, 0.1, 0.5, 0.4))],
    DETUNE("brass", 0.04, 0.2, c=6, fc=900, fenv=(4200, 0.08, 0.45, 0.5)), DETUNE("saw", 0.03, 0.2, c=8, fc=900, fenv=(4000, 0.04, 0.4, 0.5)),
    DETUNE("saw", 0.08, 0.3, c=5, fc=700, fenv=(3000, 0.1, 0.6, 0.6)), [L("square", 0.02, r=0.15, fc=800, fenv=(4000, 0.03, 0.3, 0.4))],
    # reed
    [L("sax", 0.03, r=0.12, vib=VIB, coarse=12)], [L("sax", 0.03, r=0.12, vib=VIB)],
    [L("sax", 0.04, r=0.12, vib=VIB, fc=3500)], [L("sax", 0.04, r=0.12, vib=(10, 5, 0.4), coarse=-12, fc=2500)],
    [L("oboe", 0.03, r=0.1, vib=(10, 5.5, 0.3))], [L("oboe", 0.04, r=0.12, vib=(8, 5, 0.3), fc=2500)],
    [L("oboe", 0.04, r=0.12, coarse=-12, fc=2000)], [L("reed", 0.03, r=0.1, vib=(6, 5, 0.5))],
    # pipe (tiny-1: "the initial breathy transient is too strong": the breath 6-8 dB down)
    [L("flute", 0.02, r=0.1, vib=VIB, coarse=12), L("noise", 0.02, 0.15, r=0.05, fc=6000, db=-32)],
    [L("flute", 0.04, r=0.12, vib=VIB), L("noise", 0.03, 0.2, r=0.08, fc=4000, db=-32)],
    [L("flute", 0.06, r=0.15, fc=3000), L("noise", 0.04, r=0.1, fc=3000, db=-34)],
    [L("flute", 0.03, r=0.1, vib=(15, 5, 0.2), fc=4500)], [L("sine", 0.08, r=0.3, vib=(15, 5, 0.5)), L("noise", 0.05, r=0.2, fc=2500, db=-26)],
    [L("flute", 0.01, 0.6, s=-8, r=0.1, fc=3500), L("noise", 0.001, 0.1, r=0.05, fc=5000, db=-20)],
    [L("sine", 0.06, r=0.2, vib=(20, 6, 0.0)), L("noise", 0.04, r=0.2, fc=1800, db=-24)],
    [L("flute", 0.03, r=0.15, fc=2200, vib=(10, 4.5, 0.4))],
    # lead
    [L("square", 0.002, r=0.05, vib=(10, 5.5, 0.5))], [L("saw", 0.002, r=0.05, vib=(10, 5.5, 0.5))],
    [L("tri", 0.01, r=0.1, vib=(12, 5, 0.4))], [L("flute", 0.02, r=0.1, vib=(15, 5, 0.3)), L("noise", 0.01, r=0.05, fc=4000, db=-18)],
    [L("dist", 0.002, r=0.08, fc=5000)], [L("pulse", 0.002, r=0.08, fc=3000, fenv=(2400, 0.001, 0.3, 0.3))],
    [L("aah", 0.05, r=0.15, vib=(12, 5, 0.3)), L("saw", 0.05, r=0.15, fc=2500, db=-8)],
    [L("saw", 0.003, r=0.1, fc=3500), L("saw", 0.003, r=0.1, coarse=-12, db=-4, fc=2000)],
    # pad
    DETUNE("warm", 0.6, 1.2, c=6), DETUNE("saw", 0.5, 1.0, c=7, fc=2500), [L("aah", 0.6, r=1.2, vib=(8, 4.5, 0.3), fc=4000)],
    DETUNE("pulse", 0.8, 1.2, c=6, fc=1500, trem=(0, 1)), [L("bell", 0.4, r=1.5, coarse=-12, fc=3000), L("warm", 0.6, r=1.5, db=-6)],
    DETUNE("strings", 0.8, 1.5, c=5, fc=2000), [L("ooh", 0.7, r=1.5, fc=2000, trem=(3, 0.5))],
    [L("saw", 0.8, r=1.5, fc=600, fenv=(3000, 1.5, 3, 0.5))],
    # fx
    [L("tri", 0.01, 3, s=-10, r=0.8, penv=(-1200, 0.001, 0.15))], [L("warm", 0.3, r=1.5, fc=1500, trem=(6, 0.3))],
    [L("bell", 0.001, 4, r=1, fc=5000), L("strings", 0.5, r=1.5, db=-6)], [L("bell", 0.001, 6, r=2), L("bell", 0.001, 6, r=2, fine=12, db=-3)],
    [L("saw", 0.2, r=1.2, fc=5000, vib=(6, 3, 0.2)), L("bell", 0.001, 3, r=1, db=-6)],
    [L("ooh", 0.6, r=2, fc=2500), L("noise", 0.6, r=2, fc=800, db=-22)], [L("tine", 0.001, 4, r=1), L("tine", 0.1, r=1.5, coarse=12, fine=5, db=-8)],
    [L("square", 0.1, r=1.5, fc=1200, trem=(4, 2)), L("metal", 0.001, 2, r=0.5, db=-8)],
    # ethnic
    PLUCK("sitar", 5), PLUCK("steel", 2.5, coarse=12), [L("steel", 0.001, 1.5, r=0.2, coarse=12, fc=4000)],
    PLUCK("steel", 1.5, fc=3000), [L("harpsi", 0.001, 2.5, r=0.3, coarse=12, fc=5000)],
    [L("reed organ", 0.1, r=0.3, fc=2500, vib=(10, 5, 0.3))], [L("strings", 0.05, r=0.2, vib=(20, 6, 0.2), fc=3500)],
    [L("oboe", 0.02, r=0.1, vib=(15, 6, 0.2), fc=3000)],
    # percussive
    [L("metal", 0.001, 1.2, r=0.2, coarse=12)], [L("mallet", 0.001, 0.5, r=0.2, coarse=-12, fc=3000)],
    [L("metal", 0.001, 2.5, r=0.4)], [L("mallet", 0.001, 0.15, r=0.1, coarse=-12)],
    [L("tom", 0.001, 0.6, r=0.3, root=60, fine=0)], [L("tom", 0.001, 0.8, r=0.4, root=60)],
    [L("sine", 0.001, 0.6, r=0.3, penv=(-1200, 0.001, 0.3), coarse=-12)], [L("cymbal", 1.2, 0.4, r=0.2)],
    # sound effects
    [L("noise", 0.001, 0.08, r=0.05, fc=2500)], [L("noise", 0.03, 0.3, r=0.2, fc=3000)],
    [L("noise", 1.5, r=2, fc=1500, trem=(10, 0.15))], [L("square", 0.001, r=0.1, trem=(9, 18), coarse=24, db=-9)],
    [L("sine", 0.001, r=0.1, trem=(9, 9), coarse=24, db=-9)], [L("noise", 0.5, r=1.5, fc=600, fenv=(2400, 1.5, 2, 0.3))],
    [L("noise", 0.001, 2, r=1, fc=4000), L("kick", 0.001, 2, r=1, db=-4)], [L("noise", 0.001, 0.3, r=0.1, fc=7000)],
]
assert len(P) == 128, len(P)

# the kit: key -> (sample, root/pitch key, decay s, extra gens)
K = {}
for key in (35, 36):
    K[key] = ("kick", 36 + (key - 36) * 3, 0.5, {})
K[37] = ("snare", 84, 0.15, {})
K[38] = ("snare", 60, 0.5, {})
K[39] = ("clap", 60, 0.4, {})
K[40] = ("snare", 64, 0.45, {"fc": 7000})
for key, p in zip((41, 43, 45, 47, 48, 50), (40, 44, 48, 52, 56, 60)):
    K[key] = ("tom", p, 0.9, {})
K[42] = ("hat", 60, 0.12, {"excl": 1})
K[44] = ("hat", 60, 0.1, {"excl": 1, "fc": 8000})
K[46] = ("hat", 60, 0.9, {"excl": 1})
for key, p in ((49, 60), (57, 63)):
    K[key] = ("cymbal", p, 3.0, {})
K[51] = ("cymbal", 72, 2.0, {"fc": 6000})
K[59] = ("cymbal", 74, 2.2, {})
K[53] = ("bell", 72, 1.2, {})
K[52] = ("cymbal", 52, 2.5, {})
K[55] = ("cymbal", 70, 1.0, {})
K[54] = ("hat", 72, 0.35, {})
K[56] = ("metal", 82, 0.4, {})
K[58] = ("noise", 60, 0.6, {"fc": 4000, "trem": (20, 12)})
for key, p in ((60, 72), (61, 66), (62, 74), (63, 68), (64, 62)):
    K[key] = ("tom", p, 0.25, {})
for key, p in ((65, 76), (66, 70)):
    K[key] = ("metal", p, 0.6, {"fc": 5000})
for key, p in ((67, 96), (68, 91)):
    K[key] = ("bell", p, 0.5, {})
K[69] = ("noise", 60, 0.12, {"fc": 7000})
K[70] = ("noise", 60, 0.1, {"fc": 9000})
K[71] = ("sine", 102, 0.25, {"penv": (300, 0.001, 0.2)})
K[72] = ("sine", 102, 0.8, {"penv": (300, 0.001, 0.4)})
K[73] = ("noise", 60, 0.1, {"fc": 3000})
K[74] = ("noise", 60, 0.6, {"fc": 3000})
K[75] = ("mallet", 101, 0.12, {})
for key, p in ((76, 91), (77, 86)):
    K[key] = ("mallet", p, 0.15, {})
K[78] = ("sine", 79, 0.3, {"penv": (500, 0.05, 0.2)})
K[79] = ("sine", 74, 0.5, {"penv": (-500, 0.01, 0.3)})
K[80] = ("metal", 96, 0.3, {"excl": 2})
K[81] = ("metal", 96, 2.0, {"excl": 2})
DRUM = {"kick": KICK, "tom": TOM, "snare": SNARE, "hat": HAT, "cymbal": CYMBAL, "clap": CLAP, "noise": NOISE}


# ---------------------------------------------------------------- writing it

def zones_for(w, g):
    """(keyrange, gens, sample) zones of one layer"""
    if w in W:
        ws = W[w]
        out = []
        for i, (si, root) in enumerate(ws):
            lo = 0 if i == 0 else (ws[i - 1][1] + root) // 2 + 1
            hi = 127 if i == len(ws) - 1 else (root + ws[i + 1][1]) // 2
            out.append(((lo, hi), dict(g, modes=1), si))
        return out
    s = DRUM[w]
    gg = dict(g)
    if SAMPLES[s].loop:
        gg["modes"] = 1
    return [((0, 127), gg, s)]


def name20(b):
    return b[:19].ljust(20, b"\0")


def gen(op, v):
    if op == G["keyrange"]:
        return struct.pack("<HBB", op, v[0], v[1])
    return struct.pack("<Hh", op, int(v))


ORDER = [k for k in G if k not in ("keyrange", "sample")]


def zone_bytes(rng_, g, sample):
    b = gen(G["keyrange"], rng_)
    for k in ORDER:
        if k in g:
            b += gen(G[k], g[k])
    return b + gen(G["sample"], sample), 2 + len([k for k in ORDER if k in g])


def build():
    smpl, shdr = b"", b""
    for s in SAMPLES:
        start = len(smpl) // 2
        smpl += s.pts.astype("<i2").tobytes() + b"\0" * 92
        ls, le = (start + s.loop[0], start + s.loop[1]) if s.loop else (start, start + len(s.pts) - 1)
        shdr += name20(s.name) + struct.pack("<IIIIIBbHH", start, start + len(s.pts), ls, le, s.rate, s.root, s.corr, 0, 1)
    shdr += name20(b"EOS") + b"\0" * 26

    inst, ibag, igen = b"", b"", b""
    nbag = ngen = 0
    insts = {}                                  # one instrument per distinct layer: a global zone, then its zones

    def instrument(name, glob, zones):
        nonlocal inst, ibag, igen, nbag, ngen
        inst += name20(name) + struct.pack("<H", nbag)
        if glob:
            ibag += struct.pack("<HH", ngen, 0)
            for k in ORDER:
                if k in glob:
                    igen += gen(G[k], glob[k])
                    ngen += 1
            nbag += 1
        for rng_, g, smp in zones:
            b, n = zone_bytes(rng_, g, smp)
            ibag += struct.pack("<HH", ngen, 0)
            igen += b
            nbag += 1
            ngen += n
        return len(inst) // 22 - 1

    prog_insts = []
    for p, layers in enumerate(P):
        ids = []
        for w, g in layers:
            key = (w, tuple(sorted(g.items())))
            if key not in insts:
                zs = zones_for(w, g)
                glob = {k: v for k, v in zs[0][1].items() if k != "modes"}
                insts[key] = instrument(b"%s" % w.encode()[:12], glob,
                                        [(r, {"modes": z["modes"]} if "modes" in z else {}, smp) for r, z, smp in zs])
            ids.append(insts[key])
        prog_insts.append(ids)
    kz = []
    for key in range(35, 82):
        w, pitch, d, extra = K[key]
        g = {"attack": tc(0.001), "decay": tc(d), "sustain": 1000, "release": tc(min(d, 0.3)), "root": key - (pitch - 60)}
        for k, v in extra.items():
            if k == "fc":
                g["fc"] = ac(v)
            elif k == "trem":
                g["modLfoToVol"], g["freqModLfo"] = int(v[0] * 10), ac(v[1])
            elif k == "penv":
                g["modEnvToPitch"], g["mAttack"], g["mDecay"], g["mSustain"] = v[0], tc(v[1]), tc(v[2]), 1000
            else:
                g[k] = v
        if w in DRUM:
            s = DRUM[w]
            g["root"] = key - (pitch - SAMPLES[s].root)
            if SAMPLES[s].loop:
                g["modes"] = 1
        else:                                   # a wave: its zone nearest the pitch
            s, root = min(W[w], key=lambda z: abs(z[1] - pitch))
            g["root"], g["modes"] = key - (pitch - root), 1
        kz.append(((key, key), g, s))
    kit = instrument(b"kit", None, kz)
    inst += name20(b"EOI") + struct.pack("<H", nbag)
    ibag += struct.pack("<HH", ngen, 0)
    igen += b"\0" * 4

    phdr, pbag, pgen = b"", b"", b""
    for p in range(129):
        bank, prog = (128, 0) if p == 128 else (0, p)
        phdr += name20(b"kit" if p == 128 else b"program %d" % (p + 1)) + struct.pack("<HHHIII", prog, bank, len(pbag) // 4, 0, 0, 0)
        for i in ([kit] if p == 128 else prog_insts[p]):
            pbag += struct.pack("<HH", len(pgen) // 4, 0)
            pgen += gen(41, i)
    nb = len(pbag) // 4
    phdr += name20(b"EOP") + struct.pack("<HHHIII", 0, 0, nb, 0, 0, 0)
    pbag += struct.pack("<HH", len(pgen) // 4, 0)
    pgen += b"\0" * 4
    term_mod = b"\0" * 10

    def chunk(cid, data):
        return cid + struct.pack("<I", len(data)) + data + (b"\0" if len(data) & 1 else b"")

    info = chunk(b"LIST", b"INFO" + chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"isng", b"EMU8000\0") +
                 chunk(b"INAM", NAME + b"\0") + chunk(b"ICOP", b"MIT, the elz_1 project; made by tools/tinygm.py\0"))
    sdta = chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl))
    pdta = chunk(b"LIST", b"pdta" + chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", term_mod) +
                 chunk(b"pgen", pgen) + chunk(b"inst", inst) + chunk(b"ibag", ibag) + chunk(b"imod", term_mod) +
                 chunk(b"igen", igen) + chunk(b"shdr", shdr))
    return chunk(b"RIFF", b"sfbk" + info + sdta + pdta), len(smpl) // 2


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data, pts = build()
    open(sys.argv[1], "wb").write(data)
    print("%s: %d bytes, %d samples, %d points, 128 programs and a kit" % (sys.argv[1], len(data), len(SAMPLES), pts))
