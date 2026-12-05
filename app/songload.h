/* Shuttle (main.c), reading a song (cfg_load). Part of main.c, cut along its seams (the review 4.3,
 * 2026-11-11): included once, where it stood, so it sees main.c's statics and order;
 * not a separate unit. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_SONGLOAD_H
#define SHUTTLE_SONGLOAD_H

/* Up to n whole numbers from p (after its letter, if it starts with one) into v: how many, as
 * sscanf's "%u" reads them (the library's sscanf, ~50 us a call, ran on every module, state and
 * name line: 3 ms of a song's parse, 2026-11-26). *used: the characters taken, and with ws the
 * spaces after (" %n"). */
static unsigned cfg_uints(const char *p, unsigned *v, unsigned n, int *used, int ws)
{
    const char *s = p;
    unsigned k;
    if ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z'))
        s++;
    for (k = 0; k < n; k++) {
        const char *d;
        unsigned x = 0;
        while (*s == ' ' || *s == '\t')
            s++;
        for (d = s; *s >= '0' && *s <= '9'; s++)
            x = x * 10 + (unsigned)(*s - '0');
        if (s == d)
            break;
        v[k] = x;
    }
    if (ws)
        while (*s == ' ' || *s == '\t')
            s++;
    if (used)
        *used = (int)(s - p);
    return k;
}

/* Up to n numbers after a line's letter into v: how many were read (sscanf's count) */
static int cfg_lfo_old;                     /* this track's "O" line had no list: rates in the old one */
static unsigned cfg_nums(const char *p, float *v, unsigned n)
{
    unsigned k;
    char *q;
    for (p++, k = 0; k < n; k++, p = q) {
        v[k] = cfg_num(p, &q);
        if (q == p)
            break;
    }
    return k;
}

/* A song is read in two parts, so the builder (build.h) can read one behind in pieces: the begin
 * (every track emptied, the song's part to its defaults), then its lines, a few at a time. The
 * text is parsed in place in cfg_buf; a begin (any load) drops the one under way (cfg_gen). Behind
 * (deck.h deck_behind), nothing of the song heard is touched: its notes out, the instrument being
 * loaded, the master's bypass, the slot the panel shows. */
static unsigned cfg_missing, cfg_gen;       /* modules not on the disk; begins so far */
static int cfg_no_room;                     /* the last cfg_room found none (a load says so, not "empty") */
static char cfg_none[1];                    /* (no song: an empty text, always there) */
static char *cfg_buf = cfg_none;            /* a block (texts.h) of the song's size, or cfg_none */
static unsigned cfg_cap = 1;
/* cfg_buf with room for a text of n bytes and its 0; 0 (and an empty text) if there is none */
static int cfg_room(unsigned n)
{
    if (cfg_buf != cfg_none && cfg_cap >= n + 1 && cfg_cap <= 2 * (n + 1) + 4096)
        return cfg_no_room = 0, 1;                           /* (much bigger than needed: its room back, below) */
    if (cfg_buf != cfg_none)
        text_free(cfg_buf);
    cfg_buf = cfg_none, cfg_cap = 1, cfg_none[0] = 0;
    cfg_gen++;                              /* (a build reading into the old block begins again) */
    cfg_no_room = 0;
    if (n >= CFG_MAX || !(cfg_buf = text_alloc(n + 1))) {
        cfg_buf = cfg_none, cfg_no_room = 1;
        snprintf(status, sizeof status, "no room for the song's text");
        return 0;
    }
    cfg_cap = n + 1;
    return 1;
}
static char *cfg_p;                         /* the next line */
static int cfg_set_seen;                    /* an "A" line was read */
static int cfg_load_begin(const char *text, unsigned n);
static int cfg_load_lines(unsigned max);

static int cfg_load(const char *path)
{
    FIL f;
    UINT n = 0;
    if (cfg_from) {
        const char *from = cfg_from;
        cfg_from = 0;
        if (!cfg_room(cfg_from_n))
            return 0;
        memcpy(cfg_buf, from, n = cfg_from_n);
    } else if (path) {
        uint32_t t0 = TSCL;
        keep_flush();                       /* KEEP's file, if it waits: the disk as saved */
        if (f_open(&f, path, FA_READ) != FR_OK)
            return 0;
        if (!cfg_room((unsigned)f_size(&f))) {
            f_close(&f);
            return 0;
        }
        if (f_read(&f, cfg_buf, cfg_cap - 1, &n) != FR_OK)
            n = 0;
        f_close(&f);
        load_read_t = TSCL - t0;
    }
    if (!cfg_load_begin(cfg_buf, n))
        return 0;
    cfg_load_lines(~0u);
    return 1;
}

/* The song in text (n bytes; cfg_buf itself, or copied there): 0 if it is not one to read. */
/* The begin in three parts, so the builder can take them a piece each: the text checked (0: not a
 * song to read), each track emptied (from the last: track 1 is what comes first), the song's part. */
static int cfg_begin_check(const char *text, unsigned n)
{
    if (n > CFG_MAX)
        n = CFG_MAX;
    if (text != cfg_buf) {
        if (!cfg_room(n))
            return 0;                       /* (said: no room; nothing emptied) */
        memcpy(cfg_buf, text, n);
    }
    cfg_buf[n] = 0;
    cfg_gen++, cfg_p = cfg_buf + n;         /* (refused: no lines) */
    if (n && strncmp(cfg_buf, SONG_FORMAT, sizeof SONG_FORMAT - 1)) {
        /* an old song (format 1, before the clean break): nothing of it is read, nothing changes */
        snprintf(status, sizeof status, "an old song: not read");
        return 0;
    }
    if (cfg_track < 0 && !deck_behind())
        out_all_off();                      /* while each track still has its channel */
    if (!deck_behind())
        smp_instr_off();                    /* an instrument on its way: not into this song */
    return 1;
}
static void cfg_begin_track(unsigned t)
{
    unsigned s;
    if (cfg_track >= 0 && t != (unsigned)cfg_track)
        return;
    {
        track_use(t);
        for (s = 0; s < NSLOTS; s++)
            slots[s].file = -1, slots[s].nvalues = 0, slots[s].param_page = 0, slots[s].missing[0] = 0, slots[s].nfname = 0,
            slots[s].nblk = 0;
        memset(scenes, 0, sizeof scenes);
        memset(trk->park_, 0, sizeof trk->park_);   /* (its memory: load_all's pool from empty) */
        lanes_clear(&trk->lanes_), lanes_rt_clear(trk), trk->lane_step = -1;
        scene = 0, morph.on = 0;
        ui.bypass = 0;
        memset(trk->mfx_ord, 0, sizeof trk->mfx_ord), trk->mfx_shown = S_MFX;    /* (as numbered) */
        /* sends at 0: a track saved empty must not come back sending all of itself to the next
         * send effect loaded */
        trk->level = 100, trk->pan = 0, trk->send = 0, trk->send2 = 0, mix[X_INCH] = trk->midi_ch = t + 1;
        trk->state_due = -1, trk->deviated = 0, trk->changed = 0;
        mix[X_VOICES] = mix_params[X_VOICES].def;
        mix[X_MOUT] = mix_params[X_MOUT].def, mix[X_MOUT_CH] = t + 1;   /* as MIDI in: its number */
        mix[X_PGM] = 0, trk->pgm_sent = 0;
        track_stage_defaults();
        for (s = 0; s < MOD_SOURCES; s++)   /* its samples: the song's "Q" lines bring them */
            smp_clear(t, s);
    }
}
static void cfg_begin_song(void)
{
    unsigned s;
    if (cfg_track >= 0) {                   /* one track: its LFO, the rest as it is */
        lfo_defaults(&mix[X_L1TO]);         /* and its LFOs (its "O" brings them) */
    } else {
    memset(sets, 0, sizeof sets), set_due = set_on = -1, hand_set = -1, hand_in = 0, smix.on = 0;
    song_name[0] = 0;                       /* (a song not named has no "N") */
    tempo_ramp_off();                       /* (a load: no ramp of the song it replaced) */
    decks[deck_on].xpose = 0, decks[deck_on].tempo_own = 0;   /* (a cut's, for the song it brought) */
    {
        unsigned byp = master_byp;          /* (the master's bypass is Shuttle's, not a deck's) */
        master_defaults();
        if (deck_behind())
            master_byp = byp;
    }
    {                                       /* Shuttle's settings are not the patch's (SET.CFG) */
        float keep[NMIX];
        memcpy(keep, mix, sizeof keep);
        for (s = 0; s < NMIX; s++)
            mix[s] = s >= X_GLOBAL ? keep[s] : mix_params[s].def;
        for (s = 0; s < NTRACKS; s++)       /* every track's LFO: none until its line */
            lfo_defaults(tracks[s].lfo);
    }
    }
    ui.bypass = 0;
    cfg_p = cfg_buf, cfg_missing = 0, cfg_set_seen = 0;
}
static int cfg_load_begin(const char *text, unsigned n)
{
    unsigned t;
    if (!cfg_begin_check(text, n))
        return 0;
    for (t = NTRACKS; t-- > 0; )
        cfg_begin_track(t);
    cfg_begin_song();
    return 1;
}

/* Up to max of the song's lines (from cfg_load_begin): 1 while more are left; with the last, the
 * song is read whole (its MIX in range). */
static int cfg_load_lines(unsigned max)
{
    char *p, *e, *next;
    unsigned s, t;
    for (; *cfg_p && max; cfg_p = next, max--) {
        char name[16];
        unsigned k = 0;
        float *dst;
        struct slot *sl = 0;
        p = cfg_p;
        e = strchr(p, '\n');
        if (e) {                            /* one line at a time: strtof stops at its end */
            *e = 0;
            next = e + 1;
        } else
            e = next = p + strlen(p);
        WORK(WK_PARSE, next - p);
        if (cfg_track >= 0 && (*p == 'A' || *p == 'M' || *p == 'N' || *p == 'P' || *p == 'S' || *p == 'Y' || (*p == 'T' && (unsigned)atoi(p + 1) != (unsigned)cfg_track)))
            continue;                       /* one track: not the song's lines */
        if (*p == 'Q') {                    /* a sample module's source (samples.h) */
            smp_song(p);
            continue;
        }
        if (p[0] == 'N' && p[1] == ' ') {   /* the song's name */
            name_take(song_name, p + 2);
            continue;
        }
        if (p[0] == 'I' && p[1] == ' ') {   /* the song's id (SHUTTLE.CFG, a record): its slot */
            uint32_t id = (uint32_t)strtoul(p + 2, 0, 16);
            for (s = 1; s < SONG_MAX && (!id || song_id[s] != id); s++)
                ;
            /* a song that is gone (no file has the id): a free slot, so KEEP makes a new song. The
             * slot left from before took it: a KEEP over a SHUTTLE.CFG naming a deleted song took the
             * thrown-away song's slot and id, and the stop moved it out of the trash (2026-11-27) */
            if (s >= SONG_MAX)
                s = slot_free();
            if (s && s < SONG_MAX && (patch = s, !deck_behind()))
                patch_shown = s;
            continue;
        }
        if (p[0] == 'L' && p[1] == ' ' && p[2] >= 'A' && p[2] < 'A' + NLISTS) {   /* the list playing */
            list_run = p[2] - 'A', list_at = atoi(p + 3) - 1, list_detour = 0;
            list_at = list_at < -1 ? -1 : list_at >= LIST_MAX ? LIST_MAX - 1 : list_at;
            continue;
        }
        if (*p == 'P' && sscanf(p, "P %u", &s) == 1) {   /* before ids: the number, now the slot (patch_scan) */
            if (s >= 1 && s < SONG_MAX && (patch = s, !deck_behind()))
                patch_shown = s;
            continue;
        }
        if (*p == 'Y') {                    /* the master section */
            char *q;
            unsigned k;
            for (p++, k = 0; k < NMASTER; k++, p = q) {
                float x = cfg_num(p, &q);
                if (q == p)
                    break;
                master_v[k] = x < master_params[k].min ? master_params[k].min : x > master_params[k].max ? master_params[k].max : x;
            }
            continue;
        }
        if (*p == 'S') {                    /* a scene of the set */
            unsigned v[10], k;
            if (sscanf(p, "S %u %u %u %u %u %u %u %u %u %u %u", &s, &v[0], &v[1], &v[2], &v[3], &v[4],
                       &v[5], &v[6], &v[7], &v[8], &v[9]) == 11 && s < NSETS) {
                sets[s].used = 1;
                for (k = 0; k < NTRACKS; k++)
                    sets[s].state[k] = v[k] < NSCENES ? v[k] : 0, sets[s].mute[k] = v[5 + k] != 0;
            }
            continue;
        }
        if (*p == 'G' && cfg_track < 0) {   /* a scene's mix */
            float v[1 + NTRACKS * 4];
            unsigned q;
            if (cfg_nums(p, v, 1 + NTRACKS * 4) == 1 + NTRACKS * 4 && v[0] >= 0 && v[0] < NSETS) {
                s = (unsigned)v[0];
                for (q = 0; q < NTRACKS * 4; q++)
                    sets[s].mix[q / 4][q % 4] = v[1 + q];
                sets[s].has_mix = 1;
            }
            continue;
        }
        if (*p == 'A') {                    /* the active scene (saved with the song) */
            int a;
            if (sscanf(p, "A %d", &a) == 1 && (a < 0 || (a < NSETS && sets[a].used)))
                set_on = a < 0 ? -1 : a, cfg_set_seen = 1;
            continue;
        }
        if (*p == 'T') {                    /* a track's lines from here */
            float lv, pn, sd, vl, sd2, mo, mc, pg, tv[10];
            unsigned ch;
            cfg_lfo_old = 1;                /* (until its "O" says which list) */
            if (cfg_nums(p, tv, 10) == 10 && tv[0] >= 0 && tv[0] < NTRACKS && tv[4] >= 0
                && (s = (unsigned)tv[0], ch = (unsigned)tv[4], lv = tv[1], pn = tv[2], sd = tv[3], vl = tv[5],
                    sd2 = tv[6], mo = tv[7], mc = tv[8], pg = tv[9], 1)) {   /* (a value out of range: the track's default) */
                track_use(s);
                trk->level = lv < 0 ? 0 : lv > 100 ? 100 : lv;
                trk->pan = pn < -100 ? -100 : pn > 100 ? 100 : pn;
                trk->send = sd < 0 ? 0 : sd > 100 ? 100 : sd;
                trk->send2 = sd2 < 0 ? 0 : sd2 > 100 ? 100 : sd2;
                if (ch >= 1 && ch <= MIDI_MPE)
                    mix[X_INCH] = trk->midi_ch = ch;
                if (vl >= 1 && vl <= VOICES_MAX)
                    mix[X_VOICES] = vl;
                if (mo >= 0 && mo <= MOUT_CHAIN && mc >= 1 && mc <= 16)
                    mix[X_MOUT] = mo, mix[X_MOUT_CH] = mc;
                mix[X_PGM] = pg >= 0 && pg <= 128 ? (float)(int)pg : 0;
                trk->pgm_sent = 0;          /* a song: its programs go out again */
                track_stage_defaults();     /* (its L line, if any, follows) */
            }
            continue;
        }
        if (*p == 'L') {                    /* this track's stage levels and bend */
            float l[7];
            unsigned i;
            static const unsigned x[7] = { X_SRC, X_VOICE, X_FXA, X_BEND, X_SWOFF, X_FADE, X_DUCK };
            if (cfg_nums(p, l, 7) == 7)
                for (i = 0; i < 7; i++)
                    mix[x[i]] = l[i] < mix_params[x[i]].min ? mix_params[x[i]].min
                              : l[i] > mix_params[x[i]].max ? mix_params[x[i]].max : l[i];
            continue;
        }
        if (*p == 'O') {                    /* this track's LFO: to, amount, rate, wave; the list */
            float o[NLFOV + 1];
            unsigned i;
            if (cfg_nums(p, o, NLFOV + 1) >= NLFOV)
                for (cfg_lfo_old = cfg_nums(p, o, NLFOV + 1) == NLFOV || o[NLFOV] != LFO_LIST,
                     o[2] = cfg_lfo_old ? lfo_rate_old(o[2]) : o[2], i = 0; i < NLFOV; i++) {
                    const struct mod_param *q = &mix_params[X_L1TO + i];
                    mix[X_L1TO + i] = lfo_is_to(i) ? (o[i] >= 0 && o[i] <= TGT_MAX ? o[i] : 0)
                                    : o[i] < q->min ? q->min : o[i] > q->max ? q->max : o[i];
                }
            continue;
        }
        if (p[0] == 'D' && (!p[1] || p[1] == ' ' || p[1] == '\r')) {
            trk->changed = 1;               /* (the values heard are the slot lines; the state the C) */
            continue;
        }
        if (*p == 'K' && cfg_uints(p, &s, 1, 0, 0) == 1) {
            scene = s < NSCENES ? s : 0;
            continue;
        }
        if (p[0] == 'z' && p[1] == ' ') {   /* "z s hex": slot s's module's own block */
            unsigned k3 = 0;
            int used;
            if (cfg_uints(p, &s, 1, &used, 1) < 1 || s >= NSLOTS)
                continue;
            for (p += used; p + 1 < e && k3 < MOD_STATE_MAX; p += 2) {
                int hi = hexval(p[0]), lo = hexval(p[1]);
                if (hi < 0 || lo < 0)
                    break;
                slots[s].blk[k3++] = (uint8_t)(hi << 4 | lo);
            }
            slots[s].nblk = k3;
            continue;
        }
        if (p[0] == 'n' && p[1] == ' ') {   /* "n s name|name|...": the names slot s's values follow */
            unsigned k3 = 0;
            int used;
            if (cfg_uints(p, &s, 1, &used, 1) < 1 || s >= NSLOTS)
                continue;
            for (p += used; p < e && k3 < MAX_VALUES; ) {
                char *bar = strchr(p, '|');
                slots[s].fname[k3++] = pname_hash(p, (unsigned)((bar ? bar : e) - p) < 12 ? (unsigned)((bar ? bar : e) - p) : 12);
                if (!bar)
                    break;
                p = bar + 1;
            }
            slots[s].nfname = k3;
            continue;
        }
        if (p[0] == 'W' && p[1] == ' ') {   /* "W j l target hex": knob moves (lanes.h) */
            unsigned u3[3], k3;
            int used;
            struct lanes *ln;
            if (cfg_uints(p, u3, 3, &used, 1) < 3 || u3[0] > NSCENES || u3[1] >= NLANES || !u3[2] || u3[2] > TGT_MAX)
                continue;
            ln = u3[0] < NSCENES ? &scenes[u3[0]].lanes : &trk->lanes_;
            lane_clear(ln, u3[1]), ln->tgt[u3[1]] = (uint16_t)u3[2];
            for (p += used, k3 = 0; p + 1 < e && k3 < LANE_PTS; p += 2) {
                int hi = hexval(p[0]), lo = hexval(p[1]);
                if (hi < 0 || lo < 0)
                    break;
                ln->v[u3[1]][k3++] = (uint8_t)(hi << 4 | lo);
            }
            continue;
        }
        if (p[0] == 'm' && p[1] == ' ') {   /* "m j s name": state j's own module in slot s ("-": none) */
            unsigned u3[2];
            int used, l = 0;
            if (cfg_uints(p, u3, 2, &used, 1) < 2 || u3[0] >= NSCENES || u3[1] >= NSLOTS)
                continue;
            while (l < 15 && p[used + l] && p[used + l] != ' ' && p[used + l] != '\r' && p[used + l] != '\n')
                name[l] = p[used + l], l++;
            name[l] = 0;
            {
                struct scene_set *c = &scenes[u3[0]];
                int f = !strcmp(name, "-") ? -1 : find_file(name, slot_kind[u3[1]]);
                c->has_file |= (uint8_t)(1u << u3[1]), c->file[u3[1]] = (int16_t)f;
                snprintf(c->mname[u3[1]], sizeof c->mname[u3[1]], "%s", f < 0 && strcmp(name, "-") ? name : "");
                if (f < 0 && c->mname[u3[1]][0] && !cfg_missing++)
                    snprintf(status, sizeof status, "T%u %.12s: not on disk, kept", (unsigned)(trk - tracks) + 1, name);
            }
            continue;
        }
        if (p[0] == 'y' && p[1] == ' ') {   /* "y j s hex": that module's block, parked for it */
            unsigned u3[2], k3 = 0, q;
            int used, f;
            struct park *pk = 0;
            if (cfg_uints(p, u3, 2, &used, 1) < 2 || u3[0] >= NSCENES || u3[1] >= NSLOTS
                    || (f = scenes[u3[0]].file[u3[1]]) < 0)
                continue;
            for (q = 0; q < NPARK && !pk; q++)
                if (!trk->park_[u3[1]][q].file1 || trk->park_[u3[1]][q].file1 == f + 1)
                    pk = &trk->park_[u3[1]][q];
            if (!pk)
                continue;
            for (p += used; p + 1 < e && k3 < MOD_STATE_MAX; p += 2) {
                int hi = hexval(p[0]), lo = hexval(p[1]);
                if (hi < 0 || lo < 0)
                    break;
                pk->blk[k3++] = (uint8_t)(hi << 4 | lo);
            }
            pk->file1 = (int16_t)(f + 1), pk->nmem = 0, pk->nblk = k3;
            continue;
        }
        if (p[0] == 'o' && p[1] == ' ') {   /* "o j s a|b|...": the names of state j's values for */
            static uint32_t fn[MAX_VALUES]; /* slot s, its own module's (after its c line): put */
            int map[MAX_VALUES], used, f;   /* where those names are in the module now */
            unsigned u3[2], k3 = 0, nv;
            const struct mod_desc *d;
            const char *err;
            if (cfg_uints(p, u3, 2, &used, 1) < 2 || u3[0] >= NSCENES || u3[1] >= NSLOTS
                    || (f = scenes[u3[0]].file[u3[1]]) < 0 || !(d = file_desc(f, &err)))
                continue;
            for (p += used; p < e && k3 < MAX_VALUES; ) {
                char *bar = strchr(p, '|');
                fn[k3++] = pname_hash(p, (unsigned)((bar ? bar : e) - p) < 12 ? (unsigned)((bar ? bar : e) - p) : 12);
                if (!bar)
                    break;
                p = bar + 1;
            }
            if (!names_map(d, fn, k3, map)) {
                nv = scenes[u3[0]].nv[u3[1]];
                names_place(d, fn, k3, map, scenes[u3[0]].v[u3[1]], &nv);
                scenes[u3[0]].nv[u3[1]] = (uint8_t)nv;
            }
            continue;
        }
        if (*p == 'H')                      /* a state's latch, before hold (2026-12-03): */
            continue;                       /* dropped (tools/latch_to_hold.py converts one) */
        if (*p == 'C' || *p == 'c') {       /* a scene's values */
            unsigned j, sl2, k2 = 0, max, u2[2];
            int used;
            float *d;
            char *q;
            if (*p == 'C') {
                if (cfg_uints(p, u2, 2, &used, 0) < 2 || (j = u2[0], sl2 = u2[1], j >= NSCENES))
                    continue;
                scenes[j].used = 1, scenes[j].bypass = sl2 & SCENE_BYPASS;
                d = scenes[j].mix, max = NSCENE_MIX;
                for (k2 = 0; k2 < max; k2++)    /* a short line: the rest as the track has them */
                    d[k2] = mix[scene_mix[k2]];
                k2 = 0;
            } else {
                if (cfg_uints(p, u2, 2, &used, 0) < 2 || (j = u2[0], sl2 = u2[1], j >= NSCENES || sl2 >= NSLOTS))
                    continue;
                d = scenes[j].v[sl2], max = MAX_VALUES;
            }
            for (p += used; p < e && k2 < max; p = q) {
                float v = cfg_num(p, &q);
                if (q == p)
                    break;
                d[k2++] = v;
            }
            if (d != scenes[j].mix)
                scenes[j].nv[sl2] = (uint8_t)k2;
            else if (cfg_lfo_old && k2 > SCENE_L1RATE)   /* (its LFO rate in the old list) */
                d[SCENE_L1RATE] = lfo_rate_old(d[SCENE_L1RATE]);
            continue;
        }
        if (*p == 'B' && cfg_uints(p, &s, 1, 0, 0) == 1) {
            ui.bypass = s & (0x1F | MFX_BYPASS_ALL) & ~(trk - tracks < 2 ? 1u << S_FX2 : 0);   /* (a send's: never from a song) */
            continue;
        }
        if (*p == 'F') {                    /* "F a b c": its MIDI FX's order (S_MFX + a first) */
            unsigned o[NMFX], k;
            if (cfg_uints(p, o, NMFX, 0, 0) == NMFX)
                for (k = 0; k < NMFX; k++)
                    trk->mfx_ord[k] = (uint8_t)o[k];
            continue;
        }
        if (*p == 'M') {
            dst = mix, p++;
        } else {
            {                               /* "%u %15s": the slot, then the module's name */
                int used, l = 0;
                if (*p < '0' || *p > '9' || cfg_uints(p, &s, 1, &used, 1) != 1 || s >= NSLOTS || p[used - 1] != ' ')
                    continue;
                while (l < 15 && p[used + l] && p[used + l] != ' ' && p[used + l] != '\t' && p[used + l] != '\r')
                    name[l] = p[used + l], l++;
                if (!l)
                    continue;
                name[l] = 0;
            }
            sl = &slots[s];
            sl->missing[0] = 0;
            if ((sl->file = find_file(name, slot_kind[s])) < 0) {
                /* not on the disk: the slot plays empty, the song keeps it (as the OP-1 firmwares) */
                snprintf(sl->missing, sizeof sl->missing, "%s", name);
                if (!cfg_missing++)
                    snprintf(status, sizeof status, "T%u %.12s: not on disk, kept", (unsigned)(trk - tracks) + 1, name);
            }
            p = strchr(p, ' ') + 1;         /* past the slot, then the name: the values */
            p += strlen(name);
            dst = sl->value;
        }
        while (p < e && k < (sl ? (unsigned)MAX_VALUES : (unsigned)NMIX)) {
            char *q;
            float v = cfg_num(p, &q);
            if (q == p)
                break;
            if (sl)
                dst[k] = v;
            else if (mix_file[k] < X_GLOBAL)    /* not Shuttle's settings (SET.CFG) */
                dst[mix_file[k]] = v;
            k++;
            p = q;
        }
        if (sl)
            sl->nvalues = k;                /* load_all keeps them if the count matches */
    }
    if (*cfg_p)
        return 1;
    for (s = 0; s < NMIX; s++)              /* MIX's, kept in range (a NaN: the default) */
        if (!(mix[s] >= mix_params[s].min && mix[s] <= mix_params[s].max))
            mix[s] = mix[s] > mix_params[s].max ? mix_params[s].max : mix[s] < mix_params[s].min ? mix_params[s].min : mix_params[s].def;
    if (cfg_track < 0) {                    /* a scene with no mix (an older song): the song's */
        unsigned j;
        for (j = 0; j < NSETS; j++)
            if (sets[j].used && !sets[j].has_mix)
                smix_take(sets[j].mix), sets[j].has_mix = 1;
    }
    if (cfg_track < 0 && !cfg_set_seen) {    /* older song without "A": light a scene if all tracks match it */
        unsigned j;
        for (j = 0; j < NSETS; j++) {
            int ok = 1, any = 0;
            if (!sets[j].used)
                continue;
            for (t = 0; t < NTRACKS; t++) {
                int has = 0;
                for (s = 0; s < NSLOTS; s++)
                    has |= tracks[t].slots_[s].file >= 0;
                if (!has)
                    continue;
                any = 1;
                if (!tracks[t].scenes_[tracks[t].scene_].used || sets[j].state[t] != tracks[t].scene_)
                    ok = 0;
            }
            if (any && ok) {
                set_on = (int)j;
                break;
            }
        }
    }
    for (t = 0; t < NTRACKS; t++) {         /* a state with no "m" for a slot: the live module (as */
        unsigned j;                         /* every state was before modules in states) */
        if (cfg_track >= 0 && t != (unsigned)cfg_track)
            continue;
        track_use(t);
        for (j = 0; j < NSCENES; j++)
            for (s = 0; s < NSLOTS; s++)
                if (scenes[j].used && slot_stated(s) && !(scenes[j].has_file >> s & 1)) {
                    scenes[j].has_file |= (uint8_t)(1u << s), scenes[j].file[s] = (int16_t)slots[s].file;
                    memcpy(scenes[j].mname[s], slots[s].file < 0 ? slots[s].missing : "", slots[s].file < 0 ? 16 : 1);
                }
    }
    if (cfg_missing > 1)
        snprintf(status, sizeof status, "%u modules not on the disk, kept", cfg_missing);
    track_use(focus_track);
    return 0;
}

#endif
