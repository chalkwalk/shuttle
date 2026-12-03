# Principles

How to decide. When a proposal conflicts with one of these, the proposal bends, or the
principle is changed deliberately (in its own commit, with the reason in JOURNAL.md). Cite
them as `PRINCIPLES §N`; the numbers are stable.

## North star

Shuttle makes the ELZ_1 **an all-round groovebox for three kinds of solo set, equally**:
*prepared* (a set list of saved songs, practised, played mostly through scenes, mutes and
effects), *semi-improvised* (saved songs played into: their parts, live playing, sequences
edited) and *improvised* (from a new song or a template). You record phrases live and set
generators going on five equal tracks, play one against the other, and build and change a piece
on the launch grid, without a laptop, by hand first (§15). It is very usable on its own and with
an external keyboard, and velocity always counts. It also runs a small rig: it sequences
external synths and keeps the clock. It is **opinionated** (one way to do each thing, a small grammar that composes) and
it **rewards learning** it, as Lockstep does. Under all of that, a player trusts it on
stage, and it is built from open, small, tested pieces that other people can take apart and
reuse. It is made for its players, not only for its owner: what a significant group of
players value (step entry, editing a sequence) is not traded away for one player's habits.

What it is for, in order, for trade-offs: the three kinds of solo set, with none traded for
another; then, lower and in this order, an external keyboard as the controller, sequencing
external gear, being driven multitimbrally by an external sequencer, and MPE input; then
jamming with others. Where the music comes from: phrases recorded live and generators (as
sources, such as `melody` and `seq`, or as processors, such as `euclid` and `arp`), the two
mixed, usually; then the keys played by hand, at their velocity (an external keyboard's, or the
one set for the panel's keys, which sense none).

## §1 The unit is the truth

Host tests are necessary, never sufficient. A feature is done when it has run on the unit
(RAM-run, observed through lab or by ear) as well as on the host. Measure on the unit;
don't estimate from the host (its timing is fiction). Record what was observed, with the
build, in the commit or HANDOFF.md. The suite that runs on the unit (`make unit-test`, one
last line, `ALL PASS`) must pass before a file is installed on the unit's disk, before a change
to `msdk/ui.h`, the record seam or the song format is called done, and at the end of each
autonomous period. A flaky check counts after three clean runs
in a row.

## §2 Never lose the unit, always come back

Shuttle is files in its own folder on Hako's disk: it flashes nothing and writes only in
`SHUTTLE/DATA/`. Every way out of it works (three power clicks, the watchdog back to the
launcher, the launcher's own way back into a set). Hako owns the loader and the boot menu, and
the way back to Sonicware's firmware stays Hako's (its PRINCIPLES). New builds run from RAM
(`make run`) before they replace a file.

## §3 The audio block is sacred

64 frames at 48 kHz is 1.33 ms, every time. Everything else -- the screen, the disk, USB --
gives way to it. Work that can't fit is split, deferred or dropped (the screen draws in
slices; the governor drops a voice rather than a block). A late block is a bug.

## §4 Everything has a cost, and Shuttle knows it

Each module's cost is measured, not guessed (`tools/bench.py`). The player sees the cost
before playing (the cost line, "room for N voices") and sets polyphony on purpose. Surprise
voice stealing is a failure of this principle. The order: protect the audio above all; at the
margin, ask, then allow (the over-budget prompt); and keep a visible hard limit right at the
edge (the governor).

## §5 Never lose a note to an edit

Changing a module, a patch page, a track or a scene while notes are held must not cut or hang
them: held notes move to the new engine, note-offs always arrive, panic (NO held + OK, CC 123)
always works.

## §6 Changes land on the grid

In performance, what you ask for happens at a musical moment (the launch grid: bar by
default). A tap chooses, and the change waits; a double tap of the same target is "now"
for that one; OK is "now" for all that waits. NO held + the target takes that one off; NO
tapped calls everything off. Stopped, changes are immediate.

## §7 One gesture grammar

The whole of it is in `docs/ux/PLAN.md` section 2 (agreed 2026-11-16; the unit follows as it
is built). Its shape:

- **Two faces, one shift.** The face says what the five buttons and five encoders are: SOUND
  (the focused chain's stages and page) or SET (the tracks: mutes and levels). TRACKS tapped
  flips the face; held, its buttons pick the tracks (a tap: focus; the focused one: the set)
  and the black keys are targets (mutes, states, scenes). KEEP held is the only other shift.
- **The keys are notes unless a shift is physically held.** A latch moves the buttons and
  knobs; it may change what the keys do only while the screen always shows it (half select:
  the bottom bar turns violet). Nothing is written unless REC is lit.
- **Hold a thing and act on it:** turn (its knobs), OK (switch it), REC or PLAY (that button,
  for that track), KEEP held + a target (keep it there). The same verbs mean the same things
  everywhere.
- **OK is yes and now. NO is no,** and a NO never destroys anything; NO held + a thing is
  "not that one".
- **One timing window, the double tap, and it only ever means "now"** (§6). A tap and a hold
  are told apart by whether anything else was pressed or turned meanwhile, never by a clock.

New features use the grammar rather than adding new kinds of gesture (§18 sets the budget).
Panel gestures live in `msdk/ui.h`; behaviour in the app.

What the grammar should reward, in order: **composition** (knowing two gestures gives a third
for free), **muscle memory** (whatever is played has a fixed physical place that doesn't
depend on the screen's page), **speed from blank** (§14), and **depth** under the surface
(holds, latches, combinations) for those who learn it.

## §8 Small, readable, one file per idea

Plain C99 for the app and the module SDK (C++17 allowed in modules), one file per idea is fine, no frameworks, no heap on the unit.
Comments say why, briefly. Someone should be able to read the whole of a part in an evening.

## §9 Break freely until the first public release, then append

Until Shuttle is public there is no backward compatibility: song files, `SET.CFG` and the module
ABI change when the design needs it, and old files are refused rather than half-read (the
owner's call, 2026-11-28; the demo songs are kept current by `tests/host/demos.py`). From the
first public release, formats and the module ABI grow by adding: older songs load, older
modules run (`abi >= N` checks), and a format change ships with the reader for the old one and a
test that loads an old file.

## §10 Every part stands alone

Shuttle stands on Hako and doesn't reach into it: what is general goes to Hako as its own change
(its repository, its tests), and nothing of Shuttle's goes into `hako/`. The module SDK
(`msdk/`, `modules/`) is documented and usable by someone who writes only a module; the host
build and the web build use the same sources as the unit.

## §11 Open by construction

Our code MIT; code from others keeps its licence and is listed (THIRDPARTY.md); no GPL on the
unit; nothing of Sonicware's (bytes, addresses, artwork, photos) in the repository.

## §12 The person comes first

It is someone's instrument and someone's room: headphones on the sync output, microphones on
the audio interface, a shared machine. Never record what isn't the unit, never use cameras,
keep builds to four jobs, ask before anything hard to undo.

## §13 One way, learned once

The instrument is opinionated: each thing has one way to do it, and the ways share the
grammar (§7). Going outside it (a new kind of gesture, a second way to do the same job, a
special case for one module, on the panel or on the screen, where a module's picture is a
view kind it declares and never a check of its name) needs a strong reason and a payoff that is worth it, written in
JOURNAL.md, because every exception is something more to learn. A module never takes a
panel button: recording, yes and no belong to Shuttle, which tells the module (the record
seam) and shows its state. Flexibility is welcome
inside the structure (any module on any track, a generator as a source or as a processor), as
far as the panel and the DSP afford it.

## §14 From blank to a groove, fast

A set may start from an empty song, so that path is the one to polish: making a track
sound, recording a phrase, setting a generator going. How fast an experienced player gets
from nothing to a groove is a measure of the design; a feature that slows it down needs a
good reason.

## §15 Hands first; a look at the screen pays

Playing is done with the keys, buttons and encoders, by muscle memory, and read from the LEDs:
a timed gesture (on the beat) never needs the screen, and nothing needed in the middle of a
gesture is readable only there. The screen is the next tier, the rarer look, so a look must
pay: it answers what you need now, without a modifier held, and it is **informational,
relevant and dense**. Every field has a fixed place and width; nothing moves, resizes or opens
and pushes others aside (a message over the body's foot, which goes by itself, covers and
moves nothing); it reads at arm's length. It may lead for setup and sound design. The three LEDs beside the buttons each say one thing: REC's, that something is
being written (the beat while playing, quick blinks armed, lit recording); TRACKS's, the SET
face; OK's, that something waits for the grid or is asked.

## §16 Commit to it

As with any instrument, what is played is played: there is no undo for mistakes, and a slip
becomes material. Small slips have small tools (a step edited, NO held while recording). What
you mean to come back to is kept on purpose: a state, a scene, a saved song. There is **one
BACK** (TRACKS + NO), one step deep, for the last destructive act only: a take, a wipe, a
module swapped, a song loaded or started, a state or scene overwritten. Pressed again it puts
the act back, so a BACK by accident costs nothing. There is no ring of points, no redo beyond
that, and no restore of one track.

## §17 Each module earns its place

The modules on the unit are a curated set, not a catalogue: each has a role no other covers,
a digital character of its own (what a float DSP does well, not an analog imitation), and a
cost that keeps playback fluid (its envelope: how many voices fit, how far its cost swings).
A module that doesn't earn its place is moved off the main list or cut; a missing role is a
gap to fill. Listening decides (blind A/B rounds, play testing).

## §18 Saturation

The device holds what it can hold: thirteen buttons, five encoders and 37 keys were full
before this rule was written. So the vocabulary has a budget (`docs/ux/PLAN.md` section 3:
two shifts, six gesture forms, one timing window, four cells (table 2.7's columns) for the busiest control, four
pages a module, three named exceptions, no key that isn't a note with nothing held), counted
by a tool from the gesture table and failing the host suite when over. To add something,
remove something, in the same commit, and say which.

The screen has a budget beside it: its regions are fixed (DESIGN.md 3, the screen), a field
earns its place by being read, and a new field takes its place from something shown today,
in the same commit, saying which. The body, the module's picture, stays the largest region.

## §19 Count what must be remembered

Speed is half of a gesture's cost; the other half is what a player must hold in their head.
`tools/perform.py` reports both: a journey's person-seconds, and its vocabulary (the distinct
rows of the control table it uses), with the whole instrument's beside it. A second spelling
of one act is a row more. A change is judged by how fast it reaches the end point and by how
hard the instrument has become to master.
