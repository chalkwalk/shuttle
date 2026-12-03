/* lanes: Euclidean drum lanes, a MIDI source (msdk/module.h). Up to five lanes, each a note
 * (a drum of the kit after it: drums', wavedrum's keys) with its own Euclidean rhythm:
 * steps, beats and an offset, so the lanes can be of different lengths and drift against each
 * other (5 against 16). Each also has a velocity and a chance a beat plays (variation from
 * the lane, not a lock on a step: the user, no parameter locks). euclid's rings are a rhythm
 * against a melody; a kit is several rhythms at once, so Shuttle draws these as rows of dots,
 * a lane a row, the step each is on marked (the user, 2026-11-20).
 * E(k, n) as euclid's (chalkwalk-music's): an onset at step i iff ((i - offset) k) mod n < k,
 * so step 0 is a beat and the offset rotates forward.
 * It plays while the host's transport runs, from the song position (each 24/rate ticks a step),
 * so it keeps to the bar, plays on in place after a pause, and is swung with its track. With no
 * timeline (a test's host): its clock events. The keys pass straight through: a drum played
 * over the lanes. Its pages are pick pages: encoder 1 chooses the lane (or all of them), 2-4 set
 * it; the lane chosen is the same on both (wavedrum's way, the user 2026-11-19), and a state or
 * scene leaves it (MOD_P_NO_STATE).
 * SPDX-License-Identifier: MIT */
#include <string.h>
#include "module.h"
#include "modtime.h"
#include "modview.h"

#define NL              5                   /* lanes */
#define MAXON           16
enum { K_NOTE, K_STEPS, K_BEATS, K_OFF, K_VEL, K_CHANCE, NK };
#define P_L(l, k)       ((l) * NK + (k))
enum { P_RATE = NL * NK, P_GATE, P_ACCENT, P_SR, P_SN, NP };

#define LANE(n, note, steps, beats, off, vel) \
    { n " note",   "",  0, 127, note, MOD_INT }, \
    { n " steps",  "",  1, 32, steps, MOD_INT }, \
    { n " beats",  "",  0, 32, beats, MOD_INT }, \
    { n " offset", "",  0, 31, off, MOD_INT }, \
    { n " vel",    "",  1, 127, vel, MOD_INT }, \
    { n " chance", "%", 0, 100, 100, MOD_LIN }

/* A kit to start from: four on the floor, the backbeat, off-beat hats; a clap and an open hat
 * there but silent (no beats) till given some. The notes are the kits' C, D, F#, D#, A#. */
static const struct mod_param params[NP] = {
    LANE("1", 36, 16, 4, 0, 110),
    LANE("2", 38, 16, 2, 4, 100),
    LANE("3", 42, 16, 4, 2, 80),
    LANE("4", 39, 16, 0, 0, 100),
    LANE("5", 46, 16, 0, 2, 90),
    { "rate",   "/bt", -2, 8, 4, MOD_INT },     /* steps a beat (euclid's): 4, sixteenths */
    { "gate",   "%",   5, 100, 50, MOD_LIN },   /* of a step */
    { "accent", "%",   0, 100, 20, MOD_LIN },   /* louder on a lane's first beat of its round */
    { "rhythm of", "", 0, NL, 0, MOD_INT, MOD_P_NO_STATE },    /* the pick pages' choosers: */
    { "note of",   "", 0, NL, 0, MOD_INT, MOD_P_NO_STATE },    /* a lane, or NL all of them */
};
#undef LANE

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t thru[128];                      /* keys sounding through: their offs go too */
    uint8_t on[MAXON];                      /* lane notes sounding, and when they end */
    uint32_t off_at[MAXON];
    unsigned non;
    uint32_t now, rng;
    int step;                               /* the step playing, -1 stopped */
    unsigned ext, acc, nstep;               /* no timeline: the host's ticks, counted */
    uint32_t tick_len;
};

static int ip(const struct state *s, int i) { return (int)(s->p[i] + (s->p[i] < 0 ? -0.5f : 0.5f)); }

/* E(k, n) at step pos: 0 none, 1 a beat, 2 the round's first beat (the accent) */
static int hit(int pos, int steps, int beats, int offset)
{
    int i;
    if (steps <= 0 || beats <= 0)
        return 0;
    if (beats > steps)
        beats = steps;
    i = (pos - offset) % steps;
    if (i < 0)
        i += steps;
    return (i * beats) % steps < beats ? (i == 0 ? 2 : 1) : 0;
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void lanes_off(struct state *s)
{
    unsigned i;
    for (i = 0; i < s->non; i++)
        emit(s, 0x80, s->on[i], 0);
    s->non = 0;
}

static void param_tell(struct state *s, unsigned i)
{
    if (s->host->param_out)
        s->host->param_out(s->host->host_ctx, i, s->p[i]);
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    unsigned l;
    if (i >= NP)
        return;
    s->p[i] = x;
    if (i == P_SR || i == P_SN) {           /* one lane chosen for both pages */
        unsigned o = i == P_SR ? P_SN : P_SR;
        if (s->p[o] != x)
            s->p[o] = x, param_tell(s, o);
        return;
    }
    for (l = 0; l < NL; l++) {              /* beats at most the steps, an offset below them */
        int n = ip(s, P_L(l, K_STEPS));
        if (ip(s, P_L(l, K_BEATS)) > n)
            s->p[P_L(l, K_BEATS)] = (float)n, param_tell(s, P_L(l, K_BEATS));
        if (ip(s, P_L(l, K_OFF)) >= n)
            s->p[P_L(l, K_OFF)] = (float)(n - 1), param_tell(s, P_L(l, K_OFF));
    }
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x9E3779B9u ^ mod_seed(host);
    s->step = -1;
    return host->midi_out != 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0;
    if (type == 0x90 || type == 0x80)       /* (its offs, whatever came between) */
        s->thru[d1 & 127] = (uint8_t)(type == 0x90 && d2);
    emit(s, st, d1, d2);
}

/* Step `step`: each lane on a beat plays its note (its chance), till the gate */
static void play_step(struct state *s, int step, uint32_t step_len)
{
    unsigned l, i;
    uint32_t len = (uint32_t)((float)step_len * s->p[P_GATE] / 100.0f);
    s->step = step;
    if (len < 1)
        len = 1;
    for (l = 0; l < NL; l++) {
        int h = hit(step, ip(s, P_L(l, K_STEPS)), ip(s, P_L(l, K_BEATS)), ip(s, P_L(l, K_OFF)));
        unsigned note = (unsigned)ip(s, P_L(l, K_NOTE)) & 127, vel;
        float v;
        if (!h)
            continue;
        s->rng = s->rng * 1664525u + 1013904223u;
        if ((float)(s->rng >> 8) * (100.0f / 16777216.0f) >= s->p[P_L(l, K_CHANCE)])
            continue;
        v = s->p[P_L(l, K_VEL)] * (h == 2 ? 1.0f + s->p[P_ACCENT] / 100.0f : 1.0f);
        vel = v > 127 ? 127 : v < 1 ? 1 : (unsigned)(v + 0.5f);
        for (i = 0; i < s->non && s->on[i] != note; i++)
            ;
        if (i < s->non) {                   /* still sounding (two lanes, or a long gate): again */
            emit(s, 0x80, note, 0);
            s->on[i] = s->on[--s->non], s->off_at[i] = s->off_at[s->non];
        }
        if (s->non < MAXON) {
            emit(s, 0x90, note, vel);
            s->on[s->non] = (uint8_t)note, s->off_at[s->non++] = s->now + len;
        }
    }
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    unsigned i;
    uint32_t end = s->now + frames;
    while (s->non) {                        /* the gates that end in this stretch, in order */
        unsigned first = 0;
        for (i = 1; i < s->non; i++)
            if ((int32_t)(s->off_at[i] - s->off_at[first]) < 0)
                first = i;
        if ((int32_t)(s->off_at[first] - end) > 0)
            break;
        emit(s, 0x80, s->on[first], 0);
        s->on[first] = s->on[--s->non], s->off_at[first] = s->off_at[s->non];
    }
    s->now = end;
}

/* The host's clock: 24 ticks a quarter note */
static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    unsigned num = mt_rate_num(ip(s, P_RATE)), den = mt_rate_den(ip(s, P_RATE));
    if (ev == MOD_CLK_START)
        s->acc = den - num, s->nstep = 0;
    if (ev == MOD_CLK_STOP) {
        lanes_off(s);
        s->step = -1, s->ext = 0;
        return;
    }
    if (ev != MOD_CLK_TICK)
        return;
    if (arg)
        s->tick_len = arg;
    if (s->host->time) {                    /* the step from the song position */
        uint32_t p = s->host->time->pos;
        if (p && p * num / den == (p - 1) * num / den)
            return;                         /* not a step's first tick */
        play_step(s, (int)(p * num / den), s->tick_len * den / num);
        return;
    }
    if (!s->ext)
        s->ext = 1, s->acc = den - num;
    s->acc += num;
    if (s->acc < den)
        return;
    s->acc -= den;
    play_step(s, (int)s->nstep++, s->tick_len * den / num);
}

/* Where lane `what` is: its step in its own round, as it plays (Shuttle's rows) */
static int pos(void *mem, unsigned what)
{
    struct state *s = mem;
    int n;
    if (what >= NL || s->step < 0)
        return -1;
    n = ip(s, P_L(what, K_STEPS));
    return n > 0 ? s->step % n : -1;
}

static const char *label(unsigned i, float x)
{
    static const char *const lanes[NL + 1] = { "lane 1", "lane 2", "lane 3", "lane 4", "lane 5", "all" };
    static const char *const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static char s[8];
    int v = (int)(x + (x < 0 ? -0.5f : 0.5f));
    if (i == P_SR || i == P_SN)
        return v >= 0 && v <= NL ? lanes[v] : 0;
    if (i == P_RATE)
        return mt_rate_word(v);
    if (i < NL * NK && i % NK == K_NOTE && v >= 0 && v < 128) {
        int o = v / 12 - 1;                 /* Shuttle's names (48 = C3): the kits' kick, 36, is C2; -1 .. 9 */
        char *e;
        strcpy(s, names[v % 12]);
        e = s + strlen(s);
        if (o < 0)
            *e++ = '-', o = -o;
        *e++ = (char)('0' + o), *e = 0;
        return s;
    }
    return 0;
}

#define TRIO(l, a, b, c)    P_L(l, a), P_L(l, b), P_L(l, c)
#define ALL3                MOD_PICK_ALL, MOD_PICK_ALL, MOD_PICK_ALL
static const uint8_t rhythm_map[3 * (NL + 1)] = {
    TRIO(0, K_STEPS, K_BEATS, K_OFF), TRIO(1, K_STEPS, K_BEATS, K_OFF), TRIO(2, K_STEPS, K_BEATS, K_OFF),
    TRIO(3, K_STEPS, K_BEATS, K_OFF), TRIO(4, K_STEPS, K_BEATS, K_OFF), ALL3 };
static const uint8_t note_map[3 * (NL + 1)] = {
    TRIO(0, K_NOTE, K_VEL, K_CHANCE), TRIO(1, K_NOTE, K_VEL, K_CHANCE), TRIO(2, K_NOTE, K_VEL, K_CHANCE),
    TRIO(3, K_NOTE, K_VEL, K_CHANCE), TRIO(4, K_NOTE, K_VEL, K_CHANCE), ALL3 };
static const uint8_t page_map[3 * 4] = {
    P_SR, P_L(0, K_STEPS), P_L(0, K_BEATS), P_L(0, K_OFF),
    P_SN, P_L(0, K_NOTE), P_L(0, K_VEL), P_L(0, K_CHANCE),
    P_RATE, P_GATE, P_ACCENT, MOD_PAGE_NONE,
};
static const char *const page_names[3] = { "rhythm", "notes", "play" };
static const struct mod_pick picks[2] = {
    { 0, P_SR, NL + 1, 1, rhythm_map, 0, 0 },
    { 1, P_SN, NL + 1, 1, note_map, 0, 0 },
};
#undef TRIO
#undef ALL3

/* The picture (2.3): the lanes as rows, every page; the lane the pick pages have chosen lit */
static const uint8_t page_view[3] = { MOD_VIEW_LANES, MOD_VIEW_LANES, MOD_VIEW_LANES };
static int view(void *mem, unsigned page, struct mod_view *o)
{
    struct state *s = mem;
    unsigned l, lit = (unsigned)ip(s, P_SR);
    (void)page;
    o->n = NL, o->lit = (uint8_t)(lit >= NL ? 255 : lit);
    for (l = 0; l < NL; l++) {
        int note = ip(s, P_L(l, K_NOTE));
        o->u.ring[l].steps = (uint8_t)ip(s, P_L(l, K_STEPS)), o->u.ring[l].pulses = (uint8_t)ip(s, P_L(l, K_BEATS));
        o->u.ring[l].offset = (uint8_t)ip(s, P_L(l, K_OFF));
        o->u.ring[l].note = (uint8_t)(note < 0 ? 0 : note > 127 ? 127 : note);
        o->u.ring[l].pos = (int16_t)pos(s, l);
    }
    return mod_view_hash(o->u.ring, sizeof o->u.ring, lit + 1);
}

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "lanes", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, 0, clock, label, 0,
    "Euclidean drum lanes: up to five, each a note with its own steps, beats and offset.",
    0, pos, 0,
    3, page_map, page_names,
    0, 0, 0,
    0, 0,
    0, { 0, 0, 0, 0, 0 }, 0, 0, 0,
    2, picks,
    0, 0,                                   /* source, chop */
    page_view, view,
};
