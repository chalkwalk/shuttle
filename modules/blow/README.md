# blow

Blown pipes: **sax, trumpet, penny whistle, recorder and pan pipes**, one engine (the design:
`docs/design/2026-11-25-blow-design.md`). Each voice is a tube, a delay line with
losses, driven by a mouth:

- **sax**: a reed between two delay lines (after Perry Cook's Saxofony), so a conical bore's
  even harmonics sound;
- **trumpet**: lips, a lopsided clipper in the tube's loop, driven harder as it is blown harder:
  brassier when loud;
- **whistle, recorder**: an air jet, a soft clipper in the loop; the whistle brighter;
- **panpipe**: the same with the far end closed: only odd harmonics, hollow.

The tube's losses delay every harmonic alike (symmetric three-tap filters), so its modes stay
harmonic and each note is in tune (within 2 cents over each instrument's range, `blow_test`).

## Knobs

| Page | Knob | What |
|---|---|---|
| play | `model` | sax, trumpet, whistle, recorder, panpipe |
| | `breath` | how hard the player blows, before velocity |
| | `tone` | dark to bright |
| | `noise` | breath in the sound |
| feel | `vibrato` | its depth (the rate is the instrument's) |
| | `expr` | how much the player shapes each note by itself |
| | `glide` | a slur's time, at one voice |
| | `scoop` | sax and trumpet: a leap scoops up into its note |

## The player: expression with no controller

A keyboard sends only notes and velocities, so the engine plays them as a player would:

- **Velocity is breath**: a harder note is louder and brighter, and on the trumpet brassier.
  Loud notes start with a breathy "tu" (the chiff; most on the recorder and whistle).
- **Swell**: a held note grows about 2 dB over 1.5 s, as a player leans into it.
- **Late vibrato**: none for 350 ms, then it comes in over 600 ms, at each instrument's rate.
- **Drift**: a slow wander of a few cents and a few percent of breath, different each note.
- `expr` scales all four (0: a machine, every note the same); `vibrato` the vibrato alone.

At **one voice** (`voices` 1) it is one player with a note stack:

- a note pressed while another is held **slurs** to it in `glide` ms, with no new attack;
- on sax and trumpet a **leap** of more than 4 semitones up **scoops** in from below (`scoop`);
- releasing the newest note slurs **back to the one still held**;
- a note after a gap is tongued afresh.

With more voices each note is its own player (a section, or chords), the oldest taken when all 8
sound.

## Controllers (MPE, aftertouch, breath)

None is needed; each, once it arrives, takes over a part of the player:

| Message | Does |
|---|---|
| per-note pressure (MPE) | that note's breath, in place of its velocity, until it is struck again |
| channel pressure (aftertouch) | adds breath to every note |
| CC 2 (a breath controller) | every note's breath, in place of velocity |
| timbre (MPE Y) | brighter |
| pitch bend | the pitch, per note under MPE |

## Level

Each model is -24 LUFS at the defaults (`tools/levels.py --engines blow -v voice.model=N`, a
`level` per model in the table; docs/LEVELS.md).

MIT.
