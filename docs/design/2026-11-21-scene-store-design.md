# Storing a scene keeps what you hear (2026-11-21)

## Why

The user, building a song with states and scenes: storing a scene meant storing five states by
hand first, then the scene; then, after changes, each changed track to a new state, then a new
scene. "I picture a scene as saving what we have playing." They want the flow intuitive and hard
to get wrong, because it is central to performing ("I can feel how powerful it could be, but also
how frustrating it will be if we don't have the correct flow").

Found in the code: a scene stores each track's *state number* and mute (`set_store`,
app/actions.h). Leaving a state copies what the track plays into it (`scene_go` calls
`scene_store` on the state left), so a tweak lands, unasked, in that state and in every scene that
uses it: the accident the user fears. Nothing marks a track changed since its state was stored;
the column's `*` (`deviated`) means "a state picked by hand, off the scene".

## Goals

- KEEP + a scene key keeps **what is heard**: every track as it sounds, its mute.
- States look after themselves: a track that drifted, or was never stored, gets a state of its own
  by that store. A track that matches its state is left alone; when every track does, no state is
  made (switching states live, then keeping the result as a scene).
- Nothing another scene relies on changes without a yes. States and scenes change only by KEEP.
- A track changed since its state was stored or recalled shows it (`S2*`).
- One BACK undoes the whole store.

## Non-goals

- No change to launching states and scenes, to the morph, or to KEEP + a state key's meaning (the
  explicit way stays).
- No scene names (the warning names scenes by number and the tracks they would change).
- No new state count (five a track, five scenes).

## Anti-goals

- A question while building: storing onto an empty scene key, or again onto the scene that plays,
  never asks unless another scene's state would change.
- A store that drops what was heard without saying so (today's bug).

## Approaches (the user picked A)

- **A. A drifted track gets its next free state** (picked). States stay the per-track building
  blocks; a scene points at them. Five states a track cover five scenes that all change every track.
- B. The drifted state overwritten in place: simplest, but older scenes change silently.
- C. A scene holds a full copy of every track: states and scenes independent, up to ~100 KB a song,
  states rarely used.

## The design

**KEEP held + scene key k (high black keys 11-15):**

1. For each track with something in it:
   - **matches its state** (not drifted, a state used): the scene points at that state;
   - **drifted, or no state stored yet**: kept in its **next free state** (the lowest unused of
     five), the scene points at it, its drift mark clears;
   - **drifted and all five used**: its own state (the one it drifted from) is **overwritten**
     with what it plays (the user's choice: a scene keeps what you hear).
2. Empty tracks: as today (out of the scene, muted in it). Mutes: as today (live mutes folded in).
3. The status line says what was made: `scene 2 stored: T1 S2, T4 S3 new` / `T2 S3 updated`.

**The question (the user, 2026-11-21: "people will ... reflexively save the scene, and overwrite
their bridge by accident"):** the store is held and asked first when it would change what another
scene relies on:
- scene key k already holds a scene and k is not the scene playing (`set_on`); or
- a state it would overwrite (all five used) is used by a scene other than k.

Then the status line warns, naming it: `over scene 3; T2 S3 also in scene 2  KEEP+3: yes  NO: off`
(cut to fit), and OK's LED blinks as for any question. **Yes**: KEEP held + the same scene key
again, or OK. **No**: NO, or anything else that acts. Nothing is stored until yes.

Not asked: an empty scene key; the scene playing stored again (refining it) with no other scene's
state changed; every drifted track with a free state.

**KEEP held + state key k (middle black 6-10), the explicit way:** as today (what plays, kept as
the focused track's state k, its drift mark cleared), plus the same question when state k is used
by a scene other than the one playing.

**BACK (TRACKS + NO):** one step undoes the whole store: the scene as it was, and every state the
store made or overwrote (a copy of the scene and of at most one state a track, ~30 KB, taken before
the store).

**Changed (drift)**, the user's choice: a flag a track (`changed`), set where the player changes
the track's sound (a knob, a level, a bypass, the sound page, a module swap, a step written or
recorded, a module's own param_out, a latch, KEEP + REC, a wipe), cleared when its state is stored
or recalled. No comparisons. Marking too much makes a state too many; marking too little would
drop a tweak, so each kind of edit has a test.

**The column's marks** (the user's choice): `S2*` changed since stored; `S2+` picked by hand, off
the scene (today's `deviated`, which was `*`); both: `S2+*`.

**Leaving a state** (the user's choice, (ii)): a changed track that leaves its state (a state or a
scene launched, by hand or by the grid) goes back to the state as stored; its tweaks are not
kept in it. BACK (TRACKS + NO) brings back the tweaks a launch dropped (each changed track's values
before the launch). A track not changed: as today. A song saved with a changed track: saved as
heard, and `*` again when loaded (the flag saved with the song).

## Where it lives

- `app/actions.h`: `set_store` (the rules above), `UI_KEEP_SCENE` / `UI_KEEP_STATE` (the
  question), the question's answer through `anything_asked` / OK / NO as the other questions.
- `app/main.c`: a BACK kind for the compound store (BK_SCENE extended with the states).
- `docs/ux/PLAN.md`: a decision row (D30) for "a scene keeps what you hear; it asks before
  changing another scene", with the user's words; section 2's KEEP rows as needed.
- `app/README.md` ("When things change"), `README.md` (the manual) if it describes storing.

## Tests

Host (`tests/host/rack_test.c`): a scene stored with no states (each track gets S1, no question);
with T1 drifted (T1 S2 new, the others kept, the drift mark cleared and the drift *in* the scene:
launching another scene and back recalls it); every track matching (no state made); a track with
five states drifted (its own overwritten; asked when another scene uses it; NO: nothing changed;
KEEP + the key again: stored; OK: stored); onto another used scene (asked); again onto the scene
playing (not asked); BACK after a store that made states (scene and states as before); KEEP + a
state key used by another scene (asked). Unit: a scene stored while playing on So69 and launched
back (lab), the question seen and answered, BACK.

## Left to the builder

The exact status texts within the 40-character status line; how the question survives a grid
line while playing (it waits like the other questions); the BACK copy's layout.
