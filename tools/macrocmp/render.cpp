// tools/macrocmp: renders each macro model (two notes) and prints its loudness, 10 ms windows, in dB.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "module.h"
#ifndef HB
#define HB MOD_BLOCK
#endif
extern "C" const mod_desc module_desc;
static uint32_t millis() { return 0; }
static void logline(const char *) {}
static mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };
static float l[96000], r[96000];
int main(int argc, char **argv)
{
    float decay = argc > 1 ? atof(argv[1]) : 50;
    host.seed = getenv("SEED") ? atoi(getenv("SEED")) : 0;
    const mod_desc &d = module_desc;
    for (int model = 0; model < 24; model++) {
        void *m = calloc(1, d.state_size);
        d.create(m, &host);
        d.set_param(m, 0, model);
        d.set_param(m, 4, decay);
        if (argc > 2) d.set_param(m, 6, atof(argv[2])), d.set_param(m, 7, atof(argv[2])), d.set_param(m, 8, atof(argv[2]));
        d.note_on(m, 57, 100);
        for (unsigned i = 0; i < 96000; i += HB) {
            if (i == 24000) d.note_off(m, 57);
            if (i == 48000) d.note_on(m, 64, 100);   // a second note: the retrigger too
            if (i == 72000) d.note_off(m, 64);
            module_desc.render(m, l + i, r + i, HB);
        }
        printf("%d", model);
        for (unsigned w = 0; w < 96000; w += 480) {
            double e = 0;
            for (unsigned i = w; i < w + 480; i++) e += (double)l[i] * l[i];
            printf(" %.2f", 10 * log10(e / 480 + 1e-12));
        }
        printf("\n");
        free(m);
    }
}
