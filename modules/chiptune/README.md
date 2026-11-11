# chiptune: an arpeggiating square, poly

macro's chiptune model (Emilie Gillet's MIT macro oscillator, model 7 of 24) made a poly
engine, 1-6 voices in one module (`voices`, 4 by default), each with macro's decay envelope
and low-pass gate (the frame is `modules/macro/poly.h`, as `pd`'s).

Parameters: **chord** (harmonics: octave, which is no arpeggio, fifth, sus4, minor, m7, m9,
m11, 69, M9, M7, major; heard only with arp above 0), **arp** (timbre: the arpeggio's speed:
0 off, the default, up to 60 steps a second, the NES's frame rate), **pulse** (morph: below the
middle a synced square narrowing, above it two squares detuned), **decay**, **colour**,
**e.pitch / e.arp / e.pulse**, **bass** (aux: a 4-bit triangle bass an octave down, the NES's),
voices, **glide** (from the last note played, on any voice; legato at voices 1).

## What differs from macro's model

On Plaits (and in macro, its notes the trigger) each trigger is a step: a note plays the
chord's next note, at the pattern timbre picks, and the model's own envelope (timbre env)
shapes it, or it rings until the next. On a keyboard with several voices that means a key
sounding another note than its own, and notes that never end. Here each key plays its own
note, the arpeggio runs in time instead (NES music's chords), and the low-pass gate ends the
note as in the other models. The square, the bass and the chords are macro's code as it is.
For an arpeggio across the keys held, the rack's `arp` MIDI FX does it.

Cost (tools/bench.py, 2026-11-06): `E chiptune 6 40 58 98 98`, four notes 9.8 % of a block;
macro at this model 22.2.

Test: `tests/host/poly_test.cpp` with `-DPOLY_PITCH_ONLY`: a note at its pitch (220 Hz for
A3), sounding, its voice asleep after; four notes, stealing, one voice.

**attack** and **sustain** (the `amp` page, with colour; 2026-11-08): at 0 and 0, macro's ping
as before (the gate opens at once and falls by decay, held or not). Attack (0-4 s) opens the
gate over that time; sustain holds it at that level while the key is down, and the release falls
by decay: a pad. The gate is a low-pass too, so a slow attack also brightens as it opens.
