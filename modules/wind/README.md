# wind: wind that blows with no notes

From `tools/weather`'s wind (blindweb set `elz_1-weather`), the user's favourite of the four
renders (2026-11-10: the stereo and the whistle). Like `drone` it sounds with no notes held: it is
a background for a set, and the track's mute swells it away (over `swell`) instead of stopping it.

What it is: white noise through a band-pass whose centre (220 Hz to 1.2 kHz), width and level follow
the gusts; a low rumble (noise low-passed twice, about 90 Hz) under it; and in the strongest gusts
a whistle: wind across an edge, the wind's own noise through one narrow band-pass (Q 110). The edge
stays where it is (each side its own, a few per cent apart, 900 Hz to 1.4 kHz by the set's seed)
and the whistle only bends with the gust, about a semitone, gliding over 0.15 s, with a slight
flutter. History (the user, 2026-11-11): v1's two band-passes, 1 : 1.63, swept with the gusts: "a
sort of vocal formant ... a siren in the sweep ... a blown bottle"; v2 was an aeolian harp's string
stepping across its harmonics, and the bend of v1 was better: "the apparent pitch can change, but
only a little, and it can bend, presumably because the resonators (the world) don't really move
around".
Each side has its own noise and some gusting of its own, so it moves across the stereo field. The
gusts are slow random walks (a new aim every 6 s, a flutter every 0.9 s), started by the set's seed.

Parameters: **strength** (how hard it blows on average, 50), **gusts** (0 steady, 100 from calm to
twice the average, 100: at 100 the sums are tools/weather's render's), **whistle** (50), **tone** (the band's centre, an octave down or up at 0 and
100), **rumble** (50), **width** (0 one sound in the middle, 100 each side its own, 70), **swell**
(seconds, 3).

Keys (polyphonic, 2026-11-14): each key held takes a whistle of its own, four at once, at its
note (bending a little round it, as the edges do), and pushes a gust by its velocity (in over about
half a second, away over a second when let go). A whistle slides to its note over 0.2 s from where
it last was: a new key takes the free whistle nearest its note, so a chord changes voice by voice.
Let go, a whistle keeps its note while it dies away. The edges' whistles stay at their edges, in
the gusts; with no key the wind is as before, sample for sample. Cost: each sounding key's whistle
is two narrow band-passes on the wind's own noise: on the unit about 0.6 % of a block (wind 2.5 % alone, 4.9 % with four keys); let go, it stops costing once 30 dB down (a few seconds).

Level: -24 LUFS with no keys at the defaults (-24.5 with the edge whistle, 2026-11-11; its strong gusts 3-4 dB over `whistle` 0) (the loudest 400 ms, docs/LEVELS.md: its gusts; between
them it sits near -37), a key at velocity 100 about 4.5 dB more, as a gust would.

Cost: 2.2 % of a block (tools/bench.py, 2026-11-11, peaks; `E wind 21 21 21 22 22`; drone 5.3 %), the
same with or without keys; tools/sweep.py 9.9k cycles a block. The controls move once a block and the gain glides across it; the
whistle's band-passes run only while it is heard; the ceiling only on a block that reaches 0.7
(it was every frame: about 100 cycles each); muted and swelled away it costs nothing.

Test: `tests/host/wind_test.c`: it blows with no note at its level; the same seed repeats and
another differs; width 0 correlates 1.0 and the default 0.3; gusts 0 swings 1.8 dB and 100 11 dB in
half-second windows; with E5 held, the whistle within a semitone of it stands 39 dB over a fourth up; with no key, in each
second it whistles, its pitch is within 1.5 semitones of its edge and all within 2.5 (it bends 1.1); bounded at every setting at its
most for a minute; a mute swells to silence and back.
