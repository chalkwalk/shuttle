/* vary: a variation MIDI module (msdk/module.h), so a recorded loop moves without being recorded
 * again. Each note-on throws its dice: whether it plays (chance, and skip: every Nth note
 * dropped), whether it repeats (a ratchet: hits at a rate a beat, each a little softer, while
 * the key is held), an octave up or down, a softer velocity (soften). Free (loop off), the dice are new
 * each time; with a loop of N bars, while the transport plays, a note's dice come from its
 * place in the loop and the key, so the same variation comes round every N bars. A dropped
 * note's off is dropped with it; other messages pass through. SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

enum { P_CHANCE, P_SKIP, P_REPEAT, P_HITS, P_RATE, P_OCT, P_VEL, P_LOOP, NP };

static const struct mod_param params[NP] = {
    { "chance",   "%",   0, 100, 100, MOD_LIN },   /* a note plays */
    { "skip",     "",    0, 8, 0,     MOD_INT },   /* every Nth note dropped; 0, 1 off */
    { "repeat",   "%",   0, 100, 0,   MOD_LIN },   /* a note ratchets */
    { "hits",     "",    2, 8, 3,     MOD_INT },   /* a ratchet's notes, the first one included */
    { "rate",     "/bt", 2, 8, 4,     MOD_INT },   /* a ratchet's notes a beat */
    { "octave",   "%",   -100, 100, 0, MOD_LIN },  /* a note an octave up (or down, below 0) */
    { "soften",   "%",   0, 100, 0,   MOD_LIN },   /* how much softer a note may come */
    { "loop",     "bar", 0, 8, 0,     MOD_INT },   /* 0 free; else the dice repeat every N bars */
};

struct key {                                /* a key held, as it sounds */
    uint8_t out;                            /* the note sent + 1 (0: nothing: dropped, or up) */
    uint8_t vel, left;                      /* a ratchet's velocity and hits to come */
    uint32_t t;                             /* frames since its last hit */
};

struct state {
    const struct mod_host *host;
    float p[NP];
    struct key k[128];
    uint32_t rnd, count;
};

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static unsigned ip(const struct state *s, unsigned i) { return (unsigned)mod_round(s->p[i]); }

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i < NP)
        s->p[i] = x;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rnd = mod_seed(host) | 1;
    return host->midi_out != 0;
}

/* a 32-bit mix (lowbias32): the locked dice, from a note's place and key */
static uint32_t mix32(uint32_t x)
{
    x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
    return x;
}

/* die n of this note, 0-1 */
static float die(struct state *s, uint32_t place, unsigned key, unsigned n)
{
    uint32_t x;
    if (place) {
        x = mix32(place * 0x9E3779B9u ^ (key << 8) ^ n);
    } else {                                /* xorshift32 */
        x = s->rnd;
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        s->rnd = x;
    }
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void off(struct state *s, unsigned key)
{
    struct key *k = &s->k[key];
    if (k->out)
        emit(s, 0x80, k->out - 1u, 0);
    k->out = 0, k->left = 0;
}

static void on(struct state *s, unsigned key, unsigned vel)
{
    struct key *k = &s->k[key];
    const struct mod_time *tm = s->host->time;
    unsigned skip = ip(s, P_SKIP), loop = ip(s, P_LOOP);
    uint32_t place = 0;
    float oct = s->p[P_OCT] / 100.0f;
    int note = (int)key;
    off(s, key);                            /* struck again while sounding */
    s->count++;
    if (loop && tm && tm->running)          /* its tick in the loop, + 1 (0 is "free") */
        place = tm->pos % (loop * mt_ticks(s->host, MT_1BAR)) + 1u;
    if (skip > 1 && s->count % skip == 0)
        return;
    if (die(s, place, key, 0) * 100.0f >= s->p[P_CHANCE])
        return;
    if (die(s, place, key, 1) < (oct < 0 ? -oct : oct))
        note += oct < 0 ? -12 : 12;
    if (note < 0 || note > 127)
        note = (int)key;
    vel = (unsigned)((float)vel * (1.0f - s->p[P_VEL] / 100.0f * die(s, place, key, 2)) + 0.5f);
    vel = vel < 1 ? 1 : vel;
    emit(s, 0x90, (unsigned)note, vel);
    k->out = (uint8_t)(note + 1), k->vel = (uint8_t)vel, k->t = 0;
    k->left = die(s, place, key, 3) * 100.0f < s->p[P_REPEAT] ? (uint8_t)(ip(s, P_HITS) - 1u) : 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0;
    if (type == 0x90 && d2)
        on(s, d1 & 127, d2);
    else if (type == 0x80 || type == 0x90)
        off(s, d1 & 127);
    else
        emit(s, st, d1, d2);
}

/* the ratchets: each held key with hits to come strikes again every 1/rate of a beat */
static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    uint32_t gap = (uint32_t)(mt_tick_len(s->host) * 24.0f / (float)ip(s, P_RATE));
    unsigned i;
    for (i = 0; i < 128; i++) {
        struct key *k = &s->k[i];
        if (!k->left)
            continue;
        k->t += frames;
        if (k->t < gap)
            continue;
        k->t -= gap, k->left--;
        k->vel = (uint8_t)(k->vel * 0.85f + 0.5f);   /* each hit a little softer */
        k->vel = k->vel < 1 ? 1 : k->vel;
        emit(s, 0x80, k->out - 1u, 0);
        emit(s, 0x90, k->out - 1u, k->vel);
    }
}

/* a transport stop ends the ratchets (the notes sound on until their keys come up) */
static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    unsigned i;
    (void)arg;
    if (ev == MOD_CLK_STOP)
        for (i = 0; i < 128; i++)
            s->k[i].left = 0;
}

static const char *label(unsigned i, float x)
{
    if (i == P_SKIP && mod_round(x) < 2)
        return "off";
    if (i == P_LOOP && mod_round(x) == 0)
        return "free";
    return 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, feel */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* chance, skip, repeat, hits */
    5, 6, 4, 7,   /* octave, soften, rate, loop */
};
static const char *const page_names[2] = { "play", "feel" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "vary", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX, clock, label, 0,
    "Notes dropped, ratcheted, an octave off or softer by chance, free or the same each loop.",
    0, 0, 0,                                /* expr, pos, voices */
    2, page_map, page_names,
};
