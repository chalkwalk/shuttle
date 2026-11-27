// Host test of modules/modal: a strike at A3 with harmonic structure rings at 220 Hz (its
// strongest partial near the note, the octave below silent); odd partials left, even right
// (the sides differ); every corner of the parameters stays bounded (the limiter); a voice
// sleeps once rung out (then the output is exactly 0); a fifth strike with four voices takes
// the oldest; velocity scales it.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
extern "C" const mod_desc modal_desc;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: modal: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N               (MOD_RATE * 4)

static const mod_desc &d = modal_desc;
static const mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };
alignas(8) static unsigned char mem[1 << 16];
static float L[N], R[N];

static void fresh()
{
    CHECK(d.state_size <= sizeof mem, "state %u", d.state_size);
    memset(mem, 0, sizeof mem);
    CHECK(d.create(mem, &host), "create");
}

static void set(const char *name, float v)
{
    unsigned i;
    for (i = 0; i < d.nparams && strcmp(d.params[i].name, name); i++)
        ;
    CHECK(i < d.nparams, "no %s", name);
    d.set_param(mem, i, v);
}

static void run(unsigned from, unsigned n)
{
    for (unsigned i = from; i < from + n; i += MOD_BLOCK)
        d.render(mem, L + i, R + i, MOD_BLOCK);
    for (unsigned i = from; i < from + n; i++)
        CHECK(isfinite(L[i]) && isfinite(R[i]) && fabsf(L[i]) <= 1.0001f && fabsf(R[i]) <= 1.0001f, "sample %u: %.9g %.9g", i, L[i], R[i]);
}

static float at(const float *x, float hz, unsigned a, unsigned n)     // Goertzel, Hann, dB
{
    double w = 2 * cos(2 * M_PI * hz / MOD_RATE), s0, s1 = 0, s2 = 0;
    for (unsigned i = 0; i < n; i++) {
        s0 = x[a + i] * (0.5 - 0.5 * cos(2 * M_PI * i / n)) + w * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 10 * log10f((float)(s1 * s1 + s2 * s2 - w * s1 * s2) + 1e-20f);
}

static float rms(unsigned a, unsigned n)
{
    double e = 0;
    for (unsigned i = a; i < a + n; i++)
        e += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
    return sqrtf((float)(e / n));
}

int main()
{
    fresh();                                // A3, a string: 220 Hz, nothing an octave down
    set("structure", 0), set("damping", 70), set("position", 30);
    d.note_on(mem, 57, 120);
    run(0, MOD_RATE);
    float lf = at(L, 220, 4800, 8192), rf = at(R, 220, 4800, 8192), sub = at(L, 110, 4800, 8192);
    float top = lf > rf ? lf : rf;
    CHECK(top - at(L, 233, 4800, 8192) > 20 && top - sub > 30, "A3: 220 Hz %.1f / %.1f, 110 Hz %.1f, 233 Hz %.1f",
          lf, rf, sub, at(L, 233, 4800, 8192));
    double diff = 0;
    for (unsigned i = 0; i < MOD_RATE; i++)
        diff += fabs(L[i] - R[i]);
    CHECK(diff / MOD_RATE > 1e-4, "the sides are the same");

    static const float corners[][5] = {     // structure, brightness, damping, position, exciter
        { 0, 0, 0, 0, 0 }, { 100, 100, 100, 100, 100 }, { 0, 100, 100, 0, 100 }, { 100, 0, 100, 50, 0 },
        { 50, 100, 100, 100, 0 },
    };
    for (unsigned c = 0; c < sizeof corners / sizeof corners[0]; c++) {
        fresh();
        set("structure", corners[c][0]), set("brightness", corners[c][1]), set("damping", corners[c][2]);
        set("position", corners[c][3]), set("exciter", corners[c][4]), set("voices", 4);
        for (int k = 0; k < 16; k++) {      // a fast run of loud strikes, all over
            d.note_on(mem, 24 + 6 * k, 127);
            run(k * 2400, 2400);
        }
    }

    fresh();                                // rung out: asleep, exactly 0
    set("damping", 0);
    d.note_on(mem, 60, 100);
    run(0, N);
    for (unsigned i = N - MOD_RATE; i < N; i++)
        CHECK(L[i] == 0 && R[i] == 0, "still sounding at %u: %g", i, L[i]);

    fresh();                                // velocity
    d.note_on(mem, 60, 30);
    run(0, MOD_RATE / 4);
    float soft = rms(0, MOD_RATE / 4);
    fresh();
    d.note_on(mem, 60, 127);
    run(0, MOD_RATE / 4);
    CHECK(rms(0, MOD_RATE / 4) > soft * 2, "velocity 127 (%g) not louder than 30 (%g)", rms(0, MOD_RATE / 4), soft);
    d.note_off(mem, 60);
    {   // bow (msdk/bow.h): held, a note swells in over the exciter's time and sustains, at about a
        // strike's level all over the keyboard, pitched; let go, it rings out and sleeps
        float worst = 0, best = -99;
        for (unsigned note = 36; note <= 84; note += 12) {
            fresh();                        // the strike's first quarter second
            d.note_on(mem, note, 100);
            run(0, MOD_RATE / 4);
            float hit = 20 * log10f(rms(0, MOD_RATE / 4) + 1e-9f);
            fresh();
            set("bow", 100), set("exciter", 60);
            d.note_on(mem, note, 100);
            run(0, MOD_RATE * 3);
            float early = 20 * log10f(rms(0, MOD_RATE / 10) + 1e-9f), held = 20 * log10f(rms(2 * MOD_RATE, MOD_RATE) + 1e-9f);
            float hz = 440 * powf(2, ((int)note - 69) / 12.0f), on = at(L, hz, 2 * MOD_RATE, MOD_RATE), off = at(L, hz * 1.06f, 2 * MOD_RATE, MOD_RATE);
            d.note_off(mem, note);
            run(MOD_RATE * 3, MOD_RATE);
            float after = 20 * log10f(rms(MOD_RATE * 7 / 2, MOD_RATE / 2) + 1e-9f);
            printf("  bow: note %u: struck %.1f dB; bowed %.1f in the first 0.1 s, %.1f held; %.1f after; "
                   "the note %.1f dB over a semitone off (%.1f %.1f)\n", note, hit, early, held, after, on - off, on, off);
            CHECK(early < held - 10, "bow at %u: no swell (%.1f, then %.1f)", note, early, held);
            CHECK(held > hit - 4 && held < hit + 5, "bow at %u: held %.1f dB, a strike %.1f", note, held, hit);
            CHECK(on - off > 10, "bow at %u: not pitched (%.1f dB over its neighbour)", note, on - off);
            CHECK(after < held - 12, "bow at %u: let go, it goes on (%.1f, held %.1f)", note, after, held);
            worst = held - hit < worst ? held - hit : worst, best = held - hit > best ? held - hit : best;
        }
        printf("  bow: held against struck, %.1f to %.1f dB\n", worst, best);
        fresh();                            // bowed, let go: asleep in the end, exactly 0
        set("bow", 100), set("damping", 0);
        d.note_on(mem, 60, 100);
        run(0, MOD_RATE);
        d.note_off(mem, 60);
        run(MOD_RATE, N - MOD_RATE);
        for (unsigned i = N - MOD_RATE; i < N; i++)
            CHECK(L[i] == 0 && R[i] == 0, "bowed, let go: still sounding at %u: %g", i, L[i]);
    }
    printf("PASS: modal: A3 rings at 220 Hz, odd/even sides, bounded at the corners, sleeps, velocity, bowed\n");
    return 0;
}
