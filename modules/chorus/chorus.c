/* chorus: a stereo chorus / ensemble / flanger effect module (msdk/module.h). The input
 * (both sides summed) goes into a delay line read by modulated taps:
 *   - chorus: two taps, 7-20 ms, one LFO in quadrature, one tap a side;
 *   - ensemble: three taps a side, 120 degrees apart, each moved by a slow and a fast LFO
 *     (the string-machine sound): a side each of the outer two, the middle one in both;
 *   - flanger: one short tap a side (0.5-6 ms), fed back.
 * rate: the LFO's speed; depth: how far the taps move; mix: wet against dry (at 50 % equal;
 * Shuttle's own level for the effect is on top); feedback: the flanger's; sync: the LFO's
 * cycle as a note value at the host's tempo instead of rate, kept on the beat (a flanger
 * sweeping once a bar). SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

#define LEN             4096                /* 85 ms, a power of two */
#define TWO_PI          6.2831853f

enum { P_MODE, P_RATE, P_DEPTH, P_MIX, P_FEEDBACK, P_SYNC, NP };
enum { M_CHORUS, M_ENSEMBLE, M_FLANGER };

static const struct mod_param params[NP] = {
    { "mode",     "",   0, 2, M_ENSEMBLE, MOD_INT },
    { "rate",     "Hz", 0.05f, 8, 0.6f,   MOD_EXP },
    { "depth",    "%",  0, 100, 50,       MOD_LIN },
    { "mix",      "%",  0, 100, 50,       MOD_LIN },
    { "feedback", "%",  -95, 95, 50,      MOD_LIN },
    { "sync",     "",   0, MT_N - 1, 0,   MOD_INT },
};

struct state {
    const struct mod_host *host;
    float p[NP];
    float buf[LEN];
    unsigned pos, filled;                   /* filled: samples written so far (up to LEN) */
    float ph, ph2;                          /* LFO phases, 0-1 */
    float fbl, fbr;                         /* the flanger's last outputs */
    float dc;
};

/* a sine from a phase 0-1: a parabola pair, good to about 0.1 % (no sinf a sample) */
static float sine(float ph)
{
    float x = ph - (float)(int)ph, y;
    x = x < 0.5f ? x : x - 1.0f;            /* -0.5 .. 0.5 */
    y = 8.0f * x - 16.0f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

/* the line read d samples back, linearly interpolated; before that much is written (just
 * loaded), the input now: a swap to it has no dip while the line fills */
static float tap(const struct state *s, float d)
{
    int i = (int)d;
    if ((unsigned)i + 1 >= s->filled)
        return s->buf[s->pos];
    float f = d - (float)i, a, b;
    unsigned k = (s->pos - (unsigned)i) & (LEN - 1);
    a = s->buf[k], b = s->buf[(k - 1) & (LEN - 1)];
    return a + f * (b - a);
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
    s->ph2 = 0.37f;
    return 1;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    int mode = (int)(s->p[P_MODE] + 0.5f);
    float rate = s->p[P_RATE] / MOD_RATE, depth = s->p[P_DEPTH] / 100.0f;
    unsigned sync = (unsigned)(s->p[P_SYNC] + 0.5f);
    float period = mt_period(s->host, sync);
    if (period > 0.0f) {                    /* a note value: its rate, nudged onto the beat */
        rate = 1.0f / period;
        s->ph = mt_follow(s->ph, mt_phase(s->host, sync));
    }
    float wet = s->p[P_MIX] / 100.0f, dry = 1.0f - wet, fb = s->p[P_FEEDBACK] / 100.0f;
    float ms = MOD_RATE / 1000.0f;
    unsigned i;
    for (i = 0; i < n; i++) {
        float in = 0.5f * (left[i] + right[i]), l, r;
        s->ph += rate;
        if (s->ph >= 1.0f)
            s->ph -= 1.0f;
        if (mode == M_FLANGER) {            /* the taps feed back into the line */
            float a = sine(s->ph), b = sine(s->ph + 0.25f);
            s->buf[s->pos] = in + fb * 0.5f * (s->fbl + s->fbr);
            l = s->fbl = tap(s, ms * (0.5f + 5.5f * depth * 0.5f * (1.0f + a)));
            r = s->fbr = tap(s, ms * (0.5f + 5.5f * depth * 0.5f * (1.0f + b)));
        } else if (mode == M_ENSEMBLE) {    /* three taps, slow and fast, 120 degrees apart */
            float t[3];
            unsigned k;
            s->ph2 += rate * 8.7f;
            if (s->ph2 >= 1.0f)
                s->ph2 -= 1.0f;
            s->buf[s->pos] = in;
            for (k = 0; k < 3; k++) {
                float m = sine(s->ph + k / 3.0f) + 0.15f * sine(s->ph2 + k / 3.0f);
                t[k] = tap(s, ms * (12.0f + 9.0f * depth * m));
            }
            l = (t[0] + 0.4f * t[1]) * 0.55f;
            r = (t[2] + 0.4f * t[1]) * 0.55f;
        } else {                            /* chorus: a tap a side, in quadrature */
            s->buf[s->pos] = in;
            l = tap(s, ms * (13.5f + 6.5f * depth * sine(s->ph)));
            r = tap(s, ms * (13.5f + 6.5f * depth * sine(s->ph + 0.25f)));
        }
        s->pos = (s->pos + 1) & (LEN - 1);
        if (s->filled < LEN)
            s->filled++;
        left[i] = dry * left[i] + wet * l;
        right[i] = dry * right[i] + wet * r;
    }
    if (!(s->fbl == s->fbl) || !(s->fbr == s->fbr))     /* never stay NaN */
        s->fbl = s->fbr = 0;
}

static const char *label(unsigned i, float x)
{
    static const char *const modes[] = { "chorus", "ensmbl", "flange" };
    int v = (int)(x + 0.5f);
    if (i == P_SYNC && v >= 0 && v < MT_N)
        return mt_names[v];
    return i == P_MODE && v >= 0 && v <= 2 ? modes[v] : 0;
}

/* The panel's pages: the mode is chosen once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[2 * 4] = {
    1, 2, 4, 3,   /* rate, depth, feedback, mix */
    0, 5, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* mode, sync, -, - */
};
static const char *const page_names[2] = { "play", "mode" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "chorus", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "Stereo chorus, ensemble or flanger: delayed copies moved by slow LFOs, free or synced to the beat.",
    0, 0, 0,
    2, page_map, page_names,
};
