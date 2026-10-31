# resonator

Six tuned strings an effect excites, so whatever is sent rings in key: drums come out as a held
chord. Delay lines with a damped feedback, on the set's key and mode.

- `root` (`key` follows MIX), `octave`.
- `chord`: `octave`, `fifths`, `triad`, `wide`; and (2026-11-15) `scale` (six notes of the key's mode
  from the chord's), `harmon` (the chord note's harmonics 1-6, pure: the 5th and 6th sit a little
  off the keyboard's notes, a drone's halo), `harm key` (each harmonic moved to the nearest note of
  the key: the series' shape, in tune with the rest).
- **As an instrument, sympathetic strings**: VOICE `pluck` or `mallet`, INSERT `resonator` with
  `chord` at `scale` or `harm key`, `decay` 6-10 s, `mix` 50-70. Each note you play excites the six
  strings, and those that share its partials ring on behind it: a harp's or a sitar's halo that
  follows the key.
- `decay`: seconds to -60 dB before the damping; at the default `tone` a 4 s setting rings about 3 s.
- `tone`: dark to bright. `mix`: its own, so as a send at 100 it is in series.
- `degree`, `chart`, `chord len`: which chord of the key, as modules/drone: a track state keeps
  `degree`, and `chart` walks melody's progressions.

When the key or the chord moves, the strings glide. What comes in backs off if the strings pile up, which a long
decay and a held note in tune would do. 5.4 % on the unit. SPDX-License-Identifier: MIT.
