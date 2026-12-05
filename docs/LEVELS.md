# Levels

Every engine aims at the same level at its default settings, so tracks sit together before any
mixing: **-24 LUFS** momentary (the loudest 400 ms, K-weighted, ITU-R BS.1770), the mean of one
note at C2-C6, velocity 100. `tools/levels.py` measures it from `deskrack`. Run it after changing
an engine's gain or defaults: `make work/host/deskrack && python3 tools/levels.py`.

Trims live in the modules, so a saved set's `volume` stays as it was and sounds at the new level.
The poly engines (modules/macro/poly.h) have no volume on their pages: the mixer sets levels.
All at velocity 100 (the panel's keys); every engine's level follows velocity alike (32 -9.9 dB,
64 -3.9, 127 +2.1; mallet and pluck a little more, a harder strike also brighter), but drone
(a key only moves its root) and acid (its 303 accent at 100 and over).

| Engine | Before | After | How |
|---|---|---|---|
| polysaw | -27.3 | -23.9 | output gain |
| wavetable, fm2, fm4 | -25.2 | -24.0 | output gain (the matrix fm4 and fm2 of 2026-11-02: their first sounds trimmed to the old ones' level, `FMX_TRIM`) |
| acid | -22.0 | -26.0 | output gain; about -24 over its bass range, C2-C4 |
| macro | -36 to -12.5 by model | -31.3 to -24.0 | `model_gain[]`, one per model; never past -3 dBFS peak (again 2026-11-02, when its decays were set right: most models 1-1.5 dB quieter) |
| modal | -38.7 at C2, -20.1 at C6 | -22.0 to -25.7 | a tilt with pitch |
| pd, fold, terrain (poly) | -18.0, -18.0, -17.9 | -24.0 each | `POLY_GAIN` 6 dB under macro's model gains (2026-11-06: they had macro's, 6 dB hot here); peaks -4.6 to -6.3 dBFS |
| chiptune, speech (poly) | -28.1, -26.9 | -24.2, -23.9 | `POLY_GAIN` 3.8 and 3.0 dB over macro's |
| mallet (macro's modal, poly) | -20.2; -30.2 at its marimba defaults | -24.0 (C2 -25.1, C6 -22.8) | output gain, `POLY_GAIN` 1.10 (macro's model 20: 0.84); peak -5.8 dBFS |
| pluck (macro's string, poly) | -16.8, peak 0 dBFS | -24.2 (C2 -29.6, C6 -20.6) | output gain, `POLY_GAIN` 2.1 (macro's model 19: 4.90); peak -1.4 dBFS |
| modal, by brightness and damping | a 37 dB swing | -24 to -31 | two thirds evened out; long rings stay louder |
| drums | open hat 6 dB over the kick | kick and snares near -24 | `kit_gain[]`, `hat_gain` |
| gm (TimGM6mb) | -38.4 to -17.1 by program (a 21 dB spread) | -28.2 to -27.4 on its own measure, which is the engines' -24 | one gain a program in the font (`tools/levelfont.py`, 2026-11-06) |
| wind (2026-11-10) | -15.3 with no keys | -24.0 with no keys (its gusts; -37 between them), gusts 100 | `WIND_GAIN` 0.118; peak -14.9 dBFS (2026-11-11, the whistle an edge again: -24.5, `WIND_WH` 0.2) |
| rain (2026-11-11) | -22.6 with no keys | -24.0 (steady: the median -24.9) | `RAIN_GAIN` 0.43; peak -5.5 dBFS |
| surf (2026-11-11) | -23.1 with no keys | -23.8 at a crash (the lulls 22-24 dB under) | `SURF_GAIN` 0.22 |
| fire (2026-11-11) | -23.7 with no keys (the loudest 400 ms: its pops; the momentary median 6.6 dB under the most) | -18 stoked (a key, by velocity) | `FIRE_GAIN` 1.9 |
| organism (2026-11-11) | -23.8 with no keys (the median 1.6 dB under) | `cross` 0-100, `self` 100, `grit` 0-100 and `pairs` 1-4 each within a dB of it (a make-up for the ring's brightness, the pairs' count and the drive) | `ORG_GAIN` 0.05 |
| weather (2026-11-11) | rain's at the defaults (rain alone: the same samples) | each element alone at 100 is that module, so each at its own -24; all four at 100 sum louder (the ceiling holds the peaks) | the elements' own |
| blow (2026-11-25), by model | sax -9.8, trumpet -7.7, whistle -5.4, recorder -6.2, panpipe -5.2; peaks 0 dBFS | -23.8 to -23.9 each (C2 -24.5 to -25.9, C6 -23.1 to -24.0) | `level` per model after the soft limit (0.195, 0.153, 0.117, 0.129, 0.115); peaks -10.5 to -15.9 dBFS |
| wavedrum (measured 2026-12-05, not trimmed) | kick -18.4, snare -22.0, metal -17.4, open hat -17.2 (drums': -23.1, -23.3, -23.7, -26.3) | | a question for the owner: a part moved from drums to wavedrum comes out about 5 dB louder |

macro's particle (model 18) and modal (model 20) stop short of the target because of the peak
limit: a loud peak in a short burst. A kit is meant to be uneven: hats and rim stay under the kick.

gm is measured its own way (`tools/fontlevel.c`): a program can change its samples by key and by
velocity, so one note at velocity 100 says little. Each program plays every 8 semitones from C2
to G#6 at velocities 32, 76 and 114, the kit keys 35-59, all as one programme for BS.1770's
integrated loudness. Its targets, -27.4 and the kit -31.3, are the engines' -24 on that measure:
TimGM6mb reads a median 3.4 dB lower on it than on the measure above (7.3 for the kit). Its
gains are in the font, so a set's `volume` is unchanged; a font without them plays as made.
