// drums: a drum kit engine module (msdk/module.h), the analogue-modelled and synthetic drums
// of Emilie Gillet's MIT code for a Eurorack macro oscillator (the vendored copy in
// modules/macro/mi; see README.md). Each note is a drum by its place in the octave, as the
// General MIDI kit is from C2 (36) up, in every octave:
//
//   C kick       C# rim       D snare      D# clap      E snare 2    F low tom
//   F# hat       G mid tom    G# pedal hat A high tom   A# open hat  B top tom
//
// The three hats are one hat, so each chokes the others. Velocity is the level and the
// accent (which changes the drum's character as on the original). A drum
// sounds out whatever the note-off; one that has been quiet for 4 s is not rendered.
// SPDX-License-Identifier: MIT
#include <new>
#include <string.h>
#include "module.h"
#include "stmlib/utils/random.h"
#include "plaits/dsp/drums/analog_bass_drum.h"
#include "plaits/dsp/drums/analog_snare_drum.h"
#include "plaits/dsp/drums/hi_hat.h"
#include "synth_snare.h"                  // plaits' synthetic snare, its loop branch-free

namespace {

enum { P_KICK_TUNE, P_KICK_DECAY, P_KICK_TONE, P_PUNCH, P_SNARE_TUNE, P_SNARE_DECAY, P_SNAPPY,
       P_TOM_TUNE, P_HAT_TUNE, P_HAT_DECAY, P_HAT_TONE, P_VOLUME, NP };

const mod_param params[NP] = {
    { "kick tune",   "Hz", 30, 120, 50,   MOD_EXP },
    { "kick decay",  "%",  0, 100, 50,    MOD_LIN },
    { "kick tone",   "%",  0, 100, 40,    MOD_LIN },
    { "punch",       "%",  0, 100, 30,    MOD_LIN },
    { "snare tune",  "Hz", 100, 400, 200, MOD_EXP },
    { "snare decay", "%",  0, 100, 40,    MOD_LIN },
    { "snappy",      "%",  0, 100, 60,    MOD_LIN },
    { "tom tune",    "Hz", 60, 240, 100,  MOD_EXP },
    { "hat tune",    "Hz", 150, 1200, 400, MOD_EXP },
    { "hat decay",   "%",  0, 100, 60,    MOD_LIN },
    { "hat tone",    "%",  0, 100, 60,    MOD_LIN },
    { "volume",      "%",  0, 100, 70,    MOD_LIN },
};

enum { D_KICK, D_RIM, D_SNARE, D_CLAP, D_SNARE2, D_TOM1, D_HAT, D_TOM2, D_PEDAL, D_TOM3, D_OPEN, D_TOM4 };
// Each drum's level, as loud as the other engines' notes (tools/levels.py): the kick and
// snares near -24 LUFS, the rest of the kit a little under, as a kit is balanced.
const float kit_gain[] = { 1.41f, 1.41f, 1.26f, 0.79f, 1.26f, 1.41f, 1.41f, 1.41f, 1.41f, 1.0f };
enum { V_KICK, V_RIM, V_SNARE, V_CLAP, V_SNARE2, V_TOM1, V_TOM2, V_TOM3, V_TOM4, V_HAT, NV };

const int voice_of[12] = { V_KICK, V_RIM, V_SNARE, V_CLAP, V_SNARE2, V_TOM1, V_HAT, V_TOM2, V_HAT, V_TOM3, V_HAT, V_TOM4 };
const float pan[NV] = { 0.5f, 0.6f, 0.47f, 0.42f, 0.55f, 0.3f, 0.43f, 0.57f, 0.7f, 0.62f };  // 0 left .. 1 right
const float tom_ratio[4] = { 1.0f, 1.335f, 1.682f, 2.0f };
const unsigned QUIET = 4 * MOD_RATE;        // frames after a hit it is rendered at most;
const unsigned GONE = MOD_RATE / 10;        // before, once this long 50 dB under the hit's
#ifndef DRUMS_GONE_REL                       // (the user, 2026-11-13: -50 and -55 heard as -65 in the
#define DRUMS_GONE_REL 3.16e-3f              // blind round drum-tails-1; was 5.6e-4f, -65 dB;
#endif                                       // tools/scenarios/archive/drum_tails.sh)
const float GONE_REL = DRUMS_GONE_REL;      // loudest (a slow kick's zero crossings: 0.1 s)

struct State {
    float p[NP];
    plaits::AnalogBassDrum kick, tom[4];
    plaits::AnalogSnareDrum snare;
    plaits::FastSyntheticSnareDrum rim, clap, snare2;
    plaits::HiHat<plaits::SquareNoise, plaits::SwingVCA, true, false> hat;
    unsigned left[NV];                      // frames until a drum is no longer rendered
    unsigned gone[NV];                      // frames it has been under GONE_REL of top
    float top[NV];                          // the hit's loudest block peak
    bool trig[NV];
    float accent[NV];
    float hat_gain;                         // and its level: the open hat is the kit's loudest
    float hat_decay;                        // for the hit that is sounding (closed, pedal, open)
    float temp[2][MOD_BLOCK], out[MOD_BLOCK];

    void init()
    {
        for (int i = 0; i < NP; i++)
            p[i] = params[i].def;
        kick.Init(), snare.Init(), rim.Init(), clap.Init(), snare2.Init(), hat.Init();
        for (int i = 0; i < 4; i++)
            tom[i].Init();
        hat_decay = 0.5f, hat_gain = 1.0f;
    }

    // one drum's block into out (n frames)
    void render(int v, unsigned n)
    {
        const float r = 1.0f / MOD_RATE;
        float a = accent[v], h = p[P_PUNCH] / 100.0f;
        float attack = h * 4.0f < 1.0f ? h * 4.0f : 1.0f, self = h * 4.0f - 1.0f;
        self = self < 0 ? 0 : self > 1 ? 1 : self;
        switch (v) {
        case V_KICK:
            kick.Render(false, trig[v], a, p[P_KICK_TUNE] * r, p[P_KICK_TONE] / 100.0f,
                        p[P_KICK_DECAY] / 100.0f, attack, self, out, n);
            break;
        case V_TOM1: case V_TOM2: case V_TOM3: case V_TOM4:
            tom[v - V_TOM1].Render(false, trig[v], a, p[P_TOM_TUNE] * tom_ratio[v - V_TOM1] * r, 0.55f,
                                   0.45f, 0.2f, 0.1f, out, n);
            break;
        case V_SNARE:
            snare.Render(false, trig[v], a, p[P_SNARE_TUNE] * r, 0.5f, p[P_SNARE_DECAY] / 100.0f,
                         p[P_SNAPPY] / 100.0f, out, n);
            break;
        case V_SNARE2:
            snare2.Render(false, trig[v], a, p[P_SNARE_TUNE] * r, 0.3f, p[P_SNARE_DECAY] / 100.0f,
                          p[P_SNAPPY] / 100.0f, out, n);
            break;
        case V_RIM:                         // short and high, little noise
            rim.Render(false, trig[v], a, 480.0f * r, 0.15f, 0.05f, 0.15f, out, n);
            break;
        case V_CLAP:                        // nearly all noise, a little longer
            clap.Render(false, trig[v], a, 900.0f * r, 0.0f, 0.3f, 1.0f, out, n);
            break;
        case V_HAT:
            hat.Render(false, trig[v], a, p[P_HAT_TUNE] * r, p[P_HAT_TONE] / 100.0f, hat_decay, 0.4f,
                       temp[0], temp[1], out, n);
            break;
        }
        trig[v] = false;
    }
};

void set_param(void *mem, unsigned i, float v)
{
    if (i < NP)
        static_cast<State *>(mem)->p[i] = v;
}

int create(void *mem, const mod_host *host)
{
    stmlib::Random::Seed(mod_seed(host));   // one state, shared by the module's instances
    State *s = new (mem) State;
    memset(s->left, 0, sizeof s->left);
    memset(s->trig, 0, sizeof s->trig);
    s->init();
    return 1;
}

void note_on(void *mem, unsigned note, unsigned velocity)
{
    State *s = static_cast<State *>(mem);
    int d = (int)(note % 12), v = voice_of[d];
    if (!velocity)
        return;
    if (v == V_HAT) {                       // closed, pedal (shorter) or open, from the hat decay
        float hd = s->p[P_HAT_DECAY] / 100.0f;
        s->hat_decay = d == D_OPEN ? 0.5f + 0.5f * hd : d == D_PEDAL ? 0.1f * hd : 0.15f + 0.25f * hd;
        s->hat_gain = d == D_OPEN ? 0.5f : d == D_PEDAL ? 1.41f : 1.0f;
    }
    s->trig[v] = true;
    s->accent[v] = (float)velocity / 127.0f;
    s->left[v] = QUIET, s->gone[v] = 0, s->top[v] = 0;
}

void note_off(void *mem, unsigned note)
{
    (void)mem, (void)note;                  // drums ring out
}

void render(void *mem, float *left, float *right, unsigned n)
{
    State *s = static_cast<State *>(mem);
    float vol = s->p[P_VOLUME] / 100.0f;
    memset(left, 0, n * sizeof *left);
    memset(right, 0, n * sizeof *right);
    if (n > MOD_BLOCK)
        n = MOD_BLOCK;
    for (int v = 0; v < NV; v++) {
        if (!s->left[v])
            continue;
        s->render(v, n);
        s->left[v] = s->left[v] > n ? s->left[v] - n : 0;
        float pk = 0;
        for (unsigned i = 0; i < n; i++) {
            float a = s->out[i] < 0 ? -s->out[i] : s->out[i];
            pk = a > pk ? a : pk;
        }
        s->top[v] = pk > s->top[v] ? pk : s->top[v];
        s->gone[v] = pk < s->top[v] * GONE_REL ? s->gone[v] + n : 0;
        if (s->gone[v] >= GONE)             // (the model's state is kept: a next hit starts as before)
            s->left[v] = 0;
        float g = vol * (0.2f + 0.8f * s->accent[v]) * 1.4f * kit_gain[v] * (v == V_HAT ? s->hat_gain : 1.0f), gl = g * (1.0f - pan[v]), gr = g * pan[v];
        for (unsigned i = 0; i < n; i++)
            left[i] += gl * s->out[i], right[i] += gr * s->out[i];
    }
}

}  // namespace

/* The pages: the four most playable first (PLAN 4.2), across the kit: the kick's length, the
 * snare's wires, the hats' length, the kick's pitch; then the rest by drum. */
static const uint8_t page_map[] = {
    1, 6, 9, 0,         /* kick decay, snappy, hat decay, kick tune */
    2, 3, 4, 5,         /* kick tone, punch, snare tune, snare decay */
    7, 8, 10, 11,       /* tom tune, hat tune, hat tone, volume */
};
static const char *const page_names[] = { "play", "kick+sn", "tom+hat" };

extern "C" const mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "drums", "ELZ_1 platform", "MIT",
    sizeof(State), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_ONESHOT, 0, 0, 0,
    "Drum kit: each note a drum by its place in the octave, as the General MIDI kit.",
    0,
    0, 0,
    3, page_map, page_names,
};
