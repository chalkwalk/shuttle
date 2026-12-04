# Shuttle

**Shuttle** is a five-track instrument for the **Sonicware ELZ_1** (the original, not the ELZ_1
*play*), an app for [Hako](https://hako.chalkwalkmusic.com), the open firmware platform for that
synth. It is an all-round groovebox for solo sets, whether prepared (a set list of songs,
played through scenes and mutes), half improvised (saved songs played into) or improvised from a
new song. You record phrases live and set generators going, play them against each other, and
build and change a piece on the bar, with no laptop, by hand first: the screen is there for the
look that pays, in fixed places. It also sequences external synths and keeps a rig's clock. Each track is a chain of loadable modules: sequencers and generators, synth engines,
effects. You can swap them, save them and play them live.

<p align="center">
  <img src="website/static/img/screens/splash.png" width="240" alt="Shuttle starting, on Hako">
  <img src="website/static/img/screens/playing.png" width="240" alt="A song playing: track 1, its sequencer's steps">
  <img src="website/static/img/screens/tracks.png" width="240" alt="TRACKS held: the five tracks">
</p>

It is opinionated. There is one way to do each thing, the gestures combine, and learning them
pays off. The ideas behind it are in [PRINCIPLES.md](PRINCIPLES.md).

**Try it in a browser** first, with no unit: [shuttle.chalkwalkmusic.com/try](https://shuttle.chalkwalkmusic.com/try).

This README is for **players**. Developers: see [Other parts](#other-parts-for-developers)
below and [AGENTS.md](AGENTS.md).

> Unofficial: not by, affiliated with or supported by Sonicware. Shuttle runs on Hako, which
> means flashing Hako's loader once with the unit's own SYSTEM UPDATE; the boot menu, and with it
> the way back to Sonicware's firmware, is never touched.

## What it does

- **Five tracks**, each a chain of five stages: SOURCE (a sequencer or generator: `seq`, `euclid`, `lanes` (drum lanes),
  `turing`, `melody`, `arp`... or the keys) -> MIDI FX (`scale`, `chord`, `metric`...; up to three in a chain) -> VOICE (an
  engine: `wavetable`, `fm`, `acid`, `pluck`, `mallet`, `drums`, `gm`, `aux` (the audio input),
  `looper` (an audio track), and drones that sound with no notes: `drone`, `organism`, `weather`)
  -> INSERT (an effect) -> MIX (level, two sends, pan; then a list of what is set once). The module
  list: [docs/CATALOGUE.md](docs/CATALOGUE.md).
- **The set**, a sixth chain: SONG (the song list, tempo, key, scale, grid; 22 song lists, a white
  key each, to sort songs into and play as sets), SEND A and SEND B
  (the effects the tracks share: `reverb`, `delay`, `chorus`, `tape`, `drive`, `grains`), INSERT
  (the master: the EQ, then the dynamics with the master level) and MIX (the unit's list).
- **One record act**: REC records what the focused track takes, notes (`seq`) or audio (`looper`,
  from AUX IN, another track or the set). KEEP + REC keeps what you just played without having
  armed. TRACKS + NO is BACK: the one thing just destroyed, put back.
- **States and scenes**: each track keeps five states, the set five scenes; they launch on the
  **grid** (the next bar by default; a double tap: now). Storing a scene keeps what you hear: the
  tracks you played with get states of their own, and it asks before changing another scene. A track can be bounced to audio in place.
- **Songs** (by name, up to 1007, on the disk) keep every track, its states and the scenes; a USB stick keeps their
  audio. (Program Change selects no song, in or out: songs have names, not numbers.)
- **Clock**: internal, USB MIDI clock, or SYNC IN; MIDI clock out. **External MIDI**: track n plays
  channel n; pitch bend, wheel, poly aftertouch, MPE and release velocity reach the engines.
- **Knows its limits**: every module's cost was measured on the unit; the top bar's colour shows
  what the song could take and what runs now, and if the DSP ever runs late Shuttle drops one voice rather than clicking.

## How hard it works

Shuttle is built to run the ELZ_1's DSP close to its ceiling without the sound ever breaking up.
That was a choice: more voices and heavier engines than a cautious design would allow, at the
cost of being able to ask for more than the unit can give. Sound always comes first. When the
DSP is near full, the screen and the panel get what is left, so **the panel slows down on
purpose** (a knob answers later, a page draws slower) while the audio carries on; if a block
would still be late, one voice ends quietly rather than a click.

What that means when you plan a set:

- **A track that only plays an external synth over MIDI costs next to nothing.** Three tracks of
  sound and two of MIDI out stay fluid almost always.
- **Four or five sound tracks can reach the ceiling**, with heavy engines (pads at full
  polyphony, physical models, the drones) sooner. The top bar shows it before you
  play: green has room, yellow when every track at its limit would be over, orange as the CPU
  climbs, red when a block was late.
- **Bounce a track to free the DSP**: KEEP + the track's black key turns it into audio in place
  (playing audio back costs far less than most engines and effects); BACK brings the original
  back. The manual's [Cost](docs/MANUAL.md#cost) and [the bounce](docs/MANUAL.md#audio-the-looper-and-the-bounce)
  say more.

## Getting it onto a unit

1. **Install Hako** ([its guide](https://hako.chalkwalkmusic.com/docs/owners)). You can keep
   Sonicware's instrument in Hako's menu beside Shuttle.
2. **Install Shuttle**, in any of three ways:
   - **From the browser:** Hako's [Apps page](https://hako.chalkwalkmusic.com/apps/), in Chrome or
     Edge, with the unit on USB showing the launcher's menu. **Try it** runs Shuttle without
     installing the app. Shuttle loads its modules from the disk, so Try it puts those on the
     disk first and says so. **Install** puts the whole of `SHUTTLE/` on the unit's disk.
   - **By hand:** a release zip holds the `SHUTTLE/` folder. While the launcher's menu shows, the
     unit is a USB disk: copy the folder to its root and eject. `INSTALL.TXT` in the zip says how
     much room it takes.
   - **From a checkout:** `make install` (it uses `hako install`; see [Building](#building)).
3. Pick **SHUTTLE** in the menu. It comes with six demo songs (the set's SONG, SELECT to one, OK).

Shuttle keeps everything in its own folder: the app, `MODULES/`, `GM.FNT` (the General MIDI
sounds) and `DATA/` (your songs and settings). Songs made with the app before it was called
Shuttle (the elz_1 project's "rack") can be brought across once: see [songs/README.md](songs/README.md).
Better General MIDI sounds, from a soundfont you choose: [docs/GMFONT.md](docs/GMFONT.md).

## Panel names

Shuttle gives almost every control a new job, so **a printed overlay helps a lot**, the block of
eight most of all. Two ways to print one at 1:1, both from `tools/overlay.py` and measured from
the unit:

- [docs/ux/overlay-pieces.pdf](docs/ux/overlay-pieces.pdf): **five pieces on one Letter page**:
  the stage buttons and encoders, the block of eight, and a strip behind each group of five
  black keys. Each sits on its own controls; the cut lines are `overlay-pieces-cut.svg` and
  `overlay-pieces.dxf`, for a vinyl cutter or a print shop.
- [docs/ux/overlay-letter.pdf](docs/ux/overlay-letter.pdf) (or
  [overlay-a4.pdf](docs/ux/overlay-a4.pdf)): the whole sheet over two pages, to tape together,
  and a reference card of what the sheet has no room for. Cut lines: `overlay-cut.svg`, `overlay.dxf`.

Print at 100 % (actual size) and measure the 100 mm bar before cutting.

The five stage buttons sit over the five encoders (SELECT, 1-4), a column each. Right of them, a
block of eight, as the overlay prints them ([docs/ux/overlay.svg](docs/ux/overlay.svg)); Sonicware's
names in brackets:

```
  UP [MEMORY -]    KEEP [MEMORY +]    NO [SAVE]    REC [TAP] *
  DOWN [MENU]      TRACKS [DOWN] *    OK [UP] *    PLAY [OK]
```

| Button | Job | LED |
|---|---|---|
| **TRACKS** | the one shift: held, the SET face (the buttons pick tracks, the black keys the grid); tapped twice, the same latched; once, back | lit: the SET face |
| **OK** | yes; now | blinks: something waits, or a question is asked |
| **REC** | record on the focused track | the beat while playing; quick blinks armed; lit recording |
| **PLAY** | play / stop (stop goes back to bar 1). Held + turn, or + REC tapped: the tempo | |
| **NO** | calls off what is asked or waits. Held + a thing: not that one. With TRACKS: BACK | |
| **KEEP** | held 0.4 s: save the song. Held + a target: keep it there | |
| **UP / DOWN** | octave (TRACKS held: transpose) | |

What each control means, complete (docs/ux/PLAN.md 2.7):

| Control | Alone | A thing held | TRACKS held | KEEP held |
|---|---|---|---|---|
| stage buttons | SOUND: the stage, again its next page. SET: as with TRACKS held | | tap: focus that track; tapped twice: half select (again: full); hold one, tap others: a key group | |
| SELECT | SOUND: the stage's pages, both ways (an empty stage: its module, OK loads it). SET: track 1's level | a stage: its module; let go: load it (NO first: nothing) | the SET face's | on the song list: move the song within the list shown |
| 1-4 | SOUND: the page. SET: levels of tracks 2-5 | a stage: peek. A track: its sound (VOICE page 1). A scene key: morph. PLAY: tempo | the SET face's | |
| black keys | notes (SET latched or half select: as with TRACKS held) | | low five: that track's mute, on the grid (double tap: now); middle: its states; high: scenes | store a state or a scene; a track: bounce it in place |
| white keys | notes (half select: the song's scale) | NO, on the song list: the song out of that key's list | on the song list: show only that key's list (again: all) | the song into that key's list (A-V) |
| OK | yes; else all that waits, now | switch it (a stage: bypass; a track: solo; keys: free) | the set, in (SONG page 1) or out | update the current scene |
| NO | call off all that waits | recording: wipe (+ a key: that note) | BACK; + a waiting target: that one off | |
| REC | record | a track: there. PLAY: tap the tempo. NO: clear the track's sequence | | keep the last bars |
| PLAY | play / stop | a track: relaunch | the song behind's view (again: out) | |
| KEEP | held 0.4 s: save the song (on SONG's `a new song`: a copy); a tap says to hold it | NO: the song the list shows, to the trash | | |
| UP / DOWN | octave | | transpose | |

No control means more than four things. Panic is NO held + OK.

## How it thinks

- **Two faces.** SOUND is the focused chain: the buttons are its five stages, the encoders its page.
  SET is all the tracks: the buttons pick tracks 1-5, the black keys are the grid (mutes, states,
  scenes), the encoders the levels. TRACKS held gives SET while held; tapped twice it latches (one
  tap: back). The white keys always play; with TRACKS held or latched they play the song's scale.
- **Half select.** TRACKS held and a track tapped twice: the black keys are the grid and the white
  keys the song's scale without holding anything, on any page (the black keys' strip stays on
  screen). Again: full, every key its note. MIX's `keys` says which a start begins in.
- **Record it, or set it going.** A track's material is a phrase you record (REC: `seq` for notes,
  `looper` for audio) or a generator (`melody`, `turing`, `euclid`...). Most sets mix the two.
- **What is played is played; BACK is one step.** Shuttle keeps one copy of what the last
  destructive act replaced (a take, a wipe, a module swapped, a song loaded, a state or scene
  overwritten). TRACKS + NO puts it back; again, forward. States, scenes and KEEP are for coming
  back on purpose.
- **Never lose the sound.** Nothing you edit cuts a note: a held chord moves to the new engine,
  and saving and loading happen while it plays.
- **Changes land on the grid.** While it plays, anything that changes *what* plays (a mute, a
  state, a scene, a song) waits for the grid and blinks. A double tap on it: that one now. OK: all
  that waits, now. Stopped, everything is immediate. Sound edits are always immediate.
- **OK is yes, NO is no, and a NO never destroys anything.** NO calls off what waits or is asked;
  held while recording it wipes what passes, and a tap gives it back.
- **Each setting has one home.** A track's: its stages and its MIX (one knob page, then a list).
  The set's: the sixth chain (TRACKS held + OK). The unit's: the set's MIX list.
- **The screen says what will happen, always in the same place.** The top bar is the song and the
  transport, the strip under it the tracks, then the focused chain, its picture, its page and
  knobs; the bottom bar the keyboard (violet in half select; mutes, states, scenes). A message
  over the picture's foot names what waits and what the next press does.

## The grammar: seven rules

1. **Tap a thing: go to it, or toggle it.** A stage: focus it (again: its next page). A track: mute
   (an empty track has nothing to mute: the status says how to work on it). A state or scene:
   launch. A muted track still plays what you play on its keys: the mute silences what it plays
   by itself (its source, a take, a latch).
2. **Hold a thing and turn: its knobs.** A stage: its page from anywhere (the peek). A track: its
   sound. A scene key: morph toward it. PLAY: the tempo.
3. **Hold a thing and press OK: switch it.** A stage: bypass. A track: solo. (Keys + OK is free:
   a held chord is the `hold` module's.)
4. **Hold a track and press REC or PLAY: that button, for that track.**
5. **Hold KEEP and press a target: keep it there.** A state, a scene; a track: kept as audio (the
   bounce in place). KEEP + REC: keep what was just played.
6. **What changes the music lands on the grid.** Double tap a target: that one now. OK: all now.
7. **OK is yes. NO is no.** NO held + a thing: not that one. TRACKS + NO is BACK.

One timing window, with one meaning: a double tap (0.4 s) means "now", only on a thing that waits
for the grid. There is no long press.

## Playing: the short version

| | |
|---|---|
| a stage button (SOUND) | focus SOURCE, MIDI FX, VOICE, INSERT, MIX of the focused track; again: its next page |
| SELECT | the stage's pages, both ways; on an empty stage choose its module, then OK (on the set's SONG: the song) |
| encoders 1-4 | the page's parameters (slowly fine, fast coarse) |
| a stage held + SELECT / + 1-4 | its module, loaded when you let go (NO first: nothing; OK: load and go on) / its knobs from anywhere (the peek) |
| MIX | page 1: level, send A, send B, pan; then the list: SELECT moves the line, encoder 1 sets it, 2-4 the three below (voices, bend, swing, fade, stage levels, the LFO, MIDI, wheel and pressure) |
| keys, UP/DOWN | play the focused track (or the key group); octave |
| REC | record on the focused track: stopped, armed (PLAY or the first key starts it); playing, from the next grid line (OK: now); again: the end on the grid (a double tap: now). A first take goes on as a dub (a double tap: no dub); left running it stops at the most (seq 64 steps, seq2 128), its last bar counted down in amber. A track with material: a take over it, dub (at once) or replace (on the grid; a double tap: now), NO then REC flips which; the top bar's circle says which (blue dub, red replace; small idle, large recording). Knobs turned while seq records are kept as moves and played with the loop (four a track; NO held + turn clears one). On seq's step page with REC lit, the keys write steps |
| NO held while recording | wipe what passes (a tap: nothing wiped) |
| NO held + REC | replace or dub: how every take goes over a loop (global, not saved; the top bar's circle: red replace, blue dub). To clear a track, hold NO through a dub's loop |
| KEEP + REC | keep the last bars just played (notes, or audio on a looper) |
| TRACKS + NO | BACK: the last take, wipe, swap, load or store undone; again: forward |
| TRACKS held + a stage button | focus that track; hold one, tap others: a key group |
| TRACKS held + OK | the set (SONG page 1); again, or TRACKS alone: out |
| TRACKS tapped twice | the SET face latched: as TRACKS held (buttons pick, black keys mute/state/scene, encoders levels); one tap: back |
| TRACKS held + black keys | low five: that track's mute, on the grid (double tap: now); middle: the focused track's states; high: scenes |
| KEEP + a black key | store a state or a scene; a track: bounce it to audio in place |
| a track held + 1-4 (SET) | its VOICE's page 1: the module's four most playable knobs |
| OK | yes; all that waits, now |
| PLAY | play / stop; held + turn: tempo; held + REC taps: tap tempo |
| KEEP held 0.4 s | save the song (a new one is named: two words, renamed on the set's SONG); BACK right after: the file as before |
| NO held + OK | panic: every note off, the drones quiet |

**Samples** (with an OTG adapter and a USB stick): put WAVs in the stick's `SHUTTLE/DATA/SAMPLES/` (16 or 24
bit, 44.1 or 48 kHz; RAM for a 5-bar loop is always kept free, so a WAV that would take it is
refused as "no room in RAM"). VOICE `sampler`; its last page, SOURCE: SELECT moves the line, encoder 1
chooses, OK does it. `src 1`-`16` take a WAV (or a bounce) each, a slice on the next key from C3 (the lowest key at
octave 0; each line shows its keys: `KICK C3`, `BREAK100 C#3-G#3`; a key played says its slice,
`C#3 SNARE 0.00-0.35 s` for two seconds, or `no slice` and where the slices are);
`chop` plays a source and each key you tap cuts a slice there (OK keeps them, NO calls it off,
BACK takes them back); `tempo` (PLAY held + REC taps it), `fit to song` and `follow` keep a
source in time; `save instr` keeps it all on the stick as `SHUTTLE/DATA/INSTR/I001`..., `load instr` brings it
back. VOICE leaves SOURCE for page 1; VOICE held + SELECT chooses another module. The slice's own pages:
start and end (its waveform under the knobs), envelope, reverse, choke, loop, gate, root and fine
(`mode` chromatic plays the chosen slice on every key). A key you press puts its slice on the knobs
(notes from a generator don't); the `slice` knob turned below C3 is `all`: a value turned then is
set on every slice (a chop's choke off for polyphony, one decay for all).

The full manual, by task, is [docs/MANUAL.md](docs/MANUAL.md);
the design behind it is [docs/PERFORM.md](docs/PERFORM.md) and [docs/ux/PLAN.md](docs/ux/PLAN.md).
New here? [docs/TUTORIAL.md](docs/TUTORIAL.md) builds a track from nothing, step by step.

## Other parts (for developers)

- **The module SDK**: write an engine, effect or sequencer for Shuttle. Start with
  [modules/README.md](modules/README.md), then [docs/MODULES.md](docs/MODULES.md).
- **The app** ([app/](app/README.md)): how Shuttle works inside, on Hako's SDK.
- **Testing**: the host tests (`make test`, the last line `ALL PASS`), the unit suite
  ([tests/unit/README.md](tests/unit/README.md)), Shuttle on the computer, and the web build: [docs/TESTING.md](docs/TESTING.md).
- **Songs**: the demos and the converter, [songs/README.md](songs/README.md).

Project documents: [GOALS.md](GOALS.md), [PRINCIPLES.md](PRINCIPLES.md),
[DESIGN.md](DESIGN.md), [ROADMAP.md](ROADMAP.md), [JOURNAL.md](JOURNAL.md), [HANDOFF.md](HANDOFF.md),
[CONTRIBUTING.md](CONTRIBUTING.md).

### Building

Linux (x86-64), Python 3 with numpy, `mtools` and `dosfstools`, and Hako's C6000 compiler:

    git clone --recurse-submodules https://github.com/chalkwalk/shuttle
    cd shuttle
    hako/toolchain/build-gcc-tic6x.sh          # once: Hako's compiler, into hako/third_party/
    make                                       # the app and the modules
    make test                                  # the host tests: the last line ALL PASS
    make run                                   # run it on the unit from RAM (the launcher's menu showing)
    make install                               # or install it on the unit's disk
    make web                                   # Shuttle in a browser (needs Emscripten)
    make release                               # work/release/shuttle-VERSION.zip

## Licence

Shuttle's code is MIT ([LICENSE](LICENSE)). The code it uses from others keeps its own licence:
[THIRDPARTY.md](THIRDPARTY.md). Not by, affiliated with or supported by Sonicware; ELZ_1 is
Sonicware's trademark.
