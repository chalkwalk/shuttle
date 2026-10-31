/* The songs' texts in one space (docs/design/2026-11-28-text-space-design.md): BACK's copy, KEEP's,
 * the cued song, the song being loaded, RECOVER's record, a bounce's copy, the save's and the texts
 * waiting for the stop. Until 2026-11-28 each was an array of CFG_MAX (the largest song there can
 * be, 1.13 MB) and eight of them took 9 MB from the modules' memory, for songs of 13-17 KB: the
 * fifth wavetable of a new song found no room. Now each is a block of its real size.
 *
 * First fit over a table of the blocks in address order: a freed block's room joins its neighbours
 * by being gone from the table, so nothing is ever merged or moved. A text is never moved either
 * (a load parses in place). Called from the panel and the background pass, never the audio
 * interrupt. No room (or the table full): 0, and the caller says so and does nothing half.
 * Plain C99, no allocation: the caller gives the memory. SPDX-License-Identifier: MIT */
#ifndef TEXTS_H
#define TEXTS_H

#include <stdint.h>
#include <string.h>

#define TEXT_BLOCKS     24                  /* blocks at once: the eight texts and up to 8 waiting, and room */

static struct {
    char *mem;
    uint32_t size, n;
    struct { uint32_t off, len; } b[TEXT_BLOCKS];   /* by offset; len rounded up to 8 */
} texts;

static void text_init(char *mem, uint32_t size)
{
    texts.mem = mem, texts.size = size & ~7u, texts.n = 0;
}

static uint32_t text_round(uint32_t n) { return (n + 7u) & ~7u; }

/* the gap before block i (i == n: the gap after the last) */
static uint32_t text_gap_at(unsigned i) { return i ? texts.b[i - 1].off + texts.b[i - 1].len : 0; }
static uint32_t text_gap(unsigned i) { return (i < texts.n ? texts.b[i].off : texts.size) - text_gap_at(i); }

static char *text_alloc(uint32_t need)
{
    unsigned i;
    need = text_round(need ? need : 1);
    if (texts.n == TEXT_BLOCKS || need < 8)     /* (need < 8: it wrapped) */
        return 0;
    for (i = 0; i <= texts.n; i++)
        if (text_gap(i) >= need) {
            uint32_t at = text_gap_at(i);
            memmove(&texts.b[i + 1], &texts.b[i], (texts.n - i) * sizeof texts.b[0]);
            texts.b[i].off = at, texts.b[i].len = need, texts.n++;
            return texts.mem + at;
        }
    return 0;
}

static int text_find(const char *p)
{
    unsigned i;
    for (i = 0; p && i < texts.n; i++)
        if (texts.mem + texts.b[i].off == p)
            return (int)i;
    return -1;
}

static void text_free(const char *p)
{
    int i = text_find(p);
    if (i < 0)
        return;
    memmove(&texts.b[i], &texts.b[i + 1], (texts.n - (unsigned)i - 1) * sizeof texts.b[0]);
    texts.n--;
}

/* The block keeps its first len bytes; the rest is room again (a writer asked for a bound). */
static void text_trim(const char *p, uint32_t len)
{
    int i = text_find(p);
    if (i >= 0 && text_round(len ? len : 1) < texts.b[i].len)
        texts.b[i].len = text_round(len ? len : 1);
}

/* The largest block that would be given now */
static uint32_t text_room(void)
{
    uint32_t best = 0;
    unsigned i;
    for (i = 0; i <= texts.n; i++)
        if (text_gap(i) > best)
            best = text_gap(i);
    return best;
}

#endif
