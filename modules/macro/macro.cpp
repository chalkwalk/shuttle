// macro: a macro oscillator engine module (msdk/module.h): 24 synthesis models (virtual
// analogue, waveshaping, FM, grains, additive, wavetables, chords, speech, swarm, noise,
// particles, strings, modal, drums, six-op FM, chiptune...), from Emilie Gillet's MIT code
// for a Eurorack module (mi/, see README.md). Monophonic: the last note held plays; each
// note triggers the low-pass gate. SPDX-License-Identifier: MIT
#include <new>
#include <string.h>
#include "module.h"
#include "modview.h"
#include "stmlib/utils/random.h"
#include "plaits/dsp/voice.h"

namespace {

#ifndef MACRO_MODEL_DEF
#define MACRO_MODEL_DEF 8                   // (tools/sweep.py can time each model: -DMACRO_MODEL_DEF=k)
#endif

enum { P_MODEL, P_HARMONICS, P_TIMBRE, P_MORPH, P_DECAY, P_COLOUR, P_FM_ENV, P_TIMBRE_ENV,
       P_MORPH_ENV, P_AUX, P_VOLUME, NP };

const mod_param params[NP] = {
    { "model",     "",  0, 23, MACRO_MODEL_DEF, MOD_INT },
    { "harmonics", "%", 0, 100, 50,   MOD_LIN },
    { "timbre",    "%", 0, 100, 50,   MOD_LIN },
    { "morph",     "%", 0, 100, 50,   MOD_LIN },
    { "decay",     "%", 0, 100, 50,   MOD_LIN },
    { "lpg colour", "%", 0, 100, 50,  MOD_LIN },
    { "fm env",    "%", -100, 100, 0, MOD_LIN },   // the envelope's depth on each, as the
    { "timbre env", "%", -100, 100, 0, MOD_LIN },  // original's attenuverters (chiptune:
    { "morph env", "%", -100, 100, 0, MOD_LIN },   // timbre env is its envelope's shape)
    { "aux",       "%", 0, 100, 0,    MOD_LIN },   // 0 the main output, 100 the aux one
    { "volume",    "%", 0, 100, 70,   MOD_LIN },
};

// Each model's level at the defaults, in order: they span 24 dB as they come. These bring
// them to -24 LUFS like the other engines (tools/levels.py), the loudest peak at -3 dBFS.
const float model_gain[24] = {
    1.18f, 0.90f, 0.47f, 0.97f, 0.61f, 1.29f, 3.35f, 0.27f, 1.14f, 1.24f, 1.06f, 1.59f, 2.21f, 2.42f, 1.17f, 0.32f, 1.75f, 2.00f, 1.69f, 4.90f, 0.84f, 1.93f, 1.47f, 2.24f
};

#ifndef MACRO_SUB
#define MACRO_SUB 24                        // 24 + 24 + 16 a 64-frame block (was 4 x 16)
#endif
const unsigned SUB = MACRO_SUB;             // frames per Voice::Render at most (Plaits' limit: 24)
const int MAXHELD = 8;

struct State {
    const mod_host *host;
    float p[NP];
    plaits::Voice voice;
    plaits::Patch patch;
    plaits::Modulations mod;
    uint8_t held[MAXHELD];
    unsigned nheld;
    float velocity;
    float bend[2], press[2], timbre[2];     // expression (abi 6): [0] the channel's, [1] the note's
    char ram[16384];                        // the engines' shared working memory

    void apply()
    {
        patch.engine = (int)(p[P_MODEL] + 0.5f);   // the quantizer's base: the model
        patch.harmonics = p[P_HARMONICS] / 100.0f;
        float pr = press[0] + press[1], tb = timbre[0] + timbre[1];
        pr = pr > 1 ? 1 : pr, tb = tb > 1 ? 1 : tb;
        patch.timbre = p[P_TIMBRE] / 100.0f;            // timbre (CC 74, MPE Y) on the timbre,
        patch.timbre += tb * (1.0f - patch.timbre);     // pressure on the morph, each toward 1
        patch.morph = p[P_MORPH] / 100.0f;
        patch.morph += pr * (1.0f - patch.morph);
        mod.note = bend[0] + bend[1];                   // semitones
        patch.decay = p[P_DECAY] / 100.0f;
        patch.lpg_colour = p[P_COLOUR] / 100.0f;
        patch.frequency_modulation_amount = p[P_FM_ENV] / 100.0f;
        patch.timbre_modulation_amount = p[P_TIMBRE_ENV] / 100.0f;
        patch.morph_modulation_amount = p[P_MORPH_ENV] / 100.0f;
    }
    void init(const mod_host *h)
    {
        host = h;
        stmlib::Random::Seed(mod_seed(h));  // one state, every voice of this module shares it
        for (int i = 0; i < NP; i++)
            p[i] = params[i].def;
        new (&voice) plaits::Voice();       // sets the engines' vtable pointers
        stmlib::BufferAllocator allocator(ram, sizeof ram);
        voice.Init(&allocator);
        memset(&patch, 0, sizeof patch);
        memset(&mod, 0, sizeof mod);
        bend[0] = bend[1] = press[0] = press[1] = timbre[0] = timbre[1] = 0;
        mod.trigger_patched = true;         // MIDI notes are the trigger: the LPG plucks
        patch.note = 60.0f;
        velocity = 100.0f / 127.0f;         // (the panel keys')
        apply();
    }
    void note_on(unsigned note, unsigned vel)
    {
        unsigned i;
        for (i = 0; i < nheld && held[i] != note; i++)
            ;
        if (i == nheld && nheld < MAXHELD)
            held[nheld++] = note;
        patch.note = note;
        velocity = vel / 127.0f;
        bend[1] = press[1] = timbre[1] = 0;
        apply();
        mod.trigger = 0.0f;                 // retrigger: one frame low first (render)
        retrigger = true;
    }
    void note_off(unsigned note)
    {
        unsigned i;
        for (i = 0; i < nheld && held[i] != note; i++)
            ;
        if (i == nheld)
            return;
        for (; i + 1 < nheld; i++)
            held[i] = held[i + 1];
        if (--nheld)
            patch.note = held[nheld - 1];   // back to the last still held, no new trigger
        else
            mod.trigger = 0.0f;
    }
    bool retrigger;
    void render(float *l, float *r, unsigned n)
    {
        plaits::Voice::Frame f[SUB];
        float aux = p[P_AUX] / 100.0f, gain = p[P_VOLUME] / 100.0f / 32768.0f * model_gain[(unsigned)(p[P_MODEL] + 0.5f) % 24]
              * velocity * (127.0f / 100.0f);    // velocity on the level, as the other engines: 100 as before
                                                 // (plaits' LEVEL input would also stop its gate pinging)
#ifdef MACRO_AUX_ALWAYS                     // (for timing: the aux worked out as the original does)
        if (aux <= 0.0f) aux = 1e-30f;
#endif
        voice.set_aux_used(aux > 0.0f);
        for (unsigned k = 0, m; k < n; k += m) {
            m = n - k < SUB ? n - k : SUB;
            if (retrigger) {                // the trigger low for one sub-block, then high
                mod.trigger = 0.0f;
                retrigger = false;
                pending = true;
            } else if (pending) {
                mod.trigger = 1.0f;
                pending = false;
            }
            voice.Render(patch, mod, f, m);
            if (aux > 0.0f)
                for (unsigned i = 0; i < m; i++) {
                    float x = f[i].out + aux * (f[i].aux - f[i].out);
                    l[k + i] = r[k + i] = x * gain;
                }
            else                            // aux unheard: Voice skipped its post-processing
                for (unsigned i = 0; i < m; i++)
                    l[k + i] = r[k + i] = f[i].out * gain;
        }
    }
    bool pending;
};

int create(void *mem, const mod_host *host) { static_cast<State *>(mem)->init(host); return 1; }
void set_param(void *mem, unsigned i, float x)
{
    State *s = static_cast<State *>(mem);
    if (i < NP) {
        s->p[i] = x;
        s->apply();
    }
}
void note_on(void *mem, unsigned n, unsigned v) { static_cast<State *>(mem)->note_on(n, v); }
void note_off(void *mem, unsigned n) { static_cast<State *>(mem)->note_off(n); }
void render(void *mem, float *l, float *r, unsigned n) { static_cast<State *>(mem)->render(l, r, n); }
void expr(void *mem, int note, unsigned kind, float value)
{
    State *s = static_cast<State *>(mem);
    int k = note < 0 ? 0 : 1;
    if (k && (!s->nheld || s->patch.note != (float)note))  // the note playing's only
        return;
    if (kind == MOD_X_BEND)
        s->bend[k] = value;
    else if (kind == MOD_X_PRESSURE)
        s->press[k] = value;
    else if (kind == MOD_X_TIMBRE)
        s->timbre[k] = value;
    s->apply();
}
void cc(void *mem, unsigned c, unsigned v)
{
    State *s = static_cast<State *>(mem);
    int i = c == 1 ? P_TIMBRE : c == 71 ? P_MORPH : -1;    // mod wheel, resonance (CC 74: timbre, expr)
    if (i >= 0)
        set_param(s, i, v * 100.0f / 127.0f);
}

} // namespace

extern "C" void __cxa_pure_virtual() { for (;;); }

/* The panel's pages: the four that matter first (saved songs keep the params' order). */
static const uint8_t page_map[3 * 4] = {
    P_MODEL, P_HARMONICS, P_TIMBRE, P_MORPH,
    P_DECAY, P_COLOUR, P_FM_ENV, P_TIMBRE_ENV,
    P_MORPH_ENV, P_AUX, P_VOLUME, MOD_PAGE_NONE,
};
static const char *const page_names[3] = { "play", "env", "voice" };

/* The models by name (Plaits' order: the six of 1.2 first, then the eight of 1.0's first bank,
 * then the second's), for the panel and the header's status (abi 14). */
static const char *label(unsigned i, float x)
{
    static const char *const models[24] = {
        "VA filter", "phase dist", "6-op FM 1", "6-op FM 2", "6-op FM 3", "terrain", "strings mc",
        "chiptune", "VA", "waveshape", "FM", "grain", "additive", "wavetable", "chords", "speech",
        "swarm", "noise", "particles", "string", "modal", "bass drum", "snare", "hi-hat" };
    unsigned v = (unsigned)(x + 0.5f);
    return i == P_MODEL && v < 24 ? models[v] : 0;
}

/* The picture (2.3): the env page its decay, as the low-pass gate's strike and fall */
static const uint8_t page_view[3] = { MOD_VIEW_NONE, MOD_VIEW_ENV, MOD_VIEW_NONE };
static int view(void *mem, unsigned page, mod_view *o)
{
    State *s = (State *)mem;
    float d = s->p[P_DECAY] / 100.0f;
    int end = 40 + (int)(d * 215.0f);
    (void)page;
    o->n = 3, o->at = -1;
    o->u.pt[0].x = 0, o->u.pt[0].y = 255;
    o->u.pt[1].x = (uint8_t)(end * 3 / 10), o->u.pt[1].y = 80;
    o->u.pt[2].x = (uint8_t)end, o->u.pt[2].y = 0;
    return mod_view_hash(o->u.pt, sizeof o->u.pt, 1);
}

extern "C" const mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "macro", "after Emilie Gillet", "MIT",
    sizeof(State), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    cc, MOD_F_MONO, 0, label, 0,
    "Macro oscillator, mono: 24 models, from analogue and FM to speech, strings and drums.",
    expr,
    0, 0,
    3, page_map, page_names,
    0, 0, 0,
    1 + P_MODEL,
    0, 0, { 0 }, 0,                         // cost, version, cost_m, pad
    0, 0, 0, 0, 0, 0,                       // save, load; picks; source, chop
    page_view, view,
};
