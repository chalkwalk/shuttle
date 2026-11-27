// Host test of modules/drums: every drum of the octave sounds, finite, and dies away; the
// kick is low and the hats high (their spectra's centroids); the same in every octave;
// velocity is the accent; a closed hat chokes an open one; quiet drums aren't rendered
// (the output is exactly 0 four seconds after the last hit).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
extern "C" const mod_desc drums_desc;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: drums: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static const mod_desc &d = drums_desc;
static const mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };
alignas(8) static unsigned char mem[1 << 16];
static float L[MOD_RATE * 5], R[MOD_RATE * 5];

static void fresh()
{
    CHECK(d.state_size <= sizeof mem, "state %u", d.state_size);
    memset(mem, 0, sizeof mem);
    CHECK(d.create(mem, &host), "create");
}

static void run(unsigned from, unsigned n)
{
    for (unsigned i = from; i < from + n; i += MOD_BLOCK)
        d.render(mem, L + i, R + i, MOD_BLOCK);
    for (unsigned i = from; i < from + n; i++)
        CHECK(isfinite(L[i]) && isfinite(R[i]) && fabsf(L[i]) < 3 && fabsf(R[i]) < 3, "sample %u: %g", i, L[i]);
}

static float rms(unsigned from, unsigned n)
{
    double a = 0;
    for (unsigned i = from; i < from + n; i++)
        a += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
    return sqrtf((float)(a / n));
}

// the spectral centroid of the first 4096 frames (a slow DFT on 64 bins is enough)
static float centroid()
{
    double num = 0, den = 0;
    for (int k = 1; k < 128; k++) {
        double f = k * 187.5, re = 0, im = 0;      // 0 .. 24 kHz in 187.5 Hz steps
        for (int i = 0; i < 4096; i += 1) {
            double w = 0.5 - 0.5 * cos(2 * M_PI * i / 4096), x = (L[i] + R[i]) * w;
            re += x * cos(2 * M_PI * f * i / MOD_RATE), im -= x * sin(2 * M_PI * f * i / MOD_RATE);
        }
        double m = sqrt(re * re + im * im);
        num += f * m, den += m;
    }
    return (float)(num / (den + 1e-12));
}

int main()
{
    static const char *const names[12] = { "kick", "rim", "snare", "clap", "snare 2", "low tom", "hat",
                                           "mid tom", "pedal hat", "high tom", "open hat", "top tom" };
    float c[12];
    for (int k = 0; k < 12; k++) {
        fresh();
        d.note_on(mem, 36 + k, 110);
        run(0, MOD_RATE * 2);
        float early = rms(0, MOD_RATE / 10), late = rms(MOD_RATE * 3 / 2, MOD_RATE / 2);
        CHECK(early > 0.01f, "%s: silent (%g)", names[k], early);
        CHECK(late < early * 0.05f, "%s: doesn't die away (%g, then %g)", names[k], early, late);
        c[k] = centroid();
        fresh();                            // two octaves up: the same drum
        d.note_on(mem, 60 + k, 110);
        run(0, MOD_RATE / 10);
        CHECK(fabsf(rms(0, MOD_RATE / 10) - early) < early * 0.05f, "%s: not the same at %d", names[k], 60 + k);
    }
    CHECK(c[0] < 400 && c[6] > 3000 && c[10] > 3000 && c[2] > c[0], "centroids: kick %.0f snare %.0f hat %.0f open %.0f",
          c[0], c[2], c[6], c[10]);

    fresh();                                // velocity: the accent
    d.note_on(mem, 38, 30);
    run(0, MOD_RATE / 10);
    float soft = rms(0, MOD_RATE / 10);
    fresh();
    d.note_on(mem, 38, 127);
    run(0, MOD_RATE / 10);
    CHECK(rms(0, MOD_RATE / 10) > soft * 1.5f, "snare: velocity 127 not louder than 30");

    fresh();                                // open hat, then a closed one chokes it
    d.note_on(mem, 46, 110);
    run(0, MOD_RATE / 2);
    float open_tail = rms(MOD_RATE * 4 / 10, MOD_RATE / 10);
    fresh();
    d.note_on(mem, 46, 110);
    run(0, MOD_RATE / 10);
    d.note_on(mem, 42, 110);
    run(MOD_RATE / 10, MOD_RATE * 4 / 10);
    CHECK(rms(MOD_RATE * 4 / 10, MOD_RATE / 10) < open_tail * 0.3f, "closed hat doesn't choke the open one");

    fresh();                                // everything at once: bounded; 4 s later, nothing at all
    for (int k = 0; k < 12; k++)
        d.note_on(mem, 36 + k, 127);
    run(0, MOD_RATE * 5);
    for (unsigned i = MOD_RATE * 4 + MOD_BLOCK; i < MOD_RATE * 5; i++)
        CHECK(L[i] == 0 && R[i] == 0, "not silent after 4 s (%u)", i);
    d.note_off(mem, 36);
    printf("PASS: drums: 12 drums sound and die away in every octave, kick %.0f Hz / hats %.0f Hz centroids, "
           "accent, choke, quiet after 4 s\n", c[0], c[6]);
    return 0;
}
