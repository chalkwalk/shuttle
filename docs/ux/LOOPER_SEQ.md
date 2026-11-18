# An AUX live looper, and seq's next layer

2026-11-15, a design note for the user, who said: "Seq seems like it's becoming increasingly
'special'; maybe the next layer for it makes sense, plus a live looper style sound source (from
aux), with overdub, double, halve, maybe with varispeed playback? i guess we need to handle tempo
like bounce." Nothing is built. The **Questions** at the end of each part are yours to settle.

## Part 1: the looper

### What it is

A track's VOICE, `looper`, built into Shuttle like `aux` and `loop`. It hears AUX IN, records
it into the sample pool (docs/BOUNCE.md), and plays it back in time with the clock. It is the
recorder of BOUNCE.md's plan (B6) in its first and most playable form: the same pool, the same
bar-aligned takes, the same loop engine (`app/bounce.h`: the splice, the 64-frame faded
cut, the restart on a bar tick).

It is built in rather than a module because everything it needs is Shuttle's: the pool, the
bar clock, the tempo lock, and the snapshots undo uses. A module would need a new ABI (17, pool
calls) for it. That ABI is still worth doing later for a sampler.

### The takes and the tempo, as bounce

| | Clock running (or loops already there) | Clock stopped, no loop anywhere |
|---|---|---|
| **First take** | armed, it records from the next bar; OK ends it at the bar being played (seq's `loop` mode does the same) | it records from OK to OK, free; the length sets the tempo: the nearest of 1, 2, 4 or 8 bars to the current tempo, so the loop is exactly whole bars |
| **Tempo afterwards** | locked, as with a bounce (`120 lk`); OK on the question unlocks it, and the loops phase | the same |

The right column is how hardware loopers usually begin (play, press, play, press). It suits AUX
material with no clock behind it. The left column is bounce's rule, unchanged.

### The controls on a take

- **Overdub**: AUX is summed into the loop as it plays round, from the next bar or at once.
  - **feedback** (a knob, 100 % by default): how much of the old pass is kept under each new
    one. Below 100 % the old layers fade as new ones go on (Frippertronics; an ambient use).
  - **Undo of a layer** (MENU, as everywhere): an overdub writes into a copy and swaps at the
    end of the pass, so the last layer can be taken back. The copy is freed by the next
    overdub, as a bounce's undo is freed by the next bounce. The cost is twice the loop's
    memory while dubbing: 4 bars at 120 BPM is 1.5 MB, so 3 MB.
- **Double**: the loop is twice as long, its second half a copy of the first, so the next
  overdub can add a variation. This is cheap: until something is written, the second half
  reads the first half's chunks.
- **Halve**: only the first half plays. The rest is kept, so a double straight after it brings
  it back (most loopers do this).
- **Varispeed**: the playback rate, with linear or cubic interpolation (chalkwalk-tape's
  resampler is the idea; a few hundred cycles a block). Pitch moves with it, as on tape.
  - **½, 1, 2 and reverse keep the lock.** At half speed a 2-bar loop spans 4 bars, still whole
    bars, so it still restarts on its bar.
  - **Any other rate drifts**, as an unlocked tempo does. The loop runs free; going back to
    1 re-syncs it at the next bar, with the faded cut.
  - A **tape stop** (the rate glides to 0, then back) is the same control moved by a gesture.
    It is for later.
- **Retrospective** ("that was good, keep it"): while the track plays AUX through and isn't
  recording, a ring holds the last 8 bars, and OK keeps the last N of them as the take. At
  120 BPM, 8 bars of stereo is 3 MB. The idea comes from OP-1 field and the FM-1 reviews
  (docs/OP1.md, docs/FM1.md). It is optional.

### Gestures (to check against docs/CUJ.md)

On a track whose VOICE is `looper`, with its page showing:
- **OK** goes through the loop: record, then play (the first take), then overdub, then play.
  It is one button, the one seq's `loop` already uses for "end the take".
- **MENU** undoes the last layer, as undo does everywhere.
- **Double and halve** on one encoder with the steps `½ 1 2 4` (length ×). It is one turn, and
  turning back undoes it.
- **Speed** and **feedback** on knobs.
- **The status line** says the state loudly (CUJ rule 5): `REC 2/4 bars`, `DUB`, `PLAY ×2`.

That is one button for everything frequent. Nothing needs two held, so it stays on the
well-lit path's terms.

### Lab and tests

- **The host.** The host Shuttle's `audio_input()` (tools/hostrack/app.h, `hr_in_block`) is a
  block the test fills, so a looper test can feed it a WAV. The checks: the take is whole bars, a dub sums, an undo restores bit-exact, and
  double then halve is bit-exact.
- **The unit.** AUX IN fed from the audio interface's outputs 1-2. We never record its mic
  inputs (3-4).

### Questions (Part 1)

1. **The free first take** (clock stopped, the length sets the tempo): wanted, or always bar
   aligned to the running clock?
2. **Overdub timing**: from the next bar, or at once?
3. **Retrospective**: worth its 3 MB of the ~20 MB pool, now or later?
4. **One looper track or several?** Each looper is one AUX: two would record the same input,
   unless one resamples the mix (bounce does that already).

## Part 2: seq's next layer

### Why seq is "special" now

Seq has nine modes (run, key, rec, dub, live, wipe, loop, erase, off), chords, takes, the edit
page, print and capture. It also has a storage limit: each step is one parameter, and a
parameter is a float. A float holds whole numbers exactly only up to 2^24, and seq's packing
uses all 24 bits: note, kind, accent, slide, gate and the chord's top note. **A step has no
room left.** So any next layer starts by moving the steps out of the parameters.

ABI 16 gave modules `save()` and `load()`, an opaque block the song keeps (MOD_STATE_MAX,
1024 bytes). That is 16 bytes a step for 64 steps: just enough, with no room for a header. So:
- **raise MOD_STATE_MAX** (it is the host's limit; 4 KB would do);
- **seq saves its steps** in the block;
- **old songs still load**: with no block, the steps come from the parameters as now.

The step parameters stay too, so the edit page and states keep working.

### What the layer adds, per step

| | Values | What it does |
|---|---|---|
| **Probability** | 100, 75, 50, 25 % | the step plays with that chance |
| **Ratchet** | 1-4 | the step plays that many times inside its length |
| **Condition** | always, 1:2, 2:2, 1:4 … 4:4, first pass, fill, not fill | which passes of the loop it plays on |
| **Nudge** | ±½ step, in 1/24ths | off the grid on purpose, kept apart from quantize (Skiff, Felucca, JIANT in docs/FM1.md) |

And one control for the whole seq:
- **chance**: a knob scaling every step's probability, 0-200 %. At 100 % the steps play as
  written. Lower thins the part; higher fills it towards always. It is one knob to perform
  with, so the per-step values don't have to be.
- **fill**: held, the steps marked `fill` play and those marked `not fill` don't. That needs
  a button to hold; see the questions.

### Where it goes

On the **edit page**, a second page of knobs for the selected step: prob, ratchet, cond and
nudge. The page counter shows there is a second page (CUJ rule 6). The cell shows a mark when a
step has any of them, say `C4!~?` with `?` for a step that is not always. The recording modes
don't change any of it: a step keeps its layer while its note is re-recorded, unless `wipe`
empties it.

### Questions (Part 2)

5. **The fill button**: hold what? (TAP is the transport's; OK is seq's take.) Or leave fill
   out and keep only the chance knob.
6. **Conditions**: the full list, or only 1:2 / 2:2 / first / fill to begin with?
7. **Should it be seq, or a seq2?** Growing seq keeps one sequencer to learn. A second module
   with only the layer would keep seq as it is, but then there are two to learn. My
   recommendation is to grow seq.

## The user's answers (2026-11-15, evening)

**The looper.**
- **A free first take sets the loop's length, not the tempo.** The tempo can't be inferred
  without a time signature and a bar count. An optional "this is N bars" sets the tempo from it.
- **AUX always records into a ring** (retrospective), and every take is a stretch of the ring:
  a free take (press, press), the last N (one press), or bars under the clock.
  - Keeping a take hands the ring's 64 KB chunks to the loop, so nothing is copied.
  - The ring's length is the longest take: 30 s of stereo is 5.8 MB.
- **With the clock running, it works as a DAW's session (clip) view.** States are clip slots
  and scenes launch them. A recording starts and ends on the bar, so a clip is whole bars.

**Seq, as the user uses it.**
- **Used most:** run, live and dub. Then wipe; erase the least.
- **Never used:** rec (step by step), key and loop. Nothing has been printed from a generator yet.
- **Wanted:** easier editing ("part of the cost of a device with so few controls").

So the next layer should serve live recording first. Per-step probability or ratchets are
edits, and editing is the weak spot. To discuss:
- the timing as played, kept off the grid (a nudge per note, recorded);
- one "chance" knob instead of per-step values;
- seq's `loop` mode, which is a MIDI looper (a free first take sets the length) and pairs with
  the AUX looper;
- a shorter mode list on the well-lit path.

**Settled (the user, 2026-11-15, later).**
- **Timing as played.** Each recorded step keeps how far from its step it was played (±½ step).
  A `quantize` dial, 0-100 %, applies at playback only, so nothing recorded changes. This needs
  the steps out of the packed parameters first (save/load).
- **One `chance` knob** for the whole part: yes.
- **`loop` mode**: worth trying, as the MIDI side of the looper.
- **The mode dial is a pain**: the alternatives are to be discussed (see the reply of that
  evening: a record gesture in place of a mode).

**Recording in place of the mode dial: B (the user agreed, 2026-11-15).**
- **The toggle.** SOURCE held + TAP arms the record toggle. Each press goes play → dub → live →
  play, and the status line says which, loudly.
- **Erase.** While recording, SOURCE held + a key takes that note out as the steps pass.
- **Wipe.** The toggle held down for a whole pass.
- **The take starts at the top of the seq.** The user nearly always records from the top,
  because stopping and starting again loses the phase. So an armed take waits for step 1 and
  shows a countdown (`REC in 3 bars`). Stopped, arming and then starting the transport records
  from the first step, with no stop in between.
- **Hands free.** Two hands are free during the take, since the gesture is only at its start.
  The user plays with both hands at times.
- The dial keeps rec, key and loop for Setup or later; the five used modes need no dial.
