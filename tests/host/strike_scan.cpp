// tests/host/strike_scan.cpp: a tool, not a test: g++ -std=gnu++17 -O2 -w -Isdk -Iwork/host/deskrack.d
//   tests/host/strike_scan.cpp $(ls work/host/deskrack.d/*.o | grep -v /deskrack.o) -lm (after make work/host/deskrack)
// What a strike from silence costs each engine on the host (the work, not the unit's caches):
// the block a note starts in against the same voice's blocks 20-40 later, the median of 40
// strikes, each after 3 s of silence. A ratio well over 1 is work done at note-on or in the
// first block; near 1 on the host but high on the unit points at the unit's caches.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
extern "C" {
#include "module.h"
#include "deskrack_mods.h"
}
static uint32_t millis() { return 0; }
static void logline(const char *) {}
static const mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };
static float l[64], r[64];
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
int main(int argc, char **argv)
{
    for (unsigned k = 0; k < NMODS; k++) {
        const mod_desc *d = mods[k];
        if (d->kind != MOD_ENGINE || (argc > 1 && !strstr(argv[1], d->name))) continue;
        void *mem = calloc(1, d->state_size + 64);
        d->create(mem, &host);
        for (unsigned i = 0; i < d->nparams; i++) d->set_param(mem, i, d->params[i].def);
        double hit[40], on[40], steady[40];
        for (int s = 0; s < 40; s++) {
            for (int b = 0; b < 3 * 750; b++) d->render(mem, l, r, 64);     // 3 s: asleep
            unsigned note = 48 + (s * 7) % 24;
            double t0 = now();
            d->note_on(mem, note, 100);
            double t1 = now();
            d->render(mem, l, r, 64);
            double t2 = now();
            for (int b = 1; b < 20; b++) d->render(mem, l, r, 64);
            double t3 = now();
            for (int b = 20; b < 40; b++) d->render(mem, l, r, 64);
            steady[s] = (now() - t3) / 20, on[s] = t1 - t0, hit[s] = t2 - t0;
            d->note_off(mem, note);
        }
        std::sort(hit, hit + 40), std::sort(on, on + 40), std::sort(steady, steady + 40);
        printf("%-10s strike %7.0f ns (note_on %6.0f)  steady %6.0f ns  x%.1f\n", d->name, hit[20], on[20], steady[20],
               hit[20] / (steady[20] > 1 ? steady[20] : 1));
        free(mem);
    }
}
