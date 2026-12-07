/* rain: rain that falls with no notes (msdk/module.h, MOD_F_DRONE), from tools/weather's rain v3
 * (the user, 2026-11-11: "the rain sounds a bit better"). A bed of far drops (noise from 400 Hz
 * to about 5 kHz), and near ones over it: most a patter on the ground (a 0.5 ms noise burst
 * through a soft band-pass somewhere in 0.6-2.8 kHz), a few a drop on water (a bubble's blip, its
 * pitch rising within its few ms). Drops come at random, 300-900 a second at the defaults, the
 * rate and the bed's level wandering slowly; each its own place in the stereo field.
 *
 * Then a low cut and a high cut (6 dB an octave, msdk/weather.h), both open by default, to clean
 * it up for the mix by ear. A key pushes a shower (more drops, by velocity, while held). The
 * track's mute swells it away over `swell`, and once gone it costs nothing.
 *
 * For this chip (GCC does no modulo scheduling here, so a loop's speed is its longest chain of
 * latencies): the patters do not each run a filter. A patter's burst is added into one of eight
 * band-passes a side (0.6-2.8 kHz, 0.74 octaves apart: at Q 1 each is 1.4 octaves wide), and the
 * eight (four a side) run in one loop, every block, each its two poles: a chain of one multiply
 * and one add (the burst goes in already through the band's zeros). The render's patter rang its Q 1
 * filter for 1-4 ms, but at Q 1 the ring is gone within the burst's millisecond: the same sound.
 * Drops start at gaps drawn from their rate, not a random number every frame.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "weather.h"

#ifndef RAIN_GAIN
#define RAIN_GAIN       0.43f                /* -24 LUFS at the defaults (docs/LEVELS.md; rain_test) */
#endif
#define NBAND           4                    /* the patters' band-passes, a side (Q 1: each 1.4 octaves wide) */
/* The cheaper build (2026-11-13, the user, after the blind round rain-cheap-1: "it's close ... not
 * really a cheap vs expensive difference"; 88 % of the cycles): RAIN_BURST 16 (shorter patters, their
 * level kept), RAIN_NBLIP 2 (two drops on water at once), RAIN_BED_HALF 1 (the bed's noise at half
 * the rate, each second frame between two). The older build: -DRAIN_BURST=24 -DRAIN_NBLIP=4
 * -DRAIN_BED_HALF=0 (tools/scenarios/archive/weather_variants.sh). */
#ifndef RAIN_BURST
#define RAIN_BURST      16
#endif
#ifndef RAIN_BED_HALF
#define RAIN_BED_HALF   1
#endif
#define BURST           RAIN_BURST           /* a patter's noise, frames (0.5 ms) */
#define BURST_GAIN      (BURST == 16 ? 1.2247f : BURST == 12 ? 1.4142f : 1.0f)    /* the shorter burst as loud: sqrt(24 / BURST) */
#ifndef RAIN_NBLIP
#define RAIN_NBLIP      2
#endif
#define NBLIP           RAIN_NBLIP           /* drops on water ringing at once (7 % of 900/s: one or two) */

enum { P_AMOUNT, P_DROPS, P_WATER, P_LOW, P_HIGH, P_WIDTH, P_SWELL, NP };

static const struct mod_param params[NP] = {
    { "amount",   "%", 0, 100, 50, MOD_LIN },   /* drops a second: 50 is 300-900, 100 twice that */
    { "drops",    "%", 0, 100, 50, MOD_LIN },   /* the near drops against the bed */
    { "water",    "%", 0, 100, 7, MOD_LIN },    /* of the drops, how many fall on water */
    { "low cut",  "Hz", WX_LOW_MIN, 4000, WX_LOW_MIN, MOD_EXP },
    { "high cut", "Hz", 300, WX_HIGH_MAX, WX_HIGH_MAX, MOD_EXP },
    { "width",    "%", 0, 100, 100, MOD_LIN },  /* 0 every drop in the middle */
    { "swell",    "s", 0, 10, 3, MOD_LIN },     /* in and away on the track's mute */
};

struct state {
    float p[NP];
    uint32_t rng, nz, nz2;
    struct wx_walk lv, rate;
    float bed[2][3], bed_g;                 /* the bed: a high-pass at 400 Hz, two poles at 5 kHz */
#if RAIN_BED_HALF
    float bed_h[2];                         /* the last half-rate sample, for the frame between */
#endif
    /* the patters' bursts into each band, already through the band's b0 (1 - z^-2): the band then
     * runs only its two poles. The tail spills into the next block. */
    float exc[2][NBAND][MOD_BLOCK + BURST + 2];
    float y1[2][NBAND], y2[2][NBAND];
    float b0[NBAND], a1[NBAND], a2[NBAND];  /* the bands' biquads (b2 = -b0) */
    float gap;                              /* frames to the next drop */
    float tab[256];                         /* noise for the bursts and the blips (made at create) */
    unsigned tp;                            /* where the blips read it */
    /* the drops on water, in lanes run side by side: level, decay, place, an oscillator (cos, sin)
     * and its pitch (a step a frame, how far it rises, 1/its first level) */
    float be[NBLIP], bd[NBLIP], bgl[NBLIP], bgr[NBLIP], bx[NBLIP], by[NBLIP], binc[NBLIP], brise[NBLIP], bie[NBLIP];
    int bleft[NBLIP];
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

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x3C6EF372u ^ (host ? host->seed * 2654435761u : 0);
    if (!s->rng)
        s->rng = 1;
    s->nz = s->rng ^ 0x9E3779B9u, s->nz2 = s->rng ^ 0x5BD1E995u;
    wx_walk_init(&s->rng, &s->lv, 5, 0.8f, 1.2f), wx_walk_init(&s->rng, &s->rate, 4, 300, 900);
    s->env = 1, s->key = -1, s->bed_g = s->lv.v, s->gap = 0;
    for (i = 0; i < 256; i++)
        s->nz = wx_next(s->nz), s->tab[i] = wx_white(s->nz);
    for (i = 0; i < NBAND; i++) {           /* Q 1 band-passes, 600 Hz to 2.8 kHz (RBJ's, peak 1) */
        float w = 2 * WX_PI * 600 * wx_pow2(2.2224f * (float)i / (NBAND - 1)) / MOD_RATE, w2 = w * w;
        float c = 1 - w2 * (0.5f - w2 * (1.0f / 24 - w2 * (1.0f / 720)));
        float sn = w * (1 - w2 * (1.0f / 6 - w2 * (1.0f / 120 - w2 * (1.0f / 5040))));
        float al = sn * 0.5f, a0 = 1.0f / (1 + al);
        s->b0[i] = al * a0, s->a1[i] = 2 * c * a0, s->a2[i] = -(1 - al) * a0;
    }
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

/* a new drop at frame `at` of the block */
static void drop_new(struct state *s, unsigned at, float vg)
{
    float a = wx_01(&s->rng), pan = 0.5f + s->p[P_WIDTH] * 0.01f * (wx_01(&s->rng) - 0.5f);
    float amp = 0.05f + 0.6f * a * a * a;   /* most small */
    if (wx_01(&s->rng) < s->p[P_WATER] * 0.01f) {   /* on water: a bubble's blip, its pitch up within its ring */
        float dec = 0.0015f + 0.003f * wx_01(&s->rng);
        unsigned k;
        for (k = 0; k < NBLIP && s->bleft[k] > 0; k++)
            ;
        if (k == NBLIP)
            return;
        /* (from the block's start: up to 1.3 ms early, which rain hides; so the lanes run together) */
        s->be[k] = amp * 0.35f, s->bie[k] = 1.0f / s->be[k], s->bx[k] = 1, s->by[k] = 0;   /* from sin 0: no click */
        s->binc[k] = (1500 + 2500 * wx_01(&s->rng)) * (1.0f / MOD_RATE), s->brise[k] = 0.15f + 0.25f * wx_01(&s->rng);
        s->bd[k] = wx_pow2(-1.442695f / (dec * MOD_RATE)), s->bleft[k] = (int)(dec * 6 * MOD_RATE);
        s->bgl[k] = 1 - pan, s->bgr[k] = pan;
    } else {                                /* a patter: its burst into a band, decaying as it goes */
        float dec = 0.001f + 0.003f * wx_01(&s->rng), d = wx_pow2(-1.442695f / (dec * MOD_RATE));
        unsigned band = (unsigned)(wx_01(&s->rng) * NBAND), i;
        float e = amp * 3 * vg * s->b0[band] * BURST_GAIN, gl = (1 - pan) * e, gr = pan * e, g;
        float *restrict xl = s->exc[0][band] + at, *restrict xr = s->exc[1][band] + at;
        const float *restrict tb = s->tab + (unsigned)(wx_01(&s->rng) * (256 - BURST));   /* a stretch of the noise */
        float v[BURST + 2];                 /* the burst, decaying; then x(i) - x(i - 2) into the band */
        for (i = 0, g = 1; i < BURST; i++, g *= d)
            v[i + 2] = g * tb[i];
        v[0] = v[1] = 0;
#pragma GCC unroll 2
        for (i = 0; i < BURST; i++)
            xl[i] += gl * (v[i + 2] - v[i]), xr[i] += gr * (v[i + 2] - v[i]);
        xl[BURST] -= gl * v[BURST], xr[BURST] -= gr * v[BURST];
        xl[BURST + 1] -= gl * v[BURST + 1], xr[BURST + 1] -= gr * v[BURST + 1];
    }
}

/* bands k..k+3, both sides: eight chains of a multiply and an add (their two poles) in one loop */
static void band4(struct state *s, unsigned k, float *restrict left, float *restrict right, unsigned n)
{
    const float *restrict e0 = s->exc[0][k], *restrict e1 = s->exc[0][k + 1], *restrict e2 = s->exc[0][k + 2], *restrict e3 = s->exc[0][k + 3];
    const float *restrict f0 = s->exc[1][k], *restrict f1 = s->exc[1][k + 1], *restrict f2 = s->exc[1][k + 2], *restrict f3 = s->exc[1][k + 3];
    const float p0 = s->a1[k], p1 = s->a1[k + 1], p2 = s->a1[k + 2], p3 = s->a1[k + 3];
    const float q0 = s->a2[k], q1 = s->a2[k + 1], q2 = s->a2[k + 2], q3 = s->a2[k + 3];
    float l0 = s->y1[0][k], l1 = s->y1[0][k + 1], l2 = s->y1[0][k + 2], l3 = s->y1[0][k + 3];
    float m0 = s->y2[0][k], m1 = s->y2[0][k + 1], m2 = s->y2[0][k + 2], m3 = s->y2[0][k + 3];
    float r0 = s->y1[1][k], r1 = s->y1[1][k + 1], r2 = s->y1[1][k + 2], r3 = s->y1[1][k + 3];
    float t0 = s->y2[1][k], t1 = s->y2[1][k + 1], t2 = s->y2[1][k + 2], t3 = s->y2[1][k + 3];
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
    s->y1[0][k] = l0, s->y1[0][k + 1] = l1, s->y1[0][k + 2] = l2, s->y1[0][k + 3] = l3;
    s->y2[0][k] = m0, s->y2[0][k + 1] = m1, s->y2[0][k + 2] = m2, s->y2[0][k + 3] = m3;
    s->y1[1][k] = r0, s->y1[1][k + 1] = r1, s->y1[1][k + 2] = r2, s->y1[1][k + 3] = r3;
    s->y2[1][k] = t0, s->y2[1][k + 1] = t1, s->y2[1][k + 2] = t2, s->y2[1][k + 3] = t3;
    for (j = k; j < k + 4; j++)             /* the bursts' tails to the front */
        for (c = 0; c < 2; c++) {
            float *x = s->exc[c][j];
            memcpy(x, x + n, (BURST + 2) * sizeof(float)), memset(x + BURST + 2, 0, n * sizeof(float));
        }
}

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    struct state *s = mem;
    float e0, e1, rt, lv, vg;
    unsigned i, k;

    if (!wx_swell(&s->env, s->fade, s->muted, &e0, &e1)) {
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
    s->push += (s->push_to > s->push ? 2.0f : 1.0f) * WX_BLOCK_S * (s->push_to - s->push);
    rt = wx_walk_run(&s->rng, &s->rate) * s->p[P_AMOUNT] * 0.02f * (1 + 2 * s->push);
    lv = wx_walk_run(&s->rng, &s->lv) * (0.3f + 0.7f * s->p[P_AMOUNT] * 0.02f) * (1 + s->push);
    vg = RAIN_GAIN * s->p[P_DROPS] * 0.02f * e1 * e1;

    {   /* the bed, each side its own noise, both in one loop; its level glided across the block */
        const float hk = 1 - 0.9490f, hc = 0.9490f, lk = 1 - 0.5197f, lc = 0.5197f;   /* 400 Hz; 5 kHz */
        float b0 = s->bed_g * RAIN_GAIN * 0.22f * e0 * e0, b1 = lv * RAIN_GAIN * 0.22f * e1 * e1;
        float db = (b1 - b0) / (float)n;
        float hl = s->bed[0][0], l1 = s->bed[0][1], l2 = s->bed[0][2];
        float hr = s->bed[1][0], r1 = s->bed[1][1], r2 = s->bed[1][2];
        uint32_t a = s->nz, b = s->nz2;
#if RAIN_BED_HALF
        {   /* at 24 kHz: the same corners (400 Hz; 5 kHz), the noise 3 dB down (its power in half the band) */
            const float hk2 = 1 - 0.9006f, hc2 = 0.9006f, lk2 = 1 - 0.2701f, lc2 = 0.2701f;
            float pl = s->bed_h[0], pr = s->bed_h[1];
            b0 *= 0.7071f, db *= 0.7071f;
            for (i = 0; i < n; i += 2) {
                float xl, xr;
                a = wx_next(a), b = wx_next(b), xl = wx_white(a), xr = wx_white(b);
                hl = hc2 * hl + hk2 * xl, hr = hc2 * hr + hk2 * xr;
                l1 = lc2 * l1 + lk2 * (xl - hl), r1 = lc2 * r1 + lk2 * (xr - hr);
                l2 = lc2 * l2 + lk2 * l1, r2 = lc2 * r2 + lk2 * r1;
                b0 += db, left[i] = 0.5f * b0 * (pl + l2), right[i] = 0.5f * b0 * (pr + r2);
                b0 += db, left[i + 1] = b0 * l2, right[i + 1] = b0 * r2;
                pl = l2, pr = r2;
            }
            s->bed_h[0] = pl, s->bed_h[1] = pr;
        }
#else
        for (i = 0; i < n; i++) {
            float xl, xr;
            a = wx_next(a), b = wx_next(b), xl = wx_white(a), xr = wx_white(b);
            hl = hc * hl + hk * xl, hr = hc * hr + hk * xr;
            l1 = lc * l1 + lk * (xl - hl), r1 = lc * r1 + lk * (xr - hr);
            l2 = lc * l2 + lk * l1, r2 = lc * r2 + lk * r1;
            b0 += db, left[i] = b0 * l2, right[i] = b0 * r2;
        }
#endif
        s->nz = a, s->nz2 = b, s->bed_g = lv;
        s->bed[0][0] = hl, s->bed[0][1] = l1, s->bed[0][2] = l2;
        s->bed[1][0] = hr, s->bed[1][1] = r1, s->bed[1][2] = r2;
    }

    /* the drops starting in this block: gaps drawn from the rate (exponential: -ln(u) / rate) */
    if (rt > 1) {
        const float per = (float)MOD_RATE / rt * 0.693147f;
        while (s->gap < (float)n) {
            float lg = log2_01(1.0f - 0.999f * wx_01(&s->rng));
            drop_new(s, s->gap > 0 ? (unsigned)s->gap : 0, vg);
            s->gap -= per * (lg < -0.001f ? lg : -0.001f);  /* (the quadratic is a little over 0 at 1) */
        }
        s->gap -= (float)n;
    }

    /* the bands, always (a cost the same every block, rather than one that comes in bursts) */
    band4(s, 0, left, right, n);

    int ringing = 0;                        /* (NBLIP lanes: the old test read four, past the end at 2) */
    for (unsigned k = 0; k < NBLIP; k++)
        ringing |= s->bleft[k] > 0;
    if (ringing) {
        /* the drops on water: the four lanes side by side (an idle lane is silent: its level 0),
         * each an oscillator turned by its pitch, which rises a step a block as its ring dies (the
         * render's rise within the ring, in 1.3 ms steps); their breath of noise from the table */
        const float *restrict tb = s->tab;
        unsigned tp = s->tp;
        float e[NBLIP], d[NBLIP], x[NBLIP], y[NBLIP], c[NBLIP], sn[NBLIP], gl[NBLIP], gr[NBLIP];
        for (k = 0; k < NBLIP; k++) {
            float w, w2, m;
            int on = s->bleft[k] > 0;
            e[k] = on ? s->be[k] : 0, d[k] = s->bd[k], gl[k] = s->bgl[k] * vg, gr[k] = s->bgr[k] * vg;
            w = 2 * WX_PI * s->binc[k] * (1 + s->brise[k] * (1 - e[k] * s->bie[k])), w2 = w * w;
            c[k] = 1 - w2 * (0.5f - w2 * (1.0f / 24 - w2 * (1.0f / 720)));
            sn[k] = w * (1 - w2 * (1.0f / 6 - w2 * (1.0f / 120 - w2 * (1.0f / 5040))));
            m = 1.5f - 0.5f * (s->bx[k] * s->bx[k] + s->by[k] * s->by[k]);   /* kept on its circle */
            x[k] = s->bx[k] * m, y[k] = s->by[k] * m;
        }
        for (i = 0; i < n; i++) {
            float nz = 0.3f * tb[tp++ & 255], yl = 0, yr = 0;
#pragma GCC unroll 4
            for (k = 0; k < NBLIP; k++) {
                float nx = c[k] * x[k] - sn[k] * y[k], v;
                y[k] = sn[k] * x[k] + c[k] * y[k], x[k] = nx;
                v = (y[k] + nz) * e[k], e[k] *= d[k];
                yl += gl[k] * v, yr += gr[k] * v;
            }
            left[i] += yl, right[i] += yr;
        }
        for (k = 0; k < NBLIP; k++) {
            s->be[k] = e[k], s->bx[k] = x[k], s->by[k] = y[k];
            s->bleft[k] = s->bleft[k] > (int)n ? s->bleft[k] - (int)n : 0;
        }
        s->tp = tp;
    }
    wx_cut_run(&s->cut, left, right, n);
    wx_ceiling_block(left, right, n);
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    s->key = (int)note, s->push_to = vel / 127.0f;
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
    0, 1, 2, 3,   /* amount, drops, water, low cut */
    4, 5, 6, MOD_PAGE_NONE,   /* high cut, width, swell */
};
static const char *const page_names[2] = { "play", "tone" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "rain", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE, 0, 0, 0,
    "Rain, no notes: far drops, near ones pattering, a few on water. A key brings a shower.",
    expr,
    0, 0,                                   /* pos, voices */
    2, page_map, page_names,
};
