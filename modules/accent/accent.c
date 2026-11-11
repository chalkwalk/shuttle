/* accent: a MIDI FX that makes velocity (msdk/module.h), for keys that have none: the panel's
 * send every note at 100. Each note-on is weighed by a few listeners, each its own depth, the
 * sum (-1 to 1) times amount and range moves the note's velocity up or down:
 *   metre   where the note falls: the bar's first beat strongest, then the half bar, the
 *           beats, the eighths, the sixteenths weakest (the transport must play)
 *   phrase  the melody's shape: high in the recent line louder, low softer, a leap's landing
 *           louder, a falling line fading
 *   human   a slow random walk, so it is never machine-even
 *   runs    how fast notes come: a fast run soft (ghost notes), a note after a gap strong
 *   hands   a key struck again and again goes strong, weak, strong, as a drummer's two hands
 *   chord   a note above all those held (the top voice) louder, below all (the bass) a little,
 *           between them (the inner voices) softer
 *   swell   a slow rise and fall over `bars` bars
 * The centre is the note's own velocity (keep 100 %: a velocity keyboard's playing kept, the
 * accents added to it) or `base` (keep 0: every note from base, what came in ignored), or
 * between. So with the panel's keys (all at 100) the accents are all there is; from a keyboard
 * with velocity they are added to the player's. Other messages pass through.
 * SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

enum { P_AMOUNT, P_METRE, P_PHRASE, P_HUMAN, P_RUNS, P_HANDS, P_CHORD, P_SWELL,
       P_KEEP, P_BASE, P_RANGE, P_BARS, NP };

static const struct mod_param params[NP] = {
    { "amount", "%",   0, 100, 60,  MOD_LIN },  /* all of it: 0 passes velocity as it came */
    { "metre",  "%",   0, 100, 70,  MOD_LIN },
    { "phrase", "%",   0, 100, 40,  MOD_LIN },
    { "human",  "%",   0, 100, 25,  MOD_LIN },
    { "runs",   "%",   0, 100, 40,  MOD_LIN },
    { "hands",  "%",   0, 100, 30,  MOD_LIN },
    { "chord",  "%",   0, 100, 30,  MOD_LIN },
    { "swell",  "%",   0, 100, 0,   MOD_LIN },
    { "keep",   "%",   0, 100, 100, MOD_LIN },  /* the incoming velocity's share of the centre */
    { "base",   "",    1, 127, 100, MOD_INT },  /* the centre for the rest (the panel's keys: 100) */
    { "range",  "",    0, 63, 40,   MOD_INT },  /* velocity steps up or down at amount 100 % */
    { "bars",   "bar", 1, 16, 4,    MOD_INT },  /* the swell's length */
};

#define HIST 8
#define CHORD_FRAMES 1440u                  /* 30 ms: notes this close are one chord */

struct state {
    const struct mod_host *host;
    float p[NP];
    uint32_t now, tick_at;                  /* frames; the frame of the last clock tick */
    int ticked;                             /* the host's ticks are coming */
    uint32_t held[4];                       /* the keys sounding, a bit each */
    uint8_t hist[HIST];                     /* the last notes' keys, the newest at nhist - 1 */
    unsigned nhist;
    uint32_t last_on;                       /* when the last note (or chord) started */
    int last_key, repeats;
    float last_run, walk;
    uint32_t rnd;
};

static unsigned ip(const struct state *s, unsigned i) { return (unsigned)mod_round(s->p[i]); }
static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static int held(const struct state *s, unsigned k) { return s->held[k >> 5] >> (k & 31) & 1u; }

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
    s->last_key = -1;
    s->last_on = 0;
    return host->midi_out != 0;
}

static float rnd(struct state *s)           /* xorshift32: -1 to 1 */
{
    uint32_t x = s->rnd;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    s->rnd = x;
    return (float)(x >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

/* frames a quarter note: the host's tempo (120 bpm if it has none) */
static float beat_frames(const struct state *s) { return mt_tick_len(s->host) * 24.0f; }

/* The song position now, in ticks with their fraction; -1 when the transport doesn't play. */
static float position(const struct state *s)
{
    const struct mod_time *tm = s->host->time;
    float frac;
    if (!tm || !tm->running)
        return -1.0f;
    frac = s->ticked ? (float)(s->now - s->tick_at) / mt_tick_len(s->host) : 0.0f;
    return (float)tm->pos + clampf(frac, 0.0f, 0.99f);
}

/* metre: the strongest place of the bar within reach of the note (a hand is a little early or
 * late: 2 ticks, about 20 ms at 120 bpm). In 6/8, 9/8, 12/8 the beat is three eighths. */
static float metre(const struct state *s, float t)
{
    const struct mod_time *tm = s->host->time;
    const unsigned unit = tm->unit == 8 ? 12u : 24u, beats = tm->meter ? tm->meter : 4u;
    const unsigned bar = beats * unit;
    const unsigned beat = tm->unit == 8 && beats % 3 == 0 ? 36u : 24u;
    static const float tol = 2.0f;
    struct { unsigned every; float w; } lv[5];
    unsigned n = 0, i;
    float x = t - (float)((unsigned)t / bar * bar);
    lv[n].every = bar, lv[n++].w = 1.0f;
    if (beats % 2 == 0 && bar / 2 % beat == 0 && bar / 2 != beat)
        lv[n].every = bar / 2, lv[n++].w = 0.55f;   /* beat 3 of 4/4 */
    lv[n].every = beat, lv[n++].w = 0.15f;
    lv[n].every = 12, lv[n++].w = -0.35f;          /* the eighths */
    lv[n].every = 6, lv[n++].w = -0.7f;            /* the sixteenths */
    for (i = 0; i < n; i++) {
        float e = (float)lv[i].every, d = x - (float)(unsigned)(x / e + 0.5f) * e;
        if (d < 0)
            d = -d;
        if (x > (float)bar - tol && lv[i].every == bar)
            return lv[i].w;                         /* just before the next bar: on it */
        if (d <= tol)
            return lv[i].w;
    }
    return -0.85f;                                  /* off every grid: a passing note */
}

/* phrase: where the key sits in the recent line, a leap's landing, a falling line */
static float phrase(const struct state *s, unsigned key)
{
    unsigned i, lo = 127, hi = 0, sum = 0, n = s->nhist < HIST ? s->nhist : HIST;
    float a, mean, half;
    if (n < 2)
        return 0.0f;
    for (i = 0; i < n; i++) {
        unsigned k = s->hist[i];
        sum += k, lo = k < lo ? k : lo, hi = k > hi ? k : hi;
    }
    mean = (float)sum / (float)n;
    half = (float)(hi - lo) * 0.5f;
    a = ((float)key - mean) / (half > 6.0f ? half : 6.0f) * 0.7f;
    {
        const int last = s->hist[n - 1], prev = s->hist[n - 2];
        const int leap = (int)key - last;
        if (leap >= 5 || leap <= -5)
            a += 0.4f;                              /* a leap lands with weight */
        if ((int)key < last && last < prev)
            a -= 0.2f;                              /* falling: fading */
    }
    return clampf(a, -1.0f, 1.0f);
}

/* runs: the time since the last onset, against an eighth note: a 32nd run soft, a gap strong */
static float runs(const struct state *s, uint32_t gap)
{
    const float x = (float)gap / (beat_frames(s) * 0.5f);
    float l = 0.0f, v = x;
    if (s->last_key < 0)
        return 0.6f;                                /* the first note: after silence */
    while (v < 1.0f && l > -4.0f)                   /* log2 by halvings (no libm) */
        v *= 2.0f, l -= 1.0f;
    while (v >= 2.0f && l < 4.0f)
        v *= 0.5f, l += 1.0f;
    l += v - 1.0f;
    return clampf(l * 0.6f, -1.0f, 1.0f);
}

/* chord: the top voice, the bass, the inner voices, against the keys held */
static float chord(const struct state *s, unsigned key)
{
    unsigned k, above = 0, below = 0;
    for (k = 0; k < 128; k++)
        if (k != key && held(s, k))
            above += k > key, below += k < key;
    if (!above && !below)
        return 0.0f;
    if (!above)
        return 0.7f;                                /* the top */
    if (!below)
        return 0.3f;                                /* the bass */
    return -0.5f;                                   /* inside */
}

static void on(struct state *s, unsigned key, unsigned vel)
{
    const float t = position(s);
    const uint32_t gap = s->now - s->last_on;
    const int same_chord = s->last_key >= 0 && gap < CHORD_FRAMES;
    float a = 0.0f, centre, keep = s->p[P_KEEP] / 100.0f;
    int v;

    if (t >= 0.0f)
        a += s->p[P_METRE] / 100.0f * metre(s, t);
    a += s->p[P_PHRASE] / 100.0f * phrase(s, key);
    s->walk = clampf(s->walk * 0.85f + rnd(s) * 0.35f, -1.0f, 1.0f);
    a += s->p[P_HUMAN] / 100.0f * s->walk;
    if (!same_chord)                                /* a chord's notes share their run */
        s->last_run = runs(s, gap);
    a += s->p[P_RUNS] / 100.0f * s->last_run;
    if ((int)key == s->last_key && gap < (uint32_t)(beat_frames(s) * 2.0f))
        s->repeats++;
    else if (!same_chord)
        s->repeats = 0;
    if (s->repeats)
        a += s->p[P_HANDS] / 100.0f * (s->repeats & 1 ? -0.8f : 0.5f);
    a += s->p[P_CHORD] / 100.0f * chord(s, key);
    if (s->p[P_SWELL] > 0.0f) {
        const float len = (float)ip(s, P_BARS) * (float)mt_ticks(s->host, MT_1BAR);
        float ph = t >= 0.0f && len > 0.0f ? t / len : (float)s->now / ((float)ip(s, P_BARS) * 4.0f * beat_frames(s));
        ph -= (float)(unsigned)ph;
        /* a sine from a parabola (no libm): up over the first half, down over the second */
        ph = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f;
        a += s->p[P_SWELL] / 100.0f * ph * (2.0f - (ph < 0 ? -ph : ph));
    }
    a = clampf(a, -1.0f, 1.0f);

    centre = keep * (float)vel + (1.0f - keep) * s->p[P_BASE];
    v = (int)(centre + a * s->p[P_AMOUNT] / 100.0f * s->p[P_RANGE] + 0.5f);
    v = v < 1 ? 1 : v > 127 ? 127 : v;
    s->host->midi_out(s->host->host_ctx, 0x90, key, (unsigned)v);

    s->held[key >> 5] |= 1u << (key & 31);
    if (!same_chord)
        s->last_on = s->now;
    s->last_key = (int)key;
    if (s->nhist == HIST) {
        unsigned i;
        for (i = 1; i < HIST; i++)
            s->hist[i - 1] = s->hist[i];
        s->nhist--;
    }
    s->hist[s->nhist++] = (uint8_t)key;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    const unsigned type = st & 0xF0, key = d1 & 127;
    if (type == 0x90 && d2) {
        on(s, key, d2);
        return;
    }
    if (type == 0x80 || type == 0x90)
        s->held[key >> 5] &= ~(1u << (key & 31));
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    s->now += frames;
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    (void)arg;
    if (ev == MOD_CLK_TICK)
        s->tick_at = s->now, s->ticked = 1;
}

static const char *label(unsigned i, float x)
{
    if (i == P_KEEP && mod_round(x) >= 100)
        return "add";                               /* the incoming velocity, the accents on it */
    if (i == P_KEEP && mod_round(x) <= 0)
        return "replace";
    if (i == P_AMOUNT && mod_round(x) <= 0)
        return "off";
    return 0;
}

static const uint8_t page_map[3 * 4] = {
    P_AMOUNT, P_METRE, P_PHRASE, P_HUMAN,
    P_RUNS, P_HANDS, P_CHORD, P_SWELL,
    P_KEEP, P_BASE, P_RANGE, P_BARS,
};
static const char *const page_names[3] = { "accent", "more", "centre" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "accent", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX, clock, label, 0,
    "Velocity from the music: the beat, the melody's shape, runs, repeats, chords, a swell, a human drift.",
    0, 0, 0,
    3, page_map, page_names,
};
