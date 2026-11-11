# surf: waves on a shore with no notes

From `tools/weather`'s surf v3 (blindweb set `elz_1-weather`; the user, 2026-11-11: "surf is also
better too, but I think the lull should get a little quieter: maybe it needs the same pair of
filters"). Like `drone` and `wind` it sounds with no notes held, and the track's mute swells it away
(over `swell`) instead of stopping it.

What it is: a wave every `waves` seconds or so (+-25 %). It swells over 2-4 s (noise through a
two-pole low-pass that opens from 200 Hz to 2.8 kHz with it), crashes, and draws back over 2-3 s;
its foam is a hiss (0.9-5 kHz) that dies over 1.5-2.5 s. Each wave breaks at its own place and runs
along the shore across the stereo field. Between waves, the sea's wash: noise low-passed twice at
350 Hz, at `sea`, 4 dB under the render's at the default, so the lull is quieter (the crash stands
23.6 dB over the quietest tenth, the render's 20.2). Then the low cut and the high cut (one pole
each, 6 dB an octave, `msdk/weather.h`).

Parameters: **waves** (seconds from one to the next, about: 4 to 30, 9.5), **sea** (the wash between
waves, 32; 50 is the render's), **foam** (50), **low cut** (20 Hz to 4 kHz, 20: open), **high cut**
(300 Hz to 20 kHz, 20 k: open), **width** (0 every wave in the middle, 100), **swell** (seconds, 3).
Open, the cuts are not run.

Keys: a key brings a wave now, as big as its velocity (the sea's own next one at least 3 s later).

Level: -24 LUFS at a crash at the defaults (the loudest 400 ms).

Cost (tools/bench.py in the rack, 2026-11-11, peaks): `E surf 27 42 41 41 42`, 2.7 % of a block
with no keys, 4.2 % with a wave brought by a key. Both sides run in one loop and a side's noise
feeds both the body and the foam (the first build, a loop a side, was 38.4k cycles; now 19.9k with
the sweep's chord).

Test: `tests/host/weather_test.c` (see rain's README).
