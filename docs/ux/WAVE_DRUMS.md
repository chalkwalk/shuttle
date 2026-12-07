# Wavetable drums, and wave banks Shuttle owns: design notes for the user

The user's question (2026-11-19): Sonicware's CyDrums is a wavetable drum machine (and CyDrums′
was announced today). Should our wavetable module grow to cover drums, or should a separate module
do drum-oriented wavetable synthesis? Should the banks wavetable makes be owned by Shuttle, as the
samples will be, so several modules share them, each module adding its own in a generation phase?
Nothing is built. These are notes for deciding.

## What the CyDrums is (from the public pages, not the instrument)

- **CyDrums** (January 2025): eight tracks, each one instrument built from a *structure*: 22 fixed
  recipes, each tuned to one instrument (kick, snare, hat, cowbell, ride, a bass...). A structure
  combines two wavetable oscillators, noise (white, pink, brown, purple, a resonant band) and a
  *tick* (a short transient: pulse, saw, rectangle, noise). Each wavetable oscillator scans its
  table from a start to an end position, by a mode (direction, loop), a speed and a curve: the
  sweep through the frames is the drum's motion. 64 tables of up to 256 frames each. An ADR amp
  envelope, a loopable modulation envelope, distortion. Velocity and pressure each aim at up to
  two of 60-odd parameters, wavetable choice included ("4D" in Sonicware's words). Firmware 2.0
  (beta, 2026-11) adds sampling: an SP DUAL structure, a 4 s sample per layer.
- **CyDrums′** ("Dash", announced 2026-11-19, shipping January 2027): the same sound engine (23
  structures) on the deconstruct MINIMAL's body and sequencer (64 steps, substeps, microtiming,
  conditions, locks), with 32 mono sample slots of 4 s.

The idea worth taking: **a drum is a short sweep through a table, plus noise and a click**, each
part with its own start, end and speed. A structure is a fixed recipe, so the player turns a few
knobs instead of wiring anything. That matches our rule of a fixed chain and no patching (GOALS
part 4). We take the idea, not their structures, names, tables or layout.

## What we have now

- **wavetable** (melodic, 8 voices): drawn banks of 16 frames, acoustic banks of 64 frames made on
  the unit from the GM font. Position scanned by one decaying scan envelope (reach and decay) and
  an LFO; ADSR, filter, sub. It already uses all five of its pages (sound, scan, env, osc, play;
  the fifth holds only glide).
- **drums**: Plaits' analogue-modelled kit, a drum for each place in the octave (C kick, D snare, F#
  hat...), twelve knobs for the whole kit.
- **Shared memory** (`mod_host.shared`, ABI 11): one block for all instances *of one module file*.
  Wavetable keeps its built banks there (the acoustic ones 2.6 MB). Another module can't see it.
- **The sample pool** (`app/pool.h`) is Shuttle's own. Modules reach it only from ABI 17,
  which is planned (docs/BOUNCE.md: a recorder and a sample player), not built.
- **The keys have no velocity or pressure** (the ELZ_1 has no ADC for them). Expression comes
  from `accent` and seq's velocities, or from a MIDI controller (the Hydrasynth's poly
  aftertouch, the Osmose).

## Question 1: extend wavetable, or a separate module?

**A separate module** (working name `wavedrum`). Reasons:
- **The page budget (§18).** Wavetable has 17 knobs on five pages. Drums need per-drum settings
  (a table, start, end, speed, curve, a pitch drop, noise, a click, decay) for several drums at
  once. They don't fit beside a melodic engine's, and adding them means taking something out.
- **Two roles (§13, §17).** Wavetable plays notes that sustain and evolve: ADSR, the position as
  the timbre. A drum kit plays one-shots keyed by the place in the octave, each key its own sound.
  One module doing both would have two ways of answering every knob.
- **It has a role of its own (CURATION.md's test).** A digital character, which `drums` (analogue
  models) doesn't have. Cheap: short voices with two table reads, noise and a click each.

A small step for wavetable is still possible, and separate: a **pitch envelope** (amount, decay),
so a wavetable voice can make zaps and toms. It must replace something on the five pages, the
user's choice.

**Shape that fits Shuttle:**
- A kit on one track, the notes mapped like `drums` (kick on C, snare on D, hats on F# G# A#, ...),
  so a seq or euclid part moves between the two engines unchanged. Hats choke each other.
- Each drum is a **structure**: two table sweeps, noise and a click in a fixed mix, each sweep with
  its own table, start, end and speed. The structures are ours: kick, snare, hat, tom, clap or
  zap, metal. The knobs are per drum through **pick pages** (encoder 1 picks the drum, 2-4 set its
  knobs), as weather and fm do, so five pages are enough. Page 1, the four most playable:
  probably a whole-kit *tone*, *decay*, *sweep* and *crunch*.
- Velocity aims at each drum's sweep and level, fixed by the structure. MPE pressure goes where
  the track's list aims it, as for any engine.
- Tables: wavetable's drawn banks (our own code: shapes, folds, formants), plus a few drawn for
  drums (noisy, inharmonic, decaying spectra). More frames than 16 help a sweep, as the acoustic
  banks showed (64).

## Question 2: should Shuttle own the banks?

**Yes, eventually, together with ABI 17**, the step that gives modules the sample pool. The two
are the same idea: content Shuttle owns (audio, or tables of frames), that modules make or
read. Doing both in one ABI step keeps the ABI growing once (§9).

How it could work:
- **A bank store in Shuttle**: named banks (`basic`, `fold`, `piano`, `kickA`...), each in one
  format: frames of 256 samples, band-limited into wavetable's 8 levels (128 harmonics down to 1).
  The format becomes part of the ABI, so it must be settled before anyone depends on it.
- **A generation phase**: a module registers the banks it can make (a name, a frame count, a
  function that builds one a piece at a time). Shuttle builds them on first use, a block's spare
  time at a time, or all at start-up as wavetable does now (prepare(), MOD_ABI 2.5): the 2.2 s
  an acoustic bank took was a step a block while playing; flat out it is about 0.35 s, and all
  twelve of wavetable's banks about 2 s on the splash (2026-12-07).
- **By name, not by place.** The user asked whether a module could pick where its banks start.
  Names are safer. A song saves `fold`, not "bank 3", so banks can come and go (a module added, a
  font missing) without moving the others. A module's bank knob lists what the store holds: that
  needs one more ABI piece, a parameter whose value names come from the host.
- **Then the user's own tables**: a stretch of a pool sample cut into frames (resampling a loop or
  the AUX input into a wavetable). That is very much a float DSP's character, and it is where the
  two pools meet.

Costs: an ABI step (calls, a fixed bank format, dynamic names) and the work of moving wavetable
onto it. Old wavetable builds keep their own shared block (§9). Memory is no obstacle: the pool
measured 15.8 MB free with the user's set before undo's 4 MB, and a drawn bank is small (16
frames × 8 levels × 256 floats = 128 KB). The acoustic banks are the big ones (2.6 MB for five).
Sharing them saves duplicating those.

## The order I'd suggest

1. **wavedrum without new ABI**: a prototype on the host, its tables built in its own shared block
   from a source header shared with wavetable (`modules/wavetable/banks.h`: the drawing code, not
   the memory). Measured on the unit; blind rounds against `drums` and against nothing (does it
   earn a place, §17).
2. **If it does: ABI 17**, Shuttle's content (the sample pool calls and the bank store), designed
   once. Then wavetable and wavedrum move onto it, and banks from samples follow. The sample
   player of docs/BOUNCE.md comes in the same step.
3. In parallel, the user's call: wavetable's pitch envelope (and what leaves its pages for it).

## Decided (the user, 2026-11-19)

- **drums and wavedrum are peers.** Which is on the main list and which on the shelf is for later.
- **A kit per track.** How best to play and sequence a kit is still to work out.
- **The prototype first**, to hear it and judge whether it makes sense beside wavetable and drums.
- **No parameter locks.** They don't fit the paradigm (one grammar, recording by gesture, the
  module's knobs as the sound). A variant of a drum is reached another way. The prototype tries
  two: the key's octave (each octave above C2-B2 starts the sweeps 12 % further, each below 12 %
  less) and velocity (harder is louder and brighter). `accent` and seq's velocities drive the
  second.

## The prototype (modules/wavedrum, 2026-11-19)

Seven structures (kick, zap, snare, clap, metal, tom, hat), the keys as drums' (the toms on F G A B,
the hats on F# G# A#, one choking voice). Each drum has twelve knobs on four pick pages (wave: bank,
start, end; motion: sweep, curve, drop; body: tune, decay, level; noise: noise, band, click), plus
an `all` row that moves every drum together. Page 1, the kit: tone, decay, crunch, volume. Eight
drawn banks of 16 frames (sine folded, triangle to square, pulse, sync, tilt, metal, bits,
formant), made in shared memory when a drum first uses one (1 MB at most). One wave sweep per drum,
two for metal and hat, at inharmonic ratios. Host: modcheck and the budget pass. A bank is made
as wavetable's are, a step a block (16 harmonics, the same chunk as wavetable's) by one builder in
the shared memory; sine is made at create, and a drum whose bank isn't there yet plays from sine
(after the very first load, about 1.5 s for the defaults' five banks; then never again until power-off).
Not on the unit yet: its cost a hit and a step's time are to measure there.
Listening: a set of renders (not blind), the
same groove on both engines, a crunch and an octave variant, and every key alone.

On the way: the simple state-variable filter (Chamberlin's) went unstable near Nyquist with a
wide band (the hat: 81 % of its noise above 12 kHz); the trapezoidal form is stable at any band.
And newlib's `powf` can't be linked into a GCC module (docs/MODULES.md); `ln_` stands in.

Sources: Sonicware's CyDrums page (sonicware.jp/pages/cydrums), Sound On Sound's and Synth
Anatomy's announcements (2025-01), Synth Anatomy on firmware 2.0 (2026-11), gearnews.de on
CyDrums′ (2026-11-19).
