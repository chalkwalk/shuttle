/* wavetable: an 8-voice wavetable engine module (msdk/module.h). A bank holds 16 single-cycle
 * frames; "position" scans through them (blended between neighbours), moved per voice by
 * its own scan envelope and by an LFO (free or synced to the beat). The frames are made in
 * code, no samples: each bank's shapes are drawn in the time domain (morphing basic
 * shapes, pulse width, hard sync, wave folding, a moving formant, drawbars, steps), taken
 * apart by a DFT and built again band-limited for each octave (8 levels, 128 harmonics down
 * to 1), so high notes don't alias. Then a resonant low-pass and an ADSR, and a sine an
 * octave below ("sub").
 *
 * Five more banks (piano, string, choir, reed, brass) have 64 frames each, made on the unit from
 * the GM font in RAM (modules/gm's, sent or unpacked at start): a General MIDI program's middle C
 * played for 2 s through tsf as gm plays it (every layer, its envelopes: modules/gm/tsfhost.h;
 * until 2026-12-07 the first layer's raw sample), two periods at each of 64 points (more of them
 * near the start), each frame's harmonic levels by a DFT, with fixed phases so neighbours blend.
 * So position runs from the attack to 2 s in. They are made only in shared memory (1.8 MB in all);
 * without a font they say "no font" and the bank playing stays. One is made in 2583 blocks, the
 * old bank playing meanwhile (the user's choice, 2026-11-15: the drawn banks stay at 16 frames,
 * the acoustic ones needed 64 for smooth motion; 16 since 2026-12-07, each averaged over its
 * stretch of the note, as the 64 were mostly one frame or one moment's beating). tools/wtbanks.c measures what a font's give.
 *
 * Changing the bank while playing rebuilds the tables a little each block, into a second
 * set, and switches when done (about 0.4 s): the audio never waits for it. A host that
 * shares memory (abi 11) keeps each bank once built, for every instance: the first bank is
 * built at the first create (59 ms on the unit), and a bank used before is there at once. And
 * a host that calls prepare() (2.5; Shuttle, on the splash) has every bank made at start-up,
 * about 2 s with nothing playing, so none is ever built while playing there (2026-12-07).
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include <string.h>
#include "module.h"
#include "gmram.h"
#include "../gm/tsfhost.h"                 /* tsf: an acoustic bank from a note played (as gm) */
#include "modtime.h"
#include "modview.h"

#define NV              8
#define LEN             256                 /* samples a frame */
#define NH              (LEN / 2)           /* harmonics in the top level */
#define NF              16                  /* frames a drawn bank */
#define NFA             16                  /* frames an acoustic bank (from the GM font) */
#define AW              8                   /* snapshots of the note a frame, their levels averaged */
#define NL              8                   /* band-limited levels: NH >> l harmonics */
#define TWO_PI          6.2831853f

enum { P_BANK, P_POS, P_SCAN_ENV, P_SCAN_LFO, P_LFO_RATE, P_LFO_SYNC, P_CUTOFF, P_RES,
       P_ATTACK, P_DECAY, P_SUSTAIN, P_RELEASE, P_SCAN_DEC, P_SUB, P_VOLUME, P_SPREAD, P_GLIDE, P_SCAN_ATT, NP };
enum { B_BASIC, B_PWM, B_SYNC, B_FOLD, B_FORMANT, B_ORGAN, B_STEPS,
       B_PIANO, B_STRINGS, B_CHOIR, B_REED, B_BRASS, NB };
#define NB_DRAWN        B_PIANO             /* the banks drawn here; after them, the font's */
#define NA              (NB - NB_DRAWN)
static const char *const bank_names[NB] = { "basic", "pwm", "sync", "fold", "formnt", "organ", "steps",
                                            "piano", "string", "choir", "reed", "brass" };
/* the acoustic banks' General MIDI programs (grand piano, strings, choir aahs, oboe, brass),
 * each from its sample nearest middle C */
static const uint8_t gm_prog[NA] = { 0, 48, 52, 68, 61 };
#define GM_KEY          60

static const struct mod_param params[NP] = {
    { "bank",     "",   0, NB - 1, 0,   MOD_INT },
    { "position", "%",  0, 100, 0,      MOD_LIN },
    { "scan env", "%",  -100, 100, 40,  MOD_LIN },  /* the scan envelope's reach */
    { "scan lfo", "%",  0, 100, 0,      MOD_LIN },
    { "lfo rate", "Hz", 0.05f, 20, 0.5f, MOD_EXP },
    { "lfo sync", "",   0, MT_N - 1, 0, MOD_INT },
    { "cutoff",   "Hz", 40, 16000, 8000, MOD_EXP },
    { "reso",     "%",  0, 95, 10,      MOD_LIN },
    { "attack",   "ms", 1, 5000, 5,     MOD_EXP },
    { "decay",    "ms", 1, 5000, 400,   MOD_EXP },
    { "sustain",  "%",  0, 100, 70,     MOD_LIN },
    { "release",  "ms", 1, 5000, 300,   MOD_EXP },
    { "scan dec", "ms", 1, 5000, 600,   MOD_EXP },  /* the scan envelope: 1 at the note, decaying */
    { "sub",      "%",  0, 100, 0,      MOD_LIN },
    { "volume",   "%",  0, 100, 60,     MOD_LIN },
    { "spread",   "%",  0, 100, 50,     MOD_LIN },  /* the notes across the stereo field */
    { "glide",    "%",  0, 100, 0,      MOD_LIN },  /* a voice slides from its last note; at one */
                                                    /* voice (MIX voices 1) legato too */
    /* the scan envelope's rise, from where it is to 1, before scan dec (the owner, 2026-12-07: a
     * sweep that comes in slowly; the least, at once, as before) */
    { "scan att", "ms", 1, 5000, 1,     MOD_EXP },
};
/* spread: where each new note goes, by turns (left, right, nearer the middle, ...) */
static const float pan_seq[8] = { -1.0f, 1.0f, -0.5f, 0.5f, -0.75f, 0.75f, -0.25f, 0.25f };

struct voice {
    unsigned note, gate, age;
    float phase, subph, inc, ginc, vel, pan; /* ginc: the step the glide has reached */
    float env, senv;                        /* amplitude, scan */
    int srise;                              /* the scan envelope rising (scan att), then falling */
    int stage;                              /* 0 off, 1 attack, 2 decay/sustain, 3 release */
    float lp, bp;
    float bend, press, timbre, rel;         /* the note's own expression (MPE, poly aftertouch) */
};

typedef float frame_t[NL][LEN + 1];        /* +1: the first sample again, for interpolation */
typedef frame_t table_t[NF];
typedef frame_t atable_t[NFA];

/* An acoustic bank's source: middle C held RENDER_N frames, played through tsf with all its
 * layers and envelopes as gm plays it (the owner, 2026-12-07: the bank was the first layer's raw
 * sample to its loop's end, so our own font's string, choir, reed and brass were one frame 64
 * times over, their colour being in the layers' envelopes). Rendered a piece a builder step. */
#define RENDER_N        (2 * MOD_RATE)      /* 2 s */
#define RENDER_PIECE    256                 /* frames a step (left then right: bd->x's 2 LEN) */
#define RENDER_STEPS    (RENDER_N / RENDER_PIECE + 1)
#define TSF_ARENA       (64u << 10)         /* tsf's copy and its voices (gm's: 16 voices) */
struct render {
    unsigned char arena[TSF_ARENA] __attribute__((aligned(8)));
    tsf *f;
    uint32_t done, bank;                    /* frames rendered; 1 + the bank they are for */
    int16_t note[RENDER_N];
};

struct builder {                            /* a bank being made, a step a call */
    unsigned bank, step, active;
    struct render *rd;                      /* shared: where an acoustic bank is played (0 alone) */
    float re[NH + 1], im[NH + 1];           /* the frame being built: its spectrum, */
    float x[2 * LEN], acc[LEN];             /* drawn (or two periods of the sample), summed again */
    /* an acoustic bank: its sample (16 bits), the period and the span the frames are taken from */
    const uint8_t *smp;
    float per, span, win[2 * LEN];
};

/* The host's shared memory (abi 11): every bank once made, for all instances. The acoustic
 * banks are made only with it (2.6 MB): alone, an instance has the drawn banks. */
#define SH_MAGIC        0x57544234u         /* "WTB4": this layout */
struct shared {
    uint32_t magic, built, failed;          /* a bit a bank: made; not made (no font, no program) */
    struct render rd;
    struct builder b;
    float sine[LEN];
    table_t bank[NB_DRAWN];
    atable_t abank[NA];
};
static frame_t *bank_frames(struct shared *sh, unsigned b)
{
    return b < NB_DRAWN ? sh->bank[b] : sh->abank[b - NB_DRAWN];
}

struct state {
    const struct mod_host *host;
    float p[NP];
    float a_rate, d_rate, r_rate, s_rate, s_inc;   /* s_inc: the scan's rise a frame */
    unsigned clock;
    float lfo, mod_wheel;
    float bend, press, timbre;              /* the channel's: pitch bend (a ratio), pressure, timbre */
    struct voice v[NV];
    unsigned nv;                            /* new notes on v[0 .. nv) (the host's limit) */
    uint8_t held[16];                       /* nv 1: the keys held, the last played last */
    unsigned nheld;
    float sine[LEN];
    /* shared (sh): bank plays from sh->bank[bank]; want is the bank asked for, made when its
     * turn comes. Alone: t[cur] plays and the other builds (bl), then they swap. */
    struct shared *sh;
    unsigned cur, bank, want;
    struct builder bl;
    table_t t[2];
};

/* --- the banks' frames in the time domain: frame f (0-15) of bank b, LEN samples --- */
static float shape_basic(float ph, float x)     /* sine -> triangle -> saw -> square */
{
    float s = sinf(TWO_PI * ph), tri = ph < 0.25f ? 4 * ph : ph < 0.75f ? 2 - 4 * ph : 4 * ph - 4;
    float saw = 2 * ph - 1, sq = ph < 0.5f ? 1 : -1, a[4] = { s, tri, saw, sq };
    float y = x * 3;
    int i = (int)y;
    if (i >= 3)
        return sq;
    return a[i] + (y - i) * (a[i + 1] - a[i]);
}

static void draw_frame(unsigned b, unsigned f, float *out)
{
    float x = f / (float)(NF - 1), steps = 32 * powf(1 / 16.0f, x);
    unsigned i;
    for (i = 0; i < LEN; i++) {
        float ph = i / (float)LEN, y = 0;
        switch (b) {
        case B_BASIC:
            y = shape_basic(ph, x);
            break;
        case B_PWM: {                       /* a pulse, 50 % down to 3 % */
            float w = 0.5f - 0.47f * x;
            y = ph < w ? 1 : -1;
            y += 1 - 2 * w;                 /* no DC */
            break;
        }
        case B_SYNC: {                      /* a saw reset by a master: ratio 1 .. 6 */
            float r = 1 + 5 * x, q = ph * r;
            y = 2 * (q - (int)q) - 1;
            break;
        }
        case B_FOLD: {                      /* a sine driven into a folder: gain 1 .. 7 */
            float g = 1 + 6 * x;
            y = sinf(g * sinf(TWO_PI * ph) * 1.5707963f);
            break;
        }
        case B_STEPS: {                     /* a sine in fewer and fewer steps: 32 .. 2 */
            float s = sinf(TWO_PI * ph);
            y = floorf(s * steps * 0.5f + 0.5f) / (steps * 0.5f);
            break;
        }
        }
        out[i] = y;
    }
}

/* the additive banks' frames as spectra (sine amplitudes of harmonics 1 .. NH) */
static void draw_spectrum(unsigned b, unsigned f, float *im)
{
    static const uint8_t bars[9] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
    float x = f / (float)(NF - 1), c = 2 + 16 * x, n = 1 + 8 * x;
    unsigned h;
    for (h = 1; h <= NH; h++)
        im[h] = 0;
    if (b == B_FORMANT)                     /* harmonics under a peak moving from 2 to 18 */
        for (h = 1; h <= 48; h++) {
            float d = (h - c) / (1.5f + 0.15f * c);
            im[h] = expf(-d * d) + (h == 1 ? 0.3f : 0);
        }
    else                                    /* organ: drawbars pulled out one by one */
        for (h = 0; h < 9 && h < n; h++)
            im[bars[h]] += (h + 1 > n ? n - h : 1) / (1 + 0.2f * h);
}

/* --- the GM font (modules/gm reads the same, msdk/gmram.h): Shuttle's GM.FNT, unpacked to RAM;
 * on the computer, the host program's, or a test's own --- */
static const uint8_t *test_font;
static uint32_t test_font_len;
static const uint8_t *font_get(uint32_t *len)
{
    if (test_font) {
        *len = test_font_len;
        return test_font;
    }
    return gm_ram_font(len);
}

/* bytes, as the font has them: little-endian, at any address */
static unsigned rd16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | (uint32_t)rd16(p + 2) << 16; }

/* The sample a GM program plays at a key, from the SF2's preset, instrument and sample
 * headers (only the key ranges, the instrument, the sample and the root key are read):
 * into bd->smp, per, span; 0 if the font or the program isn't there. */
static int font_sample(struct builder *bd, unsigned prog, unsigned key)
{
    enum { PHDR, PBAG, PGEN, INST, IBAG, IGEN, SHDR, SMPL, NCH };
    static const char names[NCH][5] = { "phdr", "pbag", "pgen", "inst", "ibag", "igen", "shdr", "smpl" };
    const uint8_t *ch[NCH] = { 0 }, *p, *end, *font;
    uint32_t n[NCH] = { 0 }, len, i, b, g, start, stop, ls, le, rate, nsmp;
    int inst = -1, smp = -1, root = -1, corr;
    if (!(font = font_get(&len)) || len < 12 || memcmp(font, "RIFF", 4) || memcmp(font + 8, "sfbk", 4))
        return 0;
    end = font + (rd32(font + 4) + 8 < len ? rd32(font + 4) + 8 : len);
    for (p = font + 12; p + 12 <= end; p += 8 + ((rd32(p + 4) + 1) & ~1u)) {
        const uint8_t *q, *qe = p + 8 + rd32(p + 4);
        if (memcmp(p, "LIST", 4) || qe > end)
            continue;
        for (q = p + 12; q + 8 <= qe; q += 8 + ((rd32(q + 4) + 1) & ~1u))
            for (i = 0; i < NCH; i++)
                if (!memcmp(q, names[i], 4) && q + 8 + rd32(q + 4) <= qe)
                    ch[i] = q + 8, n[i] = rd32(q + 4);
    }
    for (i = 0; i < NCH; i++)
        if (!ch[i])
            return 0;
    for (i = 0; inst < 0 && i + 1 < n[PHDR] / 38; i++) {   /* the preset: its zone over the key */
        const uint8_t *h = ch[PHDR] + 38 * i;
        if (rd16(h + 20) != prog || rd16(h + 22) != 0)
            continue;
        for (b = rd16(h + 24); inst < 0 && b < rd16(h + 38 + 24) && (b + 1) * 4 < n[PBAG]; b++) {
            unsigned lo = 0, hi = 127;
            for (g = rd16(ch[PBAG] + 4 * b); g < rd16(ch[PBAG] + 4 * b + 4) && g * 4 < n[PGEN]; g++) {
                const uint8_t *e = ch[PGEN] + 4 * g;
                if (rd16(e) == 43)
                    lo = e[2], hi = e[3];
                else if (rd16(e) == 41 && key >= lo && key <= hi)
                    inst = (int)rd16(e + 2);
            }
        }
    }
    if (inst < 0 || (uint32_t)(inst + 1) >= n[INST] / 22)
        return 0;
    for (b = rd16(ch[INST] + 22 * inst + 20); smp < 0 && b < rd16(ch[INST] + 22 * inst + 42) &&
                                               (b + 1) * 4 < n[IBAG]; b++) {
        unsigned lo = 0, hi = 127;
        int r = -1;
        for (g = rd16(ch[IBAG] + 4 * b); g < rd16(ch[IBAG] + 4 * b + 4) && g * 4 < n[IGEN]; g++) {
            const uint8_t *e = ch[IGEN] + 4 * g;
            if (rd16(e) == 43)
                lo = e[2], hi = e[3];
            else if (rd16(e) == 58)
                r = (int)(int16_t)rd16(e + 2);
            else if (rd16(e) == 53 && key >= lo && key <= hi)
                smp = (int)rd16(e + 2), root = r;
        }
    }
    if (smp < 0 || (uint32_t)smp >= n[SHDR] / 46)
        return 0;
    p = ch[SHDR] + 46 * smp;
    start = rd32(p + 20), stop = rd32(p + 24), ls = rd32(p + 28), le = rd32(p + 32), rate = rd32(p + 36);
    if (root < 0 || root > 127)
        root = p[40];
    corr = (int8_t)p[41];
    nsmp = n[SMPL] / 2;
    if (stop > nsmp || start >= stop || rate < 8000 || rd16(p + 44) & 0x8000)
        return 0;
    if (le > ls && le <= stop && ls >= start)   /* to the loop's end: past it the sample isn't played */
        stop = le;
    /* its own pitch is the root less the correction (played with it, it sounds at the root) */
    bd->per = rate / (440.0f * powf(2.0f, (root - 69 - corr / 100.0f) / 12.0f));
    bd->span = (float)(stop - start) - 2 * bd->per - 2;
    bd->smp = ch[SMPL] + 2 * start;
    if (bd->per < 8 || bd->span < 0)
        return 0;
    for (i = 0; i < 2 * LEN; i++)           /* Hann, over the two periods */
        bd->win[i] = (0.5f - 0.5f * cosf(TWO_PI * i / (2 * LEN))) / 32768.0f;
    return 1;
}

/* Snapshot w of frame f of an acoustic bank: two periods of the note, resampled to 2 LEN,
 * windowed. A frame's AW snapshots spread over its stretch of the note (half way to each
 * neighbour), so its levels are the stretch's, not one moment's: an ensemble's beating, caught
 * differently at each moment, made neighbouring frames as far apart as the whole bank (the
 * owner, 2026-12-07: 16 frames, not 64, each the average of its stretch). The frames crowd the
 * start (the square of f), where a sound changes fastest. */
static void take_frame(struct builder *bd, unsigned f, unsigned w)
{
    float x = ((float)f + ((float)w + 0.5f) / AW - 0.5f) / (NFA - 1), pos, d = bd->per / LEN;
    unsigned i;
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    pos = x * x * bd->span;
    for (i = 0; i < 2 * LEN; i++) {
        float q = pos + i * d, fr, a, b;
        unsigned j = (unsigned)q;
        fr = q - j;
        a = (float)(int16_t)rd16(bd->smp + 2 * j), b = (float)(int16_t)rd16(bd->smp + 2 * j + 2);
        bd->x[i] = (a + fr * (b - a)) * bd->win[i];
    }
}

/* Building a frame, in steps small enough for the time left in a block (ST_* of them a
 * frame): the frame drawn; its DFT, CHUNK harmonics a step (the additive banks give their
 * spectrum at once); the levels summed from the lowest harmonic up, CHUNK a step, each
 * level copied out when its top harmonic is in; all levels scaled to the full one's peak. */
#define CHUNK           16
#define ST_DFT          1                   /* steps: 0 draw, 1..8 DFT, 9..16 sum, 17 scale */
#define ST_SUM          (ST_DFT + NH / CHUNK)
#define ST_SCALE        (ST_SUM + NH / CHUNK)
#define ST_N            (ST_SCALE + 1)
/* An acoustic frame: the sample taken; its DFT over two periods at the harmonics' bins, half as
 * many a step (twice the points); the sum and the scale as above. Each harmonic keeps its
 * level and takes a fixed phase (Schroeder's: a low peak), the same in every frame, so two
 * frames mixed by the scan never cancel. */
#define ACHUNK          8
#define AST_SUM         (ST_DFT + AW * NH / ACHUNK)
#define AST_SCALE       (AST_SUM + NH / CHUNK)
#define AST_N           (AST_SCALE + 1)

/* A piece of the note an acoustic bank is made from: 0 while there is more, 1 when it is all
 * there (bd->smp, per, span set as font_sample sets them), -1 when it can't be (no font, the
 * program not in it, no room). */
static int render_step(struct builder *bd, unsigned prog)
{
    struct render *rd = bd->rd;
    float *buf = bd->x;                     /* (2 LEN: a piece's left and right) */
    unsigned i, n;
    if (rd->bank != bd->bank + 1) {         /* a new note: the font's tables, a copy, the key down */
        const uint8_t *font;
        uint32_t len;
        int pi;
        rd->bank = bd->bank + 1, rd->done = 0, rd->f = 0;
        if (!(font = font_get(&len)) || !gm_font_tables(font, len))
            return rd->bank = 0, -1;
        heap = rd->arena, heap_left = sizeof rd->arena;
        if (!(rd->f = tsf_copy(GM_TABLES->f)) || (uintptr_t)rd->f->fontSamples & 1
                || (pi = tsf_get_presetindex(rd->f, 0, (int)prog)) < 0)
            return rd->bank = 0, -1;
        tsf_set_output(rd->f, TSF_STEREO_UNWEAVED, MOD_RATE, 0);   /* (the only output gm's tsf has) */
        tsf_set_max_voices(rd->f, 8);
        if (!tsf_channel_set_presetindex(rd->f, 0, pi)
                || !tsf_channel_note_on(rd->f, 0, GM_KEY, 100.0f / 127.0f))  /* (on a channel, as gm) */
            return rd->bank = 0, -1;
    }
    if (rd->done < RENDER_N) {
        n = RENDER_N - rd->done < RENDER_PIECE ? RENDER_N - rd->done : RENDER_PIECE;
        tsf_render_float(rd->f, buf, (int)n, 0);
        for (i = 0; i < n; i++) {           /* (each frame is scaled to its peak later: the level is free) */
            float y = (buf[i] + buf[n + i]) * 13000.0f;
            rd->note[rd->done + i] = (int16_t)(y > 32767.0f ? 32767 : y < -32768.0f ? -32768 : y);
        }
        rd->done += n;
        return 0;
    }
    bd->smp = (const uint8_t *)rd->note;    /* (rd16 reads it as the font's bytes: both little-endian) */
    bd->per = MOD_RATE / (440.0f * powf(2.0f, (GM_KEY - 69) / 12.0f));
    bd->span = (float)RENDER_N - 2 * bd->per - 2;
    for (i = 0; i < 2 * LEN; i++)           /* Hann, over the two periods (as font_sample) */
        bd->win[i] = (0.5f - 0.5f * cosf(TWO_PI * i / (2 * LEN))) / 32768.0f;
    return 1;
}

/* One step of making bank b->bank into t; 1 when the bank is done, -1 when it can't be. */
static int build_step(struct builder *bd, const float *sine, frame_t *t)
{
    unsigned b = bd->bank, ac = b >= NB_DRAWN, nst = ac ? AST_N : ST_N;
    unsigned sum = ac ? AST_SUM : ST_SUM, scale = ac ? AST_SCALE : ST_SCALE;
    unsigned f = bd->step / nst, k = bd->step % nst, h, i, l;
    if (k == 0) {
        if (ac) {
            if (f == 0) {                   /* the note first: played (shared), or the raw sample */
                int r = bd->rd ? render_step(bd, gm_prog[b - NB_DRAWN]) : font_sample(bd, gm_prog[b - NB_DRAWN], GM_KEY);
                if (r < 0 || (!bd->rd && !r)) {
                    bd->active = 0;
                    return -1;
                }
                if (bd->rd && !r)
                    return 0;               /* more of the note: the step stays */
            }
            take_frame(bd, f, 0);
        } else if (b == B_FORMANT || b == B_ORGAN) {
            draw_spectrum(b, f, bd->im);
            for (h = 1; h <= NH; h++)
                bd->re[h] = 0;
            bd->step += ST_SUM - 1;         /* no DFT */
        } else
            draw_frame(b, f, bd->x);
        for (i = 0; i < LEN; i++)
            bd->acc[i] = 0;
    } else if (ac && k < sum) {             /* snapshot w's DFT, chunk c; the powers summed in re */
        unsigned c = (k - ST_DFT) % (NH / ACHUNK), w = (k - ST_DFT) / (NH / ACHUNK);
        if (c == 0 && w > 0)
            take_frame(bd, f, w);
        for (h = 1 + c * ACHUNK; h <= (c + 1) * ACHUNK; h++) {
            float re = 0, im = 0, m;
            unsigned j;
            for (i = 0; i < 2 * LEN; i++) { /* bin 2h of 2 LEN: h cycles a LEN */
                j = h * i & (LEN - 1);
                re += bd->x[i] * sine[(j + LEN / 4) & (LEN - 1)];
                im += bd->x[i] * sine[j];
            }
            bd->re[h] = (w ? bd->re[h] : 0) + re * re + im * im;
            if (w == AW - 1) {              /* the last: the level, its fixed phase */
                m = sqrtf(bd->re[h] / AW) * (2.0f / LEN);
                j = h * h & (LEN - 1);      /* pi h^2 / NH */
                bd->re[h] = m * sine[(j + LEN / 4) & (LEN - 1)], bd->im[h] = m * sine[j];
            }
        }
    } else if (k < sum) {
        for (h = 1 + (k - ST_DFT) * CHUNK; h <= (k - ST_DFT + 1) * CHUNK; h++) {
            float re = 0, im = 0;
            for (i = 0; i < LEN; i++) {
                unsigned j = h * i & (LEN - 1);
                re += bd->x[i] * sine[(j + LEN / 4) & (LEN - 1)];
                im += bd->x[i] * sine[j];
            }
            bd->re[h] = re * (2.0f / LEN), bd->im[h] = im * (2.0f / LEN);
        }
    } else if (k < scale) {
        for (h = 1 + (k - sum) * CHUNK; h <= (k - sum + 1) * CHUNK; h++) {
            float re = bd->re[h], im = bd->im[h];
            if (re * re + im * im >= 1e-10f)
                for (i = 0; i < LEN; i++) {
                    unsigned j = h * i & (LEN - 1);
                    bd->acc[i] += re * sine[(j + LEN / 4) & (LEN - 1)] + im * sine[j];
                }
            for (l = 0; l < NL; l++)        /* a level's last harmonic: that level done */
                if (h == NH >> l)
                    memcpy(t[f][l], bd->acc, LEN * sizeof *bd->acc);
        }
    } else {
        float peak = 0, gain;
        for (i = 0; i < LEN; i++)
            if (fabsf(t[f][0][i]) > peak)
                peak = fabsf(t[f][0][i]);
        gain = peak > 1e-6f ? 1 / peak : 1;
        if (ac && peak < 1e-4f && f > 0)    /* the sample silent there: the frame before again */
            memcpy(t[f], t[f - 1], sizeof t[f]);
        else
            for (l = 0; l < NL; l++) {
                for (i = 0; i < LEN; i++)
                    t[f][l][i] *= gain;
                t[f][l][LEN] = t[f][l][0];
            }
    }
    if (++bd->step >= (ac ? NFA : NF) * nst) {
        bd->active = 0;
        if (bd->rd)
            bd->rd->bank = 0;
        return 1;
    }
    return 0;
}

/* Toward the bank asked for, a step a block; when it is there it plays. */
static void bank_step(struct state *s)
{
    if (s->sh) {
        struct shared *sh = s->sh;
        int r;
        if (sh->built & 1u << s->want) {
            s->bank = s->want;
            return;
        }
        if (sh->failed & 1u << s->want)     /* not to be made: the bank it has plays on */
            return;
        if (!sh->b.active)                  /* the builder is free: this one's bank next */
            sh->b.bank = s->want, sh->b.step = 0, sh->b.active = 1;
        r = build_step(&sh->b, sh->sine, bank_frames(sh, sh->b.bank));
        if (r > 0)
            sh->built |= 1u << sh->b.bank;
        else if (r < 0)
            sh->failed |= 1u << sh->b.bank;
        if (sh->built & 1u << s->want)      /* done: it plays from this block, as alone */
            s->bank = s->want;
        return;
    }
    if (!s->bl.active) {
        if (s->want == s->bank)
            return;
        s->bl.bank = s->want, s->bl.step = 0, s->bl.active = 1;
    }
    if (build_step(&s->bl, s->sine, s->t[!s->cur]))
        s->cur = !s->cur, s->bank = s->bl.bank;
}

/* Steps of the builder a bank takes (build_step), for prepare's percent */
static unsigned bank_steps(unsigned b) { return b >= NB_DRAWN ? NFA * AST_N + RENDER_STEPS : NF * ST_N; }

/* 2.5: every bank made at start-up, while the splash is up (about 2 s on the unit, the owner's
 * choice, 2026-12-07: a bank turned to then plays at once, where it took 0.4 s, or 2.2 s from the
 * font, a step a block). A piece a call, so the bar moves; the percent of the steps done. */
#define PREP_STEPS      64
static int prepare(void *mem)
{
    struct state *s = mem;
    struct shared *sh = s->sh;
    unsigned b, n, all = 0, done = 0;
    int r;
    if (!sh)
        return 100;                         /* alone: the drawn banks as asked, as ever */
    for (n = 0; n < PREP_STEPS; n++) {
        if (!sh->b.active) {
            for (b = 0; b < NB && (sh->built | sh->failed) >> b & 1; b++)
                ;
            if (b == NB)
                return 100;
            sh->b.bank = b, sh->b.step = 0, sh->b.active = 1;
        }
        r = build_step(&sh->b, sh->sine, bank_frames(sh, sh->b.bank));
        if (r > 0)
            sh->built |= 1u << sh->b.bank;
        else if (r < 0)
            sh->failed |= 1u << sh->b.bank;
    }
    for (b = 0; b < NB; b++) {
        all += bank_steps(b);
        if ((sh->built | sh->failed) >> b & 1)
            done += bank_steps(b);
    }
    if (sh->b.active)
        done += sh->b.step + (sh->b.bank >= NB_DRAWN && sh->rd.bank == sh->b.bank + 1 ? sh->rd.done / RENDER_PIECE : 0);
    return done >= all ? 99 : (int)(done * 100u / all);
}

static float coef(float ms) { return 1.0f - expf(-1000.0f / (ms * MOD_RATE)); }

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    s->a_rate = coef(s->p[P_ATTACK] / 1.466f); /* toward 1.3: at 1 in the time given */
    s->d_rate = coef(s->p[P_DECAY] / 6.9f);
    s->r_rate = coef(s->p[P_RELEASE] / 6.9f);
    s->s_rate = coef(s->p[P_SCAN_DEC] / 6.9f);
    s->s_inc = 1000.0f / (s->p[P_SCAN_ATT] * MOD_RATE);   /* straight up: 1 in the time given */
    if (i == P_BANK) {
        unsigned b = (unsigned)(x + 0.5f);
        if (b >= NB || (!s->sh && b >= NB_DRAWN))   /* alone: the drawn banks only */
            return;
        s->want = b;
        if (!s->sh) {                       /* alone: a build of another bank starts again */
            if (b == s->bank)
                s->bl.active = 0;
            else if (s->bl.active && s->bl.bank != b)
                s->bl.bank = b, s->bl.step = 0;
        }
        if (s->sh && s->sh->built & 1u << b)
            s->bank = b;                    /* made before: at once */
    }
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->bend = 1.0f;
    s->host = host;
    s->nv = NV;
    for (i = 0; i < LEN; i++)
        s->sine[i] = sinf(TWO_PI * i / LEN);
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    if (host->shared && (s->sh = host->shared(host->host_ctx, sizeof *s->sh))) {
        struct shared *sh = s->sh;
        if (sh->magic != SH_MAGIC) {        /* new: nothing made yet */
            memset(sh, 0, sizeof *sh);
            memcpy(sh->sine, s->sine, sizeof sh->sine);
            sh->magic = SH_MAGIC;
        }
        sh->b.rd = &sh->rd;
        if (!(sh->built & 1) && !sh->b.active) {    /* the first bank at once, once */
            sh->b.bank = 0, sh->b.step = 0, sh->b.active = 1;
            while (!build_step(&sh->b, sh->sine, sh->bank[0]))
                ;
            sh->built |= 1;
        }
        if (!(sh->built & 1)) {             /* the builder was busy on another: whatever is made */
            for (i = 0; i < NB && !(sh->built & 1u << i); i++)
                ;
            if (i == NB)
                return 0;
            s->bank = s->want = i;
        }
        set_param(s, 0, s->p[0]);
        return 1;
    }
    s->sh = 0;
    s->bl.bank = 0, s->bl.step = 0, s->bl.active = 1, s->cur = 1;
    while (!build_step(&s->bl, s->sine, s->t[0]))  /* the first bank at once (loading is silent anyway) */
        ;
    s->cur = 0, s->bank = s->want = 0;
    set_param(s, 0, s->p[0]);
    return 1;
}

/* the held keys (one voice) without key */
static void unhold(struct state *s, unsigned key)
{
    unsigned i, j = 0;
    for (i = 0; i < s->nheld; i++)
        if (s->held[i] != key)
            s->held[j++] = s->held[i];
    s->nheld = j;
}

static float note_inc(unsigned note) { return 440.0f * powf(2.0f, ((int)note - 69) / 12.0f) / MOD_RATE; }

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    struct voice *v = &s->v[0];
    unsigned i;
    if (s->nv == 1) {                       /* one voice: a key over a held one is legato */
        int legato = v->gate && v->stage && s->nheld > 0;
        unhold(s, note);
        if (s->nheld == 16)
            unhold(s, s->held[0]);
        s->held[s->nheld++] = (uint8_t)note;
        if (legato) {                       /* the note glides there: no new envelopes */
            v->note = note, v->inc = note_inc(note);
            return;
        }
    } else
        s->nheld = 0;
    for (i = 0; i < NV; i++)
        if (s->v[i].note == note && s->v[i].stage) {
            v = &s->v[i];
            break;
        }
    if (i == NV)
        for (i = 0; i < s->nv; i++) {
            if (!s->v[i].stage) {
                v = &s->v[i];
                break;
            }
            if (s->v[i].age < v->age)
                v = &s->v[i];
        }
    if (!v->stage)                          /* (the scan from 0: a rise starts at the bottom) */
        v->lp = v->bp = 0, v->phase = v->subph = 0, v->senv = 0;
    v->bend = 1, v->press = v->timbre = 0, v->rel = 1;
    v->note = note;
    v->gate = 1;
    v->age = ++s->clock;
    v->pan = pan_seq[s->clock & 7];
    v->inc = note_inc(note);
    if (!v->stage || s->p[P_GLIDE] <= 0.0f)
        v->ginc = v->inc;                   /* from silence: no slide from the last note */
    v->vel = vel / 127.0f;
    v->stage = 1;
    if (s->s_inc * MOD_BLOCK >= 1.0f)       /* in a block or less: at once */
        v->senv = 1, v->srise = 0;
    else
        v->srise = 1;                       /* from where it is: a sounding voice's again doesn't jump */
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned i;
    if (s->nv == 1 && s->nheld) {
        struct voice *v = &s->v[0];
        unhold(s, note);
        if (v->note == note && v->gate && s->nheld) {   /* back to the key still held, legato */
            v->note = s->held[s->nheld - 1], v->inc = note_inc(v->note);
            return;
        }
    }
    for (i = 0; i < NV; i++)
        if (s->v[i].note == note && s->v[i].gate)
            s->v[i].gate = 0, s->v[i].stage = 3;
}

static float lfo_sine(float ph)             /* a sine from a phase 0-1 (parabolas) */
{
    float x = ph - (float)(int)ph, y;
    x = x < 0.5f ? x : x - 1.0f;
    y = 8.0f * x - 16.0f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    frame_t *t;
    float res = s->p[P_RES] / 100.0f, damp = 2.0f * (1.0f - res), g, a1, a2, a3;
    float sus = s->p[P_SUSTAIN] / 100.0f, vol = s->p[P_VOLUME] / 100.0f * 0.345f, sub = s->p[P_SUB] / 100.0f;
    float pos0 = s->p[P_POS] / 100.0f, reach = s->p[P_SCAN_ENV] / 100.0f;
    float lfo_amt = s->p[P_SCAN_LFO] / 100.0f + s->mod_wheel, lfo;
    unsigned sync = (unsigned)(s->p[P_LFO_SYNC] + 0.5f), i, k;
    float period = mt_period(s->host, sync), rate = s->p[P_LFO_RATE];
    float fc0 = s->p[P_CUTOFF] > 18000.0f ? 18000.0f : s->p[P_CUTOFF];
    if (s->want != s->bank)                 /* a new bank: one step a block */
        bank_step(s);
    t = s->sh ? bank_frames(s->sh, s->bank) : s->t[s->cur];
    unsigned nf = s->bank >= NB_DRAWN ? NFA : NF;
    if (period > 0.0f) {                    /* the LFO on the beat */
        rate = MOD_RATE / period;
        s->lfo = mt_follow(s->lfo, mt_phase(s->host, sync));
    }
    s->lfo += rate * n / MOD_RATE;
    s->lfo -= (int)s->lfo;
    lfo = 0.5f * lfo_amt * lfo_sine(s->lfo);
    /* the filter: a zero-delay state-variable low-pass (stable at any cutoff), once a block */
    g = tanf(3.14159265f * fc0 / MOD_RATE);
    a1 = 1.0f / (1.0f + g * (g + damp)), a2 = g * a1, a3 = g * a2;
    memset(left, 0, n * sizeof *left);
    memset(right, 0, n * sizeof *right);
    /* glide: a time constant of 5 ms to 1.3 s; 1 - e^-x as x / (1 + x), x a tenth at most */
    float gx = s->p[P_GLIDE] > 0.0f ? (float)n / (0.005f * MOD_RATE * powf(2.0f, s->p[P_GLIDE] * 0.08f)) : 0.0f;
    float gk = gx > 0.0f ? gx / (1.0f + gx) : 1.0f;
    for (k = 0; k < NV; k++) {
        struct voice *v = &s->v[k];
        float pos, fpos, a, p = v->pan * s->p[P_SPREAD] / 100.0f;
        float gl = vol * (p > 0 ? 1.0f - p : 1.0f), gr = vol * (p < 0 ? 1.0f + p : 1.0f);  /* the middle as before */
        unsigned f0, f1, l = 0;
        const float *w0, *w1;
        float inc, pr = v->press + s->press, tb = v->timbre + s->timbre;
        if (!v->stage)
            continue;
        v->ginc += (v->inc - v->ginc) * gk;
        inc = v->ginc * s->bend * v->bend;
        pr = pr > 1 ? 1 : pr, tb = tb > 1 ? 1 : tb;
        gl *= 1.0f + 0.5f * pr, gr *= 1.0f + 0.5f * pr;   /* pressure: louder; timbre: the scan on */
        /* the scan position once a block: position + envelope + LFO + timbre, 0..1 */
        pos = pos0 + reach * v->senv + lfo + 0.5f * tb;
        pos = pos < 0 ? 0 : pos > 1 ? 1 : pos;
        fpos = pos * (nf - 1);
        f0 = (unsigned)fpos;
        f1 = f0 + 1 < nf ? f0 + 1 : f0;
        a = fpos - f0;
        while (l < NL - 1 && (float)(NH >> l) * inc > 0.5f)   /* the level with no harmonic past Nyquist */
            l++;
        w0 = t[f0][l], w1 = t[f1][l];
        /* The voice's state in locals for the block: left and right are floats too, so with
         * it in the struct every store to them reloaded it (2026-11-14: the same sums, as polysaw) */
        float ph = v->phase, subph = v->subph, env = v->env, lp = v->lp, bp = v->bp;
        const float vel = v->vel, rel = v->rel, a_rate = s->a_rate, d_rate = s->d_rate, r_rate = s->r_rate;
        const float *const sine = s->sine;
        int stage = v->stage;
        for (i = 0; i < n; i++) {
            float x = ph * LEN, fr, y0, y1, y, v1, v2, v3;
            unsigned j = (unsigned)x;
            fr = x - j;
            y0 = w0[j] + fr * (w0[j + 1] - w0[j]);
            y1 = w1[j] + fr * (w1[j + 1] - w1[j]);
            y = y0 + a * (y1 - y0);
            if (sub > 0)                    /* a sine an octave down */
                y += sub * sine[(unsigned)(subph * LEN) & (LEN - 1)];
            if ((subph += 0.5f * inc) >= 1.0f)
                subph -= 1.0f;
            if ((ph += inc) >= 1.0f)
                ph -= 1.0f;
            switch (stage) {
            case 1:
                env += (1.3f - env) * a_rate;
                if (env >= 1.0f)
                    env = 1.0f, stage = 2;
                break;
            case 2:
                env += (sus - env) * d_rate;
                break;
            case 3:
                env -= env * r_rate * rel;
                if (env < 5.6e-4f)              /* -65 dB under its peak */
                    env = 0.0f, stage = 0;
                break;
            }
            v3 = y - lp;                    /* bp, lp: the integrators' states */
            v1 = a1 * bp + a2 * v3;
            v2 = lp + a2 * bp + a3 * v3;
            bp = 2 * v1 - bp;
            lp = 2 * v2 - lp;
            left[i] += v2 * env * vel * gl;
            right[i] += v2 * env * vel * gr;
        }
        v->phase = ph, v->subph = subph, v->env = env, v->lp = lp, v->bp = bp, v->stage = stage;
        if (v->srise) {
            if ((v->senv += s->s_inc * n) >= 1.0f)
                v->senv = 1.0f, v->srise = 0;
        } else {
            v->senv -= v->senv * s->s_rate * n;
            if (v->senv < 0)
                v->senv = 0;
        }
    }
}

/* expression from the host (abi 6): bend, pressure and timbre for a note (its voice) or
 * for all; the release velocity of a note about to end */
static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = mem;
    unsigned i;
    if (note < 0) {
        if (kind == MOD_X_BEND)
            s->bend = powf(2.0f, value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            s->press = value;
        else if (kind == MOD_X_TIMBRE)
            s->timbre = value;
        return;
    }
    for (i = 0; i < NV; i++) {
        struct voice *v = &s->v[i];
        if (v->note != (unsigned)note || !v->stage)
            continue;
        if (kind == MOD_X_BEND)
            v->bend = powf(2.0f, value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            v->press = value;
        else if (kind == MOD_X_TIMBRE)
            v->timbre = value;
        else if (kind == MOD_X_RELEASE && v->gate && value > 0)
            v->rel = powf(2.0f, 2.0f * value - 1.0f);   /* 64: as set; harder: up to twice as fast */
    }
}

static void cc(void *mem, unsigned c, unsigned value)
{
    struct state *s = mem;
    if (c == 1)                             /* the mod wheel: more LFO on the scan */
        s->mod_wheel = value / 127.0f;
}

static const char *label(unsigned i, float x)
{
    int v = (int)(x + 0.5f);
    if (i == P_BANK) {
        uint32_t n;
        if (v >= NB_DRAWN && v < NB && !font_get(&n))
            return "no font";
        return v >= 0 && v < NB ? bank_names[v] : 0;
    }
    if (i == P_LFO_SYNC)
        return v >= 0 && v < MT_N ? mt_names[v] : 0;
    return 0;
}

static void voices(void *mem, unsigned n)
{
    struct state *s = mem;
    s->nv = n < 1 ? 1 : n > NV ? NV : n;
}

/* The panel's pages: the four that matter first (saved songs keep the params' order). */
/* scan: what moves the position after the knob, the scan envelope's rise and fall and the LFO's
 * amount and rate (2026-12-07: they had been apart, the rise new). Five pages (the UX budget):
 * the LFO's sync went to source's spare knob. */
static const uint8_t page_map[5 * 4] = {
    P_POS, P_SCAN_ENV, P_CUTOFF, P_RES,
    P_BANK, P_SUB, P_LFO_SYNC, MOD_PAGE_NONE,
    P_ATTACK, P_DECAY, P_SUSTAIN, P_RELEASE,
    P_SCAN_ATT, P_SCAN_DEC, P_SCAN_LFO, P_LFO_RATE,
    P_VOLUME, P_SPREAD, P_GLIDE, MOD_PAGE_NONE,
};
static const char *const page_names[5] = { "play", "source", "env", "scan", "voice" };

/* The pictures (2.3): the env page the volume's envelope, the scan page the scan's (its rise and
 * fall, nothing held), a sounding note on each */
static const uint8_t page_view[5] = { MOD_VIEW_NONE, MOD_VIEW_NONE, MOD_VIEW_ENV, MOD_VIEW_ENV, MOD_VIEW_NONE };
static int view(void *mem, unsigned page, struct mod_view *o)
{
    struct state *s = mem;
    unsigned i;
    float sus = s->p[P_SUSTAIN] / 100.0f;
    if (page == 3)
        mod_view_adsr(o, s->p[P_SCAN_ATT], s->p[P_SCAN_DEC], 0, 0, -1);
    else
        mod_view_adsr(o, s->p[P_ATTACK], s->p[P_DECAY], sus, s->p[P_RELEASE], -1);
    for (i = 0; i < NV; i++)
        if (s->v[i].stage) {
            o->at = (int16_t)(page == 3 ? mod_view_adsr_at(o, s->v[i].srise ? 1 : 2, s->v[i].senv, 0)
                                        : mod_view_adsr_at(o, s->v[i].stage, s->v[i].env, sus));
            break;
        }
    return mod_view_hash(o, sizeof *o, 1);
}

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "wavetable", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    cc, 0, 0, label, 0,
    "Wavetable, 8 voices: 7 drawn banks, 5 from the GM font, scanned by envelope and LFO.",
    expr,
    0, voices,
    5, page_map, page_names,
    0, 0, 0,                                /* grid */
    0,                                      /* status */
    0, 0, { 0 }, 0,                         /* cost, version, cost_m, pad */
    0, 0, 0, 0, 0, 0,                       /* save, load; picks; source, chop */
    page_view, view, 0,
    0, 0,                                   /* tables */
    prepare,
};
