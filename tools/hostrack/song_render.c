/* SPDX-License-Identifier: MIT */
/* Shuttle on the computer playing a song file's scenes, for hearing a song as the unit mixes
 * it (the sends on T1's and T2's FX B, the states, the master) without the unit.
 *
 *   song_render DISK.img SONG.CFG OUT.wav SCENE:SECONDS [SCENE:SECONDS ...]
 *   song_render DISK.img SONG.CFG OUT.wav -a ARRANGEMENT.txt
 *
 * An arrangement is the song played through, a line a move (bars, scenes and tracks from 1;
 * a bar's moves happen on its first beat; '#' a comment):
 *     bar B scene S          scene S launched (on the grid, as the SET face does)
 *     bar B mute T           track T out, as a stage button's press (the scene's mutes come
 *     bar B unmute T         first, a scene's launch opens them)
 *     fade T B1 B2 L1 L2     track T's level from L1 at bar B1 to L2 at bar B2, straight
 *     end B SECONDS T...     the song ends at bar B: every track but the T listed is muted, and
 *                            those fade out over SECONDS; then 3 s of tails
 *
 * DISK.img as tests/host/run.sh makes shuttle.img (the modules in SHUTTLE/MODULES/). The song is read
 * from the computer's file, as shuttle_test hands Shuttle a song's text. The transport starts
 * with the first scene; each later one is launched as Shuttle does (on the grid), so the
 * scenes follow one another as a player's launches would. 24-bit stereo, 48 kHz. */
#define main shuttle_main
#include "main.c"
#undef main
#undef snprintf
#include "hostrack.h"

static FILE *wav;
static uint32_t frames;
static void put24(int32_t v)
{
    uint8_t b[3] = { (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    fwrite(b, 1, 3, wav);
}
static void header(void)
{
    uint32_t data = frames * 6, v;
    fseek(wav, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, wav), v = 36 + data, fwrite(&v, 4, 1, wav), fwrite("WAVEfmt ", 1, 8, wav);
    v = 16, fwrite(&v, 4, 1, wav);
    {
        uint16_t f[2] = { 1, 2 };
        uint32_t r[2] = { 48000, 48000 * 6 };
        uint16_t g[2] = { 6, 24 };
        fwrite(f, 2, 2, wav), fwrite(r, 4, 2, wav), fwrite(g, 2, 2, wav);
    }
    fwrite("data", 1, 4, wav), fwrite(&data, 4, 1, wav);
}
static void block(void)
{
    unsigned i;
    hr_block();
    for (i = 0; i < 2 * BLOCK_FRAMES; i++)
        put24(hr_out_block[i]);
    frames += BLOCK_FRAMES;
}

#define MAXMOVES        256
static struct move { unsigned bar, kind, a, done; } moves[MAXMOVES];     /* kind 0 scene, 1 mute, 2 unmute */
static unsigned nmoves;
static struct { unsigned t, b1, b2; float l1, l2; } fades[16];
static unsigned nfades, end_bar, end_keep;
static float end_sec;

static int arrangement(const char *path)
{
    char line[256], w[16];
    unsigned b, a, t, b1, b2;
    float l1, l2;
    FILE *f = fopen(path, "r");
    if (!f)
        return 0;
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#');
        int k = 0;
        if (h)
            *h = 0;
        if (sscanf(line, "bar %u %15s %u", &b, w, &a) == 3 && b && a && nmoves < MAXMOVES) {
            unsigned kind = !strcmp(w, "scene") ? 0 : !strcmp(w, "mute") ? 1 : !strcmp(w, "unmute") ? 2 : 9;
            if (kind == 9 || (kind && a > NTRACKS))
                return fprintf(stderr, "song_render: %s", line), 0;
            moves[nmoves].bar = b - 1, moves[nmoves].kind = kind, moves[nmoves++].a = a - 1;
        } else if (sscanf(line, "fade %u %u %u %f %f", &t, &b1, &b2, &l1, &l2) == 5 && t && t <= NTRACKS && b2 > b1
                   && nfades < 16) {
            fades[nfades].t = t - 1, fades[nfades].b1 = b1 - 1, fades[nfades].b2 = b2 - 1;
            fades[nfades].l1 = l1, fades[nfades++].l2 = l2;
        } else if (sscanf(line, "end %u %f%n", &end_bar, &end_sec, &k) == 2) {
            char *p = line + k, *q;
            for (end_bar--; (t = (unsigned)strtoul(p, &q, 10)), q != p; p = q)
                if (t && t <= NTRACKS)
                    end_keep |= 1u << (t - 1);
        } else if (strspn(line, " \t\r\n") != strlen(line))
            return fprintf(stderr, "song_render: %s", line), 0;
    }
    fclose(f);
    return end_bar > 0;
}

static void set_mute(unsigned t, unsigned on)
{
    tracks[t].live_mute = (uint8_t)on;
    if (!on)
        tracks[t].scene_mute = 0;
    mute_apply(t);
}

/* move m made due. A scene waits for the grid; a mute on its bar goes into the scene's own
 * mutes for this launch (the launch drops a press waiting for it, cost.h: the scene's mutes
 * win), so the track is out from the first beat. A mute on another bar is a stage press
 * waiting for the grid (mute_due), pressed only if the track would otherwise not be as asked. */
static uint8_t scene_mutes[NSETS][NTRACKS];  /* the song's own, kept */
static void due(unsigned m)
{
    unsigned k, t = moves[m].a;
    int sc = -1;
    for (k = 0; k < nmoves && sc < 0; k++)
        if (moves[k].kind == 0 && moves[k].bar == moves[m].bar)
            sc = (int)moves[k].a;
    if (sc >= 0) {                          /* the bar's scene and its mutes, all at once */
        memcpy(sets[sc].mute, scene_mutes[sc], sizeof sets[sc].mute);
        for (k = 0; k < nmoves; k++)
            if (moves[k].bar == moves[m].bar) {
                if (moves[k].kind)
                    sets[sc].mute[moves[k].a] = moves[k].kind == 1;
                moves[k].done = 1;
            }
        set_due = sc;
        return;
    }
    tracks[t].mute_due = (uint8_t)(tracks[t].muted != (moves[m].kind == 1));
    moves[m].done = 1;
}

/* the arrangement played: its moves at their bars, the fades each block, the end */
static int play_arrangement(void)
{
    const uint32_t bar = 4 * 24;            /* 4/4, the clock's 24 a beat */
    unsigned m, i, b, launched = 0, tail;
    int was_on = -1;
    float end_from[NTRACKS], end_left = 0;
    for (m = 0; m < NSETS; m++)
        memcpy(scene_mutes[m], sets[m].mute, sizeof scene_mutes[m]);
    for (m = 0; m < nmoves; m++)            /* the first bar's moves: with the transport's start */
        if (moves[m].bar == 0)
            launched |= moves[m].kind == 0, due(m);
    hr_press(UI_BTN_PLAY);
    if (!clk.running || !launched)
        return fprintf(stderr, "song_render: no scene at bar 1, or the transport didn't start (%s)\n", status), 0;
    for (;;) {
        uint32_t pos = clk.pos;
        float at = (float)pos / bar;        /* bars from the start, fractional */
        for (m = 0; m < nmoves; m++)        /* a beat ahead: they wait for the grid, as a press does */
            if (!moves[m].done && pos + 24 >= moves[m].bar * bar)
                due(m);
        for (i = 0; i < nfades; i++)
            if (at >= fades[i].b1 && at <= fades[i].b2 + 0.01f) {
                float x = (at - fades[i].b1) / (fades[i].b2 - fades[i].b1);
                tracks[fades[i].t].level = fades[i].l1 + (fades[i].l2 - fades[i].l1) * (x > 1 ? 1 : x);
            }
        if (pos >= end_bar * bar)
            break;
        block();
        {                                   /* who is out, when it changes */
            static unsigned was_out = ~0u;
            unsigned out = 0;
            for (i = 0; i < NTRACKS; i++)
                out |= (unsigned)tracks[i].muted << i;
            if (out != was_out) {
                printf("bar %.2f: out:", (float)clk.pos / bar + 1);
                for (i = 0; i < NTRACKS; i++)
                    if (out >> i & 1)
                        printf(" T%u", i + 1);
                printf("%s\n", out ? "" : " none");
                was_out = out;
            }
        }
        if (set_on != was_on) {
            printf("bar %.2f: scene %d, states", (float)clk.pos / bar + 1, set_on + 1);
            for (i = 0; i < NTRACKS; i++)
                printf(" T%u S%u", i + 1, tracks[i].scene_ + 1);
            printf("\n");
            was_on = set_on;
        }
    }
    printf("bar %u: the end; %s\n", end_bar + 1, status);
    for (i = 0; i < NTRACKS; i++) {
        end_from[i] = tracks[i].level;
        if (!(end_keep >> i & 1))
            set_mute(i, 1);
    }
    for (b = 0, end_left = end_sec * 48000; b * BLOCK_FRAMES < end_sec * 48000; b++) {
        for (i = 0; i < NTRACKS; i++)
            if (end_keep >> i & 1)
                tracks[i].level = end_from[i] * (1 - (float)b * BLOCK_FRAMES / end_left);
        block();
    }
    for (i = 0; i < NTRACKS; i++)
        if (end_keep >> i & 1)
            tracks[i].level = 0;
    for (tail = 0; tail < 3 * 48000 / BLOCK_FRAMES; tail++)
        block();
    return 1;
}

int main(int argc, char **argv)
{
    static char text[CFG_MAX + 1];
    FILE *f;
    size_t n;
    int a, i;
    if (argc < 5 || !hr_boot(argv[1])) {
        fprintf(stderr, "usage: song_render DISK.img SONG.CFG OUT.wav SCENE:SECONDS [SCENE:SECONDS ...]\n");
        return 2;
    }
    hr_run(100);
    if (!(f = fopen(argv[2], "rb")))
        return fprintf(stderr, "song_render: %s: can't open\n", argv[2]), 1;
    n = fread(text, 1, CFG_MAX, f);
    fclose(f);
    text[n] = 0;
    cfg_from = text, cfg_from_n = (unsigned)n;
    if (!cfg_load(0))
        return fprintf(stderr, "song_render: %s: not loaded (%s)\n", argv[2], status), 1;
    reload_all(), hr_run(300);
    for (i = 0; i < NTRACKS; i++) {
        unsigned s;
        track_use((unsigned)i);
        for (s = 0; s < NSLOTS; s++)
            if (slots[s].missing[0])
                fprintf(stderr, "song_render: T%d slot %u: %s missing\n", i + 1, s, slots[s].missing);
    }
    track_use(focus_track);
    if (!(wav = fopen(argv[3], "wb")))
        return 1;
    header();
    if (!strcmp(argv[4], "-a")) {
        if (argc != 6 || !arrangement(argv[5]))
            return fprintf(stderr, "song_render: %s: not an arrangement (no end?)\n", argc > 5 ? argv[5] : "?"), 1;
        if (!play_arrangement())
            return 1;
        argc = 4;                           /* (no scenes after it) */
    }
    for (a = 4; a < argc; a++) {
        unsigned sc, b, nb;
        float sec;
        if (sscanf(argv[a], "%u:%f", &sc, &sec) != 2 || sc >= NSETS || !sets[sc].used)
            return fprintf(stderr, "song_render: %s: SCENE:SECONDS, a scene the song has\n", argv[a]), 1;
        set_due = (int)sc;
        if (a == 4) {                       /* the first: launched at the transport's start */
            hr_press(UI_BTN_PLAY);
            if (!clk.running)
                return fprintf(stderr, "song_render: the transport didn't start (%s)\n", status), 1;
        }
        for (b = 0, nb = (unsigned)(sec * 48000 / BLOCK_FRAMES); b < nb; b++)
            block();
        printf("scene %u: set_on %d, states", sc + 1, set_on);
        for (i = 0; i < NTRACKS; i++)
            printf(" T%d S%u", i + 1, tracks[i].scene_ + 1);
        printf("\n");
    }
    header();
    fclose(wav);
    return 0;
}
