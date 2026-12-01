/* Knob moves recorded (the user, 2026-11-27, third round): on a seq track, a stage knob turned
 * while REC records is kept as a lane, 4 points a step, timed by seq's playhead, and played back
 * interpolated. The lanes live in Shuttle beside the state, not in seq as CC: 1024 points a state
 * in seq's values would have tripled a state and a song.
 *
 * The hand wins: a knob turned holds its lane off until a loop after the last turn, then a short
 * glide takes it back. Dub writes where turned; replace clears a lane as it passes. NO held + a
 * turn clears that knob's lane (BACK brings it back). Not level, pan or sends: those are MIX's. */

#define LANE_BPS        (48000u / BLOCK_FRAMES)     /* blocks a second */
#define LANE_GLIDE      (LANE_BPS / 8)              /* the glide back: 125 ms */

static unsigned lane_steps(const struct track *q)   /* seq's loop in steps */
{
    unsigned n = (unsigned)(q->slots_[S_MIDI].value[SEQ_LEN] + 0.5f);
    return n && n <= SEQ_MAX ? n : SEQ_MAX;
}

static int lane_is_seq(const struct track *q)
{
    const struct slot *sq = &q->slots_[S_MIDI];
    return sq->mem && sq->desc->pos && !strcmp(sq->desc->name, "seq");
}

/* Where track q's seq is, in points (a fraction between), or -1: not playing */
static float lane_x(const struct track *q)
{
    float f;
    if (q->lane_step < 0)
        return -1;
    f = q->lane_len ? (float)(blk_n - q->lane_t0) * 4.0f / (float)q->lane_len : 0;
    return (float)q->lane_step * 4 + (f > 3.99f ? 3.99f : f);
}

/* Track q's loop in blocks (a second if not known yet): how long the hand holds a lane */
static uint32_t lane_loop(const struct track *q)
{
    return q->lane_len ? q->lane_len * lane_steps(q) : LANE_BPS;
}

static float lane_round(const struct mod_param *p, float v)  /* a stepped knob: a whole step */
{
    return p->curve == MOD_INT ? (float)(int)(v + (v < 0 ? -0.5f : 0.5f)) : v;
}
/* A value on knob p as a point, 0-254 as the knob's ring shows it (an exponential knob's by its
 * ratio, so a low cutoff is as fine as a high one), and back: u may fall between two points */
static uint8_t lane_pt(const struct mod_param *p, float v)
{
    return (uint8_t)(sc_norm(p, v) * 254.0f + 0.5f);
}
static float lane_val(const struct mod_param *p, float u)
{
    float f = u / 254.0f, v;
    if (p->curve == MOD_EXP && p->min > 0) {
        float c = time_offset(p);
        v = (p->min + c) * expf(f * logf((p->max + c) / (p->min + c))) - c;
    } else
        v = p->min + (p->max - p->min) * f;
    v = v < p->min ? p->min : v > p->max ? p->max : v;
    return lane_round(p, v);
}

static int lane_recording(unsigned t)       /* seq records on track t */
{
    return lane_is_seq(&tracks[t]) && rec_k(t) == S_MIDI && rec_state(t) >= MOD_RS_RECORDING;
}

/* Each block: seq's step followed on every track; its lanes played */
static void lanes_step(void)
{
    unsigned t, l;
    for (t = 0; t < NTRACKS; t++) {
        struct track *q = &tracks[t];
        const struct slot *sq = &q->slots_[S_MIDI];
        int st = lane_is_seq(q) ? sq->desc->pos(sq->mem, 0) : -1;
        unsigned npts, any = 0, rec = 0, repl = 0;
        float x;
        if (st != q->lane_step) {           /* a new step: how long the last one took */
            if (st >= 0 && q->lane_step >= 0 && (st == q->lane_step + 1 || st == 0) && blk_n - q->lane_t0 < 4 * LANE_BPS)
                q->lane_len = blk_n - q->lane_t0;
            q->lane_step = st, q->lane_t0 = blk_n;
        }
        if (st < 0)
            continue;
        for (l = 0; l < NLANES; l++)
            any |= q->lanes_.tgt[l] != 0;
        if (!any)
            continue;
        rec = lane_recording(t);
        repl = rec && seq_rmode_of(t) == 1;
        x = lane_x(q), npts = 4 * lane_steps(q);
        for (l = 0; l < NLANES; l++) {
            unsigned g = q->lanes_.tgt[l], s, i, p0, p1;
            struct slot *sl;
            const struct mod_param *p;
            float v, fr;
            if (!g)
                continue;
            s = tgt_slot(g), i = tgt_param(g), sl = &q->slots_[s];
            if (!sl->mem || i >= sl->nvalues)
                continue;
            p = &sl->desc->params[i];
            p0 = (unsigned)x, fr = x - (float)p0;
            if (p0 >= npts)
                continue;
            if (repl && blk_n - q->lane_wr_at[l] > q->lane_len / 2 + 2)
                q->lanes_.v[l][p0] = LANE_EMPTY;    /* replace: what passes untouched goes */
            if (q->lane_hand[l]) {          /* the hand's: a loop after its last turn, back */
                if (blk_n - q->lane_hand[l] < lane_loop(q) || (rec && blk_n - q->lane_wr_at[l] < lane_loop(q)))
                    continue;
                q->lane_hand[l] = 0, q->lane_glide[l] = blk_n, q->lane_from[l] = sl->value[i];
            }
            if (q->lanes_.v[l][p0] == LANE_EMPTY)
                continue;                   /* (not written there: the knob as it is) */
            p1 = (p0 + 1) % npts;
            v = (float)q->lanes_.v[l][p0];
            if (q->lanes_.v[l][p1] != LANE_EMPTY)
                v += ((float)q->lanes_.v[l][p1] - v) * fr;
            if (v == q->lane_u[l] && blk_n - q->lane_glide[l] >= LANE_GLIDE)
                continue;                   /* (where it was: no logf, expf, slot_set) */
            q->lane_u[l] = v;
            v = lane_val(p, v);
            if (blk_n - q->lane_glide[l] < LANE_GLIDE)
                v = lane_round(p, q->lane_from[l] + (v - q->lane_from[l]) * (float)(blk_n - q->lane_glide[l]) / (float)LANE_GLIDE);
            if (sl->value[i] == v)
                continue;
            {
                unsigned ch = q->changed;
                track_use(t);
                sl->value[i] = v, slot_set(s, i, v);
                q->changed = ch;            /* (the lane's move is no tweak) */
            }
        }
        track_use(focus_track);
    }
}

/* NO held + a turn of slot s's knob i on the track in hand: its lane cleared (BACK has it).
 * 1: done (the knob is left as it was); 0: no lane there, the turn goes on. */
static unsigned lane_no_g;                  /* the knob NO + a turn cleared: its next detents too */
static int lane_no_turn(unsigned s, unsigned i)
{
    unsigned t = (unsigned)(trk - tracks);
    int l = lane_of(&trk->lanes_, tgt(s, i));
    char what[24];
    if (l < 0)
        return tgt(s, i) == lane_no_g;      /* (a turn is several detents: the rest leave it too) */
    lane_no_g = tgt(s, i);
    if (rec_wiping == t + 1) {              /* the NO was for the lane: what its wipe took comes back */
        rec_verb(t, MOD_REC_RESTORE), rec_wiping = 0;
        ui.no_used = 1;
    }
    snprintf(what, sizeof what, "T%u knob moves", t + 1);
    bk_slot(t, s, what);
    lane_clear(&trk->lanes_, (unsigned)l), lane_rt_clear(trk, (unsigned)l);
    snprintf(status, sizeof status, "T%u %.12s: moves cleared", t + 1, slots[s].desc->params[i].name);
    bk_note();
    song_edit(), track_changed(t);
    return 1;
}

/* Slot s's knob i turned to v on the track in hand: the hand holds its lane; while seq records,
 * the turn is written (from the last point written, so a slow turn leaves no gaps) */
static void lane_turned(unsigned s, unsigned i, float v)
{
    unsigned t = (unsigned)(trk - tracks), g = tgt(s, i), npts, p0, l2;
    int l = lane_of(&trk->lanes_, g), rec;
    const struct mod_param *p = &slots[s].desc->params[i];
    float x;
    lane_no_g = 0;
    if ((s == S_FX2 && t < 2) || (slot_kind[s] == MOD_MIDI && (int)i == slot_tempo(s)) || pflags(slots[s].desc, i) & MOD_P_NO_STATE)
        return;                             /* (a send; the tempo; what no state keeps) */
    rec = rec_k(t) >= 0 && rec_state(t) >= MOD_RS_RECORDING;
    if (rec && !lane_recording(t)) {
        snprintf(status, sizeof status, "knob moves: seq only");
        return;
    }
    if (rec && s == S_MIDI)
        return;                             /* (the recording seq's own knobs) */
    if (l < 0 && rec) {
        for (l2 = 0; l2 < NLANES && trk->lanes_.tgt[l2]; l2++)
            ;
        if (l2 == NLANES) {
            snprintf(status, sizeof status, "T%u lanes full (%u)", t + 1, NLANES);
            return;
        }
        l = (int)l2, lane_clear(&trk->lanes_, l2), lane_rt_clear(trk, l2), trk->lanes_.tgt[l2] = (uint16_t)g;
    }
    if (l < 0)
        return;
    trk->lane_hand[l] = blk_n ? blk_n : 1;
    x = lane_x(trk);
    if (!rec || x < 0)
        return;
    npts = 4 * lane_steps(trk), p0 = (unsigned)x;
    if (p0 >= npts)
        return;
    {
        uint8_t u = lane_pt(p, v);
        int w = trk->lane_wr[l];
        unsigned gap = w >= 0 ? (p0 + npts - (unsigned)w) % npts : 0;
        if (w >= 0 && gap > 1 && gap < npts / 2 && blk_n - trk->lane_wr_at[l] < lane_loop(trk) / 2) {
            unsigned k;                     /* the points between: a line from the last */
            float a = trk->lanes_.v[l][w] == LANE_EMPTY ? u : trk->lanes_.v[l][w];
            for (k = 1; k < gap; k++)
                trk->lanes_.v[l][((unsigned)w + k) % npts] = (uint8_t)(a + ((float)u - a) * (float)k / (float)gap + 0.5f);
        }
        trk->lanes_.v[l][p0] = u;
        trk->lane_wr[l] = (int16_t)p0, trk->lane_wr_at[l] = blk_n;
    }
    song_edit();
}

/* The lanes view (the owner, 2026-11-30: "a way to view the lanes, with a graph of the value and
 * an obvious way to delete it"): MIX's list has a "lanes" line; on it the page shows the track's
 * knob moves, each a curve with seq's playhead; encoder 1 picks one, NO deletes it, BACK brings
 * it back (bk_slot keeps the lanes). */
static unsigned moves_sel;                  /* the lane picked, by its place among those used */
static unsigned moves_used(const struct track *q, uint8_t *rows)
{
    unsigned l, n = 0;
    for (l = 0; l < NLANES; l++)
        if (q->lanes_.tgt[l])
            rows[n++] = (uint8_t)l;
    return n;
}
static int moves_line(void)                 /* the track's MIX list is on the lanes line */
{
    return !set_paged && list_page() && track_list[list_pos[0]] == XM;
}
static const char *moves_name(const struct track *q, unsigned l)
{
    unsigned g = q->lanes_.tgt[l], s = tgt_slot(g), i = tgt_param(g);
    const struct slot *sl = &q->slots_[s];
    return sl->mem && i < sl->desc->nparams ? sl->desc->params[i].name : "?";
}
static void moves_say(unsigned line, unsigned of)
{
    uint8_t rows[NLANES];
    unsigned n = moves_used(trk, rows);
    if (moves_sel >= n)
        moves_sel = n ? n - 1 : 0;
    if (!n)
        snprintf(status, sizeof status, "%u/%u lanes: none", line + 1, of);
    else
        snprintf(status, sizeof status, "%u/%u lanes: %u, %.12s  NO: del", line + 1, of, n, moves_name(trk, rows[moves_sel]));
}
static void moves_turn(int d)
{
    uint8_t rows[NLANES];
    unsigned n = moves_used(trk, rows);
    if (n && d > 0 && moves_sel + 1 < n)
        moves_sel++;
    else if (n && d < 0 && moves_sel > 0)
        moves_sel--;
    moves_say(list_pos[0], sizeof track_list);
}
static int moves_no(void)                   /* NO on the lanes line: the lane picked deleted (1: done) */
{
    uint8_t rows[NLANES];
    unsigned n, t = (unsigned)(trk - tracks), l;
    char what[24];
    if (!moves_line())
        return 0;
    n = moves_used(trk, rows);
    if (!n) {
        snprintf(status, sizeof status, "T%u no lanes to delete", t + 1);
        return 1;
    }
    moves_sel = moves_sel < n ? moves_sel : n - 1, l = rows[moves_sel];
    snprintf(what, sizeof what, "T%u knob moves", t + 1);
    bk_slot(t, tgt_slot(trk->lanes_.tgt[l]), what);
    snprintf(status, sizeof status, "T%u %.12s: lane deleted", t + 1, moves_name(trk, l));
    lane_clear(&trk->lanes_, l), lane_rt_clear(trk, l);
    bk_note();
    song_edit(), track_changed(t);
    return 1;
}
