/* resonator: six tuned strings an effect excites (msdk/module.h). Delay lines ringing on the set's
 * chord, so whatever is sent here sounds in key: drums come out as a held chord. As a send, or an
 * insert. Each string glides when the key moves, or when `degree` or `chart` moves the chord. SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "modtime.h"

#define NSTR            6
#define LEN             4096                /* 11.7 Hz, below the lowest string */
#define MASK            (LEN - 1)
#define IN_GAIN         0.3f
#define BLOCKS_S        (MOD_RATE / (float)MOD_BLOCK)

enum { P_ROOT, P_OCTAVE, P_CHORD, P_DECAY, P_TONE, P_MIX, P_DEGREE, P_CHART, P_LEN, NP };
enum { C_OCTAVES, C_FIFTHS, C_TRIAD, C_WIDE, C_SCALE, C_HARM, C_HARMKEY, NCHORD };

static const struct mod_param params[NP] = {
    { "root",   "",  -1, 11, -1,    MOD_INT },
    { "octave", "",  1, 5, 3,       MOD_INT },
    { "chord",  "",  0, NCHORD - 1, C_TRIAD, MOD_INT },
    { "decay",  "s", 0.2f, 20, 4,   MOD_EXP },
    { "tone",   "%", 0, 100, 60,    MOD_LIN },
    { "mix",    "%", 0, 100, 40,    MOD_LIN },
    { "degree", "",  1, 7, 1,       MOD_INT },  /* which chord of the key: a scene holds it */
    { "chart",  "",  0, 6, 0,       MOD_INT },  /* melody's progressions, on from `degree` */
    { "chord len", "bar", 1, 4, 1,  MOD_INT },
};

struct string {
    float len, lp, fb;                      /* delay (frames), the damping's state, feedback */
    float d[LEN];
};

struct state {
    const struct mod_host *host;
    float p[NP];
    float pitch[NSTR];
    float hp_in, hp_out, duck;
    unsigned pos, turn;
    struct string st[NSTR];
};

static float pow2f(float x)                 /* no libm in a module */
{
    union { float f; uint32_t u; } v;
    int i = (int)(x + 1024.0f) - 1024;
    float f = x - (float)i;
    v.f = 1.0f + f * (0.6960f + f * (0.2244f + f * 0.0790f));
    v.u += (uint32_t)i << 23;
    return v.f;
}

static void set_param(void *mem, unsigned i, float x)
{
    if (i < NP)
        ((struct state *)mem)->p[i] = x;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    for (i = 0; i < NSTR; i++)
        s->pitch[i] = -1;
    s->duck = 1;
    return 1;
}

/* One string's tuning and decay each block: the rest ring on as they were. */
static void steer(struct state *s)
{
    static const int8_t step[NCHORD][NSTR] = {     /* in scale steps: 0 root, 4 fifth, 7 octave */
        { 0, 7, 14, 21, 28, 35 }, { 0, 4, 7, 11, 14, 18 }, { 0, 4, 7, 9, 11, 14 }, { 0, 4, 9, 13, 15, 19 },
        { 0, 1, 2, 3, 4, 5 },               /* scale: six of the mode's notes from the chord's */
    };
    /* the harmonic series over the chord's note (2026-11-15, the user: tuned to the key and its
     * harmonics): 1 to 6 times it, in semitones; harm key snaps each to the nearest note of the key */
    static const float harm[NSTR] = { 0, 12, 19.0196f, 24, 27.8631f, 31.0196f };
    int root = mt_key_root(s->host, s->p[P_ROOT]), bright = mt_key_bright(s->host, -1);
    unsigned t = s->turn++ % NSTR, c = (unsigned)(s->p[P_CHORD] + 0.5f);
    struct string *g = &s->st[t];
    float target, f, n;
    int deg = (int)(s->p[P_DEGREE] + 0.5f) - 1 + mt_chart(s->host, (int)(s->p[P_CHART] + 0.5f), (int)(s->p[P_LEN] + 0.5f));
    c = c < NCHORD ? c : C_TRIAD;
    deg %= 7;
    /* the mode's own notes, so the chord is right on any degree of any mode */
    {
        int base = root + 12 * ((int)(s->p[P_OCTAVE] + 0.5f) + 1) - (deg >= 4 ? 12 : 0);
        if (c < C_HARM)
            target = (float)(base + mt_scale(bright, deg + step[c][t]));
        else {
            target = (float)(base + mt_scale(bright, deg)) + harm[t];
            if (c == C_HARMKEY) {           /* the key's note nearest it */
                int k, n, best = base;
                float gap = 99, e;
                for (k = 0; k < 7 * 6; k++) {
                    n = base - 12 + mt_scale(bright, k);
                    e = (float)n - target;
                    if (e > 6)
                        break;
                    if ((e < 0 ? -e : e) < gap)
                        gap = e < 0 ? -e : e, best = n;
                }
                target = (float)best;
            }
        }
    }
    s->pitch[t] = s->pitch[t] < 0 ? target : s->pitch[t] + 0.02f * (target - s->pitch[t]);
    f = 440.0f * pow2f((s->pitch[t] - 69) * (1.0f / 12));
    g->len = MOD_RATE * (1.0f / f);
    if (g->len > LEN - 4)
        g->len = LEN - 4;
    if (g->len < 4)
        g->len = 4;
    /* -60 dB in `decay` seconds: 2^(-10 * trips / rounds a second) */
    n = -10.0f * (1.0f / s->p[P_DECAY]) * (1.0f / f);
    g->fb = pow2f(n < -8 ? -8 : n);
}

static void process(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    static float in[MOD_BLOCK], wet[MOD_BLOCK];
    struct state *s = mem;
    float mix = s->p[P_MIX] * 0.01f, damp = 0.15f + 0.0085f * s->p[P_TONE], peak = 0;
    float gain = IN_GAIN * s->duck, hi = s->hp_in, ho = s->hp_out;
    unsigned i, t, pos = s->pos;
    steer(s);
    if (n > MOD_BLOCK)
        return;
    for (i = 0; i < n; i++) {               /* no DC in: it would pile up in the strings */
        float x = 0.5f * (left[i] + right[i]);
        ho = 0.996f * (ho + x - hi);
        hi = x;
        in[i] = gain * ho;
        wet[i] = 0;
    }
    s->hp_in = hi, s->hp_out = ho;
    for (t = 0; t < NSTR; t++) {
        struct string *g = &s->st[t];
        float *restrict d = g->d;
        int l = (int)g->len;
        float fr = g->len - (float)l, lp = g->lp, fb = g->fb;
        unsigned w = pos;
        if (l > (int)n && l + (int)n + 1 < (int)LEN) {
            /* longer than the block (and not so long that its reads wrap round onto the block's
             * writes): none of its reads is of a place it writes, so the reads all come first
             * (2026-11-14: each waited for the write before it); the same sums */
            float ys[MOD_BLOCK];
            for (i = 0; i < n; i++) {
                float a = d[(w + i - (unsigned)l) & MASK], b = d[(w + i - (unsigned)l - 1) & MASK];
                ys[i] = a + fr * (b - a);
            }
            for (i = 0; i < n; i++) {
                lp += damp * (ys[i] - lp);
                d[(w + i) & MASK] = in[i] + fb * lp;
                wet[i] += ys[i];
            }
        } else
        for (i = 0; i < n; i++) {
            float a = d[(w - (unsigned)l) & MASK], b = d[(w - (unsigned)l - 1) & MASK];
            float y = a + fr * (b - a);
            lp += damp * (y - lp);
            d[w & MASK] = in[i] + fb * lp;
            wet[i] += y;
            w++;
        }
        g->lp = lp;
    }
    s->pos = (pos + n) & MASK;
    for (i = 0; i < n; i++) {
        float y = wet[i] * 0.4f, m = y < 0 ? -y : y;
        peak = m > peak ? m : peak;
        y = y > 0.95f ? 0.95f : y < -0.95f ? -0.95f : y;
        left[i] = left[i] + mix * (y - left[i]);
        right[i] = right[i] + mix * (y - right[i]);
    }
    /* In tune and held, strings pile up: what comes in backs off, and comes back slowly. */
    if (peak > 0.7f)
        s->duck *= 0.8f;
    else if (s->duck < 1)
        s->duck += 0.002f;
}

static const char *label(unsigned i, float x)
{
    static const char *const names[13] = { "key", "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char *const chords[NCHORD] = { "octave", "fifths", "triad", "wide", "scale", "harmon", "harm key" };
    static const char *const degrees[7] = { "1", "2", "3", "4", "5", "6", "7" };
    int v = (int)(x + 1.5f);
    if (i == P_DEGREE && v >= 2 && v <= 8)
        return degrees[v - 2];
    if (i == P_CHART && v >= 1 && v <= 7)
        return mt_prog_names[v - 1];
    if (i == P_ROOT && v >= 0 && v < 13)
        return names[v];
    return i == P_CHORD && v >= 1 && v <= NCHORD ? chords[v - 1] : 0;
}

/* The panel's pages: decay, tone, chord, mix: what is turned on stage; root and octave are set once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[3 * 4] = {
    3, 4, 2, 5,   /* decay, tone, chord, mix */
    0, 1, 6, 7,   /* root, octave, degree, chart */
    8, MOD_PAGE_NONE, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* chord len, -, -, - */
};
static const char *const page_names[3] = { "play", "key", "chord" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "resonator", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "Six strings tuned to the set's chord: whatever you send rings in key.",
    0, 0, 0,
    3, page_map, page_names,
};
