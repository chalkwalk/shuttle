/* How loud each program of a soundfont is in modules/gm: a representative level, over the key
 * zones and velocity layers a program may have. Each program plays one note at a time, every 8
 * semitones from C2 to G#6 (eight notes over the middle five octaves; a step of 8 lands on
 * different zones each octave), at velocities 32, 76 and 114 (25, 60, 90 %), each held 1.5 s of
 * 2.5; the kit plays keys 35-59 (kick, snares, hats, toms, crash, ride: the rarer percussion
 * above them is left out) at the same velocities. All of it is one programme for ITU-R BS.1770's
 * integrated loudness (K-weighted 400 ms blocks, gated at -70 LUFS and 10 LU under). Played by gm's own tsf.h at gm's default volume; with "apply", the font's levels
 * (modules/gm/gmlevel.h) applied as gm applies them. Built and run by tools/levelfont.py.
 *
 *   fontlevel FONT.sf2 [apply]  ->  "prog integrated-LUFS peak-dBFS loudest-400ms-LUFS" a line, 128 the kit; a program it lacks: none
 * SPDX-License-Identifier: MIT */
#define TSF_IMPLEMENTATION
#include "../modules/gm/tsf.h"
#include "../modules/gm/gmlevel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define RATE  48000
#define BLOCK 64
#define LEN   (RATE * 5 / 2)                /* 2.5 s */
#define HELD  (RATE * 3 / 2)
#define GAIN  0.35f                         /* gm's volume at its default: 70 % of 0.5 */

static float buf[2 * BLOCK], out[2][LEN];

/* BS.1770 at 48 kHz: a shelf, then a high-pass */
static void kweight(float *x, unsigned n)
{
    static const double b[2][3] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285 }, { 1, -2, 1 } };
    static const double a[2][2] = { { -1.69065929318241, 0.73248077421585 }, { -1.99004745483398, 0.99007225036621 } };
    int s;
    unsigned i;
    for (s = 0; s < 2; s++) {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (i = 0; i < n; i++) {
            double y = b[s][0] * x[i] + b[s][1] * x1 + b[s][2] * x2 - a[s][0] * y1 - a[s][1] * y2;
            x2 = x1, x1 = x[i], y2 = y1, y1 = y, x[i] = (float)y;
        }
    }
}

/* one note: its 400 ms blocks' mean squares (K-weighted, a 100 ms step: BS.1770's 75 % overlap)
 * added to blk[], and its peak (dBFS) */
#define MAXBLK 8192
static double blk[MAXBLK];
static unsigned nblk;

static double note(tsf *f, int bank, int prog, int key, int vel, float gain)
{
    unsigned i, k;
    double pk = 0;
    tsf_reset(f);
    tsf_channel_set_presetnumber(f, 0, prog, bank == 128);
    tsf_channel_note_on(f, 0, key, vel / 127.0f);
    for (i = 0; i < LEN; i += BLOCK) {
        if (i == HELD)
            tsf_channel_note_off(f, 0, key);
        tsf_render_float(f, buf, BLOCK, 0);
        for (k = 0; k < BLOCK; k++) {
            out[0][i + k] = buf[k] * gain, out[1][i + k] = buf[BLOCK + k] * gain;
            if (fabs(out[0][i + k]) > pk) pk = fabs(out[0][i + k]);
            if (fabs(out[1][i + k]) > pk) pk = fabs(out[1][i + k]);
        }
    }
    kweight(out[0], LEN), kweight(out[1], LEN);
    for (i = 0; i + RATE * 2 / 5 <= LEN && nblk < MAXBLK; i += RATE / 10) {
        double e = 0;
        for (k = i; k < i + RATE * 2 / 5; k++)
            e += (double)out[0][k] * out[0][k] + (double)out[1][k] * out[1][k];
        blk[nblk++] = e / (RATE * 2 / 5);
    }
    return 20 * log10(pk + 1e-9);
}

static double lufs(double e) { return -0.691 + 10 * log10(e + 1e-15); }

/* BS.1770's integrated loudness of blk[]: blocks under -70 LUFS left out, then those more than
 * 10 LU under the rest's mean; and the loudest block (the momentary maximum) */
static double integrated(double *most)
{
    double sum = 0, gate, m = 0;
    unsigned i, n = 0;
    for (i = 0; i < nblk; i++) {
        if (blk[i] > m) m = blk[i];
        if (lufs(blk[i]) > -70) sum += blk[i], n++;
    }
    *most = lufs(m);
    if (!n)
        return -99;
    gate = lufs(sum / n) - 10, sum = 0, n = 0;
    for (i = 0; i < nblk; i++)
        if (lufs(blk[i]) > -70 && lufs(blk[i]) > gate)
            sum += blk[i], n++;
    return n ? lufs(sum / n) : -99;
}

int main(int argc, char **argv)
{
    static const int vels[] = { 32, 76, 114 };  /* 25, 60, 90 % */
    short lv[GM_LEVELS] = { 0 };
    FILE *fp;
    long n;
    unsigned char *m;
    tsf *f;
    int p;
    if (argc < 2 || !(fp = fopen(argv[1], "rb")))
        return fprintf(stderr, "usage: fontlevel FONT.sf2 [apply]\n"), 2;
    fseek(fp, 0, SEEK_END), n = ftell(fp), rewind(fp);
    m = malloc(n);
    if (!m || fread(m, 1, n, fp) != (size_t)n)
        return 2;
    fclose(fp);
    if (argc > 2)
        gm_levels(m, (unsigned)n, lv);
    if (!(f = tsf_load_memory(m, (int)n)))
        return fprintf(stderr, "fontlevel: %s: not a font\n", argv[1]), 1;
    tsf_set_output(f, TSF_STEREO_UNWEAVED, RATE, 0);   /* the only mode gm's tsf has */
    tsf_set_max_voices(f, 32);
    for (p = 0; p <= 128; p++) {
        const int bank = p == 128 ? 128 : 0, prog = p == 128 ? 0 : p;
        const float gain = GAIN * powf(10.0f, lv[p] / 2000.0f);
        double pk = -200, q, most;
        int v, key;
        if (tsf_get_presetindex(f, bank, prog) < 0) {
            printf("%d none\n", p);
            continue;
        }
        nblk = 0;
        for (v = 0; v < 3; v++)
            for (key = p == 128 ? 35 : 36; key <= (p == 128 ? 59 : 92); key += p == 128 ? 1 : 8) {
                q = note(f, bank, prog, key, vels[v], gain);
                pk = q > pk ? q : pk;
            }
        q = integrated(&most);
        printf("%d %.2f %.2f %.2f\n", p, q, pk, most);
    }
    return 0;
}
