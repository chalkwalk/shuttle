# REC: record or overdub (options for the owner, no code)

The owner (2026-12-01): uneasy about a `rec mode` parameter; what if REC + NO (adjacent keys)
toggled the record action between record and overdub, bare REC doing whichever is chosen? It must
be easy to see. This note says what is there today and lays out three ways.

## Today

- **seq**: REC on material starts a **dub**; REC again while dubbing turns it to **replace** (wipes as
  it passes, a loop from the first key's bar, then dubs itself); REC again **ends**; a double tap ends
  now. A first take (empty seq) records and then goes on as a dub. `rec mode` (dub / over) is seq's
  parameter, set by that cycle (`rec_here`, app/actions.h; `seq_rmode`, app/main.c).
- **looper**: a first take, then dubs; REC ends.
- **seq2**: first take, dub, wipe, KEEP + REC; no replace (its "over" is parked as a patch).
- **REC's LED, playing**: lit 85 % of each beat recording or replacing, 55 % dubbing, 20 % only
  playing; quick blinks armed. The status line says `T1 DUBBING | REC: end` and the like.
- **NO held + REC is taken**: it clears the focused track's sequence (BACK undoes).

## Options

1. **REC + NO (either order, a chord) flips the track's REC between record and overdub** (sticky,
   the track's, kept with the song). Bare REC starts a take in that mode and ends it; no cycle.
   *Record* replaces as it passes for a loop (then stops, or turns to dub: to decide); *overdub*
   adds. Clearing moves elsewhere (NO + REC held 0.4 s? KEEP + NO?), which costs a gesture.
   Shown: the LED's duty while playing (85 % record, 55 % overdub) and while stopped a different
   blink (one slow blink record, two quick overdub, when the track is focused); the top line's
   track name gets `R` or `D`.
2. **Keep REC's cycle and make it plain**: REC = dub, REC again = replace, again = end (as seq
   today), for seq2 too; nothing new to learn, the LED already shows it. REC + NO stays "clear".
   Cheapest; what the owner felt uneasy about (a hidden mode) goes away because nothing is set
   ahead.
3. **A looper's habit everywhere**: an empty track records, everything after dubs; replace only as
   "NO held while dubbing" (the wipe, which exists) plus playing. No toggle at all; REC + NO stays
   "clear". Simplest to explain, loses replace-as-you-play.

## My pick

**2**, with seq2 brought in line (its "over" patch becomes REC-again replace, no parameter shown).
It needs no new gesture, keeps NO + REC as clear, and the LED already tells record from dub.
If the owner wants the mode chosen before the take (1), the chord should be TRACKS-free and the
clear needs a new home first.

## Decided by the owner (2026-12-01, 10:30)

- **REC is record on/off.** **NO then REC flips a global replace / dub mode**, recording or not
  (the sliver NO wiped before REC comes back, as with BACK). Not saved: every start is dub.
- **Clearing is the wipe**: NO held while dubbing, timed to the beat. NO + REC no longer clears
  (anything with a delay can't be timed).
- **A length set (cases B, C)**: replace replaces each pass until REC (in B the last pass played is
  the loop); dub layers. Flipping mid-take switches at once. seq no longer turns itself to dub
  after a replaced loop. REC's old cycle (REC again: replace) goes: REC again ends.
- **A first take (case A, length `rec`)**: ended by REC, it goes on as a **dub** (never replace);
  ended by the maximum length, it **stops recording**. During the last bar before the maximum, a
  prominent countdown.
- **Shown**: REC's LED (playing: 85 % of the beat replacing, 55 % dubbing) and `R` / `D` after the
  track on the top line.
