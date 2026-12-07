/* euclid: a Euclidean arpeggiator MIDI module (msdk/module.h), after the idea of Chalkwalk's
 * euclidean-arp and Arps Euclidya. Two Euclidean rhythms work apart:
 *   - the PATTERN walks along the arpeggio and says which of its notes play (a rest in
 *     the pattern skips that note, and the next one plays instead);
 *   - the RHYTHM walks along the clock and says on which steps a note sounds, each held
 *     until the next rhythm beat (times the gate).
 * E(k, n) is chalkwalk-music's: onset at step i iff (i k) mod n < k, so step 0 is always an
 * onset and the offset alone rotates (forward). Held notes are ordered up, down, up-down,
 * converging, diverging, as played, at random, or all at once, over 1-4 octaves. chordN plays
 * `notes` of them at a time, walking through every combination of that many (euclidean-arp's
 * mode, written fresh; Arps Euclidya's ChordN): three keys and notes 2 give three pairs, four
 * drums and notes 2 give six ways of hitting two at once. A combination is worked out from
 * its number when it plays, so a list of thousands costs no memory.
 * It keeps the host's tempo (its timeline, MOD_ABI 4): while the transport is stopped it
 * steps on its own at that tempo from the first key; while it plays, the rhythm's step is
 * the song position's (each 24/rate ticks of the host's clock), so it plays on in place
 * after a pause and keeps to the bar with every other module. A host with no timeline: its
 * clock events once they come, else 120 BPM. Beats are at most the steps, an offset less
 * than them (the host is told, param_out). pos() says where both rhythms are, for the
 * host's picture of the rings.
 * In SOURCE the held notes are the keys; in MIDI FX (MOD_F_MFX, 2026-11-05) they are what the
 * SOURCE plays: after a seq of chords with full gates, the rhythm plays each chord as it holds
 * (notes with gaps between them start the pattern again, as arp's do).
 * SPDX-License-Identifier: MIT */
#include <string.h>
#include "module.h"
#include "modtime.h"
#include "modview.h"

#define MAXHELD         16
#define MAXSEQ          (MAXHELD * 4 * 2)
#define MAXON           (MAXHELD * 4)
#define MAXPOOL         24                  /* chordN's notes: C(24, 12) still fits 32 bits */

enum { P_MODE, P_OCT, P_PSTEPS, P_PBEATS, P_POFF, P_RSTEPS, P_RBEATS, P_ROFF, P_RATE, P_GATE, P_NOTES, P_ORDER, NP };
enum { M_OFF, M_UP, M_DOWN, M_UPDOWN, M_UPDOWN_INC, M_CONVERGE, M_DIVERGE, M_PLAYED,
       M_RANDOM, M_CHORD, M_CHORDN, NMODES };
enum { O_UP, O_DOWN, O_UPDOWN, O_UPDOWN_INC, O_CONVERGE, O_DIVERGE, NORDERS };

static const struct mod_param params[NP] = {
    { "mode",     "",    0, NMODES - 1, M_UP, MOD_INT },   /* off up down u-d u-d+ conv div played rand chord chordN */
    { "octaves",  "",    1, 4, 1,       MOD_INT },
    { "pat steps", "",   1, 32, 8,      MOD_INT },
    { "pat beats", "",   0, 32, 8,      MOD_INT },
    { "pat offset", "",  0, 31, 0,      MOD_INT },
    { "rhy steps", "",   1, 32, 8,      MOD_INT },
    { "rhy beats", "",   0, 32, 5,      MOD_INT },
    { "rhy offset", "",  0, 31, 0,      MOD_INT },
    { "rate",     "/bt", -2, 8, 4,      MOD_INT },   /* steps a beat; from 0 down, 1/2, 1/1, 2/1 */
    { "gate",     "%",   5, 100, 80,    MOD_LIN },
    { "notes",    "",    1, 16, 2,      MOD_INT },   /* chordN: how many at once */
    { "order",    "",    0, NORDERS - 1, O_UP, MOD_INT },   /* chordN: through the combinations */
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t held[MAXHELD], vel[MAXHELD];    /* in the order played */
    uint8_t thru[128];                      /* keys played through while off: their offs still go */
    unsigned nheld;
    uint8_t seq[MAXSEQ];                    /* the arpeggio, built from held */
    unsigned nseq, dirty;
    unsigned step;                          /* clock steps since the pattern started */
    unsigned pat;                           /* the pattern's position (one per note tried) */
    unsigned walk;                          /* the arpeggio's position */
    uint32_t t;                             /* frames into the current clock step */
    uint8_t on[MAXON];                      /* notes sounding, and when they end (frames) */
    uint32_t off_at[MAXON];
    unsigned non;
    uint32_t now, rng;
    unsigned ext;                           /* following the host's clock */
    unsigned acc;                           /* ticks, in rate units: a step each 24 */
    uint32_t tick_len;                      /* frames a tick, from the host */
};

static int ip(const struct state *s, int i) { return (int)(s->p[i] + (s->p[i] < 0 ? -0.5f : 0.5f)); }

/* chalkwalk-music's E(k, n): onset at (pos - offset) mod n */
static int hit(int pos, int steps, int pulses, int offset)
{
    int i;
    if (steps <= 0 || pulses <= 0)
        return 0;
    if (pulses > steps)
        pulses = steps;
    i = (pos - offset) % steps;
    if (i < 0)
        i += steps;
    return (i * pulses) % steps < pulses;
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void all_off(struct state *s)
{
    unsigned i;
    for (i = 0; i < s->non; i++)
        emit(s, 0x80, s->on[i], 0);
    s->non = 0;
}

static void build(struct state *s)
{
    uint8_t up[MAXHELD * 4];
    unsigned n = 0, i, j, o, oct = ip(s, P_OCT), mode = ip(s, P_MODE);
    for (o = 0; o < oct; o++)               /* sorted, over the octaves */
        for (i = 0; i < s->nheld; i++) {
            unsigned x = s->held[i] + 12 * o;
            if (x > 127)
                continue;
            for (j = n; j > 0 && up[j - 1] > x; j--)
                up[j] = up[j - 1];
            up[j] = x;
            n++;
        }
    s->nseq = 0;
    switch (mode) {
    case M_UP: case M_RANDOM: case M_CHORD:
        memcpy(s->seq, up, n);
        s->nseq = n;
        break;
    case M_CHORDN:                          /* the notes once each, low to high */
        for (i = 0; i < n && s->nseq < MAXPOOL; i++)
            if (!i || up[i] != up[i - 1])
                s->seq[s->nseq++] = up[i];
        break;
    case M_DOWN:
        for (i = 0; i < n; i++)
            s->seq[s->nseq++] = up[n - 1 - i];
        break;
    case M_UPDOWN: case M_UPDOWN_INC:       /* 0..n-1 then back, ends once or twice */
        for (i = 0; i < n; i++)
            s->seq[s->nseq++] = up[i];
        for (i = n - (mode == M_UPDOWN ? 2 : 1); n > 1 && (int)i >= (mode == M_UPDOWN ? 1 : 0); i--)
            s->seq[s->nseq++] = up[i];
        break;
    case M_CONVERGE:                        /* outside in: low, high, next low, next high */
        for (i = 0, j = n; i < j; i++) {
            s->seq[s->nseq++] = up[i];
            if (--j > i)
                s->seq[s->nseq++] = up[j];
        }
        break;
    case M_DIVERGE:                         /* inside out: the reverse of converging */
        {
            uint8_t c[MAXSEQ];
            unsigned m = 0;
            for (i = 0, j = n; i < j; i++) {
                c[m++] = up[i];
                if (--j > i)
                    c[m++] = up[j];
            }
            for (i = 0; i < m; i++)
                s->seq[s->nseq++] = c[m - 1 - i];
        }
        break;
    case M_PLAYED:
        for (o = 0; o < oct; o++)
            for (i = 0; i < s->nheld; i++)
                if (s->held[i] + 12 * o <= 127)
                    s->seq[s->nseq++] = s->held[i] + 12 * o;
        break;
    }
    s->dirty = 0;
}

/* How many ways to take k of n */
static uint32_t binom(unsigned n, unsigned k)
{
    uint32_t c = 1;
    unsigned i;
    if (k > n)
        return 0;
    if (k > n - k)
        k = n - k;
    for (i = 1; i <= k; i++)
        c = c * (n - k + i) / i;            /* (a whole number at each step) */
    return c;
}

/* Step w through t combinations by `order`: which one, by number */
static uint32_t in_order(unsigned order, uint32_t w, uint32_t t)
{
    uint32_t p, i;
    switch (order) {
    case O_DOWN:
        return t - 1 - w % t;
    case O_UPDOWN:
        p = t > 2 ? 2 * t - 2 : t;
        i = w % p;
        return i < t ? i : p - i;
    case O_UPDOWN_INC:
        p = 2 * t;
        i = w % p;
        return i < t ? i : p - 1 - i;
    case O_CONVERGE:                        /* the ends first, then inwards */
        i = w % t;
        return i & 1 ? t - 1 - i / 2 : i / 2;
    case O_DIVERGE:                         /* the middle first, then outwards */
        i = t - 1 - w % t;
        return i & 1 ? t - 1 - i / 2 : i / 2;
    }
    return w % t;
}

/* Combination number r of k from n, in the order a list of them would be in: the indices,
 * ascending, into c */
static void combination(unsigned n, unsigned k, uint32_t r, uint8_t *c)
{
    unsigned i, at = 0;
    for (i = 0; i < n && at < k; i++) {
        uint32_t with = binom(n - i - 1, k - at - 1);
        if (r < with)
            c[at++] = (uint8_t)i;
        else
            r -= with;
    }
}

/* A rhythm's beats at most its steps, its offset less: kept so, and the host told */
static void keep(struct state *s, unsigned steps, unsigned beats, unsigned off)
{
    int n = ip(s, steps);
    int changed = 0;
    if (ip(s, beats) > n)
        s->p[beats] = (float)n, changed = 1;
    if (ip(s, off) > n - 1)
        s->p[off] = (float)(n - 1), changed = 1;
    if (!changed)
        return;
    if (s->host->param_out) {
        s->host->param_out(s->host->host_ctx, beats, s->p[beats]);
        s->host->param_out(s->host->host_ctx, off, s->p[off]);
    }
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    s->dirty = 1;
    keep(s, P_PSTEPS, P_PBEATS, P_POFF);
    keep(s, P_RSTEPS, P_RBEATS, P_ROFF);
    if (i == P_MODE && ip(s, P_MODE) == M_OFF)
        all_off(s);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x12345678u ^ mod_seed(host);
    return host->midi_out != 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned i, type = st & 0xF0;
    int on = type == 0x90 && d2, off = type == 0x80 || (type == 0x90 && !d2);
    if (ip(s, P_MODE) == M_OFF || !(on || off)) {
        if (on || off)
            s->thru[d1 & 127] = (uint8_t)on;
        emit(s, st, d1, d2);                /* off, or not a note: straight through */
        return;
    }
    if (off && s->thru[d1 & 127])           /* begun with the mode off: ended all the same */
        s->thru[d1 & 127] = 0, emit(s, st, d1, d2);
    for (i = 0; i < s->nheld && s->held[i] != d1; i++)
        ;
    if (on && i == s->nheld && s->nheld < MAXHELD) {
        if (!s->nheld)                      /* key sync: the first note starts both rhythms */
            s->step = s->pat = s->walk = 0, s->t = 0;
        s->vel[s->nheld] = d2;
        s->held[s->nheld++] = d1;
    } else if (off && i < s->nheld) {
        for (; i + 1 < s->nheld; i++) {
            s->held[i] = s->held[i + 1];
            s->vel[i] = s->vel[i + 1];
        }
        s->nheld--;
    }
    s->dirty = 1;
}

/* Clock steps from this one to the next rhythm onset (for the gate). */
static unsigned span(const struct state *s)
{
    int n = ip(s, P_RSTEPS), k;
    for (k = 1; k < n; k++)
        if (hit(s->step + k, n, ip(s, P_RBEATS), ip(s, P_ROFF)))
            return k;
    return n;
}

static void play_step(struct state *s, uint32_t step_len)
{
    unsigned tries, vel = s->nheld ? s->vel[s->nheld - 1] : 100, i;
    uint32_t len;
    if (!hit(s->step, ip(s, P_RSTEPS), ip(s, P_RBEATS), ip(s, P_ROFF)) || !s->nseq)
        return;
    len = (uint32_t)(span(s) * step_len * s->p[P_GATE] / 100.0f);
    if (len < 1)
        len = 1;
    /* the pattern: skip the arpeggio's notes it rests on, at most one round of it */
    for (tries = 0; tries < (unsigned)ip(s, P_PSTEPS); tries++) {
        int play = hit(s->pat++, ip(s, P_PSTEPS), ip(s, P_PBEATS), ip(s, P_POFF));
        unsigned w = s->walk++;
        if (!play)
            continue;
        if (ip(s, P_MODE) == M_CHORDN) {
            uint8_t c[16];
            unsigned k = (unsigned)ip(s, P_NOTES) < s->nseq ? (unsigned)ip(s, P_NOTES) : s->nseq;
            combination(s->nseq, k, in_order((unsigned)ip(s, P_ORDER), w, binom(s->nseq, k)), c);
            for (i = 0; i < k && s->non < MAXON; i++) {
                emit(s, 0x90, s->seq[c[i]], vel);
                s->on[s->non] = s->seq[c[i]];
                s->off_at[s->non++] = s->now + len;
            }
        } else if (ip(s, P_MODE) == M_CHORD) {
            for (i = 0; i < s->nseq && s->non < MAXON; i++) {
                emit(s, 0x90, s->seq[i], vel);
                s->on[s->non] = s->seq[i];
                s->off_at[s->non++] = s->now + len;
            }
        } else if (s->non < MAXON) {
            uint8_t note;
            if (ip(s, P_MODE) == M_RANDOM) {
                s->rng = s->rng * 1664525u + 1013904223u;
                note = s->seq[(s->rng >> 16) % s->nseq];
            } else
                note = s->seq[w % s->nseq];
            emit(s, 0x90, note, vel);
            s->on[s->non] = note;
            s->off_at[s->non++] = s->now + len;
        }
        return;
    }
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    uint32_t step_len = (uint32_t)(mt_tick_len(s->host) * mt_rate_den(ip(s, P_RATE)) / mt_rate_num(ip(s, P_RATE)));
    int follow = s->host->time ? mt_running(s->host) : (int)s->ext;
    unsigned i, f, stepping;
    if (s->dirty)
        build(s);
    /* A frame where something can happen, then a jump to the next such frame: a gate's end,
     * or (on its own clock) the next step. The same as frame by frame, in the same order. */
    stepping = !follow && ip(s, P_MODE) != M_OFF && s->nheld;
    for (f = 0; f < frames; ) {
        uint32_t k;
        for (i = 0; i < s->non; )           /* gates that end now */
            if ((int32_t)(s->now - s->off_at[i]) >= 0) {
                emit(s, 0x80, s->on[i], 0);
                s->on[i] = s->on[--s->non];
                s->off_at[i] = s->off_at[s->non];
            } else
                i++;
        if (stepping) {                     /* (else the host's ticks step it: clock) */
            if (s->t == 0)
                play_step(s, step_len);
            if (++s->t >= step_len) {
                s->t = 0;
                s->step++;
            }
        }
        f++, s->now++;
        k = frames - f;                     /* frames with nothing in them, to skip */
        for (i = 0; i < s->non; i++) {
            int32_t d = (int32_t)(s->off_at[i] - s->now);
            if (d < (int32_t)k)
                k = d > 0 ? (uint32_t)d : 0;
        }
        if (stepping) {
            int32_t d = s->t == 0 ? 0 : (int32_t)step_len - 1 - (int32_t)s->t;
            if (d < (int32_t)k)
                k = d > 0 ? (uint32_t)d : 0;
            s->t += k;
        }
        f += k, s->now += k;
    }
}

/* The host's clock: 24 ticks a quarter note. */
static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    unsigned num = mt_rate_num(ip(s, P_RATE)), den = mt_rate_den(ip(s, P_RATE));
    if (!s->ext || ev == MOD_CLK_START) {   /* the first step on the next tick */
        s->ext = 1;
        s->acc = den - num;
        if (ev == MOD_CLK_START)
            s->step = s->pat = s->walk = 0;
    }
    if (ev == MOD_CLK_STOP) {
        all_off(s);
        s->acc = den - num;
        s->t = 0;                           /* stopped: on its own from the next step */
        if (s->host->time)
            s->step++;
        return;
    }
    if (ev != MOD_CLK_TICK)
        return;
    if (arg)
        s->tick_len = arg;
    if (s->host->time) {  /* the step from the song position */
        uint32_t p = s->host->time->pos;
        if (p && p * num / den == (p - 1) * num / den)
            return;                         /* not a step's first tick */
        s->step = p * num / den;
        if (s->dirty)
            build(s);
        if (ip(s, P_MODE) != M_OFF && s->nheld)
            play_step(s, s->tick_len * den / num);
        return;
    }
    s->acc += num;
    if (s->acc < den)
        return;
    s->acc -= den;
    if (s->dirty)
        build(s);
    if (ip(s, P_MODE) != M_OFF && s->nheld)
        play_step(s, s->tick_len * den / num);
    s->step++;
}

static int pos(void *mem, unsigned what)
{
    struct state *s = mem;
    int n = ip(s, what ? P_PSTEPS : P_RSTEPS);
    if (ip(s, P_MODE) == M_OFF || !s->nheld || what > 1 || n < 1)
        return -1;
    if (what)                               /* the pattern: the step last tried */
        return s->pat ? (int)((s->pat - 1) % (unsigned)n) : -1;
    return (int)(s->step % (unsigned)n);    /* the rhythm: the step playing */
}

static const char *label(unsigned i, float x)
{
    static const char *const modes[NMODES] = { "off", "up", "down", "u-d", "u-d+", "conv", "div", "played", "rand",
                                                "chord", "chordN" };
    static const char *const orders[NORDERS] = { "up", "down", "u-d", "u-d+", "conv", "div" };
    int v = (int)(x + 0.5f);
    if (i == P_RATE)
        return mt_rate_word((int)(x + (x < 0 ? -0.5f : 0.5f)));
    if (i == P_MODE && v >= 0 && v < NMODES)
        return modes[v];
    if (i == P_ORDER && v >= 0 && v < NORDERS)
        return orders[v];
    return 0;
}

/* The picture (2.3): both rings, every page; the outer the rhythm, the inner the pattern */
static const uint8_t page_view[3] = { MOD_VIEW_RINGS, MOD_VIEW_RINGS, MOD_VIEW_RINGS };
static int view(void *mem, unsigned page, struct mod_view *o)
{
    static const char *const modes[NMODES] = { "OFF", "UP", "DOWN", "UP-DOWN", "UP-DOWN+", "CONVERGE", "DIVERGE",
                                                "PLAYED", "RANDOM", "CHORD", "CHORD N" };
    struct state *s = mem;
    unsigned r, m = (unsigned)ip(s, P_MODE);
    (void)page;
    o->n = 2;
    for (r = 0; r < 2; r++) {
        int st = r ? P_PSTEPS : P_RSTEPS;
        o->u.ring[r].steps = (uint8_t)ip(s, st), o->u.ring[r].pulses = (uint8_t)ip(s, st + 1);
        o->u.ring[r].offset = (uint8_t)ip(s, st + 2), o->u.ring[r].pos = (int16_t)pos(s, r);
    }
    o->cap[0] = "RHYTHM", o->cap[1] = "PATTERN", o->cap[2] = m < NMODES ? modes[m] : "?";
    return mod_view_hash(o->u.ring, sizeof o->u.ring[0] * 2, m + 1);
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, pattern, time */
static const uint8_t page_map[3 * 4] = {
    0, 1, 2, 3,   /* mode, octaves, pat steps, pat beats */
    4, 5, 6, 7,   /* pat offset, rhy steps, rhy beats, rhy offset */
    8, 9, 10, 11,   /* rate, gate, notes, order */
};
static const char *const page_names[3] = { "play", "pattern", "time" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "euclid", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX, clock, label, 0,          /* MIDI FX too: its rhythm over a phrase's notes */
    "Euclidean arpeggiator: one even rhythm says when to play, another which held notes.",
    0, pos,
    0, 3, page_map, page_names,             /* voices; pages */
    0, 0, 0,                                /* grid */
    0,                                      /* status */
    0, 0, { 0 }, 0,                         /* cost, version, cost_m, pad */
    0, 0, 0, 0, 0, 0,                       /* save, load; picks; source, chop */
    page_view, view,
};
