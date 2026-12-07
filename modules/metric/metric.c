/* metric: accents and thinning by the place in the bar, a MIDI module (msdk/module.h), on the
 * metric model of chalkwalk-music (MetricGrid.h, AccentVel.h, Density.h; MIT, the same
 * author's). Each note-on is placed in the bar by the host's clock (to the nearest
 * sixteenth of a pulse's quarter), and that place has a weight: 1 for the downbeat, less
 * for each level of the bar's grouping it does not head (Lerdahl-Jackendoff: 4/4 is
 * [3,1,2,1], 6/8 [3,1,1,2,1,1], 7/8 3+2+2), the "&" above the "e" and "a".
 *   - density: the share of notes that play; musical: which go first, "unif" (any, by
 *     chance), "metric" (the weakest places first) or "mixed"; select: "scrub" (the same
 *     notes go each time round, `loop` bars long; it changes with the density) or "reroll"
 *     (a new choice each step, or each bar for mixed/metric). A note held back is held back
 *     with its note-off;
 *   - accent: how far the velocity follows the weight, about `centre` ("set") or about the
 *     note's own velocity ("mix"), or not at all ("off").
 * The bar is `meter` pulses of a quarter (/4) or an eighth (/8), or the patch's meter
 * ("patch", from the host's timeline, MOD_ABI 4: then the place is the song position's).
 * Without the host's clock it counts at 120 BPM.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "module.h"

#define MAXPULSES       32

enum { P_METER, P_UNIT, P_DENSITY, P_MUSICAL, P_SELECT, P_LOOP, P_ACCENT, P_VEL, P_CENTRE, NP };
enum { MU_UNIFORM, MU_MIXED, MU_METRIC };
enum { SE_SCRUB, SE_REROLL };
enum { V_OFF, V_SET, V_MIX };

static const struct mod_param params[NP] = {
    { "meter",   "",    0, 16, 0,     MOD_INT },  /* 0: the patch's */
    { "unit",    "",    0, 1, 0,      MOD_INT },
    { "density", "%",   1, 100, 100,  MOD_LIN },
    { "musical", "",    0, 2, MU_METRIC, MOD_INT },
    { "select",  "",    0, 1, SE_SCRUB, MOD_INT },
    { "loop",    "bar", 1, 8, 1,      MOD_INT },
    { "accent",  "%",   0, 100, 50,   MOD_LIN },
    { "velocity", "",   0, 2, V_MIX,  MOD_INT },
    { "centre",  "",    1, 127, 80,   MOD_INT },
};

struct state {
    const struct mod_host *host;
    float p[NP];
    int w[MAXPULSES];                       /* each pulse's hierarchy count (MetricGrid) */
    unsigned wn;                            /* the pulses w was made for */
    uint32_t count;                         /* clock ticks since start (24 a quarter) */
    uint32_t frames;                        /* without the host's clock: frames to the next tick */
    unsigned ext;                           /* the host's clock has been seen */
    uint32_t held_back[4];                  /* notes whose note-on was held back: drop their offs */
};

static int ip(const struct state *s, int i) { return (int)(s->p[i] + 0.5f); }

/* MetricGrid::splitSpan / assignWeights: n split into ordered groups (halves, thirds, then
 * front-loaded threes with no one left over); a pulse gains one at each level it heads */
static void assign(int *w, unsigned start, int len)
{
    int ch[8], nc = 0, rem, i;
    unsigned off = 0;
    w[start] += 1;
    if (len <= 1)
        return;
    if (len % 2 == 0)
        ch[0] = ch[1] = len / 2, nc = 2;
    else if (len % 3 == 0)
        ch[0] = ch[1] = ch[2] = len / 3, nc = 3;
    else {
        for (rem = len; rem > 4; rem -= 3)
            ch[nc++] = 3;
        if (rem == 4)
            ch[nc++] = 2, ch[nc++] = 2;
        else
            ch[nc++] = rem;
    }
    for (i = 0; i < nc; i++) {
        assign(w, start + off, ch[i]);
        off += (unsigned)ch[i];
    }
}

static void make_weights(struct state *s, unsigned n)
{
    unsigned i;
    if (n > MAXPULSES)
        n = MAXPULSES;
    if (n < 1)
        n = 1;
    for (i = 0; i < MAXPULSES; i++)
        s->w[i] = 0;
    assign(s->w, 0, (int)n);
    s->wn = n;
}

static const struct mod_time *htime(const struct state *s)
{
    return s->host->time;
}

/* the meter in use: its own, or the patch's (4/4 without a timeline); *eighths if of 8ths */
static unsigned meter(const struct state *s, int *eighths)
{
    const struct mod_time *t = htime(s);
    if (ip(s, P_METER) >= 1) {
        *eighths = ip(s, P_UNIT) != 0;
        return (unsigned)ip(s, P_METER);
    }
    *eighths = t && t->unit == 8;
    return t && t->meter ? t->meter : 4;
}

/* the weight (0..1) of sub-step k (of 4 a pulse) in the bar: MetricGrid::metricWeight */
static float weight(const struct state *s, unsigned k)
{
    unsigned n = s->wn, pulse = k / 4 % n, sub = k % 4;
    int top = s->w[0] + 2, c;
    if (top <= 1)
        return 1;
    if (sub == 0)
        c = s->w[pulse] + 2;
    else
        c = sub == 2 ? 2 : 1;               /* the "&" heads one more level than "e" and "a" */
    return (float)(c - 1) / (float)(top - 1);
}

/* AccentVel::accentVelocity */
static unsigned accent_velocity(int centre, float depth, float w)
{
    float swing = (float)(w >= 0.5f ? 127 - centre : centre - 1) * (2 * w - 1);
    float v = (float)centre + depth * swing;
    int r = (int)(v + 0.5f);
    return r < 1 ? 1 : r > 127 ? 127 : (unsigned)r;
}

/* Density's hashes (track 0) */
static uint32_t scrub_hash(uint32_t pos, uint32_t level)
{
    uint32_t h = pos * 0xc2b2ae35u;
    h ^= level * 0x27d4eb2fu;
    h ^= h >> 16, h *= 0x85ebca6bu, h ^= h >> 13, h *= 0xc2b2ae35u, h ^= h >> 16;
    return h;
}

static float reroll_step(uint32_t pos)
{
    uint32_t h = pos * 0x6c62272eu;
    h ^= h >> 16, h *= 0x45d9f3bu, h ^= h >> 16;
    return (float)(h % 10000u) / 10000.0f;
}

static float reroll_bar(uint32_t bar, uint32_t step)
{
    uint32_t h = bar * 0x1b873593u;
    h ^= step * 0xe654ab55u;
    h ^= h >> 16, h *= 0x45d9f3bu, h ^= h >> 16;
    return (float)(h % 10000u) / 10000.0f;
}

/* Density::densitySurvives for sub-step k of bar `bar` (step = k in the bar) */
static int survives(const struct state *s, uint32_t bar, unsigned k, unsigned steps)
{
    float eff = s->p[P_DENSITY] / 100.0f, m, w, p, r;
    int mu = ip(s, P_MUSICAL);
    if (eff < 0.01f)
        eff = 0.01f;
    if (eff > 1)
        eff = 1;
    m = mu == MU_UNIFORM ? 0 : mu == MU_MIXED ? 0.5f : 1;
    w = m > 0 ? weight(s, k) : 1;
    p = eff + 0.9f * m * (2 * w - 1) * (1 - eff);
    p = p < 0.01f ? 0.01f : p > 1 ? 1 : p;
    if (ip(s, P_SELECT) == SE_SCRUB) {
        uint32_t pos = bar % (uint32_t)ip(s, P_LOOP) * steps + k;
        r = (float)(scrub_hash(pos, (uint32_t)(eff * 100 + 0.5f)) % 10000u) / 10000.0f;
    } else
        r = mu == MU_UNIFORM ? reroll_step(bar * steps + k) : reroll_bar(bar, k);
    return r < p;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    make_weights(s, 4);
    return host->midi_out != 0;
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0;
    uint32_t bit = 1u << (d1 & 31), *hb = &s->held_back[d1 >> 5 & 3];
    if (type == 0x90 && d2) {
        /* the place: ticks to the nearest sub-step (a pulse's quarter), either side of the
         * tick the note came with (the source may have its tick before or after this) */
        int eighths;
        unsigned n = meter(s, &eighths), sub = eighths ? 3 : 6, steps;
        uint32_t k, bar, count = htime(s) ? htime(s)->pos : s->count;
        if (n != s->wn)
            make_weights(s, n);
        steps = 4 * s->wn;
        k = (count + sub / 2) / sub, bar = k / steps;
        k %= steps;
        if (!survives(s, bar, (unsigned)k, steps)) {
            *hb |= bit;
            return;
        }
        *hb &= ~bit;
        if (ip(s, P_VEL) != V_OFF)
            d2 = accent_velocity(ip(s, P_VEL) == V_SET ? ip(s, P_CENTRE) : (int)d2, s->p[P_ACCENT] / 100.0f,
                                 weight(s, (unsigned)k));
    } else if ((type == 0x80 || type == 0x90) && *hb & bit) {
        *hb &= ~bit;                        /* its note-on was held back */
        return;
    } else if (type == 0xB0 && (d1 == 123 || d1 == 120))
        s->held_back[0] = s->held_back[1] = s->held_back[2] = s->held_back[3] = 0;
    emit(s, st, d1, d2);
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    if (s->ext)
        return;
    s->frames += frames;                    /* 120 BPM: 1000 frames a tick */
    for (; s->frames >= 1000; s->frames -= 1000)
        s->count++;
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    (void)arg;
    s->ext = 1;
    if (ev == MOD_CLK_START)
        s->count = 0;
    else if (ev == MOD_CLK_TICK)
        s->count++;
}

static const char *label(unsigned i, float x)
{
    static const char *const unit[] = { "/4", "/8" }, *const mu[] = { "unif", "mixed", "metric" },
        *const se[] = { "scrub", "reroll" }, *const vel[] = { "off", "set", "mix" };
    int v = (int)(x + 0.5f);
    if (i == P_METER && v == 0)
        return "patch";
    if (i == P_UNIT && v >= 0 && v <= 1)
        return unit[v];
    if (i == P_MUSICAL && v >= 0 && v <= 2)
        return mu[v];
    if (i == P_SELECT && v >= 0 && v <= 1)
        return se[v];
    if (i == P_VEL && v >= 0 && v <= 2)
        return vel[v];
    return 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, feel, time */
static const uint8_t page_map[3 * 4] = {
    0, 1, 2, 3,   /* meter, unit, density, musical */
    6, 7, 8, MOD_PAGE_NONE,   /* accent, velocity, centre */
    4, 5, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* select, loop */
};
static const char *const page_names[3] = { "play", "feel", "time" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "metric", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX | MOD_F_MFX_ONLY, clock, label, 0,
    "Notes by their place in the bar: strong beats louder, weak ones dropped.",
    0, 0, 0,                                /* expr, pos, voices */
    3, page_map, page_names,
};
