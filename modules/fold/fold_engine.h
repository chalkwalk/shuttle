// fold's model: macro's waveshaping engine (mi/plaits/dsp/engine/waveshaping_engine.cc with
// the band-limited slope oscillators it runs, Emilie Gillet, MIT), the same sums laid out for
// this chip. Its two oscillators (the slope and the triangle) run at the same frequency from
// the same start, so their phase is one: one phasor, two edges. The state is in locals
// through the loop, the slope's divisions once a block (interpolated across it, exact while
// pw stands), and the steps in two passes: the oscillators (what carries from one step to the
// next), then four at a time the shaper and the folder, which steps don't share (README.md).
// SPDX-License-Identifier: MIT
#include "plaits/dsp/engine/engine.h"
#include "plaits/dsp/oscillator/oscillator.h"      // kMinFrequency, kMaxFrequency
#include "plaits/dsp/oscillator/sine_oscillator.h" // kSineLUTSize
#include "plaits/resources.h"
#include "stmlib/dsp/polyblep.h"

#ifdef POLY_PROBE                           // the second pass's cycles, in the probe's label
#include "cc.h"
static uint32_t fold_probe_pass2;
#define POLY_PROBE_X fold_probe_pass2
#endif

namespace fold {

using namespace stmlib;

// Hermite on a table (stmlib's InterpolateHermite), the index already scaled
static inline float hermite(const float *table, float index)
{
    const int32_t i = int32_t(index);
    const float f = index - float(i);
    const float *p = table + i;
    const float xm1 = p[-1], x0 = p[0], x1 = p[1], x2 = p[2];
    const float c = (x1 - xm1) * 0.5f, v = x0 - x1, w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f, b_neg = w + a;
    return (((a * f) - b_neg) * f + c) * f + x0;
}

// plaits::Sine with one conversion to an integer, as pd's
static inline float sine(float x)
{
    const float t = x * float(plaits::kSineLUTSize);
    const int32_t i = int32_t(t);
    const float f = t - float(i);
    const float *p = plaits::lut_sine + (i & (int32_t(plaits::kSineLUTSize) - 1));
    return p[0] + (p[1] - p[0]) * f;
}

// the original's Tame: how far the shaping may go before the spectrum aliases
static inline float tame(float f0, float harmonics, float order)
{
    f0 *= harmonics;
    const float max_f = 0.5f / order;
    float max_amount = 1.0f - (f0 - max_f) / (0.5f - max_f);
    CONSTRAIN(max_amount, 0.0f, 1.0f);
    return max_amount * max_amount * max_amount;
}

class Engine : public plaits::Engine {
 public:
    void Init(BufferAllocator *) { Reset(); }
    void Reset()
    {
        phase_ = 0.5f, f_ = 0.001f, pw_ = 0.5f;        // as plaits::Oscillator's Init
        next_s_ = next_t_ = 0, high_s_ = high_t_ = true;
        shape_ = wf_gain_ = overtone_ = 0;
    }
    void LoadUserData(const uint8_t *) { }

    void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *)
    {
        const float f0 = plaits::NoteToFrequency(p.note);
        oscillators(f0, p.morph * 0.45f + 0.5f, out, aux, size, !p.aux_unused);

        const float slope = 3.0f + fabsf(p.morph - 0.5f) * 5.0f;
        const float shape_amount = fabsf(p.harmonics - 0.5f) * 2.0f;
        const float shape_att = tame(f0, slope, 16.0f);
        const float wf_att = tame(f0, slope * (3.0f + shape_amount * shape_att * 5.0f), 12.0f);
        const float new_shape = 0.5f + (p.harmonics - 0.5f) * shape_att;
        const float new_gain = 0.03f + 0.46f * p.timbre * wf_att;
        float og = p.timbre * (2.0f - p.timbre);
        og *= 2.0f - og;
#ifdef POLY_PROBE
        const uint32_t t0 = TSCL;
#endif
        // the parameters at step k: the block's start + (k + 1) steps, as the interpolators
        const float step = 1.0f / float(size);
        const float ds = (new_shape - shape_) * step, dg = (new_gain - wf_gain_) * step;
        const float dov = (og - overtone_) * step;
        const float s0 = shape_ + ds, g0 = wf_gain_ + dg, ov0 = overtone_ + dov;
        // The tables are int16: their 1 / 32768 goes into the folder's gain (512 its size).
        const float gs = 512.0f / 32768.0f;
        const int16_t *const *tab = plaits::lookup_table_i16_table;
        const float *fold1 = plaits::lut_fold + 1, *fold2 = plaits::lut_fold_2 + 1;
        // one step's shaper: the slope through two of the five curves, mixed by shape
        auto shaper = [&](size_t k) -> float {
            const float sh = (s0 + ds * float(k)) * 3.9999f;
            const int32_t si = int32_t(sh);
            const float sf = sh - float(si);
            const float wi = 127.0f * out[k] + 128.0f;
            const int32_t ii = int32_t(wi);
            const float wf = wi - float(ii);
            const int16_t *a = tab[si] + (ii & 255), *b = tab[si + 1] + (ii & 255);
            const float x = float(a[0]) + float(a[1] - a[0]) * wf;
            const float y = float(b[0]) + float(b[1] - b[0]) * wf;
            return (x + (y - x) * sf) * ((g0 + dg * float(k)) * gs) + 256.0f;
        };
        size_t k = 0;
        if (p.aux_unused) {
            for (; k + 4 <= size; k += 4) {
                const float i0 = shaper(k), i1 = shaper(k + 1), i2 = shaper(k + 2), i3 = shaper(k + 3);
                // all four loaded before a store: a store to out may be a table's, to the compiler
                const float a0 = hermite(fold1, i0), a1 = hermite(fold1, i1);
                const float a2 = hermite(fold1, i2), a3 = hermite(fold1, i3);
                out[k] = a0, out[k + 1] = a1, out[k + 2] = a2, out[k + 3] = a3;
            }
            for (; k < size; k++)
                out[k] = hermite(fold1, shaper(k));
        } else {
            // four steps a pass: their loads and float latencies overlap (2026-11-14: two a
            // pass left the loop waiting, ~200 cycles a step)
            for (; k + 4 <= size; k += 4) {
                float i[4], n[4], o[4];
                for (int j = 0; j < 4; j++)
                    i[j] = shaper(k + j), n[j] = sine(aux[k + j] * 0.25f + 0.5f), o[j] = ov0 + dov * float(k + j);
                float a[4], b[4];                 // stored after every load (as above)
                for (int j = 0; j < 4; j++)
                    a[j] = hermite(fold1, i[j]), b[j] = n[j] + (-hermite(fold2, i[j]) - n[j]) * o[j];
                for (int j = 0; j < 4; j++)
                    out[k + j] = a[j], aux[k + j] = b[j];
            }
            for (; k < size; k++) {
                const float i0 = shaper(k), n0 = sine(aux[k] * 0.25f + 0.5f);
                out[k] = hermite(fold1, i0);
                aux[k] = n0 + (-hermite(fold2, i0) - n0) * (ov0 + dov * float(k));
            }
        }
#ifdef POLY_PROBE
        fold_probe_pass2 += TSCL - t0;
#endif
        shape_ = new_shape, wf_gain_ = new_gain, overtone_ = og;
    }

 private:
    // The slope (pw) into out and, when tri, the triangle (pw 0.5) into aux: plaits::Oscillator
    // Render<OSCILLATOR_SHAPE_SLOPE> twice, with their one phase. high: on the rising edge.
    void oscillators(float f, float new_pw, float *out, float *aux, size_t size, bool tri)
    {
        CONSTRAIN(f, plaits::kMinFrequency, plaits::kMaxFrequency);
        CONSTRAIN(new_pw, f * 2.0f, 1.0f - 2.0f * f);
        const float step = 1.0f / float(size);
        const float df = (f - f_) * step, dp = (new_pw - pw_) * step;
        const float su0 = 1.0f / pw_, sd0 = 1.0f / (1.0f - pw_);
        const float dsu = (1.0f / new_pw - su0) * step, dsd = (1.0f / (1.0f - new_pw) - sd0) * step;
        // the triangle's pw is 0.5 (constrained only above f 0.25, which f never is)
        St st = { phase_, f_, pw_, su0, sd0, next_s_, next_t_, high_s_, high_t_ };
        const float fmax = f_ > f ? f_ : f, fmin = f_ < f ? f_ : f, adp = dp < 0 ? -dp : dp;
        size_t k = 0;
        // Between the edges (the slope's turn at pw, the wrap, the triangle's turn at 0.5) a step
        // is a few sums: the samples that can't reach one run in a loop of their own with no
        // edge's work in it, the same sums in the same order (2026-11-14: the loop with the
        // edges in it was ~148 cycles a sample; an edge comes once or twice a period).
        while (k < size) {
            float room = (1.0f - st.ph) / fmax;                    // to the wrap
            if (st.hs)
                room = fminf(room, (st.w - st.ph) / (fmax + adp));  // to the turn
            else if (dp > fmin)                                     // the turn catching up
                room = fminf(room, (st.ph - st.w) / (dp - fmin));
            if (tri && st.ht)
                room = fminf(room, (0.5f - st.ph) / fmax);
            size_t n = room > 3.0f ? size_t(room) - 2 : 0;
            if (n > size - k)
                n = size - k;
            if (n) {
                if (tri)
                    st.hs ? quiet<true, true>(st, out + k, aux + k, n, df, dp, dsu, dsd)
                          : quiet<false, true>(st, out + k, aux + k, n, df, dp, dsu, dsd);
                else
                    st.hs ? quiet<true, false>(st, out + k, aux + k, n, df, dp, dsu, dsd)
                          : quiet<false, false>(st, out + k, aux + k, n, df, dp, dsu, dsd);
                k += n;
            }
            if (k < size)
                edge(st, out + k, aux + k, tri, df, dp, dsu, dsd), k++;
        }
        float ph = st.ph, ns = st.ns, nt = st.nt;
        bool hs = st.hs, ht = st.ht;
        if (!tri) {
            // The triangle's state, carried as if it had run: its edges are at the phase's
            // 0.5 and 1, so it follows from the phase (its blep's tail, a few samples, lost).
            ht = ph < 0.5f;
            nt = ht ? ph * 2.0f : 1.0f - (ph - 0.5f) * 2.0f;
        }
        phase_ = ph, f_ = f, pw_ = new_pw, next_s_ = ns, next_t_ = nt, high_s_ = hs, high_t_ = ht;
    }

    struct St { float ph, ff, w, su, sd, ns, nt; bool hs, ht; };

    // n steps that meet no edge: as edge() with none of its branches taken
    template <bool HS, bool TRI>
    static void quiet(St &s, float *__restrict out, float *__restrict aux, size_t n, float df, float dp, float dsu, float dsd)
    {
        float ph = s.ph, ff = s.ff, w = s.w, su = s.su, sd = s.sd, ns = s.ns, nt = s.nt;
        for (size_t k = 0; k < n; k++) {
            const float ts = ns, tt = nt;
            ns = nt = 0;
            ff += df, w += dp, su += dsu, sd += dsd;
            ph += ff;
            ns += HS ? ph * su : 1.0f - (ph - w) * sd;
            out[k] = 2.0f * ts - 1.0f;
            if (TRI) {
                nt += s.ht ? ph * 2.0f : 1.0f - (ph - 0.5f) * 2.0f;
                aux[k] = 2.0f * tt - 1.0f;
            }
        }
        s.ph = ph, s.ff = ff, s.w = w, s.su = su, s.sd = sd, s.ns = ns, s.nt = nt;
    }

    // one step, its edges and all (plaits::Oscillator's Render<OSCILLATOR_SHAPE_SLOPE>, twice)
    static void edge(St &s, float *out, float *aux, bool tri, float df, float dp, float dsu, float dsd)
    {
        float ph = s.ph, ff = s.ff, w = s.w, su = s.su, sd = s.sd, ns = s.ns, nt = s.nt;
        bool hs = s.hs, ht = s.ht;
        float ts = ns, tt = nt;
        ns = nt = 0;
        ff += df, w += dp, su += dsu, sd += dsd;
        ph += ff;
        const bool wrap = ph >= 1.0f;
        if (hs ^ (ph < w)) {
            const float t = (ph - w) / ff, d = (su + sd) * ff;
            ts -= ThisIntegratedBlepSample(t) * d, ns -= NextIntegratedBlepSample(t) * d;
            hs = ph < w;
        }
        if (tri && (ht ^ (ph < 0.5f))) {
            const float t = (ph - 0.5f) / ff, d = 4.0f * ff;
            tt -= ThisIntegratedBlepSample(t) * d, nt -= NextIntegratedBlepSample(t) * d;
            ht = ph < 0.5f;
        }
        if (wrap) {
            ph -= 1.0f;
            const float t = ph / ff, d = (su + sd) * ff;
            const float bt = ThisIntegratedBlepSample(t), bn = NextIntegratedBlepSample(t);
            ts += bt * d, ns += bn * d, hs = true;
            if (tri)
                tt += bt * 4.0f * ff, nt += bn * 4.0f * ff, ht = true;
        }
        ns += hs ? ph * su : 1.0f - (ph - w) * sd;
        out[0] = 2.0f * ts - 1.0f;
        if (tri) {
            nt += ht ? ph * 2.0f : 1.0f - (ph - 0.5f) * 2.0f;
            aux[0] = 2.0f * tt - 1.0f;
        }
        s.ph = ph, s.ff = ff, s.w = w, s.su = su, s.sd = sd, s.ns = ns, s.nt = nt, s.hs = hs, s.ht = ht;
    }

    float phase_, f_, pw_, next_s_, next_t_;
    bool high_s_, high_t_;
    float shape_, wf_gain_, overtone_;      // the interpolators' last values
};

}  // namespace fold
