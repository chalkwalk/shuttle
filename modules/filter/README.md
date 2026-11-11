# filter: the performed filter, as an insert

A filter made to be swept (the review of 2026-11-11, 3.4: fm, pluck, organism and the weather beds
have none). `drive` has one too, after its clipper and topped at 12 kHz; this is only a filter.

Pages:
- **filter** (the stage knobs): `cutoff` 30 Hz-20 kHz (`open` at the top: nothing done, nothing
  spent), `reso` 0-100 % (to a ring, +14 dB at the cutoff; never a scream), `drive` 0-100 % (into a
  soft clipper before it, its level made up), `type` low, band or high pass.
- **follow**: `follow` -100 to +100 % (the input's level moves the cutoff, up to four octaves up or
  down: an auto-wah on a pluck, a bed that opens as it swells) and `speed`, how fast the follower
  lets go (5 ms-1 s).

How: a zero-delay state-variable filter (the trapezoidal form), so it stays stable at any cutoff
and resonance; new coefficients every 16 frames, and the cutoff glides over about 10 ms, so a knob,
an LFO or a control sweeps it with no zipper. The band's state is bent softly at high levels, so
noise at full resonance and drive stays bounded. The band pass is scaled to pass its middle at the
same level whatever the resonance.

Test: `tests/host/fx_test.c` (open is as it came, the three slopes, the ring, bounded, a sweep with
no step, follow). Cost: not measured on the unit yet.
