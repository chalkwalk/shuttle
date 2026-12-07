# The curated set

The modules on the unit are a curated set, not a catalogue (PRINCIPLES §17, GOALS P7). This
file holds the criteria, what was decided, and what is still to do. The full list of what
exists is [CATALOGUE.md](CATALOGUE.md).

## Criteria

A module earns its place on the main list when it has:
- **a role no other covers** (one way to do each thing, §13);
- **a digital character of its own**: what a float DSP does well, not an analog imitation;
- **a cost that keeps playback fluid**: flat, or a small step a voice, without large swings
  by setting or model (COSTS.CFG);
- **a fit with the centre**: phrases recorded live and generators, from a blank start.

Listening decides in the end (blind A/B rounds in blindweb, play testing). **Shelved** means
off the main list and not tested for the stage: the picker leaves a shelved module out (the
owner, 2026-12-03), so SELECT never reaches one. Since 2026-12-07 shelved modules are not put on
the unit either: `make install` and the release leave them out (`tools/shelved.py`), because the
disk was full (the owner's unit, with Sonicware's firmware in `STOCK/` and a recorded GM font,
had 65 KB left; the ten shelved then took 484 KB, macro alone 265). They are still built: the web
build, the host tests, and an install by hand (`hako install work/modules/NAME.MOD --as
SHUTTLE/MODULES/NAME.MOD`). A song that names one loads without it: "T1 macro: not on disk,
kept", that slot silent, the module's name and values kept in the song. Where it is installed,
the stage keeps it in the list, muted, so it can be seen and turned away from.
The list is Shuttle's (`shelved[]` in app/modfiles.h), not the modules'.

## Decided (the user, 2026-11-05)

| module | decision | notes |
|---|---|---|
| seq, euclid, lanes (new 2026-11-20: Euclidean drum lanes, a kit on one track), arp, chord, scale, turing, melody, vary (new 2026-11-06), accent (new 2026-11-06: velocity from the metre, phrase, runs, repeats, chords; the user to play-test) | keep | metric: kept (the user, 2026-11-20: "sounds good", different from vary; more dynamic than accent). Open: whether accent or metric could go, as both shape velocity |
| drums, acid, wavetable, drone, aux | keep | |
| modal | **shelved** (2026-11-20, the user) | lost every pair of string-modal-1 to macro's string and modal (2026-11-06), which are now `pluck` and `mallet`; 16.4 % a block for one note, mallet 4.7. Its place: mallet (struck, bells: macro's modal); pluck for strings |
| delay, drive, reverb, grains, resonator, tape, chorus | keep | |
| filter (2026-11-11) | keep | the review 3.4: the performed filter, as an insert (drive's is after its clipper, to 12 kHz) |
| polysaw | **shelved** (2026-11-05) | wavetable is the poly: the same role and cost |
| fm2 + fm4 | **one `fm`** (2026-11-05); fm2 shelved | fm4 now runs only the operators in use: four 18.6-19.1 % of a block for four notes, three 14.7, two 10.9 (fm2 10.3), one 6.2; the cost line follows (module ABI 15 `cost`). Songs naming fm4 load fm |
| macro | **shelved** (2026-11-07, the user): its seven best models are engines of their own (pd, fold, speech, chiptune, terrain, mallet, pluck); old songs and its other 17 models still load | its cost swings 17-60 % by model. Blind round string-modal-1 (the user, 2026-11-06): macro's string and macro's modal chosen over the modal module in all 8 pairs ("much more plausible"; the modal module has too few partials, so a note can sound like a chord). Macro's modal "much more bell like", but an odd pitch bend on its first note. So string and modal are the next to take out, as poly engines |
| tremolo | **shelved** (2026-11-09): the template | the smallest module, the one docs/MODULES.md shows, kept building and passing modcheck for outside authors to copy; a plain effect, not tried for the stage |
| pd | new (2026-11-05): macro's phase distortion as a poly engine, 1-6 voices (`modules/macro/poly.h`) | four notes 14.5 % of a block, where macro's model costs 32.5; the same sound (each window of a note within 1.5 dB of macro's, the rewritten model 50-77 dB from the original's sums) |
| fold | new (2026-11-05): macro's waveshaper and wavefolder as a poly engine, 1-6 voices | four notes 13.7 % of a block, where macro's model costs 37.8; the same sound (within 1.5 dB of macro's; the rewritten model 83-107 dB from the original's sums while morph stands, 50 while it moves) |
| speech | new (2026-11-05): macro's speech model as a poly engine, 1-6 voices, plaits' engine unchanged | four notes 11.1 % of a block, where macro's model costs 17.9; within 1.5 dB of macro's |
| chiptune | new (2026-11-06): macro's chiptune as a poly engine; each key its own note, the chord an arpeggio in time (timbre its speed), the low-pass gate ends notes | four notes 9.8 % of a block, where macro's model costs 22.2 |
| terrain | **shelved** (2026-11-20, the user: "fold and terrain are similar"; 4 notes with the sends and a following filter 62 % of the unit, fold 52, wavetable 37). New 2026-11-06: macro's wave terrain as a poly engine, 1-6 voices | four notes 20.9 % of a block, where macro's model costs 44.9 (the dearest of the five); within 1.5 dB of macro's, 87-125 dB from the original's sums |
| mallet | new (2026-11-06): macro's modal as a poly engine, 1-6 voices, laid out for the chip | four notes 18.6 % of a block, where macro's model costs 38.5 (the modal module 17.2); each 50 ms window within 0.05 dB of plaits' own engine; no pitch sweep on a voice's first note (macro's structure glided up from 0) |
| pluck | new (2026-11-06): macro's string as a poly engine, one string a voice (macro's runs three) | four notes 22.9 % of a block, where macro's model costs 59.1; within 1.5 dB of macro's. Adds the pluck's noise and the sitar buzz mallet can't make |
| gm | keep (a very particular take) | its cost, and above all its size on the disk, to bring down |

## To fill

1. ~~A variation MIDI FX~~: done 2026-11-06, `vary` (chance, skip, repeat / ratchet, octave,
   soften; free, or the same variation every N bars).
2. ~~euclid as a MIDI FX~~: done 2026-11-05 (its rhythm over the notes a phrase holds).
3. **Phase distortion** (`pd`, 2026-11-05) **and wavefolding** (`fold`, 2026-11-05) **engines**, poly or mono; mono with glide at about acid's
   cost. Perhaps a **mono mode** (with glide) for these, `fm` and `wavetable` alike, rather
   than separate mono modules. Done for the poly engines of macro's models (2026-11-06,
   `modules/macro/poly.h`: `glide`, and at voices 1 legato); and since 2026-11-06 in `fm`, `fm2` and `wavetable` too (their "play" page).

## To try (the user, by ear)

Heard 2026-11-20: lanes good into wavedrum and drums; metric kept; terrain shelved; accent works,
metric more dynamic (which to keep: open); mallet and pluck good and distinct, modal shelved.

Asked for 2026-11-20 before deciding; the review 2026-11-19 would shelve the first two.

1. **metric** against **accent**, **vary** and **euclid** on one phrase (seq or melody into an engine):
   does metric add what the other three don't? The review: its density overlaps euclid's, its
   velocity accent's.
2. **terrain** against **wavetable** and **fold** at 4 voices: its own sound, at 21 % of a block
   (wavetable 19.5 % at 8 voices, fold 13.7 % at 4)?
3. **lanes** (new) into **wavedrum** and into **drums**: the defaults (kick E(4,16), snare E(2,16)+4,
   hats E(4,16)+2), a 12-step lane against 16, chance, the accent on a round's first beat, swing.
4. **accent** (new 2026-11-06, never play-tested): velocity from the metre and the phrase.
5. **mallet** and **pluck** where modal was (modal shelved 2026-11-20): enough for what modal did?
