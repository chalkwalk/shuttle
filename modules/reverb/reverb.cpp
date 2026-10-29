// reverb: a stereo plate-style reverb effect module (msdk/module.h): the Griesinger /
// Dattorro topology (four input diffusers, a loop of two allpass pairs and delays, slowly
// modulated), from Emilie Gillet's MIT code for a Eurorack resonator (mi/, see README.md).
//
// Ours around it (mi/ stays as upstream; tank.h is its reverb written out for this chip): the tail runs fully wet and the dry mix is made
// here, so the wet can be taken out for two things:
//   - shimmer: the tail, high-passed, an octave up (two crossfaded taps over an 85 ms
//     window), low-passed, fed back into the input. Each pass climbs an octave, darker each
//     time, so it rises into a halo rather than a whistle. 0: nothing spent, as before.
//   - freeze: nothing more goes in, the loop holds (no damping, feedback near 1) and the
//     shimmer stops, so what is played after sits dry over the held cloud.
// SPDX-License-Identifier: MIT
#include <new>
#include "module.h"
#include "tank.h"                          // rings' reverb, its reads first (tank.h)

namespace {

enum { P_MIX, P_TIME, P_DAMP, P_DIFFUSION, P_INPUT, P_SHIMMER, P_FREEZE, P_PREDELAY, NP };

#ifndef REVERB_SHIM_DEF                     // (a build to measure the shimmer by: tools/sweep.py)
#define REVERB_SHIM_DEF 0
#endif

const mod_param params[NP] = {
    { "mix",       "%", 0, 100, 30,  MOD_LIN },
    { "time",      "%", 0, 100, 25,  MOD_LIN },   // a small hall (2.5 s at 500 Hz, 1.8 at 4 kHz); 70 was 4 s with 16 bits, 6 s with floats
    { "damping",   "%", 0, 100, 50,  MOD_LIN },   // 50: the user, after the blind round (2026-11-25)
    { "diffusion", "%", 0, 100, 62,  MOD_LIN },
    { "drive",     "%", 0, 100, 40,  MOD_LIN },   // was "input": the gain into the tank, not a dry level (the user)
    { "shimmer",   "%", 0, 100, REVERB_SHIM_DEF, MOD_LIN },
    { "freeze",    "",  0, 1, 0,     MOD_INT, MOD_P_HOLD },
    { "predelay",  "ms", 0, 100, 25,  MOD_LIN },   // a gap before the reverb: the attack stays clear
};

const unsigned SH_LEN = 4096;               // the shifter's buffer: a power of two
const float SH_WIN = 4000.0f;               // its window, samples (83 ms): long, for pads
const unsigned PRE_LEN = 8192;              // the pre-delay's line: a power of two over 100 ms

struct State {
    float p[NP];
    tank::Tank reverb;
    float buffer[tank::SIZE];               // the delay lines (full floats: tank.h)
    float pre[PRE_LEN];                     // the pre-delay, of the tank's (mono) input
    unsigned pre_w, pre_n;                  // its write place; its length, samples
    float sh_buf[SH_LEN];                   // the shimmer's octave-up shifter
    unsigned sh_w;
    float sh_ph, sh_hp, sh_lp;              // the window's phase; the path's two filters
    float feed[MOD_BLOCK];                  // the last block's shifted tail, into this one's input
    float in_g, in_go, sh_g, sh_go;         // the input's and the shimmer's gains: now, wanted

    void apply()
    {
        bool fz = p[P_FREEZE] > 0.5f;
        reverb.set_amount(1.0f);            // all wet: the mix is ours
        reverb.set_time(fz ? 1.0f : 0.35f + 0.63f * p[P_TIME] / 100.0f);   // 0.35 ... 0.98 feedback
        reverb.set_lp(fz ? 1.0f : 0.8f - 0.65f * p[P_DAMP] / 100.0f);      // the loop's low-pass
        reverb.set_diffusion(0.4f + 0.35f * p[P_DIFFUSION] / 100.0f);
        reverb.set_input_gain(1.0f);        // ours, ramped: a freeze must not click
        in_go = fz ? 0.0f : 0.05f + 0.35f * p[P_INPUT] / 100.0f;
        sh_go = fz ? 0.0f : 0.9f * p[P_SHIMMER] / 100.0f;
        pre_n = static_cast<unsigned>(p[P_PREDELAY] * 48.0f);   // ms at 48 kHz
        if (pre_n > 4800)
            pre_n = 4800;
    }
};

// a soft limit on the shimmer's feed: x below 1, nothing past 1 (no divide on this chip)
inline float soft(float x)
{
    if (x >= 1.5f) return 1.0f;
    if (x <= -1.5f) return -1.0f;
    return x - 0.148148f * x * x * x;
}

int create(void *mem, const mod_host *host)
{
    State *s = static_cast<State *>(mem);
    (void)host;
    new (&s->reverb) tank::Tank();
    s->reverb.Init(s->buffer);
    for (int i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    s->apply();
    s->in_g = s->in_go, s->sh_g = s->sh_go;
    return 1;
}

void set_param(void *mem, unsigned i, float x)
{
    State *s = static_cast<State *>(mem);
    if (i < NP) {
        s->p[i] = x;
        s->apply();
    }
}

void process(void *mem, float *l, float *r, unsigned n)
{
    State *s = static_cast<State *>(mem);
    float dl[MOD_BLOCK], dr[MOD_BLOCK];
    float mix = s->p[P_MIX] / 100.0f;
    // the gains glide over a block (1.3 ms): a freeze or a knob is never a step
    float g0 = s->in_g, dg = (s->in_go - g0) / (float)n, h0 = s->sh_g, dh = (s->sh_go - h0) / (float)n;
    bool shim = h0 > 0.0f || s->sh_go > 0.0f;
    if (n > MOD_BLOCK)
        n = MOD_BLOCK;
    for (unsigned i = 0; i < n; i++) {      // the reverb's input: (left + right) * gain
        float g = g0 + dg * (float)(i + 1);
        dl[i] = l[i], dr[i] = r[i];
        l[i] = l[i] * g + (shim ? s->feed[i] : 0.0f), r[i] *= g;
    }
    s->in_g = s->in_go;
    {   // the pre-delay: the tank sums left and right, so one line of the sum does
        unsigned w = s->pre_w;
        const unsigned d = s->pre_n;
        for (unsigned i = 0; i < n; i++) {
            s->pre[w] = l[i] + r[i];
            l[i] = s->pre[(w - d) & (PRE_LEN - 1)], r[i] = 0.0f;
            w = (w + 1) & (PRE_LEN - 1);
        }
        s->pre_w = w;
    }
    s->reverb.Process(l, r, n);             // now the tail alone
    if (shim) {
        // high-pass (one pole, ~250 Hz) so the low end doesn't climb into mud; the shifter;
        // low-pass (one pole, ~4.5 kHz) so each octave up is darker than the last
        const float hp = 0.0322f, lp = 0.4447f;
        float ph = s->sh_ph;
        unsigned w = s->sh_w;
        for (unsigned i = 0; i < n; i++) {
            float x = 0.5f * (l[i] + r[i]), y = 0.0f;
            s->sh_hp += hp * (x - s->sh_hp);
            s->sh_buf[w] = x - s->sh_hp;
            // two taps half a window apart, each faded in and out by a triangle: their weights
            // sum to 1, and each is silent where its delay jumps back
            for (unsigned k = 0; k < 2; k++) {
                float q = ph + 0.5f * (float)k;
                q -= q >= 1.0f ? 1.0f : 0.0f;
                float d = 2.0f + q * SH_WIN, wt = 1.0f - fabsf(2.0f * q - 1.0f);
                float pos = (float)w - d + (float)SH_LEN;
                unsigned a = (unsigned)pos;
                float f = pos - (float)a;
                float s0 = s->sh_buf[a & (SH_LEN - 1)], s1 = s->sh_buf[(a + 1) & (SH_LEN - 1)];
                y += wt * (s0 + f * (s1 - s0));
            }
            // an octave up: the read point moves two samples a sample, the delay shrinks by one
            ph -= 1.0f / SH_WIN;
            ph += ph < 0.0f ? 1.0f : 0.0f;
            w = (w + 1) & (SH_LEN - 1);
            s->sh_lp += lp * (y - s->sh_lp);
            s->feed[i] = soft((h0 + dh * (float)(i + 1)) * s->sh_lp);
        }
        s->sh_ph = ph, s->sh_w = w;
        s->sh_g = s->sh_go;
        if (s->sh_g <= 0.0f)                // off: start clean when it comes back
            for (unsigned i = 0; i < MOD_BLOCK; i++)
                s->feed[i] = 0.0f;
    }
    for (unsigned i = 0; i < n; i++)
        l[i] = dl[i] + (l[i] - dl[i]) * mix, r[i] = dr[i] + (r[i] - dr[i]) * mix;
}

const char *label(unsigned i, float x)
{
    if (i == P_FREEZE)
        return x > 0.5f ? "frozen" : "live";
    return 0;
}

} // namespace

/* The panel's pages: mix last: on a send it is the return, held at 100 (the review, 2026-11-11: page 1 is the
 * stage knobs). Saved songs keep the params' order. */
static const uint8_t page_map[2 * 4] = {
    1, 2, 5, 0,   /* time, damping, shimmer, mix */
    3, 4, 6, 7,               /* diffusion, input, freeze, predelay */
};
static const char *const page_names[2] = { "play", "shape" };

extern "C" const mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_EFFECT, "reverb", "after Emilie Gillet", "MIT",
    sizeof(State), NP, params,
    create, set_param, 0, 0, 0, process, 0, 0,
    0, 0, 0, label, 0,
    "Stereo plate reverb: a dense, smooth, slowly moving tail; shimmer climbs in octaves, freeze holds it.",
    0, 0, 0,
    2, page_map, page_names,
};
