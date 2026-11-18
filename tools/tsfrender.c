/* Notes through the gm module's TinySoundFont (modules/gm/tsf.h, the code the unit runs) on the
 * host: what a font sounds like on the ELZ_1, envelopes and loops as tsf plays them (FluidSynth
 * reads some generators otherwise: its volume decay falls 100 dB, tsf's 80).
 *
 *   cc -O2 -o tsfrender tools/tsfrender.c -lm
 *   tsfrender FONT.sf2 PROGRAM DRUMS SECONDS < events > out.f32
 *
 * PROGRAM 0-127, DRUMS 1 for the kit (channel 10's bank). The events on stdin, one a line:
 * "start length key [velocity]" (seconds, seconds, MIDI key, 1-127, default 100). The output is
 * raw float, stereo interleaved, 48 kHz, SECONDS long. SPDX-License-Identifier: MIT */
#define TSF_IMPLEMENTATION
#include "../modules/gm/tsf.h"
#include <stdio.h>
#include <stdlib.h>

#define RATE    48000
#define BLOCK   64

struct ev { double t; int key, vel, on; };

static int by_time(const void *a, const void *b)
{
    const struct ev *x = a, *y = b;
    return x->t < y->t ? -1 : x->t > y->t ? 1 : x->on - y->on;     /* offs before ons at one time */
}

int main(int argc, char **argv)
{
    static struct ev ev[8192];
    float buf[BLOCK * 2], out[BLOCK * 2];
    double start, len;
    int key, vel, n = 0, k = 0, c;
    long i, j, total;
    char line[256];
    tsf *f;
    if (argc != 5) {
        fprintf(stderr, "tsfrender FONT.sf2 PROGRAM DRUMS SECONDS < events > out.f32\n");
        return 2;
    }
    {                                       /* in memory, kept: the ELZ's tsf reads samples in place */
        FILE *fp = fopen(argv[1], "rb");
        long sz;
        char *mem;
        if (!fp || fseek(fp, 0, SEEK_END) || (sz = ftell(fp)) <= 0 || !(mem = malloc((size_t)sz)) ||
            fseek(fp, 0, SEEK_SET) || fread(mem, 1, (size_t)sz, fp) != (size_t)sz)
            f = NULL;
        else
            f = tsf_load_memory(mem, (int)sz);
        if (fp)
            fclose(fp);
    }
    if (!f) {
        fprintf(stderr, "tsfrender: can't load %s\n", argv[1]);
        return 1;
    }
    tsf_set_output(f, TSF_STEREO_UNWEAVED, RATE, 0);    /* as gm.c: the only mode its tsf.h keeps */
    tsf_set_max_voices(f, 64);
    tsf_channel_set_presetnumber(f, 0, atoi(argv[2]), atoi(argv[3]));
    while (fgets(line, sizeof line, stdin) && n < 8190) {
        vel = 100;
        if ((c = sscanf(line, "%lf %lf %d %d", &start, &len, &key, &vel)) < 3)
            continue;
        ev[n].t = start, ev[n].key = key, ev[n].vel = vel, ev[n++].on = 1;
        ev[n].t = start + len, ev[n].key = key, ev[n].vel = 0, ev[n++].on = 0;
    }
    qsort(ev, (size_t)n, sizeof ev[0], by_time);
    total = (long)(atof(argv[4]) * RATE);
    for (i = 0; i < total; i += BLOCK) {
        for (; k < n && ev[k].t * RATE < i + BLOCK; k++)
            if (ev[k].on)
                tsf_channel_note_on(f, 0, ev[k].key, (float)ev[k].vel / 127.0f);
            else
                tsf_channel_note_off(f, 0, ev[k].key);
        tsf_render_float(f, buf, BLOCK, 0);  /* left block, then right */
        for (j = 0; j < BLOCK; j++)
            out[2 * j] = buf[j], out[2 * j + 1] = buf[BLOCK + j];
        fwrite(out, sizeof out[0], BLOCK * 2, stdout);
    }
    tsf_close(f);
    return 0;
}
