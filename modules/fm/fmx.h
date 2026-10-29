/* The matrix FM engine of fm (FMX_OPS 4) and fm2 (FMX_OPS 2), after the Liven XFM's: every
 * operator modulates every operator, itself included, by its own amount, either way (-100 to
 * 100 %), and goes to the output by its own amount; each operator has its own envelope
 * (attack, decay, sustain, release), so a modulator's depth moves as it does. The amounts are
 * Shuttle's grid (module.h, abi 13): a row an operator's input, a row the output, a column
 * each operator.
 *
 * Each sample the operators are worked out from the last down to the first, each from the
 * others' newest outputs: those after it this sample, those before it the last sample. So a
 * stack 4>3>2>1 is exact, as in the old algorithms, and modulating upwards costs one sample.
 * An operator on itself is feedback: the average of its last two outputs (as the DX7, so it
 * doesn't hunt), at most a quarter turn. Elsewhere depth grows with the square of the amount,
 * up to 13 radians, as a DX's levels do. Velocity scales the output, and the depths by
 * `velocity` %. `depth` scales every amount at once and `time` every envelope's times (both
 * among the first 32 parameters, so an LFO or a performance control can move them), `fine`
 * multiplies an operator's ratio (0.5-1.5: any ratio between the table's steps). No libm: its own exp2 and sine table.
 *
 * Only the operators in use run: those heard (an output amount) and those reaching one that is
 * (an amount into it), worked out each block. Their count picks a loop compiled for it, so an
 * fm patch with two in use costs what fm2 does (on the unit, 2026-11-05, four notes: four in
 * use 18.6-19.1 % of a block, three 14.7, two 10.8-10.9, one 6.2; fm2 9.3-10.5, as runs vary).
 *
 * Include from the module's one source file after defining FMX_OPS, FMX_NAME (a string),
 * FMX_INFO and FMX_TRIM (the output gain: its first sound at the old engines' level, docs/LEVELS.md);
 * C or C++ (fm2 is the C++ one).
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "module.h"

#define NOPS            FMX_OPS
#define NV              6
#define SINE_BITS       10
#define SINE_N          (1 << SINE_BITS)

/* The parameters. LFOs and controls reach the first 32: the amounts, ratios and levels first. */
#define P_M(i, j)       ((i) * NOPS + (j))  /* into operator i from operator j */
#define P_OUT(j)        (NOPS * NOPS + (j))
#define P_DEPTH         (NOPS * NOPS + NOPS)        /* every amount at once: the brightness */
#define P_TIME          (P_DEPTH + 1)               /* every envelope's times at once */
#define P_RATIO(j)      (P_DEPTH + 2 + (j))
#define P_FINE(j)       (P_DEPTH + 2 + NOPS + (j))  /* the ratio times this: between the steps */
#define P_VOLUME        (P_DEPTH + 2 + 2 * NOPS)
#define P_SPREAD        (P_VOLUME + 1)
#define P_VELOCITY      (P_VOLUME + 2)
#define P_DETUNE(j)     (P_VOLUME + 3 + (j))
#define P_ENV(j, k)     (P_VOLUME + 3 + NOPS + 4 * (j) + (k))   /* k: attack, decay, sustain, release */
#define P_GLIDE         (P_VOLUME + 3 + 5 * NOPS)   /* a voice slides from its last note */
/* the pick pages' choosers (encoder 1 of matrix, ops, env): the host's, ignored here */
#define NCELLS          ((NOPS + 1) * NOPS)         /* the matrix: into each operator, then out */
#define P_CELL          (P_GLIDE + 1)
#define P_OPSEL         (P_GLIDE + 2)
#define P_ENVSEL        (P_GLIDE + 3)               /* NOPS: all of them */
#define NP              (P_ENVSEL + 1)

static const float ratios[] = { 0.5f, 1, 1.414f, 2, 2.5f, 3, 3.5f, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
static const char *const ratio_names[] = { "0.5", "1", "1.41", "2", "2.5", "3", "3.5", "4", "5", "6", "7", "8",
                                           "9", "10", "11", "12", "13", "14", "15", "16" };
#define NRATIOS         20

/* the sound at first: fm a pair of stacks, 2>1 and 4>3 (an electric piano's bell); fm2 a
 * modulator an octave up. "2>1": operator 2 into 1; "fb 1": 1 into itself */
#define AMT(name, def)  { name, "%", -100, 100, def, MOD_LIN, 0 }
#define RATIO(n, def)   { "ratio " n, "", 0, NRATIOS - 1, def, MOD_INT, 0 }
#define FINE(n)         { "fine " n, "x", 0.5f, 1.5f, 1, MOD_LIN, 0 }
#define OVERALL         { "depth", "%", 0, 200, 100, MOD_LIN, 0 }, { "time", "%", 25, 400, 100, MOD_EXP, 0 }
#define DETUNE(n)       { "detune " n, "ct", -50, 50, 0, MOD_LIN, 0 }
#define ENV(n, a, d, su, r) { "atk " n, "ms", 1, 5000, a, MOD_EXP, 0 }, { "dec " n, "ms", 10, 10000, d, MOD_EXP, 0 }, \
                        { "sus " n, "%", 0, 100, su, MOD_LIN, 0 }, { "rel " n, "ms", 5, 5000, r, MOD_EXP, 0 }
#define LEVELS          { "volume", "%", 0, 100, 60, MOD_LIN, 0 }, { "spread", "%", 0, 100, 50, MOD_LIN, 0 }, \
                        { "velocity", "%", 0, 100, 50, MOD_LIN, 0 }   /* spread: the notes across the field;
                                                                         * velocity: how much depths follow it */
/* glide: each voice slides from its last note (a time constant of 5 ms to 1.3 s); at one voice
 * (MIX voices 1) a key over a held one is legato, and letting it go goes back to the one held */
#define GLIDE           { "glide", "%", 0, 100, 0, MOD_LIN, 0 }
#define PICKS           { "cell", "", 0, NCELLS - 1, 1, MOD_INT, MOD_P_NO_STATE }, \
                        { "op", "", 0, NOPS - 1, 0, MOD_INT, MOD_P_NO_STATE }, \
                        { "env op", "", 0, NOPS, 0, MOD_INT, MOD_P_NO_STATE }
static const struct mod_param params[NP] = {
#if FMX_OPS == 4
    AMT("fb 1", 0), AMT("2>1", 50), AMT("3>1", 0), AMT("4>1", 0),
    AMT("1>2", 0), AMT("fb 2", 0), AMT("3>2", 0), AMT("4>2", 0),
    AMT("1>3", 0), AMT("2>3", 0), AMT("fb 3", 0), AMT("4>3", 30),
    AMT("1>4", 0), AMT("2>4", 0), AMT("3>4", 0), AMT("fb 4", 0),
    AMT("out 1", 100), AMT("out 2", 0), AMT("out 3", 60), AMT("out 4", 0),
    OVERALL,
    RATIO("1", 1), RATIO("2", 1), RATIO("3", 1), RATIO("4", 17),        /* 1, 1, 1, 14 */
    FINE("1"), FINE("2"), FINE("3"), FINE("4"),
    LEVELS,
    DETUNE("1"), DETUNE("2"), DETUNE("3"), DETUNE("4"),
    ENV("1", 2, 1500, 30, 300), ENV("2", 2, 600, 20, 300), ENV("3", 2, 1500, 30, 300), ENV("4", 2, 600, 20, 300),
    GLIDE, PICKS,
#else
    AMT("fb 1", 0), AMT("2>1", 45),
    AMT("1>2", 0), AMT("fb 2", 0),
    AMT("out 1", 100), AMT("out 2", 0),
    OVERALL,
    RATIO("1", 1), RATIO("2", 3),                                        /* 1, 2 */
    FINE("1"), FINE("2"),
    LEVELS,
    DETUNE("1"), DETUNE("2"),
    ENV("1", 2, 800, 0, 200), ENV("2", 2, 500, 0, 200),
    GLIDE, PICKS,
#endif
};

/* spread: where each new note goes, by turns (left, right, nearer the middle, ...), as polysaw */
static const float pan_seq[8] = { -1.0f, 1.0f, -0.5f, 0.5f, -0.75f, 0.75f, -0.25f, 0.25f };

enum { E_IDLE, E_ATTACK, E_DECAY, E_RELEASE };

struct voice {
    unsigned note, age, stage;              /* stage: the key's (E_RELEASE once let go) */
    uint32_t ph[NOPS], inc[NOPS];
    float env[NOPS], o[NOPS], o2[NOPS];     /* each operator's envelope, last two outputs */
    unsigned estage[NOPS];
    float vel, pan;
    float bend, press, timbre, rel;         /* the note's own expression (MPE, poly aftertouch) */
    float hz, ghz;                          /* the note's pitch, and where the glide has it */
};

struct state {
    const struct mod_host *host;            /* (param_out: the operator chosen, told) */
    float p[NP];
    float sine[SINE_N + 1];
    struct voice v[NV];
    unsigned nv;                            /* new notes on v[0 .. nv) (the host's limit) */
    unsigned clock;
    uint8_t held[16];                       /* nv 1: the keys held, the last played last */
    unsigned nheld;
    float bend, press, timbre;              /* the channel's: pitch bend (a ratio), pressure, timbre */
};

/* 2^x, about 1e-5 relative (no libm) */
static float exp2_(float x)
{
    int i = (int)(x < 0 ? x - 1 : x);
    float f = x - (float)i, r = 1 + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    for (; i > 0; i--)
        r *= 2;
    for (; i < 0; i++)
        r *= 0.5f;
    return r;
}

/* a one-pole coefficient: about 99.9 % of the way in ms */
static float coef(float ms)
{
    float k = 6.9f * 1000.0f / (ms * MOD_RATE);     /* 1 - e^-k */
    if (k < 0.05f)
        return k * (1.0f - 0.5f * k * (1.0f - k / 3.0f));
    return k > 5 ? 1 : 1 - exp2_(-1.442695f * k);
}

static float sine(const struct state *s, uint32_t ph)
{
    unsigned i = ph >> (32 - SINE_BITS);
    float f = (float)(ph << SINE_BITS >> 8) * (1.0f / 16777216.0f);
    return s->sine[i] + f * (s->sine[i + 1] - s->sine[i]);
}

/* a phase offset in turns as a phase word: the whole turns dropped */
static uint32_t turns(float t)
{
    t -= (float)(int32_t)t;
    return (uint32_t)(int32_t)(t * 2147483520.0f) << 1;
}

/* The envelopes move every ENV_STEP samples (n, a block, a multiple of it): a one-pole's
 * coefficient k a sample as one for ENV_STEP samples, 1 - (1 - k)^8 */
#define ENV_STEP        8
static float step_k(float k)
{
    float r = 1.0f - k;
    r *= r, r *= r, r *= r;
    return 1.0f - r;
}

static int ip(const struct state *s, unsigned i) { return (int)(s->p[i] + 0.5f); }

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = (struct state *)mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    /* One operator chosen for ops and env (wavedrum's way, the user 2026-11-19): encoder 1 on
     * either picks it for both; env's "all" leaves ops on its operator (ops has no "all") */
    if ((i == P_OPSEL || (i == P_ENVSEL && x < NOPS - 0.5f)) && s->host) {
        unsigned o = i == P_OPSEL ? P_ENVSEL : P_OPSEL;
        if (s->p[o] != x) {
            s->p[o] = x;
            if (s->host->param_out)
                s->host->param_out(s->host->host_ctx, o, x);
        }
    }
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = (struct state *)mem;
    double c = 0.99998117528260111, sn = 0.0061358846491544753, x = 1, y = 0, t;
    unsigned i;
    s->host = host;
    s->bend = 1.0f;
    s->nv = NV;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    for (i = 0; i <= SINE_N; i++) {         /* a rotation, 1024 steps a turn */
        s->sine[i] = (float)y;
        t = x * c - y * sn, y = x * sn + y * c, x = t;
    }
    return 1;
}

/* a voice's operator steps for a pitch */
static void set_incs(struct state *s, struct voice *w, float hz)
{
    unsigned k;
    for (k = 0; k < NOPS; k++) {
        int r = ip(s, P_RATIO(k));
        r = r < 0 ? 0 : r >= NRATIOS ? NRATIOS - 1 : r;
        w->inc[k] = (uint32_t)(hz * ratios[r] * s->p[P_FINE(k)] * exp2_(s->p[P_DETUNE(k)] / 1200.0f)
                               / MOD_RATE * 4294967296.0f);
    }
    w->hz = hz;
}

/* the held keys (one voice) without key */
static void unhold(struct state *s, unsigned key)
{
    unsigned i, j = 0;
    for (i = 0; i < s->nheld; i++)
        if (s->held[i] != key)
            s->held[j++] = s->held[i];
    s->nheld = j;
}

static int key_down(const struct voice *w) { return w->stage != E_IDLE && w->stage != E_RELEASE; }

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = (struct state *)mem;
    struct voice *w = &s->v[0];
    float hz;
    unsigned i, k;
    if (!vel)
        return;
    if (s->nv == 1) {                       /* one voice: a key over a held one is legato */
        int legato = key_down(w) && s->nheld > 0;
        unhold(s, note);
        if (s->nheld == 16)
            unhold(s, s->held[0]);
        s->held[s->nheld++] = (uint8_t)note;
        if (legato) {                       /* it glides there: the envelopes go on */
            set_incs(s, w, 440.0f * exp2_(((float)note - 69.0f) / 12.0f));
            w->note = note;
            return;
        }
    } else
        s->nheld = 0;
    for (i = 0; i < NV; i++) {              /* the same note again, a free voice, or the oldest */
        if (s->v[i].stage != E_IDLE && s->v[i].note == note) { w = &s->v[i]; break; }
        if (i >= s->nv) continue;           /* past the host's limit: only the same note */
        if (s->v[i].stage == E_IDLE) { w = &s->v[i]; continue; }
        if (w->stage != E_IDLE && s->v[i].age < w->age) w = &s->v[i];
    }
    hz = 440.0f * exp2_(((float)note - 69.0f) / 12.0f);
    if (w->stage == E_IDLE || s->p[P_GLIDE] <= 0.0f)
        w->ghz = hz;                        /* from silence: no slide from the last note */
    set_incs(s, w, hz);
    for (k = 0; k < NOPS; k++) {
        if (w->stage == E_IDLE)
            w->ph[k] = 0, w->env[k] = 0, w->o[k] = w->o2[k] = 0;
        w->estage[k] = E_ATTACK;
    }
    w->note = note, w->age = ++s->clock, w->vel = (float)vel / 127.0f;
    w->pan = pan_seq[s->clock & 7];
    w->stage = E_ATTACK;
    w->bend = 1, w->press = w->timbre = 0, w->rel = 1;
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = (struct state *)mem;
    unsigned i, k;
    if (s->nv == 1 && s->nheld) {
        struct voice *w = &s->v[0];
        unhold(s, note);
        if (key_down(w) && w->note == note && s->nheld) {   /* back to the key still held */
            w->note = s->held[s->nheld - 1];
            set_incs(s, w, 440.0f * exp2_(((float)w->note - 69.0f) / 12.0f));
            return;
        }
    }
    for (i = 0; i < NV; i++)
        if (s->v[i].stage != E_IDLE && s->v[i].stage != E_RELEASE && s->v[i].note == note) {
            s->v[i].stage = E_RELEASE;
            for (k = 0; k < NOPS; k++)
                s->v[i].estage[k] = E_RELEASE;
        }
}

/* The operators in use: heard (an output amount), or reaching one in use (an amount into it,
 * with depth above 0); their numbers in use[], how many returned. */
static unsigned in_use(const struct state *s, unsigned *inuse, unsigned *use)
{
    unsigned i, k, j, m = 0;
    for (k = 0; k < NOPS; k++)
        inuse[k] = s->p[P_OUT(k)] != 0;
    for (i = 1; i < NOPS; i++)
        for (k = 0; k < NOPS; k++)
            for (j = 0; j < NOPS && inuse[k]; j++)
                if (!inuse[j] && j != k && s->p[P_M(k, j)] != 0 && s->p[P_DEPTH] != 0)
                    inuse[j] = 1;
    for (k = 0; k < NOPS; k++)
        if (inuse[k])
            use[m++] = k;
    return m;
}

/* abi 15: the share of the measured cost (all operators in use) these settings need, in
 * thousandths, by how many are in use: on the unit, four notes (tools/scenarios/archive/fm_ops.py). */
static unsigned cost(const void *mem)
{
#if NOPS == 4
    static const unsigned share[NOPS + 1] = { 325, 325, 571, 770, 1000 };   /* 2026-11-05 */
#else
    static const unsigned share[NOPS + 1] = { 563, 563, 1000 };
#endif
    unsigned inuse[NOPS], use[NOPS];
    return share[in_use((const struct state *)mem, inuse, use)];
}

/* A voice's block, the m operators in use side by side (c is the cth in use, use[c] its number).
 * Each sample from the last down to the first, as the header says. Only these envelopes move:
 * one brought in mid-note (an amount turned up) starts from where its envelope stood. Inlined with m a constant, so the loops unroll and
 * an fm patch with two operators heard costs about what fm2 does. */
/* One voice's block, set up: its operators in use side by side (c, in use's order), each with
 * its phase, step, last two outputs, envelope (the sample's: cenv; the block step's: env, by k). */
struct job {
    struct voice *w;
    float cw[NOPS * NOPS], cf[NOPS], cvo[NOPS], co[NOPS], co2[NOPS], cenv[NOPS], env[NOPS], gl, gr;
    uint32_t cph[NOPS], cinc[NOPS], ph[NOPS], inc[NOPS];
    float o[NOPS], o2[NOPS];
};

/* The envelopes in use of one voice, ENV_STEP samples on (straight between): each one's step */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline void env_step(struct job *j, unsigned m, const unsigned *use, const float *ka,
                            const float *kd, const float *kr, const float *sus, float *de)
{
    unsigned c, k;
    struct voice *w = j->w;
    for (c = 0; c < m; c++) {
        unsigned st = w->estage[k = m == NOPS ? c : use[c]];
        float target = st == E_ATTACK ? 1.2f : st == E_DECAY ? sus[k] : 0;
        float rate = st == E_ATTACK ? ka[k] : st == E_DECAY ? kd[k] : kr[k] * w->rel;
        float e = j->env[k] + step_k(rate) * (target - j->env[k]);
        if (st == E_ATTACK && e >= 1)
            e = 1, w->estage[k] = E_DECAY;
        de[c] = (e - j->env[k]) * (1.0f / ENV_STEP);
        j->env[k] = e;
    }
}

/* One voice's operators for one sample, the last first (a modulator before what it modulates):
 * its output. The same sums in the same order whether a voice runs alone or beside another. */
#define OPS_SAMPLE(J, LO, LO2, LE, LP, DE, X) do {                          \
        for (c = m; c-- > 0;) {                                             \
            float in_ = (J)->cf[c] * (LO[c] + LO2[c]), y_;                  \
            for (d = 0; d < m; d++)                                         \
                in_ += (J)->cw[c * NOPS + d] * LO[d];                       \
            LE[c] += DE[c];                                                 \
            y_ = sine(s, LP[c] + turns(in_)) * LE[c];                       \
            LO2[c] = LO[c], LO[c] = y_;                                     \
            LP[c] += (J)->cinc[c];                                          \
            X += (J)->cvo[c] * y_;                                          \
        }                                                                   \
    } while (0)

/* A voice's block (n a multiple of ENV_STEP) into left/right. Inlined with m a constant, so
 * the loops unroll and an fm patch with two operators heard costs about what fm2 does. */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline void run_voice(struct state *s, struct job *a, unsigned m, const unsigned *use, unsigned n,
                             const float *ka, const float *kd, const float *kr, const float *sus,
                             float *left, float *right)
{
    unsigned i, t, c, d;
    float lo[NOPS], lo2[NOPS], le[NOPS];    /* local: the outputs can't alias them, so they stay */
    uint32_t lp[NOPS];                      /* in registers (through the pointers: 3-7 % dearer) */
    for (c = 0; c < m; c++)
        lo[c] = a->co[c], lo2[c] = a->co2[c], le[c] = a->cenv[c], lp[c] = a->cph[c];
    for (i = 0; i < n; i += ENV_STEP) {
        float de[NOPS], xs[ENV_STEP];
        env_step(a, m, use, ka, kd, kr, sus, de);
        if (m <= 2) {                       /* (m a constant here: one of the two is compiled) */
            for (t = 0; t < ENV_STEP; t++) {    /* no store but to locals: the job's fields stay loaded */
                float x = 0;                /* (a store to left might be a job's float: each reloaded them) */
                OPS_SAMPLE(a, lo, lo2, le, lp, de, x);
                xs[t] = x;
            }
            for (t = 0; t < ENV_STEP; t++)
                left[i + t] += xs[t] * a->gl, right[i + t] += xs[t] * a->gr;
        } else                              /* more operators: the buffer cost registers, 22 % dearer */
            for (t = 0; t < ENV_STEP; t++) {
                float x = 0;
                OPS_SAMPLE(a, lo, lo2, le, lp, de, x);
                left[i + t] += x * a->gl, right[i + t] += x * a->gr;
            }
    }
    for (c = 0; c < m; c++)
        a->co[c] = lo[c], a->co2[c] = lo2[c], a->cenv[c] = le[c], a->cph[c] = lp[c];
}

/* Two voices' blocks at once: each operator waits on the one before it (a chain of about 90
 * cycles a step on the chip), so one voice leaves the units idle most of the time; two
 * chains side by side fill them. Each voice's sums as alone, and a's added to the output
 * before b's in each sample, as one voice after the other: the output is the same to the bit. */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline void run_voice2(struct state *s, struct job *a, struct job *b, unsigned m, const unsigned *use,
                              unsigned n, const float *ka, const float *kd, const float *kr, const float *sus,
                              float *left, float *right)
{
    unsigned i, t, c, d;
    float lo[NOPS], lo2[NOPS], le[NOPS], mo[NOPS], mo2[NOPS], me[NOPS];
    uint32_t lp[NOPS], mp[NOPS];
    for (c = 0; c < m; c++) {
        lo[c] = a->co[c], lo2[c] = a->co2[c], le[c] = a->cenv[c], lp[c] = a->cph[c];
        mo[c] = b->co[c], mo2[c] = b->co2[c], me[c] = b->cenv[c], mp[c] = b->cph[c];
    }
    for (i = 0; i < n; i += ENV_STEP) {
        float de[NOPS], df[NOPS], xs[ENV_STEP], zs[ENV_STEP];
        env_step(a, m, use, ka, kd, kr, sus, de);
        env_step(b, m, use, ka, kd, kr, sus, df);
        if (m <= 2) {                       /* as run_voice: two operators or one, buffered */
            for (t = 0; t < ENV_STEP; t++) {
                float x = 0, z = 0;
                OPS_SAMPLE(a, lo, lo2, le, lp, de, x);
                OPS_SAMPLE(b, mo, mo2, me, mp, df, z);
                xs[t] = x, zs[t] = z;
            }
            for (t = 0; t < ENV_STEP; t++) {
                left[i + t] = left[i + t] + xs[t] * a->gl + zs[t] * b->gl;
                right[i + t] = right[i + t] + xs[t] * a->gr + zs[t] * b->gr;
            }
        } else
            for (t = 0; t < ENV_STEP; t++) {
                float x = 0, z = 0;
                OPS_SAMPLE(a, lo, lo2, le, lp, de, x);
                OPS_SAMPLE(b, mo, mo2, me, mp, df, z);
                left[i + t] = left[i + t] + x * a->gl + z * b->gl;
                right[i + t] = right[i + t] + x * a->gr + z * b->gr;
            }
    }
    for (c = 0; c < m; c++) {
        a->co[c] = lo[c], a->co2[c] = lo2[c], a->cenv[c] = le[c], a->cph[c] = lp[c];
        b->co[c] = mo[c], b->co2[c] = mo2[c], b->cenv[c] = me[c], b->cph[c] = mp[c];
    }
}

/* With m a constant (the loops unrolled): one voice, or two */
#if NOPS > 3
#define BY_M(CALL) switch (m) { case 1: CALL(1); break; case 2: CALL(2); break; case 3: CALL(3); break; default: CALL(NOPS); break; }
#elif NOPS > 2
#define BY_M(CALL) switch (m) { case 1: CALL(1); break; case 2: CALL(2); break; default: CALL(NOPS); break; }
#else
#define BY_M(CALL) switch (m) { case 1: CALL(1); break; default: CALL(NOPS); break; }
#endif

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = (struct state *)mem;
    unsigned i, k, j, v, c, d, m, nj = 0, use[NOPS], inuse[NOPS];
    float ka[NOPS], kd[NOPS], kr[NOPS], sus[NOPS], wt[NOPS][NOPS], fb[NOPS], out[NOPS], sum = 0, gain;
    float velamt = s->p[P_VELOCITY] / 100.0f, tm = s->p[P_TIME] / 100.0f, dp = s->p[P_DEPTH] / 100.0f;
    /* the glide's step this block: 1 - e^-x as x / (1 + x) (x a tenth at most) */
    float gx = s->p[P_GLIDE] > 0.0f ? (float)n / (0.005f * MOD_RATE * exp2_(s->p[P_GLIDE] * 0.08f)) : 0.0f;
    float gk = gx > 0.0f ? gx / (1.0f + gx) : 1.0f;
    struct job jobs[NV];
    for (k = 0; k < NOPS; k++) {
        ka[k] = coef(s->p[P_ENV(k, 0)] * tm * 3.85f), kd[k] = coef(s->p[P_ENV(k, 1)] * tm);
        kr[k] = coef(s->p[P_ENV(k, 3)] * tm), sus[k] = s->p[P_ENV(k, 2)] / 100.0f;
        for (j = 0; j < NOPS; j++) {        /* in turns: the square of the amount, its sign kept */
            float a = s->p[P_M(k, j)] / 100.0f;
            wt[k][j] = k == j ? 0 : a * (a < 0 ? -a : a) * 13.0f * 0.15915494f * dp;
        }
        fb[k] = s->p[P_M(k, k)] / 100.0f * 0.25f * 0.5f * dp;    /* on the average of two */
        out[k] = s->p[P_OUT(k)] / 100.0f;
        sum += out[k] < 0 ? -out[k] : out[k];
    }
    gain = s->p[P_VOLUME] / 100.0f * FMX_TRIM / (sum > 1 ? sum : 1);
    m = in_use(s, inuse, use);
    if (!m)
        use[m++] = 0;                       /* nothing heard: one, at no cost to speak of */
    for (i = 0; i < n; i++)
        left[i] = right[i] = 0;
    for (v = 0; v < NV; v++) {              /* each sounding voice's block, set up */
        struct voice *w = &s->v[v];
        struct job *J = &jobs[nj];
        float depth, amp, b, pr, tb, pan = w->pan * s->p[P_SPREAD] / 100.0f;
        float vw[NOPS][NOPS], vf[NOPS], vo[NOPS];
        if (w->stage == E_IDLE)
            continue;
        nj++;
        J->w = w;
        /* expression: bend on every operator (the ratios kept); pressure louder and a little
         * more modulation, timbre more modulation (brighter) */
        w->ghz = gk >= 1.0f ? w->hz : w->ghz + (w->hz - w->ghz) * gk;   /* the glide: in the bend */
        b = s->bend * w->bend * (w->ghz == w->hz ? 1.0f : w->ghz / w->hz);
        pr = w->press + s->press, tb = w->timbre + s->timbre;
        pr = pr > 1 ? 1 : pr, tb = tb > 1 ? 1 : tb;
        depth = (1.0f - velamt + velamt * w->vel) * (1.0f + 0.5f * pr + 1.5f * tb);
        amp = w->vel * gain * (1.0f + 0.5f * pr);
        J->gl = pan > 0 ? 1.0f - pan : 1.0f, J->gr = pan < 0 ? 1.0f + pan : 1.0f;
        for (k = 0; k < NOPS; k++) {
            J->inc[k] = b == 1.0f ? w->inc[k] : (uint32_t)((float)w->inc[k] * b);
            J->ph[k] = w->ph[k], J->o[k] = w->o[k], J->o2[k] = w->o2[k], J->env[k] = w->env[k];
            vf[k] = fb[k] * depth, vo[k] = out[k] * amp;
            for (j = 0; j < NOPS; j++)
                vw[k][j] = wt[k][j] * depth;
        }
        for (c = 0; c < m; c++) {           /* the operators in use, side by side */
            k = use[c], J->cph[c] = J->ph[k], J->cinc[c] = J->inc[k], J->co[c] = J->o[k], J->co2[c] = J->o2[k];
            J->cenv[c] = J->env[k], J->cf[c] = vf[k], J->cvo[c] = vo[k];
            for (d = 0; d < m; d++)
                J->cw[c * NOPS + d] = vw[k][use[d]];
        }
    }
    for (j = 0; j + 2 <= nj; j += 2) {      /* two at a time, the one left over alone */
        struct job *A = &jobs[j], *B = &jobs[j + 1];
#define CALL2(M) run_voice2(s, A, B, M, use, n, ka, kd, kr, sus, left, right)
        BY_M(CALL2)
#undef CALL2
    }
    if (j < nj) {
        struct job *A = &jobs[j];
#define CALL1(M) run_voice(s, A, M, use, n, ka, kd, kr, sus, left, right)
        BY_M(CALL1)
#undef CALL1
    }
    for (j = 0; j < nj; j++) {              /* back into the voices */
        struct job *J = &jobs[j];
        struct voice *w = J->w;
        unsigned live = 0;
        for (c = 0; c < m; c++)             /* the envelope its own, run sample by sample */
            k = use[c], J->ph[k] = J->cph[c], J->o[k] = J->co[c], J->o2[k] = J->co2[c], J->env[k] = J->cenv[c];
        for (k = 0; k < NOPS; k++)          /* one not in use: its phase moves on, its sound none */
            if (!inuse[k])
                J->ph[k] += J->inc[k] * n, J->o[k] = J->o2[k] = 0;
        for (k = 0; k < NOPS; k++) {        /* (one not in use is not heard: it keeps none alive) */
            w->ph[k] = J->ph[k], w->o[k] = J->o[k], w->o2[k] = J->o2[k], w->env[k] = J->env[k];
            live += inuse[k] && (w->estage[k] != E_RELEASE || J->env[k] >= 5.6e-4f);   /* -65 dB */
        }
        if (w->stage == E_RELEASE && !live)
            w->stage = E_IDLE;
    }
}

/* expression from the host (abi 6): bend, pressure and timbre for a note (its voice) or
 * for all; the release velocity of a note about to end */
static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = (struct state *)mem;
    unsigned i;
    if (note < 0) {
        if (kind == MOD_X_BEND)
            s->bend = exp2_(value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            s->press = value;
        else if (kind == MOD_X_TIMBRE)
            s->timbre = value;
        return;
    }
    for (i = 0; i < NV; i++) {
        struct voice *w = &s->v[i];
        if (w->note != (unsigned)note || w->stage == E_IDLE)
            continue;
        if (kind == MOD_X_BEND)
            w->bend = exp2_(value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            w->press = value;
        else if (kind == MOD_X_TIMBRE)
            w->timbre = value;
        else if (kind == MOD_X_RELEASE && w->stage != E_RELEASE && value > 0)
            w->rel = exp2_(2.0f * value - 1.0f);    /* 64: as set; harder: up to twice as fast */
    }
}

static const char *label(unsigned i, float x)
{
    int v = (int)(x + 0.5f);
    static const char *const ops[] = { "op 1", "op 2", "op 3", "op 4", "all" };
    if (i >= P_RATIO(0) && i < P_RATIO(NOPS) && v >= 0 && v < NRATIOS)
        return ratio_names[v];
    if (i == P_CELL && v >= 0 && v < NCELLS)        /* "2>1", "fb 1", "out 3": the amount's name */
        return params[v / NOPS < NOPS ? P_M(v / NOPS, v % NOPS) : P_OUT(v % NOPS)].name;
    if ((i == P_OPSEL && v >= 0 && v < NOPS) || (i == P_ENVSEL && v >= 0 && v < NOPS))
        return ops[v];
    if (i == P_ENVSEL && v == NOPS)
        return ops[4];
    return 0;
}

static void voices(void *mem, unsigned n)
{
    struct state *s = (struct state *)mem;
    s->nv = n < 1 ? 1 : n > NV ? NV : n;
}

/* The pages (the user's design, 2026-11-18): the overall page first, the four most playable
 * (PLAN 4.2: depth is the brightness, time every envelope at once); then three pick pages
 * (msdk/module.h, 2.1), where encoder 1 chooses and 2-4 set what it chose: the matrix (a cell,
 * its amount, and the sustain of the operator it comes from: how the amount holds), the
 * operators (ratio, fine, detune) and their envelopes (attack, decay, release; all four at
 * once); then play. Fourteen pages before, one a row of the matrix: it didn't scale. */
#define X_              MOD_PAGE_NONE
#define N_PAGES         5
static const uint8_t page_map[N_PAGES * 4] = {      /* (knobs 2-4 of a pick page: its first choice's) */
    P_DEPTH, P_TIME, P_VELOCITY, P_VOLUME,
    P_CELL, P_M(0, 1), P_ENV(1, 2), X_,
    P_OPSEL, P_RATIO(0), P_FINE(0), P_DETUNE(0),
    P_ENVSEL, P_ENV(0, 0), P_ENV(0, 1), P_ENV(0, 3),
    P_SPREAD, P_GLIDE, X_, X_,
};
static const char *const page_names[N_PAGES] = { "overall", "matrix", "ops", "env", "play" };
#define CELL(i, j)      P_M(i, j), P_ENV(j, 2), X_
#define OUTC(j)         P_OUT(j), P_ENV(j, 2), X_
#define OPC(j)          P_RATIO(j), P_FINE(j), P_DETUNE(j)
#define ENVC(j)         P_ENV(j, 0), P_ENV(j, 1), P_ENV(j, 3)
#define ALL_            MOD_PICK_ALL
#if FMX_OPS == 4
static const uint8_t cell_map[3 * NCELLS] = {
    CELL(0, 0), CELL(0, 1), CELL(0, 2), CELL(0, 3), CELL(1, 0), CELL(1, 1), CELL(1, 2), CELL(1, 3),
    CELL(2, 0), CELL(2, 1), CELL(2, 2), CELL(2, 3), CELL(3, 0), CELL(3, 1), CELL(3, 2), CELL(3, 3),
    OUTC(0), OUTC(1), OUTC(2), OUTC(3),
};
static const uint8_t op_map[3 * NOPS] = { OPC(0), OPC(1), OPC(2), OPC(3) };
static const uint8_t env_map[3 * (NOPS + 1)] = { ENVC(0), ENVC(1), ENVC(2), ENVC(3), ALL_, ALL_, ALL_ };
static const char *const cell_rows[NOPS + 1] = { "into 1", "into 2", "into 3", "into 4", "out" };
static const char *const cell_cols[NOPS] = { "op 1", "op 2", "op 3", "op 4" };
#else
static const uint8_t cell_map[3 * NCELLS] = { CELL(0, 0), CELL(0, 1), CELL(1, 0), CELL(1, 1), OUTC(0), OUTC(1) };
static const uint8_t op_map[3 * NOPS] = { OPC(0), OPC(1) };
static const uint8_t env_map[3 * (NOPS + 1)] = { ENVC(0), ENVC(1), ALL_, ALL_, ALL_ };
static const char *const cell_rows[NOPS + 1] = { "into 1", "into 2", "out" };
static const char *const cell_cols[NOPS] = { "op 1", "op 2" };
#endif
static const struct mod_pick picks[3] = {
    { 1, P_CELL, NCELLS, NOPS, cell_map, cell_rows, cell_cols },
    { 2, P_OPSEL, NOPS, 1, op_map, 0, 0 },
    { 3, P_ENVSEL, NOPS + 1, 1, env_map, 0, 0 },
};
#undef CELL
#undef OUTC
#undef OPC
#undef ENVC
#undef ALL_
#undef X_

#ifdef __cplusplus
extern "C"
#endif
const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, FMX_NAME, "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, 0, 0, label, 0,
    FMX_INFO,
    expr,
    0, voices,
    N_PAGES, page_map, page_names,
    0, 0, 0,                                /* (the grid: the matrix is a pick page now) */
    0, cost,
    0, { 0, 0, 0, 0, 0 }, 0, 0, 0,
    3, picks,
};
