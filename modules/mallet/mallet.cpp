// mallet: macro's modal resonator (model 20) as a polyphonic engine (modules/macro/poly.h): a
// struck body, 24 modes of band-pass filters at the note's partials, from harmonic (a string)
// through bars and plates to bells as harmonics turns; timbre the brightness (the strike's
// and the modes'), morph the damping. aux: the strike alone. SPDX-License-Identifier: MIT
#include "mallet_engine.h"
#define POLY_ENGINE mallet::Engine          // macro's, laid out for this chip (mallet_engine.h)
#define POLY_NAME   "mallet"
#define POLY_GAIN   1.10f                   // -24 LUFS at its defaults (docs/LEVELS.md); macro's model_gain[20] is 0.84
#define POLY_POST(s) (s.already_enveloped = true, s.out_gain = -1.0f, s.aux_gain = 0.8f)
#define POLY_RAM    8                       // (its buffer is on the stack)
#define POLY_DESC   "Modal resonator, poly: struck strings, bars and bells, after Emilie Gillet."
#define POLY_HARMONICS_DEF 90                // a marimba's bar: modes 1 : 3.9 : 8.8 (a free bar,
                                            // xylophone, is 77: 1 : 2.7 : 5.2; 50 a stretched row, a bell)
#define POLY_TIMBRE_DEF  30                  // a soft mallet
#define POLY_MORPH_DEF   40                  // wood rings short
#define POLY_N_HARMONICS "body"
#define POLY_N_TIMBRE    "hard"
#define POLY_N_MORPH     "ring"                // (morph up: a longer ring)
#define POLY_NO_AUX                         // its aux, the strike alone: a click, 14-24 dB down
#define POLY_ENVELOPED   1                   // its own envelope: no gate
// its own: the bow (2026-11-10, the ambient review), where aux would be and on the out page
#define POLY_NX 2
#ifndef MALLET_BOW_DEF                      // (a build to measure the bow by: tools/sweep.py)
#define MALLET_BOW_DEF 0
#endif
#define POLY_X_PARAMS \
    { "bow",   "%",  0, 100, MALLET_BOW_DEF, MOD_LIN },   /* 0 struck .. 100 bowed alone, while held */ \
    { "swell", "ms", 30, 4000, 800, MOD_EXP },  /* the bow's attack */
#define POLY_INIT_HOOK(v, n) do { for (int i_ = 0; i_ < (n); i_++) (v)[i_].engine.set_bow_seed(0x9E3779B9u * (uint32_t)(i_ + 1)); } while (0)
#define POLY_X_SET(e, x) (e).set_bow((x)[0] / 100.0f, (x)[1] / 1000.0f)
#define POLY_X_PAGE_SOUND P_X0
#define POLY_X_PAGE_OUT   (P_X0 + 1)
#include "poly.h"
