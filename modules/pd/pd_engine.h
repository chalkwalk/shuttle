// pd's model: macro's phase distortion engine (mi/plaits/dsp/engine2/phase_distortion_engine.cc
// with the variable shape oscillator it runs, Emilie Gillet, MIT), the same sums laid out for
// this chip. The oscillator's state is in locals through the loop (as members, each store to
// the output made the compiler load them all again), its triangle-only case (pd's waveshape
// is 0: the square's terms are zero) without the square's sums, the slopes' divisions once a
// block (interpolated across it, exact while pw stands), one test for a step where nothing
// wraps, and the steps in two passes: the phases, then four at a time the sine and the 2x
// decimation (README.md). SPDX-License-Identifier: MIT
#include "plaits/dsp/engine/engine.h"
#include "plaits/dsp/oscillator/sine_oscillator.h"
#include "plaits/resources.h"
#include "stmlib/dsp/polyblep.h"

#ifdef POLY_PROBE                           // the second pass's cycles, in the probe's label
#include "cc.h"
static uint32_t pd_probe_pass2;
#define POLY_PROBE_X pd_probe_pass2
#endif

namespace pd {

using namespace stmlib;

// The variable shape oscillator with waveshape 0 and output_phase: a triangle of width pw at
// slave_f, synced to the master phasor at master_f or not, as phase modulation of the phasor.
struct Osc {
    float master_phase, slave_phase, next_sample, previous_pw;
    bool high;
    float master_f, slave_f, pw, amount;    // the parameters' last values (the interpolators')

    void init()
    {
        master_phase = slave_phase = next_sample = 0;
        previous_pw = 0.5f, high = false;
        master_f = 0, slave_f = 0.01f, pw = 0.5f, amount = 0;   // as the original's Init
    }

    // plaits::Sine (InterpolateWrap on lut_sine) with one conversion to an integer where it
    // has two (each a chain of 12 cycles): the index's integer part masked to the table
    static inline float sine(float x)
    {
        const float t = x * float(plaits::kSineLUTSize);
        const int32_t i = int32_t(t);
        const float f = t - float(i);
        const float *p = plaits::lut_sine + (i & (int32_t(plaits::kSineLUTSize) - 1));
        return p[0] + (p[1] - p[0]) * f;
    }

    // a step's phase into the sine: the phasor, warped and with the triangle's modulation
    template <bool sync>
    static inline float phase(float m, float ts, float w, float am)
    {
        float ph = m;
        if (sync) {
            const float ww = 4.0f * (1.0f - m) * m, p2 = m * m;   // no step at the phasor's wrap
            ts *= ww * (2.0f - ww);
            ph += (p2 * p2 - m) * fabsf(w - 0.5f) * 2.0f;          // the phasor's asymmetry
        }
        return ph + am * ts + 0.25f;
    }

    // 2 * size phases into size outputs: out[i] = (Sine(p0 + 0.25) + Sine(p1 + 0.25)) / 2
    template <bool sync>
    void render(float m_f, float s_f, float new_pw, float new_amount, float *out, size_t size)
    {
        const size_t n2 = 2 * size;
        if (m_f >= 0.25f) m_f = 0.25f;
        if (s_f >= 0.25f) s_f = 0.25f;
        if (s_f >= 0.25f) new_pw = 0.5f;
        else CONSTRAIN(new_pw, s_f * 2.0f, 1.0f - 2.0f * s_f);
        const float step = 1.0f / float(n2);
        const float dm = (m_f - master_f) * step, ds = (s_f - slave_f) * step;
        const float dp = (new_pw - pw) * step, da = (new_amount - amount) * step;
        // 1 / pw and 1 / (1 - pw) at both ends of the block, stepped between
        const float su0 = 1.0f / pw, su1 = 1.0f / new_pw, sd0 = 1.0f / (1.0f - pw), sd1 = 1.0f / (1.0f - new_pw);
        const float dsu = (su1 - su0) * step, dsd = (sd1 - sd0) * step;
        float mf = master_f, sf = slave_f, w_ = pw, am = amount, su = su0, sd = sd0;
        float mp = master_phase, sp = slave_phase, next = next_sample, ppw = previous_pw;
        bool hi = high;
        float mpb[2 * plaits::kMaxBlockSize], tsb[2 * plaits::kMaxBlockSize];
        // The steps in two passes: the phases (what carries from one step to the next, and
        // the rare wraps and edges), then four steps at a time the rest, a long chain of sums
        // that steps don't share (alone, one step waited ~80 cycles for it).
        for (size_t k = 0; k < n2; k++) {
            bool reset = false, transition_during_reset = false;
            float reset_time = 0, this_sample = next;
            next = 0;
            mf += dm, sf += ds, w_ += dp, am += da, su += dsu, sd += dsd;
            // Most steps neither wrap the phasor nor cross an edge of the triangle: one test
            // for that, and the original's tests (each a branch, 6 cycles) only when one does.
            if (mp + mf < 1.0f && sp + sf < (hi ? 1.0f : w_)) {
                mp += mf, sp += sf;
            } else {
                if (sync) {
                    mp += mf;
                    if (mp >= 1.0f) {
                        mp -= 1.0f;
                        reset_time = mp / mf;
                        float at_reset = sp + (1.0f - reset_time) * sf;
                        reset = true;
                        if (at_reset >= 1.0f)
                            at_reset -= 1.0f, transition_during_reset = true;
                        if (!hi && at_reset >= w_)
                            transition_during_reset = true;
                        const float value = at_reset < w_ ? at_reset * su : 1.0f - (at_reset - w_) * sd;
                        this_sample -= value * ThisBlepSample(reset_time);
                        next -= value * NextBlepSample(reset_time);
                    }
                } else {
                    mp += mf;
                    if (mp >= 1.0f)
                        mp -= 1.0f;
                }
                sp += sf;
                while (transition_during_reset || !reset) {
                    if (!hi) {
                        if (sp < w_)
                            break;
                        const float t = (sp - w_) / (ppw - w_ + sf);
                        const float tri = (su + sd) * sf;
                        this_sample -= tri * ThisIntegratedBlepSample(t);
                        next -= tri * NextIntegratedBlepSample(t);
                        hi = true;
                    }
                    if (hi) {
                        if (sp < 1.0f)
                            break;
                        sp -= 1.0f;
                        const float t = sp / sf;
                        const float tri = (su + sd) * sf;
                        this_sample += tri * ThisIntegratedBlepSample(t);
                        next += tri * NextIntegratedBlepSample(t);
                        hi = false;
                    }
                }
                if (sync && reset)
                    sp = reset_time * sf, hi = false;
            }
            next += sp < w_ ? sp * su : 1.0f - (sp - w_) * sd;
            ppw = w_;
            mpb[k] = mp, tsb[k] = this_sample;
        }
#ifdef POLY_PROBE
        const uint32_t t0 = TSCL;
#endif
        // the step's pw and amount, as the first pass had them: the block's start + (k + 1) steps
        const float pw0 = pw + dp, am0 = amount + da;
#define PD_PHASE(j) phase<sync>(mpb[k + j], tsb[k + j], pw0 + dp * float(k + j), am0 + da * float(k + j))
        size_t k = 0;
        for (; k + 4 <= n2; k += 4) {
            const float q0 = PD_PHASE(0), q1 = PD_PHASE(1), q2 = PD_PHASE(2), q3 = PD_PHASE(3);
            const float s0 = sine(q0), s1 = sine(q1), s2 = sine(q2), s3 = sine(q3);
            out[k >> 1] = 0.5f * (s0 + s1), out[(k >> 1) + 1] = 0.5f * (s2 + s3);
        }
        for (; k < n2; k += 2) {
            const float q0 = PD_PHASE(0), q1 = PD_PHASE(1);
            out[k >> 1] = 0.5f * (sine(q0) + sine(q1));
        }
#undef PD_PHASE
#ifdef POLY_PROBE
        pd_probe_pass2 += TSCL - t0;
#endif
        master_phase = mp, slave_phase = sp, next_sample = next, previous_pw = ppw, high = hi;
        master_f = m_f, slave_f = s_f, pw = new_pw, amount = new_amount;
    }
};

class Engine : public plaits::Engine {
 public:
    void Init(BufferAllocator *) { Reset(); }
    void Reset() { shaper_.init(), modulator_.init(); }
    void LoadUserData(const uint8_t *) { }
    void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *)
    {
        const float f0 = 0.5f * plaits::NoteToFrequency(p.note);
        float modulator_f = f0 * SemitonesToRatio(Interpolate(plaits::lut_fm_frequency_quantizer, p.harmonics, 128.0f));
        modulator_f = modulator_f < 0.25f ? modulator_f : 0.25f;
        const float pw = 0.5f + p.morph * 0.49f;
        const float amount = 8.0f * p.timbre * p.timbre * (1.0f - modulator_f * 3.8f);
        shaper_.render<true>(f0, modulator_f, pw, amount, out, size);
        if (!p.aux_unused)                  // the modulator free-running: aux only
            modulator_.render<false>(f0, modulator_f, pw, amount, aux, size);
    }
 private:
    Osc shaper_, modulator_;
};

}  // namespace pd
