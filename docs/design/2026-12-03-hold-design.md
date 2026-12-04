<!-- SPDX-License-Identifier: MIT -->
# hold: the latch as a module (design, 2026-12-03)

## Why

Play testing (2026-12-03): a euclid arp running on a latched chord was one stray key from losing
it, and screen v2 left the latch nearly invisible (a 1-pixel cyan line on the track strip). A
latched chord is often the track's sequence (a drone's notes, an arp's input), so it belongs in
the chain as a module: seen as a stage, saved with the patch, and lockable. The owner's idea; the
behaviour below was worked out with them in conversation.

## Goals, non-goals, anti-goals

- Goals: a MIDI module `hold` that latches, and can **freeze** its set so no key changes it,
  with or without the keys passing over it. The host's latch removed, its gesture (keys + OK) freed.
- Non-goals: the overlay of the notes entering each stage (parked); a new use for keys + OK.
- Anti-goals: a note cut or restarted by turning a setting; a stuck note; a set lost to a key
  pressed while frozen.

## Approaches

1. **A module, its set in hidden parameters** (chosen). A track's states and scenes keep only
   parameters, so a per-state set must be parameters, as seq's steps are (modules/seq/seq.c).
2. A module, its set in its saved block (`save`/`load`): one set for all of a track's states;
   today's latch has one a state. Rejected.
3. The host's latch kept and shown as a stage: keeps the special cases the change is meant to
   remove, and isn't replaceable. Rejected.

## Behaviour (decided with the owner)

Settings, on its page: **freeze** (off/on), **pass** (off/on; only while frozen), **restart**
(off/on, default on).

**What sounds is a function of now**: of freeze, pass, the set and the keys held. On any change
only the difference is played: a note that should go on goes on (no off, no restart), one that
should stop gets its off, one that should start its on.

| freeze | pass | sounds |
|---|---|---|
| off | (no effect) | the set |
| on | on | the set and the keys held |
| on | off | the set |

**The set** changes only with freeze off: a press with no key down starts a new set; a press
with keys down adds to it; releases change nothing. Freeze on locks it. **Freeze off with keys
held: the held keys become the set** (the old set's notes not held stop; those held go on). Freeze
off with none held: the set stays.

**restart**: only a key press restarts. A press of a note already sounding: on, its off then its
on at the new velocity; off, it goes on (legato). Settings changes never restart. Applies to a
fresh set sharing a note with the old one, a key pressed again while others are held, and a set
note pressed while frozen with pass on. Frozen with pass off, keys are ignored.

Pass turned while frozen acts at once (off: the passed keys stop; on: keys held start).

**Transport**: stopped, the set is silent; started, it sounds again (as the latch today).
**States**: each keeps its own set, freeze, pass and restart (they are parameters).

## The how

- `modules/hold/hold.c` (C99 or C++17 as modules allow; SPDX; README). A MIDI module, in SOURCE
  and MIDI FX (`MOD_F_MFX`, as euclid): in SOURCE it holds the keys; as a MIDI FX what the stage
  before it plays. `freeze` flagged `MOD_P_HOLD`.
- The set: 16 hidden parameters (`MOD_P_HIDDEN | MOD_P_NO_GLIDE`), each a note and its velocity
  (`note * 128 + vel`, 0 empty); 16 is euclid's most held. Written back with `param_out`, as seq's
  steps. A 17th note while latching is dropped (the first 16 kept).
- The keys held are the module's own count (note on/off in); it needs no host help.
- Stop and start: from the clock (`MOD_CLK_STOP`, as euclid) or the host's timeline.
- **Host**: remove the latch (main.c's latch_* and its fields in `struct track`, `scene_set`'s
  `latch_on`/`lnotes`, songs.h's and songload.h's `H` lines, actions.h's OK path and its status
  lines, the strip's `latch_mask`/cyan edge in view.h and screen.h). Keys + OK then does nothing
  where it latched. Old songs' latch lines are ignored (PRINCIPLES §9). A seq after `hold` records
  what `hold` plays; no special case.
- Recording: the latch's "no latch while recording" goes with it.

## Tests

- Host tests, one per row and transition above: latching (new set, adding, releases), freeze and
  pass, unfreeze with held keys overlapping and not, pass toggled while frozen with keys held,
  restart on and off for each press case, stop/start, a state recall changing the set, no stuck
  note after any sequence (every on matched by an off at the end).
- `make test` ALL PASS; on the unit `make unit-test` ALL PASS; then the owner plays it.

## Documents

MANUAL (Latch section to `hold`), PERFORM, DESIGN, CUJ, MODULES, modules/README; JOURNAL: why the
latch became a module.

## Left to the builder

Parameter order on the page; the README's wording; the module's view (none needed; a list of the
set's notes if cheap).
