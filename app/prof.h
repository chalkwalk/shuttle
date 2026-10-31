/* prof: the headroom profile (the user, 2026-11-12: "fluid UI and unbroken audio ... can we make
 * some performance profiling?"). Every block, not only the late ones: how long the audio part
 * took, by the bar's 16th and by blocks since the last block with note-ons (a downbeat's chords:
 * is the cost their onset, or the voices they leave sounding?), each track's share too, the 16 dearest blocks with each track's time
 * and its note-ons, and how long a control took to reach the panel. Counts only grow (from
 * start-up), so tools/profile.py reads it before and after a run, with the lab's peek, and takes
 * the difference: nothing is written. A few adds a block; the dearest list only when a block
 * beats its cheapest. Included once, from main.c, after cost.h. */
#ifndef SHUTTLE_PROF_H
#define SHUTTLE_PROF_H

#define PROF_MAGIC      0x464F5250u         /* "PROF" */
#define PROF_STEPS      (PEAK_STEPS + 1)    /* the bar's 16ths, then "stopped" */
#define PROF_BINS       20                  /* audio time in 20ths of a block: the last, a whole one or more */
#define PROF_K          16                  /* blocks since the last with note-ons: 0-15 (later: not counted) */
#define PROF_TOP        16
#define PROF_UBINS      10                  /* control to panel: under 2, 5, 10, 20, 50, 100, 200, 500, 1000 ms, more */
#define PROF_UTOP       8

struct prof_top {
    uint32_t blk, pos, audio;               /* when (blocks from start-up), the song's tick, cycles */
    uint32_t ons;                           /* note-ons to engines in it, 6 bits a track (T1 lowest) */
    uint32_t trk[NTRACKS];                  /* each track's cycles */
    uint32_t running;
    uint32_t part[4];                       /* outside the tracks: before them (clock, MIDI, the
                                             * grid), the sends, the master, the rest (out, governor) */
};
static uint32_t prof_at[4], prof_t0;                 /* this pass: the tracks begin, end; the sends, the master end */
/* A slow control: when, where, how long, the CPU % then; and the passes it waited: in all, with
 * too little room to make the view, with a piece left out for its cost, not drawing (between
 * rounds), and the pieces drawn meanwhile (bits of show()'s codes), the view's need then (cycles). */
struct prof_utop { uint32_t blk, pos, us, pct, passes, noroom, skipped, idle, drew, vneed, wid, wcost, wleft; };
static uint32_t pu_passes, pu_noroom, pu_skipped, pu_idle, pu_drew;   /* the control waiting now */
static void prof_ui_start(void) { pu_passes = pu_noroom = pu_skipped = pu_idle = pu_drew = 0, sc_wait_id = sc_wait_cost = sc_wait_left = 0; }

static struct {
    uint32_t magic, version, blocks, playing;
    uint32_t hist[PROF_STEPS][PROF_BINS];   /* blocks by step and audio time */
    uint32_t smax[PROF_STEPS], ssum[PROF_STEPS];    /* each step's longest (cycles), its sum (thousandths of a block) */
    uint32_t kn[2][PROF_K], ksum[2][PROF_K], kmax[2][PROF_K];   /* [0] after a downbeat's note-ons, [1] others' */
    uint32_t ons_sum[2][PROF_K];            /* note-ons to engines in the block that began it */
    uint32_t ktrk[2][PROF_K][NTRACKS];      /* each track's share, thousandths of a block, summed */
    uint32_t ntop;
    struct prof_top top[PROF_TOP];
    uint32_t uhist[PROF_UBINS], nutop;
    struct prof_utop utop[PROF_UTOP];
    uint32_t launch_max[NTRACKS], launch_n[NTRACKS];   /* a state or scene put in at the grid: each track's dearest (cycles) */
    uint32_t launch_sets[NTRACKS];          /* the values it set (that changed), at the dearest */
    uint32_t launch_part[NTRACKS][4];       /* and its parts: before scene_go, the store, the recall, the rest */
} prof = { PROF_MAGIC, 5, 0, 0 };

/* A state or scene put in at the grid on track t took c cycles (in the audio part). */
static void prof_launch(unsigned t, uint32_t c)
{
    prof.launch_n[t]++;
    if (c > prof.launch_max[t])
        prof.launch_max[t] = c, prof.launch_sets[t] = recall_sets,
        prof.launch_part[t][0] = sg_part[0] - (TSCL - c), prof.launch_part[t][1] = sg_part[1] - sg_part[0],
        prof.launch_part[t][2] = sg_part[2] - sg_part[1], prof.launch_part[t][3] = sg_part[3] - sg_part[2];
}

/* After the audio part: a its cycles. */
static void prof_block(uint32_t a)
{
    static unsigned k = PROF_K, kd, kons;    /* blocks since note-ons; were they a downbeat's; how many */
    static uint32_t top_min;                /* the cheapest of the dearest, once the list is full */
    unsigned st = PEAK_STEPS, b = (unsigned)((uint64_t)a * PROF_BINS / BLOCK_CYCLES), t, ons = 0;
    uint32_t pm = (uint32_t)((uint64_t)a * 1000 / BLOCK_CYCLES);
    prof.blocks++;
    if (host_time.running)
        st = peak_step(host_time.pos), prof.playing++;
    if (b >= PROF_BINS)
        b = PROF_BINS - 1;
    prof.hist[st][b]++, prof.ssum[st] += pm;
    if (a > prof.smax[st])
        prof.smax[st] = a;
    for (t = 0; t < NTRACKS; t++)
        ons += prof_ons[t];
    if (ons)                                /* note-ons here: the count starts again */
        k = 0, kd = st != 0, kons = ons;
    else if (k < PROF_K)
        k++;
    if (st < PEAK_STEPS && k < PROF_K) {    /* (playing; long after any note-on: not counted) */
        unsigned kk = k < PROF_K ? k : PROF_K - 1;
        prof.kn[kd][kk]++, prof.ksum[kd][kk] += pm, prof.ons_sum[kd][kk] += kons;
        if (a > prof.kmax[kd][kk])
            prof.kmax[kd][kk] = a;
        for (t = 0; t < NTRACKS; t++)
            prof.ktrk[kd][kk][t] += (uint32_t)((uint64_t)tcyc[t] * 1000 / BLOCK_CYCLES);
    }
    if (prof.ntop < PROF_TOP || a > top_min) {
        unsigned i = prof.ntop < PROF_TOP ? prof.ntop++ : 0;
        struct prof_top *e;
        if (prof.ntop == PROF_TOP && i == 0)    /* full: the cheapest goes */
            for (t = 1; t < PROF_TOP; t++)
                if (prof.top[t].audio < prof.top[i].audio)
                    i = t;
        e = &prof.top[i];
        e->blk = blk_n, e->pos = host_time.pos, e->audio = a, e->running = host_time.running;
        e->part[0] = prof_at[0] - prof_t0, e->part[1] = prof_at[2] - prof_at[1];
        e->part[2] = prof_at[3] - prof_at[2], e->part[3] = a - (prof_at[3] - prof_t0);
        e->ons = 0;
        for (t = 0; t < NTRACKS; t++)
            e->trk[t] = tcyc[t], e->ons |= (uint32_t)(prof_ons[t] > 63 ? 63 : prof_ons[t]) << (6 * t);
        if (prof.ntop == PROF_TOP)
            for (top_min = prof.top[0].audio, t = 1; t < PROF_TOP; t++)
                if (prof.top[t].audio < top_min)
                    top_min = prof.top[t].audio;
    }
    memset(prof_ons, 0, sizeof prof_ons);
}

/* A control reached the panel after l cycles. */
static void prof_ui(uint32_t l)
{
    static const uint32_t edge_ms[PROF_UBINS - 1] = { 2, 5, 10, 20, 50, 100, 200, 500, 1000 };
    uint32_t us = l / (CYCLES_PER_MS / 1000);
    unsigned b = 0;
    while (b < PROF_UBINS - 1 && us >= edge_ms[b] * 1000)
        b++;
    prof.uhist[b]++;
    if (us >= 20000) {                      /* 20 ms or more: the slowest 8 kept */
        unsigned i = 0, j;
        struct prof_utop *e;
        if (prof.nutop < PROF_UTOP)
            i = prof.nutop++;
        else {
            for (j = 1; j < PROF_UTOP; j++)
                if (prof.utop[j].us < prof.utop[i].us)
                    i = j;
            if (prof.utop[i].us >= us)
                return;
        }
        e = &prof.utop[i];
        e->blk = blk_n, e->pos = host_time.pos, e->us = us, e->pct = block_pct;
        e->passes = pu_passes, e->noroom = pu_noroom, e->skipped = pu_skipped, e->idle = pu_idle;
        e->drew = pu_drew, e->vneed = view_need;
        e->wid = sc_wait_id, e->wcost = sc_wait_cost, e->wleft = sc_wait_left;
    }
}

#endif
