/* tape: a worn tape effect module (msdk/module.h), stereo:
 *   - wow and flutter: the signal read from a short delay line whose length drifts, slowly
 *     (wow, about 0.5 Hz, wandering) and quickly (flutter, about 7 Hz), so the pitch bends;
 *   - saturation: soft compression of the peaks, more at higher levels (tape's knee);
 *   - tone: the high end rolled off (two one-pole low-passes);
 *   - hiss: noise, high-passed, under the signal.
 * SPDX-License-Identifier: MIT */
#include "module.h"

#define LEN             2048                /* 42 ms, a power of two */

enum { P_WOW, P_FLUTTER, P_SAT, P_TONE, P_HISS, P_MIX, NP };

static const struct mod_param params[NP] = {
    { "wow",     "%",  0, 100, 30,     MOD_LIN },
    { "flutter", "%",  0, 100, 20,     MOD_LIN },
    { "sat",     "%",  0, 100, 40,     MOD_LIN },
    { "tone",    "Hz", 1000, 16000, 7000, MOD_EXP },
    { "hiss",    "%",  0, 100, 10,     MOD_LIN },
    { "mix",     "%",  0, 100, 100,    MOD_LIN },
};

struct state {
    float p[NP];
    float bl[LEN], br[LEN];
    unsigned pos;
    float wow_ph, flut_ph, drift, drift_to;
    float k;                                /* the tone's one-pole coefficient */
    float l1[2], l2[2], hp[2];
    uint32_t rng;
};

static float sine(float ph)                 /* as modules/chorus: phase 0-1 */
{
    float x = ph - (float)(int)ph, y;
    x = x < 0.5f ? x : x - 1.0f;
    y = 8.0f * x - 16.0f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

static float noise_at(uint32_t *rng)        /* -1 .. 1 */
{
    uint32_t x = *rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    *rng = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}

static float read(const float *b, unsigned pos, float d)
{
    int i = (int)d;
    float f = d - (float)i, x, y;
    unsigned k = (pos - (unsigned)i) & (LEN - 1);
    x = b[k], y = b[(k - 1) & (LEN - 1)];
    return x + f * (y - x);
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    float w;
    if (i >= NP)
        return;
    s->p[i] = x;
    w = 6.2831853f * s->p[P_TONE] / MOD_RATE;
    s->k = w / (1.0f + w);                  /* one-pole low-pass at about tone Hz */
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x6D2B79F5u ^ mod_seed(host);
    if (!s->rng)
        s->rng = 1;
    set_param(s, 0, s->p[0]);
    return 1;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float wow = s->p[P_WOW] / 100.0f, flut = s->p[P_FLUTTER] / 100.0f, sat = s->p[P_SAT] / 100.0f;
    float hiss = s->p[P_HISS] / 100.0f * 0.02f, mix = s->p[P_MIX] / 100.0f;
    unsigned i, c;
    /* the state in locals: the buffers and left, right are all floats, so with it in the struct
     * every store reloaded it (2026-11-14: the same sums, as polysaw) */
    float wow_ph = s->wow_ph, flut_ph = s->flut_ph, drift = s->drift, drift_to = s->drift_to;
    float l1[2] = { s->l1[0], s->l1[1] }, l2[2] = { s->l2[0], s->l2[1] }, hp[2] = { s->hp[0], s->hp[1] };
    float *const bl = s->bl, *const br = s->br;
    const float k = s->k;
    unsigned pos = s->pos;
    uint32_t rng = s->rng;
    for (i = 0; i < n; i++) {
        float d, out[2];
        wow_ph += 0.5f / MOD_RATE;
        if (wow_ph >= 1.0f)
            wow_ph -= 1.0f;
        flut_ph += 7.1f / MOD_RATE;
        if (flut_ph >= 1.0f)
            flut_ph -= 1.0f;
        if ((pos & 4095) == 0)              /* the wow wanders: a new target each 85 ms */
            drift_to = noise_at(&rng);
        drift += 0.0002f * (drift_to - drift);
        /* the delay: 20 ms, up to +-12 ms of wow and +-0.4 ms of flutter */
        d = 960.0f + wow * 576.0f * (0.7f * sine(wow_ph) + 0.3f * drift)
            + flut * 19.0f * sine(flut_ph);
        bl[pos & (LEN - 1)] = left[i];
        br[pos & (LEN - 1)] = right[i];
        out[0] = read(bl, pos & (LEN - 1), d);
        out[1] = read(br, pos & (LEN - 1), d);
        pos++;
        for (c = 0; c < 2; c++) {
            float x = out[c], h = noise_at(&rng) * hiss;
            x = x / (1.0f + 2.0f * sat * (x < 0 ? -x : x));    /* the knee: quiet passes, peaks give */
            l1[c] += k * (x - l1[c]);
            l2[c] += k * (l1[c] - l2[c]);
            hp[c] += 0.05f * (h - hp[c]);           /* the hiss without its lows */
            out[c] = l2[c] + (h - hp[c]);
        }
        left[i] += mix * (out[0] - left[i]);
        right[i] += mix * (out[1] - right[i]);
    }
    s->wow_ph = wow_ph, s->flut_ph = flut_ph, s->drift = drift, s->drift_to = drift_to;
    for (c = 0; c < 2; c++)
        s->l1[c] = l1[c], s->l2[c] = l2[c], s->hp[c] = hp[c];
    s->pos = pos, s->rng = rng;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, shape */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* wow, flutter, sat, tone */
    4, 5, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* hiss, mix */
};
static const char *const page_names[2] = { "play", "shape" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "tape", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, 0, 0,
    "Worn tape: wow and flutter, saturation, hiss and dulled highs.",
    0, 0, 0,                                /* expr, pos, voices */
    2, page_map, page_names,
};
