// mallet's engine (modules/mallet/mallet_engine.h) against plaits' ModalEngine it was laid out
// from: the same notes and settings, both started at the same structure (plaits' smoothing
// settled first), the strike (aux) the same sample by sample.
//   A. (At 300 ms a bend and a turn of damping, while the modes ring.) With the clamped modes kept as plaits has them (keep_clamped): the same sound. Sample by
//      sample the two part slowly: at high damping a mode's Q is in the millions, and the two
//      forms of the same filter round its frequency apart by hundredths of a cent (0.04 Hz at
//      1 kHz), so the phases drift. So: the first 20 ms (before any drift) and the level in each
//      50 ms window over a second.
//   B. As built (the clamped modes left out) against A: what differs is only above 18 kHz (the
//      clamped modes ring near 20.7 kHz), over the first 200 ms, in the DFT.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plaits/dsp/engine/modal_engine.h"
#include "mallet_engine.h"

static char ram[4096];
static float da[9600], db[9600];

// the share of x's power below 18 kHz, against r's below 18 kHz (Hann window, 100 Hz bins)
static double below18(const float *x, const float *r, int n)
{
    double px = 0, pr = 0;
    for (int f = 100; f < 18000; f += 100) {
        double xr = 0, xi = 0, rr = 0, ri = 0;
        const double c = cos(2 * M_PI * f / 48000.0), s = sin(2 * M_PI * f / 48000.0);
        double cr = 1, ci = 0;              // the phasor, stepped (no cos per sample)
        for (int i = 0; i < n; i++) {
            const double w = 0.5 - 0.5 * cos(2 * M_PI * i / n);
            xr += w * x[i] * cr, xi += w * x[i] * ci, rr += w * r[i] * cr, ri += w * r[i] * ci;
            const double t = cr * c - ci * s;
            ci = cr * s + ci * c, cr = t;
        }
        px += xr * xr + xi * xi, pr += rr * rr + ri * ri;
    }
    return 10 * log10(px / (pr + 1e-30) + 1e-30);
}

int main()
{
    const float notes[] = { 36, 57, 84, 108 }, structs[] = { 0, 0.3f, 0.5f, 0.8f, 1 }, knobs[] = { 0.2f, 0.8f };
    double worst_start = -200, worst_level = 0, worst_hf = -200;
    int cases = 0;
    for (float note : notes)
        for (float st : structs)
            for (float tb : knobs)
                for (float mo : knobs) {
                    stmlib::BufferAllocator al(ram, sizeof ram);
                    static plaits::ModalEngine ref;
                    static mallet::Engine got, as_built;
                    new (&ref) plaits::ModalEngine();
                    new (&got) mallet::Engine();
                    new (&as_built) mallet::Engine();
                    ref.Init(&al), ref.Reset(), got.Init(0), got.Reset(), as_built.Init(0), as_built.Reset();
                    got.keep_clamped = true;
                    plaits::EngineParameters p;
                    p.note = note, p.harmonics = st, p.timbre = tb, p.morph = mo, p.accent = 0.8f, p.aux_unused = false;
                    float a[24], b[24], c[24], xa[24], xb[24], xc[24];
                    bool env;
                    p.trigger = plaits::TRIGGER_LOW;
                    for (int k = 0; k < 3000; k++)          // plaits' structure to the knob's
                        ref.Render(p, a, xa, 24, &env);
                    double e2 = 0, s2 = 0, wa = 0, wb = 0;
                    for (int k = 0; k < 2000; k++) {        // 1 s in 24-frame renders
                        p.trigger = k == 0 ? plaits::TRIGGER_RISING_EDGE | plaits::TRIGGER_HIGH : plaits::TRIGGER_HIGH;
                        // 300 ms in: a bend and a turn of damping (the modes go on ringing, retuned).
                        // Not at 108, where nearly every mode is at the clamp in A: a clamped mode
                        // doesn't move with a bend, mallet's low-pass after the modes does
                        if (k == 600 && note <= 84)
                            p.note += 0.5f, p.morph *= 0.9f;
                        ref.Render(p, a, xa, 24, &env);
                        got.Render(p, b, xb, 24, &env);
                        as_built.Render(p, c, xc, 24, &env);
                        for (int i = 0; i < 24; i++) {
                            if (!isfinite(b[i]) || !isfinite(c[i]) || fabs(xa[i] - xb[i]) > 1e-6 * (1 + fabs(xa[i]))
                                    || xc[i] != xb[i]) {
                                printf("FAIL: mallet: note %.0f structure %.1f: sample %d: %g / %g, aux %g / %g\n",
                                       note, st, k * 24 + i, b[i], a[i], xb[i], xa[i]);
                                return 1;
                            }
                            if (k < 40)                     // the first 20 ms
                                e2 += (a[i] - b[i]) * (a[i] - b[i]), s2 += a[i] * a[i];
                            if (k < 400)                    // the first 200 ms, for B
                                da[k * 24 + i] = c[i] - b[i], db[k * 24 + i] = b[i];
                            wa += a[i] * a[i], wb += b[i] * b[i];
                        }
                        if ((k + 1) % 100 == 0) {           // a 50 ms window
                            // (above -80 dB: poly.h's voices sleep under it, mallet's batches of modes at -120)
                            const double d = wa / 2400 > 1e-8 ? fabs(10 * log10(wb / wa)) : 0;
                            worst_level = fmax(worst_level, d);
                            if (d > 0.2) {
                                printf("FAIL: mallet A: note %.0f structure %.1f timbre %.1f morph %.1f: window %d %.2f dB off\n",
                                       note, st, tb, mo, k / 100, d);
                                return 1;
                            }
                            wa = wb = 0;
                        }
                    }
                    const double start = 10 * log10(e2 / s2 + 1e-30), hf = below18(da, db, 9600);
                    worst_start = fmax(worst_start, start), worst_hf = fmax(worst_hf, hf), cases++;
                    if (start > -40 || hf > -60) {
                        printf("FAIL: mallet: note %.0f structure %.1f timbre %.1f morph %.1f: A first 20 ms %.1f dB apart; "
                               "B %.1f dB below 18 kHz\n", note, st, tb, mo, start, hf);
                        return 1;
                    }
                }
    // C. The bow (2026-11-10): held, a note swells in over its attack and sustains near a strike's
    // loudness; let go, it rings out; bow 0 is the plain strike to the bit.
    double bow_rise = -200, bow_lo = 200, bow_hi = -200, bow_tail = -200;
    for (float note : { 48.0f, 72.0f })
        for (float mo : { 0.2f, 0.4f, 0.6f, 0.8f }) {
            static mallet::Engine e, plain, bare;
            new (&e) mallet::Engine(), new (&plain) mallet::Engine(), new (&bare) mallet::Engine();
            e.Init(0), e.Reset(), plain.Init(0), plain.Reset(), bare.Init(0), bare.Reset();
            e.set_bow(1.0f, 0.5f), plain.set_bow(0, 0.5f);
            plaits::EngineParameters p;
            p.note = note, p.harmonics = 0.9f, p.timbre = 0.3f, p.morph = mo, p.accent = 0.8f, p.aux_unused = true;
            float a[24], b[24], c[24], x[24];
            bool env;
            double strike = 0, early = 0, held = 0, tail = 0, rel = 0, free0 = 0, free1 = 0;
            for (int k = 0; k < 2000 * 4; k++) {    // 4 s: held 3 s, then 1 s let go
                p.trigger = k == 0 ? plaits::TRIGGER_RISING_EDGE | plaits::TRIGGER_HIGH
                          : k < 6000 ? plaits::TRIGGER_HIGH : plaits::TRIGGER_LOW;
                e.Render(p, a, x, 24, &env), plain.Render(p, b, x, 24, &env), bare.Render(p, c, x, 24, &env);
                for (int i = 0; i < 24; i++) {
                    if (memcmp(&b[i], &c[i], 4)) {
                        printf("FAIL: mallet C: bow 0 differs from the plain strike at block %d\n", k);
                        return 1;
                    }
                    if (k < 200)                    // the strike's first 100 ms
                        strike += b[i] * b[i];
                    if (k < 100)                    // the bowed note's first 50 ms (the attack's start)
                        early += a[i] * a[i];
                    if (k >= 4000 && k < 6000)      // held, 2-3 s
                        held += a[i] * a[i];
                    if (k >= 6000 && k < 6400)      // the first 0.2 s after let go
                        rel += a[i] * a[i];
                    if (k >= 7600)                  // let go 0.8 s since
                        tail += a[i] * a[i];
                    if (k < 400)                    // the strike's free ring: the same spans, from the strike
                        free0 += b[i] * b[i];
                    if (k >= 1600 && k < 2000)
                        free1 += b[i] * b[i];
                }
            }
            strike /= 200 * 24, early /= 100 * 24, held /= 2000 * 24, tail /= 400 * 24;
            const double hold_db = 10 * log10(held / strike + 1e-30), tail_db = 10 * log10(tail / held + 1e-30);
            const double rise_db = 10 * log10(early / held + 1e-30);
            // A long ring fades slowly even struck; let go, the bowed note must fade about as fast as that.
            const double fall_db = 10 * log10(tail / (rel + 1e-30) + 1e-30), free_db = 10 * log10(free1 / (free0 + 1e-30) + 1e-30);
            printf("  bow: note %.0f morph %.1f: held %.1f dB from a strike, start %.1f dB under the hold, let go %.1f dB "
                   "(falls %.1f dB in 0.8 s, struck %.1f)\n", note, mo, hold_db, rise_db, tail_db, fall_db, free_db);
            if (hold_db < -9 || hold_db > 4.5 || (mo < 0.5f ? tail_db > -30 : fall_db > free_db + 1.5) || rise_db > -6) {
                printf("FAIL: mallet C: note %.0f morph %.1f: held %.1f dB from a strike, the start %.1f dB under "
                       "the hold, let go %.1f dB under\n", note, mo, hold_db, rise_db, tail_db);
                return 1;
            }
            bow_lo = fmin(bow_lo, hold_db), bow_hi = fmax(bow_hi, hold_db), bow_rise = fmax(bow_rise, rise_db);
            bow_tail = fmax(bow_tail, tail_db);
        }
    printf("PASS: mallet: as plaits' ModalEngine in %d cases (4 notes, 5 structures, timbre, morph): the first 20 ms "
           "%.0f dB apart, each 50 ms within %.2f dB; leaving the clamped modes out %.0f dB below 18 kHz; "
           "bowed: held %.1f..%.1f dB from a strike, swells from %.0f dB under, let go %.0f dB under in 0.8 s; "
           "bow 0 the strike to the bit\n",
           cases, worst_start, worst_level, worst_hf, bow_lo, bow_hi, bow_rise, bow_tail);
    return 0;
}
