/* The master section: the set's sum (every track and both sends) goes through a three-band EQ,
 * a glue compressor with drive and a soft limiter, then the master level and the brick wall in shuttle_block.
 *   - EQ: two one-pole splits (6 dB an octave: broad, can't ring): low = below the low
 *     crossover, high = above the high one, mid = the rest; each band its gain. All at 0 dB
 *     is the input exactly, and costs nothing (skipped).
 *   - compressor: both sides on one detector (peak, attack and release), a soft knee (6 dB),
 *     a ratio, makeup. The gain is worked out every 16 frames and ramped between, so the logs
 *     and powers are a few a block. Ratio 1: off, nothing spent.
 *   - drive: after the compressor's gain, the sum pushed by drive into one smooth curve, then
 *     makeup. The curve is 2 tanh(x / 2): its knee 6 dB over full scale (the user, drive-1: a
 *     knee at full scale clipped from 3 dB on). The knob's gain grows faster at its top
 *     (master_drive_gain: 18 on the knob is 12 dB, 24 is 18; drive-2: 18 and 24 clipped), so
 *     most of the knob is warmth and only its end near clipping. tanh from a table, as a
 *     divide costs 2 % of a block on the unit.
 *     It can give up to 6 dB over full scale: the limiters after it take that. The level is makeup's (no auto-gain: what is heard is what was set). 0 dB: off.
 *   - soft limiter: the same with a hard ratio, a 3 dB knee, 1 ms attack: a few dB off the
 *     peaks before the brick wall has to. Threshold 0 dB: off.
 * Plain C99, no state outside struct master. SPDX-License-Identifier: MIT */
#ifndef MASTER_H
#define MASTER_H
#include <math.h>

#define MASTER_RATE     48000.0f
#if defined(__GNUC__) && !defined(__clang__)
#define MASTER_FAST     __attribute__((optimize("O3", "unroll-loops")))    /* Shuttle is -O2 */
#else
#define MASTER_FAST
#endif
#define MASTER_STEP     16                  /* frames a gain holds before the next is worked out */

struct master_set {
    float lo_db, lo_hz, mid_db, hi_hz, hi_db;           /* EQ */
    float thr_db, ratio, att_ms, rel_ms, make_db;       /* compressor */
    float lim_db, lim_rel_ms;                           /* soft limiter (0 dB: off) */
    float drive_db;                                     /* the compressor's drive (0 dB: off) */
};

struct master {
    float z1[2], z2[2];                     /* the EQ's two low-passes, each side */
    float c_env, c_gain;                    /* the compressor's detector and the gain reached */
    float l_env, l_gain;
    float d_gain;                           /* the drive reached, ramped a block to the next */
    unsigned eq_on, c_on, l_on, d_on;
    float gr_db;                            /* the most taken off in the last block (both), for the eye */
};

static float master_db(float x) { return 6.0205999f * log2f(x > 1e-9f ? x : 1e-9f); }
static float master_lin(float db) { return exp2f(db * 0.16609640f); }
static float master_coef(float ms) { return ms > 0 ? 1 - expf(-1000.0f / (ms * MASTER_RATE)) : 1; }

/* the gain for env against a threshold, ratio and knee (dB), with makeup */
static float master_curve(float env, float thr, float ratio, float knee, float make, float *gr)
{
    float over = master_db(env) - thr, slope = ratio > 0 ? 1 - 1 / ratio : 1, g;
    if (over <= -knee / 2)
        g = 0;
    else if (over >= knee / 2)
        g = over * slope;
    else
        g = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
    if (g > *gr)
        *gr = g;
    return master_lin(make - g);
}

/* one dynamics stage over n frames: a detector on both sides, a gain every MASTER_STEP ramped */
MASTER_FAST static void master_dyn(float *l, float *r, unsigned n, float *env, float *gain, float att, float rel,
                       float thr, float ratio, float knee, float make, float *gr)
{
    unsigned i, k;
    for (i = 0; i < n; i += MASTER_STEP) {
        unsigned m = n - i < MASTER_STEP ? n - i : MASTER_STEP;
        float e = *env, g0 = *gain, g1, dg;
        for (k = 0; k < m; k++) {
            float a = fabsf(l[i + k]), b = fabsf(r[i + k]), d = a > b ? a : b;
            e += (d > e ? att : rel) * (d - e);
        }
        *env = e;
        g1 = master_curve(e, thr, ratio, knee, make, gr);
        dg = (g1 - g0) / (float)m;
        for (k = 0; k < m; k++) {
            float g = g0 + dg * (float)(k + 1);
            l[i + k] *= g, r[i + k] *= g;
        }
        *gain = g1;
    }
}

/* tanh over 0-8 in 256 steps, for the drive (filled at its first block: Shuttle has no master_init) */
#define MASTER_TANH     256
static float master_tanh[MASTER_TANH + 2];

static void master_init(struct master *m)
{
    m->z1[0] = m->z1[1] = m->z2[0] = m->z2[1] = 0;
    m->c_env = m->l_env = 0, m->c_gain = m->l_gain = 1, m->eq_on = m->c_on = m->l_on = 0, m->gr_db = 0;
    m->d_gain = 1, m->d_on = 0;
}

/* the drive's curve, 2 tanh(x / 2): the table read between two steps (within 1e-4) */
static float master_sat(float x)
{
    float a = fabsf(x) * (0.5f * MASTER_TANH / 8), f, y;
    unsigned i;
    a = a < MASTER_TANH ? a : MASTER_TANH;
    i = (unsigned)a, f = a - (float)i;
    y = 2 * (master_tanh[i] + f * (master_tanh[i + 1] - master_tanh[i]));
    return x < 0 ? -y : y;
}

/* the gain the drive knob gives (dB): 5k/12 + k*k/72, so 6 -> 3, 12 -> 7, 18 -> 12, 24 -> 18. The
 * user, drive-2: 6 and 12 were soft, 18 and 24 clipped; clipping should come only at the top. */
static float master_drive_gain(float k) { return k * (5.0f / 12 + k / 72); }

/* drive (its gain ramped over the block from the last), the curve, makeup */
MASTER_FAST static void master_drive(struct master *m, const struct master_set *p, float *l, float *r, unsigned n)
{
    float g1 = master_lin(master_drive_gain(p->drive_db)), g = m->d_on ? m->d_gain : g1, dg = (g1 - g) / (float)n;
    float mk = master_lin(p->make_db);
    unsigned i;
    if (master_tanh[MASTER_TANH] == 0)
        for (i = 0; i <= MASTER_TANH + 1; i++)
            master_tanh[i] = tanhf(8.0f * (float)i / MASTER_TANH);
    for (i = 0; i < n; i++) {
        g += dg;
        l[i] = mk * master_sat(g * l[i]), r[i] = mk * master_sat(g * r[i]);
    }
    m->d_gain = g1, m->d_on = 1;
}

/* the block l, r (n frames), in place */
MASTER_FAST static void master_run(struct master *m, const struct master_set *p, float *l, float *r, unsigned n)
{
    unsigned i;
    float gr = 0;
    if (p->lo_db != 0 || p->mid_db != 0 || p->hi_db != 0) {
        float a1 = master_coef(1000.0f / (6.2831853f * p->lo_hz)), a2 = master_coef(1000.0f / (6.2831853f * p->hi_hz));
        float gl = master_lin(p->lo_db), gm = master_lin(p->mid_db), gh = master_lin(p->hi_db);
        float l1, l2, r1, r2;
        if (!m->eq_on)                      /* on from here: the splits start where the sound is */
            m->eq_on = 1, m->z1[0] = m->z2[0] = l[0], m->z1[1] = m->z2[1] = r[0];
        l1 = m->z1[0], l2 = m->z2[0], r1 = m->z1[1], r2 = m->z2[1];
        for (i = 0; i < n; i++) {           /* x = low + mid + high: low l1, mid l2 - l1, high x - l2 */
            float x = l[i], y = r[i];
            l1 += a1 * (x - l1), l2 += a2 * (x - l2);
            r1 += a1 * (y - r1), r2 += a2 * (y - r2);
            l[i] = gl * l1 + gm * (l2 - l1) + gh * (x - l2);
            r[i] = gl * r1 + gm * (r2 - r1) + gh * (y - r2);
        }
        m->z1[0] = l1, m->z2[0] = l2, m->z1[1] = r1, m->z2[1] = r2;
    } else
        m->eq_on = 0;
    if (p->ratio > 1.01f) {                 /* with drive on, makeup comes after the curve instead */
        float make = p->drive_db > 0.01f ? 0 : p->make_db;
        if (!m->c_on)
            m->c_on = 1, m->c_env = 0, m->c_gain = master_lin(make);
        master_dyn(l, r, n, &m->c_env, &m->c_gain, master_coef(p->att_ms), master_coef(p->rel_ms), p->thr_db, p->ratio, 6,
                   make, &gr);
    } else
        m->c_on = 0;
    if (p->drive_db > 0.01f)
        master_drive(m, p, l, r, n);
    else
        m->d_on = 0;
    if (p->lim_db < -0.01f) {
        if (!m->l_on)
            m->l_on = 1, m->l_env = 0, m->l_gain = 1;
        master_dyn(l, r, n, &m->l_env, &m->l_gain, master_coef(1), master_coef(p->lim_rel_ms), p->lim_db, 0, 3, 0, &gr);
    } else
        m->l_on = 0;
    m->gr_db = gr;
}

#endif
