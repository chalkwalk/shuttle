/* Host test of modules/drone: sounds with no note, on the set's key;
 * a key moves the root; a mute swells away and costs nothing once gone; the seed changes it and
 * the same seed repeats it; bounded for a minute. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/drone/drone.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: drone: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N (2 * MOD_RATE)

static struct mod_time T = { 1, 0, 1000, 120, 4, 4, 9, 4 };     /* A Aeolian */
static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, 0, &T, 1234 };
static float L[N], R[N], L2[N];
static struct state a, b;

static void run(struct state *s, float *l, float *rr, unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK)
        module_desc.render(s, l + i, rr + i, MOD_BLOCK);
}

static float rms(const float *x, unsigned n)
{
    double e = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        e += x[i] * x[i];
    return (float)sqrt(e / n);
}

/* the level at f, by correlation */
static float at(const float *x, unsigned n, float f)
{
    double c = 0, q = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        c += x[i] * cos(6.283185307 * f * i / MOD_RATE), q += x[i] * sin(6.283185307 * f * i / MOD_RATE);
    return (float)(2 * sqrt(c * c + q * q) / n);
}

int main(void)
{
    unsigned i, k;
    float base, moved;
    memset(&a, 0, sizeof a);
    CHECK(module_desc.create(&a, &host), "create");
    module_desc.set_param(&a, 6, 0.1f);      /* swell: quick, for the test */
    run(&a, L, R, N), run(&a, L, R, N);
    CHECK(rms(L, N) > 0.01f, "silent with no note: %f", rms(L, N));
    base = at(L + N / 2, N / 2, 110.0f);    /* A2 */
    CHECK(base > 5 * at(L + N / 2, N / 2, 123.47f), "not on the key's root: %f", base);
    for (k = 0; k < 30; k++) {              /* bounded, a minute */
        run(&a, L, R, N);
        for (i = 0; i < N; i++)
            CHECK(isfinite(L[i]) && fabsf(L[i]) < 1 && fabsf(R[i]) < 1, "at %u s: %f", k * 2, L[i]);
    }
    CHECK(rms(L, N) > 0.01f, "faded by itself: %f", rms(L, N));
    CHECK(memcmp(L, R, sizeof L), "not stereo");
    module_desc.note_on(&a, 62, 100), module_desc.note_off(&a, 62);   /* a D, anywhere */
    run(&a, L, R, N), run(&a, L, R, N), run(&a, L, R, N);
    moved = at(L + N / 2, N / 2, 73.42f);   /* D2 */
    CHECK(moved > 5 * at(L + N / 2, N / 2, 110.0f * 0.84f), "the key didn't move the root: %f", moved);
    T.key_root = 0;                         /* the set moves: the key's root again */
    run(&a, L, R, N), run(&a, L, R, N), run(&a, L, R, N);
    CHECK(at(L + N / 2, N / 2, 65.41f) > 5 * at(L + N / 2, N / 2, 69.3f), "stayed on the key played");
    T.key_root = 9;
    {   /* every mode's scale, against the textbook */
        static const char want[7][7] = { {0,2,4,6,7,9,11}, {0,2,4,5,7,9,11}, {0,2,4,5,7,9,10}, {0,2,3,5,7,9,10},
                                         {0,2,3,5,7,8,10}, {0,1,3,5,7,8,10}, {0,1,3,5,6,8,10} };
        unsigned m;
        for (m = 0; m < 7; m++)
            for (k = 0; k < 7; k++) {
                CHECK(mt_scale((int)m, (int)k) == want[m][k], "mode %u step %u: %d", m, k, mt_scale((int)m, (int)k));
                CHECK(mt_scale((int)m, (int)k + 7) == want[m][k] + 12, "mode %u step %u an octave up", m, k);
            }
    }
    {   /* the chord: a degree (a scene's), and a chart that moves with the bars */
        struct state c;
        T.key_mode = 3;                     /* Aeolian */
        memset(&c, 0, sizeof c);
        CHECK(module_desc.create(&c, &host), "create");
        module_desc.set_param(&c, 6, 0.1f);
        run(&c, L, R, N), run(&c, L, R, N);
        CHECK(fabsf(c.pitch[0] - 45) < 0.1f && fabsf(c.pitch[1] - 52) < 0.1f && fabsf(c.pitch[3] - 60) < 0.1f,
              "i of A Aeolian: %f %f %f", c.pitch[0], c.pitch[1], c.pitch[3]);
        module_desc.set_param(&c, 7, 6);    /* VI of A Aeolian: F, C and A, under the root */
        run(&c, L, R, N), run(&c, L, R, N), run(&c, L, R, N);
        CHECK(fabsf(c.pitch[0] - 41) < 0.1f && fabsf(c.pitch[1] - 48) < 0.1f && fabsf(c.pitch[3] - 57) < 0.1f,
              "VI: %f %f %f", c.pitch[0], c.pitch[1], c.pitch[3]);
        CHECK(at(L + N / 2, N / 2, 87.31f) > 5 * at(L + N / 2, N / 2, 92.5f), "VI isn't heard on F");
        module_desc.set_param(&c, 7, 1), module_desc.set_param(&c, 8, 1);   /* I5vi4, a bar a chord */
        T.pos = 2 * 96 + 5;                 /* the third bar: vi */
        run(&c, L, R, N), run(&c, L, R, N), run(&c, L, R, N);
        CHECK(fabsf(c.pitch[0] - 41) < 0.1f, "the chart's third bar: %f", c.pitch[0]);
        module_desc.set_param(&c, 9, 2);    /* two bars a chord: bar 3 is the second chord, v */
        run(&c, L, R, N), run(&c, L, R, N), run(&c, L, R, N);
        CHECK(fabsf(c.pitch[0] - 40) < 0.1f, "chord len 2: %f", c.pitch[0]);
        T.pos = 1000;
    }
    module_desc.expr(&a, -1, MOD_X_MUTE, 1);
    run(&a, L, R, N);
    CHECK(rms(L + N / 2, N / 2) == 0 && a.env == 0, "the mute left %f", rms(L + N / 2, N / 2));
    module_desc.expr(&a, -1, MOD_X_MUTE, 0);
    run(&a, L, R, N);
    CHECK(rms(L + N / 2, N / 2) > 0.01f, "didn't come back");
    {   /* the choir and the breath (2026-11-10): the choir alone about as loud as the partials, on
         * the key's root; the vowel moves its colour (u darker than i); the breath adds, pitched an
         * octave over the root; bounded at the most of everything; the same seed repeats */
        static struct state c;
        float part, ch, cu, ci, cen_u, cen_i, br0, br1, pk = 0;
        unsigned j;
        memset(&c, 0, sizeof c), module_desc.create(&c, &host), module_desc.set_param(&c, 6, 0.1f);
        run(&c, L, R, N), run(&c, L, R, N);
        part = rms(L + N / 2, N / 2);
        module_desc.set_param(&c, 10, 100);
        run(&c, L, R, N), run(&c, L, R, N);
        ch = rms(L + N / 2, N / 2);
        printf("  choir: partials %.4f, choir %.4f (%.1f dB); A2 %.4f, B2 %.4f\n", part, ch, 20 * log10f(ch / part),
               at(L + N / 2, N / 2, 110.0f), at(L + N / 2, N / 2, 123.47f));
        CHECK(fabsf(20 * log10f(ch / part)) < 2.5f, "choir 100: %.1f dB against the partials", 20 * log10f(ch / part));
        CHECK(at(L + N / 2, N / 2, 110.0f) > 3 * at(L + N / 2, N / 2, 123.47f), "choir: not on the root");
        {   /* the stack (2026-11-12): the choir's saws raw, five a tone, wider; about as loud */
            static struct state d;
            float sk, dk;
            memcpy(&d, &c, sizeof d);
            module_desc.set_param(&d, 13, 100);
            run(&d, L2, R, N), run(&d, L2, R, N);
            sk = rms(L2 + N / 2, N / 2);
            printf("  stack: %.4f (%.1f dB against the partials); A2 %.4f, B2 %.4f\n", sk, 20 * log10f(sk / part),
                   at(L2 + N / 2, N / 2, 110.0f), at(L2 + N / 2, N / 2, 123.47f));
            CHECK(fabsf(20 * log10f(sk / part)) < 2.5f, "stack 100: %.1f dB against the partials", 20 * log10f(sk / part));
            CHECK(at(L2 + N / 2, N / 2, 110.0f) > 3 * at(L2 + N / 2, N / 2, 123.47f), "stack: not on the root");
            { float cc; unsigned jj; double d_ = 0, e_ = 0;
              for (jj = 1; jj < N / 2; jj++) d_ += (L[N / 2 + jj] - L[N / 2 + jj - 1]) * (double)(L[N / 2 + jj] - L[N / 2 + jj - 1]), e_ += L[N / 2 + jj] * (double)L[N / 2 + jj];
              cc = (float)sqrt(d_ / e_);
              d_ = e_ = 0;
              for (jj = 1; jj < N / 2; jj++) d_ += (L2[N / 2 + jj] - L2[N / 2 + jj - 1]) * (double)(L2[N / 2 + jj] - L2[N / 2 + jj - 1]), e_ += L2[N / 2 + jj] * (double)L2[N / 2 + jj];
              dk = (float)sqrt(d_ / e_);
              printf("  stack: brightness %.0f Hz, the choir's %.0f\n", dk * MOD_RATE / 6.2831853f, cc * MOD_RATE / 6.2831853f); }
        }
        /* brightness: the first difference's level against the level, as a frequency (Hz) */
#define ZC(x, n, out) do { double d_ = 0, e_ = 0; for (j = 1; j < (n); j++) d_ += ((x)[j] - (x)[j - 1]) * ((x)[j] - (x)[j - 1]), \
            e_ += (x)[j] * (x)[j]; (out) = (float)(sqrt(d_ / e_) * MOD_RATE / 6.2831853); } while (0)
        module_desc.set_param(&c, 11, 0), run(&c, L, R, N), run(&c, L, R, N);
        cu = rms(L + N / 2, N / 2); ZC(L + N / 2, N / 2, cen_u);
        module_desc.set_param(&c, 11, 100), run(&c, L, R, N), run(&c, L, R, N);
        ci = rms(L + N / 2, N / 2); ZC(L + N / 2, N / 2, cen_i);
        printf("  vowel u: rms %.4f, brightness %.0f Hz; i: %.4f, %.0f Hz\n", cu, cen_u, ci, cen_i);
        CHECK(cen_i > 1.5f * cen_u, "vowel: i (%.0f) not brighter than u (%.0f)", cen_i, cen_u);
        CHECK(fabsf(20 * log10f(ci / cu)) < 4, "vowel: u %.4f and i %.4f not near one level", cu, ci);
        {   /* the breath alone: the same seed with and without it (the partials don't change) */
            static struct state d;
            float on = 0, off1 = 0, off2 = 0;
            memset(&c, 0, sizeof c), module_desc.create(&c, &host), module_desc.set_param(&c, 6, 0.1f);
            memset(&d, 0, sizeof d), module_desc.create(&d, &host), module_desc.set_param(&d, 6, 0.1f);
            module_desc.set_param(&c, 2, 0), module_desc.set_param(&d, 2, 0);   /* the root alone */
            module_desc.set_param(&d, 12, 100);
            run(&c, L, R, N), run(&d, L2, R, N), run(&c, L, R, N), run(&d, L2, R, N);
            for (i = 0; i < N; i++)
                L2[i] -= L[i];
            for (j = 0; j < 10; j++) {      /* power in tenths of a second, averaged */
                float x = at(L2 + j * (N / 10), N / 10, 220.0f), y = at(L2 + j * (N / 10), N / 10, 300.0f);
                float z = at(L2 + j * (N / 10), N / 10, 160.0f);
                on += x * x, off1 += y * y, off2 += z * z;
            }
            br0 = rms(L, N), br1 = rms(L2, N);
            printf("  breath: alone %.4f (%.1f dB under the partials); 220 Hz %.1f dB over 300, %.1f over 160\n", br1,
                   20 * log10f(br0 / br1), 10 * log10f(on / off1), 10 * log10f(on / off2));
            CHECK(br1 > 0.1f * br0 && br1 < br0, "breath at 100: %.4f against the partials' %.4f", br1, br0);
            CHECK(on > 10 * off1 && on > 10 * off2, "breath: not pitched an octave over the root");
        }
        memset(&c, 0, sizeof c), module_desc.create(&c, &host);
        for (j = 0; j < NP; j++)            /* everything at its most: bounded for 20 s */
            module_desc.set_param(&c, j, params[j].max);
        for (k = 0; k < 10; k++) {
            run(&c, L, R, N);
            for (i = 0; i < N; i++) {
                CHECK(isfinite(L[i]) && isfinite(R[i]), "all up: not finite");
                pk = fmaxf(pk, fmaxf(fabsf(L[i]), fabsf(R[i])));
            }
        }
        printf("  all up: peak %.3f\n", pk);
        CHECK(pk < 1, "all up: peak %f", pk);
    }

    memset(&a, 0, sizeof a), module_desc.create(&a, &host), run(&a, L, R, N);
    memset(&b, 0, sizeof b), module_desc.create(&b, &host), run(&b, L2, R, N);
    CHECK(!memcmp(L, L2, sizeof L), "the same seed, not the same sound");
    host.seed = 1235;
    memset(&b, 0, sizeof b), module_desc.create(&b, &host), run(&b, L2, R, N);
    CHECK(memcmp(L, L2, sizeof L), "another seed, the same sound");

    printf("PASS: drone: no note, on the key, the root moved, a mute swells away, the seed repeats, choir, vowel, breath\n");
    return 0;
}
