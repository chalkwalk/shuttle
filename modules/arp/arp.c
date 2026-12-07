/* arp: an arpeggiator MIDI module (msdk/module.h). Held notes play one at a time, up,
 * down, up-down or in the order played, over 1-3 octaves, at the host's tempo: while the
 * transport plays, on the song position's grid (in phase with every other module); while
 * it is stopped, on its own from the first key. Other messages pass through. Off (mode
 * 0) passes everything. SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

#define MAXHELD         16

enum { P_MODE, P_DIV, P_OCT, P_GATE, NP };

static const struct mod_param params[NP] = {
    { "mode",   "",    0, 4, 1,     MOD_INT },  /* off, up, down, up-down, as played */
    { "steps",  "/bt", -2, 4, 4,    MOD_INT },  /* notes a beat; from 0 down, 1/2, 1/1, 2/1 */
    { "octaves", "",   1, 3, 1,     MOD_INT },
    { "gate",   "%",   10, 100, 50, MOD_LIN },
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t held[MAXHELD], vel[MAXHELD];    /* in the order played */
    uint8_t thru[128];                      /* keys played through while off: their offs still go */
    unsigned nheld, step, dir;
    unsigned t, playing;                    /* frames into the step, the note sounding (0 none) */
};

static int div_of(const struct state *s) { return (int)(s->p[P_DIV] + (s->p[P_DIV] < 0 ? -0.5f : 0.5f)); }

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void stop(struct state *s)
{
    if (s->playing)
        emit(s, 0x80, s->playing, 0);
    s->playing = 0;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    if (i == P_MODE && x < 0.5f)
        stop(s);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    return host->midi_out != 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned i;
    int on = (st & 0xF0) == 0x90 && d2, off = (st & 0xF0) == 0x80 || ((st & 0xF0) == 0x90 && !d2);
    if (s->p[P_MODE] < 0.5f || !(on || off)) {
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
        if (s->nheld == 0)
            s->step = 0, s->t = 0;          /* the first note starts the pattern at once */
        s->vel[s->nheld] = d2;
        s->held[s->nheld++] = d1;
    } else if (off && i < s->nheld) {
        for (; i + 1 < s->nheld; i++) {
            s->held[i] = s->held[i + 1];
            s->vel[i] = s->vel[i + 1];
        }
        s->nheld--;
        if (!s->nheld)
            stop(s);
    }
}

/* The note for step k of the pattern: index into the held notes sorted, or as played. */
static unsigned pick(struct state *s, unsigned k, unsigned *vel)
{
    uint8_t sorted[MAXHELD];
    unsigned n = s->nheld, oct = (unsigned)(s->p[P_OCT] + 0.5f), len = n * oct, i, j, idx;
    int mode = (int)(s->p[P_MODE] + 0.5f);
    for (i = 0; i < n; i++) {               /* insertion sort, low to high */
        uint8_t x = s->held[i];
        for (j = i; j > 0 && sorted[j - 1] > x; j--)
            sorted[j] = sorted[j - 1];
        sorted[j] = x;
    }
    if (mode == 3 && len > 1) {             /* up-down: 0 1 2 1 0 1 2 ... */
        unsigned period = 2 * len - 2;
        idx = k % period;
        if (idx >= len)
            idx = period - idx;
    } else
        idx = k % len;
    if (mode == 2)
        idx = len - 1 - idx;
    *vel = s->vel[0];
    if (mode == 4)
        return s->held[idx % n] + 12 * (idx / n);
    return sorted[idx % n] + 12 * (idx / n);
}

static void play(struct state *s, unsigned k)
{
    unsigned vel, note = pick(s, k, &vel);
    stop(s);
    if (note < 128) {
        emit(s, 0x90, note, vel);
        s->playing = note;
    }
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    unsigned step_len = (unsigned)(mt_tick_len(s->host) * mt_rate_den(div_of(s)) / mt_rate_num(div_of(s)));
    unsigned gate = (unsigned)(step_len * s->p[P_GATE] / 100.0f);
    int follow = mt_running(s->host);       /* the clock's ticks step it (clock) */
    if (s->p[P_MODE] < 0.5f || !s->nheld)
        return;
    if (!follow && s->t == 0)
        play(s, s->step++);
    s->t += frames;
    if (s->playing && s->t >= gate)
        stop(s);
    if (!follow && s->t >= step_len)
        s->t = 0;
}

/* the host's transport: a stop ends the note (held keys play on), a start begins the
 * pattern again */
static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    (void)arg;
    if (ev == MOD_CLK_STOP)
        stop(s), s->t = 0;
    else if (ev == MOD_CLK_START)
        s->step = 0, s->t = 0;
    else if (ev == MOD_CLK_TICK && mt_running(s->host)) {  /* a step's first tick on the grid */
        unsigned num = mt_rate_num(div_of(s)), den = mt_rate_den(div_of(s)), p = s->host->time->pos;
        if ((p && p * num / den == (p - 1) * num / den) || s->p[P_MODE] < 0.5f || !s->nheld)
            return;
        s->step = p * num / den;
        play(s, s->step++);
        s->t = 0;
    }
}

static const char *label(unsigned i, float x)
{
    return i == P_DIV ? mt_rate_word((int)(x + (x < 0 ? -0.5f : 0.5f))) : 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play */
static const uint8_t page_map[1 * 4] = {
    0, 1, 2, 3,   /* mode, steps, octaves, gate */
};
static const char *const page_names[1] = { "play" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "arp", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX, clock, label, 0,
    "Arpeggiator: the held notes one at a time, up, down, up-down or as played, over 1-3 octaves.",
    0, 0, 0,                                /* expr, pos, voices */
    1, page_map, page_names,
};
