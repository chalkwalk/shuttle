/* surf: waves on a shore with no notes (msdk/module.h, MOD_F_DRONE), from tools/weather's surf v3
 * (the user, 2026-11-11: "surf is also better too, but I think the lull should get a little
 * quieter"). A wave every `waves` seconds or so (+-25 %): it swells over 2-4 s (noise through a
 * low-pass that opens with it), crashes, and draws back over 2-3 s, its foam a hiss (0.9-5 kHz)
 * that dies over 1.5-2.5 s; each breaks at its own place and runs along the shore across the
 * stereo field. Between waves the sea's wash (noise low-passed twice at 350 Hz), at `sea`: lower
 * than the render's by 4 dB at the default, so the lull is quieter.
 *
 * Then a low cut and a high cut (6 dB an octave, msdk/weather.h), both open by default, to clean
 * it up for the mix by ear. Both sides run in one loop (GCC does no modulo scheduling here: each
 * filter's chain of latencies has the other side's beside it), and each side's noise feeds both
 * the wave's body and its foam (different bands of it). A key brings a wave now, as big as its velocity. The track's mute
 * swells it away over `swell`, and once gone it costs nothing.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "weather.h"

#ifndef SURF_GAIN
#define SURF_GAIN       0.22f                /* -24 LUFS at the defaults (docs/LEVELS.md; surf_test) */
#endif
#define NWAVE           4
#ifndef SURF_TAIL                           /* a wave ends this many of its decays after the crash: 4, -35 dB */
#define SURF_TAIL       4                   /* (the user, 2026-11-13: 5 and 4 heard as 6, -52 dB, in the blind
                                             * round surf-cheap-1; fewer waves at once) */
#endif

enum { P_WAVES, P_SEA, P_FOAM, P_LOW, P_HIGH, P_WIDTH, P_SWELL, NP };

static const struct mod_param params[NP] = {
    { "waves",    "s", 4, 30, 9.5f, MOD_EXP },  /* how long from one wave to the next, about */
    { "sea",      "%", 0, 100, 32, MOD_LIN },   /* the wash between waves (50: the render's) */
    { "foam",     "%", 0, 100, 50, MOD_LIN },   /* the hiss after the crash */
    { "low cut",  "Hz", WX_LOW_MIN, 4000, WX_LOW_MIN, MOD_EXP },
    { "high cut", "Hz", 300, WX_HIGH_MAX, WX_HIGH_MAX, MOD_EXP },
    { "width",    "%", 0, 100, 100, MOD_LIN },  /* 0 every wave in the middle */
    { "swell",    "s", 0, 10, 3, MOD_LIN },     /* in and away on the track's mute */
};

struct wave {
    int on;
    float t, rise, dec, fdec, pan, pan2, size;
    float lp[2][2], flo[2], fhi[2];         /* each side's body low-pass (two poles) and foam band */
    float gb[2], gf[2];                     /* last block's body and foam gains, to glide from */
};

struct state {
    float p[NP];
    uint32_t rng, nz, nz2;
    struct wave w[NWAVE];
    float next;                             /* seconds to the next wave */
    float wash[2][2], wash_g;
    struct wx_cut cut;
    float env, fade;
    int muted;
};

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0xA54FF53Au ^ (host ? host->seed * 2654435761u : 0);
    if (!s->rng)
        s->rng = 1;
    s->nz = s->rng ^ 0x9E3779B9u, s->nz2 = s->rng ^ 0x5BD1E995u;
    s->next = 0.5f, s->env = 1;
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

static void wave_new(struct state *s, float size)
{
    struct wave *p;
    float wd = s->p[P_WIDTH] * 0.01f;
    unsigned k;
    for (k = 0; k < NWAVE && s->w[k].on; k++)
        ;
    if (k == NWAVE)
        return;
    p = &s->w[k];
    memset(p, 0, sizeof *p);
    p->on = 1, p->rise = 2.2f + 1.5f * wx_01(&s->rng), p->dec = 1.8f + 1.2f * wx_01(&s->rng);
    p->fdec = 1.5f + 1.0f * wx_01(&s->rng), p->size = size;
    p->pan = 0.1f + 0.8f * wx_01(&s->rng);     /* it breaks along the shore */
    p->pan2 = p->pan < 0.5f ? p->pan + 0.3f + 0.3f * wx_01(&s->rng) : p->pan - 0.3f - 0.3f * wx_01(&s->rng);
    p->pan = 0.5f + wd * (p->pan - 0.5f), p->pan2 = 0.5f + wd * (p->pan2 - 0.5f);
}

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    struct state *s = mem;
    const float inv = 1.0f / (float)n;
    float e0, e1, v0, v1;
    unsigned i, k, c;

    if (!wx_swell(&s->env, s->fade, s->muted, &e0, &e1)) {
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
    v0 = SURF_GAIN * e0 * e0, v1 = SURF_GAIN * e1 * e1;
    if ((s->next -= WX_BLOCK_S) <= 0) {
        wave_new(s, 0.6f + 0.4f * wx_01(&s->rng));
        s->next = s->p[P_WAVES] * (0.75f + 0.5f * wx_01(&s->rng));
    }

    {   /* the sea's wash, each side its own noise: two poles at 350 Hz, both sides in one loop */
        const float k3 = 1 - 0.95520f, c3 = 0.95520f, wg = s->p[P_SEA] * 0.0072f;   /* 50: the render's 0.36 */
        float a0 = s->wash_g * v0, a1 = wg * v1, da = (a1 - a0) * inv;
        float l1 = s->wash[0][0], l2 = s->wash[0][1], r1 = s->wash[1][0], r2 = s->wash[1][1];
        uint32_t a = s->nz, b = s->nz2;
        for (i = 0; i < n; i++) {
            a = wx_next(a), b = wx_next(b);
            l1 = c3 * l1 + k3 * wx_white(a), r1 = c3 * r1 + k3 * wx_white(b);
            l2 = c3 * l2 + k3 * l1, r2 = c3 * r2 + k3 * r1;
            a0 += da, left[i] = a0 * l2, right[i] = a0 * r2;
        }
        s->nz = a, s->nz2 = b, s->wash_g = wg;
        s->wash[0][0] = l1, s->wash[0][1] = l2, s->wash[1][0] = r1, s->wash[1][1] = r2;
    }

    for (k = 0; k < NWAVE; k++) {          /* each wave: the swell, the crash, then away */
        struct wave *p = &s->w[k];
        float u, e, b, f, m, pn, kb, cb, g[2], gb1[2], gf1[2], gb[2], gf[2], dgb[2], dgf[2];
        const float kfl = 1 - 0.52031f, cfl = 0.52031f, kfh = 1 - 0.88895f, cfh = 0.88895f;   /* the foam: 5 kHz, 900 Hz */
        if (!p->on)
            continue;
        u = p->t / p->rise;
        e = u < 1 ? u * u : wx_pow2(-1.442695f * (p->t - p->rise) / p->dec);
        b = u < 1 ? u * u * u : e;
        f = u < 0.9f ? 0 : u < 1 ? (u - 0.9f) * 10 : wx_pow2(-1.442695f * (p->t - p->rise) / p->fdec);
        m = p->t / (p->rise + 2 * p->dec), m = m > 1 ? 1 : m;
        pn = p->pan + (p->pan2 - p->pan) * m * m * (3 - 2 * m);
        kb = wx_pole(200 + 2600 * b), cb = 1 - kb;
        for (c = 0; c < 2; c++) {
            g[c] = 0.15f + 0.85f * (c ? pn : 1 - pn);
            gb1[c] = p->size * g[c] * 1.6f * e, gf1[c] = p->size * g[c] * f * 0.4f * s->p[P_FOAM] * 0.02f;
            gb[c] = p->gb[c] * v0, gf[c] = p->gf[c] * v0;
            dgb[c] = (gb1[c] * v1 - gb[c]) * inv, dgf[c] = (gf1[c] * v1 - gf[c]) * inv;
        }
        {   /* both sides in one loop: a noise each, through the body's two poles and the foam's band */
            float zl1 = p->lp[0][0], zl2 = p->lp[0][1], fll = p->flo[0], fhl = p->fhi[0];
            float zr1 = p->lp[1][0], zr2 = p->lp[1][1], flr = p->flo[1], fhr = p->fhi[1];
            float gbl = gb[0], gbr = gb[1], gfl = gf[0], gfr = gf[1];
            uint32_t a = s->nz, bb = s->nz2;
            for (i = 0; i < n; i++) {
                float xl, xr;
                a = wx_next(a), bb = wx_next(bb), xl = wx_white(a), xr = wx_white(bb);
                zl1 = cb * zl1 + kb * xl, zr1 = cb * zr1 + kb * xr;
                zl2 = cb * zl2 + kb * zl1, zr2 = cb * zr2 + kb * zr1;
                fll = cfl * fll + kfl * xl, flr = cfl * flr + kfl * xr;
                fhl = cfh * fhl + kfh * xl, fhr = cfh * fhr + kfh * xr;
                gbl += dgb[0], gbr += dgb[1], gfl += dgf[0], gfr += dgf[1];
                left[i] += gbl * zl2 + gfl * (fll - fhl), right[i] += gbr * zr2 + gfr * (flr - fhr);
            }
            s->nz = a, s->nz2 = bb;
            p->lp[0][0] = zl1, p->lp[0][1] = zl2, p->flo[0] = fll, p->fhi[0] = fhl;
            p->lp[1][0] = zr1, p->lp[1][1] = zr2, p->flo[1] = flr, p->fhi[1] = fhr;
        }
        p->gb[0] = gb1[0], p->gb[1] = gb1[1], p->gf[0] = gf1[0], p->gf[1] = gf1[1];
        p->t += WX_BLOCK_S;
        if (u > 1 && p->t - p->rise > SURF_TAIL * p->fdec && p->t - p->rise > SURF_TAIL * p->dec)
            p->on = 0;
    }
    wx_cut_run(&s->cut, left, right, n);
    wx_ceiling_block(left, right, n);
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    (void)note;
    wave_new(s, 0.4f + 0.6f * vel / 127.0f);
    if (s->next < 3)
        s->next = 3;                        /* the sea's own next wave not on top of it */
}

static void note_off(void *mem, unsigned note) { (void)mem, (void)note; }

static void expr(void *mem, int note, unsigned kind, float value)
{
    (void)note;
    if (kind == MOD_X_MUTE)
        ((struct state *)mem)->muted = value > 0.5f;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, tone */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* waves, sea, foam, low cut */
    4, 5, 6, MOD_PAGE_NONE,   /* high cut, width, swell */
};
static const char *const page_names[2] = { "play", "tone" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "surf", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE, 0, 0, 0,
    "Waves on a shore, no notes: swell, crash, foam, the sea between. A key brings a wave.",
    expr,
    0, 0,                                   /* pos, voices */
    2, page_map, page_names,
};
