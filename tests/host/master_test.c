/* Host test of app/master.h: the EQ flat at 0 dB and its bands where they should be,
 * the compressor's level against its threshold and ratio, the soft limiter's ceiling, nothing
 * spent or changed when all is off. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../app/master.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: master: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N               64

static struct master m;
static struct master_set off = { 0, 200, 0, 4000, 0, 0, 1, 20, 200, 0, 0, 100 };

/* the level (dB, peak over the last second) of a sine of hz at db through p, 3 s */
static float through(const struct master_set *p, float hz, float db)
{
    float l[N], r[N], peak = 0, ph = 0, a = master_lin(db);
    unsigned b, i;
    master_init(&m);
    for (b = 0; b < 3 * 48000 / N; b++) {
        for (i = 0; i < N; i++, ph += hz / 48000.0f)
            l[i] = r[i] = a * sinf(6.2831853f * ph);
        master_run(&m, p, l, r, N);
        for (i = 0; i < N; i++) {
            CHECK(l[i] == l[i] && r[i] == r[i], "not a number");
            if (b >= 2 * 48000 / N && fabsf(l[i]) > peak)
                peak = fabsf(l[i]);
        }
    }
    return master_db(peak);
}

/* peak over RMS (dB) of a sine through p, the last second: 3.01 for a sine, 0 for a square */
static float crest(const struct master_set *p, float hz, float db)
{
    float l[N], r[N], peak = 0, ph = 0, a = master_lin(db);
    double sum = 0;
    unsigned b, i, k = 0;
    master_init(&m);
    for (b = 0; b < 3 * 48000 / N; b++) {
        for (i = 0; i < N; i++, ph += hz / 48000.0f)
            l[i] = r[i] = a * sinf(6.2831853f * ph);
        master_run(&m, p, l, r, N);
        for (i = 0; b >= 2 * 48000 / N && i < N; i++, k++) {
            sum += (double)l[i] * l[i];
            if (fabsf(l[i]) > peak)
                peak = fabsf(l[i]);
        }
    }
    return master_db(peak) - master_db((float)sqrt(sum / k));
}

int main(void)
{
    struct master_set p = off;
    float l[N], r[N], l0[N], i0;
    unsigned i;
    for (i = 0; i < N; i++)
        l[i] = l0[i] = r[i] = sinf((float)i), i0 = 0;
    (void)i0;
    master_init(&m);
    master_run(&m, &off, l, r, N);
    CHECK(!memcmp(l, l0, sizeof l), "all off changed the sound");
    p.mid_db = 0.0001f;                     /* on, every band at 0 dB: the same, to rounding */
    CHECK(fabsf(through(&p, 1000, -6) + 6) < 0.05f, "flat EQ at 1 kHz: %.2f", through(&p, 1000, -6));
    p = off, p.lo_db = 6, p.lo_hz = 400;
    CHECK(fabsf(through(&p, 30, -12) + 6) < 0.6f, "low +6 at 30 Hz: %.2f", through(&p, 30, -12));
    CHECK(fabsf(through(&p, 12000, -12) + 12) < 0.3f, "low +6 at 12 kHz: %.2f", through(&p, 12000, -12));
    p = off, p.hi_db = -6, p.hi_hz = 1000;  /* (6 dB an octave: well past the crossover) */
    CHECK(fabsf(through(&p, 16000, -6) + 12) < 0.8f, "high -6 at 16 kHz: %.2f", through(&p, 16000, -6));
    CHECK(fabsf(through(&p, 60, -6) + 6) < 0.3f, "high -6 at 60 Hz: %.2f", through(&p, 60, -6));
    p = off, p.mid_db = 6;
    CHECK(fabsf(through(&p, 1000, -12) + 6.6f) < 1.2f, "mid +6 at 1 kHz: %.2f", through(&p, 1000, -12));
    p = off, p.thr_db = -20, p.ratio = 4;   /* -6 dB in, 14 over: 3.5 over out, -16.5 */
    CHECK(fabsf(through(&p, 200, -6) + 16.5f) < 1.0f, "compressor 4:1 at -20: %.2f", through(&p, 200, -6));
    CHECK(fabsf(through(&p, 200, -30) + 30) < 0.3f, "compressor under its threshold: %.2f", through(&p, 200, -30));
    p.make_db = 6;
    CHECK(fabsf(through(&p, 200, -30) + 24) < 0.3f, "makeup 6: %.2f", through(&p, 200, -30));
    p = off, p.lim_db = -3;
    CHECK(through(&p, 200, 6) < -2.0f && through(&p, 200, 6) > -4.0f, "soft limiter at -3, +6 in: %.2f", through(&p, 200, 6));
    CHECK(fabsf(through(&p, 200, -12) + 12) < 0.3f, "soft limiter, quiet: %.2f", through(&p, 200, -12));
    {                                       /* Shuttle's master is zeroed, never master_init'd */
        static struct master z;
        p = off, p.drive_db = 6;
        for (i = 0; i < N; i++)
            l[i] = r[i] = 0.5f;
        master_run(&z, &p, l, r, N);
        CHECK(l[N - 1] > 0.66f && l[N - 1] < 0.70f, "drive from a zeroed master: %g", l[N - 1]);  /* 2 tanh(0.5 * 3 dB / 2) */
    }
    p = off, p.drive_db = 0.5f;             /* mild: a quiet sine barely changed but for the gain */
    CHECK(fabsf(through(&p, 200, -30) + 30 - master_drive_gain(0.5f)) < 0.05f, "drive 0.5, quiet: %.2f",
          through(&p, 200, -30));
    p.drive_db = 24;                        /* hard: bounded 6 dB over full scale whatever goes in */
    CHECK(through(&p, 200, 6) <= 6.03f && through(&p, 200, 6) > 5.5f, "drive 24, +6 in: %.2f", through(&p, 200, 6));
    CHECK(crest(&p, 200, -6) < 1.75f, "drive 24 nearly flattens a sine: crest %.2f dB", crest(&p, 200, -6));
    p.make_db = 6;                          /* the level after it is makeup's, compressor off or on */
    CHECK(fabsf(through(&p, 200, 6) - 12) < 0.5f, "drive 24, makeup 6: %.2f", through(&p, 200, 6));
    p.thr_db = -20, p.ratio = 4, p.make_db = 0;
    {
        float d0 = through(&p, 200, 6);
        p.make_db = 6;
        CHECK(fabsf(through(&p, 200, 6) - d0 - 6) < 0.1f, "drive 24, compressor, makeup 6: %.2f over %.2f",
              through(&p, 200, 6), d0);
    }
    p = off, p.drive_db = 6;                /* most of the knob is warmth, clipping only at its end */
    CHECK(crest(&p, 200, -6) > 2.75f, "drive 6 at -6, nearly a sine (3.01): crest %.2f dB", crest(&p, 200, -6));
    p.drive_db = 12;
    CHECK(crest(&p, 200, -6) > 2.6f, "drive 12 at -6, warmth: crest %.2f dB", crest(&p, 200, -6));
    p.drive_db = 18;                        /* drive-2's 12 dB, which the user heard as soft */
    CHECK(crest(&p, 200, -6) > 1.8f && crest(&p, 200, -6) < 2.75f, "drive 18 at -6, between: crest %.2f dB",
          crest(&p, 200, -6));
    printf("PASS: master: EQ flat and its three bands, compressor ratio, threshold and makeup, soft limiter, drive, off untouched\n");
    return 0;
}
