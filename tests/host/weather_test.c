/* Host test of the weather engines (modules/rain, modules/surf), built once for each with
 * -DMODC='"path/to/module.c"' -DNAME='"rain"': it sounds with no note, near its level; the same
 * seed repeats and another differs; the low cut takes the lows away and the high cut the highs,
 * (10 and 8 dB at least: a one-pole, and the test splits the bands with one) and open they do nothing; bounded at every setting at its most for a minute, keys held; a mute
 * swells to silence and back; a key changes it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include MODC

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " NAME ": " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N (40 * MOD_RATE)

static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, 0, 1234 };
static float L[N], R[N], L2[N], R2[N];
static struct state a, b;

static void make(struct state *s, uint32_t seed)
{
    memset(s, 0, sizeof *s);
    host.seed = seed;
    module_desc.create(s, &host);
}

static void run(struct state *s, float *l, float *r, unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK)
        module_desc.render(s, l + i, r + i, MOD_BLOCK);
}

static double rms(const float *x, unsigned n)
{
    double e = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        e += (double)x[i] * x[i];
    return sqrt(e / n + 1e-30);
}

/* the level under 300 Hz and over 5 kHz (one-pole splits, twice), dB */
static void bands(const float *x, unsigned n, double *lo, double *hi)
{
    const double kl = 1 - exp(-2 * M_PI * 300 / MOD_RATE), kh = 1 - exp(-2 * M_PI * 5000 / MOD_RATE);
    double l1 = 0, l2 = 0, h1 = 0, h2 = 0, el = 0, eh = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        l1 += kl * (x[i] - l1), l2 += kl * (l1 - l2);
        h1 += kh * (x[i] - h1), h2 += kh * (h1 - h2);
        el += l2 * l2, eh += (x[i] - h2) * (x[i] - h2);
    }
    *lo = 10 * log10(el / n + 1e-30), *hi = 10 * log10(eh / n + 1e-30);
}

static unsigned param(const char *name)
{
    unsigned i;
    for (i = 0; i < NP; i++)
        if (!strcmp(params[i].name, name))
            return i;
    CHECK(0, "no parameter %s", name);
    return 0;
}

int main(void)
{
    unsigned i;
    double loud = -1e9, lo0, hi0, lo1, hi1, on, off, keyed;

    /* no note: it sounds, the loudest 0.4 s near -24 (plain RMS; K-weighted it is -24 LUFS) */
    make(&a, 1234);
    run(&a, L, R, N);
    for (i = 0; i + 19200 <= N; i += 4800) {
        double d = 20 * log10(sqrt(rms(L + i, 19200) * rms(L + i, 19200) + rms(R + i, 19200) * rms(R + i, 19200)));
        loud = d > loud ? d : loud;
    }
    CHECK(loud > -30 && loud < -16, "no note: the loudest 0.4 s %.1f dB, not near -24", loud);

    make(&b, 1234);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(!memcmp(L, L2, 4 * MOD_RATE * sizeof *L), "the same seed differs");
    make(&b, 99);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(memcmp(L, L2, 4 * MOD_RATE * sizeof *L), "another seed is the same");

    /* the cuts: open (their defaults, set again) the same to the bit; low cut 2 kHz takes the lows
     * down, high cut 800 Hz the highs */
    make(&b, 1234);
    module_desc.set_param(&b, param("low cut"), params[param("low cut")].def);
    module_desc.set_param(&b, param("high cut"), params[param("high cut")].def);
    run(&b, L2, R2, N);
    CHECK(!memcmp(L, L2, N * sizeof *L), "the cuts open change it");
    bands(L, N, &lo0, &hi0);
    make(&b, 1234);
    module_desc.set_param(&b, param("low cut"), 2000);
    run(&b, L2, R2, N);
    bands(L2, N, &lo1, &hi1);
    CHECK(lo1 < lo0 - 10 && hi1 > hi0 - 3, "low cut 2 kHz: under 300 Hz %.1f -> %.1f dB, over 5 kHz %.1f -> %.1f",
          lo0, lo1, hi0, hi1);
    make(&b, 1234);
    module_desc.set_param(&b, param("high cut"), 800);
    run(&b, L2, R2, N);
    bands(L2, N, &lo1, &hi1);
    CHECK(hi1 < hi0 - 8 && lo1 > lo0 - 3, "high cut 800 Hz: over 5 kHz %.1f -> %.1f dB, under 300 Hz %.1f -> %.1f",
          hi0, hi1, lo0, lo1);

    /* a key changes it: more (rain's shower, surf's wave) over the next 4 s */
    make(&b, 1234);
    module_desc.note_on(&b, 60, 127);
    run(&b, L2, R2, 4 * MOD_RATE);
    keyed = rms(L2, 4 * MOD_RATE) / rms(L, 4 * MOD_RATE);
    CHECK(20 * log10(keyed) > 2, "a key: %.1f dB over the 4 s without", 20 * log10(keyed));
    module_desc.note_off(&b, 60);

    /* at its most, keys held, for two minutes: finite and under full scale */
    make(&b, 7);
    for (i = 0; i < NP; i++)
        module_desc.set_param(&b, i, params[i].max);
    if (!strcmp(NAME, "surf"))              /* its most is the waves closest together */
        module_desc.set_param(&b, param("waves"), params[param("waves")].min);
    for (i = 0; i < 3; i++) {
        unsigned k;
        module_desc.note_on(&b, 60 + i, 127);
        run(&b, L2, R2, N);
        for (k = 0; k < N; k++)
            CHECK(isfinite(L2[k]) && isfinite(R2[k]) && fabsf(L2[k]) < 1 && fabsf(R2[k]) < 1, "at its most: frame %u: %g %g", k, L2[k], R2[k]);
    }

    /* a mute swells away (3 s) to silence, and back */
    make(&b, 1234);
    run(&b, L2, R2, MOD_RATE);
    on = rms(L2, MOD_RATE);
    module_desc.expr(&b, -1, MOD_X_MUTE, 1);
    run(&b, L2, R2, 4 * MOD_RATE);
    off = rms(L2 + 3 * MOD_RATE + MOD_RATE / 10, MOD_RATE - MOD_RATE / 10);
    CHECK(off < 1e-10, "mute: %g after 3.1 s (%g before)", off, on);
    module_desc.expr(&b, -1, MOD_X_MUTE, 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(rms(L2 + 3 * MOD_RATE, MOD_RATE) > 1e-4, "unmuted: it doesn't come back");

    printf("PASS: %s: sounds with no note (the loudest 0.4 s %.1f dB RMS), the seed repeats, low cut 2 kHz and "
           "high cut 800 Hz take their side 8-10 dB down or more and open change nothing, a key %.1f dB more, bounded at its "
           "most, a mute swells to silence\n", NAME, loud, 20 * log10(keyed));
    return 0;
}
