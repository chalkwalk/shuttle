# From nothing to a track, live

This is a whole performance on the unit: five tracks built up from an empty song, then sections,
a drop and an ending. Every step is what the panel asks of you. `tools/perform.py` plays exactly
these steps on a real unit and records them (the unit suite's `full` run). Part 2, after it, is a tour of
everything the performance doesn't use, a gesture an exercise.

Words used (the button block is in the [README](../README.md#panel-names)):
- **The SOUND face**: the five buttons over the encoders are the focused track's stages SOURCE,
  MIDI FX, VOICE, INSERT, MIX. On an empty stage **SELECT** browses its modules and **OK** loads the one shown; on a stage
  with a module SELECT pages it, and the stage held + SELECT changes its module (let go: loaded).
- **TRACKS held** + a stage button: focus that track (the focused one's button again opens
  **the set**: SONG, SEND A, SEND B, INSERT, MIX on the same five buttons). TRACKS held + a black
  key: the low five mute tracks 1-5, the middle five are the focused track's states, the high five
  the scenes.
- **The SET face** (tap TRACKS; again to go back): the five buttons are the tracks, a tap mutes.

## A new song

1. TRACKS held + button 1 (the focused track's own): the set. Press SONG (the first button), turn
   SELECT to `a new song`, **OK**. Every track is empty.
2. The set's INSERT (the fourth button) is the master: two pages, the EQ and the dynamics. Press
   INSERT until encoder 1's cell reads `part` (the dynamics, a pick page): encoder 1 to `master`,
   then encoder 2 (`master`, the level) to about 50.
   Five tracks add up; this leaves room.
3. On SONG: `key` A, `mode` Aeol. Every part you load now plays in it, from its first note.
   (TRACKS held + button 1 again leaves the set.)

## Track 1: drums

4. VOICE, SELECT to `drums`, OK. SOURCE, SELECT to `seq`, OK. A new seq is silent, and the screen is
   its grid.
5. **REC**: armed (its LED lit). The clock is stopped, so PLAY or the first key starts
   the take.
6. **PLAY**. A bar of soft ticks counts you in. Play, on the sixteenths of the bar:

       beat   1 . . .  2 . . .  3 . . .  4 . . .
       first  C . . .  D . . .  C . . C  D . . .        (C kick, D snare)

   **REC** twice quickly (a double tap) near the bar's end: the take ends with its bar (one REC
   would go on as a dub over it, as the looper does). It plays straight back: a first take
   sets the length, in whole bars.
7. Again **REC**, then **OK** on the next bar: an overdub, now (OK brings forward what waits for
   the grid; `REC: dub`, the LED lit half of each beat). Add the hats; REC twice quickly at the bar's end
   (a double tap: the end, now; one press would replace):

       next   . . F# . . . F# . . . F# . . . F# F#      (F# hat)

8. The sends belong to the set: TRACKS held + button 1, SEND A (the second button): `reverb`, for
   every track. Leave the set; MIX (the fifth button), page 1: encoder 2 is T1's send A. A little:
   the drums should stay fairly dry.

## Track 2: bass

9. TRACKS held + button 2: T2 is focused; the panel, keys and screen are now its.
10. VOICE, `acid`, OK. SOURCE, `seq`, OK. DOWN twice (two octaves).
11. **REC** well before a bar line: the take waits for the bar. Over the drums:

        A . A A'  . A . G  A . C' .  G . E G

    A double tap of REC near its end: it ends with the bar. UP twice. MIX: a little send A.

### Variations: the grid's edit page

12. Press SOURCE until the cells read `step`, `note`, `kind`, `length`.
13. Encoder 4 up: **x2**. The length doubles and the steps are copied on, so the second half is a
    variation you can change while the first stays. Up to 64 steps; the grid shows sixteen a page.
14. Encoder 1 moves the frame to a step; encoder 2 sets its note, encoder 3 its kind (rest, note,
    accent, slide, both, tie). Change the last bar's ending.

## Track 3: pad

15. TRACKS held + button 3. VOICE, `wavetable`, OK. On its pages: `attack` about 300 ms, `release`
    900, `cutoff` 1200.
16. SOURCE, `melody`, OK: `mode` chords: chords only, in the song's key.

## Track 4: lead

17. TRACKS held + button 4. VOICE: a lead (`pluck`, or a GM program), OK. INSERT: `delay`, OK.
18. SOURCE, `melody`, OK, `density` about 55: a line in the same key.

## Sections

19. **KEEP held + black key 11** (the first scene key): everything stored as scene 1.
20. Tap TRACKS: the SET face. Tap buttons 1 and 2: drums and bass mute on the next bar (their
    buttons blink while they wait). KEEP + black 12: this breakdown is scene 2.
21. Track 5: TRACKS (back to SOUND), TRACKS held + button 5. VOICE: bells (`mallet`), OK; on MIX's
    list, `voices` 2. SOURCE, `hold`, OK; MIDI FX, `euclid`, OK. Play A, C and E
    together an octave up and let go: `hold` keeps them, and the euclid plays the chord. MIX: its level down a little.
22. T3's VOICE: turn `cutoff` up slowly over a few bars, a sweep.
23. **The drop**: TRACKS held + black 11: scene 1, on the bar.
24. A variation of the bass: TRACKS held + button 2 (focus T2), then TRACKS held + black 7: T2's
    state 2 (empty: it starts as state 1). Its VOICE `cutoff` up (the cell says `S2*`: changed, not
    kept). Now a move: **REC**, **OK** (a dub, now), turn `cutoff` down and back up over the bass's
    two bars, REC twice quickly. The cutoff moves with the loop (a red dot by its name); turn it and
    your hand wins until a loop after. KEEP held + black 7: state 2 keeps the cutoff and its move.
    Eight bars on, TRACKS held + black 6: state 1 again, still.

## The ending

25. The SET face: tap the lead (4), the pad (3), the bells (5), the bass (2), four bars apart, each
    on its bar. A track a scene has already muted stays out.
26. The drums (1), and **PLAY**: the transport stops, back to bar 1.

## What next

- **TRACKS + NO** is BACK: the last take, wipe, module swap, song load or store, undone; again,
  forward. Try it after a take you don't like.
- **KEEP + REC** keeps the last bars you just played, without having armed.
- A `looper` on VOICE records audio the same way: REC, KEEP + REC, BACK; its `from` picks AUX IN,
  another track or the set.
- **KEEP**: save the song. A new one is named with two words; rename it on the set's SONG.

# Part 2: the rest of the panel

The performance uses about half of what the panel does. These short exercises cover the rest, a
gesture each, on the song you just built. With both parts, every row of the README's table
([What each control means](../README.md#panel-names)) is played at least once. `tools/perform.py`
does not play this part. Press PLAY first: several exercises need the clock running.

## Sound: pages, the peek, bypass, pick pages

27. Focus T3 (TRACKS held + button 3). Press VOICE, then VOICE again: its next page (the row over the
    knobs names the pages and lights the one shown). Turn SELECT: the pages go both ways, stopping at the ends.
    Hold VOICE and turn SELECT: the module list; let go to load the lit one, or press NO first to keep
    what you have (BACK takes a load back).
28. **The peek**: press SOURCE, then hold VOICE and turn encoder 1: VOICE's page, turned from where
    you are. Let go: SOURCE is back.
29. **Bypass**: T4 (TRACKS held + button 4), hold INSERT and press OK: the delay is out (its LED
    blinks); again, in. MIX held + OK mutes the track at its fader.
30. **A pick page**: on T4, hold VOICE, turn SELECT to `fm`, let go. Press VOICE until `matrix`: encoder 1 picks
    the part, encoders 2-4 set that part's three values. `ops` and `env` work the same way, and so
    does the set's dynamics page. Then **TRACKS + NO** (BACK): the swap is taken back, the lead as
    it was.

## The keys

31. UP / DOWN: the octave. TRACKS held + UP / DOWN: transpose. Each track keeps its own.
32. **A key group**: TRACKS held, hold button 3 (the focused track's), tap button 4: the keys play the
    pad and the lead together. TRACKS held + a tap on button 3: the keys follow the focus again.
33. The chord of step 21: T5's SOURCE, `freeze` on: no key changes it now; `pass` on lets the keys
    sound over it while held. Hold a new chord and turn `freeze` off: that chord is the one held.

## The SET face

34. Tap TRACKS (its LED lights). SELECT and encoders 1-4 are the five tracks' levels.
35. Hold button 3 and turn 1-4: T3's sound (its VOICE's page 1), without focusing it.
36. **Solo**: hold button 2 and press OK: only the bass. Again (or any mute) ends it.
37. **Relaunch**: hold button 1 and press PLAY: the drums start again from step 1, on the grid.
38. **Record on another track**: hold button 1 and press REC: an overdub on the drums from the next
    grid line. REC again ends it.

## The grid and NO

39. Still on the SET face, playing: tap button 2. It blinks: the mute waits for the bar (OK's LED
    blinks too). **NO**: called off.
40. Tap buttons 2 and 3, then hold NO and press button 3: only that one is called off. **OK**: what
    is left, now.
41. **Double tap** button 2: muted now, not on the bar; double tap again: on. A state or scene key
    (TRACKS held) double tapped launches now too.
42. **Morph**: TRACKS held, hold black 12 (scene 2, the breakdown) and turn any encoder: every track
    the scene would change moves toward it (`scene 2 40%  OK: take it`). Let go: it stays there.
    OK takes the scene; NO puts it back.

## Recording, more

43. **Wipe**: tap TRACKS (back to SOUND), focus T1, REC (an overdub). Hold NO while the hats pass:
    they are wiped. A tap of NO alone gives the wipe back; NO held + a key takes out only that
    note. REC ends the take; TRACKS + NO drops it if you'd rather.
44. **Step entry**: PLAY to stop. Focus T2, press SOURCE until the cells read `step`, `note`,
    `kind`, `length`; encoder 1 to step 1. REC (lit): each key, or chord, writes a step and moves
    on; encoder 1 forward leaves a rest. REC again: the keys only sound.
45. **Tempo**: hold PLAY and turn an encoder (a BPM a detent), or hold PLAY and tap REC in time.

## Audio: the bounce and the looper

46. PLAY. **Bounce**: KEEP held + black 3: from the next bar T3 is recorded as audio; KEEP + black 3
    again ends it on a bar. T3 now plays the loop with its modules freed (the CPU strip on the right
    shows what was saved). NO, while it waits, calls it off.
47. **A looper**: focus T5, VOICE `looper`, OK. On its page 2, `from` to `set` (the other tracks'
    sum). REC waits for the next bar; REC again ends on a bar and it loops; REC again: an overdub.
    TRACKS + NO takes the last layer back.
48. **Keep the last bars**: KEEP + REC: the looper's last `keep` bars (page 1) become its take,
    without having armed. On a seq track the same keeps the last bars of notes you played.

## The set: feel, the master, the list

49. Into the set: TRACKS held + the focused track's button. SONG, then SONG again: **feel &
    name**: `swing`, `glide` (how long a scene takes to move there), and the song's name, a word on
    encoder 3 and one on 4.
50. **INSERT**: **the EQ** on all five knobs (SELECT `low`, 1 `low x`, 2 `mid`, 3 `high x`, 4
    `high`); INSERT again: **the dynamics**, encoder 1 picking `comp`, `times`, `limiter`, `wall` or
    `master`, 2-4 setting it. INSERT held + OK: the mix without the master (`master bypassed`);
    again, on.
51. **MIX** is the set's list: SELECT moves the line, encoder 1 sets it, 2-4 the three below (`meter`, `unit`, the clock,
    MIDI, the duck, the unit's own, `click`, `seed`). Leave `clk out` off or on MIDI: SYNC sends
    pulses out of the headphone jack.
52. **A track's list**: leave the set, MIX, MIX again: `voices`, `bend`, `swing`, `fade`, the stage
    levels, the LFO, MIDI, the wheel and pressure. To aim the LFO, turn the knob you want it on,
    then turn the list's `LFO to` up from `none`.

## Songs and getting out

53. **KEEP**: the song is saved (a new one gets a two-word name; loops go to the stick).
54. **Load**: the set's SONG, SELECT to another song, OK: playing, it loads behind (the top bar
    `>MeQu40%`, then `MeQu ready: OK cuts`); OK again: it comes in on the grid. **TRACKS +
    NO**: the song you left is back as it was.
55. **Panic**: NO held + OK: every note off, the drones quiet.
56. **The launcher**: three power clicks; its first line, `< back to SHUTTLE.APP`, brings the set back
    as it was.

The manual, by task, is [app/README.md](../app/README.md). The reference card (the
overlay's third page) holds what the sheet has no room for.
