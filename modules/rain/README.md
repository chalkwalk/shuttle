# rain: rain that falls with no notes

From `tools/weather`'s rain v3 (blindweb set `elz_1-weather`; the user, 2026-11-11: "the rain sounds a
bit better ... we probably need a super simple 6 dB/oct low pass and high pass that we can sweep by
ear to clean it up for the mix"). Like `drone` and `wind` it sounds with no notes held, and the
track's mute swells it away (over `swell`) instead of stopping it.

What it is: a bed of far drops (noise high-passed at 400 Hz and low-passed at 5 kHz, its level
wandering slowly), and near drops over it at random, 300-900 a second at the defaults (the rate
wanders too). Most are a patter on the ground: a 0.5 ms noise burst through a soft band-pass
(0.6-2.8 kHz), gone in 6-24 ms. A few (`water`) fall on water: a bubble's blip, its pitch rising
within its few ms. Each drop has its own place in the stereo field. Then the low cut and the high
cut (one pole each, 6 dB an octave, `msdk/weather.h`).

Parameters: **amount** (drops a second, and some of the bed: 50 is 300-900, 100 twice that),
**drops** (the near drops against the bed, 50), **water** (the share on water, 7 %), **low cut**
(20 Hz to 4 kHz, 20: open), **high cut** (300 Hz to 20 kHz, 20 k: open), **width** (0 every drop in
the middle, 100), **swell** (seconds, 3). Open, the cuts are not run.

Keys: a key held brings a shower: up to three times the drops and twice the bed by its velocity,
in over half a second and away over a second when let go.

Level: -24 LUFS at the defaults (the loudest 400 ms; it is steady, the median 0.9 dB under).

How it is built, for this chip (GCC does no modulo scheduling here: a loop costs its longest chain
of latencies each frame): the patters don't each run a filter. A patter's burst goes into one of
four Q 1 band-passes a side (0.6-2.8 kHz; each is 1.4 octaves wide, so four cover it), already
through the band's zeros, and the eight bands run their poles in one loop every block. Drops on
water start on a block's first frame (up to 1.3 ms early, hidden in the rain) and run in four lanes
side by side, each a turning oscillator whose pitch steps up once a block. Drops start at gaps
drawn from the rate. The ceiling runs only on a block that reaches 0.7.

Cost (tools/bench.py in the rack, 2026-11-11, peaks): `E rain 58 77 74 79 77`, 5.8 % of a block
with no keys, 7.7 % in a shower. tools/sweep.py (the chord held: a shower): 17.7k cycles a block
on average, 35k the dearest; the first build, a filter a drop, was 49.7k.

Test: `tests/host/weather_test.c` (built for rain and surf): it sounds with no note near its level;
the seed repeats; a low cut of 2 kHz takes the lows 10 dB down and a high cut of 800 Hz the highs,
and the cuts left open change nothing to the bit; a key 5 dB more; bounded at its most with keys
held for two minutes; a mute swells to silence and back.
