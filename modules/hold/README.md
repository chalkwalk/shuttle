<!-- SPDX-License-Identifier: MIT -->
# hold: the notes you play, held

A MIDI module (MIT) for SOURCE or a MIDI FX slot. It took the place of Shuttle's latch
(docs/design/2026-12-03-hold-design.md): a held chord is often the track's sequence, the notes
of a drone or what an arp plays, so it belongs in the chain, where it is seen, saved with the
song, and can be locked against a stray key.

In SOURCE it holds the keys; in a MIDI FX slot, what the stage before it plays. To hold a chord
for euclid or arp, put `hold` in SOURCE and the arp in MIDI FX.

Three settings, on its page:

- **freeze** off: it **latches**. The first key after all were up starts a new set; keys pressed
  while others are held add to it; letting go changes nothing. 16 notes at most.
- **freeze** on: the set is locked. **Turning freeze off with keys held makes them the set**
  (take a set over by hand); with none held, the set stays.
- **pass** (only while frozen): on, keys sound over the set while held; off, they are ignored.
- **restart**: a key pressed on a note already sounding plays it again at the new velocity; off,
  it goes on. Only a key press restarts a note, never a setting.

| freeze | pass | what sounds |
|---|---|---|
| off | (no effect) | the set |
| on | on | the set and the keys held |
| on | off | the set |

Whatever changes, only the difference is played: a note that should go on gets no off.
Stopped, the set is silent (keys still sound while held); started, it sounds again. Each state
keeps its own set and settings (the set is 16 hidden parameters). Bend, CCs and pressure always
pass through; all notes off releases the keys, not the set.

Test: `tests/host/hold_test.c` (in `tests/host/run.sh`).
