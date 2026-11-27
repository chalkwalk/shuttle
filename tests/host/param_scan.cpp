// tests/host/param_scan.cpp: a tool, not a test (2026-11-06, the poly engines' names): build as
// g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti -Isdk -Imodules/macro/mi -Imodules/macro -Imodules/NAME -DTEST
//   -Dmodule_desc=NAME_desc -DUNDER=NAME_desc tests/host/param_scan.cpp modules/NAME/NAME.cpp work/tmp/hp/plaits_mi/*.o -lm
// What each parameter of a poly engine does: one note (C4, 0.6 s held, 1.4 s in all) and a
// chord, rendered with the parameter at each end; the log spectrogram's distance from the
// defaults' (dB, RMS over 24 bands x 28 frames, floor -70 dB) and the level change.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <complex>
#include "module.h"
extern "C" const mod_desc UNDER;
static uint32_t millis() { return 0; }
static void logline(const char *) {}
static const mod_host host = { MOD_ABI, 48000, millis, logline, 0, 0 };
static const unsigned N = 48000 * 7 / 5, F = 28, B = 24;
static float l[N], r[N];
static float spec[F][B];
alignas(16) static char mem[1 << 17];

static void render(const float *pv, const int *notes, int nn)
{
    const mod_desc &d = UNDER;
    d.create(mem, &host);
    for (unsigned i = 0; i < d.nparams; i++) d.set_param(mem, i, pv[i]);
    for (int k = 0; k < nn; k++) d.note_on(mem, notes[k], 100);
    for (unsigned i = 0; i < N; i += 64) {
        if (i == 48000 * 6 / 10) for (int k = 0; k < nn; k++) d.note_off(mem, notes[k]);
        d.render(mem, l + i, r + i, 64);
    }
}
static double level()
{
    double s = 0; for (unsigned i = 0; i < N; i++) s += l[i] * l[i];
    return 10 * log10(s / N + 1e-20);
}
static void spectro(float out[F][B])
{
    const unsigned W = 2048, hop = (N - W) / F;
    for (unsigned f = 0; f < F; f++) {
        static double re[2048], im[2048];
        for (unsigned i = 0; i < W; i++) { double w = 0.5 - 0.5 * cos(2 * M_PI * i / W); re[i] = l[f * hop + i] * w; im[i] = 0; }
        // naive band energies via a small DFT at log-spaced band centres (enough for a fingerprint)
        for (unsigned b = 0; b < B; b++) {
            double e = 0;
            double lo = 60 * pow(2.0, b * 8.3 / B), hi = 60 * pow(2.0, (b + 1) * 8.3 / B);
            for (int k = (int)(lo * W / 48000); k <= (int)(hi * W / 48000); k++) {
                double cr = 0, ci = 0, wk = 2 * M_PI * k / W;
                for (unsigned i = 0; i < W; i += 2) { cr += re[i] * cos(wk * i); ci -= re[i] * sin(wk * i); }
                e += cr * cr + ci * ci;
            }
            double db = 10 * log10(e + 1e-30);
            out[f][b] = db;
        }
    }
}
static double dist(float a[F][B], float b[F][B], double top)
{
    double s = 0;
    for (unsigned f = 0; f < F; f++) for (unsigned k = 0; k < B; k++) {
        double x = fmax(a[f][k], top - 70), y = fmax(b[f][k], top - 70);
        s += (x - y) * (x - y);
    }
    return sqrt(s / (F * B));
}
int main()
{
    const mod_desc &d = UNDER;
    float def[64], pv[64];
    for (unsigned i = 0; i < d.nparams; i++) def[i] = d.params[i].def;
    static const int one[1] = { 60 }, ch[4] = { 48, 55, 60, 64 };
    for (int c = 0; c < 2; c++) {
        const int *notes = c ? ch : one; int nn = c ? 4 : 1;
        static float ref[F][B], again[F][B], got[F][B];
        render(def, notes, nn); double L0 = level(); spectro(ref);
        double top = -1e9; for (unsigned f = 0; f < F; f++) for (unsigned k = 0; k < B; k++) top = fmax(top, ref[f][k]);
        render(def, notes, nn); spectro(again);
        printf("%s %s: level %.1f dB, again %.1f dB apart\n", d.name, c ? "chord" : "note", L0, dist(ref, again, top));
        for (unsigned i = 0; i < d.nparams; i++) {
            printf("  %-11s", d.params[i].name);
            for (int e = 0; e < 2; e++) {
                memcpy(pv, def, sizeof def);
                pv[i] = e ? d.params[i].max : d.params[i].min;
                render(pv, notes, nn); double Lx = level(); spectro(got);
                printf("  %4.0f: %5.1f dB (lvl %+5.1f)", pv[i], dist(ref, got, top), Lx - L0);
            }
            printf("\n");
        }
    }
}
