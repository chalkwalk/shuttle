/* delay: a stereo delay effect module (msdk/module.h), up to 1.5 s, with a
 * low-pass in the feedback path. `sync` sets the time as a note value at the host's tempo
 * instead (the host's timeline, MOD_ABI 4; `time` without one). `hold` (Shuttle: its stage held
 * + TAP, 2026-11-10) keeps the repeats going as they are: nothing more goes in, the feedback is
 * 1 and its low-pass open, each over a block, so it neither clicks nor fades; off, back to the
 * knobs. `warp` (2026-11-12) moves the time by the delay's own output: a slow sway whose depth
 * and speed follow the repeats' level (0.2 Hz and none in silence, about 3 Hz and up to 10 ms
 * each way when loud), and louder repeats come a little later, so their pitch bends as they
 * swell and fade; the repeats feed it again, so it drifts on its own. Not while held (the loop
 * stays as it is). On the unit 3.3 % of a block with warp on, 1.5 % without (2026-11-12).
 * `mode` (2026-11-25): ping-pong starting left (as before) or right, stereo (each side its own
 * loop), mono (the sum, both sides the same).
 * SPDX-License-Identifier: MIT */
#include <string.h>
#include "module.h"

#define MAXLEN          (MOD_RATE * 3 / 2)

/* mix: the echoes on top of the sound up to 50; above, the sound falls away, none at 100,
 * which is what a send asks for. */
enum { P_TIME, P_FEEDBACK, P_TONE, P_MIX, P_SYNC, P_HOLD, P_WARP, P_MODE, NP };   /* (new ones last: a set's order) */

/* beat: off, then note values in ticks (24 a quarter), in order of length. More of them since
 * 2026-12-01 (the owner: "no 1/4 triplets"); a song from before saved "sync", the old list of
 * ten, which the host turns into beat as it loads (remapped[] in app/modfiles.h). 1/2. is the
 * longest: the line holds 1.5 s. */
#define NSYNC           14
static const unsigned sync_ticks[NSYNC] = { 0, 3, 4, 6, 8, 9, 12, 16, 18, 24, 32, 36, 48, 72 };
static const char *const sync_names[NSYNC] = { "off", "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T",
                                               "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2." };

static const struct mod_param params[NP] = {
    { "time",     "ms", 10, 1500, 375, MOD_EXP },
    { "feedback", "%",  0, 95, 45,     MOD_LIN },
    { "tone",     "%",  0, 100, 60,    MOD_LIN },
    { "mix",      "%",  0, 100, 30,    MOD_LIN },
    { "beat",     "",   0, NSYNC - 1, 0, MOD_INT },
    { "hold",     "",   0, 1, 0,       MOD_INT, MOD_P_HOLD },
    { "warp",     "%",  0, 100, 0,     MOD_LIN },   /* the time moved by its own output */
    { "mode",     "",   0, 3, 0,       MOD_INT },   /* ping L, ping R, stereo, mono */
};
static const char *const mode_names[4] = { "ping L", "ping R", "stereo", "mono" };

/* A mode is the input's gains into each line and whether each line is fed back from the other
 * (ping-pong) or from itself: coefficients, so one loop does all four at the same cost. */
struct route { float ll, lr, rl, rr, x; };  /* left line from left in, right in; ...; cross */
static const struct route routes[4] = {
    { 0.5f, 0.5f, 0, 0, 1 },                /* ping L: the sum into the left; the first echo left */
    { 0, 0, 0.5f, 0.5f, 1 },                /* ping R */
    { 1, 0, 0, 1, 0 },                      /* stereo: each side its own loop */
    { 0.5f, 0.5f, 0.5f, 0.5f, 0 },          /* mono: the sum, both sides the same */
};
#define WARP_MAX        (MOD_RATE / 100.0f) /* 10 ms each way at 100 % */

struct state {
    const struct mod_host *host;
    float p[NP];
    unsigned pos, len;
    float lpl, lpr;
    float h;                                /* the hold, 0-1, glided a block at a time */
    float env, ph, off;                     /* warp: the output's level, the sway's phase, the offset */
    float bl[MAXLEN], br[MAXLEN];           /* zeroed by the host */
};

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    if (i >= NP)
        return;
    s->p[i] = x;
    s->len = (unsigned)(s->p[P_TIME] * MOD_RATE / 1000.0f);
    if (s->len < 1)
        s->len = 1;
    if (s->len > MAXLEN)
        s->len = MAXLEN;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    set_param(s, 0, s->p[0]);
    return 1;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float fb = s->p[P_FEEDBACK] / 100.0f, mix = s->p[P_MIX] / 100.0f;
    float dry = mix < 0.5f ? 1.0f : 2.0f * (1.0f - mix);    /* echoes on top; 100: echoes alone */
    float k = 0.05f + 0.95f * s->p[P_TONE] / 100.0f;    /* one-pole low-pass coefficient */
    float h0 = s->h, h1 = s->p[P_HOLD] > 0.5f ? 1.0f : 0.0f, dh = (h1 - h0) / (float)n, g, h;
    unsigned i, sy = (unsigned)(s->p[P_SYNC] + 0.5f), mo = (unsigned)(s->p[P_MODE] + 0.5f);
    const struct route ro = routes[mo < 4 ? mo : 0];
    s->h = h1;
    if (sy && sy < NSYNC && s->host->time) {  /* the note value at the tempo */
        float len = sync_ticks[sy] * s->host->time->tick_len;
        s->len = len < 1 ? 1 : len > MAXLEN ? MAXLEN : (unsigned)len;
    }
    if (h0 > 0 || h1 > 0) {                 /* holding, or on the way: the loop closes (its own
                                             * loop: a test in the other cost it 22 %) */
        unsigned pos = s->pos;
        const unsigned len = s->len;
        float lpl = s->lpl, lpr = s->lpr, *const bl = s->bl, *const br = s->br;
        for (i = 0; i < n; i++) {
            unsigned rd = pos >= len ? pos - len : pos + MAXLEN - len;
            float dl = bl[rd], dr = br[rd], f, c;
            h = h0 + dh * (float)(i + 1);
            g = 1 - h, f = fb + (1 - fb) * h, c = k + (1 - k) * h;
            lpl += c * (dl + ro.x * (dr - dl) - lpl);
            lpr += c * (dr + ro.x * (dl - dr) - lpr);
            bl[pos] = g * (ro.ll * left[i] + ro.lr * right[i]) + f * lpl;
            br[pos] = g * (ro.rl * left[i] + ro.rr * right[i]) + f * lpr;
            if (++pos == MAXLEN)
                pos = 0;
            left[i] = dry * left[i] + mix * dl;
            right[i] = dry * right[i] + mix * dr;
        }
        s->pos = pos, s->lpl = lpl, s->lpr = lpr;
        return;
    }
    if (s->p[P_WARP] > 0 || s->off != 0) {  /* warped: a moving, fractional read (its own loop) */
        float w = s->p[P_WARP] / 100.0f * WARP_MAX;
        for (i = 0; i < n; i++) {
            float d = (float)s->len + s->off, r, fr, dl, dr, t;
            unsigned a, b;
            if (d < 2)
                d = 2;
            if (d > MAXLEN - 2)
                d = MAXLEN - 2;
            r = (float)s->pos - d;
            if (r < 0)
                r += MAXLEN;
            a = (unsigned)r, fr = r - (float)a, b = a + 1 == MAXLEN ? 0 : a + 1;
            dl = s->bl[a] + fr * (s->bl[b] - s->bl[a]);
            dr = s->br[a] + fr * (s->br[b] - s->br[a]);
            s->env += 0.0005f * ((dl < 0 ? -dl : dl) + (dr < 0 ? -dr : dr) - s->env);  /* ~40 ms */
            g = s->env > 0.5f ? 1 : 2 * s->env;                /* the depth, 0-1 */
            s->ph += (0.2f + 3 * g) * (1.0f / MOD_RATE);
            if (s->ph >= 1)
                s->ph -= 1;
            t = 2 * s->ph - 1;
            t = 4 * t * (1 - (t < 0 ? -t : t));                /* a sine, near enough */
            t = w * g * (0.3f + 0.7f * t);
            s->off += 0.002f * (t - s->off);   /* ~10 ms: a bend, not a jump */
            if (w == 0 && s->off < 0.01f && s->off > -0.01f)
                s->off = 0;                 /* warp off: back to the plain loop */
            s->lpl += k * (dl + ro.x * (dr - dl) - s->lpl);
            s->lpr += k * (dr + ro.x * (dl - dr) - s->lpr);
            s->bl[s->pos] = ro.ll * left[i] + ro.lr * right[i] + fb * s->lpl;
            s->br[s->pos] = ro.rl * left[i] + ro.rr * right[i] + fb * s->lpr;
            if (++s->pos == MAXLEN)
                s->pos = 0;
            left[i] = dry * left[i] + mix * dl;
            right[i] = dry * right[i] + mix * dr;
        }
        return;
    }
    /* the state in locals: the buffers and left, right are all floats, so with it in the struct
     * every store reloaded it (2026-11-14: the same sums, as polysaw) */
    unsigned pos = s->pos;
    const unsigned len = s->len;
    float lpl = s->lpl, lpr = s->lpr, *const bl = s->bl, *const br = s->br;
    for (i = 0; i < n; i++) {
        unsigned rd = pos >= len ? pos - len : pos + MAXLEN - len;
        float dl = bl[rd], dr = br[rd];
        lpl += k * (dl + ro.x * (dr - dl) - lpl);   /* ping-pong: each side feeds the other */
        lpr += k * (dr + ro.x * (dl - dr) - lpr);
        bl[pos] = ro.ll * left[i] + ro.lr * right[i] + fb * lpl;
        br[pos] = ro.rl * left[i] + ro.rr * right[i] + fb * lpr;
        if (++pos == MAXLEN)
            pos = 0;
        left[i] = dry * left[i] + mix * dl;
        right[i] = dry * right[i] + mix * dr;
    }
    s->pos = pos, s->lpl = lpl, s->lpr = lpr;
}

static const char *label(unsigned i, float x)
{
    unsigned v = (unsigned)(x + 0.5f);
    if (i == P_MODE)
        return v < 4 ? mode_names[v] : 0;
    return i == P_SYNC && v < NSYNC ? sync_names[v] : 0;
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, time */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* time, feedback, tone, mix */
    4, 5, 6, 7,   /* beat, hold, warp, mode */
};
static const char *const page_names[2] = { "play", "time" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "delay", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "Stereo delay to 1.5 s, ping-pong or not, darker each time; hold keeps it, warp bends it.",
    0, 0, 0,                                /* expr, pos, voices */
    2, page_map, page_names,
};
