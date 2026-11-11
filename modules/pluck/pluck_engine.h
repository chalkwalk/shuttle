// pluck's engine: plaits' StringEngine (Emilie Gillet, MIT) with one string, not three. plaits
// turns to a fresh string at each strike so the last two ring on; here each of the poly
// frame's voices (modules/macro/poly.h) is a string of its own, and the frame lets a released
// voice ring until it is taken. So a voice costs one string where macro's costs three.
//
// The string is plaits' String and StringVoice with their state laid open, so two strings can
// run in one loop (Render2, the frame's POLY_PAIRS): one string's sample is a chain of waits
// (182 instructions in about 223 cycles on the chip, eight units mostly idle), two side by
// side fill them. Every sum is plaits' in plaits' order, and the random numbers each string
// takes are drawn in the order plaits draws them (a voice's strike, then its string's, then
// the next voice's), so the output is plaits' to the bit, alone or in pairs.
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <math.h>
#include "plaits/dsp/engine/engine.h"
#include "plaits/dsp/noise/dust.h"
#include "plaits/dsp/physical_modelling/string.h"
#include "plaits/resources.h"
#include "stmlib/dsp/filter.h"
#include "stmlib/dsp/units.h"
#include "stmlib/utils/random.h"
namespace pluck {

const size_t kLine = plaits::kDelayLineSize, kStretch = plaits::kDelayLineSize / 4;

// plaits' String's state (string.h), the delay lines' write pointers and the filters' states
// as plain numbers
struct Str {
    float *line, *stretch;
    size_t wp, swp;
    float s1, s2;                           // the damping filter's (stmlib::Svf) state
    float dc_x, dc_y, dc_pole;              // the DC blocker's
    float delay, dispersion_noise, curved_bridge, src_phase, out_sample[2];
    void Init(stmlib::BufferAllocator *allocator)
    {
        line = allocator->Allocate<float>(kLine);
        stretch = allocator->Allocate<float>(kStretch);
        delay = 100.0f;
        Reset();
    }
    void Reset()
    {
        std::fill(&line[0], &line[kLine], 0.0f), wp = 0;
        std::fill(&stretch[0], &stretch[kStretch], 0.0f), swp = 0;
        s1 = s2 = 0.0f;
        dc_x = dc_y = 0.0f, dc_pole = 1.0f - 20.0f / plaits::kSampleRate;
        dispersion_noise = curved_bridge = 0.0f;
        out_sample[0] = out_sample[1] = 0.0f;
        src_phase = 0.0f;
    }
};

// One block's settings of a string (String::ProcessInternal before its loop)
struct Blk {
    bool dispersion;
    float src_ratio, d_value, d_inc, stretch_point, stretch_correction, noise_amount, noise_filter,
          bridge_curving, ap_gain, g, r, h;
};

static inline void setup(Str &s, Blk &b, float f0, float non_linearity_amount, float brightness, float damping, size_t size)
{
    using namespace stmlib;
    b.dispersion = !(non_linearity_amount <= 0.0f);
    if (!b.dispersion)
        non_linearity_amount = -non_linearity_amount;
    float delay = 1.0f / f0;
    CONSTRAIN(delay, 4.0f, kLine - 4.0f);
    float src_ratio = delay * f0;
    if (src_ratio >= 0.9999f) {
        s.src_phase = 1.0f;
        src_ratio = 1.0f;
    }
    b.src_ratio = src_ratio;
    float damping_cutoff = std::min(12.0f + damping * damping * 60.0f + brightness * 24.0f, 84.0f);
    float damping_f = std::min(f0 * SemitonesToRatio(damping_cutoff), 0.499f);
    if (damping >= 0.95f) {
        float to_infinite = 20.0f * (damping - 0.95f);
        brightness += to_infinite * (1.0f - brightness);
        damping_f += to_infinite * (0.4999f - damping_f);
        damping_cutoff += to_infinite * (128.0f - damping_cutoff);
    }
    Svf f;
    f.set_f_q<FREQUENCY_FAST>(damping_f, 0.5f);
    b.g = f.g(), b.r = f.r(), b.h = f.h();
    float damping_compensation = Interpolate(plaits::lut_svf_shift, damping_cutoff, 1.0f);
    b.d_value = s.delay;                    // stmlib::ParameterInterpolator
    b.d_inc = (delay * damping_compensation - s.delay) / static_cast<float>(size);
    b.stretch_point = non_linearity_amount * (2.0f - non_linearity_amount) * 0.225f;
    b.stretch_correction = (160.0f / plaits::kSampleRate) * delay;
    CONSTRAIN(b.stretch_correction, 1.0f, 2.1f);
    float noise_amount_sqrt = non_linearity_amount > 0.75f ? 4.0f * (non_linearity_amount - 0.75f) : 0.0f;
    b.noise_amount = noise_amount_sqrt * noise_amount_sqrt * 0.1f;
    b.noise_filter = 0.06f + 0.94f * brightness * brightness;
    float bridge_curving_sqrt = non_linearity_amount;
    b.bridge_curving = bridge_curving_sqrt * bridge_curving_sqrt * 0.01f;
    b.ap_gain = -0.618f * non_linearity_amount / (0.15f + fabsf(non_linearity_amount));
}

// The loop's state of one string, in locals (registers), and its sample: plaits' loop body
struct Run {
    size_t wp, swp;
    float s1, s2, dc_x, dc_y, d_value, dispersion_noise, curved_bridge, src_phase, o0, o1;
};
static inline void run_load(Run &u, const Str &s, const Blk &b)
{
    u.wp = s.wp, u.swp = s.swp, u.s1 = s.s1, u.s2 = s.s2, u.dc_x = s.dc_x, u.dc_y = s.dc_y;
    u.d_value = b.d_value, u.dispersion_noise = s.dispersion_noise, u.curved_bridge = s.curved_bridge;
    u.src_phase = s.src_phase, u.o0 = s.out_sample[0], u.o1 = s.out_sample[1];
}
static inline void run_store(const Run &u, Str &s)
{
    s.wp = u.wp, s.swp = u.swp, s.s1 = u.s1, s.s2 = u.s2, s.dc_x = u.dc_x, s.dc_y = u.dc_y;
    s.delay = u.d_value, s.dispersion_noise = u.dispersion_noise, s.curved_bridge = u.curved_bridge;
    s.src_phase = u.src_phase, s.out_sample[0] = u.o0, s.out_sample[1] = u.o1;
}

// A new sample of a string (plaits' loop inside its `src_phase_ > 1`), its noise given
// (dispersion only). DISP: the dispersion side of plaits' template.
template<bool DISP>
static inline void body(Run &u, const Blk &b, float *__restrict line, float *__restrict stretch,
                        float in, float noise_in, float dc_pole)
{
    float delay = (u.d_value += b.d_inc);
    float s = 0.0f;
    if (DISP) {
        float noise = noise_in;
        ONE_POLE(u.dispersion_noise, noise, b.noise_filter)
        delay *= 1.0f + u.dispersion_noise * b.noise_amount;
    } else
        delay *= 1.0f - u.curved_bridge * b.bridge_curving;
    bool hermite = true;
    if (DISP) {
        float ap_delay = delay * b.stretch_point;
        float main_delay = delay - ap_delay * (0.408f - b.stretch_point * 0.308f) * b.stretch_correction;
        if (ap_delay >= 4.0f && main_delay >= 4.0f) {
            MAKE_INTEGRAL_FRACTIONAL(main_delay)          // DelayLine::Read
            const float x = line[(u.wp + main_delay_integral) % kLine];
            const float y = line[(u.wp + main_delay_integral + 1) % kLine];
            s = x + (y - x) * float(main_delay_fractional);
            const size_t apd = ap_delay;                  // DelayLine::Allpass
            float read = stretch[(u.swp + apd) % kStretch];
            float write = s + b.ap_gain * read;
            stretch[u.swp] = write;
            u.swp = (u.swp - 1 + kStretch) % kStretch;
            s = -write * b.ap_gain + read;
            hermite = false;
        }
    }
    if (hermite) {                          // DelayLine::ReadHermite
        MAKE_INTEGRAL_FRACTIONAL(delay)
        int32_t t = (u.wp + delay_integral + kLine);
        const float xm1 = line[(t - 1) % kLine];
        const float x0 = line[(t) % kLine];
        const float x1 = line[(t + 1) % kLine];
        const float x2 = line[(t + 2) % kLine];
        const float c = (x1 - xm1) * 0.5f;
        const float v = x0 - x1;
        const float w = c + v;
        const float a = w + v + (x2 - x0) * 0.5f;
        const float b_neg = w + a;
        const float f = delay_fractional;
        s = (((a * f) - b_neg) * f + c) * f + x0;
    }
    if (!DISP) {
        float value = fabsf(s) - 0.025f;
        float sign = s > 0.0f ? 1.0f : -1.5f;
        u.curved_bridge = (fabsf(value) + value) * sign;
    }
    s += in;
    CONSTRAIN(s, -20.0f, +20.0f);
    {                                       // DCBlocker::Process, one sample
        float old_x = u.dc_x;
        u.dc_x = s;
        s = u.dc_y = u.dc_y * dc_pole + u.dc_x - old_x;
    }
    {                                       // Svf::Process<FILTER_MODE_LOW_PASS>
        float hp, bp, lp;
        hp = (s - b.r * u.s1 - b.g * u.s1 - u.s2) * b.h;
        bp = b.g * hp + u.s1;
        u.s1 = b.g * hp + bp;
        lp = b.g * bp + u.s2;
        u.s2 = b.g * bp + lp;
        s = lp;
    }
    line[u.wp] = s;                         // DelayLine::Write
    u.wp = (u.wp - 1 + kLine) % kLine;
    u.o1 = u.o0;
    u.o0 = s;
}

// One sample when src_ratio is 1 (f0 over 11.7 Hz: every sample a new one, 1 + 1 > 1 always)
template<bool DISP>
static inline float sample(Run &u, const Blk &b, float *__restrict line, float *__restrict stretch,
                           float in, float noise_in, float dc_pole)
{
    u.src_phase += b.src_ratio;
    u.src_phase -= 1.0f;
    body<DISP>(u, b, line, stretch, in, noise_in, dc_pole);
    return u.o1 + (u.o0 - u.o1) * u.src_phase;   // stmlib::Crossfade
}

template<bool DISP>
static void process1(Str &s, const Blk &b, const float *in, const float *noise, float *out, size_t size)
{
    Run u;
    run_load(u, s, b);
    float *__restrict line = s.line, *__restrict stretch = s.stretch;
    for (size_t i = 0; i < size; i++)
        out[i] += sample<DISP>(u, b, line, stretch, in[i], DISP ? noise[i] : 0.0f, s.dc_pole);
    run_store(u, s);
}

// two strings, each its own lines (restrict: so one's loads needn't wait for the other's stores)
template<bool DISP>
static void process2(Str &sa, const Blk &ba, const float *ina, const float *na, float *outa,
                     Str &sb, const Blk &bb, const float *inb, const float *nb, float *outb,
                     float *__restrict la, float *__restrict ta, float *__restrict lb, float *__restrict tb,
                     size_t size)
{
    Run u, w;
    run_load(u, sa, ba), run_load(w, sb, bb);
    const float pa = sa.dc_pole, pb = sb.dc_pole;
    for (size_t i = 0; i < size; i++) {
        float ya = sample<DISP>(u, ba, la, ta, ina[i], DISP ? na[i] : 0.0f, pa);
        float yb = sample<DISP>(w, bb, lb, tb, inb[i], DISP ? nb[i] : 0.0f, pb);
        outa[i] += ya, outb[i] += yb;
    }
    run_store(u, sa), run_store(w, sb);
}

// plaits' StringVoice
struct Voice {
    stmlib::Svf excitation_filter;
    Str string;
    size_t remaining_noise_samples;
    void Init(stmlib::BufferAllocator *allocator)
    {
        excitation_filter.Init();
        string.Init(allocator);
        remaining_noise_samples = 0;
    }
    void Reset() { string.Reset(); }
    // StringVoice::Render up to its string: the strike into temp (and aux); the string's
    // settings into b and, for dispersion, its noise drawn (as the loop would draw it).
    // False: a low note (f0 under 11.7 Hz) the pair loop doesn't take: plaits' path, alone.
    bool excite(bool sustain, bool trigger, float accent, float f0, float structure, float brightness,
                float damping, float *temp, float *aux, size_t size, Blk &b, float *noise)
    {
        using namespace stmlib;
        const float density = brightness * brightness;
        brightness += 0.25f * accent * (1.0f - brightness);
        damping += 0.25f * accent * (1.0f - damping);
        if (trigger || sustain) {
            const float range = 72.0f;
            const float f = 4.0f * f0;
            const float cutoff = std::min(f * SemitonesToRatio((brightness * (2.0f - brightness) - 0.5f) * range), 0.499f);
            const float q = sustain ? 1.0f : 0.5f;
            remaining_noise_samples = static_cast<size_t>(1.0f / f0);
            excitation_filter.set_f_q<FREQUENCY_DIRTY>(cutoff, q);
        }
        if (sustain) {
            const float dust_f = 0.00005f + 0.99995f * density * density;
            for (size_t i = 0; i < size; ++i)
                temp[i] = plaits::Dust(dust_f) * (8.0f - dust_f * 6.0f) * accent;
        } else if (remaining_noise_samples) {
            size_t noise_samples = std::min(remaining_noise_samples, size);
            remaining_noise_samples -= noise_samples;
            size_t tail = size - noise_samples;
            float *start = temp;
            while (noise_samples--)
                *start++ = 2.0f * Random::GetFloat() - 1.0f;
            while (tail--)
                *start++ = 0.0f;
        } else
            std::fill(&temp[0], &temp[size], 0.0f);
        excitation_filter.Process<FILTER_MODE_LOW_PASS>(temp, temp, size);
        for (size_t i = 0; i < size; ++i)
            aux[i] += temp[i];
        float non_linearity = structure < 0.24f ? (structure - 0.24f) * 4.166f
                            : (structure > 0.26f ? (structure - 0.26f) * 1.35135f : 0.0f);
        setup(string, b, f0, non_linearity, brightness, damping, size);
        if (b.src_ratio != 1.0f)
            return false;
        if (b.dispersion)
            for (size_t i = 0; i < size; i++)
                noise[i] = Random::GetFloat() - 0.5f;
        return true;
    }
};

// plaits' String::ProcessInternal's loop as it is, for a low note (src_ratio under 1: not every
// sample a new one), on the laid-open state; its noise drawn as it goes
template<bool DISP>
static void process_slow(Str &s, const Blk &b, const float *in, float *out, size_t size)
{
    Run u;
    run_load(u, s, b);
    while (size--) {
        u.src_phase += b.src_ratio;
        if (u.src_phase > 1.0f) {
            u.src_phase -= 1.0f;
            float n = DISP ? stmlib::Random::GetFloat() - 0.5f : 0.0f;
            body<DISP>(u, b, s.line, s.stretch, *in, n, s.dc_pole);
        }
        *out++ += u.o1 + (u.o0 - u.o1) * u.src_phase;
        in++;
    }
    run_store(u, s);
}

class Engine : public plaits::Engine {
public:
    void Init(stmlib::BufferAllocator *allocator) { voice_.Init(allocator); }
    void Reset() { voice_.Reset(); }
    void LoadUserData(const uint8_t *) {}
    void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *)
    {
        Blk b;
        start(p, out, aux, size, b);
        if (!fast_)
            b.dispersion ? process_slow<true>(voice_.string, b, temp_, out, size)
                         : process_slow<false>(voice_.string, b, temp_, out, size);
        else if (b.dispersion)
            process1<true>(voice_.string, b, temp_, noise_, out, size);
        else
            process1<false>(voice_.string, b, temp_, noise_, out, size);
    }
    // Two voices' blocks: a's strike, then b's, as one after the other, then both strings at once
    static void Render2(Engine &a, const plaits::EngineParameters &pa, float *outa, float *auxa,
                        Engine &b, const plaits::EngineParameters &pb, float *outb, float *auxb, size_t size)
    {
        Blk ba, bb;
        a.start(pa, outa, auxa, size, ba);
        if (!a.fast_) {                     // (a low note: a alone, then b alone, in order)
            ba.dispersion ? process_slow<true>(a.voice_.string, ba, a.temp_, outa, size)
                          : process_slow<false>(a.voice_.string, ba, a.temp_, outa, size);
            b.Render(pb, outb, auxb, size, 0);
            return;
        }
        b.start(pb, outb, auxb, size, bb);
        if (!b.fast_ || ba.dispersion != bb.dispersion) {   // (one structure for all: never apart)
            ba.dispersion ? process1<true>(a.voice_.string, ba, a.temp_, a.noise_, outa, size)
                          : process1<false>(a.voice_.string, ba, a.temp_, a.noise_, outa, size);
            if (!b.fast_)
                bb.dispersion ? process_slow<true>(b.voice_.string, bb, b.temp_, outb, size)
                              : process_slow<false>(b.voice_.string, bb, b.temp_, outb, size);
            else
                bb.dispersion ? process1<true>(b.voice_.string, bb, b.temp_, b.noise_, outb, size)
                              : process1<false>(b.voice_.string, bb, b.temp_, b.noise_, outb, size);
            return;
        }
        Str &sa = a.voice_.string, &sb = b.voice_.string;
        if (ba.dispersion)
            process2<true>(sa, ba, a.temp_, a.noise_, outa, sb, bb, b.temp_, b.noise_, outb,
                           sa.line, sa.stretch, sb.line, sb.stretch, size);
        else
            process2<false>(sa, ba, a.temp_, a.noise_, outa, sb, bb, b.temp_, b.noise_, outb,
                            sa.line, sa.stretch, sb.line, sb.stretch, size);
    }
private:
    void start(const plaits::EngineParameters &p, float *out, float *aux, size_t size, Blk &b)
    {
        std::fill(&out[0], &out[size], 0.0f);
        std::fill(&aux[0], &aux[size], 0.0f);
        fast_ = voice_.excite(p.trigger & plaits::TRIGGER_UNPATCHED, p.trigger & plaits::TRIGGER_RISING_EDGE,
                              p.accent, plaits::NoteToFrequency(p.note), p.harmonics, p.timbre * p.timbre,
                              p.morph, temp_, aux, size, b, noise_);
    }
    Voice voice_;
    bool fast_;
    float temp_[plaits::kMaxBlockSize], noise_[plaits::kMaxBlockSize];
};
}  // namespace pluck
