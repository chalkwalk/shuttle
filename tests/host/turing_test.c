/* Host test of modules/turing: locked (change 0) the notes loop with the register's length,
 * at 100 % they loop inverted (twice the length), at 50 % they don't; density 0 rests and
 * 100 % plays every step; held mode plays only held notes (over its octaves), free mode
 * stays within its range; the host's clock steps it; off passes notes through; one note
 * at a time, each ended. The module is included whole to reach its state. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/turing/turing.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: turing: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static int notes[4096];                     /* note-ons in order */
static unsigned nnotes, sounding, nmsg;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    nmsg++;
    if ((st & 0xF0) == 0x90 && d2) {
        CHECK(!sounding, "a note-on while %u sounds", sounding);
        sounding = d1 + 1;
        if (nnotes < 4096)
            notes[nnotes++] = (int)d1;
    } else if ((st & 0xF0) == 0x80 || (st & 0xF0) == 0x90) {
        CHECK(sounding == d1 + 1, "the off for %u, %u sounding", d1, sounding);
        sounding = 0;
    }
}
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0 };
static struct state s;

static void fresh(void)
{
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
    nnotes = sounding = nmsg = 0;
}

/* one step at 120 BPM, 4 a beat: 6000 frames */
static void steps(unsigned n)
{
    unsigned i;
    for (i = 0; i < n * 6000; i += 64)
        module_desc.tick(&s, 64);
}

static void hold(const unsigned char *ns, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++)
        module_desc.midi_in(&s, 0x90, ns[i], 100);
}

/* the steps as played: the note, or -1 for a rest (needs density 100 to line up) */
static unsigned period(const int *x, unsigned n)
{
    unsigned p, i;
    for (p = 1; p < n / 2; p++) {
        for (i = p; i < n && x[i] == x[i - p]; i++)
            ;
        if (i == n)
            return p;
    }
    return 0;
}

int main(void)
{
    static const unsigned char chord[] = { 60, 64, 67 };
    unsigned i, len, p;

    for (len = 3; len <= 16; len += 13) {   /* locked: the length; invert: twice it */
        fresh();
        module_desc.set_param(&s, P_LENGTH, (float)len);
        module_desc.set_param(&s, P_CHANGE, 0);
        module_desc.set_param(&s, P_DENSITY, 100);
        module_desc.set_param(&s, P_MODE, M_FREE);
        hold(chord, 1);
        steps(64);
        p = period(notes + 2, nnotes - 2);
        CHECK(nnotes >= 63 && p && len % p == 0, "locked, length %u: period %u (%u notes)", len, p, nnotes);
        fresh();
        module_desc.set_param(&s, P_LENGTH, (float)len);
        module_desc.set_param(&s, P_CHANGE, 100);
        module_desc.set_param(&s, P_DENSITY, 100);
        module_desc.set_param(&s, P_MODE, M_FREE);
        hold(chord, 1);
        steps(96);
        p = period(notes + 2, nnotes - 2);
        CHECK(p && (2 * len) % p == 0 && len % p, "invert, length %u: period %u", len, p);
    }
    fresh();                                /* 50 %: no loop */
    module_desc.set_param(&s, P_CHANGE, 50), module_desc.set_param(&s, P_DENSITY, 100);
    module_desc.set_param(&s, P_MODE, M_FREE);
    hold(chord, 1);
    steps(200);
    CHECK(period(notes + 2, nnotes - 2) == 0, "50 %% loops at %u", period(notes + 2, nnotes - 2));
    for (i = 0; i < nnotes; i++)            /* free: within 2 octaves of the lowest held */
        CHECK(notes[i] >= 60 && notes[i] <= 84, "free note %d", notes[i]);

    fresh();                                /* held: only held notes and their octave */
    module_desc.set_param(&s, P_CHANGE, 50), module_desc.set_param(&s, P_DENSITY, 100);
    hold(chord, 3);
    steps(200);
    CHECK(nnotes >= 199, "every step plays at density 100 (%u)", nnotes);
    for (i = 0; i < nnotes; i++)
        CHECK(notes[i] % 12 == 0 || notes[i] % 12 == 4 || notes[i] % 12 == 7, "held note %d", notes[i]);
    for (i = 0; i < nnotes && notes[i] < 72; i++)
        ;
    CHECK(i < nnotes, "the second octave never played");

    fresh();                                /* density: 0 rests, 50 % about half */
    module_desc.set_param(&s, P_CHANGE, 50), module_desc.set_param(&s, P_DENSITY, 0);
    hold(chord, 3);
    steps(100);
    CHECK(nnotes == 0, "density 0 played %u", nnotes);
    module_desc.set_param(&s, P_DENSITY, 50);
    steps(400);
    CHECK(nnotes > 120 && nnotes < 280, "density 50: %u of 400", nnotes);
    module_desc.midi_in(&s, 0x80, 60, 0), module_desc.midi_in(&s, 0x80, 64, 0), module_desc.midi_in(&s, 0x80, 67, 0);
    CHECK(!sounding, "released: still sounding");
    i = nnotes;
    steps(10);
    CHECK(nnotes == i, "plays with nothing held");

    fresh();                                /* the host's clock: rate 4, a step each 6 ticks */
    module_desc.set_param(&s, P_DENSITY, 100);
    hold(chord, 3);
    module_desc.clock(&s, MOD_CLK_START, 0);
    for (i = 0; i < 24 * 4; i++) {
        module_desc.clock(&s, MOD_CLK_TICK, 1000);
        module_desc.tick(&s, 1000);
    }
    CHECK(nnotes == 16, "clocked: %u steps in 4 beats", nnotes);
    steps(50);
    CHECK(nnotes == 16, "its own tempo while clocked");

    fresh();                                /* slower than a beat: 1/1 is a step in four */
    module_desc.set_param(&s, P_DENSITY, 100), module_desc.set_param(&s, P_RATE, -1);
    hold(chord, 3);
    module_desc.clock(&s, MOD_CLK_START, 0);
    for (i = 0; i < 24 * 8; i++) {
        module_desc.clock(&s, MOD_CLK_TICK, 1000);
        module_desc.tick(&s, 1000);
    }
    CHECK(nnotes == 2, "clocked at 1/1: %u steps in 8 beats", nnotes);
    fresh();                                /* and on its own */
    module_desc.set_param(&s, P_DENSITY, 100), module_desc.set_param(&s, P_RATE, -2);
    hold(chord, 3);
    for (i = 0; i < 24 * 16; i++)
        module_desc.tick(&s, 1000);
    CHECK(nnotes == 2, "free at 2/1: %u steps in 16 beats", nnotes);
    CHECK(!strcmp(module_desc.label(P_RATE, 0), "1/2") && !strcmp(module_desc.label(P_RATE, -1), "1/1")
          && !strcmp(module_desc.label(P_RATE, -2), "2/1") && !module_desc.label(P_RATE, 4), "rate words");

    fresh();                                /* off: straight through */
    module_desc.set_param(&s, P_MODE, M_OFF);
    hold(chord, 1);
    CHECK(nnotes == 1 && notes[0] == 60, "off passes");
    module_desc.midi_in(&s, 0x80, 60, 0);
    CHECK(!sounding, "off passes the off");
    CHECK(!strcmp(module_desc.label(P_MODE, 2), "free") && !strcmp(module_desc.label(P_CHANGE, 0), "locked")
          && !module_desc.label(P_CHANGE, 30), "labels");
    {   /* stopped: plays on by itself, or waits with the transport */
        unsigned w;
        for (w = 0; w < 2; w++) {
            fresh();
            module_desc.set_param(&s, P_STOPPED, (float)w);
            module_desc.set_param(&s, P_DENSITY, 100);
            module_desc.midi_in(&s, 0x90, 60, 100);
            steps(20);
            CHECK(w ? nnotes == 0 : nnotes > 4, "stopped %u: %u notes", w, nnotes);
        }
        CHECK(!strcmp(module_desc.label(P_STOPPED, 1), "waits"), "label");
    }
    printf("PASS: turing: locked loops at its length, inverted at twice, 50 %% doesn't; density, held/free, clock, off\n");
    return 0;
}
