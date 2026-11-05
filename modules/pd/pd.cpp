// pd: phase distortion, macro's model 1 as a polyphonic engine (modules/macro/poly.h): a
// sine read through a phase bent by a second oscillator at a ratio of the note's, as the
// CZ machines did; harmonics the ratio, timbre the amount, morph the bend's shape (pulse
// width). aux: the bend's oscillator free-running (not synced to the note).
// SPDX-License-Identifier: MIT
#include "pd_engine.h"
#define POLY_ENGINE pd::Engine                // macro's, laid out for this chip (pd_engine.h)
#define POLY_NAME   "pd"
#define POLY_GAIN   0.45f                   // -24 LUFS (docs/LEVELS.md); macro's model_gain[1] is 0.90
#define POLY_POST(s) (s.already_enveloped = false, s.out_gain = 0.7f, s.aux_gain = 0.7f)
#define POLY_RAM    8                       // (it needs none)
#define POLY_DESC   "Phase distortion, poly: a sine bent by a second oscillator, after Emilie Gillet."
#define POLY_N_HARMONICS "ratio"
#define POLY_N_TIMBRE    "depth"
#define POLY_N_MORPH     "width"
#define POLY_N_AUX       "free"
#include "poly.h"
