# Sample instruments: the sample service, `sampler` and `granular` (design, 2026-11-22)

Status: written from the conversation of 2026-11-22 with the user; approach A chosen by them.
Calls marked **(my call)** are the writer's, open to correction.

## Intent

Three things the user wants to play, all from samples:

- **chops for a hip-hop beat**: a break or a bounce cut into slices across the keys, played
  and sequenced like pads (the MPC way);
- **a sample kit as custom drums**: a sample on each key;
- **pads and textures** from a granular voice.

They share one foundation: samples in RAM that an engine reads. Shuttle already has the RAM
side (the sample pool, `app/pool.h`, `docs/BOUNCE.md`): takes, bounces and resampled mixes
live there and are saved as 48 kHz WAVs in `LOOPS/`. What is missing is files coming in from the
stick, an engine reading the pool, and a way to keep what was made.

These are **tier 2** (docs/CUJ.md "Intermediate"): they need an OTG adapter and a thumb drive.
Nothing on the well-lit path depends on them.

## Goals

1. **One engine, `sampler`, whose unit is the slice.** A slice is a stretch of a source: source,
   start, end, and its own envelope, level, speed, reverse, choke group. Each key holds one
   slice. A slice may be a whole sample. A kit is slices from several files, a chop is slices
   from one; they are the same thing (the user: "a kit based sample player could just be a
   different face of chopper").
2. **Chop by tapping** (the user: "you hit a key to start playing, then press another key for
   each slice"). The source plays; each key tapped starts a slice there, owned by that key;
   slices are back to back (each ends where the next starts; the last at the source's end or
   where the chop stops). **Each tap snaps to the nearest zero crossing.** No onset detection,
   no "divide into N".
3. **Edit each slice afterwards**: start and end (snapped to zero crossings too), envelope,
   level, speed, reverse, choke.
4. **Chromatic**: one slice can be played across the keys, with a root note and fine tune
   (the user: "one slice can switch to chromatic, presumably with a way to pick a root pitch
   and fine tune").
5. **Sources** from WAVs on the stick and from the pool (bounces, looper takes).
6. **Save an instrument** (sources + slice table) to the stick, so a bounce turned into an
   instrument outlives the song it came from (the user: "the source may be a bounce, so if we
   make an instrument out of it, there needs to be a way to save that instrument: maybe USB
   stick only").
7. **`granular`** (second, on the same service): a playable voice for pads and textures,
   reading one source.

## Non-goals

- Onset or beat detection, slicing into N, transient snapping (the user: zero crossings are
  enough).
- Time-stretch: speed changes pitch and length together, as on a sampler.
- Editing the audio itself: no destructive trim, normalise, fade or resample of a source.
- Recording straight into the sampler: sources are recorded with the looper or a bounce first,
  then picked (P9 owns recording).
- Streaming from the disk: a source is all in RAM while used.
- Velocity layers, round robins, key zones of several slices: one slice per key; velocity sets
  level.
- A file browser of the whole stick: only the two folders below.
- Saving instruments to the internal disk (1.8 MB free): stick only.
- The blown-tube physical model: a separate, later item.
- A pattern of the chops made for you (the MPC's "slices to a sequence" in their order): the
  user, 2026-11-22: not needed. seq records the chops as played.
- REC as the chop's arm: the user chose the dedicated chop flow (REC "makes it less clear").

## Anti-goals (a failure even if it works)

- A late audio block when a source loads, an instrument saves, or a chop is made. Disk work is
  done in pieces between blocks, as the cued song is (`cue_read`).
- A song that breaks when its stick or a file is missing: the track loads, plays silence and
  says why, as gm does without `GM.FNT`.
- A chop lost because the bounce it came from was deleted or renumbered: a saved instrument
  holds copies of its sources.
- Gestures of its own beyond what the CUJ rules allow: a chop is armed, shown loudly, and NO
  calls it off (CUJ rules 3-5).

## Constraints

- Module ABI 2.x: a **minor** addition (2.2), at the end of `struct mod_host`; a module checks
  `host->abi` before using it. No major break. Everything across the interface 32-bit or float.
- Modules read no files (msdk/module.h rules; gm gets its font from Shuttle, `sdk/gmram.h`).
- A module's own state in a song is at most `MOD_STATE_MAX` (1024) bytes (`save`/`load`).
- The pool: about 20 MB (`pool_init(0xC0000000, 0x01410000)`), int16, mono or stereo, at most
  64 samples, shared with the looper's takes and bounces. Roughly 3.5 min mono, 1.75 min stereo.
- Audio blocks of 64 frames at 48 kHz (1.33 ms); a module's render must stay within its cost.
- A module's pages within the budget (`tools/budget.py --enforce`, 5 pages).
- Plain C99 in Shuttle; modules C or C++17 (GCC); MIT; no GPL.
- Host tests stay `ALL PASS`; new code gets host tests.

## Approaches (chosen: A)

- **A. A sample service in Shuttle; `sampler` and `granular` as modules.** Shuttle loads
  WAVs into the pool, reads and writes instrument folders, and lets a module read a pool sample.
  Bounces and takes come for free. Cost: an ABI minor, Shuttle's source list and instrument
  format. **Chosen by the user.**
- B. Built into Shuttle like the AUX looper: no ABI change, but the biggest and most delicate
  part grows, it stands outside the curated module set (P7) and the page budget, and a reader of
  the module SDK alone wouldn't get it.
- C. Self-contained modules with their own memory: no Shuttle change, but modules can't read files
  and couldn't see bounces or takes (goal 6's case), and the audio would be in RAM twice. Ruled
  out.

## Design

### 1. Where files live

Following `LOOPS/` (`home_find`, `p_loops`): on the stick, `0:/SAMPLES` and `0:/INSTR` when 
Shuttle runs from the internal disk; `<home>/DATA/SAMPLES` and `<home>/DATA/INSTR` when it runs as
a bundle from the stick. With no stick, the lists offer only the pool's samples, and saving an
instrument says it needs a stick.

- `SAMPLES/`: WAVs the user copies there on the computer (any names; 8.3 or long names, as FatFs
  gives them). Formats read: PCM 16 and 24 bit, mono or stereo, 44.1 or 48 kHz. **(my call:)**
  converted to 48 kHz int16 as it loads, so the pool and every reader see one rate. Others
  (float, 8-bit, other rates, more channels) are refused with a message.
- `INSTR/NAME/`: one folder per instrument (section 6).

### 2. The sample service (Shuttle side)

 Shuttle keeps, **per sampler or granular instance, a source list** of up to 16 entries
**(my call)**. Each entry is either a file (`SAMPLES/...` or inside an instrument folder) or a
pool sample by its number (`pool_sample.num`, which is never reused, so states and songs can
name it). The module sees only indices 0-15.

ABI 2.2 adds to `struct mod_host` (names the builder's):

- **read a source**: given an index, the pool sample's frames, channels and a way to reach its
  frames. The pool is chunked (64 KB chunks, an index), so either a frame-reading call or the
  chunk table is handed over; the builder picks what renders fastest without letting a module
  write the pool. Read-only, valid until the host says the source changed.
- **chop**: the verb in section 8.
- **source changed**: the host tells the module (between blocks) that an index now points at
  other audio or at none, so voices on it stop.
- **show a place**: the module tells the host which source and frame it is editing, so Shuttle
  can draw that stretch of waveform zoomed on the edit page (modules don't draw; Shuttle does,
  section 5).

Loading a source reads the WAV in pieces between blocks into the pool; until it is all there the
index reads as empty. A source the pool can't hold (no room, or 64 samples already) is refused
with a message, the rest of the instrument still loads.

Sources are freed when no instance, song or state refers to them, as pool samples are now.

### 3. `sampler` (the module)

- **Slices**: up to 48 **(my call: the 37 keys and the next octave)**, packed to 18 bytes each so
  the table and a header fit in `MOD_STATE_MAX` (48 x 18 = 864): start and end as 32-bit frames
  (a source can pass 65,535 frames), source 1 byte, attack, decay and level 1 byte each
  (quantised), speed 16 bits, root note 1 byte, fine tune 1 byte (cents, signed), and one byte of
  flags (reverse, loop, gate, choke group 0-4). Each: source index, start, end, attack,
  decay (or release), level, speed, reverse, choke group (0 none, 1-4), loop on/off, root note,
  fine tune.
- **Keys to slices**: slice n on key (base + n); keys with no slice are silent. Octave shift
  reaches the rest, as on any engine.
- **Play mode** (a parameter): *keys* (each key its slice) or *chromatic* (the chosen slice on
  every key, pitched from its root note and fine tune). A second track can play the same
  instrument in the other mode.
- **Speed** is a playback ratio (pitch and length together); reverse plays end to start.
- **Choke groups**: a slice starting stops others of its group (an open hat by a closed one).
- **Voices**: polyphonic as Shuttle's other engines (its voice count is the host's); a slice
  retriggered restarts. Each edge gets a 1-2 ms fade **(my call)**: a zero crossing of a stereo
  sum is not one on both channels, and a slope change can still click.
- **Choosing a slice to edit**: playing a key chooses its slice (in keys mode); the edit page's
  knobs then reach that slice. **(my call:)** the edit knobs are ordinary parameters that follow
  the chosen slice: when the choice changes the module reports their values with `param_out`;
  they are marked `MOD_P_NO_STATE`, since a slice's edits are the instrument's, kept in the
  module's saved state, not in states and scenes. (Pick pages, ABI 2.1, are the alternative; the
  builder may use them if they fit 48 slices better.)
- **Pages** (5, the limit) **(my call)**: 1 play (mode, chosen slice, its level, speed); 2 slice
  (start, end, attack, decay); 3 slice more (reverse, choke, loop, gate); 4 pitch (root, fine,
  and the chosen slice's source's tune and beats); 5 SOURCE, Shuttle's list (sources, chop,
  tempo tap, follow, fit to song, save and load instrument).
- **Saved state** (`save`/`load`): the slice table and the mode. The source list is 
  Shuttle's, saved in the song beside the track (section 6).

### 4. Chopping

**(the user agreed, 2026-11-22.)** REC on a sampler track is the
track's take as always (seq records the pattern that plays the chops), so the chop is armed from
the sampler's source page, not by REC:

1. On page 4, choose a source and arm the chop (OK on "chop"). The screen says, loudly: "chop:
   a key starts it, keys cut, OK ends, NO calls off".
2. The first key pressed starts the source from its beginning and makes slice 1 there, on that
   key. While chopping, keys don't sound their slices; you hear the source.
3. Each further key makes a slice at the playhead, snapped to the nearest zero crossing (of the
   channels' sum, within a few ms), on that key. The previous slice ends there.
4. OK, or the source's end, ends the chop; the last slice runs to there.
5. NO before the first key calls it off; after, NO ends it and drops it.
6. The new table replaces the old for those keys; BACK (TRACKS + NO) brings the table before the
   chop back (one step, PRINCIPLES §16).

A key tapped twice moves its slice to the later place **(my call)**. Slices made by a chop get
default envelopes (no attack, decay to the slice's end), level 1, speed 1, and one choke group
(section 9).

### 5. On the screen

The edit page shows, under the knobs, the chosen slice's stretch of waveform with its start and
end, zoomed around the point being moved, drawn by Shuttle from the pool (section 2, "show a
place"), within the screen's budget and its rate limits (`sc_too_soon`). The source page lists
the sources, then `SAMPLES/` files and `INSTR/` folders to pick from (Shuttle's list view).

### 6. Saving: songs and instruments

- **In a song**: the module's state (the slice table) as any module's; Shuttle writes the
  instance's source list as lines of its own: a file path, or a pool sample's number (bounces and
  takes are saved in `LOOPS/` with the song already). A song using an instrument names the
  instrument folder instead of its files.
- **An instrument** (stick only): `INSTR/NAME/` holds a **copy** of each source as a 48 kHz WAV
  (`S00.WAV` ...) and `SLICES.TXT`: one line per slice, plain text (source, start and end in
  frames, envelope, level, speed, reverse, choke, loop, root, fine), readable and editable on the
  computer. Names follow the songs' style **(my call: an automatic name, `I001`-like; renamed on
  the computer)**. Saving copies in pieces between blocks; a full stick says so and leaves
  nothing half written.
- **Loading an instrument** replaces the instance's sources and slices; BACK undoes it.

### 7. `granular`

A second engine on the same service, after `sampler`. One source; each key plays grains pitched
from the source's root; knobs for position, grain size, density, spray (position randomness),
window shape, pitch spread, stereo spread, and a scan rate (how fast position moves; 0 frozen).
Pressure and timbre (MPE) reach position and size. It reuses the grain code of the `grains`
effect where it can. Its pages within 5; its state is just parameters and the source index.

### 8. Decisions after the builder check (my calls)

- **Who runs the chop.** Shuttle does: it arms the chop, shows the banner, takes the keys, OK
  and NO while it lasts, and takes BACK's copy of the module's state first (`bk_slot`, as seq's
  clear does: BACK already restores a module's saved state). ABI 2.2 adds one call to the
  module, a chop verb: start (play the source from frame 0), cut (key k at frame f, snapped by
  the module, which has the audio), end, call off. While chopping the module plays the source,
  not its slices.
- **Slice order in a chop.** Every tap is a cut, in time order. A key owns the stretch from its
  last tap to the next cut by any key (or the end). A key tapped twice keeps only its later
  stretch; the stretch its earlier tap began is then nobody's, so it is not played.
- **A pool sample in use.** A sample a sampler or granular points at is not freed (the pool
  frees only what nothing refers to). Deleting a take or bounce from the looper takes it off
  the looper, not out of the pool while a sampler uses it. A re-recorded take is a new sample
  with a new number. A sample still being recorded is not offered as a source.
- **The pool's room.** No eviction; "refused with a message" is the whole policy. An instrument
  loads all or nothing: the WAV headers give the sizes, the room is checked first, and if it
  doesn't fit the old instrument stays and the message says how much was missing.
- **A missing source** keeps its index: its slices stay in the table, play silence, and save
  as they were, so nothing is lost when the stick comes back.
- **Cost.** Target: 8 stereo voices with linear interpolation within 12 % of a block on the
  unit; the voice count is the host's, as for every engine. Measured on the unit before the
  cost table is written; if reading the chunked pool misses the cache too often, the read call
  hands a voice a whole chunk's pointer, not a frame at a time.
- **`granular`** is a later milestone with its own plan and tests, on the same service. The
  first plan builds the service and `sampler` only.

### 9. Tune, tempo and choke (the user agreed, 2026-11-22, after a look at the old MPCs)

Old MPCs did nothing about tempo after a chop: tuning moved pitch and tempo together
(varispeed), the sequence's tempo didn't touch the samples, and players chopped small so a
tempo change only moved when slices start. The 2000XL showed a loop's tempo from its length in
beats, and a "new tempo" as it was tuned. Hip-hop's pitched-down chops come from tuning the
whole sample down (the SP-1200's 33 at 45, about -5 semitones). So:

- **A tune per source** (semitones and cents, about +-24 semitones): every slice of that source
  plays at its own speed times the source's tune. The repitch of a whole chop.
- **A source's tempo**, set two ways: its length in **beats** (the tempo from the source's
  frames, exact), or **tapped** with Shuttle's own tap gesture (PLAY held + REC) while the
  source plays on its SOURCE row (**my call**: the taps set the source's tempo there, not the
  song's). Shown with "now" the tempo at the current tune.
- **Fit to song**: one action sets the tune so the source's tempo is the song's (varispeed:
  the pitch moves; the screen says by how much).
- **Follow tempo** (per source, off by default): the tune keeps tracking the song's tempo as it
  changes (varispeed, from `mod_time.bpm`).
- Time-stretch keeping the pitch stays a non-goal.
- **Choke**: groups 1-4 per slice as before; a fresh chop puts its slices in one group (the
  first free one), so slices of one loop don't double; any slice can be taken out. The page
  shows the group.
- **Gate** per slice (a flag): it plays only while its key is held (the MPC's "note off" mode).

Saved state: per source 5 bytes (tune in cents int16, tempo x 10 uint16, flags: follow), 16 x 5
= 80, so header 4 + 48 x 18 + 80 = 948 bytes, within MOD_STATE_MAX.

## Testing

- Host tests (`tests/host`, new ones added to `run.sh`): WAV reading (16/24 bit, mono/stereo,
  44.1/48 kHz, refused formats, a cut-short file); the pool reached through the ABI from a module;
  the sampler's playback (a slice's start and end exact, speed, reverse, choke, chromatic pitch
  from root and fine); the zero-crossing snap; the chop in `rack_test` through the panel
  (arm, taps, OK, NO, BACK); song save and load with file and pool sources; an instrument saved
  and loaded back equal; a missing stick or file (loads, silent, a message); no late block while
  loading and saving (the host's block accounting).
- On the unit (RAM-run first, the user's OK before installing): the cost per voice measured
  (`tools/bench.py`) and put in the cost table; loading a 1-minute stereo WAV with T1-T5 playing
  shows no late block.

## Left to the builder

The ABI 2.2 calls' exact names and shapes; the interpolation (linear or better, within the cost);
the WAV parser's structure; the source list's song lines' syntax; the instrument text's exact
columns; the waveform drawing; granular's grain scheduling.

## Documents to change with it

- `GOALS.md`: move "a sample player or sampler of files" out of the non-goals into a goal of
  part 7 as tier 2 (sample instruments from the stick); keep P9 as the owner of recording.
- `docs/CUJ.md`: the chop and the instrument save as intermediate journeys.
- `docs/MODULES.md`, `msdk/module.h`: ABI 2.2.
- `docs/SYNTH_GAPS.md`: point items 1 and 2 at this design.
