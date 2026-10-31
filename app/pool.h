/* The sample pool (docs/BOUNCE.md): audio in RAM, in fixed chunks with an index, so that
 * samples of any length come and go without the memory fragmenting. Shuttle owns it; the
 * audio thread records and plays, the UI lists, names and frees.
 *
 * A sample is int16, mono or stereo (interleaved), with a scale: the float value of int16
 * full scale. A bounce is taken before the master's limiter and can go over 1.0, so it is
 * kept with headroom (POOL_HEADROOM: +12 dB, still ~84 dB below it); AUX in can't, so 1.0.
 *
 * Names follow the songs' style (docs/BOUNCE.md, Names): a type word and a letter, the
 * letters in order, shared by every type and never reused while the pool lives (A..Z, AA..).
 * Plain C99, no allocation: the caller gives the memory (on the unit, the stock app's DDR). */
#ifndef POOL_H
#define POOL_H

#include <stdint.h>
#include <string.h>
#include <stdio.h>

#define POOL_CHUNK      65536u              /* bytes a chunk */
#define POOL_MAX        64                  /* samples at once */
#define POOL_MAXCH      512                 /* chunks a sample: 32 MB, more than there is */
#define POOL_NAME       16
#define POOL_HEADROOM   4.0f

struct pool_sample {
    char name[POOL_NAME];                   /* "mix A"; "" when the entry is free */
    uint8_t ch;                             /* 1 or 2 */
    int8_t link[2];                         /* a bounce's feed stems for sends A and B, -1 none */
    uint16_t bars;                          /* a bounce's length in bars, 0 for other samples */
    uint32_t num;                           /* its letters' number: never reused, so states name it */
    float scale;                            /* int16 full scale in float */
    uint32_t frames;
    uint32_t first;                         /* where in chunk[0] frame 0 is (a stretch handed over
                                             * from a ring, looper.h); 0 for one appended to */
    uint8_t saved;                          /* on the disk as it is now (loopdisk.h) */
    uint16_t nchunks;
    uint16_t chunk[POOL_MAXCH];             /* the chunks in order: at frame f, chunk[f / per] */
};

static struct pool {
    uint8_t *base;
    unsigned nchunks, nfree;
    uint16_t freel[POOL_MAXCH];             /* a stack of free chunks */
    unsigned letters;                       /* names given so far */
    struct pool_sample s[POOL_MAX];
} pool;

static unsigned pool_per(unsigned ch) { return POOL_CHUNK / (2u * ch); }   /* frames a chunk */

static void pool_init(void *base, uint32_t bytes)
{
    unsigned i;
    memset(&pool, 0, sizeof pool);
    pool.base = (uint8_t *)base;
    pool.nchunks = bytes / POOL_CHUNK > POOL_MAXCH ? POOL_MAXCH : bytes / POOL_CHUNK;
    for (i = 0; i < pool.nchunks; i++)      /* the lowest chunks first */
        pool.freel[i] = (uint16_t)(pool.nchunks - 1 - i);
    pool.nfree = pool.nchunks;
}

static uint32_t pool_bytes_free(void) { return pool.nfree * POOL_CHUNK; }
static uint32_t pool_bytes_used(void) { return (pool.nchunks - pool.nfree) * POOL_CHUNK; }

/* The letter part of the n-th name: A..Z, then AA, AB .. ZZ, then AAA .. */
static void pool_letters(unsigned n, char *out)
{
    char t[8];
    unsigned k = 0, i;
    n++;
    while (n && k < sizeof t) {             /* bijective base 26 */
        n--;
        t[k++] = (char)('A' + n % 26);
        n /= 26;
    }
    for (i = 0; i < k; i++)
        out[i] = t[k - 1 - i];
    out[k] = 0;
}

/* A new, empty sample: its index, or -1 when the index is full. */
static int pool_new(const char *type, unsigned ch, float scale)
{
    int i;
    char l[8];
    for (i = 0; i < POOL_MAX && pool.s[i].name[0]; i++)
        ;
    if (i == POOL_MAX)
        return -1;
    memset(&pool.s[i], 0, sizeof pool.s[i]);
    pool.s[i].num = pool.letters;
    pool.s[i].link[0] = pool.s[i].link[1] = -1;
    pool_letters(pool.letters++, l);
    snprintf(pool.s[i].name, POOL_NAME, "%.8s %.6s", type && *type ? type : "sample", l);
    pool.s[i].ch = ch == 1 ? 1 : 2;
    pool.s[i].scale = scale > 0 ? scale : 1.0f;
    return i;
}

static int pool_find(const char *name)
{
    int i;
    for (i = 0; i < POOL_MAX; i++)
        if (pool.s[i].name[0] && !strcmp(pool.s[i].name, name))
            return i;
    return -1;
}

/* The sample with letters number num, or -1 */
static int pool_by_num(uint32_t num)
{
    int i;
    for (i = 0; i < POOL_MAX; i++)
        if (pool.s[i].name[0] && pool.s[i].num == num)
            return i;
    return -1;
}

static void pool_free(int id)
{
    struct pool_sample *s;
    unsigned c;
    if (id < 0 || id >= POOL_MAX || !pool.s[id].name[0])
        return;
    s = &pool.s[id];
    for (c = s->nchunks; c-- > 0;)          /* back on the stack: the first chunk on top */
        pool.freel[pool.nfree++] = s->chunk[c];
    s->name[0] = 0, s->nchunks = 0, s->frames = 0;
}

static int16_t pool_q(float x, float k)
{
    float v = x * k;
    return (int16_t)(v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (int)(v + (v >= 0 ? 0.5f : -0.5f)));
}

/* Frames n of l (and r, stereo; r may be 0: l on both) added to the end. Returns the frames
 * kept: fewer when the pool or the sample's chunk table is full. */
static unsigned pool_append(int id, unsigned n, const float *l, const float *r)
{
    struct pool_sample *s = &pool.s[id];
    unsigned per = pool_per(s->ch), i;
    float k = 32767.0f / s->scale;
    for (i = 0; i < n; i++) {
        unsigned at = s->frames % per;
        int16_t *p;
        if (!at && s->frames / per == s->nchunks) {    /* a new chunk */
            if (!pool.nfree || s->nchunks == POOL_MAXCH)
                break;
            s->chunk[s->nchunks++] = pool.freel[--pool.nfree];
        }
        p = (int16_t *)(pool.base + (uint32_t)s->chunk[s->frames / per] * POOL_CHUNK) + at * s->ch;
        p[0] = pool_q(l[i], k);
        if (s->ch == 2)
            p[1] = pool_q(r ? r[i] : l[i], k);
        s->frames++;
    }
    return i;
}

/* Frames n already int16 (interleaved as the sample's channels) added to the end, as they are
 * (a file loaded: its scale 1.0). Returns the frames kept, as pool_append. */
static unsigned pool_append16(int id, unsigned n, const int16_t *f)
{
    struct pool_sample *s = &pool.s[id];
    unsigned per = pool_per(s->ch), i;
    for (i = 0; i < n; i++) {
        unsigned at = s->frames % per;
        int16_t *p;
        if (!at && s->frames / per == s->nchunks) {
            if (!pool.nfree || s->nchunks == POOL_MAXCH)
                break;
            s->chunk[s->nchunks++] = pool.freel[--pool.nfree];
        }
        p = (int16_t *)(pool.base + (uint32_t)s->chunk[s->frames / per] * POOL_CHUNK) + at * s->ch;
        p[0] = f[i * s->ch];
        if (s->ch == 2)
            p[1] = f[i * 2 + 1];
        s->frames++;
    }
    return i;
}

static int16_t *pool_at(const struct pool_sample *s, uint32_t f)
{
    unsigned per = pool_per(s->ch);
    f += s->first;
    return (int16_t *)(pool.base + (uint32_t)s->chunk[f / per] * POOL_CHUNK) + f % per * s->ch;
}

/* Frames n from frame at into l and r (r may be 0; a mono sample gives l on both). Past the
 * end: silence. */
static void pool_read(int id, uint32_t at, unsigned n, float *l, float *r)
{
    const struct pool_sample *s = &pool.s[id];
    float k = s->scale / 32767.0f;
    unsigned i;
    for (i = 0; i < n; i++, at++) {
        float a = 0, b = 0;
        if (at < s->frames) {
            const int16_t *p = pool_at(s, at);
            a = p[0] * k, b = s->ch == 2 ? p[1] * k : a;
        }
        l[i] = a;
        if (r)
            r[i] = b;
    }
}

/* Frames n at frame at, written over what is there (the splice); not past the end. */
static void pool_write(int id, uint32_t at, unsigned n, const float *l, const float *r)
{
    struct pool_sample *s = &pool.s[id];
    float k = 32767.0f / s->scale;
    unsigned i;
    for (i = 0; i < n && at < s->frames; i++, at++) {
        int16_t *p = pool_at(s, at);
        p[0] = pool_q(l[i], k);
        if (s->ch == 2)
            p[1] = pool_q(r ? r[i] : l[i], k);
    }
}

#endif
