/* Host test of modules/scale, through its MIDI interface only: for every root, scale,
 * brightness and modifier, the notes filter mode lets through are chalkwalk-music's pcMask
 * and the notes snap mode makes are its quantize (Scale.h, when ../chalkwalk-music is
 * there beside this repository; else a few keys by hand). Then degree shifts, note-offs
 * reaching the note their note-on became after the key changed, two notes snapped to one,
 * notes from before the module, CC 123, and the labels. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
extern "C" {
#include "module.h"
extern const struct mod_desc scale_desc;
}
#ifdef CHALKWALK_SCALE
#include "chalkwalk/music/Scale.h"
#endif

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: scale: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct { unsigned st, d1, d2; } out[64];
static unsigned nout;
static void midi_out(void *, unsigned st, unsigned d1, unsigned d2)
{
    if (nout < 64)
        out[nout].st = st, out[nout].d1 = d1, out[nout].d2 = d2;
    nout++;
}
static const struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0 };
alignas(8) static unsigned char mem[4096];
static const mod_desc &d = scale_desc;

enum { P_MODE, P_ROOT, P_SCALE, P_BRIGHT, P_MOD, P_SHIFT };

static void fresh(void)
{
    CHECK(d.state_size <= sizeof mem, "state %u bytes", d.state_size);
    memset(mem, 0, sizeof mem);
    CHECK(d.create(mem, &host), "create");
}

static void set(unsigned i, float v) { d.set_param(mem, i, v); }

/* note n on then off: the note played (-1 none); checks the off matches */
static int play(int n)
{
    int got;
    nout = 0;
    d.midi_in(mem, 0x90, (unsigned)n, 100);
    CHECK(nout <= 1, "%d: %u messages", n, nout);
    got = nout ? (int)out[0].d1 : -1;
    nout = 0;
    d.midi_in(mem, 0x80, (unsigned)n, 0);
    CHECK(nout == (got >= 0 ? 1u : 0u) && (got < 0 || ((out[0].st & 0xF0) == 0x80 && (int)out[0].d1 == got)),
          "%d: the note-off (%u messages)", n, nout);
    return got;
}

static unsigned mask_now(void)
{
    unsigned m = 0;
    set(P_MODE, 2);
    for (int pc = 0; pc < 12; pc++)
        if (play(60 + pc) == 60 + pc)
            m |= 1u << pc;
    return m;
}

#ifdef CHALKWALK_SCALE
namespace cm = chalkwalk::music;
static const cm::ScaleType types[6] = { cm::ScaleType::Diatonic, cm::ScaleType::Pentatonic, cm::ScaleType::Triad,
                                        cm::ScaleType::WholeTone, cm::ScaleType::Diminished, cm::ScaleType::Chromatic };
static const cm::NamedModifier mods[6] = { cm::NamedModifier::Harmonic, cm::NamedModifier::Neapolitan,
                                           cm::NamedModifier::HarmonicMajor, cm::NamedModifier::Melodic,
                                           cm::NamedModifier::DoubleHarmonic, cm::NamedModifier::Blues };

static unsigned against_chalkwalk(void)
{
    unsigned keys = 0;
    for (int root = 0; root < 12; root++)
        for (int sc = 0; sc < 6; sc++)
            for (int br = 0; br < 7; br++)
                for (int md = 0; md < 7; md++) {
                    cm::KeySig k;
                    k.root = (uint8_t)root, k.brightness = (int8_t)-br, k.scaleType = types[sc];
                    if (md)
                        k.modifiers.push_back(mods[md - 1]);
                    fresh();
                    set(P_ROOT, root), set(P_SCALE, sc), set(P_BRIGHT, br), set(P_MOD, md);
                    unsigned want = cm::pcMask(k), got = mask_now();
                    CHECK(got == want, "root %d scale %d bright %d mod %d: mask %03x, Scale.h %03x",
                          root, sc, br, md, got, want);
                    set(P_MODE, 1);
                    for (int n = 24; n < 104; n++)
                        CHECK(play(n) == cm::quantize(k, n), "root %d scale %d bright %d mod %d: %d -> %d, Scale.h %d",
                              root, sc, br, md, n, play(n), cm::quantize(k, n));
                    keys++;
                }
    return keys;
}
#endif

int main(void)
{
    unsigned keys = 0;
    CHECK(d.magic == MOD_MAGIC && d.abi == MOD_ABI && d.kind == MOD_MIDI && d.label, "the descriptor");

    fresh();                                /* by hand: C major, D Dorian, A minor pentatonic, harmonic minor */
    CHECK(mask_now() == 0xAB5, "C major %03x", mask_now());
    set(P_ROOT, 2), set(P_BRIGHT, 3);
    CHECK(mask_now() == 0xAB5, "D Dorian (C major's notes) %03x", mask_now());
    set(P_ROOT, 9), set(P_BRIGHT, 4), set(P_SCALE, 1);
    CHECK(mask_now() == 0x295, "A minor pentatonic %03x", mask_now());
    set(P_SCALE, 0), set(P_MOD, 1);
    CHECK(mask_now() == 0xB35, "A harmonic minor %03x", mask_now());
#ifdef CHALKWALK_SCALE
    keys = against_chalkwalk();
#endif

    fresh();                                /* C major, snap: C# (61) ties down to C */
    CHECK(play(61) == 60 && play(63) == 62 && play(66) == 65 && play(64) == 64, "snap");
    set(P_SHIFT, 2);                        /* thirds in the key: C->E, B->D, F#->F->A */
    CHECK(play(60) == 64 && play(71) == 74 && play(66) == 69, "shift +2");
    set(P_SHIFT, -7);
    CHECK(play(60) == 48 && play(5) == 0 && play(127) == 115, "shift -7, the ends");
    set(P_SHIFT, 0), set(P_MODE, 0);
    CHECK(play(61) == 61, "off passes");

    fresh();                                /* the off goes where the on went, the key changed between */
    nout = 0;
    d.midi_in(mem, 0x91, 61, 90);
    CHECK(nout == 1 && out[0].st == 0x91 && out[0].d1 == 60 && out[0].d2 == 90, "on, channel 2");
    set(P_ROOT, 1);
    nout = 0;
    d.midi_in(mem, 0x91, 61, 0);            /* note-on velocity 0 is an off */
    CHECK(nout == 1 && out[0].d1 == 60 && out[0].d2 == 0, "off after the key changed: %u, %u", nout, out[0].d1);

    fresh();                                /* C and C# both snap to C: one off, at the last */
    nout = 0;
    d.midi_in(mem, 0x90, 60, 100), d.midi_in(mem, 0x90, 61, 100);
    d.midi_in(mem, 0x80, 61, 0);
    CHECK(nout == 2, "two ons, the first off kept back (%u)", nout);
    d.midi_in(mem, 0x80, 60, 0);
    CHECK(nout == 3 && (out[2].st & 0xF0) == 0x80 && out[2].d1 == 60, "the off at the last");

    fresh();                                /* an off for a note never seen passes; filtered offs don't */
    nout = 0;
    d.midi_in(mem, 0x80, 61, 0);
    CHECK(nout == 1 && out[0].d1 == 61, "unseen off passes");
    set(P_MODE, 2);
    CHECK(play(61) == -1, "filtered");
    nout = 0;
    d.midi_in(mem, 0x90, 64, 100), d.midi_in(mem, 0xB0, 123, 0);
    CHECK(nout == 2 && out[1].st == 0xB0 && out[1].d1 == 123, "CC 123 passes");
    nout = 0;
    d.midi_in(mem, 0x80, 64, 0);            /* after all notes off: unseen again */
    CHECK(nout == 1, "off after CC 123");
    nout = 0;
    d.midi_in(mem, 0xE0, 0, 64);
    CHECK(nout == 1 && out[0].st == 0xE0, "pitch bend passes");

    CHECK(!strcmp(d.label(P_BRIGHT, 3), "Dorian") && !strcmp(d.label(P_ROOT, 10), "Bb")
          && !strcmp(d.label(P_MODE, 2.2f), "filter") && !d.label(P_SHIFT, 1), "labels");
    for (unsigned i = 0; i < d.nparams; i++)
        for (float v = d.params[i].min; v <= d.params[i].max; v += 1)
            CHECK(!d.label(i, v) || strlen(d.label(i, v)) <= 6, "label %u %g longer than a cell (6)", i, v);

    {                                       /* the set's key: followed from the next note; its own wins */
        static mod_time T;
        static const struct mod_host h2 = { MOD_ABI, 48000, 0, 0, midi_out, 0, 0, &T };
        memset(mem, 0, sizeof mem);
        CHECK(d.create(mem, &h2), "create");
        CHECK(play(61) == 60, "C Ionian with no key set: %d", play(61));
        T.key_root = 2, T.key_mode = -1;    /* D Lydian: C#, G# */
        CHECK(play(61) == 61 && play(68) == 68 && play(65) != 65, "the set's key isn't followed");
        d.set_param(mem, P_ROOT, 0), d.set_param(mem, P_BRIGHT, 1);
        CHECK(play(61) == 60, "its own key lost");
        CHECK(!strcmp(d.label(P_ROOT, -1), "key") && !strcmp(d.label(P_BRIGHT, -1), "key"), "labels");
    }

    if (keys)
        printf("PASS: scale: %u keys (root x scale x mode x modifier) equal chalkwalk-music's Scale.h, masks and snaps; "
               "shifts, note-offs, labels\n", keys);
    else
        printf("PASS: scale: keys by hand (no ../chalkwalk-music to compare with), shifts, note-offs, labels\n");
    return 0;
}
