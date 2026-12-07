/* SPDX-License-Identifier: MIT */
/* Shuttle on the computer drawing its real screen (app/screen.h, the same code as the unit's)
 * in a few named states, each written as a PPM: screen v2's captures when the unit is away
 * (tools/lab_screen.py --host; docs/design/2026-12-02-screen-v2-plan.md).
 *
 *   screen_shots DISK.img SONG.CFG OUTDIR [MODULE...]
 *
 * DISK.img as tests/host/run.sh makes it; SONG.CFG a song with material (songs/demo). With
 * modules named: instead of the states, every page of each, on its stage, a note held
 * (MODULE-NN.ppm): the module pages' review (docs/design/2026-12-06-module-pages-design.md). */
#define main shuttle_main
#include "main.c"
#undef main
#undef snprintf
#include "hostrack.h"

#define B_KEEP      UI_BTN_KEEP
#define B_TRACKS    UI_BTN_TRACKS
#define B_REC       UI_BTN_REC
#define B_PLAY      UI_BTN_PLAY
#define WHITE(j)    (8 * ((j) % 5) + (j) / 5)       /* (as the panel's matrix numbers them) */

static const char *out;

static void write_shot(const char *name)
{
    char path[512];
    FILE *f;
    unsigned i;
    snprintf(path, sizeof path, "%s/%s.ppm", out, name);
    f = fopen(path, "wb");
    if (!f) {
        printf("screen_shots: can't write %s\n", path);
        exit(1);
    }
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (i = 0; i < W * H; i++) {
        uint16_t v = fb[i];
        unsigned b = v >> 11, g = v >> 5 & 63, r = v & 31;
        fputc(r * 255 / 31, f), fputc(g * 255 / 63, f), fputc(b * 255 / 31, f);
    }
    fclose(f);
    printf("shot %s | %s\n", name, status);
}

static void shot(const char *name)
{
    hr_run(700);                            /* every piece drawn, in its turn */
    write_shot(name);
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        puts("usage: screen_shots DISK.img SONG.CFG OUTDIR [MODULE...]");
        return 2;
    }
    out = argv[3];
    if (!hr_boot(argv[1]))
        return printf("screen_shots: no disk image %s\n", argv[1]), 1;
    hr_run(100);
    {                                       /* the song's text from the computer (as song_render) */
        static char text[CFG_MAX + 1];
        FILE *f = fopen(argv[2], "rb");
        size_t n;
        if (!f)
            return printf("screen_shots: %s: can't open\n", argv[2]), 1;
        n = fread(text, 1, CFG_MAX, f);
        fclose(f);
        text[n] = 0;
        cfg_from = text, cfg_from_n = (unsigned)n;
    }
    if (!cfg_load(0))
        return printf("screen_shots: %s not loaded (%s)\n", argv[2], status), 1;
    reload_all(), set_tempo(mix[X_TEMPO]), hr_run(50);
    if (argc > 4) {                         /* every page of the modules named */
        int a;
        for (a = 4; a < argc; a++) {
            static const unsigned kinds[3] = { MOD_ENGINE, MOD_MIDI, MOD_EFFECT };
            static const int ss_of[3] = { S_ENGINE, S_MIDI, S_FX1 };
            static const unsigned btn[3] = { BTN_FILTER, BTN_OSCILLATOR, BTN_EFFECTS };
            unsigned k, p, n;
            char name[64];
            for (k = 0; k < 3 && find_file(argv[a], kinds[k]) < 0; k++)
                ;
            if (k == 3) {
                printf("screen_shots: no %s\n", argv[a]);
                continue;
            }
            struct slot *sl = &slots[ss_of[k]];
            sl->file = find_file(argv[a], kinds[k]), sl->nvalues = 0, reload_all(), hr_run(50);
            if (!sl->mem && k == 1) {       /* a MIDI FX only: on MIDI FX */
                sl->file = -1, sl = &slots[S_MFX];
                sl->file = find_file(argv[a], kinds[k]), sl->nvalues = 0, reload_all(), hr_run(50);
                hr_press(BTN_ENVELOPE), hr_run(100);
            } else
                hr_press(btn[k]), hr_run(100);
            n = slot_pages(sl);
            for (p = 0; p < n; p++) {
                sl->param_page = p;
                hr_key_down(WHITE(7)), hr_run(150);
                snprintf(name, sizeof name, "%s-%02u", argv[a], p + 1);
                shot(name);
                hr_key_up(WHITE(7)), hr_run(30);
            }
        }
        return 0;
    }
    hr_press(B_PLAY), hr_run(3000);
    hr_press(B_REC), hr_run(300);           /* over its loop: a dub at once */
    tracks[1].live_mute = 1, mute_apply(1), hr_run(100);   /* T2 muted (set, not played: the
                                             * states are what is judged here, not the gestures) */
    hr_key_down(WHITE(7)), hr_run(200);    /* a key held while dubbing: lit */
    shot("playing-dub");
    hr_key_up(WHITE(7));
    ui.half = 1;
    shot("half");
    ui.half = 0;
    hr_press(B_REC), hr_run(2500);          /* the dub ends */
    hr_press(B_PLAY), hr_run(300);
    rec_replace = 1;                        /* (NO then REC on the panel) */
    shot("stopped-replace");
    rec_replace = 0;
    hr_down(B_TRACKS), hr_run(500);
    shot("tracks");
    hr_up(B_TRACKS), hr_run(200);
    key_group = 1u << focus_track | 1u << (focus_track + 2) % NTRACKS, hr_run(100);  /* a key group: */
    shot("group");                          /* the strip's frames (the owner, 2026-12-07) */
    hr_down(B_TRACKS), hr_run(500);
    shot("group-tracks");
    hr_up(B_TRACKS), hr_run(200);
    key_group = 0, hr_run(100);
    hr_press(B_KEEP), hr_run(50);
    shot("message");
    hr_press(BTN_ARPSEQ), hr_run(200);
    shot("mix");
    {                                       /* the modules' pictures (stage 5), T1 playing: a source
                                             * each on SOURCE, then polysaw's envelope on VOICE */
        static const char *const src[] = { "euclid", "lanes", "seq", "seq2" };
        struct slot *sm = &slots[S_MIDI], *se = &slots[S_ENGINE];
        unsigned i;
        if (!ui.running)
            hr_press(B_PLAY), hr_run(300);
        hr_press(BTN_OSCILLATOR), hr_run(100);
        for (i = 0; i < 4; i++) {
            sm->file = find_file(src[i], MOD_MIDI), sm->nvalues = 0, reload_all(), hr_run(50);
            if (!sm->mem) {
                printf("screen_shots: no %s\n", src[i]);
                continue;
            }
            sm->param_page = 0;
            if (i == 2) {                   /* seq: a phrase of a few steps, an accent, a tie */
                static const unsigned st[] = { 60 + 2048, 63 + 2048, 63 + 128, 67 + 2048 + 512, 65 + 2048, 65 + 128, 63 + 128,
                                               60 + 2048, 58 + 2048, 58 + 128, 60 + 2048 + 512, 60 + 128, 63 + 2048, 65 + 2048,
                                               65 + 128, 67 + 2048 };   /* (+128 a rest) */
                unsigned j;
                for (j = 0; j < 16; j++)
                    sm->value[SEQ_STEP + j] = (float)st[j], slot_set(S_MIDI, SEQ_STEP + j, sm->value[SEQ_STEP + j]);
            }
            if (i == 3)                     /* seq2: a key held, lit on its roll */
                hr_key_down(WHITE(9)), hr_run(150);
            shot(src[i]);
            if (i == 3)
                hr_key_up(WHITE(9)), hr_run(50);
        }
        if (find_file("polysaw", MOD_ENGINE) >= 0) {
            se->file = find_file("polysaw", MOD_ENGINE), se->nvalues = 0, reload_all(), hr_run(50);
            hr_press(BTN_FILTER), hr_run(100);
            se->param_page = 1;             /* its env page, a note held */
            hr_key_down(WHITE(7)), hr_run(150);
            shot("env");
            hr_key_up(WHITE(7));
        }
        {                                   /* a busy song: the load the unit would show (the host's
                                             * own is tiny), set before each drawing, no blocks run */
            unsigned k;
            se->param_page = 0, hr_key_down(WHITE(7)), hr_run(300);
            for (k = 0; k < 400; k++)
                busy_pct = 72, cpu_peak = 0, show();
            write_shot("busy");
            hr_key_up(WHITE(7));
        }
    }
    return 0;
}
