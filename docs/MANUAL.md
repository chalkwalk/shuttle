# Shuttle: the manual, by task

The grammar it uses (two faces, one shift, seven rules) is in the [README](../README.md#how-it-thinks),
with the panel's names; [TUTORIAL.md](TUTORIAL.md) builds a piece from nothing; [CUJ.md](CUJ.md) lists
the journeys and what each costs; the design is [ux/PLAN.md](ux/PLAN.md). Shuttle keeps its files in
its own folder on the unit's disk, `SHUTTLE/`, and writes only in `SHUTTLE/DATA/`: songs (`PATCH/`),
`SHUTTLE.CFG`, `SET.CFG`, `RECOVER.CFG`, `LISTS/`. The launcher's MINUS then OK on SHUTTLE empties
`DATA/` (a factory reset).

## The screen

Every field has a fixed place; nothing moves or opens to push others aside. From the top:

- **The top bar: the song and the transport.** Left, the song by its short form, two letters of
  each word of its name (`FaWi*` for "Faded Wire", `*`: changes not saved yet; `new` before its
  first save), always the song you hear; then, small, the set: the running list's place (`C2/5`,
  `~` on a detour) and the song behind (`>MeQu`, `60%` while it loads, `!` when cued). Right:
  REC's circle (below), PLAY's state (a triangle playing, a square stopped), bar.beat, the
  tempo, the clock (`I` internal, `E` outside, crossed in red when lost) and, on batteries, the
  battery. Its colour is the load: green all fits; yellow the estimate (every track at its voice
  limit) over a block while what runs is fine; orangey yellow from 65 % of the CPU, reddy orange
  from 85 %; red for a second after a late block or the governor's cut. A tick along its foot
  marks the estimate.
- **The track strip**, under it: a column a track, over its button: the track's level now (green,
  amber near the top), a red line in its place when muted, the focused track framed white.
- **The chain row**: the focused track's five stages as boxes, each named by its module (`>` the
  focused stage, lit amber; cyan while SELECT chooses), one over each stage button.
- **The side strips**, down the body's edges (not in track scope): on the left `M`, the master's
  level, left and right, green, amber over -6 dB, red over -1 dB, with the peak held a moment
  (1.5 s); on the right `%`, what plays now as blocks on the CPU's colour (amber from 65 %), ticks
  at 50 and 75 %, the peak held 3 s.
- **The chain row**: the focused track's five stages as boxes (`>` the focused stage, cyan while
  SELECT chooses), one over each stage button.
- **The stage's picture**, the width between the strips: what the module asks for on that page
  (Euclid rings for `euclid`, rows of dots for `lanes`, seq's steps, an envelope's shape, a
  sample's wave, seq2's notes), else the notes sounding for a voice, levels for effects, the EQ's
  curve, the gain taken off by the compressor and limiters.
- **The page row**, over the knobs: the module's pages by name, the shown one lit, and the
  module's status word at its right (macro's model, seq's mode).
- **Four cells** in line with encoders 1-4: the page's parameters, each name over its ring with
  the value inside. A bypassed stage's are dim.
- **The hint line**, at the body's foot: what the next press does here (`hold VOICE + SELECT:
  another`).
- **Messages**, a band over the body's foot only while there is something to say: what waits for
  the grid, what a question asks, what just happened (`REC at the grid  OK: now`, `back: the
  take`), the take's last bar counted down in amber, a list's letters. It covers the hint and goes
  by itself; one line of 33 characters, and the host tests fail on any text wider.
- **The bottom bar: the keyboard**, always there. Left, the white keys: the key and scale, the
  octave and the transpose (`C Ion +1/0`); the whole bar turns violet in half select. Right, the
  black keys in three groups, each a letter on a chip and five cells: **M** the mutes (lit red when
  muted), **st** the focused track's states (the one playing green, empty ones dim), **sc** the
  scenes (the one on cyan, a waiting one blinking, empty ones dim).
- **VOICE's page shows the set**: a strip of the five tracks under the module's name (each voice,
  its state or `mute`, what waits in cyan, its level; the focused one amber). `S2*`: played with
  since state 2 was kept; `S2+`: a state picked by hand, which scenes pass by.

## Sound

- **Choose a module**: on an empty stage, SELECT: the stage's modules, with what each does under
  its name; **OK** loads the one shown (a stage with a module: hold it and turn SELECT, below). NO, a turn of 1-4 or any button but the keys calls it off.
  SOURCE and VOICE take what fits there; MIDI FX only MIDI effects (`MOD_F_MFX`); INSERT effects.
- **Shape it**: encoders 1-4 turn the page shown. Page 1 of every VOICE is the module's four most
  playable knobs (`work/host/modcheck --page1` lists them). They accelerate: slowly a quarter
  step a detent, fast four; time knobs step evenly by ratio, so the short end isn't cramped.
- **More pages**: press the stage again (up to five pages; the row above the knobs names them, the
  shown one lit, and the module's status word at its right).
  SELECT pages it both ways, stopping at the ends (on a stage with no module SELECT chooses one,
  and OK loads it; a single TRACKS tap, beside OK, leaves the choice as it is).
- **Another module**: hold the stage and turn SELECT; let go and the lit module loads. NO while
  holding: nothing loads. OK while holding: it loads now and the list stays, to try the next one.
  BACK takes a load back.
- **Lists** (the modules, the songs, MIX's list, a sampler's SOURCE page): SELECT goes round
  their ends. Turned fast it moves five rows a detent, and the first row (`-` in the module list)
  stops the rest of that flick. Past a list's end its top shows again after a thin line, and
  encoders 2-4 on MIX's list go round with it; in a short list only the numbered lines show
  again, dimmer. The module list shows what the lit one does right under it, in the lit row's
  highlight, then the memory it takes and what is left for the song's modules (`Takes 563 KB;
  2.3 MB left.`, or `too big` when it won't fit), four lines at most; the lit row opens third, rises a row a detent as you turn on (to the second) and
  drops a row a detent as you turn back (to the fourth), so more of where you are going shows.
  It marks the one
  loaded (`> fm`: letting go or OK there loads nothing), shows at once on an empty stage, and
  leaves out the modules on the shelf (docs/CURATION.md).
- **Another stage's knobs without leaving this one (the peek)**: hold its button and turn 1-4;
  letting go comes back.
- **Bypass**: hold a stage button and press OK (its LED blinks; MIX bypassed mutes). Again: back.
- **A module's grid** (fm, fm2): pages that are one table (an amount from each operator into each)
  are drawn together while one is shown, the row the knobs turn lit, positive amber, negative cyan.
- **Swapping while notes sound** keeps them: only that slot is made again; a new VOICE plays the
  held notes at once, a new SOURCE or MIDI FX gets the held keys. TRACKS + NO takes the swap back.
- **A state keeps its modules**: which module each stage holds (all but the sends), with its
  settings. Swapping a module changes the state you are in (`*`) until KEEP; the other states keep
  theirs. Launching a state or a scene that holds another module switches to it at once, the notes
  held going across; a glide switches it at the half. Every module the song's states hold is made
  when the song loads (or behind, when it is cued), so a launch takes no new memory; with no room
  left the launch says `no module room` and the module playing stays. TRACKS + NO right after a
  swap brings the old module back.
- **Freeze or hold** an effect (reverb's `freeze`, grains' `freeze`, delay's `hold`): a knob on its
  page.
- **AUX IN as a track**: VOICE `aux` plays AUX IN (stereo) through `gain` and a 3-band tone: with
  the INSERT, level, pan and the sends, a track becomes an effects channel for outside audio.

## Tracks and the keys

- **Play another track**: TRACKS held + its stage button (a tap; on either face). The panel, the keys and the screen are then
  its; each track keeps its own octave and transpose.
  The page stays the stage you were on if the new track has it (or if it was empty on the track you
  left: filling a stage track by track); otherwise it goes to VOICE (`T2 VOICE`). A song loaded or
  cut to lands on VOICE too.
- **Octave**: UP / DOWN (-2..+2). **Transpose**: TRACKS held + UP / DOWN.
- **The keys** play from C3 (MIDI 48) into the source, and go out on USB MIDI too. They are notes
  unless a shift is held, whatever the face.
- **Two tracks from the keys (a key group)**: TRACKS held + the focused track's key held, tap
  others. The next focus (TRACKS + a track key) ends it, the keys following the focus again; the
  focused track's own key only ends it (it doesn't open the set then). The strip over the stage
  buttons frames the group: cyan a track in it, amber the focused one in it (white: the focus
  alone).
- **Hold a chord: the `hold` module** (in SOURCE; or in MIDI FX, holding what the stage before it
  plays). It shows as a stage, saves with the song, and each state keeps its own chord and settings.
  - **freeze** off, it **latches**: the first key after all were up starts a new chord, keys
    pressed while others are held add to it, letting go changes nothing (16 notes at most).
  - **freeze** on, the chord is locked: no key changes it. **pass** on, keys sound over it while
    held; off, they are ignored. Turning freeze off with keys held makes them the chord (take it
    over by hand); with none held, it stays.
  - **restart** (on): a key on a note already sounding plays it again; off, it goes on. Only a key
    restarts a note: turning a setting never does, and only what changes is played.
  - Stopped, the chord is silent (keys still sound while held); started, it sounds again. To hold
    a chord for `euclid` or `arp`, put `hold` in SOURCE and the arp in MIDI FX. A seq after `hold`
    records what it plays.
  - Songs made before `hold` had a latch (keys + OK); `tools/latch_to_hold.py SONG.CFG` turns
    theirs into `hold`, frozen with pass on. keys + OK now does nothing.

## Recording

 Shuttle owns the record act (REC); seq records notes, a looper audio, through the same seam.

- **Record a phrase**: REC. Stopped, it arms (`T1 REC armed: PLAY or a key starts it`; REC's LED
  lit); PLAY (after a bar's count-in) or the first key starts the clock and the take.
  Playing, REC waits for the grid (`REC at the grid  OK: now`). On an empty SOURCE, REC loads a seq.
- **End it**: REC again. A first take records until then and closes at the end of its bar: the
  length follows, in whole bars, and it goes straight on as a dub over itself, as the looper does;
  REC twice quickly (a double tap) ends it with no dub after. Left running, a first take stops by
  itself at the most a track holds (seq 64 steps, seq2 128) and stops recording; its last bar
  counts down in amber (`T1 LAST BAR: 4`, 3, 2, 1). A new seq's `length` reads `rec` (the take
  sets it); while recording it grows a bar at a time. Set a length first and the take keeps it
  (it loops in it); a step written by hand sets 16.
- **Add to it**: REC on a track with material, playing: a **dub starts at once** (nothing played,
  nothing changes, so it needn't wait); a **replace waits for the grid** (it wipes as it goes), and
  a double tap starts it now. REC again ends a take on the grid, a double tap ends it now.
- **Replace or dub**: **NO then REC** (NO held, REC pressed) flips how every take goes over a
  loop, recording or not: **dub** adds what you play; **replace** wipes what passes, each pass,
  until REC (`T1 REPLACING`). A flip mid-take changes it at once; the sliver NO wiped before REC
  landed comes back. Not saved: every start is dub. A first take never goes on replacing.
- **The REC circle** on the top bar, left of PLAY's state, always there: its colour is how REC writes
  on the track (**blue**: overdub; **red**: replace, and always on an empty track, a first take;
  grey: REC can't record here), its size when: **small** if you press REC, **large blinking**
  pending, **large** recording. The roll's keys you play take the same colours.
- **Knob moves**: while a seq's take records or dubs, turn any knob of the track's stages (not the
  level, pan or sends, which are MIX's) and the moves are kept, four points a step, and played back
  smoothly with the loop: the knob moves on the screen, a red dot by its name. Four knobs a track
  (`T1 lanes full (4)` for a fifth). A dub writes only where you turn; replace clears the moves as it
  passes. Turning a knob that has moves, by hand, holds it where you put it until a loop after your
  last turn, then it glides back to the moves. **NO held + turn** that knob: its moves cleared (BACK
  brings them back). They live in the state (KEEP keeps them, a recall brings its own) and in the
  song; a new module in that slot drops its moves (BACK brings both back). On a looper or a
  generator a turn while recording says `knob moves: seq only`. **To see them**: MIX's list, the
  `lanes` line: each knob with moves is a curve, seq's playhead under them; encoder 1 picks one, **NO**
  deletes it (BACK brings it back).
- **REC's LED**: lit, armed; playing, it lights on every beat and is dark for the rest of it: a
  short flash plays, about half the beat dubs, most of the beat records or replaces.
- **Take it back**: TRACKS + NO (BACK) drops the last take; again, it comes back.
- **Wipe while it plays**: NO held while recording wipes what passes; a key with it takes only that
  note out. A tap of NO alone gives the wipe back. This is also how a track is cleared: hold NO
  through a dub's whole loop (BACK brings it back).
- **Keep what you just played, without having armed**: KEEP + REC: the last bars played on the
  track become its phrase (notes on seq, audio on a looper).
- **Timing as played**: a note keeps how far off its step it was (up to half a step). seq's feel
  page: `quantize` (100 %: on the steps; 0 %: as played) and `chance` (each note step plays with
  that chance). Nothing recorded changes, so both turn back.
- **Call off**: NO while armed, or while a start or an end waits for the grid.

## Steps

- **seq's pages**: press SOURCE: the grid (sixteen steps a page, the playing one lit), then the
  edit page (encoder 1 the step, 2 its note, 3 its kind: rest, note, accent, slide, both, tie; 4 the
  length: up doubles and copies the steps on, down halves), then the feel.
- **Step length** (`step len`, seq and melody): 4/1 to 1/32 in order of length, with the dotted ones
  (1/2. 1/4. 1/8. 1/16.) and the triplets (1/2T 1/4T 1/8T 1/16T). A song from before keeps its
  steps (its old `rate` is read into the new list).
- **Step entry**: stopped, on the edit page, with REC lit: a key (or a chord, written as its last
  key is let go) writes the step under the cursor and moves on; encoder 1 forward is a rest, and
  with keys held, ties. With REC unlit the keys only sound (audition).
- **Chords in a step**: two hands, the lowest note with any up to an octave above, the highest
  with any up to an octave below (`C3+` in the cell). How many sound is MIX's `voices` (`6>4v:` on
  the edit page when a step has more).
- **Rates**: melody, seq, euclid, turing and arp go below a beat a step (1/2, 1/1, 2/1; melody and
  seq to 4/1).

## Generators

- **A generator as the source**: SOURCE, SELECT to `melody`, `turing`, `euclid`, `arp`..., OK.
  `arp` and `euclid` play the keys held (to free the hands, `hold` in SOURCE and them in MIDI FX).
- **A processor of what you play**: MIDI FX, SELECT to `arp`, `chord`, `scale`, `metric`..., OK.
- **Up to three, in a chain**: MIDI FX again runs through its effect's pages, then on to the
  next effect's, then to `+ add` (while there are fewer than three; SELECT pages there too): hold MIDI FX
  and turn SELECT there, and letting go adds one after the others. They play in the order added (`scale>chord>arp` in the chain row's box, cut
  to fit); MIDI FX held + SELECT to `-` takes the one shown out and the others close up. MIDI FX held + OK
  bypasses the one shown, not the others; in the chain row its part is dimmed and struck through.
- **In the song's key**: `melody`, `scale` and `chord` follow the set's key and mode unless given
  their own. A key change lands on the grid.
- **In time**: generators have no tempo of their own; playing, they step on the song position;
  stopped, they keep Shuttle's tempo from the first key.

## Mixing

- **The SET face**: TRACKS held, or latched by **tapping TRACKS twice** (its LED lit; one tap
  goes back to SOUND, and one tap on SOUND only says `TRACKS twice: SET face`). Latched is TRACKS
  held without holding it: the five buttons pick the tracks, the black keys are the grid (black
  1-5 the tracks' mutes, 6-10 the states, 11-15 the scenes; the white keys still play), the
  encoders the levels (SELECT track 1, 1-4 tracks 2-5). The stage LEDs show the tracks that sound;
  the focused track's flashes once a second, on 3/4 of it when it sounds, 1/4 when muted or empty.
- **Half select**: TRACKS held and a track's button **tapped twice** half-selects it; again, full.
  Half, the black keys are the grid without holding TRACKS (as above) and the white keys play the
  song's scale (in D Dorian the lowest is D, then E, F, ...; a root of F# or higher starts below the
  lowest C, so each key stays within half an octave of its own pitch: in G the lowest C plays the G
  under it, the fourth white key C); the page stays what you look at, and
  the black keys' strip stays at the bottom. Picking another track keeps half. With no key, half
  sets C major and says so. With TRACKS held or latched the white keys play the scale too. MIX's
  list `keys` sets which you start in (full or half); the gesture lasts until the next start. Half
  shows as the whole bottom bar in violet, and the track view's heads.
- **The keys' velocity**: the panel's keys sense none, so they play at the set's list `key vel`
  (1-127, 100 at first; one of Shuttle's settings, for every song). A keyboard on USB MIDI plays its
  own; `accent`, `metric` and `vary` (MIDI FX) shape velocity from the music.
- **Mute**: a track's black key (1-5) with TRACKS held or latched; while playing it waits for the
  grid (it blinks); a double tap: now. A manual mute override shows `MUTE+` or `on+` when it differs from the active
  scene; launching a scene restores the scene's stored mutes, and KEEP + a scene stores what you hear.
- **Solo**: SET face, a track held + OK. Again, or any mute press, ends it.
- **A track's sound from the SET face**: a track held + 1-4 turns its VOICE's page 1.
- **The track's MIX**: page 1 is `level`, `send A`, `send B`, `pan`. Press MIX again: **the list**:
  SELECT moves the line, encoder 1 sets it and 2-4 the three below (numbered on the screen), the message band reads `i/n name: value`. A track's list:
  `voices` (a mono engine runs as 1-8 instances; a poly one plays no more than that), `bend`, its
  `swing` offset, `fade` (a mute fades over it), the stage levels (`src vel`, `voice`, `ins wet`,
  `duck`), `lanes` (the knob moves, above), the **LFO** (`LFO to`, `amt`, `rate`, `wave`), the MIDI wiring (`in ch`, `midi out`,
  `out ch`, `program`) and the wheel and pressure (`wheel to`, `wheel amt`, `press to`, `press amt`).
- **Aim the LFO**: turn the knob you want it on, then the list's `LFO to`: the first turn up from
  `none` offers that knob. `rate` is synced (64 bars to 1/16, triplets) or free; `wave` sine, tri,
  saw, square, random or `drift`. Each track's runs while another is focused.

## The set: song, sends, master

- **Go to the set**: **TRACKS held + OK** (again, or a tap of TRACKS alone: out; TRACKS + any track's button also leaves,
  to that track). It opens on SONG's first page: tempo and key at once. Its five buttons: SONG,
  SEND A, SEND B, INSERT, MIX. (TRACKS + the focused track's button only says its name.)
- **SONG**: SELECT chooses the song (OK loads it; the first entry is `a new song`; turned fast, five songs a
  detent, and a fast turn stops on `a new song`). Page 1 `tempo`,
  `key` (C to B, or `none`, a new song's: modules that follow the key hear C), `mode`, `grid` (when changes land: now, a beat, a bar, 2 or 4 bars); page 2 (feel and name)
  `swing`, `glide` (a scene moves there over that time), and the song's name, two words on encoders
  3 and 4. `meter` and `unit` are on the set's list.
- **The sends**: SEND A and SEND B take an effect each (a new song: reverb on A, delay on B),
  shared by every track; a track's send levels are on its MIX page 1. A send is a true send: the
  track stays as loud and a copy goes to the effect, which plays wet only.
- **The master** (INSERT): two pages. The EQ (on all five knobs, its bands left to right: SELECT
  `low`, 1 `low x`, 2 `mid`, 3 `high x`, 4 `high`); then the dynamics, a pick page: encoder 1
  chooses a part, 2-4 set it: `comp` (`thresh`, `ratio`, `makeup`), `times` (`attack`, `release`,
  `drive`), `limiter` (`soft`, `soft rel`), `wall` (`ceiling`, `wall rel`), `master` (the master
  level, `return`: both sends'). Everything goes
  through it; nothing passes the ceiling. A new song starts with the compressor barely on and the
  soft limiter light. **Hear it against bypass**: INSERT held + OK (`master bypassed`; its LED
  blinks slowly and its knobs dim; the wall stays). Again: on. A song load clears it.
  A send the same: SEND A or B held + OK (that send's slot, T1's or T2's FX B; its LED blinks), the
  set's switch: in no state, not saved, a song load clears it. On probation (docs/CUJ.md).
- **The set's MIX**: its list (the master level and return are on INSERT's dynamics page): `meter`
  and `unit`, the clock (`clock` internal, USB or SYNC IN; `sync in`, `clk out`, `sync out`), MIDI (`midi in`,
  `mpe bend`, `mpe y`, `local`), the duck (`key`, `release`), and the unit's own (`disk`, `usb`,
  `spread`), which every song shares (`SET.CFG`), then `click` and `seed`.

## When things change: the grid, states, scenes

- **The grid**: while it plays, anything that changes *what* plays (a mute, a state, a scene, a
  song, a take's start or end) waits for the grid and blinks; OK's LED blinks while anything waits.
  A double tap on it: that one now. **OK**: all that waits, now. **NO**: all of it off; NO held +
  one target (or TRACKS + NO + it): that one off. Stopped, everything is immediate.
- **States** (the focused track's, five): TRACKS held + black keys 6-10 launch one; **KEEP + the
  key** stores the track there, switches to it, clears `*`, and marks `+` if it differs from the
  active scene. A state holds every parameter of the track's modules, its levels, its bypasses,
  its seq steps (and a `hold`'s chord: it is parameters) and its loop's take. An empty one starts as a copy of the one playing.
  Switching only sets values, so nothing sounding stops. **A tweak reaches a state only by KEEP**:
  launching a state or scene (even the same one) recalls it as kept, and BACK brings the tweaks back.
  (A state never kept keeps what played.)
- **Scenes** (the set's, five): TRACKS held + black keys 11-15 launch one (every track's state and
  mute); **KEEP + the key** (or **KEEP + OK** to update the scene playing) stores what is heard: a
  track as kept points at its state; refining the playing scene updates an unshared changed state in
  place; otherwise a changed or never-kept track gets its next free state (all five used: its own
  overwritten). The status says what was made (`scene 2 stored: T1 S2, T4 S3 new`); one BACK undoes
  the scene and its states. **It asks first** when it would change another scene (over a scene not
  playing, or a state another scene uses): `over scene 3  again/OK: yes`; KEEP + the key again or
  OK keeps it, NO or anything else keeps nothing. KEEP + a state used by another scene asks the
  same way. A state picked by hand (`+`) stays when other scenes land; launching the scene playing
  again brings every track back to it. A track empty when stored stays out once it has something.
  **A scene holds the mix too**: each track's level, pan and sends A and B (not the master or the
  returns, which are the song's). Launching it sets them, with the glide if MIX `glide` is on, even
  on a muted or soloed track; a morph by hand moves them part way. Hands win after: a fader ridden
  shows a bar over the scene's cell on the bottom bar's `sc`, until KEEP + the scene stores it,
  or the next launch sets it back. The bottom bar's `M / st / sc` show empty (dim), used (white)
  and active (lit) slots, always.
- **Morph**: a scene key held (TRACKS held or latched), turn any encoder: every track the scene would change moves
  toward it (`scene 3 40%  OK: take it`); letting go leaves it there, OK alone takes the scene, NO puts it back where it was.
- **Relaunch**: on the SET face, a track held + PLAY: its sequencers start again from their first
  step, on the grid.

## Songs

- **Names, not numbers** (2026-11-25): a song is known by its name, two words from Shuttle's
  lists, and the top bar shows its short form. Each short form is one song's. On SONG's
  "feel & name" page each word's encoder offers ten words: the song's own first, then nine picked
  for that song (the same each visit); a pair another song has is passed over.
- **Save**: **hold KEEP and let go** (0.4 s or more: then the `*` after the song's name flashes and
  the band says `let go: save, or a black key`; a tap only says `hold KEEP to save`). KEEP is also the
  hand that stores states, scenes and lists: a key pressed while it is held, however late, keeps
  that instead, and nothing is saved; with TRACKS held too it never saves. To back out after the
  flash, press any other button (not NO first: NO held + KEEP throws the song away) before letting go. **BACK** (TRACKS + NO) right after a save puts the file back as it was and leaves
  your work as it is, unsaved (`back: FaWi as before the save`); again: saved. A song without a name gets the first free pair of its words first. It goes to
  `PATCH/<id>.CFG` (an id of eight hex digits, from a counter that only goes up; up to 1007 songs); a song with loops writes them to a USB stick (below). Playing, the music goes
  on: the song is kept at once in the unsaved work's copy (written without a gap), and its file
  is written when you stop (the flash's writes would stop the sound).
- **The song list** (the set's SONG, SELECT; five lines of it on screen under SONG's knobs, each song
  with the letters of its lists, the one loaded marked `>`): in the order of the set's MIX list `order`: last loaded
  (the default), last saved, created (the newest first in each), or name. `a new song` is between
  the ends: one turn back from the song loaded. Each load and save stamps the song in
  `DATA/SONGS.IDX` (an index of the songs, written in place: no gap in the sound while playing; 
  Shuttle rebuilds it from the files if it is lost).
- **Load**: the set's SONG, SELECT to it, OK. Stopped, it loads at once. Nothing loads without OK:
  the set on the unit may be unsaved.
- **The second deck** (playing): OK loads the song **behind** the one you hear, in the time the
  music leaves (`MeQu loading`, the top bar `>MeQu40%`, then `MeQu ready: OK cuts`); **OK again** cues the cut for the
  grid (MIX `changes`), and NO calls it off. OK, OK at once: the cut waits for the first grid point after it is ready (`MeQu cued, 60%`; OK
  once more: now, with a short gap while the rest loads). The
  old song's engines fade over the last beat before the cut; its track inserts and sends ring on
  behind the new song, fed silence, until they are quiet (less when there is no room for them).
  A stop (PLAY) with a cut cued makes the cut: `stopped: MeQu loaded`, ready for PLAY.
  After the cut the old song waits behind as it was: **BACK** (TRACKS held + NO), from any page,
  cuts back on the grid, and BACK again cuts forth. A list playing loads its next song behind (not
  on a detour: below).
- **The cue setup** (encoders 1-3 in the background view, TRACKS held + PLAY, beside the entry
  scene and mutes; always on the set's list):
  `cut tempo` jump (the new song's own), transfer (the tempo playing), meet (the old song glides
  to the mean over the 4 bars before the cut, the new one from it to its own over the 4 after),
  glide (the press glides to the new song's tempo over `glide` 4 or 8 bars; the cut is the next
  press); `cut key` ignore, or match (the new song's sequences moved by the nearest interval,
  within -5..+6, to the key heard; drums and slices stay; nothing moves to or from a song whose
  key is `none`, so two songs in D, one left at `none`, don't shift). Remembered in SET.CFG.
- **The background view**: **TRACKS held + PLAY** shows the song behind on the SET face, in plum
  (`BACKGROUND MeQu`). There TRACKS + a high black key picks the scene it comes in on (again: as
  saved) and a track's low black key its entry mute; the song you hear is untouched. TRACKS held + PLAY
  again: out. The cut applies the entry and the view recolours: it is the song you hear now.
- **A new song**: SONG, SELECT to `a new song`, OK: every track empty but the
  sends. With unsaved changes the first OK asks (`FaWi unsaved: OK new, NO keep`); BACK
  brings the song you left back as it was. The panel lands on T1's VOICE to choose a sound
  (`a new song: T1 VOICE`). Playing, it is a cut on the grid like any other (the old
  song's tails ring on), at the tempo heard; OK again before the bar: now.
- **A copy**: SONG, SELECT to `a new song`, **KEEP** (held, let go): the song as you hear it (unsaved changes too) is
  saved as a new song with a name of its own (`copy of FaWi: Blue Kite`), and you go on with the
  copy; the song it came from keeps its file as last saved. Playing, it is written at the stop.
- **The trash**: on the song list, SELECT to a song, then **NO held + KEEP**: it goes to the trash
  (`AmFo to the trash  BACK: undo`; not the song loaded, nor one cued). It leaves the list at once
  and keeps its name; its file moves to `PATCH/TRASH/` when you stop (playing, a move would stop the
  sound). After `a new song` the list shows `trash: N`, then the songs in it (`x Amber Fox`): OK on
  one restores it; NO + KEEP on one asks `AmFo gone for good? OK` and OK deletes it; OK on `trash: N` asks `empty N songs? OK`
  and a second OK empties it. BACK straight after throwing one away brings it back.
- **BACK across a load**: TRACKS + NO after loading the wrong song brings the one you left back as
  it was.
- **Unsaved work** (`FaWi*`) goes to `RECOVER.CFG` within about 5 s, playing or not, with no gap in
  the sound (two records with checksums, written in turn, so a cut leaves one whole). At the next
  start Shuttle offers it back (OK); NO means "not now" and drops nothing: a saved song's work
  becomes its unsaved copy (`PATCH/<id>.UNS`), back as you left it when you next load that song
  (a song never saved: asked again next start). KEEP clears it.
- **Powering off with unsaved changes** (the power button, auto-off, or a flat battery): the screen
  asks `FaWi unsaved: hold KEEP saves` for 5 s. Hold KEEP to save; do nothing and it goes off, the
  work kept in `RECOVER.CFG` as above.
- **Auto off**: on batteries Shuttle powers off after 10 minutes untouched and silent, or an hour
  untouched. On outside power (the jack, or a computer's USB) the set's list `auto off` says when:
  `off`, `1 h`, `2 h`, `4 h` or `8 h` (at first) untouched, with 10 minutes silent. While a computer
  has the unit as a USB device it never powers off by itself.
- **The battery**: at its lowest reading (the top bar's cell red) a message says `battery low` (with unsaved
  changes: `hold KEEP to save`), once a minute. After 10 minutes at that reading Shuttle powers off,
  asking first as above.
- **A song cut away from with unsaved changes** keeps them the same way, as its `.UNS`, written
  when you stop: loaded again, it comes back as you left it, marked unsaved (`FaWi: as left
  BACK: as saved`); KEEP makes it the song's file, BACK gives the song as saved and drops the copy
  (again: as left). A cut to it while playing comes in as left too; there BACK is the cut back.
- **The song lists** (2026-11-27): 22 lists, **A to V, one per white key** from the lowest. A
  letter means nothing but what you give it: a song may be in any number of lists, and a list has
  an order, so a list played in order is a set. On the song list:
  - **KEEP held + a white key**: the song the list is on goes to the end of that list (`AmFo: C
    4th`). Again on a song already in it: `AmFo: already C 2nd` (a second press never takes it out,
    so scrolling and pressing the same key builds a set safely). On any other page, KEEP + a white
    key puts the song playing in that list (a saved song: `KEEP+key: KEEP the song first`).
  - **NO held + a white key**: out of that list (`AmFo out of C`).
  - **TRACKS held + a white key**: the list shows only that list, in its order, numbered (`C 2/5
    Amber Fox: OK loads`); the same again: all songs. An empty letter says so. While TRACKS is
    held there, the message band shows the 22 letters as the white keys under them: bright with
    songs, dim without, cyan the list playing, underlined the one shown.
  - **KEEP held + SELECT** (a list shown): the song moves a place in it a detent.
  - **KEEP held**, nothing else yet: the message band shows the 22 letters as the white keys, bright
    the lists the song is in (so you see where a key would put it); with no saved song, it says so.
  - **Playing a list**: a song loaded (OK) from a list shown runs that list from there: `list C2/5
    next Blue Kite: OK`, and playing, the next is built behind, one press from the cut. A song loaded
    from all songs is a **detour**: the list waits (`list C2/5~ next Blue Kite: OK`, `~` a detour) and
    nothing is built behind, so the song you left stays behind; OK goes on with the list's next,
    BACK goes back to the song you left. Either way the list
    carries on as if the detour had not been. Another song of the same list loaded from it moves the
    place there. SHUTTLE.CFG keeps the list playing and its place (`L C 2`), so a restart resumes. The
    run ends after the list's last song, or with **NO** on SONG's list when nothing else waits
    (`list C stopped`).
  - **Files**: `DATA/LISTS/A.CFG` .. `V.CFG`, a song a line by name or short form (`Faded Wire`
    or `FaWi`; `#` comments; up to 64). A line `# title: Friday gig` names the list (kept when
    the unit writes it; it goes with the file when the list is emptied). Edit them on a computer too; the unit writes a list's file
    when it changes it, stopped (playing, at the stop), with the names it holds, so comments in a
    list the unit changes are lost; lines that match no song are kept, after the songs. A change not
    yet written survives the disk coming back from the computer, and a list edited there keeps the
    set's place on its song. A rename moves with the song (its lines get the new name), a
    thrown song keeps its place and is passed over, a song gone for good leaves its lists. A line
    that matches no song says so at the start (`list C: "Amber Fox" not found`). `SETLIST.CFG`, the
    one set list before, becomes list A at the first start. `tools/songs.py rename` renames in every
    list.
- **Songs from before names** (`PATCH/Pnn.CFG`) are renamed to ids at the first start, in number
  order, their text as it was; SHUTTLE.CFG's and the set list's numbers still find them.
- **From the computer**: `tools/songs.py` lists, shows, renames, copies (a new id), deletes to
  `PATCH/TRASH/` and restores songs, by name, short form or id, and backs them all up.
- **Song files** are text, format 2 (`F 2`; values matched by name, so a module changed since still
  loads). A song from before the rethink is not read (`an old song: not read`).
- **A module missing from the disk**: the song keeps it; the slot plays empty, its stage shows
  `nosuch?`, and saving writes it back unchanged for when the file returns.

## Getting out of anything

- **NO** calls off what is asked or waits. It never destroys anything.
- **BACK** (TRACKS + NO): the last take, wipe, module swap, song load or store, undone; again,
  forward. A message says what BACK would undo, and again whenever TRACKS is held alone
  (`NO: back T1's polysaw`, `NO: back to FaWi`). One step only: states, scenes and KEEP are
  for coming back on purpose.
- **Panic**: NO held + OK: every note off, the drones quiet. From USB, CC 120 or 123 ends the notes
  but leaves the drones.
- **After a crash** Shuttle starts again from its copy of the set (`the set is back after a
  crash`); a module that crashed is left out and named, SELECT loads it again.
- **Back to the launcher**: three power clicks; its first line, `< back to SHUTTLE.APP`, returns to
  the set as it was.

## Audio: the looper and the bounce

- **A looper**: VOICE `looper`. REC goes round as a classic looper's does: record, overdub, play,
  overdub (the user, 2026-11-23): the REC that ends the first take keeps it and dubs on over it at
  once; REC again plays. Stopped, the first take is free (REC to REC; the tempo stays). Running, REC
  arms for the next bar and the second REC ends on a bar: whole bars, in phase, the dub from there.
  The VOICE box names the state (`arm`, `REC`, `DUB`, `play`). An overdub (not the one after a take)
  waits for the grid; overdubs are at speed x1 only. BACK during a dub ends it and takes it back.
- **What it records**: `from`: AUX IN, T1-T5, or the set (the other tracks' sum before the sends and
  the master, so it never feeds itself). Only AUX is heard through.
- **Keep the last bars of what came in**: KEEP + REC: the last `keep` bars (1-8) from a 30 s ring.
- **Start on the sound**: page 3 `start` at a level (-48 to -18 dB; `REC`: as above): REC arms, and
  the take begins when the input first crosses it, taken from the ring so the first hit is whole:
  stopped, 10 ms before it; running, on the bar line before it (whole bars). REC ends it as usual. The level is
  measured from where the input rests (the unit's AUX has a DC offset), so a quiet input doesn't
  start it. A take's ends dip 2 ms as they meet, so one cut mid-sound loops round without a click.
- **Take the last layer back**: TRACKS + NO (or the take being made, called off).
- **Its knobs**: page 1 `length` (x1/2 to x4), `speed` (rev, x1/2, x1, x2), `feedback`, `keep`;
  page 2 `take`, `input`, `bars` (a free take's bars set the tempo), `from`; page 3 `start`.
- **Bounce a track in place**: KEEP + PLAY (the focused track) or KEEP + the track's black key:
  from the next bar its sound is recorded; KEEP + PLAY (or any of its tracks' keys) ends it on a
  bar, and the track then plays the loop, its modules freed (the estimate's tick and the CPU strip
  show what is saved). A key group bounces onto its highest track, and so do keys held together
  under KEEP (hold one, press the others, before the bar). Its tracks are framed red on the strip
  while it runs. NO calls it off.
- **Bounce onto another track**: while it records, KEEP + another track's key ends it there: the
  loop goes on that track and the bounced tracks stay, muted, to bring back or tweak (a mute frees
  most of their CPU). A track with a sound asks first: OK (or its key again) replaces it, NO goes on.
- **A loop keeps its bars**: the loop's `phase` (on its page, beside `take`) is the bar it came in
  on, so PLAY after a stop (back to bar 1) plays it against the same bars as before. Turn it to shift
  the loop a bar at a time (`+1 bar`); the change lands on the next bar.
- **Takes are clips**: a take is a state's value, so states and scenes launch it on the grid's bar.
- **Saving loops**: takes live in RAM. KEEP writes each unsaved one to the USB stick as
  `SHUTTLE/DATA/LOOPS/Lnnnnn.WAV` (16-bit, 48 kHz, with Shuttle's header) and says `+ N loops`; without a
  stick it asks `no stick: skip loop T5? OK / NO`, and with no room says so. A song loaded
  later finds its takes there. The internal disk is never used for audio (docs/BOUNCE.md).

## The rig: MIDI, clock, controllers

- **A track plays an outside synth**: the track's list, `midi out` (`off`, `keys`, `source`: what
  the SOURCE makes, `chain`: after the MIDI effect) on `out ch`; `program` sends a Program Change,
  and each state keeps its own. A track with nothing but a program is an outside synth's track.
- **Clock**: the set's list. `clock` internal, USB MIDI (start and stop from the computer; ticks
  lost read `LOST`) or SYNC IN (pulses on AUX IN's tip, a mono cable from a volca or the headphone jack of another ELZ_1). `clk out`: MIDI clock, SYNC OUT pulses
  on the headphone jack's left, or both.
- **USB MIDI in**: channel n plays track n when it isn't focused; the focused track takes the rest
  (its `in ch`). `midi in` omni, a channel, or `MPE` (the lower zone: each note its own bend,
  pressure and Y; a track on MPE keeps the zone when not focused). `mpe y`: `timbre` or `depth`
  (pressure then Y over one press, as an Osmose sends them).
- **Expression**: pitch bend over the list's `bend` range; the mod wheel and pressure aimed like the
  LFO; engines with the hook get poly pressure, timbre (CC 74) and release velocity per note.
- **`local`**: off, the voice is silent and only MIDI out plays; `remote`, the keys go out on each
  track's `out ch` for a sequencer and what comes back plays the tracks.
- **The performance from a sequencer**: CC 85 a state and CC 86
  a mute on the track's channel; CC 87 a scene. Shuttle sends them when they change on the panel.
- **USB gear** (the set's list `usb`: `comp` or `auto`): with no computer on the port it turns host
  and class-compliant USB-MIDI gear there is Shuttle's MIDI in and out (needs an OTG adapter).
- **Who writes the USB disk** (`disk`: `comp` or `unit`): with `unit` the computer sees no medium
  and KEEP works with the cable in. From the computer: `hako disk [unit|computer]`.
- **New modules**: copy `.MOD` files to `SHUTTLE/MODULES/` and eject; each slot keeps its module by name.
- ** Shuttle on a USB stick** (2026-11-18): copy the `SHUTTLE/` folder to a stick and start it from the
  launcher's list (`SHUTTLE usb`). It then keeps to the stick: its modules and `GM.FNT`, and its songs
  and settings in the stick's `SHUTTLE/DATA/` (loops in `SHUTTLE/DATA/LOOPS/`), so the stick carries the
  whole instrument. The port is the stick's (host) whatever `usb` says; Shuttle waits up to 2 s for
  it at start. Pulled out, what was read stays loaded, but nothing can be saved till it is back
  ("stick out: the songs are on it"). a Shuttle started from the internal disk reads only its own
  folder's modules; a stick there holds its files in the same folder, `SHUTTLE/DATA/` (`LOOPS/`,
  `SAMPLES/`, `INSTR/`): an app's files live in its folder, never loose in a disk's root (the user,
  2026-11-23), and both racks share one set. The internal disk is 8 MB; a stick
  has room for many more.

## Cost

Shuttle is designed to run the DSP near its ceiling without dropping audio: the most it can
play, at the price of letting you ask for more than fits. The sound comes first and the panel
and screen get what is left, so near the ceiling **the panel slows down by design** while the
audio carries on. A track that only sends MIDI to an external synth costs almost nothing:
three sound tracks and two MIDI tracks stay fluid almost always, while four or five sound
tracks with heavy engines can reach the ceiling. The bounce (KEEP + a track's black key) turns
a track into audio in place, freeing what its engine and effects took.

- **The estimate** is what every track would take at its voice limit (tools/bench.py's
  measurements), as a share of the audio block: a tick along the top bar's foot, and the bar
  yellow when it is over a block while what runs is fine. What really runs wins: the right side
  strip shows the CPU now, and the bar turns orangey yellow from 65 %, reddy orange from 85 %, red
  for a second after a late block or a cut (the screen's top bar, above). Choosing a VOICE says `room for N voices`.
- **Over the budget**: a VOICE or INSERT that would take it past 75 % asks first: SELECT picks
  `limit` (the track's voices cut to what fits), `do it` or `cancel`; OK does it, NO cancels. A
  drone engine has no voices to give: only `do it` or `cancel`.
- **The governor** ends a note when a block runs late or the panel gets no turn: on the track
  where a note frees the most and is missed the least (never a drum hit, which frees nothing; a
  key you hold last), then holds that track a voice lower for a while (docs/PERFORM.md); the
  last 8 late blocks and cut voices are kept (`tools/latelog.py` reads them).
- **`spread`** (the set's list, on): note-ons landing in one block go out over three, so a
  downbeat's onsets don't all cost the one block.

