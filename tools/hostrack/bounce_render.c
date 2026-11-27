/* Shuttle on the computer playing a set, with a bounce or without, for hearing the cut-over
 * (docs/BOUNCE.md: "fed or averaged", settled by listening). Each run starts from boot, so
 * every variant of a set is the same performance until the swap.
 *
 *   bounce_render DISK.img SET VARIANT OUT.wav [ARM_SECONDS, 3: then 13 s more]
 *
 * SET 1: dry drums (euclid > drums, kick, snare and hat held), an evolving pad (organism, much reverb), rain outside
 *        the bounce also in the reverb: bounce T1+T2, bus A shared, their levels differ
 * SET 2: a melody (melody > pluck) into the delay and a little reverb, drums dry, surf
 *        outside also in the delay: bounce T1+T2, bus B shared, bus A baked
 * SET 3: set 1, everything bounced: every bus baked, one stem
 * SET 4: set 2 with a drone for the melody (steady: levels compare across the cut); 5: its
 *        reverb send off (the delay alone, fed)
 * SET 6: two drones, dry (drone, organism: tools/scenarios/bounce_unit.py's set)
 * VARIANT live (no bounce), auto, fed (mono), fed2 (stereo), avg (energy-weighted levels)
 *
 * 16 s from the transport's start, 24-bit stereo; prints the swap's frame in the file
 * ("swap N"), the same for every variant of a set. */
#define main shuttle_main
#include "main.c"
#undef main
#undef snprintf
#include "hostrack.h"

static void load(unsigned t, unsigned s, const char *name, unsigned kind)
{
    track_use(t);
    slots[s].file = find_file(name, kind);
    swap_slot(s);
    if (!slots[s].mem) {
        fprintf(stderr, "bounce_render: %s not loaded on T%u\n", name, t + 1);
        exit(1);
    }
}
static void mixer(unsigned t, float level, float a, float b)
{
    tracks[t].level = level, tracks[t].pan = 0, tracks[t].send = a, tracks[t].send2 = b;
}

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

int main(int argc, char **argv)
{
    unsigned set, t, n, src = 3;
    const char *var;
    int swap = -1;
    unsigned arm = argc > 5 ? (unsigned)atoi(argv[5]) : 3;
    if ((argc != 5 && argc != 6) || !hr_boot(argv[1])) {
        fprintf(stderr, "usage: bounce_render DISK.img SET VARIANT OUT.wav [ARM_SECONDS]\n");
        return 2;
    }
    set = (unsigned)atoi(argv[2]), var = argv[3];
    hr_run(100);
    if (!tracks[0].slots_[S_FX2].mem)
        load(0, S_FX2, "reverb", MOD_EFFECT);
    if (!tracks[1].slots_[S_FX2].mem)
        load(1, S_FX2, "delay", MOD_EFFECT);
    if (set == 6) {                         /* the unit's check (bounce_unit.py): two drones, dry */
        load(0, S_ENGINE, "drone", MOD_ENGINE), mixer(0, 100, 0, 0);
        load(1, S_ENGINE, "organism", MOD_ENGINE), mixer(1, 100, 0, 0);
    } else     if (set == 4 || set == 5) {             /* a steady source, for levels: set 2 with a drone for the melody */
        load(0, S_ENGINE, "drone", MOD_ENGINE), mixer(0, 70, set == 4 ? 20 : 0, 50);
        load(1, S_MIDI, "euclid", MOD_MIDI), load(1, S_ENGINE, "drums", MOD_ENGINE), mixer(1, 70, 0, 0);
        load(2, S_ENGINE, "surf", MOD_ENGINE), mixer(2, 50, 0, 20);
    } else if (set == 2) {
        load(0, S_MIDI, "melody", MOD_MIDI), load(0, S_ENGINE, "pluck", MOD_ENGINE), mixer(0, 70, 20, 50);
        load(1, S_MIDI, "euclid", MOD_MIDI), load(1, S_ENGINE, "drums", MOD_ENGINE), mixer(1, 70, 0, 0);
        load(2, S_ENGINE, "surf", MOD_ENGINE), mixer(2, 50, 0, 20);
    } else {
        load(0, S_MIDI, "euclid", MOD_MIDI), load(0, S_ENGINE, "drums", MOD_ENGINE), mixer(0, 70, 0, 0);
        load(1, S_ENGINE, "organism", MOD_ENGINE), mixer(1, 60, 60, 0);
        load(2, S_ENGINE, "rain", MOD_ENGINE), mixer(2, 50, 30, 0);
        if (set == 3)
            src = 7;
    }
    track_use(set == 2 || set >= 4 ? 1 : 0);            /* euclid arpeggiates what is held: kick, snare, hat */
    midi_input(0x90, 36, 110), midi_input(0x90, 38, 100), midi_input(0x90, 42, 90);
    track_use(focus_track = 0);
    bounce_force = !strcmp(var, "avg") ? BT_AVG : !strncmp(var, "fed", 3) ? BT_FED : -1;
    bounce_feed_ch = !strcmp(var, "fed2") ? 2 : 1;
    wav = fopen(argv[4], "wb");
    if (!wav)
        return 1;
    header();
    hr_down(BTN_TAP), hr_press(BTN_SAVE), hr_up(BTN_TAP);
    for (n = 0; n < (arm + 13) * 48000 / BLOCK_FRAMES; n++) {
        if (n == arm * 48000 / BLOCK_FRAMES && strcmp(var, "live") && !bounce_arm(src, 2, -1)) {
            fprintf(stderr, "bounce_render: %s\n", status);
            return 1;
        }
        block();
        if (bnc.swap_at >= 0)
            swap = (int)(frames - BLOCK_FRAMES) + bnc.swap_at;
    }
    if (strcmp(var, "live")) {
        printf("swap %d\n", swap);
        for (t = 0; t < 2; t++)
            printf("bus %c: %s\n", 'A' + t, bnc.treat[t] == BT_BAKED ? "baked" : bnc.treat[t] == BT_FED ? "fed" : "averaged");
        printf("T5 sends %.1f %.1f; %s\n", tracks[4].send, tracks[4].send2, status);
        printf("the sources' energy:");
        for (t = 0; t < NTRACKS; t++)
            if (src >> t & 1)
                printf(" T%u %.3g", t + 1, bnc.en[t]);
        printf("\n");
    }
    header();
    fclose(wav);
    return swap < 0 && strcmp(var, "live");
}
