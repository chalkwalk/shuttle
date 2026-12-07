/* scale: a scale quantiser MIDI module (msdk/module.h), for Shuttle's MIDI FX slot. Notes
 * are moved to the nearest note of a key (snap; a tie goes down) or dropped when outside
 * it (filter), then shifted by scale degrees; other messages pass through. A note-off
 * goes to the note its note-on became, whatever was changed in between.
 *
 * The keys are chalkwalk-music's (include/chalkwalk/music/Scale.h, MIT, by the same
 * author): a mode is a window of seven fifths that brightness slides (Lydian the
 * brightest, Locrian the darkest), the pentatonic and the triad its central five and
 * three fifths, whole-tone and diminished symmetric, chromatic every note; a modifier
 * raises, lowers or adds one note by its place in the window, and does nothing where it
 * would move the tonic or land on a note already there. This is that logic in C (Scale.h
 * needs C++17 and the heap). SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

enum { P_MODE, P_ROOT, P_SCALE, P_BRIGHT, P_MOD, P_SHIFT, NP };
enum { SC_DIATONIC, SC_PENTA, SC_TRIAD, SC_WHOLE, SC_DIMIN, SC_CHROMA };
enum { MD_NONE, MD_HARMONIC, MD_NEAPOLITAN, MD_HARMMAJOR, MD_MELODIC, MD_DBLHARM, MD_BLUES };

static const struct mod_param params[NP] = {
    { "mode",     "",    0, 2, 1,  MOD_INT },   /* off, snap, filter */
    { "root",     "",    -1, 11, -1, MOD_INT }, /* the set's key, C .. B */
    { "scale",    "",    0, 5, 0,  MOD_INT },
    { "bright",   "",    -1, 6, -1, MOD_INT },  /* the set's, Lydian .. Locrian */
    { "modifier", "",    0, 6, 0,  MOD_INT },
    { "shift",    "deg", -7, 7, 0, MOD_INT },   /* scale degrees, after the snap */
};

/* the words on the screen: a parameter cell holds six letters */
static const char *const mode_names[] = { "off", "snap", "filter" };
static const char *const root_names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char *const scale_names[] = { "Diaton", "Penta", "Triad", "Whole", "Dimin", "Chroma" };
static const char *const bright_names[] = { "Lydian", "Ionian", "Mixo", "Dorian", "Aeol", "Phryg", "Locr" };
static const char *const mod_names[] = { "none", "Harm", "Neap", "HarMaj", "Melod", "DblHar", "Blues" };

#define UNSEEN          0xFF                /* map[]: no note-on seen (its off passes) */
#define DROPPED         0xFE                /* filtered out (its off is dropped too) */

struct state {
    const struct mod_host *host;
    float p[NP];
    unsigned mask;                          /* the key's pitch classes, bit 0 = C */
    uint8_t map[128];                       /* each note in: the note it became */
    uint8_t count[128];                     /* each note out: the notes in sounding it */
};

static int ival(const struct state *s, unsigned i)
{
    float x = s->p[i];
    return (int)(x + (x < 0 ? -0.5f : 0.5f));
}

static int pc12(int x) { return (x % 12 + 12) % 12; }

/* Scale.h's pcAtEdge: the note e fifths from the window's flat edge */
static int at_edge(int root, int bright, int e) { return pc12(root + 7 * (bright + e)); }

/* one raise (+1) / lower (-1) / add (0) at edge offset e; 0 if it makes no valid change */
static unsigned mod_op(unsigned mask, int root, int bright, int dir, int e)
{
    int pc = at_edge(root, bright, e), res = pc12(pc + dir);
    if (!dir)
        return mask >> pc & 1 ? 0 : mask | 1u << pc;
    if (pc == root || !(mask >> pc & 1) || mask >> res & 1)
        return 0;
    return (mask & ~(1u << pc)) | 1u << res;
}

static unsigned key_mask(const struct state *s)
{
    static const int sym[2][9] = { { 0, 2, 4, 6, 8, 10, -1 }, { 0, 2, 3, 5, 6, 8, 9, 11, -1 } };
    static const signed char ops[7][5] = {  /* a modifier: its ops, then (dir, edge) each */
        { 0 }, { 1, 1, 2 }, { 1, -1, 3 }, { 1, -1, 4 }, { 2, 1, 0, 1, 2 }, { 2, 1, 2, 1, 3 }, { 1, 0, -2 } };
    int root = mt_key_root(s->host, s->p[P_ROOT]), sc = ival(s, P_SCALE), bright = -mt_key_bright(s->host, s->p[P_BRIGHT]);
    int md = ival(s, P_MOD), size, pad, e, k;
    unsigned mask = 0, m;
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
        mask |= 1u << at_edge(root, bright, e);
    if (md == MD_BLUES && !(bright + pad <= 0 && 0 <= bright + pad + size - 1))
        return mask;                        /* the blue note needs the tonic in the core */
    m = mask;                               /* all of a modifier's ops, or none */
    for (k = 0; md >= 0 && md <= MD_BLUES && k < ops[md][0]; k++)
        if (!(m = mod_op(m, root, bright, ops[md][1 + 2 * k], ops[md][2 + 2 * k])))
            return mask;
    return m;
}

/* Scale.h's quantize: the nearest note in the key, a tie downwards */
static int snap(unsigned mask, int note)
{
    int best = note, dist = 1000, pc;
    for (pc = 0; pc < 12; pc++) {
        int up, down;
        if (!(mask >> pc & 1))
            continue;
        up = note + pc12(pc - note), down = up - 12;
        if (note - down <= up - note) {
            if (note - down < dist)
                dist = note - down, best = down;
        } else if (up - note < dist)
            dist = up - note, best = up;
    }
    return best;
}

static int degrees(unsigned mask, int note, int n)
{
    for (; n > 0 && note < 127; n--)
        while (++note < 127 && !(mask >> pc12(note) & 1))
            ;
    for (; n < 0 && note > 0; n++)
        while (--note > 0 && !(mask >> pc12(note) & 1))
            ;
    return note;
}

/* what note d becomes: 0-127, or -1 dropped */
static int convert(const struct state *s, int d)
{
    int mode = ival(s, P_MODE);
    if (mode == 0)
        return d;
    if (mode == 2 && !(s->mask >> pc12(d) & 1))
        return -1;
    d = degrees(s->mask, snap(s->mask, d), ival(s, P_SHIFT));
    return d < 0 ? 0 : d > 127 ? 127 : d;
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    s->mask = key_mask(s);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    for (i = 0; i < 128; i++)
        s->map[i] = UNSEEN;
    s->mask = key_mask(s);
    return host->midi_out != 0;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0, i;
    int on = type == 0x90 && d2, off = type == 0x80 || (type == 0x90 && !d2), o;
    d1 &= 0x7F;
    if (on) {
        s->mask = key_mask(s);              /* (the set's key moves) */
        if (s->map[d1] < 128 && s->count[s->map[d1]])     /* again without an off: end the old one */
            midi_in(mem, 0x80 | (st & 15), d1, 0);
        o = convert(s, (int)d1);
        s->map[d1] = o < 0 ? DROPPED : (uint8_t)o;
        if (o >= 0) {
            s->count[o]++;
            emit(s, st, (unsigned)o, d2);
        }
    } else if (off) {
        o = s->map[d1];
        s->map[d1] = UNSEEN;
        if (o == UNSEEN)
            emit(s, st, d1, d2);            /* a note from before this module: as it is */
        else if (o != DROPPED && s->count[o] && !--s->count[o])
            emit(s, st, (unsigned)o, d2);
    } else {
        if (type == 0xB0 && (d1 == 123 || d1 == 120))     /* all notes / sound off */
            for (i = 0; i < 128; i++)
                s->map[i] = UNSEEN, s->count[i] = 0;
        emit(s, st, d1, d2);
    }
}

static const char *label(unsigned i, float x)
{
    int v = (int)(x + (x < 0 ? -0.5f : 0.5f));
    switch (i) {
    case P_MODE:   return v >= 0 && v <= 2 ? mode_names[v] : 0;
    case P_ROOT:   return v < 0 ? "key" : v <= 11 ? root_names[v] : 0;
    case P_SCALE:  return v >= 0 && v <= 5 ? scale_names[v] : 0;
    case P_BRIGHT: return v < 0 ? "key" : v <= 6 ? bright_names[v] : 0;
    case P_MOD:    return v >= 0 && v <= 6 ? mod_names[v] : 0;
    }
    return 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, key */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* mode, root, scale, bright */
    4, 5, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* modifier, shift */
};
static const char *const page_names[2] = { "play", "key" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "scale", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, 0,
    0, MOD_F_MFX | MOD_F_MFX_ONLY, 0, label, 0,
    "Moves notes into a key (or drops the others), then shifts them by degrees.",
    0, 0, 0,                                /* expr, pos, voices */
    2, page_map, page_names,
};
