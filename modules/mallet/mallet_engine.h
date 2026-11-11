// mallet_engine.h: macro's modal resonator (Emilie Gillet's MIT plaits ModalEngine, ModalVoice
// and Resonator, mi/plaits/dsp/physical_modelling) with the same sums laid out for this chip.
// What differs from the original, and why:
//   - The strike's low-pass comes after the modes, not before: the strike is an impulse, its
//     low-pass and the 24 band-passes are linear and keep their settings while they ring, so
//     the order doesn't change the sum. Then the modes take an input on one frame of a strike
//     and run without one on all the rest (four multiplies a mode, against six with one), and
//     one low-pass a voice does what 24 frames of input did. Its settings are the strike's,
//     kept until the next, and moved with a bend as the modes are, so each mode keeps the
//     level the strike gave it (as plaits': nothing more goes into its low-pass).
//   - Each mode's band-pass is the same trapezoidal state-variable filter, in Simper's form
//     (v3 = x - s2, v1 = a1 s1 + a2 v3, v2 = s2 + a2 s1 + a3 v3, s1 = 2 v1 - s1, s2 = 2 v2 - s2;
//     algebraically stmlib's: h = a1, g h = a2, g g h = a3), expanded and turned into a basis
//     where the state's first number is the mode's output (coefficients(), batch()): from one
//     frame's state to the next a multiply and two adds (12 cycles; stmlib's form 36).
//   - The modes' coefficients (24 tangents and 48 divisions) are worked out again only when the
//     note, structure, brightness or damping change, not for every 24 frames.
//   - Modes the original clamps at 0.499 of the rate are left out. There they ring near
//     20.7 kHz (the fast tangent is far off at the clamp), with a Q in the millions at high
//     damping, all at the same frequency: nothing of them is heard (tests/host/mallet_test.cpp:
//     under -60 dB below 18 kHz), and on the highest notes they were most of the output.
//   - A batch of modes whose outputs have all died away under 1e-7 (-140 dB) sleeps until the
//     next strike: the high modes die first, so a ringing note soon costs only its low ones.
//   - The strike alone (aux) is worked out only when aux is used. The structure's smoothing
//     (plaits: from 0, over 50 ms) starts at the knob's value on each strike: in a poly engine a
//     voice's first note would otherwise sweep from a string to its knob's setting.
//   - Strike only in plaits' sense: its sustained excitation (dust, with no trigger patched) is
//     not reachable from poly.h, whose notes always trigger. Ours instead: a bow (msdk/bow.h, as
//     modal's), fed into every mode each frame while the note is held: it swells in over its
//     attack, sustains (breathing a little), and lets go over 60 ms, the body then ringing out;
//     the strike fades as bow grows. At bow 0 nothing of it runs (the same sums as before).
// SPDX-License-Identifier: MIT
#ifndef MALLET_ENGINE_H
#define MALLET_ENGINE_H

#include "plaits/dsp/engine/engine.h"
#include "plaits/resources.h"
#include "stmlib/dsp/cosine_oscillator.h"
#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/filter.h"
#include "stmlib/dsp/units.h"
#include "bow.h"

namespace mallet {

using namespace stmlib;

const int NM = 24;                          // plaits' kMaxNumModes
#ifndef MALLET_BATCH
#define MALLET_BATCH 6
#endif
const int B = MALLET_BATCH;                 // modes side by side in one loop (6: GCC's best, 5.7 cycles a mode)
const float CLAMP = 0.499f;
#ifndef MALLET_UNROLL
#define MALLET_UNROLL 2                     // frames a pass of the loop (one branch's delay slots for two)
#endif
#define MALLET_STR(x) #x
#define MALLET_UNROLL_PRAGMA(n) _Pragma(MALLET_STR(GCC unroll n))
#ifndef MALLET_BOW_GAIN
#define MALLET_BOW_GAIN 0.02f               // (set by ear and by tests/host/mallet_test's level check)
#endif
#ifndef MALLET_BOW_Q
#define MALLET_BOW_Q 0.6f                   // of the Q's root the bow is lowered by (see Render)
#endif
#ifndef MALLET_SLEEP
#define MALLET_SLEEP 1e-7f                  // a batch of modes whose outputs are all under this: asleep
#endif

// plaits' NthHarmonicCompensation
inline float harmonic_compensation(int n, float stiffness)
{
    float stretch = 1.0f;
    for (int i = 0; i < n - 1; ++i) {
        stretch += stiffness;
        stiffness *= stiffness < 0.0f ? 0.93f : 0.98f;
    }
    return 1.0f / stretch;
}

// stmlib's ResonatorSvf<1> low-pass at q 1.5 (plaits' strike filter), as there: for aux
struct Strike {
    float s1, s2;
    void process(float cutoff, float *x, size_t n)
    {
        const float g = OnePole::tan<FREQUENCY_FAST>(cutoff), r = 1.0f / 1.5f;
        const float h = 1.0f / (1.0f + r * g + g * g), rg = r + g;
        float a = s1, b = s2;
        for (size_t i = 0; i < n; i++) {
            const float hp = (x[i] - rg * a - b) * h;
            const float bp = g * hp + a;
            a = g * hp + bp;
            const float lp = g * bp + b;
            b = g * bp + lp;
            x[i] = lp;
        }
        s1 = a, s2 = b;
    }
};

// The same low-pass after the modes, in the expanded form of batch(): each state a small step
// from itself, a multiply and two adds from one frame to the next (16 cycles with the input)
struct After {
    float p1, p2, q2, a2, a3, s1, s2;
    void set(float cutoff)
    {
        const float g = OnePole::tan<FREQUENCY_FAST>(cutoff), r = 1.0f / 1.5f;
        const float h = 1.0f / (1.0f + r * g + g * g);
        a2 = g * h, a3 = g * a2;
        p1 = -2.0f * (r * g + g * g) * h, p2 = -2.0f * a2, q2 = -2.0f * a3;
    }
    void process(const float *x, float *out, size_t n)
    {
        float a = s1, b = s2;
        for (size_t i = 0; i < n; i++) {
            const float u = b - x[i];
            out[i] = b + a2 * a - a3 * u;   // v2, the low-pass
            const float t1 = p1 * a + p2 * u, t2 = q2 * u - p2 * a;
            a += t1, b += t2;
        }
        s1 = a, s2 = b;
    }
};

class Engine : public plaits::Engine {
  public:
    bool keep_clamped = false;              // as plaits, the clamped modes in (tests/host/mallet_test.cpp)
    // the bow (poly.h POLY_X_SET): its share 0-1 (0 struck, 1 bowed alone) and attack in seconds
    // (at 0 the bow lets go at once, so a later turn up waits for the next strike)
    void set_bow(float amount, float attack_s)
    {
        bow_amt_ = amount, bow_attack_ = attack_s;
        if (!(amount > 0))
            bw_.held = 0, bw_.level = 0;
    }
    // the bow's randomness (each voice of a poly engine its own; no static: two tracks share the image)
    void set_bow_seed(uint32_t seed) { bow_seed_ = seed ? seed : 1; }
    void Init(BufferAllocator *) { Reset(); }
    void LoadUserData(const uint8_t *) {}
    void Reset()
    {
        CosineOscillator amps;
        amps.Init<COSINE_OSCILLATOR_APPROXIMATE>(0.015f);   // plaits' Resonator::Init(0.015f, 24)
        for (int i = 0; i < NM; i++)
            amp_[i] = amps.Next() * 0.25f, z1_[i] = z2_[i] = o1_[i] = o2_[i] = 0;
        strike_.s1 = strike_.s2 = 0;
        after_.set(0.1f), after_.s1 = after_.s2 = 0;
        struck_f0_ = after_f0_ = 0.01f, struck_cutoff_ = 0.1f;
        harmonics_lp_ = 0;
        bow_amt_ = 0, bow_attack_ = 0.8f;
        bw_ = bow();
        bow_seed_ = 0x9E3779B9u;            // (each voice its own: set_bow_seed, from poly.h's init hook)
        key_[0] = -1;                       // no coefficients yet
        nb_ = 0;
        for (int b = 0; b < NM / B; b++)
            asleep_[b] = true;
    }

    // Two copies: struck, the sums as before the bow with nothing of it in the loop (the unit
    // measured +7 % when one copy tested for it); bowed, out of line.
    void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *)
    {
        if (bow_amt_ > 0)
            render_bowed(p, out, aux, size);
        else
            render<false>(p, out, aux, size);
    }

  private:
    __attribute__((noinline)) void render_bowed(const plaits::EngineParameters &p, float *out, float *aux, size_t size)
    {
        render<true>(p, out, aux, size);
    }

    template <bool BOWED>
    inline __attribute__((always_inline)) void render(const plaits::EngineParameters &p, float *out, float *aux, size_t size)
    {
        float temp[plaits::kMaxBlockSize];
#ifdef MALLET_EMPTY                         // (measuring: the frame alone)
        for (size_t i = 0; i < size; i++) out[i] = aux[i] = 0;
        out[0] = (p.trigger & plaits::TRIGGER_RISING_EDGE) ? 0.5f : 1e-3f;
        return;
#endif
        const bool trigger = (p.trigger & plaits::TRIGGER_RISING_EDGE) != 0;
        if (trigger)
            harmonics_lp_ = p.harmonics;    // (see the top)
        else
            ONE_POLE(harmonics_lp_, p.harmonics, 0.01f);

        // ModalVoice::Render, strike only
        const float accent = p.accent, f0 = plaits::NoteToFrequency(p.note);
        float brightness = p.timbre, damping = p.morph;
        brightness += 0.25f * accent * (1.0f - brightness);
        damping += 0.25f * accent * (1.0f - damping);
        float cutoff = 2.0f * f0 * SemitonesToRatio((brightness * (2.0f - brightness) - 0.5f) * 60.0f);
        cutoff = cutoff < 0.499f ? cutoff : 0.499f;
        float impulse = 0;
        if (BOWED && trigger)               // bowed while held: in over its attack
            bow_start(&bw_, bow_attack_, 48000.0f, bow_seed_);
        if (BOWED && !(p.trigger & plaits::TRIGGER_HIGH))
            bow_stop(&bw_);
        if (trigger) {
            const float amplitude = (0.12f + 0.08f * accent) * (1.0f - damping * 0.5f);
            impulse = amplitude * SemitonesToRatio(cutoff * cutoff * 24.0f) / cutoff;
            if (BOWED)
                impulse *= 1.0f - bow_amt_; // the strike fades as the bow takes over
            after_.set(cutoff);
            after_f0_ = struck_f0_ = f0, struck_cutoff_ = cutoff;
        } else if (f0 != after_f0_) {       // a bend: every mode moves by the same ratio, so the
            after_f0_ = f0;                 // low-pass does too, and each keeps the strike's level
            const float c = struck_cutoff_ * f0 / struck_f0_;
            after_.set(c < 0.499f ? c : 0.499f);
        }
        for (size_t i = 0; i < size; i++)
            aux[i] = 0;
        if (!p.aux_unused) {                // the strike alone, as plaits' aux
            for (size_t i = 0; i < size; i++)
                temp[i] = 0;
            temp[0] = impulse;
            strike_.process(cutoff, temp, size);
            for (size_t i = 0; i < size; i++)
                aux[i] = temp[i];
        }
        for (size_t i = 0; i < size; i++)
            temp[i] = 0;
        float *in = 0, bowed[BOWED ? plaits::kMaxBlockSize : 1];
        if (BOWED && bow_on(&bw_)) { // the bow's frames, the strike's in the first
            for (size_t i = 0; i < size; i++)
                bowed[i] = 0;
            // (a long ring gathers a steady bow as its Q's root, a strike far less: held level
            // kept near a strike's from short rings to long, tests/host/mallet_test C)
            const float ring = SemitonesToRatio(-(damping - 0.4f) * 79.7f * MALLET_BOW_Q);
            bow_run(&bw_, bowed, size, BOW_GAIN * ring * bow_amt_ * impulse_level(accent, damping, cutoff), 48000.0f);
            bowed[0] += impulse;
            in = bowed;
        }
        if (BOWED && in)
            resonate_bowed(f0, harmonics_lp_, brightness, damping, in, temp, size);
        else
            resonate(f0, harmonics_lp_, brightness, damping, trigger, impulse, temp, size);
#ifdef MALLET_NO_AFTER
        for (size_t i = 0; i < size; i++) out[i] = temp[i];
#else
        after_.process(temp, out, size);
#endif
    }

    // the bow at full share: this much of a strike's impulse a frame, at the note's settings
    // (so it sits at a strike's loudness whatever the brightness and damping; tests/host/mallet_test)
    static constexpr float BOW_GAIN = MALLET_BOW_GAIN;
    static float impulse_level(float accent, float damping, float cutoff)
    {
        const float amplitude = (0.12f + 0.08f * accent) * (1.0f - damping * 0.5f);
        return amplitude * SemitonesToRatio(cutoff * cutoff * 24.0f) / cutoff;
    }
    float bow_amt_, bow_attack_;
    struct bow bw_;
    uint32_t bow_seed_;
    float amp_[NM];
    float o1_[NM], o2_[NM];                 // each mode's output from its SVF's states (the basis)
    float r11_[NM], r12_[NM], r21_[NM], r22_[NM], w1_[NM], w2_[NM], f_[NM];   // its filter (batch)
    float z1_[NM], z2_[NM];                 // its state, in the basis
    Strike strike_;
    After after_;
    float struck_f0_, struck_cutoff_, after_f0_;   // the low-pass's settings: the strike's, and a bend since
    float harmonics_lp_;
    float key_[4];                          // what the coefficients were worked out for
    int nb_;                                // batches with a mode left in them
    bool asleep_[NM / B];                   // a batch whose modes have died away

    // Resonator::Process's coefficients, as there; then each mode's in the basis z = T s,
    // T = [o1 o2; -o2 o1] (a rotation, scaled), where z1 is the mode's output
    void coefficients(float f0, float structure, float brightness, float damping)
    {
        float stiffness = Interpolate(plaits::lut_stiffness, structure, 64.0f);
        f0 *= harmonic_compensation(3, stiffness);
        float harmonic = f0, stretch = 1.0f;
        const float q_sqrt = SemitonesToRatio(damping * 79.7f);
        float q = 500.0f * q_sqrt * q_sqrt;
        brightness *= 1.0f - structure * 0.3f;
        brightness *= 1.0f - damping * 0.3f;
        const float q_loss = brightness * (2.0f - brightness) * 0.85f + 0.15f;
        int last = -1;
        for (int i = 0; i < NM; i++) {
            // the state back from the old basis to the SVF's (s = T^-1 z): plaits keeps it as it is
            const float n0 = o1_[i] * o1_[i] + o2_[i] * o2_[i];
            float s1 = 0, s2 = 0;
            if (n0 > 0)
                s1 = (o1_[i] * z1_[i] - o2_[i] * z2_[i]) / n0, s2 = (o2_[i] * z1_[i] + o1_[i] * z2_[i]) / n0;
            const float f = harmonic * stretch < CLAMP || !keep_clamped ? harmonic * stretch : CLAMP;
            const float gain = amp_[i] * (1.0f - f * 2.0f);
            if ((f < CLAMP || keep_clamped) && gain != 0.0f) {
                const float g = OnePole::tan<FREQUENCY_FAST>(f);
                const float r = 1.0f / (1.0f + f * q);
                const float h = 1.0f / (1.0f + r * g + g * g), a2 = g * h, a3 = g * a2;
                const float delta = (r * g + g * g) * h;          // 1 - a1, without the rounding of 1 - h
                // Simper's sums (a1 = h, a2 = g h, a3 = g g h, u = s2 - x), each state a small step:
                //   s += P s + Q x, P = [p1 p2; -p2 q2], Q = (-p2, -q2); y = o1 s1 + o2 s2 - o2 x
                const float p1 = -2.0f * delta, p2 = -2.0f * a2, q2 = -2.0f * a3;
                const float o1 = gain * h, o2 = -gain * a2, nn = o1 * o1 + o2 * o2;
                const float m11 = (p1 * o1 + p2 * o2) / nn, m12 = (p2 * o1 - p1 * o2) / nn;   // P T^-1
                const float m21 = (q2 * o2 - p2 * o1) / nn, m22 = (q2 * o1 + p2 * o2) / nn;
                r11_[i] = o1 * m11 + o2 * m21, r12_[i] = o1 * m12 + o2 * m22;                 // R = T P T^-1
                r21_[i] = o1 * m21 - o2 * m11, r22_[i] = o1 * m22 - o2 * m12;
                w1_[i] = -o1 * p2 - o2 * q2, w2_[i] = o2 * p2 - o1 * q2;                     // W = T Q
                f_[i] = -o2;
                o1_[i] = o1, o2_[i] = o2;
                z1_[i] = o1 * s1 + o2 * s2, z2_[i] = o1 * s2 - o2 * s1;                         // z = T s
                last = i;
            } else {                        // at the clamp (see the top), or silent: left out
                r11_[i] = r12_[i] = r21_[i] = r22_[i] = w1_[i] = w2_[i] = f_[i] = o1_[i] = o2_[i] = 0;
                z1_[i] = z2_[i] = 0;
            }
            stretch += stiffness;
            stiffness *= stiffness < 0.0f ? 0.93f : 0.98f;
            harmonic += f0;
            q *= q_loss;
        }
        nb_ = (last + B) / B;
    }

    void resonate(float f0, float structure, float brightness, float damping, bool trigger, float impulse,
                  float *out, size_t n)
    {
#ifdef MALLET_COEF_ONCE                     // (measuring: the coefficients at a strike only)
        if (trigger) {
#else
        if (f0 != key_[0] || structure != key_[1] || brightness != key_[2] || damping != key_[3]) {
#endif
            key_[0] = f0, key_[1] = structure, key_[2] = brightness, key_[3] = damping;
            coefficients(f0, structure, brightness, damping);
        }
        for (int b = 0; b < nb_; b++) {
            if (trigger) {                  // the impulse on the first frame, then none
                asleep_[b] = false;         // (a strike wakes them all)
                strike(b * B, impulse, out);
                batch(b * B, out + 1, n - 1);
                continue;
            }
            if (asleep_[b])
                continue;
#ifndef MALLET_NO_BATCH
            batch(b * B, out, n);
#endif
            float most = 0;                 // died away (the high modes first): asleep till the next strike
            for (int k = b * B; k < b * B + B; k++)
                most = fmaxf(most, fmaxf(fabsf(z1_[k]), fabsf(z2_[k])));
            if (most < MALLET_SLEEP) {
                asleep_[b] = true;
                for (int k = b * B; k < b * B + B; k++)
                    z1_[k] = z2_[k] = 0;
            }
        }
    }

    // A batch's frame with the impulse x in: z += R z + W x, out += z1 + f x
    void strike(int m, float x, float *out)
    {
        float y = 0;
        for (int k = m; k < m + B; k++) {
            y += z1_[k] + f_[k] * x;
            const float t1 = r11_[k] * z1_[k] + r12_[k] * z2_[k], t2 = r21_[k] * z1_[k] + r22_[k] * z2_[k];
            z1_[k] += t1 + w1_[k] * x, z2_[k] += t2 + w2_[k] * x;
        }
        out[0] += y;
    }

    // Bowed: every frame has an input (the strike's in the first), every batch awake. Out of
    // line, so the plain path's loop keeps its registers (inlined: +8 % with no bow, on the unit)
    __attribute__((noinline))
    void resonate_bowed(float f0, float structure, float brightness, float damping, const float *in, float *out, size_t n)
    {
        if (f0 != key_[0] || structure != key_[1] || brightness != key_[2] || damping != key_[3]) {
            key_[0] = f0, key_[1] = structure, key_[2] = brightness, key_[3] = damping;
            coefficients(f0, structure, brightness, damping);
        }
        for (int b = 0; b < nb_; b++)
            asleep_[b] = false, batch_in(b * B, in, out, n);
    }

    // B modes for n frames with x in each (bowed): z += R z + W x, out += z1 + f x
    void batch_in(int m, const float *x, float *out, size_t n)
    {
        float r11[B], r12[B], r21[B], r22[B], w1[B], w2[B], f[B], z1[B], z2[B];
        for (int k = 0; k < B; k++)
            r11[k] = r11_[m + k], r12[k] = r12_[m + k], r21[k] = r21_[m + k], r22[k] = r22_[m + k],
            w1[k] = w1_[m + k], w2[k] = w2_[m + k], f[k] = f_[m + k], z1[k] = z1_[m + k], z2[k] = z2_[m + k];
        for (size_t i = 0; i < n; i++) {
            float y = 0;
            for (int k = 0; k < B; k++) {
                y += z1[k] + f[k] * x[i];
                const float t1 = r11[k] * z1[k] + r12[k] * z2[k], t2 = r21[k] * z1[k] + r22[k] * z2[k];
                z1[k] += t1 + w1[k] * x[i], z2[k] += t2 + w2[k] * x[i];
            }
            out[i] += y;
        }
        for (int k = 0; k < B; k++)
            z1_[m + k] = z1[k], z2_[m + k] = z2[k];
    }

    // B modes for n frames with nothing in, each in its basis: z += R z, out += z1. Four
    // multiplies a mode and frame, and from one frame's state to the next a multiply and two
    // adds; still a small step from itself (the low notes keep their tuning, as an SVF's).
    void batch(int m, float *out, size_t n)
    {
        float r11[B], r12[B], r21[B], r22[B], z1[B], z2[B];
        for (int k = 0; k < B; k++)
            r11[k] = r11_[m + k], r12[k] = r12_[m + k], r21[k] = r21_[m + k], r22[k] = r22_[m + k],
            z1[k] = z1_[m + k], z2[k] = z2_[m + k];
        float last = 0;                     // a frame's sum goes out in the next one, off the chain
        MALLET_UNROLL_PRAGMA(MALLET_UNROLL)
        for (size_t i = 0; i < n; i++) {
            float y[B];
            for (int k = 0; k < B; k++) {
                y[k] = z1[k];
                const float t1 = r11[k] * z1[k] + r12[k] * z2[k], t2 = r21[k] * z1[k] + r22[k] * z2[k];
                z1[k] += t1, z2[k] += t2;
            }
            for (int w = B; w > 1; w = (w + 1) / 2) {   // a tree, not a chain of adds
                for (int k = 0; k < w / 2; k++)
                    y[k] = y[2 * k] + y[2 * k + 1];
                if (w & 1)
                    y[w / 2] = y[w - 1];
            }
            if (i)
                out[i - 1] += last;
            last = y[0];
        }
        if (n)
            out[n - 1] += last;
        for (int k = 0; k < B; k++)
            z1_[m + k] = z1[k], z2_[m + k] = z2[k];
    }
};

}  // namespace mallet

#endif
