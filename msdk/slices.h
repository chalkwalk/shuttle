/* The sampler's slice table (docs/design/2026-11-22-sampler-design.md), shared by
 * the module (modules/sampler) and Shuttle: the module keeps it in a song as its saved state,
 * Shuttle writes it into an instrument folder as SLICES.TXT and reads it back. One record for
 * both, so Shuttle never needs to know the module's insides.
 *
 * Packed (the song's state, MOD_STATE_MAX bytes at most), little-endian:
 *   'S', version 1, slice count, play mode (0 keys, 1 chromatic);
 *   MOD_SOURCES sources of 5 bytes: tune (cents, int16), tempo (BPM x 10, uint16), flags;
 *   count slices of 18 bytes: start, end (uint32 frames), src, attack, decay, level, speed
 *   (int16, x 4096), root, fine (int8 cents), flags.
 * Slice n sits on MIDI note SLICE_BASE + n: the 37 keys at octave 0 and the next 11.
 *
 * Unpacking and parsing take any bytes without harm (a file can be edited): out-of-range values
 * are clamped, a cut table gives the whole slices only. Plain C99. SPDX-License-Identifier: MIT */
#ifndef ELZ_SLICES_H
#define ELZ_SLICES_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef MOD_SOURCES
#define MOD_SOURCES     16                  /* (module.h's) */
#endif
#define SLICE_MAX       48
#define SLICE_BASE      48                  /* C3, the lowest key at octave 0 (msdk/ui.h UI_LOWEST) */
#define SLICE_REV       1u
#define SLICE_LOOP      2u
#define SLICE_GATE      4u                  /* plays only while its key is held */
#define SLICE_CHOKE(f)  ((unsigned)(f) >> 3)    /* its choke group, 0 none, 1-4 */
#define SLICE_CHOKES    4
#define SRC_FOLLOW      1u                  /* the source's tune follows the song's tempo */
#define SLICES_HEAD     4
#define SLICE_BYTES     18
#define SOURCE_BYTES    5
#define SLICES_BYTES(n) (SLICES_HEAD + MOD_SOURCES * SOURCE_BYTES + (n) * SLICE_BYTES)

struct mod_slice {
    uint32_t start, end;                    /* frames of the source; end > start for a slice that plays */
    uint8_t src, attack, decay, level;      /* attack, decay 0-255 on the module's curve; level 0-255 = 0..1 */
    int16_t speed;                          /* playback ratio x 4096 (4096 = 1.0); negative not used */
    uint8_t root;                           /* MIDI note it plays at as written (chromatic) */
    int8_t fine;                            /* cents, -100 .. 100 */
    uint8_t flags;                          /* SLICE_REV, SLICE_LOOP, SLICE_GATE, choke group << 3 */
};
struct mod_source {
    int16_t tune;                           /* cents, -2400 .. 2400: every slice of it */
    uint16_t tempo;                         /* BPM x 10, 0 unknown */
    uint8_t flags;                          /* SRC_FOLLOW */
};

static long slices_clamp(long v, long lo, long hi) { return v < lo ? lo : v > hi ? hi : v; }

/* A slice and a source made sane, whatever they held */
static void slice_fix(struct mod_slice *s)
{
    if (s->src >= MOD_SOURCES)
        s->src = MOD_SOURCES - 1;
    if (s->end < s->start)
        s->end = s->start;
    if (s->fine < -100 || s->fine > 100)
        s->fine = (int8_t)(s->fine < 0 ? -100 : 100);
    if (s->speed < 0)                       /* (no backwards speed: reverse is a flag) */
        s->speed = 0;
    if (s->root > 127)
        s->root = 127;
    if (SLICE_CHOKE(s->flags) > SLICE_CHOKES)
        s->flags = (uint8_t)((s->flags & 7u) | SLICE_CHOKES << 3);
}
static void source_fix(struct mod_source *s)
{
    s->tune = (int16_t)slices_clamp(s->tune, -2400, 2400);
    s->flags &= SRC_FOLLOW;
}

static void slices_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static uint32_t slices_get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The table into buf: its length, or 0 if max can't hold it */
static unsigned slices_pack(const struct mod_source *src, const struct mod_slice *s, unsigned n, unsigned mode,
                            uint8_t *buf, unsigned max)
{
    unsigned i, at = SLICES_HEAD;
    if (n > SLICE_MAX || SLICES_BYTES(n) > max)
        return 0;
    buf[0] = 'S', buf[1] = 1, buf[2] = (uint8_t)n, buf[3] = (uint8_t)(mode != 0);
    for (i = 0; i < MOD_SOURCES; i++, at += SOURCE_BYTES) {
        buf[at] = (uint8_t)src[i].tune, buf[at + 1] = (uint8_t)((uint16_t)src[i].tune >> 8);
        buf[at + 2] = (uint8_t)src[i].tempo, buf[at + 3] = (uint8_t)(src[i].tempo >> 8);
        buf[at + 4] = src[i].flags;
    }
    for (i = 0; i < n; i++, at += SLICE_BYTES) {
        const struct mod_slice *q = &s[i];
        slices_put32(buf + at, q->start), slices_put32(buf + at + 4, q->end);
        buf[at + 8] = q->src, buf[at + 9] = q->attack, buf[at + 10] = q->decay, buf[at + 11] = q->level;
        buf[at + 12] = (uint8_t)q->speed, buf[at + 13] = (uint8_t)((uint16_t)q->speed >> 8);
        buf[at + 14] = q->root, buf[at + 15] = (uint8_t)q->fine, buf[at + 16] = q->flags, buf[at + 17] = 0;
    }
    return at;
}

/* buf (len bytes) into the table: the slices read (0 for a wrong or cut header) */
static unsigned slices_unpack(const uint8_t *buf, unsigned len, struct mod_source *src, struct mod_slice *s,
                              unsigned max, unsigned *mode)
{
    unsigned i, n, at = SLICES_HEAD;
    if (len < SLICES_BYTES(0) || buf[0] != 'S' || buf[1] != 1)
        return 0;
    *mode = buf[3] != 0;
    for (i = 0; i < MOD_SOURCES; i++, at += SOURCE_BYTES) {
        src[i].tune = (int16_t)(buf[at] | buf[at + 1] << 8);
        src[i].tempo = (uint16_t)(buf[at + 2] | buf[at + 3] << 8);
        src[i].flags = buf[at + 4];
        source_fix(&src[i]);
    }
    n = buf[2];
    if (n > max)
        n = max;
    if (n > (len - at) / SLICE_BYTES)
        n = (len - at) / SLICE_BYTES;
    for (i = 0; i < n; i++, at += SLICE_BYTES) {
        struct mod_slice *q = &s[i];
        q->start = slices_get32(buf + at), q->end = slices_get32(buf + at + 4);
        q->src = buf[at + 8], q->attack = buf[at + 9], q->decay = buf[at + 10], q->level = buf[at + 11];
        q->speed = (int16_t)(buf[at + 12] | buf[at + 13] << 8);
        q->root = buf[at + 14], q->fine = (int8_t)buf[at + 15], q->flags = buf[at + 16];
        slice_fix(q);
    }
    return n;
}

#ifndef SLICES_NO_TEXT                      /* (a module needs no text: Shuttle writes the files) */
/* SLICES.TXT: "mode", a "src" line a source, a "slice" line a slice, with names in a comment so a
 * person can read and edit it on the computer. Returns its length, -1 if max can't hold it. */
static int slices_text(const struct mod_source *src, const struct mod_slice *s, unsigned n, unsigned mode,
                       char *out, unsigned max)
{
    unsigned i, at = 0;
    int k;
#define SLICES_PUT(...) do { k = snprintf(out + at, max - at, __VA_ARGS__); if (k < 0 || (unsigned)k >= max - at) return -1; at += (unsigned)k; } while (0)
    if (!max)
        return -1;
    SLICES_PUT("# elz_1 sampler instrument 1\nmode %u\n", mode != 0);
    SLICES_PUT("# src n tune(cents) tempo(BPMx10) follow\n");
    for (i = 0; i < MOD_SOURCES; i++)
        SLICES_PUT("src %u %d %u %u\n", i, src[i].tune, src[i].tempo, src[i].flags & SRC_FOLLOW);
    SLICES_PUT("# slice n src start end attack decay level speed(x4096) root fine rev loop gate choke\n");
    for (i = 0; i < n; i++) {
        const struct mod_slice *q = &s[i];
        SLICES_PUT("slice %u %u %lu %lu %u %u %u %d %u %d %u %u %u %u\n", i, q->src, (unsigned long)q->start,
                   (unsigned long)q->end, q->attack, q->decay, q->level, q->speed, q->root, q->fine,
                   q->flags & SLICE_REV ? 1u : 0u, q->flags & SLICE_LOOP ? 1u : 0u, q->flags & SLICE_GATE ? 1u : 0u,
                   SLICE_CHOKE(q->flags));
    }
#undef SLICES_PUT
    return (int)at;
}

/* SLICES.TXT into the table: the slices read (the highest slice number + 1), -1 for a line it
 * doesn't know. The whole table: slices and sources not named are empty; values out of range are clamped. */
static int slices_parse(const char *text, struct mod_source *src, struct mod_slice *s, unsigned max, unsigned *mode)
{
    const char *p = text;
    int count = 0;
    memset(src, 0, MOD_SOURCES * sizeof *src), memset(s, 0, max * sizeof *s), *mode = 0;   /* the whole table: */
    while (*p) {                            /* what a line doesn't say is empty, not what was there */
        char line[160];
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        long v[15];
        int got;
        if (len >= sizeof line)
            return -1;
        memcpy(line, p, len), line[len] = 0;
        p += len + (e != 0);
        if (len && line[len - 1] == '\r')
            line[len - 1] = 0;
        if (!line[0] || line[0] == '#')
            continue;
        if (sscanf(line, "mode %ld", &v[0]) == 1) {
            *mode = v[0] != 0;
            continue;
        }
        if ((got = sscanf(line, "src %ld %ld %ld %ld", &v[0], &v[1], &v[2], &v[3])) == 4) {
            if (v[0] >= 0 && v[0] < MOD_SOURCES) {
                struct mod_source *q = &src[v[0]];
                q->tune = (int16_t)slices_clamp(v[1], -2400, 2400);
                q->tempo = (uint16_t)slices_clamp(v[2], 0, 65535);
                q->flags = v[3] ? SRC_FOLLOW : 0;
            }
            continue;
        }
        if (sscanf(line, "slice %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld", &v[0], &v[1], &v[2], &v[3],
                   &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12], &v[13]) == 14) {
            struct mod_slice *q;
            if (v[0] < 0 || (unsigned long)v[0] >= max)
                continue;
            q = &s[v[0]];
            q->src = (uint8_t)slices_clamp(v[1], 0, MOD_SOURCES - 1);
            q->start = (uint32_t)slices_clamp(v[2], 0, 0x7FFFFFFFL);
            q->end = (uint32_t)slices_clamp(v[3], 0, 0x7FFFFFFFL);
            q->attack = (uint8_t)slices_clamp(v[4], 0, 255), q->decay = (uint8_t)slices_clamp(v[5], 0, 255);
            q->level = (uint8_t)slices_clamp(v[6], 0, 255);
            q->speed = (int16_t)slices_clamp(v[7], 0, 32767);
            q->root = (uint8_t)slices_clamp(v[8], 0, 127), q->fine = (int8_t)slices_clamp(v[9], -100, 100);
            q->flags = (uint8_t)((v[10] ? SLICE_REV : 0) | (v[11] ? SLICE_LOOP : 0) | (v[12] ? SLICE_GATE : 0)
                                 | (unsigned)slices_clamp(v[13], 0, SLICE_CHOKES) << 3);
            slice_fix(q);
            if (v[0] + 1 > count)
                count = (int)v[0] + 1;
            continue;
        }
        return -1;
    }
    return count;
}
#endif

#endif
