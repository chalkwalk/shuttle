/* Loading modules (msdk/module.h) at run time: a NAME.MOD file read into RAM is checked,
 * copied to a 64 KB-aligned place in the module pool, relocated, and its descriptor
 * returned; mod_instance() gives an instance its zeroed state and calls create().
 *
 * The pool is DDR the app doesn't otherwise use: by default 0xC2D00000 up to the launcher
 * (0xC3F00000); an app may set it with mod_pool_init() before loading anything (Shuttle: from
 * the end of its own memory, __app_end, to what it keeps at the top). It has two ends:
 * - images (code and constants) from the top down: a host loads each file once and keeps
 *   its descriptor, so every instance on every track runs one copy, and a new song copies
 *   nothing (macro's 337 KB took 13.5 ms of a 14.9 ms start). mod_code_reset() frees them,
 *   for new module files. A module's writable statics are then shared by all its instances
 *   and kept from song to song: module.h asks for none (scratch only).
 * - instance state from the bottom up, a bump allocator: mod_pool_reset() frees it all, so a
 *   host changing one module makes every instance again (a delay's state is the big part).
 *
 * mod_relocate() is plain C with no hardware, shared with the host test (tests/host). */

#include <string.h>
#include "module.h"

#ifndef MOD_POOL_LOW
#define MOD_POOL_LOW    0xC2D00000u
#endif
#ifndef MOD_POOL_HIGH
#define MOD_POOL_HIGH   0xC3F00000u         /* the launcher (GAPP_ORIGIN_launcher) */
#endif

static uint32_t mod_pool_low = MOD_POOL_LOW;
static uint32_t mod_pool_next = MOD_POOL_LOW, mod_code_low = MOD_POOL_HIGH;
static uint32_t mod_pool_high = 0xFFFFFFFFu;    /* the instances' ceiling below the images (Shuttle's
                                                 * second deck splits the room in two) */
static uint32_t mod_code_floor;             /* images and kept blocks stay above it (Shuttle's decks:
                                             * the top of the second deck's instances) */
static int mod_full;                        /* the last allocation found no room */
/* The instances' room, as a value: a host with two of them (Shuttle's decks) swaps them. */
struct mod_pool_state { uint32_t low, next, high; };
static void mod_pool_save(struct mod_pool_state *s) { s->low = mod_pool_low, s->next = mod_pool_next, s->high = mod_pool_high; }
static void mod_pool_load(const struct mod_pool_state *s) { mod_pool_low = s->low, mod_pool_next = s->next, mod_pool_high = s->high; }
static int mod_pool_owns(const void *p) { return (uint32_t)p >= mod_pool_low && (uint32_t)p < mod_pool_next; }

static void mod_pool_reset(void) { mod_pool_next = mod_pool_low; }
/* The pool's bottom (64 KB aligned), before anything is loaded. */
static void mod_pool_init(uint32_t low) { mod_pool_low = mod_pool_next = (low + 0xFFFFu) & ~0xFFFFu; }
/* A mark in the pool, and back to it: what was allocated after it is free again, what came
 * before stays (Shuttle keeps its send effects at the bottom across a song change). */
static uint32_t mod_pool_mark(void) { return mod_pool_next; }
static void mod_pool_reset_to(uint32_t m) { mod_pool_next = m >= mod_pool_low && m <= mod_pool_next ? m : mod_pool_low; }
static void mod_code_reset(void) { mod_code_low = MOD_POOL_HIGH; }
static uint32_t mod_pool_free(void) { return (mod_pool_high < mod_code_low ? mod_pool_high : mod_code_low) - mod_pool_next; }

static uint32_t mod_crc(uint32_t crc, const uint8_t *p, uint32_t n)
{
    static uint32_t table[256];             /* by the byte: a module loads while a song plays */
    unsigned k, b;
    if (!table[1])
        for (b = 0; b < 256; b++) {
            uint32_t c = b;
            for (k = 0; k < 8; k++)
                c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
            table[b] = c;
        }
    crc = ~crc;
    while (n--)
        crc = table[(crc ^ *p++) & 0xFF] ^ crc >> 8;
    return ~crc;
}

/* Move an image linked at `from` to run at `to` (both 64 KB aligned). 0 if a relocation
 * points outside the image. */
static int mod_relocate(uint8_t *img, uint32_t size, const uint8_t *rel, uint32_t n,
                        uint32_t from, uint32_t to)
{
    uint32_t d = to - from, i;
    if (d & 0xFFFF)                         /* MVKH moves the high half only: the low must not change */
        return 0;
    for (i = 0; i < n; i++) {
        uint32_t r = rel[4 * i] | rel[4 * i + 1] << 8 | rel[4 * i + 2] << 16 | (uint32_t)rel[4 * i + 3] << 24;
        uint32_t off = r & 0x3FFFFFFF, w;
        uint8_t *p = img + off;
        if (off > size - 4 || off & 3)
            return 0;
        w = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
        if (r >> 30 == MOD_REL_ABS32)
            w += d;
        else if (r >> 30 == MOD_REL_MVKH)
            w = (w & ~(0xFFFFu << 7)) | (((w >> 7) + (d >> 16)) & 0xFFFF) << 7;
        else
            return 0;
        p[0] = w; p[1] = w >> 8; p[2] = w >> 16; p[3] = w >> 24;
    }
    return 1;
}

#ifndef MODLOAD_HOST_TEST
static void *mod_alloc(uint32_t size, uint32_t align)
{
    uint32_t a = (mod_pool_next + align - 1) & ~(align - 1), top = mod_pool_high < mod_code_low ? mod_pool_high : mod_code_low;
    if (a < mod_pool_next || a > top || size > top - a)
        return mod_full = 1, (void *)0;
    mod_pool_next = a + size;
    return (void *)a;
}

/* New code in RAM: write the data cache back, drop the program cache. */
static uint32_t mod_sync_cyc;               /* the last cache sync's cycles (lab: the load's split) */
static void mod_cache_sync(void)
{
    uint32_t t0 = TSCL;
    REG32(0x01845044) = 1;                  /* L1DWBINV */
    while (REG32(0x01845044) & 1)
        ;
    REG32(0x01845004) = 1;                  /* L2WBINV */
    while (REG32(0x01845004) & 1)
        ;
    REG32(0x01845028) = 1;                  /* L1PINV */
    while (REG32(0x01845028) & 1)
        ;
    mod_sync_cyc = TSCL - t0;
}

/* An image's room, at the top end (64 KB aligned, as the relocations need). */
static void *mod_code_alloc(uint32_t size)
{
    uint32_t a = (mod_code_low - size) & ~0xFFFFu;
    if (size > mod_code_low - mod_pool_low || a < mod_pool_next || a < mod_code_floor)
        return mod_full = 1, (void *)0;
    return (void *)(mod_code_low = a);
}

/* Memory kept with the images (a module's shared block, mod_host.shared), zeroed. */
static void *mod_keep(uint32_t size)
{
    uint32_t a = (mod_code_low - size) & ~7u;
    if (size > mod_code_low - mod_pool_low || a < mod_pool_next || a < mod_code_floor)
        return mod_full = 1, (void *)0;
    memset((void *)a, 0, size);
    return (void *)(mod_code_low = a);
}

/* A module file (len bytes at f) into the pool; its descriptor, or 0 and a reason. Load each
 * file once and keep the descriptor: the image stays until mod_code_reset(). */
static const struct mod_desc *mod_load(const uint8_t *f, uint32_t len, const char **err)
{
    struct mod_file_header h;
    const struct mod_desc *d;
    uint8_t *img;
    memcpy(&h, f, sizeof h);
    *err = "not a module (mkmod.py)";
    if (len < sizeof h || h.magic != MOD_MAGIC || h.format != 1)
        return 0;
    *err = "truncated";
    if (h.size > len || h.nrelocs > (len - sizeof h - h.size) / 4 || h.desc > h.size - sizeof *d)
        return 0;
    *err = "CRC mismatch";
    if (mod_crc(0, f + sizeof h, h.size + 4 * h.nrelocs) != h.crc)
        return 0;
    *err = "out of module memory";
    if (!(img = mod_code_alloc(h.size)))
        return 0;
    memcpy(img, f + sizeof h, h.size);
    *err = "bad relocation";
    if (!mod_relocate(img, h.size, f + sizeof h + h.size, h.nrelocs, h.link_base, (uint32_t)img))
        return 0;
    mod_cache_sync();
    d = (const struct mod_desc *)(img + h.desc);
    *err = "built for another ABI";
    if (d->magic != MOD_MAGIC || d->abi < MOD_ABI_MIN || d->abi > MOD_ABI)
        return 0;
    *err = 0;
    return d;
}

/* An instance in two parts, for a host that clears a big state in pieces between blocks (Shuttle's
 * builder): its room, not zeroed; then create() on it, once it is all zeros. */
static void *mod_room(const struct mod_desc *d) { return mod_alloc(d->state_size ? d->state_size : 8, 8); }
static void *mod_create_in(const struct mod_desc *d, void *mem, const struct mod_host *host)
{
    return d->create(mem, host) ? mem : 0;
}

/* Zeroing a big state (a delay's 576 KB) is most of a start: double words, eight a turn. */
static void mod_zero(void *mem, uint32_t size)
{
    uint64_t *p = mem;
    uint32_t n = size / 64, i;
    for (i = 0; i < n; i++, p += 8)
        p[0] = 0, p[1] = 0, p[2] = 0, p[3] = 0, p[4] = 0, p[5] = 0, p[6] = 0, p[7] = 0;
    memset(p, 0, size % 64);
}

/* An instance: its state from the pool, zeroed, then create(); 0 if that fails. */
static void *mod_instance(const struct mod_desc *d, const struct mod_host *host)
{
    void *mem = mod_alloc(d->state_size ? d->state_size : 8, 8);
    if (!mem)
        return 0;
    mod_zero(mem, d->state_size);
    return d->create(mem, host) ? mem : 0;
}
#endif
