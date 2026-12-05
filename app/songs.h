/* Shuttle (main.c), songs as text: writing them, RECOVER.CFG, the song lists, Shuttle's settings. Part of main.c, cut along its seams (the review 4.3,
 * 2026-11-11): included once, where it stood, so it sees main.c's statics and order;
 * not a separate unit. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_SONGS_H
#define SHUTTLE_SONGS_H

/* A song file, format 2 (docs/ux/PLAN.md D9: the one clean break; older files are refused):
 * "F 2", "N name", "M" and the MIX values, "S" the set's scenes, "Y" the master; then for each
 * track with anything in it "T t level pan send ...", "B" its bypassed stages, "L", "O", "Q",
 * its states and a line per slot with a module, "SLOT NAME v1 v2 ...", with "n" the values'
 * names and "z" the module's own block. SHUTTLE.CFG is the same with "P n", the patch. */
#define SONG_FORMAT     "F 2\n"
#define NLISTS          22                  /* the song lists, A-V (below) */
static int list_run = -1, list_at;          /* the list playing as the set, and the song's place */
static unsigned list_next_song;             /* the set's next song (0: none): OK's last meaning, not MEMORY */
#define CFG_PATH        p_cfg             /* (main.c: Shuttle's folder, home_find) */
#define CFG_MAX         (4 + NTRACKS * ((NSCENES + 2) * (NSLOTS * (24 + MAX_VALUES * 14) + 128) + 64 \
                         + NSLOTS * (8 + MAX_VALUES * 13 + 8 + 2 * MOD_STATE_MAX) \
                         + (NSCENES + 1) * NLANES * (24 + 2 * LANE_PTS)) + NSCENES * 48 + 256)  /* (the "n", "z", "W" lines) */

/* The index, SONGS.IDX: 64 blocks of 512 bytes, a fixed size so that a block of it can be written
 * in place (flashbg.h) while the music plays, as SET.CFG and RECOVER.CFG are. Block 0: "SIDX",
 * the counter, the songs; then a record of 32 bytes a slot: id, loaded, saved (the counter's
 * values), the name. It is a cache of the files but for the load stamps: lost or damaged, it is
 * made again from the files (patch_scan), each song's stamps then its id. */
#define SONGS_IDX       p_idx
#define IDX_BLOCKS      64
#define IDX_SIZE        (IDX_BLOCKS * 512)
#define IDX_REC         32
static uint8_t idx_img[IDX_SIZE] NOINIT;    /* the blocks as written (a job's stay as they are) */
static uint32_t idx_blk[IDX_BLOCKS];        /* each block's flash address (0: the plain way) */
static uint64_t idx_dirty;                  /* the blocks that differ from the disk's */
static unsigned idx_busy;                   /* a job of them going */
static void idx_touch(unsigned n)           /* slot n changed: its block and the header */
{
    idx_dirty |= 1u | (n < SONG_MAX ? 1ull << (1 + n / (512 / IDX_REC)) : 0);
}
static uint32_t song_tick(void) { return ++song_clock; }

/* A slot's file, by its id; a slot without one takes the counter's next value now. */
static void patch_path(char *s, unsigned n)
{
    if (n && n < SONG_MAX && !song_id[n])
        song_id[n] = song_tick(), idx_touch(n);
    snprintf(s, PATH_LEN, "%s/%08X.CFG", n < SONG_MAX && song_ft[n] ? p_trash : p_patch,
             (unsigned)(n < SONG_MAX ? song_id[n] : 0));   /* (where it is: a restore moves at the stop) */
}
/* A song's unsaved work, kept when it was cut away from (the review 2026-11-27, A1): beside its file,
 * .UNS for .CFG; read in its place at the song's next load, which is then unsaved. */
static void uns_path(char *s, unsigned n)
{
    patch_path(s, n);
    strcpy(s + strlen(s) - 3, "UNS");
}
static int uns_find(char *path, unsigned n)     /* 1: path is the .UNS, there is one */
{
    char u[PATH_LEN];
    FILINFO fi;
    if (!n || n >= SONG_MAX)
        return 0;
    uns_path(u, n);
    if (f_stat(u, &fi) != FR_OK)
        return 0;
    memcpy(path, u, PATH_LEN);
    return 1;
}

/* The set as text: lines from .. from + count - 1 of it, so that a snapshot can take a line at a
 * time between blocks; *total says how many there are. Returns the bytes written. full: for a
 * file, which ends a scene's morph; a snapshot leaves that alone. */
#define CFG_LINE        (line++ - from < count)
#define cfg_line_due(line, from, count) ((line) - (from) < (count))    /* the next CFG_LINE's, not counted */
/* A value in a song file: %g, except a whole number of seven digits or more (seq's steps),
 * which %g would round to six and change. */
/* A whole number is written here: the C library's snprintf takes ~50 us a call on the unit,
 * and a track's values made writing one track 1 ms (on the grid as it went back: a late
 * block). What it writes is what " %g" or " %ld" would; fractions by cfg_frac (cfgnum.h), -0 and the
 * rest still go there. */
static int cfg_val(char *b, unsigned size, float v)
{
    union { float f; uint32_t u; } bits;
    bits.f = v;                             /* -0 by its bit, not 1 / v: a division is ~1,200 cycles
                                             * here, and states are mostly zeros (2026-11-26) */
    if (v < 2e9f && v > -2e9f && v == (float)(long)v && bits.u != 0x80000000u) {
        char d[12];
        long x = (long)v;
        unsigned long u = x < 0 ? 0ul - (unsigned long)x : (unsigned long)x;
        int k = 0, n, i;
        do
            d[k++] = (char)('0' + u % 10), u /= 10;
        while (u);
        n = 1 + (x < 0) + k;                /* the space, the sign, the digits */
        if (size) {
            char *p = b, *e = b + size - 1; /* as snprintf: what fits, and a 0 */
            if (p < e) *p++ = ' ';
            if (x < 0 && p < e) *p++ = '-';
            for (i = k; i-- > 0 && p < e; )
                *p++ = d[i];
            *p = 0;
        }
        return n;
    }
    {
        char t[16];
        int n = cfg_frac(t, v);
        if (n) {
            if (size) {
                unsigned k = (unsigned)n < size - 1 ? (unsigned)n : size - 1;
                memcpy(b, t, k), b[k] = 0;
            }
            return n;
        }
    }
    return snprintf(b, size, " %g", v);
}

static int cfg_only = -1;                   /* cfg_text: only track t's lines (scope_text), -1 all */

/* how many of a slot's values to write: those at the end at their defaults are left out (a
 * file with fewer has the defaults for the rest), so seq's unused steps and empty chords cost
 * nothing to write or read. One at least: a scene line with none is none. */
static unsigned cfg_count(const struct mod_desc *d, const float *v, unsigned n)
{
    if (!d || n > d->nparams)               /* (d: the values' own module; none known: all) */
        return n;
    while (n > 1 && v[n - 1] == d->params[n - 1].def)
        n--;
    return n;
}
static const struct mod_desc *slot_desc(unsigned s) { return slots[s].mem ? slots[s].desc : 0; }
/* The module state c's values for slot s are: its own when it keeps one other than the live one
 * (0 when the disk hasn't it), else the live one's. */
static const struct mod_desc *state_desc(const struct scene_set *c, unsigned s)
{
    const char *err;
    if (!state_differs(c, s))
        return slot_desc(s);
    return c->file[s] >= 0 ? file_desc(c->file[s], &err) : 0;
}
/* "a|b|...": d's first k names, at n in buf (as cfg_text writes: past the end it only counts) */
static unsigned cfg_names(char *buf, unsigned size, unsigned n, const struct mod_desc *d, unsigned k)
{
    unsigned i;
    for (i = 0; i < k && i < d->nparams; i++) {
        const char *pn = d->params[i].name;
        unsigned l = 0;
        while (l < sizeof d->params[i].name && pn[l])
            l++;
        if (i && n + 1 < size)              /* (memcpy, not snprintf: ~50 us a call on the unit) */
            buf[n] = '|';
        n += i != 0;
        if (n + l < size)
            memcpy(buf + n, pn, l);
        n += l;
    }
    if (n < size)
        buf[n] = '\n';
    n++;
    if (n < size)
        buf[n] = 0;
    return n;
}
static unsigned cfg_text(char *buf, unsigned size, int with_patch, unsigned from, unsigned count, unsigned *total, int full)
{
    unsigned s, i, j, k, t, n = 0, line = 0;
/* Past the end of buf it counts and writes nothing: a block too short (texts.h gives what room
 * there is) comes back as a length of size or more, which the caller takes as no room. */
#define CB      (buf + (n < size ? n : size))
#define CR      (n < size ? size - n : 0u)
    if (CFG_LINE)                           /* first, in every text: cfg_load reads no other */
        n += snprintf(CB, CR, SONG_FORMAT);
    if (cfg_only >= 0)                      /* the song's lines and the other tracks': not wanted */
        goto the_tracks;
    if (song_name[0] && CFG_LINE)           /* next: patch_scan reads no further */
        n += snprintf(CB, CR, "N %s\n", song_name);
    if (CFG_LINE) {
        n += snprintf(CB, CR, "M");
        for (i = 0; i < NMIX; i++)          /* (the LFOs are each track's: its "O"; here as new) */
            n += cfg_val(CB, CR, mix_file[i] >= X_L1TO && mix_file[i] < X_L1TO + NLFOV
                         ? lfo_is_to(mix_file[i] - X_L1TO) ? 0 : mix_params[mix_file[i]].def : mix[mix_file[i]]);
        n += snprintf(CB, CR, "\n");
    }
    if (with_patch && CFG_LINE)
        n += snprintf(CB, CR, "I %08X\n", (unsigned)(patch < SONG_MAX ? song_id[patch] : 0));
    if (with_patch && list_run >= 0 && CFG_LINE)    /* the list playing and the place: a restart resumes */
        n += snprintf(CB, CR, "L %c %d\n", 'A' + list_run, list_at + 1);
    for (j = 0; j < NSETS; j++)             /* the set's scenes: "S j states... mutes..." */
        if (sets[j].used && CFG_LINE)
            n += snprintf(CB, CR, "S %u %u %u %u %u %u %u %u %u %u %u\n", j,
                          sets[j].state[0], sets[j].state[1], sets[j].state[2], sets[j].state[3],
                          sets[j].state[4], sets[j].mute[0], sets[j].mute[1], sets[j].mute[2],
                          sets[j].mute[3], sets[j].mute[4]);
    for (j = 0; j < NSETS; j++)             /* "G j" and its mix: each track's level, pan, sends */
        if (sets[j].used && sets[j].has_mix && CFG_LINE) {
            unsigned q;
            n += snprintf(CB, CR, "G %u", j);
            for (q = 0; q < NTRACKS * 4; q++)
                n += cfg_val(CB, CR, sets[j].mix[q / 4][q % 4]);
            n += snprintf(CB, CR, "\n");
        }
    if (CFG_LINE)                           /* the active scene; -1 none (not matched again on load) */
        n += snprintf(CB, CR, "A %d\n", set_on >= 0 && sets[set_on].used ? set_on : -1);
    if (CFG_LINE) {                         /* the master section: "Y" and its settings */
        n += snprintf(CB, CR, "Y");
        for (i = 0; i < NMASTER; i++)
            n += cfg_val(CB, CR, master_v[i]);
        n += snprintf(CB, CR, "\n");
    }
the_tracks:
    for (t = 0; t < NTRACKS; t++) {
        if (cfg_only >= 0 && t != (unsigned)cfg_only)
            continue;
        track_use(t);
        for (s = 0; s < NSLOTS && !slots[s].mem; s++)
            ;
        if (t && s == NSLOTS && !mix[X_PGM])    /* an empty track: nothing (a program: an external synth's) */
            continue;
        /* (cfg_val, not snprintf's %g: the library's, ~50 us each, 19 a track, was 5 ms of BACK's
         * copy at every switch, 2026-11-26) */
        if (CFG_LINE) {
            const float tv[] = { trk->level, trk->pan, trk->send }, tw[] = { mix[X_VOICES], trk->send2, mix[X_MOUT], mix[X_MOUT_CH], mix[X_PGM] };
            n += snprintf(CB, CR, "T %u", t);
            for (i = 0; i < 3; i++)
                n += cfg_val(CB, CR, tv[i]);
            n += snprintf(CB, CR, " %u", (unsigned)(mix[X_INCH] + 0.5f));
            for (i = 0; i < 5; i++)
                n += cfg_val(CB, CR, tw[i]);
            n += snprintf(CB, CR, "\nB %u\n", t < 2 ? ui.bypass & ~(1u << S_FX2) : ui.bypass);  /* (a send's: not saved) */
            n += snprintf(CB, CR, "F %u %u %u\n", mfx_slot_at(trk, 0) - S_MFX, mfx_slot_at(trk, 1) - S_MFX,
                          mfx_slot_at(trk, 2) - S_MFX);   /* (its MIDI FX's order) */
        }
        if (CFG_LINE) {                     /* "L": its stage levels and bend */
            const float lv[] = { mix[X_SRC], mix[X_VOICE], mix[X_FXA], mix[X_BEND], mix[X_SWOFF], mix[X_FADE], mix[X_DUCK] };
            n += snprintf(CB, CR, "L");
            for (i = 0; i < 7; i++)
                n += cfg_val(CB, CR, lv[i]);
            n += snprintf(CB, CR, "\n");
        }
        if (CFG_LINE) {                     /* "O": its LFO */
            n += snprintf(CB, CR, "O");
            for (i = 0; i < NLFOV; i++)
                n += cfg_val(CB, CR, mix[X_L1TO + i]);
            n += snprintf(CB, CR, " %d\n", LFO_LIST);   /* (the rates' list: an older song has none) */
        }
        if (CFG_LINE) {
            if (full)
                morph_finish();
            n += snprintf(CB, CR, "K %u\n%s", scene, trk->changed ? "D\n" : "");
                                            /* "D": played with since kept; saving a song does not create S1 */
        }
        for (j = 0; j < NSCENES; j++) {     /* and "c j slot values..." */
            if (!scenes[j].used)
                continue;
            if (CFG_LINE) {
                n += snprintf(CB, CR, "C %u %u", j, scenes[j].bypass);
                for (i = 0; i < NSCENE_MIX; i++)
                    n += cfg_val(CB, CR, scenes[j].mix[i]);
                n += snprintf(CB, CR, "\n");
            }
            for (s = 0; s < NSLOTS; s++) {  /* "m j s name": its own module (only where it isn't the
                                             * live one: songs from before stay as they were), and
                                             * "y j s hex" that module's block, as it was parked */
                const struct scene_set *c = &scenes[j];
                const struct park *pk = 0;
                unsigned q;
                if (!(c->has_file >> s & 1) || (c->file[s] == slots[s].file
                        && (c->file[s] >= 0 || !strcmp(c->mname[s], slots[s].missing))))
                    continue;
                if (CFG_LINE)
                    n += snprintf(CB, CR, "m %u %u %s\n", j, s, c->file[s] >= 0 ? files[c->file[s]].title
                                                                : c->mname[s][0] ? c->mname[s] : "-");
                for (q = 0; q < NPARK && c->file[s] >= 0; q++)
                    if (trk->park_[s][q].file1 == c->file[s] + 1 && trk->park_[s][q].nblk)
                        pk = &trk->park_[s][q];
                if (pk && CFG_LINE) {
                    static const char hx[] = "0123456789abcdef";
                    n += snprintf(CB, CR, "y %u %u ", j, s);
                    for (i = 0; i < pk->nblk; i++, n += 2)
                        if (n + 2 < size)
                            buf[n] = hx[pk->blk[i] >> 4], buf[n + 1] = hx[pk->blk[i] & 15];
                    if (n < size)
                        buf[n] = '\n';
                    n++;
                    if (n < size)
                        buf[n] = 0;
                }
            }
            for (s = 0; s < NSLOTS; s++) {
                if (!scenes[j].nv[s] || !CFG_LINE)
                    continue;
                {
                    const struct mod_desc *d = state_desc(&scenes[j], s);
                    n += snprintf(CB, CR, "c %u %u", j, s);
                    for (i = 0, k = cfg_count(d, scenes[j].v[s], scenes[j].nv[s]); i < k; i++)
                        n += cfg_val(CB, CR, scenes[j].v[s][i]);
                    n += snprintf(CB, CR, "\n");
                    if (d && d != slot_desc(s)) {   /* "o j s a|b|...": its own module's names, so its */
                        n += snprintf(CB, CR, "o %u %u ", j, s);    /* values load by name in one changed */
                        n = cfg_names(buf, size, n, d, k);          /* since (the n line's, for the live) */
                    }
                }
            }
        }
        for (j = 0; j <= NSCENES; j++) {    /* "W j l target hex": knob moves, a state's (j == NSCENES: */
            const struct lanes *ln = j < NSCENES ? &scenes[j].lanes : &trk->lanes_;     /* the track's own) */
            unsigned l;
            if (j < NSCENES && !scenes[j].used)
                continue;
            for (l = 0; l < NLANES; l++) {
                static const char hx[] = "0123456789ABCDEF";
                if (!ln->tgt[l] || !CFG_LINE)
                    continue;
                n += snprintf(CB, CR, "W %u %u %u ", j, l, ln->tgt[l]);
                for (i = 0; i < LANE_PTS; i++, n += 2)
                    if (n + 2 < size)
                        buf[n] = hx[ln->v[l][i] >> 4], buf[n + 1] = hx[ln->v[l][i] & 15];
                n += snprintf(CB, CR, "\n");
            }
        }
        for (s = 0; s < NSLOTS; s++) {
            const char *nm = slots[s].mem ? slots[s].desc->name : slots[s].file < 0 ? slots[s].missing : "";
            if (!nm[0])
                continue;
            k = cfg_count(slot_desc(s), slots[s].value, slots[s].nvalues);
            if (CFG_LINE) {
                n += snprintf(CB, CR, "%u %s", s, nm);
                for (i = 0; i < k; i++)
                    n += cfg_val(CB, CR, slots[s].value[i]);
                n += snprintf(CB, CR, "\n");
            }
            if (slots[s].mem && CFG_LINE) { /* "n s a|b|...": the names of those values and the
                                             * states' (as many as the longest), so they load by
                                             * name in a module changed since (the review 4.2) */
                for (j = 0; j < NSCENES; j++)
                    if (scenes[j].used && scenes[j].nv[s] && !state_differs(&scenes[j], s)) {
                        unsigned kj = cfg_count(slots[s].desc, scenes[j].v[s], scenes[j].nv[s]);
                        k = kj > k ? kj : k;
                    }
                n += snprintf(CB, CR, "n %u ", s);
                n = cfg_names(buf, size, n, slots[s].desc, k);
            }
            {                               /* "z s hex": its own block (abi 16 save), or the one
                                             * a module the disk hasn't came with */
                static uint8_t blk[MOD_STATE_MAX];
                const struct slot *sl = &slots[s];
                unsigned nb = 0;
                if (sl->mem && sl->desc->save && sl->desc->load) {
                    if (cfg_line_due(line, from, count))
                        IN_SLOT(s, nb = sl->desc->save(sl->mem, blk, sizeof blk));
                    nb = nb > sizeof blk ? 0 : nb;
                } else if (!sl->mem && sl->nblk)
                    memcpy(blk, sl->blk, nb = sl->nblk);
                if (nb && CFG_LINE) {
                    static const char hx[] = "0123456789abcdef";
                    n += snprintf(CB, CR, "z %u ", s);
                    for (i = 0; i < nb; i++, n += 2)
                        if (n + 2 < size)
                            buf[n] = hx[blk[i] >> 4], buf[n + 1] = hx[blk[i] & 15];
                    if (n < size)
                        buf[n] = '\n';
                    n++;
                    if (n < size)
                        buf[n] = 0;
                }
            }
        }
        for (s = 0; s < MOD_SOURCES; s++) { /* "Q t i F path" / "Q t i P num": its samples (samples.h) */
            char q[96];
            if (smp_text(t, s, q, sizeof q) > 0 && CFG_LINE)
                n += snprintf(CB, CR, "%s\n", q);
        }
    }
    track_use(focus_track);
    if (total)
        *total = line;
    return n;
#undef CB
#undef CR
}

static int cfg_write_text(const char *path, const char *buf, unsigned n);
/* A block for a song's text being written: the room there is (CFG_MAX at most); text_fit() then
 * trims it to what was written, or frees it and says 0 when that did not fit (texts.h). */
static char *text_for_writing(unsigned *size)
{
    uint32_t r = text_room();
    *size = r < CFG_MAX + 1 ? r : CFG_MAX + 1;
    return *size > 64 ? text_alloc(*size) : 0;
}
static int text_fit(char *t, unsigned size, unsigned n)
{
    if (!t || n >= size) {
        text_free(t);
        return 0;
    }
    text_trim(t, n + 1);
    return 1;
}
static int cfg_write(const char *path, int with_patch)
{
    unsigned size, n;
    char *buf = text_for_writing(&size);
    int ok;
    n = buf ? cfg_text(buf, size, with_patch, 0, ~0u, 0, 1) : 0;
    if (!text_fit(buf, size, n))
        return 0;                           /* (no room for its text: the caller says not written) */
    ok = cfg_write_text(path, buf, n);
    text_free(buf);
    return ok;
}
static int cfg_write_text(const char *path, const char *buf, unsigned n)
{
    FIL f;
    UINT w;
    int ok;
    audio_silence();
    disk_busy++;
    home_dirs();                            /* (a new folder: its DATA/ first) */
    ok = f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
    if (ok) {
        ok = f_write(&f, buf, n, &w) == FR_OK && w == n;
        ok = f_close(&f) == FR_OK && ok;
    }
    disk_busy--;
    return ok;
}

/* Keep the unsaved work, on the disk within seconds and without a gap: RECOVER.CFG is a file
 * of fixed size made once (REC_FILE), and in it two records on whole flash sectors of their own
 * (REC_HALF each), written in place a step a block (flashbg.h) while the audio goes on, the
 * older one each time: a power cut while one is written leaves the other. A record is a line
 * "#REC seq len sum" and the song's text (len bytes, sum its FNV-1a), then 0xFF; len 0 says
 * nothing is unsaved. The text is the crash copy's (snap_step: taken a line at a time where a
 * block has room), each time one is whole and the song has changes; and the song's own when
 * another is loaded; and a song KEEP saved while playing, till its file is written at the stop.
 * A song too big for a record (288 KB) waits, as before, for a stop, and then is written as plain
 * text (220 ms of silence): RECOVER.CFG of any other size is read that way. */
static const char *cfg_from;                /* (below, at cfg_load) */
static unsigned cfg_from_n, back_due;
static uint32_t block_pct;
#define REC_HALF        (72u * FLASH_SECTOR)    /* 288 KB: a five-track song is 10 KB and more, about 200 with
                                                 * seq on each and every state full (8 KB held none of the
                                                 * user's, 2026-11-21); whole sectors, and 9 of flashbg's
                                                 * 32 KB jobs; only the blocks the text fills are written */
#define REC_FILE        (2u * REC_HALF)
#define REC_OLD_FILE    (16u * 1024)            /* the files before: two records of 8 KB, */
#define REC_OLD_HALF    (2u * FLASH_SECTOR)
#define REC_PREV_FILE   (256u * 1024)           /* then of 128 KB (2026-11-21) */
#define REC_PREV_HALF   (32u * FLASH_SECTOR)
#define REC_HEAD        32                  /* "#REC ssssssss llllll ssssssss" and room */
static char *rec_text;                      /* a block (texts.h), kept while rec_n holds a text */
static unsigned rec_n, rec_cap;             /* rec_n: too big for a record, held for the stop */
/* rec_text with room for n bytes (what it held is gone, as it was overwritten before), or 0 */
static char *rec_room(unsigned n)
{
    if (rec_text && rec_cap >= n)
        return rec_text;
    text_free(rec_text), rec_n = 0, rec_cap = 0;
    if ((rec_text = text_alloc(n)))
        rec_cap = n;
    return rec_text;
}
static void rec_done(void)                  /* used: its room back, unless it holds a text for the stop */
{
    if (!rec_n)
        text_free(rec_text), rec_text = 0, rec_cap = 0;
}
static uint8_t rec_img[REC_HALF] NOINIT;    /* the record being written */
static uint8_t rec_next[REC_HALF] NOINIT;   /* the one after it, waiting */
static uint32_t rec_addr[2];                /* the records' flash addresses (0: no file yet) */
static uint32_t rec_seq[2];                 /* what each holds (0: nothing valid) */
static unsigned rec_off[2];                 /* and where in the file */
static uint32_t rec_blk[2][REC_HALF / 512]; /* and each 512 bytes' flash address */
static unsigned rec_busy, rec_waiting, rec_writes, rec_fails;
static unsigned rec_need, rec_at;           /* the blocks the waiting record fills; the next to write */
static uint32_t rec_sum_last;               /* the text last queued (not again unchanged) */

static uint32_t rec_sum(const char *p, unsigned n)
{
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ (uint8_t)*p++) * 16777619u;
    return h;
}

/* A record of text (n 0: nothing unsaved) to write next; 0 if it can't be one. */
static int rec_queue(const char *text, unsigned n)
{
    char head[REC_HEAD + 1];
    if (!rec_addr[0] || n > REC_HALF - REC_HEAD)
        return 0;
    rec_need = (REC_HEAD + n + 1 + 511) / 512;  /* (the text, then an 0xFF) */
    memset(rec_next, 0xFF, rec_need * 512);
    memset(head, ' ', sizeof head);         /* (a line a computer can read: spaces to its end) */
    head[snprintf(head, sizeof head, "#REC %08x %06u %08x", 0u, n, (unsigned)rec_sum(text, n))] = ' ';
    memcpy(rec_next, head, REC_HEAD - 1), rec_next[REC_HEAD - 1] = '\n';
    memcpy(rec_next + REC_HEAD, text, n);
    rec_waiting = 1, rec_sum_last = n ? rec_sum(text, n) : 0;
    return 1;
}

/* One step of the writing, once a block (and only where the block has room while playing).
 * A song cued, or going back, waits for none to start: its file is read at the grid. */
static unsigned cue_later;                 /* waiting for an erase to end: a read */
static void cue_read(unsigned n);
static void cue_step(void);
static void deck_build_tick(void);
static void rec_step(void)
{
    cue_step();
    deck_build_tick();                      /* a song behind: a piece (build.h) */
    smp_step();                             /* a sample loading: a few pieces (samples.h) */
    prv_step();                             /* a WAV previewed: a few pieces (source.h) */
    chop_step();                            /* the chop: its source played out, its words (source.h) */
    if (!spiflash_inflight && cue_later) {  /* the read that waited for the flash, now */
        cue_later = 0;
        if (song_due && !back_due)
            cue_read(song_due);
    }
    if (set_busy) {                         /* SET.CFG's block, first (one sector) */
        int r;
        if (ui.running && block_pct >= 70)
            return;
        if ((song_due || back_due || cue_later) && flashbg_erase_next())
            return;
        if ((r = flashbg_step()) > 0)
            return;
        set_busy = 0;
        if (r < 0)
            set_blk = 0, settings_due = ui.now + UI_RATE * 2 + 1;  /* the plain way, at the stop */
        return;
    }
    if (idx_busy) {                         /* a block of the song index (one sector) */
        int r;
        if (ui.running && block_pct >= 70)
            return;
        if ((song_due || back_due || cue_later) && flashbg_erase_next())
            return;
        if ((r = flashbg_step()) > 0)
            return;
        idx_busy = 0;
        if (r < 0)
            idx_blk[0] = 0, idx_dirty = ~0ull;  /* the plain way, at the stop */
        return;
    }
    if (rec_busy) {
        int r;
        if (ui.running && block_pct >= 70)
            return;
        if ((song_due || back_due || cue_later) && flashbg_erase_next())
            return;                         /* a file is wanted: no erase until it is read */
        if ((r = flashbg_step()) > 0)
            return;
        if (r == 0 && rec_at < rec_need) {  /* the next 64 blocks of it */
            unsigned k = rec_need - rec_at < FLASHBG_MAX ? rec_need - rec_at : FLASHBG_MAX;
            if (flashbg_start(rec_blk[rec_busy - 1] + rec_at, rec_img + rec_at * 512, k)) {
                rec_at += k;
                return;
            }
            r = -1;
        }
        if (r == 0)
            rec_seq[rec_busy - 1] = rec_seq[rec_busy & 1] + 1, rec_writes++;
        else
            rec_seq[rec_busy - 1] = 0, rec_fails++, snprintf(status, sizeof status, "unsaved work: not kept");
        rec_busy = 0;
        return;
    }
    if (!rec_waiting || msc.mounted || disk_busy || song_due || back_due || fbg.phase)
        return;
    {                                       /* into the older (or empty) one, its number next */
        unsigned h = rec_seq[0] <= rec_seq[1] ? 0 : 1;
        char head[12];
        unsigned k = rec_need < FLASHBG_MAX ? rec_need : FLASHBG_MAX;
        memcpy(rec_img, rec_next, rec_need * 512);
        snprintf(head, sizeof head, "%08x", (unsigned)(rec_seq[h ^ 1] + 1));
        memcpy(rec_img + 5, head, 8);
        rec_waiting = 0;
        if (flashbg_start(rec_blk[h], rec_img, k))  /* (a torn one fails its sum: the other stands) */
            rec_busy = h + 1, rec_seq[h] = 0, rec_at = k;   /* (nothing valid there until done) */
    }
}

/* Record h whole: its text into buf (size at least REC_HALF), its length; -1 if it isn't
 * one (torn by a power cut: its sum), *seq its number. */
static int rec_check(unsigned h, char *buf, uint32_t *seq)
{
    FIL f;
    UINT k = 0;
    unsigned sq, n, sum;
    char head[REC_HEAD + 1];
    int r = -1;
    if (!rec_addr[h] || f_open(&f, RECOVER_PATH, FA_READ) != FR_OK)
        return -1;
    f_lseek(&f, rec_off[h]);
    if (f_read(&f, head, REC_HEAD, &k) == FR_OK && k == REC_HEAD) {
        head[REC_HEAD] = 0;
        if (sscanf(head, "#REC %x %u %x", &sq, &n, &sum) == 3 && n <= REC_HALF - REC_HEAD
                && f_read(&f, buf, n, &k) == FR_OK && k == n && rec_sum(buf, n) == sum)
            r = (int)n, *seq = sq;
    }
    f_close(&f);
    return r;
}

/* The newest whole record's text into buf (REC_HALF at least); its length, or -1 if there is
 * none (0: nothing unsaved). */
static int rec_read(char *buf, unsigned size)
{
    unsigned h = rec_seq[0] >= rec_seq[1] ? 0 : 1, i;
    for (i = 0; i < 2; i++, h ^= 1) {
        uint32_t sq;
        int n;
        if (rec_seq[h] && (n = rec_check(h, buf, &sq)) >= 0) {
            if ((unsigned)n < size)
                buf[n] = 0;                 /* (a text: strstr reads it) */
            return n;
        }
    }
    return -1;
}

/* An older RECOVER.CFG of two records of `half` bytes, read whole into buf: the newer whole
 * one's text moved to its start, its length (0: none) */
static int rec_old(char *buf, unsigned half)
{
    unsigned h, best = 0, sq, n, sum, from = 0, len = 0;
    for (h = 0; h < 2; h++) {
        const char *r = buf + h * half;
        if (sscanf(r, "#REC %x %u %x", &sq, &n, &sum) == 3 && n <= half - REC_HEAD
            && rec_sum(r + REC_HEAD, n) == sum && sq >= best)
            best = sq, from = h * half + REC_HEAD, len = n;
    }
    memmove(buf, buf + from, len);
    return (int)len;
}

/* At the start: RECOVER.CFG as two records (made so, from an older plain one if that is
 * there: its text then the first record; the plain one stays until the new file is whole),
 * where their blocks are and what they hold. */
#define REC_NEW         p_recnew
static void rec_setup(void)
{
    FIL f;
    UINT k = 0;
    unsigned i, h;
    int old = -1;
    FILINFO fi;
    rec_addr[0] = rec_addr[1] = 0, rec_seq[0] = rec_seq[1] = 0;
    if (msc.mounted || !home_internal())    /* (on a stick: the plain way; its sectors aren't the flash's) */
        return;
    if (f_stat(RECOVER_PATH, &fi) != FR_OK || fi.fsize != REC_FILE) {
        if (f_stat(RECOVER_PATH, &fi) == FR_OK && f_open(&f, RECOVER_PATH, FA_READ) == FR_OK) {
            if (fi.fsize < CFG_MAX && rec_room((unsigned)fi.fsize + 1) && f_read(&f, rec_text, rec_cap, &k) == FR_OK
                    && k < rec_cap)
                old = (int)k;               /* plain text: kept */
            f_close(&f);
            if (old >= 0 && (fi.fsize == REC_OLD_FILE || fi.fsize == REC_PREV_FILE) && !strncmp(rec_text, "#REC ", 5))
                old = rec_old(rec_text, fi.fsize == REC_OLD_FILE ? REC_OLD_HALF : REC_PREV_HALF);
                                            /* the smaller records': the newer whole one's text */
            if (old < 0)
                return;                     /* (unreadable: left as it is) */
        }
        memset(rec_img, 0xFF, sizeof rec_img);  /* the new file, 0xFF throughout */
        home_dirs();
        if (f_open(&f, REC_NEW, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
            return;
        for (i = 0; i < REC_FILE; i += k)
            if (f_write(&f, rec_img, sizeof rec_img, &k) != FR_OK || k != sizeof rec_img)
                break;
        f_close(&f);
        if (i < REC_FILE) {                 /* no room: the plain way, as before */
            f_unlink(REC_NEW);
            return;
        }
        f_unlink(RECOVER_PATH);
        if (f_rename(REC_NEW, RECOVER_PATH) != FR_OK)
            return;
    }
    if (f_open(&f, RECOVER_PATH, FA_READ) != FR_OK)
        return;
    for (i = 0; i < REC_FILE / 512; i++) {  /* each 512 bytes' block on the disk, where it is */
        f_lseek(&f, i * 512 + 1);
        rec_blk[i / (REC_HALF / 512)][i % (REC_HALF / 512)] = FFDISK_INTERNAL + f.sect * 512;
    }
    f_close(&f);
    for (h = 0; h < 2; h++)
        rec_addr[h] = rec_blk[h][0], rec_off[h] = h * REC_HALF;
    for (h = 0; h < 2; h++) {               /* what each holds, whole (rec_img: room) */
        uint32_t sq = 0;
        if (rec_check(h, (char *)rec_img, &sq) >= 0)
            rec_seq[h] = sq;
    }
    if (old > 0 && rec_queue(rec_text, (unsigned)old)) {   /* the plain one's text: written now */
        rec_step();
        flashbg_finish();
        rec_step();
    }
    rec_done();
}

/* The unsaved work's text (as it is when a song is left; the crash copy's otherwise) to keep. */
static void recover_write(void)
{
    if (!song_dirty || disk_busy || msc.mounted)
        return;
    unsigned size, n;
    char *t;
    rec_n = 0, rec_done();
    t = text_for_writing(&size);
    n = t ? cfg_text(t, size, 1, 0, ~0u, 0, 0) : 0;
    if (!text_fit(t, size, n)) {
        snprintf(status, sizeof status, "unsaved work: no room for text");
        return;
    }
    rec_text = t, rec_cap = n + 1, rec_n = n;
    if (rec_queue(rec_text, rec_n))
        rec_n = 0, rec_done();              /* else too big: held for the stop */
}
/* A too big one, the plain way: only when stopped and quiet (silence). */
static void recover_flush(void)
{
    if (!rec_n || disk_busy || msc.mounted)
        return;
    pass_stall = 1;
    if (!cfg_write_text(RECOVER_PATH, rec_text, rec_n)) {
        f_unlink(RECOVER_PATH);
        snprintf(status, sizeof status, "unsaved work: no room to keep it");
    }
    rec_addr[0] = rec_addr[1] = 0;          /* (plain now: records again at the next start) */
    rec_n = 0, rec_done();
}
/* Nothing unsaved (SAVE, or dropped): a record that says so; no file left plain. */
static void recover_clear(void)
{
    rec_n = 0, rec_sum_last = 0, rec_done();
    if (!rec_queue("", 0))
        f_unlink(RECOVER_PATH);
}
/* Leaving or powering off: what is written, now. */
static void keep_flush(void);
static void recover_final(void)
{
    keep_flush();
    if (rec_busy)
        flashbg_finish(), rec_step();
    recover_write();
    if (rec_waiting)
        rec_step(), flashbg_finish(), rec_step();
    recover_flush();
}

/* What was kept, back as the song being worked on (OK, when offered). */
static int cfg_load(const char *path);
static void set_tempo(float bpm);
static void recover_load(void)
{
    int n;
    n = rec_addr[0] ? rec_room(REC_HALF + 1) ? rec_read(rec_text, rec_cap) : -1 : 0;
    if (rec_addr[0] && n <= 0) {
        rec_done();
        return;
    }
    if (n > 0)
        cfg_from = rec_text, cfg_from_n = (unsigned)n;
    n = cfg_load(RECOVER_PATH);
    rec_done();                             /* (cfg_load took its copy) */
    if (!n)
        return;
    key_land();
    reload_all();
    set_tempo(mix[X_TEMPO]);
    song_edit();
    snprintf(status, sizeof status, "unsaved work restored: KEEP saves");
}

/* A name from a line: printable, up to its end, NAME_LEN - 1 at most. */
static void name_take(char *to, const char *p)
{
    unsigned i;
    for (i = 0; i < NAME_LEN - 1 && p[i] >= ' ' && p[i] <= '~'; i++)
        to[i] = p[i];
    to[i] = 0;
}

/* Which songs are on the disk, known at start and after the computer has written: looking
 * one up on the flash stalls the audio, and MEMORY -/+ does that on each click, in play. */
static uint8_t song_on[SONG_MAX];
static int patch_exists(unsigned n) { return n < SONG_MAX && song_on[n]; }

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Block b of the index, as the table is now, into d. */
static void idx_fill(unsigned b, uint8_t *d)
{
    unsigned i, n, count = 0;
    memset(d, 0, 512);
    if (!b) {
        for (n = 1; n < SONG_MAX; n++)
            count += song_id[n] != 0;
        memcpy(d, "SIDX", 4), put32(d + 4, song_clock), put32(d + 8, count);
        return;
    }
    for (i = 0; i < 512 / IDX_REC; i++) {
        uint8_t *r = d + i * IDX_REC;
        n = (b - 1) * (512 / IDX_REC) + i;
        if (n >= SONG_MAX || !song_id[n])
            continue;
        put32(r, song_id[n]), put32(r + 4, song_ld[n]), put32(r + 8, song_sv[n]);
        memcpy(r + 12, song_names[n], NAME_LEN);
    }
}

/* The index from the disk into the table: 1 if it was whole, else the table empty. */
static int idx_read(void)
{
    FIL f;
    UINT got = 0;
    unsigned n;
    memset(song_id, 0, sizeof song_id), memset(song_ld, 0, sizeof song_ld), memset(song_sv, 0, sizeof song_sv);
    memset(song_names, 0, sizeof song_names), song_clock = 0;
    if (f_open(&f, SONGS_IDX, FA_READ) != FR_OK)
        return 0;
    if (f_size(&f) != IDX_SIZE || f_read(&f, idx_img, IDX_SIZE, &got) != FR_OK)
        got = 0;
    f_close(&f);
    if (got != IDX_SIZE || memcmp(idx_img, "SIDX", 4))
        return 0;
    song_clock = get32(idx_img + 4);
    for (n = 1; n < SONG_MAX; n++) {
        const uint8_t *r = idx_img + 512 + n * IDX_REC;
        song_id[n] = get32(r), song_ld[n] = get32(r + 4), song_sv[n] = get32(r + 8);
        memcpy(song_names[n], r + 12, NAME_LEN), song_names[n][NAME_LEN - 1] = 0;
    }
    return 1;
}

/* Where each block of the index is on the flash, for writing it in place (on a stick, or with
 * the computer holding the disk: none, the plain way). */
static void idx_setup(void)
{
    FIL f;
    unsigned i;
    memset(idx_blk, 0, sizeof idx_blk);
    if (msc.mounted || !home_internal() || f_open(&f, SONGS_IDX, FA_READ) != FR_OK)
        return;
    if (f_size(&f) == IDX_SIZE)
        for (i = 0; i < IDX_BLOCKS; i++) {
            f_lseek(&f, i * 512 + 1);
            idx_blk[i] = FFDISK_INTERNAL + f.sect * 512;
        }
    f_close(&f);
}

/* The whole index, the plain way: a silence (at the start, at a stop). 1 written. */
static int idx_save(void)
{
    FIL f;
    UINT w = 0;
    unsigned b;
    if (msc.mounted)
        return 0;
    if (idx_busy)
        flashbg_finish(), idx_busy = 0;
    for (b = 0; b < IDX_BLOCKS; b++)
        idx_fill(b, idx_img + b * 512);
    audio_silence();
    disk_busy++;
    home_dirs();
    if (f_open(&f, SONGS_IDX, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
        f_write(&f, idx_img, IDX_SIZE, &w);
        f_close(&f);
    }
    disk_busy--;
    if (w != IDX_SIZE)
        return 0;
    idx_dirty = 0;
    idx_setup();
    return 1;
}

/* The changed blocks, one at a time, in place while the music plays (rec_step steps it); with
 * no place known, the plain way at the stop. */
static uint8_t idx_one[512];
static void idx_write(void)
{
    unsigned b;
    if (!idx_dirty || msc.mounted || disk_busy || set_busy || idx_busy || rec_busy || fbg.phase)
        return;
    if (!idx_blk[0]) {
        if (!ui.running)
            idx_save();
        return;
    }
    for (b = 0; b < IDX_BLOCKS && !(idx_dirty >> b & 1); b++)
        ;
    idx_fill(b, idx_one);
    if (!flashbg_start(&idx_blk[b], idx_one, 1))
        return;
    idx_dirty &= ~(1ull << b), idx_busy = 1;
}

/* A song file's name, from its "N" line after "F 2". */
static void song_file_name(const char *path, char *name)
{
    FIL f;
    char b[NAME_LEN + 8];
    UINT got = 0;
    name[0] = 0;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return;
    if (f_read(&f, b, sizeof b - 1, &got) != FR_OK)
        got = 0;
    f_close(&f);
    b[got] = 0;
    if (!strncmp(b, SONG_FORMAT "N ", sizeof SONG_FORMAT + 1))
        name_take(name, b + sizeof SONG_FORMAT + 1);
}

static unsigned slot_free(void)             /* the first slot without a song, 0 none */
{
    unsigned n;
    for (n = 1; n < SONG_MAX && song_id[n]; n++)
        ;
    return n < SONG_MAX ? n : 0;
}

/* Names alike, letters' case aside. */
static int name_same(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if ((*a | 32) != (*b | 32))
            return 0;
    return !*a && !*b;
}

/* A song as the screen calls it: the one loaded by its name as now, another by its name as saved;
 * a song with no name yet "new". Its short form (names.h) where room is short. */
static const char *song_called(unsigned n)
{
    const char *s = n == patch ? song_name : n < SONG_MAX ? song_names[n] : "";
    return s[0] ? s : "new";
}
static const char *song_short(unsigned n)   /* (two buffers: two in one message) */
{
    static char b[2][8];
    static unsigned w;
    w ^= 1;
    name_short(n == patch ? song_name : n < SONG_MAX ? song_names[n] : "", b[w]);
    return b[w];
}

/* Names in the alphabet's order, case aside: <0, 0, >0. */
static int name_cmp(const char *a, const char *b)
{
    for (; *a && (*a | 32) == (*b | 32); a++, b++)
        ;
    return (*a | 32) - (*b | 32);
}

/* The song list's order, MIX's list "order" (docs/design/2026-11-25-song-names-design.md):
 * last loaded (the default), last saved, created, the newest first in each; or by name. 1 if song a
 * comes before song b. The slot breaks ties, so the order is total. */
static int song_before(unsigned a, unsigned b)
{
    int c;
    switch ((unsigned)(mix[X_ORDER] + 0.5f)) {
    case 1:  if (song_sv[a] != song_sv[b]) return song_sv[a] > song_sv[b]; break;
    case 2:  if (song_id[a] != song_id[b]) return song_id[a] > song_id[b]; break;
    case 3:  if ((c = name_cmp(song_names[a], song_names[b])) != 0) return c < 0; break;
    default: if (song_ld[a] != song_ld[b]) return song_ld[a] > song_ld[b]; break;
    }
    return a < b;
}

/* The song after slot n in the list's order (d > 0), or before it; 0 is "a new song", between the
 * list's ends. n 0 (or a song not saved): from there. */
static int song_in(unsigned k, int trash)  /* in the list (0) or in the trash (1) */
{
    return trash ? k < SONG_MAX && song_tr[k] && !song_gone[k] : patch_exists(k);
}
static unsigned song_walk(unsigned n, int d, int trash)
{
    unsigned k, best = 0;
    if (n && !song_in(n, trash))
        n = 0;
    for (k = 1; k < SONG_MAX; k++) {
        if (!song_in(k, trash) || k == n)
            continue;
        if (d > 0 ? n && !song_before(n, k) : n && !song_before(k, n))
            continue;                       /* (on the wrong side of n) */
        if (!best || (d > 0 ? song_before(k, best) : song_before(best, k)))
            best = k;
    }
    return best;
}
static unsigned song_next(unsigned n, int d) { return song_walk(n, d, 0); }
static unsigned trash_count(void)
{
    unsigned k, c = 0;
    for (k = 1; k < SONG_MAX; k++)
        c += song_in(k, 1);
    return c;
}

/* The trash's files where the songs are (at the stop, the disk Shuttle's): a move a rename, a
 * song gone for good deleted and its slot freed (and out of its lists: lists_flush). */
static void lists_touch(unsigned n);
static void songs_move(void)
{
    unsigned n, quiet = 0;
    char from[PATH_LEN], to[PATH_LEN];
    if (msc.mounted || disk_busy)
        return;
    songs_moving = 0;
    for (n = 1; n < SONG_MAX; n++) {
        if (!song_id[n] || (!song_gone[n] && song_tr[n] == song_ft[n]))
            continue;
        if (!quiet++)
            audio_silence(), disk_busy++, home_dirs(), f_mkdir(p_trash);
        patch_path(from, n);
        if (song_gone[n]) {
            lists_touch(n);
            f_unlink(from);
            strcpy(from + strlen(from) - 3, "UNS"), f_unlink(from);  /* (its unsaved work too) */
            song_id[n] = song_ld[n] = song_sv[n] = 0, song_names[n][0] = 0;
            song_tr[n] = song_ft[n] = song_gone[n] = song_on[n] = 0;
            idx_touch(n);
            continue;
        }
        song_ft[n] ^= 1;
        patch_path(to, n);
        if (f_rename(from, to) != FR_OK)
            song_ft[n] ^= 1;                /* (as it was: tried again at the next stop) */
        else {                              /* its unsaved work goes with it */
            strcpy(from + strlen(from) - 3, "UNS"), strcpy(to + strlen(to) - 3, "UNS");
            f_rename(from, to);
        }
    }
    if (quiet)
        disk_busy--;
}

/* The song lists (the user, 2026-11-27; docs/design/2026-11-27-song-lists-design.md):
 * 22, A to V, a white key each from the lowest. A list is ordered (the order added, moved with KEEP +
 * TYPE) and a song may be in many: a meaningless tag to filter by, and a set when played in order.
 * DATA/LISTS/X.CFG, a song a line by its name ("Faded Wire") or short form ("FaWi"), # to the line's
 * end a comment; a line of numbers is slots, as songs before ids had. Held by id, so a rename moves
 * with the song and a song gone for good resolves to none; written as names, only stopped (the
 * flash's writes stop the sound): a change made playing waits for the stop. The unit writes the
 * names it holds, so a comment in a list it changes is lost. SETLIST.CFG, the one list before,
 * becomes A at the first start. */
#define LIST_MAX        64
static uint32_t lists[NLISTS][LIST_MAX];
static unsigned list_len[NLISTS];
static uint32_t lists_dirty;                /* the lists to write, a bit each (lists_flush) */
static uint32_t lists_gen;                  /* a change to any list (the rows on screen: songs_view) */
static unsigned list_misses[NLISTS];        /* lines that matched no song (said at the load, and in) */
static char list_extra[NLISTS][128];        /* those lines, written back after the songs: a line for a
                                             * song not there now (or a typo to fix) is the user's */
static char list_miss[NAME_LEN + 16];
static char list_title[NLISTS][24];         /* a list's name: its file's `# title: Friday gig` line (the
                                             * review 2026-11-27); written back first */
static int list_view = -1, list_cur;        /* the song list shown: all (-1) or a list; its line */
static int list_detour;                     /* the song heard is not list_run's list_at: it waits */
static int list_pick = -1, list_pick_at;    /* the list and place the song OK took came from */
static unsigned list_pick_song;
static void list_path(char *s, unsigned l) { snprintf(s, PATH_LEN, "%s/%c.CFG", p_lists, 'A' + l); }
/* A song in a list: its slot (in the trash too), 0 if it is gone. */
static unsigned list_slot(uint32_t id)
{
    unsigned s;
    if (id)
        for (s = 1; s < SONG_MAX; s++)
            if (song_id[s] == id && !song_gone[s] && (song_on[s] || song_tr[s]))
                return s;
    return 0;
}
static int list_find(unsigned l, unsigned n)    /* song n's first place in list l, -1 none */
{
    unsigned i;
    if (l >= NLISTS || !n || n >= SONG_MAX || !song_id[n])
        return -1;
    for (i = 0; i < list_len[l]; i++)
        if (lists[l][i] == song_id[n])
            return (int)i;
    return -1;
}
static const char *list_nth(unsigned i)     /* 1st, 2nd, 3rd, 4th .. (a place, said) */
{
    static char b[8];
    unsigned t = i % 100;
    snprintf(b, sizeof b, "%u%s", i, t / 10 == 1 ? "th" : t % 10 == 1 ? "st" : t % 10 == 2 ? "nd" : t % 10 == 3 ? "rd" : "th");
    return b;
}
static void lists_touch(unsigned n)         /* song n renamed or gone: its lists written again */
{
    unsigned l;
    for (l = 0; l < NLISTS; l++)
        if (list_find(l, n) >= 0)
            lists_dirty |= 1u << l;
}
/* 0 added, 1 there already, -1 full, -2 not a saved song. Never takes one out: a second press
 * while scrolling and pressing must not drop a song from a set (the user, 2026-11-27). */
static int list_add(unsigned l, unsigned n)
{
    if (l >= NLISTS || !patch_exists(n) || !song_id[n])
        return -2;
    if (list_find(l, n) >= 0)
        return 1;
    if (list_len[l] >= LIST_MAX)
        return -1;
    lists[l][list_len[l]++] = song_id[n], lists_dirty |= 1u << l, lists_gen++;
    return 0;
}
/* Place i out of list l; the places after it close up. The set's place and the list's line follow:
 * the song heard cut out of its list is a detour from then; the line stays on a place there is. */
static void list_cut(unsigned l, unsigned i)
{
    unsigned k;
    for (k = i; k + 1 < list_len[l]; k++)
        lists[l][k] = lists[l][k + 1];
    list_len[l]--, lists_dirty |= 1u << l, lists_gen++;
    if (list_run == (int)l && (int)i <= list_at) {
        if ((int)i == list_at)
            list_detour = 1;
        list_at--;
    }
    if (list_view == (int)l) {
        if ((int)i < list_cur)
            list_cur--;
        if (list_cur >= (int)list_len[l])
            list_cur = list_len[l] ? (int)list_len[l] - 1 : 0;
        if (!list_len[l])
            list_view = -1;
    }
}
static int list_drop(unsigned l, unsigned n)    /* 0 out, -1 not in it */
{
    int i = list_find(l, n);
    if (i < 0)
        return -1;
    list_cut(l, (unsigned)i);
    return 0;
}
/* Place i of list l a place on (d > 0) or back: its new place. The set's place goes with the song. */
static int list_move(unsigned l, int i, int d)
{
    int j = i + (d > 0 ? 1 : -1);
    uint32_t t;
    if (l >= NLISTS || i < 0 || i >= (int)list_len[l] || j < 0 || j >= (int)list_len[l])
        return i;
    t = lists[l][i], lists[l][i] = lists[l][j], lists[l][j] = t, lists_dirty |= 1u << l, lists_gen++;
    if (list_run == (int)l)
        list_at = list_at == i ? j : list_at == j ? i : list_at;
    return j;
}
static const char *lists_of(unsigned n, char *b)    /* the letters of the lists song n is in: "ACF" */
{
    unsigned l, k = 0;
    for (l = 0; l < NLISTS; l++)
        if (list_find(l, n) >= 0)
            b[k++] = (char)('A' + l);
    b[k] = 0;
    return b;
}
static void list_line(unsigned l, char *s)
{
    char *e = s + strlen(s), *p, sh[8];
    unsigned n, v = 0, in = 0, digits = 1;
    while (*s == ' ' || *s == '\t')
        s++;
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'))
        *--e = 0;
    if (!*s)
        return;
    for (p = s; *p; p++)
        digits &= (*p >= '0' && *p <= '9') || *p == ' ' || *p == '\t';
    if (digits) {
        for (p = s;; p++) {
            if (*p >= '0' && *p <= '9')
                v = 10 * v + (unsigned)(*p - '0'), in = 1;
            else {
                if (in && v >= 1 && v < SONG_MAX && song_id[v] && list_len[l] < LIST_MAX)
                    lists[l][list_len[l]++] = song_id[v];
                v = in = 0;
                if (!*p)
                    break;
            }
        }
        return;
    }
    for (n = 1; n < SONG_MAX; n++) {        /* (a thrown song too: it keeps its place, skipped) */
        if (!song_id[n] || song_gone[n] || (!song_on[n] && !song_tr[n]))
            continue;
        name_short(song_names[n], sh);
        if (name_same(song_names[n], s) || name_same(sh, s))
            break;
    }
    if (n < SONG_MAX && list_len[l] < LIST_MAX)
        lists[l][list_len[l]++] = song_id[n];
    else if (n >= SONG_MAX) {
        size_t e = strlen(list_extra[l]);
        if (e + strlen(s) + 2 < sizeof list_extra[l])
            snprintf(list_extra[l] + e, sizeof list_extra[l] - e, "%s\n", s);
        if (!list_misses[l]++ && !list_miss[0])
            snprintf(list_miss, sizeof list_miss, "list %c: \"%.20s\"", 'A' + l, s);
    }
}
static void lists_load(void)
{
    static char buf[2048];
    char path[PATH_LEN];
    FILINFO fi;
    FIL f;
    UINT n;
    unsigned l, i, k, at, more = 0;
    list_path(path, 0);
    if (f_stat(path, &fi) != FR_OK && f_stat(p_setlist, &fi) == FR_OK) {   /* the old set list: A */
        home_dirs(), f_mkdir(p_lists);
        f_rename(p_setlist, path);
    }
    uint32_t run_id = list_run >= 0 && list_at >= 0 && list_at < (int)list_len[list_run] ? lists[list_run][list_at] : 0;
    uint32_t view_id = list_view >= 0 && list_cur < (int)list_len[list_view] ? lists[list_view][list_cur] : 0;
    list_miss[0] = 0, lists_gen++;
    for (l = 0; l < NLISTS; l++) {
        if (lists_dirty >> l & 1)           /* changed, not written yet (playing, or the disk the
                                             * computer's): the change stands, the file waits */
            continue;
        list_len[l] = list_misses[l] = 0, list_extra[l][0] = list_title[l][0] = 0;
        list_path(path, l);
        if (f_open(&f, path, FA_READ) != FR_OK)
            continue;
        n = 0;
        if (f_read(&f, buf, sizeof buf - 1, &n) != FR_OK)
            n = 0;
        f_close(&f);
        buf[n] = 0;
        for (i = at = 0; i <= n; i++)
            if (i == n || buf[i] == '\n' || buf[i] == '#') {
                int note = i < n && buf[i] == '#';
                buf[i] = 0;
                list_line(l, buf + at);
                if (note) {                 /* the comment: to the line's end */
                    unsigned c = i + 1, k = 0;
                    while (c < n && buf[c] == ' ')
                        c++;
                    if (!strncmp(buf + c, "title", 5) && !list_title[l][0]) {   /* the list's name */
                        for (c += 5; c < n && (buf[c] == ':' || buf[c] == ' '); c++)
                            ;
                        while (c < n && buf[c] != '\n' && buf[c] != '\r' && k + 1 < sizeof list_title[l])
                            list_title[l][k++] = buf[c++];
                        while (k && list_title[l][k - 1] == ' ')
                            k--;
                        list_title[l][k] = 0;
                    }
                    while (i + 1 < n && buf[i + 1] != '\n')
                        i++;
                }
                at = i + 1;
            }
        more += list_misses[l];
    }
    if (list_run >= 0) {                    /* the set's place: its song's, as the file now has it */
        int i = list_at >= 0 && list_at < (int)list_len[list_run] && lists[list_run][list_at] == run_id ? list_at : -1;
        for (k = 0; i < 0 && run_id && k < list_len[list_run]; k++)
            if (lists[list_run][k] == run_id)
                i = (int)k;
        if (i >= 0)
            list_at = i;
        else if (run_id)                    /* the song heard is out of it now: a detour */
            list_at = list_at < (int)list_len[list_run] ? list_at - 1 : (int)list_len[list_run] - 1, list_detour = 1;
    }
    if (list_view >= 0) {                   /* the list's line: on its song, else the view goes */
        int i = list_cur < (int)list_len[list_view] && lists[list_view][list_cur] == view_id ? list_cur : -1;
        for (k = 0; i < 0 && view_id && k < list_len[list_view]; k++)
            if (lists[list_view][k] == view_id)
                i = (int)k;
        if (i >= 0)
            list_cur = i;
        else
            list_view = -1;
    }
    if (more)                               /* (it fell out of the set in silence: a rename, CUJ M7) */
        snprintf(status, sizeof status, "%s not found%s", list_miss, more > 1 ? " (and more)" : "");
}
/* The lists changed since: written, stopped (each a file of names; none left: the file goes). */
static void lists_flush(void)
{
    static char out[LIST_MAX * (NAME_LEN + 1) + sizeof list_extra[0] + 1];
    char path[PATH_LEN];
    unsigned l, i, s, o;
    FIL f;
    UINT w;
    if (!lists_dirty || ui.running || msc.mounted || disk_busy)
        return;
    home_dirs(), f_mkdir(p_lists);
    for (l = 0; l < NLISTS; l++) {
        if (!(lists_dirty >> l & 1))
            continue;
        o = 0;
        if (list_title[l][0] && list_len[l])
            o = (unsigned)snprintf(out, sizeof out, "# title: %s\n", list_title[l]);
        for (i = 0; i < list_len[l];) { /* a song gone for good: out of the list now */
            if (!(s = list_slot(lists[l][i]))) {
                list_cut(l, i);
                continue;
            }
            o += (unsigned)snprintf(out + o, sizeof out - o, "%s\n", song_names[s]);
            i++;
        }
        o += (unsigned)snprintf(out + o, sizeof out - o, "%s", list_extra[l]);
        list_path(path, l);
        if (!o)
            f_unlink(path);
        else if (f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK)
            f_write(&f, out, o, &w), f_close(&f);
    }
    lists_dirty = 0;
}
/* The set's next place after list_at with a song to load (one in the trash is passed), -1 none. */
static int list_next_at(void)
{
    int i;
    if (list_run < 0)
        return -1;
    for (i = list_at + 1; i < (int)list_len[list_run]; i++)
        if (patch_exists(list_slot(lists[list_run][i])))
            return i;
    return -1;
}
/* OK takes song n (loads it, or builds it behind): from which list. The list shown, on its line:
 * that list from there; else the set's next: the set goes on; else none (a detour, the user's "random
 * song": the same song may be in several lists). */
static void list_pick_set(unsigned n)
{
    int nx = list_next_at();
    list_pick = -1, list_pick_song = n;
    if (list_view >= 0 && list_cur < (int)list_len[list_view] && list_slot(lists[list_view][list_cur]) == n)
        list_pick = list_view, list_pick_at = list_cur;
    else if (nx >= 0 && list_slot(lists[list_run][nx]) == n)
        list_pick = list_run, list_pick_at = nx;
}
/* Song n came in. Picked from a list: that list runs from its place. The set's song again (BACK to
 * it, or the cut back): the detour ends where it was. Another song: a detour, the set waits (the
 * user, 2026-11-27: next goes on as if it had not been loaded). MEMORY at the set's next. quiet:
 * the status line left as it is (BACK says its own). */
static void list_land(unsigned n, int quiet)
{
    int nx;
    if (list_pick >= 0 && list_pick_song == n)
        list_run = list_pick, list_at = list_pick_at, list_detour = 0;
    else if (list_run >= 0 && list_at >= 0 && list_at < (int)list_len[list_run] && list_slot(lists[list_run][list_at]) == n)
        list_detour = 0;
    else if (list_run >= 0)
        list_detour = 1;
    list_pick = -1;
    if (list_run < 0)
        return;
    nx = list_next_at();
    list_next_song = nx >= 0 ? list_slot(lists[list_run][nx]) : 0;
    if (nx >= 0 && ui.list_keys) {          /* the song list on screen: MEMORY on the next (off it,
                                             * OK's other meanings come first: the review, A3) */
        patch_shown = list_next_song;
        if (list_view == list_run)          /* the list's line on the next: OK there takes it */
            list_cur = nx;
    }
    if (quiet)
        return;
    {
        char miss[24] = "";                 /* lines matching no song: said again here, where the set
                                             * is looked at (at the start a question may cover it) */
        if (list_misses[list_run])
            snprintf(miss, sizeof miss, " %u missing", list_misses[list_run]);
        if (nx >= 0) {                      /* the next by its name, or its short form where that is too long */
            snprintf(status, sizeof status, "list %c%d/%u%s%s next %s: OK", 'A' + list_run, list_at + 1, list_len[list_run],
                     list_detour ? "~" : "", miss, song_called(list_next_song));
            if (!status_fits(status))
                snprintf(status, sizeof status, "list %c%d/%u%s%s next %s: OK", 'A' + list_run, list_at + 1,
                         list_len[list_run], list_detour ? "~" : "", miss, song_short(list_next_song));
        } else
            snprintf(status, sizeof status, "list %c%d/%u%s%s: the last", 'A' + list_run, list_at + 1, list_len[list_run],
                     list_detour ? "~" : "", miss);
    }
    if (nx < 0 && !list_detour)             /* its last: the run ends (the user, 2026-11-27) */
        list_run = -1;
}

/* 8 hex digits: an id (0 if not). */
static uint32_t hex8(const char *s)
{
    uint32_t v = 0;
    unsigned i;
    for (i = 0; i < 8; i++) {
        char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9')
            v |= (uint32_t)(c - '0');
        else if ((c | 32) >= 'a' && (c | 32) <= 'f')
            v |= (uint32_t)((c | 32) - 'a' + 10);
        else
            return 0;
    }
    return v;
}

/* The songs on the disk: the index, checked against PATCH/'s files. A file the index doesn't
 * know goes in the first free slot (the index lost: all of them, each stamped with its id); a
 * slot whose file is gone is freed. Pnn.CFG, a song from before ids, is renamed to an id of its
 * own and takes slot nn (if it is free), its text as it was: so SHUTTLE.CFG's "P nn" and the set
 * list's numbers still find it. */
static void patch_scan(void)
{
    DIR d;
    FILINFO fi;
    unsigned n, nold = 0, i, j;
    uint8_t old[100];
    int whole = idx_dirty ? 1 : idx_read(); /* (changes not yet written: the table is newer) */
    uint32_t top = 0;
    char path[PATH_LEN], from[PATH_LEN];
    memset(song_on, 0, sizeof song_on);
    memset(song_tr, 0, sizeof song_tr), memset(song_ft, 0, sizeof song_ft), memset(song_gone, 0, sizeof song_gone);
    songs_moving = 0, trash_at = -1, trash_asked = 0;
    if (f_opendir(&d, p_trash) == FR_OK) {  /* the trash first: a file in both (a move cut short) is the list's */
        while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
            uint32_t id;
            if (strlen(fi.fname) != 12 || !name_same(fi.fname + 8, ".CFG") || !(id = hex8(fi.fname)))
                continue;
            for (n = 1; n < SONG_MAX && song_id[n] != id; n++)
                ;
            if (n == SONG_MAX) {
                if (!(n = slot_free()))
                    continue;
                song_id[n] = id, song_ld[n] = song_sv[n] = id;
                snprintf(path, sizeof path, "%s/%s", p_trash, fi.fname);
                song_file_name(path, song_names[n]);
                idx_touch(n);
            }
            song_tr[n] = song_ft[n] = 1;
            top = id > top ? id : top;
        }
        f_closedir(&d);
    }
    if (f_opendir(&d, p_patch) == FR_OK) {
        while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
            const char *nm = fi.fname;
            uint32_t id;
            if ((nm[0] | 32) == 'p' && nm[1] >= '0' && nm[1] <= '9' && nm[2] >= '0' && nm[2] <= '9'
                    && name_same(nm + 3, ".CFG") && nold < sizeof old) {
                old[nold++] = (uint8_t)((nm[1] - '0') * 10 + nm[2] - '0');
                continue;
            }
            if (strlen(nm) != 12 || !name_same(nm + 8, ".CFG") || !(id = hex8(nm)))
                continue;
            for (n = 1; n < SONG_MAX && song_id[n] != id; n++)
                ;
            if (n == SONG_MAX) {            /* not in the index: a free slot */
                if (!(n = slot_free()))
                    continue;
                song_id[n] = id, song_ld[n] = song_sv[n] = id;
                snprintf(path, sizeof path, "%s/%s", p_patch, nm);
                song_file_name(path, song_names[n]);
                idx_touch(n);
            }
            song_on[n] = 1, song_tr[n] = song_ft[n] = 0;
            top = id > top ? id : top;
            top = song_ld[n] > top ? song_ld[n] : top;
        }
        f_closedir(&d);
    }
    if (song_clock < top)                   /* (rebuilt: the counter past every id and stamp) */
        song_clock = top, idx_dirty |= 1;
    for (i = 1; i < nold; i++)              /* the old songs in their numbers' order */
        for (j = i; j > 0 && old[j - 1] > old[j]; j--) {
            uint8_t t = old[j];
            old[j] = old[j - 1], old[j - 1] = t;
        }
    for (i = 0; i < nold; i++) {
        uint32_t id;
        n = old[i] && (!song_id[old[i]] || !song_on[old[i]]) ? old[i] : slot_free();
        if (!n)
            break;
        id = song_tick();
        snprintf(from, sizeof from, "%s/P%02u.CFG", p_patch, old[i]);
        snprintf(path, sizeof path, "%s/%08X.CFG", p_patch, (unsigned)id);
        if (f_rename(from, path) != FR_OK)
            continue;
        song_id[n] = id, song_ld[n] = song_sv[n] = id, song_on[n] = 1;
        song_file_name(path, song_names[n]);
        idx_touch(n);
    }
    for (n = 1; n < SONG_MAX; n++)          /* a slot whose file is gone: free */
        if (song_id[n] && !song_on[n] && !song_tr[n]) {
            song_id[n] = song_ld[n] = song_sv[n] = 0, song_names[n][0] = 0;
            idx_touch(n);
        }
    if (!whole)
        idx_dirty = ~0ull;
    if (idx_dirty && !ui.running)
        idx_save();
    idx_setup();
    lists_load();
}

/* Shuttle's own settings (MIX from X_GLOBAL on), for every song: "R v v ...". "R" since
 * phase 5, when three settings went from the front of the line: an older file ("S") is not
 * read, so its values can't land one place off (its "type hint" on the disk's owner); the
 * defaults stay until a setting is turned. */
#define SET_PATH        p_set
static void settings_load_from(const char *path)
{
    char buf[192], *p = buf, *q;
    FIL f;
    UINT n;
    unsigned i;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return;
    if (f_read(&f, buf, sizeof buf - 1, &n) != FR_OK)
        n = 0;
    f_close(&f);
    buf[n] = 0;
    if (*p++ != 'R')
        return;
    for (i = X_GLOBAL; i < NMIX; i++, p = q) {
        float v = strtof(p, &q);
        if (q == p)
            break;
        if (v >= mix_params[i].min && v <= mix_params[i].max)
            mix[i] = v;
    }
}

/* SET.CFG is one 512-byte block, the text padded with spaces: a change is written in place
 * by flashbg.h a step a block while the audio goes on, as RECOVER.CFG's records are (a plain
 * file write silences the audio for a flash erase: 2 s after a send was turned, 2026-11-08).
 * The plain write stays for the disk's handover and for a disk where the block isn't found. */

static void settings_load(void) { settings_load_from(SET_PATH); }

static void settings_text(char *buf)
{
    unsigned i, n = 0;
    n += snprintf(buf + n, SET_SIZE - n, "R");
    for (i = X_GLOBAL; i < NMIX; i++)
        n += snprintf(buf + n, SET_SIZE - n, " %g", mix[i]);
    memset(buf + n, ' ', SET_SIZE - 1 - n);
    buf[SET_SIZE - 1] = '\n';
}

static void settings_find(void)             /* where the block is (after any plain write) */
{
    FILINFO fi;
    FIL f;
    set_blk = 0;
    if (msc.mounted || f_stat(SET_PATH, &fi) != FR_OK || fi.fsize != SET_SIZE
            || f_open(&f, SET_PATH, FA_READ) != FR_OK)
        return;
    if (home_internal() && f_lseek(&f, 1) == FR_OK && f.sect)    /* (a stick's: the plain way) */
        set_blk = FFDISK_INTERNAL + f.sect * 512;
    f_close(&f);
}

static int settings_save(void)              /* the plain way: a silence; 1 done or given up */
{
    static char buf[SET_SIZE];
    FIL f;
    UINT w;
    if (msc.mounted)                        /* the computer has the disk: later */
        return 0;
    if (set_busy)
        flashbg_finish(), set_busy = 0;     /* (its block is about to move) */
    settings_text(buf);
    audio_silence();
    disk_busy++;
    home_dirs();
    if (f_open(&f, SET_PATH, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) {
        disk_busy--;
        return 1;
    }
    f_write(&f, buf, SET_SIZE, &w);
    f_close(&f);
    disk_busy--;
    settings_find();
    return 1;
}

/* settings_due: in place, with no gap (0 started or done; 1 later). Playing with no block
 * found: at the stop, the plain way. */
static int settings_write(void)
{
    if (msc.mounted || disk_busy || set_busy || fbg.phase)
        return 1;
    if (!set_blk)
        return ui.running ? 1 : !settings_save();
    settings_text((char *)set_img);
    if (!flashbg_start(&set_blk, set_img, 1))
        return 1;
    set_busy = 1;
    return 0;
}

/* MIX disk / DISK from the computer (reload.h): who writes the USB disk. To the unit: the
 * computer sees no medium, SAVE works with the cable in. Kept in SET.CFG (written while
 * the unit has the disk: before giving it back, after taking it). 1 done, 0 refused. */

#endif
