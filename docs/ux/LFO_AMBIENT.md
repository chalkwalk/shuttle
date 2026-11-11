# LFOs for slow music: what ambient needs of them

2026-11-10, a design note for the user (the ambient review: "we should really think how LFOs work; if
we can cover this use case, then we can just make them slower"). Nothing built.

## What ambient asks of a modulator

From the FM-1 ambient firmwares (`work/research/ambient_fm1-2026-11-10.md`, clean-room notes) and
the touchstones in docs/SUCCESS.md, four things, in order of how often they come up:

1. **Slow**: cycles of 30 s to 5 minutes. A pad that breathes over a minute, a filter that opens
   over a section.
2. **Wandering, not repeating**: a smooth random walk that stays near the knob (a "drift"), not a
   sine you can hear coming round, and not a stepped random that jumps.
3. **One source, several destinations**: one slow "arc" that opens the filter, raises the reverb
   send and thickens the notes together, so the piece swells as a whole.
4. **On every track at once**: the pad, the bells and the bass each moving, while you play one of
   them.

## What ours do now (app/main.c, README "LFOs")

- Two LFOs a track (MIX `lfo 1`, `lfo 2`): `to`, `amt`, `rate`, `wave`. Saved with the song.
- **They run only on the focused track** (`mod_block`, called for the focus). Change the focus
  and the other track's LFO stops where it was. This is the biggest gap for 4, and arguably a
  surprise for anyone.
- Slowest: synced `8 bar` (16 s at 120 BPM), free 0.05 Hz (20 s). Too fast for 1.
- `random` is stepped (a new value each cycle, held): not 2.
- One target each: not 3, except by setting both LFOs the same by hand (and they drift apart).

## Proposal, by return for the cost

| # | Change | Gives | Cost |
|---|---|---|---|
| a | **Done 2026-11-10** (the user: "they should continue"; each track now has its own two). **Every track's LFOs run**, focused or not (as the performance controls already do) | 4 | small: mod_block per track, a few parameter sets a block each; to check on the unit that five tracks' LFOs fit the budget |
| b | **Done 2026-11-11.** **Slower rates**: synced `16 bar`, `32 bar`, `64 bar` (about 32 s, 64 s, 2 min at 120); free down to 0.005 Hz (200 s) | 1 | small: the rate list grows; old songs keep their rate (the saved index is remapped on load, by the song's version) |
| c | **Done 2026-11-11.** **A `drift` wave**: a smooth random walk, a new point each cycle reached by a cosine glide, so it wanders through the knob's range and never jumps | 2 | small: a sixth wave |
| d | **Not done: the user chose a second `to`/`amt` pair per LFO instead (2026-11-11: "we have a lot of pages, I think multiple to/amt makes sense"), done the same day, page `lfos: 2nd to`.** **LFO 2 can follow LFO 1** (`rate` = `lfo 1`): the same wave and phase, its own `to` and `amt` (negative for the opposite way) | 3: one arc, two destinations, no new page | small |

Together: on a pad track, LFO 1 `drift` at `32 bar` on the cutoff, LFO 2 `= lfo 1` on the send
level. The pad opens and goes further into the reverb as one gesture, and keeps doing it while
another track is played.

**Not proposed**: more LFOs a track, LFOs in modules, a modulation matrix. These are against the
loose coupling through the parameter list that docs/ux/LFO_REVIEW.md keeps. Also not proposed:
a set-wide "arc" across tracks (one source moving all tracks). That is a fifth item if (a)-(d)
are not enough. It would need a home outside MIX, which is per track.

## Questions for the user (answered 2026-11-11: 1 a fix, LFOs always run; 2 a second pair)

1. Is (a) a fix (LFOs always run) or a choice (some may want an LFO to stop off focus)? We suggest
   a fix, as the controls already behave this way.
2. (d), or a second `to`/`amt` pair per LFO? (d) costs no page; a second pair costs a page and is
   clearer on screen.
