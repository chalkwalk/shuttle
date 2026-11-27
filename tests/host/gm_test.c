/* modules/gm: with no font it loads, is silent and says "no GM.FNT"; with one (argv[1], a GM.FNT
 * or an .sf2, as Shuttle unpacks it) every program sounds and stays finite, blocks start on 8 (on
 * the chip a misaligned double load gives NaNs), and all the notes of a chord are played. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define module_desc gm_desc
#include "../../modules/gm/gm.c"
#undef module_desc
#include "../../tools/hostfont.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: gm: " __VA_ARGS__); printf("\n"); exit(1); } } while (0)

static struct state s;
static const struct mod_host h = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };

int main(int argc, char **argv)
{
    float l[MOD_BLOCK], r[MOD_BLOCK];
    int p, i, k;
    CHECK(create(&s, &h), "no font: create refused (a song would lose its gm track)");
    CHECK(!s.f && !strcmp(label(P_PROGRAM, 0), "no GM.FNT"), "no font: label %s", label(P_PROGRAM, 0));
    note_on(&s, 60, 100);
    render(&s, l, r, MOD_BLOCK);
    for (i = 0; i < MOD_BLOCK; i++)
        CHECK(l[i] == 0 && r[i] == 0, "no font: not silent");
    note_off(&s, 60);
    CHECK(argc == 2 && host_gm_font(argv[1]), "usage: gm_test GM.FNT (make tinyfont)");
    memset(&s, 0, sizeof s);
    CHECK(create(&s, &h), "create with %s", argv[1]);
    CHECK(s.f, "%s: not parsed", argv[1]);
    printf("heap used %u of %u\n", (unsigned)(HEAP - heap_left), HEAP);
    CHECK(((uintptr_t)s.f & 7) == 0, "tsf not on 8");
    CHECK(((uintptr_t)gm_alloc(3) & 7) == 0, "a block not on 8");
    CHECK(((uintptr_t)gm_alloc(5) & 7) == 0, "a block not on 8");
    for (p = 0; p <= KIT; p++) {           /* 128: the kit, its kick */
        float peak = 0;
        int note = p == KIT ? 36 : 60;
        set_param(&s, P_PROGRAM, p);
        note_on(&s, note, 100);
        for (k = 0; k < 200; k++) {
            render(&s, l, r, MOD_BLOCK);
            for (i = 0; i < MOD_BLOCK; i++) {
                CHECK(isfinite(l[i]) && isfinite(r[i]) && fabsf(l[i]) < 4, "program %d: sample %g", p, l[i]);
                peak = fabsf(l[i]) > peak ? fabsf(l[i]) : peak;
            }
        }
        CHECK(peak > 0.001f, "program %d: silent", p);
        note_off(&s, note);
        for (k = 0; k < 400; k++)
            render(&s, l, r, MOD_BLOCK);
    }
    CHECK(!strcmp(label(P_PROGRAM, 0), "1 Grand Piano"), "label 0: %s", label(P_PROGRAM, 0));
    CHECK(!strcmp(label(P_PROGRAM, 38), "39 Synth Bass 1"), "label 38: %s", label(P_PROGRAM, 38));
    CHECK(!strcmp(label(P_PROGRAM, 127), "128 Gunshot"), "label 127: %s", label(P_PROGRAM, 127));
    CHECK(!strcmp(label(P_PROGRAM, KIT), "Drum Kit"), "label kit: %s", label(P_PROGRAM, KIT));
    for (p = 0; p < 128; p++)
        CHECK(strlen(label(P_PROGRAM, (float)p)) <= 16, "label %d too long for the header: %s", p, label(P_PROGRAM, (float)p));
    CHECK(!label(P_VOLUME, 50), "volume has a label");
    CHECK(gm_desc.status == 1 + P_PROGRAM, "status not the program");
    set_param(&s, P_PROGRAM, 0);
    for (i = 0; i < 8; i++)
        note_on(&s, 48 + 4 * i, 100);
    render(&s, l, r, MOD_BLOCK);
    printf("eight notes: %d voices\n", tsf_active_voice_count(s.f));
    CHECK(tsf_active_voice_count(s.f) >= 8, "eight notes: %d voices", tsf_active_voice_count(s.f));
    {   /* the host's voices hold what rings, releases too (2026-11-23: a piano's tails cost as held
         * notes): voices(2), four tsf voices a note, eight at most once a note has made room */
        int k;
        for (i = 0; i < 8; i++)
            note_off(&s, 48 + 4 * i);
        voices(&s, 2);
        for (i = 0; i < 6; i++) {
            note_on(&s, 50 + 3 * i, 100), note_off(&s, 50 + 3 * i);
            render(&s, l, r, MOD_BLOCK);
        }
        for (k = 0; k < 8; k++)             /* (the faded ones: 5 ms) */
            render(&s, l, r, MOD_BLOCK);
        printf("voices 2: %d voices ring\n", tsf_active_voice_count(s.f));
        CHECK(tsf_active_voice_count(s.f) <= 8, "voices 2: %d tsf voices ring", tsf_active_voice_count(s.f));
        voices(&s, 4);
    }
    printf("PASS: gm: silent and named so without a font; with ours every program and the kit sound, finite, named; blocks on 8; all notes of a chord; the host's voices hold the ringing ones\n");
    return 0;
}
