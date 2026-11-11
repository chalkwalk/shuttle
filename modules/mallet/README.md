# mallet: modal resonator, poly

macro's modal model (Emilie Gillet's MIT macro oscillator, model 20 of 24: Plaits'
ModalEngine) as an engine of its own: a struck impulse into 24 resonant modes, from a
harmonic string (structure low) through bars to bells and inharmonic plates (structure high).
1-6 voices in one module (`voices`, 4 by default); the rest of macro's code and tables are not
in it (38 KB against MACRO.MOD's 345).

Parameters (macro's, named for what they do here): **body** (harmonics, plaits' structure:
where the modes sit: 25 a string's harmonic row, 50 a stretched row (a bell), 77 a free bar
(xylophone, glockenspiel: 1 : 2.7 : 5.2), 90 a marimba's tuned bar (1 : 3.9 : 8.8), 100 a plate),
**hard** (timbre, brightness: the mallet's hardness), **ring** (morph, plaits' damping: up rings
longer). The defaults are a marimba: body 90, hard 30, ring 40. **bow** (the sound page's
fourth place, 0 by default): how much of the note is bowed rather than struck. Bowed, the modes
are fed all the time the key is held: the bow comes in over **swell** (the third page's third place,
30 ms to 4 s, 800 ms by default), rising evenly, holds there with a slow ±30 % wander so it
breathes, and lets go over 60 ms when the key is released. The body then rings out as it would
from a strike. The strike gets quieter as bow goes up (at 100 there is no strike at all). The bow
is msdk/bow.h, the same as modal's. On
the env page **e.time** (the mod envelope's length: decay, which has no gate to shape here) and
**e.pitch / e.hard / e.ring** (its depth on each), then voices and **glide** (from the last
note played, on any voice; legato at voices 1). Velocity: louder and harder (brighter), as a real strike. Expression: bend, pressure on ring, timbre
(CC 74, MPE Y) on hard, per note. The model makes its own envelope, so macro's low-pass gate
is off and a note rings past note-off as macro's does; the voice sleeps once quiet. Off the
pages, kept for old sets: colour (no gate), aux (the strike alone, a click 24 dB down) and
volume (the mixer's).

## How it is built

`mallet_engine.h` is plaits' ModalVoice and Resonator with the same sums laid out for this chip;
its header lists each difference. In short:

- Each mode is a 2x2 state step in a rotated basis where the first state is the output: 4
  multiplies a mode a frame. Coefficients are kept until pitch, structure, brightness or damping
  move. Modes run six to a batch, a batch asleep (zeroed) once it is under 1e-7.
- The strike's low-pass is moved after the modes (they are linear, so the order doesn't
  matter for one strike), so the modes' loop has no input except on the strike's frame. A bend
  moves that low-pass with the pitch.
- Modes plaits clamps at the top (their frequency is past 0.499 of the rate) are left out; in
  plaits they ring near 20.7 kHz.
- The structure's smoothing jumps to the knob at a strike (plaits starts it at 0, so a fresh
  voice swept up on its first note).

Bowed, every batch of modes is fed and none sleeps while the key is held: 97.6k cycles a block
against 60.4k struck (tools/sweep.py, 2026-11-10, four notes). The bow runs in its own copy of the
render, so at bow 0 the cost is as before the bow (60.2k).

Cost (tools/bench.py, 2026-11-06): `E mallet 5 66 111 186 188`, four notes 18.6 % of a block;
macro at this model 38.5, the `modal` module 17.2 (one resonator for all notes). GCC does no
modulo scheduling here; the batch size and unroll (`MALLET_BATCH`, `MALLET_UNROLL`) were picked
by the cycles of the inner loop in the compiler's output.

Level: -24 LUFS (docs/LEVELS.md), `POLY_GAIN` 0.54, 3.8 dB under macro's model 20, which
its peak holds back.

Sound: `tests/host/mallet_test.cpp` runs 80 cases (4 notes, 5 structures, timbre and morph
low and high, a bend) against plaits' own ModalEngine: the first 20 ms -51 dB apart, each 50 ms
window within 0.05 dB; with the clamped modes left out, -85 dB below 18 kHz.
`tests/host/poly_test.cpp` holds it to macro's model 20 in the poly frame. A ringing voice struck
at a new note differs from plaits by up to 0.4 dB (the old ring goes through the new
strike's low-pass). Bowed (the same test, notes 48 and 72, four rings): bow 0 is the strike to the
bit; held, it is within -9..+4.5 dB of a strike's level and swells in from at least 6 dB under. Let
go, it fades as fast as a struck ring of the same length.
