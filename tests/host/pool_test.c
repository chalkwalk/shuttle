/* Host test of app/pool.h, the sample pool (docs/BOUNCE.md). */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "pool.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: pool: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static float l[1000], r[1000], a[1000], b[1000];

/* frame f's test value on channel c: a ramp that tells frames and channels apart */
static float val(uint32_t f, unsigned c) { return (float)((f * 7 + c * 3) % 2000) / 1000.0f - 1.0f; }

static void fill(int id, uint32_t frames)
{
    uint32_t f = 0;
    unsigned i, n, got;
    while (f < frames) {
        n = frames - f > 1000 ? 1000 : frames - f;
        for (i = 0; i < n; i++)
            l[i] = val(f + i, 0), r[i] = val(f + i, 1);
        got = pool_append(id, n, l, r);
        CHECK(got == n, "append kept %u of %u at frame %u", got, n, f);
        f += n;
    }
}

static void verify(int id, uint32_t frames, unsigned ch, float scale)
{
    uint32_t f;
    float tol = scale / 32767.0f;
    for (f = 0; f < frames; f += 997) {     /* odd steps: reads across chunk boundaries */
        unsigned i, n = frames - f > 997 ? 997 : frames - f;
        pool_read(id, f, n, a, b);
        for (i = 0; i < n; i++) {
            CHECK(fabsf(a[i] - val(f + i, 0)) <= tol, "%d frame %u left %f, not %f", id, f + i, a[i], val(f + i, 0));
            CHECK(fabsf(b[i] - (ch == 2 ? val(f + i, 1) : a[i])) <= tol, "%d frame %u right", id, f + i);
        }
    }
}

int main(void)
{
    static uint8_t mem[40 * POOL_CHUNK + 123];
    int x, y, z, i;
    char t[8];
    uint32_t per2 = POOL_CHUNK / 4;

    pool_init(mem, sizeof mem);
    CHECK(pool.nchunks == 40 && pool_bytes_free() == 40 * POOL_CHUNK, "40 chunks");

    pool_letters(0, t); CHECK(!strcmp(t, "A"), "A: %s", t);
    pool_letters(25, t); CHECK(!strcmp(t, "Z"), "Z: %s", t);
    pool_letters(26, t); CHECK(!strcmp(t, "AA"), "AA: %s", t);
    pool_letters(27, t); CHECK(!strcmp(t, "AB"), "AB: %s", t);
    pool_letters(26 + 26 * 26, t); CHECK(!strcmp(t, "AAA"), "AAA: %s", t);

    x = pool_new("mix", 2, POOL_HEADROOM);
    y = pool_new("aux", 1, 1.0f);
    CHECK(!strcmp(pool.s[x].name, "mix A") && !strcmp(pool.s[y].name, "aux B"), "names %s, %s",
          pool.s[x].name, pool.s[y].name);
    CHECK(pool_find("aux B") == y && pool_find("aux A") < 0, "find");

    fill(x, 3 * per2 + 17);                 /* 4 chunks, the last barely */
    fill(y, 2 * per2 + 5);                  /* mono: 2 frames a chunk's stereo one, 2 chunks */
    CHECK(pool.s[x].nchunks == 4 && pool.s[y].nchunks == 2, "chunks %u, %u", pool.s[x].nchunks, pool.s[y].nchunks);
    verify(x, pool.s[x].frames, 2, POOL_HEADROOM);
    verify(y, pool.s[y].frames, 1, 1.0f);

    pool_read(x, pool.s[x].frames - 2, 5, a, b);    /* past the end: silence */
    CHECK(a[2] == 0 && b[4] == 0 && a[1] != 0, "past the end");

    l[0] = 9, l[1] = -9;                    /* over the scale: clipped, not wrapped */
    pool_write(y, 0, 2, l, 0);
    pool_read(y, 0, 2, a, 0);
    CHECK(a[0] > 0.999f && a[1] < -0.999f, "clip %f %f", a[0], a[1]);
    l[0] = val(0, 0), l[1] = val(1, 0);     /* put back */
    pool_write(y, 0, 2, l, 0);

    /* fragmentation: free the first, make one longer than any gap, interleaved with y */
    pool_free(x);
    CHECK(pool_find("mix A") < 0 && pool_bytes_used() == 2 * POOL_CHUNK, "freed");
    z = pool_new("mix", 2, POOL_HEADROOM);
    CHECK(!strcmp(pool.s[z].name, "mix C"), "letters not reused: %s", pool.s[z].name);
    fill(z, 30 * per2);
    verify(z, pool.s[z].frames, 2, POOL_HEADROOM);
    verify(y, 2 * per2 + 5, 1, 1.0f);       /* y untouched */

    /* full: append keeps what fits and says so */
    x = pool_new("full", 2, 1.0f);
    for (i = 0; i < 1000; i++)
        l[i] = r[i] = 0.5f;
    {
        uint32_t kept = 0;
        unsigned got;
        while ((got = pool_append(x, 1000, l, r)) == 1000)
            kept += got;
        kept += got;
        CHECK(pool.nfree == 0 && kept == 8 * per2, "full after %u frames (%u chunks free)", kept, pool.nfree);
    }
    pool_free(x), pool_free(y), pool_free(z);
    CHECK(pool.nfree == 40, "all back: %u", pool.nfree);

    for (i = 0; i < POOL_MAX; i++)
        CHECK(pool_new("t", 1, 1) >= 0, "entry %d", i);
    CHECK(pool_new("t", 1, 1) < 0, "the index full");

    printf("PASS: pool (chunks, names, reads across chunks, fragmentation, full)\n");
    return 0;
}
