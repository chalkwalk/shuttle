/* Shuttle (main.c), the panel's actions (msdk/ui.h decides the gesture, act() does it). Part of
 * main.c, cut along its seams (the review 4.3, 2026-11-11): included once, where it stood, so it
 * sees main.c's statics and order; not a separate unit. SPDX-License-Identifier: MIT
 *
 * The grammar is docs/ux/PLAN.md's (phase 2, 2026-11-16): two faces, TRACKS the one shift, KEEP
 * the other, OK yes, NO no, REC and PLAY. Some acts still run on what was there before them, until
 * their phase rebuilds them: REC on seq's record call and the looper's steps (phase 3, the record
 * seam), BACK on the take's undo and the undo points (phase 4), the set's stages (phase 5:
 * Setup's pages became theirs). Each such place says "interim". */
#ifndef SHUTTLE_ACTIONS_H
#define SHUTTLE_ACTIONS_H

static void save_now(void), song_copy(void);

/* Track t has a module on stage st (MIX: always) */
static int stage_has(unsigned t, unsigned st)
{
    const struct track *q = &tracks[t];
    unsigned k;
    switch (st) {
    case ST_SOURCE: return q->slots_[S_MIDI].mem != 0;
    case ST_VOICE:  return q->slots_[S_ENGINE].mem != 0;
    case ST_INSERT: return q->slots_[S_FX1].mem != 0;
    case ST_MFX:
        for (k = 0; k < NMFX; k++)
            if (q->slots_[S_MFX + k].mem)
                return 1;
        return 0;
    }
    return 1;
}

/* Something waits for the grid: OK fires it, wherever the hands are */
static int anything_due(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++)
        if (tracks[t].mute_due || tracks[t].state_due >= 0 || tracks[t].relaunch_due || tracks[t].rec_due
                || rec_state(t) == MOD_RS_ARMED)    /* (armed while stopped: for PLAY) */
            return 1;
    return set_due >= 0 || song_due || back_due || bnc.st != BN_IDLE;
}

/* Something is asked: OK answers yes, NO no. */
static int asked_other(void)                /* (all but the list's song shown) */
{
    return recover_asked || empty_asked >= 0 || tempo_asked || save_asked || pending > -2
           || over_ask || keep_ask >= 0 || trash_at >= 0 || trash_asked || trash_del || bnc_ask >= 0;
}
static int anything_asked(void) { return asked_other() || patch_shown != patch; }

/* KEEP + scene k keeps what is heard (docs/design/2026-11-21-scene-store-design.md):
 * a track as kept points at its state; one changed when refining the playing scene updates its
 * own state in place if no other scene uses it; otherwise (another scene, or a shared state) it
 * gets its next free state, or with all five used its own overwritten. to[t]: the state each will
 * point at, | 0x80 when made or overwritten, | 0x40 overwritten. asks: bit 0 over another scene,
 * bit 1 a state another scene uses overwritten (the question, the user 2026-11-21). */
static void set_plan(unsigned k, uint8_t to[NTRACKS], unsigned *asks)
{
    unsigned t, j, f;
    *asks = sets[k].used && (int)k != set_on;
    for (t = 0; t < NTRACKS; t++) {
        const struct track *q = &tracks[t];
        unsigned st = q->scene_;
        int shared = 0;
        to[t] = (uint8_t)st;
        if (track_empty(t) || (q->scenes_[st].used && !q->changed))
            continue;
        if (!q->scenes_[st].used) {         /* never kept: in place */
            to[t] |= 0x80;
            continue;
        }
        for (j = 0; j < NSETS; j++)
            if (j != k && sets[j].used && sets[j].state[t] == st)
                shared = 1;
        if ((int)k == set_on && !shared) {  /* refining the playing scene, state unshared: in place */
            to[t] |= 0xC0;
            continue;
        }
        for (f = 0; f < 5 && q->scenes_[f].used; f++)
            ;
        if (f < 5) {
            to[t] = (uint8_t)(f | 0x80);
            continue;
        }
        to[t] |= 0xC0;                      /* five used: its own, overwritten */
        if (shared)
            *asks |= 2;
    }
}

/* Scene k of the set: what is heard, every track's state (made as set_plan says) and mute.
 * BACK's copy taken first (the scene, and each state made or overwritten); 1 if it was. */
static int set_store(unsigned k)
{
    uint8_t to[NTRACKS];
    unsigned t, asks, made = 0, n;
    set_plan(k, to, &asks);
    for (t = 0; t < NTRACKS; t++)
        made |= (to[t] >> 7 & 1u) << t;
    if (sets[k].used || made)
        bk_scene(k);
    n = (unsigned)snprintf(status, sizeof status, "scene %u stored", k + 1);
    for (t = 0; t < NTRACKS; t++) {
        unsigned st = to[t] & 0x3Fu;
        struct track *q = &tracks[t];
        if (!(made >> t & 1))
            continue;
        bk.st_mask |= 1u << t, bk.st_k[t] = (uint8_t)st, bk.st_on[t] = (uint8_t)q->scene_;
        bk.st_chg[t] = (uint8_t)q->changed, bk.sts[t] = q->scenes_[st];
        track_use(t);
        q->scene_ = st;                     /* (what plays is that state now: no recall) */
        scene_store(st);
        if (n < sizeof status) {            /* (the tracks that fit the line) */
            char w[24];
            snprintf(w, sizeof w, "%sT%u S%u%s", n < 16 ? ": " : ", ", t + 1, st + 1, to[t] & 0x40 ? " updated" : "");
            if (fb_text_width(status, 1) + fb_text_width(w, 1) <= W - 8)
                n += (unsigned)snprintf(status + n, sizeof status - n, "%s", w);
            else
                n = sizeof status;
        }
    }
    track_use(focus_track);
    if (made & ~0u && n < sizeof status && !strstr(status, "updated") && fb_text_width(status, 1) + 28 <= W - 8)
        snprintf(status + n, sizeof status - n, " new");
    sets[k].used = 1;
    smix.on = 0, smix_take(sets[k].mix), sets[k].has_mix = 1;  /* the mix as heard (round 3) */
    for (t = 0; t < NTRACKS; t++) {         /* what is heard (but a solo) goes into the scene, its layer */
        struct track *q = &tracks[t];       /* now, the live one cleared: stored as played */
        q->scene_mute = q->live_mute || q->scene_mute, q->live_mute = 0;
        sets[k].state[t] = (uint8_t)q->scene_, sets[k].mute[t] = (uint8_t)(q->scene_mute || track_empty(t));
    }
    set_on = (int)k;
    for (t = 0; t < NTRACKS; t++)
        tracks[t].deviated = 0;
    return bk.kind == BK_SCENE && bk.k == k;
}

static int keep_go;                         /* the KEEP asked, answered yes */
/* The question's words: what the store would change ("over scene 3; T2 S3 also in scene 2"). */
static void keep_say(unsigned k, const uint8_t to[NTRACKS], unsigned asks)
{
    unsigned n = 0, t, j;
    status[0] = 0;
    if (asks & 1)
        n = (unsigned)snprintf(status, sizeof status, asks & 2 ? "over sc%u" : "over scene %u", k + 1);
    for (t = 0; t < NTRACKS && asks & 2; t++)
        if (to[t] & 0x40)
            for (j = 0; j < NSETS; j++)
                if (j != k && sets[j].used && sets[j].state[t] == (to[t] & 0x3F)) {
                    n += (unsigned)snprintf(status + n, sizeof status - n, "%sT%u S%u also in scene %u", n ? "; " : "",
                                            t + 1, (to[t] & 0x3F) + 1, j + 1);
                    t = NTRACKS, j = NSETS;
                }
    if (n < sizeof status)
        snprintf(status + n, sizeof status - n, n > 24 ? " OK?" : "  OK: yes");
}

/* A change that acts on its release, pressed before a grid line and let go after it, is that
 * line's (D24): 1 if the line passed while it was down. launch_pos is then the line's. */
static int grid_overshot(const struct ui_action *a)
{
    if (!launch_grid || !ui.running || !grid_at || a->at == ui.now)
        return 0;
    return (int32_t)(grid_at - a->at) > 0 && (int32_t)(ui.now + 1 - grid_at) >= 0;
}

/* The set (PLAN 2.6), its five stages: SONG, SEND A, SEND B, INSERT, MIX. SONG, INSERT and MIX
 * are pages of set_map (main.c), the sends the send's own view. */
static const uint8_t set_page_list[5][8] = { { 0, 1 }, { 0 }, { 0 }, { 2, 3 }, { 4 } };
static const uint8_t set_page_n[5] = { 2, 0, 0, 2, 1 };

/* SELECT on a list page (PLAN 4.3): the next line or the one before, round the ends (the owner,
 * 2026-12-03); the status says the line in full */
static void line_say(unsigned k)            /* the line k below the cursor, in full */
{
    unsigned n, *pos, i;
    const uint8_t *l = list_lines(&n, &pos);
    const char *w;
    i = n ? (*pos + k) % n : 0;              /* (round its end, as the encoders) */
    if (l[i] == XM) {
        moves_say(i, n);
        return;
    }
    w = mix_label(l[i], mix[l[i]]);
    if (w)
        snprintf(status, sizeof status, "%u/%u %s: %s", i + 1, n, mix_params[l[i]].name, w);
    else
        snprintf(status, sizeof status, "%u/%u %s: %g", i + 1, n, mix_params[l[i]].name, mix[l[i]]);
}
static void list_scroll(int d, unsigned step)   /* SELECT: round the list's lines (list_step) */
{
    static int8_t held;
    unsigned n, *pos;
    list_lines(&n, &pos);
    *pos = list_step(*pos, n, d, step, &held);
    line_say(0);
}
/* After encoder k + 1 on a list page: the status says its line's new value, while it is still the
 * list's ("8/20 duck: off" stayed after duck was turned up, 2026-11-18); a turn that said
 * something of its own (a target, a question) keeps it. */
static void list_said(unsigned k)
{
    if (list_page() && (!status[0] || (status[0] >= '1' && status[0] <= '9' && strchr(status, '/'))))
        line_say(k);
}

/* The song list shows (SET's SONG): its white keys are the lists (msdk/ui.h, ui.list_keys). */
static void list_keys_now(void)             /* (the page with the rows: not "feel & name", not "cue") */
{
    ui.list_keys = set_focus && set_stage == 0 && set_paged && set_page == 0;
}
static int hold_pick = -1;                  /* the stage whose module list a hold opened (a stage held +
                                             * SELECT, D34), -1 none: its OK loads, its release loads */
static int hold_no;                         /* NO pressed while a stage was held: its release says nothing more */

/* While a stage is held for SELECT, letting go is what loads: the prompt says so (D34). */
static void hold_prompt(void)
{
    if (pending > -2)
        snprintf(status, sizeof status, pending == slots[stage_slot(ui.focus)].file ? "loaded: let go keeps it"
                 : pending >= 0 && files[pending].shelf ? "on the shelf: let go loads it" : "let go: load  NO: keep");
}

/* SELECT pages this stage (D34): it has its module (MFX: an effect at all; MIX: always) */
static int stage_paged(unsigned st)
{
    int s;
    if (st == S_MIX)
        return 1;
    if (st == ST_MFX) {
        unsigned l[NMFX];
        return mfx_list(trk, l) > 0;
    }
    s = stage_slot(st);
    return s >= 0 && (slots[s].file >= 0 || slot_is_seq(s));
}

static unsigned stage_last_page(unsigned st);
static unsigned *stage_page(unsigned st);
static void mfx_page_step(int d, int wrap);
/* The focused stage a page on or back, stopping at the ends (SELECT, D34) */
static void page_stage(unsigned st, int d)
{
    unsigned *pg, last = stage_last_page(st);
    int p;
    if (st == ST_MFX)
        mfx_page_step(d, 0);
    else if ((pg = stage_page(st))) {
        p = (int)*pg + d;
        *pg = p < 0 ? 0 : (unsigned)p > last ? last : (unsigned)p;
    }
    pending = -2;
}

static void set_stage_go(unsigned st)
{
    set_stage = st, pending = -2;
    list_keys_now();
    if (st == 1 || st == 2) {               /* a send: the send's own view */
        set_paged_show(0);
        ui.focus = ST_SEND, send_sel = st - 1;
        tracks[send_sel].slots_[S_FX2].param_page = 0;
    } else {
        set_paged_show(1);
        ui.focus = set_ret, set_page = set_page_list[st][0];
    }
    if (st == 0 && patch_shown == patch)
        snprintf(status, sizeof status, "%s  SELECT: songs", song_called(patch));
    else
        snprintf(status, sizeof status, "set: %s", set_stage_name[st]);
}

/* MIDI FX's pages d on: its effects' pages one after another in the chain's order, then `+ add`
 * while there are fewer than three (the user, round 3); a tap goes round (wrap), TYPE stops at
 * the ends */
static void mfx_page_step(int d, int wrap)
{
    unsigned l[NMFX], n = mfx_list(trk, l), ps[3 * 16 + 1], pp[3 * 16 + 1], m = 0, i, k, cur = 0;
    int ss = stage_slot(ST_MFX), x;
    for (i = 0; i < n; i++)
        for (k = 0; k < slot_pages(&slots[l[i]]) && k < 16; k++) {
            if ((int)l[i] == ss && k == slots[l[i]].param_page)
                cur = m;
            ps[m] = l[i], pp[m++] = k;
        }
    if (n < NMFX) {
        if (!slots[ss].mem)
            cur = m;
        ps[m] = l[n], pp[m++] = 0;
    }
    x = (int)cur + d;
    x = wrap ? (x % (int)m + (int)m) % (int)m : x < 0 ? 0 : x >= (int)m ? (int)m - 1 : x;
    trk->mfx_shown = ps[x];
    if (slots[ps[x]].mem)
        slots[ps[x]].param_page = pp[x];
}

/* The set's stage st, its pages: on (or back), round the ends. */
/* The set's stage st a page on: a tap wraps (wrap), TYPE stops at the ends as a track's stage does
 * (D25; the review 2026-11-19: the set went round, a track's stopped) */
static void set_page_step(unsigned st, int d, int wrap)
{
    if (st == 1 || st == 2) {
        struct slot *sl = &tracks[send_sel].slots_[S_FX2];
        unsigned n = sl->mem ? slot_pages(sl) : 1;
        int p = (int)sl->param_page + d;
        sl->param_page = wrap ? (sl->param_page + n + (unsigned)(d % (int)n + (int)n)) % n
                              : p < 0 ? 0 : (unsigned)p >= n ? n - 1 : (unsigned)p;
        return;
    }
    {
        unsigned n = set_page_n[st], i;
        for (i = 0; i < n && set_page_list[st][i] != set_page; i++)
            ;
        i = i < n ? i : 0;
        if (wrap)
            set_page = set_page_list[st][(i + n + (unsigned)(d % (int)n + (int)n)) % n];
        else {
            int p = (int)i + d;
            set_page = set_page_list[st][p < 0 ? 0 : p >= (int)n ? (int)n - 1 : p];
        }
    }
}

static void set_enter(void)
{
    set_focus = 1, set_ret = ui.focus < S_MIX + 1 ? ui.focus : ST_VOICE;
    /* the set's buttons are its stages: a latched SET face would make them mutes under its tabs
     * (the user, 2026-11-20: in by TRACKS latched, then TRACKS + the key; the tabs said SEND A, the
     * button muted T2) */
    ui.face = UI_SOUND_FACE;
    set_stage_go(0);
}

static void set_leave(void)
{
    if (!set_focus)
        return;
    set_focus = 0;
    list_keys_now();
    set_paged_show(0);
    ui.focus = set_ret, pending = -2, patch_shown = patch, empty_asked = -1, trash_at = -1, trash_asked = 0;
    status[0] = 0;
}

/* SONG's TYPE: the songs on the disk, "a new song" first (PLAN 2.6). Turned fast (ui_accel), five
 * songs a detent, and "a new song" a stop: the rest of that flick stays on it, so a flick lands
 * there with many songs saved (the user, 2026-11-23); turned slowly, one a detent. */
static void song_one(int d);
static void song_step(int d, unsigned step)
{
    static int8_t held;                     /* a fast turn's direction that landed on a new song */
    unsigned k;
    if (step < UI_FAST || (d > 0 ? 1 : -1) != held)
        held = 0;
    if (held)
        return;
    for (k = step >= UI_FAST ? 5 : 1; k--;) {
        song_one(d);
        if (empty_asked >= 0 && step >= UI_FAST) {
            held = (int8_t)(d > 0 ? 1 : -1);
            return;
        }
        if (strstr(status, "none free"))    /* ("1007 songs saved: none free") */
            return;
    }
}
/* The trash's part of the list: after "a new song", "trash: N", then the songs in it (`x FaWi`),
 * then round to the first song. */
static void trash_show(void)
{
    patch_shown = patch, empty_asked = -1, trash_asked = 0;
    if (trash_at > 0)
        snprintf(status, sizeof status, "x %s: OK restores", song_called((unsigned)trash_at));
    else
        snprintf(status, sizeof status, "trash: %u  OK: empty it", trash_count());
}
/* The song list shown as one list (TRACKS + its key): TYPE walks it in its order, round its ends;
 * a song in the trash is passed. */
static void list_say(void)
{
    if (patch_shown == patch)
        snprintf(status, sizeof status, "%c %d/%u %s", 'A' + list_view, list_cur + 1, list_len[list_view], song_called(patch));
    else
        snprintf(status, sizeof status, "%c %d/%u %s: OK loads", 'A' + list_view, list_cur + 1, list_len[list_view],
                 song_called(patch_shown));
}
static int list_go(int from, int d)         /* the place from `from` (d 0: there or on) with a song, -1 none */
{
    unsigned k, len = list_len[list_view];
    int i = from;
    for (k = 0; k < len; k++, i += d ? d : 1) {
        i = (i % (int)len + (int)len) % (int)len;
        if (patch_exists(list_slot(lists[list_view][i])))
            return i;
    }
    return -1;
}
static void list_browse(int d)
{
    int i = list_go(list_cur + (d > 0 ? 1 : -1), d > 0 ? 1 : -1);
    empty_asked = -1, trash_at = -1;
    if (i < 0) {
        snprintf(status, sizeof status, "list %c: no song to load", 'A' + list_view);
        return;
    }
    list_cur = i, patch_shown = list_slot(lists[list_view][i]);
    list_say();
}
/* The song the list is on, for the lists' keys: 0 when it is on "a new song" or the trash. */
static unsigned list_target(void)
{
    if (empty_asked >= 0 || trash_at >= 0 || !patch_exists(patch_shown))
        return 0;
    return patch_shown;
}
static void list_show(unsigned l)           /* TRACKS + white key l */
{
    int i;
    if (list_view == (int)l) {
        list_view = -1;
        snprintf(status, sizeof status, "all songs  SELECT: songs");
        return;
    }
    if (!list_len[l]) {
        snprintf(status, sizeof status, "list %c empty: KEEP+key adds", 'A' + l);
        return;
    }
    list_view = (int)l;
    i = list_find(l, patch_shown);          /* on the song shown if it is in it, else the first */
    if (i < 0 || !patch_exists(patch_shown))
        i = list_go(0, 1);
    if (i < 0) {
        list_view = -1;
        snprintf(status, sizeof status, "list %c: all in the trash", 'A' + l);
        return;
    }
    empty_asked = -1, trash_at = -1;
    list_cur = i, patch_shown = list_slot(lists[l][i]);
    list_say();
}
static void list_key_add(unsigned l)        /* KEEP + white key l */
{
    unsigned n = list_target();
    int r;
    if (!n) {
        snprintf(status, sizeof status, ui.list_keys ? "KEEP+key: a saved song first" : "KEEP+key: KEEP the song first");
        return;
    }
    r = list_add(l, n);
    if (r == 1)
        snprintf(status, sizeof status, "%s: already %c %s", song_short(n), 'A' + l, list_nth((unsigned)list_find(l, n) + 1));
    else if (r == -1)
        snprintf(status, sizeof status, "list %c is full (%u)", 'A' + l, LIST_MAX);
    else
        snprintf(status, sizeof status, "%s: %c %s", song_short(n), 'A' + l, list_nth(list_len[l]));
}
static void list_key_drop(unsigned l)       /* NO + white key l */
{
    unsigned n = list_target();
    if (!n || list_drop(l, n) < 0) {
        snprintf(status, sizeof status, "%s not in %c", n ? song_short(n) : "that", 'A' + l);
        return;
    }
    snprintf(status, sizeof status, "%s out of %c", song_short(n), 'A' + l);
    if (list_view == (int)l) {              /* shown: the line on the song now there */
        int i = list_len[l] ? list_go(list_cur < (int)list_len[l] ? list_cur : 0, 1) : -1;
        if (i < 0)
            list_view = -1;
        else
            list_cur = i, patch_shown = list_slot(lists[l][i]);
    }
}
static void list_key_move(int d)            /* KEEP + TYPE: the song a place on or back in the list shown */
{
    unsigned n = list_target();
    if (list_view < 0 || !n || list_slot(lists[list_view][list_cur]) != n) {
        snprintf(status, sizeof status, "KEEP+SELECT: show a list first");
        return;
    }
    list_cur = list_move((unsigned)list_view, list_cur, d);
    snprintf(status, sizeof status, "%s: %c %s", song_short(n), 'A' + list_view, list_nth((unsigned)list_cur + 1));
}
/* KEEP held on the song list, nothing else yet: the lists the song is in. */
static const char *list_held_text(void)
{
    static char t[48];
    char l[NLISTS + 1];
    unsigned n = list_target();
    if (!n)
        n = patch_exists(patch) ? patch : 0;
    if (!n)
        return "KEEP + a white key: into that list";
    lists_of(n, l);
    if (!l[0])
        snprintf(t, sizeof t, "%s in no list", song_called(n));
    else {
        char sp[2 * NLISTS + 1];
        unsigned i, k = 0;
        for (i = 0; l[i]; i++)
            sp[k++] = l[i], sp[k++] = ' ';
        sp[k ? k - 1 : 0] = 0;
        snprintf(t, sizeof t, "%s in %s", song_called(n), sp);
    }
    return t;
}
static void song_one(int d)
{
    unsigned n, tn = trash_count();
    song_due = 0, back_due = 0;
    if (list_view >= 0) {                   /* one list shown: its songs, in its order */
        list_browse(d);
        return;
    }
    if (trash_at >= 0) {                    /* in the trash */
        unsigned k = song_walk((unsigned)trash_at, d, 1);
        if (d < 0 && trash_at == 0)
            trash_at = -1, n = 0;           /* back to "a new song" */
        else if (k) {
            trash_at = (int)k, trash_show();
            return;
        } else if (d < 0) {
            trash_at = 0, trash_show();
            return;
        } else
            trash_at = -1, n = song_next(0, 1);   /* past its end: the first song */
    } else if (empty_asked >= 0 && d > 0 && tn) {
        trash_at = 0, trash_show();
        return;
    } else {
        n = song_next(empty_asked >= 0 ? 0 : patch_shown, d);
        if (n == 0 && d < 0 && empty_asked < 0 && tn) {   /* before the first song: the trash's last */
            trash_at = (int)song_walk(0, -1, 1), trash_show();
            return;
        }
    }
    if (n == 0) {                           /* a new song: the first free number, offered */
        unsigned k;
        for (k = 1; k < SONG_MAX && patch_exists(k); k++)
            ;
        if (k >= SONG_MAX) {
            snprintf(status, sizeof status, "%u songs saved: none free", SONG_MAX - 1);
            return;
        }
        patch_shown = patch, empty_asked = (int)k, new_sure = 0;
        snprintf(status, sizeof status, "a new song: OK  KEEP: copy");
        return;
    }
    empty_asked = -1, patch_shown = n;
    if (patch_shown == patch)
        snprintf(status, sizeof status, "%s  SELECT: songs", song_called(patch));
    else
        snprintf(status, sizeof status, "%s: OK loads", song_called(patch_shown));
}

/* NO held + KEEP on SET's SONG list (the user, 2026-11-26): the song it shows to the trash
 * (BACK brings it back); one in the trash gone for good. Not the song loaded, nor one cued. */
static void song_unkeep(void)
{
    unsigned n;
    if (!set_focus || set_stage != 0) {
        snprintf(status, sizeof status, "NO + KEEP: on SET's SONG list");
        return;
    }
    if (trash_at > 0) {                     /* thrown away twice: gone (the file at the stop), asked */
        unsigned k = (unsigned)trash_at;    /* once: the one act with no BACK (the user, 2026-11-27) */
        trash_del = k;
        snprintf(status, sizeof status, "%s gone for good? OK", song_short(k));
        return;
    }
    n = patch_shown;
    if (trash_at == 0 || empty_asked >= 0 || !patch_exists(n)) {
        snprintf(status, sizeof status, "SELECT a song first");
        return;
    }
    if (n == patch || n == song_due) {
        snprintf(status, sizeof status, "%s is %s: not now", song_short(n), n == patch ? "loaded" : "cued");
        return;
    }
    bk_drop();
    bk.kind = BK_TRASH, bk.k = n;
    song_on[n] = 0, song_tr[n] = 1, songs_moving = 1;
    patch_shown = patch;
    snprintf(status, sizeof status, "%s to the trash", song_short(n));
    bk_note();
}
static void trash_gone(void)                /* OK on "gone for good?": the song it asked about */
{
    unsigned k = trash_del;
    trash_del = 0;
    if (!k || trash_at != (int)k || !song_in(k, 1)) {   /* (TYPE moved on: not another one) */
        snprintf(status, sizeof status, "called off");
        return;
    }
    song_gone[k] = 1, songs_moving = 1;
    if (bk.kind == BK_TRASH && bk.k == k)
        bk_drop();
    snprintf(status, sizeof status, "%s gone for good", song_short(k));
    trash_at = trash_count() ? 0 : -1;
}

/* A track's level, sends or pan (k 0-3) by hand: the SET face's knobs, a track held. */
static void strip_turn(unsigned t, unsigned k, int delta, unsigned step)
{
    static const char *const nm[4] = { "level", "send A", "send B", "pan" };
    struct track *q = &tracks[t < NTRACKS ? t : 0];
    float *v = k == 0 ? &q->level : k == 1 ? &q->send : k == 2 ? &q->send2 : &q->pan;
    float lo = k == 3 ? -100 : 0;
    float was = *v;
    if (k > 3)
        return;
    *v += delta * (float)step / 4.0f;
    if (k == 0 && *v > 100) {               /* past 100: a bigger share, the others give way (the */
        static unsigned aim;                /* user, 2026-11-14: "one track ends up too quiet, even */
        static float db;                    /* turned all the way up"): every other sounding track */
        const float f = 100.0f / *v;        /* down by the same ratio, so the sum doesn't climb into */
        unsigned i, n = 0, others = 0;      /* the limiter (aim, db: this move's, for the status) */
        for (i = 0; i < NTRACKS; i++)
            others += &tracks[i] != q && !track_empty(i) && tracks[i].level > 0;
        if (others && (aim != t + 1 || strncmp(status, "T", 1) || !strstr(status, " louder: others ")
            || bk.kind != BK_LEVELS || bk.fwd)) {   /* a new move: BACK keeps the levels before it */
            aim = t + 1, db = 0;            /* (the user, round 2, the review's 14) */
            bk_drop();
            bk.kind = BK_LEVELS, bk.t = t;
            for (i = 0; i < NTRACKS; i++)
                bk.lv[i] = tracks[i].level;
            bk.lv[t] = was;
            snprintf(bk.what, sizeof bk.what, "T%u louder", t + 1);
        }
        for (i = 0; i < NTRACKS; i++)
            if (&tracks[i] != q && !track_empty(i) && tracks[i].level > 0)
                tracks[i].level *= f, n++;
        *v = 100;
        if (n) {
            db += 20.0f * log10f(f);
            snprintf(status, sizeof status, "T%u louder: others %.1f dB", t + 1, db);
            return;
        }
    }
    *v = *v < lo ? lo : *v > 100 ? 100 : *v;
    if ((k == 1 || k == 2) && !send_fx_name(k - 1u))
        snprintf(status, sizeof status, "T%u %s %d: the send is empty", t + 1, nm[k], (int)*v);
    else
        snprintf(status, sizeof status, "T%u %s %d", t + 1, nm[k], (int)*v);
}

/* An empty SOURCE gets a seq (PLAN 2.4: REC on a track with nothing that records notes). 1 if
 * the track has a recorder of notes now. */
static int rec_seq_in(void)
{
    unsigned t = (unsigned)(trk - tracks), k;
    int f = find_file("seq", MOD_MIDI);
    if (rec_slot(t))
        return 1;
    if (slots[S_MIDI].mem || f < 0)
        return 0;
    slots[S_MIDI].file = f, slots[S_MIDI].nvalues = 0;
    for (k = 0; k < NSCENES; k++)           /* (the scenes have no values for it yet) */
        scenes[k].nv[S_MIDI] = 0;
    swap_slot(S_MIDI);
    return rec_slot(t) != 0;
}

/* REC on the track in trk (PLAN 2.4): its recorder told on Shuttle's grid. Idle: armed (from
 * the next grid line while playing, OK: now; from PLAY or the first key while stopped); armed:
 * not after all; recording: the take ends on the grid (a first take at the end of its bar);
 * an end waiting: called off. A looper on VOICE records audio the same way (phase 7); stopped,
 * its take starts at once (free, from REC to REC). */
/* A dub's REC taps: one ends it on the grid, a second within the double tap ends it now. */
static unsigned rec_tap_t;                  /* the track whose dub REC last tapped, + 1, and when */
static uint32_t rec_tap_at;
static void rec_here(void)
{
    unsigned t = (unsigned)(trk - tracks), st;
    int dbl;
    if (!rec_seq_in()) {
        snprintf(status, sizeof status, slots[S_MIDI].mem ? "T%u %s: no REC (use seq / looper)"
                                                           : "T%u: no seq on the disk", t + 1, slots[S_MIDI].desc ? slots[S_MIDI].desc->name : "");
        return;
    }
    st = rec_state(t);
    dbl = rec_tap_t == t + 1 && ui.now - rec_tap_at < UI_DOUBLE;
    rec_tap_t = 0;
    if (dbl && st != MOD_RS_RECORDING) {    /* a dub double tapped: the end, now (ended by the first tap
                                             * already, the grid now: the second starts nothing) */
        if (st == MOD_RS_DUBBING)
            rec_go(t, MOD_REC_END);
        else if (st == MOD_RS_ARMED && trk->rec_due == MOD_REC_START)
            rec_go(t, MOD_REC_START);       /* a start waiting for the grid (a replace, a first take): now */
        else
            trk->rec_due = 0, rec_words(t, 0);
        song_edit();
        return;
    }
    if (st == MOD_RS_DUBBING)
        rec_tap_t = t + 1, rec_tap_at = ui.now;
    if (st == MOD_RS_RECORDING && rec_k(t) == S_MIDI && trk->dub_after) {
        trk->dub_after = 0;                 /* a first take's end waiting: again, no dub after it */
        rec_words(t, 2);
    } else if (trk->rec_due == MOD_REC_END) {   /* an end waiting: it records on */
        trk->rec_due = 0;
        rec_words(t, 0);                    /* (an end waiting: called off, it records on) */
    } else if (st == MOD_RS_ARMED) {        /* armed: not after all */
        trk->rec_due = 0;
        rec_verb(t, MOD_REC_END);
        rec_words(t, 0);
    } else if (st >= MOD_RS_RECORDING) {
        if (st == MOD_RS_DUBBING && launch_grid && ui.running) {
            trk->rec_due = MOD_REC_END;
            rec_words(t, 0);
        } else {                            /* (a first take ends at the end of its bar itself) */
            unsigned now = (unsigned)rec_verb(t, MOD_REC_END) & 0xFFu;
            if (st == MOD_RS_RECORDING && rec_k(t) == S_MIDI && now == MOD_RS_RECORDING)
                trk->dub_after = 1;         /* (seq's: a dub follows; REC again, none) */
            rec_words(t, st == MOD_RS_RECORDING && now == MOD_RS_RECORDING ? 1 : 0);
        }                                   /* (a looper's first take goes on as a dub) */
    } else if (!ui.running) {
        st = (unsigned)rec_verb(t, MOD_REC_ARM) & 0xFFu;
        if (st != MOD_RS_IDLE)              /* (not taken: the recorder said why) */
            rec_words(t, 0);
    } else if (launch_grid && (rec_replace || !rec_has_loop(t))) {
        /* a replace waits for the grid, it wipes (the owner, 2026-12-01: no racing to play before
         * it clears), and a first take, it sets the loop; a double tap starts either now */
        rec_verb(t, MOD_REC_ARM);
        trk->rec_due = MOD_REC_START;
        rec_words(t, 0);
        rec_tap_t = t + 1, rec_tap_at = ui.now;
    } else                                  /* a dub over a loop: at once (with nothing played it costs nothing) */
        rec_go(t, MOD_REC_START);
    if (looper_waits(t))                    /* a looper's `start` at a level: the sound starts it, not
                                             * PLAY, a key or the grid */
        snprintf(status, sizeof status, "T%u waits for %s  NO: off", t + 1, looper_label(8, (float)looper_waits(t)));
    song_edit();
}

/* A key, before the tracks hear it (PLAN 2.4): stopped with a track armed, the first key starts
 * the clock and the take with it (not on the step page: there it is step entry); playing, a
 * key just before the grid line a take waits for (half a step of seq's) starts it now, so the
 * key is the take's (seq takes the keys held at its start). */
static void rec_key(const struct ui_action *a)
{
    unsigned t, keys = key_group ? key_group : 1u << focus_track, go = 0;
    if (a->type != UI_NOTE_ON)
        return;
    for (t = 0; t < NTRACKS; t++)
        if (keys >> t & 1 && rec_state(t) == MOD_RS_ARMED)
            go |= 1u << t;
    if (!go)
        return;
    if (!ui.running) {
        if (clk.source != CLK_INT || preroll_left || step_page())
            return;
        clock_play();                       /* (the take starts at the clock's start: main.c) */
        clock_behind(ui.now - a->at);
        ui.running = clk.running;
        return;
    }
    for (t = 0; t < NTRACKS; t++) {
        const float *v = tracks[t].slots_[S_MIDI].value;
        unsigned r, half, to;
        if (!(go >> t & 1) || tracks[t].rec_due != MOD_REC_START || !launch_grid)
            continue;
        r = (unsigned)((int)(v[2] + 0.5f));     /* seq's step len: its step's ticks, half of them */
        half = step_len((int)r) / 2;
        to = grid_ticks() - clk.pos % grid_ticks();
        if (to <= half)
            rec_go(t, MOD_REC_START);
    }
}

/* OK on song n (the song list's MEMORY, or the running list's next): loaded stopped, else built
 * behind and cut on the grid (the second deck); again: now. */
static void ok_song(unsigned n)
{
    list_pick_set(n);                       /* (from a list, or the set's next: the list runs) */
    if (song_due == n && deck_cut_due())    /* the cut cued, again: now */
        song_go = 1, song_at = clk.pos;
    else if (song_due || !launch_grid || !ui.running || !patch_exists(n))   /* again: now */
        load_patch(n);
    else if (deck_bg_song() == n)
        deck_cue_cut();                     /* built behind (or building): the cut, on the grid */
    else
        deck_build_start(n);                /* playing: built behind (the second deck) */
}

/* NO: call off what waits or is asked (PLAN rule 7). 1 if there was something. */
static int call_off(void)
{
    if (recover_asked) {                    /* NO: not now, nothing dropped (the user, 2026-11-27): the
                                             * work becomes its song's .UNS, back as left at its load */
        int n = rec_addr[0] && rec_room(REC_HALF + 1) ? rec_read(rec_text, rec_cap) : 0;
        const char *i = n > 0 ? strstr(rec_text, "\nI ") : 0;
        unsigned s = i ? list_slot(hex8(i + 3)) : 0;
        recover_asked = 0;
        n = s && wait_put(s, WAIT_UNS, rec_text, (unsigned)n);
        rec_done();
        if (n) {
            recover_clear();
            snprintf(status, sizeof status, "%s: unsaved, back at its load", song_short(s));
        } else                              /* (a song never saved: the file stays, as when ignored) */
            snprintf(status, sizeof status, "unsaved work kept for next start");
        return 1;
    }
    if (bnc_ask >= 0) {                     /* the bounce's end elsewhere: not after all; it goes on */
        bnc_ask = -1;
        snprintf(status, sizeof status, "bounce goes on");
        return 1;
    }
    if (glide_song && !song_due) {          /* a glide first: called off where it got to */
        tempo_ramp_off();
        snprintf(status, sizeof status, "glide: called off at %.0f", mix[X_TEMPO]);
        return 1;
    }
    if (back_due) {                         /* going back: called off */
        song_due = 0, back_due = 0, patch_shown = patch;
        snprintf(status, sizeof status, "back: called off");
        return 1;
    }
    if (anything_due()) {
        unsigned t;
        for (t = 0; t < NTRACKS; t++) {
            tracks[t].mute_due = 0, tracks[t].state_due = -1, tracks[t].relaunch_due = 0;
            if (rec_state(t) == MOD_RS_ARMED)   /* armed: not after all */
                rec_verb(t, MOD_REC_END);
            tracks[t].rec_due = 0;
        }
        set_due = -1;
        if (song_due)
            song_due = 0, patch_shown = patch;
        snprintf(status, sizeof status, "called off: nothing waits");
        if (bnc.st == BN_ARMED || bnc.st == BN_REC) {   /* a bounce: nothing kept */
            bounce_free(), bnc.st = BN_IDLE;
            snprintf(status, sizeof status, "bounce: called off");
        }
        return 1;
    }
    if (ui.list_keys && list_run >= 0 && !asked_other()
        && (patch_shown == patch || patch_shown == list_next_song)) {
        /* on the song list with nothing else waiting (the cursor where the list put it): the
         * running list stops (the user, the review's second round) */
        snprintf(status, sizeof status, "list %c stopped", 'A' + list_run);
        list_run = -1, list_detour = 0, list_next_song = 0, patch_shown = patch;   /* (SHUTTLE.CFG's `L`
                                             * line goes at its next write) */
        return 1;
    }
    if (anything_asked()) {
        pending = -2, save_asked = 0, tempo_asked = 0, empty_asked = -1, over_ask = 0, keep_ask = -1;
        trash_at = -1, trash_asked = 0, trash_del = 0;
        patch_shown = patch, song_due = 0;
        snprintf(status, sizeof status, "called off");
        return 1;
    }
    if (hand_set >= 0) {                    /* a morph by hand: back where it was */
        if (sets[hand_set].has_mix)
            smix_put(0.0f);                 /* (the mix too) */
        morph_finish();
        snprintf(status, sizeof status, "morph: let go");
        return 1;
    }
    return 0;
}

/* BACK (TRACKS + NO, PLAN 2.5): the one copy back, or forward again (main.c, bk_back). Audio
 * keeps its own (the pool holds no copy of a take): on a looper's track, a take being made is
 * called off, else its last layer taken back, through the record seam (phase 7). */
static void back(void)
{
    unsigned t = (unsigned)(trk - tracks), st;
    if (rec_k(t) == S_ENGINE && (st = (unsigned)rec_verb(t, MOD_REC_STATE)) & (MOD_RS_TAKE | 0xFFu)
        && (st & 0xFFu || bk.kind == BK_NONE || loop_gen[t] > bk.gen)) {   /* (a later copy: that first) */
        rec_verb(t, MOD_REC_RESTORE);       /* (dubbing: the dub ends and goes, a classic looper's undo) */
        snprintf(status, sizeof status, st & 0xFFu && (st & 0xFFu) != MOD_RS_DUBBING ? "T%u looper: the take called off"
                 : "T%u looper: the last layer back", t + 1);
        return;
    }
    bk_back();
}

/* A knob on Shuttle's own settings (MIX's from `disk` on, SET.CFG; the cut's setup in the
 * background view): not the song's, so the song stays saved (the review 2026-11-27, 32). */
static int act_global(const struct ui_action *a)
{
    int x;
    if (a->type == UI_LEVEL)
        return view_bg && deck_bg_song();
    if (a->type != UI_PARAM || (set_focus ? !set_paged || master_page() : stage_slot(a->stage) >= 0))
        return 0;
    x = mix_cell(a->k);
    return x >= X_GLOBAL && x < NMIX;
}

static void act(const struct ui_action *a)
{
    struct ui_action yes;
    int aimed;
    if (a->type == UI_KEYS_OK && (anything_asked() || chop_st)) {
        yes = *a, yes.type = UI_OK;         /* keys held while something is asked: OK answers it */
        a = &yes;                           /* (a module chosen with a chord held, U1; a chop ended with
                                             * its last cut's key still down) */
    }
    aimed = ui.focus == ST_SEND && (a->type == UI_TYPE || a->type == UI_HOLD_SELECT
                                        || (a->type == UI_PARAM && a->stage == ST_SEND)
                                        || ((a->type == UI_OK || a->type == UI_HOLD_UP || a->type == UI_BYPASS)
                                            && pending > -2));
    unsigned t;
    if (a->type != UI_NONE)                 /* the hands moved on: the cost line no longer says BACK */
        bk.fresh = 0;
    if (aimed)                              /* what's aimed at a send is done with the track that */
        track_use(send_sel);                /* holds it in hand, then back */
    /* choosing a module: anything but TYPE, OK, NO and the keys means the hands have moved on: the
     * choice is dropped, and the control does its own job */
    if (pending > -2 && a->type != UI_TYPE && a->type != UI_OK && a->type != UI_NO && a->type != UI_NOTE_ON
            && a->type != UI_NOTE_OFF && a->type != UI_WIPE && a->type != UI_NONE && a->type != UI_HOLD_SELECT
            && a->type != UI_HOLD_UP && !(a->type == UI_BYPASS && hold_pick >= 0)
            && !(a->type == UI_FACE_HINT && !set_focus))    /* (TRACKS once, beside OK: a slip for it,
                                                             * the owner 2026-12-04; nothing changes) */
        pending = -2, status[0] = 0;
    if (keep_ask >= 0 && a->type != UI_OK && a->type != UI_NO && a->type != UI_WIPE && a->type != UI_NONE
            && a->type != UI_KEEP_SCENE && a->type != UI_KEEP_STATE && a->type != UI_KEEP_CUR)
        keep_ask = -1;                      /* the hands moved on: nothing kept */
    if (bnc_ask >= 0 && a->type != UI_OK && a->type != UI_NO && a->type != UI_WIPE && a->type != UI_NONE
            && a->type != UI_BOUNCE && a->type != UI_NOTE_ON && a->type != UI_NOTE_OFF)
        bnc_ask = -1;                       /* the hands moved on: the bounce goes on */
    if (over_ask && a->type != UI_TYPE && a->type != UI_OK && a->type != UI_NO && a->type != UI_WIPE && a->type != UI_HOLD_UP
            && a->type != UI_NOTE_ON && a->type != UI_NOTE_OFF && a->type != UI_NONE)
        over_ask = 0;                       /* the hands moved on: dropped, as a choice is */
    if (a->type != UI_OK && a->type != UI_NO && a->type != UI_WIPE && a->type != UI_NONE
            && !(set_focus && set_stage == 0 && a->type == UI_TYPE))
        empty_asked = set_focus && set_stage == 0 ? empty_asked : -1;
    if (a->type != UI_OK && a->type != UI_NO && a->type != UI_WIPE && a->type != UI_NONE)
        recover_asked = 0;                  /* the hands moved on: the file stays, for next time */
    if ((a->type == UI_PARAM || a->type == UI_LEVEL || (a->type == UI_BYPASS && hold_pick < 0) || a->type == UI_SOUND
            || a->type == UI_TEMPO || a->type == UI_TEMPO_TURN || a->type == UI_KEEP_STATE
            || a->type == UI_KEEP_SCENE) && !act_global(a))
        song_edit();
    switch (a->type) {
    case UI_STAGE:                          /* SOUND: focus the stage; again: its next page */
        if (set_focus) {
            if (a->stage == set_stage)
                set_page_step(set_stage, 1, 1);
            else
                set_stage_go(a->stage);
            break;
        }
        if (a->stage == ui.focus && a->stage == ST_MFX) {
            mfx_page_step(1, 1);
        } else if (a->stage == ui.focus) {
            int sl = stage_slot(a->stage);
            unsigned n = sl < 0 ? MIX_PAGES : slot_is_seq(sl) ? SEQ_PAGES : slot_pages(&slots[sl]);
            unsigned *pg = sl < 0 ? &mix_page : &slots[sl].param_page;
            const struct mod_table *t = sl < 0 ? 0 : slot_table_on(&slots[sl], *pg);
            unsigned nx = t ? t->first + t->rows : *pg + 1;     /* a table (2.4): past it, the next tab */
            *pg = nx < n ? nx : 0;
        } else {
            ui.focus = a->stage;
            pending = -2;
        }
        break;
    case UI_HOLD_SELECT: {                  /* a stage held + SELECT: its module (D34); letting go loads */
        unsigned *pg, last;
        int p;
        if (set_focus) {
            if (a->stage != set_stage)
                set_stage_go(a->stage);
            if (a->stage == 1 || a->stage == 2)     /* a send: its module */
                hold_pick = (int)a->stage, browse_step(a->delta, a->step), hold_prompt();
            else                                    /* SONG, INSERT, MIX: no module, its pages */
                set_page_step(set_stage, a->delta, 0);
            break;
        }
        if (stage_slot(a->stage) >= 0) {
            if (ui.focus != a->stage)       /* the stage held is the one chosen for (and shown) */
                ui.focus = a->stage, pending = -2;
            hold_pick = (int)a->stage;
            browse_step(a->delta, a->step), hold_prompt();
            break;
        }
        last = stage_last_page(a->stage);   /* MIX: no module; its pages, as D25 had (the peek) */
        peek_begin(a->stage);
        peek_paged = 1;
        if ((pg = stage_page(a->stage))) {
            p = (int)*pg + a->delta;
            *pg = p < 0 ? 0 : (unsigned)p > last ? last : (unsigned)p;
        }
        pending = -2;
        break;
    }
    case UI_HOLD_UP:                        /* the stage let go: what its hold chose, loaded */
        if (hold_pick >= 0 && pending > -2 && !over_ask)    /* (asked already, by OK: it waits) */
            commit_pending();
        hold_pick = -1;
        break;
    case UI_MUTE: {                         /* low black k (TRACKS held, SET latched): a mute on the grid; twice: now */
        struct track *q = &tracks[a->stage];
        if (view_bg && deck_bg_song()) {    /* the background view: the track's entry mute */
            unsigned bg = deck_bg(), t;
            if (!(decks[bg].entry_mute & 0x80)) {   /* the first: from its mutes as they are */
                decks[bg].entry_mute = 0x80;
                for (t = 0; t < NTRACKS; t++)
                    decks[bg].entry_mute |= (uint8_t)((decks[bg].tracks_[t].muted != 0) << t);
            }
            decks[bg].entry_mute ^= (uint8_t)(1u << a->stage);
            snprintf(status, sizeof status, "%s comes in with T%u %s", song_short(deck_bg_song()), a->stage + 1,
                     decks[bg].entry_mute >> a->stage & 1 ? "muted" : "on");
            break;
        }
        if (solo_t >= 0) {                  /* in a solo: the first press ends it, nothing else */
            unsigned i;
            solo_t = -1;
            for (i = 0; i < NTRACKS; i++)
                mute_apply(i);
            snprintf(status, sizeof status, "solo off");
            break;
        }
        if (track_empty(a->stage) && !q->muted && !q->mute_due) {
            /* nothing to mute: muted, a voice loaded later starts silent (the user, 2026-11-23) */
            snprintf(status, sizeof status, "T%u empty: TRACKS + its key focuses", a->stage + 1);
            break;
        }
        if (!launch_grid || !ui.running || grid_overshot(a))   /* stopped, the grid "now", or let go */
            q->mute_due = 0, mute_flip(a->stage);   /* just past the line it was pressed before */
        else if (a->delta)                  /* a double tap: the first queued it; now instead */
            q->mute_due = 0, mute_flip(a->stage);
        else                                /* a tap: it waits for the grid; a slow second tap does
                                             * nothing (D8: NO calls it off, not the same button) */
            q->mute_due = 1;
        snprintf(status, sizeof status, "T%u %s%s", a->stage + 1, q->mute_due ? (q->muted ? "on" : "mute")
                 : q->muted ? "muted" : "on", q->mute_due ? " at the grid  NO: off" : "");
        break;
    }
    case UI_TYPE:
        if (over_ask) {                     /* over the budget: TYPE picks, OK does it, NO not */
            int k = (int)over_pick + (a->delta > 0 ? 1 : -1);
            over_pick = (unsigned)(k < (over_room ? 0 : 1) ? 2 : k > 2 ? (over_room ? 0 : 1) : k);
            over_say();
            break;
        }
        if (src_page()) {                   /* a sample module's SOURCE page: TYPE moves in it */
            src_scroll(a->delta, a->step);
            break;
        }
        if (list_page()) {                  /* a MIX's list: TYPE moves in it */
            list_scroll(a->delta, a->step);
            break;
        }
        if (set_focus) {
            if (set_stage == 0)
                song_step(a->delta, a->step);
            else if ((set_stage == 1 || set_stage == 2) && stage_paged(ST_SEND))
                set_page_step(set_stage, a->delta, 0);  /* a send with its module: its pages */
            else if (set_stage == 1 || set_stage == 2)
                browse_step(a->delta, a->step);
            else if (master_page() && master_cells_now()[0] >= 0)
                master_turn(0, a->delta, a->step);  /* INSERT: the EQ's low */
            break;
        }
        if (stage_paged(ui.focus)) {        /* a stage with its module: its pages (D34) */
            page_stage(ui.focus, a->delta);
            break;
        }
        browse_step(a->delta, a->step);     /* an empty stage: its modules, OK loads */
        break;
    case UI_LEVEL:                          /* SET: track k's level, encoder n under button n */
        if (view_bg && deck_bg_song()) {    /* the background view: 1-3 the cut's setup */
            if (a->k >= 1 && a->k <= 3) {
                unsigned x = cue_map[a->k - 1];
                const char *w;
                mix[x] = knob_step(&mix_params[x], mix[x], a->delta, a->step);
                w = mix_label(x, mix[x]);
                snprintf(status, sizeof status, "%s: %s", mix_params[x].name, w ? w : "");
                settings_due = ui.now + UI_RATE * 2 + 1;    /* (Shuttle's, SET.CFG) */
            }
            break;
        }
        strip_turn(a->k, 0, a->delta, a->step);
        break;
    case UI_PARAM:
        if (set_focus) {
            if (ui.held_stage >= 0 && ui.held_stage != (int)set_stage)
                break;                      /* (no peeking inside the set yet) */
            if (master_page())
                master_turn(a->k + 1u, a->delta, a->step);
            else
                turn(set_paged ? ui.focus : ST_SEND, a->k, a->delta, a->step), list_said(a->k);
            break;
        }
        if (ui.held_stage >= 0 && a->stage == (unsigned)ui.held_stage)
            peek_begin(a->stage), peek_turned = 1;  /* a peek: that stage shown while held */
        if (a->stage == shown_stage() && src_page()) {  /* the SOURCE page: encoder 1 chooses */
            if (a->k == 0)
                src_turn(a->delta);
            break;
        }
        turn(a->stage, a->k, a->delta, a->step);
        list_said(a->k);
        break;
    case UI_SOUND: {                        /* SET: a track held + 1-4: its VOICE's page 1 */
        struct slot *sl;
        unsigned pg;
        track_use(a->stage);
        sl = &slots[S_ENGINE], pg = sl->param_page;
        sl->param_page = 0;
        turn(ST_VOICE, a->k, a->delta, a->step);
        sl->param_page = pg;
        track_use(focus_track);
        break;
    }
    case UI_MORPH:                          /* a scene key held + an encoder: toward it by hand */
        hand_turn(a->k, a->delta, a->step);
        break;
    case UI_MORPH_UP:                       /* let go: it stays where it is */
        if (hand_set == (int)a->k)
            snprintf(status, sizeof status, "scene %u %d%%  OK: take it", a->k + 1, (int)(hand_f * 100.0f + 0.5f));
        break;
    case UI_TEMPO_TURN:                     /* PLAY held + a knob: the tempo, a BPM a detent */
    case UI_TEMPO: {                        /* PLAY held + REC tapped: the taps' tempo */
        float bpm;
        if (a->type == UI_TEMPO && src_tap())   /* on a SOURCE page's tempo line: the source's */
            break;
        bpm = a->type == UI_TEMPO ? ui_bpm10() / 10.0f : mix[X_TEMPO] + a->delta * (float)a->step / 4.0f;
        if (clk.source != CLK_INT) {
            snprintf(status, sizeof status, "tempo: from %s", clock_name[clk.source]);
            break;
        }
        bpm = bpm < 30 ? 30 : bpm > 300 ? 300 : bpm;
        if (tempo_try())
            set_tempo(bpm), snprintf(status, sizeof status, "tempo %.1f", bpm), tempo_after();  /* (its word last) */
        else
            ui_set_bpm(mix[X_TEMPO]);       /* (the loops' lock: asked) */
        break;
    }
    case UI_FOCUS:                          /* TRACKS + button k (SET latched: the button): focus */
        if (a->k >= NTRACKS)                /* track k; from the set, out to it */
            break;
        if (key_group) {                    /* a focus ends a key group: the keys follow it again */
            keys_end();                     /* (the focused one then only lets the group go) */
            key_group = 0;
            if (a->k == focus_track && !set_focus) {
                snprintf(status, sizeof status, "keys follow the focus: T%u", focus_track + 1);
                break;
            }
        }
        if (set_focus) {
            set_leave();
            if (a->k == focus_track)
                break;
        } else if (a->k == focus_track) {   /* the focused one: only its name (it opened the set, a
                                             * "recipe for falling off the rails", the owner 2026-12-01;
                                             * the set is TRACKS + OK) */
            const struct mod_desc *v = tracks[a->k].slots_[S_ENGINE].desc;
            snprintf(status, sizeof status, "T%u %s", a->k + 1, v ? v->name : "empty");
            break;
        }
        keys_end();
        t = focus_track;
        focus_track = a->k;
        track_use(focus_track);
        snprintf(status, sizeof status, "T%u", focus_track + 1);
        /* The page (the owner, 2026-12-01): the same stage if this track has it, or if it was empty
         * on the track left (filling it track by track); else VOICE (its order VOICE, SOURCE,
         * INSERT, MIX, MIDI FX starts with VOICE, which is either there or what to choose next). */
        {                                   /* (the button pressed with TRACKS peeks its stage: the page
                                             * meant is the one the peek goes back to) */
            unsigned *fp = peek_st >= 0 ? &peek_focus : &ui.focus;
            if (*fp <= S_MIX && stage_has(t, *fp) && !stage_has(focus_track, *fp)) {
                *fp = ST_VOICE, pending = -2;
                snprintf(status, sizeof status, "T%u VOICE", focus_track + 1);
            }
        }
        break;
    case UI_GROUP: {                        /* hold track n, tap m (and more): the keys play them */
        unsigned g = a->delta > 1 && key_group ? key_group : 1u << a->stage, n = 0;
        char *p = status;
        set_leave();
        keys_end();
        key_group = g | 1u << a->k;
        p += snprintf(p, sizeof status, "keys:");
        for (t = 0; t < NTRACKS; t++)
            if (key_group >> t & 1)
                p += snprintf(p, sizeof status - (p - status), "%sT%u", n++ ? "+" : " ", t + 1);
        status_hint("TRACKS+track: let go");
        break;
    }
    case UI_STATE:                          /* TRACKS + middle black k: the focused track's state */
        trk->deviated = set_on >= 0;        /* taken by hand: the set's scenes pass it by */
        if (a->delta || !launch_grid || !ui.running)
            trk->state_due = -1, scene_go(a->k, 0);
        else {
            trk->state_due = (int)a->k;     /* (again, slowly: still waits, D8; another: that one) */
            snprintf(status, sizeof status, "T%u state %u at the grid  NO: off", focus_track + 1, a->k + 1);
        }
        break;
    case UI_SCENE:                          /* TRACKS + high black k (on its release): a scene */
        if (view_bg && deck_bg_song()) {    /* the background view: the scene it comes in on */
            unsigned bg = deck_bg();
            deck_enter(bg);
            if (!sets[a->k].used)
                snprintf(status, sizeof status, "scene %u empty in %s", a->k + 1, song_short(patch));
            else {
                decks[bg].entry_scene = decks[bg].entry_scene == (int)a->k + 1 ? 0 : (int)a->k + 1;   /* again: as saved */
                if (decks[bg].entry_scene)
                    snprintf(status, sizeof status, "%s comes in on scene %u", song_short(patch), a->k + 1);
                else
                    snprintf(status, sizeof status, "%s comes in as saved", song_short(patch));
            }
            deck_leave();
            break;
        }
        if (!sets[a->k].used) {
            snprintf(status, sizeof status, "scene %u empty: KEEP+key stores", a->k + 1);
            break;
        }
        if (grid_overshot(a)) {             /* that line's, now */
            set_due = (int)a->k, launch_pos = grid_pos, launch();
            break;
        }
        set_due = (int)a->k;                /* (again, slowly: still waits, D8) */
        if (a->delta || !launch_grid || !ui.running)
            launch_pos = clk.pos, launch();
        snprintf(status, sizeof status, "scene %u%s", a->k + 1, set_due < 0 ? "" : " at the grid  NO: off");
        if (bk.kind == BK_DROP && bk.drop_at == ui.now && !bk.fwd)
            bk_note();                      /* (tweaks dropped: BACK has them) */
        break;
    case UI_KEEP_STATE: {                   /* KEEP + middle black k: what plays, kept as state k */
        int over = scenes[a->k].used, j;    /* (one there: overwritten, BACK's copy first) */
        for (j = 0; j < NSETS && (keep_go || !sets[j].used || j == set_on || sets[j].state[focus_track] != a->k); j++)
            ;
        if (j < NSETS && keep_ask != 8 + (int)a->k) {
            keep_ask = 8 + (int)a->k;       /* another scene's state: asked first */
            snprintf(status, sizeof status, "T%u S%u in scene %d? again/OK", focus_track + 1, a->k + 1, j + 1);
            break;
        }
        keep_ask = -1;
        bk_state(focus_track, a->k);
        scene = a->k;                       /* switched to the kept state, * cleared, + if off-scene */
        scene_store(a->k);
        trk->deviated = (set_on >= 0 && sets[set_on].used && sets[set_on].state[focus_track] != a->k) ? 1u : 0u;
        snprintf(status, sizeof status, "T%u state %u stored", focus_track + 1, a->k + 1);
        if (over)
            bk_note();
        break;
    }
    case UI_KEEP_CUR: {                     /* KEEP + OK: confirm open KEEP, or update current scene */
        struct ui_action y = *a;
        if (keep_ask >= 0) {
            y.type = keep_ask >= 8 ? UI_KEEP_STATE : UI_KEEP_SCENE, y.k = (uint8_t)(keep_ask & 7);
            keep_go = 1, keep_ask = -1;
            act(&y);
            keep_go = 0;
            break;
        }
        if (set_on >= 0)
            y.k = (uint8_t)set_on;
        else {
            unsigned f;
            for (f = 0; f < 5 && sets[f].used; f++)
                ;
            y.k = (uint8_t)(f < 5 ? f : 0);
        }
        y.type = UI_KEEP_SCENE;
        act(&y);
        break;
    }
    case UI_KEEP_SCENE: {                   /* KEEP + high black k: what is heard, as scene k */
        uint8_t to[NTRACKS];
        unsigned asks;
        set_plan(a->k, to, &asks);
        if (asks && !keep_go && keep_ask != (int)a->k) {
            keep_ask = (int)a->k;           /* another scene would change: asked first */
            keep_say(a->k, to, asks);
            break;
        }
        keep_ask = -1;
        if (set_store(a->k))
            bk_note();
        break;
    }
    case UI_BOUNCE: {                       /* KEEP + low black k (or KEEP + PLAY: the focused track):
                                             * track k, or its key group, kept as audio in place (D16:
                                             * on the group's highest track), from the next bar
                                             * (docs/BOUNCE.md). Bouncing: KEEP + PLAY or a source's
                                             * key ends it there; another track's ends it on that track,
                                             * the sources kept, muted (the owner, 2026-12-07) */
        unsigned k = a->k < NTRACKS ? a->k : focus_track, g = key_group >> k & 1 ? key_group : 1u << k;
        if (a->stage) {                     /* a chord: low keys held, this one joins them */
            if (bnc.st == BN_ARMED || bnc.st == BN_IDLE) {
                unsigned src = (bnc.st == BN_ARMED ? bnc.src : (unsigned)a->stage) | g;
                bnc.st = BN_IDLE;
                if (bounce_arm(src, 0, bounce_top(src)))
                    bounce_say();
            } else if (!(bnc.src >> k & 1))
                snprintf(status, sizeof status, "bounce: T%u too late (join before the bar)", k + 1);
            break;
        }
        if (bnc.st == BN_REC && !bnc.stop) {
            if (a->k >= NTRACKS || bnc.src >> k & 1) {
                bnc_ask = -1;
                bounce_stop();
                bounce_say();
            } else if (track_has(k) && bnc_ask != (int)k) {
                bnc_ask = (int)k;
                snprintf(status, sizeof status, "T%u has a sound: replace? OK", k + 1);
            } else {
                bounce_end_on(k);
                bounce_say();
            }
        } else if (bnc.st == BN_REC)
            bounce_say();                   /* (ending already: at the bar) */
        else if (bnc.st == BN_ARMED) {
            bnc.st = BN_IDLE;
            snprintf(status, sizeof status, "bounce: called off");
        } else if (bnc.st == BN_IDLE && bounce_arm(g, 0, bounce_top(g)))
            bounce_say();
        break;
    }
    case UI_KEEP_LAST:                      /* KEEP + REC: what was just played, kept (notes: the */
        if (rec_k((unsigned)(trk - tracks)) == S_ENGINE)    /* capture; audio: the looper's ring) */
            rec_verb((unsigned)(trk - tracks), MOD_REC_KEEP_LAST);
        else if (rec_k((unsigned)(trk - tracks)) == S_MIDI && !slot_is_seq(S_MIDI)) {  /* a module that keeps */
            unsigned t = (unsigned)(trk - tracks);              /* its own (seq2): BACK's copy first */
            char what[20];
            snprintf(what, sizeof what, "T%u's take", t + 1);
            bk_slot(t, S_MIDI, what);
            snprintf(status, sizeof status, rec_verb(t, MOD_REC_KEEP_LAST) & MOD_RS_TAKE
                     ? "T%u: the last bars kept" : "T%u: nothing played to keep", t + 1);
        } else
            capture_now();
        song_edit(), track_changed((unsigned)(trk - tracks));
        break;
    case UI_OK:                             /* yes; else all that waits, now */
        if (bnc_ask >= 0) {                 /* the bounce's end on a track with a sound: yes */
            unsigned t = (unsigned)bnc_ask;
            bnc_ask = -1;
            if (bnc.st == BN_REC && !bnc.stop)
                bounce_end_on(t), bounce_say();
        } else if (chop_st)                        /* the chop: ends, its cuts kept */
            chop_end(1);
        else if (!anything_asked() && src_page())   /* the SOURCE page: its line done */
            src_ok();
        else if (keep_ask >= 0) {           /* the KEEP asked: done */
            struct ui_action y = *a;
            y.type = keep_ask >= 8 ? UI_KEEP_STATE : UI_KEEP_SCENE, y.k = (uint8_t)(keep_ask & 7);
            keep_go = 1, keep_ask = -1;
            act(&y);
            keep_go = 0;
        } else if (over_ask) {                     /* over the budget: the pick done */
            if (over_pick < 2) {
                int mono = slots[S_ENGINE].mem && slots[S_ENGINE].desc->flags & MOD_F_MONO;
                int engine = stage_slot(ui.focus) == S_ENGINE;
                over_ask = 0, over_go = 1;
                if (over_pick == 0)
                    mix[X_VOICES] = (float)over_room;
                commit_pending();
                if (over_pick == 0 && mono && !engine)
                    reload_all();           /* a mono engine's voices are instances */
                if (over_pick == 0)
                    snprintf(status, sizeof status, "loaded, %u voices", over_room), bk_note();
            } else {
                over_ask = 0, pending = -2;
                snprintf(status, sizeof status, "not loaded");
            }
        } else if (recover_asked) {
            recover_asked = 0;
            recover_go = 1;                 /* (shuttle_block: faded, then loaded) */
        } else if (empty_asked >= 0 && song_dirty && !new_sure) {   /* unsaved changes: asked once more */
            new_sure = 1;
            snprintf(status, sizeof status, "%s unsaved: OK new, NO keep", song_short(patch));
        } else if (empty_asked >= 0 && ui.running && launch_grid && !song_due
                   && deck_build_blank((unsigned)empty_asked)) {
            /* playing: a cut on the grid to it, built behind, the tails ringing on (the review B11) */
            empty_asked = -1, new_sure = 0;
            deck_cue_cut();
        } else if (empty_asked >= 0) {      /* from nothing: every track empty, the clock runs on */
            float bpm = mix[X_TEMPO];       /* at its tempo: the next piece of a set (a MIDI module's
                                             * load set the default's 120 once, mid-set: 2026-11-05) */
            bk_song_now();                  /* the song left: BACK's copy */
            for (t = 0; t < NTRACKS; t++)
                tracks[t].muted = 0, tracks[t].mute_due = 0, tracks[t].live_mute = tracks[t].scene_mute = 0,
                tracks[t].gated = 0, tracks[t].gain = 1;
            solo_t = -1;
            focus_track = 0, key_group = 0;
            recover_write();
            song_dirty = recover_kept = 0;
            cfg_load(0);
            set_tempo(bpm);
            key_land();
            for (t = 0; t < NTRACKS; t++)   /* a set from nothing: a send is asked for */
                tracks[t].send = 0;
            /* ... and the sends are there, ready: a reverb on A, a delay on B, returns full, so
             * a track's send knob is all it takes (the review, 2026-11-11: found and ready) */
            {
                static const char *const send_mod[2] = { "reverb", "delay" };
                for (t = 0; t < 2; t++) {
                    struct slot *sl = &tracks[t].slots_[S_FX2];
                    sl->file = find_file(send_mod[t], MOD_EFFECT);
                    sl->nvalues = 0, sl->missing[0] = 0;
                }
            }
            patch = patch_shown = (unsigned)empty_asked, empty_asked = -1, new_sure = 0, load_gen++;
            list_land(patch, 1);            /* (a list running: a new song is a detour from it) */
            back_due = 0;
            reload_all();
            set_leave();                    /* the panel on T1's VOICE, to choose a sound (the owner,
                                             * 2026-12-01: as a new song playing does) */
            track_use(0), ui.focus = ST_VOICE, ui.face = UI_SOUND_FACE;
            snprintf(status, sizeof status, "a new song: T1 VOICE");
            bk_note();
        } else if (tempo_asked) {
            tempo_unlock();
        } else if (save_asked) {            /* the loops a save won't hold: saved without them */
            save_now();                     /* (asked: it doesn't ask again, and clears it) */
        } else if (trash_del) {             /* one song gone for good, asked */
            trash_gone();
        } else if (trash_asked) {           /* the trash emptied: gone for good, the files at the stop */
            unsigned k, c = 0;
            for (k = 1; k < SONG_MAX; k++)
                if (song_in(k, 1))
                    song_gone[k] = 1, c++;
            songs_moving = 1, trash_at = -1, trash_asked = 0;
            if (bk.kind == BK_TRASH && song_gone[bk.k])
                bk_drop();
            snprintf(status, sizeof status, "%u songs gone for good", c);
        } else if (trash_at == 0) {
            if (trash_count())
                trash_asked = 1, snprintf(status, sizeof status, "empty %u songs? OK", trash_count());
            else
                trash_at = -1, snprintf(status, sizeof status, "the trash is empty");
        } else if (trash_at > 0) {          /* restored: back in the list, the file at the stop */
            unsigned k = (unsigned)trash_at;
            song_tr[k] = 0, song_on[k] = 1, songs_moving = 1, trash_at = -1;
            if (bk.kind == BK_TRASH && bk.k == k)
                bk_drop();
            patch_shown = k;                /* the list on it: OK again loads it */
            snprintf(status, sizeof status, "%s restored: OK loads", song_short(k));
        } else if (patch_shown != patch) {
            ok_song(patch_shown);
        } else if (pending > -2) {
            commit_pending();
        } else if (hand_set >= 0) {         /* a hand morph: its scene taken */
            hand_commit();
            launch_pos = clk.pos, launch();
        } else if (anything_due()) {
            if (deck_cut_due())             /* a cut cued, built or not: now (a double tap; A7's "again") */
                song_go = 1, song_at = clk.pos;
            launch_pos = clk.pos, launch();
        } else if (list_next_song && list_next_song != patch && patch_exists(list_next_song)) {
            ok_song(list_next_song);        /* nothing else: the running list's next (the review, A3) */
        } else if (set_focus && set_stage == 0 && ui.running && patch)
            snprintf(status, sizeof status, "%s is playing", song_short(patch));
        break;
    case UI_DECK_VIEW:                      /* TRACKS held + PLAY: the background song's view, or back */
        if (!view_bg && !deck_bg_song()) {
            snprintf(status, sizeof status, "no song behind: OK on one cues it");
            break;
        }
        view_bg ^= 1;
        if (view_bg)
            ui.face = UI_SET_FACE;          /* (shown on the SET face) */
        snprintf(status, sizeof status, view_bg ? "%.7s behind  TRACKS+PLAY: out" : "%s",
                 song_short(view_bg ? deck_bg_song() : patch));
        break;
    case UI_SET:                            /* TRACKS held + OK: the set, in (SONG page 1) or out (B1) */
        if (set_focus)
            set_leave();
        else
            set_enter();
        break;
    case UI_KEYS_OK:                        /* note keys held + OK, nothing asked: free (the latch
                                             * it was is the hold module now, 2026-12-03) */
        break;
    case UI_BYPASS: {                       /* SOUND: a stage held + OK */
        int sl = stage_slot(a->stage), midi = sl >= 0 && slot_kind[sl] == MOD_MIDI;
        if (hold_pick >= 0) {               /* held for SELECT: OK loads the one chosen now, the list
                                             * stays (turn on, let go); nothing to bypass (D34) */
            if (pending > -2)
                commit_pending();
            break;
        }
        if (set_focus) {                    /* the set: the master (INSERT) and the sends have one */
            if (a->stage == 3) {
                master_byp ^= 1;
                snprintf(status, sizeof status, master_byp ? "master bypassed  again: on" : "master on");
            } else if (a->stage == 1 || a->stage == 2) {    /* a send: its slot's (T1's or T2's FX B), */
                unsigned t = a->stage - 1u, on;            /* as that track's FX B held + OK would */
                track_use(t), ui.bypass ^= 1u << S_FX2, on = !(ui.bypass & 1u << S_FX2), track_use(focus_track);
                snprintf(status, sizeof status, on ? "SEND %c on" : "SEND %c bypassed  again: on", 'A' + t);
            } else
                snprintf(status, sizeof status, "set: SONG and MIX have no bypass");
            break;
        }
        if (midi)                           /* before: a module going out hears its keys leave */
            panic();
        ui.bypass ^= stage_bypass_bit(a->stage);
        track_changed(focus_track);
        if (midi)                           /* after: its gates stop with it, so ended here */
            panic();
        break;
    }
    case UI_SOLO: {                         /* SET: a track held + OK: it alone, at once (a check, not a
                                             * change for the grid); again, or any mute, ends it */
        unsigned i;
        solo_t = solo_t == (int)a->stage ? -1 : (int)a->stage;
        for (i = 0; i < NTRACKS; i++)
            mute_apply(i), tracks[i].mute_due = 0;
        if (solo_t >= 0)
            snprintf(status, sizeof status, "T%u solo  again: off", solo_t + 1);
        else
            snprintf(status, sizeof status, "solo off");
        break;
    }
    case UI_PANIC: {                        /* NO + OK: all notes off, and every change waiting dropped */
        unsigned drones = 0;
        /* every track's notes a pass each, this one's first, none in this pass: with the drones
         * and the waits below, its 128 offs here made a late block now and then (the unit suite,
         * 2026-11-17: lab_tracks' panic step) */
        panic_rest = (1u << NTRACKS) - 1, panic_first = focus_track + 1u, panic_skip = 1;
        for (t = 0; t < NTRACKS; t++) {     /* every track's notes; a drone, which sounds
                                             * with no notes, muted (the review 2.5, 2026-11-11) */
            track_use(t);
            if (slots[S_ENGINE].mem && (slots[S_ENGINE].desc->flags & MOD_F_DRONE) && !tracks[t].muted) {
                tracks[t].live_mute = 1, drones++;
                mute_apply(t);
            }
        }
        track_use(focus_track);
        for (t = 0; t < NTRACKS; t++) {
            tracks[t].mute_due = 0, tracks[t].state_due = -1, tracks[t].relaunch_due = 0;
            if (rec_state(t) == MOD_RS_ARMED)
                rec_verb(t, MOD_REC_END);
            tracks[t].rec_due = 0;
        }
        set_due = -1;
        if (song_due)
            song_due = back_due = 0, patch_shown = patch;
        if (drones)
            snprintf(status, sizeof status, "notes off, %u drone%s muted", drones, drones > 1 ? "s" : "");
        else                                /* (said, so no word of a change waiting stays) */
            snprintf(status, sizeof status, "notes off, nothing waits");
        break;
    }
    case UI_NO: {                           /* NO tapped: call off all that waits or is asked; a */
        int wiped = rec_wiping != 0;        /* wipe its press began: what it wiped comes back (D22) */
        if (hold_no) {                      /* its press called off a held stage's choice: said */
            hold_no = 0;
            break;
        }
        if (chop_no())                      /* the chop, or a source playing to tap its tempo */
            break;
        if (!wiped && moves_no())           /* the lanes line: the lane picked goes (BACK has it) */
            break;
        if (rec_wiping && (unsigned)rec_verb(rec_wiping - 1u, MOD_REC_STATE) & MOD_RS_WIPED) {
            /* held, not tapped: the wipe passed a step after its press's own (the module says),
             * so it stays, as a hold let go after use (it came back every time: the user, 2026-11-19) */
            rec_verb(rec_wiping - 1u, MOD_REC_WIPE_END);
            snprintf(status, sizeof status, "T%u wiped", rec_wiping);
            rec_wiping = 0;
            song_edit();
            break;
        }
        if (rec_wiping)
            rec_verb(rec_wiping - 1u, MOD_REC_RESTORE), rec_wiping = 0;
        if (!call_off() && !wiped)          /* (a wipe ended: the take's own word stays) */
            snprintf(status, sizeof status, "nothing to call off");
        break;
    }
    case UI_WIPE:                           /* NO down while recording (or armed): what passes is wiped, till let go */
        if (a->delta > 0 && hold_pick >= 0) {   /* NO while a stage is held for SELECT: nothing chosen,
                                             * letting go loads nothing; no wipe (D34) */
            hold_pick = -1, pending = -2, hold_no = 1;
            snprintf(status, sizeof status, "not loaded");
            break;
        }
        if (a->delta <= 0 && hold_no) {     /* NO let go after it called off a hold's choice */
            hold_no = 0;
            break;
        }
        if (a->delta > 0) {
            if (track_records(focus_track)) {
                rec_verb(focus_track, MOD_REC_WIPE);
                rec_wiping = focus_track + 1;
                snprintf(status, sizeof status, "T%u wipe: what passes", focus_track + 1);
            } else if (rec_state(focus_track) == MOD_RS_ARMED)
                snprintf(status, sizeof status, "T%u wipe: holds into REC", focus_track + 1);
        } else if (rec_wiping) {            /* let go after use: kept; TRACKS joined (BACK, unqueue): */
            rec_verb(rec_wiping - 1u, a->delta < 0 ? MOD_REC_RESTORE : MOD_REC_WIPE_END);   /* back */
            track_changed(rec_wiping - 1u);
            rec_wiping = 0;
            song_edit();
        }
        break;
    case UI_UNQUEUE:                        /* NO + a waiting target: that one off */
        if (a->stage == 0 && a->k < NTRACKS) {
            tracks[a->k].mute_due = 0;
            snprintf(status, sizeof status, "T%u: mute called off", a->k + 1);
        } else if (a->stage == 1) {
            if (trk->state_due == (int)a->k)
                trk->state_due = -1;
            snprintf(status, sizeof status, "T%u state %u: called off", focus_track + 1, a->k + 1);
        } else if (a->stage == 2) {
            if (set_due == (int)a->k)
                set_due = -1;
            snprintf(status, sizeof status, "scene %u: called off", a->k + 1);
        }
        break;
    case UI_NOTE_OUT:                       /* NO + a key while recording: that note out of the take */
        if (rec_wiping == focus_track + 1) {    /* (the recorder, wiping, takes a key as its note) */
            midi_input(0x90, a->k, 100);
            snprintf(status, sizeof status, "note %u out", a->k);
        }
        break;
    case UI_BACK:
        back();
        break;
    case UI_REC:                            /* REC: record on the focused track, or the one held */
        t = a->aim ? a->aim - 1u : focus_track;
        track_use(t);
        rec_here();
        track_use(focus_track);
        break;
    case UI_REC_MODE: {                     /* NO + REC: replace or dub, every take's, at once too */
        unsigned t;
        if (rec_wiping) {                   /* NO's wipe since it went down: given back */
            rec_verb(rec_wiping - 1u, MOD_REC_RESTORE);
            rec_wiping = 0;
        }
        rec_replace = !rec_replace;
        for (t = 0; t < NTRACKS; t++)
            if (rec_state(t) == MOD_RS_DUBBING)
                seq_rmode(t, (int)rec_replace);
        snprintf(status, sizeof status, rec_replace ? "REC: replace (what passes goes)" : "REC: dub (adds)");
        break;
    }
    case UI_PLAY:                           /* play / stop (stop: back to bar 1) */
        if (clk.source == CLK_INT) {
            if (preroll_left)               /* again in the count-in: not after all */
                preroll_left = 0, snprintf(status, sizeof status, "count-in dropped");
            else if (clk.running) {
                clock_reset();
                if (deck_cut_due()) {       /* a cut cued: made now, not lost (on purpose: the next
                                             * song loaded for PLAY; the user, 2026-11-27) */
                    deck_cut_now();
                    snprintf(status, sizeof status, "stopped: %s loaded", song_short(patch));
                }
            }
            else if (click_recording() >= 0 && mix[X_CLICK] > 0.5f)
                preroll_start();
            else {                          /* the clock from the press, the first step now (D24) */
                clock_play();
                clock_behind(ui.now - a->at);
            }
        } else if (clk.lost)
            clock_midi(0xFC);               /* no leader to stop it: the panel does */
        else
            snprintf(status, sizeof status, "transport: from %s", clock_name[clk.source]);
        ui.running = clk.running;
        break;
    case UI_RELAUNCH:                       /* SET: a track held + PLAY: its sequencers from step 1 */
        if (!launch_grid || !ui.running)
            relaunch(a->stage, clk.pos);
        else
            tracks[a->stage].relaunch_due = 1;  /* (again, slowly: still waits, D8) */
        if (tracks[a->stage].relaunch_due || ui.running)
            snprintf(status, sizeof status, "T%u relaunch%s", a->stage + 1,
                     tracks[a->stage].relaunch_due ? " at the grid  NO: off" : "");
        break;
    case UI_SAVE:                           /* KEEP held 0.4 s: the song saved, at once */
        if (empty_asked >= 0 && set_focus && set_stage == 0)
            song_copy();                    /* on SONG's "a new song": saved as a new one */
        else
            save_now();
        break;
    case UI_SAVE_HINT:                      /* KEEP tapped: a save is a hold (the owner, 2026-12-01) */
        snprintf(status, sizeof status, "hold KEEP to save");
        break;
    case UI_LIST_ADD:                       /* the song list: KEEP + white key k, into list k */
        list_key_add(a->k);
        break;
    case UI_LIST_DROP:                      /* NO + white key k: out of list k */
        list_key_drop(a->k);
        break;
    case UI_LIST_SHOW:                      /* TRACKS + white key k: only list k (again: all) */
        list_show(a->k);
        break;
    case UI_LIST_MOVE:                      /* KEEP + TYPE: the song moved in the list shown */
        list_key_move(a->delta);
        break;
    case UI_UNKEEP:                         /* NO held + KEEP: the song the list shows thrown away */
        song_unkeep();
        break;
    case UI_OCTAVE:
        snprintf(status, sizeof status, "octave %+d", ui.octave);
        break;
    case UI_TRANSPOSE:
        snprintf(status, sizeof status, "transpose %+d", ui.transpose);
        break;
    case UI_FACE_HINT:
        if (set_focus) {                    /* in the set, TRACKS alone leaves it (the owner, 2026-12-01: */
            set_leave();                    /* only TRACKS + OK did); twice quickly, the SET face after */
            snprintf(status, sizeof status, "out of the set");
        } else if (pending == -2)           /* (choosing: its own line stays) */
            snprintf(status, sizeof status, "TRACKS twice: SET face");
        break;
    case UI_HALF:                           /* (its first tap focused the track) */
        ui.half = !ui.half;
        if (ui.half && key_root_of(mix[X_KEY]) < 0) {   /* the scale needs a key: C major, said */
            mix[X_KEY] = 0, mix[X_MODE] = 1, key_land(), song_edit();
            snprintf(status, sizeof status, "half: key set to C major");
        } else if (ui.half)
            snprintf(status, sizeof status, "half: white keys in %s %s", key_names[host_time.key_root],
                     mode_names[host_time.key_mode + 1]);
        else
            snprintf(status, sizeof status, "full: every key a note");
        break;
    case UI_FACE:
        if (ui.face == UI_SET_FACE)         /* the set and the SET face: one at a time (set_enter) */
            set_leave();
        else                                /* SOUND: the background view goes, so TRACKS + black is */
            view_bg = 0;                    /* the song heard's again (the review 2026-11-27, A2) */
        snprintf(status, sizeof status, "%s", ui.face == UI_SET_FACE ? "SET: the tracks" : "SOUND");
        break;
    case UI_NOTE_ON: case UI_NOTE_OFF:      /* the keys: every track of the key group */
        if (chop_st) {                      /* a chop armed or cutting: the keys cut */
            chop_key(a);
            break;
        }
        rec_key(a);
        if (key_group) {
            for (t = 0; t < NTRACKS; t++)
                if (key_group >> t & 1) {
                    track_use(t);
                    key_note(a);
                }
            track_use(focus_track);
        } else
            key_note(a);
        step_key(a);                        /* seq's step page: step entry */
        break;
    }
    if (aimed)
        track_use(focus_track);
}

/* KEEP: saved with its audio on the USB stick (loopdisk.h), no question but when there is no
 * stick or no room on it for the takes (OK saves without them, NO not). A song with no name is given two words, said on the
 * status line (the user, 2026-11-16: "a name assigned ... just save, the name flashed"); SONG
 * renames it (phase 5). */
static void save_now(void)
{
    unsigned m = save_asked ? 0 : loops_unsaved(), n = 0, t;
    int k = 0;
    if (m && !msc.mounted && (k = ui.running ? loops_save_to(0) : loops_save()) >= 0) {
        m = 0;
        if (ui.running && k > 0)
            loops_wait = 1, k = -3;         /* (the file, and its takes, at the stop) */
    }
    if (m && !save_asked && !msc.mounted) { /* (mounted: cfg_save says eject it first) */
        save_asked = 2;
        n = (unsigned)snprintf(status, sizeof status, "%s: skip loop%s", k == -1 ? "no stick" : "no room",
                               m & (m - 1) ? "s" : "");
        for (t = 0; t < NTRACKS; t++)
            if (m >> t & 1)
                n += (unsigned)snprintf(status + n, sizeof status - n, " T%u", t + 1);
        snprintf(status + n, sizeof status - n, "? OK / NO");
        return;
    }
    save_asked = 0;
    if (!song_name[0])
        name_pick(song_name, sizeof song_name);
    cfg_save(patch);
    if (k > 0 && !strncmp(status, "saved", 5))
        snprintf(status + strlen(status), sizeof status - strlen(status), " + %d loop%s", k, k > 1 ? "s" : "");
    else if (k == -3 && !strncmp(status, "saved", 5))
        snprintf(status, sizeof status, "saved %s, loops at the stop", song_short(patch));
}

/* KEEP on SONG's "a new song" (the user, 2026-11-27): the song as heard saved as a new one, a name and
 * an id of its own, and the copy goes on playing; the song it came from keeps its file as saved. */
static void song_copy(void)
{
    unsigned k = (unsigned)empty_asked, was = patch;
    char from[8];
    if (patch_exists(k))
        return;
    snprintf(from, sizeof from, "%s", song_short(was));
    empty_asked = -1, new_sure = 0;
    song_id[k] = 0;                         /* (a new id at its first save) */
    patch = patch_shown = k, load_gen++;
    name_pick(song_name, sizeof song_name); /* (after: a name taken is another song's, the first's too) */
    list_land(patch, 1);                    /* (a list running: the copy is a detour from it) */
    save_now();
    if (patch_exists(k) || ui.running)
        snprintf(status, sizeof status, "copy of %s: %s", from, song_called(k));
}

/* A key on the keyboard into the track in trk. */
static void key_note(const struct ui_action *a)
{
    switch (a->type) {
    case UI_NOTE_ON:
        trk->key_on_[a->k] = 1;
        src_key(a->k);                      /* a sample module: this key's slice on the knobs */
        if (!local_remote()) {              /* (at the set's key vel: the keys sense none) */
            live_key_in = 1;
            midi_input(0x90, a->k, (uint8_t)(mix[X_KEYVEL] + 0.5f));
            live_key_in = 0;
        }
        if (mout() == MOUT_KEYS && !trk->muted)
            out_send(0x90, a->k, (uint8_t)(mix[X_KEYVEL] + 0.5f));
        break;
    case UI_NOTE_OFF:
        if (mout() == MOUT_KEYS)
            out_send(0x80, a->k, 0);
        if (!trk->key_on_[a->k])            /* pressed on another track (the focus moved since), or
                                             * ended here (keys_end, panic): not this track's */
            break;
        trk->key_on_[a->k] = 0;
        if (!local_remote()) {
            live_key_in = 1;
            midi_input(0x80, a->k, 0);
            live_key_in = 0;
        }
        break;
    }
}

#endif
