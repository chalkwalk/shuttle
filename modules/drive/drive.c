/* drive: a filter, drive and crusher effect module (msdk/module.h), stereo.
 *   - drive: gain into a soft clipper (tanh-like), its level made up so louder is not
 *     only louder; 0 dB is clean;
 *   - filter: a resonant state-variable filter after it (Chamberlin, run twice a sample
 *     so it stays stable up to its 12 kHz top; its band-pass saturates, so resonance
 *     limits itself), low-pass, band-pass or high-pass;
 *   - crush: fewer bits (16 down to 2) and a lower sample rate (held samples), lo-fi.
 * SPDX-License-Identifier: MIT */
#include "module.h"

enum { P_DRIVE, P_CUTOFF, P_RESO, P_TYPE, P_BITS, P_DOWN, P_MIX, NP };
enum { T_LOW, T_BAND, T_HIGH };

static const struct mod_param params[NP] = {
    { "drive",  "dB", 0, 36, 6,          MOD_LIN },
    { "cutoff", "Hz", 40, 12000, 12000,  MOD_EXP },
    { "reso",   "%",  0, 100, 10,        MOD_LIN },
    { "type",   "",   0, 2, T_LOW,       MOD_INT },
    { "bits",   "",   2, 16, 16,         MOD_INT },
    { "rate",   "/",  1, 32, 1,          MOD_INT },   /* sample rate divided by */
    { "mix",    "%",  0, 100, 100,       MOD_LIN },
};

struct state {
    float p[NP];
    float gain, makeup, f, q, step;         /* from the parameters */
    float lo[2], bp[2];                     /* the filter, each side */
    float held[2];
    unsigned count;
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
    float fc = s->p[P_CUTOFF], g, w;
    unsigned bits = (unsigned)(s->p[P_BITS] + 0.5f);
    s->gain = 1.0f;
    for (g = s->p[P_DRIVE]; g >= 6.0f; g -= 6.0f)   /* dB to gain, no powf */
        s->gain *= 1.9953f;
    s->gain *= 1.0f + g * (0.1220f + g * 0.0071f);
    s->makeup = 0.5f / clip(0.5f * s->gain);        /* a half-scale input stays half-scale */
    if (fc > 12000.0f)
        fc = 12000.0f;
    w = 3.14159265f * fc / (2.0f * MOD_RATE);       /* the filter runs at twice the rate */
    s->f = 2.0f * (w - w * w * w / 6.0f + w * w * w * w * w / 120.0f);   /* 2 sin(w) */
    s->q = 2.0f - 1.96f * s->p[P_RESO] / 100.0f;    /* damping: 2 (none) .. 0.04 */
    s->step = bits >= 16 ? 0 : 2.0f / (float)(1u << bits);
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
    update(s);
    return 1;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    unsigned i, c, down = (unsigned)(s->p[P_DOWN] + 0.5f), type = (unsigned)(s->p[P_TYPE] + 0.5f);
    float mix = s->p[P_MIX] / 100.0f;
    int filtered = s->p[P_CUTOFF] < 11999.0f || type != T_LOW || s->p[P_RESO] > 10.5f;
    for (i = 0; i < n; i++) {
        float *io[2] = { &left[i], &right[i] };
        int take = s->count == 0;
        if (++s->count >= down)
            s->count = 0;
        for (c = 0; c < 2; c++) {
            float dry = *io[c], x = dry, hp = 0;
            unsigned k;
            if (s->gain > 1.0001f)
                x = clip(x * s->gain) * s->makeup;
            if (filtered) {
                for (k = 0; k < 2; k++) {
                    s->lo[c] += s->f * s->bp[c];
                    hp = x - s->lo[c] - s->q * s->bp[c];
                    s->bp[c] += s->f * hp;
                    s->bp[c] = 2.0f * clip(0.5f * s->bp[c]);   /* resonance limits itself */
                }
                x = type == T_LOW ? s->lo[c] : type == T_BAND ? s->bp[c] : hp;
                if (!(s->bp[c] == s->bp[c]) || s->bp[c] > 1e4f || s->bp[c] < -1e4f)
                    s->lo[c] = s->bp[c] = 0;        /* never stay blown up */
            }
            if (s->step > 0)
                x = s->step * (float)(int)(x / s->step + (x < 0 ? -0.5f : 0.5f));
            if (down > 1) {
                if (take)
                    s->held[c] = x;
                x = s->held[c];
            }
            *io[c] = mix >= 1.0f ? x : dry + mix * (x - dry);
        }
    }
}

static const char *label(unsigned i, float x)
{
    static const char *const types[] = { "low", "band", "high" };
    int v = (int)(x + 0.5f);
    if (i == P_TYPE && v >= 0 && v <= 2)
        return types[v];
    if (i == P_BITS && v >= 16)
        return "off";
    if (i == P_DOWN && v <= 1)
        return "off";
    if (i == P_CUTOFF && x >= 11999.0f)
        return "open";
    return 0;
}

/* The panel's pages: the type is chosen once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 6,   /* drive, cutoff, reso, mix */
    3, 4, 5, MOD_PAGE_NONE,   /* type, bits, rate, - */
};
static const char *const page_names[2] = { "play", "shape" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "drive", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "Drive into a soft clipper, a resonant filter, then a bit and sample-rate crusher.",
    0, 0, 0,
    2, page_map, page_names,
};
