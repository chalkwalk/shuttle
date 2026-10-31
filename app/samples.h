/* Shuttle (main.c), the sample service (docs/design/2026-11-22-sampler-design.md,
 * ABI 2.2): each track's engine, when it is a sample module (MOD_F_SAMPLES), has MOD_SOURCES
 * sources, each a WAV on the stick (SAMPLES/, or an instrument's copy) loaded into the pool, or a
 * pool sample Shuttle already has (a bounce, a take). The module reads them through
 * mod_host.sample; Shuttle owns the audio. Part of main.c, cut along its seams: included once,
 * where it stands, so it sees main.c's statics. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_SAMPLES_H
#define SHUTTLE_SAMPLES_H

#include "wav.h"
#include "slices.h"                         /* the sampler's table as text: an instrument's SLICES.TXT */

/* (struct smp_src and the sources themselves, smp[][] and smp_tab[][][]: main.c, a deck's) */
/* Row SMP_STAGE: an instrument's sources loading, not yet any track's (smp_load_instr): the old
 * ones play on till the new are whole. */
#define SMP_STAGE       NTRACKS
/* BACK's copy of a track's sources from before an instrument came (or, after BACK, the
 * instrument's): their pool samples kept while BACK holds them (smp_bk_free) */
static struct smp_src smp_bk[MOD_SOURCES];
static int smp_bk_t = -1;
/* Each source's chunks as pointers (smp_tab, a deck's), what struct mod_sample hands a module (the
 * pool keeps numbers): 160 KB a deck, made when a source arrives. */
static unsigned smp_step_bytes;             /* the last pass's bytes read (the tests: a pass stays small) */
static unsigned smp_disk_ops;               /* opens, stats, folders, free counts asked (the tests: few a pass) */
#define SMP_DISK(x)     (smp_disk_ops++, (x))

#define SMP_PIECE       1024                /* bytes read at a time */
#define SMP_PASS_BYTES  4096                /* at most a pass (a block): about 0.3 ms from a stick */

/* The track whose engine slot this host_ctx is, -1 none */
static int smp_track(const void *ctx)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++)
        if (ctx == &tracks[t].slots_[S_ENGINE])
            return (int)t;
    return -1;
}

/* Tell track t's engine that source i changed (2.2's source(); older modules have none) */
static void smp_notify(unsigned t, unsigned i)
{
    struct slot *e;
    if (t >= NTRACKS)
        return;
    e = &tracks[t].slots_[S_ENGINE];
    if (e->mem && e->desc && e->desc->abi >= 0x202u && (e->desc->flags & MOD_F_SAMPLES) && e->desc->source)
        IN_TRACK(t, S_ENGINE, e->desc->source(e->mem, i));
}

static void smp_fill_tab(unsigned t, unsigned i)
{
    const struct pool_sample *d = &pool.s[smp[t][i].id];
    unsigned k;
    for (k = 0; k < d->nchunks; k++)
        smp_tab[t][i][k] = (const int16_t *)(pool.base + (uint32_t)d->chunk[k] * POOL_CHUNK);
}

static int smp_named(uint32_t num)
{
    unsigned t, i, d;
    for (d = 0; d < 2; d++)                 /* (either deck's: the song behind keeps its own) */
        for (t = 0; t <= SMP_STAGE; t++)
            for (i = 0; i < MOD_SOURCES; i++)
                if (decks[d].smp_[t][i].kind && decks[d].smp_[t][i].id >= 0 && decks[d].smp_[t][i].num == num)
                    return 1;
    for (i = 0; smp_bk_t >= 0 && i < MOD_SOURCES; i++)
        if (smp_bk[i].kind && smp_bk[i].id >= 0 && smp_bk[i].num == num)
            return 1;
    return 0;
}

/* A sampler's source names pool sample num as a bounce or take (not a file's copy): saved to the
 * stick's LOOPS/ with the song, as a loop track's takes are (spec section 6) */
static int smp_pool_named(uint32_t num)
{
    unsigned t, i;
    for (t = 0; t < NTRACKS; t++)
        for (i = 0; i < MOD_SOURCES; i++)
            if (smp[t][i].kind == SMP_POOL && smp[t][i].num == num)
                return 1;
    return 0;
}
static int smp_pool_unsaved(unsigned t, unsigned i)
{
    const struct smp_src *e = &smp[t][i];
    return e->kind == SMP_POOL && e->id >= 0 && pool.s[e->id].num == e->num && take_unsaved(e->id);
}

/* mod_host.sample: source src of the engine this ctx is */
static int host_sample(void *ctx, unsigned src, struct mod_sample *o)
{
    int t = smp_track(ctx);
    const struct smp_src *e;
    const struct pool_sample *d;
    if (t < 0 || src >= MOD_SOURCES)
        return 0;
    e = &smp[t][src];
    if (!e->kind || e->id < 0 || e->loading || !pool.s[e->id].name[0] || pool.s[e->id].num != e->num)
        return 0;
    d = &pool.s[e->id];
    o->frames = d->frames, o->ch = d->ch, o->per = pool_per(d->ch), o->first = d->first, o->scale = d->scale;
    o->chunk = smp_tab[t][src];
    return 1;
}
/* mod_host.show: what the edit page draws (Task 9 draws it) */
static struct { int t; unsigned src; uint32_t at, start, end, when; } smp_shown = { -1, 0, 0, 0, 0, 0 };
static void host_show(void *ctx, unsigned src, uint32_t at, uint32_t start, uint32_t end)
{
    smp_shown.t = smp_track(ctx), smp_shown.src = src, smp_shown.at = at, smp_shown.start = start, smp_shown.end = end;
    smp_shown.when = ui.now;
    src_shown((unsigned)smp_shown.t, src, start, end);
}
/* What track t's sample module last asked to be shown (view.h, view_wave): 1 if it is readable */
static int smp_wave(unsigned t, struct mod_sample *m, unsigned *src, uint32_t *at, uint32_t *start, uint32_t *end,
                    uint32_t *when)
{
    if (smp_shown.t != (int)t || !host_sample(&tracks[t].slots_[S_ENGINE], smp_shown.src, m))
        return 0;
    *src = smp_shown.src, *at = smp_shown.at, *start = smp_shown.start, *end = smp_shown.end, *when = smp_shown.when;
    return 1;
}

/* The file being read into the pool: one at a time, a few pieces a pass (smp_step) */
static struct {
    int t, i, id;
    unsigned d;                             /* the deck whose source it is (deck.h): behind, the builder's */
    FIL f;
    struct wav_info w;
    struct wav_conv c;
    uint32_t left;
} smp_job = { -1, -1, -1 };
static uint8_t smp_in[SMP_PIECE];
static int16_t smp_out[2 * (SMP_PIECE / 2 * 160 / 147 + 4)];

static void smp_job_stop(int keep)
{
    if (smp_job.t < 0)
        return;
    f_close(&smp_job.f);
    if (!keep && smp_job.id >= 0)
        pool_free(smp_job.id);
    smp_job.t = smp_job.i = smp_job.id = -1;
}

/* Source i of track t to nothing; a file's pool sample freed (the pool's own are not ours) */
static void smp_clear(unsigned t, unsigned i)
{
    struct smp_src *e = &smp[t][i];
    if (smp_job.t == (int)t && smp_job.i == (int)i && smp_job.d == deck_on)
        smp_job_stop(0);
    if (e->own && e->id >= 0 && !e->loading) {
        int id = e->id;
        e->kind = SMP_NONE;                 /* (not named by itself any more) */
        if (pool.s[id].name[0] && pool.s[id].num == e->num && !smp_named(e->num))
            pool_free(id);
    }
    memset(e, 0, sizeof *e), e->id = -1;
    smp_notify(t, i);
}

/* Source i of track t from a WAV (path from p_sroot): 1 queued (loads in pieces), 0 refused */
static int smp_set_file(unsigned t, unsigned i, const char *path)
{
    struct smp_src *e;
    if (t >= NTRACKS || i >= MOD_SOURCES || !path || !*path || strlen(path) >= sizeof e->path)
        return 0;
    smp_clear(t, i);
    e = &smp[t][i];
    e->kind = SMP_FILE, e->loading = 1, e->id = -1;
    snprintf(e->path, sizeof e->path, "%s", path);
    smp_notify(t, i);
    return 1;
}

/* Source i of track t to a pool sample by its number: 1, or 0 if the pool hasn't it */
static int smp_set_pool(unsigned t, unsigned i, uint32_t num)
{
    struct smp_src *e;
    if (t >= NTRACKS || i >= MOD_SOURCES)
        return 0;
    smp_clear(t, i);
    e = &smp[t][i];
    e->kind = SMP_POOL, e->num = num, e->id = (int16_t)pool_by_num(num);
    if (e->id < 0 && loops_stick() && !deck_behind())   /* not in RAM: saved with a song (LOOPS/), read
                                             * back (behind, at the cut: smp_pool_retry; a loop is too long a read) */
        e->id = (int16_t)loop_read(num, 0);
    e->missing = e->id < 0;
    if (e->id >= 0)
        smp_fill_tab(t, i);
    smp_notify(t, i);
    return e->id >= 0;
}

/* Source i of track t as a song line, "Q t i F path" (from p_sroot) or "Q t i P num": its length,
 * 0 for none. A file gone or a pool sample not found keeps its line (saved back as it was). */
static int smp_text(unsigned t, unsigned i, char *b, size_t z)
{
    const struct smp_src *e = &smp[t][i];
    if (e->kind == SMP_FILE)
        return snprintf(b, z, "Q %u %u F %s", t, i, e->path);
    if (e->kind == SMP_POOL)
        return snprintf(b, z, "Q %u %u P %u", t, i, (unsigned)e->num);
    return 0;
}
/* A song's "Q" line: the source set (a file queued, a pool sample found or missing); a one-track
 * load takes its track's only */
static void smp_song(const char *p)
{
    unsigned t, i, num;
    char k;
    int at = 0;
    if (sscanf(p, "Q %u %u %c %n", &t, &i, &k, &at) < 3 || !at || t >= NTRACKS || i >= MOD_SOURCES)
        return;
    if (cfg_track >= 0 && t != (unsigned)cfg_track)
        return;
    if (k == 'F')
        smp_set_file(t, i, p + at);
    else if (k == 'P' && sscanf(p + at, "%u", &num) == 1)
        smp_set_pool(t, i, num);
}

/* The last part of a path: its name, for the status line */
static const char *smp_base(const char *p)
{
    const char *b = strrchr(p, '/');
    return b ? b + 1 : p;
}

static void smp_missing(unsigned t, unsigned i, const char *why)
{
    smp[t][i].loading = 0, smp[t][i].missing = 1, smp[t][i].id = -1;
    if (t < NTRACKS)
        snprintf(status, sizeof status, "T%u: %.10s %s", t + 1, smp_base(smp[t][i].path), why);
    else
        snprintf(status, sizeof status, "instrument: %.6s %s", smp_base(smp[t][i].path), why);
    smp_notify(t, i);
}

/* Open the next file waiting: its header read and checked, its room in the pool found first, so
 * a file too big is refused whole and nothing is half allocated. */
static void smp_job_start(void)
{
    unsigned t, i, n;
    char full[112];
    UINT k = 0;
    uint32_t need;
    int r;
    for (t = 0; t <= SMP_STAGE; t++)
        for (i = 0; i < MOD_SOURCES; i++)
            if (smp[t][i].kind == SMP_FILE && smp[t][i].loading)
                goto found;
    return;
found:
    snprintf(full, sizeof full, "%s/%s", p_sroot, smp[t][i].path);
    if (full[0] == '0' && !loops_stick()) {
        smp_missing(t, i, "missing: no stick");
        return;
    }
    if (SMP_DISK(f_open(&smp_job.f, full, FA_READ)) != FR_OK) {
        smp_missing(t, i, "missing");
        return;
    }
    r = f_read(&smp_job.f, smp_in, sizeof smp_in, &k) == FR_OK ? wav_parse_at(smp_in, k, 0, &smp_job.w) : 0;
    for (n = 0; r < 0 && n < 4; n++)        /* a DAW's chunks before data: on to where they end */
        r = f_lseek(&smp_job.f, smp_job.w.next) == FR_OK && f_read(&smp_job.f, smp_in, sizeof smp_in, &k) == FR_OK
            ? wav_parse_at(smp_in, k, smp_job.w.next, &smp_job.w) : 0;
    if (r != 1) {
        f_close(&smp_job.f);
        smp_missing(t, i, "is not a WAV it reads (16/24 bit, 44.1/48k)");
        return;
    }
    need = (wav_frames48(&smp_job.w) + pool_per(smp_job.w.ch) - 1) / pool_per(smp_job.w.ch);
    if (need + lp_take_room() > pool.nfree || need > POOL_MAXCH || (smp_job.id = pool_new("smp", smp_job.w.ch, 1.0f)) < 0) {
        f_close(&smp_job.f);
        smp_job.id = -1;
        smp_missing(t, i, "no room in RAM");
        return;
    }
    smp_job.t = (int)t, smp_job.i = (int)i, smp_job.d = deck_on, smp_job.left = smp_job.w.data_bytes;  /* (first: stop closes it) */
    if (f_lseek(&smp_job.f, smp_job.w.data_at) != FR_OK) {
        smp_job_stop(0);                    /* the file closed, its pool sample freed */
        smp_missing(t, i, "unreadable");
        return;
    }
    wav_conv_init(&smp_job.c, &smp_job.w);
}


/* --- Instruments (spec section 6): a folder on the stick, INSTR/Innn/, holding a copy of each
 * source as a 48 kHz 16-bit WAV (S00.WAV ..) and the table as SLICES.TXT. Saved in pieces between
 * blocks; loaded all or nothing; BACK undoes a load. --- */
#define INSTR_DIR       "INSTR"
enum { SV_ROOM, SV_DIR, SV_NAME, SV_MAKE, SV_TEXT, SV_WAVS };
static struct {
    int t, i;                               /* the track being saved, -1 none; its source being written */
    FIL f;
    int open;
    uint32_t at;                            /* frames written of source i */
    char dir[24];                           /* "INSTR/I001" */
    unsigned phase, k, len;                 /* SV_*; the next name to look at; SLICES.TXT's length */
    int made;                               /* its folder made by it (so removed on a failure) */
    uint64_t need;                          /* bytes it needs on the stick */
    char txt[4096];                         /* SLICES.TXT */
} smp_sv = { -1, -1 };
static struct {
    int t;                                  /* the track an instrument loads onto, -1 none */
    char dir[48];
    uint8_t tab[MOD_STATE_MAX];
    unsigned n;
    unsigned head;                          /* the next S*.WAV header to read (MOD_SOURCES: all read) */
    unsigned need;                          /* the pool's chunks they need */
    uint32_t have;                          /* the sources it has, a bit each */
} smp_il = { -1 };
static int smp_saving(void) { return smp_sv.t >= 0; }
static int smp_loading_instr(void) { return smp_il.t >= 0; }

static struct slot *smp_engine(unsigned t)
{
    struct slot *e = &tracks[t].slots_[S_ENGINE];
    return e->mem && e->desc && e->desc->abi >= 0x202u && e->desc->flags & MOD_F_SAMPLES && e->desc->save
           && e->desc->load ? e : 0;
}
static int smp_readable(const struct smp_src *e)
{
    return e->kind && e->id >= 0 && !e->loading && !e->missing && pool.s[e->id].name[0] && pool.s[e->id].num == e->num;
}

/* The folder's files gone (a save that could not finish) */
static void smp_sv_remove(void)
{
    char p[112];
    unsigned i;
    if (!smp_sv.made)                       /* (only a folder this save made: never one it looked at) */
        return;
    smp_sv.made = 0;
    for (i = 0; i < MOD_SOURCES; i++)
        snprintf(p, sizeof p, "%s/%s/S%02u.WAV", p_sroot, smp_sv.dir, i), f_unlink(p);
    snprintf(p, sizeof p, "%s/%s/SLICES.TXT", p_sroot, smp_sv.dir), f_unlink(p);
    snprintf(p, sizeof p, "%s/%s", p_sroot, smp_sv.dir), f_unlink(p);
}

/* Track t's sample module as an instrument, the first free INSTR/Innn on the stick: 1 begun (it
 * goes on in pieces, smp_step), 0 not (said why; nothing written) */
static int smp_save_instr(unsigned t)
{
    static uint8_t b[MOD_STATE_MAX];
    struct mod_source so[MOD_SOURCES];
    static struct mod_slice q[SLICE_MAX];
    struct slot *e = t < NTRACKS ? smp_engine(t) : 0;
    unsigned n, mode, i;
    int len;
    if (!e) {
        snprintf(status, sizeof status, "instrument: no sample module here");
        return 0;
    }
    if (smp_sv.t >= 0 || smp_il.t >= 0) {
        snprintf(status, sizeof status, "instrument: one is busy");
        return 0;
    }
    if (p_sroot[0] == '0' && !loops_stick()) {
        snprintf(status, sizeof status, "instrument: no stick");
        return 0;
    }
    IN_TRACK(t, S_ENGINE, n = e->desc->save(e->mem, b, sizeof b));
    n = slices_unpack(b, n > sizeof b ? 0 : n, so, q, SLICE_MAX, &mode);
    len = slices_text(so, q, n, mode, smp_sv.txt, sizeof smp_sv.txt);
    if (len < 0) {
        snprintf(status, sizeof status, "instrument: table too long");
        return 0;
    }
    smp_sv.len = (unsigned)len, smp_sv.need = (unsigned)len + 65536;
    for (i = 0; i < MOD_SOURCES; i++)
        if (smp_readable(&smp[t][i])) {
            const struct pool_sample *d = &pool.s[smp[t][i].id];
            smp_sv.need += 44 + (uint64_t)d->frames * d->ch * 2 + 32768;   /* (a cluster's waste each) */
        }
    smp_sv.t = (int)t, smp_sv.i = -1, smp_sv.open = 0, smp_sv.at = 0, smp_sv.phase = SV_ROOM, smp_sv.k = 1;
    smp_sv.dir[0] = 0, smp_sv.made = 0;
    snprintf(status, sizeof status, "T%u: saving an instrument", t + 1);
    return 1;
}

/* The save's first passes, a disk act each (a stick's are slow, and the audio goes on): the room,
 * INSTR/, the first free name, SLICES.TXT. 1 while one of them is still to come. */
static int smp_save_setup(void)
{
    char p[112];
    switch (smp_sv.phase) {
    case SV_ROOM: {
        FATFS *fs;
        DWORD fre;
        if (loops_force_full || SMP_DISK(f_getfree(p_sroot[0] == '1' ? "1:" : "0:", &fre, &fs)) != FR_OK
            || (uint64_t)fre * fs->csize * 512 < smp_sv.need) {
            snprintf(status, sizeof status, "instrument: no room on the stick");
            smp_sv.t = -1;
            return 1;
        }
        smp_sv.phase = SV_DIR;
        return 1;
    }
    case SV_DIR:
        SMP_DISK(f_mkdir(p_shome)), SMP_DISK(f_mkdir(p_sroot));    /* (Shuttle's folder on the stick) */
        snprintf(p, sizeof p, "%s/" INSTR_DIR, p_sroot);
        SMP_DISK(f_mkdir(p));
        smp_sv.phase = SV_NAME;
        return 1;
    case SV_NAME:                           /* the first free name, one look a pass */
        if (smp_sv.k >= 1000) {
            snprintf(status, sizeof status, "instrument: no free name in " INSTR_DIR "/");
            smp_sv.t = -1;
            return 1;
        }
        snprintf(smp_sv.dir, sizeof smp_sv.dir, INSTR_DIR "/I%03u", smp_sv.k++);
        snprintf(p, sizeof p, "%s/%s", p_sroot, smp_sv.dir);
        if (SMP_DISK(f_stat(p, 0)) == FR_OK)
            return 1;
        smp_sv.phase = SV_MAKE;
        return 1;
    case SV_MAKE:
        snprintf(p, sizeof p, "%s/%s", p_sroot, smp_sv.dir);
        if (SMP_DISK(f_mkdir(p)) != FR_OK) {
            smp_sv.dir[0] = 0;
            snprintf(status, sizeof status, "instrument: stick not written");
            smp_sv.t = -1;
            return 1;
        }
        smp_sv.made = 1, smp_sv.phase = SV_TEXT;
        return 1;
    case SV_TEXT: {
        FIL f;
        UINT w = 0;
        snprintf(p, sizeof p, "%s/%s/SLICES.TXT", p_sroot, smp_sv.dir);
        if (SMP_DISK(f_open(&f, p, FA_CREATE_ALWAYS | FA_WRITE)) != FR_OK
            || (f_write(&f, smp_sv.txt, smp_sv.len, &w), f_close(&f)) != FR_OK || w != smp_sv.len) {
            smp_sv_remove();
            snprintf(status, sizeof status, "instrument: stick not written");
            smp_sv.t = -1;
            return 1;
        }
        smp_sv.phase = SV_WAVS;
        snprintf(status, sizeof status, "T%u: saving %s", smp_sv.t + 1, smp_sv.dir);
        return 1;
    }
    }
    return 0;
}

/* A pass of the save: at most SMP_PASS_BYTES of a source's copy */
static void smp_save_step(void)
{
    static int16_t out[SMP_PASS_BYTES / 2];
    unsigned t = (unsigned)smp_sv.t, i;
    UINT w;
    char p[112];
    if (smp_sv.t < 0 || smp_save_setup())
        return;
    if (!smp_sv.open) {                     /* the next source: its header */
        uint8_t h[44];
        const struct pool_sample *d;
        uint32_t bytes;
        for (i = (unsigned)(smp_sv.i + 1); i < MOD_SOURCES && !smp_readable(&smp[t][i]); i++)
            ;
        if (i == MOD_SOURCES) {             /* all written: the sources are the copies now */
            for (i = 0; i < MOD_SOURCES; i++)
                if (smp_readable(&smp[t][i])) {
                    smp[t][i].kind = SMP_FILE;  /* (a bounce's pool sample stays the bounce's: own as it was) */
                    snprintf(smp[t][i].path, sizeof smp[t][i].path, "%s/S%02u.WAV", smp_sv.dir, i);
                }
            snprintf(status, sizeof status, "T%u: saved %s", t + 1, smp_sv.dir);
            song_edit();
            smp_sv.t = -1;
            return;
        }
        d = &pool.s[smp[t][i].id];
        bytes = d->frames * d->ch * 2;
        wav_tag(h, "RIFF", 36 + bytes), memcpy(h + 8, "WAVE", 4);
        wav_tag(h + 12, "fmt ", 16);
        h[20] = 1, h[21] = 0, h[22] = (uint8_t)d->ch, h[23] = 0;
        h[24] = 0x80, h[25] = 0xBB, h[26] = 0, h[27] = 0;               /* 48000 */
        bytes = 48000u * d->ch * 2;
        h[28] = (uint8_t)bytes, h[29] = (uint8_t)(bytes >> 8), h[30] = (uint8_t)(bytes >> 16), h[31] = (uint8_t)(bytes >> 24);
        h[32] = (uint8_t)(d->ch * 2), h[33] = 0, h[34] = 16, h[35] = 0;
        wav_tag(h + 36, "data", d->frames * d->ch * 2);
        snprintf(p, sizeof p, "%s/%s/S%02u.WAV", p_sroot, smp_sv.dir, i);
        if (SMP_DISK(f_open(&smp_sv.f, p, FA_CREATE_ALWAYS | FA_WRITE)) != FR_OK)
            goto fail;
        smp_sv.open = 1, smp_sv.i = (int)i, smp_sv.at = 0;
        if (f_write(&smp_sv.f, h, 44, &w) != FR_OK || w != 44)
            goto fail;
        smp_step_bytes += 44;
        return;
    }
    {                                       /* a piece: the pool's frames at their scale, 16 bit */
        const struct smp_src *e = &smp[t][smp_sv.i];
        const struct pool_sample *d;
        unsigned ch, per, n, k;
        if (!smp_readable(e))               /* (freed under the save) */
            goto fail;
        d = &pool.s[e->id], ch = d->ch, per = pool_per(ch);
        n = (unsigned)(sizeof out / 2 / ch);
        if (n > d->frames - smp_sv.at)
            n = d->frames - smp_sv.at;
        for (k = 0; k < n; k++) {
            uint32_t f = smp_sv.at + k + d->first;
            const int16_t *s = smp_tab[t][smp_sv.i][f / per] + f % per * ch;
            unsigned c;
            for (c = 0; c < ch; c++) {
                float v = s[c] * d->scale;
                out[k * ch + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
            }
        }
        if (n && (f_write(&smp_sv.f, out, n * ch * 2, &w) != FR_OK || w != n * ch * 2))
            goto fail;
        smp_step_bytes += n * ch * 2, smp_sv.at += n;
        if (smp_sv.at >= d->frames) {
            if (f_close(&smp_sv.f) != FR_OK)
                goto fail;
            smp_sv.open = 0;
        }
        return;
    }
fail:
    if (smp_sv.open)
        f_close(&smp_sv.f);
    smp_sv.open = 0;
    smp_sv_remove();
    snprintf(status, sizeof status, "instrument: stick full or gone");
    smp_sv.t = -1;
}

/* An instrument (folder from p_sroot, "INSTR/I001") onto track t's sample module: 1 begun (its
 * sources load in pieces into the stage; the old play on till the new are whole), 0 refused (said
 * why: not one, too big for the pool's room; nothing changed) */
static int smp_load_instr(unsigned t, const char *folder)
{
    static char txt[4096];
    struct mod_source so[MOD_SOURCES];
    static struct mod_slice q[SLICE_MAX];
    struct slot *e = t < NTRACKS ? smp_engine(t) : 0;
    unsigned mode = 0;
    int n;
    char p[112];
    FIL f;
    UINT got = 0;
    if (!e) {
        snprintf(status, sizeof status, "instrument: no sample module here");
        return 0;
    }
    if (smp_sv.t >= 0 || smp_il.t >= 0) {
        snprintf(status, sizeof status, "instrument: one is busy");
        return 0;
    }
    if (strlen(folder) + 12 >= sizeof smp_il.dir) {
        snprintf(status, sizeof status, "instrument: its name too long");
        return 0;
    }
    snprintf(p, sizeof p, "%s/%s/SLICES.TXT", p_sroot, folder);
    if ((p[0] == '0' && !loops_stick()) || SMP_DISK(f_open(&f, p, FA_READ)) != FR_OK) {
        snprintf(status, sizeof status, "instrument: %.6s no SLICES.TXT", folder);
        return 0;
    }
    f_read(&f, txt, sizeof txt - 1, &got), f_close(&f);
    txt[got] = 0;
    if ((n = slices_parse(txt, so, q, SLICE_MAX, &mode)) < 0) {
        snprintf(status, sizeof status, "instrument: %.6s SLICES.TXT bad", folder);
        return 0;
    }
    smp_il.n = slices_pack(so, q, (unsigned)n, mode, smp_il.tab, sizeof smp_il.tab);
    snprintf(smp_il.dir, sizeof smp_il.dir, "%s", folder);
    smp_il.t = (int)t, smp_il.head = 0, smp_il.need = 0, smp_il.have = 0;
    snprintf(status, sizeof status, "T%u loading %.20s", t + 1, folder);
    return 1;
}

/* Track t's sources about to be swapped whole (an instrument in, BACK): a file loading into one
 * of them stops, and its entry, still loading, starts again when it is back in place */
static void smp_job_drop(unsigned t)
{
    if (smp_job.t == (int)t && smp_job.d == deck_on)
        smp_job_stop(0);
}

static void smp_stage_drop(void)
{
    unsigned i;
    for (i = 0; i < MOD_SOURCES; i++)
        smp_clear(SMP_STAGE, i);
}

/* A song loading: an instrument on its way is called off (it would land on the new song's track),
 * one being saved too (its folder removed: nothing half written) */
static void smp_instr_off(void)
{
    if (smp_il.t >= 0)
        smp_stage_drop(), smp_il.t = -1;
    if (smp_sv.t >= 0) {
        if (smp_sv.open)
            f_close(&smp_sv.f);
        smp_sv.open = 0;
        smp_sv_remove();
        smp_sv.t = -1;
    }
}

/* Each pass: the instrument loading, once its sources are whole, put in place (BACK's copy first) */
static void smp_load_step(void)
{
    unsigned t = (unsigned)smp_il.t, i;
    struct slot *e;
    char w[24];
    if (smp_il.t < 0)
        return;
    if (smp_il.head < MOD_SOURCES) {        /* first the room for all, a header a pass */
        static uint8_t hd[SMP_PIECE];
        struct wav_info wi;
        char p[112];
        FIL f;
        UINT k = 0;
        i = smp_il.head++;
        snprintf(p, sizeof p, "%s/%s/S%02u.WAV", p_sroot, smp_il.dir, i);
        if (SMP_DISK(f_open(&f, p, FA_READ)) == FR_OK) {
            f_read(&f, hd, sizeof hd, &k), f_close(&f);
            if (!wav_parse(hd, k, &wi)) {
                snprintf(status, sizeof status, "instrument: S%02u.WAV unreadable", i);
                smp_il.t = -1;
                return;
            }
            smp_il.need += (wav_frames48(&wi) + pool_per(wi.ch) - 1) / pool_per(wi.ch), smp_il.have |= 1u << i;
        }
        if (smp_il.head < MOD_SOURCES)
            return;
        if (smp_il.need + lp_take_room() > pool.nfree) {  /* (a 5-bar take's room kept) */
            snprintf(status, sizeof status, "instrument: no room, %u KB more",
                     (smp_il.need + lp_take_room() - pool.nfree) * (POOL_CHUNK / 1024));
            smp_il.t = -1;
            return;
        }
        for (i = 0; i < MOD_SOURCES; i++) { /* into the stage */
            struct smp_src *s = &smp[SMP_STAGE][i];
            memset(s, 0, sizeof *s), s->id = -1;
            if (smp_il.have >> i & 1) {
                s->kind = SMP_FILE, s->loading = 1;
                snprintf(s->path, sizeof s->path, "%s/S%02u.WAV", smp_il.dir, i);
            }
        }
        return;
    }
    for (i = 0; i < MOD_SOURCES; i++) {
        if (smp[SMP_STAGE][i].loading)
            return;
        if (smp[SMP_STAGE][i].missing) {    /* all or nothing (smp_missing said which) */
            smp_stage_drop();
            smp_il.t = -1;
            return;
        }
    }
    smp_il.t = -1;
    if (!(e = smp_engine(t))) {             /* its module went meanwhile */
        smp_stage_drop();
        snprintf(status, sizeof status, "instrument: T%u has no sampler", t + 1);
        return;
    }
    snprintf(w, sizeof w, "T%u instrument", t + 1);
    bk_slot(t, S_ENGINE, w);                /* the table as it was (and smp_bk_free of an older copy) */
    smp_job_drop(t);
    memcpy(smp_bk, smp[t], sizeof smp_bk), smp_bk_t = (int)t;
    for (i = 0; i < MOD_SOURCES; i++) {
        smp[t][i] = smp[SMP_STAGE][i];
        memset(&smp[SMP_STAGE][i], 0, sizeof smp[SMP_STAGE][i]), smp[SMP_STAGE][i].id = -1;
        if (smp[t][i].id >= 0)
            smp_fill_tab(t, i);
    }
    IN_TRACK(t, S_ENGINE, e->desc->load(e->mem, smp_il.tab, smp_il.n));    /* the table, then the sources (none new to it) */
    for (i = 0; i < MOD_SOURCES; i++)
        smp_notify(t, i);
    song_edit(), track_changed(t);
    snprintf(status, sizeof status, "T%u: %.24s", t + 1, smp_il.dir);
    bk_note();
}

/* BACK over an instrument's load: the sources swapped with BACK's copy (main.c, bk_slot_swap,
 * after the table) */
static void smp_bk_swap(unsigned t)
{
    unsigned i;
    struct smp_src x;
    if (smp_bk_t != (int)t)
        return;
    smp_job_drop(t);
    for (i = 0; i < MOD_SOURCES; i++) {
        x = smp[t][i], smp[t][i] = smp_bk[i], smp_bk[i] = x;
        if (smp[t][i].id >= 0 && smp_readable(&smp[t][i]))
            smp_fill_tab(t, i);
    }
    for (i = 0; i < MOD_SOURCES; i++)
        smp_notify(t, i);
}
/* Track t's engine swapped for another module (commit_pending, after bk_slot): its sources go
 * with the old module into BACK's copy, so the new one starts with none (no Q lines, no RAM
 * held for a module not there), BACK brings them back and letting BACK go frees them */
static void smp_park(unsigned t)
{
    unsigned i;
    smp_job_drop(t);
    if (smp_il.t == (int)t)                 /* (an instrument loading for the old module: off) */
        smp_instr_off();
    memcpy(smp_bk, smp[t], sizeof smp_bk), smp_bk_t = (int)t;
    for (i = 0; i < MOD_SOURCES; i++)
        memset(&smp[t][i], 0, sizeof smp[t][i]), smp[t][i].id = -1;
}
/* BACK's copy let go (bk_drop): its own pool samples not in use freed */
static void smp_bk_free(void)
{
    unsigned i;
    int t = smp_bk_t;
    if (t < 0)
        return;
    smp_bk_t = -1;                          /* (smp_named: not BACK's any more) */
    for (i = 0; i < MOD_SOURCES; i++) {
        struct smp_src *e = &smp_bk[i];
        if (e->own && e->id >= 0 && pool.s[e->id].name[0] && pool.s[e->id].num == e->num && !smp_named(e->num))
            pool_free(e->id);
        memset(e, 0, sizeof *e), e->id = -1;
    }
}

/* A pass between blocks (rec_step): a few pieces of the file being read; and sources whose
 * pool sample went (freed, reused) marked missing, so no module reads what is not theirs. */
/* The job's next bytes, up to max (at least a piece's worth asked); whole, the source is in place.
 * The job's deck must be the one the names mean. */
static void smp_job_read(unsigned max)
{
    unsigned t, i, done = 0;
    while (smp_step_bytes < max && !done) {
        UINT k = 0, want = smp_job.left < SMP_PIECE ? (UINT)smp_job.left : SMP_PIECE;
        unsigned n;
        if (want > max - smp_step_bytes)
            want = max - smp_step_bytes;
        if (want && f_read(&smp_job.f, smp_in, want, &k) != FR_OK)
            k = 0, want = 1;                /* (a read error: as a cut file) */
        smp_step_bytes += k, smp_job.left -= k;
        n = wav_convert(&smp_job.c, &smp_job.w, smp_in, k, smp_out, sizeof smp_out / sizeof smp_out[0] / smp_job.w.ch);
        if (n && pool_append16(smp_job.id, n, smp_out) < n) {
            t = (unsigned)smp_job.t, i = (unsigned)smp_job.i;
            smp_job_stop(0);
            smp_missing(t, i, "no room in RAM");
            return;
        }
        done = !smp_job.left || k < want;
    }
    if (done) {                             /* whole (a cut file: what there was) */
        struct smp_src *e;
        t = (unsigned)smp_job.t, i = (unsigned)smp_job.i;
        e = &smp[t][i];
        e->id = (int16_t)smp_job.id, e->num = pool.s[smp_job.id].num, e->loading = 0, e->missing = 0, e->own = 1;
        smp_job_stop(1);
        smp_fill_tab(t, i);
        if (t < NTRACKS && !deck_behind())
            snprintf(status, sizeof status, "T%u %.20s loaded", t + 1, smp_base(e->path));
        smp_notify(t, i);
    }
}

/* The pool sources of the deck the names mean not found when it was built behind (a loop saved on
 * the stick is read whole: not behind): now, at the cut. */
static void smp_pool_retry(void)
{
    unsigned t, i;
    for (t = 0; t < NTRACKS; t++)
        for (i = 0; i < MOD_SOURCES; i++)
            if (smp[t][i].kind == SMP_POOL && smp[t][i].id < 0)
                smp_set_pool(t, i, smp[t][i].num);
}

static void smp_step(void)
{
    unsigned t, i;
    smp_step_bytes = 0;
    for (t = 0; t <= SMP_STAGE; t++)
        for (i = 0; i < MOD_SOURCES; i++) {
            struct smp_src *e = &smp[t][i];
            if (e->kind && e->id >= 0 && !e->loading && (!pool.s[e->id].name[0] || pool.s[e->id].num != e->num))
                e->id = -1, e->missing = 1, smp_notify(t, i);
        }
    if (spiflash_inflight)                  /* (an erase running on the internal disk: later) */
        return;
    smp_save_step();                        /* an instrument being saved: a piece */
    smp_load_step();                        /* one loading: in place once whole */
    if (smp_step_bytes >= SMP_PASS_BYTES)
        return;
    if (smp_job.t >= 0 && smp_job.d != deck_on)
        return;                             /* the background deck's: the builder reads it (build.h) */
    if (smp_job.t < 0) {
        smp_job_start();                    /* the open and the header are a pass of their own */
        return;
    }
    smp_job_read(SMP_PASS_BYTES);
}

#endif
