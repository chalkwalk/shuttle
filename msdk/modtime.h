/* Tempo sync for modules (header only, compiled into the module; it calls nothing of the
 * host's): note values on the host's timeline (module.h's mod_time, MOD_ABI >= 4), for an
 * LFO or a grid of events that keeps time with the patch.
 *
 *   mt_period(host, v)     frames in note value v (MT_...), 0 if v is off or the host has
 *                          no timeline: then the module uses its own rate
 *   mt_phase(host, v)      where the song position is in that period, 0-1 (at the block's
 *                          start, to a tick), or -1 while the transport is stopped
 *   mt_follow(ph, target)  ph moved a little towards target (both 0-1, round the circle):
 *                          called each block, it keeps an LFO on the beat without the jump
 *                          a hard reset would make
 *   mt_names[v]            the values' words, for label() (six letters or fewer)
 *   mt_tick_len(host)      frames a tick (24 a quarter) at the host's tempo: what a module
 *                          with no tempo of its own steps by while the transport is stopped
 *                          (120 BPM with no timeline)
 *   mt_running(host)       the transport plays: follow the host's clock events
 *   mt_key_root(host, x)   a `root` parameter's value: below 0 it means the set's key
 *   mt_key_bright(host, x) a `bright` one, 0 Lydian .. 6 Locrian, the same way
 *                          (a host with no key: C Ionian)
 *   mt_scale(bright, d)    semitones above the tonic of degree d (0 = I, 7 = I an octave up)
 *   mt_chart(host, c, len) the degree progression c (1-6, melody's chords 2-7) is on now,
 *                          a chord every len bars; 0 for no progression
 *
 * The bar values follow the patch's meter (4/4: 96 ticks; 6/8: 72). */
#ifndef ELZ_MODTIME_H
#define ELZ_MODTIME_H

#include "module.h"

enum { MT_OFF, MT_4BAR, MT_2BAR, MT_1BAR, MT_HALF, MT_QUARTER, MT_8TH, MT_16TH, MT_32ND, MT_N };
static const char *const mt_names[MT_N] = { "off", "4 bar", "2 bar", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32" };

static int mt_key_root(const struct mod_host *h, float x)
{
    if (x >= -0.5f)
        return (int)(x + 0.5f);
    return h->time ? (int)h->time->key_root : 0;
}

static int mt_key_bright(const struct mod_host *h, float x)
{
    if (x >= -0.5f)
        return (int)(x + 0.5f);
    return h->time ? (int)h->time->key_mode + 1 : 1;
}

/* Degrees of the key (0 = I), four chords: melody's progressions, so a voice can lock to it. */
static const signed char mt_progs[6][4] = { { 0, 4, 5, 3 }, { 0, 5, 3, 4 }, { 1, 4, 0, 0 }, { 5, 3, 0, 4 },
                                            { 0, 3, 0, 4 }, { 0, 6, 5, 4 } };
static const char *const mt_prog_names[7] = { "off", "1564", "1645", "2511", "6415", "1415", "1765" };

static int mt_scale(int bright, int d)
{
    static const signed char lydian[7] = { 0, 2, 4, 6, 7, 9, 11 };
    static const signed char flat_at[7] = { 7, 5, 3, 1, 6, 4, 2 };  /* from which mode each step is flat */
    int i = d % 7;
    return d / 7 * 12 + lydian[i] - (i && flat_at[i] <= bright ? 1 : 0);
}

static int mt_chart(const struct mod_host *h, int c, int len)
{
    const struct mod_time *tm = h->time;
    unsigned bar;
    if (c < 1 || c > 6 || !tm)
        return 0;
    bar = (tm->meter ? tm->meter : 4) * (tm->unit == 8 ? 12 : 24);
    return mt_progs[c - 1][tm->pos / bar / (unsigned)(len < 1 ? 1 : len) % 4];
}

static unsigned mt_ticks(const struct mod_host *h, unsigned v)
{
    static const unsigned t[MT_N] = { 0, 4, 2, 1, 48, 24, 12, 6, 3 };
    const struct mod_time *tm;
    unsigned bar;
    if (!v || v >= MT_N || !(tm = h->time))
        return 0;
    bar = (tm->meter ? tm->meter : 4) * (tm->unit == 8 ? 12 : 24);
    return v <= MT_1BAR ? t[v] * bar : t[v];
}

static float mt_tick_len(const struct mod_host *h)
{
    return h->time && h->time->tick_len > 0 ? h->time->tick_len : 1000.0f;
}

static int mt_running(const struct mod_host *h)
{
    return h->time && h->time->running;
}

static float mt_period(const struct mod_host *h, unsigned v)
{
    unsigned t = mt_ticks(h, v);
    return t ? (float)t * h->time->tick_len : 0.0f;
}

static float mt_phase(const struct mod_host *h, unsigned v)
{
    unsigned t = mt_ticks(h, v);
    if (!t || !h->time->running)
        return -1.0f;
    return (float)(h->time->pos % t) / (float)t;
}

static float mt_follow(float ph, float target)
{
    float d;
    if (target < 0.0f)
        return ph;
    d = target - ph;
    if (d > 0.5f)
        d -= 1.0f;
    else if (d < -0.5f)
        d += 1.0f;
    ph += 0.05f * d;
    return ph < 0.0f ? ph + 1.0f : ph >= 1.0f ? ph - 1.0f : ph;
}

/* A step rate as a parameter: from 1 up, that many steps a beat; from 0 down, a step in 2, 4,
 * 8 beats. num/den is steps a tick; old patches, 1 to 8, mean what they meant. */
static inline unsigned mt_rate_num(int r) { return r > 0 ? (unsigned)r : 1u; }
static inline unsigned mt_rate_den(int r) { return r > 0 ? 24u : 24u << (1 - r); }
static inline const char *mt_rate_word(int r)
{
    return r == 0 ? "1/2" : r == -1 ? "1/1" : r == -2 ? "2/1" : 0;
}

#endif
