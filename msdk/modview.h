/* SPDX-License-Identifier: MIT */
/* Helpers for a module's view() (ABI 2.3, msdk/module.h): the pictures' data from what modules
 * commonly have. Header only; include after module.h. */
#ifndef MODVIEW_H
#define MODVIEW_H

#include <math.h>

/* An ADSR as ENV's points: times in ms, sustain 0-1. Across, each segment's width goes as the
 * square root of its time (a 5 ms attack still seen beside a 2 s release), the sustain held a
 * fixed fifth of the width; at: where a note is, 0-255 along (-1 none). */
static inline void mod_view_adsr(struct mod_view *o, float a, float d, float s, float r, int at)
{
    float wa = sqrtf(a > 0 ? a : 0), wd = sqrtf(d > 0 ? d : 0), wr = sqrtf(r > 0 ? r : 0);
    float sum = wa + wd + wr, k = sum > 0 ? 204.0f / sum : 0;
    float x1 = wa * k, x2 = x1 + wd * k, x3 = x2 + 51.0f;
    int y = (int)(s * 255.0f + 0.5f);
    y = y < 0 ? 0 : y > 255 ? 255 : y;
    o->n = 5, o->at = (int16_t)at, o->total = 0;
    o->u.pt[0].x = 0, o->u.pt[0].y = 0;
    o->u.pt[1].x = (uint8_t)(x1 + 0.5f), o->u.pt[1].y = 255;
    o->u.pt[2].x = (uint8_t)(x2 + 0.5f), o->u.pt[2].y = (uint8_t)y;
    o->u.pt[3].x = (uint8_t)(x3 + 0.5f), o->u.pt[3].y = (uint8_t)y;
    o->u.pt[4].x = 255, o->u.pt[4].y = 0;
}

/* Where a voice is on mod_view_adsr's points: stage 1 attack, 2 decay or sustain, 3 release (0
 * off: -1); env its level 0-1, s the sustain. */
static inline int mod_view_adsr_at(const struct mod_view *o, int stage, float env, float s)
{
    float x1 = o->u.pt[1].x, x2 = o->u.pt[2].x, x3 = o->u.pt[3].x, f;
    env = env < 0 ? 0 : env > 1 ? 1 : env;
    if (stage == 1)
        return (int)(x1 * env + 0.5f);
    if (stage == 2) {
        if (env > s + 0.01f && s < 0.99f)   /* falling to the sustain */
            return (int)(x1 + (x2 - x1) * (1 - env) / (1 - s) + 0.5f);
        return (int)((x2 + x3) / 2 + 0.5f);
    }
    if (stage == 3) {
        f = s > 0.01f ? 1 - env / s : 1 - env;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        return (int)(x3 + (255 - x3) * f + 0.5f);
    }
    return -1;
}

/* A change number from bytes (FNV-1a): view()'s return, so the same picture gives the same. */
static inline int mod_view_hash(const void *p, unsigned n, unsigned h)
{
    const unsigned char *b = (const unsigned char *)p;
    if (!h)
        h = 2166136261u;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return (int)(h & 0x7FFFFFFF);
}

#endif
