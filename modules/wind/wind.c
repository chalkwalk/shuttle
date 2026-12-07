/* wind: a voice that blows with no notes (msdk/module.h, MOD_F_DRONE), from tools/weather's wind,
 * the user's favourite of the four (2026-11-10: "I like the stereo effect of the wind, and the
 * whistle is quite compelling too"). White noise through a band-pass whose centre, width and
 * level follow the gusts; a low rumble under it; in the strongest gusts, a whistle. Each side has
 * its own noise and a little of its own gusting, so it moves across the stereo field. The gusts are slow random
 * walks: `strength` is how hard it blows on average, `gusts` how much it comes and goes.
 *
 * The whistle is wind across an edge: the wind's own noise through one narrow resonance, which
 * stays where it is (the world's edges don't move) and only bends a little with the gust, about a
 * semitone, gliding. Each side is its own edge, a few per cent apart, placed by the set's seed
 * (900 Hz to 1.4 kHz). History (the user, 2026-11-11): v1's two band-passes 1:1.63 swept with the
 * gusts, "a vocal formant ... a siren ... a blown bottle"; v2 an aeolian harp's string stepping
 * across its harmonics, but "the apparent pitch can change, but only a little, and it can bend,
 * presumably because the resonators (the world) don't really move around".
 * Each key held takes a whistle of its own (NKW of them: chords whistle, the user 2026-11-14), which
 * slides to its note over about WH_GLIDE from where that whistle last was (the free one nearest
 * the note, so a chord moves voice by voice), keeps the note while it dies away after the key, and
 * pushes a gust by its velocity (in over about half a second, away over a second). The edges'
 * whistles stay at their edges, in the gusts as with no key: with no key it is the wind as before.
 * The track's mute swells it away (over `swell`) and once gone it costs nothing.
 *
 * The controls move once a block (64 frames) and the gain is glided across the block; the
 * filters' coefficients are a block's. Both sides run in one loop, so each filter's chain of
 * latencies has the other side's beside it.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "weather.h"

#define PI              3.14159265f
#define BLOCK_S         ((float)MOD_BLOCK / MOD_RATE)
#ifndef WIND_GAIN
#define WIND_GAIN       0.118f               /* -24 LUFS at the defaults (docs/LEVELS.md; wind_test) */
#endif
#ifndef WIND_WH
#define WIND_WH         0.2f                 /* the whistle's level: at 50, the strong gusts 3-4 dB up, as v2's string */
#endif
#define WH_Q            110.0f               /* narrow: a tone, still breathing */
#define WH_GLIDE        0.2f                 /* s: the whistle's slide to a key's note (the user, 2026-11-14: a jump was too abrupt) */
#define NKW             4                    /* the keys' whistles: four keys at once (each ~0.3 % of a block) */

enum { P_STRENGTH, P_GUSTS, P_WHISTLE, P_TONE, P_RUMBLE, P_WIDTH, P_SWELL, NP };

static const struct mod_param params[NP] = {
    { "strength", "%", 0, 100, 50, MOD_LIN },  /* how hard it blows, on average */
    { "gusts",   "%", 0, 100, 100, MOD_LIN },   /* 0 steady .. 100 from calm to its strongest */
    { "whistle", "%", 0, 100, 50, MOD_LIN },   /* in the strong gusts (and with a key held) */
    { "tone",    "%", 0, 100, 50, MOD_LIN },   /* the band's centre: below darker, above brighter */
    { "rumble",  "%", 0, 100, 50, MOD_LIN },   /* the low under it */
    { "width",   "%", 0, 100, 70, MOD_LIN },   /* 0 the same both sides .. 100 each its own */
    { "swell",   "s", 0, 10, 3,   MOD_LIN },   /* in and away on the track's mute */
};

/* a smooth random walk, run once a block: a new target every `every` seconds (+-50 %), glided to */
struct walk { float v, to, k, every, lo, hi; int n; };

struct bpc { float g, a1, ga1; };

struct state {
    const struct mod_host *host;
    float p[NP];
    uint32_t rng, nz[2];
    struct walk slow, fast, own[2];
    float body[2][2], rum[2][2];            /* each side's filters' states */
    float gain[2];                          /* last block's, to glide from */
    float wh[2][2], wgain[2];               /* each side's whistle: its band-pass, last block's gain */
    float edge[2], bend[2];                 /* its edge (octaves from 440 Hz, the seed's), and the bend now (octaves) */
    float pit[2];                           /* the edges' whistles' pitch now (octaves from 440 Hz), gliding back to the edge */
    struct walk flut[2];                    /* the whistle's flutter, each side */
    float env, fade;                        /* the mute's swell, 0-1, and its step a block */
    int muted;
    float push;                             /* the gust the keys push (the most of theirs) */
    struct kw {                             /* a key's whistle */
        int key;                            /* its note, -1 never played */
        float pit;                          /* its pitch (octaves from 440 Hz), gliding to the note */
        float push, push_to;                /* its key's velocity, gliding (to 0 once let go) */
        float g[2], bp[2][2];               /* each side's last block's gain, its band-pass */
    } kw[NKW];
};

static float rnd01(struct state *s)
{
    uint32_t r = s->rng;
    r ^= r << 13, r ^= r >> 17, r ^= r << 5;
    s->rng = r;
    return (float)(r >> 8) * (1.0f / 16777216.0f);
}

static void walk_init(struct state *s, struct walk *w, float every, float lo, float hi)
{
    w->every = every, w->lo = lo, w->hi = hi, w->v = w->to = lo + (hi - lo) * rnd01(s), w->n = 0;
    w->k = BLOCK_S / (every * 0.5f);
}

static float walk_run(struct state *s, struct walk *w)
{
    if (w->n <= 0)
        w->to = w->lo + (w->hi - w->lo) * rnd01(s), w->n = (int)(w->every / BLOCK_S * (0.5f + rnd01(s)));
    w->n--;
    w->v += w->k * (w->to - w->v);
    return w->v;
}

static float pow2f(float x)
{
    union { float f; uint32_t u; } v;
    int i = (int)(x + 1024.0f) - 1024;
    float f = x - (float)i;
    v.f = 1.0f + f * (0.6960f + f * (0.2244f + f * 0.0790f));
    v.u += (uint32_t)i << 23;
    return v.f;
}

static float inv_sqrt(float x)              /* 1/sqrt(x): a first guess from the exponent, then Newton */
{
    union { float f; uint32_t u; } v;
    unsigned i;
    v.f = x;
    v.u = 0x5F3759DFu - (v.u >> 1);
    for (i = 0; i < 3; i++)
        v.f = v.f * (1.5f - 0.5f * x * v.f * v.f);
    return v.f;
}

/* a state-variable band-pass's coefficients (tan by its series: fine to a few kHz) */
static struct bpc bp_coef(float hz, float q)
{
    struct bpc c;
    float w, w2;
    hz = hz < 20 ? 20 : hz > 6000 ? 6000 : hz;
    w = PI * hz * (1.0f / MOD_RATE), w2 = w * w;
    c.g = w * (1 + w2 * (0.33333f + w2 * 0.13333f));
    c.a1 = 1.0f / (1.0f + c.g * (c.g + 1.0f / q)), c.ga1 = c.g * c.a1;
    return c;
}

static inline float bp(float *st, struct bpc c, float x)
{
    float v3 = x - st[1], v1 = c.a1 * st[0] + c.ga1 * v3, v2 = st[1] + c.g * v1;
    st[0] = 2 * v1 - st[0], st[1] = 2 * v2 - st[1];
    return v1;
}

static void set_fade(struct state *s)
{
    float sw = s->p[P_SWELL];
    s->fade = sw > 0.01f ? BLOCK_S / sw : 1;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x6A09E667u ^ (host ? host->seed * 2654435761u : 0);
    if (!s->rng)
        s->rng = 1;
    s->nz[0] = s->rng ^ 0x9E3779B9u, s->nz[1] = s->rng ^ 0x7F4A7C15u;
    walk_init(s, &s->slow, 6, 0, 1), walk_init(s, &s->fast, 0.9f, -1, 1);
    walk_init(s, &s->own[0], 2.5f, -1, 1), walk_init(s, &s->own[1], 2.5f, -1, 1);
    walk_init(s, &s->flut[0], 0.25f, 0.55f, 1), walk_init(s, &s->flut[1], 0.25f, 0.55f, 1);
    {   /* two edges, a few per cent apart (their own numbers: the gusts as they were) */
        uint32_t r = s->rng ^ 0x85EBCA6Bu;
        s->edge[0] = 1.03238f + 0.6f * wx_01(&r);  /* 900 Hz (log2(900 / 440)) and up to 0.6 octave */
        s->edge[1] = s->edge[0] + (wx_01(&r) < 0.5f ? -1.0f : 1.0f) * (0.04f + 0.06f * wx_01(&r));
        s->pit[0] = s->edge[0], s->pit[1] = s->edge[1];
    }
    for (i = 0; i < NKW; i++)
        s->kw[i].key = -1, s->kw[i].pit = s->edge[i & 1];
    s->env = 1;
    set_fade(s);
    return 1;
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    if (i < NP)
        s->p[i] = v;
    if (i == P_SWELL)
        set_fade(s);
}

/* unity up to 0.7, then bent smoothly to 0.99 and held there (drone's) */
static inline float ceiling(float x)
{
    float a = x < 0 ? -x : x, u = (a - 0.7f) * (1.0f / 0.3f);
    u = u < 0 ? 0 : u > 2 ? 2 : u;
    a = a <= 0.7f ? a : 0.7f + 0.29f * (u - 0.25f * u * u);
    return x < 0 ? -a : a;
}

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    struct state *s = mem;
    const float st = s->p[P_STRENGTH] * 0.01f, gu = s->p[P_GUSTS] * 0.01f, wd = s->p[P_WIDTH] * 0.01f;
    const float tone = pow2f((s->p[P_TONE] - 50) * 0.02f), rumble = s->p[P_RUMBLE] * 0.02f;
    const float whistle = s->p[P_WHISTLE] * 0.02f, rk = 1 - 0.988f;   /* the rumble's low-pass: ~90 Hz */
    float e0 = s->env, e1, gs, gf, wsum = 0, g[2], wg[2], fl[2], wgust = 0, kg[NKW][2];
    struct bpc cb[2], cw[2], ck[NKW][2];
    uint32_t a = s->nz[0], b = s->nz[1];
    unsigned i, c, j, nk = 0;
    struct kw *on[NKW];

    e1 = s->muted ? e0 - s->fade : e0 + s->fade;
    s->env = e1 = e1 < 0 ? 0 : e1 > 1 ? 1 : e1;
    if (e0 == 0 && e1 == 0) {               /* swelled away: no cost */
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
    for (j = 0, s->push = 0; j < NKW; j++) {
        struct kw *k = &s->kw[j];
        k->push += (k->push_to > k->push ? 1.0f : 0.5f) * BLOCK_S * (k->push_to - k->push) * 2.0f;
        s->push = k->push > s->push ? k->push : s->push;
    }
    gs = walk_run(s, &s->slow), gf = walk_run(s, &s->fast);
    for (c = 0; c < 2; c++) {
        /* its mean is `strength`; gusts swing it from calm to twice that, the fast flutter on top,
         * and each side a little of its own (more with width) */
        float x = st * (1 - gu) + gu * 2 * st * gs, w;
        x += x * gu * 0.25f * gf + 0.1f * gu * wd * walk_run(s, &s->own[c]) + 0.35f * s->push;
        x = x < 0 ? 0 : x > 1.2f ? 1.2f : x;
        cb[c] = bp_coef((220 + 950 * x + 60 * c) * tone, 0.7f + 1.6f * x);
        g[c] = 0.15f + 0.85f * x;
        w = x - 0.35f * s->push - 0.6f;     /* the edges whistle only in the strong gusts (a key's */
        w = w > 0 ? w * 2.5f : 0;           /* push aside: it whistles its own) */
        wgust = w > wgust ? w : wgust;
        {   /* the edge, bent a little by the gust (+-1 semitone over the whistling range, gliding
             * 0.15 s) with a flutter of a sixth of one; a narrow band passes noise in proportion to
             * its centre, so each pitch's whistle as loud */
            float hz, to = 0.17f * (x - 0.85f) + 0.014f * gf;
            s->pit[c] += BLOCK_S / WH_GLIDE * (s->edge[c] - s->pit[c]);
            s->bend[c] += BLOCK_S / 0.15f * (to - s->bend[c]);
            hz = 440.0f * pow2f(s->pit[c] + s->bend[c]);
            cw[c] = bp_coef(hz, WH_Q);
            fl[c] = walk_run(s, &s->flut[c]);
            wg[c] = w * whistle * WIND_WH * fl[c] * inv_sqrt(hz * (1.0f / 1000));
        }
        wsum += wg[c] + s->wgain[c];
    }
    for (j = 0; j < NKW; j++) {             /* the keys' whistles: those sounding, or that just did */
        struct kw *k = &s->kw[j];
        float lev = k->push * 0.4f, hz;
        if (k->push_to > 0 && wgust > lev)  /* held: the gusts whistle it louder too */
            lev = wgust;
        else if (k->push_to == 0 && lev < 0.01f)   /* let go and 30 dB down: out within this block */
            lev = 0;                        /* (its push falls for seconds more, unheard, at a cost) */
        if (k->key < 0 || (lev < 1e-4f && k->g[0] + k->g[1] < 1e-6f)) {
            k->g[0] = k->g[1] = 0;
            continue;
        }
        k->pit += BLOCK_S / WH_GLIDE * ((k->key - 69) * (1.0f / 12) - k->pit);
        for (c = 0; c < 2; c++) {
            hz = 440.0f * pow2f(k->pit + s->bend[c]);
            ck[nk][c] = bp_coef(hz, WH_Q);
            kg[nk][c] = lev * whistle * WIND_WH * fl[c] * inv_sqrt(hz * (1.0f / 1000));
        }
        on[nk++] = k;
    }

    {
        const float inv = 1.0f / (float)n, v0 = WIND_GAIN * e0 * e0, v1 = WIND_GAIN * e1 * e1;
        float gl = s->gain[0] * v0, gr = s->gain[1] * v0;
        const float dgl = (g[0] * v1 - gl) * inv, dgr = (g[1] * v1 - gr) * inv;
        const float rl = (0.3f + 0.9f * g[0]) * rumble * 6 * v1, rr = (0.3f + 0.9f * g[1]) * rumble * 6 * v1;
        float *bl = s->body[0], *br = s->body[1], *ql = s->rum[0], *qr = s->rum[1];
        const int whistling = wsum > 1e-5f;
        /* the filters' states in locals for the block: through the pointers, each store to left
         * might be one of them, so every sample reloaded them inside the filters' feedback */
        float Bl[2] = { bl[0], bl[1] }, Br[2] = { br[0], br[1] }, Ql[2] = { ql[0], ql[1] }, Qr[2] = { qr[0], qr[1] };
        for (i = 0; i < n; i++) {
            float xl, xr, yl, yr;
            a ^= a << 13, a ^= a >> 17, a ^= a << 5;
            b ^= b << 13, b ^= b >> 17, b ^= b << 5;
            xl = (float)(int32_t)a * (1.0f / 2147483648.0f), xr = (float)(int32_t)b * (1.0f / 2147483648.0f);
            gl += dgl, gr += dgr;
            yl = gl * bp(Bl, cb[0], xl), yr = gr * bp(Br, cb[1], xr);
            /* the rumble: the other side's noise, low-passed twice (two noises a side, one each) */
            Ql[0] += rk * (xr - Ql[0]), Ql[1] += rk * (Ql[0] - Ql[1]);
            Qr[0] += rk * (xl - Qr[0]), Qr[1] += rk * (Qr[0] - Qr[1]);
            left[i] = yl + rl * Ql[1], right[i] = yr + rr * Qr[1];
        }
        bl[0] = Bl[0], bl[1] = Bl[1], br[0] = Br[0], br[1] = Br[1];
        ql[0] = Ql[0], ql[1] = Ql[1], qr[0] = Qr[0], qr[1] = Qr[1];
        if (whistling) {                    /* the same noise again: the whistle is the wind's own */
            float *wl_ = s->wh[0], *wr_ = s->wh[1], wl = s->wgain[0] * v0, wr = s->wgain[1] * v0;
            const float dwl = (wg[0] * v1 - wl) * inv, dwr = (wg[1] * v1 - wr) * inv;
            const struct bpc c0 = cw[0], c1 = cw[1];
            float Wl[2] = { wl_[0], wl_[1] }, Wr[2] = { wr_[0], wr_[1] };   /* (in locals, as the body's) */
            a = s->nz[0], b = s->nz[1];
            for (i = 0; i < n; i++) {
                float xl, xr;
                a ^= a << 13, a ^= a >> 17, a ^= a << 5;
                b ^= b << 13, b ^= b >> 17, b ^= b << 5;
                xl = (float)(int32_t)a * (1.0f / 2147483648.0f), xr = (float)(int32_t)b * (1.0f / 2147483648.0f);
                wl += dwl, wr += dwr;
                left[i] += wl * bp(Wl, c0, xl), right[i] += wr * bp(Wr, c1, xr);
            }
            wl_[0] = Wl[0], wl_[1] = Wl[1], wr_[0] = Wr[0], wr_[1] = Wr[1];
        }
        for (j = 0; j < nk; j++) {          /* each key's whistle: the same noise, its own band */
            struct kw *k = on[j];
            float *wl_ = k->bp[0], *wr_ = k->bp[1], wl = k->g[0] * v0, wr = k->g[1] * v0;
            const float dwl = (kg[j][0] * v1 - wl) * inv, dwr = (kg[j][1] * v1 - wr) * inv;
            const struct bpc c0 = ck[j][0], c1 = ck[j][1];
            float Wl[2] = { wl_[0], wl_[1] }, Wr[2] = { wr_[0], wr_[1] };   /* (in locals, as the body's) */
            a = s->nz[0], b = s->nz[1];
            for (i = 0; i < n; i++) {
                float xl, xr;
                a ^= a << 13, a ^= a >> 17, a ^= a << 5;
                b ^= b << 13, b ^= b >> 17, b ^= b << 5;
                xl = (float)(int32_t)a * (1.0f / 2147483648.0f), xr = (float)(int32_t)b * (1.0f / 2147483648.0f);
                wl += dwl, wr += dwr;
                left[i] += wl * bp(Wl, c0, xl), right[i] += wr * bp(Wr, c1, xr);
            }
            wl_[0] = Wl[0], wl_[1] = Wl[1], wr_[0] = Wr[0], wr_[1] = Wr[1];
            k->g[0] = kg[j][0], k->g[1] = kg[j][1];
        }
        /* width: 0 both sides the same, 100 each its own */
        {
            const float k = 0.5f - 0.5f * wd;
            for (i = 0; i < n; i++) {
                float l = left[i], r = right[i];
                left[i] = l + k * (r - l), right[i] = r + k * (l - r);
            }
            /* the ceiling only when the block reaches it: it is a branchy chain, ~100 cycles a frame */
            if (wx_over(left, right, n, 0.7f))
                for (i = 0; i < n; i++)
                    left[i] = ceiling(left[i]), right[i] = ceiling(right[i]);
        }
    }
    s->gain[0] = g[0], s->gain[1] = g[1], s->wgain[0] = wg[0], s->wgain[1] = wg[1];
    s->nz[0] = a, s->nz[1] = b;
}

/* A key takes its own whistle again, else the free one (its key let go) nearest its note, so it
 * slides the least; with all held, the softest. */
static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    const float to = ((int)note - 69) * (1.0f / 12);
    struct kw *best = 0;
    float d, bd = 1e9f;
    unsigned j;
    for (j = 0; j < NKW && s->kw[j].key != (int)note; j++)
        ;
    if (j < NKW)
        best = &s->kw[j];
    for (j = 0; !best && j < NKW; j++) {
        struct kw *k = &s->kw[j];
        d = k->pit > to ? k->pit - to : to - k->pit;
        if (k->push_to == 0 && d < bd)
            bd = d, best = k;
    }
    if (!best)
        for (best = &s->kw[0], j = 1; j < NKW; j++)
            if (s->kw[j].push < best->push)
                best = &s->kw[j];
    best->key = (int)note, best->push_to = vel / 127.0f;
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned j;
    for (j = 0; j < NKW; j++)
        if (s->kw[j].key == (int)note)
            s->kw[j].push_to = 0;           /* (the whistle keeps the note while it dies away) */
}

static void expr(void *mem, int note, unsigned kind, float value)
{
    (void)note;
    if (kind == MOD_X_MUTE)
        ((struct state *)mem)->muted = value > 0.5f;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, voice */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* strength, gusts, whistle, tone */
    4, 5, 6, MOD_PAGE_NONE,   /* rumble, width, swell */
};
static const char *const page_names[2] = { "play", "voice" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "wind", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE, 0, 0, 0,
    "Wind, no notes: gusts, a rumble, whistles. A key tunes the whistle and pushes a gust.",
    expr,
    0, 0,                                   /* pos, voices */
    2, page_map, page_names,
};
