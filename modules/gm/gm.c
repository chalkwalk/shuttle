/* gm: a General MIDI sound source (msdk/module.h): TinySoundFont (tsf.h, Bernhard Schelling, MIT)
 * playing the font in RAM (msdk/gmram.h): Shuttle's folder's GM.FNT, unpacked at start-up. A
 * release ships ours (tools/tinygm.py, 100 KB); a player may make a bigger one (makefont.py).
 * There is no font in the module (since 2026-11-19): without GM.FNT gm loads, plays nothing and
 * says "no GM.FNT", so a song keeps its gm track. The font's tables are parsed once, in a block
 * every instance shares (GM_TABLES); an instance's voices come from a block in its state, as the
 * module rules allow no heap, all allocated in create(). tsf's set-up on the unit is tsfhost.h,
 * shared with wavetable.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "gmlevel.h"
#include "gmram.h"

#define HEAP            (64u << 10)         /* an instance's voices */
#define NV              16

#include "tsfhost.h"

static int gm_no_font;                      /* the last create found none: the header says so */

enum { P_PROGRAM, P_VOLUME, NP };

/* The General MIDI numbers from 0, then the drum kit: one knob through every sound, so the
 * header can name it (label() can't see a second parameter). The fonts here have one kit. */
#define KIT             128

static const struct mod_param params[NP] = {
    { "program", "", 0, KIT, 0, MOD_INT },
    { "volume", "%", 0, 100, 70, MOD_LIN },
};

/* The General MIDI names, short: the header shows 16 characters with the number */
static const char *const gm_names[128] = {
    "Grand Piano", "Bright Piano", "E.Grand", "Honky-tonk", "E.Piano 1", "E.Piano 2", "Harpsichord",
    "Clavinet", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone",
    "Tubular Bell", "Dulcimer", "Drawbar Org", "Perc Organ", "Rock Organ", "Church Organ",
    "Reed Organ", "Accordion", "Harmonica", "Bandoneon", "Nylon Gtr", "Steel Gtr", "Jazz Gtr",
    "Clean Gtr", "Muted Gtr", "Overdrive Gtr", "Distort Gtr", "Gtr Harmonic", "Acoustic Bass",
    "Finger Bass", "Pick Bass", "Fretless", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1",
    "Synth Bass 2", "Violin", "Viola", "Cello", "Contrabass", "Tremolo Str", "Pizzicato", "Harp",
    "Timpani", "Strings", "Slow Strings", "Syn Strings 1", "Syn Strings 2", "Choir Aahs",
    "Voice Oohs", "Synth Voice", "Orch Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet",
    "French Horn", "Brass", "Syn Brass 1", "Syn Brass 2", "Soprano Sax", "Alto Sax", "Tenor Sax",
    "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder",
    "Pan Flute", "Bottle", "Shakuhachi", "Whistle", "Ocarina", "Square Lead", "Saw Lead",
    "Calliope", "Chiff Lead", "Charang", "Voice Lead", "Fifths Lead", "Bass+Lead", "New Age Pad",
    "Warm Pad", "Polysynth", "Choir Pad", "Bowed Pad", "Metal Pad", "Halo Pad", "Sweep Pad", "Rain",
    "Soundtrack", "Crystal", "Atmosphere", "Brightness", "Goblins", "Echoes", "Sci-fi", "Sitar",
    "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai", "Tinkle Bell", "Agogo",
    "Steel Drums", "Woodblock", "Taiko", "Melodic Tom", "Synth Drum", "Reverse Cym", "Fret Noise",
    "Breath Noise", "Seashore", "Bird Tweet", "Telephone", "Helicopter", "Applause", "Gunshot",
};

struct state {
    tsf *f;
    float p[NP];
    float buf[2 * MOD_BLOCK];
    float lev;                              /* the program's level, from the font's (gmlevel.h) */
    short lv[GM_LEVELS];
    unsigned maxv;                          /* the host's voices (0: all NV) */
    unsigned char mem[HEAP] __attribute__((aligned(8)));
};

static void program(struct state *s)
{
    int p = (int)(s->p[P_PROGRAM] + 0.5f);
    if (!s->f)
        return;
    tsf_channel_set_presetnumber(s->f, 0, p >= KIT ? 0 : p, p >= KIT);
    s->lev = gm_exp2f((float)s->lv[p > KIT ? KIT : p] * (3.3219281f / 2000.0f));   /* 10^(dB/20) */
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    const unsigned char *font;
    int i, len;
    (void)host;
    heap = s->mem, heap_left = sizeof s->mem;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->f = 0;
    {
        struct gm_tables *t = GM_TABLES;
        uint32_t n;
        if (!(font = gm_ram_font(&n))) {
            gm_no_font = 1;                 /* loaded, silent: a song keeps its gm track */
            return 1;
        }
        len = (int)n;
        if (!gm_font_tables(font, n))
            return 0;
        heap = s->mem, heap_left = sizeof s->mem;
        s->f = tsf_copy(t->f);
    }
    gm_no_font = 0;
    memset(s->lv, 0, sizeof s->lv);         /* a font without levels plays as its maker set it */
    gm_levels(font, (unsigned)len, s->lv);
    if (!s->f)
        return 0;
    if ((uintptr_t)s->f->fontSamples & 1)   /* a 16-bit load drops the low address bit */
        return 0;
    tsf_set_output(s->f, TSF_STEREO_UNWEAVED, MOD_RATE, 0);
    tsf_set_max_voices(s->f, NV);
    tsf_channel_set_pitchrange(s->f, 0, 12.0f);
    program(s);
    return 1;
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    if (i < NP) {
        s->p[i] = v;
        if (i != P_VOLUME)
            program(s);
    }
}

/* A voice ending in 5 ms: a short fade, not a click (tsf's own endquick drops it at once) */
#define GM_SOON         0.005f
static int gm_ending(const struct tsf_voice *v)
{
    return v->ampenv.segment == TSF_SEGMENT_RELEASE && v->ampenv.parameters.release <= GM_SOON;
}
static void gm_end_soon(tsf *f, struct tsf_voice *v)
{
    v->ampenv.parameters.release = GM_SOON;
    tsf_voice_envelope_nextsegment(&v->ampenv, TSF_SEGMENT_SUSTAIN, f->outSampleRate);
    v->modenv.parameters.release = GM_SOON;
    tsf_voice_envelope_nextsegment(&v->modenv, TSF_SEGMENT_SUSTAIN, f->outSampleRate);
}

/* The host's voices (MIX voices, or the governor's limit under load): the host ends held notes
 * past them, but a piano's release rings on in tsf's voices, as costly as a held one (a GM
 * piano on a dense song, 2026-11-23). Before a note, voices past four a note (a region pair held,
 * and one ringing out behind it: at the default 4 tsf's whole 16, as before) fade, the oldest
 * in its release first, else the oldest. */
static void voices(void *mem, unsigned n)
{
    struct state *s = mem;
    s->maxv = n < 1 ? 1 : n > NV ? NV : n;
}
static void make_room(struct state *s)
{
    struct tsf_voice *v, *end, *pick;
    unsigned live, cap = 4 * s->maxv;
    if (!s->maxv || cap >= NV)
        return;
    for (;;) {
        live = 0, pick = 0, end = s->f->voices + s->f->voiceNum;
        for (v = s->f->voices; v != end; v++) {
            if (v->playingPreset == -1 || gm_ending(v))
                continue;
            live++;
            if (!pick || (v->ampenv.segment == TSF_SEGMENT_RELEASE) > (pick->ampenv.segment == TSF_SEGMENT_RELEASE)
                || ((v->ampenv.segment == TSF_SEGMENT_RELEASE) == (pick->ampenv.segment == TSF_SEGMENT_RELEASE)
                    && v->playIndex < pick->playIndex))
                pick = v;
        }
        if (live + 2 <= cap || !pick)       /* (room for the note's own, a region pair) */
            return;
        gm_end_soon(s->f, pick);
    }
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    if (s->f) {
        make_room(s);
        tsf_channel_note_on(s->f, 0, (int)note, (float)vel / 127.0f);
    }
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    if (s->f)
        tsf_channel_note_off(s->f, 0, (int)note);
}

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float vol = s->p[P_VOLUME] / 100.0f * 0.5f * s->lev;   /* -24 LUFS: docs/LEVELS.md */
    unsigned i;
    if (!s->f) {
        memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
        return;
    }
#ifdef GM_PROBE
    { uint32_t t0 = TSCL, d; tsf_render_float(s->f, s->buf, (int)n, 0); d = TSCL - t0;
      (void)d, gm_pr[4]++; }
#else
    tsf_render_float(s->f, s->buf, (int)n, 0);
#endif
    for (i = 0; i < n; i++)
        left[i] = s->buf[i] * vol, right[i] = s->buf[n + i] * vol;
}

static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = mem;
    if (s->f && kind == MOD_X_BEND && note < 0)     /* +-12 semitones, the range set in create() */
        tsf_channel_set_pitchwheel(s->f, 0, (int)(8192.0f + value / 12.0f * 8191.0f));
}

/* the program as players number it (1-128) and its name; the kit by name */
static const char *label(unsigned i, float x)
{
    static char buf[40];                    /* the host copies it at once */
    int p = (int)(x + 0.5f);
#ifdef GM_PROBE
    if (i == P_VOLUME) {                    /* voices, runs, set-up, cutoff: cycles a block */
        static uint32_t shown[4];
        unsigned k = 0, j, d;
        if (gm_pr[4] >= 256) {
            shown[0] = gm_pr[3] / gm_pr[4], shown[1] = (gm_pr[0] + gm_pr[1]) / gm_pr[4];
            shown[2] = gm_pr[5] / gm_pr[4], shown[3] = gm_pr[7] / gm_pr[4];
            memset(gm_pr, 0, sizeof gm_pr);
        }
        for (j = 0; j < 4; j++) {
            char t[10]; int m = 0; d = shown[j];
            do t[m++] = (char)('0' + d % 10), d /= 10; while (d);
            while (m) buf[k++] = t[--m];
            buf[k++] = j < 3 ? ' ' : 0;
        }
        return buf;
    }
#endif
    if (i != P_PROGRAM || p < 0 || p > KIT)
        return 0;
    if (gm_no_font)
        return "no GM.FNT";
    if (p == KIT)
        return "Drum Kit";
    {
        unsigned n = (unsigned)p + 1, k = 0;
        const char *q = gm_names[p];
        if (n >= 100)
            buf[k++] = (char)('0' + n / 100);
        if (n >= 10)
            buf[k++] = (char)('0' + n / 10 % 10);
        buf[k++] = (char)('0' + n % 10), buf[k++] = ' ';
        while (*q && k < sizeof buf - 1)
            buf[k++] = *q++;
        buf[k] = 0;
    }
    return buf;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play */
static const uint8_t page_map[1 * 4] = {
    0, 1, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* program, volume */
};
static const char *const page_names[1] = { "play" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "gm", "TinySoundFont", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, 0, 0, label, 0,
    "General MIDI: a soundfont's 128 programs and a drum kit.",
    expr, 0,
    voices, 1, page_map, page_names,       /* voices; pages */
    0, 0, 0,                                /* grid */
    1 + P_PROGRAM,                          /* status: the program's name */
};
