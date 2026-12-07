/* fire: a campfire that burns with no notes (msdk/module.h, MOD_F_DRONE), from tools/weather's fire
 * v3 (the user, 2026-11-11: "the new pops are better: much deeper and less tonal"). A low, steady
 * roar (noise low-passed twice at 140 Hz, wandering a little) and a faint hiss over 2.5 kHz; over
 * them crackles, about 12 a second at the defaults, most small, a third of them bringing two to
 * five more 10-60 ms behind (wood splits in runs); each a noise burst through a soft band-pass
 * somewhere in 1.5-5.5 kHz. Now and then a pop: a longer burst with a dull, untuned thump under it
 * (300 Hz at Q 0.7: at Q 6 it rang as a tonal blip). Each its own place in the stereo field.
 *
 * Then a low cut and a high cut (6 dB an octave, msdk/weather.h), both open by default, to clean
 * it up for the mix by ear. A key stokes it (more crackles and pops, by velocity, while held; a pop
 * at once). The track's mute swells it away over `swell`, and once gone it costs nothing.
 *
 * Built as rain is, for this chip (GCC does no modulo scheduling: a loop costs its longest chain
 * of latencies a frame): a crackle runs no filter of its own. Its burst goes into one of four
 * band-passes a side, already through the band's zeros, and the eight run their poles in one loop
 * every block; a pop's thump goes into a band-pass a side at 300 Hz, run in the roar's loop.
 * Crackles start at gaps drawn from their rate, not a random number every frame.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "weather.h"

#ifndef FIRE_GAIN
#define FIRE_GAIN       1.9f                 /* -24 LUFS at the defaults (docs/LEVELS.md; weather_test) */
#endif
#define NBAND           4                    /* the crackles' band-passes, a side (Q 1.5, 1.5-5.5 kHz) */
#define BURST           24                   /* the longest burst, frames (a pop's, 0.5 ms; a crackle 8) */
#define TAIL            (BURST + 2)

enum { P_CRACKLE, P_POPS, P_ROAR, P_LOW, P_HIGH, P_WIDTH, P_SWELL, NP };

static const struct mod_param params[NP] = {
    { "crackle",  "%", 0, 100, 50, MOD_LIN },   /* crackles a second: 50 about 12, 100 three times that */
    { "pops",     "%", 0, 100, 50, MOD_LIN },   /* 50 about one in 2.5 s */
    { "roar",     "%", 0, 100, 50, MOD_LIN },   /* the low rumble under it (and the hiss) */
    { "low cut",  "Hz", WX_LOW_MIN, 4000, WX_LOW_MIN, MOD_EXP },
    { "high cut", "Hz", 300, WX_HIGH_MAX, WX_HIGH_MAX, MOD_EXP },
    { "width",    "%", 0, 100, 100, MOD_LIN },  /* 0 every crackle in the middle */
    { "swell",    "s", 0, 10, 3, MOD_LIN },     /* in and away on the track's mute */
};

struct state {
    float p[NP];
    uint32_t rng, nz, nz2;
    struct wx_walk fl, hf;                  /* the roar's and the hiss's slow wander */
    float bed[2][3], roar_g, hiss_g;        /* each side: two poles at 140 Hz, the hiss's one at 2.5 kHz */
    /* the bursts into each band (and the thumps into the body), already through the band's zeros
     * (1 - z^-2): the bands then run only their poles. The tail spills into the next block. */
    float exc[2][NBAND][MOD_BLOCK + TAIL];
    float bexc[2][MOD_BLOCK + TAIL];
    float y1[2][NBAND], y2[2][NBAND], by1[2], by2[2];
    float b0[NBAND], a1[NBAND], a2[NBAND];  /* the bands' biquads (b2 = -b0) */
    float bb0, ba1, ba2;                    /* the body's */
    float gap, pgap;                        /* frames to the next crackle, the next pop */
    unsigned run;                           /* crackles still to come in this run */
    float run_gap;                          /* frames to the next of them */
    float tab[256];                         /* noise for the bursts (made at create) */
    struct wx_cut cut;
    float env, fade;
    int muted, key;
    float push, push_to;
};

/* log2(x) for x in (0, 1]: the exponent, and the mantissa (1..2) by a quadratic (within 0.005) */
static inline float log2_01(float x)
{
    union { float f; uint32_t u; } v;
    float e;
    v.f = x;
    e = (float)(int)((v.u >> 23) & 255) - 127;
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    return e + v.f * (2.02466578f - 0.34484843f * v.f) - 0.67487759f;
}

/* an RBJ band-pass (peak 1) at hz, q: b0 (b2 = -b0), and the poles */
static void bp_set(float hz, float q, float *b0, float *a1, float *a2)
{
    float w = 2 * WX_PI * hz / MOD_RATE, w2 = w * w;
    float c = 1 - w2 * (0.5f - w2 * (1.0f / 24 - w2 * (1.0f / 720)));
    float sn = w * (1 - w2 * (1.0f / 6 - w2 * (1.0f / 120 - w2 * (1.0f / 5040))));
    float al = sn / (2 * q), a0 = 1.0f / (1 + al);
    *b0 = al * a0, *a1 = 2 * c * a0, *a2 = -(1 - al) * a0;
}

/* frames to the next of `rate` a second, at random (exponential: -ln(u) / rate) */
static float next_gap(struct state *s, float rate)
{
    float lg = log2_01(1.0f - 0.999f * wx_01(&s->rng));
    return (float)MOD_RATE / rate * 0.693147f * -(lg < -0.001f ? lg : -0.001f);   /* (a little over 0 at 1) */
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0xBB67AE85u ^ (host ? host->seed * 2654435761u : 0);
    if (!s->rng)
        s->rng = 1;
    s->nz = s->rng ^ 0x9E3779B9u, s->nz2 = s->rng ^ 0x5BD1E995u;
    wx_walk_init(&s->rng, &s->fl, 1.5f, 0.8f, 1.1f), wx_walk_init(&s->rng, &s->hf, 0.3f, 0.7f, 1.0f);
    s->env = 1, s->key = -1, s->roar_g = s->fl.v, s->hiss_g = s->hf.v;
    for (i = 0; i < 256; i++)
        s->nz = wx_next(s->nz), s->tab[i] = wx_white(s->nz);
    for (i = 0; i < NBAND; i++)             /* 1.5 to 5.5 kHz, evenly in octaves */
        bp_set(1500 * wx_pow2(1.8745f * (float)i / (NBAND - 1)), 1.5f, &s->b0[i], &s->a1[i], &s->a2[i]);
    bp_set(300, 0.7f, &s->bb0, &s->ba1, &s->ba2);
    s->gap = next_gap(s, 12), s->pgap = next_gap(s, 0.4f);
    s->fade = wx_fade(s->p[P_SWELL]);
    wx_cut_set(&s->cut, s->p[P_LOW], s->p[P_HIGH]);
    return 1;
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = v;
    if (i == P_SWELL)
        s->fade = wx_fade(v);
    if (i == P_LOW || i == P_HIGH)
        wx_cut_set(&s->cut, s->p[P_LOW], s->p[P_HIGH]);
}

/* a burst of len frames, decaying by d a frame, at frame `at`, into x (left) and y (right), through
 * the zeros (x(i) - x(i - 2)) of a band whose b0 is in gl, gr */
static void burst(struct state *s, float *restrict x, float *restrict y, unsigned len, float d, float gl, float gr)
{
    const float *restrict tb = s->tab + (unsigned)(wx_01(&s->rng) * (256 - BURST));   /* a stretch of the noise */
    float v[BURST + 2], g;
    unsigned i;
    for (i = 0, g = 1; i < len; i++, g *= d)
        v[i + 2] = g * tb[i];
    v[0] = v[1] = 0;
    for (i = 0; i < len; i++)
        x[i] += gl * (v[i + 2] - v[i]), y[i] += gr * (v[i + 2] - v[i]);
    x[len] -= gl * v[len], y[len] -= gr * v[len];
    x[len + 1] -= gl * v[len + 1], y[len + 1] -= gr * v[len + 1];
}

/* a crackle (or a pop, its thump too) at frame `at` of the block */
static void crackle(struct state *s, unsigned at, int pop, float vg)
{
    float a = wx_01(&s->rng), pan = 0.5f + s->p[P_WIDTH] * 0.01f * (wx_01(&s->rng) - 0.5f);
    float amp = pop ? 0.5f + 0.4f * a : 0.04f + 0.9f * a * a * a * a;   /* most crackles small */
    float dec = pop ? 0.006f : 0.0008f + 0.004f * wx_01(&s->rng), d = wx_pow2(-1.442695f / (dec * MOD_RATE));
    unsigned band = (unsigned)(wx_01(&s->rng) * NBAND);
    float e = amp * 4 * vg * s->b0[band];
    burst(s, s->exc[0][band] + at, s->exc[1][band] + at, pop ? 24 : 8, d, (1 - pan) * e, pan * e);
    if (pop) {                              /* the thump: a dull body, untuned */
        e = amp * 5 * vg * s->bb0;
        burst(s, s->bexc[0] + at, s->bexc[1] + at, 24, d, (1 - pan) * e, pan * e);
    }
}

static void band_run(struct state *s, float *restrict left, float *restrict right, unsigned n)
{
    const float *restrict e0 = s->exc[0][0], *restrict e1 = s->exc[0][1], *restrict e2 = s->exc[0][2], *restrict e3 = s->exc[0][3];
    const float *restrict f0 = s->exc[1][0], *restrict f1 = s->exc[1][1], *restrict f2 = s->exc[1][2], *restrict f3 = s->exc[1][3];
    const float p0 = s->a1[0], p1 = s->a1[1], p2 = s->a1[2], p3 = s->a1[3];
    const float q0 = s->a2[0], q1 = s->a2[1], q2 = s->a2[2], q3 = s->a2[3];
    float l0 = s->y1[0][0], l1 = s->y1[0][1], l2 = s->y1[0][2], l3 = s->y1[0][3];
    float m0 = s->y2[0][0], m1 = s->y2[0][1], m2 = s->y2[0][2], m3 = s->y2[0][3];
    float r0 = s->y1[1][0], r1 = s->y1[1][1], r2 = s->y1[1][2], r3 = s->y1[1][3];
    float t0 = s->y2[1][0], t1 = s->y2[1][1], t2 = s->y2[1][2], t3 = s->y2[1][3];
    unsigned i, j, c;
    for (i = 0; i < n; i++) {
        float a0 = e0[i] + q0 * m0 + p0 * l0, a1 = e1[i] + q1 * m1 + p1 * l1;
        float a2 = e2[i] + q2 * m2 + p2 * l2, a3 = e3[i] + q3 * m3 + p3 * l3;
        float b0 = f0[i] + q0 * t0 + p0 * r0, b1 = f1[i] + q1 * t1 + p1 * r1;
        float b2 = f2[i] + q2 * t2 + p2 * r2, b3 = f3[i] + q3 * t3 + p3 * r3;
        m0 = l0, l0 = a0, m1 = l1, l1 = a1, m2 = l2, l2 = a2, m3 = l3, l3 = a3;
        t0 = r0, r0 = b0, t1 = r1, r1 = b1, t2 = r2, r2 = b2, t3 = r3, r3 = b3;
        left[i] += (a0 + a1) + (a2 + a3), right[i] += (b0 + b1) + (b2 + b3);
    }
    s->y1[0][0] = l0, s->y1[0][1] = l1, s->y1[0][2] = l2, s->y1[0][3] = l3;
    s->y2[0][0] = m0, s->y2[0][1] = m1, s->y2[0][2] = m2, s->y2[0][3] = m3;
    s->y1[1][0] = r0, s->y1[1][1] = r1, s->y1[1][2] = r2, s->y1[1][3] = r3;
    s->y2[1][0] = t0, s->y2[1][1] = t1, s->y2[1][2] = t2, s->y2[1][3] = t3;
    for (j = 0; j < NBAND; j++)             /* the bursts' tails to the front */
        for (c = 0; c < 2; c++) {
            float *x = s->exc[c][j];
            memcpy(x, x + n, TAIL * sizeof(float)), memset(x + TAIL, 0, n * sizeof(float));
        }
}

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    struct state *s = mem;
    float e0, e1, vg, rate, prate;
    unsigned i;

    if (!wx_swell(&s->env, s->fade, s->muted, &e0, &e1)) {
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
    s->push += (s->push_to > s->push ? 0.05f : 0.02f) * (s->push_to - s->push);   /* in 0.5 s, away 1 s */
    vg = FIRE_GAIN * e1 * e1;

    {   /* the roar and the hiss, each side its own noise, and the pops' thump: both sides in one loop */
        const float rk = 1 - 0.98185f, rc = 0.98185f, hk = 1 - 0.72093f, hc = 0.72093f;   /* 140 Hz; 2.5 kHz */
        const float bp1 = s->ba1, bp2 = s->ba2, *restrict bl = s->bexc[0], *restrict br = s->bexc[1];
        float rg1 = 0.24f * s->p[P_ROAR] * 0.02f * wx_walk_run(&s->rng, &s->fl);
        float hg1 = 0.004f * s->p[P_ROAR] * 0.02f * wx_walk_run(&s->rng, &s->hf);
        float rg = s->roar_g * FIRE_GAIN * e0 * e0, hg = s->hiss_g * FIRE_GAIN * e0 * e0;
        float drg = (rg1 * vg - rg) / (float)n, dhg = (hg1 * vg - hg) / (float)n;
        float l1 = s->bed[0][0], l2 = s->bed[0][1], lh = s->bed[0][2];
        float r1 = s->bed[1][0], r2 = s->bed[1][1], rh = s->bed[1][2];
        float u1 = s->by1[0], u2 = s->by2[0], w1 = s->by1[1], w2 = s->by2[1];
        uint32_t a = s->nz, b = s->nz2;
        for (i = 0; i < n; i++) {
            float xl, xr, tl, tr;
            a = wx_next(a), b = wx_next(b), xl = wx_white(a), xr = wx_white(b);
            l1 = rc * l1 + rk * xl, r1 = rc * r1 + rk * xr;
            l2 = rc * l2 + rk * l1, r2 = rc * r2 + rk * r1;
            lh = hc * lh + hk * xl, rh = hc * rh + hk * xr;
            tl = bl[i] + bp2 * u2 + bp1 * u1, tr = br[i] + bp2 * w2 + bp1 * w1;
            u2 = u1, u1 = tl, w2 = w1, w1 = tr;
            rg += drg, hg += dhg;
            left[i] = rg * l2 + hg * (xl - lh) + tl, right[i] = rg * r2 + hg * (xr - rh) + tr;
        }
        s->nz = a, s->nz2 = b, s->roar_g = rg1, s->hiss_g = hg1;
        s->bed[0][0] = l1, s->bed[0][1] = l2, s->bed[0][2] = lh;
        s->bed[1][0] = r1, s->bed[1][1] = r2, s->bed[1][2] = rh;
        s->by1[0] = u1, s->by2[0] = u2, s->by1[1] = w1, s->by2[1] = w2;
        memcpy(s->bexc[0], s->bexc[0] + n, TAIL * sizeof(float)), memset(s->bexc[0] + TAIL, 0, n * sizeof(float));
        memcpy(s->bexc[1], s->bexc[1] + n, TAIL * sizeof(float)), memset(s->bexc[1] + TAIL, 0, n * sizeof(float));
    }

    /* the crackles and pops starting in this block (into the bands, which play them from here on) */
    rate = 12 * s->p[P_CRACKLE] * 0.02f * (1 + 2 * s->push);
    prate = 0.4f * s->p[P_POPS] * 0.02f * (1 + 3 * s->push);
    if (rate > 0.05f)
        while (s->gap < (float)n) {
            crackle(s, s->gap > 0 ? (unsigned)s->gap : 0, 0, vg);
            if (!s->run && wx_01(&s->rng) < 0.3f)   /* a run: two to five more behind it */
                s->run = 2 + (unsigned)(4 * wx_01(&s->rng)), s->run_gap = s->gap + (0.01f + 0.05f * wx_01(&s->rng)) * MOD_RATE;
            s->gap += next_gap(s, rate);
        }
    while (s->run && s->run_gap < (float)n) {
        crackle(s, s->run_gap > 0 ? (unsigned)s->run_gap : 0, 0, vg);
        s->run--, s->run_gap += (0.01f + 0.05f * wx_01(&s->rng)) * MOD_RATE;
    }
    if (prate > 0.005f)
        while (s->pgap < (float)n) {
            crackle(s, s->pgap > 0 ? (unsigned)s->pgap : 0, 1, vg);
            s->pgap += next_gap(s, prate);
        }
    s->gap = s->gap > (float)n ? s->gap - (float)n : 0;
    s->pgap = s->pgap > (float)n ? s->pgap - (float)n : 0;
    s->run_gap = s->run_gap > (float)n ? s->run_gap - (float)n : 0;

    band_run(s, left, right, n);               /* always (a cost the same every block) */
    wx_cut_run(&s->cut, left, right, n);
    wx_ceiling_block(left, right, n);
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    s->key = (int)note, s->push_to = vel / 127.0f;
    s->pgap = 0;                            /* a pop at once: the log settles */
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    if ((int)note == s->key)
        s->push_to = 0, s->key = -1;
}

static void expr(void *mem, int note, unsigned kind, float value)
{
    (void)note;
    if (kind == MOD_X_MUTE)
        ((struct state *)mem)->muted = value > 0.5f;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, tone */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* crackle, pops, roar, low cut */
    4, 5, 6, MOD_PAGE_NONE,   /* high cut, width, swell */
};
static const char *const page_names[2] = { "play", "tone" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "fire", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE, 0, 0, 0,
    "A fire, no notes: a low roar, crackles in runs, a deep pop now and then. A key stokes it.",
    expr,
    0, 0,                                   /* pos, voices */
    2, page_map, page_names,
};
