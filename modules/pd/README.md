# pd: phase distortion, poly

macro's phase distortion model (Emilie Gillet's MIT macro oscillator, model 1 of 24) as an
engine of its own: a sine read through a phase bent by a second oscillator, as the CZ
machines did. 1-6 voices in one module (`voices`, 4 by default), each with macro's decay
envelope and low-pass gate; the rest of macro's code and tables are not in it (33 KB against
MACRO.MOD's 345).

Parameters (macro's, named for what they do here): **ratio** (harmonics: the bending
oscillator's ratio to the note), **depth** (timbre: how far it bends), **width** (morph: the
bend's shape), **decay** and **colour** (macro's low-pass gate: 0 a VCA, 100 a low-pass too),
**e.pitch / e.depth / e.width** (the decay envelope's depth on pitch, depth, width), **free**
(aux: 0 the main output, 100 the bending oscillator free-running instead of synced), voices,
**glide** (a new note slides from the last one played, on any voice; at voices 1, legato: a
key over a held one slides there without a new pluck, and back when let go). Expression: bend, pressure on width, timbre (CC 74, MPE Y) on depth, per note.

## How it is built

- `modules/macro/poly.h` is the frame any of macro's models can use: voice allocation (the
  same key takes its voice; else a sleeping one, a released one, the oldest), macro's decay
  envelope, low-pass gate and output stage for each voice, a voice asleep (costing nothing)
  once a quarter of a second under -80 dBFS. A module names its model and includes it.
- `pd_engine.h` is macro's model with the same sums laid out for this chip: the oscillator's
  state in locals (as members, each store to the output reloaded them), one test for a step
  with nothing to do (no wrap, no edge), the steps in two passes (the phases, then four at a
  time the long chain into the sine, which steps don't share).
- The gates run two voices in one loop, their filter (stmlib's Svf) written as state-space,
  no compares in the loop.

Cost (tools/bench.py, 2026-11-05): `E pd 5 49 79 145 144`, four notes 14.5 % of a block; macro
at this model 32.5 (it runs one instance a voice). Every step was measured with the probe
build (`GMOD_OPT_pd=-DPOLY_PROBE`, `tools/scenarios/archive/poly_probe.py pd`): per voice and block
the model went from 16 600 cycles to 13 800, the gate and mix from 4 700 to 2 650.

Sound: `tests/host/poly_test.cpp` renders a note against macro's model 1 (each 50 ms window
within 1.5 dB, the same pitch); against the original model's sums in the same frame the
rewritten one is 50-77 dB under the sound (most where morph moves: the slopes are stepped
across a block).

**attack** and **sustain** (the `amp` page, with colour; 2026-11-08): at 0 and 0, macro's ping
as before (the gate opens at once and falls by decay, held or not). Attack (0-4 s) opens the
gate over that time; sustain holds it at that level while the key is down, and the release falls
by decay: a pad. The gate is a low-pass too, so a slow attack also brightens as it opens.
