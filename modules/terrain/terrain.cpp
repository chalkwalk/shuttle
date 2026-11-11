// terrain: wave terrain synthesis, macro's model 5 as a polyphonic engine (modules/macro/poly.h):
// a circle (its radius timbre) read across a surface (harmonics: which of eight, from sums of
// sines to three made of wavetables; morph: where the circle sits on it). aux: the surface's
// height and the path together through a sine. SPDX-License-Identifier: MIT
#include "terrain_engine.h"
#define POLY_ENGINE terrain::Engine         // macro's, laid out for this chip (terrain_engine.h)
#define POLY_NAME   "terrain"
#define POLY_GAIN   0.64f                   // -24 LUFS (docs/LEVELS.md); macro's model_gain[5] is 1.29
#define POLY_POST(s) (s.already_enveloped = false, s.out_gain = 0.7f, s.aux_gain = 0.7f)
#define POLY_RAM    8                       // (its buffers are on the stack)
#define POLY_DESC   "Wave terrain, poly: a circle read across a surface, after Emilie Gillet."
#define POLY_N_HARMONICS "surface"
#define POLY_N_TIMBRE    "orbit"
#define POLY_N_MORPH     "shift"
#define POLY_N_AUX       "height"
#include "poly.h"
