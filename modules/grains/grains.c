/* grains: a granular effect module (msdk/module.h), stereo. The input is written into a
 * 3 s buffer (not while frozen); grains, short windowed pieces of that buffer, are read
 * back and overlapped, up to 24 at once:
 *   - position: how far back the grains start (0 just behind the input, 100 % three
 *     seconds), spread: a random spread around it;
 *   - size: each grain's length (10 ms - 1 s); pitch: how fast it is read (-24..+24
 *     semitones, the buffer otherwise untouched);
 *   - density: grains a second (each interval jittered a little, so they don't buzz);
 *   - texture: the window, from a smooth bell (0) to nearly square (100);
 *   - stereo: each grain's random place left to right; feedback: the grains written back
 *     with the input; freeze: the buffer kept as it is (the grains keep playing it);
 *   - mix: wet against dry;
 *   - sync: grains on a grid of note values at the host's tempo (msdk/modtime.h), on the
 *     beat, instead of `density`'s jittered stream;
 *   - pitches: each grain's own pitch on top of `pitch`, one at random: off (none), octaves,
 *     fifths and octaves, or the steps of the set's mode within an octave each way (the
 *     input taken to be on the key's root, so the grains stay in the key; `pitch` itself
 *     goes to the nearest step of the mode too).
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "module.h"
#include "modtime.h"

#define LEN             (3 * MOD_RATE)
#define MAXG            24

enum { P_POSITION, P_SIZE, P_PITCH, P_DENSITY, P_SPREAD, P_TEXTURE, P_STEREO, P_FEEDBACK, P_FREEZE, P_MIX, P_SYNC,
       P_PITCHES, NP };
enum { PS_OFF, PS_OCT, PS_FIFTH, PS_SCALE, PS_N };

static const struct mod_param params[NP] = {
    { "position", "%",   0, 100, 20,     MOD_LIN },
    { "size",     "ms",  10, 1000, 120,  MOD_EXP },
    { "pitch",    "st",  -24, 24, 0,     MOD_LIN },
    { "density",  "/s",  0.5f, 100, 12,  MOD_EXP },
    { "spread",   "%",   0, 100, 20,     MOD_LIN },
    { "texture",  "%",   0, 100, 30,     MOD_LIN },
    { "stereo",   "%",   0, 100, 60,     MOD_LIN },
    { "feedback", "%",   0, 95, 0,       MOD_LIN },
    { "freeze",   "",    0, 1, 0,        MOD_INT, MOD_P_HOLD },
    { "mix",      "%",   0, 100, 50,     MOD_LIN },
    { "sync",     "",    0, MT_N - 1, 0, MOD_INT },  /* grains on a note grid instead of density */
    { "pitches",  "",    0, PS_N - 1, 0, MOD_INT },  /* each grain's own: octaves, fifths, the mode */
};
static const char *const ps_names[PS_N] = { "off", "8ves", "5ths", "scale" };

struct grain {
    float pos, step;                        /* where in the buffer (frames, fractional), how fast */
    float t, dt;                            /* 0..1 through the grain */
    float gl, gr;                           /* its place left to right */
    float skew;                             /* frames the right is behind (< 0: the left) */
};

struct state {
    const struct mod_host *host;
    float p[NP];
    float bl[LEN], br[LEN];
    unsigned w;                             /* the next frame written */
    unsigned filled;                        /* frames written so far, up to LEN */
    float acc, next;                        /* grains due: counts to next */
    struct grain g[MAXG];
    unsigned ng;
    uint32_t rng;
};

static float rnd(struct state *s)           /* 0 .. 1 */
{
    uint32_t x = s->rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    s->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

/* 2^x, about 1e-5 relative (no libm), as modules/fm4 */
static float exp2_(float x)
{
    int i = (int)(x < 0 ? x - 1 : x);
    float f = x - (float)i, r = 1 + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    for (; i > 0; i--) r *= 2;
    for (; i < 0; i++) r *= 0.5f;
    return r;
}

static float sqrt_(float x)                 /* a few Newton steps from a power-of-two guess */
{
    float r = 1;
    int i;
    if (x <= 0)
        return 0;
    while (r * r < x) r *= 2;
    while (r * r > 4 * x) r *= 0.5f;
    for (i = 0; i < 5; i++)
        r = 0.5f * (r + x / r);
    return r;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i < NP)
        s->p[i] = x;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x1B873593u ^ mod_seed(host);
    if (!s->rng)
        s->rng = 1;
    s->next = 1;
    return 1;
}

static float tap(const float *buf, float q)  /* buf at q (frames back from 0 wrap round) */
{
    int a;
    unsigned b;
    if (q < 0)
        q += LEN;
    a = (int)q;
    b = (unsigned)a + 1 >= LEN ? 0 : (unsigned)a + 1;
    return buf[a] + (q - (float)a) * (buf[b] - buf[a]);
}

/* The grain's semitones: `pitch`, and with `pitches` one of its choices at random. */
static float grain_pitch(struct state *s)
{
    static const signed char oct[4] = { -12, 0, 0, 12 }, fifth[6] = { -12, -5, 0, 0, 7, 12 };
    unsigned how = (unsigned)(s->p[P_PITCHES] + 0.5f);
    float st = s->p[P_PITCH];
    if (how == PS_OCT)
        return st + oct[(unsigned)(rnd(s) * 4) & 3];
    if (how == PS_FIFTH)
        return st + fifth[(unsigned)(rnd(s) * 6) % 6];
    if (how == PS_SCALE) {
        int bright = mt_key_bright(s->host, -1), d, best = 0, n = (int)(st < 0 ? st - 0.5f : st + 0.5f);
        for (d = 0; d < 29; d++) {          /* pitch to the nearest step, -2 .. +2 octaves */
            int x = mt_scale(bright, d) - 24;
            if (d == 0 || (x - n) * (x - n) < (best - n) * (best - n))
                best = x;
        }
        d = (int)(rnd(s) * 15) % 15;        /* a step from an octave below to one above */
        return (float)(best + mt_scale(bright, d) - 12);
    }
    return st;
}

static void spawn(struct state *s)
{
    struct grain *g;
    float len = s->p[P_SIZE] * (MOD_RATE / 1000.0f), ratio = exp2_(grain_pitch(s) / 12.0f);
    float back, room, pan, most = (float)(s->filled < LEN ? s->filled : LEN) - 2;
    if (s->ng >= MAXG || len < 16)
        return;
    /* how far back it starts: position, spread around it, and room enough that a grain read
     * faster than it is written never passes the input (while it is being written) */
    back = s->p[P_POSITION] / 100.0f * (LEN - MOD_RATE / 2) + s->p[P_SPREAD] / 100.0f * (rnd(s) - 0.5f) * MOD_RATE;
    room = ratio > 1 && !(s->p[P_FREEZE] > 0.5f) ? len * (ratio - 1) + 64 : 64;
    if (back < room)
        back = room;
    if (back > most - 32)                   /* not further back than has been written (the */
        back = most - 32;                   /* skew included) */
    if (s->filled < 64 || back < 2)
        return;
    g = &s->g[s->ng++];
    g->pos = (float)s->w - back;
    if (g->pos < 0)
        g->pos += LEN;
    g->step = ratio;
    g->t = 0;
    g->dt = 1.0f / len;
    pan = 0.5f + s->p[P_STEREO] / 100.0f * (rnd(s) - 0.5f);
    g->gl = sqrt_(1 - pan), g->gr = sqrt_(pan);
    /* one side up to 0.5 ms behind the other (behind: never past what is written): a mono
     * input comes out wide too */
    g->skew = s->p[P_STEREO] / 100.0f * (rnd(s) - 0.5f) * (MOD_RATE / 1000.0f);
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float mix = s->p[P_MIX] / 100.0f, fb = s->p[P_FEEDBACK] / 100.0f;
    unsigned sync = (unsigned)(s->p[P_SYNC] + 0.5f);
    float period = mt_period(s->host, sync), density = period > 0 ? MOD_RATE / period : s->p[P_DENSITY];
    float rate = density / MOD_RATE, overlap = density * s->p[P_SIZE] / 1000.0f;
    float gain = 1.0f / sqrt_(overlap > 1 ? overlap : 1);
    float edge = 0.5f - 0.45f * s->p[P_TEXTURE] / 100.0f, inv_edge = 1.0f / edge;
    int frozen = s->p[P_FREEZE] > 0.5f;
    unsigned i, k;
    if (period > 0) {                       /* on the grid: no jitter, kept on the beat */
        s->next = 1;
        if (s->acc >= 1)
            s->acc = 0;
        s->acc = mt_follow(s->acc, mt_phase(s->host, sync));
    }
    for (i = 0; i < n; i++) {
        float wl = 0, wr = 0;
        s->acc += rate;                     /* a grain when due, the next interval jittered */
        if (s->acc >= s->next) {
            s->acc -= s->next;
            s->next = period > 0 ? 1 : 0.6f + 0.8f * rnd(s);
            spawn(s);
        }
        for (k = 0; k < s->ng; ) {
            struct grain *g = &s->g[k];
            int a = (int)g->pos;
            float f = g->pos - (float)a, e, x, y;
            unsigned b = (unsigned)a + 1 >= LEN ? 0 : (unsigned)a + 1;
            e = g->t < edge ? g->t * inv_edge : g->t > 1 - edge ? (1 - g->t) * inv_edge : 1;
            e = e * e * (3 - 2 * e);        /* smoothstep: the window's shoulders */
            if (g->skew > 0) {               /* one side later: read further back */
                x = s->bl[a] + f * (s->bl[b] - s->bl[a]);
                y = tap(s->br, g->pos - g->skew);
            } else {
                x = tap(s->bl, g->pos + g->skew);
                y = s->br[a] + f * (s->br[b] - s->br[a]);
            }
            wl += e * g->gl * x, wr += e * g->gr * y;
            g->pos += g->step;
            if (g->pos >= LEN)
                g->pos -= LEN;
            g->t += g->dt;
            if (g->t >= 1)
                *g = s->g[--s->ng];         /* done: the last takes its place */
            else
                k++;
        }
        wl *= gain * 1.41f, wr *= gain * 1.41f;
        if (!frozen) {
            s->bl[s->w] = left[i] + fb * wl;
            s->br[s->w] = right[i] + fb * wr;
            if (!(s->bl[s->w] == s->bl[s->w]) || s->bl[s->w] > 8 || s->bl[s->w] < -8)
                s->bl[s->w] = 0;            /* never NaN or running away */
            if (!(s->br[s->w] == s->br[s->w]) || s->br[s->w] > 8 || s->br[s->w] < -8)
                s->br[s->w] = 0;
            if (++s->w >= LEN)
                s->w = 0;
            if (s->filled < LEN)
                s->filled++;
        }
        left[i] += mix * (wl - left[i]);
        right[i] += mix * (wr - right[i]);
    }
}

static const char *label(unsigned i, float x)
{
    int v = (int)(x + 0.5f);
    if (i == P_FREEZE)
        return x > 0.5f ? "frozen" : "live";
    if (i == P_SYNC && v >= 0 && v < MT_N)
        return mt_names[v];
    if (i == P_PITCHES && v >= 0 && v < PS_N)
        return ps_names[v];
    return 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, shape, time */
static const uint8_t page_map[3 * 4] = {
    0, 1, 2, 3,   /* position, size, pitch, density */
    4, 5, 6, 7,   /* spread, texture, stereo, feedback */
    8, 9, 10, 11,   /* freeze, mix, sync, pitches */
};
static const char *const page_names[3] = { "play", "shape", "time" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "grains", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "Granular: pieces of the last 3 s, layered, pitched, free or on the beat; freeze holds them.",
    0, 0, 0,                                /* expr, pos, voices */
    3, page_map, page_names,
};
