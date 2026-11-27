/* Host test of modules/euclid: E(k, n) as chalkwalk-music has it, the orderings, the
 * pattern skipping notes of the arpeggio, the rhythm's onsets and gates to the next one,
 * chords, and messages passed through. The module is included whole to reach hit(). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/euclid/euclid.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: euclid: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct { uint8_t st, d1, d2; uint32_t at; } out[4096];
static unsigned nout;
static uint32_t frame;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    out[nout].st = st, out[nout].d1 = d1, out[nout].d2 = d2, out[nout].at = frame;
    nout++;
}
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0 };

static void pattern(int steps, int pulses, int offset, char *s)
{
    int i;
    for (i = 0; i < steps; i++)
        s[i] = hit(i, steps, pulses, offset) ? 'x' : '.';
    s[steps] = 0;
}

static struct state *fresh(void)
{
    static struct state s;
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
    nout = 0;
    frame = 0;
    return &s;
}

static void run(struct state *s, unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK, frame += MOD_BLOCK)
        module_desc.tick(s, MOD_BLOCK);
}

/* the notes started, in order, into ns (at most max) */
static unsigned ons(uint8_t *ns, uint32_t *at, unsigned max)
{
    unsigned i, n = 0;
    for (i = 0; i < nout && n < max; i++)
        if ((out[i].st & 0xF0) == 0x90 && out[i].d2) {
            if (at)
                at[n] = out[i].at;
            ns[n++] = out[i].d1;
        }
    return n;
}

static void hold(struct state *s, const uint8_t *notes, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++)
        module_desc.midi_in(s, 0x90, notes[i], 100);
}

static void seq_is(struct state *s, unsigned mode, unsigned oct, const char *want)
{
    char got[256] = "";
    unsigned i;
    module_desc.set_param(s, P_MODE, mode);
    module_desc.set_param(s, P_OCT, oct);
    build(s);
    for (i = 0; i < s->nseq; i++)
        sprintf(got + strlen(got), "%s%u", i ? " " : "", s->seq[i]);
    CHECK(!strcmp(got, want), "mode %u x%u: %s (want %s)", mode, oct, got, want);
}

int main(void)
{
    static const uint8_t ceg[3] = { 64, 60, 67 }, cegb[4] = { 60, 64, 67, 71 };
    char p[40];
    uint8_t ns[64];
    uint32_t at[64];
    unsigned n, i;
    struct state *s;

    pattern(8, 3, 0, p);
    CHECK(!strcmp(p, "x..x..x."), "E(3,8) %s", p);
    pattern(8, 3, 1, p);
    CHECK(!strcmp(p, ".x..x..x"), "E(3,8) offset 1 %s", p);
    pattern(8, 5, 0, p);
    CHECK(!strcmp(p, "x.x.xx.x"), "E(5,8) %s", p);
    pattern(4, 0, 0, p);
    CHECK(!strcmp(p, "...."), "E(0,4) %s", p);
    pattern(4, 9, 0, p);
    CHECK(!strcmp(p, "xxxx"), "E(9,4) %s", p);
    pattern(8, 3, -1, p);
    CHECK(!strcmp(p, "..x..x.x"), "E(3,8) offset -1 %s", p);

    /* the orderings, from E C G held (played order 64 60 67) */
    s = fresh();
    hold(s, ceg, 3);
    seq_is(s, M_UP, 1, "60 64 67");
    seq_is(s, M_DOWN, 1, "67 64 60");
    seq_is(s, M_UPDOWN, 1, "60 64 67 64");
    seq_is(s, M_UPDOWN_INC, 1, "60 64 67 67 64 60");
    seq_is(s, M_PLAYED, 1, "64 60 67");
    seq_is(s, M_UP, 2, "60 64 67 72 76 79");
    seq_is(s, M_PLAYED, 2, "64 60 67 76 72 79");
    module_desc.midi_in(s, 0x80, 64, 0);
    module_desc.midi_in(s, 0x90, 60, 0);    /* note on velocity 0 is a note off */
    hold(s, cegb + 1, 3);
    seq_is(s, M_CONVERGE, 1, "64 71 67");
    seq_is(s, M_DIVERGE, 1, "67 71 64");
    module_desc.midi_in(s, 0x90, 60, 100);
    seq_is(s, M_CONVERGE, 1, "60 71 64 67");
    seq_is(s, M_DIVERGE, 1, "67 64 71 60");

    /* the rhythm alone: E(5,8) at 120 BPM, 4 steps a beat (6000 frames a step), gate 100%:
     * onsets on steps 0 2 4 5 7, each held to the next onset */
    s = fresh();
    module_desc.set_param(s, P_GATE, 100);
    hold(s, cegb, 4);
    run(s, 48000);
    n = ons(ns, at, 64);
    CHECK(n == 5, "E(5,8): %u notes in a bar (want 5)", n);
    {
        static const uint32_t when[5] = { 0, 12000, 24000, 30000, 42000 };
        static const uint8_t what[5] = { 60, 64, 67, 71, 60 };
        for (i = 0; i < 5; i++)
            CHECK(at[i] / MOD_BLOCK == when[i] / MOD_BLOCK && ns[i] == what[i],
                  "note %u: %u at %u (want %u at %u)", i, ns[i], at[i], what[i], when[i]);
    }
    for (i = 0; i < nout; i++)              /* the first note off at the second's onset */
        if (out[i].st == 0x80 && out[i].d1 == 60)
            break;
    CHECK(i < nout && out[i].at / MOD_BLOCK == 12000 / MOD_BLOCK, "gate: off at %u (want 12000)", out[i].at);

    /* the pattern alone: E(2,4) over C E G, every step played: C, (E skipped) G, (C) E, (G) C */
    s = fresh();
    module_desc.set_param(s, P_RBEATS, 8);
    module_desc.set_param(s, P_PSTEPS, 4);
    module_desc.set_param(s, P_PBEATS, 2);
    hold(s, ceg, 3);
    run(s, 4 * 6000);
    n = ons(ns, 0, 64);
    CHECK(n == 4 && ns[0] == 60 && ns[1] == 67 && ns[2] == 64 && ns[3] == 60,
          "pattern E(2,4): %u notes %u %u %u %u (want 60 67 64 60)", n, ns[0], ns[1], ns[2], ns[3]);

    /* an empty pattern plays nothing, and does not hang */
    s = fresh();
    module_desc.set_param(s, P_PBEATS, 0);
    hold(s, ceg, 3);
    run(s, 48000);
    CHECK(ons(ns, 0, 64) == 0, "an empty pattern played");

    /* chord: all held notes on each onset; gate 50% of one step = 3000 frames */
    s = fresh();
    module_desc.set_param(s, P_MODE, M_CHORD);
    module_desc.set_param(s, P_RBEATS, 8);
    module_desc.set_param(s, P_GATE, 50);
    hold(s, ceg, 3);
    run(s, 5952);                           /* just short of the second step */
    n = ons(ns, 0, 64);
    CHECK(n == 3, "chord: %u notes on the first step (want 3)", n);
    for (i = 0; i < nout && out[i].st != 0x80; i++)
        ;
    CHECK(i < nout && out[i].at / MOD_BLOCK == 3000 / MOD_BLOCK, "chord gate at %u", out[i].at);

    /* off passes notes straight through; other messages always pass; going off ends notes */
    s = fresh();
    module_desc.midi_in(s, 0xB0, 1, 64);
    CHECK(nout == 1 && out[0].st == 0xB0, "a CC was not passed through");
    module_desc.set_param(s, P_GATE, 100);
    hold(s, ceg, 1);
    run(s, MOD_BLOCK);
    nout = 0;
    module_desc.set_param(s, P_MODE, M_OFF);
    CHECK(nout == 1 && out[0].st == 0x80 && out[0].d1 == 64, "turning off did not end the note");
    module_desc.midi_in(s, 0x90, 50, 90);
    CHECK(nout == 2 && out[1].st == 0x90 && out[1].d1 == 50, "off: a note was not passed through");

    /* random stays within the held notes */
    s = fresh();
    module_desc.set_param(s, P_MODE, M_RANDOM);
    module_desc.set_param(s, P_RBEATS, 8);
    hold(s, ceg, 3);
    run(s, 48000);
    n = ons(ns, 0, 64);
    for (i = 0; i < n; i++)
        CHECK(ns[i] == 60 || ns[i] == 64 || ns[i] == 67, "random played %u", ns[i]);
    CHECK(n == 8, "random: %u notes", n);

    /* the host's clock: START, then a tick each 500 frames (24 a beat = 125 BPM); rate 4 is a
     * step each 6 ticks = 3000 frames; E(5,8) onsets on steps 0 2 4 5 7 */
    s = fresh();
    module_desc.set_param(s, P_GATE, 100);
    hold(s, cegb, 4);
    module_desc.clock(s, MOD_CLK_START, 0);
    for (i = 0; i < 48; i++) {
        module_desc.clock(s, MOD_CLK_TICK, 500);
        {
            unsigned k;
            for (k = 0; k < 500; k += 100, frame += 100)
                module_desc.tick(s, 100);
        }
    }
    n = ons(ns, at, 64);
    CHECK(n == 5, "clock: %u notes in 8 steps (want 5)", n);
    {
        static const uint32_t when[5] = { 0, 6000, 12000, 15000, 21000 };
        for (i = 0; i < 5; i++)
            CHECK(at[i] == when[i], "clock: note %u at %u (want %u)", i, at[i], when[i]);
    }
    for (i = 0; i < nout && out[i].st != 0x80; i++)
        ;
    CHECK(i < nout && out[i].at == 6000, "clock: the gate ends at %u (want 6000: the next onset)", out[i].at);
    module_desc.clock(s, MOD_CLK_STOP, 0);
    run(s, 48000);
    CHECK(ons(ns, 0, 64) == 5, "clock: played on after STOP (its own tempo)");

    {                                       /* chordN: every combination, in each order; on the rhythm; the pattern skips */
        static const uint8_t three[3] = { 60, 64, 67 }, drums[4] = { 36, 38, 42, 46 };
        static const uint8_t pairs[6] = { 60, 64, 60, 67, 64, 67 };
        uint8_t got[64], list[4096][3];
        unsigned a, b, c, w, t = 0, o;
        s = fresh();
        module_desc.set_param(s, P_MODE, M_CHORDN);
        module_desc.set_param(s, P_RBEATS, 8);
        hold(s, three, 3);
        run(s, 17000);
        CHECK(ons(got, 0, 64) == 6 && !memcmp(got, pairs, 6), "chordN 2 of 3: %u notes", ons(got, 0, 64));
        s = fresh();                        /* four drums, two at once: six, then round again */
        module_desc.set_param(s, P_MODE, M_CHORDN);
        module_desc.set_param(s, P_RBEATS, 8);
        hold(s, drums, 4);
        run(s, 41000);
        CHECK(ons(got, 0, 64) == 14 && got[0] == 36 && got[1] == 38 && got[10] == 42 && got[11] == 46
              && got[12] == 36 && got[13] == 38, "chordN 2 of 4: %u notes, %u %u", ons(got, 0, 64), got[10], got[11]);
        for (i = 0; i < nout; i++)
            CHECK(!((out[i].st & 0xF0) == 0x90) || (out[i].at + MOD_BLOCK) % 6000 < 2 * MOD_BLOCK, "chordN: a note off the rhythm");
        s = fresh();                        /* notes above what's held: all of them, as chord */
        module_desc.set_param(s, P_MODE, M_CHORDN);
        module_desc.set_param(s, P_NOTES, 8);
        hold(s, three, 3);
        run(s, 100);
        CHECK(ons(got, 0, 64) == 3, "chordN: more notes than keys");
        s = fresh();                        /* a key an octave up with octaves 2: once in the list */
        module_desc.set_param(s, P_MODE, M_CHORDN);
        module_desc.set_param(s, P_OCT, 2);
        { static const uint8_t oc[2] = { 60, 72 }; hold(s, oc, 2); }
        build(s);
        CHECK(s->nseq == 3, "chordN: %u notes from 60, 72 over two octaves", s->nseq);
        for (a = 0; a < 6; a++)             /* numbers and combinations agree with a plain list */
            for (b = a + 1; b < 6; b++)
                for (c = b + 1; c < 6; c++)
                    list[t][0] = (uint8_t)a, list[t][1] = (uint8_t)b, list[t++][2] = (uint8_t)c;
        CHECK(t == binom(6, 3) && binom(24, 12) == 2704156u && binom(4, 9) == 0, "binom");
        for (w = 0; w < t; w++) {
            uint8_t k[3];
            combination(6, 3, w, k);
            CHECK(!memcmp(k, list[w], 3), "combination %u", w);
        }
        for (o = 0; o < NORDERS; o++) {     /* each order reaches all of them */
            unsigned seen[20] = { 0 }, n = 2 * t;
            for (w = 0; w < n; w++) {
                uint32_t r = in_order(o, w, t);
                CHECK(r < t, "order %u: %u of %u", o, r, t);
                seen[r]++;
            }
            for (w = 0; w < t; w++)
                CHECK(seen[w], "order %u misses %u", o, w);
        }
        CHECK(in_order(O_CONVERGE, 1, 8) == 7 && in_order(O_CONVERGE, 2, 8) == 1 && in_order(O_DOWN, 0, 8) == 7
              && in_order(O_UPDOWN, 7, 5) == 1 && in_order(O_UPDOWN_INC, 5, 5) == 4, "orders' shapes");
        CHECK(in_order(O_DIVERGE, 0, 9) == 4, "diverge starts in the middle: %u", in_order(O_DIVERGE, 0, 9));
        CHECK(!strcmp(module_desc.label(P_MODE, M_CHORDN), "chordN") && !strcmp(module_desc.label(P_ORDER, O_CONVERGE), "conv"), "labels");
    }

    puts("PASS: euclid: E(k,n) and rotation, orderings, rhythm onsets and gates, pattern skips, chord, pass-through, the host's clock");
    return 0;
}
