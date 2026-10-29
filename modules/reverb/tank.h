// The reverb's tank: rings::Reverb (mi/rings/dsp/fx/reverb.h, Emilie Gillet, MIT) written out
// by hand for this chip, its reads first (below), and since 2026-11-25 changed (the end of this note).
//
// Why: upstream reads and writes its one 16-bit buffer through FxEngine's Context, a read, a
// write, a read, ... and the compiler can't tell that the places differ, so each read waited for
// the write before it (2026-11-14: ~500 cycles a sample on the unit). They do differ: in a sample
// every read is of a line's tail or of a long line's middle, every write is of a line's head,
// and the lines are apart. So here all of a sample's reads come first, then its sums and writes.
//
// Not quite upstream since 2026-11-25 (it sounded metallic on a send), three things from
// Dattorro's paper that rings leaves out: each side's output is seven taps from both halves of
// the loop with mixed signs (rings took one point each; the echoes in the first 150 ms were
// sparse: their density 0.55 of noise's, now 0.81); the loop's allpasses diffuse less than the
// input's (his 0.7 and 0.5 for 0.625); and the input loses its fizz (a one-pole high cut). The
// tap places were searched on the host for the least comb ripple in the tail (work notes in
// JOURNAL.md). Modulating the loop's allpasses as Dattorro does was tried and left out: the
// linear interpolation in the loop took 20 % off the tail's brightness.
// SPDX-License-Identifier: MIT
#ifndef REVERB_TANK_H_
#define REVERB_TANK_H_

#include <stddef.h>
#include <stdint.h>
#include "stmlib/dsp/cosine_oscillator.h"

namespace tank {

const int32_t SIZE = 32768;                 // the buffer, a power of two (as upstream)

// The lines, in upstream's order and lengths; each starts one sample after the last ends.
enum { AP1, AP2, AP3, AP4, DAP1A, DAP1B, DEL1, DAP2A, DAP2B, DEL2, NLINES };
constexpr int32_t kLen[NLINES] = { 150, 214, 319, 527, 2182, 2690, 4501, 2525, 2197, 6312 };
constexpr int32_t base(int k) { return k == 0 ? 0 : base(k - 1) + kLen[k - 1] + 1; }
constexpr int32_t tail(int k) { return base(k) + kLen[k] - 1; }
static_assert(base(DEL2) + kLen[DEL2] + 1 <= SIZE, "the lines fit the buffer");

// Full floats since 2026-11-25 (upstream keeps 16-bit ones, for a small chip's memory): a quiet
// tail kept its last few bits as grit. 128 KB in place of 64, and no conversion each way.
inline float dec(float v) { return v; }
inline float comp(float x) { return x; }
// The loop's lines are held to +-1, as the 16-bit lines were: with shimmer and time at
// their most the loop's gain nears 1 and the tail would build without end. (Comparisons: fmaxf
// is a library call on this chip.)
inline float clip(float x) { return x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x; }

struct Tank {
    float *buf;
    int32_t wp;                             // the write place, counting down
    stmlib::CosineOscillator lfo[2];
    float amount, input_gain, reverb_time, diffusion, lp;
    float lp1, lp2;                         // the loop's two low-passes
    float bw;                               // the input's high cut

    void Init(float *b)
    {
        buf = b;
        for (int32_t i = 0; i < SIZE; i++)
            buf[i] = 0;
        wp = 0;
        lfo[0].Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>(0.5f / 48000.0f * 32.0f);
        lfo[1].Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>(0.3f / 48000.0f * 32.0f);
        lp = 0.7f, diffusion = 0.625f;
    }
    void set_amount(float x) { amount = x; }
    void set_input_gain(float x) { input_gain = x; }
    void set_time(float x) { reverb_time = x; }
    void set_diffusion(float x) { diffusion = x; }
    void set_lp(float x) { lp = x; }

    void Process(float *left, float *right, size_t size)
    {
        const float kap = diffusion, klp = lp, krt = reverb_time, amt = amount, gain = input_gain;
        const float kd1 = kap * (0.70f / 0.625f), kd2 = kap * (0.50f / 0.625f);   // the loop's
        const float kbw = 0.5f, kout = 0.97f;   // the input's high cut (about 5 kHz); the taps' gain (the old level on music)
        float l1 = lp1, l2 = lp2, bwz = bw;
        int32_t w = wp;
        float *const b = buf;
        while (size--) {
            if (--w < 0)
                w += SIZE;
            float v0, v1;                   // the LFOs move every 32 samples
            if ((w & 31) == 0)
                v0 = lfo[0].Next(), v1 = lfo[1].Next();
            else
                v0 = lfo[0].value(), v1 = lfo[1].value();
#define AT(o) b[(w + (o)) & (SIZE - 1)]
            // the reads
            const float r1 = dec(AT(tail(AP1))), r2 = dec(AT(tail(AP2)));
            const float r3 = dec(AT(tail(AP3))), r4 = dec(AT(tail(AP4)));
            const float r1a = dec(AT(tail(DAP1A))), r1b = dec(AT(tail(DAP1B)));
            const float r2a = dec(AT(tail(DAP2A))), r2b = dec(AT(tail(DAP2B)));
            const float o2 = 6261.0f + 50.0f * v1, o1 = 4460.0f + 40.0f * v0;
            const int32_t i2 = static_cast<int32_t>(o2), i1 = static_cast<int32_t>(o1);
            const float f2 = o2 - static_cast<float>(i2), f1 = o1 - static_cast<float>(i1);
            const float a2 = dec(AT(i2 + base(DEL2))), b2 = dec(AT(i2 + base(DEL2) + 1));
            const float a1 = dec(AT(i1 + base(DEL1))), b1 = dec(AT(i1 + base(DEL1) + 1));
            // the output taps: each side mostly from the other half of the loop
#define TAP(k, o) dec(AT(base(k) + (o)))
            const float outl = TAP(DEL2, 1034) + TAP(DEL2, 4583) - TAP(DAP2B, 266) + TAP(DAP2A, 1052)
                             - TAP(DEL1, 973) - TAP(DAP1B, 2037) - TAP(DAP1A, 1810);
            const float outr = TAP(DEL1, 4001) + TAP(DEL1, 2745) - TAP(DAP1B, 1260) + TAP(DAP1A, 434)
                             - TAP(DEL2, 4004) - TAP(DAP2B, 124) - TAP(DAP2A, 1715);
#undef TAP

            // the input through four allpasses
            float acc = 0.0f, wet;
            bwz += kbw * ((*left + *right) * gain - bwz);
            acc += bwz;
            acc += r1 * kap, AT(base(AP1)) = comp(acc), acc *= -kap, acc += r1;
            acc += r2 * kap, AT(base(AP2)) = comp(acc), acc *= -kap, acc += r2;
            acc += r3 * kap, AT(base(AP3)) = comp(acc), acc *= -kap, acc += r3;
            acc += r4 * kap, AT(base(AP4)) = comp(acc), acc *= -kap, acc += r4;
            const float apout = acc;

            // the loop's first half: del2's tail, low-passed, two allpasses, into del1
            acc = apout;
            acc += (a2 + (b2 - a2) * f2) * krt;
            l1 += klp * (acc - l1), acc = l1;
            acc += r1a * -kd1, AT(base(DAP1A)) = clip(acc), acc *= kd1, acc += r1a;
            acc += r1b * kd2, AT(base(DAP1B)) = clip(acc), acc *= -kd2, acc += r1b;
            AT(base(DEL1)) = clip(acc);
            wet = kout * outl;
            *left += (wet - *left) * amt;

            // the second half: del1's tail into del2
            acc = apout;
            acc += (a1 + (b1 - a1) * f1) * krt;
            l2 += klp * (acc - l2), acc = l2;
            acc += r2a * kd1, AT(base(DAP2A)) = clip(acc), acc *= -kd1, acc += r2a;
            acc += r2b * -kd2, AT(base(DAP2B)) = clip(acc), acc *= kd2, acc += r2b;
            AT(base(DEL2)) = clip(acc);
            wet = kout * outr;
            *right += (wet - *right) * amt;
#undef AT
            ++left, ++right;
        }
        wp = w, lp1 = l1, lp2 = l2, bw = bwz;
    }
};

}  // namespace tank

#endif  // REVERB_TANK_H_
