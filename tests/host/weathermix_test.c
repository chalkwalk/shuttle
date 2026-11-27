/* Host test of modules/weather: its elements fit their places; at the defaults it is rain, and each
 * element alone at 100 is that module as it is (the same samples); an element at 0 sounds nothing;
 * a level moved glides, no step; all four at their most with keys held for a minute stay finite and
 * under full scale; a key reaches them; a mute swells all to silence. The elements are linked
 * twice: as weather runs them (el_*.c) and as the modules themselves (ref_*). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/weather/weather.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: weather: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N (4 * MOD_RATE)

extern const struct mod_desc ref_wind_desc, ref_rain_desc, ref_surf_desc, ref_fire_desc;
static const struct mod_desc *const refs[NE] = { &ref_wind_desc, &ref_rain_desc, &ref_surf_desc, &ref_fire_desc };
static struct mod_time T = { 1, 0, 1000, 120, 4, 4, 9, 4 };
static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, &T, 1234 };
static float L[N], R[N], L2[N], R2[N];
static struct state a;
static uint64_t ref_mem[8192 / 8];

static void run(void *m, const struct mod_desc *d, float *l, float *r, unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK)
        d->render(m, l + i, r + i, MOD_BLOCK);
}

static void make(void)
{
    memset(&a, 0, sizeof a);
    CHECK(module_desc.create(&a, &host), "create failed (an element past its place?)");
}

static void levels(float w, float r, float s, float f)
{
    module_desc.set_param(&a, P_WIND, w), module_desc.set_param(&a, P_RAIN, r);
    module_desc.set_param(&a, P_SURF, s), module_desc.set_param(&a, P_FIRE, f);
}

static double rms(const float *x, unsigned n)
{
    double e = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        e += (double)x[i] * x[i];
    return sqrt(e / n + 1e-30);
}

int main(void)
{
    unsigned e, i, k;
    double d, quiet, shower;

    for (e = 0; e < NE; e++)
        CHECK(els[e]->state_size <= (uint32_t)(el_at[e + 1] - el_at[e]), "%s needs %u bytes, its place %u",
              els[e]->name, (unsigned)els[e]->state_size, (unsigned)(el_at[e + 1] - el_at[e]));
    for (i = 0; i < NP; i++)                /* our copies of the elements' defaults are theirs */
        for (e = 0; e < NE; e++)
            if (fwd[i].e == e) {
                int j = el_param(els[e], fwd[i].name);
                CHECK(j >= 0 && els[e]->params[j].def == params[i].def && els[e]->params[j].min == params[i].min
                      && els[e]->params[j].max == params[i].max, "%s: not %s's %s", params[i].name, els[e]->name, fwd[i].name);
            }

    /* each element alone at 100: the module itself, sample for sample (the default: rain) */
    for (e = 0; e < NE; e++) {
        make();
        if (e != E_RAIN)
            levels(e == E_WIND ? 100 : 0, 0, e == E_SURF ? 100 : 0, e == E_FIRE ? 100 : 0);
        run(&a, &module_desc, L, R, N);
        memset(ref_mem, 0, sizeof ref_mem);
        CHECK(refs[e]->state_size <= sizeof ref_mem && refs[e]->create(ref_mem, &host), "%s: no reference", els[e]->name);
        run(ref_mem, refs[e], L2, R2, N);
        for (i = MOD_BLOCK, d = 0; i < N; i++)  /* (from the second block: the first glides up from 0) */
            d = fmax(d, fmax(fabs(L[i] - L2[i]), fabs(R[i] - R2[i])));
        CHECK(d < 1e-6 && rms(L, N) > 1e-3, "%s alone: %g from the module (rms %g)", els[e]->name, d, rms(L, N));
    }

    /* all at 0: silence */
    make();
    levels(0, 0, 0, 0);
    run(&a, &module_desc, L, R, MOD_RATE);
    for (i = MOD_BLOCK; i < MOD_RATE; i++)  /* (after the block rain glides away in) */
        CHECK(L[i] == 0 && R[i] == 0, "all off: frame %u: %g", i, L[i]);

    /* a level moved glides across the block: no step between frames bigger than the sound's own */
    make();
    levels(0, 0, 100, 0);
    run(&a, &module_desc, L, R, MOD_RATE);
    for (i = 1, d = 0; i < MOD_RATE; i++)
        d = fmax(d, fabs(L[i] - L[i - 1]));
    module_desc.set_param(&a, P_SURF, 0);
    run(&a, &module_desc, L2, R2, MOD_BLOCK);
    {
        double step = fabs(L2[0] - L[MOD_RATE - 1]);
        for (i = 1; i < MOD_BLOCK; i++)
            step = fmax(step, fabs(L2[i] - L2[i - 1]));
        CHECK(step <= d * 1.5 + 1e-6, "surf to 0: a step of %g (its own frame to frame %g)", step, d);
    }

    /* a key held reaches rain: a shower */
    make();
    run(&a, &module_desc, L, R, N);
    quiet = rms(L + MOD_RATE, N - MOD_RATE);
    make();
    module_desc.note_on(&a, 60, 127);
    run(&a, &module_desc, L, R, N);
    shower = rms(L + MOD_RATE, N - MOD_RATE);
    CHECK(shower > quiet * 1.2, "a key: %g, %g without", shower, quiet);

    /* all four at their most, keys held, a minute: finite, under full scale */
    make();
    for (i = 0; i < NP; i++)
        module_desc.set_param(&a, i, params[i].max);
    for (k = 0; k < 15; k++) {
        module_desc.note_on(&a, 48 + k, 127);
        run(&a, &module_desc, L, R, N);
        for (i = 0; i < N; i++)
            CHECK(isfinite(L[i]) && isfinite(R[i]) && fabsf(L[i]) < 1 && fabsf(R[i]) < 1, "at its most: %g %g", L[i], R[i]);
    }

    /* the mute swells all four away (3 s) to silence */
    make();
    levels(100, 100, 100, 100);
    run(&a, &module_desc, L, R, MOD_RATE);
    module_desc.expr(&a, -1, MOD_X_MUTE, 1);
    run(&a, &module_desc, L, R, N);
    d = rms(L + 3 * MOD_RATE + MOD_RATE / 10, MOD_RATE - MOD_RATE / 10);
    CHECK(d < 1e-10, "mute: %g after 3.1 s", d);
    module_desc.expr(&a, -1, MOD_X_MUTE, 0);
    run(&a, &module_desc, L, R, N);
    CHECK(rms(L + 3 * MOD_RATE, MOD_RATE) > 1e-3, "unmuted: it doesn't come back");

    printf("PASS: weather: the elements fit, each alone is its module sample for sample, all off is silence, a level "
           "glides, a key brings a shower (+%.0f %%), bounded at its most, a mute swells all four away\n",
           100 * (shower / quiet - 1));
    return 0;
}
