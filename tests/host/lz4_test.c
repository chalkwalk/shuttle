/* Host test of sdk/lz4.h and msdk/modpack.h on the modules as built (format 2, hako/tools/hako/lz4.py):
 * each unpacks to its CRC; cut short anywhere it is refused; a byte of its block changed is
 * refused (by the block's checks or by the CRC) or comes out the same, and is never written past
 * the room given; room one
 * byte short is refused. Then the decoder's edges by hand: an offset before the start, an
 * overlapping match, a run's 255s, a block stopping after a match.
 *
 * The apps as the disk keeps them (NAME.APP, format 2: lz4.py pack_app(); the launcher's run() does
 * the same decode and CRC) are tried the same way.
 *
 *   lz4_test FILE.MOD... NAME.APP...      (tests/host/run.sh: every module in work/modules, the apps) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#define MODLOAD_HOST_TEST
#define REG32(a)        (*(volatile uint32_t *)(uintptr_t)(a))
#include "modload.h"
#include "modpack.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: lz4: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define GUARD           64

static uint8_t f[1 << 21], g[1 << 21], good[1 << 21], out[(1 << 21) + GUARD];   /* (Shuttle passed 1 MB, 2026-11-15; apps may be 12 MB) */

static uint32_t rd32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* an app of format 2 into out as the launcher does it: the block's length, or 0 */
static uint32_t app_unpack(const uint8_t *f, uint32_t n, uint32_t cap)
{
    uint32_t size = rd32(f + 12), packed = rd32(f + 24);
    if (n < 32 || memcmp(f, "eapp", 4) || rd32(f + 4) != 2 || n != 32 + packed || size > cap)
        return 0;
    if (lz4_decode(f + 32, packed, out, size) != size || mod_crc(0, out, size) != rd32(f + 20))
        return 0;
    return size;
}

static void guarded(uint32_t cap)
{
    memset(out + cap, 0xA5, GUARD);
}
static int guard_ok(uint32_t cap)
{
    unsigned i;
    for (i = 0; i < GUARD; i++)
        if (out[cap + i] != 0xA5)
            return 0;
    return 1;
}

int main(int argc, char **argv)
{
    unsigned a, files = 0, apps = 0;
    uint64_t in_bytes = 0, disk_bytes = 0;
    uint32_t seed = 1;
    for (a = 1; a < (unsigned)argc; a++) {
        FILE *fp = fopen(argv[a], "rb");
        uint32_t n, k, cut, i;
        CHECK(fp, "%s: not read", argv[a]);
        n = (uint32_t)fread(f, 1, sizeof f, fp);
        fclose(fp);
        if (n >= 32 && !memcmp(f, "eapp", 4)) {
            k = rd32(f + 12);
            CHECK(k <= sizeof out - GUARD, "%s: unpacked length %u", argv[a], k);
            guarded(k);
            CHECK(app_unpack(f, n, k) == k && guard_ok(k), "%s: app not unpacked to its CRC", argv[a]);
            memcpy(good, out, k);
            guarded(k - 1);
            CHECK(!app_unpack(f, n, k - 1) && guard_ok(k - 1), "%s: unpacked into a byte too little", argv[a]);
            for (cut = 1; cut < 64; cut++) {    /* cut short (the length kept): refused */
                uint32_t m = 32 + (uint32_t)((uint64_t)(n - 32) * cut / 64);
                memcpy(g, f, m);
                g[24] = (uint8_t)(m - 32), g[25] = (uint8_t)((m - 32) >> 8), g[26] = (uint8_t)((m - 32) >> 16), g[27] = 0;
                guarded(k);
                CHECK(!app_unpack(g, m, k) && guard_ok(k), "%s: cut to %u of %u bytes, unpacked", argv[a], m, n);
            }
            for (i = 0; i < 100; i++) {
                uint32_t at;
                memcpy(g, f, n);
                seed = seed * 1664525u + 1013904223u;
                at = 32 + (seed >> 8) % (n - 32);
                g[at] ^= (uint8_t)(1 + (seed & 0x7F));
                guarded(k);
                CHECK((!app_unpack(g, n, k) || !memcmp(out, good, k)) && guard_ok(k),
                      "%s: byte %u changed, unpacked to something else (or past its room)", argv[a], at);
            }
            apps++, in_bytes += k + 32, disk_bytes += n;
            continue;
        }
        CHECK(n > 32 && f[4] == 2, "%s: not format 2 (mkmod.py writes LZ4)", argv[a]);
        k = mod_unpacked_len(f, n);
        CHECK(k > 32 && k <= sizeof out - GUARD, "%s: unpacked length %u", argv[a], k);
        guarded(k);
        CHECK(mod_unpack(f, n, out, k) == k && guard_ok(k) && out[4] == 1, "%s: not unpacked", argv[a]);
        memcpy(good, out, k);
        guarded(k - 1);
        CHECK(!mod_unpack(f, n, out, k - 1) && guard_ok(k - 1), "%s: unpacked into a byte too little", argv[a]);
        for (cut = 0; cut < 64; cut++) {        /* cut short: refused */
            uint32_t m = 32 + (uint32_t)((uint64_t)(n - 32) * cut / 64);
            guarded(k);
            CHECK(!mod_unpack(f, m, out, k) && guard_ok(k), "%s: cut to %u of %u bytes, unpacked", argv[a], m, n);
        }
        for (i = 0; i < 300; i++) {             /* one byte of the block changed: refused (or the same bytes:
                                                 * an offset moved within zeros), never past its room */
            uint32_t at;
            memcpy(g, f, n);
            seed = seed * 1664525u + 1013904223u;
            at = 32 + (seed >> 8) % (n - 32);
            g[at] ^= (uint8_t)(1 + (seed & 0x7F));
            guarded(k);
            CHECK((!mod_unpack(g, n, out, k) || !memcmp(out, good, k)) && guard_ok(k),
                  "%s: byte %u changed, unpacked to something else (or past its room)", argv[a], at);
        }
        files++, in_bytes += k, disk_bytes += n;
    }
    {                                           /* the decoder's edges */
        static const uint8_t lit[] = { 0x50, 'h', 'e', 'l', 'l', 'o' };
        static const uint8_t overlap[] = { 0x14, 'a', 1, 0, 0x10, 'b' };    /* a, then 8 more a: off 1, len 8 */
        static const uint8_t before[] = { 0x10, 'a', 2, 0, 0x10, 'b' };     /* off 2 with 1 byte made */
        static const uint8_t long_run[] = { 0xF0, 255, 3 };                   /* 15 + 255 + 3 literals, cut */
        static const uint8_t ends_on_match[] = { 0x14, 'a', 1, 0 };
        uint8_t d[400];
        CHECK(lz4_decode(lit, sizeof lit, d, sizeof d) == 5 && !memcmp(d, "hello", 5), "literals only");
        CHECK(lz4_decode(overlap, sizeof overlap, d, sizeof d) == 10 && !memcmp(d, "aaaaaaaaab", 10), "an overlapping match");
        CHECK(!lz4_decode(overlap, sizeof overlap, d, 9), "an overlapping match past the room");
        CHECK(!lz4_decode(before, sizeof before, d, sizeof d), "an offset before the start");
        CHECK(!lz4_decode(long_run, sizeof long_run, d, sizeof d), "a long run cut off");
        CHECK(!lz4_decode(ends_on_match, sizeof ends_on_match, d, sizeof d), "a block stopping after a match");
        CHECK(!lz4_decode(lit, 0, d, sizeof d), "an empty block");
    }
    CHECK(files > 0, "no modules given");
    printf("PASS: lz4: %u modules and %u apps unpacked to their CRCs (%.0f %% on the disk), cut short or damaged refused "
           "and never past their room; the decoder's edges\n", files, apps, 100.0 * (double)disk_bytes / (double)in_bytes);
    return 0;
}
