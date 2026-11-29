/* Shuttle (main.c), what a crash leaves: the set as text in RAM, a line at a time. Part of main.c, cut along its seams (the review 4.3,
 * 2026-11-11): included once, where it stood, so it sees main.c's statics and order;
 * not a separate unit. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_SNAPSHOT_H
#define SHUTTLE_SNAPSHOT_H

/* --- what a crash leaves (docs/PROTECTION.md) ---
 * The modules run from cached DDR and nothing can stop a wild write, so the plan is recovery: the
 * set kept as text in RAM, reloaded when Shuttle starts after a rescue. A line at a time between
 * blocks, as the whole takes too long for one gap. Two copies: one is being written when a crash
 * comes. A sum, as RAM can be what the crash hit. A copy is used once: if it brought the crash
 * back, the next start has the older one, then the last save. */
#define SNAP_MAGIC      0x534E4150u
#define SNAP_EVERY      8                   /* blocks a line: 10 ms */
#define SNAP_REST       3000                /* blocks between passes: 4 s */
#define SNAP_ROOM       55                  /* % of a block used: above it, no line (0.4 ms each) */
#define SNAP_CYCLES     (CYCLES_PER_MS / 2)  /* a line's time, with some over */
struct snap_copy {
    uint32_t magic, seq, len, sum;
    char text[SNAP_SLOT - 16];
};
typedef char snap_fits[CFG_MAX < SNAP_SLOT - 16 ? 1 : -1];
#ifdef _TMS320C6X
#define snap_flag       (*(volatile uint32_t *)SNAP_FLAG)
#define snap_mem        ((struct snap_copy *)(SNAP_FLAG + 0x1000u))
#else
static uint32_t snap_flag;
static struct snap_copy snap_mem[2];
#endif
static struct {
    unsigned w, line, n, wait, recovered, gen;
    uint32_t seq, sum, worst;               /* worst: cycles of the longest line */
} snap;

static uint32_t snap_sum(uint32_t h, const char *p, unsigned n)
{
    while (n--)
        h = (h ^ (uint8_t)*p++) * 16777619u;
    return h;
}

static uint32_t block_pct;                  /* how full the last block was */
#define LIM_CEILING     lim_ceiling         /* the output never passes this (the limiters' page) */
#define LIM_RELEASE     lim_release         /* back up: by its release */
static float lim_ceiling = 0.966f, lim_release = 0.0002f;
static float lim_gain = 1;

static void snap_step(void)
{
    struct snap_copy *c = &snap_mem[snap.w];
    uint32_t t0 = TSCL;
    unsigned k, total;
    if (snap.wait) {
        snap.wait--;
        return;
    }
    snap.wait = SNAP_EVERY - 1;
    if (!snap.line) {
        c->magic = 0;
        snap.n = 0, snap.sum = 2166136261u, snap.gen = load_gen;
    }
    k = cfg_text(c->text + snap.n, sizeof c->text - snap.n, 1, snap.line, 1, &total, 0);
    snap.sum = snap_sum(snap.sum, c->text + snap.n, k);
    snap.n += k, snap.line++;
    if (snap.line >= total) {
        c->len = snap.n, c->sum = snap.sum, c->seq = ++snap.seq;
        c->magic = SNAP_MAGIC;
        if (song_dirty && snap.gen == load_gen && c->sum != rec_sum_last) {
            rec_sum_last = c->sum;          /* the unsaved work, to the disk (rec_step) */
            if (!rec_queue(c->text, c->len)) {  /* too big, or no records: plain, at a stop */
                if (rec_room(c->len + 1))
                    memcpy(rec_text, c->text, rec_n = c->len);
                else                        /* (never dropped without a word) */
                    snprintf(status, sizeof status, "unsaved work: no room for text");
            }
        }
        snap.w ^= 1, snap.line = 0, snap.wait = SNAP_REST;
        if (snap.recovered) {               /* said now: at the start the voice count would cover it */
            if ((crash_at & 0xFF000000u) == MOD_AT_TAG && (crash_at >> 8 & 0xFFFu) - 1 < nfiles)
                snprintf(status, sizeof status, crash_skipped ? "T%u %.12s crashed: left out" : "back after a crash in T%u %.12s",
                         (unsigned)(crash_at >> 4 & 15) + 1, files[(crash_at >> 8 & 0xFFFu) - 1].title);
            else
                snprintf(status, sizeof status, "the set is back after a crash");
            snap.recovered = 0;
        } else if (recover_asked == 1) {
            recover_asked = 2;
            snprintf(status, sizeof status, "unsaved work found: OK / NO");
        }
    }
    if (TSCL - t0 > snap.worst)
        snap.worst = TSCL - t0;
}

/* After a rescue: the newest whole copy, which is then spent. 1 if the set came back. */
static int snap_recover(void)
{
    unsigned i;
    if (snap_flag != SNAP_CRASHED)
        return 0;
    snap_flag = 0;
    for (;;) {
        struct snap_copy *best = 0;
        for (i = 0; i < 2; i++)
            if (snap_mem[i].magic == SNAP_MAGIC && (!best || snap_mem[i].seq > best->seq))
                best = &snap_mem[i];
        if (!best)
            return 0;
        best->magic = 0;
        if (best->len < sizeof best->text && snap_sum(2166136261u, best->text, best->len) == best->sum) {
            cfg_from = best->text, cfg_from_n = best->len;
            return snap.recovered = cfg_load(0);
        }
    }
}

/* The module a crash was in comes back empty (the OP-1 and FM-1 firmwares do the same): the rest
 * of the set returns, and a module that crashes as it starts or plays can't crash the unit again
 * at once. TYPE loads it again. Its name stays for the status line (snap_step). */
static void crash_skip(void)
{
    unsigned t = crash_at >> 4 & 15, s = crash_at & 15;
    int f = (int)(crash_at >> 8 & 0xFFFu) - 1;
    if ((crash_at & 0xFF000000u) != MOD_AT_TAG || t >= NTRACKS || s >= NSLOTS || f < 0)
        return;
    if (tracks[t].slots_[s].file == f)
        tracks[t].slots_[s].file = -1, crash_skipped = 1;
}

#endif
