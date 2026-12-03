/* Shuttle (main.c), the SOURCE page of a sample module (ABI 2.2, MOD_F_SAMPLES) and the chop flow
 * (docs/design/2026-11-22-sampler-design.md sections 3-5, 8, 9). Part of main.c: included
 * once, after samples.h, so it sees main.c's statics; not a separate unit.
 *
 * The page is the module's last, drawn by Shuttle as a list (as MIX's): TYPE moves between its
 * lines, encoder 1 sets the line's value, OK does the line. The chop, tempo, follow and fit lines
 * act on one source, src_n (encoder 1 on any of them; setting a source line makes it that one).
 * The module's table is read and written whole through its save and load (msdk/slices.h): Shuttle
 * has no call to choose a source in the module, and these are rare acts. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_SOURCE_H
#define SHUTTLE_SOURCE_H


enum { R_CHOP, R_TEMPO, R_FOLLOW, R_FIT, R_SRC, R_SAVE = R_SRC + MOD_SOURCES, R_LOAD, R_N };
static const char *const src_line_name[R_SRC] = { "chop", "tempo", "follow", "fit to song" };
static char src_text[R_N][2][SC_ROW];       /* the lines as drawn: name, value */
static unsigned src_row;                    /* the line TYPE is on */
static unsigned src_n;                      /* the source the chop, tempo, follow and fit lines act on */
static int src_cand = -1;                   /* a source line's choice being turned (smp_list), -1 none */
static unsigned src_cand_row;
static char src_cand_w[SC_ROW];             /* its word, found when turned (a draw reads no folder) */
static int chop_st;                         /* the chop: 0 none, 1 armed (no key yet), 2 cutting */
static unsigned chop_t, chop_src, chop_said;
static int src_hear = -1;                   /* the track whose source plays to tap its tempo, -1 none */

#define CHOP_BANNER     "chop: keys start, cut  NO: off"  /* (OK: end once it runs) */

/* The preview (the user, 2026-11-27, the review's 28): encoder 1 resting half a second on a WAV
 * of a source line plays its first two seconds once, at a quarter level, through the focused
 * track (its level, pan, sends). Read in pieces between blocks, as a sample loads (samples.h);
 * it plays as it comes in, the reading far ahead. Turning on, leaving the line or the page, or
 * OK, stops it. A pool sample (a loop held in RAM) is previewed the same way, read from the pool
 * as it plays (the user, round 3). */
#define PRV_FRAMES      (2 * 48000)
static int16_t prv_buf[2 * PRV_FRAMES] NOINIT;
static struct {
    int st;                                 /* 0 off, 1 waits for its rest, 2 reading and playing */
    int t;
    uint32_t due, left, have, at;           /* when it starts; bytes still to read; frames in, played */
    int pool;                               /* a pool sample's id + 1 (and its number), 0 a file */
    uint32_t num;
    char path[112];
    FIL f;
    struct wav_info w;
    struct wav_conv c;
} prv;
static void prv_stop(void)
{
    if (prv.st == 2 && !prv.pool)
        f_close(&prv.f);
    prv.st = 0;
}
static void prv_cue(unsigned t, const char *path)
{
    prv_stop();
    snprintf(prv.path, sizeof prv.path, "%s/%s", p_sroot, path);
    prv.st = 1, prv.t = (int)t, prv.due = ui.now + UI_RATE / 2, prv.pool = 0;
}
static void prv_cue_pool(unsigned t, int id)
{
    prv_stop();
    if (id < 0)
        return;
    prv.pool = id + 1, prv.num = pool.s[id].num;
    prv.st = 1, prv.t = (int)t, prv.due = ui.now + UI_RATE / 2;
}
static int src_page(void);
static void prv_step(void)
{
    if (!prv.st)
        return;
    if (!src_page() || focus_track != (unsigned)prv.t || src_cand < 0) {
        prv_stop();
        return;
    }
    if (prv.pool) {                         /* from RAM: no reading, only the sample still there */
        const struct pool_sample *d = &pool.s[prv.pool - 1];
        if (!d->name[0] || d->num != prv.num || (prv.st == 2 && prv.at >= prv.have))
            prv.st = 0;
        else if (prv.st == 1 && (int32_t)(ui.now - prv.due) >= 0)
            prv.have = d->frames < PRV_FRAMES ? d->frames : PRV_FRAMES, prv.at = 0, prv.st = 2;
        return;
    }
    if (prv.st == 1) {
        UINT k = 0;
        int r;
        unsigned n;
        if ((int32_t)(ui.now - prv.due) < 0 || smp_step_bytes >= SMP_PASS_BYTES)
            return;
        if (SMP_DISK(f_open(&prv.f, prv.path, FA_READ)) != FR_OK) {
            prv.st = 0;
            return;
        }
        r = f_read(&prv.f, smp_in, sizeof smp_in, &k) == FR_OK ? wav_parse_at(smp_in, k, 0, &prv.w) : 0;
        for (n = 0; r < 0 && n < 4; n++)    /* (chunks before data, as samples.h reads them) */
            r = f_lseek(&prv.f, prv.w.next) == FR_OK && f_read(&prv.f, smp_in, sizeof smp_in, &k) == FR_OK
                ? wav_parse_at(smp_in, k, prv.w.next, &prv.w) : 0;
        if (r != 1 || f_lseek(&prv.f, prv.w.data_at) != FR_OK) {
            f_close(&prv.f);
            prv.st = 0;
            return;
        }
        wav_conv_init(&prv.c, &prv.w);
        prv.left = prv.w.data_bytes, prv.have = prv.at = 0, prv.st = 2;
        smp_step_bytes += SMP_PIECE;        /* (the open and the header: a pass's share) */
        return;
    }
    while (prv.left && prv.have < PRV_FRAMES && smp_step_bytes < SMP_PASS_BYTES) {
        UINT k = 0, want = prv.left < SMP_PIECE ? (UINT)prv.left : SMP_PIECE;
        unsigned n, i;
        if (f_read(&prv.f, smp_in, want, &k) != FR_OK || !k) {
            prv.left = 0;
            break;
        }
        smp_step_bytes += k, prv.left -= k;
        n = wav_convert(&prv.c, &prv.w, smp_in, k, smp_out, sizeof smp_out / sizeof smp_out[0] / prv.w.ch);
        for (i = 0; i < n && prv.have < PRV_FRAMES; i++, prv.have++) {
            prv_buf[2 * prv.have] = smp_out[prv.w.ch * i];
            prv_buf[2 * prv.have + 1] = smp_out[prv.w.ch * i + (prv.w.ch > 1)];
        }
    }
    if ((!prv.left || prv.have >= PRV_FRAMES) && prv.at >= prv.have)
        prv_stop();                         /* played out */
}
/* Track t's block: the preview added, if it is the one playing it */
static void prv_mix(unsigned t, float *l, float *r)
{
    unsigned i;
    if (prv.st != 2 || prv.t != (int)t)
        return;
    if (prv.pool) {
        float pl[BLOCK_FRAMES], pr[BLOCK_FRAMES];
        unsigned n = prv.have - prv.at < BLOCK_FRAMES ? prv.have - prv.at : BLOCK_FRAMES;
        pool_read(prv.pool - 1, prv.at, n, pl, pr);
        for (i = 0; i < n; i++)
            l[i] += pl[i] * 0.25f, r[i] += pr[i] * 0.25f;
        prv.at += n;
        return;
    }
    for (i = 0; i < BLOCK_FRAMES && prv.at < prv.have; i++, prv.at++) {
        l[i] += prv_buf[2 * prv.at] * (0.25f / 32768.0f);
        r[i] += prv_buf[2 * prv.at + 1] * (0.25f / 32768.0f);
    }
}

static struct slot *src_slot(unsigned t)
{
    struct slot *sl = &tracks[t].slots_[S_ENGINE];
    return slot_samples(sl) ? sl : 0;
}

/* The page shown is the focused track's sample module's SOURCE page */
static int src_page(void)
{
    const struct slot *sl;
    if (set_focus || set_paged || stage_slot(shown_stage()) != S_ENGINE)
        return 0;
    sl = &slots[S_ENGINE];
    return slot_samples(sl) && sl->param_page == sl->desc->npages;
}

/* The focused track's sample table, whole: its slices' count; and put back (song edited) */
static struct mod_source src_so[MOD_SOURCES];
static struct mod_slice src_q[SLICE_MAX];
static unsigned src_mode;
static unsigned src_nq;                     /* src_get's count of slices */
/* A note's name, Shuttle's way (48 = C3, msdk/ui.h UI_LOWEST) */
static void smp_note(char *b, size_t z, unsigned n)
{
    static const char *const nm[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    snprintf(b, z, "%s%d", nm[n % 12], (int)(n / 12) - 1);
}
/* Source i's keys in the table (src_get): " C3", " C3-G3", or nothing */
static void src_keys(char *b, size_t z, unsigned i)
{
    unsigned k, lo = SLICE_MAX, hi = 0;
    char a[6], c[6];
    for (k = 0; k < src_nq && k < SLICE_MAX; k++)
        if (src_q[k].src == i && src_q[k].end > src_q[k].start)
            lo = k < lo ? k : lo, hi = k;
    if (lo == SLICE_MAX) {
        b[0] = 0;
        return;
    }
    smp_note(a, sizeof a, SLICE_BASE + lo), smp_note(c, sizeof c, SLICE_BASE + hi);
    if (lo == hi)
        snprintf(b, z, " %s", a);
    else
        snprintf(b, z, " %s-%s", a, c);
}
static unsigned src_get(void)
{
    static uint8_t b[MOD_STATE_MAX];
    struct slot *sl = &slots[S_ENGINE];
    unsigned n = 0;
    memset(src_so, 0, sizeof src_so);
    if (!slot_samples(sl))
        return 0;
    IN_SLOT(S_ENGINE, n = sl->desc->save(sl->mem, b, sizeof b));
    return src_nq = slices_unpack(b, n > sizeof b ? 0 : n, src_so, src_q, SLICE_MAX, &src_mode);
}
static void src_put(unsigned n)
{
    static uint8_t b[MOD_STATE_MAX];
    struct slot *sl = &slots[S_ENGINE];
    unsigned len = slices_pack(src_so, src_q, n, src_mode, b, sizeof b);
    if (!slot_samples(sl) || !len)
        return;
    IN_SLOT(S_ENGINE, sl->desc->load(sl->mem, b, len));
    song_edit(), track_changed(focus_track);
}

/* What a source line offers, the n-th: 0 none, then SAMPLES/'s WAVs (on the stick, or Shuttle's
 * DATA folder), then the pool's own samples (bounces, takes). 1 if there is one: its name for the
 * line, and its path (from p_sroot) or pool number. */
static int smp_pool_busy(int i);
/* A file smp_list offers: a .WAV in any case (no strcasecmp on the unit), its path fitting */
static int smp_is_wav(const FILINFO *fi)
{
    size_t l = strlen(fi->fname);
    const char *x = fi->fname + l - 4;
    return !(fi->fattrib & AM_DIR) && l >= 5 && l + 9 <= 64 && x[0] == '.' && (x[1] | 32) == 'w'
           && (x[2] | 32) == 'a' && (x[3] | 32) == 'v';
}
/* A pool sample smp_list offers: a bounce or take (or a lab sample), not a file's own copy, the
 * looper's, one recording, or one still coming */
static int smp_pool_offered(unsigned i)
{
    return pool.s[i].name[0] && strncmp(pool.s[i].name, "smp ", 4) && strncmp(pool.s[i].name, "ring ", 5)
           && strncmp(pool.s[i].name, "feed ", 5) && !smp_pool_busy((int)i)
           && (int)i != lsmp.id;    /* (one coming over SysEx, labsample.h) */
}
static int smp_list(unsigned n, char *name, size_t z, char *path, size_t pz, uint32_t *num)
{
    char dir[48];
    DIR dd;
    FILINFO fi;
    unsigned i;
    *path = 0, *num = 0;
    if (n == 0) {
        snprintf(name, z, "-");
        return 1;
    }
    n--;
    snprintf(dir, sizeof dir, "%s/SAMPLES", p_sroot);
    if (SMP_DISK(f_opendir(&dd, dir)) == FR_OK) {
        while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0]) {
            if (!smp_is_wav(&fi))
                continue;
            if (n-- == 0) {
                f_closedir(&dd);
                snprintf(name, z, "%s", fi.fname);
                snprintf(path, pz, "SAMPLES/%s", fi.fname);
                return 1;
            }
        }
        f_closedir(&dd);
    }
    for (i = 0; i < POOL_MAX; i++)          /* bounces and takes: not a file's own copy, the looper's */
        if (smp_pool_offered(i) && n-- == 0) {
            snprintf(name, z, "pool %s", pool.s[i].name);
            *num = pool.s[i].num;
            return 1;
        }
    return 0;
}
/* The n-th instrument on the stick (INSTR/'s folders): 1 if there is one, its name */
static int instr_list(unsigned n, char *name, size_t z)
{
    char dir[48];
    DIR dd;
    FILINFO fi;
    snprintf(dir, sizeof dir, "%s/" INSTR_DIR, p_sroot);
    if (SMP_DISK(f_opendir(&dd, dir)) != FR_OK)
        return 0;
    while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
        if (fi.fattrib & AM_DIR && fi.fname[0] != '.' && n-- == 0) {
            f_closedir(&dd);
            snprintf(name, z, "%s", fi.fname);
            return 1;
        }
    f_closedir(&dd);
    return 0;
}
/* A pool sample still being recorded (a bounce under way): not offered */
static int smp_pool_busy(int i)
{
    unsigned k;
    for (k = 0; k < 3; k++)
        if (bnc.st != BN_IDLE && bnc.id[k] == i)
            return 1;
    return i == lp_ring.id;
}
/* smp_list's length ("-" and every choice), the folder read once */
static unsigned smp_list_n(void)
{
    char dir[48];
    DIR dd;
    FILINFO fi;
    unsigned n = 1, i;
    snprintf(dir, sizeof dir, "%s/SAMPLES", p_sroot);
    if (SMP_DISK(f_opendir(&dd, dir)) == FR_OK) {
        while (n < 256 && f_readdir(&dd, &fi) == FR_OK && fi.fname[0]) {
            n += smp_is_wav(&fi);
        }
        f_closedir(&dd);
    }
    for (i = 0; i < POOL_MAX; i++)
        n += smp_pool_offered(i);
    return n;
}
/* instr_list's length, the folder read once */
static unsigned instr_n(void)
{
    char dir[48];
    DIR dd;
    FILINFO fi;
    unsigned n = 0;
    snprintf(dir, sizeof dir, "%s/" INSTR_DIR, p_sroot);
    if (SMP_DISK(f_opendir(&dd, dir)) != FR_OK)
        return 0;
    while (n < 1000 && f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
        if (fi.fattrib & AM_DIR && fi.fname[0] != '.')
            n++;
    f_closedir(&dd);
    return n;
}

/* A source's name: a file's without ".WAV" (room for its keys), or the pool sample's */
static int src_name(char *w, size_t z, unsigned t, unsigned i)
{
    const struct smp_src *e = &smp[t][i];
    if (e->kind == SMP_FILE) {
        const char *b = smp_base(e->path), *x = strrchr(b, '.');
        return snprintf(w, z, "%.*s", (int)(x && x - b < 12 ? x - b : 12), b);
    } else {
        int id = pool_by_num(e->num);
        return snprintf(w, z, "pool %.7s", id >= 0 ? pool.s[id].name : "?");
    }
}
/* A source's word on its line: its name, loading or missing, and its tempo when known */
static void src_word(char *w, size_t z, unsigned i)
{
    const struct smp_src *e = &smp[focus_track][i];
    unsigned tp = src_so[i].tempo;
    int n;
    if (e->kind == SMP_NONE)
        n = snprintf(w, z, "-");
    else if (e->loading)
        n = snprintf(w, z, "loading");
    else if (e->missing)
        n = snprintf(w, z, "missing");
    else
        n = src_name(w, z, focus_track, i);
    if (!e->loading && n > 0 && (size_t)n < z) {
        char k[16];
        src_keys(k, sizeof k, i);
        n += snprintf(w + n, z - (size_t)n, "%s", k);
    }
    if (tp && n > 0 && (size_t)n < z)
        snprintf(w + n, z - (size_t)n, " %u.%u", tp / 10, tp % 10);
}

/* A slice the module shows (chosen by its key or the dial, its start or end turned), on the
 * focused track: the status names its key, source and span, and the source lines act on that
 * source (the user, 2026-11-23: "confusing how the sources map to the keys") */
static char src_slice_said[sizeof status];  /* the line src_shown wrote, and when: it gives way */
static uint32_t src_slice_at;               /* after SLICE_SAID_FRAMES to the page's own line */
#define SLICE_SAID_FRAMES   (2u * 48000u)
static void src_shown_line(unsigned t, unsigned src, uint32_t start, uint32_t end);
static void src_shown(unsigned t, unsigned src, uint32_t start, uint32_t end)
{
    src_slice_said[0] = 0;
    src_shown_line(t, src, start, end);
    if (status[0]) {
        memcpy(src_slice_said, status, sizeof src_slice_said);
        src_slice_at = ui.now;
    }
}

/* The slice index of a sample module's slice knob on slot sl (-1: "all", -2: none) */
static int src_slice_knob(const struct slot *sl)
{
    unsigned i;
    for (i = 0; i < sl->nvalues; i++)
        if (!strcmp(sl->desc->params[i].name, "slice"))
            return (int)i;
    return -2;
}

/* A key pressed on the panel (key_note, the track in trk): a sample module in keys mode shows
 * that key's slice on its knobs. Only the panel's keys: an arp's or seq's notes left the knobs
 * jumping from slice to slice while they played (the user, 2026-11-23). The knob at "all" stays. */
static void src_key(unsigned note)
{
    struct slot *sl = &slots[S_ENGINE];
    int k;
    unsigned i;
    if (!slot_samples(sl) || note < SLICE_BASE || note >= SLICE_BASE + SLICE_MAX || (k = src_slice_knob(sl)) < 0)
        return;
    for (i = 0; i < sl->nvalues; i++)
        if (!strcmp(sl->desc->params[i].name, "mode") && sl->value[i] >= 0.5f)
            return;                         /* chromatic: one slice on every key, the knob's */
    if (sl->value[k] < -0.5f || sl->value[k] == (float)(note - SLICE_BASE))
        return;
    sl->value[k] = (float)(note - SLICE_BASE);
    slot_set(S_ENGINE, (unsigned)k, sl->value[k]);
}

static void src_shown_line(unsigned t, unsigned src, uint32_t start, uint32_t end)
{
    const struct slot *sl = &tracks[t].slots_[S_ENGINE];
    unsigned i, k = 0;
    int ki;
    char key[6], w[SC_ROW];
    if (t != focus_track || !slot_samples(sl) || src >= MOD_SOURCES || chop_st)
        return;
    if ((ki = src_slice_knob(sl)) >= 0) {   /* (the module's chosen slice: its "slice" value) */
        if (sl->value[ki] < -0.5f) {
            unsigned n = 0;
            if (trk == &tracks[t])
                src_get();
            for (i = 0; trk == &tracks[t] && i < src_nq; i++)
                n += src_q[i].end > src_q[i].start;
            snprintf(status, sizeof status, "all %u slices: a turn sets each", n);
            return;
        }
        k = (unsigned)(sl->value[ki] + 0.5f);
    }
    smp_note(key, sizeof key, SLICE_BASE + k);
    if (end <= start) {                     /* a key with no slice: said, not silence */
        unsigned lo = SLICE_MAX, hi = 0;
        char a[6], b[6];
        if (trk == &tracks[t])
            src_get();
        for (i = 0; trk == &tracks[t] && i < src_nq; i++)
            if (src_q[i].end > src_q[i].start)
                lo = i < lo ? i : lo, hi = i;
        if (lo == SLICE_MAX) {
            snprintf(status, sizeof status, "%s: no slice yet (SOURCE, src 1)", key);
            return;
        }
        smp_note(a, sizeof a, SLICE_BASE + lo), smp_note(b, sizeof b, SLICE_BASE + hi);
        snprintf(status, sizeof status, "%s: no slice (slices %s-%s)", key, a, b);
        return;
    }
    src_n = src;
    if (!smp[t][src].kind)
        snprintf(w, sizeof w, "src %u", src + 1);
    else
        src_name(w, sizeof w, t, src);
    snprintf(status, sizeof status, "%s %s %u.%02u-%u.%02u s", key, w, (unsigned)(start / 48000),
             (unsigned)(start % 48000 / 480), (unsigned)(end / 48000), (unsigned)(end % 48000 / 480));
}

/* The page's lines, as drawn (and as the tests read them) */
static void src_lines(void)
{
    unsigned i;
    src_get();
    for (i = 0; i < R_N; i++) {
        if (i < R_SRC)
            snprintf(src_text[i][0], SC_ROW, "%s", src_line_name[i]);
        else if (i < R_SAVE)
            snprintf(src_text[i][0], SC_ROW, "src %u", i - R_SRC + 1);
    }
    snprintf(src_text[R_SAVE][0], SC_ROW, "save instr");
    snprintf(src_text[R_LOAD][0], SC_ROW, "load instr");
    snprintf(src_text[R_SAVE][1], SC_ROW, "%s", smp_saving() ? "saving" : "to the stick");
    if (src_cand >= 0 && src_cand_row == R_LOAD)
        snprintf(src_text[R_LOAD][1], SC_ROW, "> %s", src_cand_w);
    else
        snprintf(src_text[R_LOAD][1], SC_ROW, "%s", smp_loading_instr() ? "loading" : "-");
    snprintf(src_text[R_CHOP][1], SC_ROW, "src %u", src_n + 1);
    if (src_hear >= 0)
        snprintf(src_text[R_TEMPO][1], SC_ROW, "src %u plays", src_n + 1);
    else if (src_so[src_n].tempo)
        snprintf(src_text[R_TEMPO][1], SC_ROW, "src %u %u.%u", src_n + 1, src_so[src_n].tempo / 10u, src_so[src_n].tempo % 10u);
    else
        snprintf(src_text[R_TEMPO][1], SC_ROW, "src %u -", src_n + 1);
    snprintf(src_text[R_FOLLOW][1], SC_ROW, "src %u %s", src_n + 1, src_so[src_n].flags & SRC_FOLLOW ? "on" : "off");
    snprintf(src_text[R_FIT][1], SC_ROW, "src %u %+d.%02d st", src_n + 1, src_so[src_n].tune / 100,
             (src_so[src_n].tune < 0 ? -src_so[src_n].tune : src_so[src_n].tune) % 100);
    for (i = 0; i < MOD_SOURCES; i++) {
        if (src_cand >= 0 && src_cand_row == R_SRC + i)
            snprintf(src_text[R_SRC + i][1], SC_ROW, "> %s", src_cand_w);
        else
            src_word(src_text[R_SRC + i][1], SC_ROW, i);
    }
}

/* Lab row 7 + s on the SOURCE page (view.h): its line s below TYPE's, as drawn; 0 elsewhere */
static int src_con(unsigned s, char *line, size_t z)
{
    unsigned i = src_row + s;
    if (!src_page())
        return 0;
    if (!s)
        src_lines();
    if (i < R_N)
        snprintf(line, z, "%c%-12.12s %-19.19s", s ? ' ' : '>', src_text[i][0], src_text[i][1]);
    else
        snprintf(line, z, "%-33s", "");
    return 1;
}

static char src_said[sizeof status];        /* the line src_say wrote: let go when the page is left */
static void src_say(void)
{
    src_lines();
    snprintf(status, sizeof status, "%u/%u %s: %s", src_row + 1, (unsigned)R_N, src_text[src_row][0], src_text[src_row][1]);
    memcpy(src_said, status, sizeof src_said);
}

/* TYPE: the next line or the one before; a choice turned and not set is let go */
static void src_scroll(int d, unsigned step)  /* SELECT: round the lines (list_step) */
{
    static int8_t held;
    src_row = list_step(src_row, R_N, d, step, &held);
    src_cand = -1;
    prv_stop();
    src_say();
}

/* Encoder 1: a source line's choice; on the others, the source they act on */
static void src_turn(int d)
{
    if (src_row == R_SAVE)
        return;
    if (src_row == R_LOAD) {                /* the stick's instruments */
        unsigned n = instr_n();
        int c = (src_cand >= 0 && src_cand_row == src_row ? src_cand : -1) + d;
        if (!n) {
            snprintf(status, sizeof status, "no instruments in " INSTR_DIR "/");
            return;
        }
        src_cand = c < 0 ? 0 : c >= (int)n ? (int)n - 1 : c, src_cand_row = src_row;
        if (!instr_list((unsigned)src_cand, src_cand_w, sizeof src_cand_w - 2))
            snprintf(src_cand_w, sizeof src_cand_w, "-");
        src_lines();
        snprintf(status, sizeof status, "instrument %s  OK loads it", src_text[R_LOAD][1] + 2);
        return;
    }
    if (src_row >= R_SRC) {
        unsigned n = smp_list_n();
        int c = (src_cand >= 0 && src_cand_row == src_row ? src_cand : 0) + d;
        char p[64];
        uint32_t num;
        src_cand = c < 0 ? 0 : c >= (int)n ? (int)n - 1 : c, src_cand_row = src_row;
        if (!smp_list((unsigned)src_cand, src_cand_w, sizeof src_cand_w - 2, p, sizeof p, &num))
            snprintf(src_cand_w, sizeof src_cand_w, "-"), p[0] = 0;
        if (src_cand > 0 && p[0])
            prv_cue(focus_track, p);        /* heard after half a second's rest on it */
        else if (src_cand > 0 && num)
            prv_cue_pool(focus_track, pool_by_num(num));
        else
            prv_stop();
        src_lines();
        snprintf(status, sizeof status, "src %u: %s  OK sets it", src_row - R_SRC + 1, src_text[src_row][1] + 2);
        return;
    }
    if (src_hear >= 0)                      /* (another source: the one playing stops) */
        return;
    {
        int n = (int)src_n + d;
        src_n = (unsigned)(n < 0 ? 0 : n >= MOD_SOURCES ? MOD_SOURCES - 1 : n);
    }
    src_say();
}

static void chop_call(unsigned t, unsigned verb, unsigned src, unsigned key)
{
    struct slot *sl = src_slot(t);
    if (sl)
        IN_TRACK(t, S_ENGINE, sl->desc->chop(sl->mem, verb, src, key));
}
static int src_pos(unsigned t)
{
    struct slot *sl = src_slot(t);
    int r = -1;
    if (sl && sl->desc->pos)
        IN_TRACK(t, S_ENGINE, r = sl->desc->pos(sl->mem, 0));
    return r;
}
static unsigned src_cuts(unsigned t)
{
    struct slot *sl = src_slot(t);
    int r = 0;
    if (sl && sl->desc->pos)
        IN_TRACK(t, S_ENGINE, r = sl->desc->pos(sl->mem, 1));
    return (unsigned)r;
}
static int src_ready(unsigned t, unsigned i)
{
    const struct smp_src *e = &smp[t][i];
    return e->kind != SMP_NONE && !e->loading && !e->missing;
}

/* The source played to tap its tempo along (the tempo line's OK), or stopped */
static void src_hear_stop(void)
{
    if (src_hear >= 0)
        chop_call((unsigned)src_hear, MOD_CHOP_OFF, 0, 0);
    src_hear = -1;
}

/* OK on the SOURCE page */
static void src_ok(void)
{
    unsigned t = focus_track, n;
    prv_stop();
    if (src_row == R_SAVE) {
        smp_save_instr(t);
        return;
    }
    if (src_row == R_LOAD) {
        char w[SC_ROW], p[PATH_LEN];
        if (src_cand < 0 || src_cand_row != src_row || !instr_list((unsigned)src_cand, w, sizeof w)) {
            snprintf(status, sizeof status, "load: turn 1 to pick, OK loads");
            return;
        }
        snprintf(p, sizeof p, INSTR_DIR "/%s", w);
        src_cand = -1;
        smp_load_instr(t, p);
        return;
    }
    if (src_row >= R_SRC) {
        unsigned i = src_row - R_SRC;
        char w[24], p[64];
        uint32_t num;
        if (src_cand < 0 || src_cand_row != src_row) {
            snprintf(status, sizeof status, "src %u: turn 1 to pick, OK sets", i + 1);
            return;
        }
        if (!smp_list((unsigned)src_cand, w, sizeof w, p, sizeof p, &num) || src_cand == 0)
            smp_clear(t, i), snprintf(status, sizeof status, "src %u: none", i + 1);
        else if (p[0])
            smp_set_file(t, i, p), snprintf(status, sizeof status, "src %u: %s loading", i + 1, w);
        else if (smp_set_pool(t, i, num))
            snprintf(status, sizeof status, "src %u: %s", i + 1, w);
        else
            snprintf(status, sizeof status, "src %u: %s is gone", i + 1, w);
        src_cand = -1, src_n = i;
        song_edit(), track_changed(t);
        return;
    }
    if (!src_ready(t, src_n)) {
        snprintf(status, sizeof status, "src %u: no sample", src_n + 1);
        return;
    }
    switch (src_row) {
    case R_CHOP:
        src_hear_stop();
        chop_st = 1, chop_t = t, chop_src = src_n, chop_said = 0;
        snprintf(status, sizeof status, CHOP_BANNER);
        break;
    case R_TEMPO:
        if (src_hear >= 0) {
            src_hear_stop();
            snprintf(status, sizeof status, "src %u stopped", src_n + 1);
            break;
        }
        chop_call(t, MOD_CHOP_START, src_n, 0);
        src_hear = (int)t;
        snprintf(status, sizeof status, "src %u  OK: stop  PLAY+REC: tempo", src_n + 1);
        break;
    case R_FOLLOW:
        n = src_get();
        src_so[src_n].flags ^= SRC_FOLLOW;
        src_put(n);
        snprintf(status, sizeof status, "src %u follows the song: %s", src_n + 1, src_so[src_n].flags & SRC_FOLLOW ? "on" : "off");
        break;
    case R_FIT: {                           /* its tune so its tempo is the song's */
        float c;
        long k;
        n = src_get();
        if (!src_so[src_n].tempo) {
            snprintf(status, sizeof status, "src %u: no tempo (beats or tap)", src_n + 1);
            break;
        }
        c = 1200.0f * log2f(mix[X_TEMPO] * 10.0f / src_so[src_n].tempo);
        k = (long)(c >= 0 ? c + 0.5f : c - 0.5f);
        src_so[src_n].tune = (int16_t)(k > 2400 ? 2400 : k < -2400 ? -2400 : k);
        src_put(n);
        k = src_so[src_n].tune;
        snprintf(status, sizeof status, "src %u fit: %s%ld.%02ld st", src_n + 1, k < 0 ? "-" : "+", (k < 0 ? -k : k) / 100,
                 (k < 0 ? -k : k) % 100);
        break;
    }
    }
}

/* PLAY held + REC on the tempo line: the taps' tempo is the source's, the song's stays */
static int src_tap(void)
{
    unsigned n, bpm10 = ui_bpm10();
    if (!src_page() || src_row != R_TEMPO)
        return 0;
    ui_set_bpm(mix[X_TEMPO]);               /* (the panel's beat is the song's again) */
    if (!src_ready(focus_track, src_n)) {
        snprintf(status, sizeof status, "src %u: no sample", src_n + 1);
        return 1;
    }
    n = src_get();
    src_so[src_n].tempo = (uint16_t)bpm10;
    src_put(n);
    snprintf(status, sizeof status, "src %u tempo %u.%u, song's stays", src_n + 1, bpm10 / 10, bpm10 % 10);
    return 1;
}

/* The chop: keys while armed or cutting */
static void chop_key(const struct ui_action *a)
{
    if (a->type != UI_NOTE_ON)
        return;
    if (chop_st == 1) {                     /* the first key: it plays */
        chop_call(chop_t, MOD_CHOP_START, chop_src, 0);
        chop_st = 2;
    }
    chop_call(chop_t, MOD_CHOP_CUT, chop_src, a->k);
}
/* OK (keep), the source's end (keep) or NO (not) */
static void chop_end(int keep)
{
    unsigned cuts = src_cuts(chop_t);
    int was = chop_st;
    chop_st = 0;
    if (was == 1) {
        snprintf(status, sizeof status, "chop: called off");
        return;
    }
    if (keep) {                             /* BACK's copy only for a chop kept (the table changes at END),
                                             * so one called off leaves the undo before it */
        char w[20];
        snprintf(w, sizeof w, "T%u chop", chop_t + 1);
        bk_slot(chop_t, S_ENGINE, w);
    }
    chop_call(chop_t, keep ? MOD_CHOP_END : MOD_CHOP_OFF, chop_src, 0);
    if (!keep) {
        snprintf(status, sizeof status, "chop: called off");
        return;
    }
    song_edit(), track_changed(chop_t);
    {                                       /* and where they went: the source's keys now */
        char k[16] = "";
        if (trk == &tracks[chop_t])
            src_get(), src_keys(k, sizeof k, chop_src);
        snprintf(status, sizeof status, "T%u chop: %u cut%s%s%s", chop_t + 1, cuts, cuts == 1 ? "" : "s",
                 k[0] ? ", keys" : "", k);
    }
    bk_note();
}
/* NO: the chop or the playing source, called off. 1 if there was one */
static int chop_no(void)
{
    if (chop_st) {
        chop_end(0);
        return 1;
    }
    if (src_hear >= 0) {
        src_hear_stop();
        snprintf(status, sizeof status, "src %u stopped", src_n + 1);
        return 1;
    }
    return 0;
}

/* Each block (rec_step): the chop ends when its source has played out; its words stay loud
 * on the status line till it ends (CUJ rule 5); the playing source let go at its end */
static void chop_step(void)
{
    if (src_said[0] && !src_page()) {       /* the SOURCE page left: its line isn't about what is shown now */
        if (!strcmp(status, src_said))
            status[0] = 0;
        src_said[0] = 0;
    }
    if (src_slice_said[0] && ui.now - src_slice_at > SLICE_SAID_FRAMES) {
        /* a slice's line said, then the page's own again: on SOURCE its line and hint were
         * hidden under it, stopped or not (the user, 2026-11-23) */
        if (!strcmp(status, src_slice_said)) {
            if (src_page())
                src_say();
            else
                status[0] = 0;
        }
        src_slice_said[0] = 0;
    }
    if (chop_st && !src_slot(chop_t)) {     /* its module gone */
        chop_st = 0;
        snprintf(status, sizeof status, "chop: its module went");
    }
    if (chop_st == 2 && src_pos(chop_t) < 0)
        chop_end(1);
    if (chop_st == 1 && strcmp(status, CHOP_BANNER))
        snprintf(status, sizeof status, CHOP_BANNER);
    if (chop_st == 2) {
        unsigned cuts = src_cuts(chop_t);
        if (cuts != chop_said || strncmp(status, "chop: ", 6)) {
            chop_said = cuts;
            snprintf(status, sizeof status, "chop: %u cut%s  OK: end  NO: off", cuts, cuts == 1 ? "" : "s");
        }
    }
    if (src_hear >= 0 && (!src_slot((unsigned)src_hear) || src_pos((unsigned)src_hear) < 0))
        src_hear = -1;
}

/* The page on the screen: the lines, the one TYPE is on lit */
static void src_view(struct shuttle_view *v)
{
    src_lines();
    v->view = VIEW_SOURCE;
    v->src_rows = (const char (*)[2][SC_ROW])src_text, v->nlist = R_N, v->list_pos = src_row;
}

#endif
