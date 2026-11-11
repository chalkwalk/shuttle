/* weather: wind, rain, surf and fire made from noise, filters and random events, rendered to
 * WAV files to listen to before any of it becomes a module (2026-11-10, the ambient review: "do
 * you think we can get realistic options here? ... it needs to sound right").
 *
 *   cc -O2 -o weather tools/weather/weather.c -lm && ./weather OUTDIR [SECONDS]
 *
 * Each is 48 kHz stereo, levelled to about -20 dBFS RMS, peaks under -1 dBFS. Recipes are our
 * own, after the general ideas in the procedural audio literature (filtered noise moved by slow
 * random walks; many small events; a bubble's rising pitch for a drop on water).
 * SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SR      48000
#define PI      3.14159265358979f

static uint32_t rng = 0x12345678u;
static float rnd01(void) { rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5; return (rng >> 8) * (1.0f / 16777216.0f); }
static float white(void) { return 2 * rnd01() - 1; }

/* a smooth random walk: a new target every `every` seconds (+-50 %), glided to */
struct walk { float v, to, k; unsigned n; float every, lo, hi; };
static void walk_init(struct walk *w, float every, float lo, float hi)
{
    w->every = every, w->lo = lo, w->hi = hi, w->v = w->to = lo + (hi - lo) * rnd01(), w->n = 0;
    w->k = 1.0f / (every * SR * 0.5f);
}
static float walk_run(struct walk *w)
{
    if (w->n == 0)
        w->to = w->lo + (w->hi - w->lo) * rnd01(), w->n = (unsigned)(w->every * SR * (0.5f + rnd01()));
    w->n--;
    w->v += w->k * (w->to - w->v);
    return w->v;
}

struct svf { float s1, s2; };
static float svf_bp(struct svf *f, float hz, float q, float x, float *lp)  /* band (and low) */
{
    float g = tanf(PI * (hz < 20000 ? hz : 20000) / SR), k = 1 / q, a1 = 1 / (1 + g * (g + k));
    float v3 = x - f->s2, v1 = a1 * f->s1 + g * a1 * v3, v2 = f->s2 + g * v1;
    f->s1 = 2 * v1 - f->s1, f->s2 = 2 * v2 - f->s2;
    if (lp)
        *lp = v2;
    return v1;
}
static float lp1(float *z, float hz, float x) { *z += (1 - expf(-2 * PI * hz / SR)) * (x - *z); return *z; }

/* ---- wind ---- */
static void wind(float *l, float *r, unsigned n)
{
    struct walk slow, fast, own[2], whf;
    struct svf body[2] = { 0 }, wh1[2] = { 0 }, wh2[2] = { 0 };
    float rum[2] = { 0 }, rum2[2] = { 0 };
    unsigned i, c;
    walk_init(&slow, 6, 0.05f, 1), walk_init(&fast, 0.9f, -0.25f, 0.25f), walk_init(&whf, 3, 0, 1);
    walk_init(&own[0], 2.5f, -0.2f, 0.2f), walk_init(&own[1], 2.5f, -0.2f, 0.2f);
    for (i = 0; i < n; i++) {
        float gs = walk_run(&slow), gf = walk_run(&fast), wf = walk_run(&whf);
        for (c = 0; c < 2; c++) {
            float g = gs + gf * gs + walk_run(&own[c]) * 0.5f, x = white(), y, low, w;
            g = g < 0 ? 0 : g > 1.2f ? 1.2f : g;
            y = svf_bp(&body[c], 220 + 950 * g + 60 * c, 0.7f + 1.6f * g, x, 0) * (0.15f + 0.85f * g);
            low = lp1(&rum2[c], 90, lp1(&rum[c], 90, white())) * (0.3f + 0.9f * g) * 6;
            w = g - 0.6f;                   /* whistles: only in the strong gusts */
            w = w > 0 ? w * 2.5f : 0;
            w *= svf_bp(&wh1[c], 650 + 700 * wf + 500 * g, 70, x, 0) + 0.6f * svf_bp(&wh2[c], (650 + 700 * wf + 500 * g) * 1.63f, 90, x, 0);
            (c ? r : l)[i] = y + low + 0.5f * w;
        }
    }
}

/* ---- rain ---- */
#define NDROP 96
struct drop { int on; unsigned t, len; float amp, pan, f0, rise, dec, ph; int plink; struct svf bp; float bf; };
static void rain(float *l, float *r, unsigned n)
{
    struct drop d[NDROP] = { 0 };
    struct svf bed[2] = { 0 };
    float hp[2] = { 0 }, lvl;
    struct walk lv, rate;
    unsigned i, k, c;
    walk_init(&lv, 5, 0.8f, 1.2f), walk_init(&rate, 4, 300, 900);    /* drops a second */
    for (i = 0; i < n; i++) {
        float out[2] = { 0, 0 }, rt = walk_run(&rate);
        lvl = walk_run(&lv);
        for (c = 0; c < 2; c++) {           /* the bed: hiss of the far drops, 400 Hz - 7 kHz */
            float x = white(), lo;
            hp[c] += (1 - expf(-2 * PI * 400 / SR)) * (x - hp[c]);
            svf_bp(&bed[c], 5000, 0.5f, x - hp[c], &lo);
            out[c] += 0.22f * lvl * lo;
        }
        if (rnd01() < rt / SR)              /* a new drop */
            for (k = 0; k < NDROP; k++)
                if (!d[k].on) {
                    struct drop *p = &d[k];
                    float a = rnd01();
                    memset(&p->bp, 0, sizeof p->bp);
                    p->on = 1, p->t = 0, p->pan = rnd01(), p->amp = 0.05f + 0.6f * a * a * a;   /* most small */
                    p->plink = rnd01() < 0.07f;
                    if (p->plink) {         /* a drop on water: a bubble's blip, its pitch up fast */
                        /* (v1: 6-26 ms rings rising over 3x that, 18 % of drops: "a load of birds";
                         * a real bubble's ring is a few ms and its rise is over in that time) */
                        p->f0 = 1500 + 2500 * rnd01(), p->rise = 0.15f + 0.25f * rnd01();
                        p->dec = 0.0015f + 0.003f * rnd01(), p->ph = 0, p->amp *= 0.35f;
                    } else {                /* a patter on the ground or a roof (v2: 1.8-6.8 kHz, Q 3, rings to
                                             * 10 ms: "crinkly ... rain hitting autumn leaves") */
                        p->bf = 600 + 2200 * rnd01(), p->dec = 0.001f + 0.003f * rnd01();
                    }
                    p->len = (unsigned)(p->dec * 6 * SR);
                    break;
                }
        for (k = 0; k < NDROP; k++) {
            struct drop *p = &d[k];
            float t, e, y;
            if (!p->on)
                continue;
            t = (float)p->t / SR, e = expf(-t / p->dec);
            if (p->plink) {
                float f = p->f0 * (1 + p->rise * (1 - expf(-t / p->dec)));   /* up within its ring */
                p->ph += f / SR, p->ph -= (int)p->ph;
                y = sinf(2 * PI * p->ph) * e * (t < 0.0003f ? t / 0.0003f : 1) + 0.3f * white() * e;
            } else
                y = svf_bp(&p->bp, p->bf, 1, p->t < 24 ? white() : 0, 0) * e * 3;
            out[0] += p->amp * y * (1 - p->pan), out[1] += p->amp * y * p->pan;
            if (++p->t >= p->len)
                p->on = 0;
        }
        l[i] = out[0], r[i] = out[1];
    }
}

/* ---- surf ---- */
#define NWAVE 4
struct wave { int on; float t, rise, dec, fdec, pan, pan2, size; float lp[2], hp[2], flp[2], fhp[2]; };
static void surf(float *l, float *r, unsigned n)
{
    struct wave w[NWAVE] = { 0 };
    float next = 0.5f, wash[2] = { 0 }, wash2[2] = { 0 };
    unsigned i, k, c;
    for (i = 0; i < n; i++) {
        float t = (float)i / SR, out[2] = { 0, 0 };
        if (t >= next) {
            for (k = 0; k < NWAVE && w[k].on; k++)
                ;
            if (k < NWAVE) {
                struct wave *p = &w[k];
                memset(p, 0, sizeof *p);
                p->on = 1, p->rise = 2.2f + 1.5f * rnd01(), p->dec = 1.8f + 1.2f * rnd01(), p->fdec = 1.5f + 1.0f * rnd01();   /* (v2: 3-5 s: its last bubbles "drippy") */
                p->pan = 0.1f + 0.8f * rnd01(), p->size = 0.6f + 0.4f * rnd01();
                p->pan2 = p->pan < 0.5f ? p->pan + 0.3f + 0.3f * rnd01() : p->pan - 0.3f - 0.3f * rnd01();   /* breaks along the shore */
            }
            next = t + 7 + 5 * rnd01();
        }
        for (c = 0; c < 2; c++)             /* the sea's wash between waves */
            out[c] += 0.12f * lp1(&wash2[c], 350, lp1(&wash[c], 350, white())) * 3;
        for (k = 0; k < NWAVE; k++) {
            struct wave *p = &w[k];
            float e, b, f, u;
            if (!p->on)
                continue;
            u = p->t / p->rise;             /* the swell, then the crash, then away */
            e = u < 1 ? u * u : expf(-(p->t - p->rise) / p->dec);
            b = u < 1 ? u * u * u : e;
            f = u < 0.9f ? 0 : (u < 1 ? (u - 0.9f) * 10 : expf(-(p->t - p->rise) / p->fdec));   /* the foam */
            for (c = 0; c < 2; c++) {
                float m = p->t / (p->rise + 2 * p->dec), pn, g, x = white(), body, fz, cr;
                m = m > 1 ? 1 : m, pn = p->pan + (p->pan2 - p->pan) * m * m * (3 - 2 * m);
                g = c ? pn : 1 - pn;
                g = 0.15f + 0.85f * g;      /* (v1: 0.3 + 0.7, fixed; the peak to 3700 Hz) */
                body = lp1(&p->lp[c], 200 + 2600 * b, lp1(&p->hp[c], 200 + 2600 * b, x));
                cr = white();               /* the foam: a crackle of tiny bubbles, high */
                /* (v2: its fifth power, sparse spikes: drips once the wave faded; v3 tried the cube:
                 * still spiky) plain noise, a hiss */
                fz = lp1(&p->flp[c], 5000, cr) - lp1(&p->fhp[c], 900, cr);   /* 0.9-5 kHz: hiss, not sizzle */
                fz *= f * 0.4f;
                out[c] += p->size * g * (1.6f * e * body + fz);
            }
            p->t += 1.0f / SR;
            if (u > 1 && p->t - p->rise > 6 * p->fdec)
                p->on = 0;
        }
        l[i] = out[0], r[i] = out[1];
    }
}

/* ---- fire ---- */
#define NCR 48
struct crackle { int on; unsigned t, len; float amp, pan, f, dec; struct svf bp; int pop; struct svf body; };
static void fire(float *l, float *r, unsigned n)
{
    struct crackle cr[NCR] = { 0 };
    struct walk fl, hf;
    float roar[2] = { 0 }, roar2[2] = { 0 }, hiss[2] = { 0 };
    unsigned i, k, c, cluster = 0, gap = 0;
    walk_init(&fl, 1.5f, 0.8f, 1.1f), walk_init(&hf, 0.3f, 0.7f, 1.0f);   /* (v1: 0.4 s 0.6-1.3, 0.08 s 0.3-1.5) */
    for (i = 0; i < n; i++) {
        float out[2] = { 0, 0 }, f1 = walk_run(&fl), f2 = walk_run(&hf);
        int start = 0;
        for (c = 0; c < 2; c++) {
            float x = white();
            /* the bed: a low, steady rumble under the crackle, not a wind (v1: 260 Hz at 0.5,
             * swung hard, and a swung hiss over 2.5 kHz that read as a brush scraping) */
            out[c] += 0.03f * f1 * lp1(&roar2[c], 140, lp1(&roar[c], 140, x)) * 4;   /* (v2: 0.22: "too much blowing") */
            hiss[c] += (1 - expf(-2 * PI * 2500 / SR)) * (x - hiss[c]);
            out[c] += 0.002f * f2 * (x - hiss[c]);
        }
        if (cluster && gap == 0)            /* a crackle's followers, 10-60 ms apart */
            start = 1, cluster--, gap = (unsigned)((0.01f + 0.05f * rnd01()) * SR);
        if (gap)
            gap--;
        if (rnd01() < 12.0f / SR) {         /* about 12 a second start */
            start = 1;
            if (rnd01() < 0.3f)
                cluster = 2 + (unsigned)(4 * rnd01()), gap = (unsigned)((0.01f + 0.05f * rnd01()) * SR);
        }
        if (start || rnd01() < 0.4f / SR)
            for (k = 0; k < NCR; k++)
                if (!cr[k].on) {
                    struct crackle *p = &cr[k];
                    float a = rnd01();
                    memset(p, 0, sizeof *p);
                    p->on = 1, p->pan = rnd01(), p->pop = !start;     /* (the rare ones: pops) */
                    p->amp = p->pop ? 0.5f + 0.4f * rnd01() : 0.04f + 0.9f * a * a * a * a;
                    p->f = 1500 + 4000 * rnd01(), p->dec = p->pop ? 0.006f : 0.0008f + 0.004f * rnd01();
                    p->len = (unsigned)(p->dec * 6 * SR) + 64;
                    break;
                }
        for (k = 0; k < NCR; k++) {
            struct crackle *p = &cr[k];
            float e, y, x;
            if (!p->on)
                continue;
            e = expf(-(float)p->t / (p->dec * SR));
            x = p->t < (p->pop ? 24u : 8u) ? white() * 2 : 0;
            y = svf_bp(&p->bp, p->f, 1.5f, x, 0) * e * 2;
            if (p->pop)                     /* a pop has a body: a dull thump, untuned (v2: 260 Hz at Q 6
                                             * rang as a tonal blip) */
                y += 2.5f * svf_bp(&p->body, 300, 0.7f, x, 0) * e;
            out[0] += p->amp * y * (1 - p->pan), out[1] += p->amp * y * p->pan;
            if (++p->t >= p->len)
                p->on = 0;
        }
        l[i] = out[0], r[i] = out[1];
    }
}

/* to about -20 dBFS RMS, peaks under -1 dBFS (soft above -6) */
static void level(float *l, float *r, unsigned n)
{
    double e = 0;
    float g, pk = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        e += 0.5 * (l[i] * l[i] + r[i] * r[i]);
    g = 0.1f / (float)sqrt(e / n + 1e-20);
    for (i = 0; i < n; i++) {
        float *x[2] = { &l[i], &r[i] };
        for (int c = 0; c < 2; c++) {
            float v = *x[c] * g, a = fabsf(v);
            if (a > 0.5f)
                a = 0.5f + 0.39f * tanhf((a - 0.5f) / 0.39f);
            *x[c] = v < 0 ? -a : a;
            pk = a > pk ? a : pk;
        }
    }
    printf("  peak %.2f dBFS\n", 20 * log10f(pk));
}

static void wav(const char *path, const float *l, const float *r, unsigned n)
{
    FILE *f = fopen(path, "wb");
    uint32_t v;
    uint16_t h;
    unsigned i;
    if (!f) { perror(path); exit(1); }
#define W32(x) (v = (x), fwrite(&v, 4, 1, f))
#define W16(x) (h = (x), fwrite(&h, 2, 1, f))
    fwrite("RIFF", 1, 4, f), W32(36 + n * 4), fwrite("WAVEfmt ", 1, 8, f), W32(16), W16(1), W16(2);
    W32(SR), W32(SR * 4), W16(4), W16(16), fwrite("data", 1, 4, f), W32(n * 4);
    for (i = 0; i < n; i++) {
        int16_t s[2] = { (int16_t)lrintf(l[i] * 32767), (int16_t)lrintf(r[i] * 32767) };
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*fn)(float *, float *, unsigned); } w[] = {
        { "wind", wind }, { "rain", rain }, { "surf", surf }, { "fire", fire },
    };
    unsigned n = (unsigned)((argc > 2 ? atof(argv[2]) : 30) * SR), k;
    float *l = calloc(n, sizeof *l), *r = calloc(n, sizeof *r);
    char path[512];
    if (argc < 2) { fprintf(stderr, "usage: weather OUTDIR [SECONDS]\n"); return 1; }
    for (k = 0; k < sizeof w / sizeof w[0]; k++) {
        printf("%s\n", w[k].name);
        memset(l, 0, n * sizeof *l), memset(r, 0, n * sizeof *r);
        w[k].fn(l, r, n);
        level(l, r, n);
        snprintf(path, sizeof path, "%s/%s.wav", argv[1], w[k].name);
        wav(path, l, r, n);
    }
    return 0;
}
