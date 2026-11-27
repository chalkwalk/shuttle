/* Host test of modules/blow: five blown pipes (sax, trumpet, whistle, recorder, pan pipes) in
 * tune over their ranges, speaking promptly, the pan pipe hollow (odd harmonics); velocity as
 * breath; bounded everywhere; one player at one voice (slurs, scoops, back to the held note);
 * the automatic expression (delayed vibrato, swell, drift); MPE pressure and timbre, CC 2. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/blow/blow.c"

static unsigned fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: blow: " __VA_ARGS__); puts(""); } } while (0)
#define N               (4 * MOD_RATE)

static struct state s;
static float L[N], R[N];
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, 0, 12345 };
static unsigned bad_samples;
static float limit = 1.0f;                  /* a voice's bound (a chord's: one a voice) */

static void fresh(unsigned model)
{
    memset(&s, 0, sizeof s);
    if (!module_desc.create(&s, &host))
        printf("FAIL: blow: create\n"), exit(1);
    module_desc.set_param(&s, P_MODEL, (float)model);
}
static void set(unsigned i, float v) { module_desc.set_param(&s, i, v); }
static void on(unsigned n, unsigned v) { module_desc.note_on(&s, n, v); }
static void off(unsigned n) { module_desc.note_off(&s, n); }
/* n frames from frame a of L, R (whole blocks), each finite and under 1.0 */
static void run_at(unsigned a, unsigned n)
{
    unsigned i;
    for (i = a; i < a + n; i += MOD_BLOCK)
        module_desc.render(&s, L + i, R + i, MOD_BLOCK);
    for (i = a; i < a + n; i++)
        if (!isfinite(L[i]) || !isfinite(R[i]) || fabsf(L[i]) >= limit || fabsf(R[i]) >= limit)
            bad_samples++;
}
static void run(unsigned n) { run_at(0, n); }
static float rms(unsigned a, unsigned n)
{
    double q = 0;
    unsigned i;
    for (i = a; i < a + n; i++)
        q += L[i] * L[i];
    return sqrtf((float)(q / n));
}
static float db(float x) { return 20 * log10f(x + 1e-12f); }
static float goertzel(float f, unsigned a, unsigned n)   /* dB, Hann window */
{
    double w = 2 * cos(2 * M_PI * f / MOD_RATE), s0, s1 = 0, s2 = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        s0 = L[a + i] * (0.5 - 0.5 * cos(2 * M_PI * i / n)) + w * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 10 * log10f((float)(s1 * s1 + s2 * s2 - w * s1 * s2) + 1e-20f);
}
/* the pitch near f (within a fifth), Hz: the normalised autocorrelation's peak near the period,
 * then near as many whole periods as fit in 1600 frames (a parabola's bias on one peak, up to a
 * fifth of a frame, shrinks by that many), over n frames from a */
static double ac(unsigned a, unsigned n, int k)
{
    double xy = 0, xx = 0, yy = 0;
    unsigned i;
    for (i = a; i < a + n; i++)
        xy += L[i] * L[i + k], xx += L[i] * L[i], yy += L[i + k] * L[i + k];
    return xy / sqrt(xx * yy + 1e-30);
}
static float pitch(float f, unsigned a, unsigned n)
{
    int lo = (int)(MOD_RATE / (f * 1.5f)), hi = (int)(MOD_RATE / (f / 1.5f)) + 1, k, best = lo, mult;
    double bv = -2, y0, y1, y2, d, p, per;
    for (k = lo; k <= hi; k++) {
        double c = ac(a, n, k);
        if (c > bv)
            bv = c, best = k;
    }
    y0 = ac(a, n, best - 1), y1 = bv, y2 = ac(a, n, best + 1), d = y0 - 2 * y1 + y2;
    per = best + (d != 0 ? 0.5 * (y0 - y2) / d : 0);
    mult = (int)(1600 / per);
    if (mult < 1)
        mult = 1;
    lo = (int)(mult * per) - 3, hi = (int)(mult * per) + 4, bv = -2;
    for (k = lo; k <= hi; k++) {
        double c = ac(a, n, k);
        if (c > bv)
            bv = c, best = k;
    }
    y0 = ac(a, n, best - 1), y1 = bv, y2 = ac(a, n, best + 1), d = y0 - 2 * y1 + y2;
    p = d != 0 ? 0.5 * (y0 - y2) / d : 0;
    per = (best + p) / mult;
    return (float)(MOD_RATE / per);
}
static float t_hz(unsigned n) { return 440.0f * powf(2.0f, ((int)n - 69) / 12.0f); }
static float cents(float got, float want) { return 1200.0f * log2f(got / want); }

/* brightness: the RMS of the slope against the RMS (higher with more high partials) */
static float brightness(unsigned a, unsigned n)
{
    double q = 0, d = 0;
    unsigned i;
    for (i = a + 1; i < a + n; i++)
        q += L[i] * L[i], d += (L[i] - L[i - 1]) * (L[i] - L[i - 1]);
    return sqrtf((float)(d / (q + 1e-30)));
}

static const char *const names[5] = { "sax", "trumpet", "whistle", "recorder", "panpipe" };
static const unsigned lo_n[5] = { 49, 52, 74, 72, 60 }, hi_n[5] = { 80, 82, 98, 96, 88 };

int main(void)
{
    unsigned m, n;
    {   /* in tune: every 3 semitones over each model's range (no vibrato, no drift: expr 0) */
        for (m = 0; m < 5; m++) {
            float worst = 0;
            unsigned wn = 0;
            for (n = lo_n[m]; n <= hi_n[m]; n += 3) {
                float c;
                fresh(m), set(P_EXPR, 0), set(P_VIBRATO, 0);
                on(n, 100);
                run(MOD_RATE * 6 / 10 + 8192);
                c = cents(pitch(t_hz(n), MOD_RATE * 3 / 10, 4096), t_hz(n));
                if (fabsf(c) > fabsf(worst))
                    worst = c, wn = n;
            }
            CHECK(fabsf(worst) <= 5.0f, "%s out of tune: %+.1f cents at note %u", names[m], worst, wn);
        }
    }
    {   /* speaks: within 60 ms at the range's middle */
        for (m = 0; m < 5; m++) {
            fresh(m);
            on((lo_n[m] + hi_n[m]) / 2, 100);
            run(MOD_RATE / 4);
            CHECK(rms(MOD_RATE * 40 / 1000, MOD_RATE * 20 / 1000) > 0.02f, "%s does not speak by 60 ms (rms %.4f)",
                  names[m], rms(MOD_RATE * 40 / 1000, MOD_RATE * 20 / 1000));
        }
    }
    {   /* the pan pipe is a stopped pipe: its 2nd harmonic 30 dB under the 1st (a recorder's not) */
        float f = t_hz(74), h1, h2, h3;
        fresh(4), set(P_EXPR, 0), set(P_VIBRATO, 0);
        on(74, 100);
        run(MOD_RATE);
        h1 = goertzel(f, MOD_RATE / 2, 8192), h2 = goertzel(2 * f, MOD_RATE / 2, 8192), h3 = goertzel(3 * f, MOD_RATE / 2, 8192);
        CHECK(h2 < h1 - 30, "panpipe not hollow: h1 %.1f h2 %.1f h3 %.1f dB", h1, h2, h3);
    }
    {   /* velocity is breath: harder, at least 6 dB louder and brighter */
        for (m = 0; m < 5; m++) {
            unsigned nn = (lo_n[m] + hi_n[m]) / 2;
            float r1, r2, b1, b2;
            fresh(m), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0);
            on(nn, 40), run(MOD_RATE / 2);
            r1 = rms(MOD_RATE / 4, 8192), b1 = brightness(MOD_RATE / 4, 8192);
            fresh(m), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0);
            on(nn, 120), run(MOD_RATE / 2);
            r2 = rms(MOD_RATE / 4, 8192), b2 = brightness(MOD_RATE / 4, 8192);
            CHECK(db(r2) - db(r1) >= 6.0f && b2 > b1 * 1.05f, "%s velocity 40 to 120: %+.1f dB, brightness %.3f to %.3f",
                  names[m], db(r2) - db(r1), b1, b2);
        }
    }
    {   /* silent after: a release; the same note twice, released once; 16 fast notes */
        unsigned j;
        for (m = 0; m < 5; m++) {
            unsigned nn = (lo_n[m] + hi_n[m]) / 2;
            fresh(m);
            on(nn, 100), run(MOD_RATE / 4), off(nn), run(MOD_RATE / 2);
            CHECK(rms(MOD_RATE / 2 - 4800, 4800) < 1e-4f, "%s not silent 0.5 s after its release (%g)", names[m],
                  rms(MOD_RATE / 2 - 4800, 4800));
            fresh(m);
            on(nn, 100), run(4800), on(nn, 90), run(4800), off(nn), run(MOD_RATE / 2);
            CHECK(rms(MOD_RATE / 2 - 4800, 4800) < 1e-4f, "%s: the same note twice, released once: still sounding", names[m]);
            fresh(m);
            for (j = 0; j < 16; j++)
                on(nn + j % 5, 100), run(1408), off(nn + j % 5);
            run(MOD_RATE / 2);
            CHECK(rms(MOD_RATE / 2 - 4800, 4800) < 1e-4f, "%s: 16 fast notes left one sounding", names[m]);
        }
    }
    {   /* extremes: notes 0 and 127, velocities 1 and 127, breath, tone, noise at their ends */
        unsigned nn[2] = { 0, 127 }, vv[2] = { 1, 127 }, j, k, e;
        for (m = 0; m < 5; m++)
            for (e = 0; e < 8; e++) {
                fresh(m);
                set(P_BREATH, e & 1 ? 100 : 0), set(P_TONE, e & 2 ? 100 : 0), set(P_NOISE, e & 4 ? 100 : 0);
                for (j = 0; j < 2; j++)
                    for (k = 0; k < 2; k++)
                        on(nn[j], vv[k]), run(9600), off(nn[j]);
                run(9600);
            }
    }
    {   /* a chord of 4, then the model through all five and voices 1, while held: bounded (by 4:
         * four voices may sum past full scale; Shuttle's master limits the mix) */
        unsigned j;
        limit = 4.0f;
        fresh(0);
        on(60, 100), on(64, 100), on(67, 100), on(71, 100);
        for (j = 0; j < 5; j++)
            run(9600), set(P_MODEL, (float)j);
        module_desc.voices(&s, 1);
        run(9600), on(72, 110), run(9600);
        limit = 1.0f;
    }
    {   /* one voice, sax: an overlapping note slurs: no dip under 60 % of the held level (5 ms
         * windows), at the new pitch within glide + 20 ms */
        unsigned a = MOD_RATE / 2, j;
        float held, lo = 1, c;
        fresh(0), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0), set(P_SCOOP, 0), set(P_GLIDE, 60);
        module_desc.voices(&s, 1);
        on(60, 100), run_at(0, a);
        held = rms(a - 4800, 4800);
        on(64, 100), off(60), run_at(a, MOD_RATE / 2);
        for (j = 0; j < 20; j++)
            lo = fminf(lo, rms(a + j * 240, 240) / held);
        c = cents(pitch(t_hz(64), a + MOD_RATE * 80 / 1000, 960), t_hz(64));
        CHECK(lo > 0.6f, "a slur dipped to %.0f %% of the held level", lo * 100);
        CHECK(fabsf(c) < 10, "a slur not at its pitch 80 ms on (%+.0f cents)", c);
        /* detached: 60 off, 20 ms, 64 on: a new tongue, a dip under 30 % */
        fresh(0), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0), set(P_SCOOP, 0);
        module_desc.voices(&s, 1);
        on(60, 100), run_at(0, a), held = rms(a - 4800, 4800);
        off(60), run_at(a, 960), on(64, 100), run_at(a + 960, MOD_RATE / 4);
        for (j = 0, lo = 1; j < 10; j++)
            lo = fminf(lo, rms(a + j * 240, 240) / held);
        CHECK(lo < 0.3f, "a detached note not tongued again (the level only fell to %.0f %%)", lo * 100);
        /* back to the held note: 60 held, 67 on, 67 off: 60's pitch within glide + 20 ms, no gap */
        fresh(0), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0), set(P_SCOOP, 0), set(P_GLIDE, 60);
        module_desc.voices(&s, 1);
        on(60, 100), run_at(0, a), held = rms(a - 4800, 4800);
        on(67, 100), run_at(a, 9600), off(67), run_at(a + 9600, MOD_RATE / 2);
        for (j = 0, lo = 1; j < 40; j++)
            lo = fminf(lo, rms(a + 9600 + j * 240, 240) / held);
        c = cents(pitch(t_hz(60), a + 9600 + MOD_RATE * 80 / 1000, 960), t_hz(60));
        CHECK(lo > 0.5f && fabsf(c) < 10, "back to the held note: level down to %.0f %%, %+.0f cents", lo * 100, c);
    }
    {   /* a leap up of 7 on the sax scoops (glide 0): some 10 ms window in the first 40 ms 20 cents
         * or more flat; scoop 0, or a step of 2: none 10 cents flat */
        unsigned a = MOD_RATE / 2, j, sc, up;
        float worst[2][2];
        for (sc = 0; sc < 2; sc++)
            for (up = 0; up < 2; up++) {
                unsigned to = up ? 67 : 62;
                fresh(0), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0), set(P_GLIDE, 0), set(P_SCOOP, sc ? 100 : 0);
                module_desc.voices(&s, 1);
                on(60, 100), run_at(0, a), on(to, 100), off(60), run_at(a, MOD_RATE / 4);
                worst[sc][up] = 0;
                for (j = 0; j < 4; j++)
                    worst[sc][up] = fminf(worst[sc][up], cents(pitch(t_hz(to), a + j * 480, 480), t_hz(to)));
            }
        CHECK(worst[1][1] < -20, "a leap of 7 with scoop 100: not scooped (%+.0f cents at most flat)", worst[1][1]);
        CHECK(worst[0][1] > -10 && worst[1][0] > -10, "scooped where it should not be: scoop 0 %+.0f, a step of 2 %+.0f",
              worst[0][1], worst[1][0]);
    }
    {   /* eight voices: two notes, both pitches */
        float h1, h2;
        limit = 2.0f;                       /* (two voices) */
        fresh(0), set(P_EXPR, 0), set(P_VIBRATO, 0), set(P_NOISE, 0);
        on(60, 100), on(67, 100), run(MOD_RATE);
        limit = 1.0f;
        h1 = goertzel(t_hz(60), MOD_RATE / 2, 8192), h2 = goertzel(t_hz(67), MOD_RATE / 2, 8192);
        CHECK(fabsf(h1 - h2) < 6, "two voices: 60 at %.1f dB, 67 at %.1f", h1, h2);
    }
    {   /* a held note's vibrato comes late: steady (under 4 cents peak to peak in 20 ms windows)
         * in 0.1-0.3 s, over 10 cents peak to peak in 1.2-2.0 s; expr 0: steady throughout */
        unsigned e, j;
        for (e = 0; e < 2; e++) {
            float lo1 = 1e9f, hi1 = -1e9f, lo2 = 1e9f, hi2 = -1e9f, c;
            fresh(0), set(P_NOISE, 0), set(P_EXPR, e ? 70 : 0);
            on(64, 100), run(2 * MOD_RATE + 4096);
            for (j = 0; j < 10; j++) {
                c = cents(pitch(t_hz(64), MOD_RATE / 10 + j * 960, 960), t_hz(64));
                lo1 = fminf(lo1, c), hi1 = fmaxf(hi1, c);
            }
            for (j = 0; j < 40; j++) {
                c = cents(pitch(t_hz(64), MOD_RATE * 12 / 10 + j * 960, 960), t_hz(64));
                lo2 = fminf(lo2, c), hi2 = fmaxf(hi2, c);
            }
            CHECK(hi1 - lo1 < 4, "expr %u: vibrato from the start (%.1f cents p-p in 0.1-0.3 s)", e ? 70 : 0, hi1 - lo1);
            if (e)
                CHECK(hi2 - lo2 > 10, "no vibrato on a long note (%.1f cents p-p in 1.2-2.0 s)", hi2 - lo2);
            else
                CHECK(hi2 - lo2 < 4, "expr 0: vibrato all the same (%.1f cents p-p)", hi2 - lo2);
        }
    }
    {   /* a long note swells: 1 dB or more from 0.3 s to 1.5 s; expr 0: within 0.5 dB */
        float d0, d1;
        fresh(1), set(P_NOISE, 0), set(P_VIBRATO, 0);
        on(64, 100), run(2 * MOD_RATE);
        d1 = db(rms(MOD_RATE * 3 / 2, 4800)) - db(rms(MOD_RATE * 3 / 10, 4800));
        fresh(1), set(P_NOISE, 0), set(P_VIBRATO, 0), set(P_EXPR, 0);
        on(64, 100), run(2 * MOD_RATE);
        d0 = db(rms(MOD_RATE * 3 / 2, 4800)) - db(rms(MOD_RATE * 3 / 10, 4800));
        CHECK(d1 >= 1.0f && fabsf(d0) < 0.5f, "swell: %+.1f dB (expr 0: %+.1f)", d1, d0);
    }
    {   /* drift: the same note twice is not the same (noise 0); expr 0: it is */
        unsigned e, j;
        for (e = 0; e < 2; e++) {
            double d = 0;
            fresh(2), set(P_NOISE, 0), set(P_VIBRATO, 0), set(P_EXPR, e ? 70 : 0);
            on(80, 100), run_at(0, MOD_RATE / 2), off(80), run_at(MOD_RATE / 2, MOD_RATE / 2);
            on(80, 100), run_at(MOD_RATE, MOD_RATE / 2);
            for (j = 0; j < MOD_RATE / 2; j++)
                d += fabsf(L[j] - L[MOD_RATE + j]);
            d /= MOD_RATE / 2;
            if (e)
                CHECK(d > 1e-3, "drift: two strikes alike (%g)", d);
            else
                CHECK(d < 1e-5, "expr 0: two strikes differ (%g)", d);
        }
    }
    {   /* a loud jet note chiffs: its first 30 ms brighter than it settles */
        float b0, b1;
        fresh(3), set(P_NOISE, 0), set(P_EXPR, 70);
        on(90, 120), run(MOD_RATE / 2);
        b0 = brightness(240, 1200), b1 = brightness(MOD_RATE / 4, 4800);
        CHECK(b0 > 1.2f * b1, "no chiff: the attack's brightness %.3f, settled %.3f", b0, b1);
    }
    {   /* MPE pressure takes over a note's breath; struck again, the velocity's again */
        float r0, r1, r2;
        fresh(0), set(P_NOISE, 0), set(P_EXPR, 0), set(P_VIBRATO, 0);
        on(64, 120), run_at(0, MOD_RATE / 2), r0 = rms(MOD_RATE / 4, 4800);
        module_desc.expr(&s, 64, MOD_X_PRESSURE, 0.1f), run_at(MOD_RATE / 2, MOD_RATE / 2);
        r1 = rms(MOD_RATE * 3 / 4, 4800);
        off(64), run_at(MOD_RATE, MOD_RATE / 4), on(64, 120), run_at(MOD_RATE * 5 / 4, MOD_RATE / 2);
        r2 = rms(MOD_RATE * 3 / 2, 4800);
        CHECK(db(r0) - db(r1) >= 6 && fabsf(db(r2) - db(r0)) < 1.5f, "pressure: %.1f dB to %.1f, struck again %.1f",
              db(r0), db(r1), db(r2));
    }
    {   /* CC 2 is breath: at 20, 6 dB or more under 127 */
        float r0, r1;
        fresh(0), set(P_NOISE, 0), set(P_EXPR, 0), set(P_VIBRATO, 0);
        module_desc.cc(&s, 2, 127), on(64, 100), run_at(0, MOD_RATE / 2), r0 = rms(MOD_RATE / 4, 4800);
        module_desc.cc(&s, 2, 20), run_at(MOD_RATE / 2, MOD_RATE / 2), r1 = rms(MOD_RATE * 3 / 4, 4800);
        CHECK(db(r0) - db(r1) >= 6, "CC 2: 127 %.1f dB, 20 %.1f", db(r0), db(r1));
    }
    {   /* timbre (MPE Y, CC 74) brightens; bend moves the pitch */
        float b0, b1, c;
        fresh(1), set(P_NOISE, 0), set(P_EXPR, 0), set(P_VIBRATO, 0);
        on(64, 100), run(MOD_RATE / 2), b0 = brightness(MOD_RATE / 4, 4800);
        fresh(1), set(P_NOISE, 0), set(P_EXPR, 0), set(P_VIBRATO, 0);
        module_desc.expr(&s, -1, MOD_X_TIMBRE, 1.0f);
        on(64, 100), run(MOD_RATE / 2), b1 = brightness(MOD_RATE / 4, 4800);
        CHECK(b1 > 1.1f * b0, "timbre 1: brightness %.3f, 0: %.3f", b1, b0);
        fresh(1), set(P_NOISE, 0), set(P_EXPR, 0), set(P_VIBRATO, 0);
        on(64, 100), module_desc.expr(&s, 64, MOD_X_BEND, 2.0f), run(MOD_RATE / 2);
        c = cents(pitch(t_hz(66), MOD_RATE / 4, 4096), t_hz(66));
        CHECK(fabsf(c) < 5, "bend +2: %+.1f cents off 66", c);
    }
    CHECK(!bad_samples, "%u samples not finite or over 1.0", bad_samples);
    if (fails)
        printf("FAIL: blow: %u of %u checks\n", fails, checks);
    else
        printf("PASS: blow: five pipes in tune and speaking, the pan pipe hollow, velocity as breath, silent after, bounded at every extreme, one player (slurs, a new tongue, back to the held note, scoops), two voices, a late vibrato, a swell, drift, chiff, MPE pressure, CC 2, timbre and bend (%u checks)\n", checks);
    return fails != 0;
}
