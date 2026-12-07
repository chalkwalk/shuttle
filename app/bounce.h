/* Bounce and the loop track (docs/BOUNCE.md). Included by main.c before shuttle_block: it uses
 * the tracks, the slots and the clock.
 *
 * A bounce records some tracks (the sources) from a bar on, before punch FX and the master,
 * and at a later bar swaps them for a loop of themselves on one track (the destination):
 * the sources are emptied, the destination becomes `loop`, a built-in engine like aux that
 * plays the pool's stems. Everything here runs in shuttle_block, so the swap is exact to the
 * frame of the bar tick, and the work after it (emptying slots) happens before the next
 * block.
 *
 * The send buses (docs/BOUNCE.md, "baked, fed or none"): a bus that only the sources used
 * is baked into the dry stem (its return), and its effect is started afresh at the swap; a bus
 * also used by others is fed (a stem of what the sources sent, played into the bus), or, when
 * the sources send nothing to it, left at 0 (averaged, of zeros: no stem). bounce_force picks one for the
 * cut-over comparisons (tools/bounce_round). */

#define LOOP_LEAD       256                 /* the splice: 5.3 ms of what came before the take */
#define LOOP_SYNC_TOL   0.02f               /* a loop within 2 % of its bars restarts on them */
#define LOOP_XF         64                  /* a cut (a restart mid-loop) or a gap's edge: 1.3 ms faded */

enum { BT_BAKED, BT_FED, BT_AVG };
enum { BN_IDLE, BN_ARMED, BN_REC, BN_SWAP };    /* SWAP: the block after the bar, the crossfade */

/* --- the loop engine --- */
struct loop_state {
    int id;                                 /* the dry stem (pool index), -1 none */
    uint32_t pos;                           /* the next frame */
    unsigned bar;                           /* bars since it started */
    int restart;                            /* this block: the frame where it starts again, -1 */
    unsigned blk;                           /* this block: frames rendered so far */
    uint8_t fresh;                          /* not started: it starts on the next bar tick, or now */
    uint8_t missing;                        /* named a take the pool doesn't have */
    uint8_t said;                           /* its missing take told on the status line */
    uint8_t hold;                           /* an external clock: no wrap, silent past the end till its bar */
    uint8_t ext_said;                       /* that told on the status line */
    int32_t xf_pos;                         /* a cut's fade: where the old run would have gone on; -1 none */
    unsigned xf_n;                          /* frames of that fade done */
    unsigned phase;                         /* the song's bars (from bar 1) its first frame falls on, mod its bars */
    uint8_t rephase;                        /* the phase turned: placed again on the next bar */
    uint32_t start;                         /* a restart's frame: 0, or mid-loop when placed by its phase */
};
/* The song's bar of this block's bar tick, from 0 at bar 1 (main.c sets it with bar_at) */
static uint32_t bar_no;
static const struct mod_param loop_params[2] = {
    { "take", "", 0, 9999, 0, MOD_INT, 0 }, /* the pool's number of the dry stem + 1 (0: none) */
    /* the bars it is shifted by against the song's: set at the bounce, so it keeps the bars it was
     * recorded on when play starts again at bar 1 (the owner, 2026-12-06); turned, a bar a detent */
    { "phase", "", 0, 63, 0, MOD_INT, 0 },
};
static void loops_fetch(const struct track *q, uint32_t v);    /* (loopdisk.h: a take from the disk) */
static int take_unsaved(int id);
static float loop_feed[NTRACKS][2][2][BLOCK_FRAMES];    /* this block's feed stems, per track, bus, side */
static unsigned loop_feeding[NTRACKS];  /* bit b: track t fed bus b this block */

static int loop_create(void *mem, const struct mod_host *h)
{
    struct loop_state *s = mem;
    (void)h;
    s->id = -1, s->restart = -1, s->fresh = 1, s->xf_pos = -1;
    return 1;
}
static void loop_set(void *mem, unsigned i, float v)
{
    struct loop_state *s = mem;
    unsigned n = (unsigned)(v + 0.5f);
    if (i == 1) {                           /* a turn while playing lands on the next bar */
        if (n != s->phase)
            s->phase = n, s->rephase = 1;
        return;
    }
    if (i)
        return;
    if (n && pool_by_num(n - 1) < 0)        /* not in RAM: from the disk, with its states' takes */
        loops_fetch(trk, n);
    s->id = n ? pool_by_num(n - 1) : -1;
    s->missing = n && s->id < 0;
    s->pos = 0, s->fresh = 1, s->said = 0, s->xf_pos = -1;
}
/* The take's name on the loop's page; "gone" when the pool hasn't it (freed, or a song loaded
 * after power-off: the pool is RAM only). Never a silent loop (docs/BOUNCE.md, "loop missing"). */
static const char *loop_label(unsigned i, float v)
{
    static char buf[POOL_NAME];
    unsigned n = (unsigned)(v + 0.5f);
    int id = n ? pool_by_num(n - 1) : -1;
    if (i == 1) {
        static char ph[8];
        snprintf(ph, sizeof ph, n ? "+%u bar" : "on 1", n);
        return ph;
    }
    if (i)
        return 0;
    if (!n)
        return "none";
    if (id < 0)                             /* (six letters show in the cells) */
        return "gone";
    snprintf(buf, sizeof buf, "%s", pool.s[id].name);
    return buf;
}
/* For the track's box (view.h): "loop?" as for a module the disk hasn't; else "loop RAM" (till a
 * stick keeps loops, every one is RAM only: docs/BOUNCE.md, saving) */
static int loop_missing(const struct slot *sl)
{
    return sl->desc == &loop_desc && sl->mem && ((const struct loop_state *)sl->mem)->missing;
}
static void loop_note(void *mem, unsigned n, unsigned v) { (void)mem, (void)n, (void)v; }
static void loop_note_off(void *mem, unsigned n) { (void)mem, (void)n; }

/* frames n from the loop's place into l, r and its track's feeds. Held (an external clock), it
 * doesn't wrap: its last LOOP_XF frames fade out and it is silent past its end till its bar. */
static void loop_span(struct loop_state *s, float *l, float *r, unsigned n)
{
    const struct pool_sample *d = &pool.s[s->id];
    unsigned t = (unsigned)(trk - tracks), b, i;
    if (s->pos >= d->frames && !s->hold)    /* (held till a moment ago) */
        s->pos = 0;
    while (n) {
        unsigned k = d->frames - s->pos < n ? d->frames - s->pos : n;
        if (s->pos >= d->frames) {          /* (held) past the end */
            memset(l, 0, n * sizeof *l), memset(r, 0, n * sizeof *r);
            for (b = 0; b < 2; b++)
                if (d->link[b] >= 0)
                    memset(loop_feed[t][b][0] + s->blk, 0, n * sizeof(float)),
                    memset(loop_feed[t][b][1] + s->blk, 0, n * sizeof(float));
            s->blk += n;
            return;
        }
        pool_read(s->id, s->pos, k, l, r);
        for (b = 0; b < 2; b++)
            if (d->link[b] >= 0) {
                pool_read(d->link[b], s->pos, k, loop_feed[t][b][0] + s->blk, loop_feed[t][b][1] + s->blk);
                loop_feeding[t] |= 1u << b;
            }
        if (s->hold && s->pos + k + LOOP_XF > d->frames)
            for (i = 0; i < k; i++) {
                uint32_t p = s->pos + i;
                if (p + LOOP_XF >= d->frames) {
                    float g = (float)(d->frames - p) / LOOP_XF;
                    l[i] *= g, r[i] *= g;
                    for (b = 0; b < 2; b++)
                        if (d->link[b] >= 0)
                            loop_feed[t][b][0][s->blk + i] *= g, loop_feed[t][b][1][s->blk + i] *= g;
                }
            }
        s->pos += k, s->blk += k, l += k, r += k, n -= k;
        if (s->pos >= d->frames && !s->hold)
            s->pos = 0;
    }
}
/* What the old run would have played from `at` (wrapping as it would, or silent past the end
 * when held): sample id's frames into l (and r) */
static void loop_old(const struct loop_state *s, int id, uint32_t at, unsigned n, float *l, float *r)
{
    uint32_t len = pool.s[s->id].frames;
    while (n) {
        unsigned k;
        if (at >= len && !s->hold)
            at %= len;
        if (at >= len) {
            memset(l, 0, n * sizeof *l);
            if (r)
                memset(r, 0, n * sizeof *r);
            return;
        }
        k = len - at < n ? len - at : n;
        pool_read(id, at, k, l, r);
        at += k, l += k, n -= k;
        if (r)
            r += k;
    }
}
static void loop_render(void *mem, float *l, float *r, unsigned n)
{
    struct loop_state *s = mem;
    unsigned b0 = s->blk, at = 0;
    if (s->id < 0 || !pool.s[s->id].frames || !clk.running) {
        memset(l, 0, n * sizeof *l), memset(r, 0, n * sizeof *r);
        s->fresh = 1, s->xf_pos = -1;
        return;
    }
    if (s->restart >= (int)s->blk && s->restart < (int)(s->blk + n)) {
        uint32_t len = pool.s[s->id].frames, was;
        at = (unsigned)s->restart - s->blk;
        if (at)
            loop_span(s, l, r, at);
        was = s->pos;                       /* not at its end: a cut, faded from the old run */
        s->xf_pos = was > 2 && was + 2 < len ? (int32_t)was : -1, s->xf_n = 0;
        s->pos = s->start, s->start = 0, s->restart = -1;
        loop_span(s, l + at, r + at, n - at);
    } else
        loop_span(s, l, r, n);
    if (s->xf_pos >= 0) {
        static float ol[BLOCK_FRAMES], orr[BLOCK_FRAMES], ofl[BLOCK_FRAMES], ofr[BLOCK_FRAMES];
        const struct pool_sample *d = &pool.s[s->id];
        unsigned m = LOOP_XF - s->xf_n < n - at ? LOOP_XF - s->xf_n : n - at, i, b, t = (unsigned)(trk - tracks);
        float fi[BLOCK_FRAMES], fo[BLOCK_FRAMES];
        m = m > BLOCK_FRAMES ? BLOCK_FRAMES : m;
        for (i = 0; i < m; i++) {
            float x = ((float)(s->xf_n + i) + 0.5f) / LOOP_XF;
            fi[i] = sinf(x * 1.5707963f), fo[i] = cosf(x * 1.5707963f);
        }
        loop_old(s, s->id, (uint32_t)s->xf_pos, m, ol, orr);
        for (i = 0; i < m; i++)
            l[at + i] = l[at + i] * fi[i] + ol[i] * fo[i], r[at + i] = r[at + i] * fi[i] + orr[i] * fo[i];
        for (b = 0; b < 2; b++)
            if (d->link[b] >= 0) {
                float *fl = loop_feed[t][b][0] + b0 + at, *fr = loop_feed[t][b][1] + b0 + at;
                loop_old(s, d->link[b], (uint32_t)s->xf_pos, m, ofl, ofr);
                for (i = 0; i < m; i++)
                    fl[i] = fl[i] * fi[i] + ofl[i] * fo[i], fr[i] = fr[i] * fi[i] + ofr[i] * fo[i];
            }
        s->xf_pos += (int32_t)m, s->xf_n += m;
        if (s->xf_n >= LOOP_XF)
            s->xf_pos = -1;
    }
}
static const struct mod_desc loop_desc = {
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_ENGINE, .name = "loop", .author = "elz_1",
    .licence = "MIT", .state_size = sizeof(struct loop_state), .nparams = 2, .params = loop_params,
    .create = loop_create, .set_param = loop_set, .note_on = loop_note, .note_off = loop_note_off,
    .render = loop_render, .label = loop_label, .status = 1,
    /* its cost: one stem read a block (and a feed stem a send), whatever the notes. Not measured
     * yet: aux's 1.7 % (COSTS.CFG) and a little for the feeds. Without it the table's unknown 5 % a
     * voice made three loops cost more than the block (the owner, 2026-12-06, at 40 % real) */
    .cost_m = { 25, 25, 25, 25, 25 },
};

static unsigned bar_frames_now(void)
{
    unsigned meter = host_time.meter ? host_time.meter : 4;
    return (unsigned)((float)(beat_ticks() * meter) * clk.tick_len + 0.5f);
}

/* Before track t renders: the loop's bar count, and where in the block it starts again
 * (bar_at: this block's bar tick, -1 none). On its bars while the tempo matches them; free
 * (phasing) when it doesn't (the tempo unlocked). An external clock can't be locked: the loop
 * restarts on its bars whatever its length, a gap (faded) if the clock is slower, a cut (faded)
 * if faster (docs/BOUNCE.md, tempo). */
/* Its bar and frame at this bar tick, by its phase: the song's bar less the phase, mod its bars
 * (a take of no bars known: from its start) */
static void loop_place(struct loop_state *s)
{
    const struct pool_sample *d = &pool.s[s->id];
    unsigned k = d->bars ? (bar_no + d->bars * 64u - s->phase) % d->bars : 0;
    s->bar = k;
    s->start = d->bars ? (uint32_t)((uint64_t)d->frames * k / d->bars) : 0;
}
static void loop_pre(unsigned t, int bar_at)
{
    struct slot *e = &tracks[t].slots_[S_ENGINE];
    struct loop_state *s;
    loop_feeding[t] = 0;
    if (e->desc != &loop_desc || !e->mem)
        return;
    s = e->mem;
    s->blk = 0, s->restart = -1;
    if (s->missing && !s->said) {           /* once each time it is set: the status line says why it is quiet */
        s->said = 1;
        snprintf(status, sizeof status, "T%u: loop missing (audio gone)", t + 1);
    }
    s->hold = clk.source != CLK_INT;
    if (s->hold && !s->ext_said && s->id >= 0) {
        s->ext_said = 1;
        snprintf(status, sizeof status, "T%u loop follows %s clock's bars", t + 1, clock_name[clk.source]);
    } else if (!s->hold)
        s->ext_said = 0;
    if (s->id < 0 || !clk.running)
        return;
    if (s->fresh) {                         /* starts on the bar it came in on, or now: where its */
        s->fresh = 0, s->rephase = 0, s->bar = 0, s->pos = 0, s->start = 0;    /* phase puts it */
        if (bar_at >= 0)
            loop_place(s), s->restart = bar_at;
        return;
    }
    if (bar_at >= 0) {
        const struct pool_sample *d = &pool.s[s->id];
        float want = (float)d->bars * (float)bar_frames_now();
        s->bar++;
        if (s->rephase)                     /* the phase turned: a cut on this bar, faded */
            s->rephase = 0, loop_place(s), s->restart = bar_at;
        else if (d->bars && s->bar % d->bars == 0 && (s->hold || fabsf((float)d->frames / want - 1) < LOOP_SYNC_TOL))
            s->restart = bar_at, s->start = 0;
    }
}

/* --- the tempo lock (docs/BOUNCE.md, tempo): from the first loop, the tempo stays where the
 * loops fit their bars; a change asks first, and OK unlocks it (the loops keep their length and
 * phase against the bars, on purpose). It locks again when every loop fits the tempo again
 * (they restart on their bars then, a cut faded), and with a song loaded. */
static unsigned tempo_free;                 /* load_gen + 1 while unlocked */

static int looper_on_bars(const struct slot *e);  /* (looper.h: its take, if on the bars; else -1) */
/* A track's loop: the take (pool index) its loop plays, or its looper's on the bars; else -1 */
static int loop_take_of(unsigned t)
{
    const struct slot *e = &tracks[t].slots_[S_ENGINE];
    if (e->desc == &loop_desc && e->mem)
        return ((const struct loop_state *)e->mem)->id;
    return e->desc == &looper_desc && e->mem ? looper_on_bars(e) : -1;
}

/* The tracks (bits) playing a loop: a take the pool has (a looper's: on the bars) */
static unsigned loops_on(void)
{
    unsigned t, m = 0;
    for (t = 0; t < NTRACKS; t++) {
        if (loop_take_of(t) >= 0)
            m |= 1u << t;
    }
    return m;
}
/* Every loop fits its bars at the tempo now */
static int loops_fit(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++)
        if (loops_on() >> t & 1) {
            const struct pool_sample *d = &pool.s[loop_take_of(t)];
            float want = (float)d->bars * (float)bar_frames_now();
            if (!d->bars || fabsf((float)d->frames / want - 1) >= LOOP_SYNC_TOL)
                return 0;
        }
    return 1;
}
static int tempo_locked(void)
{
    return clk.source == CLK_INT && loops_on() && tempo_free != load_gen + 1;
}
/* Before a change of tempo by hand: 1 if it may go ahead; else the question, and 0 */
static int tempo_try(void)
{
    if (!tempo_locked())
        return 1;
    tempo_asked = 1;
    snprintf(status, sizeof status, "tempo locked by loops: OK unlocks");
    return 0;
}
/* After one: locked again once the loops fit */
static void tempo_after(void)
{
    tempo_ramp_off();                       /* a tempo by hand: the cut's ramp gives way */
    if (tempo_free == load_gen + 1 && loops_on() && loops_fit()) {
        tempo_free = 0;
        snprintf(status, sizeof status, "tempo locked again: the loops fit");
    }
}
static void tempo_unlock(void)
{
    tempo_asked = 0, tempo_free = load_gen + 1;
    snprintf(status, sizeof status, "tempo free: loops keep length");
}

/* After track t's level and mute (m0..m1 over the block, g its level): its feed stems into the
 * buses (a mono one on both sides) */
static void loop_feeds(unsigned t, float m0, float dm, float g, float *sl, float *sr, float *bl, float *br)
{
    unsigned i;
    if (!loop_feeding[t])
        return;
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float mg = (m0 + dm * (float)i) * g;
        if (loop_feeding[t] & 1)
            sl[i] += mg * loop_feed[t][0][0][i], sr[i] += mg * loop_feed[t][0][1][i];
        if (loop_feeding[t] & 2)
            bl[i] += mg * loop_feed[t][1][0][i], br[i] += mg * loop_feed[t][1][1][i];
    }
}

/* --- the bounce --- */
static struct {
    unsigned st, src, stop, bars, bars_max, said;
    unsigned keep;                          /* ended on a track not a source: the sources stay, muted */
    int dest, id[3];                        /* the dry stem, the feeds A and B (-1 none) */
    uint8_t treat[2];
    unsigned shared;                        /* bit b: a track outside the sources used bus b */
    float lvl[2], en[NTRACKS];              /* send levels averaged; each source's energy */
    float avg[2];                           /* the loop's send levels (averaged buses; else 0) */
    uint32_t fade_pos;                      /* the crossfade block: the loop's first frame in it */
    float lead[3][2][LOOP_LEAD];            /* the frames before the take, a ring */
    unsigned lead_at;
    int swap_at;                            /* this block: the swap's frame, -1 none */
    uint32_t swap_bar;                      /* the song's bar of that frame (bar_no) */
} bnc = { .st = BN_IDLE, .dest = -1, .id = { -1, -1, -1 }, .swap_at = -1 };
static int bnc_ask = -1;                    /* ending on a track with a sound: asked (OK, or its key again) */
static int bounce_force = -1;               /* the cut-over comparisons: BT_FED or BT_AVG for shared buses */
/* The feeds: mono. Our send effects (reverb, delay) take (L + R) / 2 as their input, so a mono
 * feed on both sides gives them exactly what the live sends did, in half the room (measured
 * 2026-11-13: tools/hostrack/bounce_render, set 5, mono and stereo feeds the same but for
 * rounding). 2: stereo, for an effect that hears its sides apart, and the comparisons. */
static unsigned bounce_feed_ch = 1;
static float bd[3][2][BLOCK_FRAMES];        /* this block: the dry stem, the feeds */
static int bar_at;                          /* this block's bar tick (a frame), -1 none */

static int track_has(unsigned t)
{
    unsigned k;
    for (k = 0; k < NSLOTS; k++)
        if (tracks[t].slots_[k].mem && k != S_FX2)
            return 1;
    return 0;
}

/* The destination: 5 if it is empty or a source, else the highest source */
static int bounce_dest(unsigned src)
{
    int t;
    if (src >> (NTRACKS - 1) & 1 || !track_has(NTRACKS - 1))
        return NTRACKS - 1;
    for (t = NTRACKS - 1; t >= 0 && !(src >> t & 1); t--)
        ;
    return t;
}

static float track_send(unsigned t, unsigned b) { return b ? tracks[t].send2 : tracks[t].send; }

/* 1 if a loop track names take num + 1, now or in one of its states */
static int loop_named(uint32_t num)         /* by either deck's tracks: the song behind keeps its own */
{
    unsigned t, j;
    for (t = 0; t < 2 * NTRACKS; t++) {
        const struct track *q = &decks[t / NTRACKS].tracks_[t % NTRACKS];
        if (q->slots_[S_ENGINE].desc != &loop_desc && q->slots_[S_ENGINE].desc != &looper_desc)
            continue;                           /* (a looper's takes on the bars are named the same way) */
        if ((uint32_t)(q->slots_[S_ENGINE].value[0] + 0.5f) == num + 1)
            return 1;
        for (j = 0; j < NSCENES; j++)           /* (the one playing: its values are the slots') */
            if (j != q->scene_ && q->scenes_[j].used && q->scenes_[j].nv[S_ENGINE] && (uint32_t)(q->scenes_[j].v[S_ENGINE][0] + 0.5f) == num + 1)
                return 1;
    }
    return 0;
}

/* The tracks (bits) with a take the disk hasn't as it is now (loopdisk.h: KEEP writes them).
 * A loop track's states are all takes (a state keeps values, the module is the track's). */
static unsigned loops_unsaved(void)
{
    unsigned t, j, m = 0;
    for (t = 0; t < NTRACKS; t++) {
        const struct track *q = &tracks[t];
        if (q->slots_[S_ENGINE].desc != &loop_desc && q->slots_[S_ENGINE].desc != &looper_desc)
            continue;
        if (q->slots_[S_ENGINE].value[0] > 0.5f && take_unsaved(pool_by_num((uint32_t)(q->slots_[S_ENGINE].value[0] - 0.5f))))
            m |= 1u << t;
        for (j = 0; j < NSCENES; j++)
            if (q->scenes_[j].used && q->scenes_[j].nv[S_ENGINE] && q->scenes_[j].v[S_ENGINE][0] > 0.5f
                && take_unsaved(pool_by_num((uint32_t)(q->scenes_[j].v[S_ENGINE][0] - 0.5f))))
                m |= 1u << t;
    }
    for (t = 0; t < NTRACKS; t++)           /* a sampler's bounces and takes too (samples.h) */
        for (j = 0; j < MOD_SOURCES; j++)
            if (smp_pool_unsaved(t, j))
                m |= 1u << t;
    return m;
}
static unsigned loop_noted;                 /* load_gen + 1 when the song's first bounce said RAM only */

/* Bounces nothing names any more, freed with their feeds (docs/BOUNCE.md, "freed by reference").
 * Called as the next bounce starts recording (the user, 2026-11-13: the point of no return); an
 * arm called off frees nothing, so the last one's undo can still bring them back. */
static void pool_gc(void)
{
    int i, b;
    for (i = 0; i < POOL_MAX; i++)
        if (pool.s[i].name[0] && pool.s[i].bars && !loop_named(pool.s[i].num) && !smp_named(pool.s[i].num)) {
            for (b = 0; b < 2; b++)
                pool_free(pool.s[i].link[b]);
            pool_free(i);
        }
}

/* Arm a bounce of the tracks in src (bits), for at most bars bars (0: till stopped); it starts
 * on the next bar. 0 and a reason in the status line if it can't. */
/* In place (D16): the highest source track takes the loop. */
static int bounce_top(unsigned src)
{
    int t;
    for (t = NTRACKS - 1; t > 0 && !(src >> t & 1); t--)
        ;
    return t;
}

/* A bounce of the tracks src armed, onto dest (-1: bounce_dest's rule, T5 when it is free). */
static int bounce_arm(unsigned src, unsigned bars, int dest)
{
    unsigned t, b;
    src &= (1u << NTRACKS) - 1;
    for (t = 0; t < NTRACKS; t++)
        if (src >> t & 1 && !track_has(t))
            src &= ~(1u << t);
    if (bnc.st != BN_IDLE || !src || !clk.running) {
        snprintf(status, sizeof status, !src ? "bounce: nothing to bounce" : !clk.running ? "bounce: start the transport"
                 : "bounce: one at a time");
        return 0;
    }
    memset(&bnc, 0, sizeof bnc);
    bnc.src = src, bnc.bars_max = bars, bnc.dest = dest >= 0 ? dest : bounce_dest(src), bnc.swap_at = -1;
    bnc.id[0] = bnc.id[1] = bnc.id[2] = -1;
    for (b = 0; b < 2; b++) {
        float lo = 1e9f, hi = -1;
        for (t = 0; t < NTRACKS; t++) {
            float v = track_send(t, b);
            if (!track_has(t))
                continue;
            if (src >> t & 1)
                lo = v < lo ? v : lo, hi = v > hi ? v : hi;
            else if (v > 0)
                bnc.shared |= 1u << b;
        }
        bnc.lvl[b] = lo;
        /* shared: fed whenever the sources send to it (the owner, 2026-12-06: averaging was heard
         * at the cut); none sending, an averaged level of 0 is the same with no stem */
        bnc.treat[b] = !(bnc.shared >> b & 1) ? BT_BAKED : bounce_force >= 0 ? (uint8_t)bounce_force
                       : hi > 0 ? BT_FED : BT_AVG;
    }
    bnc.st = BN_ARMED;
    mark_take();                            /* BACK's copy: the song before the bounce */
    return 1;
}

/* The status line while a bounce runs (CUJ rule 5: no silent modes): which tracks, where to,
 * which bar, and the ways out */
static void bounce_say(void)
{
    char *p = status;
    unsigned t, n = 0;
    p += snprintf(p, sizeof status, "bounce");
    for (t = 0; t < NTRACKS; t++)
        if (bnc.src >> t & 1)
            p += snprintf(p, sizeof status - (p - status), "%sT%u", n++ ? "+" : " ", t + 1);
    if (bnc.st == BN_ARMED)
        snprintf(p, sizeof status - (p - status), " > T%d at the bar", bnc.dest + 1);
    else                                    /* (its sources said when it was armed) */
        snprintf(status, sizeof status, "bounce > T%d bar %u%s", bnc.dest + 1, bnc.bars + 1,
                 bnc.stop ? (bnc.keep ? ", the last; kept" : ", the last") : "");
    if (bnc.st != BN_ARMED && !bnc.stop)
        status_hint("KEEP+PLAY: end");
    status_hint("NO: off");
}

static unsigned bounce_sources(void) { return bnc.st == BN_ARMED || bnc.st == BN_REC ? bnc.src : 0; }

static void bounce_stop(void) { if (bnc.st == BN_REC) bnc.stop = 1; else if (bnc.st == BN_ARMED) bnc.st = BN_IDLE; }

/* The end on track t, not a source (KEEP + its key while recording; the owner, 2026-12-07): the
 * loop goes there, whatever t held emptied (asked first), and the sources stay, muted, to bring
 * back or tweak (a mute frees most of their CPU: their notes stop, their effects sleep). */
static void bounce_end_on(unsigned t)
{
    if (bnc.st != BN_REC)
        return;
    bnc.dest = (int)t, bnc.keep = 1, bnc_ask = -1;
    bounce_stop();
}

static void bounce_clear(void) { memset(bd, 0, sizeof bd); }

/* Track t's dry after its level and mute (x, y as the mix loop makes them): into the stems */
static void bounce_track(unsigned t, const float *tl, const float *tr, float m0, float dm, float gl, float gr)
{
    unsigned i, b;
    if ((bnc.st != BN_ARMED && bnc.st != BN_REC) || !(bnc.src >> t & 1))
        return;
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float mg = m0 + dm * (float)i, x = mg * gl * tl[i], y = mg * gr * tr[i];
        bd[0][0][i] += x, bd[0][1][i] += y;
        bnc.en[t] += x * x + y * y;
        for (b = 0; b < 2; b++)
            if (bnc.treat[b] == BT_FED) {
                float sd = track_send(t, b) / 100.0f;
                bd[1 + b][0][i] += sd * x, bd[1 + b][1][i] += sd * y;
            }
    }
}

/* After the sends ran: a baked bus's return is the sources' alone, into the dry stem */
static void bounce_returns(const float *sl, const float *sr, const float *bl, const float *br)
{
    unsigned i;
    if (bnc.st != BN_ARMED && bnc.st != BN_REC)
        return;
    for (i = 0; i < BLOCK_FRAMES; i++) {
        if (bnc.treat[0] == BT_BAKED)
            bd[0][0][i] += sl[i], bd[0][1][i] += sr[i];
        if (bnc.treat[1] == BT_BAKED)
            bd[0][0][i] += bl[i], bd[0][1][i] += br[i];
    }
}

static void bounce_append(unsigned from, unsigned to)
{
    unsigned k, c;
    static float m[BLOCK_FRAMES];
    for (k = 0; k < 3; k++) {
        if (bnc.id[k] < 0)
            continue;
        if (pool.s[bnc.id[k]].ch == 1) {
            for (c = from; c < to; c++)
                m[c] = 0.5f * (bd[k][0][c] + bd[k][1][c]);
            pool_append(bnc.id[k], to - from, m + from, 0);
        } else
            pool_append(bnc.id[k], to - from, bd[k][0] + from, bd[k][1] + from);
    }
}

static void bounce_lead(unsigned from, unsigned to)
{
    unsigned i, k;
    for (i = from; i < to; i++, bnc.lead_at = (bnc.lead_at + 1) % LOOP_LEAD)
        for (k = 0; k < 3; k++)
            bnc.lead[k][0][bnc.lead_at] = bd[k][0][i], bnc.lead[k][1][bnc.lead_at] = bd[k][1][i];
}

static void bounce_free(void)
{
    unsigned k;
    for (k = 0; k < 3; k++)
        pool_free(bnc.id[k]), bnc.id[k] = -1;
}

/* The take begins at frame `at`: the stems made (the dry stereo with headroom, the feeds) */
static int bounce_begin(void)
{
    unsigned b, n = 0;
    char type[12];
    pool_gc();
    for (b = 0; b < NTRACKS; b++)
        n += bnc.src >> b & 1;
    if (n == 1) {                           /* one track: its engine names it */
        for (b = 0; !(bnc.src >> b & 1); b++)
            ;
        snprintf(type, sizeof type, "%s", tracks[b].slots_[S_ENGINE].desc ? tracks[b].slots_[S_ENGINE].desc->name : "track");
    } else
        snprintf(type, sizeof type, "mix");
    bnc.id[0] = pool_new(type, 2, POOL_HEADROOM);
    for (b = 0; b < 2; b++)
        if (bnc.treat[b] == BT_FED)
            bnc.id[1 + b] = pool_new("feed", bounce_feed_ch, POOL_HEADROOM);
    if (bnc.id[0] < 0 || (bnc.treat[0] == BT_FED && bnc.id[1] < 0) || (bnc.treat[1] == BT_FED && bnc.id[2] < 0)) {
        bounce_free();
        snprintf(status, sizeof status, "bounce: the pool's index is full");
        return 0;
    }
    pool.s[bnc.id[0]].link[0] = (int8_t)bnc.id[1], pool.s[bnc.id[0]].link[1] = (int8_t)bnc.id[2];
    return 1;
}

/* The loop's end crossfaded into the lead (chalkwalk-tape's Seam.h, the idea): the frame before
 * its first is then the one that came before it, whatever the material */
static void bounce_splice(void)
{
    unsigned k, i, c;
    static float a[2][LOOP_LEAD], ld[2][LOOP_LEAD];
    for (k = 0; k < 3; k++) {
        int id = bnc.id[k];
        uint32_t len = id >= 0 ? pool.s[id].frames : 0, at;
        if (len < 4 * LOOP_LEAD)
            continue;
        at = len - LOOP_LEAD;
        pool_read(id, at, LOOP_LEAD, a[0], a[1]);
        for (i = 0; i < LOOP_LEAD; i++)     /* the ring, oldest first */
            for (c = 0; c < 2; c++)
                ld[c][i] = bnc.lead[k][c][(bnc.lead_at + i) % LOOP_LEAD];
        for (i = 0; i < LOOP_LEAD; i++) {
            float x = ((float)i + 0.5f) / LOOP_LEAD, fi = sinf(x * 1.5707963f), fo = cosf(x * 1.5707963f);
            for (c = 0; c < 2; c++)
                a[c][i] = a[c][i] * fo + (pool.s[id].ch == 1 ? 0.5f * (ld[0][i] + ld[1][i]) : ld[c][i]) * fi;
        }
        pool_write(id, at, LOOP_LEAD, a[0], a[1]);
    }
}

/* Room in the pool for one more bar of every stem (and a chunk each to spare) */
static int bounce_room(void)
{
    uint32_t need = 0;
    unsigned k;
    for (k = 0; k < 3; k++)
        if (bnc.id[k] >= 0)
            need += bar_frames_now() * 2u * pool.s[bnc.id[k]].ch + POOL_CHUNK;
    return pool_bytes_free() >= need;
}

/* After the mix (l, r: every track and the returns, before punch FX and the master): record,
 * and at the swap, the sources out and the loop in from the bar's frame on. */
static float bnc_fade[2][BLOCK_FRAMES];     /* the crossfade block: the loop's dry */
/* Before the sends run, in the crossfade block: the loop's first frames read, and what it sends
 * (a fed bus's feed, an averaged bus's level) into the buses, coming in as the sources go out */
static void bounce_fade_sends(float *sl, float *sr, float *bl, float *br)
{
    static float fl[BLOCK_FRAMES], fr[BLOCK_FRAMES];
    const struct pool_sample *d;
    unsigned i, b;
    if (bnc.st != BN_SWAP)
        return;
    d = &pool.s[bnc.id[0]];
    pool_read(bnc.id[0], bnc.fade_pos % d->frames, BLOCK_FRAMES, bnc_fade[0], bnc_fade[1]);
    for (b = 0; b < 2; b++) {
        float *ol = b ? bl : sl, *orr = b ? br : sr, a = bnc.avg[b] / 100.0f;
        if (d->link[b] >= 0)
            pool_read(d->link[b], bnc.fade_pos % d->frames, BLOCK_FRAMES, fl, fr);
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float g = (float)(i + 1) / BLOCK_FRAMES;
            if (d->link[b] >= 0)
                ol[i] += g * fl[i], orr[i] += g * fr[i];
            if (a > 0)
                ol[i] += g * a * bnc_fade[0][i], orr[i] += g * a * bnc_fade[1][i];
        }
    }
}

static void bounce_block(float *l, float *r)
{
    bnc.swap_at = -1;
    if (bnc.st == BN_SWAP) {                /* the crossfade: the loop's dry in (its sends: bounce_fade_sends) */
        unsigned i;
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float g = (float)(i + 1) / BLOCK_FRAMES;
            l[i] += g * bnc_fade[0][i], r[i] += g * bnc_fade[1][i];
        }
        return;
    }
    if (bnc.st == BN_IDLE)
        return;
    if (!clk.running) {                     /* stopped: called off */
        bounce_free(), bnc.st = BN_IDLE;
        snprintf(status, sizeof status, "bounce: called off (stopped)");
        return;
    }
    if (bnc.st == BN_ARMED) {
        if (!bnc.said && mt.scope < 0)      /* BACK's copy taken: our line again */
            bnc.said = 1, bounce_say();
        if (bar_at < 0) {
            bounce_lead(0, BLOCK_FRAMES);
            return;
        }
        bounce_lead(0, (unsigned)bar_at);
        if (!bounce_begin()) {
            bnc.st = BN_IDLE;
            return;
        }
        bnc.st = BN_REC, bnc.bars = 0;
        bounce_append((unsigned)bar_at, BLOCK_FRAMES);
        bounce_say();
        return;
    }
    if (bar_at >= 0 && (++bnc.bars == bnc.bars_max || bnc.stop || !bounce_room())) {
        bounce_append(0, (unsigned)bar_at);
        pool.s[bnc.id[0]].bars = (uint16_t)bnc.bars;
        bounce_splice();
        bnc.swap_at = bar_at;               /* the sources play this block out; the next one fades */
        bnc.swap_bar = bar_no;
        return;                             /* them into the loop (bounce_after) */
    }
    bounce_append(0, BLOCK_FRAMES);
    if (bar_at >= 0)
        bounce_say();
}

/* A track emptied quietly: its sound is in the loop, so nothing fades or plays again. Its modules
 * are parked, as a swap by hand parks them: a state that keeps them switches back at once, from
 * their own memory (freed, a launch made them again from the pool, 2026-12-04). */
static void track_clear_quiet(unsigned t)
{
    static const unsigned st[] = { S_MIDI, S_MFX, S_MFX2, S_MFX3, S_ENGINE, S_FX1 };
    unsigned k, j;
    int f;
    track_use(t);
    for (k = 0; k < sizeof st / sizeof st[0]; k++) {
        f = slots[st[k]].file;
        slot_park(st[k]);
        slots[st[k]].file = -1, slots[st[k]].nvalues = 0;
        load_slot(st[k]);
        for (j = 0; j < NSCENES; j++)       /* knob moves of these modules: gone with them, but */
            if (!(scenes[j].has_file >> st[k] & 1) || scenes[j].file[st[k]] != f)
                lanes_drop(&scenes[j].lanes, st[k]);    /* a state keeping the module keeps its own */
    }
    memset(sounding, 0, sizeof sounding), memset(sound_vel, 0, sizeof sound_vel);
    memset(keys_vel, 0, sizeof keys_vel);
    lanes_clear(&trk->lanes_), lanes_rt_clear(trk);     /* (its knobs' moves were the modules') */
}

/* A baked bus after the swap: its effect still rings with the sources' last pass, which the
 * loop holds already, so its return fades out over a block and stays shut till the effect has
 * gone quiet (asleep), or till a track sends to it again (back over a block). Restarting the
 * effect did the same, but clearing the delay's and the reverb's memory took 5 ms in one block
 * on the unit (4 late blocks at the swap, 2026-11-13). */
static uint8_t bus_hush[2];
static float bus_g[2] = { 1, 1 };
/* The swap's crossfade: in the block after the bar, the sources (their sound and what they send)
 * fade out over the block, a baked return with them (bus_hush), and the loop fades in from the
 * frame that follows, played by the bounce (bounce_fade_sends, bounce_block); then the sources
 * are emptied and the loop goes on, on its track (a source too, often: T5 bounced again). A cut there was a step
 * from the take's raw end to its start (0.15 on the unit, 2026-11-13). */
static unsigned bnc_fading;                 /* the sources fading this block (bits) */
/* (bus_hush_in and bus_hush_out: main.c, beside the effects' quiet) */

/* After the block of the swap: the sources emptied, the destination the loop, already playing
 * from the swap's frame */
static void bounce_after(void)
{
    unsigned t, b;
    int f;
    struct loop_state *s;
    float e = 0, w[2] = { 0, 0 };
    if (bnc.st == BN_SWAP) {                /* the crossfade done: the sources out, the loop on */
        for (t = 0; t < NTRACKS; t++)
            if (bnc_fading >> t & 1) {
                if (bnc.keep && bnc.src >> t & 1)  /* kept: muted, as a stage button mutes */
                    tracks[t].live_mute = 1, mute_apply(t);
                else
                    track_clear_quiet(t);
            }
        bnc_fading = 0;
        track_use((unsigned)bnc.dest);
        for (f = 0; f < (int)nfiles && (files[f].data || strcmp(files[f].title, "loop")); f++)
            ;
        slots[S_ENGINE].file = f < (int)nfiles ? f : -1, slots[S_ENGINE].nvalues = 0;
        bnc.st = BN_IDLE;
        if (!load_slot(S_ENGINE) || !slots[S_ENGINE].mem) {
            snprintf(status, sizeof status, "bounce: no room for the loop");
            track_use(focus_track);
            return;
        }
        slots[S_ENGINE].value[0] = (float)(pool.s[bnc.id[0]].num + 1);
        slot_set(S_ENGINE, 0, slots[S_ENGINE].value[0]);
        s = slots[S_ENGINE].mem;            /* its phase: the bar it came in on (loop_place) */
        slots[S_ENGINE].value[1] = (float)(bnc.bars ? bnc.swap_bar % bnc.bars : 0);
        slot_set(S_ENGINE, 1, slots[S_ENGINE].value[1]);
        s->fresh = 0, s->rephase = 0, s->bar = 0, s->pos = (bnc.fade_pos + BLOCK_FRAMES) % pool.s[s->id].frames;
        track_stage_defaults();
        lfo_defaults(&mix[X_L1TO]);
        trk->level = 100, trk->pan = 0, trk->send = bnc.avg[0], trk->send2 = bnc.avg[1];
        trk->live_mute = trk->scene_mute = 0;
        trk->gain = 1;                      /* in place the track was a source, faded to 0 in this block:
                                             * the loop goes on at full, as the crossfade left it (it came
                                             * back up from 0 over a block: a click of 0.17, 2026-11-17) */
        mute_apply((unsigned)bnc.dest);
        changes++, song_dirty = 1;
        if (loop_noted != load_gen + 1)    /* the song's first: where it lives, once (docs/BOUNCE.md, saving) */
            loop_noted = load_gen + 1,
            snprintf(status, sizeof status, "T%d: %.10s, RAM only", bnc.dest + 1, pool.s[bnc.id[0]].name);
        else if (bnc.keep)
            snprintf(status, sizeof status, "%.10s on T%d, sources muted", pool.s[bnc.id[0]].name, bnc.dest + 1);
        else
            snprintf(status, sizeof status, "bounce: %s on T%d (%u bars)", pool.s[bnc.id[0]].name, bnc.dest + 1, bnc.bars);
        track_use(focus_track);
        return;
    }
    if (bnc.swap_at < 0)
        return;
    for (t = 0; t < NTRACKS; t++)           /* the averaged levels: by each source's energy */
        if (bnc.src >> t & 1) {
            e += bnc.en[t];
            for (b = 0; b < 2; b++)
                w[b] += bnc.en[t] * track_send(t, b);
        }
    for (b = 0; b < 2; b++)
        bnc.avg[b] = bnc.treat[b] != BT_AVG ? 0 : e > 0 ? w[b] / e : bnc.lvl[b];
    bnc_fading = bnc.src;                   /* out over the next block, the loop in, then emptied */
    if (bnc.dest >= 0 && track_has((unsigned)bnc.dest))
        bnc_fading |= 1u << bnc.dest;       /* (ended on a track with a sound: it goes with them) */
    for (b = 0; b < 2; b++)                 /* a baked bus hushed with them: its tail is in the loop */
        if (bnc.treat[b] == BT_BAKED && tracks[b].slots_[S_FX2].mem)
            bus_hush[b] = 1;
    bnc.fade_pos = BLOCK_FRAMES - (unsigned)bnc.swap_at;
    bnc.st = BN_SWAP;
}
