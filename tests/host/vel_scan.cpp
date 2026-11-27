// tests/host/vel_scan.cpp: a tool, not a test: g++ -std=gnu++17 -O2 -w -Isdk -Iwork/host/deskrack.d
//   tests/host/vel_scan.cpp $(ls work/host/deskrack.d/*.o | grep -v /deskrack.o) -lm (after make work/host/deskrack)
// Velocity on each engine in deskrack's build: one note C4 (0.6 s held, 1 s in all) at
// velocity 32, 64, 127 against 100: the level (dB) and the brightness (zero crossings a second,
// a rough centroid) as a ratio.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
extern "C" {
#include "module.h"
#include "deskrack_mods.h"
}
static uint32_t millis() { return 0; }
static void logline(const char *) {}
static const mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };
static const unsigned N = 48000;
static float l[N], r[N];
static void run(const mod_desc *d, unsigned vel, double *lev, double *zc)
{
    static void *mem; free(mem); mem = calloc(1, d->state_size + 64);
    d->create(mem, &host);
    for (unsigned i = 0; i < d->nparams; i++) d->set_param(mem, i, d->params[i].def);
    d->note_on(mem, 60, vel);
    for (unsigned i = 0; i < N; i += 64) {
        if (i == 28800) d->note_off(mem, 60);
        d->render(mem, l + i, r + i, 64);
    }
    double s = 0; unsigned z = 0;
    for (unsigned i = 0; i < N; i++) { s += l[i] * l[i]; if (i && (l[i] > 0) != (l[i - 1] > 0)) z++; }
    *lev = 10 * log10(s / N + 1e-20), *zc = z;
}
int main(int argc, char **argv)
{
    for (unsigned k = 0; k < NMODS; k++) {
        const mod_desc *d = mods[k];
        if (d->kind != MOD_ENGINE || (argc > 1 && !strstr(argv[1], d->name))) continue;
        double l0, z0, lv, zv;
        run(d, 100, &l0, &z0);
        printf("%-10s", d->name);
        for (unsigned v : { 32u, 64u, 127u }) { run(d, v, &lv, &zv); printf("  v%-3u %+6.1f dB x%.2f", v, lv - l0, z0 > 0 ? zv / z0 : 0); }
        printf("\n");
    }
}
