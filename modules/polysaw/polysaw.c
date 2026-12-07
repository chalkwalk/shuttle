/* polysaw: an 8-voice virtual analogue engine module (msdk/module.h). A band-limited
 * (PolyBLEP) saw/pulse oscillator per voice, a state-variable low-pass filter (zero-delay,
 * stable at any setting) with its own envelope, an amplitude envelope. SPDX-License-Identifier: MIT */
#include <math.h>
#include <string.h>
#include "module.h"
#include "modview.h"

#define NV              8

enum { P_WAVE, P_PW, P_CUTOFF, P_RES, P_ENVAMT, P_ATTACK, P_DECAY, P_SUSTAIN, P_RELEASE,
       P_VOLUME, P_SPREAD, NP };

static const struct mod_param params[NP] = {
    { "wave",    "",   0, 1, 0,       MOD_LIN },        /* 0 saw ... 1 pulse */
    { "width",   "%",  5, 95, 50,     MOD_LIN },
    { "cutoff",  "Hz", 40, 16000, 2000, MOD_EXP },
    { "reso",    "%",  0, 95, 20,     MOD_LIN },
    { "env amt", "oct", 0, 6, 2,      MOD_LIN },
    { "attack",  "ms", 1, 5000, 5,    MOD_EXP },
    { "decay",   "ms", 1, 5000, 300,  MOD_EXP },
    { "sustain", "%",  0, 100, 60,    MOD_LIN },
    { "release", "ms", 1, 5000, 300,  MOD_EXP },
    { "volume",  "%",  0, 100, 60,    MOD_LIN },
    { "spread",  "%",  0, 100, 50,    MOD_LIN },      /* the notes across the stereo field */
};
/* spread: where each new note goes, by turns (left, right, nearer the middle, ...) */
static const float pan_seq[8] = { -1.0f, 1.0f, -0.5f, 0.5f, -0.75f, 0.75f, -0.25f, 0.25f };

struct voice {
    unsigned note, gate, age;
    float phase, inc, vel, pan;
    float env, fenv;                        /* amplitude and filter envelopes, 0..1 */
    int stage;                              /* 0 off, 1 attack, 2 decay/sustain, 3 release */
    float lp, bp;                           /* the filter's state */
    float bend, press, timbre, rel;         /* the note's own expression (MPE, poly aftertouch) */
};

struct state {
    const struct mod_host *host;
    float p[NP];
    float a_rate, d_rate, r_rate;           /* per-sample envelope coefficients */
    unsigned clock;
    float bend, press, timbre;              /* the channel's: pitch bend (a ratio), pressure, timbre */
    struct voice v[NV];
    unsigned nv;                            /* new notes on v[0 .. nv) (the host's limit) */
};

static float coef(float ms)                 /* one-pole: 63 % of the way in ms */
{
    return 1.0f - expf(-1000.0f / (ms * MOD_RATE));
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    s->a_rate = coef(s->p[P_ATTACK] / 1.466f); /* attack aims at 1.3: at 1 in the time given */
    s->d_rate = coef(s->p[P_DECAY] / 6.9f);    /* decay and release: the time to -60 dB */
    s->r_rate = coef(s->p[P_RELEASE] / 6.9f);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->bend = 1.0f;
    s->host = host;
    s->nv = NV;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    set_param(s, 0, s->p[0]);
    return 1;
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    struct voice *v = &s->v[0];
    unsigned i;
    for (i = 0; i < NV; i++)                /* the same note again, a free voice, or the oldest */
        if (s->v[i].note == note && s->v[i].stage) {
            v = &s->v[i];
            break;
        }
    if (i == NV)
        for (i = 0; i < s->nv; i++) {
            if (!s->v[i].stage) {
                v = &s->v[i];
                break;
            }
            if (s->v[i].age < v->age)
                v = &s->v[i];
        }
    v->note = note;
    v->gate = 1;
    v->age = ++s->clock;
    v->pan = pan_seq[s->clock & 7];
    v->inc = 440.0f * powf(2.0f, ((int)note - 69) / 12.0f) / MOD_RATE;
    v->vel = vel / 127.0f;
    v->stage = 1;
    v->bend = 1, v->press = v->timbre = 0, v->rel = 1;
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned i;
    for (i = 0; i < NV; i++)
        if (s->v[i].note == note && s->v[i].gate) {
            s->v[i].gate = 0;
            s->v[i].stage = 3;
        }
}

static float blep(float t, float dt)        /* PolyBLEP residual around a discontinuity */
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

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float wave = s->p[P_WAVE], pw = s->p[P_PW] / 100.0f, res = s->p[P_RES] / 100.0f;
    float sus = s->p[P_SUSTAIN] / 100.0f, vol = s->p[P_VOLUME] / 100.0f * 0.44f;
    float damp = 2.0f * (1.0f - res);
    unsigned i, k;
    memset(left, 0, n * sizeof *left);
    memset(right, 0, n * sizeof *right);
    for (k = 0; k < NV; k++) {
        struct voice *v = &s->v[k];
        float fc, g, a1, a2, a3, p = v->pan * s->p[P_SPREAD] / 100.0f;
        float gl = vol * (p > 0 ? 1.0f - p : 1.0f), gr = vol * (p < 0 ? 1.0f + p : 1.0f);  /* the middle as before */
        float inc = v->inc * s->bend * v->bend, pr = v->press + s->press, tb = v->timbre + s->timbre;
        if (!v->stage)
            continue;
        pr = pr > 1 ? 1 : pr, tb = tb > 1 ? 1 : tb;
        gl *= 1.0f + 0.5f * pr, gr *= 1.0f + 0.5f * pr;   /* pressure: louder and brighter; timbre: brighter */
        /* the filter once per block, from the filter envelope: a zero-delay state-variable
         * low-pass, stable at any cutoff and resonance */
        fc = s->p[P_CUTOFF] * powf(2.0f, s->p[P_ENVAMT] * v->fenv + pr + 3.0f * tb);
        if (fc > 18000.0f)
            fc = 18000.0f;
        g = tanf(3.14159265f * fc / MOD_RATE);
        a1 = 1.0f / (1.0f + g * (g + damp)), a2 = g * a1, a3 = g * a2;
        /* The voice's state in locals for the block: left and right are floats too, so with
         * it in the struct every store to them reloaded it (2026-11-14: the same sums) */
        float ph = v->phase, env = v->env, lp = v->lp, bp = v->bp;
        const float vel = v->vel, rel = v->rel, a_rate = s->a_rate, d_rate = s->d_rate, r_rate = s->r_rate;
        int stage = v->stage;
        for (i = 0; i < n; i++) {
            float t = ph, saw, pulse, x, v1, v2, v3;
            saw = 2.0f * t - 1.0f - blep(t, inc);
            {
                float t2 = t + 1.0f - pw;
                if (t2 >= 1.0f)
                    t2 -= 1.0f;
                pulse = saw - (2.0f * t2 - 1.0f - blep(t2, inc)) + (1.0f - 2.0f * pw);
            }
            x = saw + wave * (pulse - saw);
            if ((ph += inc) >= 1.0f)
                ph -= 1.0f;
            /* envelopes */
            switch (stage) {
            case 1:
                env += (1.3f - env) * a_rate;
                if (env >= 1.0f) {
                    env = 1.0f;
                    stage = 2;
                }
                break;
            case 2:
                env += (sus - env) * d_rate;
                break;
            case 3:
                env -= env * r_rate * rel;
                if (env < 5.6e-4f) {            /* -65 dB under its peak: a tail no one hears */
                    env = 0.0f;
                    stage = 0;
                }
                break;
            }
            v3 = x - lp;                    /* lp, bp: the integrators' states */
            v1 = a1 * bp + a2 * v3;
            v2 = lp + a2 * bp + a3 * v3;
            bp = 2 * v1 - bp;
            lp = 2 * v2 - lp;
            left[i] += v2 * env * vel * gl;
            right[i] += v2 * env * vel * gr;
        }
        v->phase = ph, v->env = v->fenv = env, v->lp = lp, v->bp = bp, v->stage = stage;
    }
}

/* expression from the host (abi 6): bend, pressure and timbre for a note (its voice) or
 * for all; the release velocity of a note about to end */
static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = mem;
    unsigned i;
    if (note < 0) {
        if (kind == MOD_X_BEND)
            s->bend = powf(2.0f, value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            s->press = value;
        else if (kind == MOD_X_TIMBRE)
            s->timbre = value;
        return;
    }
    for (i = 0; i < NV; i++) {
        struct voice *v = &s->v[i];
        if (v->note != (unsigned)note || !v->stage)
            continue;
        if (kind == MOD_X_BEND)
            v->bend = powf(2.0f, value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            v->press = value;
        else if (kind == MOD_X_TIMBRE)
            v->timbre = value;
        else if (kind == MOD_X_RELEASE && v->gate && value > 0)
            v->rel = powf(2.0f, 2.0f * value - 1.0f);   /* 64: as set; harder: up to twice as fast */
    }
}


static void voices(void *mem, unsigned n)
{
    struct state *s = mem;
    s->nv = n < 1 ? 1 : n > NV ? NV : n;
}

/* The panel's pages: the filter first, the wave is chosen once (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[3 * 4] = {
    2, 3, 4, 1,   /* cutoff, reso, env amt, width */
    0, 10, 9, MOD_PAGE_NONE,   /* wave, spread, volume, - */
    5, 6, 7, 8,   /* attack, decay, sustain, release */
};
static const char *const page_names[3] = { "play", "source", "env" };

/* The picture (2.3): the env page its envelope, the youngest sounding note on it */
static const uint8_t page_view[3] = { MOD_VIEW_NONE, MOD_VIEW_NONE, MOD_VIEW_ENV };
static int view(void *mem, unsigned page, struct mod_view *o)
{
    struct state *s = mem;
    unsigned i, best = NV;
    float sus = s->p[P_SUSTAIN] / 100.0f;
    (void)page;
    mod_view_adsr(o, s->p[P_ATTACK], s->p[P_DECAY], sus, s->p[P_RELEASE], -1);
    for (i = 0; i < NV; i++)
        if (s->v[i].stage && (best == NV || s->v[i].age > s->v[best].age))
            best = i;
    if (best < NV)
        o->at = (int16_t)mod_view_adsr_at(o, s->v[best].stage, s->v[best].env, sus);
    return mod_view_hash(o, sizeof *o, 1);
}

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "polysaw", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, 0, 0, 0, 0,                          /* CC 74 comes as timbre (expr) */
    "Virtual analogue, 8 voices: saw or pulse into a resonant filter with its own envelope.",
    expr, 0, voices,
    3, page_map, page_names,
    0, 0, 0,                                /* grid */
    0,                                      /* status */
    0, 0, { 0 }, 0,                         /* cost, version, cost_m, pad */
    0, 0, 0, 0, 0, 0,                       /* save, load; picks; source, chop */
    page_view, view,
};
