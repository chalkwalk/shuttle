// terrain's model: macro's wave terrain engine (mi/plaits/dsp/engine2/wave_terrain_engine.cc,
// Emilie Gillet, MIT), the same sums laid out for this chip. The original picks the terrain by a
// switch in each of its four lookups a sample (two terrains, twice oversampled); here, while the
// two terrains a block crosses stay the same (all but the block where harmonics passes from one
// to the next), each fills a buffer of the block's points in a loop of its own, no switch in it,
// the steps free to overlap, four at a time across both sides of the core, each division a
// reciprocal's estimate and one step; then a pass mixes them (README.md). SPDX-License-Identifier: MIT
#include "plaits/dsp/engine/engine.h"
#include "plaits/dsp/oscillator/sine_oscillator.h"
#include "plaits/resources.h"
#include <string.h>

#ifdef POLY_PROBE                           // the terrains' cycles, in the probe's label
#include "cc.h"
static uint32_t terrain_probe;
#define POLY_PROBE_X terrain_probe
#endif

namespace terrain {

using namespace stmlib;

// plaits::Sine (InterpolateWrap on lut_sine) for a positive argument, one conversion
static inline float sine(float x)
{
    const float t = x * float(plaits::kSineLUTSize);
    const int32_t i = int32_t(t);
    const float f = t - float(i);
    const float *p = plaits::lut_sine + (i & (int32_t(plaits::kSineLUTSize) - 1));
    return p[0] + (p[1] - p[0]) * f;
}

// 1 / d: on the chip the reciprocal's estimate (8 bits) and one Newton step (16 bits: a sine's
// phase off by 2e-5 at most); GCC's division takes two steps more, in a chain
// (S: the side of the core, A or B, so the steps a loop runs together use both)
template <int S>
static inline float recip(float d)
{
#if defined(__TI_COMPILER_VERSION__)          // TI's compiler: its intrinsic, its own sides
    const float r = _rcpsp(d);
    return r * (2.0f - d * r);
#elif defined(__TMS320C6X__)
    float r;
    if (S)
        __asm__("rcpsp .S2 %1,%0" : "=b"(r) : "b"(d));
    else
        __asm__("rcpsp .S1 %1,%0" : "=a"(r) : "a"(d));
    return r * (2.0f - d * r);
#elif defined(TERRAIN_RCP_EMU)                // the chip's sums on the host: an 8-bit estimate
    float r = 1.0f / d;
    uint32_t u;
    memcpy(&u, &r, 4), u &= 0xffff8000u, memcpy(&r, &u, 4);
    return r * (2.0f - d * r);
#else
    return 1.0f / d;
#endif
}

template <int S>
static inline float squash(float x, float a)
{
    x *= a;
    return x * recip<S>(1.0f + fabsf(x));
}

// the wavetable terrains: bank's 64 integrated waves, x across them, y along
static inline float wt(float x, float y, int bank)
{
    const int table_size = 128, table_size_full = table_size + 4, num_waves = 64;
    const float sample = (y + 1.0f) * 0.5f * float(table_size);
    const float w = (x + 1.0f) * 0.5f * float(num_waves - 1);
    const int32_t si = int32_t(sample), wi = int32_t(w);
    const float sf = sample - float(si), wf = w - float(wi);
    const int16_t *a = plaits::wav_integrated_waves + (bank * num_waves + wi) * table_size_full + si;
    const int16_t *b = a + table_size_full;
    const float a0 = a[0], a1 = a[1], a2 = a[2], b0 = b[0], b1 = b[1], b2 = b[2];
    const float xa = (a1 - a0) + (a2 - a1 - a1 + a0) * sf;
    const float xb = (b1 - b0) + (b2 - b1 - b1 + b0) * sf;
    return (xa + (xb - xa) * wf) * (1.0f / 1024.0f);
}

// the original's Terrain, one terrain a function (the sines all take a positive offset, k)
template <int T, int S = 0>
static inline float terrain(float x, float y)
{
    const float k = 4.0f;
    if (T == 0)
        return (squash<S>(sine(k + x * 1.273f), 2.0f) - sine(k + y * (x + 1.571f) * 0.637f)) * 0.57f;
    if (T == 1) {
        const float xy = x * y;
        return sine(k + sine(k + (x + y) * 0.637f) * recip<S>(0.2f + xy * xy) * 0.159f);
    }
    if (T == 2) {
        const float xy = x * y;
        return sine(k + sine(k + 2.387f * xy) * recip<S>(0.350f + xy * xy) * 0.159f);
    }
    if (T == 3) {
        const float xy = x * y, xys = (x - 0.25f) * (y + 0.25f);
        return sine(k + xy * recip<S>(2.0f + fabsf(5.0f * xys)) * 6.366f);
    }
    if (T == 4)
        return sine(0.159f * recip<S>(0.170f + fabsf(y - 0.25f)) +
                    0.477f * recip<S>(0.350f + fabsf((x + 0.5f) * (y + 1.5f))) + k);
    return wt(x, y, 2 - (T - 5));           // 5, 6, 7: banks 2, 1, 0
}

static float terrain_any(int t, float x, float y)
{
    switch (t) {
    case 0: return terrain<0>(x, y);
    case 1: return terrain<1>(x, y);
    case 2: return terrain<2>(x, y);
    case 3: return terrain<3>(x, y);
    case 4: return terrain<4>(x, y);
    case 5: return terrain<5>(x, y);
    case 6: return terrain<6>(x, y);
    default: return terrain<7>(x, y);
    }
}

// a terrain at n points
template <int T>
__attribute__((noinline, optimize("schedule-insns", "sched-pressure")))
static void fill(const float *x, const float *y, float *z, size_t n)
{
    size_t k = 0;
#if TERRAIN_W != 4                          // (4: the old loop alone, to compare)
    for (; k + 8 <= n; k += 8) {
        const float z0 = terrain<T, 0>(x[k], y[k]), z1 = terrain<T, 1>(x[k + 1], y[k + 1]);
        const float z2 = terrain<T, 0>(x[k + 2], y[k + 2]), z3 = terrain<T, 1>(x[k + 3], y[k + 3]);
        const float z4 = terrain<T, 0>(x[k + 4], y[k + 4]), z5 = terrain<T, 1>(x[k + 5], y[k + 5]);
        const float z6 = terrain<T, 0>(x[k + 6], y[k + 6]), z7 = terrain<T, 1>(x[k + 7], y[k + 7]);
        z[k] = z0, z[k + 1] = z1, z[k + 2] = z2, z[k + 3] = z3;
        z[k + 4] = z4, z[k + 5] = z5, z[k + 6] = z6, z[k + 7] = z7;
    }
#endif
    for (; k + 4 <= n; k += 4) {
        const float z0 = terrain<T, 0>(x[k], y[k]), z1 = terrain<T, 1>(x[k + 1], y[k + 1]);
        const float z2 = terrain<T, 0>(x[k + 2], y[k + 2]), z3 = terrain<T, 1>(x[k + 3], y[k + 3]);
        z[k] = z0, z[k + 1] = z1, z[k + 2] = z2, z[k + 3] = z3;
    }
    for (; k < n; k++)
        z[k] = terrain<T>(x[k], y[k]);
}

static void fill_any(int t, const float *x, const float *y, float *z, size_t n)
{
    switch (t) {
    case 0: fill<0>(x, y, z, n); break;
    case 1: fill<1>(x, y, z, n); break;
    case 2: fill<2>(x, y, z, n); break;
    case 3: fill<3>(x, y, z, n); break;
    case 4: fill<4>(x, y, z, n); break;
    case 5: fill<5>(x, y, z, n); break;
    case 6: fill<6>(x, y, z, n); break;
    default: fill<7>(x, y, z, n); break;
    }
}

class Engine : public plaits::Engine {
 public:
    void Init(BufferAllocator *) { path_.Init(), offset_ = 0, terrain_ = 0; }
    void Reset() { }
    void LoadUserData(const uint8_t *) { }
    void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *)
    {
        const size_t n = 2 * size;          // twice oversampled
        float px[2 * plaits::kMaxBlockSize], py[2 * plaits::kMaxBlockSize];
        float za[2 * plaits::kMaxBlockSize], zb[2 * plaits::kMaxBlockSize];
        const float f0 = plaits::NoteToFrequency(p.note);
        const float attenuation = fmaxf(1.0f - 8.0f * f0, 0.0f);
        const float radius = 0.1f + 0.9f * p.timbre * attenuation * (2.0f - attenuation);
#ifdef TERRAIN_NO_PATH
        for (size_t i = 0; i < n; i++) px[i] = 0.3f, py[i] = 0.2f;
#else
        path_.RenderQuadrature(f0 * 0.5f, radius, px, py, n);
#endif

        // the parameters at step i: the block's start + (i + 1) steps, as the interpolators
        const float new_offset = 1.9f * p.morph - 1.0f;
        const float new_terrain = fminf(p.harmonics * 1.05f, 1.0f) * (8.0f - 1.0001f);
        const float step = 1.0f / float(size);
        const float doff = (new_offset - offset_) * step, dz = (new_terrain - terrain_) * step;
        for (size_t i = 0; i < size; i++) {
            const float o = offset_ + doff * float(i + 1), s = 1.0f - fabsf(o);
            px[2 * i] = px[2 * i] * s + o, px[2 * i + 1] = px[2 * i + 1] * s + o;
        }
#ifdef POLY_PROBE
        const uint32_t t0 = TSCL;
#endif
        const float z_first = terrain_ + dz, z_last = new_terrain;
        const int zi = int(z_first);
#ifdef TERRAIN_NO_FILL
        for (size_t k = 0; k < n; k++) za[k] = zb[k] = px[k];
        if (1) {
        } else if (0) {
#else
        if (int(z_last) == zi) {
#endif
            // one pair of terrains through the block: each in its loop
            fill_any(zi, px, py, za, n);
            fill_any(zi + 1, px, py, zb, n);
        } else {
            for (size_t k = 0; k < n; k++) {
                const int t = int(terrain_ + dz * float(k / 2 + 1));
                za[k] = terrain_any(t, px[k], py[k]), zb[k] = terrain_any(t + 1, px[k], py[k]);
            }
        }
#ifdef POLY_PROBE
        terrain_probe += TSCL - t0;
#endif
        for (size_t i = 0; i < size; i++) {
            const float z = terrain_ + dz * float(i + 1), zf = z - float(int(z));
            const float a = za[2 * i] + (zb[2 * i] - za[2 * i]) * zf;
            const float b = za[2 * i + 1] + (zb[2 * i + 1] - za[2 * i + 1]) * zf;
            out[i] = 0.5f * (a + b);
            if (!p.aux_unused)
                aux[i] = sine(1.0f + 0.25f * (py[2 * i] + a + py[2 * i + 1] + b));
        }
        offset_ = new_offset, terrain_ = new_terrain;
    }
 private:
    plaits::FastSineOscillator path_;
    float offset_, terrain_;
};

}  // namespace terrain
