/* drone fuzz (not in run.sh: minutes long): random parameters, extremes often, notes and the clock, for many blocks, under ASan/UBSan; choir and breath at 100 (2026-11-10, a crash once on the unit: not repeated here in 800k blocks, nor in seven unit runs); stack at 100 too (2026-11-12: 5 seeds x 1M blocks clean; seed 3 peaks 1.010 with choir and breath 0 and air 100: the partials and the air, no ceiling then, as before the stack) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/drone/drone.c"   /* (built: gcc -O1 -g -std=gnu11 -w -Isdk -fsanitize=address,undefined tests/host/drone_fuzz.c -lm) */
static struct mod_time T = { 1, 0, 1000, 120, 4, 4, 9, 4 };
static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, &T, 1234 };
static struct state s;
int main(int argc, char **argv)
{
    unsigned seed = argc > 1 ? atoi(argv[1]) : 1, blocks = argc > 2 ? atoi(argv[2]) : 200000, b, i;
    float l[MOD_BLOCK], r[MOD_BLOCK], top = 0;
    srand(seed);
    memset(&s, 0, sizeof s);
    module_desc.create(&s, &host);
    for (i = 0; i < module_desc.nparams; i++)
        module_desc.set_param(&s, i, module_desc.params[i].def);
    module_desc.set_param(&s, 10, 100), module_desc.set_param(&s, 12, 100);   /* choir, breath */
    module_desc.set_param(&s, 13, 100);     /* stack (2026-11-12) */
    for (b = 0; b < blocks; b++) {
        if (rand() % 50 == 0) {
            unsigned p = rand() % module_desc.nparams;
            const struct mod_param *q = &module_desc.params[p];
            int k = rand() % 4;
            float v = k == 0 ? q->min : k == 1 ? q->max : q->min + (q->max - q->min) * (rand() / (float)RAND_MAX);
            module_desc.set_param(&s, p, v);
        }
        if (rand() % 200 == 0 && module_desc.note_on) module_desc.note_on(&s, rand() % 128, 1 + rand() % 127);
        if (rand() % 200 == 0 && module_desc.note_off) module_desc.note_off(&s, rand() % 128);
        T.pos += 2;
        module_desc.render(&s, l, r, MOD_BLOCK);
        for (i = 0; i < MOD_BLOCK; i++) {
            if (!isfinite(l[i]) || !isfinite(r[i])) { printf("seed %u block %u: not finite\n", seed, b); return 1; }
            top = fmaxf(top, fmaxf(fabsf(l[i]), fabsf(r[i])));
        }
    }
    printf("seed %u: %u blocks, peak %.3f\n", seed, blocks, top);
    return top > 4;
}
