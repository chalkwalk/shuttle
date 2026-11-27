/* Host test of the effect modules chorus, drive and tape, each through its descriptor as 
 * Shuttle calls it (blocks of 64): dry at mix 0, levels kept, stable at the extremes (feedback,
 * resonance), and what each is for: the ensemble's stereo, the filter's slopes, the
 * crusher's steps and held samples, tape's pitch drift, roll-off and hiss.
 * Built with each module renamed (-Dmodule_desc=chorus_desc ...), as modules_test.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"

extern const struct mod_desc chorus_desc, drive_desc, tape_desc, grains_desc, filter_desc;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: fx: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N               (MOD_RATE * 2)

static float L[N], R[N], inl[N];
static _Alignas(8) unsigned char mem[1 << 21];
static struct mod_time T = { 1, 0, 500, 240, 4, 4 };     /* a quarter: 12000 frames */
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, &T };

static void *fresh(const struct mod_desc *d)
{
    CHECK(d->state_size <= sizeof mem, "%s: state %u", d->name, d->state_size);
    memset(mem, 0, sizeof mem);
    CHECK(d->create(mem, &host), "%s: create", d->name);
    return mem;
}

static void set(const struct mod_desc *d, const char *name, float v)
{
    unsigned i;
    for (i = 0; i < d->nparams && strcmp(d->params[i].name, name); i++)
        ;
    CHECK(i < d->nparams, "%s has no %s", d->name, name);
    d->set_param(mem, i, v);
}

static void sine(float hz, float amp)
{
    unsigned i;
    for (i = 0; i < N; i++)
        L[i] = R[i] = inl[i] = amp * sinf(6.2831853f * hz * i / MOD_RATE);
}

static void noise(float amp)
{
    unsigned i;
    uint32_t x = 1;
    for (i = 0; i < N; i++) {
        x = x * 1664525u + 1013904223u;
        L[i] = R[i] = inl[i] = amp * ((float)(x >> 8) / 8388608.0f - 1.0f);
    }
}

static void run(const struct mod_desc *d)
{
    unsigned i;
    for (i = 0; i < N; i += MOD_BLOCK)
        d->process(mem, L + i, R + i, MOD_BLOCK);
    for (i = 0; i < N; i++)
        CHECK(isfinite(L[i]) && isfinite(R[i]) && fabsf(L[i]) < 4 && fabsf(R[i]) < 4,
              "%s: sample %u: %g %g", d->name, i, L[i], R[i]);
}

/* rms of x over the second half, dB */
static float db(const float *x)
{
    double a = 0;
    unsigned i;
    for (i = N / 2; i < N; i++)
        a += (double)x[i] * x[i];
    return 10.0f * log10f((float)(a / (N / 2)) + 1e-20f);
}

/* the level at hz in L over the second half (Goertzel, Hann), dB */
static float at(float hz)
{
    double w = 2 * cos(2 * M_PI * hz / MOD_RATE), s0, s1 = 0, s2 = 0;
    unsigned i, n = N / 2;
    for (i = 0; i < n; i++) {
        s0 = L[N / 2 + i] * (0.5 - 0.5 * cos(2 * M_PI * i / n)) + w * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 10 * log10f((float)(s1 * s1 + s2 * s2 - w * s1 * s2) + 1e-20f);
}

static int dry(void)
{
    unsigned i;
    for (i = 0; i < N; i++)
        if (L[i] != inl[i] || R[i] != inl[i])
            return 0;
    return 1;
}

int main(void)
{
    const struct mod_desc *d;
    float in, x, y;
    unsigned i, m, flips;

    d = &chorus_desc;                       /* chorus */
    for (m = 0; m < 3; m++) {
        fresh(d), set(d, "mode", (float)m), set(d, "mix", 0);
        sine(440, 0.5f), run(d);
        CHECK(dry(), "chorus mode %u: mix 0 isn't dry", m);
        fresh(d), set(d, "mode", (float)m), set(d, "mix", 100), set(d, "depth", 100);
        sine(440, 0.5f), in = db(inl), run(d);
        CHECK(fabsf(db(L) - in) < 6 && fabsf(db(R) - in) < 6, "chorus mode %u: level %.1f %.1f dB, in %.1f",
              m, db(L), db(R), in);
    }
    for (i = 0, x = 0; i < N; i++)          /* the ensemble's sides differ */
        x += fabsf(L[i] - R[i]);
    fresh(d), set(d, "mode", 1), sine(440, 0.5f), run(d);
    for (i = 0, x = 0; i < N; i++)
        x += fabsf(L[i] - R[i]);
    CHECK(x / N > 0.01f, "ensemble: no stereo (%g)", x / N);
    for (y = -95; y <= 95; y += 190) {       /* the flanger at full feedback stays bounded */
        fresh(d), set(d, "mode", 2), set(d, "feedback", y), set(d, "depth", 100), set(d, "rate", 8);
        noise(0.9f), run(d);
    }
    CHECK(!strcmp(d->label(0, 1), "ensmbl"), "chorus labels");

    d = &drive_desc;                        /* drive */
    fresh(d), set(d, "mix", 0), sine(440, 0.5f), run(d);
    CHECK(dry(), "drive: mix 0 isn't dry");
    fresh(d), set(d, "drive", 0), sine(440, 0.5f), run(d);
    CHECK(fabsf(db(L) - db(inl)) < 0.01f, "drive 0 dB, open: not clean (%.3f dB)", db(L) - db(inl));
    for (y = 6; y <= 36; y += 30) {
        fresh(d), set(d, "drive", y), sine(440, 0.5f), run(d);
        for (i = 0, x = 0; i < N; i++)
            x = fmaxf(x, fabsf(L[i]));
        CHECK(x > 0.4f && x < 0.75f, "drive %g dB: peak %.2f for 0.5 in", y, x);
    }
    fresh(d), set(d, "drive", 0), set(d, "cutoff", 500);
    sine(5000, 0.5f), in = db(inl), run(d);
    CHECK(db(L) < in - 20, "low-pass 500 Hz: 5 kHz down only %.1f dB", in - db(L));
    sine(100, 0.5f), run(d);
    CHECK(fabsf(db(L) - in) < 1.5f, "low-pass 500 Hz: 100 Hz changed %.1f dB", db(L) - in);
    set(d, "type", 2);
    sine(100, 0.5f), run(d);
    CHECK(db(L) < in - 20, "high-pass 500 Hz: 100 Hz down only %.1f dB", in - db(L));
    fresh(d), set(d, "drive", 0), set(d, "cutoff", 2000), set(d, "reso", 100);
    noise(0.9f), run(d);                    /* full resonance: bounded */
    fresh(d), set(d, "drive", 0), set(d, "bits", 3);
    sine(440, 0.5f), run(d);
    for (i = 0; i < N; i++)
        CHECK(fabsf(L[i] * 4 - roundf(L[i] * 4)) < 1e-4f, "3 bits: %g not a step of 0.25", L[i]);
    fresh(d), set(d, "drive", 0), set(d, "rate", 4);
    sine(440, 0.5f), run(d);
    for (i = 0; i + 4 <= N; i += 4)
        CHECK(L[i] == L[i + 1] && L[i] == L[i + 3], "rate /4: not held at %u: %g %g %g %g", i, L[i], L[i + 1], L[i + 2], L[i + 3]);
    CHECK(!strcmp(d->label(3, 1), "band") && !strcmp(d->label(4, 16), "off"), "drive labels");

    d = &filter_desc;                       /* filter: open is as it came; the slopes; bounded; swept smooth */
    fresh(d), sine(440, 0.5f), run(d);
    CHECK(dry(), "filter: open, plain, isn't as it came");
    fresh(d), set(d, "cutoff", 500);
    sine(5000, 0.5f), in = db(inl), run(d);
    CHECK(db(L) < in - 20, "filter low 500 Hz: 5 kHz down only %.1f dB", in - db(L));
    fresh(d), set(d, "cutoff", 500), sine(100, 0.5f), run(d);
    CHECK(fabsf(db(L) - in) < 1, "filter low 500 Hz: 100 Hz changed %.1f dB", db(L) - in);
    fresh(d), set(d, "cutoff", 500), set(d, "type", 2), sine(100, 0.5f), run(d);
    CHECK(db(L) < in - 20, "filter high 500 Hz: 100 Hz down only %.1f dB", in - db(L));
    fresh(d), set(d, "cutoff", 500), set(d, "type", 2), sine(5000, 0.5f), run(d);
    CHECK(fabsf(db(L) - in) < 1, "filter high 500 Hz: 5 kHz changed %.1f dB", db(L) - in);
    for (y = 0; y <= 100; y += 50) {        /* band: its middle passes whatever the resonance */
        fresh(d), set(d, "cutoff", 1000), set(d, "type", 1), set(d, "reso", y), sine(1000, 0.5f), run(d);
        CHECK(fabsf(db(L) - in) < 2, "filter band 1 kHz, reso %g: the middle %.1f dB", y, db(L) - in);
        fresh(d), set(d, "cutoff", 1000), set(d, "type", 1), set(d, "reso", y), sine(100, 0.5f), run(d);
        CHECK(db(L) < in - 12, "filter band 1 kHz, reso %g: 100 Hz down only %.1f dB", y, in - db(L));
    }
    fresh(d), set(d, "cutoff", 1000), set(d, "reso", 100), sine(1000, 0.5f), run(d);
    CHECK(db(L) > in + 9, "filter: full resonance rings only %.1f dB", db(L) - in);
    for (m = 0; m < 3; m++) {               /* full resonance, loud noise, driven: bounded (run checks) */
        fresh(d), set(d, "type", (float)m), set(d, "cutoff", 2000), set(d, "reso", 100), set(d, "drive", 100);
        noise(0.9f), run(d);
    }
    fresh(d), sine(200, 0.5f);              /* a sweep from open to 300 Hz at once: glided, no step */
    for (i = 0; i < N; i += MOD_BLOCK) {
        if (i == N / 4)
            set(d, "cutoff", 300);
        d->process(mem, L + i, R + i, MOD_BLOCK);
    }
    for (i = 1, x = 0; i < N; i++)
        x = fmaxf(x, fabsf(L[i] - L[i - 1]));
    CHECK(x < 0.05f, "filter swept at once: a step of %g", x);
    fresh(d), set(d, "cutoff", 300), sine(3000, 0.5f), run(d), y = db(L);
    fresh(d), set(d, "cutoff", 300), set(d, "follow", 100), sine(3000, 0.5f), run(d);
    CHECK(db(L) > y + 10, "filter follow: the level opened it only %.1f dB", db(L) - y);
    CHECK(!strcmp(d->label(2, 1), "band") && !strcmp(d->label(0, 20000), "open") && !strcmp(d->label(4, 0), "off"),
          "filter labels");

    d = &tape_desc;                         /* tape */
    fresh(d), set(d, "mix", 0), sine(1000, 0.5f), run(d);
    CHECK(dry(), "tape: mix 0 isn't dry");
    for (m = 0; m < 2; m++) {               /* wow: the zero crossings wander; without, they don't */
        unsigned last = 0, lo = N, hi = 0;
        fresh(d), set(d, "hiss", 0), set(d, "sat", 0), set(d, "wow", m ? 100 : 0), set(d, "flutter", m ? 100 : 0);
        sine(1000, 0.5f), run(d);
        for (i = N / 4, flips = 0; i < N; i++)
            if (L[i - 1] < 0 && L[i] >= 0) {
                if (last) {
                    lo = i - last < lo ? i - last : lo;
                    hi = i - last > hi ? i - last : hi;
                }
                last = i, flips++;
            }
        CHECK(m ? hi - lo >= 2 : hi - lo <= 1, "tape wow %s: periods %u-%u samples", m ? "on" : "off", lo, hi);
    }
    fresh(d), set(d, "hiss", 0), set(d, "tone", 1000);
    sine(8000, 0.5f), in = db(inl), run(d);
    CHECK(db(L) < in - 12, "tape tone 1 kHz: 8 kHz down only %.1f dB", in - db(L));
    fresh(d), set(d, "hiss", 0), sine(1000, 0.3f), in = db(inl), run(d);
    CHECK(fabsf(db(L) - in) < 3, "tape: level %.1f dB from the input", db(L) - in);
    fresh(d), set(d, "hiss", 0), sine(0, 0), run(d);
    CHECK(db(L) < -150, "tape: silence in, %.1f dB out without hiss", db(L));
    fresh(d), set(d, "hiss", 100), sine(0, 0), run(d);
    CHECK(db(L) > -80 && db(L) < -35, "tape: hiss at %.1f dB", db(L));

    d = &grains_desc;                       /* grains */
    fresh(d), set(d, "mix", 0), sine(440, 0.5f), run(d);
    CHECK(dry(), "grains: mix 0 isn't dry");
    fresh(d), set(d, "mix", 100), sine(440, 0.5f), run(d);
    x = at(440), y = at(880);
    CHECK(x - y > 20 && fabsf(db(L) - db(inl)) < 6, "grains pitch 0: 440 %.1f, 880 %.1f dB, level %.1f from %.1f",
          x, y, db(L), db(inl));
    fresh(d), set(d, "mix", 100), set(d, "pitch", 12), sine(440, 0.5f), run(d);
    x = at(440), y = at(880);
    CHECK(y - x > 20, "grains pitch +12: 440 %.1f, 880 %.1f dB", x, y);
    fresh(d), set(d, "mix", 100), set(d, "pitch", -12), sine(440, 0.5f), run(d);
    CHECK(at(220) - at(440) > 20, "grains pitch -12: 220 %.1f, 440 %.1f dB", at(220), at(440));
    fresh(d), set(d, "mix", 100), set(d, "pitches", 1), sine(440, 0.5f), run(d);  /* octaves */
    CHECK(at(220) - at(330) > 15 && at(880) - at(660) > 15, "grains 8ves: 220 %.1f 330 %.1f 880 %.1f 660 %.1f dB",
          at(220), at(330), at(880), at(660));
    CHECK(!strcmp(d->label(11, 1), "8ves"), "grains pitches label %s", d->label(11, 1));
    fresh(d), set(d, "mix", 100), set(d, "pitches", 2), sine(440, 0.5f), run(d);  /* and fifths */
    CHECK(at(659.3f) - at(622.3f) > 15, "grains 5ths: 659 %.1f, 622 %.1f dB", at(659.3f), at(622.3f));
    T.key_mode = 0;                         /* the mode's steps: Ionian has the major third */
    fresh(d), set(d, "mix", 100), set(d, "pitches", 3), sine(440, 0.5f), run(d);
    CHECK(at(554.4f) - at(523.3f) > 15, "grains scale (Ionian): M3 %.1f, m3 %.1f dB", at(554.4f), at(523.3f));
    T.key_mode = 3;                         /* Aeolian: the minor third */
    fresh(d), set(d, "mix", 100), set(d, "pitches", 3), sine(440, 0.5f), run(d);
    CHECK(at(523.3f) - at(554.4f) > 15, "grains scale (Aeolian): m3 %.1f, M3 %.1f dB", at(523.3f), at(554.4f));
    T.key_mode = 0;
    fresh(d), set(d, "mix", 100), set(d, "position", 10);    /* freeze: the buffer kept */
    sine(440, 0.5f);
    for (i = 0; i < N / 2; i += MOD_BLOCK)
        d->process(mem, L + i, R + i, MOD_BLOCK);
    set(d, "freeze", 1);
    for (i = N / 2; i < N; i++)
        L[i] = R[i] = 0;
    for (i = N / 2; i < N; i += MOD_BLOCK)
        d->process(mem, L + i, R + i, MOD_BLOCK);
    CHECK(db(L) > -20, "frozen: silence in, %.1f dB out", db(L));
    fresh(d), set(d, "mix", 100), set(d, "position", 10);    /* live: the silence comes through */
    sine(440, 0.5f);
    for (i = 0; i < N / 4; i += MOD_BLOCK)
        d->process(mem, L + i, R + i, MOD_BLOCK);
    for (i = N / 4; i < N; i++)
        L[i] = R[i] = 0;
    for (i = N / 4; i < N; i += MOD_BLOCK)
        d->process(mem, L + i, R + i, MOD_BLOCK);
    CHECK(db(L) < -100, "live: silence in, %.1f dB out after a second", db(L));
    fresh(d), set(d, "mix", 100), set(d, "density", 100), set(d, "size", 1000), set(d, "feedback", 95);
    set(d, "pitch", 24), set(d, "spread", 100);
    noise(0.9f), run(d);                    /* everything at once: bounded */
    fresh(d), set(d, "mix", 100), set(d, "density", 0.5f), set(d, "size", 10), set(d, "position", 100);
    sine(440, 0.5f), run(d);                /* sparse, and further back than written: bounded */
    CHECK(!strcmp(d->label(8, 1), "frozen"), "grains labels");
    fresh(d), set(d, "mix", 100), set(d, "size", 10), set(d, "position", 0), set(d, "spread", 0);
    set(d, "sync", 5);                      /* 1/4: a grain a quarter, on the beat */
    CHECK(!strcmp(d->label(10, 5), "1/4"), "grains sync label %s", d->label(10, 5));
    sine(440, 0.5f);
    for (i = 0; i < N; i += MOD_BLOCK) {
        T.pos = i / 500;                    /* the timeline at the block's start, as Shuttle */
        d->process(mem, L + i, R + i, MOD_BLOCK);
    }
    {
        unsigned w, ons = 0, was = 0;
        for (w = 0; w + 240 <= N; w += 240) {   /* 5 ms windows: a grain is 10 ms */
            float e = 0;
            unsigned j;
            for (j = 0; j < 240; j++)
                e += L[w + j] * L[w + j];
            if (e > 240 * 0.01f && !was) {
                CHECK(w % 12000 < 600 || w % 12000 > 12000 - 600, "grains synced: a grain at frame %u, off the beat", w);
                ons++;
            }
            was = e > 240 * 0.01f;
        }
        CHECK(ons >= 7 && ons <= 8, "grains synced: %u grains in 8 beats", ons);
    }
    d = &chorus_desc;                       /* chorus synced: runs, labels */
    fresh(d), set(d, "sync", 3), set(d, "mode", 2), set(d, "mix", 100);
    CHECK(!strcmp(d->label(5, 3), "1 bar"), "chorus sync label");
    sine(440, 0.5f);
    for (i = 0; i < N; i += MOD_BLOCK) {
        T.pos = i / 500;
        d->process(mem, L + i, R + i, MOD_BLOCK);
    }
    for (i = 0; i < N; i++)
        CHECK(isfinite(L[i]) && fabsf(L[i]) < 4, "chorus synced: sample %u %g", i, L[i]);

    printf("PASS: fx: chorus (3 modes, ensemble stereo, flanger at +-95 %%), drive (clean, clip, "
           "low/high-pass, resonance, bits, rate), filter (open as it came, the three slopes, a ring, bounded, "
           "swept smooth, follow), tape (wow, tone, level, hiss), grains (pitch, freeze, "
           "bounded, on the beat when synced), chorus synced\n");
    return 0;
}
