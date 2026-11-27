/* Host test of modules/accent: amount 0 passes everything as it came; each listener alone
 * moves velocity the way it says (metre: the bar's 1 over 3 over the beats over the eighths
 * over the sixteenths; phrase: a high note over a low one; runs: a fast run under a note after a
 * gap; hands: a repeated key strong, weak, strong; chord: the top voice over an inner one);
 * keep 100 adds the accents to the incoming velocity, keep 0 ignores it; every velocity 1-127,
 * every note-off and other message passed on. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/accent/accent.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: accent: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct { uint8_t st, d1, d2; } out[4096];
static unsigned nout;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    if (nout < 4096)
        out[nout].st = (uint8_t)st, out[nout].d1 = (uint8_t)d1, out[nout].d2 = (uint8_t)d2, nout++;
}
static struct mod_time tm = { 0, 0, 1000.0f, 120.0f, 4, 4, 0, 0 };
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0, 0, &tm, 12345, 0 };
static struct state st;

/* everything off but the listener named (and amount, range at full) */
static void only(int which)
{
    unsigned i;
    memset(&st, 0, sizeof st);
    CHECK(module_desc.create(&st, &host), "create");
    for (i = P_METRE; i <= P_SWELL; i++)
        module_desc.set_param(&st, i, (int)i == which ? 100 : 0);
    module_desc.set_param(&st, P_AMOUNT, 100);
    module_desc.set_param(&st, P_RANGE, 40);
    nout = 0, tm.running = 0, tm.pos = 0;
}
/* frames pass; with the transport, a clock tick every tick_len */
static void run(unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK) {
        module_desc.tick(&st, MOD_BLOCK);
        if (tm.running && st.now - st.tick_at >= 1000)
            tm.pos++, module_desc.clock(&st, MOD_CLK_TICK, 1000);
    }
}
static unsigned hit(unsigned key, unsigned vel)   /* a note's on: its velocity out */
{
    unsigned n = nout;
    module_desc.midi_in(&st, 0x90, key, vel);
    CHECK(nout == n + 1 && out[n].st == 0x90 && out[n].d1 == key && out[n].d2 >= 1 && out[n].d2 <= 127,
          "note %u: not passed as one note-on", key);
    return out[n].d2;
}
static void release(unsigned key)
{
    unsigned n = nout;
    module_desc.midi_in(&st, 0x80, key, 0);
    CHECK(nout == n + 1 && out[n].st == 0x80 && out[n].d1 == key, "note-off %u not passed", key);
}

int main(void)
{
    unsigned v[16], i;

    /* amount 0: as it came */
    memset(&st, 0, sizeof st);
    module_desc.create(&st, &host);
    module_desc.set_param(&st, P_AMOUNT, 0);
    for (i = 0; i < 20; i++) {
        CHECK(hit(40 + i % 7, 30 + i * 4) == 30 + i * 4, "amount 0 changed a velocity");
        run(2000), release(40 + i % 7);
    }
    nout = 0;
    module_desc.midi_in(&st, 0xB0, 74, 33);
    CHECK(nout == 1 && out[0].st == 0xB0 && out[0].d1 == 74 && out[0].d2 == 33, "a CC not passed");

    /* metre: a note on each sixteenth of a bar of 4/4 (a tick 1000 frames, a sixteenth 6) */
    only(P_METRE);
    tm.running = 1, tm.pos = 0, st.tick_at = st.now, st.ticked = 1;
    for (i = 0; i < 16; i++) {
        v[i] = hit(60, 100);
        run(3000), release(60), run(3000);
    }
    printf("  metre, a bar of sixteenths:");
    for (i = 0; i < 16; i++)
        printf(" %u", v[i]);
    printf("\n");
    CHECK(v[0] > v[8] && v[8] > v[4] && v[4] == v[12] && v[4] > v[2] && v[2] > v[1] && v[1] == v[3],
          "metre: 1 %u, 3 %u, 2 %u, the and %u, a sixteenth %u", v[0], v[8], v[4], v[2], v[1]);
    CHECK(v[0] > 120, "metre: the one at %u", v[0]);
    /* (a hand 15 ms late still lands on the beat) */
    tm.pos = 96, st.tick_at = st.now;
    run(1500);
    CHECK(hit(62, 100) == v[0], "metre: a note 15 ms after the one is not on it");
    tm.running = 0;

    /* keep: 100 adds to what came, 0 ignores it */
    only(P_METRE);
    tm.running = 1, tm.pos = 0, st.tick_at = st.now, st.ticked = 1;
    module_desc.set_param(&st, P_AMOUNT, 50);
    {
        unsigned a = hit(60, 100), b;
        release(60);
        b = hit(61, 60);
        CHECK(a - b == 40, "keep 100: incoming 100 and 60 came out %u and %u", a, b);
        release(61);
        module_desc.set_param(&st, P_KEEP, 0);
        a = hit(60, 100), release(60), b = hit(61, 20);
        CHECK(a == b, "keep 0: incoming 100 and 20 came out %u and %u", a, b);
        release(61);
    }
    tm.running = 0;

    /* phrase: a line rising to a top: the top louder than the bottom */
    only(P_PHRASE);
    {
        static const unsigned line[8] = { 60, 62, 64, 65, 67, 65, 64, 62 };
        unsigned lo, top;
        for (i = 0; i < 8; i++)
            v[i] = hit(line[i], 100), run(6000), release(line[i]);
        top = hit(72, 100), run(6000), release(72);
        lo = hit(60, 100), run(6000), release(60);
        CHECK(top > 100 && lo < top, "phrase: the top %u, the bottom %u", top, lo);
        printf("  phrase: a top %u, the bottom after it %u\n", top, lo);
    }

    /* runs: notes a 32nd apart soft, a note after a bar's gap strong */
    only(P_RUNS);
    {
        unsigned fast, gap;
        hit(60, 100), run(3000), release(60);
        for (i = 0; i < 6; i++)
            fast = hit(60 + i, 100), run(1500), release(60 + i);
        run(96000);
        gap = hit(60, 100), release(60);
        CHECK(fast < 90 && gap > 110, "runs: a 32nd run %u, after a gap %u", fast, gap);
        printf("  runs: a 32nd run %u, after a gap %u\n", fast, gap);
    }

    /* hands: one key again and again: strong, weak, strong, weak */
    only(P_HANDS);
    for (i = 0; i < 5; i++)
        v[i] = hit(50, 100), run(6000), release(50), run(6000);
    CHECK(v[1] < v[2] && v[2] > v[3] && v[3] < v[4], "hands: %u %u %u %u %u", v[0], v[1], v[2], v[3], v[4]);

    /* chord: held C E G then the top C, then an inner D: the top over the inner */
    only(P_CHORD);
    {
        unsigned top, in;
        hit(48, 100), hit(52, 100), hit(55, 100);
        top = hit(60, 100);
        in = hit(50, 100);
        CHECK(top > 100 && in < 100, "chord: the top %u, an inner voice %u", top, in);
        release(48), release(52), release(55), release(60), release(50);
    }

    /* everything on at once, a velocity keyboard's extremes: still 1-127 */
    memset(&st, 0, sizeof st);
    module_desc.create(&st, &host);
    module_desc.set_param(&st, P_AMOUNT, 100), module_desc.set_param(&st, P_RANGE, 63);
    for (i = 0; i < 200; i++)
        hit(30 + i * 7 % 60, i & 1 ? 127 : 1), run(500 + i * 37 % 4000), release(30 + i * 7 % 60);

    printf("PASS: accent: amount 0 as it came; metre, phrase, runs, hands, chord each as named; keep adds or replaces\n");
    return 0;
}
