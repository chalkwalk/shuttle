/* Host test of modules/polysaw's filter: finite and bounded at every cutoff and resonance
 * (resonance 0 once blew up: the old state-variable filter's clamp went negative), and the
 * cutoff heard: a saw at 8 kHz has far more above 2 kHz than at 300 Hz. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/polysaw/polysaw.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: polysaw: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct state s;
static float L[MOD_RATE], R[MOD_RATE];
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };

/* a second of A3 at this cutoff and resonance (no filter envelope); the RMS above 2 kHz
 * (a one-pole high-pass at 2 kHz) */
static float play(float cut, float res)
{
    unsigned i;
    float hp = 0, prev = 0, a = expf(-6.2831853f * 2000 / MOD_RATE);
    double q = 0;
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
    module_desc.set_param(&s, P_ENVAMT, 0);
    module_desc.set_param(&s, P_RES, res);
    module_desc.set_param(&s, P_CUTOFF, cut);
    module_desc.note_on(&s, 57, 100);
    for (i = 0; i < MOD_RATE; i += 64)
        module_desc.render(&s, L + i, R + i, 64);
    for (i = 0; i < MOD_RATE; i++) {
        CHECK(isfinite(L[i]) && fabsf(L[i]) < 1.5f, "cutoff %g reso %g: sample %u = %g", cut, res, i, L[i]);
        hp = a * (hp + L[i] - prev), prev = L[i];
        if (i >= MOD_RATE / 2)
            q += hp * hp;
    }
    return sqrtf(q / (MOD_RATE / 2));
}

int main(void)
{
    static const float cuts[] = { 40, 300, 2000, 8000, 16000 }, ress[] = { 0, 10, 50, 95 };
    unsigned c, r;
    float dark, bright;
    for (c = 0; c < 5; c++)
        for (r = 0; r < 4; r++)
            play(cuts[c], ress[r]);
    dark = play(300, 0), bright = play(8000, 0);
    CHECK(bright > 3 * dark, "above 2 kHz: cutoff 8 kHz %.5f, 300 Hz %.5f", bright, dark);
    printf("PASS: polysaw: bounded at every cutoff and resonance (0 too), the cutoff heard (%.0fx above 2 kHz)\n",
           bright / dark);
    return 0;
}
