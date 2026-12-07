/* TinySoundFont (tsf.h) on the unit, for the modules that play the GM font (gm; wavetable makes
 * its acoustic banks by playing a note through it): an arena for its allocations, its maths
 * without libm, and the font's tables parsed once into a block every module shares (GM_TABLES).
 * Header only: include once, from the module's one source file.
 * SPDX-License-Identifier: MIT */
#ifndef GM_TSFHOST_H
#define GM_TSFHOST_H

#include <stdint.h>
#include <string.h>
#include "gmram.h"

static unsigned char *heap;                 /* only while create() runs: nothing allocates later */
static unsigned heap_left;

/* Each block starts on 8: tsf keeps doubles in its structs, and this chip's double loads drop
 * the low address bits (a 4-byte header gave NaNs here, and none on the computer). */
#define HEAD            8u

static void *gm_alloc(size_t n)
{
    unsigned char *p = heap;
    n = (n + HEAD + 7) & ~(size_t)7;
    if (n > heap_left)
        return 0;
    *(size_t *)p = n;
    heap += n, heap_left -= n;
    return p + HEAD;
}

static void *gm_realloc(void *o, size_t n)
{
    size_t have = o ? *(size_t *)((unsigned char *)o - HEAD) - HEAD : 0;
    void *p;
    if (o && have >= n)
        return o;
    if (!(p = gm_alloc(n)))
        return 0;
    if (o)
        memcpy(p, o, have);
    return p;
}

static void gm_free(void *p) { (void)p; }

/* tsf's maths, at note-on and block rate only. newlib's libm can't be linked into a module
 * (its near data needs the B14 a module doesn't have), and pitch and level don't need its last
 * bits. No division in the first two: the chip does it in software.
 * noipa: each a whole function, called. Split and partly inlined (gm_exp2.part.0), GCC's code for
 * the chip gave wrong numbers in some callers and right ones in others: a release's slope came
 * out 0.9999993 for 0.996, so a note held its level through its release and was cut at its end,
 * a click at every note's end with our font (the user, 2026-11-19; TimGM6mb's notes stop looping
 * at the release and die away in the sample, which hid it). Measured on the unit with a probe
 * build: right as whole functions. A call is a few cycles, at block rate. */
union dbits { double d; uint64_t u; };

__attribute__((noipa)) static double gm_exp2(double x)
{
    union dbits b;
    int i;
    double f;
    if (x < -1000.0)
        return 0;
    if (x > 1000.0)
        x = 1000.0;
    i = (int)x - (x < (int)x);
    f = (x - i) * 0.6931471805599453;       /* e^f by its series: 1e-9 on 0 .. ln 2 */
    f = 1 + f * (1 + f * (0.5 + f * (1.0 / 6 + f * (1.0 / 24 + f * (1.0 / 120 + f * (1.0 / 720 + f / 5040))))));
    b.d = f;
    b.u += (uint64_t)(int64_t)i << 52;
    return b.d;
}

__attribute__((noipa)) static double gm_log2(double x)
{
    union dbits b;
    int e;
    double m, t, tt;
    if (x <= 0)
        return -1000.0;
    b.d = x;
    e = (int)(b.u >> 52 & 0x7FF) - 1023;
    b.u = (b.u & 0xFFFFFFFFFFFFFull) | (uint64_t)1023 << 52;
    m = b.d;                                /* 1 .. 2 */
    if (m > 1.4142135623730951)
        m *= 0.5, e++;
    t = (m - 1) / (m + 1), tt = t * t;      /* atanh's series: 1e-9 on 0.7 .. 1.4 */
    return e + 2.885390081777927 * t * (1 + tt * (1.0 / 3 + tt * (1.0 / 5 + tt * (1.0 / 7 + tt / 9))));
}

static double gm_tan(double x)              /* 0 .. pi / 2: a filter's cutoff */
{
    double xx = x * x;
    double s = x * (1 - xx / 6 * (1 - xx / 20 * (1 - xx / 42 * (1 - xx / 72))));
    double c = 1 - xx / 2 * (1 - xx / 12 * (1 - xx / 30 * (1 - xx / 56 * (1 - xx / 90))));
    return c > 1e-6 ? (float)s / (float)c : 1e6;  /* a float division: the double one is in software */
}

/* The same in float, for what runs each block (a cutoff, a gain, a pitch moving): MPYSP
 * takes 4 cycles where MPYDP takes 10. 2^x to 2e-7 (the series on -0.5 .. 0.5). */
union fbits { float f; uint32_t u; };

__attribute__((noipa)) static float gm_exp2f(float x)   /* (noipa: as gm_exp2) */
{
    union fbits b;
    int i;
    float f;
    if (x < -126.0f)
        return 0;
    if (x > 126.0f)
        x = 126.0f;
    i = (int)(x + (x < 0 ? -0.5f : 0.5f));  /* nearest */
    f = (x - (float)i) * 0.6931471805599453f;
    f = 1 + f * (1 + f * (0.5f + f * (1.0f / 6 + f * (1.0f / 24 + f * (1.0f / 120 + f * (1.0f / 720))))));
    b.f = f;
    b.u += (uint32_t)i << 23;
    return b.f;
}

static float gm_tanf(float x)               /* 0 .. pi / 2, in float: a filter's cutoff each block */
{
    float xx = x * x;
    float s = x * (1 - xx * (1.0f / 6) * (1 - xx * (1.0f / 20) * (1 - xx * (1.0f / 42) * (1 - xx * (1.0f / 72)))));
    float c = 1 - xx * 0.5f * (1 - xx * (1.0f / 12) * (1 - xx * (1.0f / 30) * (1 - xx * (1.0f / 56) * (1 - xx * (1.0f / 90)))));
    return c > 1e-6f ? s / c : 1e6f;
}

static float gm_sqrtf(float x)
{
    double y = gm_exp2(gm_log2(x) * 0.5);
    return (float)(0.5 * (y + x / y));
}

#define TSF_NO_STDIO
#define TSF_MALLOC      gm_alloc
#define TSF_REALLOC     gm_realloc
#define TSF_FREE        gm_free
#define TSF_MEMCPY      memcpy
#define TSF_MEMSET      memset
#define TSF_POW(a, b)   gm_exp2((b) * gm_log2(a))
#define TSF_POWF(a, b)  ((float)gm_exp2((double)(b) * gm_log2(a)))
#define TSF_EXPF(x)     ((float)gm_exp2((x) * 1.4426950408889634))
#define TSF_LOG(x)      (gm_log2(x) * 0.6931471805599453)
#define TSF_LOG10(x)    (gm_log2(x) * 0.30102999566398120)
#define TSF_TAN         gm_tan
#define TSF_EXP2(x)     gm_exp2(x)
#define TSF_EXP2F(x)    gm_exp2f(x)
#define TSF_TANF(x)     gm_tanf(x)
#define TSF_SQRTF       gm_sqrtf
#define TSF_SQRT        gm_sqrtf            /* tsf.h's guard tests this name, its code the other */
#ifdef GM_PROBE                             /* a measuring build: cycles in the volume's label */
#include "cc.h"
static uint32_t gm_pr[8];                   /* runs unfiltered, filtered; pitch and gain; voices;
                                             * blocks; a voice's set-up; envelopes; the cutoff */
#define GM_PR_ADD(k, t0) (gm_pr[k] += TSCL - (t0))
#endif
#define TSF_STATIC                          /* (the desktop build links gm and wavetable into one program) */
#define TSF_IMPLEMENTATION
#include "tsf.h"

/* The font's tables, read only once parsed: 76 ms for TimGM6mb, too long to stop a song for. 
 * Shuttle zeroes the magic at start and has one instance made then, so this layout can't go stale. */
#define GM_TABLES_MAGIC 0x31544D47u         /* "GMT1" */
struct gm_tables {
    uint32_t magic, head[3];                /* the font's header: another font, parsed again */
    tsf *f;
    uint32_t pad;
    unsigned char mem[(1u << 20) - 24];
};
#ifdef _TMS320C6X
#define GM_TABLES       ((struct gm_tables *)0xC3800000u)   /* 1 MB; 0.6 for TimGM6mb */
#else
static struct gm_tables gm_host_tables;     /* (the computer: a block of the program's own) */
#define GM_TABLES       (&gm_host_tables)
#endif
/* The font's tables, parsed if they aren't (or are another font's, told by key: the RAM header's
 * three words after the magic): 0 if they can't be. Leaves the arena pointed at the tables'
 * block: the caller points it at its own before tsf_copy. */
static int gm_font_tables_key(const unsigned char *font, uint32_t n, const uint32_t *key)
{
    struct gm_tables *t = GM_TABLES;
    if (t->magic == GM_TABLES_MAGIC && !memcmp(t->head, key, sizeof t->head))
        return 1;
    t->magic = 0;
    heap = t->mem, heap_left = sizeof t->mem;
    if (!(t->f = tsf_load_memory(font, (int)n)))
        return 0;
    t->f->refCount = gm_alloc(sizeof(int)); /* or tsf_copy puts it in this instance */
    if (!t->f->refCount)
        return 0;
    *t->f->refCount = 1;
    memcpy(t->head, key, sizeof t->head);
    t->magic = GM_TABLES_MAGIC;
    return 1;
}

/* The same for the font in RAM (its header the key), or another (a test's: its place and size). */
static int gm_font_tables(const unsigned char *font, uint32_t n)
{
    const uint32_t *h = (const uint32_t *)GM_RAM_HEAD;
    uint32_t key[3] = { n, (uint32_t)(uintptr_t)font, 0 }, len;
    return gm_font_tables_key(font, n, h && font == gm_ram_font(&len) ? h + 1 : key);
}

#endif
