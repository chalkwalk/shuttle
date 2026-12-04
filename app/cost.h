/* Shuttle (main.c), cost: the measured table, the estimate, the governor. Part of main.c, cut along its seams (the review 4.3,
 * 2026-11-11): included once, where it stood, so it sees main.c's statics and order;
 * not a separate unit. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_COST_H
#define SHUTTLE_COST_H

/* --- cost (docs/PERFORM.md): what the modules take, from tools/bench.py's COSTS.CFG --- */
static const char costs_cfg[] =             /* app/COSTS.CFG (GCC modules with the sched patch, 2026-11-30; tests/host/costs_check.py) */
    "E polysaw 6 25 43 78 155\nE wavetable 6 22 38 68 130\nE fm2 7 41 47 77 105\n"
    "E fm 15 68 92 145 201\nE acid 41 46 46 47 46\nE modal 24 158 161 169 170\n"
    "E drums 4 56 103 139 217\nE macro 2 390 390 391 394\nE gm 7 42 63 93 97\n"
    "E pd 12 65 93 154 156\nE fold 7 52 76 122 125\nE speech 6 55 76 128 128\n"
    "E chiptune 14 50 70 117 117\nE terrain 14 86 126 209 208\nE pluck 7 163 174 182 188\n"
    "E mallet 6 64 111 206 207\nF delay 17\nF reverb 75\nF chorus 60\nF drive 23\nF tape 34\n"
    "F grains 80\nE aux 17 17 17 17 17\nE drone 52 52 53 52 53\nF resonator 49\n"
    "E wind 26 28 39 48 45\nE rain 43 55 64 59 49\nE surf 18 25 25 26 26\nE fire 43 45 43 50 46\n"
    "E organism 36 37 36 36 36\nE weather 183 212 217 217 227\nE wavedrum 13 43 70 98 143\n"
    "F filter 2\nE sampler 5 70 104 136 137\nE blow 6 49 75 134 257\n"
    "M macro 463 322 548 523 525 456 398 224 391 373 440 538 379 352 422 174 474 375 602 582 391 279 253 210\n";
#define COST_UNKNOWN    50                  /* a module not measured: 5 % (tenths) */

/* The table parsed once, at its first use: the governor looked each module up in the text
 * about 25 times (five tracks' engines and effects), 0.21 ms of strtoul right after a late
 * block, which made the next block late too (latelog, 2026-11-12: the late pairs' second). */
#define COST_ROWS       48
#define COST_NAME       12
#define COST_VALS       24
static struct cost_row_t {
    char kind, name[COST_NAME];
    uint8_t n;
    uint16_t v[COST_VALS];
} cost_rows[COST_ROWS];
static unsigned cost_nrows, cost_parsed;

static void cost_parse(void)
{
    const char *p = costs_cfg;
    cost_parsed = 1;
    while (*p && cost_nrows < COST_ROWS) {
        struct cost_row_t *r = &cost_rows[cost_nrows];
        unsigned k = 0;
        char *q;
        r->kind = p[0], p += 2;
        while (*p && *p != ' ' && *p != '\n') {
            if (k < COST_NAME - 1)
                r->name[k++] = *p;
            p++;
        }
        r->name[k] = 0, k = 0;
        while (*p == ' ') {
            unsigned long x = strtoul(p + 1, &q, 10);
            if (k < COST_VALS)
                r->v[k++] = (uint16_t)x;
            p = q;
        }
        r->n = (uint8_t)k, cost_nrows++;
        p = strchr(p, '\n');
        p = p ? p + 1 : "";
    }
}

/* A module's line in the table: its numbers (tenths of a %), how many; 0 if none. */
static unsigned cost_row_n(const char *name, char kind, unsigned *v, unsigned max)
{
    unsigned i, k;
    if (!cost_parsed)
        cost_parse();
    for (i = 0; i < cost_nrows; i++)
        if (cost_rows[i].kind == kind && !strcmp(cost_rows[i].name, name)) {
            for (k = 0; k < cost_rows[i].n && k < max; k++)
                v[k] = cost_rows[i].v[k];
            return k;
        }
    return 0;
}

static unsigned cost_row(const char *name, char kind, unsigned *v) { return cost_row_n(name, kind, v, 5); }

/* a + (b - a) * num / den, never below 0 */
static unsigned cost_lerp(unsigned a, unsigned b, int num, int den)
{
    int c = (int)a + ((int)b - (int)a) * num / den;
    return c > 0 ? (unsigned)c : 0;
}

/* An engine with n notes (or instances), tenths of a %: between the measured 0, 1, 2, 4, 8. */
static unsigned cost_engine(const struct mod_desc *d, unsigned n)
{
    static const unsigned at[5] = { 0, 1, 2, 4, 8 };
    unsigned v[5], k;
    if (cost_row(d->name, 'E', v) < 5) {    /* not in the table: the module's own (abi 16) */
        if (!d->cost_m[4])
            return COST_UNKNOWN * (n ? n : 1);
        for (k = 0; k < 5; k++)
            v[k] = d->cost_m[k];
    }
    /* (signed: a row may dip, drone's 53 at 2 and 52 at 4, and unsigned 52 - 53 at 3 voices
     * wrapped to 2^31: every song with a drone went yellow, 2026-11-30) */
    if (d->flags & MOD_F_MONO)              /* measured as 4 instances: each a quarter */
        return cost_lerp(v[0], v[1], (int)n, 4);
    if (n >= 8)
        return v[4] * n / 8;
    for (k = 1; at[k] < n; k++)
        ;
    return cost_lerp(v[k - 1], v[k], (int)(n - at[k - 1]), (int)(at[k] - at[k - 1]));
}

/* The same for what is in a slot: an M line gives a mono engine's cost by its first parameter,
 * where one figure is wrong: macro's 24 models run from 19 % to 77 % at four voices. */
static unsigned cost_slot_full(const struct slot *s, unsigned n);
static unsigned cost_slot(const struct slot *s, unsigned n)
{                                           /* the share its settings need (fm's operators) */
    unsigned c = cost_slot_full(s, n), k;
    if (s->desc->cost && s->mem && (k = s->desc->cost(s->mem)) > 0 && k < 1000)
        c = (c * k + 999) / 1000;
    return c;
}
static unsigned cost_slot_full(const struct slot *s, unsigned n)
{
    unsigned v[32], k = cost_row_n(s->desc->name, 'M', v, 32), i = (unsigned)(s->value[0] + 0.5f), e[5];
    if (i >= k || cost_row(s->desc->name, 'E', e) < 5)
        return cost_engine(s->desc, n);
    return cost_lerp(e[0], v[i], (int)n, 4);
}

static unsigned cost_fx(const struct mod_desc *d)
{
    unsigned v[5];
    if (cost_row(d->name, 'F', v))
        return v[0];
    return d->cost_m[0] ? d->cost_m[0] : COST_UNKNOWN;     /* the module's own */
}

/* Track t at its voice limit by the table (tenths of a %); its engine left out if !engine. */
static unsigned cost_table(unsigned t, int engine)
{
    const struct slot *sl = tracks[t].slots_;
    unsigned c = 0, lim = track_lim(t), ce = 0, cf = 0, j;
    if (sl[S_ENGINE].mem && engine)
        ce = cost_slot(&sl[S_ENGINE], lim);
    if (sl[S_FX1].mem)
        cf = cost_fx(sl[S_FX1].desc);
    for (j = 0; j < NSCENES; j++) {         /* a state with another VOICE or insert: the dearest */
        const struct scene_set *q = &tracks[t].scenes_[j];
        const struct mod_desc *d;
        const char *err;
        static struct slot tmp;             /* (a slot's size: not on the stack) */
        if (!q->used)
            continue;
        if (engine && (q->has_file >> S_ENGINE & 1) && q->file[S_ENGINE] >= 0 && q->file[S_ENGINE] != sl[S_ENGINE].file
                && (d = file_desc(q->file[S_ENGINE], &err)) != 0) {
            unsigned v;
            tmp.desc = d, tmp.mem = 0;
            tmp.value[0] = q->nv[S_ENGINE] ? q->v[S_ENGINE][0] : d->nparams ? d->params[0].def : 0;
            v = cost_slot(&tmp, lim);
            ce = v > ce ? v : ce;
        }
        if ((q->has_file >> S_FX1 & 1) && q->file[S_FX1] >= 0 && q->file[S_FX1] != sl[S_FX1].file
                && (d = file_desc(q->file[S_FX1], &err)) != 0) {
            unsigned v = cost_fx(d);
            cf = v > cf ? v : cf;
        }
    }
    c = ce + cf;
    if (sl[S_FX2].mem && t < 2)             /* the sends: tracks 1 and 2 hold them */
        c += cost_fx(sl[S_FX2].desc);
    return c;
}

/* The same as played: what the table can't know (an engine's settings) shows
 * once every voice has been in use. More than the table counts at once; less only after
 * a while of it, and with a margin, since a quiet passage is not the peak. */
#define COST_TRUST      3000                /* blocks, 4 s */
#define COST_DECAY      0.99997f            /* a peak halves in about 30 s */
static unsigned cost_track(unsigned t, int engine)
{
    const struct track *q = &tracks[t];
    unsigned c = cost_table(t, engine), v = (unsigned)q->seen;
    const struct slot *sl = q->slots_;
    if (!engine || !sl[S_ENGINE].mem || sl[S_ENGINE].desc != q->seen_d || !q->seen_n
        || q->seen_lim != track_lim(t))
        return c;
    if (t < 2 && sl[S_FX2].mem)             /* a send runs after the tracks, outside what's timed */
        v += cost_fx(sl[S_FX2].desc);
    if (q->seen_n >= COST_TRUST)
        return v * 5 / 4;
    return v > c ? v : c;
}

/* After the block of the track in trk, in tcyc: with every voice in use, what it took. */
static uint32_t tcyc[NTRACKS];

/* The last 8 late blocks (dropouts) and the last 8 voices the governor took, for
 * tools/latelog.py (it finds plog in the build's app.out and reads it with lab.py peek; the
 * user, 2026-11-06). Each: the block it happened at (1.33 ms each, from start-up), the song's
 * tick, and what the late pass took, by part and by track. */
#define PLOG_N          8
#define PLOG_MAGIC      0x474F4C50u         /* "PLOG" */
struct plog_late {
    uint32_t blk, pos, lost;                /* when; where; blocks lost this time */
    uint32_t total, audio, slowest;         /* the late pass: cycles, its audio part's, the slowest
                                             * part's letter (lab row 16) << 24 | its cycles >> 8 */
    uint32_t loading;                       /* busy_void: a module was being made */
    uint32_t trk[NTRACKS];                  /* each track's cycles in that pass */
    uint32_t ph[7], prev[7];                /* (version 2) each part's cycles (PH_*: a g u d s f n),
                                             * that pass's and the one before it, which often
                                             * borrowed the slack (2026-11-08) */
    uint32_t keep, peak;                    /* what the screen last kept for the audio, and the peak in it */
    uint32_t idle[2], start[2], fbud[2];    /* (version 3) this pass's and the one before's: the wait's
                                             * longest idle call, how long after its block's finish the
                                             * pass began, the flush's budget (2026-11-08) */
    uint32_t shw[2][6];                     /* (version 4) the screen in each: the piece drawn (+1; 0 none),
                                             * its learned cost then, the view's cycles, the drawing's;
                                             * (5) the room at the screen's check, what it kept then */
};
struct plog_gov {
    uint32_t blk, pos, track, note;         /* when, where, whose, which note */
    uint32_t why;                           /* 1 a late block, 2 no block waited for, 3 the panel starved, 4 a control unseen */
    uint32_t trk;                           /* that track's cycles in the block */
};
static struct {
    uint32_t magic, version, nlate, ngov;   /* counts ever; the newest at (n - 1) % PLOG_N */
    struct plog_late late[PLOG_N];
    struct plog_gov gov[PLOG_N];
} plog = { PLOG_MAGIC, 5, 0, 0 };
static unsigned gov_why;
static void cost_learn(unsigned t)
{
    unsigned lim = track_lim(t), n = poly_n, i;
    float v;
    if (!slots[S_ENGINE].mem)
        return;
    if (slots[S_ENGINE].desc->flags & MOD_F_DRONE) {   /* it sounds whole with no notes: learned */
        if (trk->muted)                     /* whenever it's heard (five drones were 88 % on the */
            return;                         /* table's 26 %: notes never came, 2026-11-30) */
        n = lim;
    }
    if (trk->seen_d != slots[S_ENGINE].desc || trk->seen_lim != lim)
        trk->seen_d = slots[S_ENGINE].desc, trk->seen_lim = lim, trk->seen = 0, trk->seen_n = 0;
    if (!poly_n)
        for (i = 0; i < 128; i++)           /* instances: a note each */
            n += sounding[i] != 0;
    if (n < lim || !lim)
        return;
    v = (float)tcyc[t] * 1000.0f / (float)BLOCK_CYCLES;
    trk->seen = v > trk->seen ? v : trk->seen * COST_DECAY;
    if (trk->seen_n < COST_TRUST)
        trk->seen_n++;
}

/* Every track at its voice limit (tenths of a %); without track `skip`'s engine if < NTRACKS. */
static unsigned cost_estimate(unsigned skip)
{
    unsigned t, c = 0;
    for (t = 0; t < NTRACKS; t++)
        c += cost_track(t, t != skip);
    return c;
}

/* The governor (docs/PERFORM.md): the loop has no room (a late block, the panel starved, a
 * control unseen), so a note ends where it frees the most and is missed the least (rewritten
 * 2026-11-23: it went by track number, the focused one last, and took drum hits that freed
 * nothing, while a piano rang on; the user: "it assumes people work a certain way").
 * - What a note frees: its track's engine time this block (ecyc) over the notes it holds. Not
 *   worth a cut under GOV_FLOOR; an engine whose note-off ends nothing (MOD_F_ONESHOT) is never
 *   asked. None worth it: the dearest engine anyway.
 * - How much it is missed: more on a louder track, four times more under the player's fingers
 *   (a key held on the panel), on any track, whatever its number.
 * - Which note: the oldest not under the fingers, else the oldest (an instance engine's took
 *   the lowest note, the first of sounding[]).
 * - Then that track's voice limit is one under what it held, so the next note takes the oldest's
 *   place instead of piling up again (a cut alone came back at once: 133 in one song); a voice
 *   back every GOV_BACK without a cut. Not on the focused track: what is played stays whole. */
#define GOV_FLOOR       (BLOCK_CYCLES / 100)   /* 1 % of a block */
#define GOV_BACK        (3u * 750u)            /* blocks, 3 s */
static int track_sounds(void)               /* the track in trk plays a note */
{
    unsigned n;
    if (poly_n)
        return 1;
    for (n = 0; n < 128 && !sounding[n]; n++)
        ;
    return n < 128;
}
static unsigned track_held(void)            /* the notes the track in trk holds */
{
    unsigned n, k = poly_n;
    for (n = 0; !k && n < 128; n++)
        k += sounding[n] != 0;
    return k;
}
static int gov_note(void)                   /* the note the track in trk would give, or -1 */
{
    unsigned k;
    int pick = -1;
    if (poly_n) {
        for (k = 0; k < poly_n; k++)
            if (!trk->key_on_[poly_order[k]])
                return poly_order[k];
        return poly_order[0];
    }
    for (k = 0; k < vs.n; k++) {            /* instances: the oldest, not under the fingers first */
        int lk, lp;
        if (!vs.gate[k] || !sounding[vs.note[k]])
            continue;
        if (pick < 0) {
            pick = (int)k;
            continue;
        }
        lk = trk->key_on_[vs.note[k]] != 0, lp = trk->key_on_[vs.note[pick]] != 0;
        if (lk != lp ? !lk : vs.age[k] < vs.age[pick])
            pick = (int)k;
    }
    if (pick >= 0)
        return vs.note[pick];
    for (k = 0; k < 128; k++)               /* (a note with no voice) */
        if (sounding[k])
            return (int)k;
    return -1;
}
static void governor(void)
{
    unsigned t, best = NTRACKS, fall = NTRACKS, fall_c = 0, held = 0;
    float best_s = 0;
    int note;
    for (t = 0; t < NTRACKS; t++) {
        const struct mod_desc *d;
        unsigned h;
        float freed, missed;
        track_use(t);
        d = slots[S_ENGINE].mem ? slots[S_ENGINE].desc : 0;
        if (!d || (d->flags & MOD_F_ONESHOT) || !track_sounds() || (trk->muted && !trk->live_open))
            continue;
        h = track_held();
        if (ecyc[t] > fall_c)
            fall_c = ecyc[t], fall = t;
        freed = (float)ecyc[t] / (float)(h ? h : 1);
        if (freed < (float)GOV_FLOOR)
            continue;
        note = gov_note();
        missed = 0.25f + trk->level / 100.0f;
        if (note >= 0 && trk->key_on_[note])
            missed *= 4.0f;
        if (freed / missed > best_s)
            best_s = freed / missed, best = t;
    }
    if (best == NTRACKS)
        best = fall;
    if (best == NTRACKS || (track_use(best), held = track_held(), note = gov_note()) < 0) {
        /* Nothing to give (a late block at boot; or every sound with no note to end: five drones
         * and their inserts at 88 % left the panel 10.8 s behind and the governor silent,
         * 2026-11-30). A slow panel says so: the cost is in what plays on, not in voices. */
        if (gov_why >= 3)
            snprintf(status, sizeof status, "slow panel: no voice to cut"), gov_flash = ui.now + UI_RATE;
        track_use(focus_track);
        return;
    }
    {
        struct slot *e = &slots[S_ENGINE];
        struct plog_gov *g = &plog.gov[plog.ngov++ % PLOG_N];
        unsigned k;
        g->blk = blk_n, g->pos = host_time.pos, g->track = best, g->why = gov_why, g->trk = tcyc[best];
        g->note = (uint8_t)note;
        if (poly_n) {                       /* a polyphonic engine */
            IN_SLOT(S_ENGINE, e->desc->note_off(e->mem, (unsigned)note));
            sounding[note] = 0;
            for (k = 0; k < poly_n && poly_order[k] != note; k++)
                ;
            if (k < poly_n)
                memmove(poly_order + k, poly_order + k + 1, poly_n - k - 1), poly_n--;
        } else {                            /* instances: that note's */
            int v = voices_off(&vs, (unsigned)note);
            sounding[note] = 0;
            if (v >= 0)
                IN_SLOT(S_ENGINE, e->desc->note_off(vmem[v], (unsigned)note));
        }
    }
    trk->gov_park_[note >> 3] |= (uint8_t)(1u << (note & 7));
    trk->gov_at = blk_n;
    if (best != focus_track && held > 1 && !(slots[S_ENGINE].desc->flags & MOD_F_MONO)) {
        trk->gov_cap = (uint8_t)(held - 1 < voice_lim() ? held - 1 : voice_lim());
        trk->gov_at = blk_n;
        snprintf(status, sizeof status, gov_why == 1 ? "late: T%u to %u voice%s" : "slow panel: T%u to %u voice%s",
                 best + 1, trk->gov_cap, trk->gov_cap > 1 ? "s" : "");
    } else
        snprintf(status, sizeof status, gov_why == 1 ? "late: T%u lost a voice" : "slow panel: T%u lost a voice", best + 1);
    gov_flash = ui.now + UI_RATE;
    track_use(focus_track);
}

/* Each block: a voice limit the governor lowered comes back one voice every GOV_BACK without
 * another cut on that track, and with it one note it ended that is still held: a held drone
 * has no next note to take its place, so it went silent for good (the user, 2026-11-30). */
static void gov_back(void)
{
    unsigned t, n;
    for (t = 0; t < NTRACKS; t++) {
        struct track *q = &tracks[t];
        if (blk_n - q->gov_at <= GOV_BACK)
            continue;
        for (n = 0; n < 128 && !(q->gov_park_[n >> 3] >> (n & 7) & 1); n++)
            ;
        if (!q->gov_cap && n == 128)
            continue;
        q->gov_at = blk_n;
        if (q->gov_cap && ++q->gov_cap >= VOICES_MAX)
            q->gov_cap = 0;
        if (n < 128) {
            q->gov_park_[n >> 3] &= (uint8_t)~(1u << (n & 7));
            if (q->sound_vel_[n] && !q->sounding_[n]) {
                track_use(t);
                route(0x90, (uint8_t)n, sound_vel[n]);
                track_use(focus_track);
            }
        }
    }
}

/* Choosing a VOICE or its limit: how many notes the budget leaves it ("room for N"). */
static void cost_room(void)
{
    static const struct mod_desc *was;
    static unsigned was_lim, was_track, was_model;
    const struct mod_desc *d = slots[S_ENGINE].mem ? slots[S_ENGINE].desc : 0;
    unsigned lim = (unsigned)(mix[X_VOICES] + 0.5f), others, n;
    unsigned model = d && d->flags & MOD_F_MONO ? (unsigned)(slots[S_ENGINE].value[0] + 0.5f) : 0;
    int show = d && focus_track == was_track;  /* (not a change of track) */
    if (d == was && lim == was_lim && focus_track == was_track && model == was_model)
        return;
    was = d, was_lim = lim, was_track = focus_track, was_model = model;
    if (!show || no_modules)                /* (no modules: the line says how to get them) */
        return;
    others = cost_estimate(focus_track);
    for (n = 0; n < VOICES_MAX && others + cost_slot(&slots[S_ENGINE], n + 1) <= COST_BUDGET; n++)
        ;
    {                                       /* a voice's cost: macro's by the model shown */
        unsigned c0 = cost_slot(&slots[S_ENGINE], 0), c1 = cost_slot(&slots[S_ENGINE], 1);
        unsigned v = c1 > c0 ? c1 - c0 : 0;  /* (a drone's row can measure a note under none: wind's 30 29) */
        if (d->flags & MOD_F_DRONE)         /* it sounds with no notes: what it costs is all of it */
            snprintf(status, sizeof status, "%.9s %u.%u%% with no notes", d->name, c0 / 10, c0 % 10);
        else
            snprintf(status, sizeof status, "%.9s %u.%u%%/voice room %u%s", d->name, v / 10, v % 10, n,
                     n < lim ? " over" : "");
    }
    if (bk.fresh)                           /* a swap just now: BACK has it (the line it replaced said so) */
        bk_note();
}

/* Track t's sequencers from their first step: its timeline counts from pos, and its MIDI
 * modules are told the transport started (the ones on their own clock reset on that). */
static unsigned relaunch_quiet;             /* tracks a song's switch relaunches: nothing said */
static void relaunch(unsigned t, uint32_t pos)
{
    static const unsigned ms[1 + NMFX] = { S_MIDI, S_MFX, S_MFX2, S_MFX3 };
    unsigned j;
    track_use(t);
    trk->pos0 = pos, trk->relaunch_due = 0;
    track_time[t] = host_time, track_time[t].pos = 0, src_sync(t);
    for (j = 0; j < 1 + NMFX; j++)
        if (slots[ms[j]].mem && slots[ms[j]].desc->clock)
            IN_SLOT(ms[j], slots[ms[j]].desc->clock(slots[ms[j]].mem, MOD_CLK_START, (unsigned)(clk.tick_len + 0.5f)));
    track_use(focus_track);
    if (!(relaunch_quiet >> t & 1))
        snprintf(status, sizeof status, "T%u relaunched", t + 1);
    relaunch_quiet &= ~(1u << t);
}

/* An external synth's program: each track's MIX program (a state's, a song's, or turned)
 * goes out as a Program Change on its out ch when it changes, if its midi out is on. */
static void program_out(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++) {
        struct track *k = &tracks[t];
        int me = k == trk, pg = (int)((me ? mix[X_PGM] : k->pgm_) + 0.5f);
        unsigned ch = (unsigned)((me ? mix[X_MOUT_CH] : k->mout_ch_) + 0.5f) - 1;
        int key = pg ? pg | (int)(ch & 15) << 8 : 0;
        if ((int)((me ? mix[X_MOUT] : k->mout_) + 0.5f) == MOUT_OFF)
            k->pgm_sent = 0;                /* turned on again: sent then */
        else if (key != k->pgm_sent) {
            if (pg)
                midi_send(0xC0 | (ch & 15), (uint8_t)(pg - 1), 0);
            k->pgm_sent = key;
        }
    }
}

static void prof_launch(unsigned t, uint32_t c);   /* (prof.h) */
/* What waits for the launch grid, now. */
static void launch(void)
{
    unsigned t;
    /* A KEEP's question is dropped only when what it asked about moves: a song, a scene, a
     * state. Not at every grid line: playing, the answer came after the bar and asked again,
     * and KEEP + OK then kept a scene in a free slot (the user, 2026-11-27). */
    if (song_due || set_due >= 0)
        keep_ask = -1;
    if (song_due && !deck_cut_early()) {    /* (not here, among the modules: shuttle_block's job) */
        song_go = 1, song_at = launch_pos;
        return;
    }
    for (t = 0; t < NTRACKS; t++)           /* something queued fires: TRACKS + OK just after is a late
                                             * "now", not a cut (the user, round 2; not a relaunch:
                                             * every cut queues them) */
        if (tracks[t].mute_due || tracks[t].state_due >= 0 || tracks[t].rec_due || set_due >= 0)
            fired_at = ui.now | 1;
    for (t = 0; t < NTRACKS; t++)
        if (tracks[t].relaunch_due)
            relaunch(t, launch_pos);
    if (set_due >= 0) {                     /* a scene: every track not taken by hand */
        unsigned j = (unsigned)set_due, again = set_due == set_on;
        hand_drop();
        set_due = -1, set_on = (int)j;
        smix_go(j);                         /* its mix, every track's, under a mute too (round 3) */
        for (t = 0; t < NTRACKS; t++) {     /* (the scene playing, again: every track) */
            if (again)
                tracks[t].deviated = 0;
            if (tracks[t].deviated)
                continue;
            tracks[t].state_due = track_empty(t) ? -1 : sets[j].state[t];  /* (nothing on it: no state made, no CC) */
            tracks[t].live_mute = 0;        /* single-layer mutes: the scene's stored mutes win */
            tracks[t].scene_mute = sets[j].mute[t] && !track_empty(t), mute_apply(t);
            tracks[t].mute_due = 0;
        }
    }
    for (t = 0; t < NTRACKS; t++) {
        if (tracks[t].mute_due)
            tracks[t].mute_due = 0, mute_flip(t);
        if (tracks[t].state_due >= 0) {
            keep_ask = -1;
            hand_in &= ~(1u << t);          /* (a hand morph leaves it: scene_go starts from here) */
            uint32_t c0 = TSCL;
            track_use(t);
            scene_go((unsigned)tracks[t].state_due, 0);
            tracks[t].state_due = -1;
            prof_launch(t, TSCL - c0);
        }
    }
    for (t = 0; t < NTRACKS; t++)           /* a take starts or ends (after a state: it takes from */
        if (tracks[t].rec_due)              /* the steps the state brought) */
            rec_go(t, tracks[t].rec_due);
    track_use(focus_track);
    if (bk.kind == BK_DROP && bk.drop_at == ui.now && !bk.fwd && !strstr(status, "BACK"))
        bk_note();                          /* tweaks dropped by a track before the last: still said */
}

/* Is song position pos (ticks) on the launch grid? */
static unsigned beat_ticks(void) { return host_time.unit == 8 ? CLOCK_PPQN / 2 : CLOCK_PPQN; }

static unsigned grid_ticks(void)            /* launch_grid's step, in clock ticks */
{
    unsigned beat = beat_ticks(), meter = host_time.meter ? host_time.meter : 4;
    return launch_grid == 1 ? beat : launch_grid == 2 ? beat * meter : launch_grid == 3 ? 2 * beat * meter
           : 4 * beat * meter;
}

/* A key turned to lands on the launch grid, as a mute does: nothing sounds in the keys
 * the encoder passes through. */
static void key_block(void)
{
    static uint32_t last;
    int root = key_root_of(mix[X_KEY]), mode = (int)(mix[X_MODE] + 0.5f) - 1;
    uint32_t at = last;
    last = host_time.pos;
    if ((root < 0 ? 0 : (root + decks[deck_on].xpose + 12) % 12) == host_time.key_root && mode == host_time.key_mode)
        return;
    if (host_time.running && launch_grid && host_time.pos / grid_ticks() == at / grid_ticks())
        return;
    key_land();
    snprintf(status, sizeof status, "key %s %s", root < 0 ? "none" : key_names[root], mode_names[mode + 1]);
}

static int on_grid(uint32_t pos)
{
    return !launch_grid || pos % grid_ticks() == 0;
}

#endif
