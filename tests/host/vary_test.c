/* Host test of modules/vary: at its defaults every message passes as it came; chance drops
 * about its share and a dropped note's off with it; skip drops every Nth; repeat ratchets at
 * the rate while held, softer each hit, and ends on the key's off; octave up and down (not off
 * the keyboard); velocity only softer; locked to a loop the same variation each time round,
 * free a different one; every note started is ended. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/vary/vary.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: vary: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct { uint8_t st, d1, d2; uint32_t at; } out[65536];
static unsigned nout;
static uint32_t frame;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    if (nout < 65536)
        out[nout].st = st, out[nout].d1 = d1, out[nout].d2 = d2, out[nout].at = frame, nout++;
}
static struct mod_time tm = { 0, 0, 1000.0f, 120.0f, 4, 4, 0, 0 };
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0, 0, &tm, 12345, 0 };

static struct state *fresh(void)
{
    static struct state s;
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
    nout = 0, frame = 0, tm.running = 0, tm.pos = 0;
    return &s;
}
static void run(struct state *s, unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK, frame += MOD_BLOCK)
        module_desc.tick(s, MOD_BLOCK);
}
static void note(struct state *s, unsigned n, unsigned v, unsigned held)
{
    module_desc.midi_in(s, 0x90, n, v);
    run(s, held);
    module_desc.midi_in(s, 0x80, n, 0);
    run(s, 480);
}
static unsigned count_ons(void)
{
    unsigned i, n = 0;
    for (i = 0; i < nout; i++)
        n += (out[i].st & 0xF0) == 0x90 && out[i].d2;
    return n;
}
/* every on has its off, nothing left sounding */
static void balanced(const char *what)
{
    int sounding[128] = { 0 };
    unsigned i;
    for (i = 0; i < nout; i++) {
        if ((out[i].st & 0xF0) == 0x90 && out[i].d2)
            sounding[out[i].d1]++;
        else if ((out[i].st & 0xF0) == 0x80)
        { sounding[out[i].d1]--; CHECK(sounding[out[i].d1] >= 0, "%s: an off without its on (%u)", what, out[i].d1); }
    }
    for (i = 0; i < 128; i++)
        CHECK(sounding[i] == 0, "%s: note %u left sounding", what, i);
}

int main(void)
{
    struct state *s;
    unsigned i, n, last;

    /* defaults: everything as it came */
    s = fresh();
    module_desc.midi_in(s, 0xB0, 74, 33);
    note(s, 60, 100, 2000);
    CHECK(nout == 3 && out[0].st == 0xB0 && out[1].st == 0x90 && out[1].d1 == 60 && out[1].d2 == 100 &&
          out[2].st == 0x80 && out[2].d1 == 60, "defaults: %u messages", nout);

    /* chance: 0 none (and no offs); 50 about half */
    s = fresh(), module_desc.set_param(s, P_CHANCE, 0);
    for (i = 0; i < 50; i++) note(s, 60 + i % 12, 100, 480);
    CHECK(nout == 0, "chance 0: %u messages", nout);
    s = fresh(), module_desc.set_param(s, P_CHANCE, 50);
    for (i = 0; i < 1000; i++) note(s, 48 + i % 24, 100, 96);
    n = count_ons();
    CHECK(n > 430 && n < 570, "chance 50: %u of 1000", n);
    balanced("chance 50");

    /* skip 3: of 9 notes the 3rd, 6th and 9th dropped */
    s = fresh(), module_desc.set_param(s, P_SKIP, 3);
    for (i = 0; i < 9; i++) note(s, 60 + i, 100, 480);
    CHECK(count_ons() == 6 && out[4].d1 == 63, "skip 3: %u played", count_ons());
    balanced("skip 3");

    /* repeat: three hits a 1/4 beat apart (tick 1000 frames: 6000), softer, then held */
    s = fresh(), module_desc.set_param(s, P_REPEAT, 100);
    module_desc.midi_in(s, 0x90, 62, 100);
    run(s, 20000);
    CHECK(count_ons() == 3, "repeat: %u hits", count_ons());
    for (i = 0, n = 0, last = 128; i < nout; i++)
        if (out[i].st == 0x90) {
            CHECK(abs((int)out[i].at - (int)(n * 6000)) <= MOD_BLOCK, "repeat: hit %u at %u", n, out[i].at);
            CHECK(out[i].d2 < last, "repeat: hit %u not softer (%u)", n, out[i].d2);
            last = out[i].d2, n++;
        }
    module_desc.midi_in(s, 0x80, 62, 0);
    balanced("repeat");
    /* let go before the hits are done: no more */
    s = fresh(), module_desc.set_param(s, P_REPEAT, 100), module_desc.set_param(s, P_HITS, 8);
    module_desc.midi_in(s, 0x90, 62, 100);
    run(s, 7000);
    module_desc.midi_in(s, 0x80, 62, 0);
    run(s, 40000);
    CHECK(count_ons() == 2, "repeat let go: %u hits", count_ons());
    balanced("repeat let go");

    /* octave: up, down, not off the keyboard */
    s = fresh(), module_desc.set_param(s, P_OCT, 100);
    note(s, 60, 100, 480), note(s, 120, 100, 480);
    CHECK(out[0].d1 == 72 && out[1].d1 == 72 && out[2].d1 == 120, "octave up: %u %u %u", out[0].d1, out[1].d1, out[2].d1);
    s = fresh(), module_desc.set_param(s, P_OCT, -100);
    note(s, 60, 100, 480);
    CHECK(out[0].d1 == 48 && out[1].d1 == 48, "octave down: %u", out[0].d1);

    /* velocity: never louder, never 0, not all the same */
    s = fresh(), module_desc.set_param(s, P_VEL, 100);
    for (i = 0, n = 0; i < 100; i++) note(s, 60, 100, 96);
    for (i = 0, last = 0; i < nout; i++)
        if (out[i].st == 0x90) {
            CHECK(out[i].d2 >= 1 && out[i].d2 <= 100, "velocity %u", out[i].d2);
            n += out[i].d2 != 100, last += out[i].d2 < 50;
        }
    CHECK(n > 90 && last > 30 && last < 70, "velocity: %u changed, %u under half", n, last);

    /* locked to a 1-bar loop (96 ticks): the same notes played each time round; free: not */
    {
        uint8_t first[64], again[64];
        unsigned a, b, round;
        for (round = 0; round < 2; round++) {
            unsigned na[2];
            s = fresh();
            module_desc.set_param(s, P_CHANCE, 50), module_desc.set_param(s, P_OCT, 50);
            module_desc.set_param(s, P_LOOP, round ? 0 : 1);
            tm.running = 1;
            for (a = 0; a < 2; a++) {
                unsigned from = nout;
                for (i = 0; i < 32; i++) {     /* 32 sixteenths: two bars, the loop twice */
                    tm.pos = (a * 32 + i) * 6;
                    note(s, 60 + i % 5, 100, 96);
                }
                for (i = from, b = 0; i < nout && b < 64; i++)
                    if (out[i].st == 0x90)
                        (a ? again : first)[b++] = out[i].d1;
                na[a] = b;
            }
            if (!round)
                CHECK(na[0] == na[1] && !memcmp(first, again, na[0]), "loop 1 bar: %u then %u notes, not the same", na[0], na[1]);
            else
                CHECK(na[0] != na[1] || memcmp(first, again, na[0]), "free: the same variation twice");
            balanced("loop");
        }
    }
    printf("PASS: vary: passes at its defaults; chance, skip, repeat (ratchet), octave, velocity; the loop's variation repeats, free's does not\n");
    return 0;
}
