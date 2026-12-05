# Critical user journeys

What the instrument must let anyone do quickly, and what can ask more. Drafted 2026-11-07
from the user's steering: rely on experts learning, but know the journeys; the ones without
which the device fails its basic promise must be fast and fairly beginner friendly.

Rewritten 2026-11-17 to the rethink's grammar (docs/ux/PLAN.md: the journeys are its section 10,
the words its table 2.7, also in the [README](../README.md#panel-names)). The list before the
rethink, with the old panel names and its measurements, is in git (this file at 4217f18); what was
learned from it is at the end. Brought up to date 2026-11-23 (what changed since the 17th: KEEP
while playing, the scene store, clearing a track, `lanes`, the sampler, battery power) and W14,
B11, S0 and T7 added.

## Three tiers

- **The well-lit path** (beginner): what a person expects of a groovebox before reading
  anything. Fast, few held buttons, the screen saying what comes next. It follows the device's
  intent; nothing on it needs a hidden gesture.
- **Intermediate**: the same grammar, leaned on with growing muscle memory, to go a little off
  the path (generators, states and scenes, step edits). A little more mental and physical
  gymnastics is fine.
- **Expert**: knows every feature, thinks like the designer, makes bespoke workflows (key
  groups, the peek, morphs, the list, MPE, following a clock).

## Rules for what a gesture may cost

The user's (2026-11-07), with Lockstep's (a sister project: its PRINCIPLES §5 and its
USABILITY-REVIEW §4 access-cost audit) where they add to them:

1. **One button is good, two is fine, three is rare and never for a key feature.** Count the
   buttons held at once, not the presses: holding several tracks is one operand.
2. **Cost follows frequency x stakes.** A frequent action is cheap; a rare one with high stakes
   (panic, getting out of anything) is cheap too.
3. **An exit is always cheap and always the same.** The "first time in vim" failure (can't type,
   then can't quit) must not happen: whatever a gesture got you into, one known move gets you
   out, and the screen says which. Here: NO calls off, TRACKS + NO is BACK.
4. **Nothing happens by accident without a visible undo.** A gesture easy to make by mistake
   either needs a firmer gesture or shows what it did and how to take it back.
5. **No silent modes.** A face, a group, a record arm, something waiting: shown, loudly.
   More chrome for a beginner, never less grammar (Lockstep).
6. **Navigation is visible.** Where you are among pages, and that there are more, is on the
   screen while you move, not only on the first page.

Measured by `tools/perform.py`'s person-cost model (docs/PERFORM.md, "Blank to a groove"):
a press 0.6 s, a held combination 1.35 s (the keystroke-level model's mental step), a reach for
a knob 0.4 s, a grip (up to half a turn, 10 of the encoders' 20 detents) 0.3 s, a landing on
an aimed value 0.4 s, a look at the screen 0.5 s.

## How to read the tables

Each journey has the six lines PLAN 10 asks for. *Gesture* is in the words of table 2.7; *held* the
most buttons held at once; *LEDs* what can be done without the screen (TRACKS lit: the SET face; OK
blinking: something waits or a question is asked; REC: the beat, quick blinks armed, lit
recording); *back* how it is called off or taken back; *unit* the test that drives it on the real
unit (`make unit-test`, tests/unit/SUITE; **q** quick, **f** full only, blank: none yet). The sixth line, the
user's verdict with the unit in hand, is still to come for every journey: none is judged yet.

## The well-lit path

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| W1 | Switch on and hear the keys | power; the last song loads, stopped; the keys play the focused track | 0 | all dark: SOUND face, nothing armed | - | q lab_tracks |
| W2 | Start a new, blank song | TRACKS held + OK: the set (on SONG); SONG, SELECT to `a new song` (a flick lands on it), OK (unsaved changes: it asks, OK again) | 2 | OK blinks on the question | NO on the question; BACK (a load is one step) | f perform |
| W3 | Choose a sound and shape it with its four knobs | VOICE, SELECT to a module, OK; encoders 1-4 are its first page, the most playable four | 1 | none: the screen shows the module | BACK (the swap) | f perform |
| W4 | Play another track | TRACKS held + its button (a tap) | 2 | none: the top line names the focus | the same, with the old key | q lab_tracks |
| W5 | Start and stop; the tempo, turned and tapped | PLAY; PLAY held + turn; PLAY held + REC tapped | 2 | REC blinks the beat | PLAY again (back to bar 1) | q lab_tracks |
| W6 | **Record a phrase in time on an empty track** | REC (stopped: armed, PLAY or the first key starts it; playing: from the next grid line, OK: now), play, REC: it ends on the grid and plays on | 1 | REC quick blinks armed, lit recording | NO while armed; BACK after | q rec_gesture |
| W7 | Add to a phrase; take the whole take back | REC on a track with material: overdub; TRACKS + NO | 2 | as W6 | TRACKS + NO again: forward | q rec_gesture |
| W8 | Keep what I just played without having armed | KEEP + REC | 2 | - | BACK | q rec_gesture |
| W9 | Mute and bring back a track, on the bar and now | TRACKS held (or latched: TRACKS twice), the track's black key (1-5): on the grid; double tap: now | 1 latched (2 from SOUND) | TRACKS lit; OK blinks while it waits | NO held + the track's key takes it off; NO calls off what waits (a slow second tap does nothing, D8) | q lab_tracks |
| W10 | Set the five levels | the SET face: SELECT is T1's level, 1-4 are T2-T5's | 1 | TRACKS lit | turn back | q lab_tracks, f set_face |
| W11 | Add reverb or delay to a track | the set, SEND A, SELECT to `reverb`, OK (for every track); the track's MIX page 1, encoder 2 its send A | 2 | - | BACK (the swap); the send down | f perform |
| W12 | Save the song; load another; come back | KEEP held 0.4 s (a tap says to hold it; BACK right after: the file as it was; while playing too: the music goes on, the file is written at the next stop); the set's SONG, SELECT to the song, OK (stopped: now; playing: it is built behind, `ready: OK cuts`), OK again: the cut on the grid (OK, OK at once: the cut when it is ready) | 2 | OK blinks while a cut waits | TRACKS + NO after a cut: the cut back; stopped, it undoes the load | q undo_load, f keep_gap, f deck_cut |
| W13 | Get out of anything; silence everything | NO: all that waits or is asked, off; NO held + OK: panic | 2 | OK stops blinking | - | q lab_tracks |
| W14 | **Make a beat** | VOICE, SELECT to `drums` or `wavedrum`, OK; SOURCE, SELECT to `lanes` (a kit's lanes, euclidean), OK; PLAY: it plays a beat at once; its first page: encoder 1 a lane (or all), 2-4 its steps, beats, offset | 1 | REC blinks the beat | BACK (each swap) | f lanes_beat |

The test of performance at a full set (T1, `perf_check`) also runs in quick.

Reaching `a new song` with many songs saved (the user, 2026-11-23: fast SELECT): the SONG list
wraps, `a new song` between the last song and the first; turned fast, SELECT moves five songs a
detent and a fast turn stops on `a new song`, so a flick lands there.

## Building a piece (intermediate)

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| B1 | A generator as the source; as a processor of what I play | SOURCE, SELECT to `melody`, `turing`, `euclid`..., OK; MIDI FX, SELECT to `arp`, `chord`..., OK | 1 | - | BACK (the swap) | f perform |
| B2 | Store a state of a track; launch states | KEEP + a middle black key (6-10): the track kept there and switched to it (`S2*`, changed since kept, loses its `*`; `+` if it differs from the scene playing); TRACKS held + it launches, on the grid (double tap: now), as kept (tweaks not kept: BACK brings them) | 2 | OK blinks while it waits; the `T / st / sc` bar while TRACKS or KEEP is held | BACK (a store overwritten); NO calls off a launch | q lab_tracks, f scene_keep |
| B3 | Store a scene; launch scenes; morph toward one | KEEP + a high black key (11-15): what is heard (changed or never-kept tracks get states of their own; the status names them, `scene 2 stored: T1 S2, T4 S3 new`); over another scene it asks (`again/OK: yes`); TRACKS held + it launches every track's state and mute; TRACKS and the scene key held + turn: morph | 2 (3 for a morph) | as B2 | one BACK: the scene and its states; NO on the question: nothing kept; the morph turned back | q lab_tracks, f scene_keep |
| B4 | Queue several changes; take one off; fire the rest now | launches and mutes while playing, each waits; TRACKS + NO + one of them: that one off; OK: the rest now | 3 to take one off | OK blinks; the waiting targets blink | NO: all off | q lab_tracks |
| B5 | Two tracks from the keys; a chord held | TRACKS held + a track's button held, tap others (a key group); a chord held: the `hold` module in SOURCE (keys + OK is free since 2026-12-03) | 2 | - | the group: a focus | f keys_lists |
| B6 | Another track's sound without leaving mine | the SET face: a track held + 1-4 (its VOICE page 1); SOUND: a stage held + 1-4 (the peek) | 1 (2 from the other face) | - | turn back | q lab_tracks |
| B7 | Solo a track; bypass a stage | SET: a track held + OK; SOUND: a stage held + OK | 2 | - | the same again | f set_face |
| B8 | Wipe part of a phrase while it plays; one note out; clear the track | NO held while recording (or armed: from the start); + a key: that note only. NO held through a dub's loop: the track cleared. NO then REC: replace or dub for every take (the top bar's circle: red or blue); REC again ends a take, a double tap ends it now | 2 | REC lit | a tap of NO: nothing wiped; BACK (the clear too) | q rec_gesture |
| B9 | Swap a module while notes sound; take it back | hold the stage + SELECT, let go (the held chord moves to the new engine); TRACKS + NO | 2 | - | BACK | q undo_load |
| B10 | Transpose the set | TRACKS held + UP / DOWN | 2 | - | the other way | f keys_lists |
| B14 | **Play in the key and launch with one hand** (half select, 2026-12-01) | TRACKS held + the track's button tapped twice: white keys the song's scale (no key: C major, said), black keys the grid, any page; again: full | 2 once | the black keys' strip stays on screen | the same gesture | host shuttle_test half_test; no unit scenario yet |
| B11 | Tweak live, then keep the result as a scene | while it plays, turn and play; KEEP + OK: the scene playing updated (its changed tracks' states in place); KEEP + a free scene key: a new one | 2 | - | BACK: the scene and its states | f scene_keep |
| B12 | **Go back and forth between two songs** (the second deck) | after a cut the old song waits behind, as it was: BACK (TRACKS + NO) from any page cuts to it on the grid, BACK again forth; a running set list loads its next song behind instead | 2 | OK blinks while the cut waits | NO calls the cut off; BACK cues the cut back | f deck_cut |
| B13 | **Set up how the next song comes in** (the second deck) | TRACKS held + PLAY: the SET face shows the song behind, in its own colours (the top bar `BACKGROUND MeQu`); there TRACKS + a high black picks the scene it comes in on (again: as saved), a track tap its entry mute; the tempo (jump, transfer, meet, glide first) and key (ignore, match) on SONG's second page while it waits, or the set's list; TRACKS held + PLAY again: out | 2 | the plum palette | the same press again; a cut clears the entry | f deck_view |

## Step entry and editing

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| E1 | Enter a phrase step by step, stopped (rests, ties, chords) | SOURCE `seq`, its step page, REC lit: a key or a chord writes the step and moves on; encoder 1 forward: a rest; keys held while it turns: a tie | 1 | REC lit | BACK | f step_entry (read back from MIDI out) |
| E2 | Fix one step, stopped and while it plays | the grid's edit page (SOURCE again): encoder 1 the step, 2 its note, 3 its kind | 0 | - | turn back | f perform |
| E3 | Set a phrase's length first, then fill it | the edit page's encoder 4 (up doubles, down halves), then E1 | 0 | - | turn back | f step_entry (the length doubled and halved back) |
| E4 | Audition steps without writing | as E1 with REC unlit: the keys only sound | 0 | REC dark | - | f step_entry (the auditioned key not written) |

## The set and the master

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| M1 | Go to the set and back | TRACKS held + OK; the same again (B1, 2026-12-01) | 2 | - | the same | q lab_tracks |
| M2 | Tune the master: EQ, compressor, limiters; against bypass | the set's INSERT, its two pages: the EQ (on all five knobs), the dynamics (encoder 1 picks comp, times with drive, limiter, wall, or the master level); INSERT held + OK: the master bypassed (the wall stays) | 2 | INSERT's LED blinks slowly while bypassed | the same again; a song load clears it | f set_face (the bypass only; the EQ and compressor by ear) |
| M3 | Change a send's effect and shape it | the set's SEND A / B, SELECT, OK; 1-4 its page | 1 | - | BACK | f keys_lists (with BACK, from another track) |
| M4 | Build, then tune, then perform, in one sitting | the three faces of the work; the face changes it costs are counted in perform.py's run | 2 | TRACKS | - | f perform |
| M5 | Name a new song | KEEP: a song without a name gets the first free pair of its two words (`Amber Fox`), the top bar its short form (`AmFo`) | 1 | - | BACK is not needed: the name is the song's until changed (M7) | f set_face (the name; a name given stays: the round has no "none") |
| M6 | Throw a song away; get it back; empty the trash | the set's SONG, SELECT to it, NO held + KEEP (the user, 2026-11-26: the opposite of keeping); the list's `trash: N` after `a new song`, OK on a song in it restores, NO + KEEP on one deletes it, OK on the entry then OK empties | 2 | - | BACK (a throw); the trash (until emptied) | host shuttle_test trash_test; **no unit scenario yet** (draft: throw, BACK, throw, restore from `trash: N`, empty, then a power cycle: the files in `PATCH/TRASH/` moved at the stop) |
| M7 | Rename a song (draft 2026-11-26) | the set (M1), SONG, SONG again: "feel & name"; encoder 3 the first word, 4 the second (each offers ten: the song's own first, then nine for that song; a pair another song has is passed over); KEEP | 1 | - | turn back to the first offer (the song's own word); not kept until KEEP | none yet (draft: rename, KEEP, the list and the top bar show it; its lists' files follow the rename, host shuttle_test lists_test) |
| M8 | Find a song among many (draft 2026-11-26) | the set's SONG, SELECT: a slow turn a song a detent, a fast one five, stopping on `a new song`; the order on the set's MIX list (last loaded, last saved, created, name) | 1 | - | `a new song` is one turn back from the song loaded: the way home | none yet (draft: 40+ songs, by name order, to a song and back; the time a find takes in perform.py's model) |
| M9 | Play a set in order (redone 2026-11-27: the song lists) | the set's SONG, TRACKS + the list's white key: only that list, in order; SELECT to its first song, OK; when each comes in the status says `list C 1/3, next Amber Fox: OK` and that song is built behind: OK cues the cut, BACK goes back. A song loaded from all songs is a detour: the list waits (`paused`), OK goes on with its next | 2 | OK blinks while the cut waits | NO calls the cut off; BACK cuts back and ends a detour | host shuttle_test list_run_test; no unit scenario yet (draft: a three-song list walked with OK only; a detour and back; the last says `the last`) |
| M10 | Make a set on the unit (draft 2026-11-27) | the set's SONG, SELECT to a song, KEEP held + a white key (that letter's list, at its end); SELECT on, the same key again for the next; TRACKS + the key shows the list; KEEP + SELECT moves a song in it; NO + the key takes one out | 1 a song | - | NO + the key takes a song out; a second press never does | host shuttle_test list_browse_test; no unit scenario yet |

Found while drafting M7-M9 (2026-11-26, not yet the user's verdict):

- **A rename broke the set list without a word** (fixed 2026-11-26, the user's go): SETLIST.CFG is
  matched by name at the start, and a renamed song fell out in silence. Now a KEEP of a renamed
  song rewrites the list's lines to the new name (playing: at the stop), `tools/songs.py rename`
  does the same, and a line that matches no song says `set list: "..." not found`.
- **The set list is made only on the computer.** (Answered 2026-11-27: the 22 song lists are made,
  ordered and shown on the unit, M10.)
- **No unit test reaches the song list's own journeys** (M6 trash, M7 rename, M8 find, M9 the list):
  each is host-tested or not at all.
- Cueing and the cut are B12 and B13 (the second deck); W12 is the plain load. Nothing to add there
  but the unit verdicts.

## Samples (intermediate; tier 2: an OTG adapter and a USB stick)

The `sampler` engine's SOURCE page is its last: SELECT moves the line, encoder 1 chooses, OK does it
(design: [design/2026-11-22-sampler-design.md](design/2026-11-22-sampler-design.md)). On the unit the stick and the computer
can't both be on USB, so the scripts put a sample in the pool over SysEx (`tools/sendsample.py`):
it is on the same list as a bounce, and S0 itself stays a hand test.

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| S0 | The stick: Shuttle sees it | plug it in (OTG adapter): the SOURCE lists read its `SHUTTLE/DATA/SAMPLES/` (a Shuttle started from the stick keeps its folder there) | 0 | - | unplug | (by hand) |
| S1 | A kit: a sample on each key | VOICE `sampler`; its SOURCE page: `src 1`, encoder 1 to a WAV from the stick's `SHUTTLE/DATA/SAMPLES/` (resting half a second on one plays its first two seconds quietly), OK; `src 2`... each a key from C3 up | 0 | - | the line set to `-` | f sampler_unit (pool samples) |
| S2 | Chop a break across the keys | SOURCE page, `chop`, OK (armed: the status says so); the first key starts the source playing, each key tapped cuts a slice from there; OK (or its end) keeps them | 0 | - | NO calls off (nothing changed); BACK after | f sampler_unit |
| S3 | A chop in time with the song | `tempo`: OK plays the source, PLAY held + REC taps its tempo (`src 1 tempo 119.6, song's stays`); `fit to song`: OK; `follow`: on | 2 (the taps) | - | turn back; BACK | |
| S4 | Keep an instrument; bring it to another song | `save instr`: OK (the stick's `SHUTTLE/DATA/INSTR/I001`...); in the other song, `load instr`, encoder 1 to it, OK | 0 | - | BACK (the load) | |
| S5 | Shape a slice; or every slice at once | a panel key chooses its slice (an arp's or seq's notes don't move the knob); the `slice` page (start, end: the waveform under the knobs, zoomed while turned), `more` (reverse, choke, loop, gate), `pitch`; `slice` below C3: `all`, a turn sets each | 0 | - | turn back | f sampler_unit |

## Audio tracks

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| A1 | Record AUX IN on the bars; add; take the last layer back | VOICE `looper`; REC, REC (whole bars), the dub runs on at once: play over it; REC: it plays; TRACKS + NO (also during a dub): the last layer off | 2 | as W6 | BACK | f looper_unit (gestures), looper_aux (heard: a take, a dub over it, BACK; tones into AUX by aux_play.py) |
| A2 | Keep the last bars of what came in | KEEP + REC on a looper (its `keep` bars from the 30 s ring) | 2 | - | BACK | f looper_unit, looper_aux (heard) |
| A3 | Record another track's output onto a free track | the looper's `from`: T1-T5 or the set, then A1 | 1 | - | BACK | f looper_from (heard: the source muted, the take plays) |
| A4 | Bounce a track in place; see the CPU it frees | KEEP + the track's black key (TRACKS not needed); the CPU strip | 2 | REC lit while it prints | NO while it prints; BACK | f bounce_unit |
| A5 | Launch audio and phrases together | a take is a state's value: B2, B3 | 2 | as B2 | as B2 | |
| A6 | Save a song with audio; load it after a power cycle | KEEP: the loops go to the USB stick (a question without one) | 1 | OK blinks on the question | NO: not saved | f bounce_unit (the question); the stick itself is host only so far |
| A7 | Run out of room | the question names it (`no room: skip loop T5?`) | 1 | OK blinks | NO | (host only) |
| A8 | Record the set's mix, or several tracks together | the looper's `from` at `set`; KEEP + a key group (the bounce) | 2 | - | BACK |  f looper_from_set (the set as `from`; the group bounce host only) |
| A9 | Sample AUX from the first sound, not from the press | the looper's page 3 `start` at a level; REC arms; play: the take begins with the sound (stopped: 10 ms before it; running: the bar line before it); REC ends it | 1 | REC quick blinks while it waits | NO while armed; BACK | f looper_aux (stopped: waits through quiet, the take begins with the tone); running host only |

## The rig and the list

| # | Journey | Gesture | Held | LEDs | Back | Unit |
|---|---|---|---|---|---|---|
| R1 | A track plays an external synth over MIDI | the track's MIX list: `midi out` | 1 | - | the line back to `off` | f midi_out |
| R2 | Send the clock; follow a clock | the set's MIX list: the clock lines | 1 | - | - | f midi_out (sending over USB; never SYNC: the headphones' jack) |
| R3 | A controller plays a track (velocity, pressure, MPE) | the track's MIX list: `midi in`, the wheel and pressure lines | 1 | - | - |  f controller (velocity, pressure aimed, MPE; heard) |
| R4 | A set-and-forget value in the list | MIX, again: the list; SELECT moves the line, encoder 1 sets it, 2-4 the three below (a track's on its MIX, the unit's on the set's) | 1 | - | turn back | f keys_lists |
| R5 | Aim the track's LFO at something | the track's MIX list: the LFO lines | 1 | - | - |  f keys_lists (the first offer, and a detent back: none) |

## Trust: what must never go wrong

| # | Journey | How it is shown | Unit |
|---|---|---|---|
| T1 | A full set at its peak: no late blocks, a knob shows in time | perf_check: no late block, no turn over 1 s | q perf_check |
| T2 | Every gesture of W and B while notes are held: none cut, none hung | a chord held through each, heard; the focus ends the keys' notes on purpose (keys_end): the user's call | f held_gestures |
| T3 | Over budget: the question, and the governor at the edge | the load question (NO off, OK the limit); 8 bars at the edge | f over_budget |
| T4 | Power lost or a crash mid-set | the crash copy in RAM after a hang (power loss: RECOVER.CFG, host only) | f crash_back |
| T5 | A press of each button alone by accident, mid-set: nothing lost | every lone press is a NO-able wait or BACK-able act (table 2.7) | f lone_presses |
| T6 | Leave Shuttle for the launcher and return | `< back to NAME` (launcher 3 and up) | f launcher_back |
| T7 | On batteries: never off during a set; nothing lost when it goes off | the screen dims over 3 min untouched (a touch: bright); off only after 10 min with no sound, transport or notes out and no touch, or an hour with no touch at all; unsaved work kept first (RECOVER.CFG); `B1`-`B3`, `BAT!` on the top line | host (shuttle_test's pwr_step; the unit on batteries by hand) |

## On probation

Gestures kept for now that may be a trap; each with what a mistake costs and what would end the
probation. Played, not argued: the user decides.

**The set's SEND A/B held + OK: that send bypassed** (2026-11-20; rule 4). The same bit as T1's or
T2's FX B bypass, so:
- *What a mistake does:* the send's effect drops out of every track at once (a dry mix: large).
- *How likely:* a stage held + OK in the set. A send is held to page it (+ SELECT); an OK pressed
  before letting go, meant as "now" for what waits, bypasses the send instead (and the waiting
  change doesn't fire).
- *Seen:* the message band, the stage's slow blink, its knobs dim; heard at once.
- *Undone:* the same gesture again; not BACK (a bypass is played, not destroyed).
- *Lasts:* until pressed again or a song load, as the master's: in no state and not saved (the
  user, 2026-11-27, the review's 15; before, it was saved and in T1's or T2's states).
- *Ends the probation:* kept if it is never hit by accident in play; else either a firmer
  gesture, or a bypass of the set's own that is not saved and a load clears (as the master's).

## What was learned before the rethink (2026-11-07 to 11-16)

1. **Pages**: pressing a stage again and again with no sign of where you are is annoying. Hence
   rule 6: the page names stay visible while paging, and SELECT pages back (D34).
2. **Envelope times** were far too fine at the short end. Since 2026-11-07 time knobs step evenly
   in log(t + 20 ms), by ratio a detent.
3. **Three-button chords** for storing (MENU + SAVE + a key) went first; storing is KEEP + the key.
4. **Focus is too frequent for a held combination**, and key groups and pins happened by accident.
   The latched scope of 2026-11-07 became the rethink's TRACKS (a tap flips the face; held, the
   black keys are targets), and a group needs TRACKS held.
5. **Measured** (tools/cuj.py, 2026-11-08; retired 2026-11-23, perform.py prices the journeys now): the dearest journeys were the mute and the send, both for
   a held MENU (1.35 s each). The SET face makes a mute one press; the send has a home on MIX page 1.
   The new grammar is to be measured the same way, from perform.py's run (PLAN 10, line 3).
