// Host test of modules/melody: the note choice is chalkwalk-music's (NoteStrength.h's
// noteStrength and rankCeiling, Melody.h's chooseNote) on random keys, chords, pools, aims and
// histories (against the headers themselves when ../chalkwalk-music is beside us); then the
// module on a timeline: a step each rate while running, nothing while stopped, every note in
// range and in the key or the chord, chord tones on the downbeats, the phrase repeating from
// the seed, comp playing the progression's chords, no note left on at a stop, labels.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include "module.h"
#ifdef CHALKWALK_MELODY
#include <chalkwalk/music/Melody.h>
#include <chalkwalk/music/NoteStrength.h>
namespace cw = chalkwalk::music;
#endif
extern "C" {
extern const mod_desc melody_desc;
int melody_strength(int root, int bright, int sc, int pc, int chord_root, unsigned chord_tones);
int melody_ceiling(int strength, int has_chart);
unsigned melody_choose(const int *cand, const int *rank, unsigned n, int ceiling, int aim, int last_note, int last_move,
                       const int *w);
}

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: melody: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define TICK            1000

static const mod_desc &d = melody_desc;
static mod_time T = { 0, 0, TICK, 120, 4, 4 };
static struct { unsigned st, n, v, pos; } ev[4096];
static unsigned nev;
static int sounding[128];
static void midi_out(void *, unsigned st, unsigned n, unsigned v)
{
    if ((st & 0xF0) == 0x90 && v)
        sounding[n]++;
    else if ((st & 0xF0) == 0x80 || (st & 0xF0) == 0x90)
        sounding[n]--;
    if (nev < 4096)
        ev[nev].st = st & 0xF0, ev[nev].n = n, ev[nev].v = v, ev[nev].pos = T.pos;
    nev++;
}
static mod_host host = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, 0, &T };
alignas(8) static unsigned char mem[4096];
static unsigned seed = 12345;
static unsigned rnd(unsigned n) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % n; }

static void set(const char *name, float v)
{
    unsigned i;
    for (i = 0; i < d.nparams && strcmp(d.params[i].name, name); i++)
        ;
    CHECK(i < d.nparams, "no %s", name);
    d.set_param(mem, i, v);
}
// the step length by its word ("1/16", "1/8.", "1/4T"): the list's index (msdk/steprate.h)
static float len_of(const char *w)
{
    unsigned p;
    for (p = 0; p < d.nparams && strcmp(d.params[p].name, "step len"); p++)
        ;
    CHECK(p < d.nparams, "no step len");
    for (int i = (int)d.params[p].min; i <= (int)d.params[p].max; i++)
        if (d.label(p, (float)i) && !strcmp(d.label(p, (float)i), w))
            return (float)i;
    CHECK(0, "no step length %s", w);
    return 0;
}

static void fresh(void)
{
    CHECK(d.state_size <= sizeof mem, "state %u", d.state_size);
    memset(mem, 0, sizeof mem);
    memset(sounding, 0, sizeof sounding);
    CHECK(d.create(mem, &host), "create");
    nev = 0;
}

static void run_to(unsigned end)            // as Shuttle: frames up to each tick, then the tick
{
    for (; T.pos < end; T.pos++) {
        d.tick(mem, TICK);
        d.clock(mem, MOD_CLK_TICK, TICK);
    }
}
static void start(void) { T.pos = 0, T.running = 1; d.clock(mem, MOD_CLK_START, 0); }

static unsigned key_mask(int root, int bright)    // diatonic, as Scale.h
{
    unsigned m = 0;
    for (int e = 0; e < 7; e++)
        m |= 1u << (((root + 7 * (bright + e)) % 12 + 12) % 12);
    return m;
}

int main(void)
{
    unsigned i, k, n;
#ifdef CHALKWALK_MELODY
    for (i = 0; i < 200000; i++) {          // noteStrength and rankCeiling
        cw::KeySig key;
        int sc = (int)rnd(6), chord_root = rnd(4) ? (int)rnd(12) : -1, pc = (int)rnd(12), str = (int)rnd(4);
        unsigned tones = chord_root >= 0 ? (1u << chord_root) | rnd(4096) : 0;
        key.root = (uint8_t)rnd(12), key.brightness = (int8_t)-(int)rnd(7), key.scaleType = (cw::ScaleType)sc;
        cw::SoundingChord c;
        c.root = chord_root, c.tones = (uint16_t)tones;
        int want = cw::noteStrength(key, pc, c), got = melody_strength(key.root, key.brightness, sc, pc, chord_root, tones);
        CHECK(got == want, "strength of %d in %d/%d/%d over %d %03x: %d, want %d", pc, key.root, key.brightness, sc,
              chord_root, tones, got, want);
        CHECK(melody_ceiling(str, c.present()) == cw::rankCeiling(str, c.present()), "ceiling %d", str);
    }
    for (i = 0; i < 200000; i++) {          // chooseNote
        std::vector<int> cand, rank;
        int base = 40 + (int)rnd(30), w[4] = { 1 + (int)rnd(2), (int)rnd(5), (int)rnd(3), (int)rnd(6) };
        n = 1 + rnd(24);
        for (k = 0; k < n; k++)
            cand.push_back(base + (int)k + (int)rnd(2) * (int)k), rank.push_back((int)rnd(100));
        int ceiling = (int)rnd(110), aim = base + (int)rnd(40) - 5;
        cw::MelodyState st;
        if (rnd(5)) {
            st.lastNote = base + (int)rnd(30);
            st.lastMove = (int)rnd(25) - 12;
        }
        cw::MelodyWeights mw;
        mw.contour = w[0], mw.interval = w[1], mw.direction = w[2], mw.repeat = w[3];
        unsigned want = (unsigned)cw::chooseNote(cand, rank, ceiling, aim, st, mw);
        unsigned got = melody_choose(cand.data(), rank.data(), n, ceiling, aim, st.lastNote, st.lastMove, w);
        CHECK(got == want, "choose: %u, want %u", got, want);
    }
#endif

    {                                       // the set's key: followed by default, moved while it plays; its own wins
        fresh();
        T.key_root = 2, T.key_mode = 4;     // D Aeolian: Bb
        set("density", 100), set("phrase", 4);
        start();
        run_to(96 * 4);
        unsigned m = key_mask(2, -5), bb = 0;
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v) {
                CHECK(m >> (ev[i].n % 12) & 1, "note %u outside the set's key", ev[i].n);
                bb += ev[i].n % 12 == 10;
            }
        CHECK(bb, "D Aeolian's Bb never came: the key not followed");
        nev = 0;
        T.key_root = 4, T.key_mode = 0;     // E major: while it runs
        d.tick(mem, 1);
        run_to(96 * 8);
        m = key_mask(4, -1);
        for (i = 1; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v)
                CHECK(m >> (ev[i].n % 12) & 1, "note %u: the key moved, the module didn't", ev[i].n);
        fresh();
        T.pos = 0;
        set("root", 0), set("bright", 1);   // its own: C Ionian, whatever the set's
        T.key_root = 2, T.key_mode = 4;
        start();
        run_to(96 * 2);
        m = key_mask(0, -1);
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v)
                CHECK(m >> (ev[i].n % 12) & 1, "note %u: its own key lost", ev[i].n);
        T.key_root = 0, T.key_mode = 0, T.pos = 0, T.running = 0;
        CHECK(!strcmp(d.label(1, -1), "key") && !strcmp(d.label(3, -1), "key"), "labels");
    }

    {                                       // slow rates: a note each bar; the chords still change each bar at 2/1
        fresh();
        T.pos = 0;
        set("step len", len_of("1/1")), set("density", 100), set("chords", 2), set("mode", 1);
        start();
        run_to(96 * 4);
        unsigned ons = 0;
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v) {
                CHECK(ev[i].pos % 96 == 0, "1/1: a note at %u", ev[i].pos);
                ons++;
            }
        CHECK(ons == 4, "1/1: %u notes in four bars", ons);
        CHECK(len_of("1/4T") < len_of("1/8") && len_of("1/8.") < len_of("1/4T"), "step words: no dotted or triplet in order");
        fresh();
        T.pos = 0;
        set("step len", len_of("2/1")), set("density", 0), set("mode", 3);
        start();
        run_to(96 * 4);
        unsigned bars = 0, last = ~0u;
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v && ev[i].pos != last)
                last = ev[i].pos, bars++;
        CHECK(bars == 4, "2/1 with comp: chords at %u places in four bars", bars);
        T.pos = 0, T.running = 0;
    }

    fresh();                                // defaults: C Ionian, I-V-vi-IV a bar each, 1/16, an arch
    set("phrase", 4);
    start();
    run_to(96 * 8);
    {
        static const unsigned prog[4][3] = { { 0, 4, 7 }, { 7, 11, 2 }, { 9, 0, 4 }, { 5, 9, 0 } };
        unsigned ons = 0, down = 0, mask = key_mask(0, -1);
        for (i = 0; i < nev; i++) {
            if (ev[i].st != 0x90 || !ev[i].v)
                continue;
            ons++;
            CHECK(ev[i].pos % 6 == 0, "note off the 1/16 grid at %u", ev[i].pos);
            CHECK(ev[i].n >= 61 && ev[i].n <= 73, "note %u out of range", ev[i].n);
            CHECK(mask >> (ev[i].n % 12) & 1, "note %u out of the key", ev[i].n);
            if (ev[i].pos % 48 == 0) {      // downbeat and mid-bar: the bar's chord's tones
                const unsigned *c = prog[ev[i].pos / 96 % 4];
                unsigned pc = ev[i].n % 12;
                CHECK(pc == c[0] || pc == c[1] || pc == c[2], "note %u at %u not in the chord", ev[i].n, ev[i].pos);
                down++;
            }
        }
        CHECK(down == 16, "%u strong notes in 8 bars", down);
        CHECK(ons > 8 * 16 * 6 / 10 && ons <= 8 * 16, "%u notes in 8 bars of 1/16", ons);
        // the phrase (set to 4 bars, the progression's length) repeats: the same notes
        unsigned a[2][64] = { { 0 } };
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v)
                a[ev[i].pos / 384][ev[i].pos % 384 / 6] = ev[i].n;
        CHECK(!memcmp(a[0], a[1], sizeof a[0]), "the phrase doesn't repeat");
        // and the line moves: not one note
        unsigned distinct = 0, seen[128] = { 0 };
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v && !seen[ev[i].n]++)
                distinct++;
        CHECK(distinct >= 5, "only %u notes used", distinct);
    }
    T.running = 0;
    d.clock(mem, MOD_CLK_STOP, 0);
    for (k = 0; k < 128; k++)
        CHECK(sounding[k] == 0, "note %u left on at the stop", k);

    fresh();                                // free (no phrase): the halves differ; seed changes it
    set("phrase", 0);
    start();
    run_to(96 * 4);
    {
        unsigned a[2][32] = { { 0 } };
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v)
                a[ev[i].pos / 192][ev[i].pos % 192 / 6] = ev[i].n;
        CHECK(memcmp(a[0], a[1], sizeof a[0]), "free running repeats");
    }

    fresh();                                // both: the chords, held from change to change
    set("mode", 3), set("step len", len_of("1/4"));
    start();
    run_to(96 * 4 + 1);
    {
        unsigned chords = 0;
        for (i = 0; i < nev; i++)
            if (ev[i].st == 0x90 && ev[i].v == 70)
                chords++;
        CHECK(chords == 5 * 3, "comp: %u chord notes in 4 bars and a tick", chords);
    }
    T.running = 0;
    d.clock(mem, MOD_CLK_STOP, 0);
    for (k = 0; k < 128; k++)
        CHECK(sounding[k] == 0, "comp: note %u left on at the stop", k);

    {                                       // chords alone: N notes a chord, stacked thirds, near the chord before
        static const int deg[4] = { 0, 4, 5, 3 };           // I-V-vi-IV in C: C, G, A, F
        static const int cmaj[7] = { 0, 2, 4, 5, 7, 9, 11 };
        for (unsigned nn = 1; nn <= 5; nn++) {
            fresh();
            set("mode", 2), set("notes", (float)nn);
            start();
            run_to(96 * 4 + 1);
            unsigned onsets = 0, prev[8] = { 0 }, np = 0;
            for (i = 0; i < nev; ) {
                if (ev[i].st != 0x90 || !ev[i].v) { i++; continue; }
                unsigned pos = ev[i].pos, got[8], ng = 0;
                for (; i < nev && ev[i].pos == pos; i++)
                    if (ev[i].st == 0x90 && ev[i].v && ng < 8)
                        got[ng++] = ev[i].n;
                CHECK(pos % 96 == 0, "chords alone (%u): notes at %u, not a chord change", nn, pos);
                CHECK(ng == nn, "chords alone: %u notes, not %u", ng, nn);
                const int d0 = deg[pos / 96 % 4];
                for (unsigned j = 0; j < ng; j++) {          // each a third above the last, in the key
                    bool in = false;
                    for (unsigned t = 0; t < nn; t++)   // (two: the root and the fifth)
                        in |= (int)(got[j] % 12) == cmaj[(d0 + 2 * (nn == 2 ? 2 * t : t)) % 7];
                    CHECK(in, "chords alone (%u): note %u not in the chord on degree %d", nn, got[j], d0 + 1);
                }
                if (np && nn >= 3) {                          // near the chord before: each moves little
                    unsigned move = 0;
                    for (unsigned j = 0; j < ng; j++) {
                        unsigned best = 99;
                        for (unsigned q = 0; q < np; q++)
                            best = std::min(best, (unsigned)abs((int)got[j] - (int)prev[q]));
                        move += best;
                    }
                    CHECK(move <= 3 * nn, "chords alone (%u): the voicing jumped %u semitones", nn, move);
                }
                memcpy(prev, got, sizeof got), np = ng, onsets++;
            }
            CHECK(onsets == 5, "chords alone (%u): %u chords in 4 bars and a tick", nn, onsets);
            T.running = 0;
            d.clock(mem, MOD_CLK_STOP, 0);
            for (k = 0; k < 128; k++)
                CHECK(sounding[k] == 0, "chords alone: note %u left on at the stop", k);
        }
        fresh();                            // hits: 4 a bar, each ended before the next
        set("mode", 2), set("notes", 3), set("hits", 4), set("gate", 50);
        start();
        run_to(96 * 4);
        unsigned hits = 0, last = ~0u;
        for (i = 0; i < nev; i++) {
            if (ev[i].st == 0x90 && ev[i].v && ev[i].pos != last) {
                CHECK(ev[i].pos % 24 == 0, "hits: a chord at %u", ev[i].pos);
                for (k = 0; k < 128; k++)
                    CHECK(sounding[k] <= 3, "hits: note %u stacked", k);
                last = ev[i].pos, hits++;
            }
        }
        CHECK(hits == 16, "hits: %u chords in 4 bars at 4 a bar", hits);
        T.running = 0;
        d.clock(mem, MOD_CLK_STOP, 0);
        for (k = 0; k < 128; k++)
            CHECK(sounding[k] == 0, "hits: note %u left on at the stop", k);
        fresh();                            // melody alone: one note at a time, no chord
        set("mode", 1), set("step len", len_of("1/16"));
        start();
        for (T.pos = 0; T.pos < 96 * 4; T.pos++) {
            d.tick(mem, TICK), d.clock(mem, MOD_CLK_TICK, TICK);
            int on = 0;
            for (k = 0; k < 128; k++)
                on += sounding[k];
            CHECK(on <= 1, "melody alone: %d notes at once at %u", on, T.pos);
        }
        T.running = 0;
        d.clock(mem, MOD_CLK_STOP, 0);
        CHECK(!strcmp(d.label(0, 0), "off") && !strcmp(d.label(0, 1), "melody") && !strcmp(d.label(0, 2), "chords")
              && !strcmp(d.label(0, 3), "both"), "mode words");
    }

    fresh();                                // held chords: the downbeats take the keys held
    set("chords", 1);
    d.midi_in(mem, 0x90, 50, 100), d.midi_in(mem, 0x90, 53, 100), d.midi_in(mem, 0x90, 57, 100);   // D minor
    CHECK(nev == 0, "held keys passed through");
    start();
    run_to(96 * 4);
    for (i = 0; i < nev; i++)
        if (ev[i].st == 0x90 && ev[i].v && ev[i].pos % 96 == 0)
            CHECK(ev[i].n % 12 == 2 || ev[i].n % 12 == 5 || ev[i].n % 12 == 9, "held: %u on a downbeat", ev[i].n);

    fresh();                                // off: silent; stopped: silent
    set("mode", 0);
    start();
    run_to(96);
    CHECK(nev == 0, "off plays");
    set("mode", 1);
    T.running = 0;
    d.clock(mem, MOD_CLK_STOP, 0);
    nev = 0;

    for (i = 0; i < d.nparams; i++)
        for (k = (unsigned)d.params[i].min; k <= (unsigned)d.params[i].max; k++) {
            const char *l = d.label(i, (float)k);
            CHECK(!l || strlen(l) <= 6, "label %s", l);
        }
    {   // five on five tracks, all variant 1: five phrases; the same seed and variant, the same
        uint32_t heard[6];
        for (unsigned k = 0; k < 6; k++) {
            host.seed = k == 5 ? 1000 : 1000 + 17 * k;
            nev = 0;
            fresh();
            set("variant", 1);
            start();
            set("mode", 1), run_to(8 * 96);
            d.clock(mem, MOD_CLK_STOP, 0);
            uint32_t h = 2166136261u;
            unsigned ons = 0;
            for (unsigned i = 0; i < nev; i++)
                if ((ev[i].st & 0xF0) == 0x90)
                    h = (h ^ ev[i].n) * 16777619u, ons++;
            CHECK(ons > 8, "seed test: %u notes", ons);
            heard[k] = h;
        }
        for (unsigned a = 0; a < 5; a++)
            for (unsigned b = a + 1; b < 5; b++)
                CHECK(heard[a] != heard[b], "melody %u and %u, variant 1, the same phrase", a, b);
        CHECK(heard[0] == heard[5], "the same seed and variant, another phrase");
        host.seed = 0;
    }
    printf("PASS: melody: %snote choice; plays on the grid in range and key, chord tones on the strong beats, the "
           "phrase repeats, chords alone (1-5 notes, voiced near), hits, melody alone, both, held chords, nothing left on, labels\n",
#ifdef CHALKWALK_MELODY
           "= chalkwalk-music's "
#else
           ""
#endif
    );
    return 0;
}
