/* The song's audio on a USB stick (docs/ux/PLAN.md phase 7, journey A6; docs/BOUNCE.md
 * "Saving": the internal disk has no room for audio, the user 2026-11-13). Part of main.c,
 * included once after looper.h: it uses the pool, the loop and looper engines and the disks.
 * SPDX-License-Identifier: MIT
 *
 * A take the song names (a loop's or a looper's `take`, now or in a state) is written by KEEP
 * to 0:/LOOPS/Lnnnnn.WAV, nnnnn its pool number, with its feed stems (a bounce's sends) as
 * takes of their own: a 16-bit 48 kHz WAV (the stick is a sample library too) whose "elz "
 * chunk holds the take's header (LOOP_HEAD), its data the pool's own frames, a chunk's run at a
 * time (at the pool's headroom: 12 dB under full scale). A take once written is `saved` till it
 * changes (an overdub, an undo, a length), so a second KEEP writes only what is new. Without a
 * stick, or without room, KEEP asks first, as before. Loading: a take the pool hasn't is read
 * from the stick when a slot is set to it, and with it every take that track's states name, so
 * a state recalled while playing finds it in RAM. The pool's numbers go on from the stick's
 * highest file (loops_scan, when the stick is first seen), so a new take never takes another
 * song's file name; a take made before the stick was plugged in may still meet one.
 *
 * Not yet: files no song names stay till deleted by hand (LOOPS/ on the computer). */
#ifndef SHUTTLE_LOOPDISK_H
#define SHUTTLE_LOOPDISK_H

#define LOOP_DIR        p_loops           /* (main.c, home_find: Shuttle's folder on the stick, DATA/LOOPS) */
#define LOOP_MAGIC      "ELZLOOP1"
#define LOOP_ROOM       (64u * 1024)        /* left on the stick after a save */

struct loop_head {                          /* 48 bytes, little endian (the unit and the host) */
    char magic[8];
    uint32_t num, frames;
    float scale;
    uint16_t bars;
    uint8_t ch, pad;
    int32_t link[2];                        /* the feed stems' numbers, -1 none */
    char name[POOL_NAME];
};

static int loops_force_full;                /* the tests: the stick says it has no room */
static FATFS lp_fs;
static uint8_t lp_mounted;                  /* the stick mounted (and scanned) */

static void loop_path(char *p, uint32_t num) { snprintf(p, 48, "%s/L%05u.WAV", LOOP_DIR, (unsigned)(num % 100000u)); }
static void loops_scan(void);

/* 1 if a stick is in, mounted; the first time, its takes' numbers scanned. */
static int loops_stick(void)
{
    if (disk_status(0) & STA_NODISK)
        return lp_mounted = 0, 0;
    if (!lp_mounted) {
        if (f_mount(&lp_fs, "0:", 1) != FR_OK)
            return 0;
        lp_mounted = 1;
        loops_scan();
    }
    return 1;
}

/* A WAV's chunk header */
static void wav_tag(uint8_t *p, const char *id, uint32_t n)
{
    memcpy(p, id, 4);
    p[4] = (uint8_t)n, p[5] = (uint8_t)(n >> 8), p[6] = (uint8_t)(n >> 16), p[7] = (uint8_t)(n >> 24);
}
static uint32_t wav_u32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The highest take number on the stick + 1, for the pool's next names (when it is first seen). */
static void loops_scan(void)
{
    DIR d;
    FILINFO fi;
    if (f_opendir(&d, LOOP_DIR) != FR_OK)
        return;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        unsigned n = 0, k;
        if (fi.fname[0] != 'L' || strlen(fi.fname) != 10 || strcmp(fi.fname + 6, ".WAV"))
            continue;
        for (k = 1; k < 6 && fi.fname[k] >= '0' && fi.fname[k] <= '9'; k++)
            n = n * 10 + (unsigned)(fi.fname[k] - '0');
        if (k == 6 && n + 1 > pool.letters)
            pool.letters = n + 1;
    }
    f_closedir(&d);
}

/* Pool sample id written to its file (1: done). */
static int loop_write(int id)
{
    const struct pool_sample *s = &pool.s[id];
    struct loop_head h;
    char path[48];
    FIL f;
    UINT w;
    uint32_t at = 0;
    unsigned per = pool_per(s->ch), b;
    int ok;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, LOOP_MAGIC, 8);
    h.num = s->num, h.frames = s->frames, h.scale = s->scale, h.bars = s->bars, h.ch = s->ch;
    for (b = 0; b < 2; b++)
        h.link[b] = s->link[b] >= 0 ? (int32_t)pool.s[s->link[b]].num : -1;
    memcpy(h.name, s->name, POOL_NAME);
    {                                       /* RIFF, fmt, "elz " (the header), data */
        uint32_t data = s->frames * 2u * s->ch;
        uint8_t wh[12 + 24 + 8];          /* RIFF WAVE, fmt and its 16, the "elz " tag */
        wav_tag(wh, "RIFF", 4 + 24 + 8 + sizeof h + 8 + data), memcpy(wh + 8, "WAVE", 4);
        wav_tag(wh + 12, "fmt ", 16);
        wh[20] = 1, wh[21] = 0, wh[22] = s->ch, wh[23] = 0;                     /* PCM, channels */
        {
            uint32_t rate = MOD_RATE, bps = rate * 2u * s->ch;
            wh[24] = (uint8_t)rate, wh[25] = (uint8_t)(rate >> 8), wh[26] = (uint8_t)(rate >> 16), wh[27] = (uint8_t)(rate >> 24);
            wh[28] = (uint8_t)bps, wh[29] = (uint8_t)(bps >> 8), wh[30] = (uint8_t)(bps >> 16), wh[31] = (uint8_t)(bps >> 24);
            wh[32] = (uint8_t)(2 * s->ch), wh[33] = 0, wh[34] = 16, wh[35] = 0;   /* block align, bits */
        }
        wav_tag(wh + 36, "elz ", sizeof h);
        loop_path(path, s->num);
        ok = f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
        if (!ok)
            return 0;
        ok = f_write(&f, wh, 44, &w) == FR_OK && w == 44;
        ok = ok && f_write(&f, &h, sizeof h, &w) == FR_OK && w == sizeof h;
        wav_tag(wh, "data", data);
        ok = ok && f_write(&f, wh, 8, &w) == FR_OK && w == 8;
    }
    while (ok && at < s->frames) {          /* a chunk's run at a time, as the pool holds it */
        uint32_t in = (at + s->first) % per, n = per - in < s->frames - at ? per - in : s->frames - at;
        ok = f_write(&f, pool_at(s, at), n * 2u * s->ch, &w) == FR_OK && w == n * 2u * s->ch;
        at += n;
    }
    ok = f_close(&f) == FR_OK && ok;
    return ok;
}

/* Take num read from its file into the pool, with its feed stems: its index, or -1 (no file,
 * a bad one, or no room). */
static int loop_read(uint32_t num, int depth)
{
    struct loop_head h;
    struct pool_sample *s;
    char path[48];
    FIL f;
    UINT r;
    unsigned per, need, i, b;
    uint32_t at = 0;
    int id, ok;
    if ((id = pool_by_num(num)) >= 0)
        return id;
    loop_reads++;
    if (!loops_stick())
        return -1;
    loop_path(path, num);
    if (f_open(&f, path, FA_READ) != FR_OK)
        return -1;
    {                                       /* the chunks to "data": "elz " is the header */
        uint8_t c[12];
        int got = 0;
        ok = f_read(&f, c, 12, &r) == FR_OK && r == 12 && !memcmp(c, "RIFF", 4) && !memcmp(c + 8, "WAVE", 4);
        while (ok && f_read(&f, c, 8, &r) == FR_OK && r == 8) {
            uint32_t n = wav_u32(c + 4);
            if (!memcmp(c, "data", 4))
                break;
            if (!memcmp(c, "elz ", 4) && n == sizeof h)
                got = f_read(&f, &h, sizeof h, &r) == FR_OK && r == sizeof h;
            else
                ok = f_lseek(&f, f_tell(&f) + n + (n & 1)) == FR_OK;
        }
        ok = ok && got && !memcmp(h.magic, LOOP_MAGIC, 8) && h.num == num && (h.ch == 1 || h.ch == 2) && h.scale > 0;
    }
    per = ok ? pool_per(h.ch) : 1, need = ok ? (h.frames + per - 1) / per : 0;
    for (id = 0; id < POOL_MAX && pool.s[id].name[0]; id++)
        ;
    if (!ok || id == POOL_MAX || need > pool.nfree || need > POOL_MAXCH) {
        f_close(&f);
        return -1;
    }
    s = &pool.s[id];
    memset(s, 0, sizeof *s);
    memcpy(s->name, h.name, POOL_NAME), s->name[POOL_NAME - 1] = 0;
    if (!s->name[0])
        s->name[0] = '?';
    s->num = num, s->ch = h.ch, s->scale = h.scale, s->bars = h.bars, s->frames = h.frames;
    s->link[0] = s->link[1] = -1;
    for (i = 0; i < need; i++)
        s->chunk[s->nchunks++] = pool.freel[--pool.nfree];
    while (ok && at < s->frames) {
        uint32_t n = per - at % per < s->frames - at ? per - at % per : s->frames - at;
        ok = f_read(&f, pool_at(s, at), n * 2u * s->ch, &r) == FR_OK && r == n * 2u * s->ch;
        at += n;
    }
    f_close(&f);
    if (num + 1 > pool.letters)
        pool.letters = num + 1;
    for (b = 0; ok && b < 2; b++)           /* (a feed's own links: none) */
        if (h.link[b] >= 0 && depth == 0 && (s->link[b] = (int8_t)loop_read((uint32_t)h.link[b], 1)) < 0)
            ok = 0;
    if (!ok) {
        for (b = 0; b < 2; b++)
            pool_free(s->link[b]);
        pool_free(id);
        return -1;
    }
    s->saved = 1;
    return id;
}

/* Track q's takes not in the pool, read from the disk: its slot's (value v, the pool number
 * + 1) and every one its states name. Called as a loop or looper is set to a take it can't find. */
static void loops_fetch(const struct track *q, uint32_t v)
{
    unsigned j;
    if (deck_behind())                      /* one long read: never behind the song heard; the cut
                                             * reads it (loops_retry) */
        return;
    if (v && pool_by_num(v - 1) < 0)
        loop_read(v - 1, 0);
    for (j = 0; j < NSCENES; j++)
        if (q->scenes_[j].used && q->scenes_[j].nv[S_ENGINE]) {
            uint32_t n = (uint32_t)(q->scenes_[j].v[S_ENGINE][0] + 0.5f);
            if (n && pool_by_num(n - 1) < 0)
                loop_read(n - 1, 0);
        }
}

/* At a cut: the loop and looper takes the new song's tracks name and the build behind left unread,
 * read now (in the cut's stall, as a load reads them) and set again */
static void loops_retry(void)
{
    unsigned t, was = focus_track;
    for (t = 0; t < NTRACKS; t++) {
        struct slot *e = &tracks[t].slots_[S_ENGINE];
        uint32_t n = e->mem ? (uint32_t)(e->value[0] + 0.5f) : 0;
        if (!n || (e->desc != &loop_desc && e->desc != &looper_desc) || pool_by_num(n - 1) >= 0)
            continue;
        track_use(t);
        IN_SLOT(S_ENGINE, e->desc->set_param(e->mem, 0, e->value[0]));
    }
    track_use(was);
}

/* Take id (with its feeds) not on the disk as it is now */
static int take_unsaved(int id)
{
    unsigned b;
    if (id < 0)
        return 0;
    if (!pool.s[id].saved)
        return 1;
    for (b = 0; b < 2; b++)
        if (pool.s[id].link[b] >= 0 && !pool.s[pool.s[id].link[b]].saved)
            return 1;
    return 0;
}

/* KEEP: every take the song names and the stick hasn't, written. The number written; -1 with no
 * stick, -2 when it hasn't room for them all (then nothing is written) or a write failed. */
static unsigned loops_wait;                 /* KEEP playing: the takes written at the stop (A5) */
static int loops_save_to(int write);
static int loops_save(void) { loops_wait = 0; return loops_save_to(1); }
/* write 0: only whether they would go (1), or why not; the sound goes on (KEEP playing: the review
 * 2026-11-27, A5: a KEEP with a fresh take stopped the sound). */
static int loops_save_to(int write)
{
    uint32_t need = 0, csize;
    unsigned b, n = 0;
    int i, ok = 1;
    FATFS *fs;
    DWORD fre;
    for (i = 0; i < POOL_MAX; i++)
        if (pool.s[i].name[0] && (loop_named(pool.s[i].num) || smp_pool_named(pool.s[i].num)) && take_unsaved(i)) {
            need += sizeof(struct loop_head) + pool.s[i].frames * 2u * pool.s[i].ch;
            for (b = 0; b < 2; b++)
                if (pool.s[i].link[b] >= 0)
                    need += sizeof(struct loop_head) + pool.s[pool.s[i].link[b]].frames * 2u * pool.s[pool.s[i].link[b]].ch;
        }
    if (!need)
        return 0;
    if (!loops_stick())
        return -1;
    if (loops_force_full || f_getfree("0:", &fre, &fs) != FR_OK)
        return -2;
    csize = (uint32_t)fs->csize * 512u;
    if ((uint64_t)fre * csize < (uint64_t)need + LOOP_ROOM)
        return -2;
    if (!write)
        return 1;
    audio_silence();                        /* (as a song's file: the writes stop the audio) */
    disk_busy++;
    stick_dirs();                           /* (Shuttle's folder and DATA/ on the stick first) */
    f_mkdir(LOOP_DIR);
    for (i = 0; ok && i < POOL_MAX; i++)
        if (pool.s[i].name[0] && (loop_named(pool.s[i].num) || smp_pool_named(pool.s[i].num)) && take_unsaved(i)) {
            for (b = 0; ok && b < 2; b++)
                if (pool.s[i].link[b] >= 0 && !pool.s[pool.s[i].link[b]].saved)
                    ok = loop_write(pool.s[i].link[b]) && (pool.s[pool.s[i].link[b]].saved = 1);
            ok = ok && loop_write(i);
            if (ok)
                pool.s[i].saved = 1, n++;
        }
    disk_busy--;
    return ok ? (int)n : -2;
}

#endif
