# The set, saving and TRACKS: options for the owner (design, no code)

Written overnight on 2026-12-01 during an autonomous period, for the owner to pick from in the morning.
Nothing here is built yet. It answers three notes:

- **HANDOFF (2026-11-30):** "Tempo, key and a new song are a long way off: hold TRACK, press the
  track already focused (five choices), then OSCILLATOR for the feel and name page. Design a
  quicker way, with the menus made consistent."
- **HANDOFF:** "Saving a song may be too easy to do by accident; circle back."
- **The owner's TRACK message (2026-12-01, 01:3x):** "Is TRACK+OK a better way to get to the
  song/set menu, then TRACK or TRACK+OK again to exit? Holding TRACK: the stage buttons pick the
  track, the first 5 black keys are mutes; TRACK tapped (latched): the roles are reversed. They
  should act the same in both: stage buttons pick the track, held or latched. I fumble with the
  latched mode often (it has value performing songs once scenes and states are made): rethink the
  gesture; that plus 'pick the track again' for the set is a recipe for falling off the rails.
  Maybe double tap TRACK to latch, a single tap to unlatch?"

The rules these are checked against are docs/CUJ.md's "what a gesture may cost":
1. one button good, two fine, three rare;
2. cost follows frequency x stakes;
3. an exit is always cheap and the same;
4. nothing by accident without a visible undo;
5. no silent modes;
6. navigation visible.

## Today (msdk/ui.h, app/actions.h)

| | TRACKS held (from either face) | SET face (TRACKS tapped, LED lit) |
|---|---|---|
| stage buttons | pick the track; the focused one again: **the set** | **mute** that track (on the grid; double: now); held + OK: solo |
| black keys, low five | mute (on the grid; double: now) | notes |
| black keys, middle / high five | states / scenes | notes |
| encoders | the face's (SET: levels) | TYPE T1's level, 1-4 T2-T5's |
| OK | the cut to the background song (queued: now) | latch / now |

- **Entering the set:** TRACKS held, then the focused track's button again. The set's buttons then
  become SONG, SEND A, SEND B, INSERT and MIX. SONG page 1 has `tempo`, `key`, `mode` and `grid`;
  page 2 has feel and name.
- **Leaving the set:** the same gesture again, or TRACKS plus another track's button.
- **A new song:** in the set, SONG, TYPE back one detent from the song loaded to `a new song`,
  then OK.
- **Saving:** a lone tap of KEEP writes the song's file at once. KEEP is also the shift for storing
  states, scenes, list entries and bounces. A KEEP chord whose key comes late, or a KEEP pressed
  while reaching for something else, therefore saves. There is no undo: BACK covers takes, swaps,
  loads and stores, but not a save.

So the owner's reading is right: the stage buttons mean "pick a track" while TRACKS is held, and
"mute" on the latched face. The same physical move does two different things depending on a mode
that is easy to enter by accident (a single tap).

## A. The TRACKS gesture

### Options

**A1. The stage buttons always pick; the latched face moves the mutes to the low black keys.**
- Held or latched, a stage button picks the track.
- On the latched face, black keys alone do what they do with TRACKS held: low five mute, middle
  five states, high five scenes. The white keys still play.
- Cost: the five black keys of the low group stop being notes while latched. The mutes leave the
  buttons whose LEDs show them; the screen's `T / st / sc` bar would show them instead.
- For: one meaning per button. "Latched" becomes "TRACKS held without holding it", which is
  exactly the owner's sentence. It is also the scope the grammar rethink began with (GRAMMAR.md,
  "the scope on the black keys").

**A2. The stage buttons always pick; mutes stay on the buttons, but only by a second gesture.**
- Held or latched, a tap picks the track.
- A track's mute is its button held plus OK. Today that is solo; solo would become the button held
  plus NO.
- Cost: a mute becomes two buttons instead of one, and it is the most frequent move of a
  performance (CUJ rule 2 says it should be cheap).

**A3. Keep the roles, make the latch hard to enter by accident (the owner's double tap).**
- TRACKS double-tapped latches the SET face. A single tap while latched unlatches. A single tap on
  the SOUND face does nothing but show `TRACKS twice: SET face` (the hint, CUJ rule 5).
- Cost: the latch is one press slower. The two meanings stay, but you only reach the second on
  purpose, and the LED and the title say which face you are on.

**A4. A1 plus A3** (recommended).
- The roles agree as the owner asked: buttons pick, the black keys are the grid.
- The latch is a double tap, so a stray single tap never changes what the buttons mean.
- One tap leaves the latch, and the exit is the same from anywhere (rule 3).

### What each costs on the journeys (CUJ model: a press 0.6 s, a held combination 1.35 s)

| Journey | Today | A1 | A3 | A4 |
|---|---|---|---|---|
| W4 play another track (SOUND) | TRACKS + button, 1.35 | same | same | same |
| W9 mute a track on the SET face | button, 0.6 | low black, 0.6 | button, 0.6 | low black, 0.6 |
| Enter the SET face | tap, 0.6 | tap, 0.6 | double tap, ~0.9 | double tap, ~0.9 |
| Pick a track while latched | TRACKS + button, 1.35 | button, 0.6 | TRACKS + button, 1.35 | button, 0.6 |
| A stray tap of TRACKS | buttons now mute | buttons still pick (keys change) | nothing but a hint | nothing but a hint |

### Questions for the owner (A)

1. A4 (buttons pick, black keys mute when latched, double tap to latch)? Or A3 alone, keeping the
   mutes under their LEDs?
2. With A1/A4, should the stage LEDs keep showing which tracks sound (so the mute state is still on
   the LEDs, though pressing them picks)? My call would be yes, with the focused track's LED
   flashing as today.

## B. The set: tempo, key and a new song

### Options

**B1. TRACKS + OK opens the set; TRACKS + OK again leaves it** (the owner's idea; recommended).
- TRACKS + OK is today's cut back to the background song (and "now" for what was just queued).
  Both already have another way:
  - BACK (TRACKS + NO) after a cut is the cut back (CUJ W12, M9);
  - OK alone is "everything waiting, now".
  So TRACKS + OK can be freed without losing anything.
- The set always opens on SONG page 1 (`tempo`, `key`, `mode`, `grid`), not on the last page seen,
  so tempo and key are one gesture away. TYPE is the song list, with `a new song` one detent back,
  then OK.
- Picking the focused track again no longer opens the set. It shows the track's name, so it is
  harmless (the owner's "recipe for falling off the rails" goes away).
- **Leaving:** TRACKS + OK again, or TRACKS + any track's button (that track's SOUND). With A1/A4
  the set's tabs make the buttons SONG to MIX, so a track is picked with TRACKS held, as on any
  face.

**B2. TRACKS + PLAY opens the set.**
- That gesture is today's background-song view, which would move into the set (a line on SONG's
  page, or SONG pressed twice).
- Against: PLAY is the transport. A slip that lets go of TRACKS first stops the music. The stakes
  are high for a frequent gesture (rule 2).

**B3. A tempo and key overlay without entering the set.**
- PLAY held + turn is already the tempo. PLAY held + encoder 1 would add the key, and PLAY held +
  encoder 2 the grid.
- The set would only be needed for the song list and the master.
- For: the two most frequent set values in one held button, from any page. Against: one more
  "held + knob" to learn. It is not a menu, and the owner asked for consistent menus. It can come
  on top of B1 later.

### The flows with B1

| | Today | B1 |
|---|---|---|
| Change the tempo | PLAY held + turn (stays) | same; or TRACKS + OK, encoder TYPE/1 |
| Change the key | TRACKS + focused button, (SONG page 1), encoder 2 | TRACKS + OK, encoder 2 |
| A new song | TRACKS + focused button, TYPE back, OK | TRACKS + OK, TYPE back, OK |
| Out | the same gesture again | TRACKS + OK again, or a track |

### Questions for the owner (B)

3. B1 as described (TRACKS + OK in and out; the cut back left to BACK)?
4. Should OK on `a new song` also land you on T1's VOICE when stopped, as it does when playing
   (`a new song: T1 VOICE`)? My call would be yes: a new song wants a sound next.

## C. Safer saving

### Options

**C1. A save BACK can take back** (recommended).
- KEEP stays a single tap (CUJ: frequent and cheap).
- The save keeps the file it replaces as `PATCH/<id>.BAK` and says `kept FaWi  BACK: as before`.
- BACK straight after puts the old file back and marks the song unsaved, so nothing is lost: the
  work is still the song you hear.
- Fits rule 4 exactly: an accident shows what it did and how to undo it.
- Cost: one extra file write per save, done at the stop when playing (as the save itself is).

**C2. Hold to save.**
- KEEP held half a second saves, with the title bar filling as it does. A tap shows `hold KEEP to
  save`.
- A KEEP chord whose key comes late then never saves.
- Cost: every save takes half a second longer. KEEP + key chords need care: the hold must not
  start the save while a key is coming, so the save waits for the release.

**C3. Ask first.**
- KEEP shows `keep FaWi? OK`. OK saves; anything else keeps nothing.
- The cost is one press per save, the most for the most frequent safe act. An accidental KEEP
  followed by an OK meant for something else (a latch) still saves.

**C4. Versions.**
- Every save writes a new generation, and the song list's entry offers the last three (`FaWi: 2
  saves back`).
- The most protection, and the most to show and to explain. Disk space: up to 3 x 1007 songs.

### Questions for the owner (C)

5. C1 (a save BACK can undo)? C2 if you'd rather the accident not happen at all. Or both: C2 for
   the save, C1 for the rare slip?
6. Today a song never saved (`new*`) also saves on KEEP with a fresh name. Should that first save
   ask (it creates a file and a name), or stay a tap?

## Approaches considered and set aside

- **Remove the latch:** TRACKS only held. The owner values the latched face once scenes and states
  are made, so it stays.
- **A SET button:** there is no spare. Every hardware button already has a lone meaning, and the
  power button is the launcher's.
- **Mutes on the white keys while latched:** the white keys are the ones that play. Losing them
  turns the face into one that can't play, which was the problem with the old grammar (GRAMMAR.md,
  "the play mode can't play").

## If the owner says yes to the recommendations (A4, B1, C1)

- msdk/ui.h: TRACKS single and double tap; latched black keys as targets; TRACKS + OK as UI_SET
  (UI_CUT dropped there, the cut back left to BACK); the focused track's button no longer UI_FOCUS
  to the set.
- app/actions.h: set_enter lands on SONG page 1; the save writes `.BAK` first and records a BACK
  step.
- Tests:
  - tests/host/ui_test.c: the table rows;
  - shuttle_test: the set by TRACKS + OK, a save undone;
  - tests/unit: lab_tracks and set_face updated, lone_presses re-run (a stray TRACKS tap).
- Docs: MANUAL, CUJ (W2, W9, W12, M1), the UI table in ui.h, the overlay's legend if TRACKS is
  printed on it.

## Decided by the owner (2026-12-01, morning)

- **A4**: the stage buttons always pick the track, held or latched. On the latched face the black
  keys are the grid: low five mutes, middle five states, high five scenes. A double tap of TRACKS
  latches; one tap unlatches; a stray single tap on SOUND shows a hint. The stage LEDs keep showing
  which tracks sound, and the focused track's LED flashes.
- **B1**: TRACKS + OK goes into the set and out again, always landing on SONG page 1. The cut back
  stays on BACK. The focused track's button no longer opens the set. No PLAY overlay for now.
- **Saving, C1 + C2**: hold KEEP **0.4 s** to save, and BACK right after a save puts the old file
  back (`.BAK`). A first save is the same, named by name_pick (the first free pair of the song's
  own word offers).
- **Power-off with unsaved changes** (power button or auto-off): ask `FaWi unsaved: hold KEEP
  saves` for 5 s. With nothing pressed it powers off, keeping RECOVER as today. Pending writes are
  already committed by recover_final.
- **Low battery**: at BAT!, a warning; at a critical level, the power-off path (the same question).
- **New song** (stopped too) lands on T1's VOICE. Power-on and song load land on VOICE, not SOURCE.
- **The page on a track switch** (the owner's rule, to review): stay on the stage if it exists on the
  new track; otherwise, with no VOICE, go to VOICE; otherwise the first that exists of VOICE,
  SOURCE, INSERT, MIX, MIDI FX.
- **Page rule, with the refinement** (the owner, same morning): if the stage you're on is empty on the
  track you leave, you stay on that stage (filling it track by track); otherwise stay if it exists on
  the new track, else VOICE if the new track has none, else the first that exists of VOICE, SOURCE,
  INSERT, MIX, MIDI FX. The status shows `T2 VOICE` for a moment.
- **Build order** (mine, by ROI): saving; VOICE landing and the page rule; A4 + B1; the power-off
  question and low battery; seq/melody dotted and triplet rates; seq2 (editing, hardware scroll,
  wipe/replace, scale columns).
