#!/usr/bin/env python3
"""A General MIDI soundfont cut down to a backup GM.FNT: bank 0's 128 programs and the standard
kit (bank 128, preset 0), at most a couple of MB once packed. Made for Fluid R3 GM (Frank Wen,
MIT: /usr/share/sounds/sf2/FluidR3_GM.sf2 from Debian's fluid-soundfont-gm), whose licence
lets anyone ship a cut of it with its notice; works on any GM .sf2.

    shrinkfont.py FONT.sf2 OUT.sf2 [--rate 16000] [--drum-rate 22050] [--split 8]
                  [--attack 0.35] [--loop 0.2] [--drum-len 0.5]

Fluid R3 with the defaults: 521 samples, 2.85 M points, 2.17 MB as GM.FNT (TimGM6mb is 2.30).

What it keeps, and how it cuts:
- one velocity layer (the zones that play at velocity 100), and one channel (a stereo pair's
  left sample, made mono, its pan set to the middle: an instrument's own pan may be hard over);
- per instrument, key splits at least --split semitones apart; the kept zones' key ranges
  widened to meet halfway, so every key still plays;
- samples at --rate (the kit's at --drum-rate), resampled polyphase; a loop resampled as a
  period (FFT), its new length rounded and the sample rate set from it, so it stays in tune
  and its seam clean;
- a sample's own loop is kept when it starts by --attack and is --loop long at most. Otherwise
  (a loop too late or too long, or a sound with none that outlasts its budget: a cymbal, a
  timpani) a loop is found (find_loop): its lengths where the sound repeats itself (the peaks
  of its autocorrelation: whole periods, a vibrato's cycle), its end where the waveform before
  it best matches the waveform before its start; its level held across it (make_loop: a sound
  that falls would step back up at each wrap), its seam crossfaded (short where it repeats
  itself, a third of it and equal-power where it is noise);
- the fall that takes out is given back as the zone's envelope (zone_decay): a hold while the
  head plays, then tsf's one decay fitted to how the zone fell as it was (the sample's own fall
  with the zone's own envelope over it; tsf falls 80 dB in its decay time), scaled by key;
- a sample with no loop that has gone quiet by its budget is cut there, with a 30 ms fade.
tools/fontcheck.py measures a cut against the whole font, as tsf plays them.
Then level it (levelfont.py) and pack it (packfont.py), or makefont.py does both."""
import argparse
import fractions
import os
import sys

import numpy as np
from scipy import signal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sf2  # noqa: E402

KIT_BANK = 128
# GM programs whose sound dies away by itself (struck, plucked): only theirs get a decay for a
# loop made early. A sustained sound (organ, winds, strings, pads) holds; its level moving before
# the loop is a swell or vibrato, not a decay (the alto sax faded in 2 s without this).
DYING = set(range(0, 16)) | set(range(24, 40)) | {45, 46, 47, 55} | set(range(104, 109)) | set(range(112, 119))


def resample(x, ratio):
    f = fractions.Fraction(ratio).limit_denominator(1000)
    return signal.resample_poly(x.astype(np.float64), f.numerator, f.denominator)


def env_db(x, rate, w=0.01):
    """the level (dB) of x in windows of w seconds"""
    n = max(int(w * rate), 1)
    m = len(x) // n
    if m == 0:
        return np.zeros(0)
    return 10 * np.log10(np.maximum((x[:m * n].astype(np.float64).reshape(m, n) ** 2).mean(1), 1e-12))


def find_loop(x, rate, a_min, b_max, lmin, lmax):
    """(a, b, score) of the best loop in x[a_min:b_max], lmin..lmax points long. The lengths tried
    are where the sound repeats itself (the peaks of its autocorrelation: whole periods, and a
    vibrato's cycle with them); for each, the end b is where the 10 ms before b best match the
    10 ms before a = b - length, so the wrap goes on as the sound would. score 1: seamless."""
    seg = x[a_min:b_max].astype(np.float64)
    n = len(seg)
    lmax = min(lmax, n - int(0.03 * rate))
    if lmax < lmin or lmin < 16:
        return None
    nf = 1 << int(np.ceil(np.log2(2 * n)))
    f = np.fft.rfft(seg, nf)
    r = np.fft.irfft(f * np.conj(f), nf)[:n]
    c = np.concatenate([[0.0], np.cumsum(seg * seg)])
    lags = np.arange(lmin, lmax + 1)
    rn = r[lags] / np.sqrt(np.maximum(c[n - lags] * (c[n] - c[lags]), 1e-12))
    peaks = [i for i in range(1, len(rn) - 1) if rn[i] >= rn[i - 1] and rn[i] >= rn[i + 1]]
    peaks = sorted(peaks, key=lambda i: -rn[i])[:6] or [int(np.argmax(rn))]
    w = max(int(0.01 * rate), 16)
    best = None
    for i in peaks:
        for L in range(lags[i] - 1, lags[i] + 2):
            lo, hi = max(a_min + L + w, b_max - int(0.12 * rate)), b_max
            if hi <= lo:
                continue
            t = np.arange(lo - w, hi)                       # products at t, t - L
            p = np.concatenate([[0.0], np.cumsum(x[t] * x[t - L])])
            e1 = np.concatenate([[0.0], np.cumsum(x[t] ** 2)])
            e0 = np.concatenate([[0.0], np.cumsum(x[t - L] ** 2)])
            num = p[w:] - p[:-w]
            den = np.sqrt(np.maximum((e1[w:] - e1[:-w]) * (e0[w:] - e0[:-w]), 1e-12))
            sc = num / den                                  # [k]: the window ending at lo + k
            k = int(np.argmax(sc))
            score = float(sc[k]) + 0.02 * L / lmax          # a little for a longer loop: less repetition
            if best is None or score > best[2]:
                best = (lo + k - L, lo + k, score)
    return best


def make_loop(x, rate, a, b, score):
    """x[:b], the loop a..b made seamless: its level held (its fall from a to b undone by a
    gain that grows over it, so it doesn't step up at each wrap: the decay is the envelope's), and
    its end crossfaded into the points before a: short and linear for a sound that repeats itself,
    a third of the loop and equal-power for a noisy one"""
    y = x[:b].astype(np.float64).copy()
    e = env_db(y[a:b], rate)
    if len(e) >= 4:
        fall = -float(np.polyfit(np.arange(len(e)), e, 1)[0]) * len(e)   # dB over the loop
        y[a:b] *= 10 ** (fall * np.arange(b - a) / (b - a) / 20)
    if score >= 0.9:
        fade = min(int(0.015 * rate), (b - a) // 4, a)
        wa = np.linspace(0, 1, fade, endpoint=False)
        wb = 1 - wa
    else:
        fade = min((b - a) // 3, a)
        u = np.linspace(0, 1, fade, endpoint=False)
        wa, wb = np.sqrt(u), np.sqrt(1 - u)
    if fade:
        lead = y[a - fade:a]                                    # the head before a, its level as at a
        y[b - fade:b] = y[b - fade:b] * wb + lead * wa
    return y


def tsf_env_db(t, hold_tc, decay_tc, sus_db):
    """the level (dB) of tsf's volume envelope t seconds in (modules/gm/tsf.h): a hold, then a
    fall of 80 dB in the decay's time down to the sustain level (sus_db under the top)"""
    hold = 0.0 if hold_tc <= -11950 else 2 ** (hold_tc / 1200.0)
    if decay_tc <= -11950:
        return np.where(t < hold, 0.0, -sus_db)
    rate = 80.0 / 2 ** (decay_tc / 1200.0)
    return -np.minimum(np.maximum(t - hold, 0) * rate, sus_db if sus_db > 0 else 0.0)


def zone_decay(fall, hold, hold_tc, decay_tc, sus_db, span=2.0):
    """the rate (dB/s) of tsf's one decay, from `hold` seconds on, nearest (least squares, over
    span s) to how the zone fell as it was: the sample's own fall (fall, held at its last value
    where it ran out: its loop held it, or it ended, -100) and the zone's own envelope over it. 0: it doesn't fall."""
    t = hold + np.arange(int(span * 100)) * 0.01
    f = np.concatenate([fall, np.full(max(0, len(t) - len(fall)), fall[-1])])[:len(t)]
    want = f + tsf_env_db(t, hold_tc, decay_tc, sus_db) - tsf_env_db(np.array([hold]), hold_tc, decay_tc, sus_db)[0]
    ok = want > -60                                 # down to where it is gone
    if ok.sum() < 5:
        ok[:5] = True
    u = t[ok] - hold
    return max(0.0, -float((u @ want[ok]) / max(u @ u, 1e-9)))


def cut_sample(s, looped, dies, rate_to, attack, loop_s, budget_s):
    """(points, loop start, loop end, sample rate, fall, hold s, loops) of sample s cut and
    resampled. A sample that fits its budget is kept as it is (cut to it if it has gone quiet
    there). Otherwise a loop is found (find_loop) after the attack and before the budget's end,
    its level held (make_loop), ending by --attack (a kit sound: by its budget). fall is the level
    the sample had from the loop's start on (dB from there, 10 ms a point, None if nothing is
    taken out): zone_decay gives it back as the zone's envelope, a hold while the head plays,
    then a fall."""
    x = s.data.astype(np.float64)
    rate = s.rate
    r = rate_to / rate if rate > rate_to else 1.0
    own = looped and s.le > s.ls and s.le <= len(x)
    budget, lmax = int(budget_s * rate), int(loop_s * rate)
    if own and s.ls <= attack * rate and s.le - s.ls <= lmax:
        ls, le, decay, hold = s.ls, s.le, None, 0.0             # its own loop fits: the maker's

    else:
        end = s.le if own else len(x)                          # the sound there is to cut from
        peak = int(np.argmax(np.abs(x[:max(1, min(end, budget))])))
        e = env_db(x, rate)
        quiet = not own and (len(x) <= budget or len(e) <= budget // max(int(0.01 * rate), 1)
                             or e[budget // max(int(0.01 * rate), 1)] < e.max() - 40)
        b_max = min(end, budget if budget_s < attack + loop_s else int(attack * rate) + lmax // 4)
        a_min = max(min(peak + int(0.03 * rate), b_max - lmax - int(0.01 * rate)), int(0.02 * rate))
        found = None if quiet else find_loop(x, rate, a_min, b_max, max(int(0.05 * rate), lmax // 3), lmax)
        if found is None and own:                              # no loop to find: the last lmax before b_max
            found = (max(b_max - lmax, int(0.02 * rate)), b_max, 0.0)
        if found is None:                                      # a one-shot, cut where it has gone quiet
            n = min(len(x), budget)
            y = x[:n].copy()
            f = min(n, int(0.03 * rate))
            if n < len(x) and f:
                y[n - f:] *= np.linspace(1, 0, f)
            y = resample(y, r) if r < 1 else y
            return y, 0, max(len(y) - 1, 0), int(round(rate * r)), None, 0.0, False
        a, b, score = found
        # the sound's own level from a on, 10 ms a point (dB from a's): what the loop's held level
        # takes out of the sample, given back by the zone's envelope (the zones, with their own)
        decay = env_db(x[a:min(end, a + int(2.5 * rate))], rate) if dies or not own else None
        if decay is not None and len(decay):
            decay = decay - decay[0]
            if not own and a + int(2.5 * rate) > end:   # no loop of its own: gone where it ends
                decay = np.concatenate([decay, [-100.0]])
        elif decay is not None:
            decay = None
        hold = a / rate
        x = make_loop(x, rate, a, b, score)
        ls, le = a, b
    period = x[ls:le]
    m = max(int(round(len(period) * r)), 8)
    head = resample(x[:le], r)[:int(round(ls * r))] if r < 1 else x[:ls]
    lp = signal.resample(period, m) if r < 1 else period
    y = np.concatenate([head, lp, lp[:8]])  # a few points past the end, for interpolation
    return y, len(head), len(head) + m, int(round(rate * m / len(period))), decay, hold, True


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("font")
    ap.add_argument("out")
    ap.add_argument("--rate", type=int, default=16000)
    ap.add_argument("--drum-rate", type=int, default=22050)
    ap.add_argument("--split", type=int, default=8, help="semitones at least between key splits")
    ap.add_argument("--attack", type=float, default=0.35, help="seconds before a loop at most")
    ap.add_argument("--loop", type=float, default=0.2, help="seconds a loop at most")
    ap.add_argument("--drum-len", type=float, default=0.5)
    ap.add_argument("--vel", type=int, default=100, help="the velocity layer kept")
    a = ap.parse_args()

    info, presets, insts, samples = sf2.read(a.font)
    presets = [p for p in presets if p.bank == 0 or (p.bank == KIT_BANK and p.preset == 0)]
    used, kit, dying = [], set(), set()
    for p in presets:
        for z in p.zones:
            i = z.get(sf2.GEN_INSTRUMENT)
            if i is not None:
                if i not in used:
                    used.append(i)
                if p.bank == KIT_BANK:
                    kit.add(i)
                if p.bank == KIT_BANK or p.preset in DYING:
                    dying.add(i)
    imap = {old: new for new, old in enumerate(used)}
    for p in presets:
        for z in p.zones:
            i = z.get(sf2.GEN_INSTRUMENT)
            if i is not None:
                z.set(sf2.GEN_INSTRUMENT, imap[i])
        p.zones = [z for z in p.zones if z.get(sf2.GEN_INSTRUMENT) is not None or z is p.zones[0]]

    smode = {}                              # sample: looped in some zone
    new_insts = []
    for old in used:
        inst = insts[old]
        glob = [z for z in inst.zones[:1] if z.get(sf2.GEN_SAMPLEID) is None]
        gmode = glob[0].get(sf2.GEN_MODES, 0) if glob else 0
        zones = [z for z in inst.zones if z.get(sf2.GEN_SAMPLEID) is not None]
        # one velocity layer
        def has_vel(z):
            lo, hi = sf2.lo_hi(z.get(sf2.GEN_VELRANGE, 0x7F00))
            return lo <= a.vel <= hi
        if any(has_vel(z) for z in zones):
            zones = [z for z in zones if has_vel(z)]
        for z in zones:
            z.drop(sf2.GEN_VELRANGE)
        # one channel: a right sample goes when its key range has another
        def keys(z):
            return sf2.lo_hi(z.get(sf2.GEN_KEYRANGE, 0x7F00))
        rights = [z for z in zones if samples[z.get(sf2.GEN_SAMPLEID)].type & 2]
        others = [z for z in zones if z not in rights]
        zones = others + [z for z in rights if not any(keys(o) == keys(z) for o in others)]
        for z in zones:
            if samples[z.get(sf2.GEN_SAMPLEID)].type & 6:
                z.set(sf2.GEN_PAN, 0)           # in the middle: set, as an instrument's own may pan it
            for op in (0, 1, 2, 3, 4, 12, 45, 50):  # offsets: the samples are cut anew
                z.drop(op)
        # key splits at least --split apart (not the kit: each key is its own sound)
        if old not in kit and len(zones) > 1:
            groups = {}
            for z in zones:
                groups.setdefault(keys(z), []).append(z)
            ranges = sorted(groups)
            kept = [ranges[0]]
            for k in ranges[1:]:
                if (k[0] + k[1]) / 2 - (kept[-1][0] + kept[-1][1]) / 2 >= a.split:
                    kept.append(k)
            lo_all, hi_all = min(k[0] for k in ranges), max(k[1] for k in ranges)
            zones = []
            for j, k in enumerate(kept):
                lo = lo_all if j == 0 else int((kept[j - 1][0] + kept[j - 1][1] + k[0] + k[1]) / 4) + 1
                hi = hi_all if j == len(kept) - 1 else int((k[0] + k[1] + kept[j + 1][0] + kept[j + 1][1]) / 4)
                for z in groups[k]:
                    z.set(sf2.GEN_KEYRANGE, lo | hi << 8)
                    zones.append(z)
        for z in zones:
            s = z.get(sf2.GEN_SAMPLEID)
            smode[s] = smode.get(s, False) or bool(z.get(sf2.GEN_MODES, gmode) & 1)
        inst.zones = glob + zones
        new_insts.append(inst)

    order = sorted(smode)
    smap = {old: new for new, old in enumerate(order)}
    drum_samples = {z.get(sf2.GEN_SAMPLEID) for i in kit for z in insts[i].zones if z.get(sf2.GEN_SAMPLEID) is not None}
    dying_samples = {z.get(sf2.GEN_SAMPLEID) for i in dying for z in insts[i].zones if z.get(sf2.GEN_SAMPLEID) is not None}
    new_samples, decays, new_loops = [], {}, set()
    for old in order:
        s = samples[old]
        drum = old in drum_samples
        y, ls, le, rate, d, hold, loops = cut_sample(s, smode[old], old in dying_samples, a.drum_rate if drum else a.rate,
                                              a.attack, a.loop, a.drum_len if drum else a.attack + a.loop)
        decays[old] = (d, hold)
        if loops and not smode[old]:
            new_loops.add(old)                  # a one-shot too long for its budget, looped now
        y = np.clip(np.round(y), -32768, 32767).astype("<i2")
        new_samples.append(sf2.Sample(s.name, y, ls, le, rate, s.pitch, s.corr, 0, 1))
    # A loop made in a sound that falls holds level there: the zone falls instead, from when the
    # loop begins (a hold while the head plays, which falls by itself; zone_decay).
    for k, inst in enumerate(new_insts):
        glob = inst.zones[0] if inst.zones and inst.zones[0].get(sf2.GEN_SAMPLEID) is None else None
        for z in inst.zones:
            s = z.get(sf2.GEN_SAMPLEID)
            if s is None:
                continue
            fall, hold = decays.get(s, (None, 0.0))
            def gen(op, dflt):
                v = z.get(op, glob.get(op, dflt) if glob else dflt)
                return v - 65536 if v >= 32768 else v
            if fall is not None:
                d = zone_decay(fall, hold, gen(35, -12000), gen(36, -12000), gen(37, 0) / 10.0)
                if d > 1.0:
                    # Measured at the sample's root; a key above it plays the sample faster (by
                    # the zone's scale tuning, cents a key), its head and its fall with it: hold
                    # and decay scale by key (tsf: + keynumTo* x (60 - key)), so they are given
                    # as at key 60. By half the tuning: against the whole font at keys 48, 60,
                    # 72 (its own samples nearer each key), full scaling was 3.49 dB off on
                    # average, none 3.51, half 3.23. An unpitched root (255) or no tuning: none.
                    root, st = gen(58, -1), gen(56, 100)
                    root = root if 0 <= root <= 127 else samples[s].pitch
                    st = st // 2 if 0 < st <= 1200 and 0 <= root <= 127 else 0
                    at60 = st * (root - 60)
                    z.set(35, int(round(1200 * np.log2(max(hold, 0.001)))) + at60)
                    z.set(36, int(round(1200 * np.log2(80.0 / d))) + at60)
                    z.set(37, 1000)
                    if st:
                        z.set(39, st), z.set(40, st)
                    else:
                        z.drop(39), z.drop(40)
            if s in new_loops:
                z.set(sf2.GEN_MODES, 1)
            z.set(sf2.GEN_SAMPLEID, smap[s])
    name = next((d for c, d in info if c == b"INAM"), b"font").split(b"\0")[0]
    info = [(c, d) for c, d in info if c not in (b"INAM", b"ICMT", b"ISFT")]
    info.append((b"INAM", name + b" (cut for the ELZ_1)\0"))
    info.append((b"ICMT", b"Cut by tools/shrinkfont.py (elz_1): bank 0 and the standard kit, one layer, mono.\0"))
    sf2.write(a.out, info, presets, new_insts, new_samples)
    pts = sum(len(s.data) for s in new_samples)
    print("%s: %d presets, %d instruments, %d samples, %.2f M points (%.1f MB)"
          % (a.out, len(presets), len(new_insts), len(new_samples), pts / 1e6, os.path.getsize(a.out) / 1e6))


if __name__ == "__main__":
    main()
