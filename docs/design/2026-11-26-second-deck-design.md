# The second deck: a song loaded behind the one playing (design)

Agreed with the user, 2026-11-26, in conversation (questions and answers in the session; the Squarp
Hapax manual read for its two projects, proA/proB). It replaces docs/STAGE.md 6.3's sketch.

## Intent

A set of songs, or a jam between songs, with no gap and no stall: the next song is built behind
the one playing, while it plays, and comes in with a real transition. The user's words: "the
squarp hapax style to background load, allowing a transition (even to scenes on the background
project)". For a set list and for improvising equally: going back and forth between two songs
must be as easy as moving on.

What makes it ours, not the Hapax's: the Hapax plays two MIDI projects at once at no cost. Ours are
audio engines; one heavy song (Mellow Quartz) is ~90 % of the CPU. So the decks do not both play:
**the switch is a cut on the grid**, made smooth by what rings on and by the tempo, not by two
songs sounding together.

## Words

- **The current deck**: the song heard, the one every page edits today.
- **The background deck**: a second song, loaded and waiting. Not heard.
- **The cut**: on a grid point, the background deck becomes current and the current deck becomes
  the background. There is no fixed "A side" and "B side" (not like the Octatrack): one gesture
  always moves between them, whichever song is which.

## Goals

1. **Load behind.** On SET's SONG list, OK on a song builds it as the background deck while the
   current one plays, in the time each block leaves (below). The status shows progress
   (`MeQu loading 40%`, then `MeQu ready: OK cuts`).
2. **Cue the cut.** A second OK (on the list), or **TRACKS held + OK** from anywhere,
   cues the cut for the grid (MIX `changes`: now, a beat, a bar, 2, 4 bars). Pressed before the
   background is ready: the cut waits for the first grid point after it is. NO calls a cued cut
   off. **OK, OK** is the quick path: load, then cue with the remembered setup.
3. **The cue setup**, shown between the two presses and remembered from the last cut:
   - **Tempo**: *jump* (the new song's tempo at the cut: today's), *transfer* (the new song takes
     the current tempo), *meet* (the current song glides to the mean of the two tempos over the
     4 bars before the cut; after it the new song glides from the mean to its own over 4 bars),
     *glide first* (the current song glides to the new song's tempo over 4 or 8 bars; the cut
     is then a separate press).
   - **Key**: *match* (the new song transposed by the nearest interval, within +-6 semitones, so
     its key equals the current song's; its scale stays its own) or *ignore* (as saved). Songs
     should have their key set; a song without one is *ignore*.
   - **Entry**: the scene the new song comes in on (as saved by default), and which of its tracks
     come in muted. Set on the background view (below).
4. **What rings on.** At the cut the old song's engines and sources stop; **its sends and its
   track inserts keep running, fed silence, until their tails decay**, beside the new song's.
   Their cost is the doubled effects only for a few seconds (reverb is 7.5 % of a block).
   A send the new song has too (same module, same send) is kept as today (one instance, no tail
   doubling).
5. **The fade.** The old song's engines and sources (where they feed the inserts, so the inserts
   ring on naturally) fade over **the last beat before the cut**. Pressed later than that, it
   fades over what is left, never less than today's fade (~3 ms, audio_drain). The cut is always
   on the grid point it was cued for. Fading before the cut costs nothing extra: only the old
   song plays then.
6. **After the cut**, the old song stays loaded as the background deck: a cut back is instant, its
   tracks as they were (states, mutes), until another song is loaded behind. **A set list
   overrides**: with SETLIST.CFG running, its next song is loaded behind right after the cut, and
   one press cues it.
7. **The background view.** The SET face (TRACKS), flipped by TRACKS held + PLAY, shows the background deck's
   tracks and scenes in the same layout as the current deck's, mutes on the same keys: there the
   user picks its entry scene and entry mutes. It looks unmistakably different: **its own colour
   palette**. After a cut, the view the user is on recolours, because its deck is now current.
   The cue setup's tempo and key choices are on its encoders, or on SONG's (the builder's call;
   one place).
8. **Never worse than today.** If the background is not fully built when the cut comes, what is
   left is done inside the fade, exactly as today's switch (about 8 ms just before the downbeat,
   the meant gap: busy_void, no voices cut). Light and medium songs switch seamlessly; a heavy
   one at worst as now.

## Non-goals

- Both songs playing together (the Hapax's mix of two projects), a crossfade over bars, a tempo
  ramp while both sound. The CPU is not there.
- Editing the background song's sound (knobs, module swaps) while the current one plays. Only its
  entry: scene, mutes, tempo and key choices.
- Hearing the background deck before the cut (one stereo out; no cue bus).
- Audio in an interrupt (preempting the main loop). Considered and set aside as its own project
  later; nothing here should block it (only the builder underneath would change).
- Note releases of the old song after the cut (its engines stop; the fade covers it).

## Anti-goals (a failure even if it works)

- A late block, a click or a gap at a cut that today's switch would not have had.
- Late blocks while loading behind: the build must only use the room a block leaves (ui_room), as
  the cued read and the crash copy do. Slow is fine; late is not.
- A mode the user can't see: which deck is which, that one is loading, that a cut is cued, must
  be on the screen (docs/CUJ.md rule 5, "no silent modes") and OK blinks while a cut waits.
- A or B naming in the panel or docs: current and background only.
- Losing work: the background song is never saved over by accident; KEEP saves the current song
  only. Unsaved edits of the old song survive the cut (it stays loaded, and RECOVER.CFG keeps
  the current song's work as now).

## Constraints (from the code and the unit)

- Audio runs in the main loop, one 64-frame block (1.33 ms) at a time, two output blocks of
  buffer (sdk/audio_hw.h AUDIO_NBUF 2). The time a block leaves is ui_room(): about 0.13 ms
  with Mellow Quartz at 90 %, about 0.5 ms at 60 %.
- Module files are already in RAM (FILE_POOL); a song only makes instances. Most creates take
  0.1-1 ms; macro 0.9, wavetable 2.1 (its shared bank already cached after the first time), delay
  and grains clear buffers (4-8 ms once). The long ones must be cut in steps to fit the room
  (an optional step-wise start in the module ABI, or Shuttle clearing buffers itself in pieces;
  the builder's call, modules at ABI 2.x stay loadable).
- One instance pool today (msdk/modload.h mod_alloc, a bump allocator reset per song by load_all,
  the sends kept at the bottom). Two decks need two regions, or a pool that frees per deck; the
  sample pool (pool.h) shares DDR. The builder sizes them; a song that doesn't fit behind says so
  and falls back to today's load at the cut.
- cfg_load writes straight into the live tracks (tracks[], mix[], sets[], the sends): it must learn
  to write to the background deck. Everything a song owns must move as one deck: tracks, scenes,
  the set's sends and master insert, MIX's song part (tempo, key, scale, grid), the loops (AUX
  looper takes), samples it holds. Global settings (MIX from X_GLOBAL on, SET.CFG) stay one.
- The cut swaps at a block's start: no block may see half of each deck. MIDI notes out end at the
  cut and each external synth gets the new song's Program Change, as today.
- BACK across a cut: BACK after a cut cues the cut back (the old song is still loaded), not a
  reload from text. The text copy (bk_song_now) is no longer needed on this path.
- Host tests (tests/host/run.sh ALL PASS) with work counters as today (WORK, empty on the unit),
  and a rack_test that loads behind while playing and checks no pass exceeds the room it was
  given. On the unit: the scenario scripts (load in play, cut, cut back) count late blocks: 0
  from loading behind; at a cut, no more than today.
- The page budget and the grammar (sdk/ui.h ui_grammar, docs/CUJ.md) as for any panel change.

## Approaches considered

1. **Build in the free time only.** The slow creates split into steps; B must be ready before a
   cut can be cued. Simplest rules, but under a heavy song the background may never finish
   (MeQu to FaWi).
2. **Free time, with today's switch as the fallback (chosen, the user, 2026-11-26).** As 1; what
   isn't ready at the cut is finished inside the fade. Seamless when there's room, never worse
   than today. Days of work, not weeks.
3. **Audio in the interrupt.** Audio preempts everything; the background builds under any load,
   and screen drawing stops causing late blocks. A large, risky rewrite of Shuttle's core
   (races between the panel and the audio on everything they share). Later, its own project.

## Decided with the user (2026-11-26)

- A cut on the grid; sends and track inserts ring on; the old song's engines fade over the last
  beat (shorter if pressed late).
- OK loads behind; the cue setup; OK (or TRACKS + OK) cues; OK, OK the quick path.
- Tempo at the cue: jump, transfer, meet in the middle (4 + 4 bars), glide first (4 or 8 bars,
  then the cut by hand). Key at the cue: match or ignore. Both remembered.
- Entry: as saved, or a chosen scene; entry mutes on the background view.
- After the cut the old song stays behind; a running set list loads its next song instead.
- **TRACKS held + OK** cues the cut between the decks from any page (on the grid); **TRACKS held +
  PLAY** flips the SET face to the background view and back (a held *track* + PLAY stays relaunch).
  Both were free in sdk/ui.h's grammar; docs/CUJ.md gets rows for them.
- The background view: the SET face flipped by TRACKS + PLAY, the same layout, its own colour palette;
  "current" and "background", not A and B; after a cut the view recolours.
- Built by approach 2.

## Settled after the builder check (Claude's calls, for the user to check)

- **Memory.** The instance pool runs from 0xC2D00000 to just under the GM tables (MOD_POOL_HIGH,
  main.c), above the 3 MB of module files: many MB, against the hundreds of KB a song's
  instances take. The builder measures both of the user's songs' footprints first (the lab's
  pool line); two heavy songs are expected to fit. If one doesn't, it says so and loads at the
  cut (goal 8): the user accepted "never worse than today" as the floor.
- **Samples** a song holds are read in sector pieces in the room, as the cued song file already is
  (cue_piece_read). Whatever is unread at the cut is read in the stall, as today.
- **The AUX looper**: the 30 s ring is what came in, Shuttle's, not a song's: one ring, shared.
  The takes (clips on the bar, saved with the song) belong to their song's deck and stay with it
  behind, so a cut back finds them.
- **Late blocks** are counted as now: the title bar's `late N` (lab.py text row 0) and
  tools/latelog.py for where they fall. The WORK counters are the host's only.
- **The fallback's time**: the build uses the room of every block, the fade's beat included (the
  old song still plays then, so the room is what it leaves). What is left at the grid is done in
  today's stall just before the downbeat (audio_drain's fade, busy_void).
- **The cue setup** (tempo, bars, key choice) is a Shuttle setting, saved in SET.CFG like the
  other global settings: it survives a power cycle. The entry scene and mutes are the
  background song's, not saved into its file.

## Left to the builder (proposals marked)

- The palette (a second set of the screen's colours; the background view's title bar says
  `BACKGROUND MeQu`).
- Where the cue setup's encoders live (SONG page while a background is loaded, or the background
  view's).
- The pool split and the step-wise starts, measured on the unit (bench.py) before choosing.
- The order of building behind (the sends first, then the tracks by cost, the heaviest first while
  the most time is left before a likely cut).
- How "meet" counts its 4 bars when the cut is cued with less than 4 bars to go (glide over what
  is left, as the fade does).
