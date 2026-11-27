/* Host test of modules/fm, the matrix FM engine (fmx.h): operator 1 alone is a clean sine at
 * the note (A4 440 Hz, its second harmonic 60 dB down; ratio 2 an octave up); an amount into
 * it adds harmonics, more with more, the same either way; a modulator's own envelope takes
 * them away again; modulation upwards (1>2) works; every amount at full, either way, stays
 * bounded; the release ends the voice (exact silence); a seventh note takes the oldest voice;
 * the envelope's times; spread; the labels; the grid's pages. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/fm/fm.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: fm: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N               MOD_RATE

static struct state s;
static float L[N], R[N];
static unsigned told_i = 9999;
static float told_v;
static void param_out(void *c, unsigned i, float v) { (void)c, told_i = i, told_v = v; }
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, param_out };

static void fresh(void)
{
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
    module_desc.set_param(&s, P_SPREAD, 0);    /* mono: the checks below look at one side */
}

static void set(unsigned i, float v);
static void alone(void)                     /* operator 1 only, held: no amounts, out 1 */
{
    unsigned i, j;
    for (i = 0; i < NOPS; i++) {
        for (j = 0; j < NOPS; j++)
            set(P_M(i, j), 0);
        set(P_OUT(i), i ? 0 : 100);
        set(P_ENV(i, 2), 100);
    }
}

static void set(unsigned i, float v) { module_desc.set_param(&s, i, v); }

static void run(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i += MOD_BLOCK)
        module_desc.render(&s, L + i, R + i, MOD_BLOCK);
    for (i = 0; i < n; i++)
        CHECK(isfinite(L[i]) && fabsf(L[i]) <= 2.1f && L[i] == R[i], "sample %u: %g", i, L[i]);
    /* (six notes at 127 in phase: at most 6 x 0.35) */
}

/* the level at hz over frames a..a+n (Goertzel, Hann window), dB */
static float at(float hz, unsigned a, unsigned n)
{
    double w = 2 * cos(2 * M_PI * hz / MOD_RATE), s0, s1 = 0, s2 = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        s0 = L[a + i] * (0.5 - 0.5 * cos(2 * M_PI * i / n)) + w * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 10 * log10f((float)(s1 * s1 + s2 * s2 - w * s1 * s2) + 1e-20f);
}

int main(void)
{
    unsigned i, j, a;
    float f, h2, h3, quiet = 0, bright = 0, pure, up, down;
    {   /* one operator chosen for ops and env, told to the host; env's "all" leaves ops */
        fresh();
        module_desc.set_param(&s, P_OPSEL, 2);
        CHECK(s.p[P_ENVSEL] == 2 && told_i == P_ENVSEL && told_v == 2, "ops' op 3: env on %g", s.p[P_ENVSEL]);
        module_desc.set_param(&s, P_ENVSEL, 1);
        CHECK(s.p[P_OPSEL] == 1 && told_i == P_OPSEL, "env's op 2: ops on %g", s.p[P_OPSEL]);
        module_desc.set_param(&s, P_ENVSEL, NOPS);
        CHECK(s.p[P_OPSEL] == 1, "env's all moved ops to %g", s.p[P_OPSEL]);
        CHECK(module_desc.params[P_OPSEL].flags & MOD_P_NO_STATE, "a state leaves the op chosen");
    }

    fresh();                                /* operator 1 only: a sine at the note */
    alone();
    module_desc.note_on(&s, 69, 127);
    run(N);
    f = at(440, 24000, 8192), h2 = at(880, 24000, 8192), h3 = at(500, 24000, 8192);
    CHECK(f - h2 > 60 && f - h3 > 60, "A4: 440 Hz %.1f, 880 %.1f, 500 %.1f dB", f, h2, h3);
    pure = f - h2;
    fresh();
    alone(), set(P_RATIO(0), 3);            /* ratio 2 */
    module_desc.note_on(&s, 57, 127);
    run(N / 2);
    CHECK(at(440, 4096, 8192) - at(220, 4096, 8192) > 40, "A3 at ratio 2: not 440 Hz");

    for (a = 0; a < 3; a++) {               /* 2>1: harmonics, more with more, the same either way */
        fresh();
        alone(), set(P_M(0, 1), a == 0 ? 20 : a == 1 ? 80 : -80);
        module_desc.note_on(&s, 57, 127);
        run(N / 2);
        f = at(220, 4096, 8192);
        h3 = at(660, 4096, 8192) - f;
        if (a == 0)
            quiet = h3;
        else if (a == 1)
            bright = up = h3;
        else
            down = h3;
    }
    CHECK(bright > quiet + 10, "2>1: the 3rd harmonic at 80 %.1f dB, at 20 %.1f dB", bright, quiet);
    CHECK(fabsf(up - down) < 3, "2>1: the 3rd harmonic at 80 %.1f dB, at -80 %.1f dB", up, down);

    {                                       /* operator 2's own envelope: the brightness goes */
        float early, late;
        fresh();
        alone(), set(P_M(0, 1), 80), set(P_ENV(1, 1), 100), set(P_ENV(1, 2), 0);
        module_desc.note_on(&s, 57, 127);
        run(N);
        early = at(660, 0, 4096) - at(220, 0, 4096), late = at(660, 40000, 4096) - at(220, 40000, 4096);
        CHECK(late < early - 30, "op 2 decayed: the 3rd harmonic %.1f dB early, %.1f dB late", early, late);
    }

    fresh();                                /* depth 0: every amount off, a sine again */
    alone(), set(P_M(0, 1), 80), set(P_M(0, 0), 100), set(P_DEPTH, 0);
    module_desc.note_on(&s, 57, 127);
    run(N / 2);
    CHECK(at(220, 4096, 8192) - at(660, 4096, 8192) > 60, "depth 0: the 3rd harmonic %.1f dB down",
          at(220, 4096, 8192) - at(660, 4096, 8192));
    fresh();                                /* fine 1.5 at ratio 1: A3 sounds as E4 (330 Hz) */
    alone(), set(P_FINE(0), 1.5f);
    module_desc.note_on(&s, 57, 127);
    run(N / 2);
    CHECK(at(330, 4096, 8192) - at(220, 4096, 8192) > 40, "fine 1.5: not 330 Hz");

    fresh();                                /* upwards: 1 into 2, 2 heard */
    alone(), set(P_OUT(0), 0), set(P_OUT(1), 100), set(P_M(1, 0), 80);
    module_desc.note_on(&s, 57, 127);
    run(N / 2);
    f = at(220, 4096, 8192);
    CHECK(f > -40 && at(660, 4096, 8192) - f > -40, "1>2: 220 Hz %.1f dB, 660 %.1f dB", f, at(660, 4096, 8192));

    for (a = 0; a < 2; a++) {               /* every amount at full, either way: bounded */
        fresh();
        for (i = 0; i < NOPS; i++) {
            for (j = 0; j < NOPS; j++)
                set(P_M(i, j), a ? -100 : 100);
            set(P_OUT(i), a ? -100 : 100), set(P_ENV(i, 2), 100);
        }
        set(P_RATIO(3), 19);
        for (i = 0; i < 6; i++)
            module_desc.note_on(&s, 40 + 7 * i, 127);
        run(N / 4);
    }

    fresh();                                /* release: silence, the voice free */
    for (i = 0; i < NOPS; i++)
        set(P_ENV(i, 3), 50);
    module_desc.note_on(&s, 60, 100);
    run(N / 4);
    module_desc.note_off(&s, 60);
    run(N / 2);
    for (i = N / 4; i < N / 2; i++)
        CHECK(L[i] == 0, "release: sound %g at %u", L[i], i);
    for (i = 0; i < NV; i++)
        CHECK(s.v[i].stage == E_IDLE, "voice %u still busy", i);

    fresh();                                /* the seventh note takes the oldest */
    for (i = 0; i < 7; i++)
        module_desc.note_on(&s, 60 + i, 100);
    for (i = 0, a = 0; i < NV; i++)
        a += s.v[i].note == 60;
    CHECK(!a, "note 60 kept its voice");
    module_desc.note_on(&s, 66, 100);       /* the same note again: its own voice */
    for (i = 0, a = 0; i < NV; i++)
        a += s.v[i].note == 66 && s.v[i].stage != E_IDLE;
    CHECK(a == 1, "note 66 in %u voices", a);

    /* operator 1's envelope times as set: attack 500 ms to full, decay 1500 ms (sustain 0)
     * about a tenth at a third of it, release likewise */
    {
        float t_at, d3, r3;
        unsigned t;
        fresh();
        set(P_ENV(0, 0), 500), set(P_ENV(0, 1), 1500), set(P_ENV(0, 2), 0), set(P_ENV(0, 3), 1000);
        module_desc.note_on(&s, 69, 100);
        for (j = 0; j < NV && s.v[j].stage == E_IDLE; j++)
            ;                               /* the note's voice */
        for (t = 0; s.v[j].estage[0] == E_ATTACK && t < 2 * MOD_RATE; t += MOD_BLOCK)
            module_desc.render(&s, L, R, MOD_BLOCK);
        t_at = t * 1000.0f / MOD_RATE;
        for (t = 0; t < MOD_RATE / 2; t += MOD_BLOCK)
            module_desc.render(&s, L, R, MOD_BLOCK);
        d3 = s.v[j].env[0];
        fresh();
        set(P_ENV(0, 0), 1), set(P_ENV(0, 2), 100), set(P_ENV(0, 3), 3000);
        module_desc.note_on(&s, 69, 100);
        for (t = 0; t < MOD_RATE / 10; t += MOD_BLOCK)
            module_desc.render(&s, L, R, MOD_BLOCK);
        module_desc.note_off(&s, 69);
        for (t = 0; t < MOD_RATE; t += MOD_BLOCK)
            module_desc.render(&s, L, R, MOD_BLOCK);
        r3 = s.v[j].env[0];
        CHECK(t_at > 450 && t_at < 550, "attack 500 ms: full at %.0f ms", t_at);
        fresh();                            /* time 200 %: twice as long */
        set(P_ENV(0, 0), 500), set(P_TIME, 200);
        module_desc.note_on(&s, 69, 100);
        for (t = 0; s.v[j].estage[0] == E_ATTACK && t < 3 * MOD_RATE; t += MOD_BLOCK)
            module_desc.render(&s, L, R, MOD_BLOCK);
        CHECK(t * 1000.0f / MOD_RATE > 900 && t * 1000.0f / MOD_RATE < 1100, "time 200 %%: attack 500 ms full at %.0f ms",
              t * 1000.0f / MOD_RATE);
        CHECK(d3 > 0.07f && d3 < 0.14f, "decay 1500 ms: %.3f a third of the way", d3);
        CHECK(r3 > 0.07f && r3 < 0.14f, "release 3000 ms: %.3f a third of the way", r3);
    }

    {                                       /* spread: the first note on the right */
        float l = 0, r = 0;
        fresh();
        set(P_SPREAD, 100);
        module_desc.note_on(&s, 69, 100);
        for (i = 0; i < 4096; i += MOD_BLOCK)
            module_desc.render(&s, L + i, R + i, MOD_BLOCK);
        for (i = 0; i < 4096; i++)
            l += L[i] * L[i], r += R[i] * R[i];
        CHECK(r > 0 && l < 1e-6f * r, "spread 100: the first note left %g, right %g", l, r);
    }

    CHECK(!strcmp(module_desc.label(P_RATIO(1), 2), "1.41") && !module_desc.label(P_M(0, 1), 3), "labels");
    CHECK(!strcmp(params[P_M(0, 1)].name, "2>1") && !strcmp(params[P_M(2, 2)].name, "fb 3")
          && !strcmp(params[P_ENV(3, 3)].name, "rel 4") && NP == 57 && !strcmp(params[P_GLIDE].name, "glide") && P_TIME < 32 && P_FINE(3) < 32, "names");
    CHECK(module_desc.page_map[0] == P_DEPTH && module_desc.page_map[1] == P_TIME, "page 1: depth, time");  /* PLAN 4.2 */
    {                                       /* the pick pages (abi 2.1, the user's design 2026-11-18) */
        const struct mod_pick *pk = module_desc.picks;
        unsigned seen[NP] = { 0 }, n, k;
        CHECK(module_desc.abi >= 0x201 && module_desc.npicks == 3 && module_desc.npages == 5 && !module_desc.grid_rows,
              "picks: %u, pages %u", module_desc.npicks, module_desc.npages);
        CHECK(pk[0].page == 1 && pk[0].param == P_CELL && pk[0].n == 20 && pk[0].cols == 4
              && pk[1].page == 2 && pk[1].param == P_OPSEL && pk[1].n == 4 && pk[1].cols == 1
              && pk[2].page == 3 && pk[2].param == P_ENVSEL && pk[2].n == 5, "the three pick pages");
        for (i = 0; i < 4; i++)             /* row i: into operator i, column j from operator j */
            for (j = 0; j < 4; j++)
                CHECK(pk[0].map[3 * (4 * i + j)] == P_M(i, j) && pk[0].map[3 * (4 * i + j) + 1] == P_ENV(j, 2),
                      "matrix cell %u,%u", i, j);
        for (j = 0; j < 4; j++)
            CHECK(pk[0].map[3 * (16 + j)] == P_OUT(j) && pk[1].map[3 * j] == P_RATIO(j) && pk[2].map[3 * j + 2] == P_ENV(j, 3),
                  "out %u, ratio, release", j);
        CHECK(pk[2].map[12] == MOD_PICK_ALL && pk[2].map[13] == MOD_PICK_ALL && pk[2].map[14] == MOD_PICK_ALL, "env: all");
        CHECK(!strcmp(module_desc.label(P_CELL, 1), "2>1") && !strcmp(module_desc.label(P_CELL, 17), "out 2")
              && !strcmp(module_desc.label(P_CELL, 10), "fb 3") && !strcmp(module_desc.label(P_ENVSEL, 4), "all")
              && !strcmp(module_desc.label(P_OPSEL, 3), "op 4"), "the choices' names");
        for (n = 0; n < module_desc.npages; n++)    /* every parameter reachable: a page or a pick */
            for (k = 0; k < 4; k++)
                if (module_desc.page_map[4 * n + k] < NP)
                    seen[module_desc.page_map[4 * n + k]] = 1;
        for (n = 0; n < 3; n++)
            for (k = 0; k < 3u * pk[n].n; k++)
                if (pk[n].map[k] < NP)
                    seen[pk[n].map[k]] = 1;
        for (n = 0; n < NP; n++)
            CHECK(seen[n], "%s on no page and no pick", params[n].name);
    }
    printf("PASS: fm: a clean sine alone (2nd harmonic %.0f dB down), ratios, an amount brightens "
           "either way, a modulator's envelope, depth, fine, time, upwards, all amounts bounded, release, voices, envelope "
           "times, spread, page 1 the overall four, then the matrix, ops and env picked\n", pure);
    return 0;
}
