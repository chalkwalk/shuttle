// Host test of the reverb module (modules/reverb, vendored MIT C++): mix 0 passes the input
// through; an impulse leaves a stereo tail (left and right differ) that decays, longer for a
// longer time setting, and nothing goes non-finite.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"

extern "C" const mod_desc module_desc;

static uint32_t millis() { return 0; }
static void logline(const char *s) { puts(s); }
static const mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: reverb: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static float l[48000 * 4], r[48000 * 4];

// An impulse, then n frames; the RMS of the left from t0 to t1 seconds.
static float tail(float time, float t0, float t1, float *lr_diff)
{
    const mod_desc &d = module_desc;
    void *m = calloc(1, d.state_size);
    const unsigned n = 48000 * 4;
    double e = 0, diff = 0;
    d.create(m, &host);
    d.set_param(m, 0, 50.0f);
    d.set_param(m, 1, time);
    memset(l, 0, sizeof l);
    memset(r, 0, sizeof r);
    l[100] = r[100] = 1.0f;
    for (unsigned i = 0; i < n; i += MOD_BLOCK)
        d.process(m, l + i, r + i, MOD_BLOCK);
    for (unsigned i = 0; i < n; i++)
        CHECK(isfinite(l[i]) && isfinite(r[i]) && fabsf(l[i]) < 2 && fabsf(r[i]) < 2, "%g at %u", l[i], i);
    for (unsigned i = (unsigned)(t0 * 48000); i < (unsigned)(t1 * 48000); i++) {
        e += l[i] * l[i];
        diff += fabsf(l[i] - r[i]);
    }
    *lr_diff = diff;
    free(m);
    return sqrt(e / ((t1 - t0) * 48000));
}

// the level of frequency hz in x[0 .. n) (Goertzel), as an RMS
static float tone(const float *x, unsigned n, float hz)
{
    float c = 2 * cosf(6.2831853f * hz / 48000), s1 = 0, s2 = 0;
    for (unsigned i = 0; i < n; i++) {
        float s0 = x[i] + c * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return sqrtf(s1 * s1 + s2 * s2 - c * s1 * s2) * 1.4142f / n;
}

static float rms(const float *x, unsigned n)
{
    double e = 0;
    for (unsigned i = 0; i < n; i++)
        e += x[i] * x[i];
    return sqrt(e / n);
}

static uint32_t rnd = 1;
static float noise() { rnd = rnd * 1664525u + 1013904223u; return (float)(int32_t)rnd / 2147483648.0f; }

// fully wet, shimmer sh: a 220 Hz tone for 0.5 s then silence, 4 s into l/r
static void *shim_run(float sh)
{
    const mod_desc &d = module_desc;
    void *m = calloc(1, d.state_size);
    d.create(m, &host);
    d.set_param(m, 0, 100.0f), d.set_param(m, 1, 85.0f), d.set_param(m, 5, sh);
    for (unsigned i = 0; i < 48000 * 4; i++)
        l[i] = r[i] = i < 24000 ? 0.3f * sinf(6.2831853f * 220 * i / 48000) : 0;
    for (unsigned i = 0; i < 48000 * 4; i += MOD_BLOCK)
        d.process(m, l + i, r + i, MOD_BLOCK);
    return m;
}

int main()
{
    const mod_desc &d = module_desc;
    void *m = calloc(1, d.state_size);
    float diff;
    d.create(m, &host);
    d.set_param(m, 0, 0.0f);                    // mix 0: dry
    for (unsigned i = 0; i < 4800; i++)
        l[i] = r[i] = sinf(i * 0.05f) * 0.5f;
    for (unsigned i = 0; i < 4800; i += MOD_BLOCK)
        d.process(m, l + i, r + i, MOD_BLOCK);
    for (unsigned i = 0; i < 4800; i++)
        CHECK(l[i] == sinf(i * 0.05f) * 0.5f, "mix 0 changes the input at %u", i);
    free(m);

    float early = tail(70, 0.05f, 0.3f, &diff), late = tail(70, 2.5f, 3.0f, &diff);
    float early_d;
    tail(70, 0.05f, 0.3f, &early_d);
    float long_late = tail(100, 2.5f, 3.0f, &diff), short_late = tail(0, 2.5f, 3.0f, &diff);
    printf("reverb: rms 0.05-0.3 s %.5f, 2.5-3 s %.6f (time 0: %.7f, 100: %.6f)\n",
           early, late, short_late, long_late);
    CHECK(early > 1e-3f, "no tail after an impulse (%g)", early);
    CHECK(early_d > 1e-2f, "the tail is mono");
    CHECK(late < early / 10, "the tail does not decay (%g, then %g)", early, late);
    CHECK(long_late > short_late, "a longer time does not ring longer");
    {   // shimmer: the tail climbs: an octave and two up are there with it, not without
        const unsigned a = 48000 * 3 / 2, n = 48000;
        free(shim_run(0));
        float o0 = tone(l + a, n, 220), u0 = tone(l + a, n, 440), v0 = tone(l + a, n, 880);
        free(shim_run(70));
        float o1 = tone(l + a, n, 220), u1 = tone(l + a, n, 440), v1 = tone(l + a, n, 880);
        printf("reverb: shimmer 0: 220 %.5f 440 %.5f 880 %.5f; 70: %.5f %.5f %.5f\n", o0, u0, v0, o1, u1, v1);
        CHECK(u1 > 10 * u0 && u1 > 0.1f * o1, "shimmer: no octave up (%g, without %g; the note %g)", u1, u0, o1);
        CHECK(v1 > 10 * v0, "shimmer: no second octave (%g, without %g)", v1, v0);
    }
    {   // not metallic (2026-11-25): the impulse response's echoes in 20-150 ms are dense (the
        // normalized echo density of Abel and Huang, 1 for noise; rings' one-point output 0.55);
        // softer, darker than the old (the tail's first difference over itself, a brightness: the
        // old 0.729, now about 0.43, as the user asked) but not dull (over half the old's); the
        // level to 1 s of noise -17.9 dB (the old -15.4: matched on music, a shorter tail of fewer
        // highs reads lower on noise)
        const mod_desc &d = module_desc;
        void *m = calloc(1, d.state_size);
        const unsigned n = 48000 * 2;
        d.create(m, &host);
        d.set_param(m, 0, 100.0f);
        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        l[0] = r[0] = 1.0f;
        for (unsigned i = 0; i < n; i += MOD_BLOCK)
            d.process(m, l + i, r + i, MOD_BLOCK);
        double ned = 0, e = 0, de = 0;
        int nw = 0;
        for (const float *x = l; x; x = x == l ? r : 0)
            for (unsigned s = 960; s + 960 <= 7200; s += 480, nw++) {
                float sd = rms(x + s, 960);
                int k = 0;
                for (unsigned i = s; i < s + 960; i++)
                    k += fabsf(x[i]) > sd;
                ned += k / 960.0 / 0.3173;
            }
        ned /= nw;
        for (unsigned i = 14400; i < 62400; i++)
            e += l[i] * l[i], de += (l[i] - l[i - 1]) * (l[i] - l[i - 1]);
        float bright = sqrt(de / e);
        free(m);
        m = calloc(1, d.state_size);
        d.create(m, &host);
        d.set_param(m, 0, 100.0f);
        rnd = 1;
        for (unsigned i = 0; i < 48000; i++)
            l[i] = r[i] = 0.3f * noise();
        for (unsigned i = 0; i < 48000; i += MOD_BLOCK)
            d.process(m, l + i, r + i, MOD_BLOCK);
        float lv = 10 * log10f(rms(l + 24000, 24000) * rms(l + 24000, 24000) + rms(r + 24000, 24000) * rms(r + 24000, 24000));
        free(m);
        printf("reverb: echo density %.2f (noise 1), brightness %.3f (the old 0.729), level %.2f dB (want -17.9)\n",
               ned, bright, lv);
        CHECK(ned > 0.7, "sparse echoes: density %.2f", ned);
        CHECK(bright > 0.5f * 0.729f && bright < 0.8f * 0.729f, "brightness %.3f (the old 0.729)", bright);
        CHECK(fabsf(lv + 17.9f) < 1, "level %.2f dB (want -17.9)", lv);
    }
    {   // the pre-delay: at its default 25 ms nothing comes out before it, at 0 the tail starts sooner
        const mod_desc &d = module_desc;
        unsigned first[2];
        for (unsigned k = 0; k < 2; k++) {
            void *m = calloc(1, d.state_size);
            d.create(m, &host);
            d.set_param(m, 0, 100.0f);
            if (k)
                d.set_param(m, 7, 0.0f);
            memset(l, 0, sizeof l), memset(r, 0, sizeof r);
            l[0] = r[0] = 1.0f;
            for (unsigned i = 0; i < 9600; i += MOD_BLOCK)
                d.process(m, l + i, r + i, MOD_BLOCK);
            first[k] = 0;
            while (first[k] < 9600 && fabsf(l[first[k]]) < 1e-6f && fabsf(r[first[k]]) < 1e-6f)
                first[k]++;
            free(m);
        }
        printf("reverb: pre-delay 25 ms: the first sound at %u frames; 0 ms: at %u\n", first[0], first[1]);
        CHECK(!strcmp(d.params[7].name, "predelay") && d.params[7].def == 25, "no predelay knob at 25");
        CHECK(first[0] >= 1200 && first[1] + 1200 == first[0], "pre-delay: %u and %u frames", first[0], first[1]);
    }
    {   // the most of everything, noise for 10 s: bounded; then freeze: it holds, and what is
        // played after doesn't go in; it doesn't grow
        const mod_desc &d = module_desc;
        void *m = calloc(1, d.state_size);
        static float bl[48000 * 30], br[48000 * 30];
        const unsigned n = 48000 * 30;
        d.create(m, &host);
        d.set_param(m, 0, 100.0f), d.set_param(m, 1, 100.0f), d.set_param(m, 2, 0.0f);
        d.set_param(m, 4, 100.0f), d.set_param(m, 5, 100.0f);
        for (unsigned i = 0; i < n; i++)
            bl[i] = br[i] = i < 48000 * 10 ? 0.5f * noise() : i < 48000 * 12 ? 0 : 0.5f * noise();
        for (unsigned i = 0; i < n; i += MOD_BLOCK) {
            if (i == 48000 * 11)
                d.set_param(m, 6, 1.0f);    // frozen in the silence's first second
            d.process(m, bl + i, br + i, MOD_BLOCK);
        }
        float peak = 0;
        for (unsigned i = 0; i < n; i++) {
            CHECK(isfinite(bl[i]) && isfinite(br[i]), "not finite at %u", i);
            peak = fmaxf(peak, fmaxf(fabsf(bl[i]), fabsf(br[i])));
        }
        float loud = rms(bl + 48000 * 8, 48000 * 2), held = rms(bl + 48000 * 12, 48000), late = rms(bl + 48000 * 28, 48000 * 2);
        printf("reverb: all up, noise: rms %.3f, peak %.3f; frozen: %.4f at 12 s, %.4f at 28 s under noise\n",
               loud, peak, held, late);
        // (the loop's lines are clipped at 1 and the output is 0.97 x seven taps: never past 6.8;
        // the old, one point a side and 16-bit lines, peaked 3.4 here)
        CHECK(peak < 6.8f && loud < 1.5f, "all up: it runs away (peak %g, rms %g)", peak, loud);
        CHECK(held > 0.01f, "freeze: nothing held (%g)", held);
        CHECK(late < 1.5f * held && late > held / 4, "freeze: the hold moves under new input (%g, then %g)", held, late);
        free(m);
    }
    puts("PASS: reverb module: dry at mix 0, a stereo tail that decays, longer with time, shimmer, freeze");
    return 0;
}
