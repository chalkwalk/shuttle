/* organism: eight sines that play on one another, with no notes (msdk/module.h, MOD_F_DRONE).
 * docs/AMBIENT.md's first candidate (after the Lyra-8's way of working; the user, 2026-11-11: "go
 * ahead"). Four pairs of tones on the set's key: root, fifth, octave and twelfth. The two of a
 * pair sit `beat` apart, so each pair beats slowly. Each pair frequency-modulates the next, the
 * last the first: a ring (`cross`), so what one does comes back round to it, and the sound is
 * unstable on purpose. Each voice also modulates itself (`self`): from a sine towards a saw, then
 * a rasp. A "hyper" LFO, two square waves at rates a golden ratio apart combined by `mode` (and,
 * or, xor), opens and shuts the ring's depth in a rhythm that takes long to repeat. Each pair's
 * level wanders on its own (`motion`), as hands on the plates would; `pairs` keeps the first one to
 * four sounding (the silent ones still play on the ring). `grit` drives it into a soft clip.
 *
 * A key moves the root (by a glide, as drone's) and, while held, stirs the ring by its velocity
 * (deeper, and more of itself). The track's mute swells it away over `swell`; once gone it costs
 * nothing.
 *
 * Built for this chip: all eight voices in one loop, fixed (a cost the same every block, whatever
 * the pairs), each reading the others' outputs of the frame before, so no voice waits on another
 * within a frame; their outputs go to a buffer, mixed in a second loop. Phases are 32-bit integers,
 * which wrap for free; the sine is a parabola. Everything slow (pitch, levels, the hyper LFO) is
 * once a block.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "modtime.h"
#include "weather.h"

#ifndef ORG_GAIN
#define ORG_GAIN        0.050f              /* -24 LUFS at the defaults (docs/LEVELS.md; organism_test) */
#endif
#ifndef CROSS_MAX
#define CROSS_MAX       0.4f            /* turns: past 60 it brightens, past 80 it tips into chaos */
#endif
#define NPAIR           4
#define NV              (2 * NPAIR)

enum { P_ROOT, P_OCTAVE, P_BEAT, P_CROSS, P_SELF, P_HYPER, P_RATE, P_MODE, P_PAIRS, P_MOTION, P_GRIT, P_SWELL, NP };

static const struct mod_param params[NP] = {
    { "root",   "",  -1, 11, -1, MOD_INT },
    { "octave", "",  1, 4, 2,    MOD_INT },     /* the root's: 2 is C2-B2 */
    { "beat",   "%", 0, 100, 30, MOD_LIN },     /* the two of a pair apart: 100 is 40 cents */
    { "cross",  "%", 0, 100, 30, MOD_LIN },     /* each pair modulating the next, round a ring */
    { "self",   "%", 0, 100, 15, MOD_LIN },     /* each voice modulating itself */
    { "hyper",  "%", 0, 100, 50, MOD_LIN },     /* how far the hyper LFO shuts the ring */
    { "rate",   "Hz", 0.05f, 12, 0.7f, MOD_EXP },   /* the hyper LFO's first square (the second 0.618 of it) */
    { "mode",   "",  0, 2, 0,    MOD_INT },     /* and, or, xor */
    { "pairs",  "",  1, 4, 4,    MOD_INT },
    { "motion", "%", 0, 100, 50, MOD_LIN },     /* the pairs' levels and tunings wandering */
    { "grit",   "%", 0, 100, 0,  MOD_LIN },
    { "swell",  "s", 0, 10, 3,   MOD_LIN },
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint32_t rng;
    uint32_t ph[NV];                        /* each voice's phase (a whole turn is 2^32) */
    float o[NV], q[NV];                     /* its last two outputs */
    uint32_t inc[NV];
    float pitch[NPAIR];                     /* each pair's note, gliding to its place */
    float lv[NPAIR], lv_to[NPAIR], lv_k;    /* its wandering level */
    float cent[NV], cent_to[NV];            /* each voice's wandering tuning */
    float kc, ks;                           /* the ring's depth, and self's (half), now */
    float lev;                              /* the loudness make-up for cross and pairs, to reach by the block's end */
    float ha, hb, hg;                       /* the hyper LFO's two phases (0-1), its gate smoothed */
    float push, push_to;                    /* a key's stir */
    float env, fade;
    int held, key, last_root, muted;
    float walk_p;                           /* the chance a block that a voice or a pair takes a new course */
};

static float rnd01(struct state *s) { return wx_01(&s->rng); }

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    float t;
    if (i >= NP)
        return;
    s->p[i] = x;
    t = 24.0f - 20.0f * s->p[P_MOTION] * 0.01f;     /* seconds a course is kept: 24 to 4 */
    s->walk_p = WX_BLOCK_S / t;
    s->lv_k = 2 * WX_BLOCK_S / t;
    s->fade = wx_fade(s->p[P_SWELL]);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    s->rng = 0x3C6EF372u ^ mod_seed(host);
    if (!s->rng)
        s->rng = 1;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    set_param(s, 0, s->p[0]);
    s->held = -1, s->key = -1, s->env = 1;
    s->last_root = mt_key_root(host, s->p[P_ROOT]);     /* (-1 would forget a key before the first block) */
    for (i = 0; i < NPAIR; i++)
        s->pitch[i] = -1, s->lv[i] = s->lv_to[i] = 0.6f + 0.4f * rnd01(s);
    for (i = 0; i < NV; i++)                /* each its own start: no two in phase */
        s->ph[i] = (uint32_t)(rnd01(s) * 4294967040.0f), s->cent[i] = s->cent_to[i] = 2 * rnd01(s) - 1;
    s->ha = rnd01(s), s->hb = rnd01(s), s->lev = 1.0f / (1 + 0.68f * 0.09f);
    return 1;
}

/* the slow part, once a block: pitches, the courses, the gains to reach by the block's end */
static void steer(struct state *s, float *g1, float *kc1, float *ks1, float *lev1)
{
    static const signed char step[NPAIR] = { 0, 4, 7, 11 };         /* root, fifth, octave, twelfth */
    int root = mt_key_root(s->host, s->p[P_ROOT]), bright = mt_key_bright(s->host, -1);
    float mo = s->p[P_MOTION] * 0.01f, beat = s->p[P_BEAT] * 0.2f, x, cr, gate, h;
    int base, np = (int)(s->p[P_PAIRS] + 0.5f), mode = (int)(s->p[P_MODE] + 0.5f), a, b, on;
    unsigned i;
    if (root != s->last_root)               /* the set moved on: the key's root again */
        s->held = -1, s->last_root = root;
    base = (s->held >= 0 ? s->held : root) + 12 * ((int)(s->p[P_OCTAVE] + 0.5f) + 1);
    s->push += (s->push_to > s->push ? 0.004f : 0.002f) * (s->push_to - s->push);   /* in 0.3 s, away 0.7 s */
    for (i = 0; i < NPAIR; i++) {
        float target = (float)(base + mt_scale(bright, step[i]));
        s->pitch[i] = s->pitch[i] < 0 ? target : s->pitch[i] + 0.003f * (target - s->pitch[i]);
        if (rnd01(s) < s->walk_p)
            s->lv_to[i] = 1.0f - 0.85f * mo * rnd01(s);
        s->lv[i] += s->lv_k * (s->lv_to[i] - s->lv[i]);
    }
    for (i = 0; i < NV; i++) {
        float hz;
        if (rnd01(s) < s->walk_p)
            s->cent_to[i] = 2 * rnd01(s) - 1;
        s->cent[i] += s->lv_k * (s->cent_to[i] - s->cent[i]);
        /* the pair's two a beat apart (each half of it), and a few cents of wander each */
        x = s->pitch[i / 2] + 0.01f * ((i & 1 ? beat : -beat) + 6 * mo * s->cent[i]);
        hz = 440.0f * wx_pow2((x - 69) * (1.0f / 12));
        s->inc[i] = hz > 12000.0f ? 0 : (uint32_t)(hz * (4294967296.0f / MOD_RATE));
        g1[i] = (int)(i / 2) < np ? s->lv[i / 2] : 0;
    }
    /* the hyper LFO: two squares, combined; the gate glides (2 ms) so the ring opens without a click */
    s->ha += s->p[P_RATE] * WX_BLOCK_S, s->ha -= s->ha >= 1 ? 1 : 0;
    s->hb += 0.618034f * s->p[P_RATE] * WX_BLOCK_S, s->hb -= s->hb >= 1 ? 1 : 0;
    a = s->ha < 0.5f, b = s->hb < 0.5f;
    on = mode == 0 ? a & b : mode == 1 ? a | b : a ^ b;
    s->hg += 0.5f * ((float)on - s->hg);
    h = s->p[P_HYPER] * 0.01f;
    gate = 1 - h + h * s->hg;
    /* the depths, in turns a unit of the modulating pair (squared knobs: the start is gentle) */
    x = s->p[P_CROSS] * 0.01f + 0.35f * s->push;
    cr = x * x * CROSS_MAX * gate;
    /* the ring brightens it, and the ear weights the brighter louder (at 100, 4.5 dB): back down by
     * the knob, the gate left out (its pulsing is the point); and fewer pairs, the same power */
    *lev1 = (np >= 4 ? 1.0f : np == 3 ? 1.1547f : np == 2 ? 1.4142f : 2.0f) / (1 + 0.68f * x * x);
    *kc1 = cr * 16777216.0f;                /* (in 2^24 a turn, turns()'s unit) */
    x = s->p[P_SELF] * 0.01f + 0.3f * s->push;
    *ks1 = x * x * 0.07f * 16777216.0f;     /* (half: it takes the sum of two) */
}

/* a sine from a phase (a whole turn 2^32): a parabola, 4u(1 - |u|) for u = ph / 2^31. Not refined:
 * its third harmonic 30 dB down, nearer the Lyra's voices than a pure sine, and the refining was two
 * more multiplies a voice, where this chip's loop jams (|ph| as ones' complement: no overflow). */
static inline float sine(int32_t ph)
{
    int32_t a = ph ^ (ph >> 31);
    return (float)ph * (float)(0x7FFFFFFF - a) * (4.0f / 4.6116860e18f);
}

/* a modulation, already in 2^24 a turn (steer scales the depths), as a phase offset: wrapping */
static inline uint32_t turns(float x) { return (uint32_t)(int32_t)x << 8; }

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    /* where each voice sits: the pair's two either side of the middle, the side changing pair to pair */
    static const float pan[NV] = { 0.3f, 0.7f, 0.65f, 0.35f, 0.25f, 0.75f, 0.8f, 0.2f };
    struct state *s = mem;
    float g1[NV], kc1, ks1, lev1, e0, e1, de, gl[NV], gr[NV], dkc, kc, ks, dks, inv = 1.0f / (float)n, nb[MOD_BLOCK * NV];
    float o0, o1, o2, o3, o4, o5, o6, o7, q0, q1, q2, q3, q4, q5, q6, q7;
    uint32_t p0, p1, p2, p3, p4, p5, p6, p7;
    unsigned i, v;

    steer(s, g1, &kc1, &ks1, &lev1);
    if (!wx_swell(&s->env, s->fade, s->muted, &e0, &e1)) {
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
    /* the voices' gains once a block (they wander over seconds); the swell and the make-up ramped
     * across it, one gain for all (a ramp each, a loop of its own inside the frame's: 120 cycles) */
    e0 *= e0 * ORG_GAIN * s->lev, e1 *= e1 * ORG_GAIN * lev1;  /* squared: a swell, not a straight line */
    s->lev = lev1, de = (e1 - e0) * inv;
    for (v = 0; v < NV; v++)
        gl[v] = g1[v] * (1 - pan[v]), gr[v] = g1[v] * pan[v];
    kc = s->kc, dkc = (kc1 - kc) * inv, s->kc = kc1;
    ks = s->ks, dks = (ks1 - ks) * inv, s->ks = ks1;

    o0 = s->o[0], o1 = s->o[1], o2 = s->o[2], o3 = s->o[3], o4 = s->o[4], o5 = s->o[5], o6 = s->o[6], o7 = s->o[7];
    q0 = s->q[0], q1 = s->q[1], q2 = s->q[2], q3 = s->q[3], q4 = s->q[4], q5 = s->q[5], q6 = s->q[6], q7 = s->q[7];
    p0 = s->ph[0], p1 = s->ph[1], p2 = s->ph[2], p3 = s->ph[3], p4 = s->ph[4], p5 = s->ph[5], p6 = s->ph[6], p7 = s->ph[7];
    {   /* the voices, each frame's eight into nb (mixed after: their gains in this loop as well
         * were more than the chip's 64 registers hold, and GCC spilled, 300 cycles a frame) */
        const uint32_t i0 = s->inc[0], i1 = s->inc[1], i2 = s->inc[2], i3 = s->inc[3];
        const uint32_t i4 = s->inc[4], i5 = s->inc[5], i6 = s->inc[6], i7 = s->inc[7];
        float *restrict w = nb;
        for (i = 0; i < n; i++, w += NV) {
            /* each pair's sum, a frame old: pair 3 into 0, 0 into 1, 1 into 2, 2 into 3 */
            float m0 = kc * (o6 + o7), m1 = kc * (o0 + o1), m2 = kc * (o2 + o3), m3 = kc * (o4 + o5);
            float n0, n1, n2, n3, n4, n5, n6, n7;
            p0 += i0, p1 += i1, p2 += i2, p3 += i3, p4 += i4, p5 += i5, p6 += i6, p7 += i7;
            /* self: the mean of its last two (one alone hunts, a screech at Nyquist); ks is half */
            n0 = sine((int32_t)(p0 + turns(m0 + ks * (o0 + q0)))), n1 = sine((int32_t)(p1 + turns(m0 + ks * (o1 + q1))));
            n2 = sine((int32_t)(p2 + turns(m1 + ks * (o2 + q2)))), n3 = sine((int32_t)(p3 + turns(m1 + ks * (o3 + q3))));
            n4 = sine((int32_t)(p4 + turns(m2 + ks * (o4 + q4)))), n5 = sine((int32_t)(p5 + turns(m2 + ks * (o5 + q5))));
            n6 = sine((int32_t)(p6 + turns(m3 + ks * (o6 + q6)))), n7 = sine((int32_t)(p7 + turns(m3 + ks * (o7 + q7))));
            q0 = o0, q1 = o1, q2 = o2, q3 = o3, q4 = o4, q5 = o5, q6 = o6, q7 = o7;
            o0 = n0, o1 = n1, o2 = n2, o3 = n3, o4 = n4, o5 = n5, o6 = n6, o7 = n7;
            w[0] = n0, w[1] = n1, w[2] = n2, w[3] = n3, w[4] = n4, w[5] = n5, w[6] = n6, w[7] = n7;
            kc += dkc, ks += dks;
        }
    }
    {
        const float l0 = gl[0], l1 = gl[1], l2 = gl[2], l3 = gl[3], l4 = gl[4], l5 = gl[5], l6 = gl[6], l7 = gl[7];
        const float r0 = gr[0], r1 = gr[1], r2 = gr[2], r3 = gr[3], r4 = gr[4], r5 = gr[5], r6 = gr[6], r7 = gr[7];
        const float *restrict w = nb;
        for (i = 0; i < n; i++, w += NV) {
            left[i] = e0 * ((l0 * w[0] + l1 * w[1] + l2 * w[2] + l3 * w[3]) + (l4 * w[4] + l5 * w[5] + l6 * w[6] + l7 * w[7]));
            right[i] = e0 * ((r0 * w[0] + r1 * w[1] + r2 * w[2] + r3 * w[3]) + (r4 * w[4] + r5 * w[5] + r6 * w[6] + r7 * w[7]));
            e0 += de;
        }
    }
    s->o[0] = o0, s->o[1] = o1, s->o[2] = o2, s->o[3] = o3, s->o[4] = o4, s->o[5] = o5, s->o[6] = o6, s->o[7] = o7;
    s->q[0] = q0, s->q[1] = q1, s->q[2] = q2, s->q[3] = q3, s->q[4] = q4, s->q[5] = q5, s->q[6] = q6, s->q[7] = q7;
    s->ph[0] = p0, s->ph[1] = p1, s->ph[2] = p2, s->ph[3] = p3, s->ph[4] = p4, s->ph[5] = p5, s->ph[6] = p6, s->ph[7] = p7;

    if (s->p[P_GRIT] > 0) {                 /* a cubic soft clip, branch free: 1.5 in gives 1 out */
        /* driven up to 25 times; back down by the drive less what the clip took (measured: the
         * same loudness within a dB, 0-100) */
        float d = 1 + 24 * s->p[P_GRIT] * 0.01f, back = (1 + 0.6f * s->p[P_GRIT] * 0.01f) / d;
        for (i = 0; i < n; i++) {
            float a = left[i] * d, b = right[i] * d;
            a = a > 1.5f ? 1.5f : a < -1.5f ? -1.5f : a, b = b > 1.5f ? 1.5f : b < -1.5f ? -1.5f : b;
            left[i] = back * (a - 0.148148f * a * a * a), right[i] = back * (b - 0.148148f * b * b * b);
        }
    }
    wx_ceiling_block(left, right, n);
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    s->held = (int)(note % 12);             /* the root moves; octave stays the knob's */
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

static const char *label(unsigned i, float x)
{
    static const char *const names[13] = { "key", "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char *const modes[3] = { "and", "or", "xor" };
    int v = (int)(x + 1.5f);
    if (i == P_MODE && v >= 1 && v <= 3)
        return modes[v - 1];
    return i == P_ROOT && v >= 0 && v < 13 ? names[v] : 0;
}

/* The panel's pages: cross, self, hyper, rate: what is turned on stage; root and octave are set once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[3 * 4] = {
    3, 4, 5, 6,   /* cross, self, hyper, rate */
    2, 9, 10, 7,   /* beat, motion, grit, mode */
    0, 1, 8, 11,   /* root, octave, pairs, swell */
};
static const char *const page_names[3] = { "play", "shape", "key" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "organism", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE, 0, label, 0,
    "Eight sines in pairs on the set's key, each pair modulating the next round a ring; a hyper LFO. A key moves the root.",
    expr, 0, 0,
    3, page_map, page_names,
};
