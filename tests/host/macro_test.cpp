// Host test of the macro module (modules/macro, the vendored MIT macro oscillator): every
// one of its 24 models sounds after a note, stays finite and bounded, and goes quiet after
// the low-pass gate's decay; the classic virtual analogue model plays the note's pitch.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"

extern "C" const mod_desc module_desc;

static uint32_t millis() { return 0; }
static void logline(const char *s) { puts(s); }
static const mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: macro: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static float l[48000], r[48000];
static uint32_t hashes[24];

static void run(void *m, unsigned n)
{
    for (unsigned i = 0; i < n; i += MOD_BLOCK)
        module_desc.render(m, l + i, r + i, MOD_BLOCK);
}

int main()
{
    const mod_desc &d = module_desc;
    void *m = calloc(1, d.state_size);
    CHECK(d.create(m, &host), "create");
    printf("macro: state %u bytes\n", (unsigned)d.state_size);
    for (int model = 0; model < 24; model++) {
        float peak = 0, tail = 0;
        uint32_t h = 2166136261u;
        d.set_param(m, 0, model);
        d.set_param(m, 4, 30.0f);               // decay: short
        d.set_param(m, 7, model == 7 ? 50.0f : 0.0f);  // chiptune: its envelope (0 drones)
        d.note_on(m, 57, 100);
        run(m, 24000);
        for (unsigned i = 0; i < 24000; i++) {
            CHECK(isfinite(l[i]) && l[i] == r[i], "model %d: NaN or not mono at %u", model, i);
            peak = fmaxf(peak, fabsf(l[i]));
            h = (h ^ (uint32_t)(int)(l[i] * 1e6f)) * 16777619u;
        }
        for (int k = 0; k < model; k++)
            CHECK(hashes[k] != h, "model %d sounds the same as model %d", model, k);
        hashes[model] = h;
        d.note_off(m, 57);
        for (int k = 0; k < (model == 2 ? 3 : 1); k++)  // six-op: the DX7 patch's long release
            run(m, 48000);
        for (unsigned i = 48000 - 4800; i < 48000; i++)
            tail = fmaxf(tail, fabsf(l[i]));
        CHECK(peak > 0.01f && peak <= 1.0f, "model %d: peak %f", model, peak);
        // strings and modal ring on, by how the noise burst fell: 0.005..0.026 over ten seeds
        CHECK(tail < (model == 2 ? peak / 10 : model == 19 || model == 20 ? 0.04f : 0.01f),
              "model %d: still %f after the note", model, tail);
        printf("  model %2d: peak %.3f, after the release %.5f\n", model, peak, tail);
    }

    // model 8, the classic virtual analogue: A3 (220 Hz) by autocorrelation
    d.set_param(m, 7, 0.0f);
    d.set_param(m, 0, 8);
    d.set_param(m, 4, 100.0f);                  // decay: long
    d.note_on(m, 57, 100);
    run(m, 24000);
    {
        int best = 0;
        double bestc = -1e30;
        for (int lag = 60; lag < 800; lag++) {
            double c = 0;
            for (int i = 4000; i < 20000; i++)
                c += l[i] * l[i + lag];
            if (c > bestc) {
                bestc = c;
                best = lag;
            }
        }
        double f = 48000.0 / best;
        CHECK(f > 215 && f < 225, "model 8 at A3: %.1f Hz (period %d)", f, best);
        printf("  model 8 at A3: %.1f Hz\n", f);
    }
    free(m);
    puts("PASS: macro module, 24 models sound and decay, pitch right");
    return 0;
}
