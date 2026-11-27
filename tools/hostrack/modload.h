/* msdk/modload.h on the computer (tools/hostrack/app.h): the modules are linked in (each
 * descriptor renamed NAME_desc, as for tools/deskrack.c; HOSTRACK_MODS names the header
 * that lists them as mods[]), and a .MOD file read from the disk is checked as on the unit
 * (header, CRC) and then stands for the linked module of the same name. Instances are
 * malloc'd; mod_pool_reset() frees them (an image takes no room: the unit's are kept apart). mod_pool_free() is hr_pool_left, which a test may
 * set to 0 to make the next load find the pool full. */
#include <stdlib.h>
#include <string.h>
#include "module.h"
#include HOSTRACK_MODS

/* The instances' room: a stack of blocks freed back to a mark. Two of them for Shuttle's two decks
 * (struct mod_pool_state names which), each the unit's whole budget: the unit measures the split. */
struct hr_pool { void *allocs[1024]; uint32_t sizes[1024]; unsigned n; uint32_t left; };
static struct hr_pool hr_pools[2] = { { .left = 19u << 20 }, { .left = 19u << 20 } }, *hr_p = &hr_pools[0];
static uint32_t hr_pool_size = 19u << 20;   /* what a reset gives back: a test makes it small for a pool always full */
#define hr_allocs       (hr_p->allocs)
#define hr_sizes        (hr_p->sizes)
#define hr_nallocs      (hr_p->n)
#define hr_pool_left    (hr_p->left)
static void *hr_keeps[256];                 /* mod_keep's (below) */
static uint32_t hr_keep_sizes[256];
static unsigned hr_nkeeps;
struct mod_pool_state { struct hr_pool *p; };
static void mod_pool_save(struct mod_pool_state *s) { s->p = hr_p; }
static void mod_pool_load(const struct mod_pool_state *s) { hr_p = s->p ? s->p : &hr_pools[0]; }
static int mod_pool_owns(const void *q)
{
    unsigned k;
    for (k = 0; k < hr_nallocs; k++)
        if (hr_allocs[k] == q)
            return 1;
    return 0;
}

static void mod_pool_reset(void)
{
    unsigned k;
    while (hr_nallocs)
        free(hr_allocs[--hr_nallocs]);
    hr_pool_left = hr_pool_size;
    for (k = 0; k < hr_nkeeps; k++)         /* (the images' blocks stay, as on the unit) */
        hr_pool_left -= hr_keep_sizes[k];
}
static uint32_t mod_pool_free(void) { return hr_pool_left; }
static uint32_t mod_pool_mark(void) { return hr_nallocs; }   /* as msdk/modload.h: back to a mark */
static void mod_pool_reset_to(uint32_t m)
{
    while (hr_nallocs > m)
        hr_nallocs--, free(hr_allocs[hr_nallocs]), hr_pool_left += hr_sizes[hr_nallocs];
}
static int mod_full;                    /* the last allocation found no room */
/* mod_keep's blocks (a module's shared block): taken from the pool and freed with the images,
 * as on the unit (they were never freed, nor counted, until 2026-11-16) */
static void mod_code_reset(void)
{
    while (hr_nkeeps)
        hr_nkeeps--, free(hr_keeps[hr_nkeeps]), hr_pool_left += hr_keep_sizes[hr_nkeeps];
}
static void *mod_keep(uint32_t size)
{
    void *p;
    if (size > hr_pool_left || hr_nkeeps == 256 || !(p = calloc(1, size ? size : 8)))
        return mod_full = 1, (void *)0;
    hr_pool_left -= size;
    hr_keep_sizes[hr_nkeeps] = size;
    return hr_keeps[hr_nkeeps++] = p;
}
static uint32_t mod_sync_cyc;           /* no caches to sync here */     /* the images are the linked modules */

static uint32_t mod_crc(uint32_t crc, const uint8_t *p, uint32_t n)
{
    unsigned k;
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (k = 0; k < 8; k++)
            crc = crc & 1 ? 0xEDB88320u ^ crc >> 1 : crc >> 1;
    }
    return ~crc;
}

static void *hr_alloc(uint32_t size)
{
    void *p;
    if (size > hr_pool_left || hr_nallocs == 1024 || !(p = calloc(1, size ? size : 8)))
        return mod_full = 1, (void *)0;
    hr_pool_left -= size;
    hr_sizes[hr_nallocs] = size;
    return hr_allocs[hr_nallocs++] = p;
}

static const struct mod_desc *mod_load(const uint8_t *f, uint32_t len, const char **err)
{
    struct mod_file_header h;
    char name[16];
    unsigned i;
    memcpy(&h, f, sizeof h);
    *err = "not a module (mkmod.py)";
    if (len < sizeof h || h.magic != MOD_MAGIC || h.format != 1)
        return 0;
    *err = "truncated";
    if (h.size > len || h.nrelocs > (len - sizeof h - h.size) / 4 || h.desc + 28 > h.size)
        return 0;
    *err = "CRC mismatch";
    if (mod_crc(0, f + sizeof h, h.size + 4 * h.nrelocs) != h.crc)
        return 0;
    memcpy(name, f + sizeof h + h.desc + 12, 15);
    name[15] = 0;
    *err = "not linked into the host build";
    for (i = 0; i < NMODS; i++)
        if (!strcmp(mods[i]->name, name)) {
            *err = 0;
            return mods[i];
        }
    return 0;
}

/* An instance in two parts (msdk/modload.h): its room, then create() once it is zeroed. */
static void *mod_room(const struct mod_desc *d) { return hr_alloc(d->state_size); }
static void *mod_create_in(const struct mod_desc *d, void *mem, const struct mod_host *host)
{
    return d->create(mem, host) ? mem : 0;
}
static void mod_zero(void *mem, uint32_t size) { memset(mem, 0, size); }
static void *mod_instance(const struct mod_desc *d, const struct mod_host *host)
{
    void *mem = hr_alloc(d->state_size);
    return mem && d->create(mem, host) ? mem : 0;
}
