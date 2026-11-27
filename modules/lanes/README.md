# lanes: Euclidean drum lanes

A MIDI source (MIT) for a drum kit on one track: up to five **lanes**, each a note (a drum of
`wavedrum` or `drums` after it) with its own Euclidean rhythm. `euclid` is a rhythm against a
melody; `lanes` is several rhythms at once, a kit's.

Each lane has:

- **steps** (1-32), **beats** (0-32) and **offset**: E(beats, steps), turned on by the offset.
  The lanes can be of different lengths, so a 5-step lane drifts against a 16-step one;
- **note** (default C2 kick, D2 snare, F#2 hat, D#2 clap, A#2 open hat, GM's drum notes in the rack's
  names, 48 = C3; lanes 4 and 5 start
  with no beats), **vel** and **chance** (the share of its beats that play: variation from the
  lane, not a lock on a step).

The pages:

| Page | Encoder 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| rhythm | the lane (1-5, or all) | steps | beats | offset |
| notes | the lane (the same one) | note | vel | chance |
| play | rate (steps a beat) | gate | accent | - |

Encoder 1 picks the lane on either page and the other follows. A state or scene leaves it where
it is. "all" moves every lane's value on that knob together. **accent** makes a lane's first
beat of each round louder. E(k, n) is euclid's: step *i* is a beat iff `((i - offset)·k) mod n < k`,
so E(3,8) = `x..x..x.` and step 0 (after the offset) is the round's first beat.

It plays while the transport runs, from the song position: it keeps to the bar, plays on in
place after a pause, and is swung with its track (the set's swing plus the track's offset). The
keys pass through, so a drum can be played over the lanes.

The rack draws the lanes as rows of dots, one lane a row: the beats lit, each round's first
beat amber, the lane chosen white, and a mark under the step each lane is on.
