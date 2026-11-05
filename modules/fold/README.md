# fold: waveshaper and wavefolder, poly

macro's waveshaping model (Emilie Gillet's MIT macro oscillator, model 9 of 24) as an engine
of its own: a slope (a triangle leaning by morph) through a waveshaper and a wavefolder, the
West Coast way. 1-6 voices in one module (`voices`, 4 by default), each with macro's decay
envelope and low-pass gate (the frame is `modules/macro/poly.h`, as `pd`'s).

Parameters (macro's, named for what they do here): **curve** (harmonics: the waveshaper's
curve, from the middle out, two ways), **fold** (timbre: how far it folds), **lean** (morph:
the slope's lean), **decay**, **colour**, **e.pitch / e.fold / e.lean**, **fold2** (aux: 0 the
main output, 100 a triangle's sine crossed into the folder's second fold by fold), voices,
**glide** (from the last note played, on any voice; legato at voices 1). Expression: bend, pressure on lean, timbre (CC 74, MPE Y)
on fold, per note.

## How it is built

`fold_engine.h` is macro's model with the same sums laid out for this chip:

- its two oscillators (the slope, and the triangle aux reads) run at the same frequency from
  the same start, so they share one phase: one phasor, two edges; the triangle only runs
  when aux is heard;
- the state is in locals through the loop; the slope's two divisions are made once a block
  and stepped across it (exact while morph stands);
- the steps in two passes: the oscillators, then four at a time (two with aux) the shaper
  and the folder, which steps don't share.

Cost (tools/bench.py, 2026-11-05): `E fold 7 52 78 137 137`, four notes 13.7 % of a block;
macro at this model 37.8. (`-fno-unroll-loops`, which helped pd, measured 14.1: not taken.)

Sound: `tests/host/poly_test.cpp` renders a note against macro's model 9 (each 50 ms window
within 1.5 dB, the same pitch). Against the original model's sums, the rewritten one is
83-107 dB under the sound while morph stands, about 50 while it moves; the slope alone is
105 dB from plaits' oscillator.

**attack** and **sustain** (the `amp` page, with colour; 2026-11-08): at 0 and 0, macro's ping
as before (the gate opens at once and falls by decay, held or not). Attack (0-4 s) opens the
gate over that time; sustain holds it at that level while the key is down, and the release falls
by decay: a pad. The gate is a low-pass too, so a slow attack also brightens as it opens.
