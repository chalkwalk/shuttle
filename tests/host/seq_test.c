/* Host test of modules/seq: steps of C4 play every sixteenth for half a step on the
 * host's clock; steps set as Shuttle's step entry writes them play back (a tie one long
 * note, an accent at 127, a slide legato, a chord on and off together), round their length;
 * all notes off stops; labels fit a cell. The record seam (module.h, docs/ux/PLAN.md 2.4):
 * a take records keys in time onto the nearest step and adds (dub), keeps a held key's length
 * and how far off its step it fell; a first take on an empty seq sets the length by the
 * recording, ending at its bar; NO's wipe empties what passes (a tap brings it back, a key
 * only that note); RESTORE undoes the last take; the state is asked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
extern const struct mod_desc seq_desc;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: seq: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define TICK            1000                /* frames a tick: 120 BPM */
#define TOP(n)          (8192 * ((n) + 1))  /* a chord's top note, in its step */
#define ST_DEF_T        (60 + 128 + 2048)   /* a rest, as a new seq's */

static const struct mod_desc *d = &seq_desc;
static struct { unsigned st, n, v; uint32_t at; } ev[256];
static unsigned nev;
static uint32_t now;
static float value[256];
static unsigned changed;
static void midi_out(void *ctx, unsigned st, unsigned n, unsigned v)
{
    (void)ctx;
    if (nev < 256)
        ev[nev].st = st & 0xF0, ev[nev].n = n, ev[nev].v = v, ev[nev].at = now;
    nev++;
}
static void param_out(void *ctx, unsigned i, float v)
{
    (void)ctx;
    CHECK(i < 256, "param %u", i);
    value[i] = v, changed++;
}
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, param_out };
static _Alignas(8) unsigned char mem[4096];

static unsigned param(const char *name)
{
    unsigned i;
    for (i = 0; i < d->nparams && strcmp(d->params[i].name, name); i++)
        ;
    CHECK(i < d->nparams, "no %s", name);
    return i;
}
static void set(const char *name, float v) { d->set_param(mem, param(name), v); }
/* the step length by its word ("1/16", "1/8.", "1/4T"): the list's index (msdk/steprate.h) */
static float len_of(const char *w)
{
    unsigned p = param("step len");
    int i;
    for (i = (int)d->params[p].min; i <= (int)d->params[p].max; i++)
        if (d->label(p, (float)i) && !strcmp(d->label(p, (float)i), w))
            return (float)i;
    CHECK(0, "no step length %s", w);
    return 0;
}

static void fresh(void)
{
    CHECK(d->state_size <= sizeof mem, "state %u", d->state_size);
    memset(mem, 0, sizeof mem);
    CHECK(d->create(mem, &host), "create");
    nev = 0, now = 0;
    d->clock(mem, MOD_CLK_START, 0);
    for (unsigned i = 0; i < 16; i++)       /* C4, half a step: what these tests expect */
        d->set_param(mem, 8 + i, 60 + 2048);
}

/* n ticks of the host's clock, the frames between them first (as Shuttle calls them) */
static void run(unsigned n)
{
    unsigned f;
    while (n--) {
        for (f = 0; f < TICK; f++)          /* a frame at a time, so the note-offs have their frame */
            now++, d->tick(mem, 1);
        d->clock(mem, MOD_CLK_TICK, TICK);
    }
}

static void key(unsigned on, unsigned n) { d->midi_in(mem, on ? 0x90 : 0x80, n, on ? 100 : 0); }
static int rec(unsigned verb) { return d->record(mem, verb) & 0xFF; }   /* the state, without MOD_RS_TAKE */
static int rs(void) { return d->record(mem, MOD_REC_STATE) & 0xFF; }
/* steps 1-16 rests (as a new seq's), the host's copy too */
static void rests(void)
{
    for (unsigned z = 0; z < 16; z++)
        d->set_param(mem, 8 + z, ST_DEF_T), value[8 + z] = ST_DEF_T;
}

int main(void)
{
    unsigned i, k, ons;
    memset(mem, 0, sizeof mem);             /* as loaded: all rests, nothing plays */
    CHECK(d->create(mem, &host), "create");
    nev = 0, now = 0;
    for (i = 0; i < d->nparams; i++)
        d->set_param(mem, i, d->params[i].def);
    d->clock(mem, MOD_CLK_START, 0);
    d->clock(mem, MOD_CLK_TICK, TICK);
    run(6 * 8 + 3);
    for (i = ons = 0; i < nev; i++)
        ons += (ev[i].st & 0xF0) == 0x90;
    CHECK(ons == 0, "a new seq played %u notes", ons);
    fresh();                                /* C4 each sixteenth, half a step */
    d->clock(mem, MOD_CLK_TICK, TICK);       /* the first tick: step 1 at once */
    run(6 * 8 + 3);
    for (i = ons = 0; i < nev; i++)
        if (ev[i].st == 0x90) {
            CHECK(ev[i].n == 60 && ev[i].v == 90 && ev[i].at == 6000 * ons, "note %u: %u vel %u at %u", ons, ev[i].n, ev[i].v,
                  ev[i].at);
            CHECK(i + 1 < nev && ev[i + 1].st == 0x80 && ev[i + 1].at - ev[i].at == 3000, "gate: off at %u", ev[i + 1].at);
            ons++;
        }
    CHECK(ons == 9, "%u notes in 8 steps' time", ons);

    CHECK(d->flags & MOD_F_REC_NOTES && d->record, "seq records notes: the flag and the seam");
    fresh();                                /* steps as Shuttle's step entry writes them: D4, rest, E4
                                             * tied on, G4 accented and sliding, A4 three quarters */
    {
        unsigned s0 = param("step 1"), want[6] = { 62 + 2048, 128 + 2048, 64 + 2048, 256 + 2048, 67 + 512 + 1024 + 2048,
                                                   69 + 2 * 2048 };
        for (k = 0; k < 6; k++)
            d->set_param(mem, s0 + k, (float)want[k]);
        set("length", 6);
        for (k = 0; k < 6; k++)
            CHECK(!strcmp(d->label(s0 + k, (float)want[k]), k == 1 ? "rest" : k == 3 ? "tie" : k == 4 ? "G4!~" : k == 5 ? "A43" :
                                                                       k == 0 ? "D4" : "E4"),
                  "label of step %u: %s", k + 1, d->label(s0 + k, (float)want[k]));
    }
    set("mode", 1);                         /* run it: round 6 steps */
    nev = 0;
    d->clock(mem, MOD_CLK_START, 0);
    d->clock(mem, MOD_CLK_TICK, TICK);
    run(6 * 12 - 1);
    {
        static const struct { unsigned st, n, v, at; } want[] = {
            { 0x90, 62, 90, 0 }, { 0x80, 62, 0, 3000 },               /* D4 half a step; the rest */
            { 0x90, 64, 90, 12000 }, { 0x80, 64, 0, 21000 },          /* E4 and its tie: 1.5 steps */
            { 0x90, 67, 127, 24000 }, { 0x90, 69, 90, 30000 }, { 0x80, 67, 0, 30000 },     /* G4 slides into A4 */
            { 0x80, 69, 0, 34500 },                                   /* A4: three quarters */
            { 0x90, 62, 90, 36000 },                                  /* round again */
        };
        for (k = 0; k < sizeof want / sizeof want[0]; k++)
            CHECK(k < nev && ev[k].st == want[k].st && ev[k].n == want[k].n && ev[k].v == want[k].v && ev[k].at == want[k].at,
                  "event %u: %02x %u %u at %u, want %02x %u %u at %u", k, ev[k].st, ev[k].n, ev[k].v, ev[k].at, want[k].st,
                  want[k].n, want[k].v, want[k].at);
    }

    fresh();                                /* all notes off */
    d->clock(mem, MOD_CLK_TICK, TICK);
    nev = 0;
    d->midi_in(mem, 0xB0, 123, 0);
    CHECK(nev == 2 && ev[0].st == 0x80 && ev[1].st == 0xB0, "all notes off: %u", nev);

    for (i = 0; i < d->nparams; i++)
        for (k = (unsigned)d->params[i].min; k <= (unsigned)d->params[i].max; k++) {
            const char *l = d->label(i, (float)k);
            CHECK(!l || strlen(l) <= 6, "label %s", l);
        }
    CHECK(!strcmp(d->label(param("step 1"), d->params[param("step 1")].def), "rest"), "default step: a rest shown as %s", d->label(param("step 1"), d->params[param("step 1")].def));
    fresh();                                /* a chord step: both notes, on and off together */
    {
        unsigned s0 = param("step 1");
        set("step 1", 36 + 2048 + TOP(42)), set("chord 1", 0), set("step 2", 38 + 2048), set("length", 2);
        CHECK(!strcmp(d->label(s0, 36 + 2048 + TOP(42)), "C2+"), "chord label %s", d->label(s0, 36 + 2048 + TOP(42)));
    }
    nev = 0;
    d->clock(mem, MOD_CLK_START, 0);
    d->clock(mem, MOD_CLK_TICK, TICK);
    run(5);
    CHECK(nev == 4 && ev[0].st == 0x90 && ev[0].n == 36 && ev[1].st == 0x90 && ev[1].n == 42
          && ev[2].st == 0x80 && ev[3].st == 0x80 && ev[2].at == ev[3].at, "two notes: %u events", nev);

    fresh();                                /* a take: a key lands on the nearest step */
    rests();
    d->clock(mem, MOD_CLK_START, 0);
    CHECK(rs() == MOD_RS_IDLE, "a new seq's state %d", rs());
    CHECK(rec(MOD_REC_START) == MOD_RS_DUBBING, "a take without the host's timeline: dub (%d)", rs());
    d->clock(mem, MOD_CLK_TICK, TICK);       /* step 1 */
    run(6 * 3 + 1);                         /* step 4, a tick in: nearest is 4 */
    nev = 0, value[param("step 4")] = 0;
    key(1, 64), key(0, 64);
    CHECK(nev == 2 && value[param("step 4")] == (float)(64 + 2048), "dub, late: step 4 = %g, %u events",
          value[param("step 4")], nev);
    run(4);                                 /* step 4, 5 ticks in: nearest is 5, not played yet */
    key(1, 67), key(0, 67);
    CHECK(value[param("step 5")] == (float)(67 + 2048), "dub, early: step 5 = %g", value[param("step 5")]);
    d->set_param(mem, param("step 4"), 64 + 2048), d->set_param(mem, param("step 5"), 67 + 2048);
    nev = 0;
    run(2);                                 /* step 5 arrives: the key already played it */
    CHECK(nev == 0, "dub: step 5 played on top of its key, %u events", nev);
    run(6 * 16);                            /* next time round: steps 4 and 5 play */
    for (i = ons = 0; i < nev; i++)
        ons += ev[i].st == 0x90 && (ev[i].n == 64 || ev[i].n == 67);
    CHECK(ons == 2, "dub: %u of the two notes came round", ons);
    d->set_param(mem, param("step 5"), 67 + 2048);
    {                                       /* NO + a key while recording (the wipe, then a key): that
                                             * note out of every step; what the wipe took before comes back */
        unsigned two = 60 + 2048 + 8192 * (64 + 1), other = 64 + 2048 + 8192 * (60 + 1), heard = 0;
        d->set_param(mem, param("step 1"), 60 + 2048), d->set_param(mem, param("step 2"), (float)two);
        d->set_param(mem, param("step 3"), (float)other), d->set_param(mem, param("step 6"), 67 + 512 + 2048);
        value[param("step 6")] = -1;
        CHECK(rec(MOD_REC_WIPE) == MOD_RS_DUBBING, "wiping: still dubbing (%d)", rs());
        nev = 0;
        key(1, 60), key(0, 60);
        for (i = 0; i < nev; i++)
            heard += ev[i].n == 60 && ev[i].st == 0x90;
        CHECK(!heard, "wipe + a key: the key heard");
        CHECK(value[param("step 1")] == (float)(60 + 128 + 2048), "cleared: step 1 = %g, want a rest", value[param("step 1")]);
        CHECK(value[param("step 2")] == (float)(64 + 2048), "cleared the first of two: %g", value[param("step 2")]);
        CHECK(value[param("step 3")] == (float)(64 + 2048), "cleared the second of two: %g", value[param("step 3")]);
        CHECK(value[param("step 6")] == -1, "cleared another note");
        rec(MOD_REC_WIPE_END);
        rec(MOD_REC_END);
        CHECK(rs() == MOD_RS_IDLE, "ended: %d", rs());
        d->set_param(mem, param("step 1"), 60 + 2048), value[param("step 1")] = -1;
        CHECK(rec(MOD_REC_WIPE) == MOD_RS_IDLE, "a wipe while only playing");
        nev = 0;
        key(1, 60), key(0, 60);
        CHECK(value[param("step 1")] == -1 && nev == 2, "a key out of a take: step 1 %g, %u events", value[param("step 1")], nev);
        rec(MOD_REC_WIPE_END);
    }
    set("length", 64);
    set("step 64", 72 + 2048);
    nev = 0;
    d->clock(mem, MOD_CLK_START, 0);
    d->clock(mem, MOD_CLK_TICK, TICK);
    run(6 * 63 + 1);
    for (i = ons = 0; i < nev; i++)
        ons += ev[i].st == 0x90 && ev[i].n == 72;
    CHECK(ons == 1, "step 64 played %u times", ons);
    CHECK(d->pos(mem, 0) == 63, "pos %d", d->pos(mem, 0));

    {                                       /* slow rates: 1/1 is a step a bar */
        unsigned i, ons = 0;
        fresh();
        set("step len", len_of("1/1")), set("length", 4);
        run(96 * 4);
        for (i = 0; i < nev && i < 256; i++)
            ons += ev[i].st == 0x90 && ev[i].v;
        CHECK(ons == 4, "1/1: %u notes in four bars", ons);
        CHECK(d->params[param("step len")].def == len_of("1/16"), "the default step: not 1/16");
    }
    {                                       /* dotted and triplet steps (the owner, 2026-12-01): 1/8. is 18
                                             * ticks, 1/4T 16; in order of length */
        static const char *const order[] = { "4/1", "2/1", "1/1", "1/2.", "1/2", "1/4.", "1/2T", "1/4", "1/8.",
                                             "1/4T", "1/8", "1/16.", "1/8T", "1/16", "1/16T", "1/32" };
        static const struct { const char *w; unsigned ticks; } two[2] = { { "1/8.", 18 }, { "1/4T", 16 } };
        unsigned i, k, ons;
        for (i = 0; i < sizeof order / sizeof *order; i++)
            CHECK(len_of(order[i]) == (float)i, "step lengths: %s at %g, want %u", order[i], len_of(order[i]), i);
        for (k = 0; k < 2; k++) {
            fresh();
            set("step len", len_of(two[k].w)), set("length", 4);
            run(two[k].ticks * 8);
            for (i = ons = 0; i < nev && i < 256; i++)
                ons += ev[i].st == 0x90 && ev[i].v;
            CHECK(ons == 8, "%s: %u notes in eight of its steps", two[k].w, ons);
        }
    }
    {                                       /* a long step's beats (pos 1, of pos 2): a 1-step 4/1 seq
                                             * in a polymeter can be timed (the user, 2026-11-30) */
        fresh();
        set("step len", len_of("4/1")), set("length", 1);
        run(1);
        CHECK(d->pos(mem, 0) == 0 && d->pos(mem, 1) == 0 && d->pos(mem, 2) == 16, "4/1: step %d beat %d of %d",
              d->pos(mem, 0), d->pos(mem, 1), d->pos(mem, 2));
        run(24 * 5);
        CHECK(d->pos(mem, 1) == 5, "4/1: beat %d after five beats", d->pos(mem, 1));
        run(24 * 11);
        CHECK(d->pos(mem, 1) == 0, "4/1: beat %d at the step's next round", d->pos(mem, 1));
        fresh();                            /* a beat or less a step: nothing to show */
        run(1);
        CHECK(d->pos(mem, 1) == -1 && d->pos(mem, 2) == -1, "1/16: beat %d of %d", d->pos(mem, 1), d->pos(mem, 2));
    }

    {                                       /* dub: two keys on one step make a chord; the next */
        unsigned four = param("step 4");    /* time round a key adds to it (it never replaces, D14) */
        fresh();
        rests();
        rec(MOD_REC_START);
        d->clock(mem, MOD_CLK_START, 0);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(6 * 3 + 1);                     /* step 4, a tick in */
        key(1, 64), key(1, 67), key(0, 64), key(0, 67);
        CHECK(value[four] == (float)(64 + 2048 + TOP(67)) && value[param("chord 4")] == 0,
              "dub: step 4 = %g, chord %g, want E4 + G4 only", value[four], value[param("chord 4")]);
        run(6 * 16);
        key(1, 69), key(0, 69);
        CHECK(value[four] == (float)(64 + 2048 + TOP(69)) && value[param("chord 4")] == (float)(1 << 2),
              "dub, round 2: step 4 = %g, chord %g", value[four], value[param("chord 4")]);
    }
    {                                       /* keys held in a take, added one by one: each plays back as
                                             * itself. Long gates set the step's top bits, past 2^23,
                                             * where rounding with + 0.5f made odd notes one higher. */
        static const unsigned keys[5] = { 60, 65, 67, 69, 72 };
        unsigned got[5], n = 0;
        fresh();
        rests();
        rec(MOD_REC_START);
        d->clock(mem, MOD_CLK_START, 0);
        run(7);
        for (i = 0; i < 5; i++)
            key(1, keys[i]), run(5);
        run(30);
        for (i = 0; i < 5; i++)
            key(0, keys[i]);
        CHECK(value[param("step 3")] > 8388608.0f, "dub: held keys made no long gate (%g)", value[param("step 3")]);
        nev = 0;
        run(6 * 16);
        for (i = 0; i < nev && i < 256 && n < 5; i++)
            if (ev[i].st == 0x90)
                got[n++] = ev[i].n;
        CHECK(n == 5, "dub, held: %u notes back", n);
        for (i = 0; i < 5; i++)
            CHECK(got[i] == keys[i], "dub, held: note %u came back as %u, played %u", i + 1, got[i], keys[i]);
    }
    {                                       /* a long step keeps a key held less than a step as played:
                                             * only a whole step counted, so at 2/1 every key got half
                                             * a step, a bar (the user, 2026-11-29: "not as I played it") */
        unsigned one = param("step 1");
        fresh();
        rests();
        set("step len", len_of("2/1")), set("length", 2);
        rec(MOD_REC_START);
        d->clock(mem, MOD_CLK_START, 0);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(1);
        key(1, 72);
        run(144);                           /* three quarters of a 2/1 step (192 ticks) */
        key(0, 72);
        CHECK(value[one] == (float)(72 + 2048 * 2), "2/1, held 3/4 of a step: step 1 = %g, want %u", value[one], 72 + 2048 * 2);
        fresh();                            /* and a quarter: shorter than the half a step it had */
        rests();
        set("step len", len_of("2/1")), set("length", 2);
        rec(MOD_REC_START);
        d->clock(mem, MOD_CLK_START, 0);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(1);
        key(1, 72);
        run(48);
        key(0, 72);
        CHECK(value[one] == (float)72, "2/1, held 1/4 of a step: step 1 = %g, want 72", value[one]);
    }
    {                                       /* a key held 4 steps keeps that length, and rings on */
        unsigned two = param("step 2"), g15 = 2048 * 3 + 2097152 * 3;   /* past the next step's note */
        uint32_t c5_on = 0, c5_off = 0, e4_on = 0;
        fresh();
        rests();
        rec(MOD_REC_START);
        d->clock(mem, MOD_CLK_START, 0);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(6 + 1);                         /* step 2, a tick in */
        key(1, 72);
        run(24);
        key(0, 72);
        CHECK(value[two] == (float)(72 + g15), "held 4 steps: step 2 = %g, want %u", value[two], 72 + g15);
        CHECK(!strcmp(d->label(two, value[two]), "C5>"), "label %s", d->label(two, value[two]));
        CHECK(!strcmp(d->label(param("rec gate"), 15), "4") && !strcmp(d->label(param("rec gate"), 5), "1.5")
              && !strcmp(d->label(param("rec gate"), 4), "1.25") && !strcmp(d->label(param("rec gate"), 6), "1.75"),
              "rec gate words: %s", d->label(param("rec gate"), 5));
        fresh();
        for (i = 0; i < 16; i++)
            d->set_param(mem, 8 + i, 60 + 128 + 2048);
        d->set_param(mem, two, (float)(72 + g15)), d->set_param(mem, param("step 3"), 64 + 2048);
        nev = 0;
        d->clock(mem, MOD_CLK_START, 0);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(6 * 8);
        for (i = 0; i < nev; i++) {
            if (ev[i].n == 72 && ev[i].st == 0x90)
                c5_on = ev[i].at + 1;
            if (ev[i].n == 72 && ev[i].st == 0x80 && !c5_off)
                c5_off = ev[i].at + 1;
            if (ev[i].n == 64 && ev[i].st == 0x90)
                e4_on = ev[i].at + 1;
        }
        CHECK(c5_on && e4_on > c5_on && c5_off - c5_on == 24000, "C5 at %u, E4 at %u, C5 off at %u", c5_on - 1, e4_on - 1,
              c5_off - 1);
    }
    {                                       /* chords as two hands (keys together in a take): the
                                             * lowest and its octave, the top and the octave under it;
                                             * a lower key the new lowest; a middle note far from both
                                             * folds into the nearer */
        unsigned s0 = param("step 1"), c0 = param("chord 1"), want[4] = { 0 }, got[4] = { 0 };
        static const unsigned maj7[5] = { 60, 64, 67, 71, 72 }, two[6] = { 48, 52, 55, 76, 79, 84 };
#define TAKE_AT_1() (fresh(), rests(), rec(MOD_REC_START), d->clock(mem, MOD_CLK_TICK, TICK))
        TAKE_AT_1();
        for (i = 0; i < 5; i++)
            key(1, maj7[i]);
        for (i = 0; i < 5; i++)
            key(0, maj7[i]);
        CHECK(value[s0] == (float)(60 + 2048 + TOP(72)) && value[c0] == (float)(1 << 3 | 1 << 6 | 1 << 10),
              "maj7 + octave: step %g, chord %g", value[s0], value[c0]);
        TAKE_AT_1();                        /* both hands, three notes each, three octaves apart */
        for (i = 0; i < 6; i++)
            key(1, two[i]), want[two[i] / 32] |= 1u << two[i] % 32;
        for (i = 0; i < 6; i++)
            key(0, two[i]);
        CHECK(value[s0] == (float)(48 + 2048 + TOP(84)) && value[c0] == (float)(1 << 3 | 1 << 6 | 1 << (12 + 4) | 1 << (12 + 7)),
              "two hands: step %g, chord %g", value[s0], value[c0]);
        fresh();
        set("step 1", value[s0]), set("chord 1", value[c0]), set("length", 1);
        nev = 0;
        d->clock(mem, MOD_CLK_START, 0);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(5);
        for (i = k = 0; i < nev; i++) {
            if (ev[i].st == 0x90 && ev[i].v)
                got[ev[i].n / 32] |= 1u << ev[i].n % 32;
            k += ev[i].st == 0x80;
        }
        CHECK(!memcmp(got, want, sizeof got) && k == 6, "two hands played: %08x %08x %08x, %u off", got[1], got[2], got[0], k);
        TAKE_AT_1();                        /* E4 G4, then C4 under them: C4 the lowest */
        key(1, 64), key(1, 67), key(1, 60), key(0, 64), key(0, 67), key(0, 60);
        CHECK(value[s0] == (float)(60 + 2048 + TOP(67)) && value[c0] == (float)(1 << 3), "a lower key: step %g, chord %g",
              value[s0], value[c0]);
        TAKE_AT_1();                        /* C2, D4, C6: D4 nearer the top (22 under it): D5 */
        key(1, 36), key(1, 62), key(1, 84), key(0, 36), key(0, 62), key(0, 84);
        CHECK(value[s0] == (float)(36 + 2048 + TOP(84)) && value[c0] == (float)(1 << (12 + 9)), "folded: step %g, chord %g",
              value[s0], value[c0]);
        d->set_param(mem, s0, value[s0]), d->set_param(mem, c0, value[c0]);
        rec(MOD_REC_WIPE), key(1, 36), key(0, 36), rec(MOD_REC_WIPE_END);  /* the lowest out: the rest stays */
        CHECK(value[s0] == (float)(74 + 2048 + TOP(84)) && value[c0] == 0, "lowest cleared: step %g, chord %g", value[s0],
              value[c0]);
        CHECK(!strcmp(d->label(s0, 60 + 2048 + TOP(72)), "C4+"), "chord label %s", d->label(s0, 60 + 2048 + TOP(72)));
#undef TAKE_AT_1
    }
    {                                       /* a take: a key held past the whole loop isn't played again
                                             * on top of itself as its step comes round */
        unsigned ons = 0, offs = 0;
        fresh();
        for (i = 0; i < d->nparams; i++)
            d->set_param(mem, i, d->params[i].def);
        rec(MOD_REC_START);
        nev = 0;
        run(1);
        key(1, 62);
        run(6 * 20);
        key(0, 62);
        for (i = 0; i < nev; i++)
            ons += ev[i].st == 0x90 && ev[i].v, offs += ev[i].st == 0x80 || (ev[i].st == 0x90 && !ev[i].v);
        CHECK(ons == 1 && offs == 1, "a take, held 20 steps: %u ons, %u offs", ons, offs);
    }
    {                                       /* NO held while recording (MOD_REC_WIPE): the steps passed
                                             * empty, and the nearest at the press, till let go */
        unsigned s0 = param("step 1");
        fresh();
        rec(MOD_REC_START);
        run(1);
        for (i = 0; i < 160; i++)
            value[i] = -1;
        nev = 0;
        rec(MOD_REC_WIPE);
        CHECK(!(d->record(mem, MOD_REC_STATE) & MOD_RS_WIPED), "wipe: at its press, not yet a hold");
        run(6 * 4);
        CHECK(d->record(mem, MOD_REC_STATE) & MOD_RS_WIPED, "wipe: past steps, a hold (Shuttle keeps it let go)");
        rec(MOD_REC_WIPE_END);
        CHECK(!(d->record(mem, MOD_REC_STATE) & MOD_RS_WIPED), "wipe: let go, no more");
        for (i = ons = 0; i < nev; i++)
            ons += ev[i].st == 0x90 && ev[i].v;
        CHECK(!ons, "wipe: %u notes heard", ons);
        for (i = 0; i <= 4; i++)
            CHECK(value[s0 + i] == (float)(60 + 128 + 2048), "wipe: step %u %g", i + 1, value[s0 + i]);
        CHECK(value[s0 + 5] == -1 && value[s0 + 9] == -1, "wipe: past the let go: %g %g", value[s0 + 5], value[s0 + 9]);
        fresh();                            /* NO tapped (D22): what its press wiped comes back */
        rec(MOD_REC_START);
        run(1);
        rec(MOD_REC_WIPE);
        run(6 * 2);
        CHECK(value[s0 + 1] == (float)(60 + 128 + 2048), "wipe: step 2 not wiped before the tap: %g", value[s0 + 1]);
        CHECK(rec(MOD_REC_RESTORE) == MOD_RS_DUBBING, "a tap: the take goes on (%d)", rs());
        for (i = 0; i <= 2; i++)
            CHECK(value[s0 + i] == (float)(60 + 2048), "a tap: step %u back %g", i + 1, value[s0 + i]);
    }
    {                                       /* a take, the host's own edit, RESTORE (BACK) */
        unsigned s0 = param("step 1");
        fresh();
        CHECK(!(d->record(mem, MOD_REC_STATE) & MOD_RS_TAKE), "a take to undo before any");
        rec(MOD_REC_START);
        CHECK(!(d->record(mem, MOD_REC_STATE) & MOD_RS_TAKE), "a take to undo before a key");
        run(6 * 2 + 1);
        key(1, 72), key(0, 72);             /* step 3 gets D5 */
        CHECK(value[s0 + 2] == (float)(60 + 2048 + TOP(72)), "dub: step 3 %g", value[s0 + 2]);
        CHECK(d->record(mem, MOD_REC_STATE) & MOD_RS_TAKE, "the take didn't change");
        d->set_param(mem, s0 + 9, 65 + 2048);   /* the host's own: stays */
        rec(MOD_REC_END);
        CHECK(d->record(mem, MOD_REC_STATE) == (MOD_RS_IDLE | MOD_RS_TAKE), "ended: %d", d->record(mem, MOD_REC_STATE));
        for (i = 0; i < 160; i++)
            value[i] = -1;
        rec(MOD_REC_RESTORE);
        CHECK(value[s0 + 2] == (float)(60 + 2048), "restore: step 3 %g", value[s0 + 2]);
        CHECK(value[s0 + 9] == -1, "restore took the host's step 10: %g", value[s0 + 9]);
        CHECK(d->record(mem, MOD_REC_STATE) == MOD_RS_IDLE, "a take to undo after the restore");
        value[s0 + 2] = -1;
        rec(MOD_REC_RESTORE);               /* none: nothing */
        CHECK(value[s0 + 2] == -1, "restore with no take changed it");
        rec(MOD_REC_START), run(6 * 16 + 1);   /* restored while recording: back, and not recording */
        key(1, 74), key(0, 74);
        CHECK(rec(MOD_REC_RESTORE) == MOD_RS_IDLE && value[s0 + 2] == (float)(60 + 2048), "restore while recording: %d, %g",
              rs(), value[s0 + 2]);
    }
    {                                       /* a first take (an empty seq): its length by the recording,
                                             * END ends it at the end of its bar */
        static struct mod_time tl = { 1, 0, TICK, 120, 4, 4, 0, 0 };
        static const struct mod_host th = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, param_out, &tl, 0, 0 };
        unsigned s0 = param("step 1"), len = param("length"), t = 0, d4 = 0, e4 = 0;
        memset(mem, 0, sizeof mem);
        CHECK(d->create(mem, &th), "first take: create");
        now = 0;
        for (i = 0; i < d->nparams; i++)
            d->set_param(mem, i, d->params[i].def);
        d->clock(mem, MOD_CLK_START, 0);
#define TO(step) for (unsigned e_ = (step) * 6; t < e_; t++) { unsigned f_; for (f_ = 0; f_ < TICK; f_++) now++, d->tick(mem, 1); \
                                               tl.pos = t, d->clock(mem, MOD_CLK_TICK, TICK); }
        CHECK(rec(MOD_REC_ARM) == MOD_RS_ARMED, "armed: %d", rs());
        TO(16);                             /* the host's grid: bar 2 (step 16) */
        for (i = 0; i < 160; i++)
            value[i] = -1;
        CHECK(rec(MOD_REC_START) == MOD_RS_RECORDING, "a first take: %d", rs());
        CHECK(value[len] == 16, "first take: its first bar shown, %g (it said 64 all through)", value[len]);
        TO(19);
        key(1, 62), key(0, 62);             /* bar 2's 4th step */
        TO(36);
        CHECK(value[len] == 32, "first take: grown a bar, %g", value[len]);
        key(1, 64), key(0, 64);             /* bar 3's 5th step */
        TO(40);
        CHECK(rec(MOD_REC_END) == MOD_RS_RECORDING, "END: on to the bar's end (%d)", rs());
        TO(47);
        CHECK(value[len] == 32 && rs() == MOD_RS_RECORDING, "first take: on to its bar's end, %g", value[len]);
        nev = 0;
        TO(48 + 32 + 8);                    /* ends at step 48: 32 steps; then once round and a bit */
        CHECK(value[len] == 32, "first take: length %g, not 2 bars", value[len]);
        CHECK(rs() == MOD_RS_IDLE, "first take: ended, %d", rs());
        CHECK(value[s0 + 19] == (float)(62 + 2048) && value[s0 + 4] == (float)(64 + 2048),
              "first take: steps 20 %g, 5 %g", value[s0 + 19], value[s0 + 4]);
        for (i = 0; i < nev && i < 256; i++)
            if (ev[i].st == 0x90 && ev[i].v) {
                unsigned at = ev[i].at / (6 * TICK);    /* the step it played on, from the start */
                d4 += ev[i].n == 62 && (at == 51 || at == 83);  /* step 20 of 32: 19 + 32k */
                e4 += ev[i].n == 64 && at == 68;                /* step 5: 4 + 64 */
            }
        CHECK(d4 == 2 && e4 == 1, "first take: played back D4 %u, E4 %u", d4, e4);
        rec(MOD_REC_RESTORE);               /* BACK: the whole take goes */
        CHECK(value[len] == 0 && value[s0 + 19] == (float)ST_DEF_T && value[s0 + 4] == (float)ST_DEF_T,
              "first take: restore: length %g, steps %g %g", value[len], value[s0 + 19], value[s0 + 4]);
        rec(MOD_REC_START);                 /* empty again; no END: it ends itself at 64 */
        TO(t / 6 + 3);
        key(1, 60), key(0, 60);
        TO(t / 6 + 70);
        CHECK(value[len] == 64 && rs() == MOD_RS_IDLE, "first take: not ended at 64 steps: %g, %d", value[len], rs());
        CHECK(rec(MOD_REC_START) == MOD_RS_DUBBING, "a take over steps: dub (%d)", rs());
        TO(t / 6 + 2);
        key(1, 65), key(0, 65);
        TO(t / 6 + 20);
        CHECK(value[len] == 64, "dub: the length changed: %g", value[len]);
        CHECK(rec(MOD_REC_END) == MOD_RS_IDLE, "dub: END ends it at once (%d)", rs());
#undef TO
    }

    {                                       /* a length set by hand: a take keeps it (the user, 2026-11-20) */
        static struct mod_time tl = { 1, 0, TICK, 120, 4, 4, 0, 0 };
        static const struct mod_host th = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, param_out, &tl, 0, 0 };
        memset(mem, 0, sizeof mem);
        d->create(mem, &th);
        for (i = 0; i < d->nparams; i++)
            d->set_param(mem, i, d->params[i].def);
        CHECK(!strcmp(d->label(param("length"), 0), "rec") && !d->label(param("length"), 8), "the length's 0: rec");
        set("length", 8);
        d->clock(mem, MOD_CLK_START, 0);
        for (tl.pos = 0; tl.pos < 12; tl.pos++)
            d->clock(mem, MOD_CLK_TICK, TICK);
        value[param("length")] = -1;
        CHECK(rec(MOD_REC_START) == MOD_RS_DUBBING && value[param("length")] == -1, "length 8 set, empty: a dub in 8 (%d, %g)",
              rs(), value[param("length")]);
    }
    {                                       /* the state, asked (Shuttle's LED, its box, its latch) */
        fresh();
        CHECK(rs() == MOD_RS_IDLE && rec(MOD_REC_END) == MOD_RS_IDLE, "idle; END idle: nothing");
        CHECK(rec(MOD_REC_ARM) == MOD_RS_ARMED && rs() == MOD_RS_ARMED, "armed");
        nev = 0, value[param("step 2")] = -1;
        run(7), key(1, 64), run(1), key(0, 64);     /* armed, not begun: heard, not kept */
        CHECK(value[param("step 2")] == -1 && nev >= 2, "armed: a key kept (%g)", value[param("step 2")]);
        CHECK(rec(MOD_REC_END) == MOD_RS_IDLE, "armed, END: not after all");
        CHECK(rec(MOD_REC_KEEP_LAST) == MOD_RS_IDLE, "keep-last: Shuttle's capture, not seq's");
        rec(MOD_REC_ARM);
        CHECK(rec(MOD_REC_START) == MOD_RS_DUBBING && rec(MOD_REC_ARM) == MOD_RS_DUBBING, "dubbing; ARM again: nothing");
        fresh();                            /* a take starts with the keys held: they are in it, at */
        rests();                            /* its first step, not played again (the first key from */
        d->clock(mem, MOD_CLK_TICK, TICK);   /* a stop, or a key just before the grid line) */
        run(6 * 2);                         /* step 3 */
        key(1, 65), nev = 0;
        rec(MOD_REC_START);
        CHECK(value[param("step 3")] == (float)(65 + 2048) && nev == 0, "a key held at START: step 3 %g, %u events",
              value[param("step 3")], nev);
        key(0, 65);
        fresh();                            /* stopped while recording: END ends a first take now */
        {
            static struct mod_time tl = { 1, 0, TICK, 120, 4, 4, 0, 0 };
            static const struct mod_host th = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, param_out, &tl, 0, 0 };
            memset(mem, 0, sizeof mem);
            d->create(mem, &th);
            for (i = 0; i < d->nparams; i++)
                d->set_param(mem, i, d->params[i].def);
            d->clock(mem, MOD_CLK_START, 0);
            for (tl.pos = 0; tl.pos < 30; tl.pos++)
                d->clock(mem, MOD_CLK_TICK, TICK);
            CHECK(rec(MOD_REC_START) == MOD_RS_RECORDING, "stopped: a first take (%d)", rs());
            tl.pos = 40, d->clock(mem, MOD_CLK_STOP, 0);
            CHECK(rec(MOD_REC_END) == MOD_RS_IDLE && value[param("length")] == 16, "stopped: END: %d, length %g", rs(),
                  value[param("length")]);
        }
        CHECK(!strcmp(d->label(param("mode"), 0), "off") && !strcmp(d->label(param("mode"), 1), "run")
              && d->params[param("mode")].max == 1, "the mode: off, run");
    }
    {                                       /* a key held longer than the loop: its gate stops short of */
        unsigned g = 99, c;                 /* its own next time round (else a mono voice slides on) */
        fresh();
        for (k = 0; k < 4; k++)
            d->set_param(mem, 8 + k, ST_DEF_T);
        set("length", 4), rec(MOD_REC_START);
        d->clock(mem, MOD_CLK_TICK, TICK);
        run(6), key(1, 64), run(6 * 12), key(0, 64);
        for (k = 0; k < 4; k++)
            if (c = (unsigned)value[8 + k], (c >> 7 & 3) == 0 && (c & 127) == 64)
                g = (c >> 11 & 3) | (c >> 21 & 7) << 2;
        CHECK(g != 99 && g < 15, "a 12-step key on a 4-step loop: gate %u quarters (16: onto its next pass)", g + 1);
    }

    {                                       /* timing as played (2026-11-15): live keeps how far off its
                                             * step a key fell; quantize scales it at playback only */
        unsigned q, j, at64, at67;
        long want64, want67;
        int32_t late, early;
        fresh();
        rests(), set("length", 4), rec(MOD_REC_START);
        run(9);                             /* step 2, two ticks in: a third of a step late */
        key(1, 64), run(1), key(0, 64);
        run(8);                             /* step 3, five ticks in: a sixth early for step 4 */
        key(1, 67), run(1), key(0, 67);
        CHECK(value[param("time 2")] == 21, "a key a third late: time %g (21 of 64)", value[param("time 2")]);
        CHECK(value[param("time 4")] == -11, "a key a sixth early: time %g (-11 of 64)", value[param("time 4")]);
        run(48 - 19);                       /* to the tick before a pass begins (tick 49: 1 + 2 x 24) */
        for (q = 0; q <= 100; q += 50) {
            set("quantize", (float)q);
            late = (int32_t)(21.0f * (1.0f - q / 100.0f) / 64 * 6 * TICK);
            early = (int32_t)(-11.0f * (1.0f - q / 100.0f) / 64 * 6 * TICK);
            run(1);                         /* tick 1 + 24k: step 1 */
            nev = 0;
            {
                uint32_t t0 = now;          /* step 1's tick, plus 6 ticks a step */
                want64 = (long)t0 + 6 * TICK + late, want67 = (long)t0 + 18 * TICK + early;
            }
            run(23);
            at64 = at67 = 0;
            for (j = 0; j < nev && j < 256; j++)
                if (ev[j].st == 0x90 && ev[j].v)
                    at64 = ev[j].n == 64 ? ev[j].at : at64, at67 = ev[j].n == 67 ? ev[j].at : at67;
            CHECK((long)at64 == want64, "quantize %u: the late note at %u, not %ld", q, at64, want64);
            CHECK((long)at67 == want67, "quantize %u: the early note at %u, not %ld", q, at67, want67);
        }
        set("quantize", 100), set("chance", 0);
        nev = 0, run(24);
        for (j = ons = 0; j < nev && j < 256; j++)
            ons += ev[j].st == 0x90 && ev[j].v;
        CHECK(ons == 0, "chance 0: %u notes in a pass", ons);
        set("chance", 50);
        nev = 0, run(24 * 8);
        for (j = ons = 0; j < nev && j < 256; j++)
            ons += ev[j].st == 0x90 && ev[j].v;
        CHECK(ons > 6 && ons < 26, "chance 50: %u notes of 32", ons);
    }

    printf("PASS: seq: plays the steps on the clock, as step entry writes them (rests, ties, accent, slide, legato, "
           "chords), all notes off, labels; the record seam: a take lands keys on the nearest step and adds, keeps a held "
           "key's length (ringing over the next notes, short of its own next pass) and its timing (quantize at playback), "
           "chance; chords as two hands; a first take's length by the recording, ending at its bar or at 64; the wipe (NO "
           "held), its tap, a key's note out; RESTORE; the state asked\n");
    return 0;
}
