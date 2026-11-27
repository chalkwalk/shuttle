/* Host test of modules/organism: it sounds with no note, near its level, on the set's key; the
 * same seed repeats and another differs; the ring (`cross`) and `self` bring partials over the
 * tones, and the hyper LFO makes them come and go; a key moves the root and stirs it; bounded at
 * every setting at its most for two minutes, keys held; a mute swells to silence and back. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/organism/organism.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: organism: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N (20 * MOD_RATE)

static struct mod_time T = { 1, 0, 1000, 120, 4, 4, 9, 4 };     /* A Aeolian */
static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, &T, 1234 };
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

/* the level at f, by correlation */
static double at(const float *x, unsigned n, double f)
{
    double c = 0, q = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        c += x[i] * cos(6.283185307 * f * i / MOD_RATE), q += x[i] * sin(6.283185307 * f * i / MOD_RATE);
    return 2 * sqrt(c * c + q * q) / n;
}

/* the level over 1 kHz (above every tone at the defaults: A2 to E4), dB: two Butterworth
 * high-passes at 1.5 kHz (24 dB an octave: E4 52 dB down) */
static double over1k(const float *x, unsigned n)
{
    const double w = 2 * M_PI * 1500 / MOD_RATE, al = sin(w) / (2 * 0.7071), a0 = 1 + al;
    const double b0 = (1 + cos(w)) / 2 / a0, b1 = -(1 + cos(w)) / a0, a1 = -2 * cos(w) / a0, a2 = (1 - al) / a0;
    double s[2][4] = { { 0 } }, e = 0;
    unsigned i, j;
    for (i = 0; i < n; i++) {
        double v = x[i];
        for (j = 0; j < 2; j++) {           /* direct form I: x1 x2 y1 y2 */
            double y = b0 * v + b1 * s[j][0] + b0 * s[j][1] - a1 * s[j][2] - a2 * s[j][3];
            s[j][1] = s[j][0], s[j][0] = v, s[j][3] = s[j][2], s[j][2] = y, v = y;
        }
        e += i > 480 ? v * v : 0;
    }
    return 10 * log10(e / n + 1e-30);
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

static void set(struct state *s, const char *name, float v) { module_desc.set_param(s, param(name), v); }

/* the spread of the level over 1 kHz in 20 ms windows: the loudest less the quietest tenth, dB */
static double hf_swing(const float *x, unsigned n)
{
    static double w[2000];
    unsigned i, m = 0, j, lo;
    double t;
    for (i = 0; i + 960 <= n && m < 2000; i += 960)
        w[m++] = over1k(x + i, 960);
    for (i = 1; i < m; i++)                 /* (sorted) */
        for (j = i; j > 0 && w[j - 1] > w[j]; j--)
            t = w[j], w[j] = w[j - 1], w[j - 1] = t;
    lo = m / 10;
    return w[m - 1 - lo] - w[lo];
}

int main(void)
{
    unsigned i, k;
    double loud = -1e9, plain, ring, selfed, swing0, swing1, calm, stirred, d;

    /* no note: it sounds, the loudest 0.4 s near -24 (plain RMS; K-weighted it is -24 LUFS) */
    make(&a, 1234);
    run(&a, L, R, N);
    for (i = 0; i + 19200 <= N; i += 4800) {
        d = 20 * log10(sqrt(rms(L + i, 19200) * rms(L + i, 19200) + rms(R + i, 19200) * rms(R + i, 19200)));
        loud = d > loud ? d : loud;
    }
    CHECK(loud > -30 && loud < -18, "no note: the loudest 0.4 s %.1f dB, not near -24", loud);
    CHECK(memcmp(L, R, sizeof L), "not stereo");

    make(&b, 1234);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(!memcmp(L, L2, 4 * MOD_RATE * sizeof *L), "the same seed differs");
    make(&b, 99);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(memcmp(L, L2, 4 * MOD_RATE * sizeof *L), "another seed is the same");

    /* on the key: one pair, no ring, no self, no beat, no wander: A2, and not B2 or A#2 */
    make(&b, 1234);
    set(&b, "cross", 0), set(&b, "self", 0), set(&b, "beat", 0), set(&b, "motion", 0), set(&b, "pairs", 1);
    run(&b, L2, R2, 4 * MOD_RATE);
    d = at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 110.0);
    CHECK(d > 10 * at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 123.47) && d > 10 * at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 116.54),
          "not on the key's root: %g", d);
    plain = over1k(L2, 4 * MOD_RATE);

    /* the ring and self bring partials over the tones (all four pairs) */
    make(&b, 1234);
    set(&b, "cross", 0), set(&b, "self", 0), set(&b, "hyper", 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    plain = over1k(L2 + MOD_RATE, 3 * MOD_RATE);
    make(&b, 1234);
    set(&b, "cross", 100), set(&b, "self", 0), set(&b, "hyper", 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    ring = over1k(L2 + MOD_RATE, 3 * MOD_RATE);
    CHECK(ring > plain + 15, "cross 100: over 1 kHz %.1f dB, %.1f without", ring, plain);
    make(&b, 1234);
    set(&b, "cross", 0), set(&b, "self", 100), set(&b, "hyper", 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    selfed = over1k(L2 + MOD_RATE, 3 * MOD_RATE);
    CHECK(selfed > plain + 10, "self 100: over 1 kHz %.1f dB, %.1f without", selfed, plain);

    /* the hyper LFO: those partials come and go (and, 3 Hz) far more than with it off */
    make(&b, 1234);
    set(&b, "cross", 80), set(&b, "hyper", 0), set(&b, "motion", 0);
    run(&b, L2, R2, 10 * MOD_RATE);
    swing0 = hf_swing(L2 + MOD_RATE, 9 * MOD_RATE);
    make(&b, 1234);
    set(&b, "cross", 80), set(&b, "hyper", 100), set(&b, "rate", 3), set(&b, "mode", 0), set(&b, "motion", 0);
    run(&b, L2, R2, 10 * MOD_RATE);
    swing1 = hf_swing(L2 + MOD_RATE, 9 * MOD_RATE);
    CHECK(swing1 > swing0 + 10, "hyper 100: over 1 kHz swings %.1f dB, %.1f without", swing1, swing0);

    /* a key moves the root (one pair, no ring: D2) */
    make(&b, 1234);
    set(&b, "cross", 0), set(&b, "self", 0), set(&b, "beat", 0), set(&b, "motion", 0), set(&b, "pairs", 1);
    module_desc.note_on(&b, 62, 100), module_desc.note_off(&b, 62);
    run(&b, L2, R2, 4 * MOD_RATE);
    d = at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 73.42);
    CHECK(d > 10 * at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 110.0), "the key didn't move the root: %g", d);
    T.key_root = 0;                         /* the set moves: the key's root again (C2) */
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 65.41) > 10 * at(L2 + 2 * MOD_RATE, 2 * MOD_RATE, 73.42), "stayed on the key played");
    T.key_root = 9;

    /* a key held stirs it: more over 1 kHz */
    make(&b, 1234);
    set(&b, "hyper", 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    calm = over1k(L2 + 2 * MOD_RATE, 2 * MOD_RATE);
    make(&b, 1234);
    set(&b, "hyper", 0);
    module_desc.note_on(&b, 57, 127);
    run(&b, L2, R2, 4 * MOD_RATE);
    stirred = over1k(L2 + 2 * MOD_RATE, 2 * MOD_RATE);
    CHECK(stirred > calm + 6, "a key held: over 1 kHz %.1f dB, %.1f without", stirred, calm);

    /* at its most, keys held, for two minutes, then the octave at its lowest: finite and under full scale */
    make(&b, 7);
    for (i = 0; i < NP; i++)
        module_desc.set_param(&b, i, params[i].max);
    for (i = 0; i < 7; i++) {
        if (i == 6)
            set(&b, "octave", 1), set(&b, "grit", 0);
        module_desc.note_on(&b, 60 + i, 127);
        run(&b, L2, R2, N);
        for (k = 0; k < N; k++)
            CHECK(isfinite(L2[k]) && isfinite(R2[k]) && fabsf(L2[k]) < 1 && fabsf(R2[k]) < 1, "at its most: frame %u: %g %g", k, L2[k], R2[k]);
    }

    /* a mute swells away (3 s) to silence, and back */
    make(&b, 1234);
    run(&b, L2, R2, MOD_RATE);
    module_desc.expr(&b, -1, MOD_X_MUTE, 1);
    run(&b, L2, R2, 4 * MOD_RATE);
    d = rms(L2 + 3 * MOD_RATE + MOD_RATE / 10, MOD_RATE - MOD_RATE / 10);
    CHECK(d < 1e-10, "mute: %g after 3.1 s", d);
    module_desc.expr(&b, -1, MOD_X_MUTE, 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(rms(L2 + 3 * MOD_RATE, MOD_RATE) > 1e-3, "unmuted: it doesn't come back");

    printf("PASS: organism: sounds with no note (the loudest 0.4 s %.1f dB RMS) on the key, the seed repeats, over 1 kHz "
           "cross +%.0f dB and self +%.0f, the hyper LFO swings it %.0f dB (%.0f off), a key moves the root and stirs "
           "it +%.0f dB, bounded at its most, a mute swells to silence\n",
           loud, ring - plain, selfed - plain, swing1, swing0, stirred - calm);
    return 0;
}
