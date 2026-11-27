/* Host test of modules/wind: blows with no note, at its level; bounded at its most for a minute;
 * width 0 the same both sides, the default each its own; gusts 0 steadier than 100; a key held
 * tunes the whistle; with none it stays near its edge, bending a little; a mute swells away to
 * silence; the seed repeats and changes it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/wind/wind.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: wind: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N (20 * MOD_RATE)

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
    return sqrt(e / n);
}

static double corr(const float *x, const float *y, unsigned n)
{
    double xy = 0, xx = 0, yy = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        xy += (double)x[i] * y[i], xx += (double)x[i] * x[i], yy += (double)y[i] * y[i];
    return xy / sqrt(xx * yy + 1e-30);
}

/* the level near f (+-2 Hz), by correlation over n frames */
static double at(const float *x, unsigned n, double f)
{
    double best = 0, d;
    for (d = -2; d <= 2; d += 1) {
        double c = 0, q = 0;
        unsigned i;
        for (i = 0; i < n; i++)
            c += x[i] * cos(6.283185307 * (f + d) * i / MOD_RATE), q += x[i] * sin(6.283185307 * (f + d) * i / MOD_RATE);
        c = sqrt(c * c + q * q) / n;
        best = c > best ? c : best;
    }
    return best;
}

/* the spread (dB) of 0.5 s windows' levels */
static double swing(const float *x, unsigned n)
{
    const unsigned w = MOD_RATE / 2;
    double lo = 1e9, hi = -1e9;
    unsigned i;
    for (i = 0; i + w <= n; i += w) {
        double d = 20 * log10(rms(x + i, w) + 1e-12);
        lo = d < lo ? d : lo, hi = d > hi ? d : hi;
    }
    return hi - lo;
}

int main(void)
{
    unsigned i;
    double loud = -1e9, steady, gusty, c0, c70, on, off, key_on, key_off;

    /* no note: it blows, at about the level (the loudest 0.4 s; plain RMS, -24 LUFS K-weighted) */
    make(&a, 1234);
    run(&a, L, R, N);
    for (i = 0; i + 19200 <= N; i += 4800) {
        double d = 20 * log10(sqrt(rms(L + i, 19200) * rms(L + i, 19200) + rms(R + i, 19200) * rms(R + i, 19200)) + 1e-12);
        loud = d > loud ? d : loud;
    }
    CHECK(loud > -30 && loud < -18, "no note: the loudest 0.4 s %.1f dB, not near -24", loud);
    c70 = corr(L, R, N);
    gusty = swing(L, N);

    /* the same seed repeats; another differs */
    make(&b, 1234);
    run(&b, L2, R2, MOD_RATE);
    CHECK(!memcmp(L, L2, MOD_RATE * sizeof *L), "the same seed differs");
    make(&b, 99);
    run(&b, L2, R2, MOD_RATE);
    CHECK(memcmp(L, L2, MOD_RATE * sizeof *L), "another seed is the same");

    /* width 0: one sound in the middle */
    make(&b, 1234);
    module_desc.set_param(&b, P_WIDTH, 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    c0 = corr(L2, R2, 4 * MOD_RATE);
    CHECK(c0 > 0.999 && c70 < 0.6, "width: 0 correlates %.3f, 70 %.3f", c0, c70);

    /* gusts 0: steadier than at 100 */
    make(&b, 1234);
    module_desc.set_param(&b, P_GUSTS, 0);
    run(&b, L2, R2, N);
    steady = swing(L2, N);
    make(&b, 1234);
    module_desc.set_param(&b, P_GUSTS, 100);
    run(&b, L2, R2, N);
    gusty = swing(L2, N);
    CHECK(steady + 3 < gusty, "gusts: 0 swings %.1f dB, 100 %.1f", steady, gusty);

    /* a key tunes the whistle to its note: E5 (within a semitone: it bends a little) stands over
     * the same width a fourth up. With no key it stays near its edge: in every other second it whistles,
     * the loudest pitch within 1.5 semitones of the edge, and all of them within 2.5 of each other
     * (the world's edges don't move: the user, 2026-11-11) */
    make(&b, 1234);
    module_desc.set_param(&b, P_WHISTLE, 100);
    module_desc.set_param(&b, P_STRENGTH, 100);
    module_desc.note_on(&b, 76, 100);
    {   /* it slides there (WH_GLIDE, the user 2026-11-14: a jump was too abrupt): a block moves
         * it a little of the way, a second all of it */
        struct kw *k = &b.kw[0];
        const float from = b.edge[0], to = (76 - 69) / 12.0f;
        CHECK(k->key == 76 && k->pit == from, "glide: the key's whistle is %d at %.3f, not 76 from the edge %.3f",
              k->key, k->pit, from);
        run(&b, L2, R2, MOD_BLOCK);
        CHECK(fabsf(k->pit - from) < 0.05f * fabsf(to - from), "glide: a block moved it %.3f of %.3f octaves",
              k->pit - from, to - from);
        run(&b, L2, R2, MOD_RATE);
        CHECK(fabsf(k->pit - to) < 0.01f, "glide: %.3f octaves short after a second", to - k->pit);
    }
    run(&b, L2, R2, 2 * MOD_RATE);
    {
        double near = 0, far = 0, f, lo = 1e9, hi = 0;
        unsigned k, heard = 0;
        for (f = 659.255 * 0.944; f < 659.255 * 1.059; f += 1) {
            double x = at(L2 + MOD_RATE, MOD_RATE, f), y = at(L2 + MOD_RATE, MOD_RATE, f * 1.335);
            near = x > near ? x : near, far = y > far ? y : far;
        }
        key_on = near / (far + 1e-12);
        module_desc.note_off(&b, 76);
        make(&b, 1234);
        module_desc.set_param(&b, P_WHISTLE, 100);
        module_desc.set_param(&b, P_STRENGTH, 100);
        module_desc.set_param(&b, P_RUMBLE, 0);
        run(&b, L2, R2, N);
        for (k = 1; k + 1 <= N / MOD_RATE; k += 2) {     /* (every other second: at() is slow) */
            double best = 0, at_best = 0, floor_ = 0, e = 440.0 * pow(2.0, b.edge[0]);   /* (edge: octaves from 440 Hz) */
            for (f = e * 0.8; f < e * 1.25; f += 3) {
                double x = at(L2 + k * MOD_RATE, MOD_RATE, f);
                if (x > best)
                    best = x, at_best = f;
                floor_ += x;
            }
            floor_ /= (e * 0.45 / 3);
            if (best < 6 * floor_)          /* (not whistling this second) */
                continue;
            heard++;
            CHECK(fabs(12 * log2(at_best / e)) < 1.5, "no key: at %u s the whistle at %.0f Hz, its edge %.0f", k, at_best, e);
            lo = at_best < lo ? at_best : lo, hi = at_best > hi ? at_best : hi;
        }
        CHECK(heard >= 2 && 12 * log2(hi / lo) < 2.5, "no key: whistled %u s, from %.0f to %.0f Hz", heard, lo, hi);
        key_off = hi / lo;
    }
    CHECK(20 * log10(key_on) > 15, "key: E5's whistle %.1f dB over a fourth up", 20 * log10(key_on));

    /* a chord whistles: C5, E5 and G5 held, each its own whistle, 10 dB over the same wind with no
     * key at that pitch; then E5 let go and F5 played takes E5's whistle (the free one nearest),
     * sliding from E5's pitch (the user, 2026-11-14: "polyphonic gliding wind whistles through chords") */
    {
        static const int keys[3] = { 72, 76, 79 };   /* (under the edges, 900 Hz up) */
        double none[3], f;
        unsigned q, j, pass;
        for (pass = 0; pass < 2; pass++) {
            make(&b, 1234);
            module_desc.set_param(&b, P_WHISTLE, 100);
            module_desc.set_param(&b, P_STRENGTH, 100);
            module_desc.set_param(&b, P_RUMBLE, 0);
            for (q = 0; pass && q < 3; q++)
                module_desc.note_on(&b, keys[q], 100);
            run(&b, L2, R2, 2 * MOD_RATE);
            for (q = 0; q < 3; q++) {
                double f0 = 440.0 * pow(2.0, (keys[q] - 69) / 12.0), near = 0;
                for (f = f0 * 0.97; f < f0 * 1.03; f += 1) {
                    double x = at(L2 + MOD_RATE, MOD_RATE, f);
                    near = x > near ? x : near;
                }
                if (!pass)
                    none[q] = near;
                else
                    CHECK(20 * log10(near / (none[q] + 1e-12)) > 10, "chord: %d whistles %.1f dB over no key",
                          keys[q], 20 * log10(near / (none[q] + 1e-12)));
            }
        }
        for (j = 0; j < NKW && b.kw[j].key != 76; j++)
            ;
        CHECK(j < NKW, "chord: no whistle on E5");
        module_desc.note_off(&b, 76);
        run(&b, L2, R2, MOD_RATE);
        module_desc.note_on(&b, 77, 100);
        CHECK(b.kw[j].key == 77 && fabsf(b.kw[j].pit - 7 / 12.0f) < 0.01f,
              "chord: F5 took whistle %d (%d at %.3f), not E5's, at E5's pitch", (int)j, b.kw[j].key, b.kw[j].pit);
        module_desc.note_off(&b, 72), module_desc.note_off(&b, 77), module_desc.note_off(&b, 79);
        run(&b, L2, R2, 5 * MOD_RATE);       /* let go, each is out (no cost) within 5 s */
        for (j = 0; j < NKW; j++)
            CHECK(b.kw[j].g[0] == 0 && b.kw[j].g[1] == 0, "chord: whistle %u still on 5 s after its key", j);
    }

    /* at its most, a key held, for a minute: finite and under full scale */
    make(&b, 7);
    for (i = 0; i < NP; i++)
        module_desc.set_param(&b, i, params[i].max);
    module_desc.note_on(&b, 100, 127);
    for (i = 0; i < 3; i++) {
        unsigned k;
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
    CHECK(off == 0 && rms(L2, MOD_RATE / 2) > 0, "mute: %g after 3.1 s (%g before)", off, on);
    module_desc.expr(&b, -1, MOD_X_MUTE, 0);
    run(&b, L2, R2, 4 * MOD_RATE);
    CHECK(rms(L2 + 3 * MOD_RATE, MOD_RATE) > on * 0.1, "unmuted: it doesn't come back");

    printf("PASS: wind: blows with no note (the loudest 0.4 s %.1f dB RMS), width 0 correlates %.3f and 70 %.2f, "
           "gusts 0 swing %.1f dB and 100 %.1f, a key's whistle %.0f dB over a fourth up, with none it bends %.1f semitones, bounded at its most, "
           "a chord whistles each note, a mute swells to silence\n", loud, c0, c70, steady, gusty, 20 * log10(key_on), 12 * log2(key_off));
    return 0;
}
