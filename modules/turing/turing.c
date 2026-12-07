/* turing: a looping random sequencer MIDI module (msdk/module.h), after the idea of the
 * Turing Machine (a shift register that loops, its bits sometimes flipped as they come
 * round). While notes are held it plays one note a step:
 *   - a register of `length` bits turns one place a step; the bit coming round is flipped
 *     with the chance `change` (0 %: the loop repeats for ever; 50 %: all random; 100 %:
 *     it repeats inverted, a loop twice as long);
 *   - the register's low byte picks the note: in "held" mode one of the held notes over
 *     `range` octaves, in "free" mode any semitone over `range` octaves up from the lowest
 *     held (the scale module after it in MIDI FX keeps it in a key);
 *   - its high byte against `density` says whether the step plays at all, so the rhythm
 *     loops with the notes; another byte gives the velocity, by `accent`.
 * It keeps the host's tempo, as euclid: on its own at that tempo while the transport is
 * stopped, on the song position's grid while it plays (with the host's timeline). `stopped`
 * says what it does while the transport stands: plays on by itself, or waits with it.
 * SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

#define MAXHELD         16

enum { P_MODE, P_LENGTH, P_CHANGE, P_RANGE, P_DENSITY, P_ACCENT, P_RATE, P_GATE, P_STOPPED, NP };
enum { M_OFF, M_HELD, M_FREE };

static const struct mod_param params[NP] = {
    { "mode",    "",    0, 2, M_HELD, MOD_INT },
    { "length",  "",    2, 16, 8,     MOD_INT },
    { "change",  "%",   0, 100, 10,   MOD_LIN },
    { "range",   "oct", 1, 4, 2,      MOD_INT },
    { "density", "%",   0, 100, 75,   MOD_LIN },
    { "accent",  "%",   0, 100, 40,   MOD_LIN },
    { "rate",    "/bt", -2, 8, 4,     MOD_INT },     /* steps a beat; from 0 down, 1/2, 1/1, 2/1 */
    { "gate",    "%",   5, 100, 60,   MOD_LIN },
    { "stopped", "",    0, 1, 0,      MOD_INT },     /* plays, waits */
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t held[MAXHELD], vel[MAXHELD];
    uint8_t thru[128];                      /* keys played through while off: their offs still go */
    unsigned nheld;
    uint32_t reg, rng;
    unsigned playing;                       /* the note sounding + 1, 0 none */
    uint32_t t, gate_left;                  /* frames into the step; until the note ends */
    unsigned ext, acc;                      /* following the host's clock; ticks in rate units */
    uint32_t tick_len;
};

static int ip(const struct state *s, int i) { return (int)(s->p[i] + (s->p[i] < 0 ? -0.5f : 0.5f)); }

static uint32_t rnd(struct state *s)        /* xorshift32 */
{
    uint32_t x = s->rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return s->rng = x;
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void stop(struct state *s)
{
    if (s->playing)
        emit(s, 0x80, s->playing - 1, 0);
    s->playing = 0;
}

/* turn the register one place: the bit coming round, flipped by chance */
static void turn(struct state *s)
{
    unsigned len = (unsigned)ip(s, P_LENGTH), bit;
    uint32_t mask = (1u << len) - 1;
    bit = s->reg >> (len - 1) & 1;
    if ((rnd(s) >> 8) % 10000u < (uint32_t)(s->p[P_CHANGE] * 100.0f))
        bit ^= 1;
    s->reg = ((s->reg << 1) | bit) & mask;
}

/* the register read as `len` bits repeated to fill 24: the bytes stay a loop */
static uint32_t word(const struct state *s)
{
    unsigned len = (unsigned)ip(s, P_LENGTH), i;
    uint32_t w = 0;
    for (i = 0; i < 24; i++)
        w |= (s->reg >> (i % len) & 1) << i;
    return w;
}

static void play_step(struct state *s, uint32_t step_len)
{
    uint32_t w, lo, hi, v;
    unsigned note, range = (unsigned)ip(s, P_RANGE), vel;
    stop(s);
    turn(s);
    if (ip(s, P_MODE) == M_OFF || !s->nheld)
        return;
    w = word(s), lo = w & 0xFF, hi = w >> 8 & 0xFF, v = w >> 4 & 0xFF;
    if (hi * 100u >= (uint32_t)(s->p[P_DENSITY] * 256.0f))
        return;                             /* a rest */
    if (ip(s, P_MODE) == M_HELD) {
        uint8_t sorted[MAXHELD];
        unsigned i, j, n = s->nheld, k;
        for (i = 0; i < n; i++) {
            uint8_t x = s->held[i];
            for (j = i; j > 0 && sorted[j - 1] > x; j--)
                sorted[j] = sorted[j - 1];
            sorted[j] = x;
        }
        k = lo * n * range / 256;
        note = sorted[k % n] + 12 * (k / n);
    } else {
        unsigned low = s->held[0], i;
        for (i = 1; i < s->nheld; i++)
            if (s->held[i] < low)
                low = s->held[i];
        note = low + lo * (12 * range + 1) / 256;
    }
    if (note > 127)
        note = 127;
    vel = s->vel[0];
    vel = (unsigned)(vel * (1.0f - s->p[P_ACCENT] / 100.0f * (1.0f - (float)v / 255.0f)) + 0.5f);
    emit(s, 0x90, note, vel ? vel : 1);
    s->playing = note + 1;
    s->gate_left = (uint32_t)(step_len * s->p[P_GATE] / 100.0f);
    if (!s->gate_left)
        s->gate_left = 1;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    if (i == P_MODE && ip(s, P_MODE) == M_OFF)
        stop(s);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->rng = 0x9E3779B9u ^ mod_seed(host);
    if (!s->rng)
        s->rng = 1;
    s->reg = rnd(s);                        /* a random loop to start */
    return host->midi_out != 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0, i;
    int on = type == 0x90 && d2, off = type == 0x80 || (type == 0x90 && !d2);
    if (ip(s, P_MODE) == M_OFF || !(on || off)) {
        if (type == 0xB0 && (d1 == 123 || d1 == 120))
            s->nheld = 0, stop(s);
        if (on || off)
            s->thru[d1 & 127] = (uint8_t)on;
        emit(s, st, d1, d2);
        return;
    }
    if (off && s->thru[d1 & 127])           /* begun with the mode off: ended all the same */
        s->thru[d1 & 127] = 0, emit(s, st, d1, d2);
    for (i = 0; i < s->nheld && s->held[i] != d1; i++)
        ;
    if (on && i == s->nheld && s->nheld < MAXHELD) {
        if (!s->nheld)
            s->t = 0;                       /* the first note starts at once */
        s->vel[s->nheld] = (uint8_t)d2;
        s->held[s->nheld++] = (uint8_t)d1;
    } else if (off && i < s->nheld) {
        for (; i + 1 < s->nheld; i++)
            s->held[i] = s->held[i + 1], s->vel[i] = s->vel[i + 1];
        if (!--s->nheld)
            stop(s);
    }
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    uint32_t step_len = (uint32_t)(mt_tick_len(s->host) * mt_rate_den(ip(s, P_RATE)) / mt_rate_num(ip(s, P_RATE)));
    int follow = s->host->time ? mt_running(s->host) : (int)s->ext;
    unsigned f;
    if (!(s->playing && s->gate_left) && (follow || ip(s, P_MODE) == M_OFF || !s->nheld || ip(s, P_STOPPED)))
        return;                             /* nothing can happen in these frames */
    for (f = 0; f < frames; f++) {
        if (s->playing && s->gate_left && !--s->gate_left)
            stop(s);
        if (follow || ip(s, P_MODE) == M_OFF || !s->nheld || ip(s, P_STOPPED))
            continue;
        if (s->t == 0)
            play_step(s, step_len);
        if (++s->t >= step_len)
            s->t = 0;
    }
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    unsigned num = mt_rate_num(ip(s, P_RATE)), den = mt_rate_den(ip(s, P_RATE));
    if (!s->ext || ev == MOD_CLK_START) {
        s->ext = 1;
        s->acc = den - num;
    }
    if (ev == MOD_CLK_STOP) {
        stop(s);
        s->acc = den - num;
        s->t = 1;                           /* stopped: on its own, from the next step */
        return;
    }
    if (ev != MOD_CLK_TICK)
        return;
    if (arg)
        s->tick_len = arg;
    if (s->host->time) {  /* steps on the song position's grid */
        uint32_t p = s->host->time->pos;
        if (p && p * num / den == (p - 1) * num / den)
            return;
    } else {
        s->acc += num;
        if (s->acc < den)
            return;
        s->acc -= den;
    }
    if (ip(s, P_MODE) != M_OFF && s->nheld)
        play_step(s, s->tick_len * den / num);
}

static const char *label(unsigned i, float x)
{
    static const char *const modes[] = { "off", "held", "free" };
    int v = (int)(x + 0.5f);
    if (i == P_RATE)
        return mt_rate_word((int)(x + (x < 0 ? -0.5f : 0.5f)));
    if (i == P_MODE && v >= 0 && v <= 2)
        return modes[v];
    if (i == P_STOPPED)
        return v ? "waits" : "plays";
    if (i == P_CHANGE && x < 0.5f)
        return "locked";
    if (i == P_CHANGE && x > 99.5f)
        return "invert";
    return 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, feel, time */
static const uint8_t page_map[3 * 4] = {
    0, 1, 2, 3,   /* mode, length, change, range */
    4, 5, 7, MOD_PAGE_NONE,   /* density, accent, gate */
    6, 8, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* rate, stopped */
};
static const char *const page_names[3] = { "play", "feel", "time" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "turing", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, 0, clock, label, 0,
    "Looping random notes from the held keys; change sets how often the loop mutates.",
    0, 0, 0,                                /* expr, pos, voices */
    3, page_map, page_names,
};
