# sampler

Slices of samples on keys (design: `docs/design/2026-11-22-sampler-design.md`).
Tier 2: the samples come from a USB stick (`SHUTTLE/DATA/SAMPLES/`, `SHUTTLE/DATA/INSTR/`) or the rack's own bounces and
takes, through the rack's sample service (module ABI 2.2, `mod_host.sample`).

- **A slice** is a stretch of one of the track's 16 sources: start, end, attack, decay, level,
  speed, reverse, loop, gate, choke group, root, fine. Slice *n* is on MIDI note 48 + *n* (C3,
  the lowest key at octave 0, and up: 48 slices).
- **A kit**: load sources one after another on the SOURCE page (encoder 1 resting half a second on
  a WAV, or on a loop held in RAM, plays its first two seconds quietly through the track, to hear it before OK loads it); each new source becomes a slice
  of its own on the next free key, the whole sample.
- **A chop**: one source cut by tapping keys while it plays (the rack's chop flow); each key owns
  the stretch from its last tap to the next tap by any key. Cuts land on zero crossings. A chop's
  slices share a choke group (turn `choke` to off at `slice` `all` for them to ring together).
- **Chromatic** (`mode`): the chosen slice on every key, pitched from its `root` and `fine`.
- **A source's tune and tempo** (`tune`, `beats`, and on the SOURCE page the tap, follow and fit
  to song): every slice of a source repitched together; with `follow` the tune tracks the song's
  tempo (varispeed: pitch and length together, as the old samplers).

The knobs from `slice` on follow the chosen slice, which only the `slice` knob chooses: the rack
turns it for a key pressed on its own panel (keys mode), so notes from an arp or seq play
without moving the knobs (the user, 2026-11-23). Below the first slice the knob is `all` (-1):
a slice's value turned then is set on every slice, `tune` on every source a slice plays; start,
end and beats, one slice's or source's own, stay. The knobs are the instrument's, not a state's
(`MOD_P_NO_STATE`). The table is the module's
saved state (`msdk/slices.h`, at most 948 bytes); an instrument folder holds it as `SLICES.TXT`.

`pos(0)`: the chop's playhead (frames of its source) while a chop plays, else -1 (the rack ends
a chop when its source has played out). `pos(1)`: the cuts made so far.

Pages: play (mode, slice, level, speed), slice (start, end, attack, decay), more (reverse,
choke, loop, gate), pitch (root, fine, tune, beats); the rack adds SOURCE.

Cost: linear interpolation from the pool's chunks; on the computer 8 voices take about 3 ms a
second. The unit's figure goes in the cost table once measured.
