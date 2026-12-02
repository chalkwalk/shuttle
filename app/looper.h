/* The AUX looper (docs/ux/LOOPER_SEQ.md; the user's answers, 2026-11-15). Included by main.c
 * after bounce.h: it uses the pool, the bar ticks and the track being rendered.
 *
 * A VOICE like aux: AUX IN through it (at `input`), and a loop of it kept in the pool, as a
 * bounce's take is. Shuttle's REC reaches it through the record seam (looper_record, phase 7):
 * record, play, overdub, play.
 * - While a looper is on any track, AUX always goes into a ring in the pool (30 s), and every
 *   take is a stretch of it: at the take's end its chunks are handed to the take and the ring
 *   is given fresh ones, so nothing is copied. The ring's length is the longest take.
 * - Stopped, the first take is free: from REC to REC, its length the loop's. It doesn't set the
 *   tempo (that needs a bar count the player hasn't given).
 * - With the clock running it is armed: it starts on the next bar and ends on the bar after
 *   the second REC, so the take is whole bars and restarts on them (a clip, the DAW's way).
 * - KEEP + REC keeps what was just played, after the fact: the last `keep` bars (running:
 *   to the last bar line, in phase; stopped: up to now, at the tempo's bar length).
 * - An overdub sums AUX into the loop as it goes round, the old pass kept at `feedback`.
 * - The take's number is the slot's first value, as `loop`'s: the song, states and undo
 *   points name it; its audio is RAM only, and when it has gone the looper says `loop missing`.
 * - BACK takes the last overdub back (or calls off a take being made). An overdub writes into
 *   fresh chunks, a chunk at a time as it gets there, and keeps the old ones till the next
 *   overdub frees them: nothing is copied at once; the parts of a chunk the overdub didn't
 *   reach are filled from the old one a few thousand frames a block.
 * - `length`: x1/2 plays the first half (the rest kept: x1 brings it back); x2 and x4 make the
 *   take that much longer, the new part filled from the loop a few thousand frames a block (it
 *   sounds the same meanwhile), then `length` is x1 again for the longer take, so x1/2 after a
 *   double gives the take as it was. An overdub then can vary the repeats.
 * - `from` (D27): AUX, a track's output (after its level and mute, a block late) or the set (the
 *   other tracks' sum, the looper's own left out). One ring: it takes the input of a looper
 *   recording, else the focused track's, else the first's; KEEP + REC keeps what it holds.
 *   `input` (heard through) is for AUX: a track or the set is heard already.
 * - `speed`: rev, x1/2, x1, x2, read with linear interpolation; each keeps the bars (a loop at
 *   x1/2 spans twice its bars, so it restarts on every second one). Overdubs at x1 only.
 * - `start` (the user, 2026-11-23: AUX sampling, both ways): REC, as above; or a level (-48 to
 *   -18 dB): REC arms, and the take begins when the input first crosses it, from the ring, so
 *   the first hit is whole: stopped, 10 ms before it; running, on the bar line before it (whole
 *   bars, ended as above). KEEP + REC, after the fact, is the other way. */

enum { LP_EMPTY, LP_ARMED, LP_REC, LP_ENDING, LP_PLAY, LP_DUB };
#define LP_RING_CH      88                  /* the ring: 88 chunks of 64 KB, 30 s of stereo */
#define LP_COPY         4096                /* frames a block filled from a layer's old chunks */

/* The ring: one for AUX, whatever track has the looper; gone with the last looper. */
static struct {
    int id;                                 /* its pool sample, -1 none */
    uint32_t w, w0;                         /* frames written since it began; at this block's start */
    uint32_t valid;                         /* frames of it that hold AUX (none after a take) */
    uint32_t bar_w;                         /* the last bar tick, in written frames */
    int hit;                                /* this block: the first frame over the armed looper's
                                             * `start` level, -1 none (or no level asked) */
    uint8_t dc_on;                          /* dc holds the input's resting level (0: take the next frame's) */
    float dc[2];                            /* the input's DC: the unit's ADC rests near -26 dBFS, not at 0,
                                             * so a level is measured from it (else a quiet input "sounds") */
} lp_ring = { -1, 0, 0, 0, 0, -1, 0, { 0, 0 } };

struct looper_state {
    int id;                                 /* the take (pool index), -1 none */
    uint8_t st, missing, said, bars_on;     /* bars_on: a take on the bars (not free) */
    uint32_t pos;                           /* playing: the next frame */
    uint32_t a;                             /* recording: where the take starts, in the ring */
    unsigned bars, bar;                     /* recording: bars so far; playing: since the restart */
    int restart, from;                      /* this block: the loop again from its start; heard from */
    int32_t to;                             /* the restart's frame (-1: the start) */
    uint8_t dub_armed;                      /* playing, an overdub waits for Shuttle's START */
    uint8_t src;                            /* `from`: 0 AUX, 1-5 a track's output, 6 the set */
    float in, fb, keep;
    /* the last overdub (a layer): the chunks it replaced (old[j] where fresh has bit j), its
     * first frame and how many it wrote; the parts of its first and last chunks it didn't
     * write, still to fill from the old ones (cp, chunk-local frames) */
    uint8_t layer, ncp;
    uint8_t fresh[POOL_MAXCH / 8];
    uint16_t old[POOL_MAXCH];
    uint32_t dub_start, dub_n;
    struct { uint16_t j; uint32_t from, to; } cp[2];
    uint8_t half, mult;                     /* x1/2 shown; a double or more being filled (2, 4) */
    uint32_t grow_at;                       /* the next frame of it to fill */
    uint8_t speed;                          /* 0 rev, 1 x1/2, 2 x1, 3 x2 */
    uint8_t launched;                       /* a take on the bars set (a state, a scene): to place;
                                             * 2: the clock started, placed on its first bar */
    uint8_t ran;                            /* the clock was running at the last block */
    uint8_t lvl;                            /* `start`: 0 REC, 1-6 a level (-48 to -18 dB) */
    float frac;                             /* between pos and the next frame, off x1 */
};
static const char *const lp_speeds[4] = { "rev", "x1/2", "x1", "x2" };
static const char *const lp_lengths[4] = { "x1/2", "x1", "x2", "x4" };

/* What plays of the take: all of it, or its first half. */
static uint32_t lp_len(const struct looper_state *s) { return pool.s[s->id].frames >> s->half; }
/* Its bars as it plays (0: free; a half of an odd count runs free on its half). */
static unsigned lp_bars(const struct looper_state *s)
{
    unsigned b = pool.s[s->id].bars;
    return s->half ? (b % 2 ? 0 : b / 2) : b;
}
#define LP_PRE          480                 /* a level's take: from 10 ms before the sound, stopped */
#define LP_SEAM         96                  /* 2 ms faded out and in at the take's ends, as heard */
/* What a take is heard at, frame pos of len: a take cut mid-sound jumps where its end meets its
 * start, a click each pass (heard on the unit, 2026-11-23). Nothing is kept past either end to
 * crossfade with, so it dips: 2 ms to 0 and back. Only the heard sound; a dub writes back the
 * old pass whole, or the dip would deepen each pass. */
static float lp_seam(uint32_t pos, uint32_t len)
{
    uint32_t e = len - 1 - pos < pos ? len - 1 - pos : pos;
    return len > 4 * LP_SEAM && e < LP_SEAM ? ((float)e + 0.5f) / LP_SEAM : 1.0f;
}
static float lp_level(unsigned lvl) { return powf(10.0f, (-54.0f + 6.0f * (float)lvl) / 20.0f); }
static const struct mod_param looper_params[9] = {
    { "take", "", 0, 9999, 0, MOD_INT, 0 },     /* the pool's number + 1 (0: none), as loop's */
    { "input", "%", 0, 100, 100, MOD_LIN, 0 },  /* AUX heard through */
    { "feedback", "%", 0, 100, 100, MOD_LIN, 0 },   /* the old pass under an overdub */
    { "keep", "bar", 1, 8, 2, MOD_INT, 0 },     /* KEEP + REC: the last bars kept */
    { "length", "", 0, 3, 1, MOD_INT, 0 },      /* x1/2, x1, x2, x4 */
    { "speed", "", 0, 3, 2, MOD_INT, 0 },       /* rev, x1/2, x1, x2 */
    { "bars", "", 0, 16, 0, MOD_INT, 0 },       /* the take's bars (0 free); set on a take: the tempo from it */
    { "from", "", 0, 6, 0, MOD_INT, 0 },        /* AUX, T1-T5, set (D27) */
    { "start", "", 0, 6, 0, MOD_INT, 0 },       /* REC, or a level the input crosses: -48 to -18 dB */
};
static const char *const lp_froms[7] = { "AUX", "T1", "T2", "T3", "T4", "T5", "set" };

static uint32_t lp_ring_frames(void) { return lp_ring.id >= 0 ? pool.s[lp_ring.id].frames : 0; }
static uint32_t lp_longest(void) { return lp_ring_frames() - pool_per(2); }   /* (a chunk short: no slot twice) */

static int lp_ring_make(void)
{
    struct pool_sample *g;
    unsigned i;
    int id;
    if (lp_ring.id >= 0)
        return 1;
    if (pool.nfree < LP_RING_CH + 8 || (id = pool_new("ring", 2, 1.0f)) < 0)
        return 0;
    g = &pool.s[id];
    for (i = 0; i < LP_RING_CH; i++)
        g->chunk[i] = pool.freel[--pool.nfree];
    g->nchunks = LP_RING_CH, g->frames = LP_RING_CH * pool_per(2);
    lp_ring.id = id, lp_ring.w = lp_ring.w0 = lp_ring.valid = 0;
    return 1;
}

/* What a looper records (D27, phase 7): AUX IN, a track's output or the set's. The tracks'
 * outputs (after level, pan and mute; before the sends' returns and the master) are kept a
 * block late: lp_out is written as the tracks play, and copied to lp_prev before them. The set
 * is the other tracks' sum: the recording track left out, so its loop doesn't feed itself. */
static float lp_out[NTRACKS][2][BLOCK_FRAMES], lp_prev[NTRACKS][2][BLOCK_FRAMES];
static uint8_t lp_wants;                    /* a looper records a track or the set: keep lp_out */
static struct { uint8_t src, t; } lp_rsrc;  /* the ring's input, and for the set the track left out */

static void lp_input(float *il, float *ir, unsigned n);
/* Input src (as `from`) for a looper on track t, this block. */
static void lp_source(unsigned src, unsigned t, float *il, float *ir, unsigned n)
{
    unsigned i, k;
    if (!src) {
        lp_input(il, ir, n);
        return;
    }
    memset(il, 0, n * sizeof *il), memset(ir, 0, n * sizeof *ir);
    for (k = 0; k < NTRACKS; k++)
        if (src == 6 ? k != t : src == k + 1 && k != t)
            for (i = 0; i < n; i++)
                il[i] += lp_prev[k][0][i], ir[i] += lp_prev[k][1][i];
}

/* Each track's output as it plays, for lp_source (only while a looper wants one). */
static void lp_track_out(unsigned t, float mg0, float dm, float gl, float gr, const float *tl, const float *tr)
{
    unsigned i;
    if (!lp_wants)
        return;
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float mg = mg0 + dm * (float)i;
        lp_out[t][0][i] = mg * gl * tl[i], lp_out[t][1][i] = mg * gr * tr[i];
    }
}

/* AUX IN of this block as floats (as aux: with the clock on SYNC IN the left, the tip, is the
 * pulses, so the right, the ring, on both sides). */
static void lp_input(float *il, float *ir, unsigned n)
{
    int mono = clk.source == CLK_SYNC;
    unsigned i;
    for (i = 0; i < n; i++) {
        il[i] = aux_in ? (float)aux_in[2 * i + (mono ? 1 : 0)] * (1.0f / 2147483648.0f) : 0;
        ir[i] = aux_in ? (float)aux_in[2 * i + 1] * (1.0f / 2147483648.0f) : 0;
    }
}

/* Once a block, before the tracks: AUX into the ring while a looper is on a track. */
static void looper_block(int bar_at, unsigned n)
{
    float il[BLOCK_FRAMES], ir[BLOCK_FRAMES];
    uint32_t r, at, k;
    unsigned t, any = 0, wants = 0, src = 0, st = 0;
    int pick = -1, rank = 0;
    for (t = 0; t < NTRACKS; t++) {         /* the ring's input: a looper recording's, else the */
        const struct slot *e = &tracks[t].slots_[S_ENGINE];     /* focused track's, else the first's */
        const struct looper_state *q = e->mem;
        int r;
        if (e->desc != &looper_desc || !q)
            continue;
        any = 1, wants |= q->src != 0;
        r = (q->st >= LP_ARMED && q->st <= LP_ENDING) || q->st == LP_DUB || q->dub_armed ? 3 : t == focus_track ? 2 : 1;
        if (r > rank)
            rank = r, pick = (int)t;
    }
    if (!any) {
        if (lp_ring.id >= 0)
            pool_free(lp_ring.id), lp_ring.id = -1;
        lp_wants = 0, lp_ring.dc_on = 0;
        return;
    }
    if (lp_wants)                           /* last block's outputs, for this one */
        memcpy(lp_prev, lp_out, sizeof lp_prev), memset(lp_out, 0, sizeof lp_out);
    else if (wants)
        memset(lp_prev, 0, sizeof lp_prev);
    lp_wants = (uint8_t)(wants != 0);
    src = ((const struct looper_state *)tracks[pick].slots_[S_ENGINE].mem)->src, st = (unsigned)pick;
    if (!lp_ring_make())
        return;
    if (src != lp_rsrc.src || (src == 6 && st != lp_rsrc.t))
        lp_ring.valid = 0, lp_ring.dc_on = 0;   /* another input: what the ring holds isn't it */
    lp_rsrc.src = (uint8_t)src, lp_rsrc.t = (uint8_t)st;
    lp_source(src, st, il, ir, n);
    lp_ring.hit = -1;                       /* an armed looper waiting for a level: where it came */
    {
        const struct looper_state *q = tracks[pick].slots_[S_ENGINE].mem;
        const float k = 6.545e-4f;          /* the DC follower: a one-pole at 5 Hz, run always so it has
                                             * settled by the time REC arms; a sound's onset passes it */
        int lvl = q->st == LP_ARMED && q->lvl;
        float thr = lvl ? lp_level(q->lvl) : 0;
        unsigned i;
        if (!lp_ring.dc_on && n)
            lp_ring.dc[0] = il[0], lp_ring.dc[1] = ir[0], lp_ring.dc_on = 1;
        for (i = 0; i < n; i++) {
            lp_ring.dc[0] += k * (il[i] - lp_ring.dc[0]), lp_ring.dc[1] += k * (ir[i] - lp_ring.dc[1]);
            if (lvl && lp_ring.hit < 0 && (fabsf(il[i] - lp_ring.dc[0]) > thr || fabsf(ir[i] - lp_ring.dc[1]) > thr))
                lp_ring.hit = (int)i;
        }
    }
    r = lp_ring_frames(), at = lp_ring.w % r, k = r - at < n ? r - at : n;
    pool_write(lp_ring.id, at, k, il, ir);
    if (k < n)
        pool_write(lp_ring.id, 0, n - k, il + k, ir + k);
    lp_ring.w0 = lp_ring.w, lp_ring.w += n;
    lp_ring.valid = lp_ring.valid + n > lp_longest() ? lp_longest() : lp_ring.valid + n;
    if (bar_at >= 0 && clk.running)
        lp_ring.bar_w = lp_ring.w0 + (uint32_t)bar_at;
}

/* Looper takes nothing names (no looper's slot or state in the song, none playing), freed oldest
 * first till chunks `need` are free, and at least a 5-bar take's room (the user, 2026-11-16). One
 * an older song or an undo point names is lost: recalled, it shows "loop?". The names freed go in
 * lp_freed, for the status line. */
static char lp_freed[24];
/* The pool's chunks a 5-bar stereo take needs: kept free for one (the looper's reclaim; samples
 * a file or an instrument would leave less are refused) */
static unsigned lp_take_room(void)
{
    return (5u * bar_frames_now() + pool_per(2) - 1) / pool_per(2) + 1;
}
static void lp_reclaim(unsigned need)
{
    unsigned room = lp_take_room(), t;
    if (need < room)
        need = room;
    while (pool.nfree < need) {
        int i, best = -1;
        for (i = 0; i < POOL_MAX; i++) {
            const struct pool_sample *d = &pool.s[i];
            if (strncmp(d->name, "aux ", 4) || i == lp_ring.id || loop_named(d->num) || smp_named(d->num)
                || (best >= 0 && d->num > pool.s[best].num))
                continue;
            for (t = 0; t < 2 * NTRACKS; t++) {     /* (either deck's looper: behind keeps its take) */
                const struct slot *e = &decks[t / NTRACKS].tracks_[t % NTRACKS].slots_[S_ENGINE];
                if (e->desc == &looper_desc && e->mem && ((const struct looper_state *)e->mem)->id == i)
                    break;
            }
            if (t == 2 * NTRACKS)
                best = i;
        }
        if (best < 0)
            return;
        if (!lp_freed[0])
            snprintf(lp_freed, sizeof lp_freed, "%s", pool.s[best].name);
        else if (!strchr(lp_freed, '+'))
            strcat(lp_freed, "+");          /* (more than one: the first and a +) */
        pool_free(best);
    }
}

/* Frames [a, a + n) of the ring (counted as written) as a new pool sample: its chunks handed
 * over and the ring given fresh ones, nothing copied. -1: not there; -2: no room in the pool. */
static int lp_take(uint32_t a, uint32_t n)
{
    const unsigned per = pool_per(2);
    struct pool_sample *g, *d;
    uint32_t r = lp_ring_frames(), off, back = lp_ring.w - a;
    unsigned k0, cnt, j;
    int id;
    if (lp_ring.id < 0 || !n || back > lp_ring.valid || n > back)
        return -1;
    off = a % r, k0 = off / per, cnt = (off % per + n + per - 1) / per;
    if (pool.nfree < cnt)
        lp_reclaim(cnt);
    if (pool.nfree < cnt || (id = pool_new("aux", 2, 1.0f)) < 0)
        return -2;
    g = &pool.s[lp_ring.id], d = &pool.s[id];
    for (j = 0; j < cnt; j++) {
        unsigned slot = (k0 + j) % g->nchunks;
        d->chunk[j] = g->chunk[slot];
        g->chunk[slot] = pool.freel[--pool.nfree];
    }
    d->nchunks = (uint16_t)cnt, d->first = off % per, d->frames = n;
    {   /* The ring's history now: the slots handed over hold nothing. The frames written after
         * the take's end (a block's at most, at a take's end on its bar or block) are put back,
         * so it goes on unbroken; a longer tail (after the fact) keeps the chunks past them. */
        uint32_t e = a + n, end_w = a - off % per + cnt * per, tail = lp_ring.w - e, k;
        if (tail <= BLOCK_FRAMES) {
            for (k = 0; k < tail && e + k != end_w; k++)
                memcpy(pool_at(g, (e + k) % r), pool_at(d, n + k), 4);
            lp_ring.valid = tail;           /* (past end_w: never handed over) */
        } else
            lp_ring.valid = (int32_t)(lp_ring.w - end_w) > 0 ? lp_ring.w - end_w : 0;
    }
    return id;
}

static int lp_fresh(const struct looper_state *s, unsigned j) { return s->fresh[j >> 3] >> (j & 7) & 1; }

/* Frame f of the take: in the old pass (a chunk the overdub replaced) or as it is now. */
static int16_t *lp_frame(const struct looper_state *s, uint32_t f, int old)
{
    const struct pool_sample *d = &pool.s[s->id];
    unsigned per = pool_per(2), j;
    f += d->first, j = f / per;
    return (int16_t *)(pool.base + (uint32_t)(old && lp_fresh(s, j) ? s->old[j] : d->chunk[j]) * POOL_CHUNK) + f % per * 2;
}

/* Fill what waits from the old chunks, up to n frames. */
static void lp_copy(struct looper_state *s, uint32_t n)
{
    while (s->ncp && n) {
        const struct pool_sample *d = &pool.s[s->id];
        uint32_t j = s->cp[0].j, k = s->cp[0].to - s->cp[0].from;
        k = k < n ? k : n;
        memcpy(pool.base + (uint32_t)d->chunk[j] * POOL_CHUNK + s->cp[0].from * 4,
               pool.base + (uint32_t)s->old[j] * POOL_CHUNK + s->cp[0].from * 4, k * 4);
        s->cp[0].from += k, n -= k;
        if (s->cp[0].from >= s->cp[0].to)
            s->cp[0] = s->cp[1], s->ncp--;
    }
}

/* The last layer kept for good: its old chunks back to the pool. */
static void lp_layer_keep(struct looper_state *s)
{
    unsigned j;
    if (s->id >= 0 && pool.s[s->id].name[0])
        lp_copy(s, ~0u);
    s->ncp = 0;
    for (j = 0; s->layer && j < POOL_MAXCH; j++)
        if (lp_fresh(s, j))
            pool.freel[pool.nfree++] = s->old[j];
    memset(s->fresh, 0, sizeof s->fresh), s->layer = 0;
}

/* The chunk of frame f fresh for the overdub (the old one kept); 0: the pool has none. */
static int lp_cow(struct looper_state *s, uint32_t f)
{
    struct pool_sample *d = &pool.s[s->id];
    unsigned per = pool_per(2), j = (f + d->first) / per, at = (f + d->first) % per;
    if (lp_fresh(s, j))
        return 1;
    if (!pool.nfree)
        return 0;
    s->fresh[j >> 3] |= (uint8_t)(1u << (j & 7)), s->layer = 1;
    s->old[j] = d->chunk[j], d->chunk[j] = pool.freel[--pool.nfree];
    if (f == s->dub_start && at && s->ncp < 2)  /* the first chunk: before the overdub, as it was */
        s->cp[s->ncp].j = (uint16_t)j, s->cp[s->ncp].from = 0, s->cp[s->ncp].to = at, s->ncp++;
    return 1;
}

/* The overdub ends before the next frame f: the rest of its last chunk as it was (up to where
 * it began, if that is in the same chunk), unless it went all the way round. */
static void lp_dub_end(struct looper_state *s, uint32_t f)
{
    const struct pool_sample *d = &pool.s[s->id];
    unsigned per = pool_per(2), j = (f + d->first) / per, at = (f + d->first) % per, to = per;
    unsigned j0 = (s->dub_start + d->first) / per, at0 = (s->dub_start + d->first) % per;
    if (f >= lp_len(s))
        return;
    if (s->dub_n >= lp_len(s) || !lp_fresh(s, j) || s->ncp >= 2)
        return;
    if (j == j0 && at0 > at)
        to = at0;
    if (at < to)
        s->cp[s->ncp].j = (uint16_t)j, s->cp[s->ncp].from = at, s->cp[s->ncp].to = to, s->ncp++;
}

/* length: x1/2 a view of the first half; x2, x4 the take made longer (filled in render). */
static void lp_length(struct looper_state *s, unsigned m)
{
    struct pool_sample *d;
    unsigned per = pool_per(2), need, j;
    if (s->id < 0 || s->mult || (s->st != LP_PLAY && s->st != LP_DUB))
        return;
    s->half = m == 0;
    if (s->pos >= lp_len(s))
        s->pos %= lp_len(s);
    if (m < 2)
        return;
    d = &pool.s[s->id];
    if (s->st == LP_DUB)                    /* (an overdub ends first: the copy is of the loop) */
        s->st = LP_PLAY, lp_dub_end(s, s->pos);
    lp_layer_keep(s);
    need = (d->first + d->frames * (m == 2 ? 2 : 4) + per - 1) / per;
    if (need > POOL_MAXCH || need - d->nchunks > pool.nfree || (uint64_t)d->frames * (m == 2 ? 2 : 4) > 0xFFFFFFFFu) {
        snprintf(status, sizeof status, "looper: the pool is full");
        return;
    }
    for (j = d->nchunks; j < need; j++)
        d->chunk[j] = pool.freel[--pool.nfree];
    d->nchunks = (uint16_t)need;
    s->mult = m == 2 ? 2 : 4, s->grow_at = d->frames, d->saved = 0;
}

/* A double being filled: the next frames from the loop, then the take that long. */
static void lp_grow(struct looper_state *s, unsigned t)
{
    struct pool_sample *d = &pool.s[s->id];
    uint32_t to = d->frames * s->mult, n = LP_COPY, per = pool_per(2);
    while (n && s->grow_at < to) {          /* in runs that stay inside a chunk at both ends (a
                                             * frame at a time was 0.7 ms a block: late blocks) */
        uint32_t src = s->grow_at % d->frames, k = n;
        uint32_t ks = per - (src + d->first) % per, kd = per - (s->grow_at + d->first) % per;
        k = k < ks ? k : ks, k = k < kd ? k : kd;
        k = k < to - s->grow_at ? k : to - s->grow_at;
        k = k < d->frames - src ? k : d->frames - src;
        memcpy(pool_at(d, s->grow_at), pool_at(d, src), k * 4);
        s->grow_at += k, n -= k;
    }
    if (s->grow_at < to)
        return;
    d->bars = (uint16_t)(d->bars * s->mult), d->frames = to, s->mult = 0;
    tracks[t].slots_[S_ENGINE].value[4] = 1, tracks[t].slots_[S_ENGINE].value[6] = d->bars;
    track_changed(t);                       /* (the take is the state's) */
    snprintf(status, sizeof status, "T%u longer: %.1fs, x1/2 back", t + 1, d->frames / 48000.0f);
}

/* "This take is n bars" (the user, 2026-11-15: a free take sets the loop's length, not the
 * tempo; an optional bar count sets the tempo from it). The tempo so the whole take is n bars,
 * and the take on the bars from now; 0 makes it free again. The same count again (a state, a
 * song loaded) changes nothing. */
static void lp_tempo_from(struct looper_state *s, unsigned n)
{
    struct pool_sample *d;
    unsigned t = (unsigned)(trk - tracks), meter = host_time.meter ? host_time.meter : 4;
    float bpm;
    if (s->id < 0 || s->mult || n == pool.s[s->id].bars)
        return;
    d = &pool.s[s->id];
    if (!n) {
        d->bars = 0, s->bars_on = 0, song_dirty = 1;
        snprintf(status, sizeof status, "T%u free: loops, not on bars", t + 1);
        return;
    }
    /* a bar in quarter notes (an eighth-note meter: halves), the tempo in quarters a minute */
    bpm = 60.0f * 48000.0f * (float)n * (float)meter * (host_time.unit == 8 ? 0.5f : 1.0f) / (float)d->frames;
    if (clk.source != CLK_INT)
        snprintf(status, sizeof status, "T%u bars: the clock is %s's", t + 1, clock_name[clk.source]);
    else if (bpm < 30 || bpm > 300)
        snprintf(status, sizeof status, "T%u %u bars: %.0f BPM, out of range", t + 1, n, bpm);
    else if ((loops_on() & ~(1u << t)) == 0 || tempo_try()) {   /* (its own lock: the count says) */
        set_tempo(bpm);
        d->bars = (uint16_t)n, s->bars_on = 1, s->bars = n, s->launched = clk.running, s->bar = 0;
        song_dirty = 1;
        snprintf(status, sizeof status, "T%u %u bar%s: tempo %.1f", t + 1, n, n == 1 ? "" : "s", bpm);
        return;
    }
    trk->slots_[S_ENGINE].value[6] = d->bars;   /* (refused: the knob shows the take as it is) */
}

static int looper_create(void *mem, const struct mod_host *h)
{
    struct looper_state *s = mem;
    (void)h;
    s->id = -1, s->restart = s->to = -1, s->in = s->fb = 1, s->keep = 2, s->speed = 2;
    return 1;
}
static void looper_set(void *mem, unsigned i, float v)
{
    struct looper_state *s = mem;
    unsigned n = (unsigned)(v + 0.5f);
    int id;
    if (i == 1)
        s->in = v / 100.0f;
    else if (i == 2)
        s->fb = v / 100.0f;
    else if (i == 3)
        s->keep = v;
    else if (i == 4)
        lp_length(s, n);
    else if (i == 6)
        lp_tempo_from(s, n);
    else if (i == 7 && n < 7)
        s->src = (uint8_t)n;
    else if (i == 8)
        s->lvl = (uint8_t)(n < 7 ? n : 0);
    else if (i == 5 && n < 4) {
        s->speed = (uint8_t)n, s->frac = 0;
        if (n != 2 && s->st == LP_DUB && s->id >= 0)   /* (overdubs at x1 only) */
            s->st = LP_PLAY, lp_dub_end(s, s->pos);
    }
    if (i)
        return;
    if (n && pool_by_num(n - 1) < 0)        /* not in RAM: from the disk (loopdisk.h) */
        loops_fetch(trk, n);
    id = n ? pool_by_num(n - 1) : -1;
    if (id == s->id && id >= 0 && (s->st == LP_PLAY || s->st == LP_DUB))
        return;                             /* its own take, set again: it plays on */
    lp_layer_keep(s);                       /* (another take: the last one's layer stays) */
    s->id = id, s->missing = n && id < 0, s->said = 0, s->half = 0, s->mult = 0;
    s->st = id >= 0 ? LP_PLAY : LP_EMPTY, s->pos = 0, s->bar = 0;
    s->bars_on = id >= 0 && pool.s[id].bars;
    s->launched = s->bars_on;
    trk->slots_[S_ENGINE].value[6] = id >= 0 ? pool.s[id].bars : 0;
}
static const char *looper_label(unsigned i, float v)
{
    unsigned n = (unsigned)(v + 0.5f);
    static char b[4];
    if (i == 6 && n)                        /* (a whole count, not "2.00") */
        return snprintf(b, sizeof b, "%u", n), b;
    if (i == 7)
        return n < 7 ? lp_froms[n] : 0;
    if (i == 8) {
        static char lv[8];
        if (!n || n > 6)
            return "REC";
        return snprintf(lv, sizeof lv, "-%u dB", 54 - 6 * n), lv;
    }
    return i == 4 ? (n < 4 ? lp_lengths[n] : 0) : i == 5 ? (n < 4 ? lp_speeds[n] : 0) : i == 6 ? "free"
           : loop_label(i, v);
}
/* The stage's box (six letters): the state, loudly, as a record arm must be (docs/CUJ.md, 5). */
static const char *looper_box(const struct slot *sl)
{
    const struct looper_state *s = sl->mem;
    return s->st == LP_ARMED ? "arm" : s->st == LP_REC || s->st == LP_ENDING ? "REC" : s->st == LP_DUB ? "DUB"
           : s->st == LP_PLAY ? "play" : s->missing ? "loop?" : "looper";
}
static void looper_note(void *mem, unsigned n, unsigned v) { (void)mem, (void)n, (void)v; }
static void looper_note_off(void *mem, unsigned n) { (void)mem, (void)n; }

/* A take made (id): it plays from pos, heard from frame `from` of this block; the slot names
 * it, so the song does. */
static void looper_keep(struct looper_state *s, int id, uint32_t pos, int from)
{
    struct pool_sample *d = &pool.s[id];
    unsigned t = (unsigned)(trk - tracks);
    s->id = id;
    d->bars = s->bars_on ? (uint16_t)s->bars : 0;
    s->st = LP_PLAY, s->pos = pos % d->frames, s->bar = 0, s->from = from, s->half = 0, s->mult = 0;
    trk->slots_[S_ENGINE].value[4] = 1, trk->slots_[S_ENGINE].value[6] = d->bars;
    trk->slots_[S_ENGINE].value[0] = (float)(d->num + 1);
    song_dirty = 1, track_changed((unsigned)(trk - tracks));    /* a take: the state's, kept by KEEP */
    lp_reclaim(0);                          /* room for the next take */
    if (s->bars_on)
        snprintf(status, sizeof status, "T%u PLAY %s %u bar%s, REC dubs", t + 1, d->name, s->bars, s->bars == 1 ? "" : "s");
    else
        snprintf(status, sizeof status, "T%u PLAY %s %.1fs, REC dubs", t + 1, d->name, d->frames / 48000.0f);
    if (lp_freed[0])                        /* (the oldest takes went for it: said, in the 40) */
        snprintf(status, sizeof status, "T%u PLAY %s; freed %s", t + 1, d->name, lp_freed), lp_freed[0] = 0;
}

/* An overdub from here: a new layer, the last kept for good. */
static void lp_dub_start(struct looper_state *s)
{
    lp_layer_keep(s);
    pool.s[s->id].saved = 0;                /* (the disk's copy is the take before it) */
    s->dub_armed = 0, s->st = LP_DUB, s->dub_start = s->pos, s->dub_n = 0;
}

/* The take from the ring, a to e (counted as written), or as much of its end as the ring holds;
 * nothing there: empty again. Ended by REC, it dubs on at once, as a classic looper does (the
 * user, 2026-11-23): REC goes record, dub, play, dub. KEEP + REC's take (lp_retro) just plays. */
static void lp_end(struct looper_state *s, uint32_t e, int from)
{
    uint32_t n = e - s->a, have = lp_ring.valid - (lp_ring.w - e);
    int id;
    if (lp_ring.w - e > lp_ring.valid)
        have = 0;
    if (n > have)                           /* longer than the ring: its last 30 s, free */
        n = have, s->bars_on = 0;
    if ((id = lp_take(e - n, n)) < 0) {
        s->st = LP_EMPTY, s->id = -1;
        snprintf(status, sizeof status, id == -2 ? "T%u looper: the pool is full" : "T%u looper: nothing kept",
                 (unsigned)(trk - tracks) + 1);
        return;
    }
    looper_keep(s, id, 0, from);
    if (s->speed != 2)                      /* (overdubs at x1 only) */
        return;
    lp_dub_start(s);
    if (!strstr(status, "freed")) {
        const struct pool_sample *d = &pool.s[id];
        unsigned t = (unsigned)(trk - tracks) + 1;
        if (s->bars_on)
            snprintf(status, sizeof status, "T%u DUB %s %u bar%s, REC: play", t, d->name, s->bars, s->bars == 1 ? "" : "s");
        else
            snprintf(status, sizeof status, "T%u DUB %s %.1fs, REC: play", t, d->name, d->frames / 48000.0f);
    }
}

/* Frames n of the loop from pos into l, r (added), and in an overdub the input written back
 * over the old pass at feedback. */
static void looper_span(struct looper_state *s, float *l, float *r, const float *il, const float *ir, unsigned n)
{
    const struct pool_sample *d = &pool.s[s->id];
    float ol[BLOCK_FRAMES], orr[BLOCK_FRAMES];
    unsigned i;
    float kq = 32767.0f / d->scale, kf = d->scale / 32767.0f;
    unsigned per = pool_per(2);
    while (n) {
        uint32_t len = lp_len(s);
        unsigned k = len - s->pos < n ? len - s->pos : n;
        if (s->st == LP_DUB)                /* a frame at a time: its chunk fresh, the old pass read */
            for (i = 0; i < k; i++) {
                uint32_t f = s->pos + i;
                const int16_t *o;
                int16_t *w;
                float a, b;
                if ((!i || !((f + d->first) % per)) && !lp_cow(s, f)) {
                    s->st = LP_PLAY, lp_dub_end(s, f);
                    snprintf(status, sizeof status, "T%u PLAY: the pool is full", (unsigned)(trk - tracks) + 1);
                    pool_read(s->id, f, k - i, ol + i, orr + i);
                    for (; i < k; i++)
                        l[i] += ol[i], r[i] += orr[i];
                    break;
                }
                o = lp_frame(s, f, s->dub_n < len);
                a = o[0] * kf, b = o[1] * kf;
                l[i] += a * lp_seam(f, len), r[i] += b * lp_seam(f, len);
                w = lp_frame(s, f, 0);
                w[0] = pool_q(a * s->fb + il[i], kq), w[1] = pool_q(b * s->fb + ir[i], kq);
                s->dub_n++;
            }
        else {
            pool_read(s->id, s->pos, k, ol, orr);
            if (s->pos < LP_SEAM || s->pos + k > len - LP_SEAM)
                for (i = 0; i < k; i++)
                    ol[i] *= lp_seam(s->pos + i, len), orr[i] *= lp_seam(s->pos + i, len);
            for (i = 0; i < k; i++)
                l[i] += ol[i], r[i] += orr[i];
        }
        s->pos += k, l += k, r += k, il += k, ir += k, n -= k;
        if (s->pos >= len)
            s->pos = 0;
    }
}

/* Off x1: frames n read at the speed, between frames by a straight line (reverse: backwards). */
static void lp_span_rate(struct looper_state *s, float *l, float *r, unsigned n)
{
    const struct pool_sample *d = &pool.s[s->id];
    uint32_t len = lp_len(s);
    float kf = d->scale / 32767.0f, step = s->speed == 1 ? 0.5f : s->speed == 3 ? 2.0f : 1.0f;
    int back = s->speed == 0;
    unsigned i;
    if (s->pos >= len)
        s->pos %= len;
    for (i = 0; i < n; i++) {
        uint32_t q = back ? (s->pos ? s->pos - 1 : len - 1) : (s->pos + 1 < len ? s->pos + 1 : 0);
        const int16_t *a = lp_frame(s, s->pos, 0), *b = lp_frame(s, q, 0);
        float g = kf * lp_seam(s->pos, len);
        l[i] += (a[0] + s->frac * (b[0] - a[0])) * g;
        r[i] += (a[1] + s->frac * (b[1] - a[1])) * g;
        for (s->frac += step; s->frac >= 1.0f; s->frac -= 1.0f)
            s->pos = back ? (s->pos ? s->pos - 1 : len - 1) : (s->pos + 1 < len ? s->pos + 1 : 0);
    }
}

static void looper_render(void *mem, float *l, float *r, unsigned n)
{
    struct looper_state *s = mem;
    float il[BLOCK_FRAMES], ir[BLOCK_FRAMES];
    unsigned i, f = s->from > 0 && (unsigned)s->from < n ? (unsigned)s->from : 0;
    float hear = s->src ? 0.0f : s->in;     /* (a track or the set is heard already) */
    lp_source(s->src, (unsigned)(trk - tracks), il, ir, n);
    for (i = 0; i < n; i++)
        l[i] = il[i] * hear, r[i] = ir[i] * hear;
    s->from = 0;
    if (s->id < 0 || (s->st != LP_PLAY && s->st != LP_DUB) || !pool.s[s->id].frames)
        return;
    lp_copy(s, LP_COPY);                    /* a layer's unwritten parts, before they are heard */
    if (s->mult)
        lp_grow(s, (unsigned)(trk - tracks));
    if (s->restart >= (int)f && (unsigned)s->restart < n) {    /* on its bar: from the start again */
        if (s->speed != 2)
            lp_span_rate(s, l + f, r + f, (unsigned)s->restart - f);
        else
            looper_span(s, l + f, r + f, il + f, ir + f, (unsigned)s->restart - f);
        s->pos = s->to >= 0 ? (uint32_t)s->to : s->speed ? 0 : lp_len(s) - 1, s->frac = 0, f = (unsigned)s->restart;
    }
    if (s->speed != 2)
        lp_span_rate(s, l + f, r + f, n - f);
    else
        looper_span(s, l + f, r + f, il + f, ir + f, n - f);
}

/* For the tempo's lock (bounce.h): the take, while one plays on the bars; else -1 */
static int looper_on_bars(const struct slot *e)
{
    const struct looper_state *s = e->mem;
    return s->id >= 0 && s->bars_on && pool.s[s->id].bars && (s->st == LP_PLAY || s->st == LP_DUB) ? s->id : -1;
}
/* The take fits its bars at the tempo now: it restarts on them (else, the tempo unlocked and
 * moved, it plays round at its own length, as a loop does, till it fits again) */
static int lp_fits(const struct looper_state *s)
{
    const struct pool_sample *d = &pool.s[s->id];
    return fabsf((float)d->frames / ((float)d->bars * (float)bar_frames_now()) - 1) < LOOP_SYNC_TOL;
}

/* The bars between restarts: x1/2 spans twice the take's, x2 half (one bar: every bar). */
static unsigned lp_period(const struct looper_state *s)
{
    unsigned b = lp_bars(s);
    return s->speed == 1 ? 2 * b : s->speed == 3 && b > 1 ? b / 2 : b;
}

/* Before track t renders (its own trk): the take's start, bars and end on this block's bar
 * tick, or a free one's end at the block's start; a loop on bars restarts on them. */
static void looper_pre(unsigned t, int bar_at)
{
    struct slot *e = &tracks[t].slots_[S_ENGINE];
    struct looper_state *s;
    if (e->desc != &looper_desc || !e->mem)
        return;
    s = e->mem;
    s->restart = -1, s->to = -1;
    if (s->missing && !s->said) {
        s->said = 1;
        snprintf(status, sizeof status, "T%u: loop missing (audio gone)", t + 1);
    }
    if (s->st == LP_REC && lp_ring.w - s->a > lp_longest())
        s->st = LP_ENDING, s->bars_on = 0;  /* the ring's length: the longest take */
    if (s->st == LP_ENDING && !s->bars_on) {
        lp_end(s, lp_ring.w0, 0);
        return;
    }
    if (clk.running && !s->ran && s->bars_on && s->st == LP_PLAY && s->id >= 0)
        s->launched = 2;                    /* the clock started: from the take's start on bar 1 */
    s->ran = clk.running;
    if (s->launched == 2) {                 /* the clock started: on its first bar line, where the
                                             * song's bar number puts it (bar 1: its start) */
        unsigned per = lp_period(s), bt = beat_ticks() * (host_time.meter ? host_time.meter : 4);
        uint32_t o, len = lp_len(s);
        if (bar_at < 0 || !per)
            return;
        s->launched = 0, s->bar = (clk.pos - 1) / bt % per, s->frac = 0;
        o = s->bar * bar_frames_now();
        o = s->speed == 1 ? o / 2 : s->speed == 3 ? 2 * o : o;
        if (o >= len)
            o = 0;
        s->restart = bar_at, s->to = (int32_t)(s->speed ? o : len - 1 - o);
        return;
    }
    if (s->launched && clk.running && s->st == LP_PLAY && s->id >= 0) {
        /* A take on the bars set while running (a state or scene, on the grid): on a bar line,
         * it starts there, heard from it; between them, where it would be had it started on
         * the last one. Either way its bars count from there, so it restarts on its own. */
        uint32_t o = lp_ring.w0 - lp_ring.bar_w, len = lp_len(s);
        s->launched = 0, s->bar = 0, s->frac = 0;
        if (bar_at >= 0)
            s->pos = s->speed ? 0 : len - 1, s->from = bar_at;
        else {
            o = s->speed == 1 ? o / 2 : s->speed == 3 ? 2 * o : o;
            s->pos = o >= len ? 0 : s->speed ? o : len - 1 - o;
        }
        return;
    }
    s->launched = 0;
    if (s->st == LP_ARMED && s->lvl) {      /* `start` at a level: nothing till the input crosses it */
        uint32_t hit, a, bf = bar_frames_now(), first = lp_ring.w - lp_ring.valid;
        if (lp_ring.hit < 0)
            return;
        hit = lp_ring.w0 + (uint32_t)lp_ring.hit;
        s->bars_on = clk.running, s->bars = 0;
        if (s->bars_on && bar_at >= 0 && lp_ring.w0 + (uint32_t)bar_at <= hit)
            ;                               /* this block's bar line, before it: the take starts there, below */
        else {
            if (!s->bars_on)                /* stopped: 10 ms before the sound */
                a = hit - first > LP_PRE ? hit - LP_PRE : first;
            else {                          /* running: the bar line before it (bar_at, if any, is after) */
                a = bar_at >= 0 ? lp_ring.bar_w - bf : lp_ring.bar_w;
                while (a + bf <= hit)       /* (a clock just started: its first bar line) */
                    a += bf;
            }
            s->a = a, s->st = LP_REC;
            snprintf(status, sizeof status, "T%u: sound  REC: the end", t + 1);
        }
    }
    if (bar_at < 0 || !clk.running)
        return;
    if (s->st == LP_ARMED) {
        s->a = lp_ring.w0 + (uint32_t)bar_at, s->bars = 0, s->st = LP_REC;
        snprintf(status, sizeof status, "T%u on the bar  REC: the end", t + 1);   /* (fits the lab row: 34) */
    } else if (s->st == LP_REC || s->st == LP_ENDING) {
        s->bars++;
        if (s->st == LP_ENDING)
            lp_end(s, lp_ring.w0 + (uint32_t)bar_at, bar_at);
    } else if ((s->st == LP_PLAY || s->st == LP_DUB) && s->bars_on && s->id >= 0 && lp_bars(s)
             && ++s->bar % lp_period(s) == 0 && lp_fits(s))
        s->restart = bar_at;
}

/* KEEP + REC: the last `keep` bars, after the fact. Running, they end on the last bar
 * line and play on in phase; stopped, they end now and play from their start. */
static void lp_retro(struct looper_state *s)
{
    unsigned t = (unsigned)(trk - tracks), bars = (unsigned)(s->keep + 0.5f);
    uint32_t bf = bar_frames_now(), e = clk.running ? lp_ring.bar_w : lp_ring.w, n;
    uint32_t have = lp_ring.w - e > lp_ring.valid ? 0 : lp_ring.valid - (lp_ring.w - e);
    int id = -1;
    s->bars_on = clk.running;
    if (s->bars_on) {
        while (bars && bars * bf > have)
            bars--;
        n = bars * bf;
    } else
        n = bars * bf > have ? have : bars * bf;
    if (n < 4800 || (id = lp_take(e - n, n)) < 0) {
        s->st = LP_EMPTY, s->id = -1;
        snprintf(status, sizeof status, n >= 4800 && id == -2 ? "T%u looper: the pool is full"
                                                               : "T%u looper: nothing to keep yet", t + 1);
        return;
    }
    s->bars = bars;
    looper_keep(s, id, s->bars_on ? lp_ring.w - e : 0, 0);
}

/* The last overdub taken back (1: there was one). */
static int lp_undo_layer(struct looper_state *s)
{
    unsigned j;
    if (!s->layer || s->id < 0 || !pool.s[s->id].name[0])
        return 0;
    s->st = LP_PLAY, s->ncp = 0, pool.s[s->id].saved = 0;
    for (j = 0; j < POOL_MAXCH; j++)
        if (lp_fresh(s, j)) {
            pool.freel[pool.nfree++] = pool.s[s->id].chunk[j];
            pool.s[s->id].chunk[j] = s->old[j];
        }
    memset(s->fresh, 0, sizeof s->fresh), s->layer = 0;
    return 1;
}

/* Where it is, as the record seam says it (a take being made, or a layer to take back). */
static int lp_state(const struct looper_state *s)
{
    int st = s->st == LP_ARMED || s->dub_armed ? MOD_RS_ARMED
           : s->st == LP_REC || s->st == LP_ENDING ? MOD_RS_RECORDING
           : s->st == LP_DUB ? MOD_RS_DUBBING : MOD_RS_IDLE;
    return st | (s->layer ? MOD_RS_TAKE : 0);
}

/* The record seam (PLAN 2.4, phase 7): Shuttle's REC, its grid, KEEP + REC and BACK reach the
 * looper as they reach seq; Shuttle owns the status line. Empty: a take, on the bars while
 * the clock runs (it starts on the next bar line itself and ends on the one after END: whole
 * bars), free while stopped (from START or ARM, at once, to END). Playing: START overdubs (at
 * x1), ARM waits for Shuttle's START on its grid (stopped: at once). RESTORE: a take being made called off, else the last
 * overdub taken back (one running ends first). KEEP_LAST: the last `keep` bars, after the fact. */
static int looper_record(void *mem, unsigned verb)
{
    struct looper_state *s = mem;
    if (verb == MOD_REC_STATE)
        return lp_state(s);
    if (lp_ring.id < 0 && !lp_ring_make()) {
        snprintf(status, sizeof status, "looper: no room in the pool");
        return lp_state(s);
    }
    switch (verb) {
    case MOD_REC_ARM:
    case MOD_REC_START:
        if (s->st == LP_EMPTY) {
            s->bars = 0, s->missing = 0, s->id = -1;
            s->bars_on = clk.running;       /* running: on the bars; stopped: free, now */
            s->st = s->bars_on || s->lvl ? LP_ARMED : LP_REC, s->a = lp_ring.w;    /* (a level: it waits) */
        } else if (s->st != LP_PLAY)
            break;
        else if (s->speed != 2)             /* (Shuttle leaves the status line to this) */
            snprintf(status, sizeof status, "looper: overdubs at speed x1 only");
        else if (s->mult)
            snprintf(status, sizeof status, "looper: longer in a moment");
        else if (verb == MOD_REC_ARM && clk.running)
            s->dub_armed = 1;
        else
            lp_dub_start(s);
        break;
    case MOD_REC_END:
        s->dub_armed = 0;
        if (s->st == LP_ARMED)
            s->st = LP_EMPTY;
        else if (s->st == LP_REC)
            s->st = LP_ENDING;
        else if (s->st == LP_DUB)
            s->st = LP_PLAY, lp_dub_end(s, s->pos);
        break;
    case MOD_REC_KEEP_LAST:
        if (s->st == LP_EMPTY || s->st == LP_PLAY)
            lp_retro(s);
        break;
    case MOD_REC_RESTORE:
        if (s->dub_armed)
            s->dub_armed = 0;
        else if (s->st >= LP_ARMED && s->st <= LP_ENDING)
            s->st = LP_EMPTY, s->id = -1;
        else {                              /* dubbing: it ends, then goes */
            if (s->st == LP_DUB)
                s->st = LP_PLAY, lp_dub_end(s, s->pos);
            lp_undo_layer(s);
        }
        break;
    }
    return lp_state(s);
}

/* Track t has a loop to record over (a dub or a replace), not a first take to make: the looper
 * holding a take; a notes recorder with its length set, or seq with a step that isn't a rest */
static int rec_has_loop(unsigned t)
{
    int k = rec_k(t);
    const struct slot *sl;
    unsigned i;
    if (k < 0)
        return 0;
    sl = &tracks[t].slots_[k];
    if (k == S_ENGINE)
        return sl->desc->record != looper_record || ((const struct looper_state *)sl->mem)->st >= LP_PLAY;
    if (rec_param(t, "length", 0) > 0.5f)
        return 1;
    if (!strcmp(sl->desc->name, "seq"))
        for (i = 0; i < SEQ_MAX; i++)
            if (seq_kind((unsigned)mod_round(sl->value[SEQ_STEP + i])))
                return 1;
    return 0;
}

/* Track t's looper armed to start at a level: the level (1-6), else 0 (the REC action says so) */
static unsigned looper_waits(unsigned t)
{
    const struct slot *e = &tracks[t].slots_[S_ENGINE];
    const struct looper_state *s = e->mem;
    return e->desc == &looper_desc && s && s->st == LP_ARMED ? s->lvl : 0;
}

/* The knobs: what is turned while playing first; the take (a bump would change it) after. */
static const uint8_t lp_page_map[3 * 4] = { 4, 5, 2, 3, 0, 1, 6, 7, 8, MOD_PAGE_NONE, MOD_PAGE_NONE, MOD_PAGE_NONE };
static const char *const lp_page_names[3] = { "loop", "take", "start" };

static const struct mod_desc looper_desc = {
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_ENGINE, .name = "looper", .author = "elz_1",
    .licence = "MIT", .state_size = sizeof(struct looper_state), .nparams = 9, .params = looper_params,
    .create = looper_create, .set_param = looper_set, .note_on = looper_note, .note_off = looper_note_off,
    .render = looper_render, .label = looper_label, .status = 1,
    .flags = MOD_F_REC_AUDIO, .record = looper_record,
    .npages = 3, .page_map = lp_page_map, .page_names = lp_page_names,
};
