// pluck's string (modules/pluck/pluck_engine.h): the staged loop (a sub-block's reads of the
// delay line first, then the filters sample by sample) must sound as the plain per-sample loop
// does, to the bit. run.sh builds this twice, once with -DPLUCK_NO_STAGE, and compares the
// two prints: a hash of every sample out (and aux) over notes from 8 Hz to 4 kHz, the three
// bridges, a glide across the stage's limit, sub-blocks of 24 and of odd sizes, two strings
// (a fifth apart, gliding apart), and how many sub-blocks took the staged loop (so a build that never takes
// it, or always does, tells itself apart).
// The strike's filter is left out once its state is under PLUCK_STRIKE_FLOOR (1e-14) and no
// noise comes in. `pluck_test write F` keeps every sample in F;
// `pluck_test against F` says how far this build's are from them: run.sh builds one with the
// floor 0 (plaits' filter always run) and holds the floor's difference 200 dB under the sound
// (1e-10 was 118 dB under: a string at ring 97 % keeps all it is given).
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <new>
#include "pluck_engine.h"

static char ram_a[8192], ram_b[8192];
static uint64_t h = 1469598103934665603ull;
static double energy, diff2;
static long frames;
static FILE *keep, *ref;

static void eat(const float *x, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        uint32_t u;
        __builtin_memcpy(&u, &x[i], 4);
        h = (h ^ u) * 1099511628211ull;
        energy += (double)x[i] * x[i];
        if (keep)
            fwrite(&x[i], 4, 1, keep);
        float r;
        if (ref && fread(&r, 4, 1, ref) == 1)
            diff2 += (double)(x[i] - r) * (x[i] - r);
    }
    frames += n;
}

int main(int argc, char **argv)
{
    if (argc == 3)
        (argv[1][0] == 'w' ? keep : ref) = fopen(argv[2], argv[1][0] == 'w' ? "wb" : "rb");
    const float notes[] = { 3, 24, 48, 60, 72, 84, 96, 108 };     // 8 Hz (plaits' slow path) .. 4.2 kHz
    const float bridges[] = { 0.1f, 0.25f, 0.5f, 0.9f };          // buzz, plain, stiff, stiffer
    const float knobs[] = { 0.3f, 0.97f };                        // pick, ring (0.97: past 0.95's sustain)
    const size_t sizes[] = { 24, 7, 24, 13, 24, 24, 1, 24 };
    for (float note : notes)
        for (float br : bridges)
            for (float kn : knobs)
                {
                    stmlib::BufferAllocator al(ram_a, sizeof ram_a), bl(ram_b, sizeof ram_b);
                    static pluck::Engine a, b;
                    new (&a) pluck::Engine(), new (&b) pluck::Engine();
                    a.Init(&al), a.Reset(), b.Init(&bl), b.Reset();
                    plaits::EngineParameters p, q;
                    p.note = note, p.harmonics = br, p.timbre = kn, p.morph = kn, p.accent = 0.8f, p.aux_unused = false;
                    q = p, q.note = note + 7, q.timbre = 1 - kn;
                    float oa[24], xa[24], ob[24], xb[24];
                    bool env;
                    for (int k = 0; k < 1200; k++) {
                        const size_t n = sizes[k % 8];
                        p.trigger = q.trigger = k % 400 == 0 ? plaits::TRIGGER_RISING_EDGE : plaits::TRIGGER_LOW;
                        // a glide up two octaves, held there (the settings kept), and back: the
                        // string's length crosses a sub-block's (25 samples at 1.9 kHz) from 84 up
                        float g = k < 300 ? k / 300.0f : k < 600 ? 1.0f : (1200 - k) / 600.0f;
                        p.note = note + 24 * g, q.note = note + 7 - 12 * g;
                        a.Render(p, oa, xa, n, &env), b.Render(q, ob, xb, n, &env);
                        eat(oa, n), eat(xa, n), eat(ob, n), eat(xb, n);
                    }
                }
    printf("pluck string: %ld frames, rms %.6f, hash %016llx\n", frames, sqrt(energy / frames), (unsigned long long)h);
    if (ref)
        printf("pluck against the reference: %.1f dB\n", 10 * log10(diff2 / energy + 1e-30));
    printf("pluck strikes left out: %ld\n", pluck::quiet_count);
    printf("pluck staged sub-blocks: %ld\n", pluck::staged_count);
    return energy > 0 ? 0 : 1;
}
