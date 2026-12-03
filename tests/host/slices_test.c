/* The sampler's slice table (msdk/slices.h) and module ABI 2.2's additions (msdk/module.h): the
 * table packed into a song's module state and back, written as an instrument's SLICES.TXT and
 * back, and the new interface fields after every old one (a minor adds only at the end). */
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "slices.h"

static unsigned fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: slices: " __VA_ARGS__); printf("\n"); } } while (0)

static int same_slice(const struct mod_slice *a, const struct mod_slice *b)
{
    return a->start == b->start && a->end == b->end && a->src == b->src && a->attack == b->attack && a->decay == b->decay
        && a->level == b->level && a->speed == b->speed && a->root == b->root && a->fine == b->fine && a->flags == b->flags;
}
static int same_src(const struct mod_source *a, const struct mod_source *b)
{
    return a->tune == b->tune && a->tempo == b->tempo && a->flags == b->flags;
}

int main(void)
{
    static struct mod_slice s[SLICE_MAX], t[SLICE_MAX];
    static struct mod_source src[MOD_SOURCES], src2[MOD_SOURCES];
    static uint8_t buf[MOD_STATE_MAX];
    static char text[8192];
    unsigned i, n, mode = 9;

    CHECK(MOD_ABI >= 0x202u && MOD_ABI_MIN == 0x200u, "ABI %x, min %x", MOD_ABI, MOD_ABI_MIN);
    CHECK(offsetof(struct mod_desc, source) > offsetof(struct mod_desc, picks)
          && offsetof(struct mod_desc, chop) > offsetof(struct mod_desc, picks), "2.2's desc fields not at the end");
    CHECK(offsetof(struct mod_host, sample) > offsetof(struct mod_host, shared)
          && offsetof(struct mod_host, show) > offsetof(struct mod_host, shared), "2.2's host fields not at the end");
    CHECK(SLICES_BYTES(SLICE_MAX) <= MOD_STATE_MAX, "a full table is %u bytes", (unsigned)SLICES_BYTES(SLICE_MAX));

    for (i = 0; i < SLICE_MAX; i++) {        /* every field away from its default, and its extremes */
        s[i].start = 1000u * i + (i == 7 ? 0xFFFFFF00u : 0), s[i].end = s[i].start + 977 * i + 1;
        s[i].src = (uint8_t)(i % MOD_SOURCES), s[i].attack = (uint8_t)(i * 5), s[i].decay = (uint8_t)(255 - i);
        s[i].level = (uint8_t)(i * 3), s[i].speed = (int16_t)(i == 3 ? 32767 : 4096 + 100 * (int)i);
        s[i].root = (uint8_t)(48 + i), s[i].fine = (int8_t)(i == 5 ? -100 : (int)i - 20);
        s[i].flags = (uint8_t)((i & 7) | (i % 5) << 3);
    }
    for (i = 0; i < MOD_SOURCES; i++)
        src[i].tune = (int16_t)(i * 300 - 2400), src[i].tempo = (uint16_t)(i * 77), src[i].flags = (uint8_t)(i & 1);

    n = slices_pack(src, s, SLICE_MAX, 1, buf, sizeof buf);
    CHECK(n == SLICES_BYTES(SLICE_MAX) && n <= MOD_STATE_MAX, "packed %u bytes", n);
    memset(t, 0x55, sizeof t), memset(src2, 0x55, sizeof src2);
    CHECK(slices_unpack(buf, n, src2, t, SLICE_MAX, &mode) == SLICE_MAX && mode == 1, "unpacked count or mode (%u)", mode);
    for (i = 0; i < SLICE_MAX && same_slice(&s[i], &t[i]); i++) {}
    CHECK(i == SLICE_MAX, "slice %u differs after unpack", i);
    for (i = 0; i < MOD_SOURCES && same_src(&src[i], &src2[i]); i++) {}
    CHECK(i == MOD_SOURCES, "source %u differs after unpack", i);

    CHECK(slices_pack(src, s, SLICE_MAX, 0, buf, 100) == 0, "packed into too little room");
    CHECK(slices_unpack(buf, 3, src2, t, SLICE_MAX, &mode) == 0, "a cut header taken");
    n = slices_pack(src, s, SLICE_MAX, 0, buf, sizeof buf);
    CHECK(slices_unpack(buf, n - 5, src2, t, SLICE_MAX, &mode) == SLICE_MAX - 1, "a cut table: not the whole slices only");
    buf[0] = 'X';
    CHECK(slices_unpack(buf, n, src2, t, SLICE_MAX, &mode) == 0, "a wrong tag taken");
    buf[0] = 'S';
    {   /* any bytes, no harm (a song file can be edited): a count beyond the room */
        uint8_t junk[MOD_STATE_MAX];
        for (i = 0; i < sizeof junk; i++)
            junk[i] = (uint8_t)(i * 37 + 11);
        junk[0] = 'S', junk[1] = 1, junk[2] = 250;
        n = slices_unpack(junk, sizeof junk, src2, t, SLICE_MAX, &mode);
        CHECK(n <= SLICE_MAX && mode <= 1, "junk: %u slices, mode %u", n, mode);
        for (i = 0; i < n && t[i].src < MOD_SOURCES && (t[i].flags >> 3) <= 4; i++) {}
        CHECK(i == n, "junk: slice %u out of range (src %u, choke %u)", i, t[i].src, t[i].flags >> 3);
    }

    CHECK(slices_text(src, s, SLICE_MAX, 1, text, sizeof text) > 0, "text: no room");
    memset(t, 0, sizeof t), memset(src2, 0, sizeof src2);
    CHECK(slices_parse(text, src2, t, SLICE_MAX, &mode) == SLICE_MAX && mode == 1, "text: not read back");
    for (i = 0; i < SLICE_MAX && same_slice(&s[i], &t[i]); i++) {}
    CHECK(i == SLICE_MAX, "text: slice %u differs", i);
    for (i = 0; i < MOD_SOURCES && same_src(&src[i], &src2[i]); i++) {}
    CHECK(i == MOD_SOURCES, "text: source %u differs", i);
    CHECK(slices_text(src, s, SLICE_MAX, 1, text, 100) < 0, "text into too little room");
    {   /* a hand-edited table: no src line, a slice missing between two; what isn't there is empty,
         * not what the arrays held before (the last instrument's, or the stack's) */
        static const uint8_t z[sizeof(struct mod_slice)];
        memset(t, 0x5A, sizeof t), memset(src2, 0x5A, sizeof src2), mode = 7;
        CHECK(slices_parse("slice 0 0 10 20 1 1 200 1000 60 0 0 0 0 0\nslice 2 0 30 40 1 1 200 1000 62 0 0 0 0 0\n",
                           src2, t, SLICE_MAX, &mode) == 3, "a gap: not read");
        for (i = 0; i < MOD_SOURCES && !src2[i].tune && !src2[i].tempo && !src2[i].flags; i++) {}
        CHECK(i == MOD_SOURCES, "no src line: source %u kept junk (tune %d, tempo %u)", i, src2[i].tune, src2[i].tempo);
        CHECK(!memcmp(&t[1], z, sizeof z) && !memcmp(&t[3], z, sizeof z), "a gap: slice 1 or 3 kept junk");
        CHECK(mode == 0, "no mode line: mode %u kept", mode);
    }
    CHECK(slices_parse("slice 0 0 10 20\nnonsense\n", src2, t, SLICE_MAX, &mode) < 0, "a bad line taken");
    CHECK(slices_parse("slice 0 99 10 5 999 -4 300 70000 200 -900 1 1 1 9\n", src2, t, SLICE_MAX, &mode) == 1
          && t[0].src == MOD_SOURCES - 1 && t[0].end >= t[0].start && t[0].attack == 255 && t[0].decay == 0
          && t[0].level == 255 && t[0].speed == 32767 && t[0].root == 127 && t[0].fine == -100 && (t[0].flags >> 3) == 4,
          "out of range not clamped (src %u, end %u, speed %d, fine %d, choke %u)", t[0].src, (unsigned)t[0].end, t[0].speed,
          t[0].fine, t[0].flags >> 3);
    CHECK(slices_parse("src 3 -9999 60000 1\n", src2, t, SLICE_MAX, &mode) == 0 && src2[3].tune == -2400 && src2[3].flags == 1,
          "a source line not clamped (%d)", src2[3].tune);

    if (fails)
        printf("FAIL: slices: %u of %u checks\n", fails, checks);
    else
        printf("PASS: slices: 48 slices and 16 sources packed in %u bytes and back, as SLICES.TXT and back, any bytes taken without harm, ABI 2.2 at the end (%u checks)\n",
               (unsigned)SLICES_BYTES(SLICE_MAX), checks);
    return fails != 0;
}
