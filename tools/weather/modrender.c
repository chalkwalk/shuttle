/* modrender: one engine module rendered on the host to a WAV, as Shuttle would run it (64-frame
 * blocks, no notes, the set's seed), for comparing builds of a module by ear: the same seed and
 * settings, built with different -D flags (tools/scenarios/archive/weather_variants.sh).
 *
 *   cc -O2 -Isdk -DMODSRC='"'$PWD'/modules/rain/rain.c"' [-DRAIN_BURST=16 ...] -o r tools/weather/modrender.c -lm
 *   ./r OUT.wav SECONDS [name=value ...]     (a parameter by its name; "key=60" holds a key from 2 s;
 *                                            "steps=36,0,42,38" a 16th a step at 120 BPM, looped, 0 a rest;
 *                                            "chord=60,64,67" struck every 2 s, held 1.2 s, each note late by
 *                                            "at=0,64,128" frames: the render split at a note inside a block) 
 *
 * 48 kHz stereo, 16 bits, not levelled: two builds compare as they are. SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include MODSRC

static struct mod_time T = { 0, 0, 500, 120, 4, 4, 9, 4 };   /* stopped; A Aeolian */
static uint32_t millis(void) { return 0; }
static void logf_(const char *m) { (void)m; }

int main(int argc, char **argv)
{
    struct mod_host host;
    unsigned n, i, k, key = 0, steps[64], nsteps = 0, chord[16], at[16] = { 0 }, nchord = 0, nat = 0;
    double counted = 0;
    float *l, *r;
    void *mem;
    FILE *f;
    uint32_t v;
    uint16_t h;
    if (argc < 3) {
        fprintf(stderr, "usage: %s OUT.wav SECONDS [name=value ...]\n", argv[0]);
        return 2;
    }
    memset(&host, 0, sizeof host);
    host.abi = MOD_ABI, host.rate = MOD_RATE, host.millis = millis, host.log = logf_, host.time = &T, host.seed = 1234;
    n = (unsigned)(atof(argv[2]) * MOD_RATE) / MOD_BLOCK * MOD_BLOCK;
    l = (float *)calloc(n, sizeof *l), r = (float *)calloc(n, sizeof *r), mem = calloc(1, module_desc.state_size);   /* (casts: built as C++ too) */
    if (!l || !r || !mem || !module_desc.create(mem, &host))
        return 1;
    for (k = 3; k < (unsigned)argc; k++) {
        char *eq = strchr(argv[k], '=');
        if (!eq)
            continue;
        *eq = 0;
        if (!strcmp(argv[k], "key")) {
            key = (unsigned)atoi(eq + 1);
            continue;
        }
        if (!strcmp(argv[k], "chord") || !strcmp(argv[k], "at")) {
            char *p = eq + 1;
            unsigned *dst = argv[k][0] == 'c' ? chord : at, *cnt = argv[k][0] == 'c' ? &nchord : &nat;
            while (*p && *cnt < 16) {
                dst[(*cnt)++] = (unsigned)strtoul(p, &p, 10);
                if (*p == ',')
                    p++;
            }
            continue;
        }
        if (!strcmp(argv[k], "steps")) {
            char *p = eq + 1;
            while (*p && nsteps < 64) {
                steps[nsteps++] = (unsigned)strtoul(p, &p, 10);
                if (*p == ',')
                    p++;
            }
            continue;
        }
        for (i = 0; i < module_desc.nparams && strcmp(module_desc.params[i].name, argv[k]); i++)
            ;
        if (i == module_desc.nparams) {
            fprintf(stderr, "no parameter %s\n", argv[k]);
            return 2;
        }
        module_desc.set_param(mem, i, (float)atof(eq + 1));
    }
    for (i = 0; i < n; i += MOD_BLOCK) {
        if (key && i == 2 * MOD_RATE / MOD_BLOCK * MOD_BLOCK && module_desc.note_on)
            module_desc.note_on(mem, key, 120);
        if (nsteps && module_desc.note_on) {    /* a 16th at 120 BPM: 6000 frames; on the block it falls in */
            unsigned b = (i + 5999) / 6000;    /* the next step's start, if in this block */
            if (b * 6000 < i + MOD_BLOCK && steps[b % nsteps]) {
                module_desc.note_on(mem, steps[b % nsteps], 110);
                if (module_desc.note_off)
                    module_desc.note_off(mem, steps[b % nsteps]);
            }
        }
        if (nchord) {                       /* the chord's ons and offs in this block, in time order: */
            unsigned per = 2 * MOD_RATE, hold = 6 * MOD_RATE / 5, ph = i % per, ev[32], eo[32], ne = 0, j, q, cur = 0;
            for (j = 0; j < 2 * nchord; j++) {  /* the block rendered in parts between them */
                unsigned t = ((j < nchord ? 0 : hold) + (j % nchord < nat ? at[j % nchord] : 0)) % per;
                if (t >= ph && t < ph + MOD_BLOCK) {
                    for (q = ne++; q > 0 && eo[q - 1] > t - ph; q--)
                        ev[q] = ev[q - 1], eo[q] = eo[q - 1];
                    ev[q] = j, eo[q] = t - ph;
                }
            }
            for (q = 0; q < ne; q++) {
                if (eo[q] > cur)
                    module_desc.render(mem, l + i + cur, r + i + cur, eo[q] - cur), cur = eo[q];
                if (ev[q] < nchord)
                    module_desc.note_on(mem, chord[ev[q]], 100);
                else if (module_desc.note_off)
                    module_desc.note_off(mem, chord[ev[q] - nchord]);
            }
            if (cur < MOD_BLOCK)
                module_desc.render(mem, l + i + cur, r + i + cur, MOD_BLOCK - cur);
        } else
            module_desc.render(mem, l + i, r + i, MOD_BLOCK);
#ifdef BLOCK_COUNT                          /* -DBLOCK_COUNT(m)=...: a count of the state's, averaged (lanes busy) */
        counted += BLOCK_COUNT(mem);
#endif
    }
#ifdef BLOCK_COUNT
    fprintf(stderr, "counted: %.3f a block\n", counted / (n / MOD_BLOCK));
#endif
    if (!(f = fopen(argv[1], "wb"))) {
        perror(argv[1]);
        return 1;
    }
#define W32(x) (v = (x), fwrite(&v, 4, 1, f))
#define W16(x) (h = (x), fwrite(&h, 2, 1, f))
    fwrite("RIFF", 1, 4, f), W32(36 + n * 4), fwrite("WAVEfmt ", 1, 8, f), W32(16), W16(1), W16(2);
    W32(MOD_RATE), W32(MOD_RATE * 4), W16(4), W16(16), fwrite("data", 1, 4, f), W32(n * 4);
    for (i = 0; i < n; i++) {
        float a = l[i] > 1 ? 1 : l[i] < -1 ? -1 : l[i], b = r[i] > 1 ? 1 : r[i] < -1 ? -1 : r[i];
        int16_t s[2] = { (int16_t)lrintf(a * 32767), (int16_t)lrintf(b * 32767) };
        fwrite(s, 2, 2, f);
    }
    fclose(f);
    return 0;
}
