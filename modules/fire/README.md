# fire: a campfire that burns with no notes

From `tools/weather`'s fire v3 (blindweb set `elz_1-weather`; the user, 2026-11-11: "the new pops
are better: much deeper and less tonal"). Like `drone`, `wind`, `rain` and `surf` it sounds with no
notes held, and the track's mute swells it away (over `swell`) instead of stopping it.

What it is: a low, steady roar (noise low-passed twice at 140 Hz, wandering a little) and a faint
hiss over 2.5 kHz. Over them, crackles: about 12 a second at the defaults, most of them small, a
third bringing a run of two to five more 10-60 ms behind (wood splits in runs). Each is a short
noise burst through a soft band-pass somewhere in 1.5-5.5 kHz. Now and then a pop: a longer burst
with a dull, untuned thump under it (300 Hz at Q 0.7). Each has its own place in the stereo field.
Then the low cut and the high cut (one pole each, 6 dB an octave, `msdk/weather.h`).

Parameters: **crackle** (crackles a second: 50 about 12, 100 three times that), **pops** (50 about
one in 2.5 s), **roar** (the rumble and the hiss, 50), **low cut** (20 Hz to 4 kHz, 20: open),
**high cut** (300 Hz to 20 kHz, 20 k: open), **width** (0 every crackle in the middle, 100),
**swell** (seconds, 3). Open, the cuts are not run.

Keys: a key held stokes it: a pop at once, then up to three times the crackles and four times the
pops by its velocity, in over half a second and away over a second when let go.

Level: -24 LUFS at the defaults (the loudest 400 ms, which its pops set). Against the render the
user heard, the roar is 6 dB up: the render's levelling squashed its peaks (a crest of 26 dB; the
module's is 33), so the crackles sat lower there. Measured band by band, the balance is now the
render's within a dB.

How it is built, as rain is (GCC does no modulo scheduling on this chip: a loop costs its longest
chain of latencies each frame): a crackle runs no filter of its own. Its burst goes into one of
four Q 1.5 band-passes a side, already through the band's zeros, and the eight bands run their
poles in one loop every block; a pop's thump goes into a band-pass a side at 300 Hz, run in the
roar's loop. Crackles and pops start at gaps drawn from their rates.

Cost (tools/bench.py in the rack, 2026-11-11, peaks): `E fire 31 41 41 39 38`, 3.1 % of a block
with no keys, 4.1 % stoked. tools/sweep.py (the chord held: stoked): 12.1k cycles a block on
average, 20k the dearest.

Test: `tests/host/weather_test.c` (built for rain, surf and fire).
