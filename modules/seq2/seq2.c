/* seq2: a sequencer of notes, not steps, for a piano roll (docs/design/2026-12-01-seq2-design.md),
 * a MIDI module (msdk/module.h) beside seq:
 *   - up to NNOTES notes, each a start and a length in 96ths of a quarter (four times the clock's
 *     24: timing as played), a key and a velocity. They are the module's own block (save, load):
 *     a song keeps them, and BACK brings them back as for any slot;
 *   - the loop is `length` 16ths (0: empty, "rec"), counted from the track's position (time->pos);
 *   - the record seam (mod_desc.record, docs/ux/PLAN.md 2.4), as seq's: on an empty seq2 a first
 *     take keeps the notes from where it began and END closes it at the end of its bar, which
 *     sets the length; the notes are then turned so the loop's first step is that bar's. On one
 *     with notes a take dubs: notes go in where they fall. RESTORE puts back the notes from
 *     before the take. NO held while dubbing wipes what passes (as seq); a key meanwhile only its note;
 *   - the keys pass through, recording or not;
 *   - quantize moves each start to the nearest line as it plays; nothing stored changes;
 *   - zoom and octaves are the page's (Shuttle draws the roll from save() and pos());
 *   - editing (the "edit" page, 2026-12-01): a cursor, `at` (16ths) and `key`; the note under it
 *     (its start in that 16th, that key) is `note len` (16ths; 0: none: up from 0 adds one, down
 *     to 0 deletes it) and `note vel`. The four mirror the note as the cursor moves, so setting the
 *     values they hold changes nothing (a song's load sets them all); states leave them. OK and NO
 *     keep their meanings everywhere: a note comes and goes by its length.
 * pos(0): where the loop is, in 96ths (a first take: from its start), -1 stopped; pos(1): a
 * count that moves with every change to the notes (the host reads them again then).
 * SPDX-License-Identifier: MIT */
#include "module.h"

enum { P_LEN, P_QUANT, P_ZOOM, P_OCT, P_LOW, P_AT, P_KEY, P_NLEN, P_NVEL, P_RMODE, NP };
#define NNOTES          160
#define U_STEP          24                  /* 96ths of a quarter in a 16th */
#define MAX_STEPS       128
#define S2_VER          1                   /* the block: 'S' '2' version count, then 6 bytes a note */

static const struct mod_param params[NP] = {
    { "length",   "",  0, MAX_STEPS, 0, MOD_INT },   /* 16ths; 0: empty, a take sets it */
    { "quantize", "",  0, 4, 0,   MOD_INT },         /* off, 1/32, 1/16, 1/8, 1/4: at playback */
    { "zoom",     "",  4, 32, 16, MOD_INT },         /* steps on the screen */
    { "octaves",  "",  1, 3, 3,   MOD_INT },         /* the keys shown */
    { "low",      "",  0, 6, 2,   MOD_INT, MOD_P_NO_STATE | MOD_P_HIDDEN },   /* unused: the roll follows the keys and their octave (kept so the indices stay) */
    { "at",       "",  0, MAX_STEPS - 1, 0, MOD_INT, MOD_P_NO_STATE },   /* the cursor: a 16th */
    { "key",      "",  0, 127, 60, MOD_INT, MOD_P_NO_STATE },
    { "note len", "",  0, 64, 0,  MOD_INT, MOD_P_NO_STATE },   /* the note under the cursor, 16ths */
    { "note vel", "",  1, 127, 100, MOD_INT, MOD_P_NO_STATE },
    { "rec mode", "",  0, 1, 0, MOD_INT, MOD_P_NO_STATE | MOD_P_HIDDEN },  /* the host's REC mode: dub, replace
                                             * (a dub wipes what passes, every pass); on no page */
};

struct note {
    uint16_t start, len;                    /* 96ths: from the loop's first step; how long */
    uint8_t key, vel;
};

#define HIST_N          96                  /* notes remembered for KEEP + REC */
struct state {
    const struct mod_host *host;
    float p[NP];
    struct note n[NNOTES];
    unsigned nn;
    struct note undo[NNOTES];               /* the notes when a take began (RESTORE) */
    unsigned nundo, take_open, take_changed;
    struct note wipe[NNOTES];               /* the notes as a wipe began (NO tapped: back) */
    unsigned nwipe, wiping;                 /* MOD_REC_WIPE: 1 what passes, 2 a key's note only */
    unsigned wipe_seen, wipe_need;          /* 16th lines the wipe has passed; how many make it a hold */
    unsigned gen;                           /* moves with every change to the notes */
    unsigned running, ext;
    uint32_t pos;                           /* the clock's last tick */
    float sub, tick_len;                    /* frames since it; frames a tick */
    uint32_t last;                          /* the next 96th to play (absolute) */
    int rs;
    uint32_t origin, end;                   /* a first take: where it began, where END closes it (0: open) */
    uint32_t on_at[128];                    /* a key held while recording: when (absolute 96ths + 1) */
    uint8_t on_vel[128];
    uint8_t held[128];                      /* the keys down now (velocity), recording or not */
    uint32_t off_at[128];                   /* a note playing: when it ends (absolute 96ths + 1) */
    struct { uint32_t on; uint16_t len; uint8_t key, vel; } hist[HIST_N];  /* played, not recording */
    unsigned hn, hhead;                     /* (a ring: KEEP + REC keeps its last phrase) */
    uint8_t hopen[128];                     /* a key's entry still sounding (+1) */
};

static unsigned ip(const struct state *s, unsigned i) { return (unsigned)mod_round(s->p[i]); }
static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    if (s->host->midi_out)
        s->host->midi_out(s->host->host_ctx, st, d1, d2);
}
static void param_out(struct state *s, unsigned i, float v)
{
    s->p[i] = v;
    if (s->host->param_out)
        s->host->param_out(s->host->host_ctx, i, v);
}
static uint32_t loop_u(const struct state *s) { return ip(s, P_LEN) * U_STEP; }
static uint32_t bar_u(const struct state *s)  /* a bar in 96ths: the meter's beats of its unit */
{
    const struct mod_time *t = s->host->time;
    uint32_t m = t && t->meter ? t->meter : 4, u = t && t->unit == 8 ? 48 : 96;
    return m * u;
}
static uint32_t now_u(const struct state *s)  /* the absolute 96th now */
{
    uint32_t f = s->tick_len > 0 ? (uint32_t)(s->sub * 4.0f / s->tick_len) : 0;
    return s->pos * 4 + (f > 3 ? 3 : f);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->tick_len = 500;
    return 1;
}
/* The note under the cursor (its start in the cursor's 16th, its key), or -1 */
static int under(const struct state *s)
{
    unsigned i, at = ip(s, P_AT), key = ip(s, P_KEY);
    for (i = 0; i < s->nn; i++)
        if (s->n[i].key == key && s->n[i].start / U_STEP == at)
            return (int)i;
    return -1;
}
static unsigned len16(const struct note *n) { unsigned k = (n->len + U_STEP / 2) / U_STEP; return k ? k : 1; }
/* the page's note len and note vel: the note under the cursor's (none: len 0, vel as it was) */
static void mirror(struct state *s)
{
    int i = under(s);
    param_out(s, P_NLEN, i >= 0 ? (float)len16(&s->n[i]) : 0);
    if (i >= 0)
        param_out(s, P_NVEL, s->n[i].vel);
}
static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    int k;
    unsigned w;
    if (i >= NP)
        return;
    k = under(s), w = (unsigned)mod_round(v);
    if (i == P_NLEN && k >= 0 && w != len16(&s->n[k])) {
        struct note *n = &s->n[k];
        if (s->off_at[n->key])              /* (playing: ended, its end was due on the old length) */
            emit(s, 0x80, n->key, 0), s->off_at[n->key] = 0;
        if (!w)
            s->n[k] = s->n[--s->nn];
        else
            n->len = (uint16_t)(w * U_STEP);
        s->gen++;
    } else if (i == P_NLEN && k < 0 && w) { /* a new note at the cursor (an empty seq2: a bar) */
        if (!ip(s, P_LEN))
            param_out(s, P_LEN, 16);
        if (s->nn < NNOTES) {
            struct note *n = &s->n[s->nn++];
            n->start = (uint16_t)(ip(s, P_AT) * U_STEP), n->len = (uint16_t)(w * U_STEP);
            n->key = (uint8_t)ip(s, P_KEY), n->vel = (uint8_t)ip(s, P_NVEL);
            s->gen++;
        }
    } else if (i == P_NVEL && k >= 0 && w != s->n[k].vel && w >= 1 && w <= 127)
        s->n[k].vel = (uint8_t)w, s->gen++;
    s->p[i] = v;
    if (i == P_AT || i == P_KEY)
        mirror(s);
}

static void all_off(struct state *s)
{
    unsigned k;
    for (k = 0; k < 128; k++)
        if (s->off_at[k])
            emit(s, 0x80, k, 0), s->off_at[k] = 0;
}

/* note k out of the list (ended if it sounds): the take changed */
static void drop(struct state *s, unsigned k)
{
    unsigned key = s->n[k].key;
    if (s->off_at[key])
        emit(s, 0x80, key, 0), s->off_at[key] = 0;
    s->n[k] = s->n[--s->nn], s->gen++, s->take_changed = 1;
}
/* the notes as the wipe began, back (NO tapped, or a key that narrows it) */
static void wipe_back(struct state *s)
{
    unsigned k;
    for (k = 0; k < s->nwipe; k++)
        s->n[k] = s->wipe[k];
    s->nn = s->nwipe, s->gen++;
}

/* A note into the list (a dub or a first take); full: dropped */
static void add(struct state *s, uint32_t start, uint32_t len, unsigned key, unsigned vel)
{
    if (s->nn >= NNOTES)
        return;
    s->n[s->nn].start = (uint16_t)start, s->n[s->nn].len = (uint16_t)(len ? len : 1);
    s->n[s->nn].key = (uint8_t)key, s->n[s->nn].vel = (uint8_t)(vel ? vel : 100);
    s->nn++, s->gen++, s->take_changed = 1;
}

/* A key let go while recording: its note, from when it went down */
static void rec_off(struct state *s, unsigned key, uint32_t at)
{
    uint32_t on = s->on_at[key] - 1, len = at > on ? at - on : 1, L = loop_u(s);
    s->on_at[key] = 0;
    if (s->rs == MOD_RS_RECORDING) {        /* a first take: from its start, no loop yet */
        uint32_t st = on > s->origin ? on - s->origin : 0;
        if (st < MAX_STEPS * U_STEP)
            add(s, st, len > MAX_STEPS * U_STEP ? MAX_STEPS * U_STEP : len, key, s->on_vel[key]);
    } else if (L)
        add(s, on % L, len >= L ? L - 1 : len, key, s->on_vel[key]);
}

/* The first take closed at s->end: the length set, the notes turned to the loop's first step */
static void close_first(struct state *s)
{
    uint32_t L = s->end > s->origin ? s->end - s->origin : bar_u(s), k, now = now_u(s);
    L = L > MAX_STEPS * U_STEP ? MAX_STEPS * U_STEP : L;
    L = (L + U_STEP - 1) / U_STEP * U_STEP;
    for (k = 0; k < 128; k++)               /* keys still held: their notes up to here */
        if (s->on_at[k])
            rec_off(s, k, now);
    param_out(s, P_LEN, (float)(L / U_STEP));
    for (k = 0; k < s->nn; k++) {
        s->n[k].start = (uint16_t)((s->n[k].start % L + s->origin) % L);
        if (s->n[k].len >= L)
            s->n[k].len = (uint16_t)(L - 1);
    }
    s->gen++, s->end = 0, s->rs = MOD_RS_IDLE;
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0, k;
    if (s->wiping && d1 < 128 && (type == 0x90 || type == 0x80)) {  /* NO held + a key: only that note */
        if (type == 0x90 && d2) {           /* (not heard, not recorded) */
            if (s->wiping == 1)             /* what the wipe took before it comes back */
                wipe_back(s), s->wiping = 2;
            for (k = s->nn; k-- > 0; )
                if (s->n[k].key == d1)
                    drop(s, k);
        } else if (s->held[d1])             /* held from before the wipe: its off goes */
            s->held[d1] = 0, emit(s, st, d1, d2);
        return;
    }
    emit(s, st, d1, d2);                    /* the keys are heard as played */
    if (d1 < 128 && (type == 0x90 || type == 0x80))
        s->held[d1] = type == 0x90 ? (uint8_t)d2 : 0;
    if (s->rs < MOD_RS_RECORDING && s->running && d1 < 128) {  /* remembered for KEEP + REC */
        if (type == 0x90 && d2) {
            unsigned k = s->hhead;
            s->hist[k].on = now_u(s), s->hist[k].len = 0, s->hist[k].key = (uint8_t)d1, s->hist[k].vel = (uint8_t)d2;
            s->hhead = (k + 1) % HIST_N, s->hn += s->hn < HIST_N, s->hopen[d1] = (uint8_t)(k + 1);
        } else if (s->hopen[d1]) {
            unsigned k = s->hopen[d1] - 1u, l = now_u(s) - s->hist[k].on;
            s->hist[k].len = (uint16_t)(l ? (l > 65535 ? 65535 : l) : 1), s->hopen[d1] = 0;
        }
    }
    if (s->rs < MOD_RS_RECORDING || d1 > 127)
        return;
    if (type == 0x90 && d2) {
        if (s->on_at[d1])
            rec_off(s, d1, now_u(s));
        s->on_at[d1] = now_u(s) + 1, s->on_vel[d1] = (uint8_t)d2;
    } else if ((type == 0x80 || (type == 0x90 && !d2)) && s->on_at[d1])
        rec_off(s, d1, now_u(s));
}

static uint32_t q_start(const struct state *s, uint32_t st, uint32_t L)   /* quantized as it plays */
{
    static const uint8_t q[5] = { 0, 12, 24, 48, 96 };
    unsigned g = ip(s, P_QUANT);
    if (!g || g > 4)
        return st;
    st = (st + q[g] / 2) / q[g] * q[g];
    return st >= L ? st - L : st;
}

/* The notes whose start falls in [a, b) (absolute 96ths) sent, their offs due */
static void play_span(struct state *s, uint32_t a, uint32_t b)
{
    uint32_t L = loop_u(s), u;
    unsigned k;
    for (k = 0; k < 128; k++)               /* offs first: a note again on its own end */
        if (s->off_at[k] && s->off_at[k] - 1 < b)
            emit(s, 0x80, k, 0), s->off_at[k] = 0;
    if (!L || s->rs == MOD_RS_RECORDING || b <= a)
        return;
    if (b - a > L)
        a = b - L;
    for (u = a; u < b; u++) {               /* (a block is a few 96ths at most) */
        uint32_t ph = u % L;
        if (s->wiping == 1) {               /* NO held: what passes goes, unheard */
            if (u % U_STEP == 0)
                s->wipe_seen++;
            for (k = s->nn; k-- > 0; )
                if (q_start(s, s->n[k].start, L) == ph)
                    drop(s, k);
            continue;
        }
        if (s->rs == MOD_RS_DUBBING && ip(s, P_RMODE)) {   /* replace: what is there goes as it passes, */
            for (k = s->nn; k-- > 0; )      /* every pass (by its own start: a note just played is added */
                if (s->n[k].start == ph)    /* after the playhead passed it) */
                    drop(s, k);
            continue;
        }
        for (k = 0; k < s->nn; k++)
            if (q_start(s, s->n[k].start, L) == ph) {
                unsigned key = s->n[k].key;
                if (s->off_at[key])
                    emit(s, 0x80, key, 0);
                emit(s, 0x90, key, s->n[k].vel);
                s->off_at[key] = u + s->n[k].len + 1;
            }
    }
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    uint32_t now;
    if (!s->running)
        return;
    s->sub += (float)frames;
    if (!s->ext && s->tick_len > 0 && s->sub >= s->tick_len) {     /* no clock: our own ticks */
        s->sub -= s->tick_len, s->pos++;
    }
    now = now_u(s);
    if (s->rs == MOD_RS_RECORDING && !s->end && now >= s->origin + MAX_STEPS * U_STEP)
        s->end = s->origin + MAX_STEPS * U_STEP;    /* left open: it ends itself at the most */
    if (s->rs == MOD_RS_RECORDING && s->end && now >= s->end)
        close_first(s);
    if (now + 1 > s->last)                  /* (last: the next 96th to play) */
        play_span(s, s->last, now + 1), s->last = now + 1;
}

/* The count went back d 96ths with no START (a track relaunched: Shuttle's pos0): what plays ends
 * (its ends were due on the old count), the loop plays on from here, and a take's marks move
 * with the count (else a first take would wait for the old count to close). */
static void back(struct state *s, uint32_t d)
{
    unsigned k;
    all_off(s);
    s->last -= d;
    s->origin = s->origin > d ? s->origin - d : 0;
    if (s->end)
        s->end = s->end > d ? s->end - d : 1;
    for (k = 0; k < 128; k++)
        if (s->on_at[k])
            s->on_at[k] = s->on_at[k] > d ? s->on_at[k] - d : 1;
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    const struct mod_time *t = s->host->time;
    s->ext = 1;
    if (ev == MOD_CLK_START || ev == MOD_CLK_CONTINUE) {
        s->running = 1, s->pos = t ? t->pos : 0, s->sub = 0, s->last = s->pos * 4;
    } else if (ev == MOD_CLK_STOP) {
        s->running = 0;
        all_off(s);
    } else if (ev == MOD_CLK_TICK) {
        if (arg)
            s->tick_len = (float)arg;
        if (!s->running)
            s->last = (t ? t->pos : s->pos) * 4;
        s->pos = t ? t->pos : s->pos + 1;   /* (no timeline: our own count) */
        if (s->running && s->last > s->pos * 4 + 4)
            back(s, s->last - s->pos * 4);
        s->sub = 0, s->running = 1;
        if (s->rs == MOD_RS_RECORDING && !s->end && now_u(s) >= s->origin + MAX_STEPS * U_STEP)
            s->end = s->origin + MAX_STEPS * U_STEP;
        if (s->rs == MOD_RS_RECORDING && s->end && now_u(s) >= s->end)
            close_first(s);
        if (now_u(s) + 1 > s->last)
            play_span(s, s->last, now_u(s) + 1), s->last = now_u(s) + 1;
    }
}

static void take_begin(struct state *s)
{
    unsigned k;
    for (k = 0; k < s->nn; k++)
        s->undo[k] = s->n[k];
    s->nundo = s->nn, s->take_open = 1, s->take_changed = 0;
}

/* KEEP + REC: the last phrase played (back to a bar with no note, at most 4 bars; 1, 2 or 4),
 * a take: an empty seq2 its length from it, else dubbed in; the notes where they fell in the loop */
static void keep_last(struct state *s)
{
    uint32_t bar = bar_u(s), first, last, e, st, L, now = now_u(s);
    unsigned i, k, bars;
    if (!s->hn || s->rs >= MOD_RS_RECORDING)
        return;
    last = first = s->hist[(s->hhead + HIST_N - 1) % HIST_N].on;
    for (i = 1; i < s->hn; i++) {
        uint32_t q = s->hist[(s->hhead + HIST_N - 1 - i) % HIST_N].on;
        if (q > first || first - q >= bar || last - q >= 4 * bar)
            break;
        first = q;
    }
    e = (last / bar + 1) * bar;
    bars = (e - first / bar * bar) / bar;
    bars = bars <= 1 ? 1 : bars <= 2 ? 2 : 4;
    while (bars > 1 && bars * bar > MAX_STEPS * U_STEP)
        bars /= 2;
    st = e >= bars * bar ? e - bars * bar : 0;
    take_begin(s);
    if (!loop_u(s))
        param_out(s, P_LEN, (float)(bars * bar / U_STEP));
    L = loop_u(s);
    for (i = s->hn; i-- > 0; ) {            /* oldest first */
        k = (s->hhead + HIST_N - 1 - i) % HIST_N;
        if (s->hist[k].on >= st && s->hist[k].on < e) {
            uint32_t l = s->hist[k].len ? s->hist[k].len : now - s->hist[k].on;
            add(s, s->hist[k].on % L, l >= L ? L - 1 : l, s->hist[k].key, s->hist[k].vel);
        }
    }
    for (s->hn = 0, k = 0; k < 128; k++)
        s->hopen[k] = 0;
}

static int record(void *mem, unsigned verb)
{
    struct state *s = mem;
    switch (verb) {
    case MOD_REC_KEEP_LAST:
        keep_last(s);
        break;
    case MOD_REC_ARM:
        if (s->rs == MOD_RS_IDLE)
            s->rs = MOD_RS_ARMED;
        break;
    case MOD_REC_START:
        if (s->rs >= MOD_RS_RECORDING)
            break;
        take_begin(s);
        if (!ip(s, P_LEN)) {                /* a first take: open from the step it starts on */
            uint32_t u = now_u(s);
            s->origin = (u + U_STEP / 2) / U_STEP * U_STEP, s->end = 0, s->nn = 0;
            s->rs = MOD_RS_RECORDING;
        } else
            s->rs = MOD_RS_DUBBING;
        {                                   /* the keys held are in it from here (the first key from
                                             * a stop starts the take: it came before) */
            unsigned k;
            uint32_t at = s->rs == MOD_RS_RECORDING ? s->origin : now_u(s);
            for (k = 0; k < 128; k++)
                if (s->held[k])
                    s->on_at[k] = at + 1, s->on_vel[k] = s->held[k];
        }
        break;
    case MOD_REC_END:
        if (s->rs == MOD_RS_RECORDING) {    /* at the end of its bar */
            uint32_t b = bar_u(s), u = now_u(s), e;
            e = s->origin + ((u > s->origin ? u - s->origin : 0) / b + 1) * b;
            s->end = e - s->origin > MAX_STEPS * U_STEP ? s->origin + MAX_STEPS * U_STEP : e;
            if (!s->running)                /* stopped: no tick will close it */
                close_first(s);
        } else if (s->rs == MOD_RS_DUBBING) {
            unsigned k;
            for (k = 0; k < 128; k++)
                if (s->on_at[k])
                    rec_off(s, k, now_u(s));
            s->rs = MOD_RS_IDLE, s->wiping = 0;
        } else
            s->rs = MOD_RS_IDLE;
        break;
    case MOD_REC_WIPE:                      /* (a dub only: a first take has no loop to pass) */
        if (s->rs != MOD_RS_DUBBING || s->wiping || !loop_u(s))
            break;
        {
            uint32_t L = loop_u(s), ph = now_u(s) % L, a = ph / U_STEP * U_STEP;
            unsigned k;
            int ahead = ph - a >= U_STEP / 2;
            for (k = 0; k < s->nn; k++)
                s->wipe[k] = s->n[k];
            s->nwipe = s->nn, s->wiping = 1, s->wipe_seen = 0, s->wipe_need = ahead ? 2 : 1;
            if (!ahead)                     /* the nearest 16th, just heard: wiped at once */
                for (k = s->nn; k-- > 0; ) {
                    uint32_t q = q_start(s, s->n[k].start, L);
                    if (q >= a && q <= ph)
                        drop(s, k);
                }
        }
        break;
    case MOD_REC_WIPE_END:
        s->wiping = 0;
        break;
    case MOD_REC_RESTORE:
        if (s->wiping) {                    /* NO tapped: nothing wiped after all */
            wipe_back(s), s->wiping = 0;
            break;
        }
        if (!s->take_open || (!s->take_changed && s->rs < MOD_RS_RECORDING))
            break;
        {
            unsigned k;
            for (k = 0; k < s->nundo; k++)
                s->n[k] = s->undo[k];
            s->nn = s->nundo, s->gen++;
            if (s->rs == MOD_RS_RECORDING || (!s->nn && ip(s, P_LEN)))
                param_out(s, P_LEN, s->rs == MOD_RS_RECORDING ? s->p[P_LEN] : 0);
            s->take_open = 0, s->rs = MOD_RS_IDLE, s->end = 0;
            for (k = 0; k < 128; k++)
                s->on_at[k] = 0;
        }
        break;
    }
    return s->rs | (s->take_open && s->take_changed ? MOD_RS_TAKE : 0)
           | (s->wiping == 1 && s->wipe_seen >= s->wipe_need ? MOD_RS_WIPED : 0);
}

static int pos(void *mem, unsigned what)
{
    struct state *s = mem;
    uint32_t L = loop_u(s), u;
    if (what == 1)
        return (int)(s->gen & 0x7FFFFFFF);
    if (what != 0 || !s->running)
        return -1;
    u = now_u(s);
    if (s->rs == MOD_RS_RECORDING)
        return (int)(u > s->origin ? u - s->origin : 0);
    return L ? (int)(u % L) : -1;
}

static unsigned save(const void *mem, uint8_t *buf, unsigned max)
{
    const struct state *s = mem;
    unsigned k, n = 4 + 6 * s->nn;
    if (n > max)                            /* (none is a block too: BACK's copy before a first take) */
        return 0;
    buf[0] = 'S', buf[1] = '2', buf[2] = S2_VER, buf[3] = (uint8_t)s->nn;
    for (k = 0; k < s->nn; k++) {
        uint8_t *b = buf + 4 + 6 * k;
        b[0] = (uint8_t)s->n[k].start, b[1] = (uint8_t)(s->n[k].start >> 8);
        b[2] = (uint8_t)s->n[k].len, b[3] = (uint8_t)(s->n[k].len >> 8);
        b[4] = s->n[k].key, b[5] = s->n[k].vel;
    }
    return n;
}
static void load(void *mem, const uint8_t *buf, unsigned n)
{
    struct state *s = mem;
    unsigned k, c;
    if (n < 4 || buf[0] != 'S' || buf[1] != '2' || buf[2] != S2_VER)
        return;
    c = buf[3];
    c = c > NNOTES ? NNOTES : c;
    c = 4 + 6 * c > n ? (n - 4) / 6 : c;
    for (k = 0, s->nn = 0; k < c; k++) {
        const uint8_t *b = buf + 4 + 6 * k;
        uint32_t st = b[0] | (uint32_t)b[1] << 8, len = b[2] | (uint32_t)b[3] << 8;
        if (st >= MAX_STEPS * U_STEP || b[4] > 127)
            continue;                       /* (a file can be edited: what can't be, isn't) */
        s->n[s->nn].start = (uint16_t)st, s->n[s->nn].len = (uint16_t)(len ? len : 1);
        s->n[s->nn].key = b[4], s->n[s->nn].vel = (uint8_t)(b[5] & 127 ? b[5] & 127 : 100);
        s->nn++;
    }
    s->gen++;
    mirror(s);
}

static const char *label(unsigned i, float x)
{
    static const char *const qs[5] = { "off", "1/32", "1/16", "1/8", "1/4" };
    static char buf[8];                     /* the host copies it at once */
    unsigned v = (unsigned)mod_round(x);
    switch (i) {
    case P_LEN:
        if (!v)
            return "rec";
        if (v % 16 == 0) {
            buf[0] = (char)('0' + v / 16 / 10 % 10), buf[1] = (char)('0' + v / 16 % 10);
            buf[2] = ' ', buf[3] = 'b', buf[4] = 'a', buf[5] = 'r', buf[6] = 0;
            return buf[0] == '0' ? buf + 1 : buf;
        }
        return 0;
    case P_QUANT:  return v < 5 ? qs[v] : 0;
    case P_LOW:
        buf[0] = 'C', buf[1] = (char)('0' + (v > 9 ? 9 : v)), buf[2] = 0;
        return buf;
    case P_AT:                              /* bar.beat.16th (four 16ths a beat, four beats a bar) */
        buf[0] = (char)('1' + v / 16 % 9), buf[1] = '.', buf[2] = (char)('1' + v / 4 % 4), buf[3] = '.';
        buf[4] = (char)('1' + v % 4), buf[5] = 0;
        return buf;
    case P_KEY: {
        static const char *const nm[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const char *a = nm[v % 12];
        unsigned k = 0;
        while (*a)
            buf[k++] = *a++;
        if (v / 12 >= 1)
            buf[k++] = (char)('0' + (v / 12 - 1) % 10);
        else
            buf[k++] = '-', buf[k++] = '1';
        buf[k] = 0;
        return buf;
    }
    case P_NLEN:   return v ? 0 : "-";
    case P_RMODE:  return v ? "replace" : "dub";
    }
    return 0;
}

static const uint8_t page_map[8] = { P_LEN, P_QUANT, P_ZOOM, P_OCT, P_AT, P_KEY, P_NLEN, P_NVEL };
static const char *const page_names[2] = { "roll", "edit" };   /* (the keys page's `low` went: the roll follows the keys) */

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "seq2", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_REC_NOTES, clock, label, record,
    "A piano roll: notes fall onto the keys. REC records as played (length rec: the take sets it).",
    0, pos,
    0, 2, page_map, page_names,             /* voices; pages */
    0, 0, 0,                                /* grid */
    0,                                      /* status */
    0, 0, { 0 }, 0,                         /* cost, version, cost_m, pad */
    save, load,
};
