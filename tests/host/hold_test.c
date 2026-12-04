/* Host test of modules/hold: latching, freeze, pass, restart, the transport, a state recall
 * with keys held, all notes off, a full set, other messages passed, the set written back.
 * Every case ends with nothing left sounding once the keys are up, the set unfrozen and the
 * transport stopped. The module is included whole to reach its state.
 * SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/hold/hold.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: hold: %s: ", cur); printf(__VA_ARGS__); puts(""); exit(1); } } while (0)

static const char *cur = "";
static struct { uint8_t st, d1, d2; uint32_t at; } out[4096];
static unsigned nout;
static uint32_t frame;
static float pout[NP];
static int pset[NP];
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    if (nout < 4096)
        out[nout].st = (uint8_t)st, out[nout].d1 = (uint8_t)d1, out[nout].d2 = (uint8_t)d2, out[nout].at = frame;
    nout++;
}
static void param_out(void *ctx, unsigned i, float v)
{
    (void)ctx;
    if (i < NP)
        pout[i] = v, pset[i] = 1;
}
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0, param_out };

static struct state S;
static struct state *fresh(const char *name)
{
    cur = name;
    memset(&S, 0, sizeof S);
    memset(pout, 0, sizeof pout), memset(pset, 0, sizeof pset);
    nout = 0, frame = 0;
    CHECK(module_desc.create(&S, &host), "create");
    return &S;
}
static void on(struct state *s, unsigned n, unsigned v) { module_desc.midi_in(s, 0x90, n, v); }
static void off(struct state *s, unsigned n) { module_desc.midi_in(s, 0x80, n, 0); }
static void setp(struct state *s, unsigned i, float x) { module_desc.set_param(s, i, x); }
static void step(struct state *s) { module_desc.tick(s, MOD_BLOCK), frame += MOD_BLOCK; }
static void clk(struct state *s, unsigned ev) { module_desc.clock(s, ev, 0); }

/* What the log leaves sounding: note n's velocity, 0 off */
static unsigned snd(unsigned n)
{
    unsigned i, v = 0;
    for (i = 0; i < nout && i < 4096; i++)
        if ((out[i].st & 0xF0) == 0x90 && out[i].d1 == n && out[i].d2)
            v = out[i].d2;
        else if (((out[i].st & 0xF0) == 0x80 || ((out[i].st & 0xF0) == 0x90 && !out[i].d2)) && out[i].d1 == n)
            v = 0;
    return v;
}
/* The notes sounding, as a list ending in -1, against want */
static void sounding(const int *want)
{
    unsigned n, k;
    for (n = 0; n < 128; n++) {
        int in = 0;
        for (k = 0; want[k] >= 0; k++)
            in |= want[k] == (int)n;
        CHECK(!!snd(n) == in, "note %u %s", n, in ? "should sound" : "should not sound");
    }
}
/* How many messages about note n since log position from (ons, offs) */
static unsigned count(unsigned from, unsigned n, int is_on)
{
    unsigned i, c = 0;
    for (i = from; i < nout; i++) {
        int o = (out[i].st & 0xF0) == 0x90 && out[i].d2;
        int f = (out[i].st & 0xF0) == 0x80 || ((out[i].st & 0xF0) == 0x90 && !out[i].d2);
        if (out[i].d1 == n && (is_on ? o : f))
            c++;
    }
    return c;
}
static void no_stuck(struct state *s)
{
    unsigned n;
    static const int none[] = { -1 };
    setp(s, P_FREEZE, 0);
    for (n = 0; n < 128; n++)
        if (s->key[n])
            off(s, n);
    clk(s, MOD_CLK_STOP), step(s);
    sounding(none);
    CHECK(nout < 4096, "log overflow");
}
static void latch(struct state *s, const int *notes)
{
    unsigned k;
    for (k = 0; notes[k] >= 0; k++)
        on(s, (unsigned)notes[k], 100);
    for (k = 0; notes[k] >= 0; k++)
        off(s, (unsigned)notes[k]);
    step(s);
}

static void latch_new_set(void)
{
    struct state *s = fresh("latch_new_set");
    static const int a[] = { 60, 64, -1 }, b[] = { 67, -1 };
    latch(s, a);
    sounding(a);
    latch(s, b);
    sounding(b);
    no_stuck(s);
}

static void latch_adds(void)
{
    struct state *s = fresh("latch_adds");
    static const int ab[] = { 60, 64, -1 }, c[] = { 62, -1 };
    on(s, 60, 100), on(s, 64, 100), step(s);
    sounding(ab);
    off(s, 60), off(s, 64), step(s);
    sounding(ab);
    latch(s, c);
    sounding(c);
    no_stuck(s);
}

static void freeze_locks(void)
{
    struct state *s = fresh("freeze_locks");
    static const int a[] = { 60, 64, -1 };
    unsigned at;
    latch(s, a);
    setp(s, P_FREEZE, 1), setp(s, P_PASS, 0), step(s);
    at = nout;
    on(s, 67, 100), step(s);
    sounding(a);
    off(s, 67), step(s);
    CHECK(nout == at, "keys made output while frozen with pass off");
    no_stuck(s);
}

static void freeze_pass(void)
{
    struct state *s = fresh("freeze_pass");
    static const int a[] = { 60, 64, -1 }, a67[] = { 60, 64, 67, -1 };
    latch(s, a);
    setp(s, P_FREEZE, 1), step(s);
    on(s, 67, 100), step(s);
    sounding(a67);
    off(s, 67), step(s);
    sounding(a);
    no_stuck(s);
}

static void unfreeze_takes_hands_overlap(void)
{
    struct state *s = fresh("unfreeze_takes_hands_overlap");
    static const int a[] = { 60, 64, 67, -1 }, h[] = { 64, 72, -1 };
    unsigned at;
    latch(s, a);
    setp(s, P_FREEZE, 1), step(s);
    on(s, 64, 100), on(s, 72, 100), step(s);
    at = nout;
    setp(s, P_FREEZE, 0), step(s);
    sounding(h);
    CHECK(!count(at, 64, 0) && !count(at, 72, 0) && !count(at, 64, 1) && !count(at, 72, 1),
          "a held note was cut or restarted by the unfreeze");
    off(s, 64), off(s, 72), step(s);
    sounding(h);
    no_stuck(s);
}

static void unfreeze_pass_off(void)
{
    struct state *s = fresh("unfreeze_pass_off");
    static const int a[] = { 60, 64, -1 }, h[] = { 64, 71, -1 };
    unsigned at;
    latch(s, a);
    setp(s, P_FREEZE, 1), setp(s, P_PASS, 0), step(s);
    on(s, 64, 100), on(s, 71, 100), step(s);
    sounding(a);
    at = nout;
    setp(s, P_FREEZE, 0);
    CHECK(nout == at, "set_param made output");
    step(s);
    sounding(h);
    CHECK(count(at, 71, 1) == 1 && !count(at, 64, 0) && !count(at, 64, 1) && count(at, 60, 0) == 1,
          "the unfreeze's difference");
    no_stuck(s);
}

static void unfreeze_no_keys(void)
{
    struct state *s = fresh("unfreeze_no_keys");
    static const int a[] = { 60, 64, -1 };
    unsigned at;
    latch(s, a);
    setp(s, P_FREEZE, 1), step(s);
    at = nout;
    setp(s, P_FREEZE, 0), step(s);
    sounding(a);
    CHECK(nout == at, "output with no keys held");
    no_stuck(s);
}

static void pass_toggles(void)
{
    struct state *s = fresh("pass_toggles");
    static const int a[] = { 60, -1 }, a67[] = { 60, 67, -1 };
    latch(s, a);
    setp(s, P_FREEZE, 1), step(s);
    on(s, 67, 100), step(s);
    sounding(a67);
    setp(s, P_PASS, 0), step(s);
    sounding(a);
    setp(s, P_PASS, 1), step(s);
    sounding(a67);
    no_stuck(s);
}

static void restart_case(int restart)
{
    struct state *s = fresh(restart ? "restart_on" : "restart_off");
    static const int a[] = { 60, 64, -1 }, b[] = { 60, -1 };
    unsigned at;
    setp(s, P_RESTART, (float)restart);
    latch(s, a);
    at = nout;
    on(s, 60, 30), step(s);
    sounding(b);
    CHECK(count(at, 64, 0) == 1, "64 ends");
    if (restart)
        CHECK(count(at, 60, 0) == 1 && count(at, 60, 1) == 1 && snd(60) == 30, "60 restarts at 30");
    else
        CHECK(!count(at, 60, 0) && !count(at, 60, 1), "60 goes on");
    no_stuck(s);
}

static void restart_frozen_pass(void)
{
    static const int a[] = { 60, -1 };
    int restart, pass;
    for (pass = 0; pass < 2; pass++)
        for (restart = 0; restart < 2; restart++) {
            struct state *s = fresh("restart_frozen_pass");
            unsigned at;
            setp(s, P_RESTART, (float)restart);
            latch(s, a);
            setp(s, P_FREEZE, 1), setp(s, P_PASS, (float)pass), step(s);
            at = nout;
            on(s, 60, 30), step(s);
            if (restart && pass)
                CHECK(count(at, 60, 0) == 1 && count(at, 60, 1) == 1 && snd(60) == 30, "restarts");
            else
                CHECK(nout == at, "no output (restart %d pass %d)", restart, pass);
            off(s, 60), step(s);
            sounding(a);
            no_stuck(s);
        }
}

static void transport(void)
{
    struct state *s = fresh("transport");
    static const int a[] = { 60, -1 }, none[] = { -1 };
    latch(s, a);
    clk(s, MOD_CLK_STOP), step(s);
    sounding(none);
    clk(s, MOD_CLK_START), step(s);
    sounding(a);
    no_stuck(s);
}

static void stopped_keys(void)
{
    struct state *s = fresh("stopped_keys");
    static const int a[] = { 60, -1 }, none[] = { -1 };
    clk(s, MOD_CLK_STOP), step(s);
    on(s, 60, 100), step(s);
    sounding(a);
    off(s, 60), step(s);
    sounding(none);
    clk(s, MOD_CLK_START), step(s);
    sounding(a);
    no_stuck(s);
}

static void recall_with_keys(void)
{
    struct state *s = fresh("recall_with_keys");
    static const int a[] = { 60, 64, -1 }, b[] = { 67, -1 };
    unsigned i, j;
    latch(s, a);
    setp(s, P_FREEZE, 1), step(s);
    on(s, 72, 100), step(s);
    setp(s, P_FREEZE, 0);
    setp(s, P_SET + 0, 67 * 128 + 100);
    setp(s, P_SET + 1, 0);
    step(s);
    sounding(b);
    for (i = 0; i < nout; i++)
        for (j = i + 1; j < nout; j++)
            CHECK(!(out[i].d1 == out[j].d1 && out[i].at == out[j].at && out[i].at > 0
                    && ((out[i].st & 0xF0) == 0x90) != ((out[j].st & 0xF0) == 0x90)),
                  "note %u on and off at one frame", out[i].d1);
    no_stuck(s);
}

static void all_notes_off(void)
{
    struct state *s = fresh("all_notes_off");
    static const int a[] = { 60, -1 };
    unsigned at;
    latch(s, a);
    setp(s, P_FREEZE, 1), step(s);
    on(s, 72, 100), step(s);
    at = nout;
    module_desc.midi_in(s, 0xB0, 123, 0), step(s);
    sounding(a);
    CHECK(count(at, 72, 0) == 1, "72 ends");
    CHECK(nout > at && out[nout - 1].st == 0xB0 && out[nout - 1].d1 == 123, "the CC passed on");
    no_stuck(s);
}

static void full_set(void)
{
    struct state *s = fresh("full_set");
    unsigned n, at;
    for (n = 40; n <= 56; n++)
        on(s, n, 100);
    step(s);
    for (n = 40; n <= 55; n++)
        CHECK(snd(n), "%u sounds", n);
    CHECK(!snd(56), "the 17th sounds");
    for (n = 40; n <= 55; n++)
        off(s, n);
    at = nout;
    off(s, 56), step(s);
    CHECK(nout == at, "output for the 17th's release");
    no_stuck(s);
}

static void passes_other(void)
{
    struct state *s = fresh("passes_other");
    static const int a[] = { 60, -1 };
    unsigned at;
    latch(s, a);
    setp(s, P_FREEZE, 1), setp(s, P_PASS, 0), step(s);
    at = nout;
    module_desc.midi_in(s, 0xE0, 0, 80);
    module_desc.midi_in(s, 0xB0, 1, 64);
    CHECK(nout == at + 2 && out[at].st == 0xE0 && out[at].d2 == 80 && out[at + 1].st == 0xB0 && out[at + 1].d2 == 64,
          "bend and CC 1 pass unchanged");
    no_stuck(s);
}

static void param_out_set(void)
{
    struct state *s = fresh("param_out_set");
    unsigned k;
    on(s, 60, 100), on(s, 64, 90), off(s, 60), off(s, 64), step(s);
    CHECK(pset[P_SET] && pout[P_SET] == 60 * 128 + 100, "note 1");
    CHECK(pset[P_SET + 1] && pout[P_SET + 1] == 64 * 128 + 90, "note 2");
    for (k = 2; k < 16; k++)
        CHECK(pout[P_SET + k] == 0, "note %u empty", k + 1);
    CHECK(!strcmp(params[P_SET].name, "note 1") && !strcmp(params[P_SET + 15].name, "note 16"), "names");
    CHECK(params[P_SET].flags == (MOD_P_HIDDEN | MOD_P_NO_GLIDE) && params[P_FREEZE].flags == MOD_P_HOLD, "flags");
    CHECK(!strcmp(module_desc.name, "hold") && module_desc.flags & MOD_F_MFX, "descriptor");
    no_stuck(s);
}

int main(void)
{
    latch_new_set();
    latch_adds();
    freeze_locks();
    freeze_pass();
    unfreeze_takes_hands_overlap();
    unfreeze_pass_off();
    unfreeze_no_keys();
    pass_toggles();
    restart_case(1);
    restart_case(0);
    restart_frozen_pass();
    transport();
    stopped_keys();
    recall_with_keys();
    all_notes_off();
    full_set();
    passes_other();
    param_out_set();
    printf("PASS: hold: latching, freeze, pass, restart, the transport, a recall with keys held, all notes off, a full set, other messages, the set written back (18 cases)\n");
    return 0;
}
