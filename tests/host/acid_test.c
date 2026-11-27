/* Host test of modules/acid: A2 at 110 Hz; a slide (a second note before the first is
 * released) glides to the new pitch in about the slide time, without starting the filter
 * envelope again; releasing it goes back to the held note; an accented note is louder and
 * brighter than the same note unaccented; bounded at every cutoff and resonance; silent
 * after the release. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/acid/acid.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: acid: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N               MOD_RATE

static struct state s;
static float L[N], R[N];
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };

static void fresh(void)
{
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
}
static void set(unsigned i, float v) { module_desc.set_param(&s, i, v); }
static void run(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i += MOD_BLOCK)
        module_desc.render(&s, L + i, R + i, MOD_BLOCK);
    for (i = 0; i < n; i++)
        CHECK(isfinite(L[i]) && fabsf(L[i]) < 1.5f, "sample %u: %g", i, L[i]);
}
static float hz(void) { return s.inc * MOD_RATE; }
static float at(float f, unsigned a, unsigned n)    /* Goertzel, Hann window, dB */
{
    double w = 2 * cos(2 * M_PI * f / MOD_RATE), s0, s1 = 0, s2 = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        s0 = L[a + i] * (0.5 - 0.5 * cos(2 * M_PI * i / n)) + w * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 10 * log10f((float)(s1 * s1 + s2 * s2 - w * s1 * s2) + 1e-20f);
}
static float rms(unsigned a, unsigned n)
{
    double q = 0;
    unsigned i;
    for (i = a; i < a + n; i++)
        q += L[i] * L[i];
    return sqrtf(q / n);
}

/* brightness: the RMS of the slope against the RMS (higher with more high partials) */
static float brightness(unsigned a, unsigned n)
{
    double q = 0, d = 0;
    unsigned i;
    for (i = a + 1; i < a + n; i++)
        q += L[i] * L[i], d += (L[i] - L[i - 1]) * (L[i] - L[i - 1]);
    return sqrtf(d / q);
}

int main(void)
{
    float quiet, loud, dull, bright, f_slide;
    unsigned i, c, r, glide;

    fresh();
    module_desc.note_on(&s, 45, 80);
    run(N / 2);
    CHECK(fabsf(hz() - 110) < 0.01f && at(110, 8000, 8192) - at(130, 8000, 8192) > 20,
          "A2: %.2f Hz, 110 %.1f / 130 %.1f dB", hz(), at(110, 8000, 8192), at(130, 8000, 8192));

    /* slide: A2 held, A3 played: glides there in about 60 ms, the filter envelope goes on decaying */
    f_slide = s.fenv;
    module_desc.note_on(&s, 57, 80);
    CHECK(s.fenv == f_slide, "a slide started the envelope again");
    for (glide = 0; glide < 1000 && hz() < 218; glide++)
        run(MOD_BLOCK);
    glide = glide * MOD_BLOCK * 1000 / MOD_RATE;
    CHECK(glide >= 40 && glide <= 120, "slide to 220 Hz took %u ms (60 set)", glide);
    module_desc.note_off(&s, 57);           /* back down to the held A2 */
    run(N / 4);
    CHECK(fabsf(hz() - 110) < 0.5f && s.gate, "after the slide's release: %.1f Hz, gate %u", hz(), s.gate);
    module_desc.note_off(&s, 45);
    run(N / 4);
    CHECK(L[N / 4 - 1] == 0 || fabsf(L[N / 4 - 1]) < 1e-6f, "release: %g", L[N / 4 - 1]);

    /* accent: louder and brighter */
    fresh();
    module_desc.note_on(&s, 45, 80);
    run(N / 8);
    quiet = rms(0, N / 8), dull = brightness(0, 4800);
    module_desc.note_off(&s, 45);
    run(N);
    module_desc.note_on(&s, 45, 127);
    run(N / 8);
    loud = rms(0, N / 8), bright = brightness(0, 4800);
    CHECK(loud > 1.2f * quiet && bright > 1.3f * dull, "accent: rms %.3f vs %.3f, brightness %.3f vs %.3f",
          loud, quiet, bright, dull);

    /* bounded everywhere, self-oscillation included */
    for (c = 0; c < 5; c++)
        for (r = 0; r <= 100; r += 25) {
            fresh();
            set(P_CUTOFF, 30 * powf(8000 / 30.0f, c / 4.0f)), set(P_RES, r), set(P_DRIVE, 100), set(P_ENVMOD, 100);
            for (i = 0; i < 4; i++) {
                module_desc.note_on(&s, 30 + 12 * i, 127);
                run(N / 8);
                module_desc.note_off(&s, 30 + 12 * i);
            }
        }
    printf("PASS: acid: in tune, slide %u ms (60 set) with no retrigger, back to the held note, accent louder "
           "(x%.1f) and brighter (x%.1f in its first 0.1 s), bounded at every cutoff and resonance\n", glide, loud / quiet, bright / dull);
    return 0;
}
