/* sampler: slices of samples on keys (docs/design/2026-11-22-sampler-design.md).
 * A slice is a stretch of one of the host's sources (msdk/module.h 2.2, mod_host.sample) with its
 * own envelope, level, speed, reverse, loop, gate and choke group; slice n sits on MIDI note
 * SLICE_BASE + n. A slice can be a whole sample (a kit: a sample a key) or one cut of many from
 * the same (a chop). In chromatic mode the chosen slice plays on every key, pitched from its
 * root. Each source has a tune (the whole chop repitched, as the SP-1200's 33 at 45) and a tempo
 * (from its length in beats, or tapped on the host) that it can follow (varispeed).
 *
 * The audio is the host's, read where it is (int16 in chunks): nothing copied. The edit knobs
 * follow the chosen slice: the slice knob chooses it (the host turns it for a key pressed on its
 * own keyboard: a note from a generator doesn't move the knobs), and its values go back to the
 * host (param_out) for the knobs to show. Below the first slice the knob is "all": a slice's
 * value turned then is set on every slice (the user, 2026-11-23: a chop's choke off, its decay,
 * in one turn). SPDX-License-Identifier: MIT */
#include <math.h>
#include <string.h>
#include "module.h"
#define SLICES_NO_TEXT
#include "slices.h"

#define NV              8
#define EDGE            64                  /* frames of fade at a slice's edges, a stop, a choke */
#define NTAIL           2                   /* slots past NV where a stolen voice fades out (a cut clicks) */
#define NVT             (NV + NTAIL)
#define SNAP            96                  /* a cut looks this far either side for a zero crossing (2 ms) */
#define MAXCUTS         64

enum { P_MODE, P_SLICE, P_LEVEL, P_SPEED, P_START, P_END, P_ATTACK, P_DECAY, P_REV, P_CHOKE, P_LOOP, P_GATE,
       P_ROOT, P_FINE, P_TUNE, P_BEATS, P_TEMPO, P_FOLLOW, NP };

#define FOLLOW_P        MOD_P_NO_STATE      /* a slice's own values: the instrument's, not a state's */
static const struct mod_param params[NP] = {
    { "mode",    "",    0, 1, 0,        MOD_INT, 0 },              /* keys, chromatic */
    { "slice",   "",    -1, SLICE_MAX - 1, 0, MOD_INT, FOLLOW_P },     /* -1: all */
    { "level",   "%",   0, 100, 100,    MOD_LIN, FOLLOW_P },
    { "speed",   "x",   0.25f, 4, 1,    MOD_EXP, FOLLOW_P },
    { "start",   "%",   0, 100, 0,      MOD_LIN, FOLLOW_P },
    { "end",     "%",   0, 100, 100,    MOD_LIN, FOLLOW_P },
    { "attack",  "%",   0, 100, 0,      MOD_LIN, FOLLOW_P },
    { "decay",   "%",   0, 100, 100,    MOD_LIN, FOLLOW_P },       /* 100: none, to the slice's end */
    { "reverse", "",    0, 1, 0,        MOD_INT, FOLLOW_P },
    { "choke",   "",    0, SLICE_CHOKES, 0, MOD_INT, FOLLOW_P },
    { "loop",    "",    0, 1, 0,        MOD_INT, FOLLOW_P },
    { "gate",    "",    0, 1, 0,        MOD_INT, FOLLOW_P },
    { "root",    "",    0, 127, 60,     MOD_INT, FOLLOW_P },
    { "fine",    "ct",  -100, 100, 0,   MOD_LIN, FOLLOW_P },
    { "tune",    "st",  -24, 24, 0,     MOD_LIN, FOLLOW_P },       /* the chosen slice's source's */
    { "beats",   "",    0, 64, 0,       MOD_INT, FOLLOW_P },       /* its length in beats: its tempo */
    { "tempo",   "BPM", 0, 300, 0,      MOD_LIN, FOLLOW_P | MOD_P_HIDDEN },   /* tapped on the host */
    { "follow",  "",    0, 1, 0,        MOD_INT, FOLLOW_P | MOD_P_HIDDEN },   /* the host's SOURCE page */
};

struct voice {
    unsigned on;                            /* 0 off, 1 playing, 2 fading out */
    unsigned note, n, src, age, held;
    uint32_t pos, start, end;               /* pos: the frame now (reverse: counting down) */
    float frac;                             /* between pos and the next frame */
    float ratio;                            /* speed x fine x the key's pitch (the tune: per block) */
    float gain;                             /* level x velocity */
    float a, a_inc;                         /* the attack's ramp */
    float d, d_mul;                         /* the decay */
    unsigned in, out;                       /* frames played (the fade in); a fade out's frames left */
    unsigned rev, loop, gate, choke;
};

struct state {
    const struct mod_host *host;
    float p[NP];
    unsigned mode, sel, all, nslices, nv, clock;    /* all: the slice knob at "all" (sel: the one shown) */
    struct mod_source src[MOD_SOURCES];
    struct mod_slice sl[SLICE_MAX];
    struct voice v[NVT];
    struct {                                /* the chop the host runs (mod_desc.chop) */
        unsigned on, src, done, ncuts;
        uint32_t pos;                       /* the playhead, frames of src */
        float frac;
        struct { uint32_t f; unsigned key; } cut[MAXCUTS];
    } chop;
};

static int get_src(const struct state *s, unsigned src, struct mod_sample *m)
{
    return s->host && s->host->abi >= 0x202u && s->host->sample && src < MOD_SOURCES
        && s->host->sample(s->host->host_ctx, src, m) && m->frames && m->per;
}
static int slice_used(const struct mod_slice *q) { return q->end > q->start; }

static float attack_ms(unsigned a) { float x = a / 255.0f; return 2000.0f * x * x; }
static float decay_ms(unsigned d) { float x = d / 255.0f; return 10.0f + 4000.0f * x * x; }

/* The chosen slice's values to the host, for its knobs (param_out may be 0) */
static void report(struct state *s)
{
    const struct mod_slice *q = &s->sl[s->sel];
    const struct mod_source *o = &s->src[q->src];
    struct mod_sample m;
    float len = get_src(s, q->src, &m) ? (float)m.frames : 0;
    float v[NP];
    unsigned i;
    if (!s->host || !s->host->param_out)
        return;
    v[P_MODE] = (float)s->mode, v[P_SLICE] = s->all ? -1.0f : (float)s->sel;
    v[P_LEVEL] = q->level * 100.0f / 255.0f, v[P_SPEED] = q->speed / 4096.0f;
    v[P_START] = len > 0 ? q->start * 100.0f / len : 0, v[P_END] = len > 0 ? q->end * 100.0f / len : 100;
    v[P_ATTACK] = q->attack * 100.0f / 255.0f, v[P_DECAY] = q->decay * 100.0f / 255.0f;
    v[P_REV] = (float)(q->flags & SLICE_REV ? 1 : 0), v[P_CHOKE] = (float)SLICE_CHOKE(q->flags);
    v[P_LOOP] = (float)(q->flags & SLICE_LOOP ? 1 : 0), v[P_GATE] = (float)(q->flags & SLICE_GATE ? 1 : 0);
    v[P_ROOT] = q->root, v[P_FINE] = q->fine, v[P_TUNE] = o->tune / 100.0f, v[P_BEATS] = 0;
    v[P_TEMPO] = o->tempo / 10.0f, v[P_FOLLOW] = (float)(o->flags & SRC_FOLLOW);
    for (i = P_SLICE; i < NP; i++) {
        if (v[i] < params[i].min)
            v[i] = params[i].min;
        if (v[i] > params[i].max)
            v[i] = params[i].max;
        s->p[i] = v[i];
        s->host->param_out(s->host->host_ctx, i, v[i]);
    }
}

/* What the host draws under the knobs (mod_host.show, may be 0): the chosen slice, and the
 * point being moved (at; ~0: none) */
static void show(const struct state *s, uint32_t at)
{
    const struct mod_slice *q = &s->sl[s->sel];
    if (s->host && s->host->abi >= 0x202u && s->host->show)
        s->host->show(s->host->host_ctx, q->src, at, q->start, q->end);
}

/* The slice on the knobs; SLICE_MAX: all of them (the knobs show the last one chosen, or the
 * first used: what a turn starts from) */
static void choose(struct state *s, unsigned n)
{
    if (n > SLICE_MAX || (n == s->sel && !s->all) || (n == SLICE_MAX && s->all))
        return;
    if (n == SLICE_MAX) {
        unsigned i;
        s->all = 1;
        if (!slice_used(&s->sl[s->sel]))
            for (i = 0; i < s->nslices; i++)
                if (slice_used(&s->sl[i])) {
                    s->sel = i;
                    break;
                }
    } else
        s->all = 0, s->sel = n;
    report(s);
    show(s, ~0u);
}

static void defaults(struct mod_slice *q, unsigned src, uint32_t a, uint32_t b, unsigned root)
{
    memset(q, 0, sizeof *q);
    q->start = a, q->end = b, q->src = (uint8_t)src, q->decay = 255, q->level = 255, q->speed = 4096;
    q->root = (uint8_t)root;
}

static uint32_t snap(const struct mod_sample *m, uint32_t p);

/* A slice's own value i set to x; 0 if i isn't one (the source's, or start and end) */
static int slice_set(struct mod_slice *q, unsigned i, float x)
{
    switch (i) {
    case P_LEVEL:  q->level = (uint8_t)(x * 2.55f + 0.5f); break;
    case P_SPEED:  q->speed = (int16_t)(x * 4096.0f + 0.5f > 32767 ? 32767 : x * 4096.0f + 0.5f); break;
    case P_ATTACK: q->attack = (uint8_t)(x * 2.55f + 0.5f); break;
    case P_DECAY:  q->decay = (uint8_t)(x * 2.55f + 0.5f); break;
    case P_REV:    q->flags = (uint8_t)((q->flags & ~SLICE_REV) | (x >= 0.5f ? SLICE_REV : 0)); break;
    case P_LOOP:   q->flags = (uint8_t)((q->flags & ~SLICE_LOOP) | (x >= 0.5f ? SLICE_LOOP : 0)); break;
    case P_GATE:   q->flags = (uint8_t)((q->flags & ~SLICE_GATE) | (x >= 0.5f ? SLICE_GATE : 0)); break;
    case P_CHOKE:  q->flags = (uint8_t)((q->flags & 7u) | (unsigned)(x + 0.5f) << 3); break;
    case P_ROOT:   q->root = (uint8_t)(x + 0.5f); break;
    case P_FINE:   q->fine = (int8_t)(x >= 0 ? x + 0.5f : x - 0.5f); break;
    default:       return 0;
    }
    return 1;
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    struct mod_slice *q;
    struct mod_source *o;
    struct mod_sample m;
    unsigned j;
    if (i >= NP)
        return;
    s->p[i] = x;
    q = &s->sl[s->sel], o = &s->src[q->src];
    if (i == P_SLICE) {
        choose(s, x < -0.5f ? SLICE_MAX : (unsigned)(x + 0.5f));
        return;
    }
    if (s->all && i != P_MODE && i != P_TEMPO && i != P_FOLLOW) {   /* "all": every slice */
        if (i == P_TUNE) {                  /* every source a slice plays */
            for (j = 0; j < s->nslices; j++)
                if (slice_used(&s->sl[j]))
                    s->src[s->sl[j].src].tune = (int16_t)(x >= 0 ? x * 100.0f + 0.5f : x * 100.0f - 0.5f);
            return;
        }
        if (i == P_START || i == P_END || i == P_BEATS) {
            report(s);                      /* one slice's or source's own: the knob back */
            return;
        }
        for (j = 0; j < s->nslices; j++)
            if (slice_used(&s->sl[j]))
                slice_set(&s->sl[j], i, x);
        return;
    }
    if (slice_set(q, i, x)) {
        if (s->sel >= s->nslices && slice_used(q))
            s->nslices = s->sel + 1;
        return;
    }
    switch (i) {
    case P_MODE:   s->mode = x >= 0.5f; return;
    case P_START:
    case P_END:
        if (!get_src(s, q->src, &m))
            return;
        {
            uint32_t f = snap(&m, (uint32_t)(x / 100.0f * m.frames + 0.5f));
            if (i == P_START)
                q->start = f < q->end ? f : q->end;
            else
                q->end = f > q->start ? f : q->start;
            show(s, i == P_START ? q->start : q->end);
        }
        break;
    case P_TUNE:   o->tune = (int16_t)(x >= 0 ? x * 100.0f + 0.5f : x * 100.0f - 0.5f); return;
    case P_BEATS:                           /* the tempo from the whole source's length */
        if (x >= 0.5f && get_src(s, q->src, &m))
            o->tempo = (uint16_t)((unsigned)(x + 0.5f) * 600.0f * MOD_RATE / m.frames + 0.5f);
        return;
    case P_TEMPO:  o->tempo = (uint16_t)(x * 10.0f + 0.5f); return;
    case P_FOLLOW: o->flags = (uint8_t)(x >= 0.5f ? o->flags | SRC_FOLLOW : o->flags & ~SRC_FOLLOW); return;
    }
    if (s->sel >= s->nslices && slice_used(q))
        s->nslices = s->sel + 1;
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    s->nv = NV;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    for (i = 0; i < SLICE_MAX; i++)
        defaults(&s->sl[i], 0, 0, 0, 60);
    return 1;
}

static void stop(struct voice *v)
{
    if (v->on == 1)
        v->on = 2, v->out = EDGE;
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    struct voice *v = 0;
    const struct mod_slice *q;
    unsigned n, i, ch;
    struct mod_sample m;
    float ratio;
    if (s->chop.on)                         /* chopping: the keys are the host's cuts */
        return;
    if (s->mode) {
        n = s->sel;
    } else {
        if (note < SLICE_BASE || note >= SLICE_BASE + SLICE_MAX)
            return;
        n = note - SLICE_BASE;              /* (the knobs stay: the host chooses for its own keys) */
    }
    q = &s->sl[n];
    if (n >= s->nslices || !slice_used(q) || !get_src(s, q->src, &m) || q->start >= m.frames)
        return;
    ch = SLICE_CHOKE(q->flags);
    for (i = 0; i < NV; i++)                /* the same key again, and its choke group: they stop */
        if (s->v[i].on == 1 && (s->v[i].note == note || (ch && s->v[i].choke == ch)))
            stop(&s->v[i]);
    for (i = 0; i < s->nv && !v; i++)       /* a free voice, else the oldest */
        if (!s->v[i].on)
            v = &s->v[i];
    if (!v) {
        struct voice *t = &s->v[NV];
        v = &s->v[0];
        for (i = 1; i < s->nv; i++)
            if (s->v[i].age < v->age)
                v = &s->v[i];
        for (i = NV + 1; i < NVT; i++)      /* the oldest goes on in a tail slot, fading */
            if (s->v[i].on < t->on || (s->v[i].on == t->on && s->v[i].out < t->out))
                t = &s->v[i];
        *t = *v;
        stop(t);
    }
    ratio = q->speed / 4096.0f * powf(2.0f, q->fine / 1200.0f);
    if (s->mode)
        ratio *= powf(2.0f, ((int)note - (int)q->root) / 12.0f);
    memset(v, 0, sizeof *v);
    v->on = 1, v->note = note, v->n = n, v->src = q->src, v->age = ++s->clock, v->held = 1;
    v->start = q->start, v->end = q->end < m.frames ? q->end : m.frames;
    v->rev = q->flags & SLICE_REV ? 1 : 0, v->loop = q->flags & SLICE_LOOP ? 1 : 0;
    v->gate = q->flags & SLICE_GATE ? 1 : 0, v->choke = ch;
    v->pos = v->rev ? v->end - 1 : v->start;
    v->ratio = ratio;
    v->gain = q->level / 255.0f * vel / 127.0f;
    v->a = q->attack ? 0.0f : 1.0f, v->a_inc = q->attack ? 1000.0f / (attack_ms(q->attack) * MOD_RATE) : 0;
    v->d = 1.0f, v->d_mul = q->decay < 255 ? expf(-6.9f / (decay_ms(q->decay) * 0.001f * MOD_RATE)) : 1.0f;
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned i;
    for (i = 0; i < NV; i++)
        if (s->v[i].on == 1 && s->v[i].note == note) {
            s->v[i].held = 0;
            if (s->v[i].gate || s->v[i].loop)
                stop(&s->v[i]);
        }
}

/* A frame's channel c: frame f of m (shift and mask when the chunk is a power of two, as 
 * Shuttle's pool's are: the C6748 has no divide) */
static inline float at(const struct mod_sample *m, unsigned sh, uint32_t f, unsigned c)
{
    uint32_t i = f + m->first;
    if (sh < 32)
        return m->chunk[i >> sh][(i & (m->per - 1)) * m->ch + c];
    return m->chunk[i / m->per][(i % m->per) * m->ch + c];
}

static unsigned chunk_shift(const struct mod_sample *m)
{
    unsigned sh = 32;
    if (m->per && !(m->per & (m->per - 1)))
        for (sh = 0; (1u << sh) != m->per; sh++) {}
    return sh;
}
static float sum_at(const struct mod_sample *m, unsigned sh, uint32_t f)
{
    return at(m, sh, f, 0) + (m->ch > 1 ? at(m, sh, f, 1) : 0);
}
/* The nearest zero crossing of the channels' sum (a sign change between f - 1 and f) within SNAP
 * frames of p; none: p. A cut there starts and ends near silence, so it barely clicks. */
static uint32_t snap(const struct mod_sample *m, uint32_t p)
{
    unsigned sh = chunk_shift(m), d;
    if (p >= m->frames)
        return m->frames;
    for (d = 0; d <= SNAP; d++) {
        uint32_t f = p - d;
        if (d <= p && f > 0 && (sum_at(m, sh, f - 1) < 0) != (sum_at(m, sh, f) < 0))
            return f;
        f = p + d;
        if (d && f < m->frames && f > 0 && (sum_at(m, sh, f - 1) < 0) != (sum_at(m, sh, f) < 0))
            return f;
    }
    return p;
}

/* The chop's source, playing (at its tune: as its slices will) */
static void chop_render(struct state *s, float *left, float *right, unsigned n)
{
    struct mod_sample m;
    float ratio, ss;
    unsigned i, sh;
    if (!s->chop.on || s->chop.done || !get_src(s, s->chop.src, &m)) {
        s->chop.done = 1;
        return;
    }
    sh = chunk_shift(&m), ss = m.scale / 32767.0f;
    ratio = powf(2.0f, s->src[s->chop.src].tune / 1200.0f);
    for (i = 0; i < n; i++) {
        uint32_t p = s->chop.pos, q = p + 1 < m.frames ? p + 1 : p;
        float a0 = at(&m, sh, p, 0), b0 = at(&m, sh, q, 0), f = s->chop.frac;
        float a1 = m.ch > 1 ? at(&m, sh, p, 1) : a0, b1 = m.ch > 1 ? at(&m, sh, q, 1) : b0;
        float g = ss * (p < EDGE ? (float)p / EDGE : 1.0f);
        uint32_t w;
        left[i] += (a0 + (b0 - a0) * f) * g, right[i] += (a1 + (b1 - a1) * f) * g;
        s->chop.frac += ratio;
        w = (uint32_t)s->chop.frac;
        s->chop.frac -= (float)w;
        if ((s->chop.pos += w) >= m.frames) {
            s->chop.pos = m.frames, s->chop.done = 1;
            return;
        }
    }
}

static void render(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    unsigned k, i;
    memset(left, 0, n * sizeof *left);
    memset(right, 0, n * sizeof *right);
    for (k = 0; k < NVT; k++) {
        struct voice *v = &s->v[k];
        const struct mod_source *o;
        struct mod_sample m;
        float ratio, g, ss;
        unsigned sh = 32, c1;
        if (!v->on)
            continue;
        if (!get_src(s, v->src, &m) || v->end > m.frames) {
            v->on = 0;                      /* (its source gone: the host said, or it shrank) */
            continue;
        }
        sh = chunk_shift(&m);
        c1 = m.ch > 1 ? 1 : 0;
        o = &s->src[v->src];
        ratio = v->ratio * powf(2.0f, o->tune / 1200.0f);
        if ((o->flags & SRC_FOLLOW) && o->tempo && s->host->time && s->host->time->bpm > 0)
            ratio *= s->host->time->bpm * 10.0f / o->tempo;
        ss = m.scale / 32767.0f;
        for (i = 0; i < n; i++) {
            uint32_t p = v->pos, q;
            float a0, a1, b0, b1, edge = 1.0f, left_out;
            if (v->rev)
                q = p > v->start ? p - 1 : p;
            else
                q = p + 1 < v->end ? p + 1 : p;
            a0 = at(&m, sh, p, 0), b0 = at(&m, sh, q, 0);
            a1 = c1 ? at(&m, sh, p, 1) : a0, b1 = c1 ? at(&m, sh, q, 1) : b0;
            /* the edges: in from the start, out before the end (a loop goes round instead) */
            if (v->in < EDGE)
                edge = (float)v->in / EDGE;
            if (!v->loop) {
                left_out = ((v->rev ? (float)(p - v->start) + 1.0f - v->frac : (float)(v->end - p) - v->frac)) / ratio;
                if (left_out < EDGE)
                    edge *= left_out > 0 ? left_out / EDGE : 0;
            }
            if (v->on == 2) {
                edge *= (float)v->out / EDGE;
                if (!v->out--) {
                    v->on = 0;
                    break;
                }
            }
            g = v->gain * v->a * v->d * edge * ss;
            left[i] += (a0 + (b0 - a0) * v->frac) * g;
            right[i] += (a1 + (b1 - a1) * v->frac) * g;
            v->in++;
            if (v->a < 1.0f && (v->a += v->a_inc) > 1.0f)
                v->a = 1.0f;
            v->d *= v->d_mul;
            /* on: whole frames and the rest */
            v->frac += ratio;
            {
                uint32_t w = (uint32_t)v->frac;
                v->frac -= (float)w;
                if (v->rev) {
                    if (w > v->pos - v->start) {
                        if (!v->loop) {
                            v->on = 0;
                            break;
                        }
                        w -= v->pos - v->start + 1;
                        v->pos = v->end - 1 - (w % (v->end - v->start));
                    } else
                        v->pos -= w;
                } else if (v->pos + w >= v->end) {
                    if (!v->loop) {
                        v->on = 0;
                        break;
                    }
                    v->pos = v->start + (v->pos + w - v->end) % (v->end - v->start);
                } else
                    v->pos += w;
            }
            if (v->d < 1e-4f) {             /* decayed past hearing */
                v->on = 0;
                break;
            }
        }
    }
    if (s->chop.on)
        chop_render(s, left, right, n);
}

/* Source src changed (the host): voices on it stop; arriving with no slice of its own, the first
 * free slice is all of it (a kit: a sample a key, by loading them one after another). */
static void source(void *mem, unsigned src)
{
    struct state *s = mem;
    struct mod_sample m;
    unsigned i;
    if (src >= MOD_SOURCES)
        return;
    for (i = 0; i < NVT; i++)
        if (s->v[i].on && s->v[i].src == src)
            s->v[i].on = 0;
    if (!get_src(s, src, &m))
        return;
    for (i = 0; i < s->nslices; i++)
        if (slice_used(&s->sl[i]) && s->sl[i].src == src)
            return;
    for (i = 0; i < SLICE_MAX && i < s->nslices && slice_used(&s->sl[i]); i++) {}
    if (i == SLICE_MAX)
        return;
    defaults(&s->sl[i], src, 0, m.frames, SLICE_BASE + i);
    if (i >= s->nslices)
        s->nslices = i + 1;
}

/* The lowest choke group no slice of another source uses (1 if all are) */
static unsigned free_group(const struct state *s, unsigned src)
{
    unsigned g, i;
    for (g = 1; g <= SLICE_CHOKES; g++) {
        for (i = 0; i < s->nslices; i++)
            if (slice_used(&s->sl[i]) && s->sl[i].src != src && SLICE_CHOKE(s->sl[i].flags) == g)
                break;
        if (i == s->nslices)
            return g;
    }
    return 1;
}

/* The chop (spec section 4 and 8), run by the host between blocks */
static void chop(void *mem, unsigned verb, unsigned src, unsigned key)
{
    struct state *s = mem;
    struct mod_sample m;
    unsigned i, j, g;
    switch (verb) {
    case MOD_CHOP_START:
        if (src >= MOD_SOURCES)
            return;
        for (i = 0; i < NVT; i++)           /* the source alone, to be heard */
            stop(&s->v[i]);
        memset(&s->chop, 0, sizeof s->chop);
        s->chop.on = 1, s->chop.src = src;
        return;
    case MOD_CHOP_CUT:
        if (s->chop.on && s->chop.ncuts < MAXCUTS && get_src(s, s->chop.src, &m)) {
            uint32_t f = s->chop.done ? m.frames : snap(&m, s->chop.pos);
            if (f < m.frames)
                s->chop.cut[s->chop.ncuts].f = f, s->chop.cut[s->chop.ncuts++].key = key;
        }
        return;
    case MOD_CHOP_END:
        if (!s->chop.on)
            return;
        if (s->chop.ncuts && get_src(s, s->chop.src, &m)) {
            uint32_t endf = s->chop.done ? m.frames : snap(&m, s->chop.pos);
            g = free_group(s, s->chop.src);
            for (j = 0; j < s->chop.ncuts; j++) {   /* each key: its last cut to the next cut by any key */
                unsigned k = s->chop.cut[j].key, n;
                uint32_t a = s->chop.cut[j].f, b = j + 1 < s->chop.ncuts ? s->chop.cut[j + 1].f : endf;
                for (i = j + 1; i < s->chop.ncuts && s->chop.cut[i].key != k; i++) {}
                if (i < s->chop.ncuts || k < SLICE_BASE || k >= SLICE_BASE + SLICE_MAX || b <= a)
                    continue;                   /* (a later cut of its own, or no key for it) */
                n = k - SLICE_BASE;
                defaults(&s->sl[n], s->chop.src, a, b, k);
                s->sl[n].flags = (uint8_t)(g << 3);
                if (n >= s->nslices)
                    s->nslices = n + 1;
            }
        }
        s->chop.on = 0;
        report(s);                          /* the slice on the knobs may be one just cut */
        show(s, ~0u);
        return;
    case MOD_CHOP_OFF:
        s->chop.on = 0;
        return;
    }
}

/* 0: the chop's playhead while it plays, else -1; 1: its cuts */
static int pos(void *mem, unsigned what)
{
    const struct state *s = mem;
    if (what == 1)
        return (int)s->chop.ncuts;
    return s->chop.on && !s->chop.done ? (int)s->chop.pos : -1;
}

static unsigned save(const void *mem, uint8_t *buf, unsigned max)
{
    const struct state *s = mem;
    unsigned n = s->nslices;
    while (n && !slice_used(&s->sl[n - 1]))
        n--;
    return slices_pack(s->src, s->sl, n, s->mode, buf, max);
}

static void load(void *mem, const uint8_t *buf, unsigned len)
{
    struct state *s = mem;
    static struct mod_slice was[SLICE_MAX]; /* (the table before: one load at a time) */
    unsigned i, mode = s->mode, n0 = s->nslices;
    memcpy(was, s->sl, sizeof was);
    for (i = 0; i < SLICE_MAX; i++)
        defaults(&s->sl[i], 0, 0, 0, 60);
    memset(s->src, 0, sizeof s->src);
    s->nslices = slices_unpack(buf, len, s->src, s->sl, SLICE_MAX, &mode);
    s->mode = mode, s->p[P_MODE] = (float)mode;
    for (i = 0; i < NVT; i++)               /* a voice whose slice is as it was plays on (a source's tune,
                                             * tempo or follow set while it sounds: no cut); else it fades */
        if (s->v[i].on && (s->v[i].n >= s->nslices || s->v[i].n >= n0
                           || memcmp(&was[s->v[i].n], &s->sl[s->v[i].n], sizeof was[0])))
            stop(&s->v[i]);
}

static void voices(void *mem, unsigned n)
{
    struct state *s = mem;
    s->nv = n < 1 ? 1 : n > NV ? NV : n;
}

static const char *label(unsigned i, float x)
{
    static const char *const notes[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static char b[12];
    unsigned k = x > 0 ? (unsigned)(x + 0.5f) : 0;   /* (-1: the slice knob's "all") */
    switch (i) {
    case P_MODE:   return k ? "chromatic" : "keys";
    case P_REV:    return k ? "reverse" : "forward";
    case P_LOOP:
    case P_GATE:
    case P_FOLLOW: return k ? "on" : "off";
    case P_CHOKE:  if (!k) return "off"; break;
    case P_DECAY:  if (x > 99.6f) return "end"; break;
    case P_BEATS:  if (!k) return "-"; break;
    case P_SLICE:                           /* the slice by its key (slice n on SLICE_BASE + n) */
        if (x < -0.5f)
            return "all";
        k += SLICE_BASE;
        /* fall through */
    case P_ROOT:
        if (k <= 127) {                     /* (by hand: a module's libc has no snprintf it can link) */
            const char *nm = notes[k % 12];
            int oct = (int)k / 12 - 1, j = 0;
            while (*nm)
                b[j++] = *nm++;
            if (oct < 0)
                b[j++] = '-', oct = -oct;
            b[j++] = (char)('0' + oct), b[j] = 0;
            return b;
        }
        break;
    }
    return 0;
}

static const uint8_t page_map[4 * 4] = {
    P_MODE, P_SLICE, P_LEVEL, P_SPEED,
    P_START, P_END, P_ATTACK, P_DECAY,
    P_REV, P_CHOKE, P_LOOP, P_GATE,
    P_ROOT, P_FINE, P_TUNE, P_BEATS,
};
static const char *const page_names[4] = { "play", "slice", "more", "pitch" };

const struct mod_desc module_desc = {
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_ENGINE, .name = "sampler", .author = "ELZ_1 platform",
    .licence = "MIT", .state_size = sizeof(struct state), .nparams = NP, .params = params,
    .create = create, .set_param = set_param, .note_on = note_on, .note_off = note_off, .render = render,
    .flags = MOD_F_SAMPLES | MOD_F_ONESHOT, .label = label,   /* (a slice plays out unless gated) */
    .info = "Slices of samples on keys: a kit, a chop, or one slice played chromatically.",
    .voices = voices, .npages = 4, .page_map = page_map, .page_names = page_names,
    .pos = pos, .save = save, .load = load, .source = source, .chop = chop,
};
