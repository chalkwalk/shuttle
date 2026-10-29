// The modal bank: the same filters as rings::Resonator (mi/rings/dsp/resonator.cc, Emilie
// Gillet, MIT), with the same frequencies, Qs and strike amplitudes, laid out for this chip.
// Rewritten because each filter's feedback is about 28 cycles long, so a filter object run a
// sample at a time can't be pipelined; modes don't feed each other, so a loop across them
// can. So: the coefficients in a flat table, the sample loop outside, the amplitudes once a
// block (the original's per-sample oscillator gives the same numbers while position rests).
// SPDX-License-Identifier: MIT
#ifndef MODAL_BANK_H
#define MODAL_BANK_H
#include <stddef.h>
#include "stmlib/dsp/cosine_oscillator.h"
#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/filter.h"

namespace rings {
extern const float lut_stiffness[];
extern const float lut_4_decades[];
}

namespace modal {

const int kMaxModes = 64;

struct Mode {
    float g, rg, h, amp, s1, s2;            // g, r + g, h, its share of the output, the state
};

// One frame across the bank, four modes a pass: the widest the compiler schedules well on
// this chip (GCC, measured from its output: 19 cycles a mode two at a time, 15 at four, 21 at
// six). Odd modes to the left, even to the right. Not inlined: inside render() it runs out
// of registers and takes twice as long (26 cycles a mode on the unit).
#define MODAL_MODE(p, acc) do { \
        float s1 = (p)->s1, s2 = (p)->s2, g = (p)->g; \
        float hp = (in - (p)->rg * s1 - s2) * (p)->h, v = g * hp, bp = v + s1, w = g * bp; \
        (p)->s1 = v + bp, (p)->s2 = w + w + s2; \
        acc += (p)->amp * bp; \
    } while (0)

__attribute__((noinline)) static void bank_frame(Mode *__restrict m, int batches, float in, float *odd_, float *even_)
{
    float odd = 0, even = 0;
    for (int i = 0; i < batches; i++, m += 4) {
        MODAL_MODE(m + 0, odd);
        MODAL_MODE(m + 1, even);
        MODAL_MODE(m + 2, odd);
        MODAL_MODE(m + 3, even);
    }
    *odd_ = odd, *even_ = even;
}

class Bank {
 public:
    void Init()
    {
        for (int i = 0; i < kMaxModes; i++)
            m_[i].g = m_[i].rg = m_[i].amp = 0, m_[i].h = 1, m_[i].s1 = m_[i].s2 = 0;
        batches_ = 0;
        last_[0] = -1;
    }

    void Process(const float *in, float *out, float *aux, size_t size, float frequency, float structure,
                 float brightness, float damping, float position, int resolution)
    {
        resolution = (resolution + 3) & ~3;
        if (resolution > kMaxModes)
            resolution = kMaxModes;
        if (frequency != last_[0] || structure != last_[1] || brightness != last_[2] || damping != last_[3]
                || position != last_[4] || resolution != last_res_) {
            Compute(frequency, structure, brightness, damping, position, resolution);
            last_[0] = frequency, last_[1] = structure, last_[2] = brightness, last_[3] = damping;
            last_[4] = position, last_res_ = resolution;
        }
        for (size_t i = 0; i < size; i++)
            bank_frame(m_, batches_, in[i] * 0.125f, &out[i], &aux[i]);
    }

 private:
    void Compute(float frequency, float structure_, float brightness_, float damping_, float position, int resolution)
    {
        using stmlib::Interpolate;
        float stiffness = Interpolate(rings::lut_stiffness, structure_, 256.0f);
        float harmonic = frequency, stretch_factor = 1.0f;
        float q = 500.0f * Interpolate(rings::lut_4_decades, damping_, 256.0f);
        float brightness_attenuation = 1.0f - structure_;
        brightness_attenuation *= brightness_attenuation;
        brightness_attenuation *= brightness_attenuation;
        brightness_attenuation *= brightness_attenuation;
        float brightness = brightness_ * (1.0f - 0.2f * brightness_attenuation);
        float q_loss = brightness * (2.0f - brightness) * 0.85f + 0.15f;
        float q_loss_damping_rate = structure_ * (2.0f - structure_) * 0.1f;
        int num_modes = 0;
        stmlib::CosineOscillator amplitudes;
        amplitudes.Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>(position);
        amplitudes.Start();
        for (int i = 0; i < resolution; i++) {
            float f = harmonic * stretch_factor;
            if (f >= 0.49f)
                f = 0.49f;
            else
                num_modes = i + 1;
            stmlib::Svf t;
            t.set_f_q<stmlib::FREQUENCY_FAST>(f, 1.0f + f * q);
            m_[i].g = t.g(), m_[i].rg = t.r() + t.g(), m_[i].h = t.h();
            m_[i].amp = amplitudes.Next();
            stretch_factor += stiffness;
            stiffness *= stiffness < 0.0f ? 0.93f : 0.98f;
            q_loss += q_loss_damping_rate * (1.0f - q_loss);
            harmonic += frequency;
            q *= q_loss;
        }
        // A pass runs four modes, but only those below Nyquist may sound (rounded up to a
        // pair, as the original's loop does). Silence the others rather than run a shorter pass.
        for (int i = (num_modes + 1) & ~1; i < resolution; i++)
            m_[i].amp = 0;
        batches_ = (num_modes + 3) / 4;
    }

    Mode m_[kMaxModes];
    int batches_, last_res_;
    float last_[5];
};

}  // namespace modal
#endif
