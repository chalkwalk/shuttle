// poly.h: one of macro's models (Emilie Gillet's MIT macro oscillator, mi/) as a polyphonic
// engine module of its own: up to six voices inside one module, each with its own copy of the
// model, its decay envelope and its low-pass gate, as macro's Voice gives a model, with the
// parameters shared. Shuttle runs macro as one instance a voice, each carrying all 24
// models' code and state; here only the one model is compiled (the tables it doesn't read are
// dropped at link time), a voice that has gone quiet costs nothing, and one module's loop
// runs the voices.
//
// A module is a file that names its model and includes this, as modules/pd/pd.cpp:
//
//   #include "plaits/dsp/engine2/phase_distortion_engine.h"
//   #define POLY_ENGINE plaits::PhaseDistortionEngine
//   #define POLY_NAME   "pd"
//   #define POLY_GAIN   0.90f     // macro's model_gain for it: -24 LUFS at the defaults
//   #define POLY_RAM    512       // bytes of working memory a voice's model asks for
//   #define POLY_POST(s) (s.already_enveloped = false, s.out_gain = 0.7f, s.aux_gain = 0.7f)
//                                 // as macro's Voice::Init registers the model
//   #define POLY_DESC   "Phase distortion: ..."
//   #include "poly.h"
//
// and the names of its own controls (each at most 5 letters but the first: the env page puts
// "e." before timbre's and morph's, and the panel shows 7):
//
//   #define POLY_N_HARMONICS "ratio"   // (default: macro's names)
//   #define POLY_N_TIMBRE    "depth"
//   #define POLY_N_MORPH     "width"
//   #define POLY_N_AUX       "free"    // or POLY_NO_AUX: not on the pages (its aux says little)
//   #define POLY_ENVELOPED   1         // the model's own envelope: macro's gate is bypassed,
//                                      // so no lpg colour; decay is only the env's length
//   #define POLY_ACCENT_FIXED          // velocity on the level only, not plaits' accent too
//                                      // (by default accent follows it: a harder strike)
//
// The parameters keep their places (a saved set is a list of values in order); one that does
// nothing for a model, or volume (the mixer's job, the engines all at -24 LUFS: docs/LEVELS.md),
// is only off the pages, so an old set sounds as it did.
//
// and, if the model needs what macro's Voice does for it alone (speech, chiptune), a hook
// before the include: POLY_HOOK(engine, harmonics, timbre_env, morph_env, &env_amp,
// &env_amp_timbre). Built -DTEST, with mi/ on the include path. SPDX-License-Identifier: MIT
#include <math.h>
#include <new>
#include <string.h>
#include "module.h"
#include "stmlib/dsp/limiter.h"
#include "stmlib/utils/random.h"
#include "plaits/dsp/envelope.h"

#ifdef POLY_PROBE                           // a measuring build: cycles in harmonics' label
#include "cc.h"
static uint32_t poly_pr[4];                 // engines, all the voices, the gates and mix; blocks
#define POLY_T() TSCL
#endif

namespace {

enum { P_HARMONICS, P_TIMBRE, P_MORPH, P_DECAY, P_COLOUR, P_FM_ENV, P_TIMBRE_ENV, P_MORPH_ENV,
       P_AUX, P_VOICES, P_VOLUME, P_GLIDE, P_ATTACK, P_SUSTAIN, P_X0 };   // (new ones last: a set's order)
// An engine's own parameters, after the frame's (2026-11-10, mallet's bow): POLY_NX of them,
// POLY_X_PARAMS their mod_param lines, POLY_X_SET(engine, values) gives them to each voice's
// engine before its block, POLY_X_PAGE_* where the pages show them (in free places only, so
// the other engines' pages and sets stay as they were).
#ifndef POLY_NX
#define POLY_NX 0
#endif
const int NP = P_X0 + POLY_NX;

#ifndef POLY_TIMBRE_DEF
#define POLY_TIMBRE_DEF 50
#endif
#ifndef POLY_HARMONICS_DEF                  // a model's defaults: what its name says (mallet a marimba)
#define POLY_HARMONICS_DEF 50
#endif
#ifndef POLY_MORPH_DEF
#define POLY_MORPH_DEF 50
#endif
#ifndef POLY_TIMBRE_ENV_DEF
#define POLY_TIMBRE_ENV_DEF 0
#endif
#ifndef POLY_N_HARMONICS
#define POLY_N_HARMONICS "harmonics"
#endif
#ifndef POLY_N_TIMBRE
#define POLY_N_TIMBRE "timbre"
#endif
#ifndef POLY_N_MORPH
#define POLY_N_MORPH "morph"
#endif
#if !defined POLY_N_AUX || defined POLY_NO_AUX
#undef POLY_N_AUX
#define POLY_N_AUX "aux"
#endif
#ifndef POLY_N_FM_ENV                       // speech: the prosody
#define POLY_N_FM_ENV "e.pitch"
#endif
#ifndef POLY_N_MORPH_ENV                    // speech: the speed
#define POLY_N_MORPH_ENV "e." POLY_N_MORPH
#endif
#ifndef POLY_ENVELOPED
#define POLY_ENVELOPED 0
#endif
#if POLY_ENVELOPED
#define POLY_N_DECAY "e.time"
#else
#define POLY_N_DECAY "decay"
#endif
const mod_param params[NP] = {
    { POLY_N_HARMONICS, "%", 0, 100, POLY_HARMONICS_DEF, MOD_LIN },
    { POLY_N_TIMBRE, "%", 0, 100, POLY_TIMBRE_DEF, MOD_LIN },
    { POLY_N_MORPH,  "%", 0, 100, POLY_MORPH_DEF, MOD_LIN },
    { POLY_N_DECAY,  "%", 0, 100, 50,   MOD_LIN },  // the gate's decay and the env's
    { "colour",    "%", 0, 100, 50,     MOD_LIN },   // the gate: 0 a VCA, 100 a low-pass too
    { POLY_N_FM_ENV, "%", -100, 100, 0, MOD_LIN },   // the decay envelope's depth on each, as
    { "e." POLY_N_TIMBRE, "%", -100, 100, POLY_TIMBRE_ENV_DEF, MOD_LIN },  // macro's
    { POLY_N_MORPH_ENV, "%", -100, 100, 0, MOD_LIN },
    { POLY_N_AUX,    "%", 0, 100, 0,    MOD_LIN },   // 0 the main output, 100 the model's other
    { "voices",    "",  1, 6, 4,        MOD_INT },
    { "volume",    "%", 0, 100, 70,     MOD_LIN, MOD_P_HIDDEN },   // (off the pages: the mixer's)
    { "glide",     "%", 0, 100, 0,      MOD_LIN },   // a new note slides from the last one played;
                                                     // at voices 1 legato too (README.md)
    // The gate's rise and hold (2026-11-08, the user: "attack (and maybe sustain) lets it become a
    // pad"). Both 0: macro's ping, as before. Attack: the gate opens over that time (the ping's
    // rise if that is slower); sustain: held, it falls only to there, and on release by decay.
    { "attack",    "ms", 0, 4000, 0,    MOD_EXP },
    { "sustain",   "%", 0, 100, 0,      MOD_LIN },
#ifdef POLY_X_PARAMS
    POLY_X_PARAMS
#endif
};

const int NV = 6;
#ifndef POLY_SUB                            // (measuring, with POLY_EMPTY only: 64)
#define POLY_SUB 24
#endif
const unsigned SUB = POLY_SUB;              // frames a Render at most (the model's buffers: 24)
const unsigned QUIET = MOD_RATE / 4;        // frames under QUIET_LEVEL before a voice sleeps
const float QUIET_LEVEL = 1e-4f;            // of full scale, after the gate; or
const float QUIET_REL = 5.6e-4f;            // 65 dB under the note's loudest: a tail no one hears

float clip1(float x) { return x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x; }

// macro's low-pass gate (mi/plaits/dsp/fx/low_pass_gate.h on stmlib's Svf, q 0.4): the same
// sums with the state in locals through the loop (as members, each store reloaded them), and
// the clip to full scale in the same loop.
struct Gate {
    float prev_gain, s1, s2;
    void init() { prev_gain = s1 = s2 = 0; }
    void process(float gain, float f, float hf_bleed, float *buf, size_t n)
    {
        const float pi3 = 3.14159265358979f * 3.14159265358979f * 3.14159265358979f;
        const float g = f * (3.14159265358979f + 3.736e-01f * pi3 * f * f);   // FREQUENCY_DIRTY
        const float r = 1.0f / 0.4f, h = 1.0f / (1.0f + r * g + g * g), rg = r + g;
        const float dg = (gain - prev_gain) / float(n);
        float gv = prev_gain, a = s1, b = s2;
        for (size_t i = 0; i < n; i++) {
            gv += dg;
            const float s = buf[i] * gv;
            const float hp = (s - rg * a - b) * h;
            const float bp = g * hp + a;
            a = g * hp + bp;
            const float lp = g * bp + b;
            b = g * bp + lp;
            buf[i] = clip1(lp + (s - lp) * hf_bleed);
        }
        prev_gain = gain, s1 = a, s2 = b;
    }
};

// What a gate does to one channel of one voice in a sub-block, gathered so two gates run in
// one loop: one gate's sums depend each on the last, so alone the chip mostly waits; two in
// step fill each other's waits (74 cycles a sample a voice alone, 35 now; four overflow the
// registers; GCC interleaves them only scheduled before register allocation, with pressure:
// as an attribute, as the models' own loops do worse with it). No compares in
// the loop: the clip is (|u + 1| - |u - 1|) / 2 and the sleep is told by the energy, as the
// chip's few predicate registers made each compare wait for the last.
struct Lane {
    Gate *gate;
    const float *in;
    float gain, hf, w;                      // the gain to reach, the bleed, the mix's weight
    float a11, a12, b1, a21, a22, b2, c1, c2, d;  // the filter as state-space (lane_set)
    float *peak;                            // the voice's energy, for its sleep
};

static void lane_set(Lane &l, Gate *gate, const float *in, float gain, float f, float hf, float w, float *peak)
{
    const float pi = 3.14159265358979f, pi3 = pi * pi * pi;
    l.gate = gate, l.in = in, l.gain = gain, l.hf = hf, l.w = w, l.peak = peak;
    const float g = f * (pi + 3.736e-01f * pi3 * f * f);   // stmlib's tan, FREQUENCY_DIRTY
    const float r = 1.0f / 0.4f, h = 1.0f / (1.0f + r * g + g * g), rgh = (r + g) * h;
    // stmlib's Svf, hp = (s - (r + g) a - b) h, bp = g hp + a, a' = g hp + bp, lp = g bp + b,
    // b' = g bp + lp, written as a' = a11 a + a12 b + b1 s, b' = a21 a + a22 b + b2 s,
    // lp = c1 a + c2 b + d s: a multiply and two adds from one sample to the next (28 cycles
    // of waiting through hp and bp before)
    l.a11 = 1 - 2 * g * rgh, l.a12 = -2 * g * h, l.b1 = 2 * g * h;
    l.a21 = 2 * g - 2 * g * g * rgh, l.a22 = 1 - 2 * g * g * h, l.b2 = 2 * g * g * h;
    l.c1 = g - g * g * rgh, l.c2 = 1 - g * g * h, l.d = g * g * h;
}

#define POLY_LANE_IN(j) Gate &G##j = *L[j].gate; float gv##j = G##j.prev_gain, a##j = G##j.s1, b##j = G##j.s2, \
    dg##j = (L[j].gain - gv##j) * inv_n, hf##j = L[j].hf, w##j = L[j].w, pk##j = 0, \
    a11##j = L[j].a11, a12##j = L[j].a12, b1##j = L[j].b1, a21##j = L[j].a21, a22##j = L[j].a22, \
    b2##j = L[j].b2, c1##j = L[j].c1, c2##j = L[j].c2, d##j = L[j].d;
#define POLY_LANE_STEP(j, x) float y##j; { gv##j += dg##j; const float s = (x) * gv##j; \
    const float lp = c1##j * a##j + c2##j * b##j + d##j * s, na = a11##j * a##j + a12##j * b##j + b1##j * s; \
    b##j = a21##j * a##j + a22##j * b##j + b2##j * s, a##j = na; \
    const float u = lp + (s - lp) * hf##j; y##j = 0.5f * (fabsf(u + 1.0f) - fabsf(u - 1.0f)); pk##j += y##j * y##j; }
#define POLY_LANE_OUT(j) G##j.prev_gain = L[j].gain, G##j.s1 = a##j, G##j.s2 = b##j, *L[j].peak += pk##j;

static void __attribute__((noinline, optimize("schedule-insns", "sched-pressure"))) lanes2(const Lane *L, float *__restrict mix, const float *__restrict i0,
    const float *__restrict i1, unsigned n)
{
    const float inv_n = 1.0f / float(n);
    POLY_LANE_IN(0) POLY_LANE_IN(1)
    for (unsigned k = 0; k < n; k++) {
        POLY_LANE_STEP(0, i0[k]) POLY_LANE_STEP(1, i1[k])
        mix[k] += y0 * w0 + y1 * w1;
    }
    POLY_LANE_OUT(0) POLY_LANE_OUT(1)
}

static void __attribute__((noinline, optimize("schedule-insns", "sched-pressure"))) lanes1(const Lane *L, float *__restrict mix, const float *__restrict i0, unsigned n)
{
    const float inv_n = 1.0f / float(n);
    POLY_LANE_IN(0)
    for (unsigned k = 0; k < n; k++) {
        POLY_LANE_STEP(0, i0[k])
        mix[k] += y0 * w0;
    }
    POLY_LANE_OUT(0)
}


// A voice that bypasses the gate (its model makes its own envelope: mallet, pluck, speech) is
// held back to the end of the sub-block, so two voices' limiters run in one loop: the limiter's
// peak follows each sample from the last (a subtract, a compare, a multiply, an add), so one
// voice alone mostly waits (2026-11-10: the limiter was 10k cycles of mallet's 60k, four notes).
// Each voice's sums, and the mix's order, are as before: bypassed voices mixed before the gates.
struct Byp {
    stmlib::Limiter *lim;                   // 0: none (a gain of 0 or more)
    float pre, g, w;                        // the limiter's gain, the level, the mix's weight
    float *buf, *peak;
};

// one: as stmlib's Limiter::Process, then into the mix, clipped
static void byp1(const Byp &e, float *__restrict mix, unsigned n)
{
    if (e.lim)
        e.lim->Process(e.pre, e.buf, n);
    const float *__restrict x = e.buf;      // (in locals: through e, each store to mix reloaded them)
    const float g = e.g, w = e.w;
    float pk = *e.peak;
    for (unsigned i = 0; i < n; i++) {
        const float y = clip1(x[i] * g);
        mix[i] += y * w;
        pk += y * y;
    }
    *e.peak = pk;
}

// the limiter's gain on n frames (Limiter::Process's second half; n <= SUB, its one chunk)
static inline void byp_gain(float *__restrict x, const float *__restrict k, bool over, unsigned n)
{
    if (over)
        for (unsigned i = 0; i < n; i++)
            x[i] = x[i] * (k[i] <= 1.0f ? 1.0f : 1.0f / k[i]) * 0.8f;
    else
        for (unsigned i = 0; i < n; i++)
            x[i] = x[i] * 0.8f;             // (the gain 1)
}

// two voices' (both limited, not the same voice: its energy is summed in order), in step
static void __attribute__((noinline)) byp2(const Byp &A, const Byp &B, float *__restrict mix, unsigned n)
{
    float *__restrict xa = A.buf, *__restrict xb = B.buf;
    float ka[SUB], kb[SUB];
    float pa = A.lim->peak_state(), pb = B.lim->peak_state();
    const float qa = A.pre, qb = B.pre;
    bool oa = false, ob = false;
    for (unsigned i = 0; i < n; i++) {
        const float sa = xa[i] * qa, sb = xb[i] * qb;
        xa[i] = sa, xb[i] = sb;
        SLOPE(pa, fabsf(sa), 0.05f, 0.00002f);
        SLOPE(pb, fabsf(sb), 0.05f, 0.00002f);
        ka[i] = pa, kb[i] = pb;
        oa |= pa > 1.0f, ob |= pb > 1.0f;
    }
    A.lim->peak_state() = pa, B.lim->peak_state() = pb;
    byp_gain(xa, ka, oa, n);
    byp_gain(xb, kb, ob, n);
    float pka = *A.peak, pkb = *B.peak;
    const float ga = A.g, gb = B.g, wa = A.w, wb = B.w;
    for (unsigned i = 0; i < n; i++) {
        const float ya = clip1(xa[i] * ga), yb = clip1(xb[i] * gb);
        mix[i] += ya * wa;
        mix[i] += yb * wb;
        pka += ya * ya, pkb += yb * yb;
    }
    *A.peak = pka, *B.peak = pkb;
}

struct Voice {
    POLY_ENGINE engine;
    plaits::LPGEnvelope lpg_env;
    plaits::DecayEnvelope decay;
    Gate lpg[2];                            // out, aux: a gate and a limiter each, as macro's
    stmlib::Limiter limiter[2];
    float note, pitch, prev_bend, vel;      // the key's note; where the glide has it
    float bend, press, timbre;              // the note's own expression (MPE, poly aftertouch)
    unsigned age, quiet;
    float peak;                             // the sub-block's energy after the gate (a sum of squares)
    float top;                              // the note's loudest sub-block, a frame's energy
    bool gate, rising, awake;
    bool ramping;                           // attack or sustain set: the gate's own rise
    float ramp;                             // where it is, 0-1
    uint8_t key;
    char ram[POLY_RAM];
    float out[SUB], aux[SUB];
};

struct State {
    const mod_host *host;
    float p[NP];
    float bend, press, timbre;              // the channel's expression
    unsigned clock;                         // note-ons counted: a voice's age
    uint8_t held[16];                       // voices 1: the keys held, the last played last
    unsigned nheld;
    uint8_t last_key;                       // the last note played (glide starts there), 255 none
    Voice v[NV];

    void init(const mod_host *h)
    {
        host = h;
        stmlib::Random::Seed(mod_seed(h));
        for (int i = 0; i < NP; i++)
            p[i] = params[i].def;
        bend = press = timbre = 0;
        clock = 0, nheld = 0, last_key = 255;
        for (int i = 0; i < NV; i++) {
            Voice &x = v[i];
            new (&x.engine) POLY_ENGINE();  // the vtable pointer (no constructors run here)
            stmlib::BufferAllocator allocator(x.ram, sizeof x.ram);
            x.engine.Init(&allocator);
            x.engine.LoadUserData(0);
            x.engine.Reset();
            POLY_POST(x.engine.post_processing_settings);  // as macro's Voice registers it
            x.lpg_env.Init(), x.decay.Init();
            x.lpg[0].init(), x.lpg[1].init(), x.limiter[0].Init(), x.limiter[1].Init();
            x.note = x.pitch = 60, x.prev_bend = 0, x.vel = 0, x.bend = x.press = x.timbre = 0;
            x.age = 0, x.quiet = 0, x.peak = 0, x.top = 0, x.gate = x.rising = x.awake = false, x.key = 255;
            x.ramping = false, x.ramp = 0;
        }
#ifdef POLY_INIT_HOOK
        POLY_INIT_HOOK(v, NV);              // (speech: one word bank for all its voices)
#endif
    }
    int voices() const { int n = (int)(p[P_VOICES] + 0.5f); return n < 1 ? 1 : n > NV ? NV : n; }

    // The same key again takes its voice; else a sleeping one, a released one, the oldest.
    Voice &pick(unsigned key)
    {
        int n = voices(), best = 0;
        unsigned best_rank = 0;
        for (int i = 0; i < n; i++)
            if (v[i].key == key && (v[i].gate || v[i].awake))
                return v[i];
        for (int i = 0; i < n; i++) {
            unsigned rank = (!v[i].awake ? 2u << 30 : !v[i].gate ? 1u << 30 : 0) + (clock - v[i].age);
            if (rank > best_rank)
                best_rank = rank, best = i;
        }
        return v[best];
    }
    // the held keys (voices 1) without key
    void unhold(unsigned key)
    {
        unsigned j = 0;
        for (unsigned i = 0; i < nheld; i++)
            if (held[i] != key)
                held[j++] = held[i];
        nheld = j;
    }
    void note_on(unsigned key, unsigned vel)
    {
#ifdef POLY_DEAF                            // (measuring: the module with nothing sounding)
        return;
#endif
        const bool mono = voices() == 1;
        Voice &x = mono ? v[0] : pick(key);
        // voices 1, a key still held: legato, the note glides there without a new pluck
        const bool legato = mono && x.gate && nheld > 0;
        if (mono) {
            unhold(key);
            if (nheld == 16)
                unhold(held[0]);
            held[nheld++] = (uint8_t)key;
        } else
            nheld = 0;
        if (!x.awake)                       // from silence: from the last note played, so a
            x.pitch = p[P_GLIDE] > 0.0f && last_key < 128 ? (float)last_key : (float)key;  // glide
        last_key = (uint8_t)key;            // works on any voice, not on one still sounding only
        x.key = (uint8_t)key, x.note = (float)key, x.vel = vel / 127.0f;
        x.gate = x.awake = true, x.quiet = 0;
        if (!legato) {
            x.top = 0;
            x.bend = x.press = x.timbre = 0;
            x.age = ++clock, x.rising = true;
        }
    }
    void note_off(unsigned key)
    {
        if (voices() == 1 && nheld) {
            unhold(key);
            Voice &x = v[0];
            if (x.key == key && x.gate) {
                if (nheld)                      // back to the last key still held, legato
                    x.key = held[nheld - 1], x.note = (float)x.key;
                else
                    x.gate = false;
            }
            return;
        }
        for (int i = 0; i < NV; i++)
            if (v[i].key == key && v[i].gate)
                v[i].gate = false;
    }

    // One voice's frames, as macro's Voice::Render with the trigger patched (each note plucks
    // the gate) and nothing else patched: the decay envelope on the note, timbre and morph.
    void voice(Voice &x, float *mix, unsigned n)
    {
        plaits::EngineParameters ep;
        voice_pre(x, ep, n);
        bool enveloped = x.engine.post_processing_settings.already_enveloped;
#ifdef POLY_PROBE
        uint32_t t0 = POLY_T();
        x.engine.Render(ep, x.out, x.aux, n, &enveloped);
        poly_pr[0] += POLY_T() - t0;
#elif defined(POLY_EMPTY)                   // (measuring: the frame alone, a quiet saw)
        for (unsigned i = 0; i < n; i++) x.out[i] = 0.1f * (float)(i & 7), x.aux[i] = 0;
#else
        x.engine.Render(ep, x.out, x.aux, n, &enveloped);
#endif
        voice_post(x, ep, enveloped, n);
    }
#ifdef POLY_PAIRS
    // Two voices' blocks, the engine running both at once (POLY_ENGINE::Render2: pluck's two
    // strings in one loop); each voice's steps before and after as voice()'s, in its order
    void voice2(Voice &x, Voice &y, unsigned n)
    {
        plaits::EngineParameters ex, ey;
        voice_pre(x, ex, n);
        voice_pre(y, ey, n);
#ifdef POLY_PROBE
        uint32_t t0 = POLY_T();
#endif
        POLY_ENGINE::Render2(x.engine, ex, x.out, x.aux, y.engine, ey, y.out, y.aux, n);
#ifdef POLY_PROBE
        poly_pr[0] += POLY_T() - t0;
#endif
        voice_post(x, ex, x.engine.post_processing_settings.already_enveloped, n);
        voice_post(y, ey, y.engine.post_processing_settings.already_enveloped, n);
    }
#endif
    // A voice's settings for its engine this sub-block (and its decay envelope's step)
    void voice_pre(Voice &x, plaits::EngineParameters &ep, unsigned n)
    {
        const float decay_p = p[P_DECAY] / 100.0f, hf = p[P_COLOUR] / 100.0f;
        const float short_decay = (200.0f * plaits::kBlockSize) / plaits::kSampleRate *
                                  stmlib::SemitonesToRatio(-96.0f * decay_p);
        float env_amp = 1.0f, env_amp_timbre = 1.0f;
        float harmonics = p[P_HARMONICS] / 100.0f;

        if (x.rising) {
            x.lpg_env.Trigger(), x.decay.Trigger();
            x.rising = false;
            x.ramping = true, x.ramp = x.lpg_env.gain();    // (from where it is: no click on a retrigger)
            ep.trigger = plaits::TRIGGER_RISING_EDGE | plaits::TRIGGER_HIGH;
        } else
            ep.trigger = x.gate ? plaits::TRIGGER_HIGH : plaits::TRIGGER_LOW;
        x.decay.Process(short_decay * 2.0f, n);
#ifdef POLY_HOOK
        POLY_HOOK(x.engine, harmonics, p[P_FM_ENV] / 100.0f, p[P_TIMBRE_ENV] / 100.0f,
                  p[P_MORPH_ENV] / 100.0f, &env_amp, &env_amp_timbre);
#endif
        float b = bend + x.bend, pr = press + x.press, tb = timbre + x.timbre;
        pr = pr > 1 ? 1 : pr, tb = tb > 1 ? 1 : tb;
        float timbre_p = p[P_TIMBRE] / 100.0f, morph_p = p[P_MORPH] / 100.0f;
        timbre_p += tb * (1.0f - timbre_p), morph_p += pr * (1.0f - morph_p);
        float d = x.decay.value();
        // glide: 5 ms to 1.3 s (a constant of time, the knob's 0-100 % on a log scale)
        const float gl = p[P_GLIDE];
        if (gl > 0.0f) {                    // (1 - e^-k as k / (1 + k): k is a tenth at most;
            const float k = float(n) / (0.005f * MOD_RATE * stmlib::SemitonesToRatio(gl * 0.96f));
            x.pitch += (x.note - x.pitch) * (k / (1.0f + k));   // libm's expf won't link here)
        } else
            x.pitch = x.note;
        ep.note = modulate(x.pitch + (b + x.prev_bend) * 0.5f, p[P_FM_ENV] / 100.0f,
                           env_amp * d * d * 48.0f, -119.0f, 120.0f);
        x.prev_bend = b;
        ep.timbre = modulate(timbre_p, p[P_TIMBRE_ENV] / 100.0f, env_amp_timbre * d, 0, 1);
        ep.morph = modulate(morph_p, p[P_MORPH_ENV] / 100.0f, env_amp * d, 0, 1);
        ep.harmonics = harmonics;
#ifdef POLY_ACCENT_FIXED                    // (speech: its accent is only more level, on the level's)
        ep.accent = 0.8f;
#else
        ep.accent = fminf(x.vel * (0.8f * 127.0f / 100.0f), 1.0f);  // velocity: the strike's force
#endif                                      // where a model has one; 100 gives macro's 0.8
                                            // (modal, string: harder is brighter)
        const float aux = p[P_AUX] / 100.0f;
        ep.aux_unused = !(aux > 0.0f);
#ifdef POLY_X_SET
        POLY_X_SET(x.engine, &p[P_X0]);     // (mallet: its bow)
#endif
    }
    // After the engine: the gate's envelope, the voice into the mix (or the lanes)
    void voice_post(Voice &x, const plaits::EngineParameters &ep, bool enveloped, unsigned n)
    {
        const float decay_p = p[P_DECAY] / 100.0f, hf = p[P_COLOUR] / 100.0f;
        const float short_decay = (200.0f * plaits::kBlockSize) / plaits::kSampleRate *
                                  stmlib::SemitonesToRatio(-96.0f * decay_p);
        const float aux = p[P_AUX] / 100.0f;
        const plaits::PostProcessingSettings &pp = x.engine.post_processing_settings;
        if (!enveloped) {
            const float decay_tail = (20.0f * plaits::kBlockSize) / plaits::kSampleRate *
                                     stmlib::SemitonesToRatio(-72.0f * decay_p + 12.0f * hf) - short_decay;
            const float attack = plaits::NoteToFrequency(ep.note) * float(plaits::kBlockSize) * 2.0f;
            const float at = p[P_ATTACK], su = p[P_SUSTAIN] / 100.0f;
            if (!(at > 0.0f) && !(su > 0.0f))
                x.lpg_env.ProcessPing(attack, short_decay, decay_tail, hf, n);  // macro's, as it was
            else {
                float rate = attack * float(n) / float(plaits::kBlockSize);    // the ping's rise
                if (at > 0.0f)
                    rate = fminf(rate, float(n) / (at * 0.001f * MOD_RATE));
                if (x.ramping && x.gate) {
                    x.ramp += rate;
                    if (x.ramp >= 1.0f)
                        x.ramp = 1.0f, x.ramping = false;
                } else
                    x.ramping = false;      // let go while rising: the release from there
                x.lpg_env.ProcessLP(x.ramping ? x.ramp : x.gate ? su : 0.0f, short_decay, decay_tail, hf, n);
            }
        } else
            x.lpg_env.Init();
        x.peak = 0;
        lane(x, 0, pp.out_gain, enveloped, x.out, n, aux > 0.0f ? 1.0f - aux : 1.0f);
        if (aux > 0.0f)
            lane(x, 1, pp.aux_gain, enveloped, x.aux, n, aux);
    }
    static float modulate(float base, float amount, float envelope, float lo, float hi)
    {
        amount *= fmaxf(fabsf(amount) - 0.05f, 0.05f) * 1.05f;  // as macro's ApplyModulations
        float x = base + amount * envelope;
        return x < lo ? lo : x > hi ? hi : x;
    }
    // macro's ChannelPostProcessor in float: the gain (a limiter if negative), the gate, the
    // clip to full scale (its 16-bit output's), inverted as there. The gate is a lane, run in
    // render with three others; a gate bypassed (a model's own envelope) is mixed here.
    Lane lanes[2 * NV];
    int nlanes;
    Byp byps[2 * NV];
    int nbyps;
    void lane(Voice &x, int c, float gain, bool bypass, float *buf, unsigned n, float w)
    {
        // velocity on the level as the other engines have it: 100 (the panel's keys) as before,
        // 32 -9.9 dB, 127 +2.1; after the limiter, so a soft note isn't driven less into it
        const float g = (gain < 0.0f ? 1.0f : gain) * -1.0f * x.vel * (127.0f / 100.0f);
#ifdef POLY_NO_LIMIT
        stmlib::Limiter *lim = 0;
#else
        stmlib::Limiter *lim = gain < 0.0f ? &x.limiter[c] : 0;
#endif
        if (bypass) {                       // (limited and mixed in render, two at a time)
            Byp &e = byps[nbyps++];
            e.lim = lim, e.pre = -gain, e.g = g, e.w = w, e.buf = buf, e.peak = &x.peak;
            return;
        }
        if (lim)
            lim->Process(-gain, buf, n);
        lane_set(lanes[nlanes++], &x.lpg[c], buf, g * x.lpg_env.gain(), x.lpg_env.frequency(), x.lpg_env.hf_bleed(), w, &x.peak);
    }

    void render(float *l, float *r, unsigned n)
    {
        const float gain = p[P_VOLUME] / 100.0f * POLY_GAIN;
        const int nv = voices();
        for (unsigned k = 0, m; k < n; k += m) {
            float mix[SUB];
            m = n - k < SUB ? n - k : SUB;
            for (unsigned i = 0; i < m; i++)
                mix[i] = 0;
#ifdef POLY_PROBE
            uint32_t t0 = POLY_T();
#endif
            nlanes = 0, nbyps = 0;
#ifdef POLY_PAIRS
            int a = -1;                     // the awake ones two at a time, in order
            for (int j = 0; j < nv; j++)
                if (v[j].awake) {
                    if (a < 0)
                        a = j;
                    else
                        voice2(v[a], v[j], m), a = -1;
                }
            if (a >= 0)
                voice(v[a], mix, m);
#else
            for (int j = 0; j < nv; j++)
                if (v[j].awake)
                    voice(v[j], mix, m);
#endif
#ifdef POLY_PROBE
            uint32_t t1 = POLY_T();
#endif
            int b = 0;                      // the bypassed voices first, as they always mixed
            for (; b + 2 <= nbyps; b += 2)
#ifdef POLY_BYP_ONE                        // (measuring: one at a time, as before)
                if (0)
#else
                if (byps[b].lim && byps[b + 1].lim && byps[b].peak != byps[b + 1].peak)
#endif
                    byp2(byps[b], byps[b + 1], mix, m);
                else
                    byp1(byps[b], mix, m), byp1(byps[b + 1], mix, m);
            if (b < nbyps)
                byp1(byps[b], mix, m);
            int j = 0;
            for (; j + 2 <= nlanes; j += 2)     // two at a time: four overflow the registers
                lanes2(lanes + j, mix, lanes[j].in, lanes[j + 1].in, m);
            if (j < nlanes)
                lanes1(lanes + j, mix, lanes[j].in, m);
#ifdef POLY_PROBE
            poly_pr[2] += POLY_T() - t1;
            poly_pr[1] += POLY_T() - t0;
#endif
            // asleep once quiet for a while, held or not: the gate plucks, so a held note dies too
            for (int j = 0; j < nv; j++)
                if (v[j].awake) {
                    Voice &x = v[j];
                    float e = x.peak / m;
                    x.top = e > x.top ? e : x.top;
                    x.quiet = e < QUIET_LEVEL * QUIET_LEVEL || e < x.top * (QUIET_REL * QUIET_REL) ? x.quiet + m : 0;
                    if (x.quiet >= QUIET && !x.rising)
                        x.awake = false;
                }
            for (unsigned i = 0; i < m; i++)
                l[k + i] = r[k + i] = mix[i] * gain;
        }
        for (int j = nv; j < NV; j++)       // fewer voices: the ones above stop
            v[j].awake = v[j].gate = false;
#ifdef POLY_PROBE
        poly_pr[3]++;
#endif
    }
};

int create(void *mem, const mod_host *host) { static_cast<State *>(mem)->init(host); return 1; }
void set_param(void *mem, unsigned i, float x)
{
    if (i < NP)
        static_cast<State *>(mem)->p[i] = x;
#ifdef POLY_PARAM_HOOK
    if (i < NP)
        POLY_PARAM_HOOK(static_cast<State *>(mem), i, x);  // (speech: its word bank, now)
#endif
}
void note_on(void *mem, unsigned n, unsigned v) { static_cast<State *>(mem)->note_on(n, v); }
void note_off(void *mem, unsigned n) { static_cast<State *>(mem)->note_off(n); }
void render(void *mem, float *l, float *r, unsigned n) { static_cast<State *>(mem)->render(l, r, n); }
void expr(void *mem, int note, unsigned kind, float value)
{
    State *s = static_cast<State *>(mem);
    float *b = &s->bend, *p = &s->press, *t = &s->timbre;
    if (note >= 0) {                        // the note's voice, if it still sounds
        int i;
        for (i = 0; i < NV && !(s->v[i].key == note && s->v[i].gate); i++)
            ;
        if (i == NV)
            return;
        b = &s->v[i].bend, p = &s->v[i].press, t = &s->v[i].timbre;
    }
    if (kind == MOD_X_BEND)
        *b = value;
    else if (kind == MOD_X_PRESSURE)
        *p = value;
    else if (kind == MOD_X_TIMBRE)
        *t = value;
}
void cc(void *mem, unsigned c, unsigned v)
{
    int i = c == 1 ? P_TIMBRE : c == 71 ? P_MORPH : -1;    // mod wheel, resonance (CC 74: timbre, expr)
    if (i >= 0)
        set_param(mem, i, v * 100.0f / 127.0f);
}

} // namespace

extern "C" __attribute__((weak)) void __cxa_pure_virtual() { for (;;); }  // weak: beside macro on the host

#ifdef POLY_PROBE
static const char *label(unsigned i, float)  // engines, the rest: cycles a block (on harmonics,
{                                           // the first page's: the lab reads the page shown)
    static char buf[24];
    static uint32_t shown[3];
    if (i != P_HARMONICS && i != P_TIMBRE)  // harmonics: engines, the rest; timbre: gates and mix
        return 0;
    if (poly_pr[3] >= 256)
        shown[0] = poly_pr[0] / poly_pr[3], shown[1] = (poly_pr[1] - poly_pr[0]) / poly_pr[3],
#ifdef POLY_PROBE_X                         // a model's own number in place of the gates'
        shown[2] = POLY_PROBE_X / poly_pr[3], POLY_PROBE_X = 0,
#else
        shown[2] = poly_pr[2] / poly_pr[3],
#endif
        memset(poly_pr, 0, sizeof poly_pr);
    unsigned k = 0;
    for (int j = i == P_TIMBRE ? 2 : 0; j < (i == P_TIMBRE ? 3 : 2); j++) {
        char t[10]; int m = 0; uint32_t d = shown[j];
        do t[m++] = (char)('0' + d % 10), d /= 10; while (d);
        while (m) buf[k++] = t[--m];
        buf[k++] = j == 0 ? ' ' : 0;
    }
    return buf;
}
#else
#define label 0
#endif

#ifdef POLY_X_PAGE_SOUND                    // an engine's own, where aux would be
#define POLY_PAGE_AUX POLY_X_PAGE_SOUND
#elif defined POLY_NO_AUX
#define POLY_PAGE_AUX MOD_PAGE_NONE
#else
#define POLY_PAGE_AUX P_AUX
#endif
#ifndef POLY_X_PAGE_OUT                     // an engine's own, on the out page's free place
#define POLY_X_PAGE_OUT MOD_PAGE_NONE
#endif
static const uint8_t page_map[4 * 4] = {
#if POLY_ENVELOPED && defined POLY_NO_AUX && !defined POLY_X_PAGE_SOUND
    // no gate and no aux (pluck): the env's length on page 1's free knob, a stage knob (the
    // review, 2026-11-11: page 1 is the four turned on stage)
    P_HARMONICS, P_TIMBRE, P_MORPH, P_DECAY,
    P_FM_ENV, P_TIMBRE_ENV, P_MORPH_ENV, MOD_PAGE_NONE,
    P_VOICES, P_GLIDE, POLY_X_PAGE_OUT, MOD_PAGE_NONE,
#elif POLY_ENVELOPED                        // no gate: the env's length leads its page
    P_HARMONICS, P_TIMBRE, P_MORPH, POLY_PAGE_AUX,
    P_DECAY, P_FM_ENV, P_TIMBRE_ENV, P_MORPH_ENV,
    P_VOICES, P_GLIDE, POLY_X_PAGE_OUT, MOD_PAGE_NONE,
#else
    P_HARMONICS, P_TIMBRE, P_MORPH, P_DECAY,
    P_ATTACK, P_SUSTAIN, P_COLOUR, MOD_PAGE_NONE,
    P_FM_ENV, P_TIMBRE_ENV, P_MORPH_ENV, MOD_PAGE_NONE,
    POLY_PAGE_AUX, P_VOICES, P_GLIDE, MOD_PAGE_NONE,
#endif
};
#if POLY_ENVELOPED
#define POLY_NPAGES 3
static const char *const page_names[3] = { "play", "env", "voice" };
#else
#define POLY_NPAGES 4
static const char *const page_names[4] = { "play", "env", "motion", "voice" };
#endif

extern "C" const mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, POLY_NAME, "after Emilie Gillet", "MIT",
    sizeof(State), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    cc, 0, 0, label, 0,
    POLY_DESC,
    expr,
    0, 0,
    POLY_NPAGES, page_map, page_names,
    0, 0, 0,
    0,
};
