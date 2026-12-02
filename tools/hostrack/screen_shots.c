/* SPDX-License-Identifier: MIT */
/* Shuttle on the computer drawing its real screen (app/screen.h, the same code as the unit's)
 * in a few named states, each written as a PPM: screen v2's captures when the unit is away
 * (tools/lab_screen.py --host; docs/design/2026-12-02-screen-v2-plan.md).
 *
 *   screen_shots DISK.img SONG.CFG OUTDIR
 *
 * DISK.img as tests/host/run.sh makes it; SONG.CFG a song with material (songs/demo). */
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

static void shot(const char *name)
{
    char path[512];
    FILE *f;
    unsigned i;
    hr_run(700);                            /* every piece drawn, in its turn */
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

int main(int argc, char **argv)
{
    if (argc != 4) {
        puts("usage: screen_shots DISK.img SONG.CFG OUTDIR");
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
    hr_press(B_KEEP), hr_run(50);
    shot("message");
    hr_press(BTN_ARPSEQ), hr_run(200);
    shot("mix");
    return 0;
}
