/* wavedrum: a drum kit of wavetable sweeps (msdk/module.h), a prototype (docs/ux/WAVE_DRUMS.md).
 * Each drum is a fixed structure: a sweep through a bank of single-cycle frames (from a start
 * position to an end, in a time and with a curve), with the pitch falling as it goes, plus
 * noise through a band and a click. Some structures add a second sweep at an inharmonic ratio
 * (metal, hat) or noise in bursts (clap). The keys are the drums module's, by the place in the
 * octave, so a part moves between the two engines unchanged:
 *
 *   C kick    C# zap     D snare    D# clap    E metal    F tom 1
 *   F# hat    G tom 2    G# hat (pedal)        A tom 3    A# hat (open)   B tom 4
 *
 * The three hats are one voice, so each chokes the others. Velocity is the level and pushes the
 * sweep's start further (a harder hit, brighter). Each octave above C2-B2 starts the sweeps 12 %
 * further, each below 12 % less: another variant of the same kit is another key, not a lock.
 *
 * The shape page (2026-11-19, ideas from a manual of another drum machine: the ideas only) gives
 * each drum its own three: a tone drum (kick, zap, snare, tom) the click's shape (noise, pulse,
 * chirp, sine, thump), how the sweep scans (once, back, loop, swing, random) and FM from a sine;
 * the clap how many claps, their spread and how random; metal and the hat the click's shape, sum
 * to ring, and the second sweep's ratio (8 sets). The noise band's ends are colours (brown, pink;
 * white at the top), and a drop below 0 sweeps up. All of it chosen once a control step, so a
 * drum not using it pays nothing.
 *
 * The banks are drawn here in code (no samples): each frame's harmonics, by formula or by a DFT
 * of a shape drawn in time, then built again band-limited for each octave (8 levels, 128
 * harmonics down to 1), as wavetable's. They are made only in the host's shared memory (1.6 MB,
 * every instance's), a bank when a drum first uses it (a sounding drum's first).
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include <string.h>
#include "module.h"

#define LEN             256                 /* samples a frame */
#define NH              128                 /* harmonics in the top level */
#define NFR             16                  /* frames a bank */
#define NL              8                   /* band-limited levels: NH >> l harmonics */
#define TWO_PI          6.2831853f
#define CTL             8                   /* samples between control steps */

/* Logarithm and powers without newlib's powf, which a GCC-built module can't link (it keeps
 * constants DP-relative: docs/MODULES.md). ln_: the exponent's bits, then the series of
 * atanh on the mantissa (1-2), to about 1e-6. */
static float ln_(float x)
{
    union { float f; uint32_t u; } v;
    float m, t, t2;
    int e;
    if (!(x > 0))
        return -100.0f;
    v.f = x;
    e = (int)((v.u >> 23) & 255) - 127;
    v.u = (v.u & 0x7FFFFFu) | 0x3F800000u;
    m = v.f, t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
    return 2.0f * t * (1.0f + t2 * (1.0f / 3 + t2 * (1.0f / 5 + t2 * (1.0f / 7)))) + (float)e * 0.6931472f;
}
/* 2^x without newlib's expf, which on the chip is a call through its error checks (finitef,
 * errno): three of them a voice every control step were most of a playing drum's cost. The
 * exponent's bits times a fit of 2^f on 0..1, to 1e-7 (2026-11-19). */
static inline float exp2_(float x)
{
    union { float f; uint32_t u; } v;
    float f;
    int i;
    x = x < -126.0f ? -126.0f : x > 126.0f ? 126.0f : x;
    i = (int)x;
    i -= (float)i > x;                      /* floor */
    f = x - (float)i;
    v.u = (uint32_t)(i + 127) << 23;
    return v.f * (0.999999896f + f * (0.693154616f + f * (0.240140787f + f * (0.0558632584f
                  + f * (0.00894622494f + f * 0.00189510864f)))));
}
static inline float sqrtf_(float x) { return x > 0 ? exp2_(0.5f * ln_(x) * 1.4426950f) : 0; }   /* (no libm sqrtf: errno) */
static inline float exp_(float x) { return exp2_(x * 1.4426950f); }
static inline float pow_(float a, float b) { return exp2_(b * ln_(a) * 1.4426950f); }

enum { K_KICK, K_ZAP, K_SNARE, K_CLAP, K_METAL, K_TOM, K_HAT, ND };
enum { B_SINE, B_TRISQ, B_PULSE, B_SYNC, B_TILT, B_METAL, B_BITS, B_FORMANT,
       B_CRUSH, B_FOLD, B_NOISY, B_COMB, NB };
static const char *const drum_names[ND + 1] = { "kick", "zap", "snare", "clap", "metal", "tom", "hat", "all" };
static const char *const bank_names[NB] = { "sine", "trisq", "pulse", "sync", "tilt", "metal", "bits", "formnt",
                                            "crush", "fold", "noisy", "comb" };

/* a drum's twelve, in this order on its pick pages */
enum { D_BANK, D_START, D_END,              /* wave */
       D_SWEEP, D_CURVE, D_DROP,            /* motion */
       D_TUNE, D_DECAY, D_LEVEL,            /* body */
       D_NOISE, D_BAND, D_CLICK,            /* noise */
       DN };
enum { P_TONE, P_KDECAY, P_CRUNCH, P_VOLUME, P_SW, P_SM, P_SB, P_SN, P_DRUM0 };
#define P_D(d, k)       (P_DRUM0 + (d) * DN + (k))
/* The shape page (2026-11-19, after the first twelve, so a song's names still land): its chooser,
 * then three a drum, each drum's own three. A tone drum (kick, zap, snare, tom): the click's
 * shape, how the sweep scans, FM. The clap: how many claps, their spread, how random. Metal and
 * hat: the click's shape, sum to ring, the second sweep's ratio. */
#define P_SX            P_D(ND, 0)
#define P_E(d, k)       (P_SX + 1 + (d) * 3 + (k))
#define NP              P_E(ND, 0)
enum { E_CLICK, E_SCAN, E_FM };             /* a tone drum's */
enum { E_CLAPS, E_SPREAD, E_RANDOM };       /* the clap's */
enum { E_MCLICK, E_RING, E_RATIO };         /* metal's and the hat's */
enum { C_NOISE, C_PULSE, C_CHIRP, C_SINE, C_THUMP, NCLICK };
static const char *const click_names[NCLICK] = { "noise", "pulse", "chirp", "sine", "thump" };
enum { S_ONCE, S_BACK, S_LOOP, S_SWING, S_RANDOM, NSCAN };
static const char *const scan_names[NSCAN] = { "once", "back", "loop", "swing", "random" };
#define NRATIO          8
static const float ratio_set[NRATIO] = { 1.4142f, 1.7321f, 1.5f, 2.7565f, 1.1892f, 3.1416f, 2.0f, 2.4f };
static const char *const ratio_names[NRATIO] = { "root2", "root3", "fifth", "bell", "near", "pi", "octave", "wide" };
/* the noise's colour, at the band knob's ends: below these, brown and pink; at the top, white */
#define BAND_BROWN      125.0f
#define BAND_PINK       160.0f
#define BAND_WHITE      18000.0f
enum { N_BAND, N_WHITE, N_PINK, N_BROWN };

#define DRUM(n, bank, st, en, sw, cu, dr, tu, de, le, no, ba, cl) \
    { n " bank",  "",   0, NB - 1, bank, MOD_INT }, \
    { n " start", "%",  0, 100, st,      MOD_LIN }, \
    { n " end",   "%",  0, 100, en,      MOD_LIN }, \
    { n " sweep", "ms", 1, 2000, sw,     MOD_EXP }, \
    { n " curve", "%",  -100, 100, cu,   MOD_LIN }, \
    { n " drop",  "st", -48, 48, dr,     MOD_LIN }, \
    { n " tune",  "Hz", 20, 4000, tu,    MOD_EXP }, \
    { n " decay", "ms", 5, 3000, de,     MOD_EXP }, \
    { n " level", "%",  0, 100, le,      MOD_LIN }, \
    { n " noise", "%",  0, 100, no,      MOD_LIN }, \
    { n " band",  "Hz", 100, 20000, ba,  MOD_EXP }, \
    { n " click", "%",  0, 100, cl,      MOD_LIN }

static const struct mod_param params[NP] = {
    { "tone",   "%", -100, 100, 0, MOD_LIN },       /* every sweep's start and end, moved */
    { "decay",  "%", -100, 100, 0, MOD_LIN },       /* every decay: x4 at +100, /4 at -100 */
    { "crunch", "%", 0, 100, 10,   MOD_LIN },
    { "volume", "%", 0, 100, 70,   MOD_LIN },
    { "wave of",   "", 0, ND, 0, MOD_INT, MOD_P_NO_STATE },  /* the pick pages' choosers: a drum or all
                                             * (a state or scene leaves the drum being edited) */
    { "motion of", "", 0, ND, 0, MOD_INT, MOD_P_NO_STATE },
    { "body of",   "", 0, ND, 0, MOD_INT, MOD_P_NO_STATE },
    { "noise of",  "", 0, ND, 0, MOD_INT, MOD_P_NO_STATE },
    /*    name     bank      start end sweep curve drop tune decay level noise band click */
    DRUM("kick",  B_SINE,    25,  0,   70,   60,  26,   48,  420,  80,   0, 2000, 20),
    DRUM("zap",   B_SYNC,    100, 0,   140,  50,  36,  140,  180,  70,   0, 4000,  0),
    DRUM("snare", B_TILT,    55,  15,  90,   30,  10,  190,  230,  85,  65, 3800, 25),
    DRUM("clap",  B_PULSE,   40,  40,  10,   0,   0,  900,  240,  80,  90, 1300,  0),
    DRUM("metal", B_METAL,   60,  15,  300,  0,   0,  540,  520,  70,  10, 8000, 20),
    DRUM("tom",   B_SINE,    45,  5,   110,  40,  7,  105,  360,  55,  10, 1500, 25),
    DRUM("hat",   B_METAL,   55,  30,  60,   0,   0,  850,  110,  65,  70, 6000, 10),
    { "shape of", "", 0, ND - 1, 0, MOD_INT, MOD_P_NO_STATE },  /* (no "all": each drum's three are its own) */
#define TONE(n, sc) \
    { n " tick",  "", 0, NCLICK - 1, 0, MOD_INT }, \
    { n " scan",  "", 0, NSCAN - 1, sc, MOD_INT }, \
    { n " fm",    "%", 0, 100, 0,  MOD_LIN }
#define METAL(n, ra) \
    { n " tick",  "", 0, NCLICK - 1, 0, MOD_INT }, \
    { n " ring",  "%", 0, 100, 0,  MOD_LIN }, \
    { n " ratio", "", 0, NRATIO - 1, ra, MOD_INT }
    TONE("kick", S_ONCE), TONE("zap", S_ONCE), TONE("snare", S_ONCE),
    { "clap claps", "", 1, 8, 3, MOD_INT },
    { "clap spread", "ms", 3, 40, 11, MOD_EXP },
    { "clap random", "%", 0, 100, 0, MOD_LIN },
    METAL("metal", 0), TONE("tom", S_ONCE), METAL("hat", 1),
#undef TONE
#undef METAL
};
#undef DRUM

/* the structures: what a drum adds to its sweep */
static const uint8_t two_osc[ND] = { 0, 0, 0, 0, 1, 0, 1 };
#define TONE_DRUM(d)    ((d) == K_KICK || (d) == K_ZAP || (d) == K_SNARE || (d) == K_TOM)
static const float fm_ratio[ND] = { 1.0f, 2.0f, 1.5f, 1, 1, 1.0f, 1 };     /* a tone drum's FM modulator, x its pitch */
static const float drum_pan[ND] = { 0, -0.2f, 0.05f, 0.15f, -0.35f, 0, 0.3f };
#define WIDE_BAND(d)    ((d) == K_HAT)      /* its noise in a wide band (a high-pass was flat to 24 kHz: too bright) */
#define CLAP_BURSTS(d)  ((d) == K_CLAP)     /* noise in three bursts 11 ms apart, then the tail */

/* the keys: which drum, its pitch offset (toms), its decay factor (the hats) */
static const int8_t key_drum[12] = { K_KICK, K_ZAP, K_SNARE, K_CLAP, K_METAL, K_TOM,
                                     K_HAT, K_TOM, K_HAT, K_TOM, K_HAT, K_TOM };
static const int8_t key_semis[12] = { 0, 0, 0, 0, 0, 0, 0, 5, 0, 9, 0, 12 };
static const float key_decay[12] = { 1, 1, 1, 1, 1, 1, 1, 1, 1.8f, 1, 12, 1 };   /* pedal, open hat */

typedef float frame_t[NL][LEN + 1];          /* + a guard: the first sample again, so a read needs no wrap */
#define SH_MAGIC        0x34445657u         /* "WVD4": twelve banks */
#define CHUNK           16                  /* harmonics a build step */
enum { ST_DRAW, ST_DFT, ST_SUM = ST_DFT + NH / CHUNK, ST_SCALE = ST_SUM + NH / CHUNK, ST_N };
struct builder {                            /* one bank at a time, a step a block */
    int active;
    unsigned bank, step;
    float x[LEN], c[NH + 1], s[NH + 1], acc[LEN];
};
struct shared {
    uint32_t magic, built;                  /* bit b: bank b is made */
    struct builder b;
    float sine[LEN];
    frame_t bank[NB][NFR];
};

#define NVOICE          10                  /* kick, zap, snare, clap, metal, four toms, the hats */
struct voice {
    int drum, key;                          /* -1: free */
    uint32_t t;                             /* samples since the hit */
    uint32_t ph[2];                         /* phases, a cycle 2^32 */
    float env, cenv, nenv, vel, semis, dmul, start;
    float lp, bp, pk;                       /* the noise's filter's states (pink: three) */
    uint32_t cph, seed;                     /* the click's phase; this hit's own random (scan, claps) */
    float clap_at[8], clap_n;               /* the clap's: each burst's start (ms), how many; set at the hit */
    float gl, gr;
};

struct state {
    const struct mod_host *host;
    struct shared *sh;
    float p[NP];
    float rate;
    uint32_t rnd;
    struct voice v[NVOICE];
    float sine[LEN];
    float band_at[ND], band_g[ND];          /* each drum's noise filter's g, for the band it was made at */
};

/* --- the banks --- */

/* A frame drawn in time (the DFT finds its harmonics), or 0 if the bank is drawn by harmonics. */
static int draw_time(const float *sine, unsigned b, unsigned f, float *x)
{
    float u = (float)f / (NFR - 1);
    unsigned i;
    if (b != B_SINE && b != B_SYNC && b != B_BITS && b != B_CRUSH && b != B_FOLD)
        return 0;
    for (i = 0; i < LEN; i++) {
        float ph = (float)i / LEN, y;
        if (b == B_SINE) {                  /* a sine folded more and more: harmonics grow */
            float g = 1.0f + 5.0f * u * u;
            y = sinf(1.5707963f * g * sine[i]);
        } else if (b == B_SYNC) {           /* hard sync, the slave from 1x to 9x */
            float r = 1.0f + 8.0f * u, q = ph * r;
            y = 2.0f * (q - floorf(q)) - 1.0f;
            y *= 1.0f - ph;                 /* (faded through the period: less buzz at the reset) */
        } else if (b == B_BITS) {           /* a sine at fewer and fewer bits: 8 down to 1 */
            float steps = exp2_(8.0f - 7.0f * u);
            y = floorf(sine[i] * steps + 0.5f) / steps;
        } else if (b == B_CRUSH) {          /* a saw held at fewer and fewer points a cycle: 64 down to 3 */
            float nst = floorf(exp2_(6.0f - 4.4f * u) + 0.5f), q = floorf(ph * nst) / nst;
            y = 2.0f * q - 1.0f;
        } else {                            /* B_FOLD: a triangle driven 1x to 6x, folded back at the rails */
            float tri = 1.0f - 4.0f * fabsf(ph - 0.5f), v = tri * (1.0f + 5.0f * u), t = (v + 1.0f) * 0.25f;
            t -= floorf(t);
            y = 1.0f - 4.0f * fabsf(t - 0.5f);
        }
        x[i] = y;
    }
    return 1;
}

/* A frame drawn by its harmonics: cosine and sine amounts, h = 1..NH. */
static void draw_spectrum(const float *sine, unsigned b, unsigned f, float *c, float *s)
{
    float u = (float)f / (NFR - 1);
    unsigned h;
    for (h = 1; h <= NH; h++) {
        float a = 0, fh = (float)h;
        if (b == B_TRISQ) {                 /* odd harmonics, triangle (1/h^2) to square (1/h) */
            if (h & 1)
                a = pow_(fh, -(2.0f - u));
        } else if (b == B_PULSE) {          /* pulse width 50 % to 4 % */
            float w = 0.5f - 0.46f * u;
            a = sinf(3.14159265f * fh * w) / fh;
        } else if (b == B_TILT) {           /* every harmonic, bright to dark */
            a = pow_(fh, -(0.4f + 1.6f * u));
        } else if (b == B_METAL) {          /* sparse partials, climbing with the frame */
            static const uint8_t part[8] = { 1, 7, 11, 17, 23, 31, 41, 53 };
            unsigned k;
            for (k = 0; k < 8; k++) {
                unsigned at = (unsigned)(part[k] * (1.0f + 1.5f * u) + 0.5f);
                if (at == h)
                    a += 1.0f / (1.0f + 0.3f * k);
            }
        } else if (b == B_FORMANT) {        /* a resonance moving up, over a thin base */
            float cen = 2.0f + 38.0f * u, d = (fh - cen) / (1.5f + 0.15f * cen);
            a = expf(-d * d) + 0.25f / fh;
        } else if (b == B_NOISY) {          /* a sine going to a noise-like spread: every harmonic, each its own
                                             * fixed amount (so frames blend), growing with the frame */
            uint32_t r = h * 2654435761u;
            r ^= r >> 15, r *= 2246822519u, r ^= r >> 13;
            a = h == 1 ? 1.0f - 0.6f * u : u * u * (0.25f + 0.75f * (float)(r >> 8) * (1.0f / 16777216.0f)) * 3.0f / (2.0f + fh * 0.05f);
        } else {                            /* B_COMB: every harmonic, then only each 2nd, 3rd .. 5th (the others faint) */
            unsigned m = 1 + (unsigned)(u * 4.99f);
            a = (h % m ? 0.12f : 1.0f) / pow_(fh, 0.8f);
        }
        /* phases fixed by the harmonic, so neighbouring frames blend without cancelling */
        c[h] = a * sine[(h * 37 + LEN / 4) & (LEN - 1)];
        s[h] = a * sine[(h * 37) & (LEN - 1)];
    }
}

/* One step of making bank bd->bank (about 8000 multiply-adds, as wavetable's, so a block can
 * afford one); 1 when the bank is done. Per frame: draw, a DFT in chunks of harmonics, the sum
 * again in chunks (each level kept when its last harmonic is in), then the scale. */
static int build_step(struct shared *sh)
{
    struct builder *bd = &sh->b;
    const float *sine = sh->sine;
    unsigned f = bd->step / ST_N, k = bd->step % ST_N, h, i, l;
    frame_t *t = sh->bank[bd->bank];
    if (k == ST_DRAW) {
        if (!draw_time(sine, bd->bank, f, bd->x)) {
            draw_spectrum(sine, bd->bank, f, bd->c, bd->s);
            bd->step += ST_SUM - ST_DFT;    /* no DFT */
        }
        memset(bd->acc, 0, sizeof bd->acc);
    } else if (k < ST_SUM) {
        for (h = 1 + (k - ST_DFT) * CHUNK; h <= (k - ST_DFT + 1) * CHUNK; h++) {
            float sc = 0, ss = 0;
            for (i = 0; i < LEN; i++) {
                unsigned j = (h * i) & (LEN - 1);
                sc += bd->x[i] * sine[(j + LEN / 4) & (LEN - 1)];
                ss += bd->x[i] * sine[j];
            }
            bd->c[h] = sc * (2.0f / LEN), bd->s[h] = ss * (2.0f / LEN);
        }
    } else if (k < ST_SCALE) {
        for (h = 1 + (k - ST_SUM) * CHUNK; h <= (k - ST_SUM + 1) * CHUNK; h++) {
            float c = bd->c[h], sn = bd->s[h];
            if (c * c + sn * sn >= 1e-12f)
                for (i = 0; i < LEN; i++) {
                    unsigned j = (h * i) & (LEN - 1);
                    bd->acc[i] += c * sine[(j + LEN / 4) & (LEN - 1)] + sn * sine[j];
                }
            for (l = 0; l < NL; l++)        /* a level's last harmonic: that level done */
                if (h == NH >> l)
                    memcpy(t[f][l], bd->acc, sizeof bd->acc);
        }
    } else {
        float peak = 0, ms = 0, g;
        for (i = 0; i < LEN; i++) {
            if (fabsf(t[f][0][i]) > peak)
                peak = fabsf(t[f][0][i]);
            ms += t[f][0][i] * t[f][0][i];
        }
        g = peak > 1e-6f ? 1.0f / peak : 0;  /* every level by the full one's peak */
        if (g > 0 && (bd->bank == B_NOISY || bd->bank == B_COMB)) {
            /* spread spectra are spiky: by the peak they were 11-14 dB quieter than the rest.
             * By the power instead, a sine's, the peak let up to 3 (the kit's clip takes it) */
            float gr = 0.7071f / sqrtf_(ms / LEN);
            g = gr < 3.0f * g ? gr : 3.0f * g;
        }
        for (l = 0; l < NL; l++) {
            for (i = 0; i < LEN; i++)
                t[f][l][i] *= g;
            t[f][l][LEN] = t[f][l][0];
        }
    }
    if (++bd->step >= NFR * ST_N) {
        bd->active = 0;
        sh->built |= 1u << bd->bank;
        return 1;
    }
    return 0;
}

/* A step toward a bank a drum wants and hasn't got: a sounding drum's first (it plays sine until
 * then: a bank just picked is heard in about 0.4 s, not after the kit's others), then the rest in
 * order; nothing when every one is there. */
static void bank_step(struct state *s)
{
    struct shared *sh = s->sh;
    unsigned d, pass;
    for (pass = 0; pass < 2 && !sh->b.active; pass++)
        for (d = 0; d < (pass ? ND : NVOICE); d++) {
            int dr = pass ? (int)d : s->v[d].drum, b;
            if (dr < 0)
                continue;
            b = mod_round(s->p[P_D(dr, D_BANK)]);
            if (b >= 0 && b < NB && !(sh->built >> b & 1)) {
                sh->b.bank = (unsigned)b, sh->b.step = 0, sh->b.active = 1;
                break;
            }
        }
    if (sh->b.active)
        build_step(sh);
}

/* --- the module --- */

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    s->rate = host->rate > 0 ? host->rate : 48000.0f;
    s->rnd = mod_seed(host) | 1u;
    for (i = 0; i < LEN; i++)
        s->sine[i] = sinf(TWO_PI * i / LEN);
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    for (i = 0; i < NVOICE; i++)
        s->v[i].drum = -1;
    for (i = 0; i < ND; i++)
        s->band_at[i] = -1;
    if (!host->shared || !(s->sh = host->shared(host->host_ctx, sizeof *s->sh)))
        return 0;                           /* no room for the banks: it can't play */
    if (s->sh->magic != SH_MAGIC) {
        memset(s->sh, 0, sizeof *s->sh);
        s->sh->magic = SH_MAGIC;
        for (i = 0; i < LEN; i++)
            s->sh->sine[i] = s->sine[i];
    }
    if (!(s->sh->built & 1u << B_SINE)) {   /* sine at once (loading is silent): every drum's fallback */
        while (s->sh->b.active)             /* (another instance's bank half made: finish it first) */
            build_step(s->sh);
        s->sh->b.bank = B_SINE, s->sh->b.step = 0, s->sh->b.active = 1;
        while (!build_step(s->sh))
            ;
    }
    return 1;
}

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

static inline float hash01(uint32_t x)      /* 0..1 from x, for a hit's own random choices */
{
    x ^= x >> 16, x *= 0x7FEB352Du, x ^= x >> 15, x *= 0x846CA68Bu, x ^= x >> 16;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = v;                            /* a bank not made yet: render makes it, a step a block */
    /* One drum chosen for every pick page (the user, 2026-11-19): encoder 1 picks it, 2-4 edit it,
     * whichever page. The others follow, told to the host (param_out: it keeps and shows them and
     * doesn't call back). "all" leaves the shape page on its drum: that page has no "all". */
    if ((i >= P_SW && i <= P_SN) || i == P_SX) {
        static const uint8_t choosers[5] = { P_SW, P_SM, P_SB, P_SN, P_SX };
        unsigned k;
        for (k = 0; k < 5; k++) {
            unsigned c = choosers[k];
            float w = v;
            if (c == i || (c == P_SX && v > ND - 1))
                continue;
            if (s->p[c] != w) {
                s->p[c] = w;
                if (s->host && s->host->param_out)
                    s->host->param_out(s->host->host_ctx, c, w);
            }
        }
    }
}

static void note_on(void *mem, unsigned note, unsigned velocity)
{
    struct state *s = mem;
    unsigned pc = note % 12, slot;
    int d = key_drum[pc], oct = (int)note / 12 - 3;     /* C2-B2 (36-47): as set */
    struct voice *w;
    float pan;
    if (!velocity)
        return;
    /* the voice: the hats share one (a choke); each tom key has its own */
    if (d == K_TOM)
        slot = 5 + (pc == 5 ? 0 : pc == 7 ? 1 : pc == 9 ? 2 : 3);
    else if (d == K_HAT)
        slot = 9;
    else
        slot = (unsigned)d;
    w = &s->v[slot];
    memset(w, 0, sizeof *w);
    w->drum = d, w->key = (int)pc;
    w->vel = velocity / 127.0f;
    w->semis = key_semis[pc];
    w->dmul = key_decay[pc];
    w->start = oct * 12.0f + (w->vel - 0.75f) * 24.0f;   /* % of the sweep's range */
    w->env = 1.0f, w->cenv = 1.0f, w->nenv = 1.0f;
    w->ph[0] = w->ph[1] = 0;
    s->rnd ^= s->rnd << 13, s->rnd ^= s->rnd >> 17, s->rnd ^= s->rnd << 5;
    w->seed = s->rnd | 1u;
    if (d == K_CLAP) {                      /* the claps' starts: each spread on (a random share of it moved) */
        const float *e = &s->p[P_E(K_CLAP, 0)];
        float sp = e[E_SPREAD], rr = e[E_RANDOM] * 0.01f;
        int c, nc = (int)clampf((float)mod_round(e[E_CLAPS]), 1, 8);
        w->clap_at[0] = 0, w->clap_n = (float)nc;
        for (c = 1; c < nc; c++)
            w->clap_at[c] = w->clap_at[c - 1] + sp * (1.0f + rr * (hash01(w->seed + (uint32_t)c) - 0.5f));
    }
    pan = drum_pan[d];
    w->gl = cosf((pan + 1.0f) * 0.7853982f), w->gr = sinf((pan + 1.0f) * 0.7853982f);   /* (no sqrtf: libm's needs errno) */
}

static void note_off(void *mem, unsigned note)
{
    (void)mem, (void)note;                  /* a drum sounds out */
}


static unsigned level_for(float hz)          /* the fullest level that stays under 20 kHz */
{
    unsigned l = 0;
    while (l < NL - 1 && (float)(NH >> l) * hz > 20000.0f)
        l++;
    return l;
}

static inline uint32_t phase_inc(float inc)  /* cycles a sample, as 2^32 a cycle */
{
    inc -= (float)(int)inc;                 /* (a whole cycle a sample is none) */
    return (uint32_t)(inc * 4294967296.0f);
}

/* The oscillator's CTL samples into o (added if add, times a): the two frames either side of
 * fp, at level l, each read between two samples. The rows are found once a control step and
 * the phase is an integer (the top 8 bits the sample, the next 24 the fraction). GCC doesn't
 * software-pipeline loops for the chip: one sample after another it waited on each load and
 * sum (about 40 cycles a sample). So the eight are written out, the indices first, and the
 * scheduler interleaves them (2026-11-19). The phase moves on by m. */
static inline __attribute__((always_inline)) void osc(const struct shared *sh, unsigned b, float fp,
        unsigned l, uint32_t *php, uint32_t inc, float *restrict o, unsigned m, int add, float a)
{
    unsigned f0 = (unsigned)fp, f1 = f0 + 1 < NFR ? f0 + 1 : f0, i;
    const float *restrict r0 = sh->bank[b][f0][l], *restrict r1 = sh->bank[b][f1][l];
    float gb = a * (fp - (float)f0), ga = a - gb;
    uint32_t ph = *php;
    int ix[CTL];
    float fr[CTL];
#pragma GCC unroll 8
    for (i = 0; i < CTL; i++) {
        uint32_t q = ph + inc * i;
        ix[i] = (int)(q >> 24), fr[i] = (float)(int)(q & 0xFFFFFFu) * (1.0f / 16777216.0f);
    }
#pragma GCC unroll 8
    for (i = 0; i < CTL; i++) {
        const float *q0 = r0 + ix[i], *q1 = r1 + ix[i];
        float x0 = q0[0] + fr[i] * (q0[1] - q0[0]), x1 = q1[0] + fr[i] * (q1[1] - q1[0]);
        float y = ga * x0 + gb * x1;
        o[i] = add ? o[i] + y : y;
    }
    *php = ph + inc * m;
}

/* The same with FM: the phase pushed by a sine (the modulator, at its own phase and step) times
 * dev cycles. A tone drum with its fm up only, so the rest pay nothing for it. */
static inline __attribute__((always_inline)) void osc_fm(const struct shared *sh, unsigned b, float fp,
        unsigned l, uint32_t *php, uint32_t inc, uint32_t *mphp, uint32_t minc, float dev,
        float *restrict o, unsigned m)
{
    unsigned f0 = (unsigned)fp, f1 = f0 + 1 < NFR ? f0 + 1 : f0, i;
    const float *restrict r0 = sh->bank[b][f0][l], *restrict r1 = sh->bank[b][f1][l];
    const float *restrict sn = sh->sine;
    float gb = fp - (float)f0, ga = 1.0f - gb;
    uint32_t ph = *php, mph = *mphp;
    int ix[CTL];
    float fr[CTL];
#pragma GCC unroll 8
    for (i = 0; i < CTL; i++) {
        uint32_t mq = mph + minc * i, q;
        unsigned mi = mq >> 24;
        float mf = (float)(int)(mq & 0xFFFFFFu) * (1.0f / 16777216.0f);
        float md = dev * (sn[mi] + mf * (sn[(mi + 1) & (LEN - 1)] - sn[mi]));
        md -= (float)(int)md;               /* whole cycles of push are none: -1..1, then 2^32 a cycle */
        q = ph + inc * i + ((uint32_t)(int32_t)(md * 2147483648.0f) << 1);
        ix[i] = (int)(q >> 24), fr[i] = (float)(int)(q & 0xFFFFFFu) * (1.0f / 16777216.0f);
    }
#pragma GCC unroll 8
    for (i = 0; i < CTL; i++) {
        const float *q0 = r0 + ix[i], *q1 = r1 + ix[i];
        float x0 = q0[0] + fr[i] * (q0[1] - q0[0]), x1 = q1[0] + fr[i] * (q1[1] - q1[0]);
        o[i] = ga * x0 + gb * x1;
    }
    *php = ph + inc * m, *mphp = mph + minc * m;
}

/* Where the sweep is (0..1, before its curve) at x sweeps since the hit, by the scan. */
static float scan_at(int mode, float x, uint32_t seed)
{
    float f;
    switch (mode) {
    case S_BACK:                            /* out to the end and back to the start, then stay */
        return x <= 1 ? x : x <= 2 ? 2.0f - x : 0;
    case S_LOOP:                            /* start to end, again and again */
        return x - (float)(int)x;
    case S_SWING:                           /* to the end and back, again and again */
        f = x * 0.5f, f -= (float)(int)f;
        return 1.0f - fabsf(1.0f - 2.0f * f);
    case S_RANDOM:                          /* a new place each sweep's time */
        return hash01(seed + (uint32_t)x * 0x9E3779B9u);
    default:
        return x < 1 ? x : 1;
    }
}

static void render_voice(struct state *s, struct voice *w, float *left, float *right, unsigned n)
{
    const float *p = &s->p[P_D(w->drum, 0)], *e = &s->p[P_E(w->drum, 0)];
    int d = w->drum, tone = TONE_DRUM(d), two = two_osc[d];
    unsigned b = (unsigned)clampf((float)mod_round(p[D_BANK]), 0, NB - 1), i, j;
    if (!(s->sh->built >> b & 1))
        b = B_SINE;                         /* its bank still being made: sine until it is */
    float sr = s->rate, isr = 1.0f / sr, kd = exp2_(s->p[P_KDECAY] * 0.02f);
    float st = clampf(p[D_START] + s->p[P_TONE] * 0.5f + w->start, 0, 100) * (NFR - 1) * 0.01f;
    float en = clampf(p[D_END] + s->p[P_TONE] * 0.5f + w->start, 0, 100) * (NFR - 1) * 0.01f;
    float sweep = p[D_SWEEP] * 0.001f * sr, cur = p[D_CURVE] * 0.01f, k = exp2_(2.0f * fabsf(cur));
    float isweep = 1.0f / (sweep > 1 ? sweep : 1);
    float decay = p[D_DECAY] * w->dmul * kd * 0.001f * sr;
    float ecoef = exp_(-6.9f / (decay > 1 ? decay : 1));    /* -60 dB over the decay */
    float ccoef = exp_(-6.9f / (0.004f * sr));              /* the click: 4 ms */
    float lvl = p[D_LEVEL] * 0.01f * (0.25f + 0.75f * w->vel);
    float nz = p[D_NOISE] * 0.01f, wv = 1.0f - 0.7f * nz, cl = p[D_CLICK] * 0.01f;
    float ep[CTL + 1], cp[CTL + 1];         /* the envelopes' steps within a control step: no sample waits on the last */
    /* the shape page's: a tone drum's scan and FM, metal's and the hat's ring and ratio, the tick
     * (the click's shape; each shape's and each noise colour's gain matched to the noise click's
     * and the band's within 2 dB, deskrack 2026-11-19) */
    int scan = tone ? mod_round(e[E_SCAN]) : S_ONCE;
    int cshape = d == K_CLAP ? C_NOISE : mod_round(e[E_CLICK]);
    float dev = tone ? e[E_FM] * 0.01f * 1.5f : 0;          /* up to 1.5 cycles of push */
    float ring = two ? e[E_RING] * 0.01f : 0;
    float r2 = two ? ratio_set[(unsigned)clampf((float)mod_round(e[E_RATIO]), 0, NRATIO - 1)] : 1;
    float band = p[D_BAND];
    int colour = band < BAND_BROWN ? N_BROWN : band < BAND_PINK ? N_PINK : band >= BAND_WHITE ? N_WHITE : N_BAND;
    /* the noise's band: a trapezoidal state-variable filter, stable at any band and width (the
     * simple one went unstable near Nyquist with the hat's wide band: 81 % of it above 12 kHz);
     * its tan only when the band moves (newlib's sinf and cosf are dear on the chip) */
    if (colour == N_BAND && band != s->band_at[d]) {
        float wa = 3.14159265f * clampf(band, 20, 0.45f * sr) / sr;
        s->band_at[d] = band, s->band_g[d] = sinf(wa) / cosf(wa);
    }
    /* The filter as its two states' matrix (the same sums, multiplied out): each state from the
     * last in a multiply and two adds, the two side by side, where the steps one after another
     * were twice as long a chain. bp = c1 s1 + c2 s2 + c0 n. */
    float g = s->band_g[d], kq = WIDE_BAND(d) ? 1.6f : 0.6f, hden = 1.0f / (1.0f + kq * g + g * g);
    float gh = g * hden, c0 = gh, c1 = 1.0f - gh * (kq + g), c2 = -gh;
    float a10 = 2.0f * c0, a11 = 2.0f * c1 - 1.0f, a12 = 2.0f * c2;
    float a20 = 2.0f * g * c0, a21 = 2.0f * g * c1, a22 = 1.0f + 2.0f * g * c2;
    const struct shared *sh = s->sh;
    float o[CTL], o2[CTL], ns[CTL], ck[CTL];
    ep[0] = cp[0] = 1;
    for (i = 1; i <= CTL; i++)
        ep[i] = ep[i - 1] * ecoef, cp[i] = cp[i - 1] * ccoef;
    for (j = 0; j < n; j += CTL) {
        unsigned m = n - j < CTL ? n - j : CTL;
        float x = sweep > 1 ? (float)w->t * isweep : 1, u, y, fp, penv, hz, h2, burst = 1;
        float env = w->env, cenv = w->cenv, ga, gb, gc;
        int clicking = cl > 0 && cenv > 5.6e-4f;
        int noisy = nz > 0 || (clicking && cshape == C_NOISE);   /* no noise wanted: no filter to run */
        u = scan_at(scan, x, w->seed);
        y = u >= 1 ? 1 : u <= 0 ? 0 : cur >= 0 ? 1.0f - pow_(1.0f - u, k) : pow_(u, k);   /* fast first, or slow first */
        fp = st + (en - st) * y;
        penv = exp_(-3.0f * (float)w->t * isweep);
        hz = p[D_TUNE] * exp2_((w->semis + p[D_DROP] * penv) * (1.0f / 12)), h2 = hz * r2;
        if (two && ring > 0) {              /* two sweeps toward their product (ring) */
            float ks = 0.6f * (1.0f - ring), kr = 1.2f * ring;
            osc(sh, b, fp, level_for(hz), &w->ph[0], phase_inc(hz * isr), o, m, 0, 1.0f);
            osc(sh, b, fp, level_for(h2), &w->ph[1], phase_inc(h2 * isr), o2, m, 0, 1.0f);
            for (i = 0; i < CTL; i++)
                o[i] = ks * (o[i] + o2[i]) + kr * o[i] * o2[i];
        } else if (two) {                   /* their sum, the second added in place */
            osc(sh, b, fp, level_for(hz), &w->ph[0], phase_inc(hz * isr), o, m, 0, 0.6f);
            osc(sh, b, fp, level_for(h2), &w->ph[1], phase_inc(h2 * isr), o, m, 1, 0.6f);
        } else if (dev > 0) {               /* FM: the push follows the hit's level, so it darkens as it rings */
            float fh = hz * fm_ratio[d];
            osc_fm(sh, b, fp, level_for(hz * (1.0f + dev * fm_ratio[d] * env)), &w->ph[0], phase_inc(hz * isr),
                   &w->ph[1], phase_inc(fh * isr), dev * env, o, m);
        } else
            osc(sh, b, fp, level_for(hz), &w->ph[0], phase_inc(hz * isr), o, m, 0, 1.0f);
        if (d == K_CLAP) {                  /* claps: bursts each falling away, then the tail */
            float ms = (float)w->t * 1000.0f * isr, at = 0;
            int c, nc = (int)w->clap_n;
            for (c = 0; c < nc && w->clap_at[c] <= ms; c++)
                at = w->clap_at[c];
            burst = ms < w->clap_at[nc - 1] + e[E_SPREAD] ? exp_(-(ms - at) * 0.3f) : 1;
        }
        ga = lvl * wv * env, gb = lvl * nz * burst * env, gc = cl * cenv;
        if (noisy) {
            uint32_t r = s->rnd;
            float nv[CTL];
#pragma GCC unroll 8
            for (i = 0; i < CTL; i++) {     /* white noise, -1..1: the generator's own chain first */
                r ^= r << 13, r ^= r >> 17, r ^= r << 5;
                nv[i] = (float)(int32_t)r * (1.0f / 2147483648.0f);
            }
            s->rnd = r;
            if (colour == N_BAND) {
                float s1 = w->bp, s2 = w->lp;
#pragma GCC unroll 8
                for (i = 0; i < CTL; i++) {
                    float t1 = a10 * nv[i] + a11 * s1 + a12 * s2;
                    ns[i] = c0 * nv[i] + c1 * s1 + c2 * s2;
                    s2 = a20 * nv[i] + a21 * s1 + a22 * s2, s1 = t1;
                }
                w->bp = s1, w->lp = s2;     /* (a block not of whole steps: the filter a few samples on) */
            } else if (colour == N_WHITE) {
                for (i = 0; i < CTL; i++)
                    ns[i] = 0.4f * nv[i];
            } else if (colour == N_PINK) {  /* three one-poles, about -3 dB an octave */
                float b0 = w->bp, b1 = w->lp, b2 = w->pk;
                for (i = 0; i < CTL; i++) {
                    b0 = 0.99765f * b0 + 0.0990460f * nv[i];
                    b1 = 0.96300f * b1 + 0.2965164f * nv[i];
                    b2 = 0.57000f * b2 + 1.0526913f * nv[i];
                    ns[i] = 0.12f * (b0 + b1 + b2 + 0.1848f * nv[i]);
                }
                w->bp = b0, w->lp = b1, w->pk = b2;
            } else {                        /* brown: a leaky sum, -6 dB an octave */
                float b0 = w->bp;
                for (i = 0; i < CTL; i++)
                    b0 = 0.995f * b0 + 0.05f * nv[i], ns[i] = 1.0f * b0;
                w->bp = b0;
            }
        }
        if (clicking) {                     /* the click's shape, faded over 4 ms */
            uint32_t cph = w->cph, cinc;
            float t0 = (float)w->t;
            switch (cshape) {
            case C_NOISE:
                for (i = 0; i < CTL; i++)
                    ck[i] = ns[i];
                break;
            case C_PULSE:                   /* half a millisecond's push */
                for (i = 0; i < CTL; i++)
                    ck[i] = t0 + (float)i < 0.0005f * sr ? 0.32f : 0;
                break;
            case C_THUMP:                   /* one raised-cosine bump, 2 ms: a knock */
                cinc = phase_inc(500.0f * isr);
                for (i = 0; i < CTL; i++, cph += cinc)
                    ck[i] = t0 + (float)i < 0.002f * sr ? 0.4f - 0.4f * sh->sine[((cph >> 24) + LEN / 4) & (LEN - 1)] : 0;
                break;
            default:                        /* a sine at 1.5 kHz, or a chirp falling from 6 kHz */
                cinc = phase_inc((cshape == C_CHIRP ? 6000.0f * exp_(-t0 * isr * 800.0f) : 1500.0f) * isr);
                for (i = 0; i < CTL; i++, cph += cinc)
                    ck[i] = 0.38f * sh->sine[cph >> 24];
                break;
            }
            w->cph = cph;
        }
        if (!clicking && m == CTL) {        /* the usual case: no click left; the noise if any */
            if (!noisy)
                gb = 0, ns[0] = ns[1] = ns[2] = ns[3] = ns[4] = ns[5] = ns[6] = ns[7] = 0;
#pragma GCC unroll 8
            for (i = 0; i < CTL; i++) {
                float out = ep[i] * (ga * o[i] + gb * ns[i]);
                left[j + i] += out * w->gl, right[j + i] += out * w->gr;
            }
            w->env = env * ep[m], w->cenv = cenv * cp[m], w->t += m;
            continue;
        }
        if (!noisy)                         /* (what isn't made is none: one mix, no test a sample) */
            for (i = 0; i < CTL; i++)
                ns[i] = 0;
        if (!clicking)
            for (i = 0; i < CTL; i++)
                ck[i] = 0;
        if (m == CTL) {
#pragma GCC unroll 8
            for (i = 0; i < CTL; i++) {
                float out = ga * ep[i] * o[i] + gb * ep[i] * ns[i] + gc * cp[i] * ck[i];
                left[j + i] += out * w->gl, right[j + i] += out * w->gr;
            }
        } else
            for (i = 0; i < m; i++) {
                float out = ga * ep[i] * o[i] + gb * ep[i] * ns[i] + gc * cp[i] * ck[i];
                left[j + i] += out * w->gl, right[j + i] += out * w->gr;
            }
        w->env = env * ep[m], w->cenv = cenv * cp[m], w->t += m;
    }
    if (w->env < 5.6e-4f && w->cenv < 5.6e-4f)
        w->drum = -1;                       /* done: 65 dB down, as the other engines' tails */
}

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    unsigned i;
    float drive = 1.0f + s->p[P_CRUNCH] * 0.08f, g;
    bank_step(s);
    memset(left, 0, n * sizeof *left);
    memset(right, 0, n * sizeof *right);
    for (i = 0; i < NVOICE; i++)
        if (s->v[i].drum >= 0)
            render_voice(s, &s->v[i], left, right, n);
    g = s->p[P_VOLUME] * 0.01f * (1.0f + drive) / drive;    /* a full-scale hit comes out at full scale */
    for (i = 0; i < n; i++) {               /* a soft clip, x / (1 + |x|): more crunch, more squashed */
        float a = left[i] * drive, c = right[i] * drive;
        left[i] = g * a / (1.0f + fabsf(a));
        right[i] = g * c / (1.0f + fabsf(c));
    }
}

static const char *label(unsigned i, float x)
{
    int v = mod_round(x);
    if (((i >= P_SW && i <= P_SN) || i == P_SX) && v >= 0 && v <= ND)
        return drum_names[v];
    if (i >= P_DRUM0 && i < P_SX && (i - P_DRUM0) % DN == D_BANK && v >= 0 && v < NB)
        return bank_names[v];
    if (i >= P_DRUM0 && i < P_SX && (i - P_DRUM0) % DN == D_BAND)   /* the noise's colours at its ends */
        return x < BAND_BROWN ? "brown" : x < BAND_PINK ? "pink" : x >= BAND_WHITE ? "white" : 0;
    if (i > P_SX && i < NP) {
        unsigned d = (i - P_SX - 1) / 3, k = (i - P_SX - 1) % 3;
        if (d == K_CLAP)
            return 0;
        if (k == 0 && v >= 0 && v < NCLICK)
            return click_names[v];
        if (TONE_DRUM(d) && k == E_SCAN && v >= 0 && v < NSCAN)
            return scan_names[v];
        if (!TONE_DRUM(d) && k == E_RATIO && v >= 0 && v < NRATIO)
            return ratio_names[v];
    }
    return 0;
}

/* The pages: the kit first (the four most playable), then five pick pages, encoder 1 a drum (or
 * all of them together), 2-4 its knobs: the wave it sweeps, how it moves, its body, its noise, its
 * shape (each drum's own three: no "all"). Six pages, one over the budget: the user's choice
 * (2026-11-19), tools/budget.py names it. */
#define X_              MOD_PAGE_NONE
#define ALL_            MOD_PICK_ALL
static const uint8_t page_map[6 * 4] = {
    P_TONE, P_KDECAY, P_CRUNCH, P_VOLUME,
    P_SW, P_D(0, D_BANK), P_D(0, D_START), P_D(0, D_END),
    P_SM, P_D(0, D_SWEEP), P_D(0, D_CURVE), P_D(0, D_DROP),
    P_SB, P_D(0, D_TUNE), P_D(0, D_DECAY), P_D(0, D_LEVEL),
    P_SN, P_D(0, D_NOISE), P_D(0, D_BAND), P_D(0, D_CLICK),
    P_SX, P_E(0, 0), P_E(0, 1), P_E(0, 2),
};
static const char *const page_names[6] = { "kit", "wave", "motion", "body", "noise", "shape" };
#define TRIO(d, a)      P_D(d, a), P_D(d, a + 1), P_D(d, a + 2)
#define MAP(a)          { TRIO(0, a), TRIO(1, a), TRIO(2, a), TRIO(3, a), TRIO(4, a), TRIO(5, a), TRIO(6, a), \
                          ALL_, ALL_, ALL_ }
static const uint8_t wave_map[3 * (ND + 1)] = MAP(D_BANK);
static const uint8_t motion_map[3 * (ND + 1)] = MAP(D_SWEEP);
static const uint8_t body_map[3 * (ND + 1)] = MAP(D_TUNE);
static const uint8_t noise_map[3 * (ND + 1)] = MAP(D_NOISE);
#define ETRIO(d)        P_E(d, 0), P_E(d, 1), P_E(d, 2)
static const uint8_t shape_map[3 * ND] = { ETRIO(0), ETRIO(1), ETRIO(2), ETRIO(3), ETRIO(4), ETRIO(5), ETRIO(6) };
#undef ETRIO
static const struct mod_pick picks[5] = {
    { 1, P_SW, ND + 1, 1, wave_map, 0, 0 },
    { 2, P_SM, ND + 1, 1, motion_map, 0, 0 },
    { 3, P_SB, ND + 1, 1, body_map, 0, 0 },
    { 4, P_SN, ND + 1, 1, noise_map, 0, 0 },
    { 5, P_SX, ND, 1, shape_map, 0, 0 },
};
#undef TRIO
#undef MAP
#undef X_
#undef ALL_

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "wavedrum", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_ONESHOT, 0, label, 0,
    "A drum kit of wavetable sweeps, noise and clicks, a drum a key as drums'. A prototype.",
    0, 0, 0,
    6, page_map, page_names,
    0, 0, 0,
    0, 0,
    0, { 0, 0, 0, 0, 0 }, 0, 0, 0,
    5, picks,
};
