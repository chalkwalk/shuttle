/* weather.h: the pieces the weather engines (modules/rain, modules/surf) share: a noise, slow
 * random walks run once a block, a 6 dB/oct low cut and high cut to sweep by ear (the user,
 * 2026-11-11: "a super simple 6db/oct low pass and high pass ... both start fully open"), the
 * mute's swell, and the drone's ceiling. Everything is in the caller's state: no statics (two
 * tracks can share a module's image, docs/MODULES.md).
 * SPDX-License-Identifier: MIT */
#ifndef ELZ_WEATHER_H
#define ELZ_WEATHER_H

#include <stdint.h>
#include "module.h"

#define WX_PI           3.14159265f
#define WX_BLOCK_S      ((float)MOD_BLOCK / MOD_RATE)

static inline uint32_t wx_next(uint32_t r) { r ^= r << 13, r ^= r >> 17, r ^= r << 5; return r; }
static inline float wx_white(uint32_t r) { return (float)(int32_t)r * (1.0f / 2147483648.0f); }
static inline float wx_01(uint32_t *r) { *r = wx_next(*r); return (float)(*r >> 8) * (1.0f / 16777216.0f); }

static inline float wx_pow2(float x)
{
    union { float f; uint32_t u; } v;
    int i = (int)(x + 1024.0f) - 1024;
    float f = x - (float)i;
    v.f = 1.0f + f * (0.6960f + f * (0.2244f + f * 0.0790f));
    v.u += (uint32_t)i << 23;
    return v.f;
}

/* a one-pole's coefficient for a corner at hz: 1 - e^(-2 pi hz / rate) */
static inline float wx_pole(float hz) { return 1.0f - wx_pow2(-2 * WX_PI * 1.442695f * hz * (1.0f / MOD_RATE)); }

/* a smooth random walk, run once a block: a new aim every `every` seconds (+-50 %), glided to */
struct wx_walk { float v, to, k, every, lo, hi; int n; };

static inline void wx_walk_init(uint32_t *r, struct wx_walk *w, float every, float lo, float hi)
{
    w->every = every, w->lo = lo, w->hi = hi, w->v = w->to = lo + (hi - lo) * wx_01(r), w->n = 0;
    w->k = WX_BLOCK_S / (every * 0.5f);
}

static inline float wx_walk_run(uint32_t *r, struct wx_walk *w)
{
    if (w->n <= 0)
        w->to = w->lo + (w->hi - w->lo) * wx_01(r), w->n = (int)(w->every / WX_BLOCK_S * (0.5f + wx_01(r)));
    w->n--;
    w->v += w->k * (w->to - w->v);
    return w->v;
}

/* The low cut and the high cut, 6 dB an octave each, on both sides. Open (low cut at its
 * lowest, high cut at its highest) they are not run. */
#define WX_LOW_MIN      20.0f
#define WX_HIGH_MAX     20000.0f
struct wx_cut { float lk, hk, lz[2], hz[2]; int lo_on, hi_on; };

static inline void wx_cut_set(struct wx_cut *c, float low_hz, float high_hz)
{
    c->lo_on = low_hz > WX_LOW_MIN * 1.01f, c->lk = wx_pole(low_hz);
    c->hi_on = high_hz < WX_HIGH_MAX * 0.99f, c->hk = wx_pole(high_hz);
}

static inline void wx_cut_run(struct wx_cut *c, float *l, float *r, unsigned n)
{
    unsigned i;
    if (c->lo_on) {
        float a = c->lz[0], b = c->lz[1], k = c->lk;
        for (i = 0; i < n; i++)
            a += k * (l[i] - a), b += k * (r[i] - b), l[i] -= a, r[i] -= b;
        c->lz[0] = a, c->lz[1] = b;
    }
    if (c->hi_on) {
        float a = c->hz[0], b = c->hz[1], k = c->hk;
        for (i = 0; i < n; i++)
            a += k * (l[i] - a), b += k * (r[i] - b), l[i] = a, r[i] = b;
        c->hz[0] = a, c->hz[1] = b;
    }
}

/* the mute's swell: env 0-1 moved by fade a block; returns 0 once gone (render nothing) */
static inline int wx_swell(float *env, float fade, int muted, float *e0, float *e1)
{
    float e = *env;
    *e0 = e, e = muted ? e - fade : e + fade;
    *env = *e1 = e < 0 ? 0 : e > 1 ? 1 : e;
    return !(*e0 == 0 && *e1 == 0);
}

static inline float wx_fade(float swell_s) { return swell_s > 0.01f ? WX_BLOCK_S / swell_s : 1; }

/* unity up to 0.7, then bent smoothly to 0.99 and held there (drone's) */
static inline float wx_ceiling(float x)
{
    float a = x < 0 ? -x : x, u = (a - 0.7f) * (1.0f / 0.3f);
    u = u < 0 ? 0 : u > 2 ? 2 : u;
    a = a <= 0.7f ? a : 0.7f + 0.29f * (u - 0.25f * u * u);
    return x < 0 ? -a : a;
}

/* any sample of the block at 0.7 or over: a float's bits less its sign are in the order of its
 * size, so an integer compare, ORed (no branch: a max here was one, ~100 cycles a frame) */
static inline int wx_over(const float *restrict l, const float *restrict r, unsigned n, float lim)
{
    union { float f; uint32_t u; } t;
    const uint32_t *restrict a = (const uint32_t *)l, *restrict b = (const uint32_t *)r;
    uint32_t over = 0, k;
    unsigned i;
    t.f = lim, k = t.u;
    for (i = 0; i < n; i++)
        over |= (uint32_t)((a[i] & 0x7FFFFFFFu) > k) | (uint32_t)((b[i] & 0x7FFFFFFFu) > k);
    return over != 0;
}

/* the ceiling over a block, both sides: only when the block reaches 0.7 (rarely), as the ceiling
 * itself is a branchy chain (about 100 cycles a frame on this chip) */
static inline void wx_ceiling_block(float *restrict l, float *restrict r, unsigned n)
{
    unsigned i;
    if (wx_over(l, r, n, 0.7f))
        for (i = 0; i < n; i++)
            l[i] = wx_ceiling(l[i]), r[i] = wx_ceiling(r[i]);
}

#endif
