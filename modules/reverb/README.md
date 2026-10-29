# reverb: a stereo reverb effect module

The reverb from Emilie Gillet's MIT code for a Eurorack resonator: the Griesinger topology
from Dattorro's paper (four allpass diffusers on the input, then a loop of two allpass
pairs and delays, the long delays slowly modulated), on a 32768-sample delay memory
(of 16-bit floats upstream; full floats here since 2026-11-25). The copyright and licence are at the top of each file in
`mi/` (`mi/stmlib/LICENSE`). Following the original author's guidelines for derivative
works, it carries neither the original product's name nor "Mutable Instruments".

Source: github.com/pichenettes/eurorack at f4cfa7697095a28d292bff758beb51deb49b5a86,
`rings/dsp/fx/{reverb,fx_engine}.h`; stmlib at d18def816c51d1da0c108236928b2bbd25c17481,
`stmlib.h`, `dsp/{dsp,cosine_oscillator}.h`. Unchanged; built with `-DTEST` (stmlib's
portable C).

Parameters: mix (dry ... wet), time (the loop's feedback, 0.35-0.98), damping (the loop's
low-pass), diffusion, predelay (0-100 ms), drive (the gain into the tank, 5-40 %; called `input` before 2026-11-14, old songs keep its value; at 0 the reverb still sounds, quieter: the dry level on a send is `mix`), shimmer, freeze. State: about 180 KB.

Ours around the vendored code (2026-11-10; `mi/` is unchanged): the module runs the tail fully
wet and makes the dry mix itself, so the wet can be used.
- **the tank** (`tank.h`, 2026-11-14): rings' reverb written out with each sample's reads before
  its writes (upstream's Context made every read wait for the write before it): the same samples,
  36330 -> 25107 cycles a block on the unit (-31 %). `mi/rings/dsp/fx` stays for reference.
- **less metallic** (2026-11-25, the user: "it comes across a bit metallic"): three things from
  Dattorro's paper that rings leaves out. Each side's output is seven taps from both halves of the
  loop with mixed signs (rings took one point a side: the echoes in the first 150 ms had a density of
  0.55 of noise's, now 0.81); the loop's allpasses diffuse less than the input's (Dattorro's 0.7
  and 0.5 for 0.625, scaled by `diffusion`); a one-pole high cut on the input (0.9). The tap places
  were searched on the host for the least comb ripple in the tail. The level at the defaults is the
  same; the tail's brightness 5 % down; shimmer at 70 the same level, its second octave about 4 dB
  more. Modulating the loop's allpasses was tried and left out: linear interpolation in the loop took
  20 % off the brightness.
- **softer: a small hall with a pre-delay, in full floats** (2026-11-25, the user: still "quite
  bright/metallic"; "a large room/small hall ... perhaps a 25ms pre delay"). The lines are floats
  (128 KB; upstream's 16-bit ones left a quiet tail its last bits as grit, and their truncation
  drained it: the same `time` now rings half as long again), each loop line clipped at 1 as the
  16 bits did, or with shimmer and time at their most the tail builds without end. The input's
  high cut at 0.5 (about 5 kHz); damping's range darker (the loop's low-pass 0.8 to 0.15, was
  0.95 to 0.35); `time` 25 by default (2.5 s at 500 Hz, 1.8 s at 4 kHz); a `predelay` knob, 0-100
  ms, 25 by default (a line of the tank's mono input). Damping 50 by default (the user, after the
  blind round: the small hall liked best on both sources, darker on drums). The return's level matched to the old on
  music (drums and a pad). The tail's brightness 0.6 of the old's. Chosen in a blind
  round. On the unit 7.5 % of a block (6.4 before), an empty song.
- **shimmer**: the tail, high-passed (~250 Hz), an octave up (two taps half a window apart over
  an 83 ms window, crossfaded by triangles), low-passed (~4.5 kHz), soft-limited, and fed back
  into the input. Each pass climbs an octave and is darker than the last: a halo, not a whistle.
  At 70 on a 220 Hz note the octave is 1 dB under the note in the tail and two octaves 5 dB
  (without: 36 and 55 dB). 0 costs nothing; on, about 2.9 % of a block more (tools/sweep.py:
  50700 cycles, 36300 without).
- **freeze** (in the rack: its stage held + TAP, or 4+5 held + TAP on a send): nothing more goes in (the input ramps out over a block), no shimmer, no damping and
  a feedback of 1: the tail is held, and what is played after sits dry over it. It darkens slowly
  (the loop's interpolation): -4 dB over the first 20 s, -7 dB after a minute.
With everything at its most, noise in, the tail peaks about 3 (as without shimmer: the reverb's own).

Tests: `tests/host/reverb_test.cpp` (dry at mix 0; echoes dense in 20-150 ms, brightness and level as before; an impulse leaves a stereo tail that
decays, longer with a longer time; shimmer brings the octave and two up; all up and noise in, it
stays bounded; frozen, it holds and new input doesn't go in). On the unit (2026-11-10): a bowed
modal note on send A, shimmer 70: the tail 5-13 dB louder and longer, its partials an octave up.
