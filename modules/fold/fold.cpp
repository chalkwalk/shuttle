// fold: waveshaping, macro's model 9 as a polyphonic engine (modules/macro/poly.h): a slope
// (a triangle leaning by morph) through a waveshaper (harmonics: its curve) and a wavefolder
// (timbre: how far it folds), the West Coast way. aux: a triangle's sine crossed into the
// folder's second fold by timbre.
// SPDX-License-Identifier: MIT
#include "fold_engine.h"
#define POLY_ENGINE fold::Engine            // macro's, laid out for this chip (fold_engine.h)
#define POLY_NAME   "fold"
#define POLY_GAIN   0.62f                   // -24 LUFS (docs/LEVELS.md); macro's model_gain[9] is 1.24
#define POLY_POST(s) (s.already_enveloped = false, s.out_gain = 0.7f, s.aux_gain = 0.6f)
#define POLY_RAM    8                       // (it needs none)
#define POLY_DESC   "Waveshaper and wavefolder, poly: a slope shaped and folded, after Emilie Gillet."
#define POLY_N_HARMONICS "curve"
#define POLY_N_TIMBRE    "fold"
#define POLY_N_MORPH     "lean"
#define POLY_N_AUX       "fold2"
#include "poly.h"
