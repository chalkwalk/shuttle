# Design

The architecture of Shuttle, layer by layer. Each section links to the deeper document.
Principles are cited as §N ([PRINCIPLES.md](PRINCIPLES.md)).

## 1. On Hako

Shuttle is an app for [Hako](https://hako.chalkwalkmusic.com): the loader Hako flashes starts
Hako's launcher, which starts `SHUTTLE/SHUTTLE.APP` from the unit's disk (or over USB MIDI, into
RAM). The app is built against Hako's SDK (`hako/`, a git submodule): its drivers for the screen,
the keys and encoders, the audio codec, USB and the disk; the start-up code and link script;
`hako pack`, `hako run`, `hako install`, `hako check`, and Hako's lab protocol, which the unit
tests use. The hardware: a TI TMS320C6748 DSP at 372 MHz, floating point; 64 MB DDR2; a 240x320
screen; 37 keys and buttons and five encoders; a stereo codec at 48 kHz with AUX IN (SYNC IN on
its left) and the line and headphone outs (SYNC OUT on the headphones' left); USB 2.0 OTG.
Hako's documents have the detail.

What Shuttle adds on top of Hako's SDK is its own: the module SDK (`msdk/`: `module.h`, the
loader `modload.h`, `module.ld` and `mkmod.py`'s packing, `ui.h`, the slice table) and the app.
General pieces go to Hako as Hako's changes (§10).

## 2. Modules

A module is a relocatable ELF turned into `NAME.MOD` by linking it twice at different
addresses and diffing (`tools/mkmod.py`), so GCC or TI's compiler both work. Its
`struct mod_desc` (`msdk/module.h`) gives kind (MIDI, engine, effect), parameters with ranges,
and entry points: `create(mem, host)`, `set_param`, `note_on`/`note_off` + `render(l, r, n)` (engines),
`process(l, r, n)` (effects), `midi_in` + `tick(n)` (MIDI modules), and later additions
(`cc`, `clock`, `expr`, the timeline, `pos`, `voices`). The host provides
the memory and a `mod_host` table (log, MIDI out, time). **The ABI grows by appending**
fields; `abi` is checked before calling a newer field (§9: from the first public release). A mono engine runs as several
instances (Shuttle's `voices.h` allocates notes); a polyphonic engine has its own voices,
capped by the host. [docs/MODULES.md](docs/MODULES.md).

## 3. The app

One program, `app/main.c`, with the headers beside it (`screen.h`, `voices.h`, `actions.h`, `songs.h`, ...), each included once where it stands.

- **Tracks**: `struct track tracks[5]`. Each is a chain of slots -- SOURCE (MIDI), MIDI FX
  (up to three: slots 4-6, chained in the order added, `mfx_ord`), VOICE (engine), INSERT (FX A), and the send effects on the set -- with its scenes (= the track's *states*), held keys,
  voice state, level, pan, send, MIDI channel, mute, voice limit. `trk` points at the
  one being worked on; macros make the old single-chain code read `trk`'s fields;
  `track_use(t)` switches, swapping the per-track parts of `ui` and `mix`.
- **Modules in states** (docs/design/2026-12-04-modules-in-states-design.md): a state
  (`struct scene_set`) keeps each slot's module (`has_file`, `file[]`; the sends excepted) with its
  values. A recall switches a slot whose module differs (`state_switch` -> `slot_to` ->
  `slot_change`, swap_slot's note handling). The memory of a module switched away from is kept in
  the track's park (`park_`, NPARK a slot) and made again in place on the way back, so switching
  never takes from the pool, which only a song load empties; `park_make_next` makes the rooms of
  every state's other modules at the load and behind for a cued song. Songs: `m j slot name`,
  `y j slot hex` and `o j slot names` (its values' names) only where a state's module isn't the
  live one.
- **The audio block** (`rack_block`): clock events (internal / USB / SYNC) once; the launch
  grid fires waiting changes on its ticks; the LFOs and controllers for the focused track;
  then each non-empty track: its MIDI slots, engine, FX A, its level/pan/mute fade, the dry
  part to the output and the send to the send bus; track 1's FX B processes the send bus;
  the master. Each slot's and each track's cycles are timed every block.
- **Timelines**: every module sees the song position through `host->time`. Each track has
  its own copy (`track_time[t]`): the song position less the track's `pos0`, the tick it was
  relaunched at. The timeline-locked sequencers take their step from it, so a relaunch
  restarts them in time with no module change.
- **Cost**: `COSTS.CFG` (measured by `tools/bench.py`, compiled in) gives each engine's cost
  at 0-8 notes and each effect's; the estimate (every track at its voice limit) is a tick on
  the top bar and one of its colours, below what really runs (the CPU now); a late block (not one in a load's window), 0.5 s of a starved panel, or 0.34 s without
  a wait calls the governor, which ends the note that frees the most engine time and is missed
  the least, and holds its track a voice lower for a while (docs/PERFORM.md).
- **UI**: `msdk/ui.h` turns events into actions; Shuttle applies them. Two faces (SOUND, the
  focused chain; SET, the tracks), one shift (TRACKS: tapped flips the face; held, the buttons pick
  tracks, the encoders are the other face's and the black keys targets: mutes, states, scenes); what changes the music waits for the launch grid (§6, §7).
  The grammar is docs/ux/PLAN.md 2 and the README's "How it thinks".
  [docs/PERFORM.md](docs/PERFORM.md) is the design; [docs/MANUAL.md](docs/MANUAL.md)
  the manual.
- **Audio in RAM** (`pool.h`, `bounce.h`, `looper.h`): a pool of 64 KB chunks holds sampled
  audio, in RAM; KEEP writes unsaved takes to a USB stick as WAV files (`loopdisk.h`; a song names
  its takes, fetched from the stick when missing, `loop?` when one is gone). Three
  VOICEs are built into Shuttle, not modules: `aux` (AUX IN heard), `loop` (a bounce played on
  its bars, docs/BOUNCE.md) and `looper` (AUX IN into a 30 s ring; a take is a stretch of it,
  its chunks handed over, nothing copied; an overdub copy-on-write, so BACK undoes it). A take
  is a slot value, so states and scenes launch it as a clip, on the bar. Takes on the bars lock
  the tempo (a change asks first).
- **Songs**: text files on the disk (`DATA/PATCH/xxxxxxxx.CFG`, named by id; `SHUTTLE.CFG` the current one), format `F 2`: an `M`
  line (MIX), `S` lines (scenes) with `G` (a scene's mix: each track's level, pan, sends), then per
  track `T t level pan send channel voices`, `B` (bypass), `F` (the MIDI FX order), `K`/`C`/`c`
  (states), `W` (knob moves), and one line per slot (`slot NAME values...`). A file
  without `T` lines is one track. `SET.CFG` keeps Shuttle's own settings.
- **Knob moves** (`lanes.h`): on a seq track, stage knobs turned while REC records are kept as up
  to four lanes of 256 points (4 a step), a state's like its values; played each block from seq's
  step (`pos()`) and the step's measured length, interpolated, set as the knob's value. The hand
  holds a lane a loop after its last turn. (Kept in Shuttle, not as CC in seq: open with the user,
  HANDOFF.)
- **Two decks** (`deck.h`, `build.h`; docs/design/2026-11-26-second-deck-design.md):
  `decks[2]` each hold a song's tracks, sample sources and module memory (the pool split in two);
  `tracks`, `smp`, `hosts` are macros on `deck_on`, and the small state (MIX, scenes, the sends,
  the master) is swapped by `deck_switch`. `deck_cur` is the deck heard; `deck_enter(deck_bg())`
  makes the names mean the other one for a moment (the builder, the tails, the background view).
  The builder reads, parses, makes and fills the background song a piece at a time from
  `rec_step`, each piece only in the room the block leaves; the cut (`deck_cut`, at the stall
  before the grid) swaps `deck_cur`, and what is not built yet is done there, as the old switch
  did. After the cut the old song's inserts and sends run behind, fed silence (`deck_tails`),
  within a budget (3/4 of a block with the new song).
- **Memory** (DDR from 0xC1800000): Shuttle's own image and statics, 1 MB of heap, then the
  modules' memory up to the crash snapshots below the GM tables (`app/main.c`). The modules'
  memory holds the images and their kept blocks from the top (wavetable's banks, 3.6 MB) and
  each deck's instances from the bottom, a quarter of the room each, at most 3 MB. The songs'
  texts (the save, KEEP, the cue, BACK's copy, the song being loaded, RECOVER's record, the
  texts waiting for the stop) share one 2 MB space in blocks of their real size (`texts.h`,
  docs/design/2026-11-28-text-space-design.md): sized for the largest song each, they took 9 MB
  from the modules once. `tools/appmem.py` checks the modules keep 16 MB.
- **The screen** (`screen.h`, from the `shuttle_view` that `view.h` fills; screen v2,
  docs/design/2026-12-02-screen-v2-design.md): fixed regions, top to bottom: the top bar (the
  song and the set's place, REC's circle, PLAY, bar.beat, tempo, clock, battery; its colour the
  load), the track strip (a level a track, mute, focus), the chain row, the body (the
  module's picture, the master's and the CPU's side strips, a hint line at its foot, the message
  band over it while there is something to say), the page row (the pages by name, the module's
  status word), four knob cells, and the bottom bar (the keyboard: key, scale, octave; mutes,
  states, scenes; violet in half select). Text in two fonts, font15 (Hako's) and a 6x10
  (`app/font10.h`). Colours are functions (`R_*` roles, mapped by a theme), never hues, in the
  host and the ABI. A module's picture is declared, not chosen by its name (§13): ABI 2.3's
  `page_view` names a kind per page (steps, rings, lanes, an envelope, a wave, meters, text),
  drawn by the host from the module's `view` data, or a canvas the module draws itself through
  `draw` (a small set: rect, line, text; clipped to the body; a budget of pixels a draw, past it
  cut and deferred). The host's own pages (the lists, MIX, the set) share one list piece
  (`sc_list`: ten rows, a chip, details right-justified, a thumb), one knob page and one hint
  line. Drawn in pieces, each skipped when its signature is unchanged and drawn only if its own
  last cost fits the room left (`ui_room`): up to the next block's finish, less the larger of the
  audio's recent level plus a quarter block and its peak of the last 16 s plus an eighth. It may
  borrow the other block's slack (an overrun, on purpose); it must leave the next audio its peak
  (JOURNAL 2026-11-05). The lab's text copy of the screen also runs in the wait for a block.

## 4. Testing

Three layers, all used for every change ([docs/TESTING.md](docs/TESTING.md)):
1. **Host tests** (`tests/host/`): the modules, and the app itself compiled against
   `tools/hostrack/` (fakes of the unit's drivers over Hako's SDK: audio blocks, MIDI, panel
   events, a RAM disk, a cycle counter). The same `main.c` runs as the desktop build
   (`make deskrack`) and the web build (`make web`, Emscripten).
2. **On the unit**: RAM-run over SysEx, drive the panel and read the screen over MIDI (Hako's lab,
   `tests/unit/`), record its audio from the interface's inputs 1-2 (`tools/listen.py`), measure
   costs (`tools/bench.py`).
3. **The player**: what the owner hears and feels; their findings become rules (§5, §6).

## 5. What is deliberately not here

No RTOS, no heap on the unit, no graph patching on the unit, no GPL on the unit, nothing
flashed, nothing written outside `SHUTTLE/`. See [GOALS.md](GOALS.md).
