/* Host test of glide and the one-voice legato in a module's own voices (wavetable, fm: built
 * with -DGLIDE_MODULE='"../../modules/x/x.c"'): at MIX voices 1 and glide 40, a key over a held
 * one slides there (on the way at 0.1 s, there by 1 s) and letting it go slides back to the key
 * still held; with glide 0 and six voices, a note is on its pitch at once. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include GLIDE_MODULE

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: glide %s: ", module_desc.name); printf(__VA_ARGS__); puts(""); exit(1); } } while (0)

static const struct mod_host host = { MOD_ABI, 48000, 0, 0, 0, 0, 0, 0, 7, 0 };
static float l[48000], r[48000];
static struct state st;

static void run(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i += MOD_BLOCK)
        module_desc.render(&st, l + i, r + i, MOD_BLOCK);
}
/* the period: the shortest lag correlating within 90 % of the best (a sine's multiples tie) */
static double pitch(unsigned a, unsigned b)
{
    static double c[800];
    int lag, best = 0;
    double bc = -1e30;
    unsigned i;
    for (lag = 40; lag < 800; lag++) {
        c[lag] = 0;
        for (i = a; i < b; i++)
            c[lag] += (double)l[i] * l[i + lag];
        if (c[lag] > bc)
            bc = c[lag];
    }
    for (lag = 41; lag < 799 && !best; lag++)
        if (c[lag] >= 0.9 * bc && c[lag] >= c[lag - 1] && c[lag] >= c[lag + 1])
            best = lag;
    return 48000.0 / (best ? best : 1);
}
static unsigned param(const char *name)
{
    unsigned i;
    for (i = 0; i < module_desc.nparams && strcmp(module_desc.params[i].name, name); i++)
        ;
    CHECK(i < module_desc.nparams, "no %s", name);
    return i;
}

int main(void)
{
    double f, early, late, back;
    memset(&st, 0, sizeof st);
    CHECK(module_desc.create(&st, &host), "create");
#if FMX_OPS
    module_desc.set_param(&st, param("2>1"), 0), module_desc.set_param(&st, param("sus 1"), 100);   /* a sine */
#if FMX_OPS == 4
    module_desc.set_param(&st, param("out 3"), 0);
#endif
#else
    module_desc.set_param(&st, param("scan env"), 0), module_desc.set_param(&st, param("sustain"), 100);
#endif
    /* glide 0, six voices: on its pitch at once */
    module_desc.note_on(&st, 57, 100);
    run(24000);
    f = pitch(1000, 12000);
    CHECK(fabs(f / 220.0 - 1) < 0.01, "glide 0: %.1f Hz", f);
    module_desc.note_off(&st, 57);
    run(48000), run(48000);
    /* one voice, glide 40 (46 ms) */
    module_desc.voices(&st, 1);
    module_desc.set_param(&st, param("glide"), 40);
    module_desc.note_on(&st, 45, 100);
    run(48000);
    module_desc.note_on(&st, 57, 100);
    run(4800), run(4800);
    early = pitch(0, 4800);
    run(48000);
    late = pitch(4000, 20000);
    CHECK(early < 218 && early > 112 && fabs(late / 220.0 - 1) < 0.01, "glide: %.1f Hz at 0.1 s, %.1f after 1.1 s", early, late);
    module_desc.note_off(&st, 57);
    run(24000), run(24000);
    back = pitch(4000, 20000);
    CHECK(fabs(back / 110.0 - 1) < 0.01, "back: %.1f Hz, not 110", back);
    module_desc.note_off(&st, 45);
    printf("PASS: glide %s: at once without; voices 1, glide 40: %.1f Hz at 0.1 s, %.1f after 1.1 s, back to %.1f\n",
           module_desc.name, early, late, back);
    return 0;
}
