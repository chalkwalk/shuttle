# app/: Shuttle itself

The app: the host for [modules](../msdk/module.h), five tracks of five stages and a sixth chain for
the set, built against [Hako's SDK](../hako/sdk/README.md) (`make app`, then `hako pack`). The player's
manual is [docs/MANUAL.md](../docs/MANUAL.md); this page is how it works inside.

On the unit it lives in its own folder, `SHUTTLE/`: `SHUTTLE.APP`, the modules in `MODULES/`,
`GM.FNT`, and `DATA/`, the only place it writes. The folder may have any name (`SHUTTLE2/`: a second
Shuttle with its own songs): the launcher tells the app where it is (`sdk/launch.h`); sent over MIDI,
it uses `1:/SHUTTLE`.

## How it works

- The files are read whole into a 2 MB buffer (FatFs, drive `1:`). Changing a slot loads
  just that module at the free end of the module pool (`msdk/modload.h`, a bump allocator at
  from the end of Shuttle's own memory up to its crash snapshots, about 21 MB; the old one's memory stays used); when the pool is full, or for a
  song, it is emptied and every slot loaded again from the buffer, each keeping its
  parameter values. A load plays on without a gap when the module's start fits in the time
  before the next block: each module is made twice at start-up and its second start timed
  (the first makes what its instances share, as wavetable's bank). One that doesn't fit, or
  a reload of every slot, lets the filled block play out, then silences (≤ 2.7 ms).
- The screen keeps room for the audio's peak in the bar's 16ths where it comes (the
  downbeat's chords), not in every block, so the panel still gets turns at a busy bar.
- A turned knob goes ahead of the rest of the screen: its value is drawn in two small pieces
  (ring, then number), tried before the other pieces while it waits, and its part of the
  panel is sent first; the OUT meter gives way (at most 25 times a second, not while a knob
  waits). When the audio leaves no room, one pass in three still draws 0.15 ms inside the
  margin kept for the next block, unless that block is a downbeat or the pass would end past
  the next block's peak (the floor). On the user's five-track song at 75-90 %: a turn shows
  in under 20 ms mostly, at worst about 0.3 s (2026-11-21).
- The last 8 late blocks and the last 8 voices the governor cut are kept in RAM (`plog`);
  `python3 tools/latelog.py` reads them over USB: when, where in the song, each track's time,
  and why.
  The keys held into the chain (`keys_vel`) and the notes the engine sounds (`sound_vel`)
  are kept so a reload plays on.
- Each block: the MIDI module's `tick`, the engine's `render` into float buffers, each
  effect's `process`, clipped to ±1 and converted to the codec's 32-bit samples. The MIDI
  module's output comes back through the host's `midi_out` and goes to the engine
  (`note_on`/`note_off`) and, for CCs, to every slot's `cc`.
- The screen is drawn a region a block (`screen.h`: status, chain, stage header and body,
  keyboard, OUT meter, each parameter cell; each under about 1 ms, measured on the unit),
  then sent to the panel in what is left of the block (`sdk/fb.h`), so drawing never makes
  the audio late. Lab text row 15 shows the slowest region.
- A polyphonic engine (polysaw, fm2) gets every note as it is; Shuttle's own voices are
  for engines flagged MOD_F_MONO (macro).
- A module whose block has a NaN or an infinity in it (an unstable filter: its state then
  keeps it for ever) is made afresh in place with its values, and that block is silent
  (an effect's is passed dry); the status line says "NAME: NaN, restarted".


## Tests

The host tests drive this file through the panel and MIDI (`tests/host/shuttle_test.c`, run by
`tests/host/run.sh`); the unit suite drives the real unit over USB the same way
(`tools/unit_suite.sh quick|full`: the journeys of docs/CUJ.md marked q and f). docs/TESTING.md
has the layers. The first checklist on the unit (2026-10-29) is in git with the old manual.

## On the computer

Shuttle's own `main.c`, unchanged, also builds for the computer: `tools/hostrack/` stands
in for the hardware (panel events in, lab text and screen out, USB MIDI queues, FatFs over
a disk image in RAM, the modules linked in and found by the name in each `.MOD` file), and
`main()` is `shuttle_start()` then `shuttle_block()` for each 64-frame block.

- `make work/host/shuttle_test`: `tests/host/shuttle_test.c` drives it through the panel and MIDI
  (held notes through swaps, the MIDI FX slot, the TYPE guard, scenes, CC 85, KEEP,
  Program Change); `tests/host/run.sh` runs it on a FAT image of `work/modules/*.MOD`.
- `make web`: the same in the browser (emcc, WebAssembly) in `work/web/`. Serve it with
  `python3 -m http.server 8765 -d work/web` and open http://localhost:8765/: the panel
  (mouse, touch, or the computer keyboard), the screen as the unit draws it, the audio,
  Web MIDI in, and the disk to download with the songs saved on it. Everything in it is
  ours or openly licensed (the font is X11 misc-fixed, public domain; the modules MIT and
  Mutable Instruments' MIT code).
