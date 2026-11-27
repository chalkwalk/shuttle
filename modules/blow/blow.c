/* blow: blown pipes, from sax to pan pipes (docs/design/2026-11-25-blow-design.md).
 * Each voice is a tube, a delay line with a loss filter, driven by one of three mouths: a reed
 * (sax, after Perry Cook's Saxofony: the reed between two delay lines, so a conical bore's even
 * harmonics sound), lips (trumpet, after Cook's Brass: a resonant lip filter, its opening the
 * square of its motion), or an air jet over an edge (whistle, recorder, pan pipes: a soft
 * clipper in the loop, the pan pipe's far end closed so only odd harmonics ring).
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include <string.h>
#include "module.h"

#define NV              8
#define NSTACK          16
#define LEN             1024                /* the bore's line: the lowest note F#1 (lower: an octave up) */
#define LEN2            256                 /* the reed's short side (0.2 of the bore) */
#define PI              3.14159265f


enum { P_MODEL, P_BREATH, P_TONE, P_NOISE, P_VIBRATO, P_EXPR, P_GLIDE, P_SCOOP, NP };
enum { M_SAX, M_TRUMPET, M_WHISTLE, M_RECORDER, M_PANPIPE, NM };
enum { X_REED, X_LIPS, X_JET };

static const struct mod_param params[NP] = {
    { "model",   "",   0, NM - 1, 0,  MOD_INT, MOD_P_NO_GLIDE },
    { "breath",  "%",  0, 100, 70,    MOD_LIN },        /* how hard the player blows, before velocity */
    { "tone",    "%",  0, 100, 50,    MOD_LIN },        /* dark to bright: the tube's losses, the reed or lips */
    { "noise",   "%",  0, 100, 30,    MOD_LIN },        /* breath in the sound */
    { "vibrato", "%",  0, 100, 40,    MOD_LIN },        /* its depth; the rate is the instrument's */
    { "expr",    "%",  0, 100, 70,    MOD_LIN },        /* how much the player shapes notes by itself */
    { "glide",   "ms", 0, 400, 60,    MOD_LIN },        /* a slur's time (one voice) */
    { "scoop",   "%",  0, 100, 50,    MOD_LIN },        /* sax and trumpet: a leap scoops up into its note */
};
static const char *const model_names[NM] = { "sax", "trumpet", "whistle", "recorder", "panpipe" };

/* What makes each instrument: its mouth, its tube, its habits. */
struct model {
    unsigned mouth, stopped;                /* stopped: a closed far end (odd harmonics) */
    float dark, bright;                     /* the loss filter's coefficient at tone 0 and 100 (the reed's
                                             * one-zero c: 0.5 dark; the others' three taps: 0.25 dark) */
    float p_lo, p_hi;                       /* breath pressure at no breath and at all of it */
    float bias;                             /* the jet's asymmetry: even harmonics */
    float noise;                            /* breath noise at noise 100 */
    float attack, release;                  /* ms */
    float vib_hz, vib_cents;                /* the vibrato at vibrato 100 */
    float scoop;                            /* cents, a leap's scoop at scoop 100 (0: none) */
    float gain;
    float tune;                             /* samples taken off the loop (measured: blow_test) */
    float cents;                            /* and a pitch correction (measured)  */
    float chiff;                            /* breath noise at a loud note's start */
    float level;                            /* after the soft limit: -24 LUFS at the defaults (levels.py) */
};
static const struct model models[NM] = {
    /*            mouth   stop dark   bright p_lo  p_hi  bias  noise att  rel   vib  cents scoop gain  tune cents chiff level */
    [M_SAX]      = { X_REED, 0, 0.50f, 0.85f, 0.50f, 0.90f, 0, 0.10f, 25, 40, 5.2f, 18, 60, 0.5f, 0, 4.0f, 0.05f, 0.195f },
    [M_TRUMPET]  = { X_LIPS, 0, 0.20f, 0.05f, 0.35f, 1.00f, 0.30f, 0.04f, 18, 40, 5.6f, 12, 45, 0.5f, 0, 0, 0.10f, 0.153f },
    [M_WHISTLE]  = { X_JET,  0, 0.18f, 0.02f, 0.35f, 0.95f, 0.25f, 0.18f, 15, 40, 6.0f, 22, 0, 0.6f, 0, 0, 0.50f, 0.117f },
    [M_RECORDER] = { X_JET,  0, 0.25f, 0.08f, 0.30f, 0.85f, 0.15f, 0.12f, 30, 50, 5.0f, 10, 0, 0.6f, 0, 0, 0.80f, 0.129f },
    [M_PANPIPE]  = { X_JET,  1, 0.25f, 0.10f, 0.35f, 0.95f, 0.00f, 0.35f, 35, 80, 4.6f, 14, 0, 0.6f, 0, 0, 0.60f, 0.115f },
};

struct voice {
    unsigned note, gate, on, age;
    float hz;                               /* the pitch it sounds */
    float pitch, pitch_to, step;            /* semitones (MIDI), a glide's aim and its step a block */
    float scoop, scoop_step;                /* cents under the pitch, rising to 0 */
    float tuned;                            /* the Hz the lines were last tuned for */
    float pt, timbre, bend;                 /* MPE: the note's pressure (-1: none yet), timbre, bend */
    unsigned blk, dcount;                   /* blocks since the note began; till drift's next aim */
    float vph, drift, drift_to, dbr, dbr_to, chiff;   /* vibrato's phase; drift (cents, breath); a chiff */
    float b, b_to;                          /* the breath now and its aim, 0 .. 1 (the level follows it) */
    float out, out2;                        /* the output's low-pass, two poles: brighter with more breath */
    float d0, d1;                           /* the lines' delays, samples */
    float lp, z1, h1, h2, dcx, dcy;         /* the filters' states: loss, one-zero, top cut, DC block */
    float coef, dcr;                        /* the loss filter's coefficient; the DC block's pole */
    float ph, ph_c, ph_hz;                  /* the reed's filter's phase delay, for that coef and Hz */
    unsigned w, quiet, kick;                /* write index; blocks quiet since its release; a tongued start */
    uint32_t rng;
    float buf[LEN], buf2[LEN2];
};

struct state {
    const struct mod_host *host;
    float p[NP];
    unsigned model, nv, clock;
    unsigned st_note[NSTACK], st_vel[NSTACK], nst;     /* held notes (one voice) */
    float chan_press, breath_cc, chan_timbre, chan_bend;  /* the channel's: pressure adds, CC 2 takes over (-1: none) */
    struct voice v[NV];
};

static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float white(uint32_t *r)             /* -1 .. 1 */
{
    *r = *r * 1664525u + 1013904223u;
    return (float)(int32_t)*r * (1.0f / 2147483648.0f);
}
/* 1 / d. The chip has no divide: GCC's is a library call, three a sample per voice took 4.5 % of
 * a block (bench.py, 2026-11-25). Its 8-bit estimate and two Newton steps are float's precision. */
static inline float rcp(float d)
{
#if defined(__TMS320C6X__) && !defined(__TI_COMPILER_VERSION__)
    float r;
    __asm__("rcpsp .S1 %1,%0" : "=a"(r) : "a"(d));
    r = r * (2.0f - d * r);
    return r * (2.0f - d * r);
#else
    return 1.0f / d;
#endif
}
static inline float soft(float x)                  /* a soft clipper, -1 .. 1, slope 1 at 0 */
{
    x = clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) * rcp(27.0f + 9.0f * x * x);
}
/* 2^x and sin x without the library: its calls were most of a voice's cost, about nine a block
 * (powf, sinf, expf; atan2f, sinf, cosf retuning), each a long chain on this chip; 4.5 % of a
 * block a voice where the sample loop is under 1 % (bench.py, 2026-11-25) */
static float ex2(float x)                   /* within 2e-7: the pitch to a hundredth of a cent */
{
    float f, p;
    int i;
    union { float f; uint32_t u; } e;
    x = clampf(x, -100.0f, 100.0f);
    i = (int)(x + 100.5f) - 100;            /* nearest: f in -0.5 .. 0.5 */
    f = x - (float)i;
    p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f
        + f * (0.00133336f + f * 0.00015404f)))));
    e.u = (uint32_t)(i + 127) << 23;
    return p * e.f;
}
static float ex(float x) { return ex2(x * 1.44269504f); }
static float fsin(float x)                  /* x in 0 .. 2 pi; within 0.001: the vibrato's shape */
{
    float y;
    if (x > PI)
        x -= 2.0f * PI;
    y = x * (1.27323954f - 0.40528473f * fabsf(x));     /* the parabola, then its refinement */
    return y * (0.775f + 0.225f * fabsf(y));
}
static inline float lips(float x)                  /* lopsided: brass's edge, its even harmonics */
{
    return x > 0 ? soft(x) : 0.6f * soft(x * (1.0f / 0.6f));
}
/* A line's sample d (>= 1) samples ago, w the next to write; linear between samples */
static inline float tap(const float *b, unsigned mask, unsigned w, float d)
{
    unsigned k = (unsigned)d;
    float f = d - (float)k;
    float a = b[(w - k) & mask], c = b[(w - k - 1) & mask];
    return a + (c - a) * f;
}

/* The lines' lengths for the pitch hz: the loop's period less what its filters delay (their
 * phase delay at hz), so the note is in tune. Too long for the line: an octave up. */
static void tune(struct state *s, struct voice *v, float hz)
{
    const struct model *m = &models[s->model];
    float w, t, c = v->coef;
    hz *= ex2(m->cents * (1.0f / 1200.0f));
    for (;;) {
        w = 2.0f * PI * hz / MOD_RATE;
        if (m->mouth == X_REED) {           /* one-zero c + (1 - c) z^-1 */
            /* the filter's phase delay changes slowly with the pitch: worked out again only past a
             * twentieth of a cent's move (vibrato and drift retune every block) */
            if (c != v->ph_c || fabsf(hz - v->ph_hz) > 3e-5f * hz)
                v->ph = atan2f((1.0f - c) * sinf(w), c + (1.0f - c) * cosf(w)) / w, v->ph_c = c, v->ph_hz = hz;
            t = MOD_RATE / hz - v->ph - m->tune;
            v->d0 = 0.8f * t, v->d1 = 0.2f * t;
        } else {                            /* the loss filter delays every harmonic two samples (below),
                                             * so the tube's modes stay harmonic: a one-pole's
                                             * differing delays let the 3rd harmonic pull the pitch 6
                                             * cents as it grew (the pan pipe below 380 Hz) */
            float lead;
            t = (m->stopped ? 0.5f : 1.0f) * MOD_RATE / hz;
            /* a fixed, gentle DC block (its lead not put back: driven hard, as here, the
             * period follows the wave's edges, which it doesn't delay; a block following the
             * note, with its lead put back, left notes 20-80 cents out as the drive changed) */
            v->dcr = 0.999f;
            lead = 0;
            v->d0 = t - 2.0f + lead - m->tune, v->d1 = 0;
            (void)c;
        }
        if (v->d0 < LEN - 4 && v->d1 < LEN2 - 4)
            break;
        hz *= 2.0f;
    }
    if (v->d0 < 2.0f)
        v->d0 = 2.0f;
    v->hz = hz * ex2(-m->cents * (1.0f / 1200.0f));
}

/* The tube's losses: the tone knob, moved by the note's breath (blown harder, the reed or lips
 * beat harder: brighter; the reed alone went darker with more pressure) */
static void set_coef(struct state *s, struct voice *v)
{
    const struct model *m = &models[s->model];
    float t = clampf(s->p[P_TONE] / 100.0f + 0.8f * (v->b_to - 0.5f), 0.0f, 1.0f);
    v->coef = m->dark + (m->bright - m->dark) * t;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    unsigned k;
    if (i >= NP)
        return;
    s->p[i] = x;
    if (i == P_MODEL) {
        k = (unsigned)mod_round(x);
        s->model = k < NM ? k : NM - 1;
    }
    if (i == P_MODEL || i == P_TONE)
        for (k = 0; k < NV; k++)
            if (s->v[k].on)
                set_coef(s, &s->v[k]), tune(s, &s->v[k], s->v[k].hz);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    s->nv = NV;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->model = 0;
    s->chan_press = s->breath_cc = -1;
    for (i = 0; i < NV; i++)
        s->v[i].rng = mod_seed(host) * 2654435761u + i * 40503u + 1;
    return 1;
}

static float note_hz(unsigned n) { return 440.0f * ex2(((int)n - 69) / 12.0f); }

/* The breath it aims at, 0 .. 1: the player's, times the velocity (the level follows velocity
 * as every engine's does, docs/LEVELS.md) */
static float breath_of(const struct state *s, unsigned vel)
{
    return s->p[P_BREATH] / 100.0f * vel / 127.0f;
}

/* One voice (voices 1): the held notes, latest last, with their velocities */
static void stack_drop(struct state *s, unsigned note)
{
    unsigned i, j;
    for (i = j = 0; i < s->nst; i++)
        if (s->st_note[i] != note)
            s->st_note[j] = s->st_note[i], s->st_vel[j] = s->st_vel[i], j++;
    s->nst = j;
}
static void stack_push(struct state *s, unsigned note, unsigned vel)
{
    stack_drop(s, note);
    if (s->nst == NSTACK)                   /* full: the oldest goes */
        stack_drop(s, s->st_note[0]);
    s->st_note[s->nst] = note, s->st_vel[s->nst] = vel, s->nst++;
}

/* A slur: the sounding voice moves to note without a new tongue, gliding; a leap up on the sax
 * or trumpet scoops into it from below */
static void slur(struct state *s, struct voice *v, unsigned note, unsigned vel)
{
    const struct model *m = &models[s->model];
    float blocks = s->p[P_GLIDE] * 0.001f * MOD_RATE / MOD_BLOCK;
    if (m->scoop > 0 && (int)note > (int)v->note + 4 && s->p[P_SCOOP] > 0) {
        v->scoop = -m->scoop * s->p[P_SCOOP] / 100.0f;
        v->scoop_step = -v->scoop / (0.06f * MOD_RATE / MOD_BLOCK);     /* gone in 60 ms */
    }
    v->note = note, v->age = ++s->clock, v->blk = 0;
    v->b_to = breath_of(s, vel);
    v->pitch_to = (float)note;
    v->step = blocks >= 1.0f ? (v->pitch_to - v->pitch) / blocks : 0;
    if (blocks < 1.0f)
        v->pitch = v->pitch_to;
    set_coef(s, v);
}

static void note_off(void *mem, unsigned note);
static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    struct voice *v = &s->v[0];
    unsigned i;
    if (!vel) {                             /* (a note-on at velocity 0 is a note-off) */
        note_off(mem, note);
        return;
    }
    stack_push(s, note, vel);
    if (s->nv == 1) {                       /* one player: overlapping, it slurs */
        if (v->on && v->gate) {
            slur(s, v, note, vel);
            return;
        }
    } else {
        for (i = 0; i < NV; i++)            /* the same note again, a free voice, or the oldest */
            if (s->v[i].note == note && s->v[i].on) {
                v = &s->v[i];
                break;
            }
        if (i == NV)
            for (i = 0; i < s->nv; i++) {
                if (!s->v[i].on) {
                    v = &s->v[i];
                    break;
                }
                if (s->v[i].age < v->age)
                    v = &s->v[i];
            }
    }
    if (!v->on) {                           /* a fresh tube: quiet lines */
        memset(v->buf, 0, sizeof v->buf), memset(v->buf2, 0, sizeof v->buf2);
        v->lp = v->z1 = v->h1 = v->h2 = v->dcx = v->dcy = v->out = v->out2 = 0, v->b = 0;
    } else
        v->b *= 0.1f;                       /* still sounding: the tongue stops it for a moment */
    v->kick = 1;                            /* the tongue lets go (render) */
    v->note = note, v->gate = 1, v->on = 1, v->quiet = 0, v->age = ++s->clock;
    v->pitch = v->pitch_to = (float)note, v->step = 0, v->scoop = 0;
    v->pt = -1, v->timbre = v->bend = 0, v->blk = 0;
    v->chiff = models[s->model].chiff * s->p[P_EXPR] / 100.0f * (vel / 127.0f) * (vel / 127.0f);
    v->b_to = breath_of(s, vel);
    set_coef(s, v);
    tune(s, v, note_hz(note));
    v->tuned = note_hz(note);
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned i;
    stack_drop(s, note);
    if (s->nv == 1 && s->v[0].gate && s->v[0].note == note) {
        struct voice *v = &s->v[0];
        if (s->nst)                         /* back to the latest still held */
            slur(s, v, s->st_note[s->nst - 1], s->st_vel[s->nst - 1]);
        else
            v->gate = 0, v->b_to = 0;
        return;
    }
    for (i = 0; i < NV; i++)
        if (s->v[i].note == note && s->v[i].gate)
            s->v[i].gate = 0, s->v[i].b_to = 0;
}

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    const struct model *m = &models[s->model];
    float noise = m->noise * s->p[P_NOISE] / 100.0f;
    unsigned k, i;
    memset(left, 0, n * sizeof *left);
    for (k = 0; k < NV; k++) {
        struct voice *v = &s->v[k];
        float rate, kout, peak = 0, aim, tb, chd;
        if (!v->on)
            continue;
        if (v->step != 0) {                 /* a slur's glide, straight in semitones */
            v->pitch += v->step;
            if ((v->step > 0) == (v->pitch >= v->pitch_to))
                v->pitch = v->pitch_to, v->step = 0;
        }
        if (v->scoop < 0 && (v->scoop += v->scoop_step) > 0)
            v->scoop = 0;
        /* the player: a vibrato after 350 ms, in over 600; a swell over 1.5 s; a slow drift in
         * pitch and breath. All times expr (0: a still player) */
        {
            float e = s->p[P_EXPR] / 100.0f, age = (float)v->blk * MOD_BLOCK / MOD_RATE, vib, hz;
            float vd = m->vib_cents * s->p[P_VIBRATO] / 50.0f * e * clampf((age - 0.35f) / 0.6f, 0.0f, 1.0f);
            v->blk++;
            if ((v->vph += 2.0f * PI * m->vib_hz * MOD_BLOCK / MOD_RATE) > 2.0f * PI)
                v->vph -= 2.0f * PI;
            vib = vd * fsin(v->vph);
            if (!v->dcount--) {
                v->dcount = (unsigned)(0.3f * MOD_RATE / MOD_BLOCK);
                v->drift_to = 3.0f * e * white(&v->rng), v->dbr_to = 0.03f * e * white(&v->rng);
            }
            v->drift += (v->drift_to - v->drift) * 0.02f, v->dbr += (v->dbr_to - v->dbr) * 0.02f;
            hz = 440.0f * ex2((v->pitch + v->bend + s->chan_bend
                                      + (v->scoop + vib + v->drift) * 0.01f - 69.0f) / 12.0f);
            if (hz != v->tuned)
                tune(s, v, hz), v->tuned = hz;
            /* the breath: the velocity's, or MPE pressure once it comes, or CC 2 once it comes;
             * channel pressure (a keyboard's aftertouch) adds to it */
            aim = v->b_to;
            if (v->gate && v->pt >= 0)
                aim = v->pt * s->p[P_BREATH] / 100.0f;
            else if (v->gate && s->breath_cc >= 0)
                aim = s->breath_cc * s->p[P_BREATH] / 100.0f;
            if (s->chan_press > 0)
                aim *= 1.0f + 0.5f * s->chan_press;
            aim *= (1.0f + 0.26f * e * clampf(age / 1.5f, 0.0f, 1.0f)) * (1.0f + v->dbr);
            tb = clampf(v->timbre + s->chan_timbre, 0.0f, 1.0f);
        }
        rate = 1.0f - ex(-1000.0f / ((v->gate ? m->attack : m->release) * 0.25f * MOD_RATE));
        kout = 1.0f - ex(-2.0f * PI * 800.0f * (1.0f + 10.0f * v->b) * (1.0f + 2.0f * tb) / MOD_RATE);  /* 0.8 to 8.8 kHz; timbre up to 3x */
        chd = 0.99930580f;                  /* exp(-1 / 30 ms of samples): a chiff gone in 30 ms */
        if (v->kick) {                      /* the tongue: a cycle of the note put in the tube starts it
                                             * speaking at once (a reed left to the breath took 80 ms), and on
                                             * its note: a click let a slow mode near 40 Hz win some notes */
            float a = 0.5f * (m->p_lo + (m->p_hi - m->p_lo) * v->b_to), per = v->d0 + (m->mouth == X_REED ? v->d1 : 2.0f);
            unsigned np = (unsigned)per;
            float c2 = 2.0f * cosf(2.0f * PI / per), s0 = 0, s1 = -sinf(2.0f * PI / per), s2;
            for (i = 0; i < np && i < LEN - 1; i++) {   /* sin(2 pi i / per) by its recurrence: a
                                                         * sinf a sample made a note's first block 23 % */
                s2 = c2 * s0 - s1, s1 = s0;
                v->buf[(v->w - 1 - i) & (LEN - 1)] += a * s0;
                s0 = s2;
            }
            v->kick = 0;
        }
        {
        /* The sample loop on locals: left[] and the lines are floats as the voice's fields are, so
         * through v each store made the compiler fetch every field again (4.5 % of a block a
         * voice, now about 3.6; bench.py 2026-11-25). Reading each stretch of the line ahead,
         * so no load waits on a store, measured worse (5.0): GCC overlaps neither way here. */
        float *restrict buf = v->buf, *restrict buf2 = v->buf2;
        float b = v->b, z1 = v->z1, lp = v->lp, h1 = v->h1, h2 = v->h2, dcx = v->dcx, dcy = v->dcy;
        float o1 = v->out, o2 = v->out2, chiff = v->chiff, pk = 0;
        const float coef = v->coef, d0 = v->d0, d1 = v->d1, dcr = v->dcr, p_lo = m->p_lo, dp = m->p_hi - m->p_lo;
        const float og = m->gain * (1.0f / 0.55f), lv = m->level, cg = 0.6f * m->gain * m->level, jn = 0.3f * noise;
        const float sgn = m->stopped ? -0.985f : 0.985f, bias = m->bias;
        const unsigned mouth = m->mouth;
        unsigned w = v->w;
        uint32_t rng = v->rng;
        for (i = 0; i < n; i++) {
            float y, o, press;
            b += (aim - b) * rate;
            press = p_lo + dp * b;          /* the mouth's pressure: the timbre */
            if (mouth == X_REED) {
                float p = press * (1.0f + noise * white(&rng)), y1 = tap(buf2, LEN2 - 1, w, d1), temp, pd, r;
                y = tap(buf, LEN - 1, w, d0);
                temp = -0.95f * (coef * y + (1.0f - coef) * z1);
                z1 = y;
                o = temp - y1;
                pd = p - o;
                r = clampf(0.7f + 0.3f * pd, -1.0f, 1.0f);
                buf2[w & (LEN2 - 1)] = temp;
                buf[w & (LEN - 1)] = p - pd * r - temp;
            } else {                        /* jet or lips: the tube's return through a clipper */
                float r, x, q, g, bb;
                y = tap(buf, LEN - 1, w, d0);
                /* the loss: a symmetric three taps (c, 1 - 2c, c), a delay of one sample at every
                 * frequency, darker as c nears 1/4 */
                r = coef * (y + z1) + (1.0f - 2.0f * coef) * lp;
                z1 = lp, lp = y;
                /* and (1/4, 1/2, 1/4), nothing at the top: else the clipper's gain kept a whine
                 * near 20 kHz going in place of the note (the trumpet bright) */
                q = 0.25f * (r + h2) + 0.5f * h1;
                h2 = h1, h1 = r, r = q * sgn;
                o = r - dcx + dcr * dcy;
                dcx = r, dcy = o;
                g = 0.4f + 1.6f * press, bb = bias * press;
                if (mouth == X_LIPS)        /* lips: driven harder, closing sooner than they open */
                    x = lips(1.6f * g * o + bb) - lips(bb);
                else
                    x = soft(g * o + bb) - soft(bb);
                buf[w & (LEN - 1)] = x + jn * press * white(&rng);
            }
            w++;
            /* out: brighter and louder with the breath; a soft limit so nothing passes full scale */
            o1 += kout * (o - o1);
            o2 += kout * (o1 - o2);
            o = lv * soft(og * o2 * b);
            if (chiff > 1e-4f) {            /* a loud start's breath noise, "tu": past the output's
                                             * low-pass, which is still dark as the breath comes */
                o += chiff * cg * white(&rng);
                chiff *= chd;
            }
            left[i] += o;
            if (fabsf(o) > pk)              /* (fmaxf is a library call here: 1 % of a block a voice) */
                pk = fabsf(o);
        }
        v->b = b, v->z1 = z1, v->lp = lp, v->h1 = h1, v->h2 = h2, v->dcx = dcx, v->dcy = dcy;
        v->out = o1, v->out2 = o2, v->chiff = chiff, v->w = w, v->rng = rng;
        peak = pk;
        }
        if (!v->gate && v->b < 1e-3f && peak < 1e-4f && ++v->quiet > 2)
            v->on = 0;
    }
    memcpy(right, left, n * sizeof *left);
}

/* MPE and the channel's expression (msdk/module.h): a note's pressure takes over its breath, its
 * timbre brightens, its bend moves it; for all notes (note -1) pressure adds to the breath (a
 * keyboard's aftertouch sends 0 when not pressed: taking over would silence every note) */
static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = mem;
    unsigned i;
    if (note < 0) {
        if (kind == MOD_X_PRESSURE)
            s->chan_press = value;
        else if (kind == MOD_X_TIMBRE)
            s->chan_timbre = value;
        else if (kind == MOD_X_BEND)
            s->chan_bend = value;
        return;
    }
    for (i = 0; i < NV; i++) {
        struct voice *v = &s->v[i];
        if (!v->on || v->note != (unsigned)note)
            continue;
        if (kind == MOD_X_PRESSURE)
            v->pt = clampf(value, 0.0f, 1.0f);
        else if (kind == MOD_X_TIMBRE)
            v->timbre = value;
        else if (kind == MOD_X_BEND)
            v->bend = value;
    }
}

/* CC 2, breath: once it comes, it is every note's breath (a wind controller's) */
static void cc(void *mem, unsigned n, unsigned value)
{
    struct state *s = mem;
    if (n == 2)
        s->breath_cc = value / 127.0f;
}

static void voices(void *mem, unsigned n)
{
    struct state *s = mem;
    s->nv = n < 1 ? 1 : n > NV ? NV : n;
}

static const char *label(unsigned i, float x)
{
    int k = mod_round(x);
    if (i == P_MODEL && k >= 0 && k < NM)
        return model_names[k];
    return 0;
}

static const uint8_t page_map[2 * 4] = {
    P_MODEL, P_BREATH, P_TONE, P_NOISE,
    P_VIBRATO, P_EXPR, P_GLIDE, P_SCOOP,
};
static const char *const page_names[2] = { "play", "feel" };

const struct mod_desc module_desc = {
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_ENGINE, .name = "blow", .author = "ELZ_1 platform",
    .licence = "MIT", .state_size = sizeof(struct state), .nparams = NP, .params = params,
    .create = create, .set_param = set_param, .note_on = note_on, .note_off = note_off, .render = render,
    .cc = cc, .label = label, .expr = expr,
    .info = "Blown pipes: sax, trumpet, penny whistle, recorder, pan pipes; a player that shapes each note.",
    .voices = voices, .npages = 2, .page_map = page_map, .page_names = page_names, .status = 1 + P_MODEL,
};
