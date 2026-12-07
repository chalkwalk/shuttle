# Modules: Shuttle's engines, effects and sequencers (part 4)

A module is a relocatable `NAME.MOD` file the [Shuttle](../app/README.md) loads from the
disk at run time: a MIDI processor (sequencer, generator, arpeggiator, MIDI effect), an
engine (voices: notes in, audio out) or an effect (audio in, audio out). The interface is
[msdk/module.h](../msdk/module.h) (ABI 2.2): float blocks of 64 frames at 48 kHz, parameters with
ranges, notes, CCs, expression, the host's clock and timeline.

- **How to write one**: [docs/MODULES.md](../docs/MODULES.md) (rules, building with GCC or TI,
  host tests, porting, ABI changes).
- **What exists**: [docs/CATALOGUE.md](../docs/CATALOGUE.md) (generated: `make catalogue`).
- **What each costs** on the unit: [app/COSTS.CFG](../app/COSTS.CFG)
  (`tools/bench.py`).

| Kind | Modules |
|---|---|
| sources / MIDI | `euclid`, `lanes`, `seq`, `turing`, `melody`, `chord`, `arp`, `scale`, `metric`, `vary`, `accent`, `hold` |
| engines | `sampler` (tier 2: slices of samples from a USB stick, `modules/sampler/README.md`), `wavetable`, `fm`, `acid`, `modal`, `drums`, `wavedrum` (a prototype: docs/ux/WAVE_DRUMS.md), `drone`, `gm`, `pd`, `fold`, `speech`, `chiptune`, `terrain`, `mallet`, `pluck`, `blow` (sax, trumpet, whistle, recorder, pan pipes: waveguides played with expression from notes alone), `organism`, `weather` (wind, rain, surf and fire in one, each its own level); on the shelf (docs/CURATION.md: built, not put on the unit): `polysaw`, `fm2`, `macro`, `modal`, `terrain`, and `wind`, `rain`, `surf`, `fire` alone (weather has them) |
| effects | `reverb`, `delay`, `chorus`, `drive`, `filter`, `tape`, `grains`; on the shelf: `tremolo`, the template to copy (its README) |

Build: `make -j4 gmods` -> `work/modules/*.MOD` (GCC, C or C++17). Ported code keeps its licence
(Mutable Instruments' code in `macro`, `modal`, `drums`, `reverb`, `pd`, `fold`, `speech`, `chiptune`, `terrain`, `mallet`, `pluck` is MIT); our own is MIT.
