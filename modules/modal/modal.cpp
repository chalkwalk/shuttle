// modal: a modal resonator engine module (msdk/module.h): struck bells, bars, plates and
// strings, from the 64-mode resonator of Emilie Gillet's MIT code for a Eurorack resonator
// (mi/, see README.md). Each note strikes a voice's resonator with a short exciter (from a
// click to a soft mallet of noise, brighter with brightness); the voice rings out by its
// damping, whatever the note-off. structure moves the partials from harmonic (a string)
// through bar-like stretching to bell-like inharmonicity; position is where it is struck
// (which partials sound); the odd partials go left and the even right, as the original's
// two outputs. 1-4 voices share the 64 modes (64, 32, 21, 16 each). Expression (abi 6):
// bend; pressure bows the resonator (noise into it while held, so a note sustains and
// swells); timbre brightens. bow: the keys bow it too (msdk/bow.h), with no pressure: held,
// a note swells in over the exciter's time and sustains; the strike fades as bow grows.
// SPDX-License-Identifier: MIT
#include <math.h>
#include <new>
#include <string.h>
#include "module.h"
#include "bank.h"
#include "bow.h"

namespace {

enum { P_STRUCTURE, P_BRIGHTNESS, P_DAMPING, P_POSITION, P_EXCITER, P_POLY, P_VOLUME, P_BOW, NP };

#ifndef MODAL_BOW_DEF                       // (a build to measure the bow by: tools/sweep.py)
#define MODAL_BOW_DEF 0
#endif

const mod_param params[NP] = {
    { "structure",  "%", 0, 100, 25, MOD_LIN },
    { "brightness", "%", 0, 100, 50, MOD_LIN },
    { "damping",    "%", 0, 100, 50, MOD_LIN },
    { "position",   "%", 0, 100, 70, MOD_LIN },
    { "exciter",    "%", 0, 100, 20, MOD_LIN },   // 0 a click .. 100 a soft mallet
    { "voices",     "",  1, 4, 2,    MOD_INT },
    { "volume",     "%", 0, 100, 70, MOD_LIN },
    { "bow",        "%", 0, 100, MODAL_BOW_DEF, MOD_LIN },   // 0 struck .. 100 bowed alone, while held
};
const float BOW_GAIN = 0.02f;                // the bow into the exciter at bow 100: held, a strike's level (+1-3 dB)

const int NV = 4;
const unsigned QUIET = MOD_RATE / 2;        // frames of near silence before a voice sleeps

// 2^x, about 1e-5 relative (no libm), as modules/fm4
float exp2_(float x)
{
    int i = (int)(x < 0 ? x - 1 : x);
    float f = x - (float)i, r = 1 + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    for (; i > 0; i--) r *= 2;
    for (; i < 0; i++) r *= 0.5f;
    return r;
}

// soft clip, as smooth as tanh at the join. No division: this chip has no divide instruction,
// and the limit runs on every sample of both channels (the Pade form cost 4 % of a block).
float limit(float x)
{
    const float a = 16.0f / 35.0f;          // slope 1 at 0
    float u = x * a;
    if (u >= 1.0f) return 1.0f;
    if (u <= -1.0f) return -1.0f;
    float w = u * u;
    return u * (2.1875f + w * (-2.1875f + w * (1.3125f - 0.3125f * w)));
}

struct Voice {
    modal::Bank bank;
    float freq, vel, lp;
    float bend, press, timbre;              // the note's own expression (MPE, poly aftertouch)
    unsigned note, burst, burst_len, quiet, age;
    float top;                              // the strike's loudest block peak
    float strike;                           // the strike's share (bow: less)
    struct bow bw;
    bool awake;
};

struct State {
    float p[NP];
    Voice v[NV];
    unsigned clock, next;
    uint32_t rng;
    float bend, press, timbre;              // the channel's: pitch bend (a ratio), pressure, timbre
    float in[MOD_BLOCK], odd[MOD_BLOCK], even[MOD_BLOCK];

    float noise()
    {
        rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
        return (float)(int32_t)rng * (1.0f / 2147483648.0f);
    }
};

int voices(const State *s)
{
    int n = (int)(s->p[P_POLY] + 0.5f);
    return n < 1 ? 1 : n > NV ? NV : n;
}

int create(void *mem, const mod_host *host)
{
    State *s = new (mem) State;
    for (int i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    for (int i = 0; i < NV; i++) {
        new (&s->v[i]) Voice;
        s->v[i].bank.Init();
        s->v[i].awake = false;
        s->v[i].burst = 0;
    }
    s->clock = s->next = 0;
    s->bend = 1, s->press = s->timbre = 0;
    s->rng = 0x2545F491u ^ mod_seed(host);
    if (!s->rng)
        s->rng = 1;
    return 1;
}

void set_param(void *mem, unsigned i, float x)
{
    if (i < NP)
        static_cast<State *>(mem)->p[i] = x;
}

void note_on(void *mem, unsigned note, unsigned vel)
{
    State *s = static_cast<State *>(mem);
    int n = voices(s), k, pick = 0;
    if (!vel)
        return;
    for (k = 0; k < n; k++)                 // a sleeping voice, else the oldest
        if (!s->v[k].awake || s->v[k].age < s->v[pick].age) {
            pick = k;
            if (!s->v[k].awake)
                break;
        }
    Voice &w = s->v[pick];
    w.freq = 440.0f * exp2_(((float)note - 69.0f) / 12.0f) / MOD_RATE;
    // A strike's energy falls with pitch: with no tilt, two octaves down is 15 dB quieter
    // (tools/levels.py). Evened out here, so a bass note and a bell sit together.
    w.vel = (float)vel / 127.0f * exp2_(((float)note - 60.0f) / 12.0f * (note < 60 ? -0.9f : -0.35f));
    w.burst_len = 1 + (unsigned)(s->p[P_EXCITER] / 100.0f * 0.02f * MOD_RATE);   // up to 20 ms
    w.strike = 1.0f - s->p[P_BOW] / 100.0f;
    if (s->p[P_BOW] > 0)                    // bowed while held: in over 30 ms (a click) .. 1.5 s
        bow_start(&w.bw, 0.03f + 1.5f * s->p[P_EXCITER] / 100.0f, MOD_RATE, s->rng ^ (uint32_t)pick * 0x9E3779B9u);
    else
        w.bw.held = 0, w.bw.level = 0;
    w.burst = w.burst_len;
    w.lp = 0;
    w.quiet = 0, w.top = 0;
    w.age = ++s->clock;
    w.awake = true;
    w.note = note;
    w.bend = 1, w.press = w.timbre = 0;
}

void note_off(void *mem, unsigned note)
{
    State *s = static_cast<State *>(mem);
    for (int k = 0; k < NV; k++)            // struck: it rings out (its own bowing ends)
        if (s->v[k].awake && s->v[k].note == note)
            s->v[k].press = 0, bow_stop(&s->v[k].bw);
}

void expr(void *mem, int note, unsigned kind, float value)
{
    State *s = static_cast<State *>(mem);
    for (int k = note < 0 ? -1 : 0; k < NV; k++) {
        float *b = k < 0 ? &s->bend : &s->v[k].bend, *p = k < 0 ? &s->press : &s->v[k].press;
        float *t = k < 0 ? &s->timbre : &s->v[k].timbre;
        if (k >= 0 && (!s->v[k].awake || s->v[k].note != (unsigned)note))
            continue;
        if (kind == MOD_X_BEND)
            *b = exp2_(value / 12.0f);
        else if (kind == MOD_X_PRESSURE)
            *p = value;
        else if (kind == MOD_X_TIMBRE)
            *t = value;
        if (k < 0)
            break;
    }
}

void render(void *mem, float *left, float *right, unsigned n)
{
    State *s = static_cast<State *>(mem);
    int nv = voices(s), modes = 64 / nv;
    float vol = s->p[P_VOLUME] / 100.0f * 1.5f, bright = s->p[P_BRIGHTNESS] / 100.0f;
    // Brightness and damping move the level by 37 dB between them. Two thirds evened out
    // (a quarter of a dB a % each): a long bright ring stays a little louder, as it should.
    vol *= exp2_((100.0f - s->p[P_BRIGHTNESS] - s->p[P_DAMPING]) * 0.25f / 6.02f);
    float k = 0.02f + 0.98f * bright * bright;          // the exciter's low-pass,
    float kgain = 1.0f / sqrtf(k);                      // its energy kept
    memset(left, 0, n * sizeof *left);
    memset(right, 0, n * sizeof *right);
    if (n > MOD_BLOCK)
        n = MOD_BLOCK;
    for (int j = 0; j < NV; j++) {
        Voice &w = s->v[j];
        if (!w.awake)
            continue;
        if (j >= nv) {                      // fewer voices now
            w.awake = false;
            continue;
        }
        float nk = w.burst_len > 48 ? sqrtf(48.0f / (float)w.burst_len) : 1.0f;   // the burst's energy kept
        float bow = w.press + s->press, tb = w.timbre + s->timbre;
        bow = bow > 1 ? 1 : bow, tb = tb > 1 ? 1 : tb;
        float br = bright + tb * (1.0f - bright);
        for (unsigned i = 0; i < n; i++) {  // the exciter: a click and a burst of noise, the bow's noise
            float x = bow > 0 ? bow * 0.025f * s->noise() : 0.0f;
            if (w.burst) {
                float t = (float)w.burst / (float)w.burst_len;          // 1 .. 0
                x = w.strike * ((w.burst == w.burst_len ? 1.0f : 0.0f) + s->noise() * t * t * 0.6f * nk);
                w.burst--;
            }
            s->in[i] = x;
        }
        bool bowing = bow_on(&w.bw);
        if (bowing)
            bow_run(&w.bw, s->in, n, BOW_GAIN * s->p[P_BOW] / 100.0f, MOD_RATE);
        for (unsigned i = 0; i < n; i++) {  // coloured by the exciter's low-pass
            w.lp += k * (s->in[i] - w.lp);
            s->in[i] = w.lp * kgain * w.vel * 2.0f;
        }
        w.bank.Process(s->in, s->odd, s->even, n, w.freq * s->bend * w.bend, s->p[P_STRUCTURE] / 100.0f * 0.995f, br,
                       s->p[P_DAMPING] / 100.0f, s->p[P_POSITION] / 100.0f * 0.999f, modes);
        float peak = 0;
        for (unsigned i = 0; i < n; i++) {
            float a = s->odd[i], b = s->even[i];
            if (!(a == a) || !(b == b)) {   // never NaN: start the voice again
                w.bank.Init();
                w.awake = false;
                break;
            }
            left[i] += vol * a, right[i] += vol * b;
            a = a < 0 ? -a : a, b = b < 0 ? -b : b;
            peak = a > peak ? a : b > peak ? b : peak;
        }
        w.top = peak > w.top ? peak : w.top;
        // asleep after half a second of near silence, or 65 dB under the strike's loudest
        if (!w.burst && bow <= 0 && !bowing && (peak < 1e-5f || peak < w.top * 5.6e-4f)) {
            w.quiet += n;
            if (w.quiet >= QUIET)
                w.awake = false, w.bank.Init();
        } else
            w.quiet = 0;
    }
    for (unsigned i = 0; i < n; i++)        // a soft limit: long rings pile up
        left[i] = limit(left[i]), right[i] = limit(right[i]);
}

}  // namespace

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play, voice */
static const uint8_t page_map[2 * 4] = {
    0, 1, 2, 3,   /* structure, brightness, damping, position */
    4, 7, 5, 6,   /* exciter, bow, voices, volume */
};
static const char *const page_names[2] = { "play", "voice" };

extern "C" const mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "modal", "ELZ_1 platform", "MIT",
    sizeof(State), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, 0, 0, 0, 0,
    "Modal resonator: struck or bowed bars, plates, strings and bells; bow: the keys bow it.",
    expr,
    0, 0,                                   /* pos, voices */
    2, page_map, page_names,
};
