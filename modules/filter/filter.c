/* filter: the performed filter, as an insert (the review 2026-11-11, 3.4: "the most performed knob
 * in electronic music; fm, pluck, organism and the weather beds have none"). drive has a filter too,
 * after its clipper and topped at 12 kHz; this one is only a filter, made to be swept:
 *   - a zero-delay state-variable filter (the trapezoidal form): stable at any cutoff and
 *     resonance, swept every 16 frames with no zipper, open to 20 kHz;
 *   - low, band or high pass; resonance up to a ring (not a scream: the band's state is bent
 *     softly, so a loud input at full resonance stays bounded);
 *   - a little drive before it, its level made up;
 *   - follow: the input's level moves the cutoff, up or down, up to four octaves (an auto-wah
 *     on a pluck, a bed that opens as it swells).
 * The cutoff glides (about 10 ms) so an encoder or an LFO sweeps smoothly.
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include "module.h"

enum { P_CUTOFF, P_RESO, P_TYPE, P_DRIVE, P_FOLLOW, P_SPEED, NP };
enum { T_LOW, T_BAND, T_HIGH };
#define SUB     16                          /* frames between new coefficients */
#define F_OPEN  19999.0f

static const struct mod_param params[NP] = {
    { "cutoff", "Hz", 30, 20000, 20000, MOD_EXP },
    { "reso",   "%",  0, 100, 0,        MOD_LIN },
    { "type",   "",   0, 2, T_LOW,      MOD_INT },
    { "drive",  "%",  0, 100, 0,        MOD_LIN },
    { "follow", "%",  -100, 100, 0,     MOD_LIN },  /* the input's level on the cutoff: +-4 octaves */
    { "speed",  "ms", 5, 1000, 120,     MOD_EXP },  /* how fast the follower lets go */
};

struct state {
    float p[NP];
    float fc;                               /* the cutoff as it glides */
    float k, gain, makeup;                  /* damping, drive, its make-up */
    float env, rel;                         /* the follower and its release coefficient */
    float ic1[2], ic2[2];                   /* the filter's two states, each side */
};

/* soft clip: tanh's Pade approximant, 1 from 3 up */
static float clip(float x)
{
    if (x >= 3.0f)
        return 1.0f;
    if (x <= -3.0f)
        return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static void update(struct state *s)
{
    float d = s->p[P_DRIVE] / 100.0f;
    s->k = 2.0f - 1.8f * s->p[P_RESO] / 100.0f;    /* damping: 2 (none) .. 0.2 (a ring, +14 dB) */
    s->gain = 1.0f + 7.0f * d * d;                 /* up to x8 (18 dB) into the clipper */
    s->makeup = s->gain > 1.0001f ? 0.5f / clip(0.5f * s->gain) : 1.0f;
    s->rel = 1.0f - expf(-1000.0f / (s->p[P_SPEED] * MOD_RATE));
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    update(s);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    (void)host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->fc = params[P_CUTOFF].def;
    update(s);
    return 1;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    unsigned type = (unsigned)(s->p[P_TYPE] + 0.5f), i, j, c;
    float follow = s->p[P_FOLLOW] / 100.0f, att = 1.0f - expf(-1000.0f / (2.0f * MOD_RATE));
    float glide = 1.0f - expf(-(float)SUB * 1000.0f / (10.0f * MOD_RATE));
    if (type == T_LOW && s->p[P_CUTOFF] >= F_OPEN && s->fc >= F_OPEN && s->gain <= 1.0001f && s->k > 1.99f) {
        s->ic1[0] = s->ic1[1] = s->ic2[0] = s->ic2[1] = 0;  /* open and plain: as it came, no cost */
        return;
    }
    for (i = 0; i < n; i += SUB) {
        unsigned m = n - i < SUB ? n - i : SUB;
        float fc, g, a1, a2, a3;
        s->fc += glide * (s->p[P_CUTOFF] - s->fc);
        fc = s->fc;
        if (follow != 0) {                  /* the level on the cutoff: 2^(4 follow env), as e^ */
            for (j = 0; j < m; j++) {
                float x = fabsf(left[i + j]) + fabsf(right[i + j]);
                s->env += (x > s->env ? att : s->rel) * (x - s->env);
                s->env = s->env < 1e-15f ? 0 : s->env;
            }
            fc *= expf(2.7725887f * follow * (s->env > 1 ? 1 : s->env));   /* (exp2f pulls in what a module can't link) */
        }
        fc = fc < 20 ? 20 : fc > 0.45f * MOD_RATE ? 0.45f * MOD_RATE : fc;
        g = tanf(3.14159265f * fc / MOD_RATE);
        a1 = 1.0f / (1.0f + g * (g + s->k)), a2 = g * a1, a3 = g * a2;
        for (c = 0; c < 2; c++) {
            float *io = c ? right + i : left + i, ic1 = s->ic1[c], ic2 = s->ic2[c];
            for (j = 0; j < m; j++) {
                float x = io[j], v1, v2, v3;
                if (s->gain > 1.0001f)
                    x = clip(x * s->gain) * s->makeup;
                v3 = x - ic2;
                v1 = a1 * ic1 + a2 * v3;    /* band */
                v2 = ic2 + a2 * ic1 + a3 * v3;   /* low */
                ic1 = 16.0f * clip(0.0625f * (2.0f * v1 - ic1));  /* bent softly: a loud ring stays bounded */
                ic2 = 2.0f * v2 - ic2;
                io[j] = type == T_LOW ? v2 : type == T_BAND ? v1 * s->k : x - s->k * v1 - v2;
            }
            if (!(ic1 == ic1) || !(ic2 == ic2) || fabsf(ic2) > 1e4f)
                ic1 = ic2 = 0;              /* never stay blown up */
            if (fabsf(ic1) < 1e-15f && fabsf(ic2) < 1e-15f)
                ic1 = ic2 = 0;              /* nor die away into subnormals (slow on any chip) */
            s->ic1[c] = ic1, s->ic2[c] = ic2;
        }
    }
}

static const char *label(unsigned i, float x)
{
    static const char *const types[] = { "low", "band", "high" };
    int v = (int)(x + 0.5f);
    if (i == P_TYPE && v >= 0 && v <= 2)
        return types[v];
    if (i == P_CUTOFF && x >= F_OPEN)
        return "open";
    if (i == P_FOLLOW && x > -0.5f && x < 0.5f)
        return "off";
    return 0;
}

/* page 1, the stage knobs: cutoff, reso, drive, type; then the follower */
static const uint8_t page_map[2 * 4] = {
    P_CUTOFF, P_RESO, P_DRIVE, P_TYPE,
    P_FOLLOW, P_SPEED, MOD_PAGE_NONE, MOD_PAGE_NONE,
};
static const char *const page_names[2] = { "filter", "follow" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "filter", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "A filter to sweep: low, band or high pass, resonance to a ring, a little drive, and the level moving the cutoff.",
    0, 0, 0,
    2, page_map, page_names,
};
