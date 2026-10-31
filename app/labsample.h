/* Lab samples: a sample put in the pool over SysEx, to test the sample modules on a unit whose
 * stick can't be in (it is out while the computer is on USB). A tool, not a player's feature.
 * tools/sendsample.py converts the WAV to 48 kHz int16 on the computer, then:
 *   0x19 ch frames(4 x 7 bits) name(up to 8)   the chunks taken at once (lsmp_begin)
 *   RAM messages (reload.h's 09, seq 0 up)      512 bytes each, straight into those chunks
 *   0x1A                                        whole: offered on the SOURCE lists (lsmp_end)
 * The RAM messages go to the sample only between the two; else to RELOAD_RAM_BASE as before (a
 * font). That area can't hold a sample: the full GM font fills 5.97 MB of its 6. */

static struct {
    int id;                                 /* the sample coming, -1 none */
    uint32_t frames;
} lsmp = { -1, 0 };

/* 0, or why not */
static const char *lsmp_begin(unsigned ch, uint32_t frames, const char *name)
{
    struct pool_sample *s;
    unsigned per, need, c;
    if (lsmp.id >= 0)                       /* one half sent: gone */
        pool_free(lsmp.id), lsmp.id = -1;
    if (ch < 1 || ch > 2 || !frames)
        return "bad header";
    per = pool_per(ch);
    need = (frames + per - 1) / per;
    if (need > POOL_MAXCH || need + lp_take_room() > pool.nfree)
        return "no room in RAM";
    if ((lsmp.id = pool_new(name, ch, 1.0f)) < 0)
        return "the pool is full";
    s = &pool.s[lsmp.id];
    for (c = 0; c < need; c++)
        s->chunk[c] = pool.freel[--pool.nfree];
    s->nchunks = (uint16_t)need;
    lsmp.frames = frames;
    return 0;
}

/* Where RAM message seq goes: into the sample's chunks (a chunk is 128 of them, so one never
 * straddles two); past its end, a scratch block; 0 with none coming (reload.h's own place). */
static uint8_t *lsmp_ram(unsigned seq)
{
    static uint8_t spill[512];
    const struct pool_sample *s;
    uint32_t at = seq * 512u;
    if (lsmp.id < 0)
        return 0;
    s = &pool.s[lsmp.id];
    if (at / POOL_CHUNK >= s->nchunks)
        return spill;
    return pool.base + (uint32_t)s->chunk[at / POOL_CHUNK] * POOL_CHUNK + at % POOL_CHUNK;
}

/* The sample whole: its pool id, or -1 with none coming */
static int lsmp_end(void)
{
    int id = lsmp.id;
    if (id < 0)
        return -1;
    pool.s[id].frames = lsmp.frames;
    lsmp.id = -1;
    snprintf(status, sizeof status, "lab: %s in the pool", pool.s[id].name);
    return id;
}

/* The lab's "forget song n" (0x1B): its file deleted, the list told. For test scripts, which clear
 * the songs they saved (tools/scenarios/unit.py), so test runs don't fill the slots (99 then: 2026-11-24).
 * The song loaded may be the one: it stays, unsaved. 0 done, -1 not a song there. */
static int lab_forget_song(unsigned n)
{
    char path[PATH_LEN];
    if (n < 1 || n >= SONG_MAX || !song_on[n])
        return -1;
    patch_path(path, n);
    if (f_unlink(path) != FR_OK)
        return -1;
    patch_scan();
    if (n == patch)
        song_dirty = 1;
    return 0;
}

#if defined(_TMS320C6X) && defined(LAB)
static void lsmp_reply(uint8_t cmd, const char *t)
{
    unsigned k = lab_begin(cmd);
    while (*t && k < sizeof lab.out - 1)
        lab.out[k++] = *t++ & 0x7F;
    lab_end(k);
}

static void lsmp_command(const uint8_t *m, unsigned n)
{
    char name[9];
    unsigned k;
    const char *err;
    int id;
    if (m[0] == 0x19 && n >= 6) {
        for (k = 0; k < 8 && 6 + k < n; k++)
            name[k] = (char)m[6 + k];
        name[k] = 0;
        err = lsmp_begin(m[1], (uint32_t)m[2] | (uint32_t)m[3] << 7 | (uint32_t)m[4] << 14 | (uint32_t)m[5] << 21, name);
        if (err)
            lsmp_reply(0x7F, err);
        else
            lab_ack();
    } else if (m[0] == 0x1A) {
        id = lsmp_end();
        lsmp_reply(id < 0 ? 0x7F : 0x41, id < 0 ? "nothing sent" : pool.s[id].name);
    } else if (m[0] == 0x1B && n >= 2) {   /* forget song m[1] (+ m[2] << 7: slots past 127) */
        if (lab_forget_song(m[1] | (n >= 3 ? (unsigned)m[2] << 7 : 0)) == 0)
            lab_ack();
        else
            lsmp_reply(0x7F, "no such song");
    } else if (m[0] == 0x1C) {              /* which slot the song loaded is (a script's new song: to
                                             * forget at its end; the screen names songs, not slots) */
        char t[8];
        snprintf(t, sizeof t, "%u", patch);
        lsmp_reply(0x41, t);
    }
}
#endif
