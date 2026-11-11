# vary: variation for a loop

A MIDI module (MIT) for the rack's MIDI FX slot, so a recorded loop moves without being
recorded again. Each note-on throws its dice:

- **chance** (100 %): whether it plays at all;
- **skip** (off): every Nth note dropped (2-8), counted across all keys;
- **repeat** (0 %): whether it ratchets: `hits` notes in all (2-8), `rate` a beat apart (2-8
  a beat, 4 = sixteenths), each a little softer, while the key is held; letting go ends it;
- **octave** (0 %): whether it jumps an octave, up, or down below 0 (never off the keyboard);
- **soften** (0 %): how much softer it may come (never louder, so accents stay accents).

**loop**: `free` (the default) throws new dice every time, so no two passes are the same. With
1-8 bars, while the transport plays, a note's dice come from where it falls in a loop of that
many bars and its key: the same variation comes round every N bars (a recorded 2-bar phrase
with `loop 4` has two takes that alternate). Stopped, it is free.

A dropped note's off is dropped with it; other messages pass through; at its defaults
everything passes as it came.

Test: `tests/host/vary_test.c` (in `tests/host/run.sh`); on the unit,
`tools/scenarios/mfx_vary.py` (chance 0: nothing reaches the voice; repeat: the notes come).
