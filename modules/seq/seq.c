/* seq: a sequencer of up to 64 steps, a MIDI module (msdk/module.h), recorded on the unit:
 *   - mode "run" plays the steps while the clock runs (the keys play along, through it);
 *     "off" lets everything through. Nothing else is a mode: recording is the host's act;
 *   - the record seam (mod_desc.record, docs/ux/PLAN.md 2.4): the host arms, starts and ends a
 *     take on its grid. In a take a key lands on the nearest step of what's playing and is
 *     there next time round, added to what the step has (a chord; it never replaces, D14). A
 *     key held a step or more keeps its length (up to 8 steps), so a chord held rings on over
 *     the steps after it. A first take (an empty seq at length 0, "rec"; the host's timeline
 *     there) sets the length, shown growing a bar at a time: open from where it starts, END ends it at the end of its bar, so the loop plays
 *     on with no gap; it ends itself at 64 steps. A take over steps (or with no timeline) is an
 *     overdub, ended at once;
 *   - NO held while recording (MOD_REC_WIPE): the steps passed empty, the nearest at once, till
 *     let go; a key meanwhile takes only its note out of every step, and what was wiped before
 *     it comes back; RESTORE while wiping (NO tapped, D22) brings back all it took. Once the
 *     wipe has passed a step after the press's own, the state says MOD_RS_WIPED: NO was held, and
 *     Shuttle keeps it when let go (it came back every time: the user, 2026-11-19). The keys
 *     aren't heard while wiping;
 *   - a take keeps the steps as they were when it started; RESTORE goes back to that (
 *     Shuttle's BACK). The host's own changes meanwhile (states, the step page) are not the
 *     take's: they stay;
 *   - a new seq is all rests: loading one while the clock runs must not play anything;
 *   - each step is a parameter, so a patch keeps the sequence: the note (0-127) + 128 x the
 *     kind (0 note, 1 rest, 2 tie) + 512 accent + 1024 slide + 2048 x the gate's low two bits
 *     + 8192 x (a chord's top note + 1) + 2097152 x the gate's high three: the gate is 0-31,
 *     quarters of a step less one (1: a half, 3: all of it, 31: eight steps). The cells show
 *     it as "C4!~": ! accent, ~ slide, a digit a gate other than a half up to a step (1 a
 *     quarter .. 4 all), > a gate longer than the step; turning one steps the note. A slide
 *     plays the next note before this one ends (legato). A note held past the next note step
 *     sounds on beside it. The host's step page writes steps in this form (step entry);
 *     "rec gate", "rec acc" and "rec slide" are what a recorded note gets;
 *   - a chord is two hands: the step's note is the lowest, its top note the highest; "chord n"
 *     holds the notes up to an octave over the lowest (bit k: k + 1 semitones up) and, from bit
 *     12, those up to an octave under the top (bit 12 + k: k + 1 down). Any chord within two
 *     octaves fits, and two hands any way apart. A note in the middle, more than an octave from
 *     both, folds by octaves into the nearer hand (its note name kept). A step from before
 *     chords is the same with no chord: its second note is the top;
 *   - rate: steps a beat (the host's clock, 24 ticks a beat, the step the song position's
 *     with the host's timeline; 120 BPM without a clock); gate scales every step's; an accent
 *     plays at 127, other notes at `velocity`;
 *   - timing as played (2026-11-15): a key recorded in time keeps how far off its step it fell
 *     ("time n", 64ths of a step, +-32); "quantize" scales that at playback (100: on the steps,
 *     as before, bit for bit), so a step plays late, or the next one early, off its tick (due[]).
 *     "chance": each note step plays with it. The steps stay parameters: a track's states and
 *     scenes keep only parameters, so a state's sequence must be its parameters.
 * Recorded steps go to the host with mod_host.param_out.
 * SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "module.h"

#define NSTEPS          64
#define MAXHELD         8
#define NRING           32                  /* notes still sounding from long gates */
#define HAND            12                  /* a hand's notes beside its outer one, at most */
#define MAXNOTES        (2 * HAND + 2)      /* a step's: the lowest, the top, both hands */

enum { P_MODE, P_LENGTH, P_RATE, P_GATE, P_RGATE, P_RACC, P_RSLIDE, P_VEL, P_STEP,
       P_CHORD = P_STEP + NSTEPS, P_QUANT = P_CHORD + NSTEPS, P_CHANCE, P_TIME,
       P_RMODE = P_TIME + NSTEPS, NP };
enum { M_OFF, M_RUN };
#define TAKE_N          (1 + 3 * NSTEPS)    /* what a take keeps: the length, the steps, the chords, the times */
#define WIPE_N          (2 * NSTEPS)        /* what a wipe changes: the steps and the chords */
#define OPEN_LEN        16                  /* what a length of 0 ("rec") plays before a take sets it */
#define TIME_UNIT       64                  /* a step's time: 64ths of a step off it, played early (-) or late */
enum { K_NOTE, K_REST, K_TIE };
#define ST_ACC          512
#define ST_SLIDE        1024
#define ST_GATE(g)      (2048u * ((g) & 3) + 2097152u * ((g) >> 2 & 7))
#define ST_GATE_MASK    (2048u * 3 + 2097152u * 7)
#define STEP_MAX        16777215            /* all 24 bits a float holds exactly */
#define ST_N2_MASK      (255u << 13)        /* a chord's top note + 1 */
#define ST_DEF          (60 + 128 * K_REST + ST_GATE(1))    /* a rest: a new seq is silent until recorded */

static const unsigned rate_ticks[10] = { 384, 192, 96, 48, 24, 12, 8, 6, 4, 3 };   /* from -4: 4/1 2/1 1/1 1/2 1/4 1/8 1/8T 1/16 1/16T 1/32 */

#define STEP(n)         { "step " #n, "", 0, STEP_MAX, ST_DEF, MOD_INT }
#define CHORD(n)        { "chord " #n, "", 0, STEP_MAX, 0, MOD_INT }
#define TIME(n)         { "time " #n, "", -TIME_UNIT / 2, TIME_UNIT / 2, 0, MOD_INT }
static const struct mod_param params[NP] = {
    { "mode",      "",  0, M_RUN, M_RUN, MOD_INT },
    { "length",    "",  0, NSTEPS, 0, MOD_INT },    /* 0 "rec": the first take sets it (the user, 2026-11-20) */
    { "rate",      "",  -4, 5, 3,     MOD_INT },
    { "gate",      "%", 10, 100, 100, MOD_LIN },
    { "rec gate",  "",  0, 31, 1,     MOD_INT },
    { "rec acc",   "",  0, 1, 0,      MOD_INT },
    { "rec slide", "",  0, 1, 0,      MOD_INT },
    { "velocity",  "",  1, 127, 90,   MOD_INT },
    STEP(1), STEP(2), STEP(3), STEP(4), STEP(5), STEP(6), STEP(7), STEP(8),
    STEP(9), STEP(10), STEP(11), STEP(12), STEP(13), STEP(14), STEP(15), STEP(16),
    STEP(17), STEP(18), STEP(19), STEP(20), STEP(21), STEP(22), STEP(23), STEP(24),
    STEP(25), STEP(26), STEP(27), STEP(28), STEP(29), STEP(30), STEP(31), STEP(32),
    STEP(33), STEP(34), STEP(35), STEP(36), STEP(37), STEP(38), STEP(39), STEP(40),
    STEP(41), STEP(42), STEP(43), STEP(44), STEP(45), STEP(46), STEP(47), STEP(48),
    STEP(49), STEP(50), STEP(51), STEP(52), STEP(53), STEP(54), STEP(55), STEP(56),
    STEP(57), STEP(58), STEP(59), STEP(60), STEP(61), STEP(62), STEP(63), STEP(64),
    CHORD(1), CHORD(2), CHORD(3), CHORD(4), CHORD(5), CHORD(6), CHORD(7), CHORD(8),
    CHORD(9), CHORD(10), CHORD(11), CHORD(12), CHORD(13), CHORD(14), CHORD(15), CHORD(16),
    CHORD(17), CHORD(18), CHORD(19), CHORD(20), CHORD(21), CHORD(22), CHORD(23), CHORD(24),
    CHORD(25), CHORD(26), CHORD(27), CHORD(28), CHORD(29), CHORD(30), CHORD(31), CHORD(32),
    CHORD(33), CHORD(34), CHORD(35), CHORD(36), CHORD(37), CHORD(38), CHORD(39), CHORD(40),
    CHORD(41), CHORD(42), CHORD(43), CHORD(44), CHORD(45), CHORD(46), CHORD(47), CHORD(48),
    CHORD(49), CHORD(50), CHORD(51), CHORD(52), CHORD(53), CHORD(54), CHORD(55), CHORD(56),
    CHORD(57), CHORD(58), CHORD(59), CHORD(60), CHORD(61), CHORD(62), CHORD(63), CHORD(64),
    { "quantize",  "%", 0, 100, 100,    MOD_LIN },  /* at playback: 100 on the steps, 0 as played */
    { "chance",    "%", 0, 100, 100,    MOD_LIN },  /* each note step plays with this chance */
    TIME(1), TIME(2), TIME(3), TIME(4), TIME(5), TIME(6), TIME(7), TIME(8),
    TIME(9), TIME(10), TIME(11), TIME(12), TIME(13), TIME(14), TIME(15), TIME(16),
    TIME(17), TIME(18), TIME(19), TIME(20), TIME(21), TIME(22), TIME(23), TIME(24),
    TIME(25), TIME(26), TIME(27), TIME(28), TIME(29), TIME(30), TIME(31), TIME(32),
    TIME(33), TIME(34), TIME(35), TIME(36), TIME(37), TIME(38), TIME(39), TIME(40),
    TIME(41), TIME(42), TIME(43), TIME(44), TIME(45), TIME(46), TIME(47), TIME(48),
    TIME(49), TIME(50), TIME(51), TIME(52), TIME(53), TIME(54), TIME(55), TIME(56),
    TIME(57), TIME(58), TIME(59), TIME(60), TIME(61), TIME(62), TIME(63), TIME(64),
    { "rec mode",  "",  0, 1, 0,      MOD_INT },    /* 0 dub (add), 1 replace (wipe as it passes) */
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t thru[128];                      /* keys heard: their offs go */
    int step;                               /* the step last played, -1 before the first */
    int gstep;                              /* the step of the grid now (the internal clock's count) */
    uint32_t since;                         /* frames since the last tick (an external clock) */
    struct { uint32_t left, abs; int i; } due[2];   /* a step played off its tick: late (0), or the
                                             * next one early (1); i -1 none */
    uint32_t early;                         /* the abs + 1 of a step already played early */
    int rec_time;                           /* the time a step made now gets (add_note) */
    uint32_t rng;
    unsigned ticks;                         /* ticks into the step */
    uint32_t tick_len;                      /* frames a tick, from the host's clock */
    unsigned ext, running;
    uint32_t frames;                        /* without the host's clock: to the next tick */
    uint8_t on[MAXNOTES];                   /* the step's notes sounding */
    unsigned non;
    unsigned live_skip;                     /* a step + 1 just played by hand: not again this time */
    uint32_t gate_left;                     /* frames until it ends (0: it waits for the next step) */
    unsigned long_gate;                     /* the notes sounding may outlast their step */
    struct { uint8_t note; uint32_t left; } ring[NRING];    /* and those that did: frames to go */
    uint32_t abs_step;                      /* the step playing, counted from the start (no wrap) */
    uint32_t ticks_all;                     /* ticks since create: how long a key is held */
    uint32_t key_at[128];                   /* a key's press, in ticks_all; its step + 1 in key_step */
    uint8_t key_step[128];
    unsigned rs;                            /* the record seam's state: MOD_RS_IDLE .. MOD_RS_DUBBING */
    unsigned take_open, take_changed;       /* a take: the steps as they were when it began */
    float take[TAKE_N];
    unsigned wiping;                        /* MOD_REC_WIPE: 1 the steps passed, 2 a key's note only */
    unsigned wipe_seen, wipe_need;          /* steps the wipe has passed; how many make it a hold (MOD_RS_WIPED) */
    unsigned rep_step;                      /* replace mode: step + 1 already written at rep_abs (chord) */
    uint32_t rep_abs;
    uint32_t rep_until;                     /* replace: the song step (+ 1) where it turns into dub, a whole
                                             * loop from its first note's bar (0: no note yet) */
    uint32_t rep_first;                     /* replace: the song step (+ 1) it first wiped (0: none yet) */
    float wipe[WIPE_N];                     /* the steps and chords as the wipe began (its tap) */
    uint32_t loop_start, loop_end;          /* a first take: its first step, counted from the start,
                                             * and where END closes it (0: open) */
};

static int ip(const struct state *s, int i) { return mod_round(s->p[i]); }
static unsigned step_ticks(const struct state *s)
{
    int r = ip(s, P_RATE);
    return rate_ticks[r < -4 || r > 5 ? 7 : r + 4];
}

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

static unsigned gate_of(unsigned c) { return (c >> 11 & 3) | (c >> 21 & 7) << 2; }

/* the step's notes end */
static void stop_cur(struct state *s)
{
    unsigned k;
    for (k = 0; k < s->non; k++)
        emit(s, 0x80, s->on[k], 0);
    s->non = 0, s->gate_left = 0;
}

/* the notes of step i (c: its value): the lowest, its hand, the top, its hand */
static unsigned step_notes(const struct state *s, unsigned i, unsigned c, uint8_t *out)
{
    unsigned k = 0, root = c & 127, top = (c >> 13 & 255) - 1, b, m = 0;
    out[k++] = (uint8_t)root;
    if (top > 127 || top == root)
        return k;                           /* one note */
    if (top > root)                         /* (a step from before may have it under the root) */
        m = (unsigned)ip(s, P_CHORD + (int)i);
    for (b = 0; b < HAND; b++)
        if (m >> b & 1 && root + b + 1 < top)
            out[k++] = (uint8_t)(root + b + 1);
    out[k++] = (uint8_t)top;
    for (b = 0; b < HAND; b++)
        if (m >> (HAND + b) & 1 && top - b - 1 > root + HAND)
            out[k++] = (uint8_t)(top - b - 1);
    return k;
}

/* step i becomes these n notes, with c's kind, accent, slide and gate: the lowest and the
 * highest the hands' outer notes, each other note in the hand it is within an octave of
 * (the low one first), one more than an octave from both folded into the nearer */
static void param_out(struct state *s, unsigned i, float v);
static void put_notes(struct state *s, unsigned i, unsigned c, const uint8_t *nt, unsigned n)
{
    unsigned k, root = 127, top = 0, m = 0;
    for (k = 0; k < n; k++)
        root = nt[k] < root ? nt[k] : root, top = nt[k] > top ? nt[k] : top;
    for (k = 0; k < n; k++) {
        unsigned lo = nt[k] - root, hi = top - nt[k];
        if (!lo || !hi)
            continue;
        if (lo <= HAND || (hi > HAND && lo <= hi)) {
            while (lo > HAND)
                lo -= 12;
            m |= 1u << (lo - 1);
        } else {
            while (hi > HAND)
                hi -= 12;
            m |= 1u << (HAND + hi - 1);
        }
    }
    if (s->p[P_CHORD + i] != (float)m)
        param_out(s, P_CHORD + i, (float)m);
    param_out(s, P_STEP + i, (float)((c & ~(127u | ST_N2_MASK)) | root | (top > root ? (top + 1) << 13 : 0)));
}

/* a note from a long gate ends now, if it is still sounding (n: the note) */
static void ring_end(struct state *s, unsigned n)
{
    unsigned k;
    for (k = 0; k < NRING; k++)
        if (s->ring[k].left && s->ring[k].note == n)
            emit(s, 0x80, n, 0), s->ring[k].left = 0;
}

/* everything ends */
static void stop(struct state *s)
{
    unsigned k;
    stop_cur(s);
    for (k = 0; k < NRING; k++)
        if (s->ring[k].left)
            emit(s, 0x80, s->ring[k].note, 0), s->ring[k].left = 0;
    s->due[0].i = s->due[1].i = -1, s->early = 0;
}

/* the step's notes go on beside the next step's, for the rest of their gate */
static void ring_keep(struct state *s)
{
    unsigned k, j;
    for (j = 0; j < s->non; j++) {
        for (k = 0; k < NRING && s->ring[k].left; k++)
            ;
        if (k == NRING)                     /* full: it ends now */
            emit(s, 0x80, s->on[j], 0);
        else
            s->ring[k].note = s->on[j], s->ring[k].left = s->gate_left;
    }
    s->non = 0, s->gate_left = 0;
}

static void param_out(struct state *s, unsigned i, float v)
{
    if (s->take_open && (i == P_LENGTH || i >= P_STEP) && s->p[i] != v)
        s->take_changed = 1;
    s->p[i] = v;
    if (s->host->param_out)
        s->host->param_out(s->host->host_ctx, i, v);
}

/* the frames of a step, and of its gate */
static uint32_t step_frames(const struct state *s)
{
    return s->tick_len * step_ticks(s);
}

/* step i empties: a rest, its gate kept (the wipe) */
static void erase_step(struct state *s, unsigned i)
{
    unsigned c = (unsigned)ip(s, P_STEP + (int)i);
    if ((c >> 7 & 3) != K_REST)
        param_out(s, P_STEP + i, (float)((c & ~(511u | ST_N2_MASK)) | 60 | K_REST << 7));
}

/* a take's slot of parameter i, or -1: the length, then the steps and chords */
static int take_slot(unsigned i)
{
    return i == P_LENGTH ? 0 : i >= P_STEP && i < P_QUANT ? (int)(1 + i - P_STEP)
         : i >= P_TIME && i < P_TIME + NSTEPS ? (int)(1 + 2 * NSTEPS + i - P_TIME) : -1;
    /* (to P_TIME + NSTEPS, not NP: P_RMODE came after the times and took slot TAKE_N, one past
     * take[], which is `wiping`: REC to replace in a take set it, and every key went unheard and
     * took its note out ("a record mode where the notes don't play": the owner, 2026-12-01)) */
}

static unsigned take_param(unsigned k)
{
    return !k ? P_LENGTH : k <= 2 * NSTEPS ? P_STEP + k - 1 : P_TIME + k - 1 - 2 * NSTEPS;
}

/* a mode that changes the steps begins a take: what they are now, to go back to */
static void take_begin(struct state *s)
{
    unsigned k;
    for (k = 0; k < TAKE_N; k++)
        s->take[k] = s->p[take_param(k)];
    s->take_open = 1, s->take_changed = 0;
}

/* a first take: the host's timeline is needed (the bar, the song position); without it, a dub */
static int has_time(const struct state *s)
{
    return s->host->time != 0 && s->ext;
}

static int all_rests(const struct state *s)
{
    unsigned i;
    for (i = 0; i < NSTEPS; i++)
        if (((unsigned)ip(s, P_STEP + (int)i) >> 7 & 3) != K_REST)
            return 0;
    return 1;
}

/* steps in a bar, at this rate and the patch's meter (4/4 if none) */
static unsigned bar_steps(const struct state *s)
{
    const struct mod_time *t = s->host->time;
    unsigned meter = t && t->meter ? t->meter : 4, unit = t && t->unit ? t->unit : 4;
    unsigned n = 24 * 4 * meter / unit / step_ticks(s);
    return n ? n : 1;
}

/* the length that plays: an open first take is laid out from its start over all 64 (its index
 * the step from where it began); a length of 0 not yet set by a take plays OPEN_LEN */
static unsigned play_len(const struct state *s)
{
    unsigned n = (unsigned)ip(s, P_LENGTH);
    return s->rs == MOD_RS_RECORDING ? NSTEPS : n ? n : OPEN_LEN;
}

/* the step that song step a plays: in an open first take, counted from its start */
static unsigned step_at(const struct state *s, uint32_t a)
{
    return s->rs == MOD_RS_RECORDING ? (a - s->loop_start) % NSTEPS : a % play_len(s);
}

/* what an open first take shows as its length: to the end of the bar it has reached, so it
 * grows a bar at a time (it said 64 all through: the user, 2026-11-20) */
static void take_grows(struct state *s, uint32_t a)
{
    uint32_t b = bar_steps(s), n = s->loop_end ? s->loop_end - s->loop_start
                                               : (a > s->loop_start ? (a - s->loop_start) / b + 1 : 1) * b;
    n = n > NSTEPS ? NSTEPS : n;
    if ((uint32_t)ip(s, P_LENGTH) != n)
        param_out(s, P_LENGTH, (float)n);
}

/* A first take ends at step `end` (counted from the start): it was recorded from its start
 * (step_at); it goes where it plays from now on, modulo its own length (the song position's),
 * and the rest of the 64 empty. The take stays one take (RESTORE drops it all). */
static void loop_close(struct state *s, uint32_t end)
{
    unsigned n = end > s->loop_start ? end - s->loop_start : 1, k;
    float st[NSTEPS], ch[NSTEPS], tm[NSTEPS];
    n = n > NSTEPS ? NSTEPS : n;
    for (k = 0; k < NSTEPS; k++)
        st[k] = (float)ST_DEF, ch[k] = 0, tm[k] = 0;
    for (k = 0; k < n; k++) {
        uint32_t a = s->loop_start + k;
        st[a % n] = s->p[P_STEP + k], ch[a % n] = s->p[P_CHORD + k];
        tm[a % n] = s->p[P_TIME + k];
    }
    for (k = 0; k < NSTEPS; k++) {
        if (s->p[P_STEP + k] != st[k])
            param_out(s, P_STEP + k, st[k]);
        if (s->p[P_CHORD + k] != ch[k])
            param_out(s, P_CHORD + k, ch[k]);
        if (s->p[P_TIME + k] != tm[k])
            param_out(s, P_TIME + k, tm[k]);
    }
    param_out(s, P_LENGTH, (float)n);
    s->loop_end = 0, s->rs = MOD_RS_IDLE, s->wiping = 0;
}

static void play_step(struct state *s, unsigned i, uint32_t abs)
{
    unsigned c = (unsigned)ip(s, P_STEP + (int)i), kind = c >> 7 & 3, prev, vel, n = play_len(s), m, k, j;
    uint8_t nt[MAXNOTES], old[MAXNOTES];
    unsigned next = (unsigned)ip(s, P_STEP + (int)((i + 1) % (n ? n : 1)));
    uint32_t len = step_frames(s), gate;
    int hold = c & ST_SLIDE || (next >> 7 & 3) == K_TIE;   /* on into the next step */
    prev = s->step >= 0 ? (unsigned)ip(s, P_STEP + s->step) : 0;
    s->step = (int)i;
    (void)abs;
    if (s->rep_until && s->rs == MOD_RS_DUBBING && ip(s, P_RMODE) && abs + 1 >= s->rep_until
        && s->rep_first && abs + 1 >= s->rep_first + n) {   /* (and every step wiped once since it began) */
        param_out(s, P_RMODE, 0);           /* replaced a whole loop: dub from here (it wiped on, so what
                                             * was played in it was gone a loop later: the owner, 2026-12-01) */
        s->rep_until = 0;
    }
    if (s->rs == MOD_RS_DUBBING && ip(s, P_RMODE) && !s->rep_first)
        s->rep_first = abs + 1;             /* the replace's first step (wiped, or just written by hand) */
    if (s->wiping == 1) {                   /* NO held while recording: the steps it passes empty */
        s->wipe_seen++;
        erase_step(s, i);
        c = (unsigned)ip(s, P_STEP + (int)i), kind = K_REST;
    } else if (s->rs == MOD_RS_DUBBING && ip(s, P_RMODE) && s->live_skip != i + 1
               && !(s->rep_step == i + 1 && s->rep_abs == abs)) {
        erase_step(s, i);                   /* replace mode: old notes cleared as playhead passes */
        c = (unsigned)ip(s, P_STEP + (int)i), kind = K_REST;
    }
    gate = (uint32_t)((float)len * (float)(gate_of(c) + 1) / 4 * s->p[P_GATE] / 100.0f);
    if (!gate)
        gate = 1;
    if (kind == K_TIE) {                    /* the note before goes on */
        if (s->non)
            s->gate_left = hold ? 0 : gate;
        return;
    }
    if (kind != K_NOTE) {                   /* a rest: the note before ends as it would, */
        if (s->non && !s->gate_left)
            stop_cur(s);                    /* or now if it slid into the rest */
        return;
    }
    if (s->p[P_CHANCE] < 100.0f && s->live_skip != i + 1) {   /* chance: this time, a rest */
        s->rng ^= s->rng << 13, s->rng ^= s->rng >> 17, s->rng ^= s->rng << 5;
        if ((float)(s->rng >> 8) * (100.0f / 16777216.0f) >= s->p[P_CHANCE]) {
            if (s->non && !s->gate_left)
                stop_cur(s);
            return;
        }
    }
    if (s->long_gate && s->non && s->gate_left && !(prev & ST_SLIDE))
        ring_keep(s);                       /* held longer than its step: on beside this one */
    s->long_gate = gate_of(c) > 3;
    if (s->live_skip == i + 1) {            /* the key that made it already sounded */
        s->live_skip = 0;
        stop_cur(s);
        return;
    }
    vel = c & ST_ACC ? 127 : (unsigned)ip(s, P_VEL);
    n = step_notes(s, i, c, nt);
    m = s->rs >= MOD_RS_RECORDING;          /* recording: a key still held as the loop comes */
    for (k = j = 0; k < n; k++) {           /* round to its step sounds; the step doesn't again */
        unsigned x = nt[k];
        if (!(m && s->key_step[x] == i + 1))
            nt[j++] = (uint8_t)x;
    }
    n = j;
    if (s->non && prev & ST_SLIDE) {        /* legato: the new notes before the old ones end; */
        unsigned no = s->non;               /* one in both goes on */
        for (k = 0; k < no; k++)
            old[k] = s->on[k];
        for (k = 0; k < n; k++) {
            for (j = 0; j < no && old[j] != nt[k]; j++)
                ;
            if (j == no)
                emit(s, 0x90, nt[k], vel);
        }
        for (j = 0; j < no; j++) {
            for (k = 0; k < n && nt[k] != old[j]; k++)
                ;
            if (k == n)
                emit(s, 0x80, old[j], 0);
        }
    } else {
        stop_cur(s);
        for (k = 0; k < n; k++)
            ring_end(s, nt[k]), emit(s, 0x90, nt[k], vel);
    }
    for (k = 0; k < n; k++)
        s->on[k] = nt[k];
    s->non = n;
    s->gate_left = hold ? 0 : gate;         /* a slide or a tie after: held to the next step */
}

/* Step i's time as played, scaled by quantize: in frames off its tick (- early). */
static int32_t step_off(const struct state *s, unsigned i)
{
    float t = s->p[P_TIME + i], q = s->p[P_QUANT];
    if (t == 0.0f || q >= 100.0f)
        return 0;
    return (int32_t)(t * (1.0f - q / 100.0f) / TIME_UNIT * (float)step_frames(s));
}

/* The grid reached step i (its count abs): it plays now, or later by its time; and the next
 * plays before its own tick if its time is early. 0 off: as before the times (bit for bit). */
static void step_due(struct state *s, unsigned i, uint32_t abs, unsigned len)
{
    unsigned nx = (i + 1) % (len ? len : 1);
    int32_t off = step_off(s, i), noff = step_off(s, nx);
    int d;
    if ((d = s->due[0].i) >= 0)             /* the last late one, not yet out: now */
        s->due[0].i = -1, play_step(s, (unsigned)d, s->due[0].abs);
    if ((d = s->due[1].i) >= 0)             /* an early one the tick caught up with */
        s->due[1].i = -1, s->early = s->due[1].abs + 1, play_step(s, (unsigned)d, s->due[1].abs);
    if (s->early == abs + 1)                /* played already, early */
        s->early = 0;
    else if (off > 0)
        s->due[0].i = (int)i, s->due[0].abs = abs, s->due[0].left = (uint32_t)off;
    else
        play_step(s, i, abs);
    if (noff < 0) {
        uint32_t at = step_frames(s) - (uint32_t)-noff;
        s->due[1].i = (int)nx, s->due[1].abs = abs + 1, s->due[1].left = at ? at : 1;
    }
}

/* one clock tick */
static void on_tick(struct state *s)
{
    unsigned len = play_len(s), mode = (unsigned)ip(s, P_MODE);
    unsigned tps = step_ticks(s), plays = mode == M_RUN;
    s->ticks_all++;
    s->since = 0;
    if (!(plays && s->running))
        return;
    if (s->ext && s->host->time) {
        uint32_t p = s->host->time->pos;    /* run: the step is the song position's */
        if (p % tps == 0) {
            uint32_t a = p / tps;
            if (s->rs == MOD_RS_RECORDING && ((s->loop_end && a >= s->loop_end) || a - s->loop_start >= NSTEPS)) {
                loop_close(s, s->loop_end && s->loop_end - s->loop_start <= NSTEPS ? s->loop_end
                                                                                   : s->loop_start + NSTEPS);
                len = play_len(s);
            } else if (s->rs == MOD_RS_RECORDING)
                take_grows(s, a);
            s->abs_step = a, s->gstep = (int)step_at(s, a);
            step_due(s, (unsigned)s->gstep, a, len);
        }
        return;
    }
    if (s->gstep < 0 || ++s->ticks >= step_ticks(s)) {
        s->ticks = 0;
        s->abs_step++;
        s->gstep = s->gstep < 0 ? 0 : (s->gstep + 1) % (int)(len ? len : 1);
        step_due(s, (unsigned)s->gstep, s->abs_step, len);
    }
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    int was;
    if (i >= NP)
        return;
    if (i == P_MODE && x > M_RUN)           /* (a song from before the seam: its takes played) */
        x = M_RUN;
    was = ip(s, P_MODE);
    if (i == P_RMODE && x != s->p[i])       /* a replace begun anew: its loop counts from its first note */
        s->rep_until = s->rep_first = 0;
    s->p[i] = x;
    if (s->take_open && take_slot(i) >= 0)  /* the host's (a state, the step page): not the take's */
        s->take[take_slot(i)] = x;
    if (i == P_MODE && ip(s, P_MODE) != was) {
        if (s->rs == MOD_RS_RECORDING && s->host->time) {   /* off while a first take: to the end */
            uint32_t now = s->host->time->pos / step_ticks(s), b = bar_steps(s);    /* of its bar */
            loop_close(s, s->loop_start + ((now - s->loop_start) / b + 1) * b);
        }
        s->rs = MOD_RS_IDLE, s->wiping = 0;
        stop(s);
        s->step = s->gstep = -1, s->ticks = 0;
    }
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->step = s->gstep = -1;
    s->due[0].i = s->due[1].i = -1;
    s->rng = host->seed ? host->seed : 0x9E3779B9u;
    s->tick_len = MOD_RATE * 60 / (120 * 24);
    s->running = 1;
    return host->midi_out != 0;
}

static unsigned rec_flags(const struct state *s)
{
    return (ip(s, P_RACC) ? ST_ACC : 0) | (ip(s, P_RSLIDE) ? ST_SLIDE : 0) | ST_GATE((unsigned)ip(s, P_RGATE) & 3);
}

/* a take: the step nearest the song position; *ahead if it hasn't played yet; *abs its count */
static unsigned live_step(const struct state *s, int *ahead, uint32_t *abs)
{
    unsigned len = play_len(s), tps = step_ticks(s), i, frac;
    if (s->ext && s->host->time) {
        i = s->host->time->pos / tps, frac = s->host->time->pos % tps, *abs = i;
        *ahead = frac * 2 >= tps;
        *abs += (unsigned)*ahead;
        return step_at(s, *abs);
    }
    i = s->gstep < 0 ? 0 : (unsigned)s->gstep, frac = s->ticks, *abs = s->abs_step;
    *ahead = frac * 2 >= tps;
    *abs += (unsigned)*ahead;
    return (i + (unsigned)*ahead) % len;
}

/* How far from its step a key fell, in TIME_UNITs (- before it), from the tick and the frames
 * since: the step live_step chose (ahead: the next one) */
static int rec_offset(const struct state *s, int ahead)
{
    unsigned tps = step_ticks(s), frac;
    uint32_t sub = s->ext ? s->since : s->frames, tl = s->tick_len ? s->tick_len : 1;
    float at;
    int t;
    if (s->ext && s->host->time)
        frac = s->host->time->pos % tps;
    else
        frac = s->ticks;
    sub = sub < tl ? sub : tl - 1;
    at = ((float)frac * (float)tl + (float)sub) / ((float)tps * (float)tl) - (float)ahead;
    t = (int)(at * TIME_UNIT + (at < 0 ? -0.5f : 0.5f));
    return t < -TIME_UNIT / 2 ? -TIME_UNIT / 2 : t > TIME_UNIT / 2 ? TIME_UNIT / 2 : t;
}

/* a key let go in a take: held a step or more, the step it made keeps how long */
static void live_release(struct state *s, unsigned note)
{
    unsigned i = s->key_step[note], tps = step_ticks(s), q, c, alone = 0;
    uint32_t held = s->ticks_all - s->key_at[note];
    s->key_step[note] = 0;
    /* under a step: a short step keeps `rec gate` (a tap is about that); a step longer than a beat
     * keeps the key as held, by quarters (at 2/1 every key played a bar: the user, 2026-11-29) */
    if (!i-- || (held < tps && tps <= 24))
        return;
    c = (unsigned)ip(s, P_STEP + (int)i);
    if (c >> 7 & 3)
        return;                             /* not the note's any more */
    {
        uint8_t nt[MAXNOTES];
        unsigned n = step_notes(s, i, c, nt), k;
        for (k = 0; k < n && nt[k] != note; k++)
            ;
        if (k == n)
            return;
        alone = n == 1;
    }
    q = (held * 4 + tps / 2) / tps;         /* quarters of a step */
    q = q < 1 ? 1 : q > 32 ? 32 : q;
    {                                       /* never onto its own next time round: a mono voice */
        unsigned len = play_len(s), most = 4 * len - 1;   /* would slide */
        q = q > most ? most : q;            /* into it, one note for ever (2026-11-08, a latch) */
    }
    if (gate_of(c) == q - 1 || (!alone && gate_of(c) > q - 1))
        return;                             /* a chord: the longest of its keys; a note alone: as held */
    param_out(s, P_STEP + i, (float)((c & ~ST_GATE_MASK) | ST_GATE(q - 1)));
}

/* note on top of what step i has: its only note on a rest or a tie, else into its chord */
static void add_note(struct state *s, unsigned i, unsigned note)
{
    unsigned c = (unsigned)ip(s, P_STEP + (int)i), n = 0, k;
    uint8_t nt[MAXNOTES + 1];
    if (c >> 7 & 3) {                       /* its first note: when it was played, too */
        c = note | rec_flags(s);
        if (s->p[P_TIME + i] != (float)s->rec_time)
            param_out(s, P_TIME + i, (float)s->rec_time);
    } else
        n = step_notes(s, i, c, nt);
    for (k = 0; k < n && nt[k] != note; k++)
        ;
    if (k == n)
        nt[n++] = (uint8_t)note;
    put_notes(s, i, c, nt, n);
}

/* the wipe's key: a note out of every step; a step with other notes keeps those, one with none rests */
static void clear_note(struct state *s, unsigned note)
{
    unsigned i, k, j, n;
    uint8_t nt[MAXNOTES];
    for (i = 0; i < NSTEPS; i++) {
        unsigned c = (unsigned)ip(s, P_STEP + (int)i);
        if (c >> 7 & 3)
            continue;
        n = step_notes(s, i, c, nt);
        for (k = j = 0; k < n; k++)
            if (nt[k] != note)
                nt[j++] = nt[k];
        if (j == n)
            continue;
        if (j)
            put_notes(s, i, c, nt, j);
        else
            param_out(s, P_STEP + i, (float)((c & ~(511u | ST_N2_MASK)) | 60 | K_REST << 7));
    }
    for (k = 0; k < s->non; k++)
        if (s->on[k] == note) {
            emit(s, 0x80, note, 0);
            s->on[k] = s->on[--s->non];
            break;
        }
    ring_end(s, note);
}

/* back to the steps as the take began (MOD_REC_RESTORE) */
static void take_drop(struct state *s)
{
    unsigned k;
    if (!s->take_open)
        return;
    stop(s);
    for (k = 0; k < TAKE_N; k++)
        if (s->p[take_param(k)] != s->take[k])
            param_out(s, take_param(k), s->take[k]);
    s->take_open = s->take_changed = 0;
}

/* the steps and chords as the wipe began, back (NO tapped, or a key that narrows it) */
static void wipe_back(struct state *s)
{
    unsigned k;
    for (k = 0; k < WIPE_N; k++)
        if (s->p[P_STEP + k] != s->wipe[k])
            param_out(s, P_STEP + k, s->wipe[k]);
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned type = st & 0xF0;
    int on = type == 0x90 && d2, off = type == 0x80 || (type == 0x90 && !d2);
    if (type == 0xB0 && (d1 == 123 || d1 == 120)) {
        stop(s);
        emit(s, st, d1, d2);
        return;
    }
    if (s->wiping && (on || off)) {         /* NO held + a key: only that note, the keys not heard */
        if (on) {
            if (s->wiping == 1)             /* what the steps lost before it comes back */
                wipe_back(s), s->wiping = 2;
            clear_note(s, d1 & 127);
        } else if (s->thru[d1 & 127])       /* held from before the wipe: its off goes */
            s->thru[d1 & 127] = 0, emit(s, st, d1, d2);
        return;
    }
    if (on || off)
        s->thru[d1 & 127] = (uint8_t)on;
    if (s->rs >= MOD_RS_RECORDING && on && s->running && ip(s, P_MODE) == M_RUN) {
        int ahead;                          /* a take: onto the nearest step, added (or replacing) */
        uint32_t abs;
        unsigned i = live_step(s, &ahead, &abs);
        if (s->rs == MOD_RS_DUBBING && ip(s, P_RMODE) && (s->rep_step != i + 1 || s->rep_abs != abs)) {
            if (ahead)                      /* early key: clear old step before writing new chord */
                erase_step(s, i);
            s->rep_step = i + 1, s->rep_abs = abs;
        }
        if (s->rs == MOD_RS_DUBBING && ip(s, P_RMODE) && !s->rep_until) {
            unsigned b = bar_steps(s), n = play_len(s), from = n <= b ? 0 : i / b * b;
            s->rep_until = abs - (i - from) + n + 1;  /* the first note: a loop from its bar's start */
        }
        s->rec_time = rec_offset(s, ahead);
        add_note(s, i, d1 & 127);
        s->rec_time = 0;
        s->key_step[d1 & 127] = (uint8_t)(i + 1), s->key_at[d1 & 127] = s->ticks_all;
        if (ahead)
            s->live_skip = i + 1;
    }
    if (off && s->key_step[d1 & 127])
        live_release(s, d1 & 127);
    emit(s, st, d1, d2);
}

/* what 0: the step playing, -1 none */
/* 0: the step playing; on a step of two beats or more (a 1-step 4/1 seq in a polymeter can't
 * be timed by its step alone: the user, 2026-11-30), 1: the beat within it, 2: its beats */
static int pos(void *mem, unsigned what)
{
    const struct state *s = mem;
    unsigned tps = step_ticks(s), in;
    if (!s->running || s->step < 0 || what > 2)
        return -1;
    if (!what)
        return s->step;
    if (tps < 48)
        return -1;
    if (what == 2)
        return (int)(tps / 24);
    in = s->ext && s->host->time ? s->host->time->pos % tps : s->ticks;
    return (int)(in / 24);
}

/* The record seam (module.h, MOD_REC_...): the host's verb; the state after it. */
static int record(void *mem, unsigned verb)
{
    struct state *s = mem;
    unsigned k;
    switch (verb) {
    case MOD_REC_ARM:
        if (s->rs == MOD_RS_IDLE)
            s->rs = MOD_RS_ARMED;
        break;
    case MOD_REC_START:
        if (s->rs >= MOD_RS_RECORDING)
            break;
        if (!ip(s, P_LENGTH) && !(has_time(s) && all_rests(s) && ip(s, P_MODE) == M_RUN))
            param_out(s, P_LENGTH, (float)OPEN_LEN);    /* a dub over what "rec" plays: said (not the take's) */
        take_begin(s);
        s->rs = MOD_RS_DUBBING;
        if (has_time(s) && all_rests(s) && !ip(s, P_LENGTH) && ip(s, P_MODE) == M_RUN) {
            int ahead;                      /* a first take (the length "rec"): open from the */
            uint32_t abs;                   /* step it starts on; a length set is kept (a dub) */
            live_step(s, &ahead, &abs);
            s->loop_start = abs, s->loop_end = 0, s->rs = MOD_RS_RECORDING;
            take_grows(s, abs);
        }
        if (s->running && ip(s, P_MODE) == M_RUN) {     /* the keys held are in it, from its first */
            int ahead;                      /* step (the first key from a stop, one just before the */
            uint32_t abs;                   /* grid line); heard already, not played again */
            unsigned i = live_step(s, &ahead, &abs), any = 0;
            for (k = 0; k < 128; k++)
                if (s->thru[k]) {
                    if (!any && s->rs == MOD_RS_DUBBING && ip(s, P_RMODE))
                        erase_step(s, i), s->rep_step = i + 1, s->rep_abs = abs;
                    any = 1;
                    add_note(s, i, k);
                    s->key_step[k] = (uint8_t)(i + 1), s->key_at[k] = s->ticks_all;
                }
        }
        break;
    case MOD_REC_END:
        if (s->rs == MOD_RS_RECORDING && s->host->time) {   /* at the end of its bar */
            uint32_t now = s->host->time->pos / step_ticks(s), b = bar_steps(s), end;
            end = s->loop_start + ((now - s->loop_start) / b + 1) * b;
            if (!s->loop_end)
                s->loop_end = end - s->loop_start > NSTEPS ? s->loop_start + NSTEPS : end;
            if (!s->running)                /* stopped: no tick will close it */
                loop_close(s, s->loop_end);
        } else if (s->rs != MOD_RS_RECORDING)
            s->rs = MOD_RS_IDLE, s->wiping = 0, s->rep_step = 0;
        break;
    case MOD_REC_WIPE:
        if (s->rs < MOD_RS_RECORDING || s->wiping)
            break;
        for (k = 0; k < WIPE_N; k++)
            s->wipe[k] = s->p[P_STEP + k];
        s->wiping = 1, s->wipe_seen = 0, s->wipe_need = 1;
        if (s->running && ip(s, P_MODE) == M_RUN) {
            int ahead;                      /* the nearest step too, as heard */
            uint32_t abs;
            unsigned i = live_step(s, &ahead, &abs);
            erase_step(s, i);
            s->wipe_need = ahead ? 2 : 1;   /* (one ahead is played, and so passed, at once: not yet a hold) */
            if (!ahead)
                stop_cur(s);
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
        take_drop(s);
        s->rs = MOD_RS_IDLE, s->loop_end = 0;
        break;
    }
    return (int)(s->rs | (s->take_open && s->take_changed ? MOD_RS_TAKE : 0)
                 | (s->wiping == 1 && s->wipe_seen >= s->wipe_need ? MOD_RS_WIPED : 0));
}

/* From one event to the next, not a frame at a time: a frame at a time, with the ring's 32
 * looked at each frame, was 2000 turns a block, and three seqs took 85 % with the rest of a
 * song (2026-11-04). The same events, in the same order, as frame by frame. */
static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    while (frames) {
        uint32_t n = frames;
        unsigned k;
        int gate = s->non && s->gate_left;
        if (gate && s->gate_left < n)
            n = s->gate_left;
        for (k = 0; k < NRING; k++)
            if (s->ring[k].left && s->ring[k].left < n)
                n = s->ring[k].left;
        for (k = 0; k < 2; k++)
            if (s->due[k].i >= 0 && s->due[k].left < n)
                n = s->due[k].left;
        if (!s->ext) {
            uint32_t t = s->frames + 1 >= s->tick_len ? 1 : s->tick_len - s->frames;
            if (t < n)
                n = t;
        }
        frames -= n;
        s->since += n;
        if (gate && !(s->gate_left -= n))
            stop_cur(s);
        for (k = 0; k < NRING; k++)
            if (s->ring[k].left && !(s->ring[k].left -= n))
                emit(s, 0x80, s->ring[k].note, 0);
        for (k = 0; k < 2; k++) {           /* a step off its tick: when its time comes */
            int d = s->due[k].i;
            if (d >= 0 && !(s->due[k].left -= n)) {
                s->due[k].i = -1;
                if (k)
                    s->early = s->due[k].abs + 1;
                play_step(s, (unsigned)d, s->due[k].abs);
            }
        }
        if (!s->ext && (s->frames += n) >= s->tick_len) {
            s->frames = 0;
            on_tick(s);
        }
    }
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    s->ext = 1;
    if (ev == MOD_CLK_START) {
        s->running = 1, s->step = s->gstep = -1, s->ticks = 0;
        stop(s);
    } else if (ev == MOD_CLK_CONTINUE) {
        s->running = 1;                     /* on from the song position */
    } else if (ev == MOD_CLK_STOP) {
        s->running = 0;
        stop(s);
    } else if (ev == MOD_CLK_TICK) {
        if (arg)
            s->tick_len = arg;
        on_tick(s);
    }
}

static const char *label(unsigned i, float x)
{
    static const char *const modes[2] = { "off", "run" }, *const rates[10] = { "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/8T", "1/16",
        "1/16T", "1/32" }, *const gates[4] = { "1/4", "1/2", "3/4", "full" }, *const names[12] = { "C", "C#", "D", "D#",
        "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static char buf[8];                     /* the host copies it at once */
    unsigned v = (unsigned)mod_round(x), n, k = 0;
    const char *q;
    int o;
    switch (i) {
    case P_MODE:   return v < 2 ? modes[v] : 0;
    case P_RATE: {
        int r = mod_round(x);
        return r >= -4 && r < 6 ? rates[r + 4] : 0;
    }
    case P_RGATE:                           /* up to a step as before, then in steps */
        if (v < 4)
            return gates[v];
        if (v > 31)
            return 0;
        buf[k++] = (char)('0' + (v + 1) / 4);
        if ((v + 1) % 4)
            buf[k++] = '.', buf[k++] = "0257"[(v + 1) % 4], buf[k++] = (v + 1) % 4 == 2 ? 0 : '5';
        buf[k] = 0;
        return buf;
    case P_LENGTH: return v ? 0 : "rec";
    case P_RACC:   return v ? "accent" : "off";
    case P_RSLIDE: return v ? "slide" : "off";
    case P_RMODE:  return v ? "over" : "dub";
    }
    if (i < P_STEP || i >= P_CHORD)        /* a chord's bits: a number */
        return 0;
    if ((v >> 7 & 3) == K_REST || (v >> 7 & 3) == 3)
        return "rest";
    if ((v >> 7 & 3) == K_TIE)
        q = "tie";
    else
        q = names[(v & 127) % 12];
    while (*q)
        buf[k++] = *q++;
    if (!(v >> 7 & 3)) {
        n = v & 127, o = (int)(n / 12) - 1;
        if (o < 0)
            buf[k++] = '-', o = -o;
        buf[k++] = (char)('0' + o);
        if (v >> 13 & 255)
            buf[k++] = '+';
    }
    if (v & ST_ACC)
        buf[k++] = '!';
    if (v & ST_SLIDE)
        buf[k++] = '~';
    if (gate_of(v) > 3 && k < 6)
        buf[k++] = '>';
    else if (gate_of(v) != 1 && k < 6 && !(v >> 13 & 255))
        buf[k++] = (char)('1' + gate_of(v));
    buf[k < 6 ? k : 6] = 0;
    return buf;
}

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "seq", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_REC_NOTES, clock, label, record,
    "Up to 64 steps: REC records in time as it plays (length rec: the take sets it), the step page writes them.",
    0, pos,
    0, 0, 0, 0,                             /* voices; pages */
    0, 0, 0,                                /* grid */
    1 + P_MODE,                             /* status: off, run */
};
