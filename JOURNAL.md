<!-- SPDX-License-Identifier: MIT -->
# Journal

The story: what was tried, what failed, why things are as they are. Newest last. Read it before
"simplifying" something that looks odd.

## Before this repository

Shuttle began, on 2026-10-29, as the **rack**, one of the apps of the elz_1 project (a
reverse-engineering and custom-firmware project for the ELZ_1, private). It grew there into the
five-track instrument this README describes: the module ABI, the chain per track, the cost line
and the governor, the grammar's rethink (2026-11-16, docs/ux/PLAN.md), the looper and the
bounce, songs by name, the second deck, song lists. The reasons behind each of those are in the
design documents in `docs/` and `docs/design/`, which came across with the code.

In November 2026 the platform under it (the loader, the launcher, the SDK, the `hako` command)
became its own clean-room project, **Hako**, and the rack, renamed **Shuttle**, moved into its
own repository on Hako's SDK, with Hako as a git submodule (2026-11-28).

## The written history

This repository's history was written at the move: a few commits, each built and tested from
its own files, in the order the parts grew (the modules and their SDK, the app, the tests, the
web build, songs, the documents). They are not the day-to-day commits of elz_1, which stay
there, and their dates are the days those parts reached the state committed. One thing is
anachronistic on purpose: every commit builds on the Hako submodule of the move, though most of
the work was done on elz_1's own SDK before Hako existed. The submodule is what a checkout of
any commit can build with.

## 2026-11-28: on Hako

- **The rename.** "rack" was the app's working name; it became Shuttle in the code, on the
  screen (the splash says "Shuttle on Hako") and on the disk (`SHUTTLE/`, `SHUTTLE.CFG`,
  `SET.CFG`). Shuttle never reads `RACK/`: old songs come across once with
  `tools/convert_rack.py` (songs/README.md).
- **The demo songs** are files in `songs/demo/` with ids from `DE000001`, so copying them never
  replaces an owner's songs, which count up from `00000001`; the song counter jumps past them.
- **Path buffers** grew from 40 to 64 bytes (`PATH_LEN`): `1:/SHUTTLE/DATA/PATCH/...` is longer
  than the rack's paths, and the trash test overflowed the old ones.
- **"No modules"**: with no `SHUTTLE/MODULES/` Shuttle starts silent and says
  "no modules in SHUTTLE/MODULES" on the status line (40 characters, checked to fit the screen).
- **The unit scenarios** moved to `tests/unit/` and run under `hako test`, which holds the unit's
  MIDI port for the whole run. A script that ran another as its own process (perf_check,
  sampler_unit's sendsample) waited forever for the port: perf_check now runs after the suite on
  its own, and sendsample is called in the same process.
- **The release** measures its room on a disk made like the unit's, beside Hako's files and the
  stock synth's file. Hako's default disk no longer carries its example apps (the owner: they
  only take room). With the recorded TimGM6mb font, about 650 KB stay free beside STOCK
  ([docs/GMFONT.md](docs/GMFONT.md)); the plan had guessed it wouldn't fit.

## 2026-12-03: screen v2 and the principles

The screen had become necessary to more and more of the instrument, so it was redone in seven
stages (docs/design/2026-12-02-screen-v2-design.md), each judged by the owner as a blind round
of screenshots from the unit. The owner restated what Shuttle is for at the start of it, and
the principles followed, in this commit:

- **The north star**: an all-round groovebox for three kinds of solo set, equally (prepared,
  semi-improvised, improvised), not improvised sets from nothing first. A prepared set (a set
  list, scenes and mutes) had been served for a while (song lists, the second deck, the cue);
  the north star now says so. Velocity always counts: the panel's keys sense none, so they
  play at a velocity you set; the rig is lowered and ordered (a keyboard as the controller, then
  external gear sequenced, then driven by an external sequencer, then MPE).
- **§15** "Hands first; a look at the screen pays": the screen was "confirms and shows state";
  it is now the second tier, so what it shows must be worth the look: informational, relevant,
  dense, in fixed places, at arm's length, without a modifier held.
- **§18** gains a screen budget beside the gesture budget: a new field takes a place from
  something, as a new gesture takes one from the vocabulary.
- **§7**: a latch may change what the keys do if the screen always shows it. Half select did
  already (the black keys the grid, the white the scale); the bottom bar, always shown and
  violet in half, is what makes that honest.
- **§13** names the screen: a module's picture is a view kind it declares (module ABI 2.3),
  since the host's checks of module names went in stage 5.

## 2026-12-03: the latch became a module

Play testing a euclid arp on a latched chord, the owner found the latch nearly invisible on
screen v2 (a 1-pixel cyan edge) and one stray key from lost. A latched chord is often the
track's sequence (an arp's input, a drone's notes), so it moved into the chain as a MIDI module,
`hold` (docs/design/2026-12-03-hold-design.md): seen as a stage, saved with the song, each
state with its own chord, and lockable (`freeze`, with or without the keys passing over it).
The host's latch went entirely, with its special cases in mutes, states, recording and the
screen, and keys + OK was freed. Its rule, "what sounds is a function of now; only the
difference is played", came from the owner's question of what each change of setting should
do: a note that should go on is never cut or restarted by a setting, only by a key.

Two things the host had to learn: a MIDI FX added or removed behind `hold` must be fed what
sounds before it (the per-stage note table, `emit_`), or the chord is lost on a swap; and a
state's chord is parameters, as seq's steps are, because states keep only parameters. Songs
with a latch convert by `tools/latch_to_hold.py` (a generator in SOURCE moves to MIDI FX behind
`hold`; a seq can't have `hold` before it, so its latch is dropped and said). `hold`'s chord is
silent while stopped, as a latch was after a stop; but a chord latched while stopped sounded at
once and one in `hold` waits for the start, so a scenario that recorded a latched chord while
stopped (tests/unit/looper_from.py) now uses `drone`, which sounds with no keys.

## 2026-12-04: modules in states

Narrow Spiral's play test (2026-12-03): the owner changed a track's VOICE, switched scenes, and
expected the sound to switch back. It didn't: a module was the track's and a state kept only its
values. Now a state keeps its modules (docs/design/2026-12-04-modules-in-states-design.md), built in
an autonomous night from the shape agreed the day before. The one real decision was memory: the
module pool only grows until a song loads, so loading at every launch would fill it during a set
and the reload that follows stops the sound. So a module switched away from is parked: its memory
kept per track and slot, zeroed and created again on the way back (which is also what clears a
parked effect's tail), and every state's other modules get their memory when the song loads, or
behind while it is cued. On the unit, launching wavetable and fm states over a held chord six
times left no gap and no late block (tests/unit/state_modules.py).

## 2026-12-05: a mark outside the budget, and a fade at the bar

An autonomous night. perf_check had failed once in three with a late block while the user's set
played; tonight it failed twice in three. The late block log (tools/latelog.py, brought over from
elz_1 that night) said the pass before each one had drawn 0.34-0.46 ms with 0.2 ms of room, and
named no piece: whatever drew had never asked the budget. A probe in the host build found it, the
marks of a module's picture (seq's lit step, a ring's place, a meter). They were rate limited, so
they had looked cheap, but up to four step cells is a full piece. They now ask like every other
piece; three runs in a row passed.

The unit suite then failed bounce_states, which had passed the day before, and failed it on the
day before's build too. It was timing. The test's double tap on a state key sometimes crossed a
bar line, and its first tap then launched the state on the bar. A launch on the bar into
wavetable is a late block every time; into fm, or launched now, none. Measured on the unit:
wavetable's load is judged not to fit (its start-up timing includes zeroing its memory), so the
switch fades out first. From the panel's pass that fade counts as meant; from the audio pass at
the bar it counts as late. The first guess, that wavetable's estimate was too low, was wrong: it
is too high. The fix touches the audio core and was left for the owner (tests/unit/state_cued.py
shows it); bounce_states now taps early in a bar, which is what it meant to test.

## 2026-12-07: wavetable's banks on the splash

The owner noticed a wavetable bank often wasn't heard when turned to. Each bank was built a step a
block while the old one played: 0.4 s for a drawn bank, 2.2 s for one from the GM font, and a bank
turned past was finished before the one asked for, so up to 4.4 s with nothing on screen to say so.
A note in WAVE_DRUMS.md had ruled out building them all at start ("an acoustic bank takes 2.2 s"),
but that was the pacing, not the work: flat out a step is about 0.2 ms, a font bank about 0.35 s,
all twelve about 2 s. The owner took 2 s more on the splash. warm_starts already made wavetable's
2.6 MB shared block at every start, so it costs no memory; MOD_ABI 2.5 adds prepare(), called there
until it returns 100, its percent moving the bar under the module's name.

The same day, a measurement of what the font banks hold (64 frames each, from attack to loop end):
from our own font, strings, choir, reed and brass are one frame 64 times over (a 19 ms span, the
loop alone), piano four to ten distinct; from TimGM6mb, 1.1-2.5 s spans and 20-60 distinct frames,
but neighbours in string and choir differ by as much as the whole bank (an ensemble's beating,
caught frame by frame).

Then the banks were made from a note played instead (the owner's go-ahead): middle C held 2 s
through tsf, as gm plays it, every layer with its envelope, which is where our own font keeps a
sound's change of colour. gm's set-up for tsf on the unit went to modules/gm/tsfhost.h for both.
Two surprises: gm's tsf has only the unweaved stereo output (mono rendered silence), and a voice
needs a channel. Measured with tools/wtbanks.c, our font's string and brass went from one frame to
51 and 59 apart by 20 dB, choir and reed to a few; but string and brass, like TimGM6mb's
ensembles, now step between neighbours by about as much as across the whole bank: rough to scan.
Smoothing that (more periods a frame, or frames averaged) is the next question, by ear. On the
unit the splash's prepare took 1.07 s with TimGM6mb.

Then 16 frames a font bank, not 64 (the owner: most of the 64 were one frame, or noise). Each is
now the average of 8 snapshots over its stretch of the note, so a moment's beating doesn't make
the frame. The shared block went from 2.9 MB to 1.8 MB; the splash's prepare took 1.25 s on the
unit. Piano now moves smoothly (wtbanks: neighbour steps falling from -22 to -71 dB); our font's
string and brass still jump by up to -3 dB between neighbours mid-note: vibrato (12 cents at
5.2 Hz from 0.35 s) and layers detuned by 8 cents, against a snapshot that assumes middle C exactly.
