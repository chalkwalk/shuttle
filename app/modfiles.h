/* Shuttle (main.c), the module files: the disk scan, loading a slot, values matched by name. Part of main.c, cut along its seams (the review 4.3,
 * 2026-11-11): included once, where it stood, so it sees main.c's statics and order;
 * not a separate unit. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_MODFILES_H
#define SHUTTLE_MODFILES_H
static int send_bottom;                     /* load_all put the sends at the pool's bottom (a reset
                                             * elsewhere: not any more) */

/* --- module files --- */
static void add_file(const char *dir, const char *name)
{
    struct modfile *m = &files[nfiles];
    static uint32_t used;
    FIL f;
    UINT n;
    uint32_t desc;
    if (nfiles == MAX_FILES) {              /* said, not silent: twice a module went missing unseen */
        snprintf(status, sizeof status, "too many modules: %.12s out", name);
        return;
    }
    if ((unsigned)snprintf(m->path, sizeof m->path, "%s/%s", dir, name) >= sizeof m->path
            || f_open(&f, m->path, FA_READ) != FR_OK)
        return;
    m->len = f_size(&f);
    m->desc = 0, m->shared = 0;
    if (nfiles == 0)
        used = 0;
    {                                       /* read to the pool's far end, then unpacked (LZ4, format 2) */
        uint8_t *at = file_pool + FILE_POOL - m->len, *to = file_pool + used;   /* or moved to its place */
        if (m->len < 32 || m->len > FILE_POOL - used || f_read(&f, at, m->len, &n) != FR_OK || n != m->len) {
            f_close(&f);
            if (m->len > FILE_POOL - used)
                snprintf(status, sizeof status, "%.24s: no room", name);
            return;
        }
        f_close(&f);
        if (at[4] == 2) {
            uint32_t k = mod_unpacked_len(at, m->len);
            if (!k || k > (uint32_t)(at - to) || mod_unpack(at, m->len, to, k) != k) {
                snprintf(status, sizeof status, "%.14s: damaged or no room", name);
                return;
            }
            m->len = k;
        } else
            memmove(to, at, m->len);
    }
    m->data = file_pool + used;
    desc = m->data[12] | m->data[13] << 8 | m->data[14] << 16 | (uint32_t)m->data[15] << 24;
    if (memcmp(m->data, "emod", 4) || 32 + desc + 28 > m->len)
        return;
    m->kind = m->data[32 + desc + 8];
    memcpy(m->title, m->data + 32 + desc + 12, 15);
    m->title[15] = 0;
    {                                       /* a name already found (the stick's, read first): it wins */
        unsigned j;
        for (j = 0; j < nfiles; j++)
            if (!strcmp(files[j].title, m->title))
                return;
    }
    {                                       /* the descriptor's words (32-bit; module.h's order) */
#define DESC_WORD(o)    (m->data[32 + desc + (o)] | m->data[33 + desc + (o)] << 8 | m->data[34 + desc + (o)] << 16 \
                         | (uint32_t)m->data[35 + desc + (o)] << 24)
        uint32_t size = m->data[8] | m->data[9] << 8 | m->data[10] << 16 | (uint32_t)m->data[11] << 24;
        uint32_t base = m->data[24] | m->data[25] << 8 | m->data[26] << 16 | (uint32_t)m->data[27] << 24, at;
        m->abi = DESC_WORD(4);
        m->flags = DESC_WORD(116);
        m->info = 0;
        if (m->abi >= MOD_ABI_MIN && m->abi <= MOD_ABI && desc + 136 <= size && (at = DESC_WORD(132)) >= base && at - base < size
                && memchr(m->data + 32 + (at - base), 0, size - (at - base)))
            m->info = (const char *)m->data + 32 + (at - base);
#undef DESC_WORD
    }
    used += (m->len + 7) & ~7u;
    nfiles++;
}

static void scan_dir(const char *dir)
{
    DIR d;
    FILINFO fi;
    FRESULT r = f_findfirst(&d, &fi, dir, "*.MOD");
    while (r == FR_OK && fi.fname[0]) {
        if (!(fi.fattrib & AM_DIR))
            add_file(dir, fi.fname), app_progress(), BOOT_STEP((rescue.watch ? 3000 : 1000) + nfiles);  /* (from a stick: 1 s a file, sdk/app.h; the step: the hang line, 3000s in the main loop) */
        r = f_findnext(&d, &fi);
    }
    f_closedir(&d);
}

/* The curated set (docs/CURATION.md): a module on the shelf still loads from a song that names it,
 * but the picker leaves it out (the owner, 2026-12-03; file_offered). In Shuttle, not in the
 * module: the set is this instrument's opinion, not the module's. */
static const char *const shelved[] = { "polysaw", "fm2", "macro", "tremolo",
    "wind", "rain", "surf", "fire",       /* (2026-11-11: weather has all four, each its own level) */
    "modal",                              /* (2026-11-20, the user: lost every blind pair to what are now
                                           * mallet and pluck, at 16 % a block for one note) */
    "terrain" };                          /* (2026-11-20, the user: like fold, and dearer: 62 % of the
                                           * unit with 4 notes, sends and a filter, fold 52, wavetable 37) */
static int title_cmp(const char *a, const char *b)   /* ignoring case (no strcasecmp on the unit) */
{
    for (; *a && (*a | 32) == (*b | 32); a++, b++)
        ;
    return (*a | 32) - (*b | 32);
}
static void shelve(void)
{
    static struct modfile tmp[MAX_FILES];   /* (static: 30 KB off the stack) */
    unsigned i, j, n = 0, pass;
    for (i = 0; i < nfiles; i++)
        for (files[i].shelf = 0, j = 0; j < sizeof shelved / sizeof *shelved; j++)
            if (!strcmp(files[i].title, shelved[j]))
                files[i].shelf = 1;
    for (pass = 0; pass < 2; pass++)        /* the set first, the shelf after */
        for (i = 0; i < nfiles; i++)
            if (files[i].shelf == pass)
                tmp[n++] = files[i];
    for (i = 1; i < n; i++) {               /* each in alphabetical order (the user, 2026-11-25: the
                                             * disk's order told nothing); a few dozen, so insertion */
        struct modfile x = tmp[i];
        for (j = i; j > 0 && tmp[j - 1].shelf == x.shelf && title_cmp(tmp[j - 1].title, x.title) > 0; j--)
            tmp[j] = tmp[j - 1];
        tmp[j] = x;
    }
    memcpy(files, tmp, nfiles * sizeof *files);
}

/* A USB stick (drive 0:, sdk/usbhost.h; loopdisk.h mounts it). A Shuttle started from one has its
 * folder there (home_find): its modules, font and songs. The internal disk is 8 MB and the stock
 * firmware takes 3 of them: a stick holds as much as anyone needs. */
static int loops_stick(void);
static int stick_in(void) { return !(disk_status(0) & STA_NODISK); }
static int stick_mods(void)                 /* Shuttle's folder on the stick, there, with modules */
{
    DIR d;
    FILINFO fi;
    int any = !home_internal() && loops_stick() && f_findfirst(&d, &fi, p_mods, "*.MOD") == FR_OK && fi.fname[0];
    if (any)
        f_closedir(&d);
    return any;
}

static uint32_t scan_ms;                    /* the last disk scan: read, unpacked */
static int no_modules;                      /* the scan found none: the status line says so */
static void scan(void)
{
    audio_silence();
    nfiles = 0;
    mod_code_reset();                       /* new files: their images again (load_all follows) */
    send_bottom = 0;                        /* (an image anew: no send instance kept for it) */
    f_unmount("1:");
    if (f_mount(&fs, "1:", 1) != FR_OK) {
        host_log("disk: no FAT");
        add_builtins();
        return;
    }
    {                                       /* read and unpacked (LZ4): the time said, for the lab */
        uint32_t t0 = TSCL;
        if (home_internal() || (stick_in() && loops_stick()))
            scan_dir(p_mods);               /* Shuttle's folder's only (a bundle is whole) */
        scan_ms = (TSCL - t0) / CYCLES_PER_MS;
    }
    no_modules = nfiles == 0;               /* the folder there, nothing in it: said until there are */
    add_builtins();
    shelve();
    if (no_modules)
        snprintf(status, sizeof status, "no modules: install via Apps page");   /* (Hako's: it brings them) */
    else
        snprintf(status, sizeof status, "%u modules in %s, %u ms", nfiles, home, (unsigned)scan_ms);
}

/* A file's module: loaded the first time, the same image after (0 and a reason if bad). */
static const struct mod_desc *file_desc(int i, const char **err)
{
    struct modfile *m = &files[i];
    *err = 0;
    if (!m->data)                           /* a built-in */
        return !strcmp(m->title, "loop") ? &loop_desc : !strcmp(m->title, "looper") ? &looper_desc : &aux_desc;
    if (!m->desc)
        m->desc = mod_load(m->data, m->len, err);
    return m->desc;
}

/* Every file's image now, so no song or TYPE ever waits for a copy. Not before font_unpack:
 * the images live where its scratch is. */
static void files_load(void)
{
    const char *err;
    unsigned i;
    for (i = 0; i < nfiles; i++)
        file_desc(i, &err);
}

/* Modules renamed: a song naming the old one loads the new (the same parameters, in order). */
static const char *const renamed[][2] = { { "fm4", "fm" } };

static int find_file(const char *title, unsigned kind)
{
    unsigned i, r;
    for (i = 0; i < nfiles; i++)
        if (files[i].kind == kind && !strcmp(files[i].title, title))
            return i;
    for (r = 0; r < sizeof renamed / sizeof *renamed; r++)
        if (!strcmp(title, renamed[r][0]))
            return find_file(renamed[r][1], kind);
    return -1;
}

/* A parameter to a slot's module: to every voice of the engine. */
/* what each source sends where (struct mod_src, above) */
static const uint8_t msrc_to[NMSRC] = { X_L1TO, X_WHL_TO, X_PRS_TO };
static const char *const msrc_name[NMSRC] = { "LFO", "wheel", "press" };
static float wheel, press_ch, bend;         /* from USB MIDI: 0-1, 0-1, -1..1 */
static uint8_t press_key[128];              /* poly aftertouch, a note's */

static void slot_set_raw(unsigned s, unsigned i, float v);
static void bend_send(void);
/* a parameter from the knob, a scene...: a source on it gives its value again next block */
/* An effect new on a send starts as a send should, not as an insert: its return (the "mix",
 * which is wet only there) at 100 %, since the tracks' sends set how much goes in (0 in a new
 * song); and what else a send wants, per module. Shuttle's opinion, as the shelf is: an insert
 * keeps the module's own defaults. */
static const struct { const char *module, *param; float v; } send_def[] = {
    { "delay", "beat", 8 },                 /* 1/8., at the song's tempo, not 375 ms (beat: 2026-12-01) */
    { "delay", "mode", 2 },                 /* stereo: the owner's choice for a send (2026-11-30) */
};
static void send_defaults(struct slot *sl)
{
    unsigned i, j;
    for (i = 0; i < sl->nvalues; i++) {
        const char *n = sl->desc->params[i].name;
        if (!strcmp(n, "mix"))
            sl->value[i] = 100;
        for (j = 0; j < sizeof send_def / sizeof *send_def; j++)
            if (!strcmp(sl->desc->name, send_def[j].module) && !strcmp(n, send_def[j].param))
                sl->value[i] = send_def[j].v;
    }
}

static void slot_set(unsigned s, unsigned i, float v)
{
    unsigned l;
    for (l = 0; l < NMSRC; l++)
        msrc[l].sent = NAN;
    slot_set_raw(s, i, v);
}

static void slot_set_raw(unsigned s, unsigned i, float v)
{
    struct slot *sl = &slots[s];
    unsigned k;
    WORK(WK_PARAM, 1);
    if (s == S_FX2 && (int)i == sl->mix_i)  /* a send is wet only: the knob is the return */
        v = 100;
    if (s == S_ENGINE)
        for (k = 0; k < ninst; k++)
            IN_SLOT(s, sl->desc->set_param(vmem[k], i, v));
    else
        IN_SLOT(s, sl->desc->set_param(sl->mem, i, v));
}

/* 1 if a block is all finite numbers: a NaN or an infinity anywhere makes the sum one
 * (x - x is 0 only for a finite x; not with -ffast-math, which Shuttle isn't built with).
 * Cheap enough for every stage of every block. */
static int block_ok(const float *l, const float *r)
{
    float s = 0;
    unsigned i;
    for (i = 0; i < BLOCK_FRAMES; i++)
        s += l[i] + r[i];
    return s - s == 0;
}

/* A module gave a NaN or infinity (its state is now poison: filters keep it forever):
 * its instances are made afresh in the same memory and given their values again. */
static void slot_revive(unsigned s)
{
    struct slot *sl = &slots[s];
    unsigned k, i, n = s == S_ENGINE ? ninst : 1;
    for (k = 0; k < n; k++) {
        void *m = s == S_ENGINE ? vmem[k] : sl->mem;
        memset(m, 0, sl->desc->state_size);
        int ok;
        IN_SLOT(s, ok = sl->desc->create(m, seed_host(s, k)));
        if (!ok) {   /* it won't start again: the slot empties */
            sl->mem = 0;
            if (s == S_ENGINE)
                ninst = 0;
            snprintf(status, sizeof status, "%s: NaN, stopped", sl->desc->name);
            return;
        }
    }
    if (s == S_ENGINE)
        voices_reset(&vs, ninst), memset(sounding, 0, sizeof sounding);
    for (i = 0; i < sl->nvalues; i++)
        slot_set(s, i, sl->value[i]);
    snprintf(status, sizeof status, "%s: NaN, restarted", sl->desc->name);
}

/* Load every slot's module afresh, then their kept parameter values. */
/* Slot s's module (slots[s].file) into the pool's free end; 0 if the pool is full. */
/* A font packed on the disk (tools/packfont.py) into the memory modules/gm reads: at start-up,
 * on the splash, as 4 s of silence would stop a performance. RAM keeps it (and one sent over
 * SysEx) until power-off, so coming back from the launcher doesn't wait. gm has no font of its
 * own (since 2026-11-19): without this file it is silent and says so. On the computer the same
 * code reads the host's disk into memory of the host's own (msdk/gmram.h). */
#include "gmram.h"
#define FONT_MAGIC      0x31464D47u         /* "GMF1": as modules/gm */
#define FONT_FILE_MAX   (3500u << 10)
#ifdef _TMS320C6X
#define FONT_SCRATCH    ((uint8_t *)(MOD_POOL_HIGH - FONT_FILE_MAX))   /* the top of the module pool */
#define FONT_RAM        ((uint8_t *)RELOAD_RAM_BASE)
#else
static uint8_t *font_host(unsigned scratch)         /* the unit's two regions, here allocated */
{
    static uint8_t *ram, *file;
    if (!ram && (ram = calloc(1, RELOAD_RAM_SIZE)))
        gm_ram_host = (const uint32_t *)ram;
    if (!file)
        file = malloc(FONT_FILE_MAX);
    return scratch ? file : ram;
}
#define FONT_SCRATCH    font_host(1)
#define FONT_RAM        font_host(0)
#endif
#define FONT_READ_PART  66                  /* % of the wait that is the read: 2.7 s of 4.1 */
static unsigned font_frames, font_total;
static void font_poll(void)
{
#ifdef _TMS320C6X
    power_poll();
#endif
    splash_font(FONT_READ_PART + (100 - FONT_READ_PART) * font_frames++ / font_total);
}

static void font_unpack(void)
{
    static int32_t work[4096 + 8] NOINIT;
    volatile uint32_t *head = (volatile uint32_t *)FONT_RAM;
    uint8_t *file = FONT_SCRATCH, *font = FONT_RAM + 512;
    uint32_t h[5], t0, t1, done = 0, rest;
    FIL f;
    UINT n;
    int got;
    if (!head || !file)
        return;
    if (head[0] == FONT_MAGIC)
        return;
    if ((!home_internal() && !(stick_in() && loops_stick())) || f_open(&f, p_font, FA_READ) != FR_OK)
        return;                             /* (Shuttle's folder's font only) */
    t0 = TSCL;
    while (done < FONT_FILE_MAX && f_read(&f, file + done, 32768, &n) == FR_OK && n) {
        done += n;
        app_progress();                     /* (from a stick: 30 s for the font, sdk/app.h) */
        BOOT_STEP(2000 + done / 32768);
        splash_font((unsigned)((uint64_t)done * FONT_READ_PART / f_size(&f)));
    }
    f_close(&f);
    t1 = TSCL;
    memcpy(h, file, sizeof h);
    rest = h[1] - h[3];                     /* the font without its samples */
    if (memcmp(file, "GMFN", 4) || h[1] + 512 > RELOAD_RAM_SIZE || 20 + rest + h[4] != done) {
        snprintf(status, sizeof status, "GM.FNT: not a font");
        return;
    }
    memcpy(font, file + 20, h[2]);
    memcpy(font + h[2] + h[3], file + 20 + h[2], rest - h[2]);
    font_frames = 0, font_total = h[3] / (2 * 4096) + 1;
    got = flac_decode(file + 20 + rest, h[4], (int16_t *)(font + h[2]), h[3] / 2, work, 4096, font_poll);
    if (got * 2 != (int)h[3]) {
        snprintf(status, sizeof status, "GM.FNT: damaged");
        return;
    }
    head[1] = h[1];
    head[2] = (t1 - t0) / CYCLES_PER_MS;    /* lab peek: the read and the decode, ms */
    head[3] = (TSCL - t1) / CYCLES_PER_MS;
    head[0] = FONT_MAGIC;
}

/* gm's tables, parsed now with one instance, thrown away: every load after this is short. */
static void font_tables(void)
{
    const char *err;
    int i = find_file("gm", MOD_ENGINE);
    const struct mod_desc *d;
#ifdef _TMS320C6X
    *(volatile uint32_t *)GM_TABLES = 0;    /* this build's layout, not the last one's */
#endif
    if (!FONT_RAM || *(volatile uint32_t *)FONT_RAM != FONT_MAGIC || i < 0)
        return;
    if ((d = file_desc(i, &err)))
        mod_instance(d, seed_host(S_ENGINE, 0));
    mod_pool_reset(), send_bottom = 0;
}

static int32_t ui_room(void);

/* Every module made once at start-up and thrown away, each one's start timed: so a load while
 * playing knows beforehand whether it fits in the time before the next block (load_fits), and
 * the modules that build something shared the first time have it, and all the rest of it a
 * module's prepare() makes (wavetable's every bank, about 2 s, the bar moving). */
static volatile uint32_t prep_cycles;      /* the modules' prepare() at start, in all (read by peek) */
static void warm_starts(void)
{
    unsigned i;
    for (i = 0; i < nfiles; i++) {
        const char *err;
        const struct mod_desc *d;
        uint32_t t = TSCL;
        unsigned k;
        int was, pc;
        void *m0;
        if (!files[i].data || !(d = file_desc((int)i, &err)))
            continue;
        k = d->kind == MOD_ENGINE ? S_ENGINE : d->kind == MOD_MIDI ? S_MIDI : S_FX1;
        was = slots[k].file;                /* host_shared finds the block by the slot's file */
        slots[k].file = (int)i;
        if ((m0 = mod_instance(d, seed_host(k, 0)))) {  /* the first makes the shared part, */
            if (d->abi >= 0x205u && d->prepare) {       /* and the rest of it, on the splash */
                uint32_t tp = TSCL;
                while ((pc = d->prepare(m0)) < 100)
                    splash_prep(d->name, i, (unsigned)pc);
                prep_cycles += TSCL - tp;
            }
            mod_pool_reset(), send_bottom = 0;
            void *m;
            t = TSCL;                       /* the second is what a load costs from now on */
            if ((m = mod_room(d)) != 0) {   /* (and create's own part: the builder's, build.h) */
                uint32_t tz;
                mod_zero(m, d->state_size);
                tz = TSCL;
                if (mod_create_in(d, m, seed_host(k, 0)))
                    files[i].start = TSCL - t, files[i].create = TSCL - tz;
            }
        }
        mod_pool_reset(), send_bottom = 0;
        slots[k].file = was;
    }
}

/* Slot s's new module can be made in the time left before the next block: no gap in the sound
 * (2026-11-06, the user: a pause at each load defeats building a set live). Its start as last
 * measured, a quarter more and a little over; a mono engine's voices each one more. */
static int load_fits(unsigned s)
{
    const struct slot *sl = &slots[s];
    uint32_t need;
    if (sl->file < 0)
        return 1;                           /* emptied: nothing to make */
    need = files[sl->file].start;
    if (!need)
        return 0;                           /* never made: not known */
    if (s == S_ENGINE && files[sl->file].flags & MOD_F_MONO)
        need *= (uint32_t)(mix[X_VOICES] + 0.5f) > 1 ? (uint32_t)(mix[X_VOICES] + 0.5f) : 1u;
    return (int32_t)(need + need / 4 + BLOCK_CYCLES / 16) < ui_room();
}

static int hexval(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* The song's block for slot s given to its module (each instance of a mono engine), once. */
static void slot_load_blk(unsigned s)
{
    struct slot *sl = &slots[s];
    unsigned k;
    if (!sl->nblk || !sl->mem)
        return;
    if (sl->desc->load && sl->desc->save) {
        if (s == S_ENGINE)
            for (k = 0; k < ninst; k++)
                IN_SLOT(s, sl->desc->load(vmem[k], sl->blk, sl->nblk));
        else
            IN_SLOT(s, sl->desc->load(sl->mem, sl->blk, sl->nblk));
    }
    sl->nblk = 0;
}

/* A parameter's name, hashed (FNV-1a): how the song's "n" line is matched to the module. A
 * name ends at its 0, its 12th byte, or (in the file) at the '|' between names. */
static uint32_t pname_hash(const char *n, unsigned max)
{
    uint32_t h = 2166136261u;
    WORK(WK_HASH, 1);
    while (max-- && *n && *n != '|')
        h = (h ^ (uint8_t)*n++) * 16777619u;
    return h;
}

/* The slot's values (and its states') put back by name, when the song saved them under names
 * in another order or another set than the module has now: those it lost are dropped, those it
 * gained take their defaults. Nothing moves when the names match (the usual case). */
/* A parameter renamed with a new list of values: a song from before has the old name, and its
 * values (from lo) are turned into the new list's (delay's sync of ten became beat of fourteen;
 * seq's and melody's rate, -4..5, became step len, steprate.h's sixteen: 2026-12-01). */
static const struct { const char *mod, *from; int8_t lo; uint8_t n, to[12]; } remapped[] = {
    { "delay", "sync", 0, 10, { 0, 1, 2, 3, 4, 6, 8, 9, 11, 12 } },
    { "seq", "rate", -4, 10, { 0, 1, 2, 4, 7, 10, 12, 13, 14, 15 } },
    { "melody", "rate", -4, 10, { 0, 1, 2, 4, 7, 10, 12, 13, 14, 15 } },
};
static float remap_value(const uint8_t *to, int lo, unsigned n, float v)
{
    float x = v - (float)lo;
    unsigned k = x < 0 ? 0 : (unsigned)(x + 0.5f);
    return to[k < n ? k : n - 1];
}
/* Values saved under names (fname, nf of them: a song's) in module d now: map[i] the place of saved
 * value i, -1 gone. 1: every one where it was. */
static int names_map(const struct mod_desc *d, const uint32_t *fname, unsigned nf, int *map)
{
    unsigned n = d->nparams < MAX_VALUES ? d->nparams : MAX_VALUES, i, j, same = nf <= n;
    for (i = 0; i < nf; i++) {
        map[i] = -1;
        if (i < n && pname_hash(d->params[i].name, sizeof d->params[i].name) == fname[i]) {
            map[i] = (int)i;                /* its own place (the usual case): searched from the */
            continue;                       /* top, seq's 200 names cost 10 ms a load (2026-11-26) */
        }
        for (j = 0; j < n; j++)
            if (pname_hash(d->params[j].name, sizeof d->params[j].name) == fname[i]) {
                map[i] = (int)j;
                break;
            }
        same &= map[i] == (int)i;
    }
    for (i = 0; i < nf && i < n; i++) {     /* a renamed parameter (reverb's input -> drive): */
        unsigned k;                         /* a lost name keeps its place when the name there now */
        if (map[i] >= 0)                    /* is new to the song */
            continue;
        for (k = 0; k < nf; k++)
            if (map[k] == (int)i)
                break;
        if (k == nf)
            map[i] = (int)i;
    }
    return same;
}
/* Values v (nv of them, saved under fname) in module d's terms: a renamed list's old values in the
 * new (remapped[]), then each in its place by map, d's defaults elsewhere; nv becomes d's count. */
static void names_place(const struct mod_desc *d, const uint32_t *fname, unsigned nf, const int *map,
                        float *v, unsigned *nv)
{
    unsigned n = d->nparams < MAX_VALUES ? d->nparams : MAX_VALUES, i, r, j;
    float tmp[MAX_VALUES];
    for (i = 0; i < nf && i < n && i < *nv; i++)
        for (r = 0; r < sizeof remapped / sizeof *remapped; r++)
            if (map[i] >= 0 && !strcmp(d->name, remapped[r].mod)
                && pname_hash(remapped[r].from, sizeof d->params[0].name) == fname[i])
                v[i] = remap_value(remapped[r].to, remapped[r].lo, remapped[r].n, v[i]);
    for (j = 0; j < n; j++)
        tmp[j] = d->params[j].def;
    for (i = 0; i < *nv && i < nf; i++)
        if (map[i] >= 0)
            tmp[map[i]] = v[i];
    memcpy(v, tmp, sizeof(float) * n), *nv = n;
}
static int state_differs(const struct scene_set *c, unsigned s);
/* The live module's values, and the states' that play it, by the names the song saved ("n"); a
 * state with a module of its own has its own names ("o", read with its values: songload.h). */
static void slot_by_name(unsigned s)
{
    struct slot *sl = &slots[s];
    int map[MAX_VALUES];
    unsigned j, nv;
    if (names_map(sl->desc, sl->fname, sl->nfname, map))
        return;
    names_place(sl->desc, sl->fname, sl->nfname, map, sl->value, &sl->nvalues);
    for (j = 0; j < NSCENES; j++) {
        if (!scenes[j].nv[s] || state_differs(&scenes[j], s))
            continue;
        nv = scenes[j].nv[s];
        names_place(sl->desc, sl->fname, sl->nfname, map, scenes[j].v[s], &nv);
        scenes[j].nv[s] = (uint8_t)nv;
    }
}

static void *load_keep;                     /* load_slot: this instance, kept (a send), not a new one */
static void *load_mem[VOICES_MAX];          /* load_slot: rooms made and zeroed already (the builder's,
                                             * build.h), for the instance and a mono engine's voices */
static unsigned load_nmem;
static int load_tails;                      /* load_all: the sends' tails play through it: no silence */
static int load_slot(unsigned s)
{
    struct slot *sl = &slots[s];
    const char *err;
    unsigned i;
    if (!deck_behind())                     /* (behind, a piece in the room: the music's pass still) */
        busy_void = 2, pass_stall = 1;      /* this window and the next: a load is not the music */
    sl->desc = 0;
    sl->mem = 0;
    sl->quiet = 0;
    if (s == S_ENGINE)
        ninst = 0;
    if (sl->file < 0)
        return 1;
    if (sl->missing[0])                     /* a module in place of a missing one: not its values */
        sl->missing[0] = 0, sl->nvalues = 0, sl->nblk = 0, sl->nfname = 0;
    {
    uint32_t t_load = TSCL, t_mid;
    mod_sync_cyc = 0, mod_full = 0;
    sl->desc = file_desc(sl->file, &err);
    t_mid = TSCL;
    if (sl->desc && sl->desc->kind != slot_kind[s])
        err = "wrong kind", sl->desc = 0;
    if (sl->desc && !(sl->mem = load_keep ? load_keep : (WORK(WK_CREATE, 1), load_nmem ? mod_create_in(sl->desc, load_mem[0], seed_host(s, 0))
                                                          : mod_instance(sl->desc, seed_host(s, 0)))))  /* images are kept: */
        err = mod_full ? "out of module memory" : "create failed";  /* the state is what may not fit */
    {
        uint32_t t_end = TSCL;
        if (sl->mem && t_end - t_load > files[sl->file].start)
            files[sl->file].start = t_end - t_load;
        if (sl->mem && load_nmem && t_end - t_load > files[sl->file].create)
            files[sl->file].create = t_end - t_load;    /* (zeroed before: create's own) */
        if (t_end - t_load > load_worst)
            load_worst = t_end - t_load, load_worst_name = files[sl->file].title;
        {                                   /* the split shown: the last load's */
            load_last_name = files[sl->file].title, load_last = t_end - t_load;
            load_split[0] = t_mid - t_load - mod_sync_cyc;
            load_split[1] = mod_sync_cyc;
            load_split[2] = t_end - t_mid;
            load_split[3] = 0;
        }
    }
    }
    if (!sl->mem) {
        snprintf(status, sizeof status, "%s: %s", files[sl->file].title, err);
        sl->desc = 0;
        return !mod_pool_free() || strcmp(err, "out of module memory") ? 1 : 0;
    }
    if (sl->nfname && sl->nvalues)          /* a song's values, saved by name: matched to it */
        slot_by_name(s);
    sl->nfname = 0;
    if (sl->nvalues != sl->desc->nparams) { /* a new module: its defaults; a patch from */
        unsigned keep = sl->nvalues < sl->desc->nparams ? sl->nvalues : 0;  /* before it gained */
        sl->nvalues = sl->desc->nparams < MAX_VALUES ? sl->desc->nparams : MAX_VALUES;      /* parameters (at the */
        for (i = keep; i < sl->nvalues; i++)                                /* end): those, then */
            sl->value[i] = sl->desc->params[i].def;                         /* the new ones' */
        if (!keep)
            sl->param_page = 0;
        if (s == S_FX2 && !keep)
            send_defaults(sl);
    }
    if (s == S_ENGINE) {                    /* the voices of a mono engine */
        trk->drone_muted = 0;
        vmem[0] = sl->mem;
        ninst = 1;
        if (sl->desc->flags & MOD_F_MONO)
        {
            uint32_t tv = TSCL;
            while (ninst < (unsigned)(mix[X_VOICES] + 0.5f) && (WORK(WK_CREATE, 1), vmem[ninst] = ninst < load_nmem
                       ? mod_create_in(sl->desc, load_mem[ninst], seed_host(S_ENGINE, ninst)) : mod_instance(sl->desc, seed_host(S_ENGINE, ninst))))
                ninst++;
            load_split[3] = TSCL - tv;
        }
        voices_reset(&vs, ninst);
    }
    sl->mix_i = -1;
    for (i = 0; s == S_FX2 && i < sl->nvalues; i++)
        if (!strcmp(sl->desc->params[i].name, "mix"))
            sl->mix_i = (int)i;
    for (i = 0; i < sl->nvalues; i++) {
        const struct mod_param *q = &sl->desc->params[i];
        float v = sl->value[i];
        if (!(v >= q->min && v <= q->max))  /* a patch file's: out of range, or NaN (then the default) */
            sl->value[i] = v > q->max ? q->max : v < q->min ? q->min : q->def;
        slot_set(s, i, sl->value[i]);
    }
    slot_load_blk(s);                       /* the song's block of its own, after the parameters */
    if (s == S_ENGINE)                      /* the bend held now, to the new engine */
        bend_send();
    /* A MIDI module on its own clock until it hears the host's: loaded with the transport
     * stopped it would step on by itself (seq did, and a mode turned past wipe emptied the
     * steps it passed, 2026-11-04). Stopped, it is told so; running, the next tick is its. */
    if ((s == S_MIDI || is_mfx(s)) && sl->desc->clock && !ui.running)
        IN_SLOT(s, sl->desc->clock(sl->mem, MOD_CLK_STOP, 0));
    return 1;
}

/* Every slot afresh (a patch, the voices count): the pool from empty, but for the send effects
 * (the review 2.4: a song change cut their tails, the worst moment for a hole in ambient). The
 * two sends are made first, at the bottom of the pool; when the next load names the same module
 * on a send, that instance is kept as it is, its tail ringing, and only given the new values.
 * Bottom up: send B is kept only with send A (or with A empty before and after). */
static void *send_mem[2];
static const struct mod_desc *send_desc[2];
static uint32_t send_pmark[2];               /* the pool's mark after each */
static unsigned send_kept;                  /* which sends the last load_all kept (bits) */

/* Every slot's module of the deck the names mean (deck.h), its pool from the bottom (the sends
 * kept), in LOAD_PIECES pieces, one slot each: the builder (build.h) makes a song behind a piece at a
 * time. Behind, nothing of the song heard is touched: no silence, no notes off, its LFOs' seed as
 * it is. *keep: which sends are kept, piece 0's finding, for the pieces after. */
#define LOAD_PIECES     (NTRACKS * NSLOTS)
static void load_prep(unsigned *keep)      /* which sends stay, the pool from there */
{
    unsigned i;
    for (i = 0; i < NTRACKS; i++) {         /* the pool from empty: no memory parked in it (a */
        unsigned s, k;                      /* song's blocks stay: its y lines) */
        for (s = 0; s < NSLOTS; s++)
            for (k = 0; k < NPARK; k++)
                tracks[i].park_[s][k].nmem = 0;
    }
    {
        int top = -1;
        *keep = 0;
        for (i = 0; i < 2 && send_bottom; i++) {
            struct slot *q = &tracks[i].slots_[S_FX2];
            const char *err;
            const struct mod_desc *d = q->file >= 0 ? file_desc(q->file, &err) : 0;
            if (!d && !send_desc[i] && !q->mem)
                continue;                   /* empty before and now: nothing of it in the pool */
            if (!d || d != send_desc[i] || !q->mem || q->mem != send_mem[i])
                break;
            *keep |= 1u << i, top = (int)i;
        }
        if (top >= 0)                       /* one pool: every track's modules again, the sends kept */
            mod_pool_reset_to(send_pmark[top]);
        else
            mod_pool_reset();
    }
}
/* Piece k's slot: the sends first (at the pool's bottom), then each track's slots but the sends' */
static void load_where(unsigned k, unsigned *t, unsigned *s)
{
    unsigned i, a, b;
    *t = k < 2 ? k : 0, *s = S_FX2;
    for (i = 2, a = 0; k >= 2 && a < NTRACKS; a++)
        for (b = 0; b < NSLOTS; b++)
            if ((a >= 2 || b != S_FX2) && i++ == k)
                *t = a, *s = b;
}
static void load_piece_slot(unsigned k, unsigned *keep)
{
    unsigned t, s;
    if (k < 2) {
        track_use(k);
        load_keep = *keep >> k & 1 ? slots[S_FX2].mem : 0;
        load_slot(S_FX2);
        load_keep = 0;
        send_mem[k] = slots[S_FX2].mem, send_desc[k] = slots[S_FX2].mem ? slots[S_FX2].desc : 0;
        send_pmark[k] = mod_pool_mark();
        if (k == 1)
            send_bottom = 1, send_kept = *keep;
    } else {
        load_where(k, &t, &s);
        track_use(t);
        load_slot(s);
    }
    if (k == LOAD_PIECES - 1)
        track_use(focus_track);
}
static void load_piece(unsigned k, unsigned *keep)
{
    if (k == 0)
        load_prep(keep);
    load_piece_slot(k, keep);
}
static void load_all_deck(void)
{
    unsigned k, keep;
    for (k = 0; k < LOAD_PIECES; k++)
        load_piece(k, &keep);
}

static void load_all(void)
{
    if (!load_tails)
        audio_silence();
    if (mix[X_SEED] < 0 && seed_blocks >= SEED_BLOCKS)
        seed_pick();                        /* a new set; at boot, the main loop does */
    lfo_rng = seed_mix((uint32_t)(int32_t)mix[X_SEED] + 2u) | 1;
    out_all_off();                          /* a patch: what it sends may differ */
    load_all_deck();
    while (park_make_next())                /* the states' other modules: their rooms, parked */
        ;
}

#endif
