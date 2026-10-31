# drone

A voice that sounds with no notes: sixteen sine partials on the set's key (root, fifth, octave
and the mode's tenth), each wandering by itself in level and a little in pitch. The set's seed
decides how, so a saved patch evolves the same way each time and a new set differently.

- `root` (`key` follows MIX), `octave`.
- `spread`: one tone, then the fifth, the octave, the tenth. `tone`: a tilt of each tone's
  partials, the same loudness all the way (within 0.5 dB): 50 is even, down towards the root
  alone, up towards the top partials.
- `motion`: how fast it wanders, a partial's course lasting 20 s down to 3 s. `air`: a little noise.
- `swell`: seconds in and out, on load and on the track's mute.
- `degree`: which chord of the key, 1 to 7, in the mode's own notes; each tone walks to its new
  place. A track state keeps it, so set scenes can each hold a chord.
- `chart`, `chord len`: walk melody's progressions from `degree`. A chart is four chords, `2511`
  being 2, 5, 1, 1, and `chord len` the bars each lasts.
  With melody's `chords` on the same one and the same `chord len`, the two change together.

- `choir` (2026-11-10, the ambient review): 0 the partials as above, 100 a choir in their
  place, equal power between. Each tone is three saws, 7-14 cents apart (wider with `motion`), each
  wandering a little, spread left, centre, right; through two vowel formants and a low-pass by
  `tone`. `vowel`: u o a e i, dark to bright, each as loud as the others; it drifts a little with
  `motion`, as a choir breathes. The choir alone is within 1 dB of the partials.
- `stack` (2026-11-12, the user: "saw stack goes with drone"): the choir into a saw stack. The
  formants fade out (the saws raw, through `tone`'s low-pass), two more saws a tone join at twice
  the detune (five: left, centre, right and two wider still), and the detune widens up to twice
  (at `motion` 40: up to 39 cents each way). It sounds as far as `choir` lets it: `choir` 100 and
  `stack` 100 is the drone's chord as a saw stack alone, within 1 dB of the partials. At 0 the
  choir is as before, sample for sample (the outer pair's wander only draws while it is on).
- `breath`: noise blown through band-passes tuned an octave over each tone sounding (Q 30), on
  top: breathy, and in tune, where `air` is plain hiss. At 100 about the partials' level.
- With either on, a soft ceiling (unity to 0.7, never past 0.99) keeps the most of everything
  (1.9 without) under full scale. At 0 they cost nothing and the sound is as before, sample for
  sample (checked against the build before them).

A key moves the root by a slow glide, in any octave, until the set's key changes. It ignores the
transport. In the rack a mute only stops new notes, so a drone is told apart (`MOD_F_DRONE`): the
rack passes the mute on and it swells away, costing nothing once gone.

5.3 % on the unit, all the time it sounds (4.5 % by tools/sweep.py, 2026-11-10). With the
choir alone 7.9 %, the breath 1.2 % more; both with the partials (choir between 0 and 100: both
sound) 11.8 %. `choir` 100 with `stack` 100: 12.8 % (choir alone 8.9 % that day, 2026-11-12). On the unit with both on: no late block, the choir within 0.3 dB of the partials. SPDX-License-Identifier: MIT.
