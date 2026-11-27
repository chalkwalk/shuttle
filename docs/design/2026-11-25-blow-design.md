# `blow`: blown pipes, from sax to pan pipes (design, 2026-11-25)

## Intent

One engine that spans **sax, trumpet, penny whistle, recorder and pan pipes** (the user,
2026-11-25), and sounds expressive **played from plain keys or a sequencer**: notes and velocity
only. MPE must work, but the user expects it to be a fringe use; the engine needs "some smarts to
give expression without any of the actual control data". It fills docs/SYNTH_GAPS.md section 4
(we have plucked strings and struck bars, no blown tube).

## Goals, non-goals, anti-goals

- **Goals**: the five instruments recognisable at their defaults; musical with nothing but notes
  and velocity (the expression rules below); MPE pressure, timbre and bend when they come; cheap
  enough for a track of chords (target 2-3 % of a block a voice on the unit, measured there).
- **Non-goals**: a sample library's realism; a breath-controller setup page; more instruments
  (clarinet, oboe, flute proper) now, though the three sound sources make them cheap later.
- **Anti-goals**: notes that fail to speak, squeal or go out of tune at the defaults anywhere in
  an instrument's range; an engine that sounds dead or mechanical unless fed control data; pages
  past the budget (five).

## Approaches (considered)

1. **Physical models: three exciters on one waveguide bore** (chosen). Reed (sax), lips
   (trumpet), air jet over an edge (whistle, recorder, pan pipes), each driving a delay-line tube
   with a loss filter, after Perry Cook and Julius Smith's published models (STK's Saxofony, Brass,
   Flute). Cheap (one or two delay lines and a few filters a voice), and the behaviours the user
   wants (tonguing, slurs, overblown edge, breath noise) come from the physics.
2. Samples through `sampler`: realistic per note, but no slurs or breath shaping without
   control data, and the 8 MB disk has no room for five instruments.
3. Additive or subtractive imitation (formant filters on a pulse): cheap and stable, but the
   attack, slur and overblow behaviours have to be faked one by one and sound it.

## The sound (agreed in outline; details my calls)

- **Reed** (sax): a reed table (pressure difference to reflection, clamped) at the mouth of a
  bore; a conical bore approximated by two delay lines with the reed between (Saxofony), so all
  harmonics sound.
- **Lips** (trumpet): a resonant lip filter tuned near the note, its output squared and clipped,
  into a bore with a bell (a brighter loss filter); played loud it gets a brassy edge.
- **Jet** (whistle, recorder, pan pipes): a jet delay into a cubic jet table and the bore. The pan
  pipe is a stopped tube (no inversion at the far end: odd harmonics, hollow) with more breath
  noise; the whistle brighter and higher than the recorder, the recorder softer, with a chiff.
- A `model` knob picks the instrument; each model is a preset of the inner constants (exciter,
  bore, loss, noise, vibrato rate and depth, attack chiff, scoop, register).
- **Tuning**: the loop's filters add delay; it is measured (their phase delay at the note) and
  taken off the delay line, so each note is within 5 cents across its instrument's range. Delay
  lines of 1024 samples: the lowest note F#1 (47 Hz); lower notes play an octave up (my call).

## Expression from notes alone (agreed)

- **Velocity is breath pressure**: harder is louder, brighter, with a sharper tongued start.
- **A long note** swells a little and grows a **delayed vibrato**; a short one stays plain.
- **Overlapping notes slur** (at 1 voice): no new tongue attack, the pitch glides; on sax and
  trumpet a jump of more than 4 semitones scoops up into the note.
- **Loud and high notes overblow a touch**: brass edge on the trumpet, chiff on whistle and
  recorder (kept in register: the pitch never flips an octave by itself).
- **A small natural drift** in pitch and breath, so no two notes are the same.
- With **MPE**: pressure, once it arrives for a note, takes over the breath; timbre (Y, CC 74)
  brightness; bend the pitch. **CC 2 (breath)** does the same as channel pressure (my call: it
  costs a line and is what wind players' controllers send).

## Polyphony (my call, accepted)

The track's `voices` (mod_desc.voices): at **1** the engine is one player: last-note priority, a
note released with others held slurs back to the latest still held, slurs and scoops as above.
At **more**, each note is its own pipe (up to 8), no slurs: a pan-pipe pad or stacked horns.

## Pages (my calls, within the budget)

- `play`: `model`, `breath` (pressure scale), `tone` (brightness: reed stiffness / lip / jet
  ratio and loss), `noise` (breath noise).
- `feel`: `vibrato` (depth; the rate is the model's), `expr` (how much of the automatic
  expression, 0 a static player), `glide` (slur time), `scoop`.
- No volume knob (the mixer sets levels, as the poly engines); level -24 LUFS by
  tools/levels.py (docs/LEVELS.md).

## Testing

A host test (tests/host/blow_test.c) for: every model sounds and stays finite at the defaults
and extremes (and modcheck); pitch within 5 cents over each model's range; velocity louder and
brighter; at 1 voice an overlapping note has no attack dip and glides to its pitch, a detached
one re-tongues; a long note's vibrato after its delay, none on a short one; pressure (expr) and
CC 2 move the level; the pan pipe's even harmonics weak; two voices sound two pitches. Then
levels.py, budget.py (pages), and on the unit (after an install, with the user's word) bench.py's
cost and a listen.

## Left to the builder

The constants of each model (tuned by ear on the host renders and measured where the tests
say); the slur and scoop curves; the drift's rate; how the vibrato's delay scales with tempo
(my call: in milliseconds, not beats).
