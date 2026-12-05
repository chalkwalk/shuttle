# Perform: up to five tracks, played live

Design for turning Shuttle (app) into a multitimbral instrument you can perform a set
on alone: drums from a sequencer or euclid, pads from a chord or harmony part, a lead played
live, external synths (a Bass Station, an Uno Synth Pro, an opsix: any) driven over MIDI,
and external audio through the effects. It works the other way round too: an external
sequencer (a Squarp Pyramid, say) can play the unit as a multitimbral MIDI instrument, one
channel a track. Agreed 2026-10-30; this is the plan, not yet the code, and it will change
with play testing (the panel overlay is updated once it settles). The control grammar
comes from Lockstep's (scope + verb, hold or latch, quantised by default).

> **Since the rethink (2026-11-16):** the gestures named here (MENU, SAVE, TAP, MEMORY, Setup, track
> scope) are the old panel's. The panel today is the README's "Panel names", the manual by task
> `app/README.md`, and the journeys `docs/CUJ.md`; the design reasoning here still holds.

> History, partly: this was the design of 2026-10-30. Since then the track scope moved to the
> black keys (5 tracks, 5 states, 5 scenes; docs/GRAMMAR.md, 2026-11-08) and the white keys play in
> key; where this page says seven states, eight scenes or white-key states, the player's manual
> (README.md, app/README.md) is right.

## Tracks

- Shuttle has **five tracks**, one per stage button and its LED. A track is a chain:
  SOURCE (a generator, or the keys) -> MIDI FX -> VOICE (an engine) -> INSERT (an effect).
- After the tracks: **two sends** (shared effects, A and B) and the **master** (level, limiter).
  A track's send levels set how much of a copy goes to each; the track itself is untouched:
  `out = sum(track) + ra * A(sum(track * a)) + rb * B(sum(track * b))`. On a send an effect is
  wet only, and its `mix` knob reads `return` (ra, rb). Until 2026-11-01 a send was a split
  (`1 - a - b` stayed dry); saved numbers carry over, so a track at send 100 with return 30
  has its dry about 3 dB up on what it had.
- **Any track may be MIDI only**: no VOICE, its notes go to MIDI out (channel per track).
  It costs next to nothing, so "one expensive synth and four MIDI tracks" and "five cheap
  synths" are the same structure.
- **A track may play AUX IN** instead of an engine: VOICE set to `aux` takes the stereo
  line input, with a cheap tone stage built in (gain, and a 3-band EQ: low shelf, a
  sweepable mid peak, high shelf, Baxandall-like), then the track's insert and send as any
  other. A track can be only that (effects on external audio), or both halves of an external
  synth: its SOURCE / MIDI FX play the synth over MIDI out and the synth's audio comes back
  on AUX IN. With `clock` on SYNC IN (pulses on AUX IN's tip), `aux` and the looper take the ring only, on both sides (a Pocket Operator's audio).
  (Built 2026-10-31 as a simpler first step: gain and three fixed bands split at 250 Hz and
  3 kHz, +-15 dB each, about 1.7 % of a block. The sweepable mid peak is still to do.)
- An **empty track** (nothing in SOURCE or VOICE) is off: no cost, its LED dark.
- **Old songs** load as track 1 (FX A the insert, FX B the send at 100 %), tracks 2-5
  empty. The song file gets a version line and a block per track.
- Per track, on its MIX page: level, pan, send, **voice limit**, MIDI in channel, MIDI out
  channel and mode (today's `mout`), transpose, its four performance controls (`to` as the
  LFOs'), protected (see the governor). Global pages stay: tempo, clock, meter, LFOs, the
  wheel and pressure, Shuttle settings.
- **External MIDI**: each track listens on its own channel (track n on channel n by
  default); a track set to `omni` takes every channel; an MPE track takes the zone.

## Two scopes

**Edit (no modifier, as today)**: the five buttons are the stages of the **focused track**
(OSCILLATOR = SOURCE, ENVELOPE = MIDI FX, FILTER = VOICE, EFFECTS = INSERT, ARPSEQ = MIX;
EFFECTS + ARPSEQ together = the sends, which are the set's). The title bar shows the track
(`T2`). Setting a set up happens here.

**Track scope (hold MENU; double-tap MENU to latch it, one tap to leave)**: the
five buttons are the tracks and their LEDs show them. A latched scope works exactly as one
held down. Playing a set happens here.

Rules, kept as fences (so the grammar stays learnable):

- What you hold says *what* you act on, the key you press says *which*, the verb says
  *what to do*. A combination with no meaning does nothing; it is never borrowed for
  something unrelated.
- **Changes land on the launch grid** (next bar by default). **Double-tapping** the key
  fires it now, in time (generators keep their phase). Tapping a waiting change again
  cancels it.
- A double-tap on a stage button means something only in track scope; in edit it stays a
  stage button (press again: next page). A long press means something only on operands
  (keys, track buttons), never on MENU.
- Cost follows use: a mute is 1 key latched, 2 held; states and scenes 2; setup more.
- While the transport is stopped, changes apply at once.

## Track scope gestures

| Gesture | Does |
|---|---|
| tap track n | mute / unmute on the grid (LED blinks while it waits); double-tap: now; tap while waiting: cancel |
| hold black n + tap black m | key group: the keyboard plays n and m (and more, tapped while n is held); MENU lets go (2026-11-07: was on the track buttons, where muting two made one by accident) |
| track buttons together | each mutes |
| hold track n + encoder 1-4 | that track's four performance controls |
| hold black n + encoder 1-4 | track n's strip: level, send A, send B, pan (2026-11-08: was black 6-9, mixer pages) |
| TYPE, encoders 1-4, nothing held | the levels: tracks 1-5's, so a column is a channel strip: the button its mute, the knob its level (2026-11-05; the focused track's own are on MIX's `level` page) |
| TYPE, no track held | its pan |
| black keys 1-5 | focus track 1-5: the keyboard plays it, edit's stage buttons edit it |
| white keys | play the focused track in the song's key: white n = degree n (2026-11-08, [GRAMMAR.md](GRAMMAR.md)) |
| MEMORY + | an undo point of the song, in RAM (on release); a track's own was dropped (2026-11-11, the review 1.7: a state keeps a track) |
| MEMORY - | back: tap to the last undo point (again while it waits: one further), hold to as saved; on the grid; track n held: that track as saved |
| hold MEMORY + then MEMORY - | undo the last going back, song or track (again: undone) |
| black keys 6-10 | the focused track's states 1-5 (hold track n, or black n, to aim at track n) |
| black keys 11-15 | scenes 1-5; double-tap: now |
| SAVE + a state or scene key | store it there (OK to overwrite one in use, MENU cancels; an empty one: a copy of what plays, what "next free" was) |
| Setup, master page, `changes` | the launch grid: now / beat / bar / 2 bars / 4 bars, kept with the song (was black 1-5) |
| OK | fire every waiting change now |
| OK twice | all notes off (panic), waiting changes dropped; not if the first OK fired something |
| UP / DOWN | the focused track's transpose (octave, as today's keys) |
| hold TAP + track n | relaunch: its generators restart from their first step, on the grid |

A performance control sits on top of its knob and leaves the knob's value alone: the knob, or a
state moving it, and the control both count. Each has `to` and amount on MIX (`ctl1 to`, `ctl1 amt`:
the focused track's), a place 0-100 turned here, and works on any track. They are saved on the track's
`Q` line; states don't hold them. With an LFO on the same parameter of the focused track, the LFO wins.

Outside track scope MEMORY - / + still choose songs (a song is the whole set), SAVE saves
it, TAP is tap tempo and held TAP the transport, OK all that waits, now (it was the latch until
2026-12-03: a held chord is now the `hold` module's).

**Muting** is a gate on notes after the MIDI effect, so MIDI tracks work the same way: no new
notes start, and notes already started get their offs, so nothing hangs on a synth. Tails ring
out (OK twice stops everything at once). CCs still pass, and sources and generators keep
counting, so unmuting rejoins in time. A chord held by `hold` has no
off coming: it ends with the mute and comes back on unmute. `aux` has no notes, so it fades.

**Key group**: by default the focused track. A group stays until you pick another, also when
the focus moves (black 1-5 once). Black n twice quickly pins the keys to track n (a group of
one), to play it while working on another; twice again, or MENU once, the keys follow the focus. A group is made on the black keys
(hold black n, tap black m; white keys until 2026-11-08), not the track buttons, since 2026-11-07. Two tracks
with differently set euclids from one chord is the case for a group of two.

## States and scenes

- A **track state** holds that track's parameters, bypasses and transpose (a `hold`'s chord is parameters too; not
  the set's: tempo, master and send B's return stay as they are):
  today's per-song scenes become per-track states (7 a track), glide included.
- A **scene** holds a state number and the mute for each track.
- **A scene is a floor; live changes sit on top.** Recalling a state on one track
  "deviates" it: the next scene launch leaves deviated tracks as they are. Launching the
  scene that is playing clears the deviations (back to the scene as stored). So scenes
  move the set between sections while what you changed on a track by hand stays.
- Stored with the song. A state not yet used starts as a copy of the one you left.
- Making a song: play a section, store it as a scene (MENU + SAVE + an empty black 11-15);
  then for each track to change, MENU + SAVE + an empty black 6-10 (a copy) and edit;
  store the next scene; and so on. Nothing to pick by number until you navigate.
- A `hold`'s chord and settings are part of a state. Its chord is silent while the transport is
  stopped (after a stop, after a load) and sounds on the start; a chord played by hand while
  stopped sounds at once.

## LEDs and screen

- Track scope LEDs: **on** playing, **off** muted (or empty), **blinking on the beat** a
  change waiting. TAP's LED keeps the beat.
- Track scope screen: five columns, each with the track's name (its VOICE, or `midi`),
  voices in use / limit, level, its state number (`*` when deviated), mute, what waits with
  a countdown in beats, and its cost; the focused track amber, the key group cyan. The
  encoders' cells show level, send, pan and control 1; with a track held, its four controls
  named by what they move.

## Cost: knowing what fits

The aim is to set polyphony yourself and know it fits, instead of Shuttle stealing voices
while you play.

- **Measured on the unit.** A bench mode plays each module alone, at 1, 2, 4 and 8 voices
  with repeated attacks (the costly moment), and keeps the **peak** cycles a block (peaks
  lose voices, not averages). Effects at their defaults and at their costliest settings
  (grains' density, the delay's time). macro once per model; modal ringing (it sleeps
  when quiet, but the estimate is for when it doesn't). Results go to `COSTS.CFG` on the
  disk, keyed by module name and file checksum (TI and GCC builds differ).
- **A track's cost** = engine base + per voice x its voice limit (macro: by its model) +
  its insert. MIDI modules count as about 0. The send, the master and Shuttle's own work
  are fixed.
- **The budget** is the block (1.33 ms) less Shuttle's fixed share. The screen must give
  way first: drawing is cut into slices that wait when the modules are busy (a frame
  later costs nothing; a late block clicks). Today a worst region takes about 0.78 ms,
  which is why the safe module share is about 65 %; with slices it should reach ~80 %.
- **Shown before you play**: choosing a VOICE or changing a voice limit shows `room for N
  voices` (what the budget leaves after the other tracks at their limits).
- **The title bar colour**: the sum of every track at its limit, against the budget:
  **green** below 75 %, **yellow** 75-100 % (a voice may go if everything peaks at
  once), **red** above (likely to). A thin bar shows the live peak.
- **Refined while playing**: Shuttle times each track every block and keeps a slowly
  decaying peak (half in 30 s) while every voice of the track is in use. More than the
  table counts at once; less after 4 s of it, plus a quarter for a margin. In RAM only:
  a new engine or voice limit starts again, and nothing goes to `COSTS.CFG` yet. The
  governor still compares with the table, so a track's overweight stays visible to it.
- **The voice limit is enforced by Shuttle**, before notes reach the engine (the oldest
  note gives way), so it works for every engine without module changes.

## The governor (only for real overruns)

When a block runs late anyway, or the panel gets no turn (no wait in 0.34 s while the screen had
no more than its floor, nothing drawn for 0.5 s, a turned knob unseen for 0.1 s), Shuttle takes a
voice. (A page drawn while playing fills the slack on purpose: no wait then is not starving, and
cut 20 notes in 30 page changes at 66 % until 2026-12-05.) Since 2026-11-23 (the user:
the old order "assumes people work a certain way"; the plan with a second opinion from Gemini's
orchestrator) it chooses by what the note frees and how much it is missed, not by number:

1. **What a note frees**: the track's engine time this block over the notes it holds (the
   insert's time is not the engine's). Under 1 % of a block it isn't worth a cut. An engine whose
   note-off ends nothing (`MOD_F_ONESHOT`: drums, wavedrum, the sampler's slices) is never asked:
   its cuts freed nothing and showed as a lull in the beat. None worth it: the dearest engine.
2. **How much it is missed**: more on a louder track, four times more for a key held on the
   panel, on whichever track.
3. **The note**: the track's oldest not under the fingers, else its oldest.
4. **Then the track's voice limit** drops to one under what it held, so its next note takes the
   oldest's place instead of the load piling up again; a voice comes back every 3 s without a
   cut. Not on the focused track. gm counts its ringing releases within that limit too.

It says so (`late: T3 to 2 voices`, the title bar red) so the estimate can be fixed. The panel
first: each trigger still cuts at once, as before (a slower panel was judged as bad as a
glitch, the user 2026-11-23); `tools/latelog.py` reads the last 8 cuts and why.

## Work, in order

Each step tested on the host (tests/host) and on the unit (lab), then committed.

1. **Encoder acceleration** (small, on its own): see below.
2. **Slot timing and bench**: per-slot peak cycles in Shuttle; the bench mode; `COSTS.CFG`;
   the measured table in this file. Useful at once: real voice counts per engine.
3. **Screen in slices** that yield to audio; the module budget raised.
4. **Voice limit** per chain, enforced in Shuttle.
5. **Tracks**: five chains, per-track insert, the shared send, the mixer, the song format
   (old songs as track 1), per-track MIDI in / out channels, MIDI-only tracks, `aux`.
6. **Track scope**: MENU hold / latch, mutes, focus, LEDs, the track screen.
7. **The launch grid**: the queue, double-tap now, OK, cancel, the countdown.
8. **States and scenes**: store, recall, deviation, glide.
9. **Key group, relaunch, per-track transpose and performance controls.**
10. **Cost on screen and the governor**: `room for N`, the title colours, the policy above.

## Next: what it is for (2026-11-05)

The user's steering of 2026-11-05 (PRINCIPLES north star, §13-§17; GOALS part 7) puts phrases
recorded live and generators at the centre, from a blank start. Steps 1-10 above are done;
this is what that steering opens, in order. Each is proposed, not agreed in detail.

1. ~~A take's length set by the recording~~ (GOALS P2): done 2026-11-05, seq's `loop` mode (the
   user's choices: the first key starts it, back to its bar; OK ends it at the bar being played;
   at 64 steps it ends itself; on a seq with steps it is dub). Set-first-then-fill (`length`,
   then dub/live) stays.
2. **Generators as processors of a phrase** (P3): `arp`, `chord`, `metric`, `scale` and, since
   2026-11-05, `euclid` work as MIDI FX (euclid's rhythm over the notes a phrase holds: a seq of
   chords with full gates); `turing` and `melody` are sources only. Next candidates: `turing`
   over a phrase's notes; the variation MIDI FX (CURATION.md).
3. **Blank to a groove** (P5, §14): a scenario that times it with the lab (new song, a drum
   track, a recorded bass, a generator, playing), then the slow steps polished. Begun
   2026-11-07: `tools/perform.py` counts what each step asks of a *person* (presses, holds, turns,
   detents, looks at the screen; `human.md`, dearest first, with rough seconds), not the script's
   time. First pass: a new song took 15 presses past the saved songs, now **MEMORY - and +
   together** (the first free number). Left, dearest first: a pad's shape (wavetable: attack,
   release, cutoff, ~120 detents), the key and mode (Setup, 5 pages down), a held euclid
   chord on mallet (voices on MIX, the chord into `hold`). Not counted, and what a person pays most:
   the gestures to remember (21 holds in a take: MENU + SAVE + a key stores a scene, three at
   once; buttons 4 + 5 the send; TAP + SAVE the transport), and the user's own (2026-11-07): the
   key group's pin / group / unpin / ungroup flow is awkward (to come back to). Scored again by
   the user's grip model (a grip is up to half a turn, 10 detents; KLM's mental step for a hold):
   about 168 person-seconds a take. Undue costs found: (1) pages stepped one way only (MIX's 8,
   Setup's 11, remembered where left): the page jump (a stage button held + TYPE) and the aim
   (TAP held + an encoder) exist, but the script, like a newcomer, didn't know them; (2) exact
   values on long ranges (envelope times, cutoff: ~4 grips and a landing each); (3) three-button
   chords (MENU + SAVE + a key stores a scene); (4) MENU held + a white key for every change of
   track.
4. **The curated set** (P7, §17): [CURATION.md](CURATION.md) has the criteria, what the user
   decided on 2026-11-05 (polysaw shelved, one `fm`, macro's best models out, gm smaller) and
   the gaps (a variation MIDI FX, phase distortion and wavefolding engines, mono modes).
5. **The rig** (P6): a MIDI-only track driven by `seq` and the generators as well as an engine
   is (timing, note lengths, latch); the clock out (docs/STAGE.md stage 2).
6. **Hands and LEDs first** (§15): a pass over what can only be read on the screen in the
   middle of a gesture, and what the LEDs could say instead.

## From playing, 2026-11-14 (proposals, not agreed)

The user's notes from a night with drone, organism, weather, speech and fold. Fixed at once: the
speech drone, wind's whistle glide, the page dots. These wait for a decision:

1. **A bigger share** (the user: "one track ends up too quiet, even when turned all the way up ...
   I have hit [this] on quite a lot of devices"). A track's level stops at 100; with a modifier
   held (proposal: the track's own key, as for its strip, or TAP) turning on past 100 turns
   every other sounding track down instead, by the same step, so the track takes a bigger share
   and the sum doesn't climb into the limiter. One undo point for the whole move (MEMORY -), and
   the status line says it: `T4 louder: others -3 dB`. A cheaper first step to try: levels to
   +6 dB (100 is unity, past it headroom the master limiter guards), but that loudens the whole.
   **Done (2026-11-14)** in the strip (the track's key held + encoder 1): past 100 the other
   sounding tracks go down by the same ratio (their balance kept, empty ones left), the status
   `T4 louder: others -3.0 dB` for the move. BACK (TRACKS + NO) puts every level back as before
   the move, again forward (2026-11-27, the user's call on the review's 14).
2. **The black keys in the latched scope** (the user: tried to play them chromatically there).
   Options, cheapest first: (a) the status line says once, on latching, `black keys: tracks,
   states, scenes`; (b) the screen's key strip in the scope labels the black keys (T1-T5, s1-5,
   S1-5) in the track colours; (c) the first black-key tap in a latched scope that would change
   something asks nothing but flashes the label of what it did, so a slip is seen and undone.
   **Done (2026-11-14), (a) and (b):** latching says `black: T st sc  MENU: leave`; 3 s on, and
   whenever the bar has nothing to say, it shows the song's key and the black keys as three
   groups of five (`T 12345  st 12345  sc 12345`), the focused track, its state and the scene lit.
3. **Polyphonic whistles** (weather's wind; the user: "polyphonic gliding wind whistles through
   chords, but not the only trick"). Each whistle is one narrow band-pass a side on the wind's
   own noise (the noise is shared), about 0.3-0.5 % of a block each against wind's 2.2 %: four
   whistles about +1.5 %. Each held key takes a whistle, which glides from where it was (the
   nearest free one: chords then slide voice by voice); letting go, it dies with the gust and
   falls back to its edge. With no keys it is today's wind. **Done (2026-11-14)**, with one
   change: let go, a whistle keeps its note while it dies (as the one whistle did), rather than
   sliding back to its edge, which would sound as a siren.
4. **Reverb `input`** (the user: "40 % on the reverb used as a send: should be zero"). It is the
   gain into the tank (0.05-0.40), not a dry level: at 0 the reverb still sounds (quieter); the
   dry level on a send is `mix`, held at 100 as the return. **Done (2026-11-14): named `drive`**;
   old songs keep its value (a renamed parameter keeps its place, app/modfiles.h).

## Today's shift uses, moved

MENU held stops being a general shift; where its uses go:

| Today (MENU held +) | From now |
|---|---|
| stage button: bypass | hold the stage button + OK (OSCILLATOR + OK on MIDI FX's pages: that) |
| TYPE: the stage's level | hold the stage button + TYPE |
| 1-4: fine (a tenth) | gone: the encoders accelerate instead (below) |
| OK: all notes off | OK twice in track scope |
| UP / DOWN: transpose | the same, in track scope (now per track) |
| white key n: song n | MEMORY - / + (outside track scope) |
| TAP: clock source | MIX's `clock` only |
| SAVE: first free number | MENU + SAVE with no key: the same |
| MEMORY - / +: scene | scenes on white 15-22, MEMORY - / + in track scope |
| TYPE: finish the glide | turning a knob or SAVE (as today) |

## Encoder acceleration

All encoders (1-4, TYPE where it sets a value): turned slowly, a detent is a fine step;
turned fast, a coarse one. Speed is how many detents came the same way in the last 0.2 s
(sdk/ui.h `ui_accel`): one (under about 10 a second), a quarter of the old step (0.25 % of
the range, or 1/64 of an octave for exponential ones); 2-5, the old step (1 %, 1/16
octave); 6 or more (over about 25 a second), four times it. Integer parameters move by 1,
or 4 fast when they have more than 32 values. Done (1); thresholds to tune by hand.

## Measured (tools/bench.py, 2026-10-31)

Peak share of a 64-frame block (1.33 ms) on the unit, GCC builds, notes struck again and
again (app/COSTS.CFG holds the raw numbers; `tools/bench.py --out` makes it again).

| Engine | idle | 1 note | 2 | 4 | 8 | per voice | notes |
|---|---|---|---|---|---|---|---|
| polysaw | 0.3 | 2.5 | 5.1 | 9.6 | 19.2 | 2.4 | |
| wavetable | 0.4 | 2.6 | 5.1 | 10.3 | 20.0 | 2.5 | |
| fm2 | 0.5 | 2.4 | 5.0 | 9.1 | 9.4 | 2.3 | the matrix engine, two operators (2026-11-02) |
| fm4 | 1.1 | 5.7 | 10.1 | 18.6 | 18.6 | 4.4-4.6 | the matrix engine (2026-11-02; the old one 14.7 at 4) |
| acid | 3.9 | 4.0 | 4.0 | 4.0 | 4.0 | - | mono |
| modal | 1.7 | 30.3 | 30.8 | 30.6 | 30.8 | - | all modes once struck; sleeps when quiet |
| drums | 0.2 | 4.4 | 8.5 | 12.8 | 22.1 | 2.2-4.2 | a note a drum |
| macro | 0.2 | 45.3 | 45.2 | 45.3 | 45.7 | ~11 an instance | 4 instances (MIX voices); a free one sleeps once silent, but notes struck in turn wake them all |

| Effect (FX A) | cost |
|---|---|
| delay | 1.1 |
| drive | 3.1 |
| tape | 4.9 |
| reverb | 6.4 |
| chorus | 6.4 |
| grains | 8.1 (defaults: 12 grains/s, 120 ms) |

So: cheap poly engines cost about 2.5 % a voice, a track with 8 of them about 20 %; modal
and macro are fixed costs once playing (about 31 %, and 11 % an instance), which the cost
model takes as the base: MIX voices bounds macro. Still to do: effects need their costliest settings measured too (grains' density, reverb's size).
