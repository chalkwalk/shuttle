# Ambient: what makes slow music feel alive, and where we stand

Two inputs, kept here in our own words:

1. **The FM-1 ambient firmwares** (2026-11-10). A Gemini agent (`agy-delegate`) read the most
   installed ambient, drone and generative firmwares for the M-VAVE FM-1 and reported only in
   musical and DSP terms, without their code, so our work stays clean room. The full report is
   untracked, `work/research/ambient_fm1-2026-11-10.md`; it quotes some of their exact numbers
   (loop lengths, ratios), which we treat as ideas only and don't copy. The firmwares it studied
   most: AMB-1 (the most installed, a self-playing "airport" piece), GR!MM, GHOULBOX, FRASIL (the
   best rated: a three-layer drone), Tonitor, ZEN-1, Niagara Drift (after the Lyra-8) and MAKU.
2. **The touchstones** the user named (docs/SUCCESS.md): Sonicware's own LIVEN Ambient Ø and
   Evoke, Elta's Solar 50 and, smaller, SOMA's Lyra-8 (2026-11-11, from public product pages
   and reviews; sources at the end).

## The techniques, and what we have for each

| # | Technique | Ours |
|---|---|---|
| 1 | Loops of unequal lengths (primes), so short motifs line up differently for a long time | euclid and seq on several tracks, each its own length (the user: "in a sense euclid does this") |
| 2 | One very slow "arc" moving several things at once (density, brightness, the send) | LFOs to 64 bar and 200 s, a `drift` wave, a second target each, every track's always running (2026-11-11; docs/ux/LFO_AMBIENT.md). Not set-wide: one track's LFO moves its own modules |
| 3 | Each voice of a chord breathing on its own cycle; rests | drone's partials wander each on its own course (`motion`); no rests |
| 4 | Chord changes that hold the shared notes and glide the others | drone's `degree` and `chart`: each tone walks to its nearest in the new chord |
| 5 | Small bounded random drift on many details (tuning, level, pan, formants) | drone, wind, rain, surf all walk their details once a block (sdk/weather.h's walk) |
| 6 | A drone of three layers: detuned saws, drifting partials, noise through tuned filters | drone: partials, `choir` (formant saws) and `breath` (noise through band-passes on the tones), 2026-11-10 |
| 7 | Vowel formants on a pad | drone's `vowel` |
| 8 | Bowing: resonators fed continuously, so a struck model sustains | modal and mallet `bow` (sdk/bow.h): a held key swells and breathes |
| 9 | A long tape loop with two read heads at gliding ratios, before the reverb | Not built (the user wasn't sure it's needed); tape and delay exist apart |
| 10 | Shimmer (an octave up fed into the tail) and freeze | reverb `shimmer` and `freeze`; a stage held + TAP holds it (also delay's `hold`, grains' `freeze`) |
| 11 | Weather and nature beds from noise; tape wear in episodes | wind (with an aeolian harp), rain, surf and fire engines, each with a low and a high cut to sweep by ear (2026-11-11). No episodic tape wear |
| 12 | Gestures over several beats (rise, hold, fade), morphs back to a saved point | states and scenes glide (Setup's `glide`, a beat to 16 bars); a scene by hand: its key held + an encoder morphs the set toward it (2026-11-12); a track's mute fades (MIX `fade`); performance controls; no timed gesture |

## The touchstones: what each does that we don't

**LIVEN Ambient Ø** (Sonicware): four layers, three synth and one "noise" layer that plays
short stereo loops (sampled textures, nature sounds); a hold for drones and pads; an engine that
blends between waves so the tone undulates; reverb and shimmer sends per layer; three LFOs and a
small matrix; line in through the noise layer, so its filters and LFOs treat outside sound.
- Ours already: layers are our tracks (five); hold is the `hold` module; shimmer is in the reverb; slow LFOs.
- Missing: **short loops of a texture played as a layer** (needs the WAV loader from the disk,
  docs/SUCCESS.md item 3). (Line in into a track we have: `aux` as a track's VOICE plays AUX IN
  through its insert, level and sends.)

**LIVEN Evoke** (Sonicware): an oscillator that blends an acoustic instrument's character
(plucked, blown, struck tables) into an electronic tone, and moves between them over time; a
sub-oscillator and two noises; one-finger chords; a sequencer with probability; a granular effect
whose grains are pitched to a scale and whose buffer follows the tempo; ten reverbs.
- Ours already: chord (one-finger chords), seq, grains (with `sync` on a note grid), reverb,
  pluck, mallet and modal for the acoustic side.
- Grains pitched to the set's scale: grains' `pitches` (2026-11-12). Missing:
  **an engine that morphs from an acoustic body into a synth tone** over a note (macro's models
  are close but don't travel between them).

**Solar 50** (Elta): ten voices, each five saws (two low, two middle, one high), every saw tuned
by its own knob; played from touch plates and held as long drones; effects on swappable
cartridges.
- Ours already: polysaw (detuned saws), drone's choir.
- Missing: **free tuning of each saw in a stack** (microtonal chords inside one voice: beating
  you set by hand), and **one big held chord as the instrument** rather than a played voice.

**Lyra-8** (SOMA): eight voices in pairs, played by touch, not tuned to scales; each pair can
frequency-modulate another pair, and all can feed back into each other in a loop; a "hyper LFO"
of two square waves combined (and, or); a modulated delay whose two lines share one feedback, and
whose output can modulate itself; a distortion.
- Ours already: fm engines (within a voice), drive, delay, tremolo.
- Missing: **voices that modulate each other** (cross FM between drone tones, with feedback:
  sounds that are unstable on purpose, the Lyra's whole character): built 2026-11-11, `organism`
  (modules/organism); and a delay that modulates itself, delay's `warp` (2026-11-12).

## Candidates, ranked by what they add for the cost

1. **An organism engine (Lyra-like)**: **built 2026-11-11** (the user: "go ahead"), `organism`:
   four beating pairs of sines on the key (root, fifth, octave, twelfth), each pair modulating
   the next round a ring, each voice itself, a hyper LFO of two squares (and, or, xor) on the
   ring's depth; a key moves the root and stirs the ring. 2.9 % of a block.
2. **Grains to the scale**: **built 2026-11-12**, grains' `pitches`: each grain one of off,
   octaves, fifths and octaves, or the steps of the set's mode an octave each way (`pitch` to
   the nearest step too); the input taken to be on the key's root.
3. **A saw-stack drone (Solar-like)**: **built 2026-11-12** as drone's `stack` (the user: "saw
   stack goes with drone"): the choir's saws without the vowels, five a tone, the detune up to
   twice as wide; with `choir` up, the drone's chord as a saw stack.
4. **Line in to a track**: we have it (`aux`, a VOICE: AUX IN through the track's insert, level and
   sends; found by the Fable review, 2026-11-11). What's left: a short loop of it held in RAM.
5. **Texture loops from the disk**: after the WAV loader (SUCCESS item 3); short loops played as
   a layer, pitched and filtered.
6. **A self-modulating delay**: **built 2026-11-12**, delay's `warp`: a sway whose depth and
   speed follow the repeats' level, and louder repeats a little later, up to 10 ms each way.
7. **An acoustic-to-synth morph engine (Evoke-like)**: heaviest to do well; later.

Still open from SUCCESS.md: a sympathetic-strings pad (Rings, MIT), Plaits-style swarm and
additive, a granular voice reading a sample, a source that plays itself slowly (AMB-1-like).
(Fire is an engine since 2026-11-11.)

## Sources

- FM-1 firmwares: `work/research/ambient_fm1-2026-11-10.md` (untracked; the Gemini report).
- LIVEN Ambient Ø: [Synthtopia](https://synthtopia.com/?p=147668),
  [Synth Anatomy, firmware 1.5](https://synthanatomy.com/?p=86137),
  [Thomann reviews](https://www.thomannmusic.com/sonicware_liven_ambient_reviews.htm).
- LIVEN Evoke: [Synth Anatomy](https://synthanatomy.com/2025/07/sonicware-evoke-portable-synthesizer-with-acoustronic-flux-oscillator-and-granular.html),
  [gearnews](https://www.gearnews.com/sonicware-liven-evoke-acoustronic-synthesizer/),
  [MusicRadar](https://www.musicradar.com/music-tech/sonicwares-liven-evoke-is-a-nostalgia-evoking-ambient-music-box-fusing-acoustic-and-electronic-sounds).
- Solar 50: [Perfect Circuit](https://www.perfectcircuit.com/signal/elta-solar-50),
  [Synthtopia hands-on](https://www.synthtopia.com/content/2020/10/08/elta-music-solar-50-hands-on-demo/),
  [loopop review via Matrixsynth](https://www.matrixsynth.com/2020/10/solar-50-review-full-tutorial-and-patch.html?m=0).
- Lyra-8: [SOMA](https://somasynths.com/lyra-organismic-synthesizer/),
  [Sound On Sound](https://www.soundonsound.com/reviews/soma-laboratory-lyra-8),
  [Sonicstate](https://sonicstate.com/amped/2017/11/17/sonic-lab-soma-laboratory-lyra-8-organismic-synth/).
