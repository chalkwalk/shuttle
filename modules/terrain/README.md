# terrain: wave terrain, poly

macro's wave terrain model (Emilie Gillet's MIT macro oscillator, model 5 of 24) as an engine
of its own: a circle read across a surface, its height the sound. 1-6 voices in one module
(`voices`, 4 by default), each with macro's decay envelope and low-pass gate (the frame is
`modules/macro/poly.h`, as `pd`'s).

Parameters (macro's, named for what they do here): **surface** (harmonics: from one to the
next of eight, five made of sines, three of wavetables), **orbit** (timbre: the circle's
radius, from a near-sine to the whole surface), **shift** (morph: where the circle sits, left
to right), **decay**, **colour**, **e.pitch / e.orbit / e.shift**, **height** (aux: the height
and the path together through a sine), voices, **glide** (from the last note played, on any
voice; legato at voices 1).

## How it is built

`terrain_engine.h` is macro's model with the same sums laid out for this chip:

- the original picks the surface by a switch in each of its four lookups a sample (two
  surfaces, twice oversampled). Here, while the block stays between the same two surfaces
  (every block but the one where harmonics crosses to the next), each surface fills a buffer
  of the block's points in its own loop, no switch in it, four points at a time;
- each division is the chip's reciprocal estimate and one Newton step (16 bits), alternating
  the two sides of the core (GCC's takes two steps more, and put everything on one side);
- the aux's sine only when aux is heard.

Measured with the probe build (`GMOD_OPT_terrain=-DPOLY_PROBE`, `tools/scenarios/archive/poly_probe.py
terrain`), the surfaces' cycles a block for one note: 19 900 at first, 19 150 four at a time,
17 900 with the scheduling attribute, 13 050 with the reciprocal, 12 100 on both sides.

Cost (tools/bench.py, 2026-11-06): `E terrain 7 74 116 209 211`, four notes 20.9 % of a block;
macro at this model 44.9. It is still the dearest of macro's models made poly: two or three
notes are its comfortable use.

Sound: `tests/host/poly_test.cpp` renders a note against macro's model 5 (each 50 ms window
within 1.5 dB, the same pitch). Against the original model's sums the rewritten one is 94-125
dB under the sound with exact division, 87-102 with the chip's reciprocal emulated
(`-DTERRAIN_RCP_EMU`).

**attack** and **sustain** (the `amp` page, with colour; 2026-11-08): at 0 and 0, macro's ping
as before (the gate opens at once and falls by decay, held or not). Attack (0-4 s) opens the
gate over that time; sustain holds it at that level while the key is down, and the release falls
by decay: a pad. The gate is a low-pass too, so a slow attack also brightens as it opens.
