# modal: a modal resonator engine module

Struck bells, bars, plates and strings from the 64-mode resonator of Emilie Gillet's MIT
code for a Eurorack resonator: a bank of band-pass filters at the partials of the note,
stretched from harmonic (a string) through bars to bell-like inharmonicity by
`structure`, their decay set by `damping` and `brightness`, their levels by where the
resonator is struck (`position`). Odd partials go to the left output, even ones to the
right, as the original's two outputs. Each note strikes a voice with a short exciter of
its own (a click, or up to 20 ms of noise: `exciter`), low-passed by `brightness`; the
voice rings out whatever the note-off. 1-4 voices share the 64 modes (64, 32, 20, 16
each); a soft limiter keeps long rings from clipping. The copyright and licence are at the
top of each file in `mi/` (and in `luts.cpp`). Following the original author's
guidelines for derivative works, it carries neither the original product's name nor
"Mutable Instruments".

Source: github.com/pichenettes/eurorack at f4cfa7697095a28d292bff758beb51deb49b5a86:
`rings/dsp/{resonator.h,resonator.cc,dsp.h}` and `rings/resources.h`, unchanged in
`mi/`, with `bank.h` derived from them; `luts.cpp` holds the two tables the resonator reads (`lut_stiffness`,
`lut_4_decades`) from `rings/resources.cc`, unchanged. stmlib (same commit as
modules/macro's) is macro's copy, `-Imodules/macro/mi`. Built with `-DTEST`.

Parameters: structure, brightness, damping, position, exciter, voices (1-4), volume, bow.

**bow** (2026-11-10): the keys bow the resonator, with no pressure needed (the unit's keys have
none). Above 0, a held note is fed the bow of `msdk/bow.h` (noise, sparse small catches of the
hair, a pressure that wanders slowly) through the exciter's low-pass: it swells in over the
`exciter` time (30 ms at 0 to about 1.5 s at 100), sustains while held, breathing a little, and
rings out by `damping` when let go. The strike fades as `bow` grows (at 100 there is none). A
held bow sits at about a strike's level, 0-3 dB over it, across the keyboard. Aftertouch still
bows as before, on top. Cost on the unit: about 0.8 % of a block more (tools/sweep.py, 4000
cycles over modal's 81000).

`bank.h` is what runs on the unit: the same filters as `mi/rings/dsp/resonator.cc`, laid out
for this chip, at a fraction of the cost (`JOURNAL.md`). The original stays in `mi/`, for
reference and comparison, but is not built. Rendered against the original over a whole note,
six settings came out 54-122 dB below the sound, once these differences are set aside. In the
first block of a strike the original ramps `position` up from 0; here it is at its value from
the first sample (the original's ramp is start-up state, not a design). While `position`
is turned, it steps once a block here, and sample by sample in the original. The module also
levels its output by pitch and by brightness and damping (`docs/LEVELS.md`).

Tests: `tests/host/modal_test.cpp`.
