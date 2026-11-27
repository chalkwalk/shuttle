// Host test of macro's models as poly engines (modules/macro/poly.h): the module named by
// -DPOLY_UNDER_TEST=<name>_desc, with macro (macro_desc) for comparison at model -DPOLY_MODEL.
// One note sounds as macro's model does (level over time within 1.5 dB, the same pitch), stays
// finite and mono, and its voice sleeps after the gate; four notes sound at once, louder than
// one; a seventh note steals; voices 1 plays one note at a time, and with glide (at voices 4
// too, from the last note played)
// slides legato to a key played over a held one and back when it is let go. -DPOLY_PITCH_ONLY: a model
// whose envelope is not macro's (chiptune: macro's rings, unenveloped) is held to the note's pitch
// (harmonics 0, timbre 0) and to sounding, not to macro's level. -DPOLY_TRIM_DB=x: an engine
// levelled apart from macro (docs/LEVELS.md) is held to macro's level less x dB.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"

extern "C" const mod_desc POLY_UNDER_TEST, macro_desc;

static uint32_t millis() { return 0; }
static void logline(const char *s) { puts(s); }
static const mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };
static const char *name;
#ifndef POLY_TRIM_DB
#define POLY_TRIM_DB 0
#endif

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: poly %s: ", name); printf(__VA_ARGS__); puts(""); exit(1); } } while (0)

static float l[96000], r[96000];

static void run(const mod_desc &d, void *m, unsigned n)
{
    for (unsigned i = 0; i < n; i += MOD_BLOCK)
        d.render(m, l + i, r + i, MOD_BLOCK);
}
static float rms(unsigned a, unsigned b)
{
    double s = 0;
    for (unsigned i = a; i < b; i++)
        s += (double)l[i] * l[i];
    return (float)sqrt(s / (b - a));
}
static double pitch(unsigned a, unsigned b)
{
    int best = 0;
    double bestc = -1e30;
    for (int lag = 40; lag < 800; lag++) {
        double c = 0;
        for (unsigned i = a; i < b; i++)
            c += l[i] * l[i + lag];
        if (c > bestc)
            bestc = c, best = lag;
    }
    return 48000.0 / best;
}

int main()
{
    const mod_desc &d = POLY_UNDER_TEST, &mac = macro_desc;
    name = d.name;
    void *m = calloc(1, d.state_size), *mm = calloc(1, mac.state_size);
    CHECK(d.create(m, &host) && mac.create(mm, &host), "create");
    printf("poly %s: state %u bytes (macro's %u)\n", name, (unsigned)d.state_size, (unsigned)mac.state_size);

    // one note against macro's model: the level in 50 ms windows over a second
    float ref[20], got[20];
    mac.set_param(mm, 0, POLY_MODEL);
    for (int k = 0; k < 3; k++)             // macro's harmonics, timbre, morph (an engine's own
        d.set_param(m, k, mac.params[k + 1].def);  // defaults may differ: mallet's a marimba)
#ifdef POLY_PITCH_ONLY
    mac.set_param(mm, 1, 0), mac.set_param(mm, 2, 0);     // macro's harmonics, timbre
    d.set_param(m, 0, 0), d.set_param(m, 1, 0);
#endif
#ifdef POLY_HARMONICS_0                     // (mallet: macro's structure starts from 0 and glides)
    mac.set_param(mm, 1, 0), d.set_param(m, 0, 0);
#endif
    mac.note_on(mm, 57, 100);
    run(mac, mm, 48000);
    for (int w = 0; w < 20; w++) ref[w] = rms(w * 2400, (w + 1) * 2400);
    double fref = pitch(4000, 20000);
#ifdef POLY_PITCH_ONLY
    fref = 220.0;                           // the note's (on macro's square the lag finds a multiple)
#endif
    d.note_on(m, 57, 100);
    run(d, m, 48000);
    for (int w = 0; w < 20; w++) got[w] = rms(w * 2400, (w + 1) * 2400);
    for (unsigned i = 0; i < 48000; i++)
        CHECK(isfinite(l[i]) && l[i] == r[i] && fabsf(l[i]) <= 1.0f, "sample %u: %f / %f", i, l[i], r[i]);
    double f = pitch(4000, 20000);
#ifdef POLY_PITCH_ONLY
    CHECK(got[2] > 1e-2f, "level %.4f at 0.1 s", got[2]);
#else
    for (int w = 1; w < 20; w++)            // (the first: macro's trigger comes 1 ms later)
        if (ref[w] > 1e-3f)
            CHECK(fabsf(20 * log10f(got[w] / ref[w]) - (POLY_TRIM_DB)) < 1.5f, "window %d: %.4f, macro %.4f", w, got[w], ref[w]);
#endif
    CHECK(fabs(f / fref - 1) < 0.01, "pitch %.1f Hz, macro %.1f", f, fref);
    printf("  one note as macro's model %d: level within 1.5 dB over 1 s (%.3f / %.3f at 0.1 s), %.1f Hz\n",
           POLY_MODEL, got[2], ref[2], f);
    d.note_off(m, 57);
    run(d, m, 96000);
#ifdef POLY_RING_S                          // (mallet: a struck body rings on, whatever the note-off)
    for (int k = 0; k < POLY_RING_S / 2; k++)
        run(d, m, 96000);
#endif
    CHECK(rms(96000 - 4800, 96000) < 1e-4f, "still %f two seconds after", rms(96000 - 4800, 96000));

    // four notes at once: louder than one
    float one = got[2];
    d.note_on(m, 48, 100), d.note_on(m, 55, 100), d.note_on(m, 60, 100), d.note_on(m, 64, 100);
    run(d, m, 48000);
    float four = rms(4800, 7200);
    CHECK(four > one * 1.4f, "four notes %.4f, one %.4f", four, one);
    for (int k = 0; k < 4; k++) d.note_off(m, (unsigned[]){48, 55, 60, 64}[k]);
    run(d, m, 96000);
    // seven notes on six voices, then one voice: one note, the last
    for (int k = 0; k < 7; k++) d.note_on(m, 50 + 2 * k, 100);
    run(d, m, 4800);
    d.set_param(m, 9, 1);                   // voices 1
    for (int k = 0; k < 7; k++) d.note_off(m, 50 + 2 * k);
    run(d, m, 96000);
    d.note_on(m, 45, 100), d.note_on(m, 57, 100);
    run(d, m, 24000);
    f = pitch(4000, 20000);
    CHECK(fabs(f / fref - 1) < 0.01, "voices 1: %.1f Hz, not the last note's %.1f", f, fref);
    printf("  four notes %.3f against one %.3f; seven on six voices; voices 1: the last note (%.1f Hz)\n", four, one, f);
#ifndef POLY_NO_GLIDE_TEST                  // (speech: its formants fool the lag; mallet: its ringing modes; the frame's glide is the same)
    // voices 1 with glide: a key played over a held one slides there (no new pluck) and the
    // key let go slides back to the one still held
    d.note_off(m, 45), d.note_off(m, 57);
    run(d, m, 96000);
    d.set_param(m, 3, 100), d.set_param(m, 11, 40);   // decay long, glide 46 ms
    d.note_on(m, 45, 100);                  // (the voice may still be awake: it may slide there)
    run(d, m, 48000);
    const double f45 = pitch(4000, 20000);
    d.note_on(m, 57, 100);
    run(d, m, 4800), run(d, m, 4800);
    const double early = pitch(0, 4800);    // 0.1-0.2 s in: on the way (sooner, the slide fools the lag)
    run(d, m, 48000);
    const double late = pitch(4000, 20000);
    // 1.5 % under: on the way (no glide is there at once). terrain was 3.1 % under, 2.7 once
    // a held voice slept 65 dB down (2026-11-06): the slide is 46 ms, the window 0.1-0.2 s
    CHECK(early < late * 0.985 && fabs(late / f - 1) < 0.01, "glide: %.1f Hz at once, %.1f after 1.1 s, %.1f the note's", early, late, f);
    d.note_off(m, 57);
    run(d, m, 24000);
    const double back = pitch(4000, 20000);
    CHECK(fabs(back / f45 - 1) < 0.01, "glide back: %.1f Hz, the held key's %.1f", back, f45);
    printf("  voices 1, glide: %.1f Hz at 0.1 s, %.1f after 1.1 s; let go, back to %.1f\n", early, late, back);
    // voices 4 with glide: a new note, on another voice (one asleep), slides from the last
    // note played too, not only on a voice that played it (as it did before 2026-11-06)
    d.note_off(m, 45);
    d.set_param(m, 9, 4);
    run(d, m, 24000);
    d.set_param(m, 3, 50);                  // decay back: the last note dies away first
#ifdef POLY_RING_S
    d.set_param(m, 2, 25);                  // (a model that rings: damped, morph 25; at 0 a string's pitch is off)
#endif
    d.note_on(m, 45, 100), run(d, m, 24000), d.note_off(m, 45);
    for (int k = 0; k < 3; k++) run(d, m, 48000);
    d.note_on(m, 57, 100);
    run(d, m, 4800), run(d, m, 4800);
    const double early4 = pitch(0, 4800);
    run(d, m, 24000);
    const double late4 = pitch(4000, 9600);  // 0.3-0.4 s in: there (a damped string is short)
    CHECK(early4 < late4 * 0.985 &&      /* (as above: pluck 2.7 % under once the old voice slept) */ fabs(late4 / f - 1) < 0.01, "voices 4, glide: %.1f Hz at once, %.1f at 0.3 s", early4, late4);
    printf("  voices 4, glide: %.1f Hz at 0.1 s, %.1f at 0.3 s\n", early4, late4);
#endif
#ifndef POLY_NO_SUSTAIN_TEST                // (speech: its word ends by itself, held or not)
    if (d.npages == 4) {                    // a gated model: attack and sustain (2026-11-08)
        d.set_param(m, 9, 4), d.set_param(m, 3, 50), d.set_param(m, 11, 0), d.set_param(m, 2, mac.params[3].def);
        for (int k = 0; k < 3; k++) run(d, m, 96000);   // the notes before die away
        CHECK(!strcmp(d.params[12].name, "attack") && !strcmp(d.params[13].name, "sustain"), "params 12, 13: %s %s",
              d.params[12].name, d.params[13].name);
        d.set_param(m, 12, 1000), d.set_param(m, 13, 50);
        d.note_on(m, 57, 100);
        run(d, m, 96000);
        for (unsigned i = 0; i < 96000; i++)
            CHECK(isfinite(l[i]) && fabsf(l[i]) <= 1.0f, "attack: sample %u: %f", i, l[i]);
        const float a0 = rms(0, 2400), a1 = rms(45600, 48000), held = rms(93600, 96000);
        CHECK(a0 < a1 * 0.3f, "attack 1 s: %.4f at 0-50 ms, %.4f at 1 s", a0, a1);
        CHECK(held > a1 * 0.15f, "sustain 50: %.4f at 2 s held, %.4f at 1 s", held, a1);
        d.note_off(m, 57);
        run(d, m, 96000);
        const float gone = rms(96000 - 4800, 96000);
        CHECK(gone < 1e-4f, "sustain: still %.5f two seconds after the release", gone);
        printf("  attack 1 s, sustain 50: %.4f at 0-50 ms, %.4f at 1 s, %.4f held at 2 s; gone after the release\n",
               a0, a1, held);
        d.set_param(m, 12, 0), d.set_param(m, 13, 0);
    }
#endif
#ifdef POLY_BANK_TEST
    {   // speech: a voice ringing a word when bank moves went to plaits' scan mode and droned for
        // ever, past every release and mute (the user's unit, 2026-11-14). Chords with the knob
        // moved between them, all released: silence after.
        static const int ch[4][4] = { { 62, 65, 69, 72 }, { 60, 64, 67, 71 }, { 57, 60, 64, 67 }, { 65, 69, 72, 76 } };
        unsigned rng = 1;
        float bank = 50, worst = 0;
        for (int round = 0; round < 12; round++) {
            d.create(m, &host);
            d.set_param(m, 0, bank);
            for (int c = 0; c < 30; c++) {
                rng = rng * 1103515245u + 12345u;
                const int *k = ch[(rng >> 16) % 4];
                if ((rng >> 8) % 3 == 0) {  // the knob turned, in steps
                    const float to = 34.0f + (float)((rng >> 12) % 66);
                    for (int q = 1; q <= 8; q++)
                        d.set_param(m, 0, bank + (to - bank) * q / 8.0f), run(d, m, 480);
                    bank = to;
                }
                for (int i = 0; i < 4; i++)
                    d.note_on(m, k[i], 100);
                run(d, m, 4800 + (rng >> 4) % 48000);
                for (int i = 0; i < 4; i++)
                    d.note_off(m, k[i]);
                run(d, m, 480 + (rng >> 6) % 9600);
            }
            rng = rng * 1103515245u + 12345u;   // the last turn while the words still ring: no
            const float to = 34.0f + (float)((rng >> 12) % 66);   // chord after it to retrigger them
            for (int q = 1; q <= 8; q++)
                d.set_param(m, 0, bank + (to - bank) * q / 8.0f), run(d, m, 480);
            bank = to;
            run(d, m, 96000);
            const float left = rms(96000 - 9600, 96000);
            worst = left > worst ? left : worst;
            CHECK(left < 1e-5f, "bank moved while words rang: %.5f still sounding 2 s after the last release (round %d)",
                  left, round);
        }
        printf("  bank moved under ringing words, 12 x 30 chords, the last turn as they ring: silent after (%.2g)\n", worst);
    }
#endif
    free(m), free(mm);
    printf("PASS: poly %s: as macro's model %d, one note to four, voices sleep and steal\n", name, POLY_MODEL);
    return 0;
}
