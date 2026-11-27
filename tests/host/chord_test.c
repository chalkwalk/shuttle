/* Host test of modules/chord: the key's chords on each degree (C major, A minor, 7ths), a
 * note out of the key, shapes, inversions, spread, strum up and down (and a note let go
 * before its strum is done), two chords sharing notes, offs after the settings changed,
 * notes from before the module, CC 123, off. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/chord/chord.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: chord: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct { unsigned st, d1, d2, at; } out[256];
static unsigned nout, frame;
static int on[128];
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    if (nout < 256)
        out[nout].st = st, out[nout].d1 = d1, out[nout].d2 = d2, out[nout].at = frame;
    nout++;
    if ((st & 0xF0) == 0x90 && d2)
        on[d1]++;
    else if ((st & 0xF0) == 0x80 || (st & 0xF0) == 0x90)
        on[d1] = 0;
}
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0 };
static struct state s;

static void fresh(void)
{
    memset(&s, 0, sizeof s);
    memset(on, 0, sizeof on);
    CHECK(module_desc.create(&s, &host), "create");
    nout = frame = 0;
}

static void set(unsigned i, float v) { module_desc.set_param(&s, i, v); }

/* the notes note n's on makes, as "60 64 67"; then its off, which must end them all */
static const char *play(unsigned n)
{
    static char str[64];
    unsigned i, k = 0;
    int left = 0;
    nout = 0;
    module_desc.midi_in(&s, 0x90, n, 100);
    str[0] = 0;
    for (i = 0; i < nout; i++)
        k += (unsigned)sprintf(str + k, "%s%u", k ? " " : "", out[i].d1);
    module_desc.midi_in(&s, 0x80, n, 0);
    for (i = 0; i < 128; i++)
        left += on[i];
    CHECK(!left, "%u: notes left sounding after its off", n);
    return str;
}

#define IS(n, want) do { const char *g_ = play(n); CHECK(!strcmp(g_, want), "%u: \"%s\", want \"%s\"", n, g_, want); } while (0)

int main(void)
{
    unsigned i;
    fresh();                                /* C major, triads */
    IS(60, "60 64 67"); IS(62, "62 65 69"); IS(71, "71 74 77"); IS(67, "67 71 74");
    IS(61, "60 64 67");                     /* C# isn't in the key: C's */
    set(P_NOTES, 4);
    IS(60, "60 64 67 71"); IS(67, "67 71 74 77");
    set(P_NOTES, 2);
    IS(64, "64 67");
    set(P_NOTES, 3), set(P_ROOT, 9), set(P_BRIGHT, 4);  /* A minor */
    IS(69, "69 72 76"); IS(71, "71 74 77"); IS(72, "72 76 79");

    fresh();                                /* shapes */
    set(P_MODE, M_SHAPE);
    IS(60, "60 64 67");
    set(P_SHAPE, 1); IS(60, "60 63 67");
    set(P_SHAPE, 4); IS(60, "60 64 67 71");
    set(P_SHAPE, 7); IS(60, "60 67 72");
    set(P_SHAPE, 11); IS(60, "60 64 67 74");
    set(P_SHAPE, 0), set(P_INV, 1); IS(60, "64 67 72");
    set(P_INV, 2); IS(60, "67 72 76");
    set(P_INV, 3); IS(60, "72 76 79");
    set(P_INV, 0), set(P_SPREAD, 1); IS(60, "60 67 76");
    set(P_SPREAD, 2); IS(60, "60 76 79");
    set(P_SPREAD, 0); IS(126, "126");       /* only what fits */

    fresh();                                /* strum: 10 ms = 480 frames apart, up then down */
    set(P_STRUM, 10);
    module_desc.midi_in(&s, 0x90, 60, 100);
    CHECK(nout == 1 && out[0].d1 == 60, "strum: the first at once");
    for (frame = 0; frame < 2000; frame += 16)
        module_desc.tick(&s, 16);
    CHECK(nout == 3 && out[1].d1 == 64 && out[2].d1 == 67 && out[1].at >= 480 && out[1].at < 500
          && out[2].at >= 960 && out[2].at < 980, "strum up: %u notes, at %u, %u", nout, out[1].at, out[2].at);
    module_desc.midi_in(&s, 0x80, 60, 0);
    set(P_STRUM, -10);
    nout = frame = 0;
    module_desc.midi_in(&s, 0x90, 60, 100);
    CHECK(nout == 1 && out[0].d1 == 67, "strum down: the top first (%u)", out[0].d1);
    module_desc.tick(&s, 600);
    module_desc.midi_in(&s, 0x80, 60, 0);   /* let go before the last */
    module_desc.tick(&s, 2000);
    for (i = 0; i < 128; i++)
        CHECK(!on[i], "strum: %u sounds after the off", i);
    CHECK(nout == 4, "strum down let go: 2 ons, 2 offs (%u)", nout);

    fresh();                                /* C and E minor share E and G: they end with the last */
    module_desc.midi_in(&s, 0x90, 60, 100), module_desc.midi_in(&s, 0x90, 64, 100);
    set(P_ROOT, 3);                         /* changed in between: the offs still match */
    module_desc.midi_in(&s, 0x80, 60, 0);
    CHECK(on[60] == 0 && on[64] == 2 && on[67] == 2 && on[71] == 1, "after C's off: %d %d %d %d",
          on[60], on[64], on[67], on[71]);
    module_desc.midi_in(&s, 0x80, 64, 0);
    for (i = 0; i < 128; i++)
        CHECK(!on[i], "%u sounds after both offs", i);

    fresh();                                /* before the module, CC 123, off */
    nout = 0;
    module_desc.midi_in(&s, 0x80, 50, 0);
    CHECK(nout == 1 && out[0].d1 == 50, "an unseen off passes");
    module_desc.midi_in(&s, 0x90, 60, 100);
    nout = 0;
    module_desc.midi_in(&s, 0xB0, 123, 0);
    CHECK(!on[60] && !on[64] && !on[67] && out[nout - 1].st == 0xB0, "CC 123 ends them and passes");
    set(P_MODE, M_OFF);
    IS(61, "61");
    CHECK(!strcmp(module_desc.label(P_SHAPE, 4), "maj7") && !strcmp(module_desc.label(P_SPREAD, 1), "open"), "labels");
    for (i = 0; i < NP; i++) {
        float v;
        for (v = params[i].min; v <= params[i].max; v += 1)
            CHECK(!module_desc.label(i, v) || strlen(module_desc.label(i, v)) <= 6, "label %u", i);
    }
    {                                       /* the set's key: followed, its own wins */
        static struct mod_time T;
        static const struct mod_host h2 = { MOD_ABI, 48000, 0, 0, midi_out, 0, 0, &T };
        memset(&s, 0, sizeof s);
        CHECK(module_desc.create(&s, &h2), "create");
        T.key_root = 9, T.key_mode = 4;     /* A Aeolian: A's chord is minor */
        IS(69, "69 72 76");
        set(P_ROOT, 0), set(P_BRIGHT, 1);   /* its own: C Ionian, the same notes here */
        T.key_root = 1;
        IS(69, "69 72 76");
        CHECK(!strcmp(module_desc.label(P_ROOT, -1), "key"), "labels");
    }
    printf("PASS: chord: the key's chords, shapes, inversions, spread, strum, shared notes, offs\n");
    return 0;
}
