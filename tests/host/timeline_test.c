/* Host test of the modules on the host's timeline (module.h's mod_time, MOD_ABI 4): seq and
 * euclid take their steps from the song position, so after a stop mid-bar CONTINUE plays
 * on at the next step in place (not at once, nor from the start), and after a jump (Song
 * Position) from the step there; metric's "patch" meter follows the timeline's (3/4, 4/4,
 * 6/8). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
extern const struct mod_desc seq_desc, euclid_desc, metric_desc;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: timeline: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define TICK            1000

static struct mod_time T = { 0, 0, TICK, 120, 4, 4 };
static struct { unsigned st, n, v, pos; } ev[512];
static unsigned nev;
static void midi_out(void *ctx, unsigned st, unsigned n, unsigned v)
{
    (void)ctx;
    if (nev < 512)
        ev[nev].st = st & 0xF0, ev[nev].n = n, ev[nev].v = v, ev[nev].pos = T.pos;
    nev++;
}
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, 0, &T };
static _Alignas(8) unsigned char mem[8192];
static const struct mod_desc *d;

static void set(const char *name, float v)
{
    unsigned i;
    for (i = 0; i < d->nparams && strcmp(d->params[i].name, name); i++)
        ;
    CHECK(i < d->nparams, "%s: no %s", d->name, name);
    d->set_param(mem, i, v);
}

static void fresh(const struct mod_desc *m)
{
    d = m;
    CHECK(d->state_size <= sizeof mem, "state");
    memset(mem, 0, sizeof mem);
    CHECK(d->create(mem, &host), "create");
    nev = 0;
}

/* as Shuttle: the frames up to each tick, then the tick at its song position */
static void ticks_to(unsigned end)
{
    for (; T.pos < end; T.pos++) {
        d->tick(mem, TICK);
        d->clock(mem, MOD_CLK_TICK, TICK);
    }
}
static void start(void) { T.pos = 0, T.running = 1; d->clock(mem, MOD_CLK_START, 0); }
static void stop(void) { T.running = 0; d->clock(mem, MOD_CLK_STOP, 0); }
static void cont(unsigned at) { T.pos = at, T.running = 1; d->clock(mem, MOD_CLK_CONTINUE, 0); }

/* the song positions of the note-ons from event a on */
static unsigned ons(unsigned a, unsigned *pos, unsigned *note, unsigned max)
{
    unsigned i, n = 0;
    for (i = a; i < nev && n < max; i++)
        if (ev[i].st == 0x90 && ev[i].v)
            pos[n] = ev[i].pos, note[n++] = ev[i].n;
    return n;
}

int main(void)
{
    unsigned pos[64], note[64], n, i, a;
    char name[12];

    fresh(&seq_desc);                       /* seq: step i plays 60 + i, a sixteenth each */
    for (i = 0; i < 16; i++) {
        snprintf(name, sizeof name, "step %u", i + 1);
        set(name, (float)(60 + i + 2048));
    }
    start();
    ticks_to(34);                           /* steps 0-5 at 0, 6 .. 30; stopped at 34 */
    stop();
    a = nev;
    cont(34);
    ticks_to(50);
    n = ons(a, pos, note, 64);
    CHECK(n >= 2 && pos[0] == 36 && note[0] == 66 && pos[1] == 42 && note[1] == 67,
          "seq: on from 34: %u notes, the first %u at %u", n, n ? note[0] : 0, n ? pos[0] : 0);
    stop();
    a = nev;
    cont(96 + 12);                          /* a jump to bar 2, beat 1's third sixteenth */
    ticks_to(96 + 20);
    n = ons(a, pos, note, 64);
    CHECK(n >= 2 && pos[0] == 108 && note[0] == 62 && note[1] == 63, "seq: from 108: %u at %u", n ? note[0] : 0,
          n ? pos[0] : 0);

    fresh(&euclid_desc);                    /* euclid: every sixteenth, one note held */
    set("rhy beats", 8), set("rhy steps", 8), set("pat beats", 8), set("pat steps", 8), set("rate", 4);
    d->midi_in(mem, 0x90, 60, 100);
    start();
    ticks_to(34);
    stop();
    a = nev;
    cont(34);
    ticks_to(50);
    n = ons(a, pos, note, 64);
    CHECK(n >= 2 && pos[0] == 36 && pos[1] == 42, "euclid: on from 34: first at %u", n ? pos[0] : 0);
    {                                       /* slower than a beat: 1/2, on the grid */
        unsigned at = 48 * (T.pos / 48 + 1);
        set("rate", 0), stop(), a = nev, cont(T.pos), ticks_to(at + 100);
        n = ons(a, pos, note, 64);
        CHECK(n == 3 && pos[0] == at && pos[1] == at + 48, "euclid at 1/2: %u, first at %u (want %u)", n, n ? pos[0] : 0, at);
        set("rate", 4);
    }
    set("rhy beats", 1), set("rhy steps", 4);   /* E(1,4): only each beat: steps 0, 4, 8 .. */
    stop();
    a = nev;
    cont(30);                               /* step 5: the next onset is step 8, at 48 */
    ticks_to(80);
    n = ons(a, pos, note, 64);
    CHECK(n >= 2 && pos[0] == 48 && pos[1] == 72, "euclid: E(1,4) from 30: %u at %u, %u", n, n ? pos[0] : 0,
          n > 1 ? pos[1] : 0);

    fresh(&metric_desc);                    /* metric: the patch's meter */
    set("velocity", 1), set("centre", 64), set("accent", 100);
    {
        static const struct { unsigned meter, unit, pos, want; } c[] = {
            { 3, 4, 0, 127 }, { 3, 4, 24, 85 }, { 3, 4, 12, 43 }, { 3, 4, 72, 127 },   /* 3/4: [2,1,1] */
            { 4, 4, 24, 64 }, { 4, 4, 48, 96 }, { 4, 4, 72, 64 },                      /* 4/4: [3,1,2,1] */
            { 6, 8, 0, 127 }, { 6, 8, 36, 96 }, { 6, 8, 12, 64 },                      /* 6/8: [3,1,1,2,1,1] */
        };
        for (i = 0; i < sizeof c / sizeof c[0]; i++) {
            T.meter = c[i].meter, T.unit = c[i].unit, T.pos = c[i].pos;
            nev = 0;
            d->midi_in(mem, 0x90, 60, 100);
            d->midi_in(mem, 0x80, 60, 0);
            CHECK(nev == 2 && ev[0].v == c[i].want, "metric: %u/%u at %u: velocity %u, want %u", c[i].meter, c[i].unit,
                  c[i].pos, nev ? ev[0].v : 0, c[i].want);
        }
        T.meter = 4, T.unit = 4;
    }
    printf("PASS: timeline: seq and euclid play on in place after a stop and from a Song Position; metric follows "
           "the patch's meter (3/4, 4/4, 6/8)\n");
    return 0;
}
