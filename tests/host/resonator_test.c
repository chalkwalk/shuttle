/* Host test of modules/resonator: an impulse rings on the set's root, longer at a longer decay; a
 * held tone in tune stays bounded; silence stays silent. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/resonator/resonator.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: resonator: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N (2 * MOD_RATE)

static struct mod_time T = { 1, 0, 1000, 120, 4, 4, 9, 4 };     /* A Aeolian */
static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, &T, 1234 };
static float L[N];
static struct state r;
static float rms(const float *x, unsigned n)
{
    double e = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        e += x[i] * x[i];
    return (float)sqrt(e / n);
}

/* the level at f, by correlation */
static float at(const float *x, unsigned n, float f)
{
    double c = 0, q = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        c += x[i] * cos(6.283185307 * f * i / MOD_RATE), q += x[i] * sin(6.283185307 * f * i / MOD_RATE);
    return (float)(2 * sqrt(c * c + q * q) / n);
}

int main(void)
{
    unsigned i, k;
    {   /* resonator */
        float e[2];
        static float x[MOD_BLOCK], y[MOD_BLOCK];
        unsigned d;
        for (d = 0; d < 2; d++) {
            float t = 0;
            memset(&r, 0, sizeof r);
            CHECK(module_desc.create(&r, &host), "create");
            module_desc.set_param(&r, 2, 0);    /* octaves */
            module_desc.set_param(&r, 3, d ? 8.0f : 1.0f);
            module_desc.set_param(&r, 5, 100);
            for (i = 0; i < 40; i++)            /* its strings tuned */
                memset(x, 0, sizeof x), memset(y, 0, sizeof y), module_desc.process(&r, x, y, MOD_BLOCK);
            for (i = 0; i < N; i += MOD_BLOCK) {
                memset(x, 0, sizeof x), memset(y, 0, sizeof y);
                if (!i)
                    x[0] = y[0] = 1;
                module_desc.process(&r, x, y, MOD_BLOCK);
                memcpy(L + i, x, sizeof x);
                CHECK(isfinite(x[0]), "resonator NaN");
            }
            e[d] = rms(L + N / 2, N / 2);
            if (d) {
                t = at(L + N / 4, N / 2, 440.0f);   /* A4: octave 3, root, one up */
                CHECK(t > 3 * at(L + N / 4, N / 2, 466.16f), "not on the root: %f", t);
            }
        }
        CHECK(e[1] > 3 * e[0] && e[1] > 1e-5f, "a longer decay isn't longer: %g %g", e[0], e[1]);
        for (k = 0; k < 2; k++) {               /* held, loud, dead in tune: bounded */
            memset(&r, 0, sizeof r), module_desc.create(&r, &host);
            module_desc.set_param(&r, 3, 20), module_desc.set_param(&r, 5, 100);
            for (i = 0; i < 20 * MOD_RATE; i += MOD_BLOCK) {
                unsigned j;
                for (j = 0; j < MOD_BLOCK; j++)
                    x[j] = y[j] = 0.9f * sinf(6.283185f * (k ? 220.0f : 55.0f) * (float)(i + j) / MOD_RATE);
                module_desc.process(&r, x, y, MOD_BLOCK);
                CHECK(fabsf(x[0]) <= 1.0f, "resonator ran away: %f at %u", x[0], i);
            }
        }
        memset(&r, 0, sizeof r), module_desc.create(&r, &host);
        for (i = 0; i < MOD_RATE; i += MOD_BLOCK) {
            memset(x, 0, sizeof x), memset(y, 0, sizeof y);
            module_desc.process(&r, x, y, MOD_BLOCK);
            CHECK(x[0] == 0 && y[0] == 0, "resonator: a sound from nothing");
        }
    }
    {   /* the chord: the mode's notes on a degree, and a chart that moves with the bars */
        static float x[MOD_BLOCK], y[MOD_BLOCK];
        static const float want[6] = { 53, 60, 65, 69, 72, 77 };   /* VI of A Aeolian: F C F A C F */
        memset(&r, 0, sizeof r);
        CHECK(module_desc.create(&r, &host), "create");
        T.key_mode = 3;
        module_desc.set_param(&r, 6, 6);
        for (i = 0; i < 6000; i++)
            memset(x, 0, sizeof x), memset(y, 0, sizeof y), module_desc.process(&r, x, y, MOD_BLOCK);
        for (k = 0; k < 6; k++)
            CHECK(fabsf(r.pitch[k] - want[k]) < 0.1f, "VI, string %u: %f", k, r.pitch[k]);
        module_desc.set_param(&r, 6, 1), module_desc.set_param(&r, 7, 1);  /* I5vi4 */
        T.pos = 96 + 5;                     /* the second bar: v */
        for (i = 0; i < 6000; i++)
            memset(x, 0, sizeof x), memset(y, 0, sizeof y), module_desc.process(&r, x, y, MOD_BLOCK);
        CHECK(fabsf(r.pitch[0] - 52) < 0.1f, "the chart's second bar: %f", r.pitch[0]);
    }
    {   /* the chords of 2026-11-15: scale tones, the harmonic series, the series in the key */
        static float x[MOD_BLOCK], y[MOD_BLOCK];
        static const float harm[6] = { 0, 12, 19.0196f, 24, 27.8631f, 31.0196f };
        static const int aeolian[7] = { 0, 2, 3, 5, 7, 8, 10 };    /* A: 9 */
        unsigned c, t;
        for (c = 4; c <= 6; c++) {
            memset(&r, 0, sizeof r), module_desc.create(&r, &host);
            module_desc.set_param(&r, P_CHORD, (float)c);
            for (k = 0; k < 2000; k++)      /* the glide settled */
                memset(x, 0, sizeof x), memset(y, 0, sizeof y), module_desc.process(&r, x, y, MOD_BLOCK);
            {
                const char *w = module_desc.label(P_CHORD, (float)c);
                CHECK(w && !strcmp(w, c == 4 ? "scale" : c == 5 ? "harmon" : "harm key"), "chord %u: label %s", c, w ? w : "none");
            }
            for (t = 0; t < NSTR; t++) {
                float d = r.pitch[t] - r.pitch[0];
                int n = (int)lrintf(r.pitch[t]), in = 0, j;
                for (j = 0; j < 7; j++)
                    in |= ((n - 9) % 12 + 12) % 12 == aeolian[j];
                if (c == 5)
                    CHECK(fabsf(d - harm[t]) < 0.05f, "harmonics: string %u at %f over the first, not %f", t + 1, d, harm[t]);
                else {
                    CHECK(fabsf(r.pitch[t] - (float)n) < 0.05f && in, "chord %u: string %u at %f, not a note of A Aeolian", c, t + 1, r.pitch[t]);
                    if (c == 6)
                        CHECK(fabsf(d - harm[t]) <= 1.01f, "harm key: string %u %f off its harmonic %f", t + 1, d, harm[t]);
                    if (c == 4 && t)
                        CHECK(r.pitch[t] > r.pitch[t - 1], "scale: string %u not above the one before", t + 1);
                }
            }
        }
    }
    printf("PASS: resonator: strings on the key, decay, bounded, silent from nothing; scale, harmonics, harmonics in key\n");
    return 0;
}
