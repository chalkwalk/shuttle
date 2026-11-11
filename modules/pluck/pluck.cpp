// pluck: macro's string (model 19, plaits' StringEngine) as a polyphonic engine
// (modules/macro/poly.h): a noise burst into a delay-line string; harmonics the structure
// (below 24 % a curved bridge's buzz, as a sitar; 24-26 % a plain string; above it
// dispersion, stiffer and inharmonic), timbre the brightness, morph the damping. aux: the strike alone.
// SPDX-License-Identifier: MIT
#include "pluck_engine.h"
#define POLY_ENGINE pluck::Engine             // one string a voice (pluck_engine.h)
#define POLY_NAME   "pluck"
#define POLY_GAIN   2.1f                    // -24 LUFS (docs/LEVELS.md); macro's model_gain[19] is 4.90
#define POLY_POST(s) (s.already_enveloped = true, s.out_gain = -1.0f, s.aux_gain = 0.8f)
#define POLY_RAM    5200                    // the string's delay lines: 1024 + 256 floats
#define POLY_DESC   "Plucked string, poly: a sitar's buzz to a stiff wire, after Emilie Gillet."
#define POLY_HARMONICS_DEF 25                // a plain string (below 24 the bridge buzzes, above 26 it stiffens)
#define POLY_N_HARMONICS "bridge"
#define POLY_N_TIMBRE    "pick"
#define POLY_N_MORPH     "ring"                // (morph up: a longer ring)
#define POLY_NO_AUX                         // its aux, the strike alone: a click, 14-24 dB down
#define POLY_ENVELOPED   1                   // its own envelope: no gate
#define POLY_PAIRS                          // two strings at once (pluck_engine.h: Render2)
#ifdef PLUCK_ALONE                          // (tests: one at a time, to compare)
#undef POLY_PAIRS
#endif
#include "poly.h"
