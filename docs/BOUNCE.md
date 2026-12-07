# Bounce, the sample pool and loops

The design agreed with the user on 2026-11-13: tracks are recorded into a pool in RAM, bar
aligned, and swapped for a loop of themselves on a bar boundary. The main use is to free
tracks and CPU; capturing samples to play comes from the same pieces. This file is the
design. `docs/CUJ.md` (A1-A8) has the journeys, and HANDOFF the state of the work.

> **Since the rethink (2026-11-16):** the gestures named here (MENU, SAVE, TAP, MEMORY, Setup, track
> scope) are the old panel's. The panel today is the README's "Panel names", the manual by task
> `app/README.md`, and the journeys `docs/CUJ.md`; the design reasoning here still holds.

## The pieces

| Part | Lives in | Does |
|---|---|---|
| **The pool** | Shuttle: `app/pool.h`, host-tested (`pool_test`) | The DDR below where apps load, free under Hako (~20 MB), in 64 KB chunks with an index. A sample is a named list of chunks, int16, mono or stereo. Chunks don't have to be contiguous, so the pool doesn't fragment |
| **Bounce** | Shuttle | Taps the mix, records the stems, swaps at the bar |
| **The loop track** | Shuttle: `loop`, a built-in VOICE like `aux` | Plays a bounce's stems in time, its dry stem to the sum and its feed stems into the send buses |
| **The recorder** | a module (ABI 17: pool calls) | AUX or resample into the pool: hold, threshold (start, or start and stop), bars, and retrospective (a ring of the last N bars) |
| **The sample player** | a module | Chromatic, slices, kit |
| **The pool page** | Setup | The list, memory used, delete, rename, stick save/load |

The order of work: the pool, then bounce and the loop track on the host, the cut-over blind
round, the unit, saving, then the recorder and the player.

## Memory

At 48 kHz, int16 stereo is 192 KB a second. The pool holds about **110 s of stereo** in
total: a 4-bar loop at 120 BPM is 1.5 MB; 8 bars at 80 BPM is 4.6 MB.

**Freed by reference.** A sample lives while some track state of the song (any of the five per
track) names it, or while it is the last bounce's undo. Re-bouncing a loop into a new one
replaces it in that state, so the old one goes at once (after the undo window: until the next
bounce). The pool page can delete by hand, and asks when something still names the sample.

## The signal path, and where a bounce taps

```
track: ... VOICE -> INSERT -> level, pan, mute fade, duck = dry
           dry ------------------------------------+
           dry x send A -> bus A -> A's FX (return) -+-> sum -> punch FX -> master -> out
           dry x send B -> bus B -> B's FX (return) -+
```

The sends are post-fader, so everything a track contributes is linear in its dry signal. A
bounce of the source tracks S records, from the next bar:

- **the dry stem** (stereo): the sum of S's dry;
- **per send bus**, one of three treatments (below).

It taps **before punch FX and the master**, which stay live on the result, so it sounds the same.

### The send buses: baked, fed or none

| Treatment | When | Stored | Exact |
|---|---|---|---|
| **Baked** | only S sent to the bus while recording | the bus's return mixed into the dry stem; the bus's return shut at the swap till its FX ring out | yes, but the FX can't be changed afterwards |
| **Fed** | a track outside S also used the bus, and S sent to it | a mono feed stem: the sum of S's sends into it; the loop track adds it into the live bus | yes, with a mono input to the FX |
| **None** | a track outside S used the bus, and S sent nothing to it | nothing; the loop track's send is 0 | yes |

A full bounce (every sounding track) is always all baked: **one stereo stem**.

**Settled by listening** (a blind round, `tests/unit/bounce_round.py`, the user, 2026-11-13): baked, the swap not heard;
fed, mostly not (once "the reverb decreases, subtle", set 2's delay; checked below); averaged, heard each time (the reverb or the delay changing level at the cut:
"acceptable if it were cheaper"); a mono feed and a stereo one the same (the reverb). So the rule
above stood: fed, mono, when the levels differ. **2026-12-06, the owner:** fed for every shared bus S
sends to, equal levels included (averaging was the one heard at the cut); averaging is left only
for `bounce_force`'s comparisons.

**Mono is exact for our effects** (measured 2026-11-13; `bounce_render` sets 4 and 5, a drone in
place of set 2's melody, armed at 20 s): reverb and delay both take `(L + R) / 2` as their
input, and a mono feed on both sides gives exactly that, so a stereo feed (now really played in
stereo; the round's "stereo" was played as mono) differs by -80 dB FS, rounding. Pair 8's
"reverb decreases" is the material: a 2-bar loop's first bar replays the take's first bar,
measured within 0.5 dB of what was played then. A stereo feed (`bounce_feed_ch` 2) stays for an
effect that hears its sides apart.

**Was undecided, settled by listening (the user, 2026-11-13: "try it in real recordings and listen
to the outcome across the cut over"):** whether *fed* is needed, or whether an energy-weighted
average of the levels is good enough when they differ, and whether a mono feed is good enough.
The host prototype renders each treatment and a blind round compares them.

**Baked and the swap.** At the swap the FX still ring with the last pass, and the loop's head
already holds that tail (it was recorded after the previous pass). So a baked bus's return is
shut at the swap: it fades out with the sources and stays shut till the FX have rung out
(asleep), or till a track sends to the bus again. Tracks outside S don't use that bus (that is
what *baked* means), so nothing else is cut. (It was a restart of the FX, but clearing the
delay's and the reverb's memory took 5 ms in one block on the unit: 4 late blocks at every
swap, 2026-11-13.)

## The bounce, step by step

1. **Choose S and arm.** The destination is shown (below). It records from the next bar, so
   the length is whole bars. A bar's pre-roll keeps a few ms before the first bar (the lead).
2. **Stop**: press again (KEEP + PLAY, or KEEP + a source's key), or it stops after a set N bars,
   at the next bar boundary. KEEP + another track's key ends it on that track instead: the loop
   goes there (what that track held emptied, asked first) and the sources stay, muted (the
   owner, 2026-12-07).
3. **The splice** (chalkwalk-tape's `Seam.h`, an idea only): the lead is faded into the
   loop's end, with equal power over a few ms. The sample before the loop's first sample is
   then what precedes it in the recording, so the wrap is continuous whatever the material.
   The head (the downbeat) is never altered.
4. **The swap**, at the bar: S's tracks play the block of the bar out; over the next block
   (1.3 ms) they fade out, with what they send and a baked bus's return, while the loop fades
   in from the frame that follows, played by the bounce itself (its dry, its feeds, its
   averaged sends); then S's tracks are emptied (their notes off, their slots freed) and the
   destination becomes the loop track, going on from there. A cut at the bar's frame was a
   step from the take's raw end to its start (0.15 on the unit); the crossfade has none
   (`tests/unit/bounce_unit.py`: the largest step 0.023, 0.020 typical). The destination
   can be in S (T5 bounced again): it is emptied with the others before the loop goes on it.
5. **Undo**: MEMORY - takes the set back to before the bounce: S's states as they were, the
   loop dropped (it stays in the pool until the next bounce or the undo's end).

**The destination (2026-11-17, D16: in place): the highest track in S**, by the panel (KEEP + a
track key; a group on its highest). Before, and still for `bounce_arm(src, bars, -1)`:
**track 5 if it is empty or in S; otherwise the highest track in S.** A
bounce of 1-4 with 5 empty lands on 5; 1-5 lands on 5; 2-3 with 5 live lands on 3. It can be
changed while armed. Tracks are never renumbered. Printed material gathers at the top; the low
tracks are the free, live ones.

**The loop track** plays with level 100, pan centre and duck off: all three are already in the
stems. Its own level, pan and mute work as on any track afterwards. Its sends are the
averaged levels, or 0.

**States and scenes.** The loop is a value of the loop track's state (the sample's name), so
the existing states and scenes switch between loops on the grid: master loops A, B, C in
states 1-3, scenes moving between them, live tracks on top. Nothing new is needed for it.
A bounce in place keeps the other states whole: the sources' modules are parked, as a swap by
hand parks them, and a state that keeps them keeps its knob moves too. Keep the loop in one state
and the others still play the synth, which comes back at once from its own memory
(`bounce_states_test`, 2026-12-04).

## Tempo

**Locked from the first bounce.** While a loop plays, the tempo control shows a lock and says
how to unlock it. With the internal clock this is exact: the loop is whole bars long (rounded
to a frame) and restarts on its bar tick, at the tick's frame. *Built*: Setup's tempo reads
`120 lk`; any change by hand (TAP, Setup's knob, a MIDI module's own tempo) is held back and
asks `tempo locked by loops: OK unlocks`; MENU keeps the lock (as any question).

**Unlocked: phasing, on purpose.** OK on that question unlocks it (decided 2026-11-13: the
question every other risky change uses, no new button; the screen says `tempo free: loops keep
their length`). The loops keep their own length and run free against the bars, as tape loops
do. New bounces take the new tempo's bars. The lock comes back (`tempo locked again: the loops
fit`) when a change by hand leaves every loop within 2 % of its bars, and with a song loaded.
**Re-sync**: locked again, each loop restarts on its next bar; a restart mid-loop is a cut,
faded over 64 frames from where the old run would have gone on (shuttle_test: the largest step
0.014). Stopping and starting the transport re-syncs too, by the loop's **phase** (2026-12-06, the
owner: a loop recorded from bar 2 came back a bar out after a stop): the bar its first frame fell
on, mod its bars, set at the swap. From bar 1 it starts at its bar (song bar - phase) mod bars, mid-take;
`phase` is a knob (bars), and a turn lands on the next bar, a cut faded as above. A take of no
known bars starts from its start.

**An external clock** (USB, SYNC) can't be locked. Each loop restarts on its bar, so a
slower clock leaves a gap and a faster one a cut, both faded. The screen says so. *Built*: the
loop doesn't wrap, its last 64 frames fade, silence till its bar; `T5: loop follows USB clock's
bars` once.

**Not now:**
- **Pitch-preserving stretch.** The user tried WSOLA in Lockstep: not good enough on most
  material for a non-trivial change, and better methods cost too much.
- **Varispeed** (cheap: chalkwalk-tape's resampler is the idea). It detunes against live parts,
  so it's a later "tape" effect (slow-down, stop).
- **Beat-slice** (each beat restarts on its beat). Drums only. Maybe later.

## Saving

The pool is RAM and is gone at power-off. Internal storage isn't used for audio (the user,
2026-11-13: no room beside the firmware, the apps and the modules). The rule: **a song never
claims to hold what it doesn't.**

- **The first bounce in a song**, without a USB stick: a one-time note, "loops live in RAM
  till power-off; a USB stick keeps them". *Built*: `T5: mix A, RAM only till power-off`.
- **The loop track shows RAM only** until its loop is on a stick. *Built*: its box says
  `loop RAM`.
- **SAVE, loops not on a stick**: a question, "T5's loops won't be saved: it loads empty. OK
  saves the rest". Cancel is the default. *Built*: KEEP asks `no stick: skip loop T5?
  OK / NO`; NO saves nothing; OK goes on to the save. The song keeps the track's `loop` and its
  take numbers, so in the same power-on it loads whole; after power-off it says `loop missing`.
- **With a stick** (`sdk/usbhost.h` and FatFs "0:"). *Built 2026-11-17 (phase 7,
  `app/loopdisk.h`; host-tested, not yet tried on the unit):* KEEP writes every take the
  song names (and a bounce's feed stems) to `0:/SHUTTLE/DATA/LOOPS/Lnnnnn.WAV` (`0:/LOOPS/` until 2026-11-23), nnnnn the take's number:
  16-bit 48 kHz WAV, the take's header in an `elz ` chunk, 12 dB under full scale (the pool's
  headroom). One folder for every song rather than one per song: a take two songs name is one
  file, and the song text needed no change (a loop's `take` already names it). A take once
  written isn't written again till it changes; `no room: save without ...` when the stick is
  full. Loading a song reads the takes it names (and its states') that RAM hasn't. The pool's
  numbers go on past the stick's files, so a new take never overwrites another song's.
  Still to do: files no song names stay till deleted by hand; the pool page saving and loading
  single samples (the stick as the sample library).
- **The song list** marks songs whose loops are missing, and songs whose loops are on a stick.
- **Loading**: a missing loop leaves its state empty with a note (`loop missing`), never a
  silent gap. *Built 2026-11-13* for any loop naming a take the pool hasn't (an older snapshot
  after its take was freed, and so a song after power-off): the track's box says `loop?` (as a
  module the disk hasn't), the loop's page `take gone`, and the status line `T5: loop missing (its
  audio is gone)` once each time the take is set.

A song's sources can't be kept to rebuild a lost loop: in the build-up journey (B1) the source
tracks are used again for new parts, and a loop of a loop nests further. The sources are kept
only for undo.

## Names

The song style: **a type word, then a letter**: `mix A`, `acid B`, `aux C`. The letters run in
order, are shared across types and are never reused in a session (after Z: AA). The type comes
from the source: `mix` for a bounce of several tracks, the engine for one (`acid`), `aux` for
the input, `out` for a resample of the master. The pool page changes it from a short list
(drums, bass, keys, pad, lead, vox, texture, ...).

## The pool's API (sketch)

Host side (Shuttle) owns the pool; modules reach it through `mod_host` at ABI 17.

```
pool_init(base, bytes)                  -- the chunks and the index
pool_new(type, channels) -> id          -- a sample, empty, named
pool_append(id, frames, l, r)           -- recording: chunks taken as needed; 0 when full
pool_read(id, at, frames, l, r)         -- playback: int16 to float, across chunks
pool_free(id); pool_used(); pool_find(name)
```

Recording takes a chunk at a time from a free list. Playback finds the chunk by `at /
chunk_frames` (a table per sample, no walk). The audio thread does both; the index is written
only there, or under a block boundary handshake for the UI's delete.

## Open (the user's to settle)

- ~~The gesture~~ (the user, 2026-11-13): in the track scope, **a black track key held + SAVE**
  arms a bounce of that track, or of its key group when it is in one; the same again ends it at
  the next bar; MENU calls it off (as anything waiting). The status line says the tracks, the
  destination, the bar and the ways out. MEMORY - goes back to before it (the arm takes a
  snapshot). Unnamed bounces are freed when the next one starts recording (its first bar); an arm called off frees nothing.
- ~~The unlock~~ (2026-11-13): a change by hand asks, OK unlocks, MENU keeps it; `120 lk` on
  Setup's tempo, the status line at each step (above).
- ~~Fed or averaged~~: by listening (above); mono is exact for our effects.
