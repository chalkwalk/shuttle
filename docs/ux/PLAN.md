# The rethink plan: grammar, UI, UX and scope (approved 2026-11-16)

**Status: approved by the user, 2026-11-16** (D1-D20 by question and answer, then the whole; D21-D27
after phase 1). PRINCIPLES
and GOALS carry it since 1bf5f47 and 0d9bd8a. **Nothing is built.** The work starts at section 8,
phase 0. The journeys (section 10) are listed but not yet written out: the user does that pass with
the executing session before phase 2's tests are written. This file answers `RETHINK.md` (the user's ground and questions)
and `REVIEW-2026-11-16.md` (the outside review). Fable 5.2 wrote it with the user; Opus sessions
execute it.

How well it is grounded: the control map was checked against `sdk/ui.h`'s header. The order of work
(section 8) was sized from the outlines of `main.c`, `actions.h`, `seq.c`, `looper.h`, `bounce.h`,
`master.h`, `msdk/module.h` and the tests (function lists and counts, not a full read). The executing
session reads each part in full before its phase and corrects the size if it is wrong.

## 1. Decided with the user (2026-11-16)

| # | Decision | Replaces |
|---|---|---|
| D1 | **The printed labels are free.** All 13 buttons are positions; the overlay names them. | "a button does what its print says" |
| D2 | **A latch moves the buttons and knobs only. The keys are notes unless a shift is physically held.** (Judged on its merits; the Liven was only the example.) | the latched scope turning black keys into tracks, states and scenes |
| D3 | **One BACK, for destructive acts only.** One level, no ring, no per-track restore. Everything else is a deliberate snapshot (a state, a scene, a save). | the 256-point ring, redo, track as saved, MENU twice |
| D4 | **One record act, owned by Shuttle, on a dedicated button.** What is recorded depends on the track: notes, or audio. The module is told to record through the ABI and reports its state back. | seq's mode dial, SOURCE + TAP, `print`, the `capture` detent, the looper's OK and MENU |
| D5 | **Audio in RAM is one idea: an audio track.** The same REC records AUX IN or another track's output (the bounce). Loops are saved with the song. | the looper and the bounce as two features with their own gestures |
| D6 | **The edit page is step entry.** Seq's `rec` mode goes. | two ways to enter steps |
| D7 | **The master is a sixth chain**, focused like a track and edited with the same buttons and pages, in full detail (no "good defaults only"). The sends live on it. | Setup's master pages, the 4 + 5 pair |
| D8 | **Waiting changes** (revised after the user's point that the double tap is a central gesture; confirmed): a tap chooses (it waits for the grid); a **double tap is now**, for that target; OK is now for everything; **NO held + the target** takes that one off; NO tapped calls everything off. A slow second tap does nothing. First answer was "again = off the queue, no double tap". | cancel and commit 0.4 s apart on one button |
| D9 | **A clean break, once:** a new song format and a renumbered module ABI with the record seam designed in. Old loaders and old-file tests go. §9 applies again from the new baseline. | hidden values kept for old songs |
| D10 | **One focus.** Keys, buttons and knobs follow one track; a key group is several tracks focused for the keys. Pin goes. | pin; separate play and edit targets |
| D12 | **Tap tempo stays: PLAY held + REC tapped** (rule 2: PLAY held is the tempo; turn or tap). | TAP as a button of its own |
| D13 | **Nothing is written unless REC is lit**, on seq's step page too. | a page that arms by being open |
| D14 | **Recording adds; NO held wipes.** No replace state. The user's wish (play over: it replaces; play again: it adds) and the play-to-erase method wait for the CUJ pass; better step editing is the real answer to erasing. | dub / live as two record states |
| D15 | **Punch-in effects are cut now.** They and a fill are designed together in phase 10, paid for under the saturation rule. | EFFECTS held + a black key |
| D16 | **Bounce in place is planned: KEEP + a track key** keeps that track as audio (its loop plays, its chain rests). | a track key + SAVE |
| D17 | **One LFO a track, one target**, in the track's list. | two, with second targets, on MIX pages |
| D18 | **The set is focused by the focused track's key again** (TRACKS held; again: back). The white keys are never targets. TRACKS + OK was turned down: with TRACKS held OK must stay "now" for the states and scenes just queued. | TRACKS + the lowest white key (draft 1) |
| D19 | **Seq's `key` mode goes. Morph and transpose stay.** | |
| D20 | **The button block and its LEDs** as drawn in 2.1: TRACKS's LED is the SET face, OK's blinks when something waits or is asked, REC's is the beat, armed, recording. | the octave LEDs; draft 1's layout |
| D11 | **Off the panel's pages** (still on the unit, see 4.3): user wiring (aims, LFO targets, wheel and pressure aims) and rig detail (MPE, MIDI out modes, programs, pulse counts). | 8 MIX pages + 14 Setup pages |

Added after phase 1, from what the code showed (the user, 2026-11-16 afternoon):

| # | Decision | Replaces |
|---|---|---|
| D21 | **A compound gesture counts as its parts.** The six forms are tap, double tap, turn, hold, hold + press, hold + turn; "tap again" is a tap, "turn then OK" a turn and a tap. | "tap again" and "turn then OK" as forms of their own, with turn and hold uncounted |
| D22 | **NO wipes from its press; a tap wipes nothing.** While recording the wipe starts at NO's press, as heard; NO let go with nothing else used was a tap: what it wiped comes back and the tap calls off. The player feels no threshold (no long press, 2.3). 2026-11-19, the user: a wipe that has passed a step after its press's own was a hold, and stays when let go (each came back). | a tap that wiped a sliver |
| D23 | **TRACKS and NO in either order.** Both held: a black key takes that waiting target off; let go with nothing used: BACK. NO first: its wipe is undone when TRACKS joins. | BACK at NO's press after TRACKS, and the opposite order meaning something else |
| D24 | **A button that also holds acts on its release, as at its press.** The press is stamped; the act catches up, nothing is undone. PLAY from stop: the first step sounds at the release, the clock runs from the press. A launch pressed before a boundary and let go after it is that boundary's: it happens at the release, its clips moved on by the overshoot. (A KEEP + target acts on the target's press, so it keeps what sounded then.) | acting at the release's time |
| D25 | *Superseded by D34.* **Pages both ways: a stage held + TYPE.** Tapping the focused stage again still goes on a page. A stage's module is chosen on the focused stage only (TYPE, OK). | stage held + TYPE as its module list; the page jump on the cut list |
| D26 | **A control's count is table 2.7's cells** (alone, a thing held, each shift: at most 4); its outcomes are shown, not budgeted. UP + DOWN for octave 0 goes; UP/DOWN don't page. | "meanings of the busiest control" |
| D27 | **An audio track's input is a knob: AUX, track 1-5, or the set's mix** (the master's output, resampled; the recording track left out of it). Several tracks together: mute the others and record the set. No gesture of its own. Journey A8. | AUX or one track only |

Added in phase 5 (the user, 2026-11-17):

| # | Decision | Replaces |
|---|---|---|
| D28 | **The master is a fixed set: EQ, compressor, limiters.** No master effect is chosen; inserts and sends do that. TYPE on INSERT stays the EQ's fifth knob (its low band), so the EQ has all five encoders. | TYPE on INSERT choosing the master effect |
| D29 | **Drive is the compressor's, after its gain.** One knob beside makeup: 0 is off (skipped), low is mild saturation, high is true drive, one curve over the range. The level is makeup's (no auto-gain). The limiters stay clean. | no saturation on the master |
| D30 | **A scene keeps what you hear.** KEEP + a scene key (or KEEP + OK for the scene playing): a track as kept points at its state; refining the playing scene updates an unshared changed state in place; otherwise a changed (`S2*`) or never-kept track gets its next free state (five used: its own, overwritten). It asks before changing another scene (KEEP + the key again, or OK: yes). Tweaks reach a state only by KEEP: launching a state or scene (including the same one) recalls it as kept and BACK brings the tweaks. KEEP + a state key switches to it, clears `*`, and marks `+` if off-scene. Mutes are single-layer: a scene launch sets the scene's mutes, and manual overrides show `MUTE+`/`on+`. The `T/st/sc` bar shows empty/used/active slots on SET and whenever TRACKS or KEEP is held. Spec: `docs/design/2026-11-21-scene-store-design.md`. | a scene of state numbers only; leaving a state storing into it; `*` for picked by hand; two-layer mutes |

Added with the second deck and the lists (the user, 2026-11-26 and 2026-11-27):

| # | Decision | Replaces |
|---|---|---|
| D31 | **A second deck: a song is built behind the one playing, and TRACKS + OK cuts to it** on the grid, its sends' tails and notes carried through. OK on a song while playing builds it behind; an early cut waits until it is built (`MeQu cued, 60%`); stopping with a cut cued makes the cut. TRACKS + PLAY shows the song behind (its entry scene and mutes). BACK after a cut cues the cut back. Spec: `docs/design/2026-11-26-second-deck-design.md`. | a song load as the only change: a gap and a cold start |
| D32 | **Song lists on the white keys, A to V.** KEEP + white adds the song heard, from any page (the user, 2026-11-27; a second press never takes it out); on SONG's list only, NO + white takes it out, TRACKS + white shows that list; a list played from its view runs in order (OK: the next, built behind) and ends after its last song; a load from all songs is a detour the list waits through. A `# title:` line names a list. Spec: `docs/design/2026-11-27-song-lists-design.md`. | the one set list (`SETLIST.CFG`) |
| D33 | **The title names the song heard, always; the set's state on its right** (`C2/5~ >MeQu60%!`). **The status line is one line of 33 characters**: a hint (`NO: off`, `BACK: undo`) shows only where it fits, and the host tests fail on a wider text. TRACKS held alone names what BACK would take back. The review of 2026-11-27, C17 and C18. | the next song in the title with a `?`; texts cut off at 39 characters |
| D34 | **SELECT pages; a held stage chooses its module** (2026-12-02, `docs/design/2026-12-02-select-design.md`). The first encoder is SELECT. Alone, on a stage with a module, it pages both ways and stops at the ends; on an empty stage it opens the module list (OK loads); a list page or a fifth parameter keeps it. A stage held + SELECT is that stage's module list: letting go loads the lit one, NO first cancels, OK loads and keeps the list, BACK undoes. MIDI FX pages onto its empty slot, where a held MFX + SELECT adds. Supersedes D25. | a module loaded by a bare turn; paging with two hands |

Also taken from `RETHINK.md` as given: no songs or habits to protect; not only for the owner; the
saturation rule; a memory cost in the measure; a test suite on the unit; `print > seq` dropped;
`capture` promoted; the peek page dropped.

## 2. The grammar

### 2.1 The buttons, renamed

The five stage buttons sit above the five encoders (SELECT, printed TYPE on the bare panel; 1-4), a column each. The other eight:

The block is four columns by two rows, right of the stage buttons; the lower row is nearer the
keys. Three LEDs: one by the upper right button, one above each of the lower middle two. The user's
constraints (2026-11-16): OK beside NO, PLAY beside REC, UP and DOWN one above the other, and the
two octave LEDs put to better use. Chosen by the user (D20):

```
  UP      KEEP      NO      REC*        * LED
  DOWN    TRACKS*   OK*     PLAY
```

| Name | Job | Its LED |
|---|---|---|
| **TRACKS** | the one shift: tapped, flips the face; held, the buttons pick tracks, the encoders are the other face's, the black keys targets | lit: the SET face (the one latched mode, readable without the screen) |
| **OK** | yes; now | blinks: something waits for the grid or a question is asked, so OK will act |
| **REC** | record on the focused track | the beat while playing; quick blinks armed; lit recording |
| **PLAY** | play / stop (stop returns to bar 1; pause goes). Held + turn, or + REC tapped: tempo | (the beat on REC's LED says it plays) |
| **NO** | calls off what is asked or waits. Held + a thing: not that one. With TRACKS: BACK | |
| **KEEP** | held 0.4 s and let go: save the song (the `*` flashes at 0.4 s; the owner, 2026-12-04). Held + a target: keep it there | |
| **UP / DOWN** | octave (the screen shows it; a wrong octave is heard at the first note) | |

NO sits above OK (panic, NO held + OK, is one hand) and beside TRACKS's column (BACK is a
diagonal). KEEP sits above TRACKS: both are shifts held while a black key is pressed. The user
confirmed on the unit (2026-11-16) that all three LEDs work as `sdk/ui.h` drives them today (TAP's
on a tap, the octave pair lit or flashing), so its "[guess]" and "[open]" marks can go.

### 2.2 Two faces

The face decides what the five buttons and five encoders are. It never changes the keys.

- **SOUND** (the focused chain): the buttons are its five stages; SELECT pages a stage, and a stage held + SELECT chooses its module (D34)
  (OK confirms); encoders 1-4 are the page.
- **SET** (all the tracks): the buttons are tracks 1-5, a tap is a mute; the five encoders are the
  five levels, **encoder n under button n is track n** (today encoder n is track n + 1).

A **tap of TRACKS flips the face** and it stays (the latch). **TRACKS held** gives the other face
for as long as it is held, and while it is held the black keys are targets:

| Black keys, TRACKS held | |
|---|---|
| low five | the mutes of tracks 1-5, on the grid (double tap: now); the tracks are picked on the buttons (TRACKS held + a tap: the focus; the focused one again: the set, 2.6; hold one, tap others: a key group) |
| middle five | the focused track's states 1-5 |
| high five | scenes 1-5 |

The white keys stay notes even then. Let go of TRACKS and every key is a note again. So "held" and
"latched" differ in exactly one way, and it is the rule D2 itself: a held shift reaches the keys, a
latch never does.

The stage LEDs follow the face: in SOUND the focused stage (one lit); in SET the tracks that sound.
The screen's top line says the face and the focus, large, always (CUJ rule 5).

### 2.3 Seven rules

1. **Tap a thing: go to it, or toggle it.** A stage: focus it. A track: mute. A state or scene: launch.
   **Tap a focused stage again: its next page** (wraps); turn SELECT for its pages both ways
   (D34; a stage held + SELECT is its module list, let go loads).
2. **Hold a thing and turn: its knobs.** A stage: its page, from anywhere (the peek). A track button:
   its sound (the VOICE's page 1). A scene key: morph toward it. PLAY: the tempo (or tap REC with it held).
3. **Hold a thing and press OK: switch it.** A stage: bypass. A track: solo. (Keys + OK is free
   since 2026-12-03: a held chord is the `hold` module's.)
4. **Hold a track and press REC or PLAY: that button, for that track.** REC: record there without
   focusing it. PLAY: start its sequencers again.
5. **Hold KEEP and press a target: keep it there.** A state key, a scene key. A track key: that
   track kept as audio (the bounce in place). KEEP + REC: keep what was just played (2.4).
6. **What changes the music lands on the grid. Double tap a target: that one now. OK: all that waits, now.**
7. **OK is yes. NO is no, and a NO never destroys anything.** NO held + a thing: not that one (a
   waiting change off the queue; while recording, that note out). TRACKS + NO is BACK.

**One timing window, with one meaning.** The double tap (0.4 s) means "now", only on a thing that
waits for the grid, and it is the mouse's rule: one tap chooses, two act. The single tap still acts
at once (it queues); the second only brings it forward, so nothing waits on the window, and a slow
second tap does nothing, so no opposite meaning sits on its far side. The double tap is used for
nothing else: not on a stage button (twice quickly is two pages on), not on TRACKS, not by a module,
and not when stopped (changes are immediate then). Everything else is free of the clock: a tap and a
hold are told apart by whether anything else was pressed or turned meanwhile; there is no long press
and no "within 2 s". (Encoder speed still sets the step size.) Panic is NO held + OK: both answers
at once.

### 2.4 Recording

REC acts on the focused track (rule 4 reaches another). Shuttle finds the track's recorder: the
VOICE if it records audio, else the SOURCE if it records notes, else an empty SOURCE gets a `seq`.

| | |
|---|---|
| REC, stopped | arms; PLAY (or the first key) starts the take with it |
| REC, playing | records from the next grid line (OK: now) |
| REC again | ends the take on the grid. A first take sets the length, in whole bars. A looper dubs on from there, as a classic looper does (REC again: it plays; the user, 2026-11-23); so does seq (the user, 2026-11-27, third round). A double tap: the end now, no dub after |
| REC on a track with material | overdub: what is played is added. seq: REC once replaces from that tap; a double tap ends the dub now and gives back what the first tap replaced (the user's ruling, third round: the one place the second tap undoes the first, which is the single tap acting at once, as D8 says) |
| NO held while recording | wipes what passes, till let go. NO held + a key: only that note |
| KEEP + REC | keeps the last bars just played, without having armed (notes: today's `capture`; audio: today's "OK twice" from the ring) |
| TRACKS + NO, after a take | BACK: the track as it was before the take |

One LED, one meaning: REC lit is "the keys (or the input) are being written". That covers D6 too:
on seq's step page the encoder picks the step and the keys sound it; **with REC lit they write it**,
stopped (step entry, the cursor moves on) or running (live). Nothing is ever written unless REC is
lit (D13).

**The seam (module ABI 2.x).** A descriptor flag says "I record notes" or "I record audio". One
call, `record(mem, verb)`, with verbs arm, start, end, wipe on/off, keep-last, restore; one query
for the state (idle, armed, recording, dubbing) that Shuttle shows in the VOICE or SOURCE box and
on the LED. Shuttle owns the grid, the count-in, the LED, BACK's copy of the take and the status
line. No module sees REC, OK or NO as buttons any more: the `button()` callback goes.

### 2.5 BACK

 Shuttle keeps **one** copy, taken just before each destructive act: a take (notes or audio), a
wipe, a module swapped, a song loaded or started, a state or scene overwritten. TRACKS + NO puts it
back. Pressed again, it swaps forward again, so a BACK by accident costs nothing. After such an act
the status line names what BACK would undo. PRINCIPLES §16 is rewritten to say this (section 6).

### 2.6 The sixth chain: the set

TRACKS held + the focused track's own key focuses the sixth chain; the same key again goes back
(D18). The screen's chain row shows it as a sixth box, so the way there is drawn. It has the same
five buttons:

| Button | Stage | SELECT (held stage) chooses | Page 1 |
|---|---|---|---|
| 1 | SONG | the song (OK loads; the first entry is a new song) | tempo, key, scale, grid |
| 2 | SEND A | an effect | its page |
| 3 | SEND B | an effect | its page |
| 4 | INSERT | nothing: SELECT is the EQ's low band (D28) | the EQ, then the dynamics: a pick page (encoder 1: comp, times with drive, limiter, wall, master level and return; the page budget, the user 2026-11-18) |
| 5 | MIX | nothing | the unit's list (4.3); the master level moved to INSERT's dynamics (2026-11-18) |

This is the home of the flow the user asked for (build, then tune the master, then perform): focus
the set, tune, tap TRACKS for SET, play. Loading a song is "SELECT, then OK" on SONG. The
song's name is two words picked with encoders 1 and 2 (no keys as letters).

### 2.7 What each control means, complete

| Control | Alone | A thing held | TRACKS held | KEEP held |
|---|---|---|---|---|
| stage buttons | SOUND: stage, again next page. SET: mute (double tap: now) | | a tap: focus that track (again: the set); hold one, tap others: a key group | |
| SELECT | SOUND: the pages (empty: module). SET: track 1's level | a stage: its module, let go loads (D34) | the other face | |
| 1-4 | SOUND: the page. SET: levels 2-5 | stage: peek. track: its sound. scene key: morph. PLAY: tempo | the other face | |
| black keys | notes | | mutes, states, scenes (double tap: now) | store a state or a scene; a track: bounce in place |
| white keys | notes | | notes | |
| OK | yes; else all that waits, now | switch it (bypass, solo; keys: free) | | |
| NO | call off all; held + a waiting target: that one off | recording: wipe (+ a key: that note) | BACK; + a waiting target: that one off | |
| REC | record | a track: there. PLAY: tap the tempo | | keep the last bars |
| PLAY | play / stop | a track: relaunch | | bounce the focused track (bouncing: end) |
| KEEP | save the song | | | |
| UP / DOWN | octave | | transpose | |

No control fills more than four cells (today OK and the stage buttons have about 20 outcomes each).

## 3. The saturation budget

The rule the user asked for, made countable. `tools/overlay.py` (or a new `tools/budget.py`) derives
the counts from the gesture table in `sdk/ui.h` and the modules' page tables, and the host suite
fails when one is over. To raise a count, lower another in the same commit and say which.

| Count | Today (the review) | Budget |
|---|---|---|
| shifts (a button that changes other controls) | 10 | **3** (TRACKS, KEEP; NO held counted since 2026-11-27, the user's call on the review's 16) |
| gesture forms | 16 | **6** (tap; double tap; turn; hold; hold + press; hold + turn; D21) |
| timing windows | 7 | **1** (the double tap, one meaning: now) |
| cells of the busiest control (table 2.7's columns, D26) | about 20 outcomes | **4** |
| pages of four knobs in a module | up to 8 | **5** (4 at first; the user, 2026-11-18; `tools/budget.py`) |
| pages of Shuttle's own (MIX, the set) | 8 + 14 | **2 + 3**, plus one list each (4.3) |
| named exceptions on the overlay | uncounted | **3** |
| keys that are not notes with nothing held | 6 cases | **0** |

**The memory cost** in `tools/perform.py`: beside a journey's person-seconds, report its
*vocabulary* (how many distinct rows of table 2.7 it uses) and the whole instrument's (the rows that
exist). A change is judged on both numbers. A second spelling of one act adds a row and so shows up.

## 4. What lives where

### 4.1 The parameter tiers

| Tier | Home | Form |
|---|---|---|
| module | its stage, up to 4 pages | four knobs |
| track | the track's MIX, page 1 (level, send A, send B, pan) | four knobs |
| song | the set's SONG, page 1 | four knobs |
| changed sometimes, global | the set's MIX, page 1; the set's INSERT | four knobs |
| set and forget | **the list** | see 4.3 |

### 4.2 Sound shaping without wiring

A track's four performance knobs are its VOICE's page 1, chosen by the module's author (rule 2).
Every module must put its four most playable parameters there; that is a curation pass over the 42
modules, and part of this plan. The user's "custom performance macros" stays possible later as a
list entry that re-aims one of the four, without a new gesture.

### 4.3 The list: hidden, but on the unit

The user doesn't want parameters that only a host tool can reach. So every MIX stage (a track's, the
set's) ends in one **list** page: SELECT scrolls it, encoder 1 sets the value, one line a value, with
its name in full. A track's list holds its wiring (LFO rate, shape and targets, wheel and pressure
aims, MIDI channel and out mode, MPE, program). The set's list holds the rig and the unit (clock
source and pulses, USB role, disk owner, seed). It is one new form, counted in the budget, and it
replaces about 17 pages. Nothing on it is needed while playing; if something turns out to be, it
moves to a knob page and something else moves out.

## 5. The cut list

| Goes | Because |
|---|---|
| seq's mode dial (all nine values on the panel) | D4: REC, NO held, KEEP + REC cover dub, live, wipe, erase, loop |
| seq `rec` and `key` modes | D6, D19 |
| `print > seq` | the user; a written non-goal |
| the `capture` detent on TYPE | now KEEP + REC |
| the second LFO and second targets; the octave LEDs as octave | D17; the LEDs show the face and what waits (2.1) |
| the undo ring, redo, track as saved, snapshots on MEMORY + | D3; a state is the snapshot |
| MENU twice within 2 s; "press again: call off"; every double tap but "now" (the looper's keep); OK held for panic; SAVE held | one window, one meaning (2.3) |
| the aim gesture, aimed controls as knobs, `~` marks, touch-then-turn | D11; 4.2 |
| the peek page memory | at most 4 pages |
| a held stage's turn of SELECT as paging | D34: SELECT alone pages; a held stage + SELECT chooses its module |
| UP + DOWN for octave 0; UP/DOWN paging; the white keys as targets | D26, D18 |
| pin | D10 |
| the 4 + 5 pair and its paging | D7: the sends are stages of the set |
| Setup as a place; its 14 pages; MIX's 8 | D7, 4.3 |
| pause; back to bar 1 as a gesture; mute all; the freeze gesture (stage + TAP) | stop goes to bar 1; a scene mutes all; freeze is a knob on the effect's page |
| song names on the keys | two encoders (2.6) |
| a module taking OK, MENU or TAP (`button()`) | the seam (2.4) |
| MENU held + SAVE; the held and latched scopes differing by accident | one KEEP; one stated difference (2.2) |
| `auto load`, `type hint`, `info` as settings | pick one behaviour each |
| punch-in effects | D15: designed with a fill in phase 10 |
| old song loaders, old-file tests, `abi >= N` ladders | D9 |

**Stays**, respelled: the peek, mute (two layers), solo, states, scenes, the morph, key groups,
latch, bypass, relaunch, transpose, octave, the launch grid, the cost line and the governor, the
over-budget question, the set list file.

## 6. PRINCIPLES and GOALS: proposed edits

Each in its own commit with the reason in JOURNAL, as PRINCIPLES' header asks. In summary:

- **North star:** "its owner trusts it on stage" becomes "a player trusts it on stage"; add that it
  is built for players other than its owner too (step entry counts).
- **§6:** unchanged in substance: double tap is now for one target; add "OK is now for all that waits".
- **§7, rewritten:** the two faces; the seven rules; "the keys are notes unless a shift is held; a
  latch never reaches the keys"; "one timing window, the double tap, and it only ever means now".
- **§9:** note the one clean break (song format 2, module ABI 2) and that the rule holds from there.
- **§13:** add that a module may not take a panel button.
- **§15:** add REC's LED as the one sign of writing.
- **§16, rewritten:** what is played is played; there is one BACK, for the last destructive act, and
  states and scenes for what you mean to return to.
- **New §18, Saturation:** the device holds what it can hold. The budget (section 3) is checked by a
  tool; to add, remove.
- **New §19, Count what must be remembered:** speed and vocabulary are both measured (section 3).
- **§1, added:** the on-unit suite and when it must run (section 7).
- **GOALS G1:** "for its owner" becomes "for its players".
- **GOALS P2:** step entry is the edit page with REC; the length is set by the take.
- **GOALS, new P-goal (from P8 and the non-goal under study):** audio tracks: record AUX IN or a
  track's own output into RAM, on the same REC and the same grid, saved with the song. Effects on
  external audio stay under P8.
- **Non-goals:** "undo for mistakes" becomes "more than one step back"; add "user wiring on the
  knob pages" and "a mastering preset that decides for the player".
- **Anti-goals:** add "a second timing window, or a second meaning for the double tap", "a parameter only a host tool can reach",
  "a module that takes a panel button", "a latched mode that changes the keys".

## 7. Tests on the unit

`tools/unit_suite.sh`: the lab scenarios that matter (the scope and record gestures, a take's BACK,
a song save and load, perf_check, the tutorial by `perform.py`) run from RAM, one line at the end,
`UNIT PASS`. **It must run:** before any file is installed on the unit's disk; before a change to
`sdk/ui.h`, the record seam or the song format is called done; and at the end of each autonomous
period. A flaky check counts as passed after three clean runs in a row (the user's rule).

## 8. The order of work (for the executing sessions)

**Rules for every phase.** Work on a branch `rethink`, in a worktree and build tree of your own.
Tests for the new behaviour are written first and seen failing. A check of a cut feature is deleted
with the feature, in the same commit, and the commit says so; a check of a kept feature is rewritten,
never deleted. A phase ends with host `ALL PASS`, the budget tool's report in the commit, and the
unit suite where section 7 says. The unit's installed files are not replaced until the user has
played the phase from RAM and said so. Nothing in sections 2-5 is changed without the user: if a
phase shows the design is wrong, stop and write the finding in HANDOFF.

**What the code already has** (so the phases are smaller than they look):
- seq already takes Shuttle's record gesture: `MOD_BTN_REC`, `MOD_BTN_WIPE`, `MOD_BTN_WIPE_END`,
  `MOD_BTN_LATCH` (the "do you record now" question) and the CCs `MOD_CC_UNDO` (a take dropped),
  `MOD_CC_RUB`, `MOD_CC_CLEAR`, `MOD_CC_EDIT` (`msdk/module.h`). The seam is these made into one
  call and one state query; seq keeps its own copy of the steps before a take.
- "Keep what I just played" exists in Shuttle (`cap_note`, `cap_phrase` in `main.c`).
- The looper and the bounce's loop player are built into Shuttle as descriptors (`looper.h`,
  `bounce.h`: `loop_create`, `loop_render`), over one sample pool (`pool.h`). A built-in master
  module can follow the same pattern over `master.h` (124 lines).
- Setup is a table (`setup_map`) over the same values the MIX view shows, and the sends are already
  a stage (`ST_SEND`). The set as a sixth chain is a new view and focus over existing values.
- Songs are text, values matched by name. Format 2 is mostly deletion.

**Where the weight is:** `tests/host/shuttle_test.c` (4858 lines, 964 checks) asserts today's gestures
throughout, with `ui_test.c` (321), `tools/lab_tracks.py` (584), `tools/perform.py` (610) and
`tools/scenarios/`. Rewriting them is more work than the code they test. Budget for it in phases 2
and 3.

| # | Phase | Touches | Size | The user plays it |
|---|---|---|---|---|
| 0 | The budget tool, reporting only (counts from `sdk/ui.h`'s table and the modules' pages); `tools/unit_suite.sh` over today's scenarios; both numbers for today's build recorded | `tools/` | small | |
| 1 | The new grammar as a table in `sdk/ui.h` (table 2.7, the button names of 2.1, the LEDs) and `ui_test.c` rewritten against it. Shuttle does not use it yet | `sdk/ui.h`, `tests/host/ui_test.c` | medium | |
| 2 | Shuttle on the new grammar: faces, TRACKS, the rules, OK and NO as ladders of three, double tap only for now, panic. The cut gestures and their handlers go (`actions.h`: 53 action kinds today). `shuttle_test.c`, `lab_tracks.py`, `perform.py` and the scenarios rewritten | `app/actions.h`, `main.c`, `view.h`, `screen.h`, tests, tools | **large** | yes |
| 3 | Module ABI 2 with the record seam (`record(mem, verb)`, a state query; `button()` and the record CCs go; the `abi >= N` ladders go). seq on it, its mode dial reduced to what plays; REC, NO held, KEEP + REC (over `cap_*`); the step page with REC. `print_*` removed | `msdk/module.h`, `modules/seq`, every module's descriptor, `main.c`, `seq_test.c` | **large** | yes |
| 4 | BACK: one copy before each destructive act, TRACKS + NO, the swap forward. The undo ring, its points and track-as-saved removed | `main.c`, tests | medium | |
| 5 | The set as a sixth chain: SONG (the song list on TYPE, names by two encoders), SEND A, SEND B, INSERT (the master as a built-in module, its pages), MIX. Song format 2. Setup and the 4 + 5 pair removed | `main.c`, `view.h`, `screen.h`, `master.h`, `songs.h`, `songload.h` | **large** | yes |
| 6 | The list page (one form) at the end of each MIX; MIX to one knob page; one LFO a track; aimed controls and their gesture removed; VOICE page 1 reviewed on all 42 modules (the four most playable knobs first) | `main.c`, `view.h`, `modules/*` | medium, wide | yes |
| 7 | Audio tracks: the looper on the seam (REC, KEEP + REC, BACK; no OK or MENU of its own), recording from another track, the bounce in place on KEEP + a track key, loops saved with the song | `looper.h`, `bounce.h`, `pool.h`, `songs.h` | **large** | yes |
| 8 | The budget tool enforcing in `tests/host/run.sh`; `perform.py`'s vocabulary count; the tutorial re-measured against 161 person-seconds | `tools/`, `tests/host/run.sh` | small | |
| 9 | Overlay (the new names and three layers at most), README, `app/README.md` cut to tasks with the history moved to JOURNAL, CUJ rewritten against table 2.7, TUTORIAL, a one-page card. Written with each phase; finished here | docs, `tools/overlay.py` | medium | |
| 10 | The follow-up, with the user: replace while recording (D14), punch-ins and a fill (D15), first sounds, the TYPE list's order | | | |

Phases 2 and 3 are the substance: after them the instrument has its grammar and its one record act,
and everything later is moving things to their new homes. If the work must stop early, stop after 3.

## 9. Open

- Nothing in the grammar is open.
- **The CUJ pass** (section 10): each listed journey written out, with the user, before phase 2.
- **For phase 10:** replace while recording and erasing by playing (D14); punch-ins and a fill
  (D15); first sounds; the TYPE list's order.

## 10. The journeys to write out, and the ones the unit must prove

`docs/CUJ.md` is rewritten from this list (its tiers and its six rules for what a gesture may cost
stay). The list says **which** journeys must exist; the pass fills each in. Every journey gets the
same six lines:

1. the gesture, in the words of table 2.7;
2. the most buttons held at once;
3. its vocabulary (the rows of 2.7 it uses) and its person-seconds from `tools/perform.py`;
4. what the LEDs say during it, so that it can be done without the screen (or a note that it can't);
5. how it is called off or taken back;
6. a verdict from the user, with the unit in hand.

**U** marks a journey that also becomes a test driving the unit (10.8).

### 10.1 The well-lit path (a beginner, nothing read)

| # | Journey | U |
|---|---|---|
| W1 | Switch on and hear the keys | U |
| W2 | Start a new, blank song | U |
| W3 | Choose a sound for a track, and shape it with its four knobs | U |
| W4 | Play another track (change the focus) | U |
| W5 | Start and stop; set the tempo by turning and by tapping | U |
| W6 | **Record a phrase in time on an empty track** (REC, play, REC) | U |
| W7 | Add to a phrase; take the whole take back (BACK) | U |
| W8 | Keep what I just played without having armed (KEEP + REC) | U |
| W9 | Mute and bring back a track, on the bar and now | U |
| W10 | Set the five levels | |
| W11 | Add reverb or delay to a track (its send; the effect on the set) | |
| W12 | Save the song; load another; come back | U |
| W13 | Get out of anything: call off what waits or is asked; silence everything (panic) | U |

### 10.2 Building a piece (intermediate)

| # | Journey | U |
|---|---|---|
| B1 | Set a generator going as a source; as a processor of what I play | U |
| B2 | Store a state of a track; launch states | U |
| B3 | Store a scene; launch scenes; morph toward one | U |
| B4 | Queue several changes; take one off; fire the rest now | U |
| B5 | Play two or more tracks from the keys (a key group); keys + OK free (a chord held: `hold`) | |
| B6 | Reach another track's sound without leaving mine (track held + turn; the peek) | |
| B7 | Solo a track; bypass a stage | |
| B8 | Wipe part of a phrase while it plays; one note out of it | U |
| B9 | Swap a module while notes sound; take the swap back | U |
| B10 | Transpose the set | |

### 10.3 Step entry and editing (for players who work in steps, D6, D13)

| # | Journey | U |
|---|---|---|
| E1 | Enter a phrase step by step, stopped (rests, ties, chords) | U |
| E2 | Fix one step of a recorded phrase, stopped and while it plays | U |
| E3 | Set a phrase's length first, then fill it | |
| E4 | Audition steps without writing (REC unlit) | |

### 10.4 The set and the master (P10)

| # | Journey | U |
|---|---|---|
| M1 | Go to the set and back | U |
| M2 | Tune the master: EQ, compressor, limiters; hear it against bypass | |
| M3 | Change a send's effect and shape it | |
| M4 | Build, then tune, then perform: the three in one sitting, with the face changes it costs | |
| M5 | Name a song; walk the set list | |

### 10.5 Audio tracks (P9)

| # | Journey | U |
|---|---|---|
| A1 | Record AUX IN on the bars; add to it; take the last layer back | U (needs AUX IN cabled, see 10.8) |
| A2 | Keep the last bars of what came in | |
| A3 | Record another track's output onto a free track | U |
| A4 | Bounce a track in place (KEEP + its key) and hear the CPU it frees on the cost line | U |
| A5 | Launch audio and phrases together from states and scenes | |
| A6 | Save a song with audio; load it after a power cycle | U |
| A7 | Run out of room: what the unit says, and what is freed | |
| A8 | Record the set's mix, or several tracks together (D27) | |

### 10.6 The rig (P6, P8) and the list

| # | Journey | U |
|---|---|---|
| R1 | A track plays an external synth over MIDI | U |
| R2 | Send the clock; follow a clock | U |
| R3 | An external controller plays a track (velocity, pressure, MPE) | |
| R4 | Find and change a set-and-forget value in the list (a track's; the unit's) | |
| R5 | Aim the track's LFO at something | |

### 10.7 Trust (P1): what must never go wrong

| # | Journey | U |
|---|---|---|
| T1 | A full set at its peak: no late blocks, a knob shows in time | U (perf_check) |
| T2 | Every gesture of W and B while notes are held: none cut, none hung | U |
| T3 | Over budget: the question, and the governor at the edge | U |
| T4 | Power lost or a crash mid-set: what comes back | U |
| T5 | A press by accident of each button alone, mid-set: nothing lost | |
| T6 | Leave Shuttle for the launcher and return | U |

### 10.8 The suite on the unit

**What a unit test is here:** one journey driven over lab (the panel's buttons, encoders and keys as
the player would use them, never an internal call), with a result read from outside: the console's
lines, the audio the unit sends (level, pitch, silence), the MIDI it sends, and the late-block count.
The gesture strings come from one table shared with `tools/perform.py` and the overlay, so a change
to the grammar breaks them at once and in one place. Each test starts from a new song and leaves
the disk as it found it (songs are scratch, the installed APP and modules are not).

**Two sizes:**

| Suite | Holds | Time | Must run |
|---|---|---|---|
| **quick** | W1-W9, W12, W13, T1 | a few minutes | before a file is installed on the unit's disk; before a change to `sdk/ui.h`, the record seam or the song format is called done |
| **full** | every U above | under half an hour | at the end of each autonomous period; before a release; whenever quick fails and the cause isn't plain |

`tools/unit_suite.sh quick|full`, from RAM, last line `UNIT PASS` or the failing journeys by number.
A flaky failure counts as fixed after three clean runs in a row. The result goes in the commit with
the build's hash. Today's scenarios (`rec_gesture`, `looper_unit`, `bounce_unit`, `undo_load`,
`perf_check`, `lab_tracks`) are the material: each is rewritten onto a journey above or dropped with
its feature.

**What the unit can't prove yet:** AUX IN isn't cabled to the lab's interface (HANDOFF, 2026-11-16),
so A1 and A2 are host-only until it is. A3, A4 and A6 need no input and prove the audio path
meanwhile. Whether a gesture is comfortable, and whether it can be done without looking, only the
user can say: that is line 6 of each journey, and no test stands in for it.
