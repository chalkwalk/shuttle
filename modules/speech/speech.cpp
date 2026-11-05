// speech: macro's model 15 as a polyphonic engine (modules/macro/poly.h): formant filters, SAM's
// voice and LPC words (harmonics: from vowels through SAM to the word banks; timbre: the
// formants or the bank's word; morph: the phoneme or the word). aux: the bare vowel / the
// unfiltered excitation. fm env is the prosody (the pitch the words carry), morph env the
// speed, as on Plaits with a trigger patched. The engine is Emilie Gillet's as it is: at
// macro's cost it is already one of the cheap models (README.md).
// SPDX-License-Identifier: MIT
#include "plaits/dsp/engine/speech_engine.h"
#define POLY_ENGINE plaits::SpeechEngine
#define POLY_NAME   "speech"
#define POLY_GAIN   0.45f                   // -24 LUFS (docs/LEVELS.md); macro's model_gain[15] is 0.32
#define POLY_POST(s) (s.already_enveloped = false, s.out_gain = -0.7f, s.aux_gain = 0.8f)
// the LPC word bank's frames (1024 of 14 bytes), its word boundaries, two block buffers
#define POLY_RAM    (1024 * 14 + 32 * 4 + 2 * 24 * 4 + 64)
// as macro's Voice for this model (trigger patched, frequency and morph not): the envelope's
// depth falls to nothing as harmonics leaves the formant and SAM halves (only the words
// carry their own), fm env sets the prosody and morph env the speed
#define POLY_HOOK(e, harmonics, fm_env, timbre_env, morph_env, env_amp, env_amp_timbre) do { \
        float a_ = 2.0f - (harmonics) * 6.0f;                                              \
        *(env_amp) = a_ < 0 ? 0 : a_ > 1 ? 1 : a_;                                         \
        (e).set_prosody_amount(fm_env), (e).set_speed(morph_env);                          \
    } while (0)
// every voice reads the first's word bank: a bank decoded once, not once a voice (1024 frames:
// four voices decoding at once, a strike after a bank change, took 68 % of a block)
#ifndef SPEECH_NO_SHARE                     // (tests: the voices apart, to compare)
#define POLY_INIT_HOOK(v, n) do { for (int i_ = 1; i_ < (n); i_++) (v)[i_].engine.share_word_bank(&(v)[0].engine); \
        (v)[0].engine.preload_word_bank(POLY_HARMONICS_DEF / 100.0f); } while (0)
#endif
// the bank decoded when harmonics is set (a knob turned, a song loaded, the default at create),
// not in the block of the next note: a first note after a load took 23 % of a block
#define POLY_PARAM_HOOK(s, i, x) do { if ((i) == 0) (s)->v[0].engine.preload_word_bank((x) / 100.0f); } while (0)
#define POLY_DESC   "Speech, poly: formants, SAM and LPC words, after Emilie Gillet."
#define POLY_N_HARMONICS "bank"
#define POLY_N_TIMBRE    "tract"
#define POLY_N_MORPH     "word"
#define POLY_N_AUX       "buzz"
#define POLY_N_FM_ENV    "prosody"
#define POLY_N_MORPH_ENV "speed"
#define POLY_ACCENT_FIXED                   // its accent is only level: velocity has that already
#include "poly.h"
