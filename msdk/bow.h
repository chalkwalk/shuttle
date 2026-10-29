/* A bow for a resonator (modal, and later mallet and pluck): what a module feeds its modes,
 * every frame, while a note is held, so a struck body sustains and swells as if bowed.
 *
 * The signal: noise (the hair's friction), and sparse small impulses of either sign (the
 * hair catching and letting go), at a pressure that wanders a little, slowly (two random
 * steps a second, glided), so a long note breathes rather than hisses. The pressure rises
 * over the attack while held and falls over 60 ms after: the body then rings by its own
 * damping. The module colours it (its own exciter low-pass) and scales it.
 *
 * Plain C99, a struct per voice, no libm. SPDX-License-Identifier: MIT */
#ifndef ELZ_BOW_H
#define ELZ_BOW_H
#include <stdint.h>

struct bow {
    float level;                            /* the pressure now, 0-1 */
    float rise, fall;                       /* its steps a frame: attack, release */
    float wander, wander_to, wander_k;      /* the slow random part, and where it is going */
    unsigned wander_n;                      /* frames to the next step */
    uint32_t rng;
    int held;
};

static inline float bow_noise(struct bow *b)
{
    b->rng ^= b->rng << 13, b->rng ^= b->rng >> 17, b->rng ^= b->rng << 5;
    return (float)(int32_t)b->rng * (1.0f / 2147483648.0f);
}

/* a voice's bow at a note's start: attack_s to full pressure; seed tells two voices apart */
static inline void bow_start(struct bow *b, float attack_s, float rate, uint32_t seed)
{
    if (attack_s < 0.005f)
        attack_s = 0.005f;
    b->rise = 1.0f / (attack_s * rate), b->fall = 1.0f / (0.06f * rate);
    b->held = 1;
    if (!b->rng)
        b->rng = seed ? seed : 0x9E3779B9u;
    if (b->level <= 0)                      /* (a note again while it still sounds: from there) */
        b->wander = b->wander_to = 0, b->wander_n = 0;
    b->wander_k = 6.0f / rate;              /* a glide of about 0.17 s: each step is reached */
}

static inline void bow_stop(struct bow *b) { b->held = 0; }

/* still sounding: held, or easing out */
static inline int bow_on(const struct bow *b) { return b->held || b->level > 0; }

/* n frames of the bow into x (added), at most amp; rate the sample rate */
static inline void bow_run(struct bow *b, float *x, unsigned n, float amp, float rate)
{
    unsigned i;
    for (i = 0; i < n; i++) {
        float p, y;
        if (b->held)
            b->level = b->level + b->rise < 1.0f ? b->level + b->rise : 1.0f;
        else
            b->level = b->level - b->fall > 0.0f ? b->level - b->fall : 0.0f;
        if (b->wander_n == 0) {             /* a new place to wander to: +-30 % of the pressure */
            b->wander_to = 0.3f * bow_noise(b);
            b->wander_n = (unsigned)(rate * 0.5f);
        }
        b->wander_n--;
        b->wander += b->wander_k * (b->wander_to - b->wander);
        p = b->level * (1.0f + b->wander);
        y = bow_noise(b);
        if ((b->rng & 1023u) < 6u)          /* about 280 catches a second, one in four strong */
            y += (b->rng & 2048u ? 4.0f : -4.0f) * ((b->rng & 0x3000u) == 0x3000u ? 2.0f : 1.0f);
        x[i] += amp * p * y;
    }
}

#endif
