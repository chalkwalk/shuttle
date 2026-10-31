/* acid: a mono bass engine module (msdk/module.h), for sequences. One voice with its own
 * note stack (Shuttle gives a non-MONO engine every note): a PolyBLEP saw or square, a
 * 4-pole ladder low-pass with soft saturation in its loop, a filter envelope that decays,
 * and an amplitude gate.
 *   accent: a note with velocity 100 or more: brighter, louder, a snappier sweep; the
 *           sweeps of accents close together build up (as a charging capacitor would)
 *   slide:  a note played before the last one is released glides there, without starting
 *           the envelopes again; releasing it goes back to a note still held
 *   drive:  saturation after the filter
 * From seq (modules/seq): its accent steps play at 127 and its slide steps start the next
 * note before ending their own, so a pattern there plays it as intended (deskrack: -s
 * source=seq -s voice=acid -v "source.step 2=3129" is A3, slide, half gate).
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include <string.h>
#include "module.h"

#define STACK           16

enum { P_WAVE, P_CUTOFF, P_RES, P_ENVMOD, P_DECAY, P_ACCENT, P_SLIDE, P_DRIVE, P_TUNE, P_VOLUME, NP };

static const struct mod_param params[NP] = {
    { "wave",    "",   0, 1, 0,          MOD_LIN },     /* 0 saw ... 1 square */
    { "cutoff",  "Hz", 30, 8000, 350,    MOD_EXP },
    { "reso",    "%",  0, 100, 70,       MOD_LIN },
    { "env mod", "%",  0, 100, 60,       MOD_LIN },     /* the sweep: up to 4 octaves */
    { "decay",   "ms", 30, 3000, 300,    MOD_EXP },
    { "accent",  "%",  0, 100, 60,       MOD_LIN },
    { "slide",   "ms", 5, 500, 60,       MOD_EXP },
    { "drive",   "%",  0, 100, 20,       MOD_LIN },
    { "tune",    "st", -12, 12, 0,       MOD_INT },
    { "volume",  "%",  0, 100, 60,       MOD_LIN },
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t stack[STACK], vel[STACK];       /* the notes held, oldest first */
    unsigned n;
    float phase, inc, target;               /* the oscillator; target: where a slide goes */
    float slide_k, decay_k;                 /* per-sample coefficients */
    float fenv, aenv, acc, acc_level;       /* filter env, amplitude, the accent's sweep */
    unsigned gate;
    float accented;                         /* this note's accent, 0 or 1 */
    float y[4];                             /* the ladder's stages */
    float bend, press, timbre;              /* the channel's: pitch bend (a ratio), pressure, timbre */
    float nbend, npress, ntimbre;           /* the sounding note's own (MPE, poly aftertouch) */
};

static float freq(const struct state *s, unsigned note)
{
    return 440.0f * powf(2.0f, ((int)note + s->p[P_TUNE] - 69) / 12.0f) / MOD_RATE;
}

static float coef(float ms) { return 1.0f - expf(-1000.0f / (ms * MOD_RATE)); }

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    s->slide_k = coef(s->p[P_SLIDE] / 3);   /* most of the way in the time given */
    s->decay_k = coef(s->p[P_DECAY] / 6.9f);
    if (i == P_TUNE && s->n)
        s->target = freq(s, s->stack[s->n - 1]);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->bend = s->nbend = 1.0f;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    set_param(s, 0, s->p[0]);
    s->inc = s->target = freq(s, 36);
    return 1;
}

static void remove_note(struct state *s, unsigned note)
{
    unsigned i, j;
    for (i = j = 0; i < s->n; i++)
        if (s->stack[i] != note)
            s->stack[j] = s->stack[i], s->vel[j] = s->vel[i], j++;
    s->n = j;
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    int legato = s->n > 0;
    remove_note(s, note);
    if (s->n == STACK)                      /* full: the oldest goes */
        remove_note(s, s->stack[0]);
    s->stack[s->n] = note, s->vel[s->n] = vel, s->n++;
    s->nbend = 1, s->npress = s->ntimbre = 0;
    s->target = freq(s, note);
    if (legato)                             /* slide: no new envelopes */
        return;
    s->inc = s->target;
    s->gate = 1;
    s->fenv = 1;
    s->accented = vel >= 100;
    if (s->accented)                        /* accents close together build up */
        s->acc = s->acc * 0.5f + 1.0f;
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned was_top = s->n && s->stack[s->n - 1] == note;
    remove_note(s, note);
    if (!s->n)
        s->gate = 0;
    else if (was_top)                       /* back to a note still held, sliding */
        s->target = freq(s, s->stack[s->n - 1]);
}

static float blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static float sat(float x)                   /* tanh-like, cheap: exact at 0, +-1 by |x| = 3 */
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float wave = s->p[P_WAVE], res = s->p[P_RES] / 100.0f, envmod = s->p[P_ENVMOD] / 100.0f;
    float acc_amt = s->p[P_ACCENT] / 100.0f * s->accented, drive = 1.0f + 4.0f * s->p[P_DRIVE] / 100.0f;
    float vol = s->p[P_VOLUME] / 100.0f * 0.125f, k = 4.2f * res, fc, g, pr, tb;  /* about polysaw's level */
    float acc_k = coef(70.0f), att = coef(1.0f), rel = coef(8.0f / 6.9f);   /* the accent sweep: ~0.2 s */
    unsigned i;
    /* the cutoff once a block: the knob, the envelope (4 octaves), the accent's sweep */
    pr = s->press + s->npress, tb = s->timbre + s->ntimbre;
    pr = pr > 1 ? 1 : pr, tb = tb > 1 ? 1 : tb;
    vol *= 1.0f + 0.5f * pr;
    fc = s->p[P_CUTOFF] * powf(2.0f, 4.0f * envmod * s->fenv + 2.5f * acc_amt * s->acc + pr + 2.0f * tb);
    if (fc > 18000.0f)
        fc = 18000.0f;
    g = 1.0f - expf(-6.2831853f * fc / MOD_RATE);
    for (i = 0; i < n; i++) {
        float t = s->phase, saw, sq, x, fb, inc;
        s->inc += (s->target - s->inc) * s->slide_k;
        inc = s->inc * s->bend * s->nbend;
        saw = 2.0f * t - 1.0f - blep(t, inc);
        {
            float t2 = t + 0.5f;
            if (t2 >= 1.0f)
                t2 -= 1.0f;
            sq = saw - (2.0f * t2 - 1.0f - blep(t2, inc));
        }
        x = saw + wave * (sq - saw);
        if ((s->phase += inc) >= 1.0f)
            s->phase -= 1.0f;
        /* the ladder: the feedback saturated, four one-pole stages, the loss of level at
         * high resonance partly made up */
        fb = sat(x - k * s->y[3]);
        s->y[0] += g * (fb - s->y[0]);
        s->y[1] += g * (s->y[0] - s->y[1]);
        s->y[2] += g * (s->y[1] - s->y[2]);
        s->y[3] += g * (s->y[2] - s->y[3]);
        x = s->y[3] * (1.0f + 0.6f * k);
        /* the gate: a fast attack and release; an accent a little louder */
        s->aenv += ((s->gate ? 1.0f : 0.0f) - s->aenv) * (s->gate ? att : rel);
        x = sat(drive * x) * s->aenv * (1.0f + 0.5f * acc_amt);
        left[i] = x * vol;
    }
    s->fenv -= s->fenv * s->decay_k * n;    /* the envelopes once a block */
    if (s->fenv < 0)
        s->fenv = 0;
    s->acc -= s->acc * acc_k * n;
    if (s->acc < 0)
        s->acc = 0;
    if (!(s->y[3] == s->y[3]))              /* never stay NaN */
        memset(s->y, 0, sizeof s->y);
    memcpy(right, left, n * sizeof *left);
}

/* expression from the host (abi 6): the channel's, or the sounding note's (the top of the
 * stack); pressure opens the filter and adds level, timbre opens it further */
static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = mem;
    int all = note < 0;
    if (!all && !(s->n && s->stack[s->n - 1] == (unsigned)note))
        return;
    if (kind == MOD_X_BEND)
        *(all ? &s->bend : &s->nbend) = powf(2.0f, value / 12.0f);
    else if (kind == MOD_X_PRESSURE)
        *(all ? &s->press : &s->npress) = value;
    else if (kind == MOD_X_TIMBRE)
        *(all ? &s->timbre : &s->ntimbre) = value;
}

static void cc(void *mem, unsigned c, unsigned value)
{
    if (c == 71)                            /* (CC 74 comes as timbre, expr) */
        set_param(mem, P_RES, value * 100.0f / 127.0f);
}

/* The panel's pages: a bass line's four: cutoff, resonance, env mod, decay; the wave is chosen once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[3 * 4] = {
    1, 2, 3, 4,   /* cutoff, reso, env mod, decay */
    5, 6, 7, 0,   /* accent, slide, drive, wave */
    8, 9, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* tune, volume, -, - */
};
static const char *const page_names[3] = { "play", "tone", "out" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "acid", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    cc, 0, 0, 0, 0,
    "Mono bass: saw or square into a resonant 4-pole filter; accent on loud notes, slide on overlapping ones.",
    expr, 0, 0,
    3, page_map, page_names,
};
