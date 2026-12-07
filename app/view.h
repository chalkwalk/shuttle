/* Shuttle (main.c), the screen's view of Shuttle (screen.h draws it) and the console text. Part of main.c, cut along its seams (the review 4.3,
 * 2026-11-11): included once, where it stood, so it sees main.c's statics and order;
 * not a separate unit. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_VIEW_H
#define SHUTTLE_VIEW_H

/* --- the screen: app/screen.h draws it into fb.h's framebuffer; the console text
 * is kept too (not drawn) for lab.py's TEXT --- */
static float param_named(unsigned s, const char *name, float def)
{
    struct slot *sl = &slots[s];
    unsigned i;
    for (i = 0; sl->mem && i < sl->nvalues; i++)
        if (!strcmp(sl->desc->params[i].name, name))
            return sl->value[i];
    return def;
}

static uint32_t draw_need;                  /* how long show() may take: its recent longest, cycles */
static uint32_t view_needs[2];              /* show()'s part before drawing (the view), likewise: */
#define view_need view_needs[ui_tscope()]   /* the scope's apart (its columns: 0.2 ms more), as one
                                             * it was learned low on the stages and overran there */
static uint32_t sh_now[6], sh_prev[6];      /* show() this pass and the last (the plog's, late_note) */
#define TEXT_ROOM       (CYCLES_PER_MS / 2) /* the lab text copy: 17 rows formatted, with some over */
static uint32_t audio_shown;               /* the audio's own peak, as last shown (lab row 15) */
static unsigned text_part;                  /* which third of it comes next */
static uint32_t text_blk;                   /* the block of its last third */
#define TEXT_EVERY      75                  /* blocks: 0.1 s */
static uint32_t audio_need;                 /* how long the audio takes: its recent longest, cycles */
static uint32_t audio_peak;                 /* its longest of the last 32 s or so (NEED_HOLD), cycles */
/* Blocks its peak is kept: 32 s. At 16 s an 8-bar phrase at 119 BPM (16.1 s) outlasted it, so
 * the next phrase's downbeat found the peak let go and fading: one late block now and then in
 * perf_check, its audio 1.17 ms against 1.11 kept (2026-11-12). */
#define NEED_HOLD       24000
/* The same, by the bar's 16th while the song runs: the strikes come where the notes do (the
 * downbeat's chords, 1.6 ms), so the screen keeps room for them in their steps only. Held the
 * whole peak in every block, the screen found no turn for 0.5 s and the governor cut a voice
 * every half second, 133 in a set (the plog, 2026-11-06). */
#define PEAK_STEPS      32                  /* 16ths of a bar: up to 8/4 */
static uint32_t room_keep, room_peak;       /* ui_room's last: what it kept, its peak (the plog's) */
static uint32_t step_peak[PEAK_STEPS];
static uint16_t step_hold[PEAK_STEPS];
static unsigned peak_step(uint32_t pos)
{
    unsigned tpb = host_time.unit == 8 ? CLOCK_PPQN / 2 : CLOCK_PPQN, m = host_time.meter ? host_time.meter : 4;
    return pos % (tpb * m) / (CLOCK_PPQN / 4) % PEAK_STEPS;
}
/* The step after st: after the bar's last 16th, its downbeat (not step 16 of a 4/4 bar, never
 * heard: the downbeat's chords then found the screen drawing, two late blocks, 2026-11-12). */
static unsigned peak_next(unsigned st)
{
    unsigned tpb = host_time.unit == 8 ? CLOCK_PPQN / 2 : CLOCK_PPQN, m = host_time.meter ? host_time.meter : 4;
    unsigned n = tpb * m / (CLOCK_PPQN / 4);
    if (n == 0 || n > PEAK_STEPS)
        n = PEAK_STEPS;
    return (st + 1) % n;
}
static uint32_t ui_ev_at;                   /* TSCL + 1 of a control not yet on the panel, 0 none */
/* A knob's cell drew since then: its turn is on the panel when that is flushed, though the
 * meter and the beat keep the rest of the screen drawing (at 70 % it never settled, so no
 * turn counted, 2026-11-04). */
static int ui_ev_cell;
static int ui_ev_enc;                       /* the waiting control is a knob: on the panel when its cells
                                             * are sent (the bands under 224), whatever else is drawing */
#define UI_CELL_BAND    14                  /* the knob cells' first band of tiles (y 236-318) */
/* A turn in a list (the picker's TYPE, a list page's): on the panel when its rows are drawn and
 * sent, as a knob's when its cells are (before: only when the whole screen was, 7.8 s at 78 %,
 * 2026-12-05) */
static int ui_ev_list;
#define UI_LIST_BAND0   (SC_LIST_Y / FB_TILE)
#define UI_LIST_BAND1   ((SC_LIST_Y + SC_LIST_MAX * SC_LIST_DY - 1) / FB_TILE)
static int ui_list_dirty(void)
{
    unsigned ty, tx;
    for (ty = UI_LIST_BAND0; ty <= UI_LIST_BAND1 && ty < FB_TY; ty++)
        for (tx = 0; tx < FB_TX; tx++)
            if (fb_dirty[ty][tx])
                return 1;
    return 0;
}
static uint32_t ui_lat_max, ui_lat_sum, ui_lat_n;   /* control to panel, cycles (lab text row 15) */

/* Cycles the screen, the flushing and the crash copy may still take this block. Not the end
 * of this block: a block filled after it finished still plays in time if its filling ends
 * before the other one finishes (audio_hw.h). So the deadline is that next finish, less the
 * next block's audio (its recent longest) and a quarter of a block for its surprises. Each
 * piece of the screen is drawn only if its own last time fits (screen.h, sc_budget). Drawing
 * only inside this block, by one estimate for every piece, stopped at about 50 % CPU: on the
 * user's set at 56 %, a control took 77-121 ms on average to reach the panel, up to 1.2 s;
 * now 3-11 ms, at most 0.1 s, and no late block more (2026-11-02). */
#ifndef UI_SPARE
#define UI_SPARE        (BLOCK_CYCLES / 4)  /* kept for the next block's surprises */
#endif
static int32_t ui_room(void)
{
#ifdef _TMS320C6X
    uint32_t keep = audio_need + UI_SPARE;  /* the recent, with room for a surprise; or the */
    uint32_t peak = audio_peak;             /* bar's peak, which is no surprise: kept whole, */
    uint32_t over = BLOCK_CYCLES / 8;       /* what a peak gets on top */
    if (host_time.running) {                /* not with the spare on top (a turn then took 1.9 s); */
        unsigned st = peak_step(host_time.pos), nx = peak_next(st);  /* playing, this step's or the next's */
        uint32_t p1 = step_peak[nx];
        peak = step_peak[st] > p1 ? step_peak[st] : p1;
        if (!peak)                          /* not heard yet: the last 16 s's */
            peak = audio_peak;
        /* At a downbeat, a quarter: new parts come in there, past any peak learned (the user's
         * set's bar 81: 1.26 ms of audio against a 32 s peak of 1.07, one late block, 2026-11-12). */
        if (st == 0 || nx == 0)
            over = BLOCK_CYCLES / 4;
    }
    if (keep < peak + over)
        keep = peak + over;
    /* Never less than the last 16 s's peak: a step's own peak was learned before a part came
     * in on it (a take's new layer on the downbeat: 0.6 ms became 1.1), and once the view was
     * cheap (the cost line out of it) the screen used all its room, so three blocks came
     * late (2026-11-08). With an eighth of a block on top, as a step's peak: kept bare, a new
     * phrase's downbeat as long as the 16 s peak (1.27 ms, the step's own peak lower) came
     * 0.03 ms late after a pass of screen and flush that ended a little past its room; with a
     * sixteenth, one a little longer than the peak (1.15 against 1.12 kept) still did
     * (2026-11-12). */
    if (keep < audio_peak + over)
        keep = audio_peak + over;
    room_keep = keep, room_peak = peak;
    return (int32_t)(audio_next_due() - keep - TSCL);
#else
    return BLOCK_CYCLES;                    /* the host: always time */
#endif
}
/* The screen's floor (the user, 2026-11-21: "a minimum UI reservation ... allowance and threshold
 * equal"): ui_room keeps the next block's peak and a margin on top (an eighth of a block or more),
 * and at 75-90 % that left the screen no pass at all for up to 0.6 s, a turned knob unseen. One
 * pass in UI_FLOOR_EVERY blocks may then draw inside the margin: the view and UI_FLOOR of pieces
 * (a knob's ring or value is 0.04 ms, a whole cell 0.10-0.15), if that still ends UI_FLOOR_KEEP
 * before the peak's own deadline, and not by a downbeat, where new parts come in past any peak.
 * A pass that runs over is taken from the next block's slack: the next floor is 3 blocks on. */
#define UI_FLOOR        (CYCLES_PER_MS * 3 / 20)    /* 0.15 ms of pieces */
#define UI_FLOOR_KEEP   (BLOCK_CYCLES / 16)         /* 0.08 ms kept past the peak */
#define UI_FLOOR_EVERY  3
#define UI_PIECE_MIN    (CYCLES_PER_MS / 20)        /* 0.05 ms: the least piece worth a pass (a knob's value) */
static int ui_floor_pass;                   /* this pass draws on the floor: sc_budget UI_FLOOR */
static uint32_t ui_floor_blk, ui_floor_n;   /* the last floor's block; floors taken (lab row 11) */
static int ui_floor(void)
{
#ifdef _TMS320C6X
    uint32_t peak = room_peak > audio_peak ? room_peak : audio_peak;
    int32_t hard;
    if (blk_n - ui_floor_blk < UI_FLOOR_EVERY)
        return 0;
    if (host_time.running) {
        unsigned st = peak_step(host_time.pos), nx = peak_next(st);
        if (st == 0 || nx == 0)
            return 0;
    }
    hard = (int32_t)(audio_next_due() - peak - UI_FLOOR_KEEP - TSCL);
    if (hard < (int32_t)(view_need + UI_FLOOR + 20000))   /* (and the flush's least after it) */
        return 0;
    ui_floor_blk = blk_n, ui_floor_n++;
    return 1;
#else
    return 0;
#endif
}
static uint32_t draw_max[SCREEN_REGIONS];  /* the longest screen_draw per region, cycles (lab text row 15) */

/* A MIX's list page (PLAN 4.3): its lines, and encoder 1's cell the line it is on */
static void view_list(struct shuttle_view *v)
{
    static uint8_t m[sizeof set_map > sizeof mix_map ? sizeof set_map : sizeof mix_map];
    unsigned i, n, *pos;
    if (!list_page())
        return;
    v->list = list_lines(&n, &pos), v->nlist = n, v->list_pos = *pos;
    for (i = 0; i < 4 * v->npages && i < sizeof m; i++) {  /* encoders 2-4: the lines below */
        m[i] = v->map[i] == XL ? v->list[*pos]
             : i % 4 && v->map[i - i % 4] == XL && n ? v->list[(*pos + i % 4) % n] : v->map[i];   /* (round) */
        m[i] = m[i] == XM ? XN : m[i];      /* (the lanes line: no knob) */
    }
    v->map = m, v->view = VIEW_LIST;
    if (!set_paged) {                       /* the track's: its lanes, for the lanes line */
        uint8_t rows[NLANES];
        unsigned l;
        v->mv_n = moves_used(trk, rows), v->mv_sel = moves_sel < v->mv_n ? moves_sel : 0;
        for (l = 0; l < v->mv_n && l < 4; l++)
            v->mv_v[l] = trk->lanes_.v[rows[l]], v->mv_names[l] = moves_name(trk, rows[l]);
        v->mv_npts = 4 * lane_steps(trk);
        v->mv_x = lane_x(trk) >= 0 ? (int)lane_x(trk) : -1;
        if (v->list[*pos] == XM)
            v->view = VIEW_MOVES;
    }
}
/* The lanes view's lab rows 7-10: each lane's knob, the one picked marked */
static int moves_con(const struct shuttle_view *v, unsigned s, char *line, unsigned size)
{
    if (v->view != VIEW_MOVES)
        return 0;
    if (s < v->mv_n)
        snprintf(line, size, "%c%u %-12.12s %-17s", s == v->mv_sel ? '>' : ' ', s + 1, v->mv_names[s], "lane");
    else
        snprintf(line, size, "%-33s", s || v->mv_n ? "" : " lanes: none");
    return 1;
}
static void view_tracks(struct shuttle_view *v);
static void view_cols(struct shuttle_view *v);
static int click_recording(void);
static void preroll_start(void);
static uint32_t preroll_left;               /* frames of the count-in still to go */

/* A 2.3 module's page that asks for a picture by kind (msdk/module.h): its view() once a frame,
 * copied for the screen. A 2.0-2.2 module's desc ends before page_view: never read there. */
static int view_kind(struct shuttle_view *v, struct slot *sl)
{
    const struct mod_desc *d = sl->desc;
    unsigned kind;
    if (d->abi < 0x203u || !d->page_view || !d->view || sl->param_page >= slot_pages(sl))
        return 0;
    kind = d->page_view[sl->param_page];
    if (kind == MOD_VIEW_NONE || kind > MOD_VIEW_CANVAS || (kind == MOD_VIEW_CANVAS && !d->draw))
        return 0;
    memset(&v->kv, 0, sizeof v->kv);
    v->kv.lit = v->kv.cursor = 255;         /* (none, unless the module says) */
    v->kgen = d->view(sl->mem, sl->param_page, &v->kv);
    v->kind = kind, v->view = VIEW_KIND;
    if (kind == MOD_VIEW_CANVAS) {          /* its own drawing, with the keys under your hands */
        unsigned i;
        v->kdraw = d->draw, v->kmem = sl->mem, v->kpage = sl->param_page, v->kheld = keys_vel;
        /* from the keyboard's lowest key, so a roll's keys are the keys under your hands and the
         * octave buttons move it (the owner, 2026-12-01) */
        v->klow = (unsigned)(UI_LOWEST + 12 * ui.octave);
        for (i = 0, v->kscale = 0; i < 7; i++)  /* the song's scale as heard (key_land's, half select's) */
            v->kscale |= 1u << ((ui.white_semi[i] % 12 + 12) % 12);   /* (below C: negative) */
    }
    return 1;
}

/* seq on the screen: its grid, its eight parameters, then the edit page's four. */
static const struct mod_desc *seq_desc_shown;
static unsigned seq_shown;
static const char *seq_label(unsigned i, float x)
{
    static const char *const kinds[6] = { "rest", "note", "accent", "slide", "ac+sl", "tie" };
    if (i < 8)
        return seq_desc_shown->label ? seq_desc_shown->label(i, x) : 0;
    if (i == 9)
        return seq_desc_shown->label(SEQ_STEP + seq_shown, x);
    if (i == 10)
        return kinds[seq_kind((unsigned)mod_round(x))];
    if (i == 11 && x < 0.5f)
        return "rec";                       /* the first take sets it */
    if (i >= 12)
        return seq_desc_shown->label ? seq_desc_shown->label(SEQ_QUANT + i - 12, x) : 0;
    return 0;
}

/* A module's own pages (abi 12): its map, and the page's name in the header. */
/* A module's state at a glance (abi 14, mod_desc.status): its status parameter in label()'s
 * words, or the parameter's name and value. 0 if it names none. */
static const char *slot_status(const struct slot *sl)
{
    static char buf[24];
    const char *w;
    unsigned i;
    if (!sl->mem || !sl->desc->status || sl->desc->status > sl->nvalues)
        return 0;
    i = sl->desc->status - 1;
    w = sl->desc->label ? sl->desc->label(i, sl->value[i]) : 0;
    if (w)
        snprintf(buf, sizeof buf, "%.16s", w);
    else
        snprintf(buf, sizeof buf, "%.10s %d", sl->desc->params[i].name, (int)(sl->value[i] + (sl->value[i] < 0 ? -0.5f : 0.5f)));
    return buf;
}

static void src_view(struct shuttle_view *v);

/* The song list on screen (SET's SONG, its first page; the user, 2026-11-27: "I was expecting a
 * list"): five lines around the one TYPE is on. All songs in MIX's order ("a new song" between the
 * ends), or the trash, or one list in its order, numbered. Each song's lists on its right; the song
 * loaded marked ">". Made again only when something in it changed (a walk is the songs' length). */
static char song_rows[SONG_ROWS][2][SC_ROW];
static unsigned song_rows_n, song_rows_at, song_th_n, song_th_first;   /* (the thumb: the whole list, the rows' place) */
static void song_row(unsigned r, unsigned n, int place, int trash)
{
    char l[NLISTS + 1];
    if (!n) {
        snprintf(song_rows[r][0], SC_ROW, "%s", trash ? "trash" : "a new song");
        if (trash)
            snprintf(song_rows[r][1], SC_ROW, "%u", trash_count());
        else
            song_rows[r][1][0] = 0;
        return;
    }
    {
        char num[8] = "";
        if (place > 0)
            snprintf(num, sizeof num, "%d. ", place);
        snprintf(song_rows[r][0], SC_ROW, "%s%s%s%.16s", num, n == patch ? "> " : "",
                 trash || (place > 0 && !patch_exists(n)) ? "x " : "", song_names[n][0] ? song_names[n] : song_short(n));
    }
    snprintf(song_rows[r][1], SC_ROW, "%.12s", lists_of(n, l));   /* (12 fit right of x 166) */
}
/* The picker as a list (screen v2 6.3, the owner's Q3): the empty stage, then the modules the
 * focused stage takes in browse's order, the one looked at lit, each its licence */
static int hold_pick;                       /* (actions.h's: a stage held for SELECT, D34) */
static int pick_cand[MAX_FILES + 1];
/* What "-" does, as a module's description (the owner, 2026-12-03) */
static const char *pick_none_info(void)
{
    int st = stage_slot(ui.focus);
    return st >= 0 && slots[st].file < 0 ? "no module yet: SELECT chooses one, OK loads it"
         : "no module: loading it empties the stage";
}
/* A size as the picker says it: KB, or MB with a tenth (integers: a %g is 50 us on the unit) */
static void pick_size(char *b, size_t n, uint32_t x)
{
    if (x < (1u << 20))
        snprintf(b, n, "%u KB", (unsigned)((x + 1023u) >> 10));
    else
    {
        unsigned t = (unsigned)(((uint64_t)x * 10u + (1u << 19)) >> 20);   /* tenths, rounded */
        snprintf(b, n, "%u.%u MB", t / 10, t % 10);
    }
}
/* What module f does, then the room it takes and what is left for the song's modules (the
 * owner, 2026-12-04: the room is spent as modules are added, so it shows where they are).
 * Two buffers, taken in turn when the text changes: the screen redraws on a new pointer. */
static const char *pick_info(int f)
{
    static char buf[2][320];
    static unsigned which;
    static int was_f = -3;
    static uint32_t was_need, was_free;
    const struct mod_desc *d = f >= 0 ? files[f].desc : 0;
    int st = stage_slot(ui.focus);
    uint32_t need, left = mod_pool_free();
    char a[16], b[16];
    if (!d)
        return f >= 0 ? files[f].info : 0;
    need = (d->state_size + 64u) * (st == S_ENGINE && (d->flags & MOD_F_MONO) ? (unsigned)(mix[X_VOICES] + 0.5f) : 1u);
    if (f == was_f && need == was_need && left >> 10 == was_free >> 10)
        return buf[which];
    was_f = f, was_need = need, was_free = left, which ^= 1u;
    pick_size(a, sizeof a, need), pick_size(b, sizeof b, left);
    snprintf(buf[which], sizeof buf[which], need > left ? "%s%sTakes %s: too big for the %s left."
             : "%s%sTakes %s; %s left.", files[f].info ? files[f].info : "", files[f].info ? " " : "", a, b);
    return buf[which];
}
/* An empty stage shows its list at once, on "-" (the owner, 2026-12-03); a stage with a module
 * shows it only while held + SELECT. MIDI FX's "+ add" page (effects there already) is a held one. */
static void picker_auto(struct shuttle_view *v)
{
    int st = stage_slot(ui.focus);
    if (v->pending || v->view != VIEW_EMPTY || v->tscope || st < 0 || slots[st].file >= 0 || over_ask
        || (v->mod_name && !strcmp(v->mod_name, "+ add")))
        return;
    v->pending = "-", v->pending_on = 1, v->info = pick_none_info();
}
static const char *pick_row(const struct shuttle_view *v, unsigned i, const char **d)
{
    static char mark[20];
    int f = pick_cand[i], st = stage_slot(ui.focus);
    (void)v;
    if (st >= 0 && f == slots[st].file) {   /* the one loaded ("-" on an empty stage): marked */
        *d = f >= 0 && files[f].desc ? files[f].desc->licence : 0;
        if (f >= 0 && !files[f].data) {
            const char *err;
            *d = file_desc(f, &err)->licence;
        }
        snprintf(mark, sizeof mark, "> %s", f >= 0 ? files[f].title : "-");
        return mark;
    }
    if (f < 0) {
        *d = 0;
        return "-";
    }
    if (!files[f].data) {                   /* a built-in: its desc is in the app, not in files */
        const char *err;
        *d = file_desc(f, &err)->licence;
    } else
        *d = files[f].desc ? files[f].desc->licence : 0;
    return files[f].title;
}
static int pick_muted(const struct shuttle_view *v, unsigned i)  /* a shelved one (the one loaded) */
{
    (void)v;
    return pick_cand[i] >= 0 && files[pick_cand[i]].shelf;
}
static void picker_list(struct shuttle_view *v)
{
    int st = stage_slot(ui.focus), i;
    unsigned n = 0, lit = 0;
    if (st < 0 || !v->pending)
        return;
    pick_cand[n++] = -1;
    for (i = 0; i < (int)nfiles; i++)
        if (file_offered(st, i)) {
            if (i == pending)
                lit = n;
            pick_cand[n++] = i;
        }
    v->lst.row = pick_row, v->lst.n = n, v->lst.lit = lit, v->lst.rows = 5, v->lst.nums = 0;
    v->lst.muted = pick_muted;
    sc_pick_shape(&v->lst, v->info, pick_soft_now());  /* (its description under the lit one) */
}

static void songs_view(struct shuttle_view *v)
{
    static uint32_t sig[10];
    uint32_t now[10];
    unsigned r = 0;
    int trash = trash_at >= 0;
    now[0] = patch_shown, now[1] = patch, now[2] = (uint32_t)empty_asked, now[3] = (uint32_t)trash_at;
    now[4] = (uint32_t)list_view, now[5] = (uint32_t)list_cur, now[6] = (uint32_t)(mix[X_ORDER] + 0.5f);
    now[7] = song_clock, now[8] = lists_gen, now[9] = trash_count();
    if (memcmp(now, sig, sizeof now) || !song_rows_n) {
        memcpy(sig, now, sizeof sig);
        if (list_view >= 0) {
            int len = (int)list_len[list_view], first = list_cur < 2 ? 0 : list_cur - 2, i;
            if (len > SONG_ROWS && first > len - SONG_ROWS)
                first = len - SONG_ROWS;
            if (len <= SONG_ROWS)
                first = 0;
            for (i = first; i < len && r < SONG_ROWS; i++, r++) {
                unsigned n = list_slot(lists[list_view][i]);
                if (n)
                    song_row(r, n, i + 1, 0);
                else
                    snprintf(song_rows[r][0], SC_ROW, "%d. (gone)", i + 1), song_rows[r][1][0] = 0;
            }
            song_rows_at = (unsigned)(list_cur - first);
            song_th_n = (unsigned)len, song_th_first = (unsigned)first;
        } else {
            unsigned cur = trash ? (unsigned)trash_at : empty_asked >= 0 ? 0 : patch_shown, k, before[2], nb = 0, i;
            if (cur && !song_in(cur, trash))
                cur = 0;
            for (k = cur; nb < 2;) {        /* two before it, round the ends; a short list: fewer */
                k = song_walk(k, -1, trash);
                if (k == cur)
                    break;
                before[nb++] = k;
            }
            for (i = nb; i--;)
                song_row(r++, before[i], 0, trash);
            song_rows_at = r;
            song_row(r++, cur, 0, trash);
            for (k = cur; r < SONG_ROWS;) {
                k = song_walk(k, 1, trash);
                if (k == cur || (nb && k == before[nb - 1]))
                    break;
                song_row(r++, k, 0, trash);
            }
            {                               /* the thumb: the songs in the walk from its start (the
                                             * new song, or the trash), and where the first row is */
                unsigned pos = 0, n = 0;
                k = 0;
                do {
                    if (k == cur)
                        pos = n;
                    k = song_walk(k, 1, trash), n++;
                } while (k != 0 && n < 4096);
                song_th_n = n, song_th_first = (pos + n - nb) % n;
            }
        }
        song_rows_n = r;
    }
    v->src_rows = (const char (*)[2][SC_ROW])song_rows, v->nlist = song_rows_n, v->list_pos = song_rows_at;
    v->song_list = list_view;
    v->lst.th_n = song_th_n, v->lst.th_first = song_th_first;
    {                                       /* the list shown, by its name, on the header's right */
        static char head[32];
        if (list_view < 0)
            snprintf(head, sizeof head, "all songs");
        else if (list_title[list_view][0])
            snprintf(head, sizeof head, "%c %.20s", 'A' + list_view, list_title[list_view]);
        else
            snprintf(head, sizeof head, "list %c", 'A' + list_view);
        v->page_title = head;
    }
    v->view = VIEW_SONGS;
}
/* The page shown of a mapped module holds the parameter named name */
static int page_has(const struct slot *sl, const char *name)
{
    unsigned k, i;
    if (!slot_mapped(sl) || sl->param_page >= sl->desc->npages)
        return 0;
    for (k = 0; k < 4; k++)
        if ((i = sl->desc->page_map[4 * sl->param_page + k]) < sl->nvalues && !strcmp(sl->desc->params[i].name, name))
            return 1;
    return 0;
}
/* A sampler's slice under the knobs of its page with start (Task 9, spec section 5): zoomed
 * round the point moved (+-50 ms) for half a second after a knob turns it, else the whole slice
 * and a tenth of it either side. The columns are worked out again only when what they show
 * changes. */
#define WAVE_ZOOM       2400                /* frames either side of the point moved */
static void view_wave(struct shuttle_view *v, const struct slot *sl)
{
    static int8_t lo[SC_PIC_W], hi[SC_PIC_W];
    static uint32_t key[5] = { ~0u };
    struct mod_sample m;
    unsigned src, c;
    uint32_t at, s0, s1, when, a, b;
    if (v->view != VIEW_KEYS || !slot_samples(sl) || !page_has(sl, "start")
        || !smp_wave(focus_track, &m, &src, &at, &s0, &s1, &when))
        return;
    s1 = s1 > m.frames ? m.frames : s1, s0 = s0 > s1 ? s1 : s0;
    if (at != ~0u && ui.now - when < UI_RATE / 2)
        a = at > WAVE_ZOOM ? at - WAVE_ZOOM : 0, b = at + WAVE_ZOOM;
    else {
        uint32_t pad = (s1 - s0) / 10 + 1;
        a = s0 > pad ? s0 - pad : 0, b = s1 + pad;
    }
    b = b > m.frames ? m.frames : b;
    if (b <= a)
        return;
    if (key[0] != src || key[1] != a || key[2] != b || key[3] != (uint32_t)(uintptr_t)m.chunk[0] || key[4] != m.frames) {
        sc_wave_cols(m.chunk, m.per, m.first, m.ch, m.scale, a, b, lo, hi, SC_PIC_W, 127);
        key[0] = src, key[1] = a, key[2] = b, key[3] = (uint32_t)(uintptr_t)m.chunk[0], key[4] = m.frames;
    }
    memset(&v->kv, 0, sizeof v->kv);        /* drawn as WAVE (2.3's kind, the host's samples) */
    v->kv.at = SC_PIC_W, v->kv.u.wave.lo = lo, v->kv.u.wave.hi = hi;
    for (c = 0; c < 2; c++) {
        uint32_t f = c ? s1 : s0;
        v->kv.u.wave.mark[c] = (int16_t)(f >= a && f <= b ? (int)((uint64_t)(f - a) * (SC_PIC_W - 1) / (b - a)) : -1);
    }
    v->kind = MOD_VIEW_WAVE, v->kgen = (int)(a ^ b), v->view = VIEW_KIND;
}
/* The track strip's (screen v2): each track muted, and its output's peak now. */
static unsigned view_mutes(float *peak)
{
    unsigned t, m = 0;
    for (t = 0; t < NTRACKS && t < 5; t++) {
        m |= (tracks[t].muted ? 1u : 0u) << t;
        peak[t] = trk_peak[t];
    }
    return m;
}

static void view_slot_pages(struct shuttle_view *v, const struct slot *sl)
{
    if (!slot_mapped(sl))
        return;
    v->map = sl->desc->page_map, v->npages = sl->desc->npages;
    if (slot_samples(sl) && 4 * (v->npages + 1) <= 4 * 64) {   /* the SOURCE page: no knobs */
        static uint8_t sm[4 * 64];
        memcpy(sm, v->map, 4 * v->npages);
        memset(sm + 4 * v->npages, VIEW_NONE, 4);
        v->map = sm, v->npages++;
    }
    v->page_names = slot_names(sl);
    v->page_title = v->page_names && sl->param_page < v->npages ? v->page_names[sl->param_page] : 0;
    if (sl->desc->grid_rows && sl->param_page >= sl->desc->grid_first
            && sl->param_page - sl->desc->grid_first < sl->desc->grid_rows
            && sl->desc->grid_first + sl->desc->grid_rows <= v->npages)
        v->grid_first = sl->desc->grid_first, v->grid_rows = sl->desc->grid_rows, v->grid_cols = sl->desc->grid_cols;
    {                                       /* a table (2.4): drawn as the grid is */
        const struct mod_table *t = slot_table_on(sl, sl->param_page);
        if (t)
            v->grid_first = t->first, v->grid_rows = t->rows, v->grid_cols = t->cols;
    }
    {
        const struct mod_pick *pk = slot_pick(sl);
        static uint8_t m[4 * 64];           /* the map with the pick's three knobs */
        unsigned k, c;
        if (pk && 4 * v->npages <= sizeof m) {
            c = pick_choice(sl, pk);
            memcpy(m, v->map, 4 * v->npages);
            for (k = 1; k < 4; k++)
                m[4 * sl->param_page + k] = (uint8_t)pick_param(pk, c, k);
            v->map = m, v->pick = pk, v->pick_c = c;
        }
    }
}

static void view_seq(struct shuttle_view *v, const struct slot *sl)
{
    static struct mod_param p[15];
    static float val[15];
    static const struct mod_param edit[4] = {
        { "step", "", 1, SEQ_MAX, 1, MOD_INT }, { "note", "", 0, 16777215, 60, MOD_INT },
        { "kind", "", 0, 16777215, 1, MOD_INT }, { "length", "x2", 0, SEQ_MAX, 0, MOD_INT },    /* (up doubles, down halves) */
    };
    unsigned len = seq_len_of(sl), cur = trk->seq_cur < len ? trk->seq_cur : 0, n;
    memcpy(p, sl->desc->params, 8 * sizeof p[0]);
    memcpy(p + 8, edit, sizeof edit);
    memcpy(val, sl->value, 8 * sizeof val[0]);
    val[8] = (float)(cur + 1), val[9] = val[10] = sl->value[SEQ_STEP + cur], val[11] = sl->value[SEQ_LEN];
    n = SEQ_CHANCE < sl->nvalues ? 14 : 12;     /* the feel page: a seq from before it has none */
    if (n > 12)
        memcpy(p + 12, sl->desc->params + SEQ_QUANT, 2 * sizeof p[0]), memcpy(val + 12, sl->value + SEQ_QUANT, 2 * sizeof val[0]);
    seq_desc_shown = sl->desc, seq_shown = cur;
    v->params = p, v->values = val, v->nparams = n, v->label = seq_label;
    v->seq = sl->value + SEQ_STEP, v->seq_len = len, v->seq_cur = cur, v->seq_edit = sl->param_page == 2;
    v->seq_pos = sl->desc->pos ? sl->desc->pos(sl->mem, 0) : -1;
    if (!v->seq_edit && v->seq_pos >= 0 && rec_state((unsigned)(trk - tracks)) >= MOD_RS_RECORDING)
        v->seq_cur = (unsigned)v->seq_pos / 16 * 16;    /* recording: the page the playhead is on (the
                                                          * user, 2026-11-30); its first step, so the
                                                          * rows redraw by the page, not by the step */
    v->seq_beat = v->seq_pos >= 0 ? sl->desc->pos(sl->mem, 1) : -1;
    v->seq_beats = v->seq_beat >= 0 ? sl->desc->pos(sl->mem, 2) : 0;
    v->seq_label = sl->desc->label;
    {                                       /* its grid as STEPS (2.3's kind, the host's data): the
                                             * sixteen of the page shown, the playing one lit */
        unsigned first = v->seq_cur / 16 * 16, i;
        struct mod_view *k = &v->kv;
        memset(k, 0, sizeof *k);
        k->n = (uint8_t)(len > first ? (len - first < 16 ? len - first : 16) : 0);
        k->at = (int16_t)first, k->total = (uint16_t)len;
        k->lit = v->seq_pos >= (int)first && v->seq_pos < (int)first + 16 ? (uint8_t)(v->seq_pos - (int)first) : 255;
        k->cursor = v->seq_edit && cur >= first && cur < first + 16 ? (uint8_t)(cur - first) : 255;
        for (i = 0; i < k->n; i++) {
            unsigned b = (unsigned)mod_round(v->seq[first + i]), kd = b >> 7 & 3;
            const char *lab = kd == 1 ? "." : v->seq_label ? v->seq_label(8 + first + i, v->seq[first + i]) : "?";
            k->u.step[i].kind = kd == 1 ? MOD_STEP_REST : kd == 2 ? MOD_STEP_TIE : b & 512 ? MOD_STEP_ACCENT
                              : b & 1024 ? MOD_STEP_SLIDE : MOD_STEP_NOTE;
            strncpy(k->u.step[i].label, lab ? lab : "", 8);
        }
        if (k->lit < k->n && v->seq_beat >= 0 && v->seq_beats > 1)   /* a long step's beats, those played */
            k->u.step[k->lit].beats = (uint8_t)(v->seq_beats > 8 ? 8 : v->seq_beats),
            k->u.step[k->lit].beat = (uint8_t)(v->seq_beat + 1);
        v->kind = MOD_VIEW_STEPS, v->kgen = (int)(first + len), v->view = VIEW_KIND;
    }
}

static int loop_missing(const struct slot *sl);   /* (bounce.h) */
static const char *looper_box(const struct slot *sl);   /* (looper.h) */
/* A slot's module as shown: its name, "name?" for one the song names but the disk hasn't, "-" */
static const char *slot_label(unsigned s)
{
    static char miss[NSLOTS][18];
    const struct slot *sl = &slots[s];
    if (sl->mem && sl->desc == &looper_desc)
        return looper_box(sl);
    if (sl->mem)
        return loop_missing(sl) ? "loop?" : sl->desc == &loop_desc && sl->value[0] > 0.5f ? "loop RAM" : sl->desc->name;
    if (sl->file < 0 && sl->missing[0]) {
        snprintf(miss[s], sizeof miss[s], "%s?", sl->missing);
        return miss[s];
    }
    return "-";
}

/* What a stage's box says: MIDI FX's, its effects joined, `scale>chord>arp` cut to the box's six
 * characters (the user, round 3): each name's first letters, the first the most */
static const char *stage_module(unsigned st)
{
    static char chain[8];
    unsigned l[NMFX], n, i, room, c = 0;
    if (st != ST_MFX || (n = mfx_list(trk, l)) < 2)
        return st == ST_MFX && n == 1 ? slot_label(l[0]) : slot_label(stage_slot(st));
    room = 6 - (n - 1);
    for (i = 0; i < n; i++) {
        unsigned w = room / n + (i < room % n);
        const char *nm = slots[l[i]].desc->name;
        if (i)
            chain[c++] = '>';
        while (w-- && *nm)
            chain[c++] = *nm++;
    }
    chain[c] = 0;
    return chain;
}
static unsigned shown_stage(void);
/* The shown stage's module as its title names it: `+ add` on MIDI FX's page after its effects */
static const char *stage_page_name(void)
{
    unsigned st = shown_stage(), l[NMFX];
    int ss = stage_slot(st);
    if (ss < 0)
        return "mix";
    if (slots[ss].mem)
        return slots[ss].desc->name;
    return st == ST_MFX && mfx_list(trk, l) ? "+ add" : "-";
}
/* MIDI FX's title when it has more than one: which is shown (`MIDI FX 2`), 0 otherwise */
static const char *mfx_label(void)
{
    static char lb[12];
    unsigned l[NMFX], n = mfx_list(trk, l), i;
    int ss = stage_slot(ST_MFX);
    if (!n || (n == 1 && slots[ss].mem))
        return 0;
    for (i = 0; i < NMFX && l[i] != (unsigned)ss; i++)
        ;
    snprintf(lb, sizeof lb, "MIDI FX %u", i + 1);
    return lb;
}

/* The screen and the text copy; returns screen_draw's region (0: nothing left to draw). */
static uint32_t show_t0;
/* The lab text's rows that need no view (all but the cells, 7-10), in four parts: from show(),
 * and from the wait for a block when show() has had no room for 0.1 s (text_idle). At 75 % the
 * copy never came, and lab drivers acted on a screen seconds old (2026-11-05). */
static unsigned shown_stage(void);
static void text_global(unsigned part)
{
    char line[40];
    unsigned s, st = shown_stage();
    switch (part) {
    case 0: {
        unsigned bpm10 = ui_bpm10(), cpu = busy_pct > cpu_peak ? busy_pct : cpu_peak;
        snprintf(line, sizeof line, "%s%s %u.%u %s St%u %u%% late %u", song_short(patch_shown), song_dirty ? "*" : "", bpm10 / 10, bpm10 % 10,
                 clk.lost ? "LOST" : ui.running ? "PLAY" : "STOP", scene + 1, cpu, audio_late);   /* (34 columns at 100 %, late last) */
        con_line(0, line, C_WHITE);
        break;
    }
    case 1: {
        const char *pend = pending > -2 ? (pending >= 0 ? files[pending].title : "-") : 0, *title = 0;
        int ss = stage_slot(st);
        if (ss >= 0 && slot_mapped(&slots[ss]) && slot_names(&slots[ss]))
            title = slots[ss].param_page < slot_pages(&slots[ss]) ? slot_names(&slots[ss])[slots[ss].param_page] : 0;
        for (s = 0; s < 5; s++) {               /* rows 1-5 the stages, 6 the sends */
            int here = s == st, sl = stage_slot(s);
            char nm[24];
            snprintf(nm, sizeof nm, here && title && !pend ? "%s [%s]" : "%s",
                     here && pend ? pend : sl < 0 ? "mix" : slot_label(sl), title);
            snprintf(line, sizeof line, "%c%-7s %-15s%s", here ? '>' : ' ', stage_name[s], nm,
                     ui.bypass & stage_bypass_bit(s) ? " BYPASS" : "       ");
            con_line(1 + s, line, C_WHITE);
        }
        {
            const struct slot *a = &tracks[0].slots_[S_FX2], *b = &tracks[1].slots_[S_FX2];
            int here = st == ST_SEND;
            if (set_paged)                     /* (lab) the set's pages on the send's row */
                snprintf(line, sizeof line, ">SET    %-24s", set_page_title());
            else
                snprintf(line, sizeof line, "%cSEND%c  %-7s %-7s", here ? '>' : ' ', here ? 'A' + (char)send_sel : ' ',
                         here && pend && !send_sel ? pend : a->mem ? a->desc->name : "-",
                         here && pend && send_sel ? pend : b->mem ? b->desc->name : "-");
            con_line(6, line, C_WHITE);
        }
        break;
    }
    case 2:
        snprintf(line, sizeof line, "oct %+d tr %+d v%u T%u%s m%u%u%u%u%u%s    ", ui.octave, ui.transpose,
                 ninst, focus_track + 1, ui_tscope() ? "S" : "", tracks[0].muted, tracks[1].muted,
                 tracks[2].muted, tracks[3].muted, tracks[4].muted, set_focus ? " set" : "");  /* (lab: in the set) */
        con_line(12, line, C_WHITE);
        break;
    default:
        snprintf(line, sizeof line, "slot m%u e%u a%u b%u x%u M%u", slot_peak(S_MIDI), slot_peak(S_ENGINE),
                 slot_peak(S_FX1), slot_peak(S_FX2), slot_peak(S_MFX), (unsigned)((uint64_t)master_shown * 1000 / BLOCK_CYCLES));
#ifdef APP_USB_DUAL                         /* usb: c/a the setting, d/h the role, changes, longest poll us */
        snprintf(line + strlen(line), sizeof line - strlen(line), " U%c%c r%u %u", usbh.autom ? 'a' : 'c',
                 usbh_host_role ? 'h' : 'd', usbh.roles, (unsigned)(usbh.poll_max / (CYCLES_PER_MS / 1000)));
#endif
        while (strlen(line) < 33)               /* over what was there */
            strcat(line, " ");
        con_line(13, line, C_WHITE);
        snprintf(line, sizeof line, "%-33s", status);
        con_line(14, line, C_WHITE);
        {                                       /* the slowest region (0: nothing to draw); us, ms; short, as the
                                                 * row is cut at 33 and the overruns come last */
            unsigned k, worst = 0;
            static uint32_t lat_blk, lat_was;   /* ui max: the last 8-16 s's, not since start (a load's
                                                 * wait at boot read as the panel's, 2026-12-01) */
            if (blk_n - lat_blk >= 6000)
                lat_blk = blk_n, lat_was = ui_lat_max, ui_lat_max = 0;
            for (k = 1; k < SCREEN_REGIONS; k++)
                if (draw_max[k] > draw_max[worst])
                    worst = k;
            snprintf(line, sizeof line, "a%u s%u ui%u/%u q%u ov%u  ", (unsigned)audio_shown, (unsigned)screen_pct,
                     (unsigned)(ui_lat_n ? ui_lat_sum / ui_lat_n / CYCLES_PER_MS : 0), (unsigned)((ui_lat_max > lat_was ? ui_lat_max : lat_was) / CYCLES_PER_MS),
                     audio_silences, audio_overrun);   /* q: meant gaps (a disk write), not late */
            con_line(15, line, C_WHITE);
#ifdef LAB_HOTCOLD
            if (hc_n >= 256)                    /* us a block, over the last 256 blocks */
                hc_shown_cold = hc_cold / hc_n, hc_shown_hot = hc_hot / hc_n, hc_cold = hc_hot = hc_n = 0;
            snprintf(line, sizeof line, "cold %u hot %u us              ", (unsigned)(hc_shown_cold / 372), (unsigned)(hc_shown_hot / 372));
            con_line(11, line, C_WHITE);
            if (0)
#endif
            snprintf(line, sizeof line, "ld%u w%u r%u %.6s %u=%u+%u+%u v%u f%u ", (unsigned)(load_all_t / CYCLES_PER_MS),
                     (unsigned)(load_rec_t / (CYCLES_PER_MS / 10)), (unsigned)(load_read_t / (CYCLES_PER_MS / 10)),
                     load_last_name ? load_last_name : "-", (unsigned)(load_last / (CYCLES_PER_MS / 10)),
                     (unsigned)(load_split[0] / (CYCLES_PER_MS / 10)), (unsigned)(load_split[1] / (CYCLES_PER_MS / 10)),
                     (unsigned)(load_split[2] / (CYCLES_PER_MS / 10)), (unsigned)(load_split[3] / (CYCLES_PER_MS / 10)),
                     (unsigned)(ui_floor_n % 1000));   /* the floor's passes */
            con_line(11, line, C_WHITE);
            /* the late block's pass and the one before it: slowest part, its and the pass's tenths of
             * a ms; "i" the longest idle call before it, only when there was one (0 in every late seen) */
            snprintf(line, sizeof line, "L%c%u/%u P%c%u/%u ", late_part, (unsigned)(late_part_t / (CYCLES_PER_MS / 10)),
                     (unsigned)(late_total / (CYCLES_PER_MS / 10)), late_prev_part,
                     (unsigned)(late_prev_t / (CYCLES_PER_MS / 10)), (unsigned)(late_prev_total / (CYCLES_PER_MS / 10)));
            if (late_idle >= CYCLES_PER_MS / 10)
                snprintf(line + strlen(line), sizeof line - strlen(line), "i%u ", (unsigned)(late_idle / (CYCLES_PER_MS / 10)));
            for (k = 1; k < SCREEN_REGIONS; k++)                /* each region's, in tens of us */
                snprintf(line + strlen(line), sizeof line - strlen(line), "%u ", (unsigned)(draw_max[k] / 3720));
            con_line(16, line, C_WHITE);
        }
        break;
    }
}

#ifdef _TMS320C6X
/* In the wait for a block (LAB_IDLE): a part at a time, once show() has left it 0.1 s. */
static void text_idle(void)
{
    static unsigned part;
    if (blk_n - text_blk <= TEXT_EVERY)
        return;
    if ((int32_t)(audio_finish + AUDIO_BLOCK_CYCLES - TSCL) < (int32_t)(TEXT_ROOM / 2))
        return;                             /* the block is nearly due: not now (it would start late) */
    if (part == 3)                          /* the peak since the last copy, then afresh, */
        audio_shown = cpu_peak;             /* as show() does (kept, row 0 read 115 % for */
    text_global(part);                      /* seconds after one load) */
    if (part == 3)
        cpu_peak = 0, tcpu_peak = 0;
    if (++part == 4)
        part = 0, text_blk = blk_n;
}
#endif

/* The page popover (the user, 2026-11-07): paging shows the page before, this one and the one
 * after, in a loop; UP and DOWN move back and forth while it shows and keep it up; a second with
 * neither them nor the stage button and it goes. Where you are among the pages, and a way back as
 * cheap as the way on (docs/CUJ.md, rule 6). */
/* What pages now: the page number, how many, their names (or 0: from the parameters). */
/* The peek (msdk/ui.h): a stage button held + 1-4 turns that stage's knobs from anywhere. While
 * it is held the screen shows that stage, on its peek page; letting go returns to what was
 * shown. Held + TYPE pages it: with no 1-4 turned that is the page jump (the release stays
 * there, as before); with 1-4 turned it was a peek, and the stage goes back to the page worked on.
 * A peek always opens on that page: the peek page memory (2026-11-09) went with the plan's cut
 * list (the user, 2026-11-20: with few pages it saves little, and a hidden page is less
 * consistent). */
static int peek_st = -1;                    /* the stage peeked, -1 none */
static unsigned peek_focus, peek_work, peek_turned, peek_paged;
static unsigned shown_stage(void) { return peek_st >= 0 ? (unsigned)peek_st : ui.focus; }

/* the page number a stage shows (a slot's or MIX's), 0 for an empty slot */
static unsigned *stage_page(unsigned st)
{
    int ss = stage_slot(st);
    return ss < 0 ? &mix_page : slots[ss].mem ? &slots[ss].param_page : 0;
}

static unsigned stage_last_page(unsigned st)
{
    int ss = stage_slot(st);
    return (ss < 0 ? MIX_PAGES : slot_is_seq(ss) ? SEQ_PAGES : slot_pages(&slots[ss])) - 1;
}

static void peek_begin(unsigned st)
{
    unsigned *pg = stage_page(st);
    if (peek_st == (int)st)
        return;
    peek_st = (int)st, peek_focus = ui.focus, peek_turned = peek_paged = 0;
    peek_work = pg ? *pg : 0;
}

/* each block: the stage let go; a jump stays, a peek goes back */
static void peek_check(void)
{
    unsigned st, *pg;
    if (peek_st < 0 || ui.held_stage == peek_st)
        return;
    st = (unsigned)peek_st, pg = stage_page(st);
    peek_st = -1;
    if (peek_paged && !peek_turned) {       /* the page jump: there, on that page */
        ui.focus = st;
        return;
    }
    if (pg)
        *pg = peek_work;                    /* the page worked on, as it was */
    ui.focus = peek_focus;
}

/* A record state alone on the status line ("T1 DUBBING | REC: end", "T2 REC off"): the band leaves
 * it out, as the strip, the chain and REC's circle show it (screen v2). A prompt stays: what a
 * press does now (OK: now, PLAY or a key starts) or what happens unasked (ends with the bar). The
 * text stays in status for the lab's rows and the tests. */
static int msg_redundant(const char *m)
{
    const char *p = m;
    if (!strcmp(m, "OK loads it, NO cancels") || !strcmp(m, "let go: load  NO: keep") || !strcmp(m, "loaded")
        || !strcmp(m, "loaded: let go keeps it"))
        return 1;                           /* the picker's: its hint line says it (6.4) */
    if (p[0] != 'T' || p[1] < '1' || p[1] > '5' || p[2] != ' ')
        return 0;
    p += 3;
    if (!strcmp(p, "REC off"))
        return 1;
    if (strncmp(p, "DUBBING | REC: ", 15) && strncmp(p, "RECORDING | REC: ", 17) && strncmp(p, "REPLACING | REC: ", 17))
        return 0;
    return 1;
}
static unsigned *pager(unsigned *n, const char *const **names, const struct slot **sp)
{
    int ss;
    *names = 0, *sp = 0;
    if (set_paged) {
        *n = SET_PAGES, *names = set_page_name;
        return &set_page;
    }
    if (shown_stage() == ST_SEND) {
        struct slot *sl = &tracks[send_sel].slots_[S_FX2];
        if (!sl->mem)
            return 0;
        *n = slot_pages(sl), *sp = sl, *names = slot_names(sl);
        return &sl->param_page;
    }
    ss = stage_slot(shown_stage());
    if (ss < 0) {
        *n = MIX_PAGES, *names = mix_page_name;
        return &mix_page;
    }
    if (!slots[ss].mem)
        return 0;
    *n = slot_is_seq(ss) ? SEQ_PAGES : slot_pages(&slots[ss]), *sp = &slots[ss];
    *names = !slot_is_seq(ss) ? slot_names(&slots[ss]) : 0;
    return &slots[ss].param_page;
}
/* The cost line: every track's estimate, 0.2 ms, was most of each drawing pass's view (the
 * screen's room at 60 %: 0.3-0.6 ms). It moves only as tracks change: worked out twice a
 * second, with the input (shuttle_block), not in the screen's room (2026-11-08). */
#define EST_EVERY       375                 /* blocks between the cost line's estimates (0.5 s) */
/* Send A's or B's effect (tracks 1 and 2 hold them), 0 if none. */
static const char *send_fx_name(unsigned b)
{
    const struct slot *sl = &tracks[b].slots_[S_FX2];
    return sl->mem ? sl->desc->name : 0;
}
static unsigned est_line, est_blk, est_have, est_trk[NTRACKS];  /* the line, and each track's (the scope's columns) */
static int src_con(unsigned s, char *line, size_t z);   /* source.h */
/* REC's mark on the title (screen.h): how REC writes on track t. 'D' blue: an overdub; 'R' red: a
 * replace, or a first take (an empty track, whatever the mode; an empty SOURCE too, REC loads a seq);
 * 'N' grey: REC can't record here. Recording, what it does now. */
static unsigned rec_mark(unsigned t)
{
    unsigned rs = rec_state(t) & 0xFFu;
    if (rec_k(t) < 0)
        return tracks[t].slots_[S_MIDI].mem ? 'N' : 'R';
    if (rs >= MOD_RS_RECORDING)
        return rs == MOD_RS_DUBBING && seq_rmode_of(t) <= 0 ? 'D' : 'R';
    return !rec_has_loop(t) || rec_replace ? 'R' : 'D';
}

/* The title's unsaved mark: flashing while letting KEEP go would save (4 Hz), else song_dirty */
static unsigned view_dirty(void)
{
    if (ui_save_ready())
        return (ui.now / (UI_RATE / 8)) & 1;
    return song_dirty != 0;
}

static int show(void)
{
    int drawn;
    uint32_t t_draw;
    struct shuttle_view v;
    unsigned st = shown_stage(), s, parts;
    int ss = stage_slot(st);                /* the slot shown, -1 MIX */
    char line[40];
    int bg_in = view_bg && ui_tscope() && deck_bg_song() && !deck_entered;
    show_t0 = TSCL;
    memset(&v, 0, sizeof v);
    {                                       /* the set, on the title (the review 2026-11-27, C18): the list's
                                             * place (~ a detour), the song behind: loading %, cued ! */
        unsigned b = deck_bg_song(), k = 0;
        if (list_run >= 0)
            k += (unsigned)snprintf(v.setst, sizeof v.setst, "%c%d/%u%s", 'A' + list_run, list_at + 1, list_len[list_run],
                                    list_detour ? "~" : "");
        if (b && b != patch && k < sizeof v.setst) {
            char pc[8] = "";
            if (!decks[deck_bg()].ready)
                snprintf(pc, sizeof pc, "%u%%", deck_build_pct());
            snprintf(v.setst + k, sizeof v.setst - k, "%s>%.4s%s%s", k ? " " : "", song_short(b), pc, song_due == b ? "!" : "");
        }
    }
    if (bg_in)                              /* the background song's view: built from its deck */
        deck_enter(deck_bg());
    v.patch = patch, v.patch_shown = patch_shown, snprintf(v.song, sizeof v.song, "%s", song_short(patch)), v.bpm10 = ui_bpm10(), v.running = ui.running;
    {                                       /* bar.beat from the song position and the patch's meter */
        unsigned tpb = host_time.unit == 8 ? CLOCK_PPQN / 2 : CLOCK_PPQN, m = host_time.meter ? host_time.meter : 4;
        v.bar = host_time.pos / (tpb * m) + 1, v.beat = host_time.pos / tpb % m + 1;
    }
    v.cpu = busy_pct > cpu_peak ? busy_pct : cpu_peak, v.tcpu = tcpu_peak,   /* the real total (the audio: lab row 15) */ v.mute_mask = view_mutes(v.tpeak), v.octave = ui.octave, v.transpose = ui.transpose, v.clock = clk.lost ? "LOST" : clock_name[clk.source];
#ifdef _TMS320C6X
    {
        int bat = controls_battery();
        v.battery = bat >= 0 ? (uint8_t)(bat + 1) : 0;
    }
#endif
    for (s = 0; s < S_MIX; s++)
        v.stage_mod[s] = stage_module(s);
    v.stage_mod[S_MIX] = "mix";
    v.scene_no = scenes[scene].used ? scene + 1 : 0;
    v.set_no = set_on >= 0 ? (unsigned)set_on + 1 : 0;
    v.set_dev = (unsigned)scene_mix_ridden();
    v.dirty = view_dirty();
    v.track = focus_track + 1, v.tscope = ui_tscope();
    v.group_mask = key_group, v.bounce_mask = bounce_sources();
    v.estimate = est_line;
    {                                       /* a late block: red too, as the governor's cut */
        static unsigned late_seen, late_init;
        if (!late_init)                     /* (what came before the first look: not news) */
            late_seen = audio_late, late_init = 1;
        if (audio_late != late_seen)
            late_seen = audio_late, gov_flash = ui.now + UI_RATE;
    }
    v.dropped = gov_flash && (int32_t)(gov_flash - ui.now) > 0;
    v.rec = ui.rec, v.blink = ui.now / (UI_RATE / 2) % 2 == 0;   /* (armed: as REC's LED blinks) */
    v.rec_mode = rec_mark(focus_track);
    v.info = pending >= 0 ? pick_info(pending) : pending == -1 ? pick_none_info() : 0;
    v.stage_label = st == ST_SEND ? (send_sel ? "SEND B" : "SEND A") : st == ST_MFX ? mfx_label() : 0;
    v.focus = st;
    for (s = 0; s < 5; s++)
        v.bypass |= (ui.bypass & stage_bypass_bit(s) ? 1u : 0) << s;
    {                                       /* MIDI FX as a chain: each part's own (the user, round 3) */
        unsigned l[NMFX], n = mfx_list(trk, l), j;
        if (n >= 2) {
            v.bypass &= ~(1u << ST_MFX);
            for (j = 0; j < n; j++)
                v.mfx_byp |= (ui.bypass & slot_bypass_bit(l[j]) ? 1u : 0) << j;
        }
    }
    if (set_focus) {                        /* the set: its five stages on the tabs, as its buttons are */
        static const char *const tab[5] = { "song", "sendA", "sendB", "insert", "mix" };
        for (s = 0; s < 5; s++)             /* (they showed the track's chain: the user, 2026-11-20; */
            v.stage_mod[s] = tab[s];        /* small letters, as the modules': the capitals overran) */
        v.focus = set_stage, v.bypass = (unsigned)master_byp << 3, v.mfx_byp = 0;
        for (s = 0; s < 2; s++)
            v.bypass |= ((s == focus_track ? ui.bypass : tracks[s].bypass) >> S_FX2 & 1u) << (s + 1);
    }
    v.pending = pending > -2 ? (pending >= 0 ? files[pending].title : "-") : 0;
    v.pending_shelf = pending >= 0 && files[pending].shelf;
    v.pending_on = pending > -2 && stage_slot(ui.focus) >= 0 && pending == slots[stage_slot(ui.focus)].file;
    v.held = hold_pick >= 0;
    v.notes = sounding, v.peak = out_peak, v.voices = ninst;
    v.peak_lr[0] = out_lr[0], v.peak_lr[1] = out_lr[1];
    v.levels[0] = trk->level, v.levels[1] = trk->send, v.levels[2] = trk->send2;  /* MIX: the track's */
    v.levels[3] = (trk->pan + 100) / 2, v.levels[4] = trk->muted ? 1.0f : 0.0f;
    v.send_fx[0] = send_fx_name(0), v.send_fx[1] = send_fx_name(1);
    v.wet = mix[st == ST_SEND ? X_FXB : X_FXA];
    v.message = msg_redundant(status) ? "" : status;
    if (ui.list_keys && ((ui.keep_down && !ui.keep_used) || (ui.tracks_down && !ui.tracks_used))) {
        /* KEEP or TRACKS held on the song list: the lists as the white keys under it, A to V (screen.h
         * draws them from this: \001, a letter each, capital: KEEP, the song is in it; TRACKS, it has
         * songs; then the one running, the one shown). KEEP's with no saved song: its words. */
        static char lt[NLISTS + 16];
        unsigned l, n = ui.keep_down ? list_target() : 0;
        lt[0] = 1;
        for (l = 0; l < NLISTS; l++)
            lt[1 + l] = (char)((ui.keep_down ? list_find(l, n) >= 0 : list_len[l] != 0) ? 'A' + l : 'a' + l);
        lt[1 + NLISTS] = '|';               /* (then the running list's letter, the shown one's, or -) */
        lt[2 + NLISTS] = list_run >= 0 ? (char)('A' + list_run) : '-';
        lt[3 + NLISTS] = list_view >= 0 ? (char)('A' + list_view) : '-', lt[4 + NLISTS] = 0;
        v.message = ui.keep_down && !n ? list_held_text() : lt;
    }
    else if (ui.tracks_down && !ui.tracks_used && !ui.keep_down && back_held_text())
        v.message = back_held_text();       /* TRACKS held: what BACK would take back */
    for (s = 0; s < NTRACKS; s++)
        if (!track_empty(s)) {
            v.trk_used |= 1u << s;
            if (!tracks[s].muted)           /* (as the SET face's LEDs) */
                v.trk_on |= 1u << s;
        }
    for (s = 0; s < 5; s++) {
        if (scenes[s].used)
            v.st_used |= 1u << s;
        if (sets[s].used)
            v.sc_used |= 1u << s;
    }
    v.half = ui.half;
    {                                       /* the bottom bar's left (screen v2): the white keys' key, scale,
                                             * octave and transpose */
        static char kline[24];
        snprintf(kline, sizeof kline, "%s %.3s %+d/%d", key_root_of(mix[X_KEY]) < 0 ? "-" : key_names[host_time.key_root],
                 key_root_of(mix[X_KEY]) < 0 ? "" : mode_names[host_time.key_mode + 1], ui.octave, ui.transpose);
        v.keyline = kline;
        v.sc_due = set_due >= 0 ? (unsigned)set_due + 1 : 0;
    }
    v.keystrip = 0;                         /* (the bottom bar has the black keys always) */
    if (v.tscope) {
        if (v.tscope && v.message == status && (!status[0] || strstr(status, "/voice room ") || strstr(status, "% with no notes")))
            v.message = "";
    }
    if (!v.tscope && pending < -1) {        /* the page row: the pages by name (screen v2) */
        unsigned n, *pg;
        const char *const *names;
        const struct slot *sp;
        if ((pg = pager(&n, &names, &sp)) && n > 0) {
            /* a table (2.4) is one tab: its name, and the row's number while in it (env 2) */
            static char tab[8][12];
            unsigned p;
            v.pg_n = 0, v.pg_cur = 0;
            for (p = 0; p < n && v.pg_n < 8; p++) {
                const struct mod_table *t = sp ? slot_table_on(sp, p) : 0;
                if (t && p != t->first)
                    continue;               /* (its first row stands for it) */
                if (t && *pg >= t->first && *pg - t->first < t->rows) {
                    snprintf(tab[v.pg_n], sizeof tab[0], "%.6s %u", t->name ? t->name : "", *pg - t->first + 1);
                    v.pg_name[v.pg_n] = tab[v.pg_n], v.pg_cur = v.pg_n;
                } else {
                    v.pg_name[v.pg_n] = t ? t->name : names ? names[p] : 0;
                    if (p == *pg)
                        v.pg_cur = v.pg_n;
                }
                v.pg_n++;
            }
        }
    }
    if (v.tscope)
        view_tracks(&v);
    else
        view_cols(&v);                      /* (VOICE's strip of them) */
    if (v.tscope)
        ;
    else if (master_page()) {
        static const uint8_t none[12] = { VIEW_NONE, VIEW_NONE, VIEW_NONE, VIEW_NONE, VIEW_NONE, VIEW_NONE,
                                          VIEW_NONE, VIEW_NONE, VIEW_NONE, VIEW_NONE, VIEW_NONE, VIEW_NONE };
        v.stage_label = "SET", v.mod_name = set_page_title();
        v.values = dyn_values();            /* (first: it fills dyn_params) */
        v.params = dyn_params, v.nparams = NDYN, v.short_names = master_short, v.label = dyn_label;
        v.map = none, v.npages = 1, v.page = master_page() == 1 ? 0 : 1;    /* (the picture: 0 the EQ's) */
        v.mcells = master_cells_now(), v.gr_db = master_gr, v.wall_db = wall_gr;
        v.idle = master_byp;                /* bypassed: its knobs dim, as a stage's */
        v.type_param = v.mcells[0] + 1;
        v.view = VIEW_MASTER;
    } else if (set_paged) {
        v.stage_label = "SET", v.mod_name = set_page_title();
        v.values = mixv_values();           /* (the name's words past NMIX) */
        v.params = mixv_params, v.nparams = NMIXV, v.page = set_page;
        v.map = set_map, v.npages = SET_PAGES, v.label = mix_label, v.page_names = set_page_name;
        v.short_names = mixv_short;
        v.view = VIEW_SETUP;
        view_list(&v);
        if (set_stage == 0 && set_page == 0)
            songs_view(&v);                 /* (the song list under SONG's knobs) */
    } else if (ss < 0) {
        static char mname[24];              /* MIX is the track's: its number in the title */
        static const char *const stag[NSLOTS] = { "SRC", "VOICE", "FX A", "FX B", "MFX", "MFX2", "MFX3" };
        unsigned lt = mix_page == 3 ? (unsigned)(mix[X_L1TO] + 0.5f) : 0;
        snprintf(mname, sizeof mname, "T%u %s", focus_track + 1, mix_page_name[mix_page]);
        if (lfo_valid(lt))                  /* an LFO's page: the slot it moves (its knob says which) */
            snprintf(mname, sizeof mname, "T%u %s %s", focus_track + 1, mix_page_name[mix_page], stag[tgt_slot(lt)]);
        v.values = mixv_values();
        v.mod_name = mname, v.params = mixv_params, v.nparams = NMIXV, v.page = mix_page;
        v.map = mix_map, v.npages = MIX_PAGES, v.label = mix_label, v.short_names = mixv_short;
        v.view = VIEW_MIX;
        view_list(&v);
    } else if (st == ST_SEND && tracks[send_sel].slots_[S_FX2].mem) {
        struct slot *sl = &tracks[send_sel].slots_[S_FX2];
        v.mod_name = sl->desc->name, v.licence = sl->desc->licence, v.status = slot_status(sl);
        v.params = sl->desc->params, v.values = sl->value, v.nparams = sl->nvalues, v.page = sl->param_page;
        v.label = sl->desc->label;
        view_slot_pages(&v, sl);
        v.view = v.grid_rows || v.pick ? VIEW_GRID : VIEW_FX;
        v.idle = ((send_sel == focus_track ? ui.bypass : tracks[send_sel].bypass) & 1u << S_FX2) != 0;
        if (sl->mix_i >= 0) {               /* its "mix" is the return here */
            static struct mod_param p[MAX_VALUES];
            memcpy(p, sl->desc->params, sl->nvalues * sizeof *p);
            strcpy(p[sl->mix_i].name, "return");
            v.params = p;
        }
    } else if (st == ST_SEND)
        v.view = VIEW_EMPTY;
    else if (slots[ss].mem) {
        struct slot *sl = &slots[ss];
        unsigned m;
        for (m = 0; m < NMSRC; m++) {       /* what moves this slot's knobs: marked */
            unsigned to = (unsigned)(mix[msrc_to[m]] + 0.5f);
            if (lfo_valid(to) && tgt_slot(to) == (unsigned)ss && v.nmodded < 8)
                v.modded[v.nmodded++] = (uint16_t)tgt_param(to);
        }
        for (m = 0; m < NLANES; m++)        /* and what has knob moves recorded */
            if (trk->lanes_.tgt[m] && tgt_slot(trk->lanes_.tgt[m]) == (unsigned)ss && v.nlaned < 4)
                v.laned[v.nlaned++] = (uint16_t)tgt_param(trk->lanes_.tgt[m]);
        v.mod_name = sl->desc->name, v.licence = sl->desc->licence, v.status = slot_status(sl);
        v.params = sl->desc->params, v.values = sl->value, v.nparams = sl->nvalues, v.page = sl->param_page;
        v.label = sl->desc->label;
        v.idle = (ui.bypass & slot_bypass_bit((unsigned)ss)) != 0;  /* bypassed: its knobs dim */
        view_slot_pages(&v, sl);
        if (slot_is_seq(ss)) {
            view_seq(&v, sl);
        } else if (view_kind(&v, sl)) {
            ;                               /* the module's own picture, by kind (2.3) */
        } else
            v.view = v.grid_rows || v.pick ? VIEW_GRID : st == ST_INSERT ? VIEW_FX : VIEW_KEYS;
        if (ss == S_ENGINE && slot_samples(sl) && sl->param_page == sl->desc->npages)
            src_view(&v);
        else if (ss == S_ENGINE)
            view_wave(&v, sl);
    } else {
        v.view = VIEW_EMPTY;
        if (st == ST_MFX && !strcmp(stage_page_name(), "+ add"))
            v.mod_name = "+ add";           /* (a held MFX + SELECT: another MIDI FX, after the others) */
    }
    if (bg_in)
        deck_view_patch(&v), deck_leave();
    t_draw = TSCL;
#ifdef _TMS320C6X
    {                                       /* the drawing: only pieces that fit in what is left */
        uint32_t tv = t_draw - show_t0;
        int32_t room = ui_floor_pass ? (int32_t)UI_FLOOR : ui_room() - 20000;   /* (the flush's least, after) */
        sc_floor = ui_floor_pass;
        view_need = tv > view_need ? tv : view_need - view_need / 64;
        sc_budget = room > 1 ? (uint32_t)room : 1, sc_from = FB_CYCLES();
    }
#endif
    sc_skipped = sc_skipped_other = 0, sc_last = -1, sc_list_idle = 0, sc_drew_k = -1;
    picker_auto(&v);                        /* an empty stage: its list at once */
    sc_list_set(&v);                        /* the view's rows as the list piece's (stage 6.2), */
    picker_list(&v);                        /* or the picker's (6.3) */
    drawn = screen_draw(&v);
    t_draw = TSCL - t_draw;
    sh_now[0] = sc_last >= 0 ? (uint32_t)(sc_last + 1) : sc_drew_k >= 0 ? 100u + (uint32_t)sc_drew_k : 0;
    sh_now[1] = sc_last >= 0 ? sc_cost[sc_last] : 0;  /* (100 + k: round piece k drew, ungated) */
    sh_now[2] = (uint32_t)(TSCL - show_t0) - t_draw, sh_now[3] = t_draw;
    if (drawn)
        sc_learn();
    if (ui_ev_at && (((drawn >= 6 && drawn <= 9) && !sc_cells_due()) || (!drawn && !sc_skipped_other)))
        ui_ev_cell = 1;                     /* its cell drew, or nothing but the status line waits */
    else if (ui_ev_at && ui_ev_enc && v.lst.row && sc_list_idle && !sc_cells_due())
        ui_ev_cell = ui_ev_list = 1;        /* a turn in a list: its rows drew (no cell changed) */
    if (t_draw > draw_max[drawn])
        draw_max[drawn] = t_draw;
#ifdef _TMS320C6X
    /* The text copy at least every 0.1 s when a third of it fits, even with pieces waiting for
     * more room: at 67 % they always were, the copy never came, and lab drivers acted on a
     * screen seconds old (they loaded the wrong module, 2026-11-05). */
    {
        int text_due = blk_n - text_blk > TEXT_EVERY;
        if (!drawn && sc_skipped && !text_due)
            return SCREEN_REGIONS;          /* more to draw, when there is room */
        if (ui_room() < (int32_t)(TEXT_ROOM / 3))
            return drawn ? drawn : SCREEN_REGIONS;  /* the text copy too, later (a third of it a time) */
        if (text_due) {
            text_blk = blk_n;
            goto text;
        }
    }
#endif
    audio_shown = cpu_peak, cpu_peak = 0, tcpu_peak = 0;
    {                                       /* the text copy: with the screen drawn, or every */
        static unsigned skip;               /* 8th region (it is 17 rows of formatting) */
        if (drawn && ++skip % 8)
            return drawn;
    }
#ifdef _TMS320C6X
    text_blk = blk_n;
text:
#endif

    /* the same as text, for lab.py text: in three parts, one a time, so that it keeps up when the
     * audio leaves little room (all 17 rows at once needed TEXT_ROOM: at 62 % on the unit it
     * stopped, and lab drivers then read an old screen, 2026-11-04) */
#ifdef _TMS320C6X
    text_part = (text_part + 1) % 3;
    parts = 1u << text_part;
#else
    parts = 7;                              /* the host: always room, all of it (the tests read it) */
#endif
    if (parts & 1)
        text_global(0), text_global(1);
    if (parts & 2) {
    for (s = 0; s < 4; s++) {
        int pi = view_param(&v, s);
        if (src_con(s, line, sizeof line) || moves_con(&v, s, line, sizeof line)) {   /* the SOURCE page: its */
            con_line(7 + s, line, C_WHITE);     /* lines from TYPE's on; the lanes view: its lanes */
            continue;
        }
        unsigned i = pi < 0 ? v.nparams : (unsigned)pi;
        const char *w = v.params && i < v.nparams && v.label ? v.label(i, v.values[i]) : 0;
        if (w)
            snprintf(line, sizeof line, "%u %-11.11s %10.10s %-4.4s   ", s + 1, v.params[i].name, w,
                     sc_numeric(w) ? v.params[i].unit : "");   /* (a word: no unit) */
        else if (v.params && i < v.nparams) {
            char num[16];
            snprintf(line, sizeof line, "%u %-11.11s %10s %-4.4s   ", s + 1, v.params[i].name,
                     sc_fixed(num, v.values[i], 2), v.params[i].unit);
        }
        else
            snprintf(line, sizeof line, "%-33s", "");
        con_line(7 + s, line, C_WHITE);
    }
    /* short words: the row is cut at 33 columns, and the mutes at its end must fit */
    }
    if (parts & 2)
        text_global(2);
    if (parts & 4)
        text_global(3);
    return drawn ? drawn : sc_skipped ? SCREEN_REGIONS : 0;   /* (pieces still waiting: more) */
}

static void report(int ok)
{
    splash_step();
    if (!ok)
        app_halt("audio did not start");
}

#endif
