# macro: a macro oscillator engine module

24 synthesis models in one engine module for the [rack](../../app/README.md), from
Emilie Gillet's code for a Eurorack macro oscillator. The code is MIT licensed (the
copyright and licence are at the top of every file in `mi/`; `mi/stmlib/LICENSE`).

Following the original author's guidelines for derivative works, this is not called by the
original product's name, and the "Mutable Instruments" name isn't used for it.

## Source

Vendored in `mi/` (the include paths as upstream: `plaits/...`, `stmlib/...`):

- github.com/pichenettes/eurorack at f4cfa7697095a28d292bff758beb51deb49b5a86:
  `plaits/dsp/` (all of it), `plaits/resources.{cc,h}`
- github.com/pichenettes/stmlib at d18def816c51d1da0c108236928b2bbd25c17481:
  `stmlib.h`, `dsp/`, `utils/{random,buffer_allocator,dsp}`

Local changes (each marked `(local change)` in the source):
- `mi/plaits/user_data.h` is a stub with no user data (the original read the STM32's
  flash), so the engines use their built-in tables and patches.
- **Any block size sounds as the original's 12 frames.** Plaits steps its envelopes once a
  `Render` call, sized for 12 frames: other sizes decayed at another speed (our 16 frames:
  decays a third too long, 4-8 dB off the original over a note). Now each per-call step is
  its per-sample equivalent for the call's size: the decay envelope and the low-pass gate's
  one-poles take `1 - (1 - c)^(size/12)` (`BlockCoefficient`, `dsp.h`), its attack ramp
  `size/12` times the step, chord's and string machine's knob smoothing likewise; the trigger's
  1 ms delay is kept in frames, not calls (`voice.cc`). At 12 frames it is the original bit
  for bit; at 24, 0.45 dB from it on average over the 24 models (`tools/macrocmp/run.sh`),
  where 16 unchanged was 2.5. What remains is mostly the random models, which differ from
  seed to seed in the original too.
  2026-11-05: `BlockCoefficient`'s two cases that come each block without its series' loops
  (up to 200 terms, a division each): 24 frames exactly `c (2 - c)`, a small `c` by fixed
  terms: within 1e-6 of `1 - (1 - c)^k` over c = 1e-7 .. 0.05, where they apply.
- `poly.h` (ours, MIT): one model as a polyphonic module of its own (`modules/pd`, ...): N
  copies of the model, each with macro's decay envelope and low-pass gate, the gates run two
  voices at a time; `glide` on every engine made with it (each voice slides from its last
  note; at voices 1 a mono mode, legato, the last key held wins). Used by pd, fold, speech,
  chiptune, terrain. Notes in `modules/pd/README.md`.
- Built with `-DTEST`, stmlib's portable C paths (no ARM assembly).

## The module

`macro.cpp` wraps the voice in `msdk/module.h`.

- **Notes**: monophonic (`MOD_F_MONO`: the rack runs several and gives each a note), the
  last note held plays. Each new note triggers, as a trigger
  input patched on the original would: the low-pass gate plucks, and the engines with their
  own envelopes (six-op FM, strings, modal, drums) get a gate, held until the note is let go.
- **Sound**: 64-frame blocks are rendered as 24 + 24 + 16 frames (Plaits' most a call: fewer
  calls, less of each engine's per-call work), at 48 kHz like the original.
- **Memory**: the state is 27.5 KB, including the 16 KB the models share. The code and tables
  take 246 KB.

Parameters (the rack: 4 per page):

| # | name | range | |
|---|---|---|---|
| 1 | model | 0-23 | the list below |
| 2-4 | harmonics, timbre, morph | 0-100 % | as the original's knobs |
| 5 | decay | 0-100 % | the envelope and low-pass gate decay |
| 6 | lpg colour | 0-100 % | low-pass gate: VCA ... VCF |
| 7-9 | fm env, timbre env, morph env | ±100 % | the envelope on each (the attenuverters); chiptune: timbre env shapes its own envelope, 0 is a drone |
| 10 | aux | 0-100 % | the main output ... the aux output (each model's variant) |
| 11 | volume | 0-100 % | |

CC1 (mod wheel) sets timbre, CC74 harmonics, CC71 morph.

Models:
- 0-7: VA with filter, phase distortion, six-op FM (three banks), wave terrain, string
  machine, chiptune.
- 8-15: virtual analogue, waveshaping, two-op FM, granular formant, additive, wavetable,
  chords, speech.
- 16-23: swarm, filtered noise, particles, inharmonic string, modal resonator, bass drum,
  snare drum, hi-hat.

## Tests

- `tests/host/macro_test.cpp` (in `tests/host/run.sh`): every model sounds after a note,
  stays finite and bounded, and decays after it, and no two models sound the same. The
  virtual analogue model plays A3 at 220 Hz.
- On the unit: not yet tried. Note the rack's `cpu` line for each model; the heavier ones
  (six-op, chords, swarm, string machine) are the ones to watch.
