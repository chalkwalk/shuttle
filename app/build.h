/* Shuttle (main.c), building a song behind the one playing (docs/design/
 * 2026-11-26-second-deck-design.md, goal 1): the background deck (deck.h) gets a song from its file
 * a piece at a time, each piece only where a block leaves room for it (ui_room), as the cued read
 * does: a sector of the file, the song's begin, 16 of its lines, one slot's module (made and given
 * its values), then its sample files a sector at a time. Part of main.c, included once after
 * samples.h. SPDX-License-Identifier: MIT
 *
 * The file is read into cfg_buf (songload.h) and parsed there; a song loaded in front meanwhile
 * (any cfg_load) overwrites it, and the build reads its file again (cfg_gen). Once its lines are
 * in, the background deck holds them and only its slots are left. The deck is ready (a cut away)
 * once every slot is made; its samples go on loading after (what is unread at the cut is read by
 * today's job, samples.h, the source silent till whole, as after any load).
 *
 * The slow starts. Each module's start measured on the unit (files[].start, warm_starts, RAM-run of
 * 9465a50, 2026-11-26), over 0.1 ms, with its state: grains 5.99 ms (1126 KB), delay 3.00 (563 KB),
 * wavetable 1.57 (265 KB), reverb 1.20 (176 KB), macro 0.63 (25 KB), speech 0.40 (92 KB), pluck 0.20
 * (35 KB), resonator 0.20 (96 KB), wavedrum 0.19 (3 KB), gm 0.14 (65 KB); the rest 0.09 or less.
 * Clearing the state is nearly all of it (~190 MB/s), so the builder clears a big state itself,
 * 16 KB a piece (~0.09 ms), and then calls create on it: no step in the module ABI. What create
 * itself takes is measured too (files[].create) and a piece that makes a module waits for that much
 * room; create still over 0.1 ms: macro (~0.5 ms a voice, a mono engine: every voice in its piece)
 * and wavedrum (~0.18). Under a heavy song they may never find the room; the cut then makes them in
 * its stall (deck_build_finish), as today. */
#ifndef SHUTTLE_BUILD_H
#define SHUTTLE_BUILD_H

enum { BD_READ, BD_BEGIN, BD_LINES, BD_SLOTS, BD_SAMPLES, BD_DONE };
#define ZERO_PIECE      16384               /* bytes of a state cleared a piece (~0.09 ms) */
static struct {
    unsigned song, phase, got, n, piece, keep, gen, open, size;
    unsigned prep, roomed, nmem, zi, zdone, zsize;  /* the slot's: pool ready; rooms made, how many, cleared */
    unsigned sub;                           /* the begin's part: the check, each track, the song's */
    unsigned uns;                           /* read from its .UNS: unsaved once built */
    unsigned blank;                         /* a new song: no file, every track empty (the review B11) */
    float bpm;                              /* ... at the tempo heard when it began */
    uint32_t budget;                        /* this piece's room (deck_build_tick), else unbounded */
    void *mem[VOICES_MAX];
    FIL f;
} bld;
static uint32_t build_piece = CYCLES_PER_MS * 6 / 10;   /* a piece's cost: the worst lately seen */
static uint32_t build_worst[BD_DONE + 2];   /* each phase's slowest piece, and a making piece's (the
                                             * last: [BD_DONE + 1]): the lab reads them (peek) */
static volatile int build_worst_file = -1;           /* the slowest making piece's module (files[]) */

static void deck_build_close(void)
{
    if (bld.open)
        f_close(&bld.f);
    bld.open = 0;
}
static void deck_build_fail(const char *why)
{
    deck_build_close();
    decks[deck_bg()].building = 0, decks[deck_bg()].ready = 0;
    if (song_due == bld.song)
        song_due = 0, patch_shown = patch;  /* its cut: called off (not a slow load at the grid) */
    if (glide_song == bld.song)
        tempo_ramp_off();
    snprintf(status, sizeof status, "%s %s", song_short(bld.song), why);
}

/* Song n into the background deck, beginning now: 0 (and the status says why) if it can't be. */
static int deck_build_start(unsigned n)
{
    char path[PATH_LEN];
    if (!n || n >= SONG_MAX)
        return 0;
    if (n == patch) {
        snprintf(status, sizeof status, "%s is playing", song_short(n));
        return 0;
    }
    if (msc.mounted) {
        snprintf(status, sizeof status, "%s: eject the disk first", song_short(n));
        return 0;
    }
    if (keep_song == n + 1)                 /* KEEP's text, not on the disk yet */
        keep_all();
    patch_path(path, n);
    bld.blank = 0;
    bld.uns = (unsigned)uns_find(path, n);  /* left unsaved: as it was left (the review, A1) */
    deck_build_close();
    if (!patch_exists(n) || f_open(&bld.f, path, FA_READ) != FR_OK) {
        snprintf(status, sizeof status, "%s: no file", song_short(n));
        return 0;
    }
    bld.open = 1, bld.size = (unsigned)f_size(&bld.f);
    if (!cfg_room(bld.size)) {              /* (said: no room for the song's text) */
        deck_build_close();
        return 0;
    }
    bld.song = n, bld.phase = BD_READ, bld.got = 0, bld.gen = cfg_gen, bld.budget = ~0u;
    decks[deck_bg()].building = 1, decks[deck_bg()].ready = 0, decks[deck_bg()].fresh = 1;
    decks[deck_bg()].entry_scene = 0, decks[deck_bg()].entry_mute = 0;
    snprintf(status, sizeof status, "%s loading", song_short(n));
    return 1;
}

/* A new song while playing (the user, 2026-11-27, the review B11): built behind from no text (every
 * track empty, as cfg_load(0)), at the tempo heard, the sends ready as OK's new song has them; the
 * cut to it lands on T1's VOICE (deck_cut). Slot n is a free one. */
static void set_leave(void);
static int deck_build_blank(unsigned n)
{
    if (!n || n >= SONG_MAX || n == patch || patch_exists(n))
        return 0;
    deck_build_close();
    bld.blank = 1, bld.uns = 0, bld.bpm = mix[X_TEMPO];
    bld.song = n, bld.phase = BD_BEGIN, bld.sub = 0, bld.got = bld.n = bld.size = 0, bld.gen = cfg_gen, bld.budget = ~0u;
    decks[deck_bg()].building = 1, decks[deck_bg()].ready = 0, decks[deck_bg()].fresh = 1;
    decks[deck_bg()].entry_scene = 0, decks[deck_bg()].entry_mute = 0;
    return 1;
}

static unsigned deck_build_pct(void)
{
    const struct deck *d = &decks[deck_bg()];
    if (!d->building)
        return d->ready ? 100 : 0;
    switch (bld.phase) {
    case BD_READ:   return bld.size ? 10 * bld.got / bld.size : 0;
    case BD_BEGIN:  return 10;
    case BD_LINES:  return 10 + (unsigned)(30u * (unsigned)(cfg_p - cfg_buf) / (bld.n ? bld.n : 1));
    case BD_SLOTS:  return 40 + 50 * bld.piece / LOAD_PIECES;
    case BD_SAMPLES: return 95;
    }
    return 100;
}

/* A file source of the background deck still to read (the names mean it) */
static int deck_build_smp_left(void)
{
    unsigned t, i;
    for (t = 0; t <= SMP_STAGE; t++)
        for (i = 0; i < MOD_SOURCES; i++)
            if (smp[t][i].kind == SMP_FILE && smp[t][i].loading)
                return 1;
    return 0;
}

/* The slot of the next piece, if it makes a module from its file: its descriptor and instances
 * (a mono engine's voices), else 0. The names mean the background deck. */
static const struct mod_desc *deck_build_desc(unsigned *n, unsigned *t, unsigned *s)
{
    const struct mod_desc *d;
    const struct slot *sl;
    const char *err;
    load_where(bld.piece, t, s);
    sl = &tracks[*t].slots_[*s];
    if ((bld.piece < 2 && bld.keep >> bld.piece & 1) || sl->file < 0)
        return 0;                           /* a send kept, or nothing to make */
    if (!(d = file_desc(sl->file, &err)) || d->kind != slot_kind[*s])
        return 0;
    *n = 1;
    if (*s == S_ENGINE && d->flags & MOD_F_MONO) {
        unsigned v = (unsigned)((&tracks[*t] == trk ? mix[X_VOICES] : tracks[*t].vlim) + 0.5f);
        *n = v < 1 ? 1 : v > VOICES_MAX ? VOICES_MAX : v;
    }
    return d;
}
/* The rooms of the next piece's module and voices, when its state is big: cleared a piece at a time
 * before it is made (load_slot then makes it on them; mod_alloc in the same order it would). */
static void deck_build_rooms(void)
{
    unsigned n, t, s;
    const struct mod_desc *d = deck_build_desc(&n, &t, &s);
    bld.roomed = 1, bld.nmem = 0, bld.zi = 0, bld.zdone = 0;
    if (!d || d->state_size <= ZERO_PIECE)
        return;                             /* (a small one: cleared as it is made) */
    bld.zsize = d->state_size;
    while (bld.nmem < n && (bld.mem[bld.nmem] = mod_room(d)) != 0)
        bld.nmem++;
}
/* The room the next piece needs: a module's making as measured (each instance; files[].create) and
 * its values, else the pieces' own worst. Never fitting, it waits for the cut (deck_build_finish). */
static uint32_t deck_build_need(void)
{
    const struct mod_desc *d;
    unsigned n = 1, t, s;
    uint32_t c;
    if (bld.phase != BD_SLOTS || !bld.prep || (bld.roomed && bld.zi < bld.nmem))
        return build_piece;
    deck_enter(deck_bg());
    d = deck_build_desc(&n, &t, &s);
    if (d && !bld.roomed && d->state_size > ZERO_PIECE)
        d = 0;                              /* (this piece only makes its rooms and clears) */
    c = d ? (files[tracks[t].slots_[s].file].create ? files[tracks[t].slots_[s].file].create
                                                    : files[tracks[t].slots_[s].file].start) * n : 0;
    deck_leave();
    c = c + c / 4 + BLOCK_CYCLES / 16;
    return c > build_piece ? c : build_piece;
}

/* One piece of the build (between two blocks, never inside deck_enter): 1 while work is left. */
static int deck_build_step(void)
{
    uint32_t t0 = TSCL, c;
    unsigned bg = deck_bg(), ph0 = bld.phase;
    int made = 0, mfile = -1;
    UINT k = 0;
    if (!decks[bg].building || deck_entered)
        return 0;
    if (tail_blocks)
        return 1;                           /* the old song's tails ring on in this deck: after them */
    if (bld.phase <= BD_LINES && bld.gen != cfg_gen) {    /* a song loaded in front: cfg_buf is its */
        char path[PATH_LEN];
        deck_build_close();
        patch_path(path, bld.song);
        bld.uns = (unsigned)uns_find(path, bld.song);
        if (f_open(&bld.f, path, FA_READ) != FR_OK) {
            deck_build_fail("lost its file");
            return 0;
        }
        bld.open = 1;
        if (!cfg_room((unsigned)f_size(&bld.f))) {
            deck_build_close();
            deck_build_fail("no room for its text");
            return 0;
        }
        bld.open = 1, bld.phase = BD_READ, bld.got = 0, bld.gen = cfg_gen;
        return 1;                           /* (the open: a piece of its own) */
    }
    switch (bld.phase) {
    case BD_READ:                           /* a sector of the file */
        if (f_read(&bld.f, cfg_buf + bld.got, bld.got + 512 <= cfg_cap ? 512 : (UINT)(cfg_cap - bld.got), &k) != FR_OK
            || bld.got + k >= cfg_cap) {
            deck_build_fail("unreadable");
            return 0;
        }
        WORK(WK_SECTOR, 1);
        if (bld.got += k, k < 512)
            deck_build_close(), bld.n = bld.got, bld.phase = BD_BEGIN, bld.sub = 0;
        break;
    case BD_BEGIN: {                        /* the text checked, each track behind emptied, the song's part */
        int ok = 1;
        deck_enter(bg);
        if (bld.sub == 0)
            ok = cfg_begin_check(cfg_buf, bld.n);
        else if (bld.sub <= NTRACKS)
            cfg_begin_track(NTRACKS - bld.sub);
        else
            cfg_begin_song(), bld.phase = BD_LINES;
        deck_leave();
        bld.sub++, bld.gen = cfg_gen;
        if (!ok) {
            deck_build_fail("not read");
            return 0;
        }
        break;
    }
    case BD_LINES: {                        /* up to 16 lines, as many as the room has time for */
        unsigned i;
        deck_enter(bg);
        for (i = 0; i < 16; i++) {
            if (!cfg_load_lines(1)) {
                patch = bld.song;           /* (its slot: the song may not say it) */
                song_dirty = bld.uns, recover_kept = 0;
                if (bld.blank) {            /* a new song: the tempo heard, the sends ready */
                    unsigned t;
                    song_name[0] = 0, mix[X_TEMPO] = bld.bpm, focus_track = 0, key_group = 0, solo_t = -1;
                    for (t = 0; t < NTRACKS; t++)
                        tracks[t].send = tracks[t].send2 = 0;
                    tracks[0].slots_[S_FX2].file = find_file("reverb", MOD_EFFECT);
                    tracks[1].slots_[S_FX2].file = find_file("delay", MOD_EFFECT);
                    for (t = 0; t < 2; t++)
                        tracks[t].slots_[S_FX2].nvalues = 0, tracks[t].slots_[S_FX2].missing[0] = 0;
                }
                bld.phase = BD_SLOTS, bld.piece = 0, bld.prep = 0, bld.roomed = 0;
                break;
            }
            if (TSCL - t0 > bld.budget)
                break;
        }
        deck_leave();
        break;
    }
    case BD_SLOTS:                          /* the pool; then each slot: its state cleared, its module made */
        deck_enter(bg);
        if (!bld.prep)
            load_prep(&bld.keep), bld.prep = 1;
        else {
            if (!bld.roomed)
                deck_build_rooms();
            if (bld.zi < bld.nmem) {        /* 16 KB of a state */
                unsigned n = bld.zsize - bld.zdone < ZERO_PIECE ? bld.zsize - bld.zdone : ZERO_PIECE;
                mod_zero((uint8_t *)bld.mem[bld.zi] + bld.zdone, n);
                WORK(WK_ZERO, n);
                if ((bld.zdone += n) >= bld.zsize)
                    bld.zi++, bld.zdone = 0;
            } else {                        /* made on it, given its values */
                unsigned t, s;
                load_where(bld.piece, &t, &s);
                mfile = tracks[t].slots_[s].file;
                memcpy(load_mem, bld.mem, sizeof load_mem), load_nmem = bld.nmem;
                load_piece_slot(bld.piece++, &bld.keep);
                load_nmem = 0, bld.roomed = 0, made = 1;
            }
        }
        if (bld.piece == LOAD_PIECES)       /* the states' other modules: their rooms, parked */
            while (park_make_next())        /* (taken, not zeroed: quick) */
                ;
        deck_leave();
        if (bld.piece == LOAD_PIECES) {
            decks[bg].ready = 1, bld.phase = BD_SAMPLES;
            snprintf(status, sizeof status, "%s ready: OK cuts", song_short(bld.song));
        }
        break;
    case BD_SAMPLES:                        /* its sample files, a sector a piece */
        deck_enter(bg);
        if (!deck_build_smp_left())
            bld.phase = BD_DONE;
        else if (smp_job.t < 0)
            smp_job_start();                /* (the open and the header: a piece) */
        else if (smp_job.d == bg) {
            smp_step_bytes = 0;
            smp_job_read(512);
            WORK(WK_SECTOR, 1);
        }                                   /* (else the current deck's file first) */
        deck_leave();
        if (bld.phase == BD_DONE)
            decks[bg].building = 0;
        break;
    }
    c = TSCL - t0;
    {
        unsigned ph = made ? BD_DONE + 1 : ph0;
        if (c > build_worst[ph])
            build_worst[ph] = c, build_worst_file = made ? mfile : build_worst_file;
    }
    if (made)                               /* (a module's making has its own measure: files[].create) */
        c = 0;
    build_piece = c > build_piece ? c : build_piece - build_piece / 32;     /* (a slow one forgotten slowly) */
    if (build_piece < CYCLES_PER_MS / 5)
        build_piece = CYCLES_PER_MS / 5;
    return decks[bg].building;
}

/* What is left of the build but its samples, at once (the cut's fallback, in its stall). */
static void deck_build_finish(void)
{
    tail_blocks = 0;                        /* (the tails' deck is built over: they end) */
    while (decks[deck_bg()].building && bld.phase < BD_SAMPLES && deck_build_step())
        ;
}

/* From the main loop: a piece where the pass has room for one. */
static void deck_build_tick(void)
{
    int32_t room;
    if (!decks[deck_bg()].building || spiflash_inflight)
        return;
    if (ui.running && blk_n - show_blk > 2)
        return;                             /* the panel has waited: its turn first (else the governor
                                             * sees it starved and takes voices: 2026-11-26) */
    room = ui_room();
    if (ui.running && room <= (int32_t)deck_build_need())
        return;
    bld.budget = ui.running ? (uint32_t)room - BLOCK_CYCLES / 16 : ~0u;
    deck_build_step();
    bld.budget = ~0u;
}

/* The background deck emptied: a new song's, every module gone (its pool), its samples freed. */
static void deck_build_clear(void)
{
    unsigned bg = deck_bg();
    deck_build_close();
    decks[bg].building = decks[bg].ready = 0, tail_blocks = 0, view_bg = 0;
    decks[bg].entry_scene = 0, decks[bg].entry_mute = 0;
    deck_enter(bg);
    cfg_load_begin(cfg_buf, 0);
    cfg_load_lines(~0u);
    patch = 0, song_name[0] = 0;
    load_all_deck();
    deck_leave();
}

static int deck_cut_due(void);
static void fx_run(unsigned s, float *l, float *r);
static void send_run(float *l, float *r);
/* The tick where a cut cued now fires (song_go: the load's lead before its grid point, as shuttle_block
 * finds it): the first one still to come. */
static uint32_t deck_cut_end(void)
{
    float ms = (float)load_all_t / CYCLES_PER_MS;
    uint32_t lead = 1 + (uint32_t)((ms > 25 ? ms : 25) * (CLOCK_RATE / 1000.0f) / clk.tick_len), g = grid_ticks();
    uint32_t at = clk.pos + lead;           /* (clk.pos: the next tick's, the first that may fire) */
    at = (at + g - 1) / g * g;
    return at - lead;
}
/* A cut built in time whose beat's fade is done: no stall's fade, the tails ring through it. A
 * press with no beat left ("now", or just before the grid) takes today's fade and drain, and no
 * tails (they would come in after the silence: a click) */
static int deck_cut_smooth(void) { return deck_cut_due() && decks[deck_bg()].ready && deck_fade <= 0.0f; }
/* A cut to a ready deck whose engines are still fading (a "now": two blocks): it waits for them,
 * then cuts as on the grid, the tails ringing; no stall */
static int deck_cut_fading(void) { return deck_cut_due() && decks[deck_bg()].ready && ui.running && deck_fade > 0.0f; }

/* The tempo at a cut (the cue setup, X_CUT_TEMPO): jump (the new song's own), transfer (the tempo
 * playing), meet (the old song glides to the mean over the 4 bars before the cut, or what is left;
 * the new one from the mean to its own over the 4 after), glide first (the old song glides to the
 * new one's over 4 or 8 bars from the press; the cut is the next press). A ramp is in ticks. */
static unsigned cut_mode;                   /* (ramp_on, glide_song: deck.h) */
static float ramp_from, ramp_to, cut_was_tempo;
static double ramp_t0, ramp_len;
static double clk_now(void) { return clk.pos - clk.phase / clk.tick_len; }  /* this block's end, in ticks */
static unsigned bar_ticks(void) { return beat_ticks() * (host_time.meter ? host_time.meter : 4); }
static void tempo_ramp(unsigned kind, float to, double t0, double len)
{
    ramp_on = kind, ramp_from = mix[X_TEMPO], ramp_to = to, ramp_t0 = t0, ramp_len = len;
}
static void tempo_ramp_step(void)
{
    double f;
    float bpm;
    if (!ramp_on)
        return;
    if (!clk.running) {
        tempo_ramp_off();                   /* a stop: the tempo stays where it got to */
        return;
    }
    if (ramp_on == RAMP_MEET && !deck_cut_due()) {
        ramp_on = RAMP_OFF;                 /* (called off: the tempo stays where it got to) */
        return;
    }
    f = ramp_len > 0 ? (clk_now() - ramp_t0) / ramp_len : 1;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    bpm = ramp_from + (ramp_to - ramp_from) * (float)f;
    if (fabsf(bpm - mix[X_TEMPO]) >= 0.01f || f >= 1)
        set_tempo(bpm);
    if (f >= 1) {
        if (ramp_on == RAMP_GLIDE)
            snprintf(status, sizeof status, "%s at %.0f: OK cuts", song_short(deck_bg_song()), bpm);
        ramp_on = RAMP_OFF;
    }
}
/* The background view (the second deck): its title, its entry scene and mutes, its palette; built
 * inside deck_enter(deck_bg()), so the names are its own */
static const char *cue_label(unsigned i, float x) { return i < 3 ? mix_label(cue_map[i], x) : 0; }
static void deck_view_patch(struct shuttle_view *v)
{
    unsigned t, m = decks[deck_on].entry_mute;
    v->bg = 1;
    snprintf(v->song, sizeof v->song, "BACKGROUND %.4s", song_short(patch));
    v->patch = v->patch_shown;              /* (no "?": the list is the current song's) */
    if (decks[deck_on].entry_scene)
        v->set_no = (unsigned)decks[deck_on].entry_scene;
    if (m & 0x80)
        for (t = 0; t < NTRACKS; t++)
            v->col[t].muted = m >> t & 1, v->col[t].mute_dev = 0, v->col[t].due = 0;
    {                                       /* the knobs: the cut's setup on 1-3 (actions.h UI_LEVEL) */
        static struct mod_param p[3];
        static float val[3];
        for (t = 0; t < 3; t++)
            p[t] = mix_params[cue_map[t]], val[t] = mix[cue_map[t]];
        v->params = p, v->values = val, v->nparams = 3, v->type_param = 0, v->mixer = 0;
        v->label = cue_label, v->mod_name = "cut";
    }
}
static int deck_bg_fresh(void) { return deck_bg_song() && decks[deck_bg()].fresh; }
/* Key match: the interval (-5..+6) that moves a song in key `from` to key `to` */
static int key_interval(unsigned from, unsigned to)
{
    int d = (((int)to - (int)from) % 12 + 12) % 12;
    return d > 6 ? d - 12 : d;
}
/* Each block: the fade toward a cued cut, over the last beat before it fires (from the press, if
 * that came inside the beat), never more than half a step a block; called off, back up at once. */
static void deck_fade_step(void)
{
    tempo_ramp_step();
    deck_fade_was = deck_fade;
    if (deck_cut_due() && ui.running && (song_go || (launch_grid && decks[deck_bg()].ready))) {
        /* (clk.pos: the next tick, clk.phase frames after this block's end) */
        double end = song_go ? clk.pos : deck_cut_end(), now = clk.pos - clk.phase / clk.tick_len;
        double beat = beat_ticks();
        float f;
        if (deck_fade >= 1.0f)              /* (begun: from the beat's start, or now if later) */
            deck_fade_t0 = end - beat > now - (double)BLOCK_FRAMES / clk.tick_len ? end - beat
                         : now - (double)BLOCK_FRAMES / clk.tick_len;
        f = song_go || now >= end ? 0.0f : now <= deck_fade_t0 ? 1.0f : (float)((end - now) / (end - deck_fade_t0));
        if (f < deck_fade_was - 0.5f)
            f = deck_fade_was - 0.5f;       /* (at least two blocks: no click) */
        deck_fade = f < 0.001f ? 0.0f : f;
    } else if (deck_fade < 1.0f)
        deck_fade = deck_fade + 0.25f < 1.0f ? deck_fade + 0.25f : 1.0f;
}
/* After a cut: the old song's inserts (FX A) and sends behind, fed silence, into l, r; over once
 * they stay under -90 dBFS for 0.5 s, or after 10 s. Its engines play no more. */
static void deck_tails(float *l, float *r)
{
    static float tl[BLOCK_FRAMES], tr[BLOCK_FRAMES], sl[BLOCK_FRAMES], sr[BLOCK_FRAMES], bl[BLOCK_FRAMES], br[BLOCK_FRAMES];
    unsigned t, i;
    float pk = 0;
    uint32_t c0 = TSCL;
    float g0 = tail_g, dg;
    if (deck_entered)
        return;
    if (c0 - tail_t0 + tail_cyc > TAIL_ROOM)
        tail_g = 0.0f;                      /* no room: out over this block (more would be late) */
    dg = (tail_g - g0) / BLOCK_FRAMES;
    memset(sl, 0, sizeof sl), memset(sr, 0, sizeof sr), memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
    deck_enter(deck_bg());
    for (t = 0; t < NTRACKS; t++) {
        float g, p, gl, gr, sd, sd2;
        if (!tracks[t].slots_[S_FX1].mem && !(t < 2 && tracks[t].slots_[S_FX2].mem))
            continue;
        track_use(t);
        memset(tl, 0, sizeof tl), memset(tr, 0, sizeof tr);
        fx_run(S_FX1, tl, tr);
        g = trk->level / 100.0f * trk->gain, p = trk->pan / 100.0f, sd = trk->send / 100.0f, sd2 = trk->send2 / 100.0f;
        gl = g * (p > 0 ? 1 - p : 1), gr = g * (p < 0 ? 1 + p : 1);
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float k = g0 + dg * (float)(i + 1), x = k * gl * tl[i], y = k * gr * tr[i];
            l[i] += x, r[i] += y;
            sl[i] += sd * x, sr[i] += sd * y, bl[i] += sd2 * x, br[i] += sd2 * y;
            pk = fmaxf(pk, fabsf(x) + fabsf(y));
        }
    }
    track_use(0), send_run(sl, sr);
    track_use(1), send_run(bl, br);
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float k = g0 + dg * (float)(i + 1);
        sl[i] = k * (sl[i] + bl[i]), sr[i] = k * (sr[i] + br[i]), bl[i] = br[i] = 0;
        l[i] += sl[i], r[i] += sr[i];
        pk = fmaxf(pk, fabsf(sl[i]) + fabsf(sr[i]) + fabsf(bl[i]) + fabsf(br[i]));
    }
    deck_leave();
    tail_quiet = pk < 3.16e-5f ? tail_quiet + 1 : 0;
    if (tail_quiet >= TAIL_QUIET || !--tail_blocks || tail_g <= 0.0f)
        tail_blocks = 0;
    tail_cyc = TSCL - c0;
}

/* The song of the background deck, building or built; 0 none. */
static unsigned deck_bg_song(void)
{
    const struct deck *d = &decks[deck_bg()];
    return d->building ? bld.song : d->ready ? deck_saved[deck_bg()].patch : 0;
}
/* A cut is what waits: the song cued is the background's. */
static int deck_cut_due(void) { return song_due && !back_due && song_due == deck_bg_song(); }

/* The cut, at a block's start (the main loop's song_go, in the stall the old song has faded into;
 * or at once, stopped): the background deck becomes current, the current one goes behind as it is,
 * a cut away. What the build has not done is done now (the fallback, as today's switch). */
static void deck_cut(void)
{
    unsigned t, n, bg = deck_bg(), blank;
    int smooth = deck_cut_smooth();         /* (before song_due goes) */
    song_due = 0;
    busy_void = 2, pass_stall = 1;          /* a stall on purpose, as a load's: not the music's */
    if (!decks[bg].ready)                   /* the rest of the build, in the stall */
        deck_build_finish();
    if (!decks[bg].ready)                   /* (it failed: the status says why) */
        return;
    keep_all();                             /* (a KEEP's text: the old song's, before the switch) */
    blank = bld.blank && bld.song == deck_bg_song(), bld.blank = 0;
    if (song_dirty && patch && patch < SONG_MAX && !wait_unsaved(patch))   /* its unsaved work kept */
        snprintf(status, sizeof status, "%s: unsaved, no room to keep it", song_short(patch));
    spread_drop();
    for (t = 0; t < NTRACKS; t++) {         /* the old song's notes end: its engines wait behind */
        track_use(t);
        for (n = 0; n < 128; n++)
            if (sounding[n])
                route(0x80, (uint8_t)n, 0);
        out_off();
    }
    track_use(focus_track);
    smp_instr_off();                        /* an instrument on its way was the old song's */
    {
        float was = mix[X_TEMPO];           /* (a meet: the mean, reached) */
        int heard = key_root_of(mix[X_KEY]);   /* its key, as it sounds (-1: none) */
        unsigned old = deck_cur, ramped = ramp_on == RAMP_MEET || ramp_on == RAMP_GLIDE || glide_song;
        ramp_on = RAMP_OFF, glide_song = 0;
        deck_cur ^= 1, deck_switch(deck_cur);
        /* the old song behind: its own tempo again (a transfer or meet that brought it, a ramp
         * before this cut) */
        if (decks[old].tempo_own > 0)
            deck_saved[old].mix[X_TEMPO] = decks[old].tempo_own;
        else if (ramped)
            deck_saved[old].mix[X_TEMPO] = cut_was_tempo;
        decks[deck_cur].tempo_own = mix[X_TEMPO], decks[deck_cur].fresh = 0;
        if (heard >= 0)
            heard = (heard + decks[old].xpose + 12) % 12;
        decks[deck_cur].xpose = mix[X_CUT_KEY] > 0.5f && cut_mode && heard >= 0 && key_root_of(mix[X_KEY]) >= 0
                                ? key_interval((unsigned)key_root_of(mix[X_KEY]), (unsigned)heard) : 0;   /* (none: no shift) */
        key_land();
        if (cut_mode && (int)(mix[X_CUT_TEMPO] + 0.5f) == 1)
            set_tempo(was);                 /* transfer */
        else if (cut_mode && (int)(mix[X_CUT_TEMPO] + 0.5f) == 2 && fabsf(was - mix[X_TEMPO]) > 0.01f) {
            float own = mix[X_TEMPO];       /* meet: from the mean to its own over 4 bars */
            set_tempo(was);
            tempo_ramp(RAMP_AFTER, own, clk.pos, 4.0 * bar_ticks());
        } else
            set_tempo(mix[X_TEMPO]);        /* jump */
        cut_mode = 0;
    }
    deck_fade = deck_fade_was = 1.0f;       /* the new song unfaded; the old one rings on behind */
    tail_blocks = smooth ? TAIL_MAX : 0, tail_quiet = 0, tail_g = 1.0f, tail_cyc = tail_last;
    decks[deck_cur].building = decks[deck_cur].ready = 0;   /* (its samples go on in today's job) */
    decks[deck_bg()].building = 0, decks[deck_bg()].ready = 1;
    patch_shown = patch, load_gen++;
    if (patch && patch < SONG_MAX && !blank)
        song_ld[patch] = song_tick(), idx_touch(patch);
    for (t = 0; t < NTRACKS; t++)
        tracks[t].pgm_sent = 0;             /* each external synth: the song's programs again (the song's
                                             * own number no longer goes out: the user, round 2) */
    smp_pool_retry();
    loops_retry();                          /* (and the loops' takes: neither is read behind) */
    view_bg = 0;                            /* (its view: the song heard now, recoloured) */
    if (decks[deck_cur].entry_scene && sets[decks[deck_cur].entry_scene - 1].used)
        set_due = decks[deck_cur].entry_scene - 1, launch_pos = clk.pos, launch();  /* its entry */
    if (decks[deck_cur].entry_mute & 0x80)
        for (t = 0; t < NTRACKS; t++)
            if (tracks[t].muted != (decks[deck_cur].entry_mute >> t & 1))
                tracks[t].mute_due = 0, mute_flip(t);
    decks[deck_cur].entry_scene = 0, decks[deck_cur].entry_mute = 0;
    bk_drop(), bk.kind = BK_CUT, bk.k = deck_saved[deck_bg()].patch;   /* (the song it left) */
    if (blank) {                            /* the panel on T1's VOICE, to choose a sound */
        set_leave();
        focus_track = 0, track_use(0), ui.focus = ST_VOICE, ui.face = UI_SOUND_FACE;
    }
    else
        land_voice();                       /* (any song cut to: VOICE, as a load) */
    snprintf(status, sizeof status, "%s", blank ? "a new song: T1 VOICE" : song_called(patch));
    bk_note();
    list_land(patch, blank);                /* (a new song: a detour from a list running) */
    if (list_run >= 0 && !list_detour && list_next_song && list_next_song != patch && list_next_song != deck_bg_song())
        deck_build_start(list_next_song);      /* a list run: its next behind, one press from a cut (a
                                             * detour: the song left stays behind, for BACK) */
}
/* Stopped (or no grid): the cut now, faded first. */
static void deck_cut_now(void)
{
    song_go = 0;
    audio_drain();
    deck_cut();
}
/* The cut cued for the grid (OK on the background's song, TRACKS + OK, BACK after a cut); not
 * playing, or no grid: now. 0 if there is no background song. */
/* Cue the cut to the song behind; setup: with the cue setup (0: as it was, BACK's cut back) */
static int deck_cue(int setup)
{
    unsigned n = deck_bg_song(), mode = (unsigned)(mix[X_CUT_TEMPO] + 0.5f);
    float to = deck_saved[deck_bg()].mix[X_TEMPO];
    if (!n)
        return 0;
    cut_mode = (unsigned)setup;
    if (setup && mode == 3 && glide_song != n && ui.running && fabsf(to - mix[X_TEMPO]) > 0.01f) {
        cut_was_tempo = mix[X_TEMPO], glide_song = n;   /* glide first: the press glides; the next cuts */
        tempo_ramp(RAMP_GLIDE, to, clk_now(), (mix[X_CUT_BARS] > 0.5f ? 8.0 : 4.0) * bar_ticks());
        snprintf(status, sizeof status, "to %.0f for %s  OK: cut", to, song_short(n));
        return 1;
    }
    song_due = n, back_due = 0, empty_asked = -1;
    if (setup && mode == 2 && ui.running && launch_grid && fabsf(to - mix[X_TEMPO]) > 0.01f) {
        double end = deck_cut_end(), now = clk_now(), t0 = end - 4.0 * bar_ticks();
        cut_was_tempo = mix[X_TEMPO];       /* meet: to the mean by the cut */
        tempo_ramp(RAMP_MEET, (mix[X_TEMPO] + to) / 2, t0 > now ? t0 : now, end - (t0 > now ? t0 : now));
    }
    if (!launch_grid || !ui.running)
        deck_cut_now();
    else if (!decks[deck_bg()].ready)      /* the cut waits for the build, then the grid: never a gap */
        snprintf(status, sizeof status, "%s cued, %u%%  NO: off", song_short(n), deck_build_pct());
    else
        snprintf(status, sizeof status, "%s at the grid  NO: off", song_short(n));
    return 1;
}
static int deck_cue_cut(void) { return deck_cue(1); }
/* A cut cued to a song still building: not yet (the review 2026-11-27, A7: it cut at the grid and
 * finished the build in a gap). Again (OK: now) it still may. */
static int deck_cut_early(void) { return deck_cut_due() && !decks[deck_bg()].ready; }

#endif
