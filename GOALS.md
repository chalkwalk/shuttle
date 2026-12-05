# Goals, non-goals, anti-goals

**Goals** are what Shuttle is for. **Non-goals** are things it could do but chooses not to
(someone else may; we won't spend on them). **Anti-goals** are things it must actively avoid:
doing them would make Shuttle worse even if asked. The live work list is
[ROADMAP.md](ROADMAP.md); [HANDOFF.md](HANDOFF.md) says where it stands. The platform under it
has its own goals (Hako's GOALS.md).

## The whole of Shuttle

**Goals**
- G1. An ELZ_1 that is a better instrument for its players than the stock firmware: an
  all-round five-track groovebox for **three kinds of solo set, equally**: *prepared* (a set
  list, saved songs; mostly scenes, mutes, maybe effects, practised), *semi-improvised* (saved
  songs, a set list or not; more live playing, into the song's parts, sequences edited) and
  *improvised* (a new song, or a template). Very usable on its own and with an external
  keyboard; opinionated, rewarding to learn, reliable live (PRINCIPLES, north star). In order:
  the three kinds of set, then the rig (P6), then jamming with others.
- G2. An app for Hako like any other: installed, tried and removed the way every Hako app is,
  in its own folder, beside the stock instrument.
- G3. A module SDK someone can use without the rest: write an engine, effect or sequencer,
  test it on the computer, run it in Shuttle.
- G4. Open: MIT; anyone with an ELZ_1 and a computer can build and install it.

**Non-goals**
- Recreating the stock firmware's sound engine or feature set.
- The ELZ_1 *play* or other units.
- Official status, or anything Sonicware would need to support.

**Anti-goals**
- Anything of Sonicware's in the repository (code, images, addresses, photos).
- Writing outside its own folder on the disk, or flashing anything.
- GPL code in what runs on the unit (it would bind every module); MIT and the like only.

## The module SDK

- Goals: a module ABI that grows by appending once Shuttle is public (until then it changes
  when the design needs it, PRINCIPLES §9); modules that are pure DSP (no heap, no globals,
  host-given memory) and run on the computer as well as the unit; a known cost per module.
- Non-goals: a free-form patching graph on the unit (a fixed chain per track is the design);
  dynamic memory.
- Anti-goals: modules that can stall the audio block.

## Testing

- Goals: every feature has a host test; the unit can be driven and observed from the computer
  (Hako's lab), so an agent can check on real hardware without a person.
- Non-goals: a cycle-accurate emulator of the C6748.
- Anti-goals: tests that only pass on the computer (the unit is the truth); recording anything
  but the unit's own audio.

## The web build

- Goals: a quick way to try Shuttle and its modules without a unit, to get people interested;
  the same `app/main.c` as the unit; the demo songs in it.
- Non-goals (for now): performing on it; a song librarian or editor (a possible future goal).
- Anti-goals: a fork of Shuttle's code for the web.

## The instrument

**Goals**, in order of weight:
- P1. Play live without fear: no lost notes on edits, no clicks, no surprises (changes land
  on the launch grid; costs are known before you play). The floor under everything else.
- P2. **Phrases recorded live**, by one record act (REC) that is the same on every track.
  Played in time; a phrase's length is set by the take (rounded to bars) or set first and
  filled. Recording adds; NO held wipes what passes; "keep what I just played" without having
  armed. Step entry is the step page with REC lit, with step edits, strongly usable on its
  own: other players depend on it.
- P3. **Generators and MIDI effects** that make a foundation quickly and play with the
  phrases: as a SOURCE (`melody`, `seq`, `turing`) or as a processor of what comes in
  (`euclid`, `arp`, `chord`), within what the panel and the DSP afford. Usually a set mixes
  recorded and generated parts.
- P4. Five equal tracks, each a chain, with mutes, states, scenes and key groups reachable in
  one gesture (track scope); states and scenes for intentional changes and recall.
- P5. From blank to a groove fast (PRINCIPLES §14): a new song, or a **template**, is the way
  into an improvised set. A template is a starting point with the tracks and sounds set and no
  musical content (ROADMAP).
- P6. **The rig, lowered and in this order**: an external keyboard as the controller
  (Hydrasynth, Osmose: velocity, aftertouch) as a better keyboard for a track; tracks
  sequencing external synths over MIDI as well as they play the engines, with a clock that
  others can follow (out first, and in); the unit driven multitimbrally by an external
  sequencer (a channel a track); then MPE input.
- P7. A **curated** set of modules with a digital character and fluid playback (PRINCIPLES
  §17): cut what doesn't earn its place, fill the gaps ([docs/CURATION.md](docs/CURATION.md)).
- P8. Kept, not driving the design: effects on external audio (aux as a track source).
- P9. **Audio tracks** (a goal since the rethink, 2026-11-16; it was "under study"): a track
  can hold audio in RAM, recorded by the same REC on the same grid, from AUX IN (a guitar in
  the mix), from a track's own output (the bounce, which frees its CPU) or from the set's mix
  (resampling; several tracks by muting the rest), launched by states
  and scenes like any phrase, and saved with the song. Its weight is below P1-P7 until the
  user has played it; it must not get gestures of its own.
- P10. **A set you can master on the unit**: the set is a sixth chain (song, two sends, a
  master insert with EQ, compressor and limiters in full, mix), edited like a track. The
  flow to allow: build the tracks, tune the master, then perform.
- P11. **Sample instruments, tier 2** (2026-11-22, the user; it was a non-goal): with an OTG
  adapter and a USB stick, a track's engine can be `sampler`: slices of up to 16 sources (the
  stick's `SHUTTLE/DATA/SAMPLES/`, or Shuttle's own bounces and takes) on keys, one slice chromatic. The
  ways in: a kit (sources loaded one by one, a slice each), and the chop (the source plays, each
  key tapped cuts a slice, MPC-like); a source's tune, tempo (beats or tapped), fit to the
  song's tempo and follow it (varispeed). An instrument is saved to the stick (`SHUTTLE/DATA/INSTR/`), copies
  of its sources and its table as text. Design:
  [docs/design/2026-11-22-sampler-design.md](docs/design/2026-11-22-sampler-design.md).
  Then `granular` on the same sources.
- P12. **Velocity always counts**: every engine answers velocity, from an external keyboard or
  from the music. The panel's keys sense none, so they play at a velocity you set (the set's
  list `key vel`, 100 at first); variation comes from MIDI processors (`accent`, `metric`, `vary`).
- P13. **A screen worth the look** (PRINCIPLES §15): informational, relevant and dense, every
  field in a fixed place, readable at arm's length without a modifier held; each module's
  picture declared through the module ABI and drawn by the host, never chosen by its name.

**Non-goals**
- Fine adjustment modes (encoder acceleration does the job).
- Onset detection, time-stretching a sample, or a sequence made of a chop's slices: a chop is
  cut by hand on zero crossings, and played by hand or by seq (P11).
- Song mode / arrangement timelines (scenes and states are the structure).
- More than one step back (PRINCIPLES §16: one BACK for the last destructive act; states,
  scenes and saves are the intentional way back). No ring, no redo, no restore of one track.
- User wiring on the knob pages (aimed controls, LFO targets, wheel and pressure aims) and
  rig detail there (MPE, MIDI out modes, programs, pulse counts): they live in a list at the
  end of MIX, on the unit but out of the way.
- A master that decides for the player ("auto mastering", defaults only): tuned for one case,
  it is wrong for the others.
- Punch-in effects and a fill, for now: to be designed together once the new grammar has been
  played, and paid for under PRINCIPLES §18.
- Transform verbs (reverse, rotate, double...) as the centre of playing a phrase.
- "Bounce to sequence" (a generator written into a phrase): generated patterns with very
  long periods don't fit a loop. Built once as `print > seq`, and cut (2026-11-16).
- More modules for breadth's sake.
- MIDI-only tracks (tracks 6-10 for external gear): they would complicate the grammar, the grid
  and the screen; external gear is played from the five tracks (P6).
- Colour themes and user layouts on the screen: the palette is a table of functions, so a theme
  could map them later, but none is a goal.
- The web build as a performing tool: it is a quick way to try Shuttle (below).

**Anti-goals**
- Menus deeper than one level for anything used while playing.
- Voice stealing the player didn't choose (the voice limit and the governor make it
  predictable instead).
- Settings that silently change when you switch tracks or patches.
- A second way to do the same thing, or a new kind of gesture, without a strong reason
  (PRINCIPLES §13).
- Anything needed in the middle of a gesture that can only be read on the screen (§15).
- A second timing window, or a second meaning for the double tap (§6, §7).
- A latched mode that changes what the keys do without the screen always showing it (§7; half
  select is shown by the violet bottom bar).
- Screen fields that move, resize, or open and push others aside (§15); a message over the
  body's foot covers nothing that moves and goes by itself.
- A module that takes a panel button (§13).
- A parameter that only a host tool can reach.
- Adding to the vocabulary without removing from it (§18).
