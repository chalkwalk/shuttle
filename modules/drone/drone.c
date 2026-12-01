/* drone: a voice that sounds without notes (msdk/module.h). Sixteen sine partials on the set's
 * key, each drifting by itself in level and a little in pitch, so it never settles into a loop.
 * The set's seed decides the drift. A key moves the root, by a slow glide; the track's mute
 * reaches it (MOD_F_DRONE) and it swells away rather than stopping. `degree` is the chord of the
 * key it sits on, so scenes can hold different chords, and `chart` walks melody's progressions.
 * Two more layers on the same tones (2026-11-10, the ambient review): `choir` crossfades the
 * partials into a choir, three detuned saws a tone (each wandering) through two vowel formants
 * that drift with `motion`, `vowel` choosing u o a e i; `breath` blows noise through band-passes
 * tuned an octave over each tone, on top. At 0 they cost nothing. `stack` (2026-11-12, the user:
 * "saw stack goes with drone") turns the choir into a saw stack: the formants fade out, two more
 * saws a tone join (five), and the detune widens, up to twice.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "modtime.h"

#define NTONE           4                   /* root, fifth, octave, tenth */
#define NHARM           4
#define NPART           (NTONE * NHARM)
#define BLOCKS_S        (MOD_RATE / (float)MOD_BLOCK)
#define GAIN            0.345f              /* -24 LUFS at the defaults (docs/LEVELS.md) */
#define PI              3.14159265f

enum { P_ROOT, P_OCTAVE, P_SPREAD, P_TONE, P_MOTION, P_AIR, P_SWELL, P_DEGREE, P_CHART, P_LEN, P_CHOIR, P_VOWEL, P_BREATH, P_STACK, NP };

#ifndef DRONE_LAYERS_DEF                    /* (a build to measure the layers by: tools/sweep.py) */
#define DRONE_LAYERS_DEF 0
#endif
#ifndef DRONE_CHOIR_DEF
#define DRONE_CHOIR_DEF DRONE_LAYERS_DEF
#endif
#ifndef DRONE_BREATH_DEF
#define DRONE_BREATH_DEF DRONE_LAYERS_DEF
#endif

static const struct mod_param params[NP] = {
    { "root",   "",  -1, 11, -1, MOD_INT },
    { "octave", "",  1, 4, 2,    MOD_INT },
    { "spread", "%", 0, 100, 50, MOD_LIN },
    { "tone",   "%", 0, 100, 50, MOD_LIN },     /* a tilt: 50 even, below darker, above brighter */
    { "motion", "%", 0, 100, 40, MOD_LIN },
    { "air",    "%", 0, 100, 10, MOD_LIN },
    { "swell",  "s", 0, 10, 3,   MOD_LIN },
    { "degree", "",  1, 7, 1,    MOD_INT },     /* which chord of the key: a scene holds it */
    { "chart",  "",  0, 6, 0,    MOD_INT },     /* melody's progressions, on from `degree` */
    { "chord len", "bar", 1, 4, 1, MOD_INT },
    { "choir",  "%", 0, 100, DRONE_CHOIR_DEF, MOD_LIN },   /* 0 the partials .. 100 the choir alone */
    { "vowel",  "%", 0, 100, 50, MOD_LIN },     /* u o a e i: dark to bright */
    { "breath", "%", 0, 100, DRONE_BREATH_DEF, MOD_LIN },   /* noise through the tones, on top */
    { "stack",  "%", 0, 100, 0,  MOD_LIN },     /* the choir to a saw stack: no vowels, five saws, wider */
};

#define NSAW            3                   /* a choir's voices a tone */
#define CHOIR_GAIN      0.30f               /* the choir alone as loud as the partials (drone_test) */
#define STACK_GAIN      0.30f               /* the raw saws against the formants' level (drone_test) */
#define BREATH_GAIN     0.55f               /* at 100: the root's breath 1.5 dB under its partials */

struct state {
    const struct mod_host *host;
    float p[NP];
    uint32_t rng;
    float x[NPART], y[NPART], e[NPART];     /* each partial: a magic circle, and its step */
    float g[NPART], walk[NPART], drift[NPART];  /* its level; where it wanders to, and is now */
    float cent[NPART], cent_to[NPART];
    float pan[NPART];                       /* 0 left .. 1 right */
    float want[NPART];                      /* what spread and tone give it */
    float pitch[NTONE], walk_p, walk_k, fade;
    float env, nl, nr;
    int held, last_root, muted;
    unsigned turn;
    /* the choir and the breath */
    float saw[NTONE][NSAW], sw_walk[NTONE * NSAW], sw_to[NTONE * NSAW];
    float saw2[NTONE][2], sw2_walk[NTONE * 2], sw2_to[NTONE * 2];   /* the stack's outer pair */
    float vow, vow_to;                      /* the vowel's wander, +-0.1 of the range */
    float fm[2][2][2];                      /* the two formants' states, each side */
    float clp[2];                           /* the choir's low-pass (tone), each side */
    float br[NTONE][2];                     /* the breath's band-passes */
    float tone_hz[NTONE];
};

static uint32_t rnd(struct state *s)
{
    uint32_t x = s->rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return s->rng = x;
}
static float rnd01(struct state *s) { return (float)(rnd(s) >> 8) * (1.0f / 16777216.0f); }

/* 2^x, for pitch at block rate: no libm in a module. */
static float pow2f(float x)
{
    union { float f; uint32_t u; } v;
    int i = (int)(x + 1024.0f) - 1024;
    float f = x - (float)i;
    v.f = 1.0f + f * (0.6960f + f * (0.2244f + f * 0.0790f));
    v.u += (uint32_t)i << 23;
    return v.f;
}

static float inv_sqrt(float x)                /* 1/sqrt(x): a first guess from the exponent, then Newton */
{
    union { float f; uint32_t u; } v;
    unsigned i;
    v.f = x;
    v.u = 0x5F3759DFu - (v.u >> 1);
    for (i = 0; i < 3; i++)
        v.f = v.f * (1.5f - 0.5f * x * v.f * v.f);
    return v.f;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    float t;
    if (i >= NP)
        return;
    s->p[i] = x;
    t = 20.0f - 17.0f * s->p[P_MOTION] * 0.01f;     /* seconds a partial keeps its course */
    s->walk_p = NPART / (BLOCKS_S * t);
    s->walk_k = 2.0f / (BLOCKS_S * t);
    s->fade = 1.0f / (BLOCKS_S * (s->p[P_SWELL] < 0.02f ? 0.02f : s->p[P_SWELL]));
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    s->rng = 0x6A09E667u ^ mod_seed(host);
    if (!s->rng)
        s->rng = 1;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    set_param(s, 0, s->p[0]);
    s->held = -1, s->last_root = -1;
    for (i = 0; i < NTONE; i++)
        s->pitch[i] = -1;
    for (i = 0; i < NPART; i++) {
        float a = 2 * rnd01(s) - 1, b = 2 * rnd01(s) - 1, r;
        r = a * a + b * b;                  /* a start near the unit circle: no two in phase */
        while (r < 0.2f || r > 2.0f)
            a = 2 * rnd01(s) - 1, b = 2 * rnd01(s) - 1, r = a * a + b * b;
        r = inv_sqrt(r);
        s->x[i] = a * r, s->y[i] = b * r;
        s->walk[i] = s->drift[i] = 0.35f + 0.65f * rnd01(s);
        s->pan[i] = 0.1f + 0.8f * rnd01(s);
    }
    return 1;
}

/* The slow part, once a block; one partial's pitch and course in turn. */
static void steer(struct state *s)
{
    static const float harm[NHARM] = { 0, 12, 19.02f, 27.86f };     /* partials 1, 2, 3, 5 */
    /* log2 of partials 1, 2, 3, 5, and what the ear makes of them against the root (BS.1770's
     * weighting at these pitches): power alone would have the dark end far too quiet. */
    static const float lg[NHARM] = { 0, 1, 1.585f, 2.322f }, ear[NHARM] = { 1, 1.25f, 1.4f, 1.5f };
    float tilt = (s->p[P_TONE] - 50) * 0.02f, sp = s->p[P_SPREAD] * 0.03f, slope, sum = 0;
    static const signed char step[NTONE] = { 0, 4, 7, 9 };           /* root, fifth, octave, tenth */
    float lev[NTONE], hw[NHARM], f, w, h, depth = 2 + 0.1f * s->p[P_MOTION];
    int deg = (int)(s->p[P_DEGREE] + 0.5f) - 1 + mt_chart(s->host, (int)(s->p[P_CHART] + 0.5f), (int)(s->p[P_LEN] + 0.5f));
    int root = mt_key_root(s->host, s->p[P_ROOT]), bright = mt_key_bright(s->host, -1);
    unsigned i, t = s->turn++ % NPART, tone = t / NHARM;
    int base;
    if (root != s->last_root)               /* the set moved on: the key's root again */
        s->held = -1, s->last_root = root;
    deg %= 7;
    base = (s->held >= 0 ? s->held : root) + 12 * ((int)(s->p[P_OCTAVE] + 0.5f) + 1) - (deg >= 4 ? 12 : 0);
    for (i = 0; i < NTONE; i++) {           /* each tone walks to its place in the new chord */
        float target = (float)(base + mt_scale(bright, deg + step[i]));
        s->pitch[i] = s->pitch[i] < 0 ? target : s->pitch[i] + 0.003f * (target - s->pitch[i]);
        s->tone_hz[i] = 440.0f * pow2f((s->pitch[i] - 69) * (1.0f / 12));
    }
    if (s->p[P_CHOIR] > 0) {                /* the choir's voices and vowel wander as the partials */
        unsigned v = t % (NTONE * NSAW);
        if ((float)(rnd(s) >> 8) * (1.0f / 16777216.0f) < s->walk_p)
            s->sw_to[v] = 2 * rnd01(s) - 1;
        if (t == 0 && (float)(rnd(s) >> 8) * (1.0f / 16777216.0f) < s->walk_p * NPART)
            s->vow_to = 0.2f * rnd01(s) - 0.1f;
        for (i = 0; i < NTONE * NSAW; i++)
            s->sw_walk[i] += s->walk_k * (s->sw_to[i] - s->sw_walk[i]);
        s->vow += s->walk_k * (s->vow_to - s->vow);
        if (s->p[P_STACK] > 0) {            /* (only then: at 0 the same draws, the same sound) */
            v = t % (NTONE * 2);
            if ((float)(rnd(s) >> 8) * (1.0f / 16777216.0f) < s->walk_p)
                s->sw2_to[v] = 2 * rnd01(s) - 1;
            for (i = 0; i < NTONE * 2; i++)
                s->sw2_walk[i] += s->walk_k * (s->sw2_to[i] - s->sw2_walk[i]);
        }
    }
    lev[0] = 1;
    lev[1] = sp > 1 ? 1 : sp;
    lev[2] = sp - 1 < 0 ? 0 : sp > 2 ? 1 : sp - 1;
    lev[3] = sp - 2 < 0 ? 0 : sp - 2;
    slope = tilt < 0 ? -1 + 2.5f * tilt : -1 + 1.5f * tilt;     /* dB an octave / 6: 50 falls gently */
    for (i = 0; i < NHARM; i++) {
        float e;
        hw[i] = pow2f(slope * lg[i]);
        e = hw[i] * ear[i];
        sum += e * e;
    }
    sum = inv_sqrt(sum);                    /* the same loudness whatever the tilt */
    for (i = 0; i < NHARM; i++)
        hw[i] *= sum;

    f = 440.0f * pow2f((s->pitch[tone] + harm[t % NHARM] + 0.01f * s->cent[t] - 69) * (1.0f / 12));
    w = f > 16000.0f ? 0 : PI * f * (1.0f / MOD_RATE);
    s->e[t] = 2 * (w - w * w * w * (1.0f / 6));
    if ((float)(rnd(s) >> 8) * (1.0f / 16777216.0f) < s->walk_p) {
        s->walk[t] = 0.35f + 0.65f * rnd01(s);
        s->cent_to[t] = depth * (2 * rnd01(s) - 1);
    }
    h = s->x[t] * s->x[t] + s->y[t] * s->y[t] - s->e[t] * s->x[t] * s->y[t];
    h = 1.5f - 0.5f * h;                    /* its radius held at 1, whatever the step did */
    s->x[t] *= h, s->y[t] *= h;
    s->want[t] = lev[tone] * hw[t % NHARM];
    for (i = 0; i < NPART; i++) {
        s->drift[i] += s->walk_k * (s->walk[i] - s->drift[i]);
        s->cent[i] += s->walk_k * (s->cent_to[i] - s->cent[i]);
        s->g[i] += 0.01f * (s->drift[i] * s->want[i] - s->g[i]);    /* spread and tone: 130 ms */
    }
}

/* PolyBLEP: the saw's step band-limited. idt = 1/dt, worked out once a block: a division in the
 * loop is a call on this chip, and a call stops the loop being pipelined. */
static inline float blep(float t, float dt, float idt)
{
    float u = t * idt, v = (t - 1.0f) * idt;
    return t < dt ? u + u - u * u - 1.0f : t > 1.0f - dt ? v * v + v + v + 1.0f : 0.0f;
}

/* a state-variable band-pass (zero-delay, Cytomic's): its coefficients once a block, with the
 * one division (this chip has no divide instruction); tan by its series, under 3 kHz within 0.1 % */
struct bpc { float g, a1, ga1; };
static struct bpc bp_coef(float hz, float q)
{
    struct bpc c;
    float w = PI * hz * (1.0f / MOD_RATE), w2 = w * w;
    c.g = w * (1 + w2 * (0.33333f + w2 * 0.13333f));
    c.a1 = 1.0f / (1.0f + c.g * (c.g + 1.0f / q)), c.ga1 = c.g * c.a1;
    return c;
}

/* one band-pass sample: the band output (the coefficients by value: through a pointer, beside the
 * stores to st, GCC reloaded them every sample, 8000 cycles a block) */
static inline float bp(float *st, struct bpc c, float x)
{
    float v3 = x - st[1], v1 = c.a1 * st[0] + c.ga1 * v3, v2 = st[1] + c.g * v1;
    st[0] = 2 * v1 - st[0], st[1] = 2 * v2 - st[1];
    return v1;
}

/* The choir (crossfaded with the partials, already in left/right) and the breath, added. */
static void layers(struct state *s, float *restrict left, float *restrict right, unsigned n)
{
    /* the vowels' formants, dark to bright: u o a e i (a man's, roughly; Hz) */
    static const float f1[5] = { 325, 450, 750, 420, 300 }, f2[5] = { 750, 850, 1200, 1750, 2200 };
    static const float vg[5] = { 0.82f, 0.73f, 1.05f, 0.89f, 1.0f };   /* each the same loudness (drone_test) */
    static const float pan[NSAW][2] = { { 0.85f, 0.35f }, { 0.65f, 0.65f }, { 0.35f, 0.85f } };
    static const float pan2[2][2] = { { 0.95f, 0.2f }, { 0.2f, 0.95f } };
    float c = s->p[P_CHOIR] * 0.01f, b = s->p[P_BREATH] * 0.01f, sk = s->p[P_STACK] * 0.01f;
    unsigned i, t, k;
    if (c > 0) {
        float cl[MOD_BLOCK], cr[MOD_BLOCK], ws, wc, vw, a, lp;
        struct bpc b1, b2;
        float lev[NTONE], sp = s->p[P_SPREAD] * 0.03f;
        int v0;
        lev[0] = 1, lev[1] = sp > 1 ? 1 : sp, lev[2] = sp - 1 < 0 ? 0 : sp > 2 ? 1 : sp - 1, lev[3] = sp - 2 < 0 ? 0 : sp - 2;
        memset(cl, 0, n * sizeof *cl), memset(cr, 0, n * sizeof *cr);
        for (t = 0; t < NTONE; t++) {
            if (lev[t] <= 0.0f || s->tone_hz[t] <= 0.0f)
                continue;
            for (k = 0; k < NSAW + (sk > 0 ? 2 : 0); k++) {     /* -1, 0, +1 times 7-14 cents, each wandering */
                float wide = (7.0f + 0.07f * s->p[P_MOTION]) * (1 + sk), cents, inc, ph, gl, gr, idt, y;
                float *phase;
                if (k < NSAW)               /* (the stack's pair: -2 and +2, as loud as it is on) */
                    cents = ((float)k - 1.0f) * wide + 4.0f * s->sw_walk[t * NSAW + k], phase = &s->saw[t][k];
                else
                    cents = (k == NSAW ? -2.0f : 2.0f) * wide + 4.0f * s->sw2_walk[t * 2 + k - NSAW],
                    phase = &s->saw2[t][k - NSAW];
                inc = s->tone_hz[t] * pow2f(cents * (1.0f / 1200)) * (1.0f / MOD_RATE), ph = *phase;
                gl = k < NSAW ? lev[t] * pan[k][0] : lev[t] * sk * pan2[k - NSAW][0];
                gr = k < NSAW ? lev[t] * pan[k][1] : lev[t] * sk * pan2[k - NSAW][1];
                if (inc >= 0.45f)
                    continue;
                idt = 1.0f / inc;
                for (i = 0; i < n; i++) {
                    y = 2.0f * ph - 1.0f - blep(ph, inc, idt);
                    ph += inc;
                    ph -= ph >= 1.0f ? 1.0f : 0.0f;
                    cl[i] += gl * y, cr[i] += gr * y;
                }
                *phase = ph;
            }
        }
        vw = s->p[P_VOWEL] * 0.04f + s->vow * 4.0f;     /* 0-4 along u o a e i */
        vw = vw < 0 ? 0 : vw > 3.999f ? 3.999f : vw;
        v0 = (int)vw, a = vw - (float)v0;
        b1 = bp_coef(f1[v0] + a * (f1[v0 + 1] - f1[v0]), 6.0f);
        b2 = bp_coef(f2[v0] + a * (f2[v0 + 1] - f2[v0]), 9.0f);
        lp = 0.05f + 0.006f * s->p[P_TONE];             /* the tone: a one-pole low-pass on top */
        wc = c * inv_sqrt(c), ws = (1 - c) <= 0 ? 0 : (1 - c) * inv_sqrt(1 - c);   /* equal power */
        wc *= CHOIR_GAIN * (vg[v0] + a * (vg[v0 + 1] - vg[v0]));
        /* the filters' states in locals for the block: through s, each store to left might be one
         * of them, so every sample reloaded them inside the filters' feedback (as wind's) */
        float F[2][2][2], C[2];
        memcpy(F, s->fm, sizeof F), C[0] = s->clp[0], C[1] = s->clp[1];
        if (sk > 0) {                       /* the stack: the formants fade, the saws come through */
            float fk = 1 - sk, rk = sk * STACK_GAIN / CHOIR_GAIN;
            for (i = 0; i < n; i++) {
                float x = cl[i], y = cr[i], ol, or_;
                ol = fk * (0.15f * x + bp(F[0][0], b1, x) + 0.7f * bp(F[0][1], b2, x)) + rk * x;
                or_ = fk * (0.15f * y + bp(F[1][0], b1, y) + 0.7f * bp(F[1][1], b2, y)) + rk * y;
                C[0] += lp * (ol - C[0]), C[1] += lp * (or_ - C[1]);
                left[i] = ws * left[i] + wc * C[0];
                right[i] = ws * right[i] + wc * C[1];
            }
        } else
        for (i = 0; i < n; i++) {
            float x = cl[i], y = cr[i], ol, or_;
            ol = 0.15f * x + bp(F[0][0], b1, x) + 0.7f * bp(F[0][1], b2, x);
            or_ = 0.15f * y + bp(F[1][0], b1, y) + 0.7f * bp(F[1][1], b2, y);
            C[0] += lp * (ol - C[0]), C[1] += lp * (or_ - C[1]);
            left[i] = ws * left[i] + wc * C[0];
            right[i] = ws * right[i] + wc * C[1];
        }
        memcpy(s->fm, F, sizeof F), s->clp[0] = C[0], s->clp[1] = C[1];
    }
    if (b > 0) {
        uint32_t r = s->rng ^ 0xA5A5A5A5u;
        struct bpc c0, c1, c2, c3;
        float amp = b * BREATH_GAIN, on[NTONE];
        for (t = 0; t < NTONE; t++)         /* the root always; spread's other tones as they sound */
            on[t] = t == 0 || s->g[t * NHARM] > 1e-4f ? amp : 0.0f;
#define BRC(t) bp_coef(2 * s->tone_hz[t] < 3000 ? 2 * s->tone_hz[t] : 3000, 30.0f)
        c0 = BRC(0), c1 = BRC(1), c2 = BRC(2), c3 = BRC(3);
#undef BRC
        /* all four in one loop, unrolled: each filter's recursion is a chain of latencies, and four
         * side by side fill one another's gaps */
        float Q[NTONE][2];                  /* (the states in locals, as the choir's) */
        memcpy(Q, s->br, sizeof Q);
        for (i = 0; i < n; i++) {
            float x, y0, y1, y2, y3, l, rr;
            r ^= r << 13, r ^= r >> 17, r ^= r << 5;
            x = (float)(int32_t)r * (1.0f / 2147483648.0f);
            y0 = on[0] * bp(Q[0], c0, x), y1 = on[1] * bp(Q[1], c1, x);
            y2 = on[2] * bp(Q[2], c2, x), y3 = on[3] * bp(Q[3], c3, x);
            l = y0 + y2, rr = y1 + y3;      /* the tones alternate sides */
            left[i] += l + 0.4f * rr, right[i] += rr + 0.4f * l;
        }
        memcpy(s->br, Q, sizeof Q);
    }
}

/* unity up to 0.7, then bent smoothly to 0.99 and held there: the layers at their most, with every
 * tone, can pile up (1.9 without). u - u^2/4: slope 1 at the knee, flat at 1 (no division) */
static inline float ceiling(float x)
{
    float a = x < 0 ? -x : x, u = (a - 0.7f) * (1.0f / 0.3f);
    u = u < 0 ? 0 : u > 2 ? 2 : u;
    a = a <= 0.7f ? a : 0.7f + 0.29f * (u - 0.25f * u * u);   /* (at most 0.99) */
    return x < 0 ? -a : a;
}

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    struct state *s = mem;
    float e0 = s->env, e1, air = s->p[P_AIR] * 0.0006f, k = 0.02f + 0.0025f * s->p[P_TONE], nl = s->nl, nr = s->nr, st;
    uint32_t r;
    unsigned i, p;
    steer(s);
    r = s->rng;
    e1 = s->muted ? e0 - s->fade : e0 + s->fade;
    s->env = e1 = e1 < 0 ? 0 : e1 > 1 ? 1 : e1;
    if (e0 == 0 && e1 == 0) {               /* swelled away: no cost */
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
    memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
    /* (a partial out of the chord keeps its phase: it costs nothing; the choir alone: none sounds) */
    for (p = 0; p < NPART && s->p[P_CHOIR] < 100; p++) {
        float x = s->x[p], y = s->y[p], c = s->e[p], gl = s->g[p] * (1 - s->pan[p]), gr = s->g[p] * s->pan[p];
        if (s->g[p] < 1e-4f)
            continue;
        for (i = 0; i < n; i++) {
            x += c * y;
            y -= c * x;
            left[i] += gl * y, right[i] += gr * y;
        }
        s->x[p] = x, s->y[p] = y;
    }
    layers(s, left, right, n);
    e0 *= e0, e1 *= e1;                     /* squared: a swell, not a straight line */
    st = (e1 - e0) * (1.0f / n);
    for (i = 0; i < n; i++) {
        float v = GAIN * (e0 + st * (float)i);
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        nl += k * ((float)(int32_t)r * (1.0f / 2147483648.0f) - nl);
        nr += k * ((float)(int32_t)(r * 0x9E3779B1u) * (1.0f / 2147483648.0f) - nr);
        left[i] = v * (left[i] + air * nl * 40.0f);
        right[i] = v * (right[i] + air * nr * 40.0f);
    }
    if (s->p[P_CHOIR] > 0 || s->p[P_BREATH] > 0)
        for (i = 0; i < n; i++)
            left[i] = ceiling(left[i]), right[i] = ceiling(right[i]);
    s->rng = r, s->nl = nl, s->nr = nr;
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    (void)vel;
    s->held = (int)(note % 12);             /* the root moves; octave stays the knob's */
}

static void note_off(void *mem, unsigned note) { (void)mem, (void)note; }

static void expr(void *mem, int note, unsigned kind, float value)
{
    (void)note;
    if (kind == MOD_X_MUTE)
        ((struct state *)mem)->muted = value > 0.5f;
}

static const char *label(unsigned i, float x)
{
    static const char *const names[13] = { "key", "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char *const degrees[7] = { "1", "2", "3", "4", "5", "6", "7" };
    int v = (int)(x + 1.5f);
    if (i == P_DEGREE && v >= 2 && v <= 8)
        return degrees[v - 2];
    if (i == P_CHART && v >= 1 && v <= 7)
        return mt_prog_names[v - 1];
    return i == P_ROOT && v >= 0 && v < 13 ? names[v] : 0;
}

/* The panel's pages: tone, motion, choir, breath: what is turned on stage; root and octave are set once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[4 * 4] = {
    3, 4, 10, 12,   /* tone, motion, choir, breath */
    2, 5, 11, 13,  /* spread, air, vowel, stack */
    0, 1, 7, 8,   /* root, octave, degree, chart */
    9, 6, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* chord len, swell, -, - */
};
static const char *const page_names[4] = { "play", "shape", "key", "time" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "drone", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE | MOD_F_ONE_VOICE, 0, label, 0,
    "Sounds with no notes: slow partials on the set's key. A key moves the root; a mute swells away.",
    expr, 0, 0,
    4, page_map, page_names,
};
