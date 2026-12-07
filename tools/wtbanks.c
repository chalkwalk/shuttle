/* wavetable's acoustic banks from a soundfont, measured: how far each bank's 64 frames move (the
 * first frame to the last), how many stay apart from the last one kept by -30 and -20 dB (how many
 * frames the bank really has), and the largest step between neighbours (near the whole bank's
 * change: the scan is rough there, an ensemble's beating caught frame by frame). Made for the
 * question whether 64 frames are worth it for a font (2026-12-07; JOURNAL).
 *
 *   gcc -O2 -w -Ihako/sdk -Imsdk -o work/host/wtbanks tools/wtbanks.c -lm
 *   work/host/wtbanks FONT.sf2
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../modules/wavetable/wavetable.c"
static struct shared shm;
static void *sh_get(void *ctx, uint32_t size) { (void)ctx; return size == sizeof shm ? &shm : 0; }
static double dist(const float *a, const float *b) { /* rms(a-b)/rms(a), dB */
    double d = 0, e = 0; for (int i = 0; i < LEN; i++) d += (a[i]-b[i])*(a[i]-b[i]), e += a[i]*a[i];
    return 10*log10(d/(e+1e-30)+1e-12); }
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint8_t *buf = malloc(n); fread(buf, 1, n, f); fclose(f);
    test_font = buf, test_font_len = n;
    static struct state s; struct mod_host h = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };
    h.shared = sh_get;
    module_desc.create(&s, &h);
    while (module_desc.prepare(&s) < 100) ;
    for (unsigned b = NB_DRAWN; b < NB; b++) {
        struct builder bd; memset(&bd, 0, sizeof bd);
        if (!(shm.built >> b & 1)) { printf("%-7s not made\n", bank_names[b]); continue; }
        frame_t *t = bank_frames(&shm, b);
        
        int d30 = 1, d20 = 1; unsigned k30 = 0, k20 = 0; double worst = -200;
        for (unsigned i = 1; i < NFA; i++) {
            double d = dist(t[i-1][0], t[i][0]); if (d > worst) worst = d;
            if (dist(t[k30][0], t[i][0]) > -30) d30++, k30 = i;
            if (dist(t[k20][0], t[i][0]) > -20) d20++, k20 = i;
        }
        printf("%-7s first to last %6.1f dB; frames apart by -30 dB: %2d, by -20 dB: %2d; largest neighbour step %5.1f dB\n",
               bank_names[b], dist(t[0][0], t[NFA-1][0]), d30, d20, worst);
    }
    return 0;
}
