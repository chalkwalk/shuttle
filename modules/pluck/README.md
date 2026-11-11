# pluck: plucked string, poly

macro's string model (Emilie Gillet's MIT macro oscillator, model 19 of 24: Plaits'
StringEngine) as an engine of its own: a short noise burst into a delay-line string. 1-6
voices in one module (`voices`, 4 by default); the rest of macro's code and tables are not in
it (34 KB against MACRO.MOD's 345).

Parameters (macro's, named for what they do here): **bridge** (harmonics, plaits' structure:
below 24 % a curved bridge's buzz, as a sitar, strongest at 0; 24-26 % a plain string, the
default 25; above it dispersion, a stiffer, more inharmonic wire, a struck tube by 50),
**pick** (timbre, brightness: the noise burst's), **ring** (morph, plaits' damping: up rings
longer); on the env page **e.time** (the mod envelope's length) and **e.pitch / e.pick /
e.ring**, then voices and **glide** (from the last note played, on any voice). Velocity: louder
and a harder pick. Expression: bend, pressure on ring, timbre (CC 74, MPE Y) on pick, per note.
The model makes its own envelope, so macro's low-pass gate is off and a note rings past
note-off; the voice sleeps once quiet. Off the pages, kept for old sets: colour, aux (the
strike alone, 14 dB down) and volume.

What it adds to `mallet` (macro's modal): the pluck's noise and a string's comb of partials,
and the bridge's buzz; mallet's modes are clean sines, struck.

## How it is built

`pluck_engine.h` is plaits' StringEngine with one string, not three. plaits turns to a fresh
string at each strike so the last two ring on; here each voice of the poly frame
(`modules/macro/poly.h`) is a string of its own, and a released voice rings until it is taken.
So a voice costs one string where macro's costs three. The string is plaits' (`string_voice.cc`,
`string.cc`) with its state laid open, so the frame (`POLY_PAIRS`) runs two strings in one loop:
one string's sample is a chain of waits (182 instructions in about 223 cycles). Every sum and
random number as plaits has them: the output is the same to the bit, alone or in pairs (four
bridges, one to six notes, a low note on plaits' slow path). On the unit (tools/modbench, four
notes) 99.2k -> 89.9k cycles a block, 9 % less.

Cost (tools/bench.py, 2026-11-06): `E pluck 8 73 129 229 227`, four notes 22.9 % of a block;
macro at this model 59.1.

Level: -24.2 LUFS (docs/LEVELS.md), `POLY_GAIN` 2.1, 7.4 dB under macro's model 19 at the same
settings (macro's limiter held it at 0 dBFS peak). Low notes are quieter (C2 -29.6, C6 -20.6),
as macro's.

Sound: `tests/host/poly_test.cpp` holds it to macro's model 19 (each 50 ms window within 1.5 dB,
the same pitch), one note to four, voices sleeping and stealing.
