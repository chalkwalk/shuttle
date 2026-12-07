/* chord: a MIDI module (msdk/module.h) that makes each note a chord, for Shuttle's MIDI FX
 * slot (after a source) or the keys.
 *   - "shape": the same chord on every note (major, minor, 7th, sus4, ...);
 *   - "key": the chord of the key on that degree, thirds stacked in the scale (C major: C
 *     gives C-E-G, D gives D-F-A, B gives B-D-F), `notes` of them (2-5: a dyad to a 9th),
 *     the note first moved into the key if it isn't in it;
 * then turned up `inversion` times (the lowest note up an octave), spread (open: the
 * middle notes up an octave; wide: the top one too), and strummed (each note `strum` ms
 * after the one below; negative, downwards). A note's off ends the notes its on made,
 * whatever was changed in between; a note two chords share ends with the last of them.
 * SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

#define MAXN            5
#define MAXQ            64

enum { P_MODE, P_SHAPE, P_ROOT, P_BRIGHT, P_NOTES, P_INV, P_SPREAD, P_STRUM, NP };
enum { M_OFF, M_SHAPE, M_KEY };

static const struct mod_param params[NP] = {
    { "mode",      "",   0, 2, M_KEY,  MOD_INT },
    { "shape",     "",   0, 11, 0,     MOD_INT },
    { "root",      "",   -1, 11, -1,   MOD_INT },   /* the set's key, C .. B */
    { "bright",    "",   -1, 6, -1,    MOD_INT },   /* the set's, Lydian .. Locrian */
    { "notes",     "",   2, 5, 3,      MOD_INT },
    { "inversion", "",   0, 4, 0,      MOD_INT },
    { "spread",    "",   0, 2, 0,      MOD_INT },
    { "strum",     "ms", -100, 100, 0, MOD_LIN },
};

/* the shapes: semitones above the note, up to MAXN, 0-ended after the first */
static const signed char shapes[12][MAXN] = {
    { 0, 4, 7 }, { 0, 3, 7 }, { 0, 4, 7, 10 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 2, 7 },
    { 0, 5, 7 }, { 0, 7, 12 }, { 0, 4, 7, 9 }, { 0, 3, 6 }, { 0, 4, 8 }, { 0, 4, 7, 14 },
};
/* the words on the screen: a parameter cell holds six letters */
static const char *const shape_names[12] = { "maj", "min", "7", "m7", "maj7", "sus2", "sus4", "5", "6", "dim", "aug", "add9" };
static const char *const mode_names[3] = { "off", "shape", "key" };
static const char *const root_names[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char *const bright_names[7] = { "Lydian", "Ionian", "Mixo", "Dorian", "Aeol", "Phryg", "Locr" };
static const char *const spread_names[3] = { "close", "open", "wide" };

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t made[128][MAXN];                /* each note in: the notes its on made (+1, 0 none) */
    uint8_t count[128];                     /* each note out: the chords sounding it */
    struct { uint8_t st, note, vel, from; uint32_t at; } q[MAXQ];     /* strummed, waiting */
    unsigned nq;
    uint32_t now;
};

static int ival(const struct state *s, unsigned i)
{
    float x = s->p[i];
    return (int)(x + (x < 0 ? -0.5f : 0.5f));
}

static int pc12(int x) { return (x % 12 + 12) % 12; }

/* the key's notes: seven fifths up from the window's flat edge (as modules/scale) */
static unsigned key_mask(const struct state *s)
{
    int root = mt_key_root(s->host, s->p[P_ROOT]), bright = -mt_key_bright(s->host, s->p[P_BRIGHT]), e;
    unsigned m = 0;
    for (e = 0; e < 7; e++)
        m |= 1u << pc12(root + 7 * (bright + e));
    return m;
}

static int in_key(unsigned m, int n) { return m >> pc12(n) & 1; }

/* the chord on note n, low to high, into c; its size */
static unsigned chord(const struct state *s, int n, int *c)
{
    unsigned k = 0, i, j, inv = (unsigned)ival(s, P_INV), spread = (unsigned)ival(s, P_SPREAD);
    if (ival(s, P_MODE) == M_SHAPE) {
        const signed char *sh = shapes[ival(s, P_SHAPE) % 12];
        for (k = 0; k < MAXN && (k == 0 || sh[k]); k++)
            c[k] = n + sh[k];
    } else {
        unsigned m = key_mask(s), want = (unsigned)ival(s, P_NOTES);
        int x = n;
        while (!in_key(m, x))               /* into the key, downwards */
            x--;
        c[k++] = x;
        while (k < want) {                  /* every other note of the key */
            for (i = 0; i < 2; i++)
                while (!in_key(m, ++x))
                    ;
            c[k++] = x;
        }
    }
    for (i = 0; i < inv && k > 1; i++) {    /* the lowest up an octave, kept in order */
        int lo = c[0] + 12;
        for (j = 0; j + 1 < k; j++)
            c[j] = c[j + 1];
        c[k - 1] = lo;
        while (c[k - 1] <= c[k - 2])
            c[k - 1] += 12;
    }
    if (spread && k > 2) {
        for (i = 1; i + 1 < k; i += 2)      /* open: every other inner note up an octave */
            c[i] += 12;
        if (spread == 2)
            c[k - 1] += 12;
        for (i = 1; i < k; i++)             /* in order again */
            for (j = i; j > 0 && c[j - 1] > c[j]; j--) {
                int t = c[j];
                c[j] = c[j - 1], c[j - 1] = t;
            }
    }
    for (i = j = 0; i < k; i++)             /* in range, no repeats */
        if (c[i] >= 0 && c[i] <= 127 && (j == 0 || c[j - 1] != c[i]))
            c[j++] = c[i];
    return j;
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void sound(struct state *s, unsigned st, unsigned note, unsigned vel)
{
    if (s->count[note] < 255)
        s->count[note]++;
    emit(s, st, note, vel);
}

static void end(struct state *s, unsigned ch, unsigned note)
{
    if (s->count[note] && !--s->count[note])
        emit(s, 0x80 | ch, note, 0);
}

static void note_off(struct state *s, unsigned st, unsigned d1)
{
    unsigned i, k;
    if (!s->made[d1][0]) {
        emit(s, st, d1, 0);                 /* a note from before this module */
        return;
    }
    for (i = 0; i < s->nq; )                /* strummed notes not yet played: never */
        if (s->q[i].from == d1)
            s->q[i] = s->q[--s->nq];
        else
            i++;
    for (k = 0; k < MAXN && s->made[d1][k]; k++) {
        unsigned n = s->made[d1][k] - 1u;
        if (n < 128)
            end(s, st & 15, n);
        s->made[d1][k] = 0;
    }
}

static void all_off(struct state *s)
{
    unsigned i;
    for (i = 0; i < 128; i++) {
        if (s->count[i])
            emit(s, 0x80, i, 0);
        s->count[i] = 0, s->made[i][0] = 0;
    }
    s->nq = 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0, i, k;
    int on = type == 0x90 && d2, off = type == 0x80 || (type == 0x90 && !d2), c[MAXN + 2];
    float strum = s->p[P_STRUM];
    d1 &= 0x7F;
    if (!(on || off)) {
        if (type == 0xB0 && (d1 == 123 || d1 == 120))
            all_off(s);
        emit(s, st, d1, d2);
        return;
    }
    if (off) {
        note_off(s, st, d1);
        return;
    }
    if (s->made[d1][0])                     /* again without an off */
        note_off(s, 0x80 | (st & 15), d1);
    if (ival(s, P_MODE) == M_OFF)
        k = 1, c[0] = (int)d1;
    else
        k = chord(s, (int)d1, c);
    for (i = 0; i < k; i++) {
        unsigned at = (unsigned)((strum < 0 ? k - 1 - i : i) * (strum < 0 ? -strum : strum) * (MOD_RATE / 1000.0f));
        s->made[d1][i] = (uint8_t)(c[i] + 1);
        if (!at || s->nq >= MAXQ)
            sound(s, st, (unsigned)c[i], d2);
        else {
            s->q[s->nq].st = (uint8_t)st, s->q[s->nq].note = (uint8_t)c[i], s->q[s->nq].vel = (uint8_t)d2;
            s->q[s->nq].from = (uint8_t)d1, s->q[s->nq].at = s->now + at;
            s->nq++;
        }
    }
    if (i < MAXN)
        s->made[d1][i] = 0;
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    unsigned i, f;
    if (!s->nq) {                           /* nothing waiting: skip the frames */
        s->now += frames;
        return;
    }
    for (f = 0; f < frames; f++, s->now++)
        for (i = 0; i < s->nq; )
            if ((int32_t)(s->now - s->q[i].at) >= 0) {
                sound(s, s->q[i].st, s->q[i].note, s->q[i].vel);
                s->q[i] = s->q[--s->nq];
            } else
                i++;
}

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
    return host->midi_out != 0;
}

static const char *label(unsigned i, float x)
{
    int v = (int)(x + (x < 0 ? -0.5f : 0.5f));
    switch (i) {
    case P_MODE:   return v >= 0 && v <= 2 ? mode_names[v] : 0;
    case P_SHAPE:  return v >= 0 && v <= 11 ? shape_names[v] : 0;
    case P_ROOT:   return v < 0 ? "key" : v <= 11 ? root_names[v] : 0;
    case P_BRIGHT: return v < 0 ? "key" : v <= 6 ? bright_names[v] : 0;
    case P_SPREAD: return v >= 0 && v <= 2 ? spread_names[v] : 0;
    }
    return 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, voicing */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* mode, shape, root, bright */
    4, 5, 6, 7,   /* notes, inversion, spread, strum */
};
static const char *const page_names[2] = { "play", "voicing" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "chord", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX | MOD_F_MFX_ONLY, 0, label, 0,
    "Makes each note a chord: one shape on every note, or the key's own chord on each degree.",
    0, 0, 0,                                /* expr, pos, voices */
    2, page_map, page_names,
};
