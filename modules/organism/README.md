# organism: eight sines that play on one another

docs/AMBIENT.md's first candidate, after the way the SOMA Lyra-8 works (our own design; the user,
2026-11-11: "go ahead"). Like `drone` and the weather engines it sounds with no notes held, and the
track's mute swells it away (over `swell`) instead of stopping it.

What it is: four pairs of tones on the set's key: root, fifth, octave and twelfth. The two of a
pair sit `beat` apart, so each pair beats slowly. Each pair frequency-modulates the next, and the
last the first: a ring, so what one pair does comes back round to it. That is the Lyra's character:
sounds that are unstable on purpose. Each voice can also modulate itself, from a sine towards a saw
and then a rasp. A "hyper" LFO, two square waves a golden ratio apart combined by and, or or xor,
opens and shuts the ring in a rhythm that takes a long time to repeat. Each pair's level and each
voice's tuning wander on their own, as hands on the plates would.

Parameters:
- **root** (the set's key, or a note) and **octave** (the root's, 2: C2-B2).
- **beat**: how far apart the two of a pair are (100 is 40 cents; 30).
- **cross**: the ring's depth (30). To about 60 it adds overtones; past 60 it brightens fast; past
  80 it tips into chaos, a roar of sidebands.
- **self**: each voice modulating itself (15).
- **hyper**: how far the hyper LFO shuts the ring (50); **rate**: its first square, 0.05-12 Hz
  (the second runs at 0.618 of it); **mode**: and, or, xor. With `cross` at 0 it does nothing.
- **pairs**: how many sound, 1-4 (the silent ones still play on the ring).
- **motion**: how much the levels and tunings wander, and how fast (a new course every 24 s at
  0, 4 s at 100).
- **grit**: a soft clip, driven up to 25 times.
- **swell**: seconds, in and away on the track's mute (3).

Keys: a key moves the root, by a glide (the octave stays the knob's), and while held stirs the
ring by its velocity (deeper, and more self), in over 0.3 s and away over 0.7 s when let go.

Level: -23.8 LUFS at the defaults. `cross`, `self`, `grit` and `pairs` keep it within a dB (a
make-up for each: the brighter ring sounds louder to the ear; fewer pairs keep the same power).

How it is built: all eight voices run in one loop, the same cost whatever the settings. Each voice
reads the others' outputs from the frame before, so none waits on another within a frame. Its
outputs go to a buffer and a second loop mixes them, because the gains in the same loop took more
than the chip's 64 registers and GCC spilled them (19k cycles a block, down to 13.5k). Phases are
32-bit integers, which wrap for free; the sine is a parabola, not refined (its third harmonic
30 dB down; refining cost two more multiplies a voice, where GCC's code for this chip jams).
Pitches, levels and the hyper LFO change once a block.

Cost: in the rack (tools/bench.py, 2026-11-11) `E organism 29 29 29 29 30`, 2.9 % of a block whatever is
held, as the unit shows ("organism 2.9% with no notes"); tools/sweep.py 13.5k cycles a block, 13.8k the
dearest.

Test: `tests/host/organism_test.c`.
