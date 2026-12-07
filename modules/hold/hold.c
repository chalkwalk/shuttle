/* hold: the notes you play, held (msdk/module.h; docs/design/2026-12-03-hold-design.md). It took
 * the place of Shuttle's latch, so a chord that drives an arp or a drone is part of the patch,
 * can be seen as a stage, and can be locked against a stray key.
 *   - freeze off, it latches: the first key after all were up starts a new set, keys pressed
 *     while others are held add to it, letting go changes nothing.
 *   - freeze on, the set is locked. pass on, keys sound over it while held; pass off, they
 *     are ignored. Turning freeze off with keys held makes them the set (a takeover by hand).
 *   - restart: a key pressed on a note already sounding plays it again (off, then on at the
 *     new velocity); off, it goes on. Only a key press restarts: a setting never does.
 * What sounds is worked out from the settings, the set and the keys held, and only the
 * difference goes out: a note that should go on gets no off. Stopped, the set is silent (keys
 * still sound, so a stopped player hears what they play); started, it sounds again.
 * The set is 16 hidden parameters (note * 128 + velocity, 0 empty): a track's states keep only
 * parameters, so this way each state has its own, as seq's steps are kept.
 * In SOURCE it holds the keys; in MIDI FX what the stage before it plays.
 * SPDX-License-Identifier: MIT */
#include "module.h"
#include "modtime.h"

#define NSET            16

enum { P_FREEZE, P_PASS, P_RESTART, P_SET, NP = P_SET + NSET };

#define SETP(nm) { nm, "", 0, 16383, 0, MOD_INT, MOD_P_HIDDEN | MOD_P_NO_GLIDE }
static const struct mod_param params[NP] = {
    { "freeze",  "", 0, 1, 0, MOD_INT, MOD_P_HOLD },
    { "pass",    "", 0, 1, 1, MOD_INT },    /* frozen: the keys sound over the set */
    { "restart", "", 0, 1, 1, MOD_INT },    /* a key on a sounding note plays it again */
    SETP("note 1"), SETP("note 2"), SETP("note 3"), SETP("note 4"),
    SETP("note 5"), SETP("note 6"), SETP("note 7"), SETP("note 8"),
    SETP("note 9"), SETP("note 10"), SETP("note 11"), SETP("note 12"),
    SETP("note 13"), SETP("note 14"), SETP("note 15"), SETP("note 16"),
};

struct state {
    const struct mod_host *host;
    float p[NP];
    uint8_t key[128];                       /* the keys held: their velocities, 0 up */
    uint8_t snd[128];                       /* what we sound: velocities, 0 none */
    uint8_t sv[128];                        /* the set by note: its velocities, 0 not in it (a panic's
                                             * 128 offs on three tracks made late blocks when each
                                             * searched the set: the unit, 2026-12-04) */
    unsigned nkeys;
    int running;                            /* the transport plays */
    int dirty;                              /* a setting changed: the difference at the next tick */
};

static int on_(const struct state *s, unsigned i) { return s->p[i] > 0.5f; }
static unsigned setv(const struct state *s, unsigned k) { return (unsigned)(s->p[P_SET + k] + 0.5f); }

static void emit(struct state *s, unsigned st, unsigned d1, unsigned d2)
{
    s->host->midi_out(s->host->host_ctx, st, d1, d2);
}

/* Note n's velocity in the set, 0 if not in it */
static unsigned set_vel(const struct state *s, unsigned n) { return s->sv[n]; }

/* The set by note again, from its 16 parameters (the first of a note wins, as before) */
static void set_index(struct state *s)
{
    unsigned k, v;
    for (k = 0; k < 128; k++)
        s->sv[k] = 0;
    for (k = NSET; k-- > 0;)
        if ((v = setv(s, k)))
            s->sv[v >> 7 & 127] = (uint8_t)(v & 127 ? v & 127 : 1);
}

/* Slot k of the set, written back for the host to keep (a state's own) */
static void set_put(struct state *s, unsigned k, unsigned v)
{
    if (setv(s, k) == v)
        return;
    s->p[P_SET + k] = (float)v;
    set_index(s);
    if (s->host->param_out)
        s->host->param_out(s->host->host_ctx, P_SET + k, (float)v);
}

/* What note n should sound at now: the set while playing; the keys held if they are heard
 * (latching, or frozen with pass on); stopped, only keys */
static unsigned want(const struct state *s, unsigned n)
{
    unsigned sv = set_vel(s, n);
    int heard = !on_(s, P_FREEZE) || on_(s, P_PASS);
    if (sv && s->running)
        return sv;
    if (s->key[n] && heard && (on_(s, P_FREEZE) || !s->running))
        return s->key[n];
    return 0;
}

/* Only the difference goes out: a note that should go on is left alone */
static void sync_one(struct state *s, unsigned n)
{
    unsigned w = want(s, n);
    if (s->snd[n] && !w)
        emit(s, 0x80, n, 0), s->snd[n] = 0;
    else if (!s->snd[n] && w)
        emit(s, 0x90, n, w), s->snd[n] = (uint8_t)w;
}

static void sync(struct state *s)
{
    unsigned n;
    for (n = 0; n < 128; n++)
        sync_one(s, n);
    s->dirty = 0;
}

/* The keys held become the set, low first (16 at most) */
static void take_hands(struct state *s)
{
    unsigned n, k = 0;
    for (n = 0; n < 128 && k < NSET; n++)
        if (s->key[n])
            set_put(s, k++, n << 7 | s->key[n]);
    for (; k < NSET; k++)
        set_put(s, k, 0);
}

static void set_param(void *mem, unsigned i, float x)
{
    struct state *s = mem;
    int was;
    if (i >= NP)
        return;
    was = on_(s, i);
    s->p[i] = x;
    if (i >= P_SET)
        set_index(s);
    if (i == P_FREEZE && was && !on_(s, i) && s->nkeys)
        take_hands(s);
    s->dirty = 1;                           /* no output here: a recall writes several in a row */
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i;
    s->host = host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    set_index(s);
    s->running = host->time ? mt_running(host) : 1;  /* (a host with no timeline: always) */
    return host->midi_out != 0;
}

static void note_on(struct state *s, unsigned n, unsigned v)
{
    int was_none = s->nkeys == 0;
    if (!s->key[n])
        s->nkeys++;
    s->key[n] = (uint8_t)v;
    if (!on_(s, P_FREEZE)) {
        if (was_none) {                     /* a new set */
            unsigned k;
            set_put(s, 0, n << 7 | v);
            for (k = 1; k < NSET; k++)
                set_put(s, k, 0);
        } else if (!set_vel(s, n)) {        /* added, if there is room */
            unsigned k;
            for (k = 0; k < NSET && setv(s, k); k++)
                ;
            if (k < NSET)
                set_put(s, k, n << 7 | v);
        }
    }
    if (on_(s, P_RESTART) && (!on_(s, P_FREEZE) || on_(s, P_PASS)) && s->snd[n] && want(s, n))
        emit(s, 0x80, n, 0), emit(s, 0x90, n, v), s->snd[n] = (uint8_t)v;
    sync(s);
}

static void midi_in(void *mem, unsigned st, unsigned d1, unsigned d2)
{
    struct state *s = mem;
    unsigned n = d1 & 127, c = st & 0xF0;
    if (c == 0x90 && d2) {
        note_on(s, n, d2);
        return;
    }
    if (c == 0x80 || c == 0x90) {           /* a key up changes only its own note */
        if (s->key[n])
            s->key[n] = 0, s->nkeys--;
        if (s->dirty)
            sync(s);
        else
            sync_one(s, n);
        return;
    }
    if (c == 0xB0 && (d1 == 120 || d1 == 123)) {    /* all notes off: the keys, not the set */
        for (n = 0; n < 128; n++)
            s->key[n] = 0;
        s->nkeys = 0;
        sync(s);
    }
    emit(s, st, d1, d2);                    /* bend, CCs, pressure: always on */
}

static void tick(void *mem, unsigned frames)
{
    struct state *s = mem;
    (void)frames;
    if (s->host->time && mt_running(s->host) != s->running)
        s->running = mt_running(s->host), s->dirty = 1;
    if (s->dirty)
        sync(s);
}

static void clock(void *mem, unsigned ev, unsigned arg)
{
    struct state *s = mem;
    (void)arg;
    if (ev == MOD_CLK_STOP)
        s->running = 0, sync(s);
    else if (ev == MOD_CLK_START || ev == MOD_CLK_CONTINUE)
        s->running = 1, sync(s);
}

static const uint8_t page_map[4] = { P_FREEZE, P_PASS, P_RESTART, MOD_PAGE_NONE };  /* (the set: on no page) */
static const char *const page_names[1] = { "play" };

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_MIDI, "hold", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, 0, 0, 0, 0, midi_in, tick,
    0, MOD_F_MFX, clock, 0, 0,              /* MIDI FX too: holds what the stage before plays */
    "Holds the notes you play: latches them, or freezes them so no key changes them.",
    0, 0,                                   /* expr, pos */
    0, 1, page_map, page_names,             /* voices; pages */
};
