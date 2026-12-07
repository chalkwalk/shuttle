<!-- SPDX-License-Identifier: MIT -->
# Third-party code and data

Shuttle's own code is MIT ([LICENSE](LICENSE)). What it uses from others:

| What | Where | Licence | Source |
|---|---|---|---|
| Mutable Instruments' Plaits, Rings and stmlib, by Emilie Gillet (DSP code, ported) | `modules/*/mi/`, and in `chiptune`, `drums`, `fold`, `macro`, `mallet`, `modal`, `pd`, `pluck`, `reverb`, `speech`, `terrain` | MIT (`LICENSES/MutableInstruments-MIT.txt`) | github.com/pichenettes/eurorack |
| TinySoundFont, by Bernhard Schelling, based on SFZero by Steve Folta | `modules/gm/tsf.h` (in gm and wavetable) | MIT (`LICENSES/TinySoundFont-MIT.txt`) | github.com/schellingb/TinySoundFont |
| Hako's SDK, with TinyUSB and FatFs inside it, linked into `SHUTTLE.APP` | `hako/` (a submodule) | MIT; TinyUSB MIT (`LICENSES/TinyUSB-MIT.txt`); FatFs 1-clause BSD style (`LICENSES/FatFs.txt`) | github.com/chalkwalk/hako |

The `GM.FNT` in a release is Shuttle's own: every sample is computed by `tools/tinygm.py`, with no
recorded sound in it. A font you make from a soundfont of your choice keeps that soundfont's
licence, which is why none is shipped (the manual's GM font page).

The compiler (GCC for the TI C6000, built by Hako's toolchain script) is GPL-3.0 with the runtime
library exception; nothing GPL runs on the unit. Not by, affiliated with or supported by
Sonicware; ELZ_1 is Sonicware's trademark.
