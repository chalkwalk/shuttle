# Taking it on stage

The plan to turn Shuttle into something to perform a set on, agreed with the user on
2026-11-01. It goes before `ROADMAP.md`; `docs/PERFORM.md` stays the design of the
instrument. Costs and gains marked *guess* have not been measured (PRINCIPLES §1).

> **Since the rethink (2026-11-16):** the gestures named here (MENU, SAVE, TAP, MEMORY, Setup, track
> scope) are the old panel's. The panel today is the README's "Panel names", the manual by task
> `app/README.md`, and the journeys `docs/CUJ.md`; the design reasoning here still holds.

## The target

A small rig: the ELZ_1, two other synths, a small mixer. Three audio tracks inside, two
MIDI tracks playing the synths. It runs in two ways, chosen per set:

- **ELZ_1 leads**: its clock and sequencers drive the other two.
- **Pyramid leads**: the Squarp Pyramid sends clock and plays some of the tracks, and the
  ELZ_1's own generators follow.

USB MIDI is the one connection that matters, with DIN reached through it. Decided: 2.7 ms of latency is fine (the 128
frame block may be used), and work is kept by a recovery slot, not by saving over a song.

## The connection

The unit's one USB port can be a host or a device, one at a time. The stock firmware does both,
and we have the code: `sdk/usbhost.h`, TinyUSB with its MUSB host driver, its MIDI host class
(`midi_host.c`) and hubs. Shuttle today is only a device, and a device can't talk to a
USB-MIDI cable, or to most synths' USB ports: those are devices too. So:

| Way | Reaches | Needs | Verdict |
|---|---|---|---|
| ** Shuttle as USB host**, chosen in Setup (`USB: computer` or `gear`) | Over one USB cable: a class-compliant synth, the Pyramid if its USB is a device port, a plain USB-MIDI cable for DIN, several through a hub | Firmware work; the port must power what's on it, or a powered hub | **First choice, if the probe passes** |
| A USB host box (CME H2MIDI Pro, Kenton MIDI USB Host) | One DIN in and out; Shuttle stays a device, as it is | One box; no firmware | The fallback. Works with no firmware change, if it accepts Shuttle (below) |

**The probe, first of all.** Our host code has never run on the unit, and `USBHOST.APP` was
never tried. A small RAM-run app on TinyUSB's MIDI host, with one class-compliant synth on the
port, answers:

1. Does the port give 5 V, and how much? (`patches/hello_host` asks the same for a stick.)
2. Which adapter does the unit's socket need?
3. Do notes and clock pass, both ways?
4. How long does host polling, and plugging or pulling a cable, hold up the main loop? The
   audio block comes first (§3): enumeration must never make it late.

The port is single, so the computer can't watch the probe. It works like this: the computer
RAM-runs it and the cable comes out; the probe follows the ID pin, host with the OTG adapter
in, device (and lab) again without it. It shows what it finds on the screen and keeps a log
in RAM, which the computer reads once the cable is back. The test device is a USB-MIDI
interface with a DIN cable from its out to its in: the probe plays to itself and counts what
comes back and when, with no synth and no person. A Volca or a Liven on the out then proves
it by ear. The interface first, being a small load (a USB-MIDI interface, or the SQ-64 as one):
the Pyramid has its own supply, but it comes after the small load all the same, so
it waits until we know what the port gives.

Losing the computer in host mode is fine on stage. It means no lab, so tests in that mode read
the screen by hand or come back to device mode after.

If the box is used instead: Shuttle presents MIDI and the disk together, and a box may not
take a composite device. It then needs a MIDI-only USB mode.

Wiring, with Shuttle as host (a hub if more than one cable):

    ELZ_1 leads:    ELZ_1 USB -> hub -> synth A (USB), USB-MIDI cable -> synth B (DIN)
    Pyramid leads:  ELZ_1 USB -> Pyramid USB (it is device only, so the ELZ_1 must host),
                    Pyramid DIN A -> a Liven, Pyramid DIN B -> a Volca

With a box the same chains run on its DIN in and out; a synth's out/thru carries them on.

The synths' audio goes to the mixer. AUX IN with the `aux` engine is another way in: a
third synth, or one through the send effects, without a channel on the mixer. (SYNC IN uses
AUX IN's tip; the ring still carries mono audio, as a Pocket Operator sends it.)

## The gear

| Unit | MIDI | Sync | Fits | Checked |
|---|---|---|---|---|
| Liven XFM, 8bit Warps | DIN in, out (Warps: out/thru) | 3.5 mm in, out | Very well: DIN, and can pass clock on to a Volca's sync jack | Specs read |
| Bass Station II, Peak | DIN | | Very well: the bass, the big voice | From memory: check |
| Volca (drum) | MIDI in | 3.5 mm | Well, in a third slot; a drum Volca overlaps track 1 | Retailer listing |
| NTS-1 | MIDI in (first model); mk2's MIDI is over USB | 3.5 mm in, out | Small; check which model | Specs read, jack not confirmed |
| Texture Lab, UNO Synth Pro Desktop, Skulpt | | | Check the jacks first | Not found |

**A first rig to build**: a Liven and a Volca, with no USB of their own: both on DIN, from
the Pyramid's two outs, or from a USB-MIDI interface through the Liven's out/thru (confirm it
per model). The Bass Station II can take a Volca's place later.

## The work, in order

Each stage ends with a check on the unit. Later stages can move; stages 0 and 1 go first.

### 0. The USB probe

As above. It decides stage 2 and what to buy, and it needs nothing changed on the disk.

**Result (2026-11-02, the user's runs):** the probe passes. Through a USB-C OTG adapter and a
hub, with forced host (OK), the unit played an ASM Hydrasynth and heard it, both ways over USB,
and read sticks without errors. Not yet known: whether the port alone powers a bus-powered
device (the second run's power came from the hub's side), a FAT stick mounted, and how much
host polling and plugging cost the audio loop (this app makes no audio). Details:
the elz_1 project's `patches/hello_host` notes. So Shuttle as USB host
(`USB: gear`) is feasible; it is the first choice above. Built 2026-11-03 (b4c17ce) as Setup
`usb: auto` (app/README.md): host with no computer on the port, the computer's device
with one; tried on the unit only with the computer (it stays the device); gear next.

**Steps for the OTG test** (`patches/hello_host` does for a first probe: no log kept, the
screen is the result; photograph it):

1. Computer on: `timeout 90 python3 tools/lab.py run work/apps/hello_host/APP.BIN`. The screen
   changes to the host test. Pull the USB cable; it goes on running in RAM.
2. Nothing on the port: note lines 1-3.
3. The OTG adapter alone, then with the USB-MIDI interface, DIN cable from its out to its in:
   does the interface appear on lines 4-7, and does line 3 show VBUS? If not, OK (forced host);
   if still not, TAP (holds GP4[15] high: **only with no computer on the port**).
4. Keys: line 14 counts out, and in if the loop works.
5. The hub, then the Pyramid (its own supply), the same way. Watch for a sound fault, none
   should exist: this app makes no audio.
6. Power off and on to end it: the launcher comes back.

### 1. Never lose work, never clip

- An unsaved mark in the title (`FaWi*`).
- **Recovery slot**: `RECOVER.CFG`, one file of two records written in turn, within about 5 s
  of an edit, during play too: `sdk/flashbg.h` writes the flash a step per audio block, so the
  sound never waits (done 2026-11-02; at first it was written only when stopped). On start,
  if it is newer than the song: offer it, OK or MENU. Never over a song.
- No prompt on leaving: the unsaved work goes to the recovery slot on leaving, on another song
  and on powering off.
- A master limiter in place of the hard clip. Measure its cost.
- Why a set showed 9-11 late blocks at 64-70 % on 2026-11-01, below where they used to begin
  (about 79 %). Lab polling may have been part of it.
  **Answered 2026-11-05** (period 8): the screen took the room the audio's peaks needed (it
  reserved a fading recent level, not the peak: 2ac73b2, c62e8b2), and the stage body drew
  outside the screen's budget (cc00b0d). The user's set at 57-67 % now plays with no late
  block (`tests/unit/perf_check.py`); a load near 70 % no longer costs a voice (4a9b66f).

*Check*: cut the power mid-edit after a stop, get the song back; a loud set over the top
reads clean; the same set plays without a late block.

### 2. Clock

Most can be done with the computer standing in for the other gear, over the USB it has now.

- Following: start, stop, continue, song position, the launch grid on the leader's bar;
  what happens when clock stops or a cable comes out (keep time, say so on the screen,
  never hang a note); tempo shown steady while the clock wobbles.
- Leading: clock out jitter measured, at 64 and 128 frames.
  Measured 2026-11-01 (elz_1's `tools/clocktest.py`, USB's own millisecond included): following 133
  BPM within 0.1, 96 with 3 ms of wobble within 0.2; ticks gone: `LOST`, on at the tempo,
  back when they return; leading at 64 frames: 0.42 ms sd, 1.2 peak, the same at 57 % CPU.
- A two hour soak each way: no drift, no late blocks. Done 2026-11-02 on 7951f3a, So01 playing
  (`tools/clocktest.py`, 7200 s each): leading, 345612 ticks, 120.004 BPM, gaps sd 0.67 ms
  (19.3-22.0), 0 late; the ticks wander up to 36 ms off a straight line over the two hours
  (~5 ppm, the unit's crystal against the computer's clock). Following 128 BPM with 2 ms of
  wobble: shown 127.4-128.5 (mostly 127.8-128.2), never LOST, 0 late in 3593 reads.
- The panel as the Pyramid's keyboard: `local remote` (MIX): the keys go out only, on the
  track's `out ch`, and what the Pyramid sends back plays the tracks. Host-tested; real check
  when the Pyramid is on the port.
- Then host mode (or the box), then the Pyramid, a Liven and a Volca for real, SYNC IN and
  OUT included (never yet tried on the unit).

*Check*: the rig plays a 30 minute set in both modes and stays in time by ear and by
recording.

### 3. CPU headroom

One at a time, each with `tools/bench.py` before and after.

| Try | Gain (*guess*) | Cost |
|---|---|---|
| Part of L2 as SRAM for audio buffers and voice state | 10-30 % | less L2 cache; the module loader must place things |
| 128 frame block | 10-20 % | 1.3 ms more latency, a coarser clock grid; check it against stage 2 |
| TI's compiler or better flags on tight loops, GCC against TI measured | 20-50 %, C modules | builds must still work with GCC alone (GOALS, part 3) |
| Effects asleep when nothing reaches them and the tail is gone | a few % | **done** (`FX_SLEEP`, app/main.c) |
| `macro`'s cost shown as models are browsed | none, but fewer surprises | **done** (`cost_room`: the model's %/voice and the room left, in the status line) |

*Check*: the first rig's set peaks under 60 %, with room to spare for a scene change.

### 4. The panel

The grammar of track scope stays. Saved files don't change: this is all view.

- Done 2026-11-01 (all but named pages from modules): Setup, MIX split into named pages, page jump.
- **Setup**: tap MENU for a list (UP, DOWN, an encoder, OK): Song, Clock, MIDI, Panel, Disk.
  Nothing in it interrupts the sound. The tap must not get in the way of the double tap.
- **MIX** keeps the track: level, pan, sends, voices, MIDI out, its controls. Modulation
  (LFOs, wheel, pressure, bend) gets a page group of its own. Song, clock and unit settings
  go to Setup.
- **Named pages** (done 2026-11-01, ABI 12: fm4 first): a module names its pages (appended to the ABI, §9), page 1 holds the four
  that matter, the header shows where you are.
- **Page jump**: a stage button held + TYPE.

*Check*: the user finds any setting without counting pages, and `tools/lab_tracks.py` passes.

### 5. MIDI for the rig

- A documented map, so the Pyramid can play the set: scene launch, mute per track, a state
  per track, transport. Done: Program Change loads a song, CC 85 a state and CC 86 a mute to
  the track on that channel, CC 87 a scene (app/README.md, MIDI for the performance).
- External synths as real tracks: a state or scene sends the Program Change that goes with it.
  Done (2026-11-01): MIX `program`, each track's and each state's; sent when it changes.
- MIDI tracks show well in track scope, with their channel. Done 2026-11-03: a track with no
  voice shows `ch N` (its MIDI out) where voices are, or `no out`.

*Check*: a set run from the Pyramid alone, hands off the ELZ_1.

### 6. A whole set

- **A second song waiting** (the user, 2026-11-01, after the Hapax): the instrument should move
  between saved songs, not only evolve one. Pick a song to cue it (or the set list cues the
  next one by itself); it loads behind the one playing; a press, a bar line or Program Change
  switches over with no gap. The clock runs on through it, so the new song starts on the bar.
  Built in three steps, each worth having alone:
  1. *Cue*: done: choose a song, OK, it comes in on the launch grid; OK again now, MENU not.
     The gesture is final from here on; only the gap shrinks. Measured on the unit: 3 ms for a
     polysaw song, 22 ms for a heavy one (euclid, macro, reverb: 54 % CPU), of which macro's
     start alone is 14 ms, ten blocks. Of those 14.9 ms, 13.5 were checking and copying its
     337 KB image and 0.5 the cache flush; its setup is 0.8 ms (and 0.8 for each further
     voice). So each module file is now loaded once (at start-up, every one: 603 KB in all) and
     kept; a song only makes instances. macro's start: 0.9 ms (2026-11-01, on the unit).
     Every module's start, measured then (ms): wavetable 58.9 (it made a bank of tables in
     create), grains 8.2, delay 4.1 (their buffers zeroed), the rest under 1. wavetable now
     keeps each bank in memory its instances share (mod_host.shared, ABI 11): 70 ms the first
     time after power-up, 2.1 ms after. 128-frame blocks measured and set aside: a module's
     code cold costs <1 % more than hot, and Shuttle's own share of a block is ~4 %. The load begins that long *before* the grid (25 ms, or
     the last load if longer), so the gap falls ahead of the downbeat and the first note is on it.
  2. *Set list*: done: `SETLIST.CFG`, song numbers in order; when one comes in, MEMORY shows
     the next and OK cues it (app/README.md). On the unit 2026-11-01, after a crash too.
  Before it, two cheap cuts (2026-11-01, on the unit): leaving an edited song wrote
     RECOVER.CFG at the grid, 220 ms of silence and the new song ~200 ms late; its text now
     goes to RAM (0.8 ms) and to the disk at the next stop. And the cued song's file (1.9 ms)
     is read at the cue. A light song now switches in under 1 ms; what is left is the
     modules' starts (macro 0.9 ms, wavetable 2.1, the rest under 1).
     And the old song no longer stops with a click: the block before the load fades it to
     nothing, and that block is heard before the stall (audio_drain: up to 2.7 ms more, ahead
     of the grid like the rest).
  3. *The second deck*: two module pools and two sets of track state, Shuttle playing one
     and building the other a step a block in the time left, then swapped at a block's start.
     No flash stands in the way: module files are already in RAM, and a song's file is a small
     read. What does: `cfg_load` writes straight into the live tracks, so it must learn to
     write to the other deck; a module's create can't be cut in pieces, and macro's does not
     fit in the time left (so make its start faster, or the audio block moves to an
     interrupt, a large change); and the send tails: cut, or both decks run for a moment at twice the CPU.
     **The tails, done the cheap way (2026-11-12):** a send the new song has too (same module, same
     send) is kept, its memory at the bottom of the pool, and rings through the switch; the
     others fade as before. No second deck needed for the common case (reverb on A).
     Notes out end at the switch; each external synth gets its Program Change there.
     **Done (2026-11-26)**: the second deck as designed with the user
     (docs/design/2026-11-26-second-deck-design.md, the plan beside it): built behind
     in the time left, the cut on the grid with the old song's tails ringing on, tempo and key at
     the cue, the background view; today's switch is the fallback.
- A set list and a shorter gap: as above.
- Modules in user mode: a stuck one is muted and the set goes on (elz_1's docs/PROTECTION.md, step 3). After the stage (the user, 2026-11-02).
- A printed overlay: done (2026-11-04), every control and key named in three layers, measured from a scan (`docs/ux/overlay-a4.pdf`).
- Snapshots: done for the song and for a track (2026-11-02, after Lockstep's marks:
  app/README.md). Open: a track going back to other modules makes them on the grid (one
  late block seen with drums); making them ahead, as the second deck would, removes it.
  Measured 2026-11-05 (elz_1's `tools/scenarios/track_back.py`): 0 late in 5 at 28 %; on the user's set
  (57 %) 1 in 5, row 16 `La13/14`: the grid's audio pass made the module and ran 1.3 ms. No voice
  is cut for it (a load's window). **Moot since the rethink (2026-11-25 note):** a track's snapshot
  went with phase 4 (BACK, one copy; `track_back.py` removed then), and a state recalls values only,
  never modules, so nothing makes modules on the grid any more.
  The unsaved work is written in the background (b4e722b: the flash erases while the audio
  runs, no silence). MPE per track: done (2026-11-04: a track's MIX `in ch` `MPE` takes the zone, focused or not; bend range and Y stay the unit's, the controller's). An upper zone for a second MPE track is open.
- The browser editor and song backup, from the web build.

## Not doing

- **A USB stick as the plan for storage**: it needs host mode, which is for MIDI here; a hub
  might carry both, but nothing depends on it. The disk stays at 8 MB, 214 KB free: new files
  must stay small.
- **An operating system** (GOALS, part 3; elz_1's docs/PROTECTION.md).
- **Overclocking**: reliability first.
- **SYNC OUT as the main clock**: it takes the left channel of the only output.

## Needed from the user

- For the probe: the USB-MIDI interface, an OTG adapter for the unit's socket, a DIN cable.
- The Pyramid's power: settled, it has its own supply. A hub (Shuttle's stack takes one, up to five devices) would need its own power too: the ELZ_1's port is unmeasured.
- The jacks of the Texture Lab, UNO and Skulpt, if they join.
- A host box only if the probe fails.
- Time with the rig for the end of stage 2. Everything else can be tested without it.
