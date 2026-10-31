/* melody: a melody (and chord) generator MIDI module (msdk/module.h), for Shuttle's SOURCE
 * slot. On the host's timeline it plays a line, one step a `rate`, in a key:
 *   - a phrase shape (contour: a random walk, rising, falling, an arch or a wave over the
 *     phrase) says where the line wants to be, round `centre` within `range`;
 *   - the place in the bar says which notes may play there: on the downbeat only chord
 *     tones (with a chord) or the tonic and its nearest fifths, on the beats notes in the
 *     key, between them colour too;
 *   - of those, the note that best serves the shape and the note before wins: steps are
 *     free, thirds cheap, fourths, fifths and octaves idiomatic, tritones, sixths and
 *     sevenths dear (`smooth` weighs that against the shape); after a leap the line turns
 *     back, after a step it carries on; a repeat costs unless the chord moved under it;
 *   - `density` rests some of the weak steps; the velocity follows the place in the bar.
 * The chord is a progression of the key's own chords (I-V-vi-IV and others, one a
 * `chord len` bars), or the keys held (`chords` held), or none. `mode` plays the line, the
 * chords, or both: a chord of `notes` 1-5 (the root; and the fifth; the triad; the seventh;
 * the ninth: stacked thirds of the key, or the keys held from the lowest), each note in the
 * octave nearest the chord before, so they move little; `hits` held (from one change to the
 * next) or 1-16 a bar, each `gate` of its share. `phrase` bars > 0 makes the line repeat: it
 * starts again from `variant` and the set's seed at each phrase. It plays while the transport
 * runs.
 *
 * The note choice is chalkwalk-music's (include/chalkwalk/music/Melody.h and
 * NoteStrength.h, MIT, by the same author): a hard gate by the metric strength
 * (rankCeiling), then the least cost (chooseNote) of contour distance, intervalCost,
 * directionCost and the repeat. Ported to C (the headers want the heap); the host test
 * checks it against them. SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

#define MAXHELD         16
#define MAXCAND         64

enum { P_MODE, P_ROOT, P_SCALE, P_BRIGHT, P_CHORDS, P_CHLEN, P_NOTES, P_CONTOUR, P_CENTRE, P_RANGE, P_SMOOTH,
       P_DENSITY, P_RATE, P_GATE, P_VEL, P_PHRASE, P_SEED, P_HITS, NP };
enum { M_OFF, M_MELODY, M_CHORDS, M_BOTH };  /* (bit 0 the line, bit 1 the chords) */
enum { SC_DIATONIC, SC_PENTA, SC_TRIAD, SC_WHOLE, SC_DIMIN, SC_CHROMA };
enum { CH_OFF, CH_HELD };                   /* then the progressions, from 2 */
enum { CT_WALK, CT_RISE, CT_FALL, CT_ARCH, CT_WAVE };

static const struct mod_param params[NP] = {
    { "mode",     "",    0, 3, 1,    MOD_INT },  /* off, melody, chords, both */
    { "root",     "",    -1, 11, -1, MOD_INT },  /* the set's key, C .. B */
    { "scale",    "",    0, 5, 0,    MOD_INT },
    { "bright",   "",    -1, 6, -1,  MOD_INT },  /* the set's, Lydian .. Locrian */
    { "chords",   "",    0, 7, 2,    MOD_INT },  /* off, held, progressions */
    { "chord len", "bar", 1, 4, 1,   MOD_INT },
    { "notes",    "",    1, 5, 3,    MOD_INT },  /* a chord's: root, fifth, triad, seventh, ninth */
    { "contour",  "",    0, 4, CT_ARCH, MOD_INT },
    { "centre",   "",    36, 96, 67, MOD_INT },
    { "range",    "st",  5, 24, 12,  MOD_INT },
    { "smooth",   "",    0, 4, 2,    MOD_INT },
    { "density",  "%",   0, 100, 80, MOD_LIN },
    { "rate",     "",    -4, 5, 3,   MOD_INT },  /* 4/1 2/1 1/1 1/2, then 1/4 1/8 1/8T 1/16 1/16T 1/32 */
    { "gate",     "%",   5, 100, 70, MOD_LIN },
    { "velocity", "",    1, 127, 96, MOD_INT },
    { "phrase",   "bar", 0, 16, 4,   MOD_INT },  /* 0: never repeats */
    { "variant",  "",    0, 99, 1,   MOD_INT },
    { "hits",     "",    0, 7, 0,    MOD_INT },  /* held, or 1 2 3 4 6 8 16 a bar */
};

static const unsigned rate_ticks[] = { 384, 192, 96, 48, 24, 12, 8, 6, 4, 3 };   /* from -4 */
static const char *const mode_names[] = { "off", "melody", "chords", "both" };
static const unsigned hits_bar[8] = { 0, 1, 2, 3, 4, 6, 8, 16 };
static const char *const hits_names[8] = { "held", "1/bar", "2/bar", "3/bar", "4/bar", "6/bar", "8/bar", "16/bar" };
static const char *const root_names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char *const scale_names[] = { "Diaton", "Penta", "Triad", "Whole", "Dimin", "Chroma" };
static const char *const bright_names[] = { "Lydian", "Ionian", "Mixo", "Dorian", "Aeol", "Phryg", "Locr" };
static const char *const contour_names[] = { "walk", "rise", "fall", "arch", "wave" };
static const char *const rate_names[] = { "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
struct chord { int root; unsigned tones; int pcs[5]; unsigned npcs; };   /* root < 0: none; tones the triad
                                             * (the line's chord tones), pcs its stacked thirds */

struct state {
    const struct mod_host *host;
    float p[NP];
    uint32_t rng;
    unsigned mask;                          /* the key's pitch classes */
    int root, bright;                       /* the key in force: its own, or the set's */
    uint8_t held[MAXHELD];
    unsigned nheld;
    struct chord chord;
    int last_note, last_move;               /* Melody.h's MelodyState */
    int walk;                               /* the random walk's aim */
    unsigned playing;                       /* the note sounding + 1 */
    uint32_t gate_left;
    uint8_t comp[8];
    unsigned ncomp;
    int voice[5];                           /* the last chord's notes, for the next one's voicing */
    unsigned nvoice;
    uint32_t comp_left;                     /* a hit's gate */
    unsigned moved;                         /* the chord moved since the line's last step */
    unsigned ext;                           /* had a clock event */
    uint32_t own_pos;                       /* the position without the host's timeline */
    uint32_t tick_len;
};

static int ip(const struct state *s, unsigned i) { return (int)(s->p[i] + (s->p[i] < 0 ? -0.5f : 0.5f)); }
static int pc12(int x) { return (x % 12 + 12) % 12; }
static int iabs(int x) { return x < 0 ? -x : x; }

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

/* ---- the key (Scale.h's masks, as modules/scale, without the modifiers) ---- */

static unsigned key_mask(int root, int sc, int bright)
{
    static const int sym[2][9] = { { 0, 2, 4, 6, 8, 10, -1 }, { 0, 2, 3, 5, 6, 8, 9, 11, -1 } };
    unsigned mask = 0;
    int size, pad, e, k;
    if (sc == SC_CHROMA)
        return 0xFFF;
    if (sc == SC_WHOLE || sc == SC_DIMIN) {
        for (k = 0; sym[sc - SC_WHOLE][k] >= 0; k++)
            mask |= 1u << pc12(root + sym[sc - SC_WHOLE][k]);
        return mask;
    }
    size = sc == SC_PENTA ? 5 : sc == SC_TRIAD ? 3 : 7;
    pad = (7 - size) / 2;
    for (e = pad; e < pad + size; e++)
        mask |= 1u << pc12(root + 7 * (bright + e));
    return mask;
}

/* ---- NoteStrength.h ---- */

#define TIER_STRIDE     16

static int fifths_offset(int root, int pc)
{
    int f = pc12((pc - root) * 7);
    return f > 6 ? f - 12 : f;
}

/* key: root, brightness (0 Lydian .. -6 Locrian), scale; chord root < 0: no chart */
int melody_strength(int root, int bright, int sc, int pc, int chord_root, unsigned chord_tones)
{
    unsigned mask = key_mask(root, sc, bright);
    int present = chord_root >= 0 && chord_tones, tier, within, in_scale, clash;
    pc = pc12(pc);
    if (present && pc == chord_root)
        tier = 0;
    else if (present && chord_tones >> pc & 1)
        tier = 1;
    else {
        in_scale = mask >> pc & 1;
        clash = present && chord_tones >> pc12(pc - 1) & 1;
        tier = clash ? (in_scale ? 4 : 6) : pc == pc12(root) ? 2 : in_scale ? 3 : 5;
    }
    if (tier <= 1)
        within = 2 * iabs(fifths_offset(chord_root, pc));
    else {                                  /* Scale.h's noteStrengthRank */
        int off = fifths_offset(root, pc), lean = bright + 3;
        within = 2 * iabs(off);
        if (off && sc <= SC_TRIAD && lean && (off > 0) == (lean > 0))
            within -= 1;
    }
    return tier * TIER_STRIDE + within;
}

int melody_ceiling(int strength, int has_chart)
{
    if (has_chart)
        return strength >= 3 ? 2 * TIER_STRIDE - 1 : strength >= 1 ? 4 * TIER_STRIDE - 1 : 1000;
    return strength >= 3 ? 3 * TIER_STRIDE + 2 : strength == 2 ? 3 * TIER_STRIDE + 4 : 1000;
}

/* ---- Melody.h ---- */

static int interval_cost(int semis)
{
    int d = iabs(semis);
    if (d <= 2)
        return 0;
    if (d <= 4)
        return 1;
    if (d == 5 || d == 7)
        return 2;
    if (d == 6)
        return 6;
    if (d < 12)
        return 8;
    if (d == 12)
        return 4;
    return 10 + (d - 12);
}

static int direction_cost(int move, int last_move)
{
    int cont;
    if (!move || !last_move)
        return 0;
    cont = (move > 0) == (last_move > 0);
    if (iabs(last_move) <= 4)
        return cont ? 0 : 2;
    return cont ? 3 : 0;
}

/* chooseNote: weights contour, interval, direction, repeat (w[0..3]) */
unsigned melody_choose(const int *cand, const int *rank, unsigned n, int ceiling, int aim, int last_note,
                       int last_move, const int *w)
{
    unsigned i, best = n, pass;
    int best_score = 0;
    if (!n)
        return 0;
    for (pass = 0; pass < 2 && best == n; pass++)
        for (i = 0; i < n; i++) {
            int score = w[0] * iabs(cand[i] - aim);
            if (!pass && rank[i] > ceiling)
                continue;
            if (last_note >= 0) {
                int move = cand[i] - last_note;
                score += w[1] * interval_cost(move) + w[2] * direction_cost(move, last_move);
                if (!move)
                    score += w[3];
            }
            if (best == n || score < best_score)
                best = i, best_score = score;
        }
    return best;
}

/* ---- the generator ---- */

static void stop_note(struct state *s)
{
    if (s->playing)
        emit(s, 0x80, s->playing - 1, 0);
    s->playing = 0;
}

static void stop_comp(struct state *s)
{
    unsigned i;
    for (i = 0; i < s->ncomp; i++)
        emit(s, 0x80, s->comp[i], 0);
    s->ncomp = 0;
}

static void restart(struct state *s)
{
    /* variant 1 here isn't variant 1 on another track, or in another set */
    s->rng = (0x9E3779B9u * (uint32_t)(ip(s, P_SEED) + 1)) ^ s->host->seed;
    if (!s->rng)
        s->rng = 1;
    s->last_note = -1, s->last_move = 0;
    s->walk = ip(s, P_CENTRE);
}

/* the chord at bar `bar` */
static struct chord chord_at(const struct state *s, uint32_t bar)
{
    struct chord c = { -1, 0, { 0 }, 0 };
    int ch = ip(s, P_CHORDS);
    unsigned i;
    if (ch == CH_HELD) {
        int low = 128;
        for (i = 0; i < s->nheld; i++) {
            c.tones |= 1u << pc12(s->held[i]);
            if (s->held[i] < low)
                low = s->held[i];
        }
        if (s->nheld)
            c.root = pc12(low);
        for (int lo = -1;;) {              /* the held pitch classes, from the lowest key up */
            int next = 128;
            for (i = 0; i < s->nheld; i++)
                if (s->held[i] > lo && s->held[i] < next)
                    next = s->held[i];
            if (next == 128 || c.npcs == 5)
                break;
            unsigned j;
            for (j = 0; j < c.npcs && c.pcs[j] != pc12(next); j++)
                ;
            if (j == c.npcs)
                c.pcs[c.npcs++] = pc12(next);
            lo = next;
        }
    } else if (ch >= 2 && ch < 2 + 6) {     /* the key's own triad on that degree */
        int pcs[12], n = 0, deg, k;
        for (k = 0; k < 12; k++)
            if (s->mask >> pc12(s->root + k) & 1)
                pcs[n++] = pc12(s->root + k);
        deg = mt_progs[ch - 2][(bar / (uint32_t)ip(s, P_CHLEN)) % 4] % n;
        c.root = pcs[deg];
        c.tones = 1u << pcs[deg] | 1u << pcs[(deg + 2) % n] | 1u << pcs[(deg + 4) % n];
        for (k = 0; k < 5; k++)             /* root, third, fifth, seventh, ninth */
            c.pcs[k] = pcs[(deg + 2 * k) % n];
        c.npcs = 5;
    }
    return c;
}

/* 3 the bar's downbeat (and the middle of an even bar), 2 a beat, 1 an eighth, 0 else */
static int strength_at(uint32_t pos, unsigned meter, unsigned unit)
{
    unsigned beat = unit == 8 && meter % 3 == 0 ? 36 : unit == 8 ? 12 : 24;
    unsigned bar = meter * (unit == 8 ? 12 : 24), in = pos % bar;
    if (!in || (meter % 2 == 0 && meter >= 4 && in == bar / 2))
        return 3;
    if (in % beat == 0)
        return 2;
    return in % 12 == 0 ? 1 : 0;
}

/* `notes` of it (two: the root and the fifth), each in the octave nearest the chord before (the
 * first: close, up from the root at or below centre - 12), within an octave and a half of there */
static void play_chord(struct state *s, unsigned vel)
{
    static const int two[2] = { 0, 2 };     /* (two notes: the root and the fifth, pcs[2]) */
    int base = ip(s, P_CENTRE) - 12, k, note, nn = ip(s, P_NOTES), v[5];
    unsigned t, n;
    stop_comp(s);
    if (!(ip(s, P_MODE) & M_CHORDS) || s->chord.root < 0 || !s->chord.npcs)
        return;
    n = (unsigned)(nn < 1 ? 1 : nn > 5 ? 5 : nn);
    if (n > s->chord.npcs)
        n = s->chord.npcs;
    for (t = 0; t < n; t++) {
        int pc = s->chord.pcs[n == 2 && s->chord.npcs > 2 ? two[t] : t], best = -1, cost = 0;
        for (note = base - 12 - pc12(base - 12 - pc); note <= base + 18; note += 12) {
            int c = 0;
            if (note < base - 7)
                continue;
            if (s->nvoice) {                /* the nearest note of the chord before */
                c = 99;
                for (k = 0; k < (int)s->nvoice; k++)
                    c = iabs(note - s->voice[k]) < c ? iabs(note - s->voice[k]) : c;
            } else                          /* close: just above the note before */
                c = t ? (note > v[t - 1] ? note - v[t - 1] : 99) : (note <= base ? base - note : 99);
            if (best < 0 || c < cost)
                best = note, cost = c;
        }
        v[t] = best;
    }
    for (t = 0; t < n; t++) {
        s->voice[t] = v[t];
        if (v[t] >= 0 && v[t] < 128 && s->ncomp < 8) {
            s->comp[s->ncomp++] = (uint8_t)v[t];
            emit(s, 0x90, (unsigned)v[t], vel);
        }
    }
    s->nvoice = n;
}

static void step(struct state *s, uint32_t pos)
{
    const struct mod_time *t = s->host->time;
    unsigned meter = t && t->meter ? t->meter : 4, unit = t && t->unit == 8 ? 8 : 4;
    uint32_t bar_ticks = meter * (unit == 8 ? 12 : 24), bar = pos / bar_ticks;
    uint32_t phrase = (uint32_t)ip(s, P_PHRASE), span = (phrase ? phrase : 2) * bar_ticks;
    int centre = ip(s, P_CENTRE), range = ip(s, P_RANGE), lo = centre - range / 2, hi = lo + range;
    int cand[MAXCAND], rank[MAXCAND], w[4], aim, str, k, smooth = ip(s, P_SMOOTH), changed, note, vel;
    unsigned n = 0, i, step_ticks = rate_ticks[ip(s, P_RATE) + 4];
    struct chord c;
    float x;

    if (phrase && pos % (phrase * bar_ticks) == 0)
        restart(s);                         /* the phrase again, from the seed */
    (void)bar;
    c = s->chord;                           /* (the clock keeps it: chords_step) */
    changed = (int)s->moved, s->moved = 0;
    stop_note(s);
    str = strength_at(pos, meter, unit);
    if (str <= 1 && rnd(s) % 100u >= (uint32_t)s->p[P_DENSITY])
        return;                             /* a rest */

    x = (float)(pos % span) / (float)span;
    switch (ip(s, P_CONTOUR)) {
    case CT_RISE: aim = lo + (int)(x * range); break;
    case CT_FALL: aim = hi - (int)(x * range); break;
    case CT_ARCH: aim = lo + (int)((x < 0.5f ? 2 * x : 2 - 2 * x) * range); break;
    case CT_WAVE: x = x * 2 - (int)(x * 2); aim = lo + (int)((x < 0.5f ? 2 * x : 2 - 2 * x) * range); break;
    default:
        s->walk += (int)(rnd(s) % 7u) - 3 + (s->walk < centre) - (s->walk > centre);
        aim = s->walk = s->walk < lo ? lo : s->walk > hi ? hi : s->walk;
    }
    if (ip(s, P_CONTOUR) != CT_WALK && range >= 6)
        aim += (int)(rnd(s) % (unsigned)(range / 3 + 1)) - range / 6;

    for (k = lo < 0 ? 0 : lo; k <= hi && k < 128 && n < MAXCAND; k++)
        if ((s->mask | (c.root >= 0 ? c.tones : 0)) >> pc12(k) & 1) {
            cand[n] = k;
            rank[n++] = melody_strength(s->root, -s->bright, ip(s, P_SCALE), k, c.root, c.tones);
        }
    if (!n)
        return;
    w[0] = 1, w[1] = smooth, w[2] = smooth / 2, w[3] = changed ? 0 : 2 + smooth;
    i = melody_choose(cand, rank, n, melody_ceiling(str, c.root >= 0), aim, s->last_note, s->last_move, w);
    note = cand[i];
    if (s->last_note >= 0 && note != s->last_note)
        s->last_move = note - s->last_note;
    s->last_note = note;
    vel = (int)(ip(s, P_VEL) * (0.7f + 0.1f * (float)str) + 0.5f);
    emit(s, 0x90, (unsigned)note, (unsigned)(vel < 1 ? 1 : vel > 127 ? 127 : vel));
    s->playing = (unsigned)note + 1;
    s->gate_left = (uint32_t)((float)(s->tick_len * step_ticks) * s->p[P_GATE] / 100.0f);
    if (!s->gate_left)
        s->gate_left = 1;
}

static uint32_t mt_bar(const struct state *s)
{
    const struct mod_time *t = s->host->time;
    return (t && t->meter ? t->meter : 4) * (t && t->unit == 8 ? 12 : 24);
}

/* The key in force, and its notes: asked each block, as the set's can move under it */
static void key_refresh(struct state *s)
{
    int root = mt_key_root(s->host, s->p[P_ROOT]), bright = mt_key_bright(s->host, s->p[P_BRIGHT]);
    s->root = root, s->bright = bright;
    s->mask = key_mask(root, ip(s, P_SCALE), -bright);
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    key_refresh(s);
    if (i == P_MODE && !(ip(s, P_MODE) & M_MELODY))
        stop_note(s);
    if (i == P_MODE && !(ip(s, P_MODE) & M_CHORDS))
        stop_comp(s);
    if (i == P_MODE || i == P_NOTES || i == P_HITS)
        s->chord.root = -2;                 /* (held: the chord again, as it is set now, at the next tick) */
    if (i == P_SEED || i == P_CENTRE)
        restart(s);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    key_refresh(s);
    s->chord.root = -1;
    s->tick_len = MOD_RATE / 48;            /* 120 BPM until the clock says */
    restart(s);
    return host->midi_out != 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0, i;
    int on = type == 0x90 && d2, off = type == 0x80 || (type == 0x90 && !d2);
    if (type == 0xB0 && (d1 == 123 || d1 == 120)) {
        s->nheld = 0;
        stop_note(s), stop_comp(s);
    }
    if (ip(s, P_CHORDS) != CH_HELD || !(on || off)) {
        emit(s, st, d1, d2);                /* played along with, as they are */
        return;
    }
    for (i = 0; i < s->nheld && s->held[i] != d1; i++)
        ;
    if (on && i == s->nheld && s->nheld < MAXHELD)
        s->held[s->nheld++] = (uint8_t)d1;
    else if (off && i < s->nheld) {
        for (; i + 1 < s->nheld; i++)
            s->held[i] = s->held[i + 1];
        s->nheld--;
    }
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    key_refresh(s);
    if (s->ncomp && s->comp_left) {         /* a hit's gate */
        if (s->comp_left <= frames)
            s->comp_left = 0, stop_comp(s);
        else
            s->comp_left -= frames;
    }
    if (s->playing && s->gate_left) {
        if (s->gate_left <= frames)
            s->gate_left = 0, stop_note(s);
        else
            s->gate_left -= frames;
    }
}

/* Each tick: the chord in force (a progression's moves on the bar, the keys held at once); held
 * hits play it at each change, the others `hits` times a bar */
static void chords_step(struct state *s, uint32_t pos)
{
    uint32_t bar = mt_bar(s), hits = hits_bar[ip(s, P_HITS) & 7], per;
    struct chord c = chord_at(s, pos / bar);
    int changed = c.root != s->chord.root || c.tones != s->chord.tones;
    if (changed)
        s->chord = c, s->moved = 1;
    if (!(ip(s, P_MODE) & M_CHORDS))
        return;
    if (!hits) {
        if (changed)
            play_chord(s, 70), s->comp_left = 0;
        return;
    }
    per = bar / hits ? bar / hits : 1;
    if (pos % per == 0) {
        const struct mod_time *t = s->host->time;
        int str = strength_at(pos, t && t->meter ? t->meter : 4, t && t->unit == 8 ? 8 : 4);
        int vel = (int)(ip(s, P_VEL) * (0.6f + 0.1f * (float)str) + 0.5f);
        play_chord(s, (unsigned)(vel < 1 ? 1 : vel > 127 ? 127 : vel));
        s->comp_left = (uint32_t)((float)(s->tick_len * per) * s->p[P_GATE] / 100.0f);
        if (!s->comp_left)
            s->comp_left = 1;
    }
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    const struct mod_time *t = s->host->time;
    uint32_t pos;
    s->ext = 1;
    if (ev == MOD_CLK_START) {
        s->own_pos = 0;
        restart(s);
        s->chord.root = -1, s->chord.tones = 0;
        return;
    }
    if (ev == MOD_CLK_STOP) {
        stop_note(s), stop_comp(s);
        s->chord.root = -1, s->chord.tones = 0;     /* comp plays it again on continuing */
        return;
    }
    if (ev != MOD_CLK_TICK)
        return;
    if (arg)
        s->tick_len = arg;
    pos = t ? t->pos : s->own_pos++;
    if (!ip(s, P_MODE))
        return;
    chords_step(s, pos);
    if (ip(s, P_MODE) & M_MELODY && pos % rate_ticks[ip(s, P_RATE) + 4] == 0)
        step(s, pos);
}

static const char *label(unsigned i, float x)
{
    int v = (int)(x + (x < 0 ? -0.5f : 0.5f));
    switch (i) {
    case P_MODE:    return v >= 0 && v <= 3 ? mode_names[v] : 0;
    case P_ROOT:    return v < 0 ? "key" : v <= 11 ? root_names[v] : 0;
    case P_SCALE:   return v >= 0 && v <= 5 ? scale_names[v] : 0;
    case P_BRIGHT:  return v < 0 ? "key" : v <= 6 ? bright_names[v] : 0;
    case P_CHORDS:  return v == 1 ? "held" : v >= 2 && v <= 7 ? mt_prog_names[v - 1] : v == 0 ? "off" : 0;
    case P_HITS:    return v >= 0 && v <= 7 ? hits_names[v] : 0;
    case P_CONTOUR: return v >= 0 && v <= 4 ? contour_names[v] : 0;
    case P_RATE:    return v >= -4 && v <= 5 ? rate_names[v + 4] : 0;
    case P_PHRASE:  return v ? 0 : "free";
    case P_CENTRE: {
        static const char *const nm[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static char buf[3][6];
        static unsigned k;
        char *b = buf[k++ % 3];
        const char *q = nm[pc12(v)];
        unsigned j = 0;
        while (*q)
            b[j++] = *q++;
        b[j++] = (char)('0' + (v / 12 - 1) % 10);
        b[j] = 0;
        return b;
    }
    }
    return 0;
}

/* The panel's pages: the four that matter first (saved songs keep the params' order). */
static const uint8_t page_map[5 * 4] = {
    P_MODE, P_DENSITY, P_RATE, P_CONTOUR,
    P_CHORDS, P_CHLEN, P_NOTES, P_HITS,
    P_ROOT, P_SCALE, P_BRIGHT, P_SEED,
    P_CENTRE, P_RANGE, P_SMOOTH, P_PHRASE,
    P_GATE, P_VEL, MOD_PAGE_NONE, MOD_PAGE_NONE,
};
static const char *const page_names[5] = { "play", "chords", "key", "shape", "notes" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "melody", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, 0, clock, label, 0,
    "Writes a melody in a key along a phrase shape, chord tones on the strong beats; plays the chords too, or alone.",
    0, 0, 0,
    5, page_map, page_names,
};
