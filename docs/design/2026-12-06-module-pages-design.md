<!-- SPDX-License-Identifier: MIT -->
# Module pages: tables walked by SELECT, one order a stage

The owner, 2026-12-06: paging through fm's 20 matrix cells one at a time is not convenient; a row
of four values maps onto the four encoders (not two values with sustain "thrown in for luck"); an
envelope wants its picture beside the table; some modules' pages are in a random order, so you
page back and forth; the page tabs may be one tab a group with a number for the row. And: one
order of pages per stage. "Implement, I'll try later": built from this note without a round.

## What changes

1. **Tables** (module ABI 2.4). A module names groups of its pages as tables (`mod_desc.ntables`,
   `tables`: `struct mod_table` with its first page, its rows, a name and four column names). Each
   row is an ordinary page of four knobs, so SELECT walks the rows as it walks any pages, straight
   on into the next page or table. While a row is shown Shuttle draws the whole table in the body,
   the row being turned lit, rows named by `page_names`.
2. **The page row**: a table is one tab, its name with the row's number while you are in it
   (`env 2`). So a module with three tables of four rows still shows five or six tabs.
3. **A picture over a table**: a row page whose `page_view` asks for a picture (fm's envelopes:
   ENV) gets it in the body's top part, the table under it. The module's `view()` gives the row's
   picture (its operator's envelope).
4. **One order a stage**, empty pages skipped, small neighbours merged where four knobs hold both
   (a page of one knob is the thing to avoid):
   - SOURCE: play, key, pattern (steps, rhythm, tables), feel (gate, velocity, accent, chance),
     time (rate, step length, length).
   - MIDI FX: play, key, feel, time.
   - VOICE: play, key (drones), source (osc, model, bank, operators), tone (filter, shape, body,
     matrix), env (amp first, then the mod envelopes), motion (LFO, scan, vibrato), voice (voices,
     glide, spread, tune, volume).
   - INSERT and the sends (effects): play, shape (character, mode), time (sync, rate, predelay).
   - MIX is Shuttle's own and unchanged.
   Page 1 is `play` everywhere: the module's four most playable knobs (PRINCIPLES' page 1 rule).
   A page's name means one thing in every module.

## fm (and fm2)

play (depth, time, velocity, volume) · ops (a row an operator: ratio, fine, detune, level) ·
matrix (a row an operator's input: from op 1-4; the diagonal is feedback) · env (a row an operator:
attack, decay, sustain, release, its envelope drawn over the table) · voice (spread, glide). The
matrix's `out` row is gone: an operator's output is its level on ops (the owner). Sustain moves from
the matrix to env.

## The other tables

- wavedrum: kit, then its four aspects as tables of eight rows, a drum a row, four values each
  (the fifteen a drum, re-sorted into four of four).
- lanes: a row a lane: rhythm (steps, beats, offset, chance) and notes (note, velocity, and the rest).
- weather: its three elements as a table, a row an element.

## Calls made here (the owner to check when trying it)

- fm's env "all" row is dropped: `time` on play already scales every envelope.
- Pick pages (2.1) stay in the ABI and Shuttle for now, unused by our modules; removing them is a
  later cleanup once tables are tried.
- The tab's suffix is the row's number, not its name (`wave 3`, not `wave snare`): it fits.
- No acceleration for SELECT over long tables yet (seq's own pages are Shuttle's, not a table).
- Names kept where no shared name fits: drums' `kick+sn` and `tom+hat`, accent's `centre`, chord's
  `voicing`, melody's `chords` and `range`, and sampler's `slice` (not `source`, which is Shuttle's
  own SOURCE page there).
- resonator's `time` page holds one knob (chord len): its `key` page is full, so there is nowhere to
  merge it. It is the only page of one knob left.
- No pair of short pages fits on four knobs together, so nothing is merged yet. The pages of two
  knobs (chorus, filter and tape `shape`, drone `motion`, scale `key`, turing and metric `time`,
  melody `feel`, wavetable `source`) each sit beside a page that is already full or nearly so.
- seq's pages are Shuttle's own (SEQ_PAGES), not a module map, and are unchanged.
- The gated poly engines (chiptune, fold, pd, speech, terrain) put the amp envelope on `env` and the
  mod envelopes' amounts on `motion`; the ungated ones (macro, mallet, pluck) have one `env`.
- fm's ops column for the level keeps its parameter's name, `out`.

## Every module's pages (as built, 2026-12-06)

fm, fm2, wavedrum and lanes are above; seq is Shuttle's.

- accent (midi): **play** (amount, metre, phrase, human) · **feel** (runs, hands, chord, swell) · **centre** (keep, base, range, bars)
- acid (voice): **play** (cutoff, reso, env mod, decay) · **tone** (wave, drive, accent, slide) · **voice** (tune, volume)
- arp (midi): **play** (mode, steps, octaves, gate)
- blow (voice): **play** (model, breath, tone, noise) · **motion** (vibrato, expr, scoop, glide)
- chiptune (voice): **play** (chord, arp, pulse, decay) · **env** (attack, sustain, colour) · **motion** (e.pitch, e.arp, e.pulse) · **voice** (bass, voices, glide)
- chord (midi): **play** (mode, shape, root, bright) · **voicing** (notes, inversion, spread, strum)
- chorus (fx): **play** (rate, depth, feedback, mix) · **shape** (mode, sync)
- delay (fx): **play** (time, feedback, tone, mix) · **time** (beat, hold, warp, mode)
- drive (fx): **play** (drive, cutoff, reso, mix) · **shape** (type, bits, rate)
- drone (voice): **play** (tone, motion, choir, breath) · **key** (root, octave, degree, chart) · **tone** (spread, air, vowel, stack) · **motion** (chord len, swell)
- drums (voice): **play** (kick decay, snappy, hat decay, kick tune) · **kick+sn** (kick tone, punch, snare tune, snare decay) · **tom+hat** (tom tune, hat tune, hat tone, volume)
- euclid (midi): **play** (mode, octaves, pat steps, pat beats) · **pattern** (pat offset, rhy steps, rhy beats, rhy offset) · **time** (rate, gate, notes, order)
- filter (fx): **play** (cutoff, reso, drive, type) · **shape** (follow, speed)
- fire (voice): **play** (crackle, pops, roar, low cut) · **tone** (high cut, width, swell)
- fold (voice): **play** (curve, fold, lean, decay) · **env** (attack, sustain, colour) · **motion** (e.pitch, e.fold, e.lean) · **voice** (fold2, voices, glide)
- gm (voice): **play** (program, volume)
- grains (fx): **play** (position, size, pitch, density) · **shape** (spread, texture, stereo, feedback) · **time** (freeze, mix, sync, pitches)
- hold (midi): **play** (freeze, pass, restart)
- macro (voice): **play** (model, harmonics, timbre, morph) · **env** (decay, lpg colour, fm env, timbre env) · **voice** (morph env, aux, volume)
- mallet (voice): **play** (body, hard, ring, bow) · **env** (e.time, e.pitch, e.hard, e.ring) · **voice** (voices, glide, swell)
- melody (midi): **play** (mode, density, step len, contour) · **key** (root, scale, bright, variant) · **chords** (chords, chord len, notes, hits) · **range** (centre, range, smooth, phrase) · **feel** (gate, velocity)
- metric (midi): **play** (meter, unit, density, musical) · **feel** (accent, velocity, centre) · **time** (select, loop)
- modal (voice): **play** (structure, brightness, damping, position) · **voice** (exciter, bow, voices, volume)
- organism (voice): **play** (cross, self, hyper, rate) · **key** (root, octave, pairs, swell) · **tone** (beat, motion, grit, mode)
- pd (voice): **play** (ratio, depth, width, decay) · **env** (attack, sustain, colour) · **motion** (e.pitch, e.depth, e.width) · **voice** (free, voices, glide)
- pluck (voice): **play** (bridge, pick, ring, e.time) · **env** (e.pitch, e.pick, e.ring) · **voice** (voices, glide)
- polysaw (voice): **play** (cutoff, reso, env amt, width) · **source** (wave, spread, volume) · **env** (attack, decay, sustain, release)
- rain (voice): **play** (amount, drops, water, low cut) · **tone** (high cut, width, swell)
- resonator (fx): **play** (decay, tone, chord, mix) · **key** (root, octave, degree, chart) · **time** (chord len)
- reverb (fx): **play** (time, damping, shimmer, mix) · **shape** (diffusion, drive, freeze, predelay)
- sampler (voice): **play** (mode, slice, level, speed) · **slice** (start, end, reverse, loop) · **env** (attack, decay, gate, choke) · **voice** (root, fine, tune, beats)
- scale (midi): **play** (mode, root, scale, bright) · **key** (modifier, shift)
- seq2 (midi): **play** (length, quantize, zoom, octaves) · **pattern** (at, key, note len, note vel)
- speech (voice): **play** (bank, tract, word, decay) · **env** (attack, sustain, colour) · **motion** (prosody, e.tract, speed) · **voice** (buzz, voices, glide)
- surf (voice): **play** (waves, sea, foam, low cut) · **tone** (high cut, width, swell)
- tape (fx): **play** (wow, flutter, sat, tone) · **shape** (hiss, mix)
- terrain (voice): **play** (surface, orbit, shift, decay) · **env** (attack, sustain, colour) · **motion** (e.pitch, e.orbit, e.shift) · **voice** (height, voices, glide)
- tremolo (fx): **play** (rate, depth)
- turing (midi): **play** (mode, length, change, range) · **feel** (density, accent, gate) · **time** (rate, stopped)
- vary (midi): **play** (chance, skip, repeat, hits) · **feel** (octave, soften, rate, loop)
- wavetable (voice): **play** (position, scan env, cutoff, reso) · **source** (bank, sub) · **env** (attack, decay, sustain, release) · **motion** (scan lfo, lfo rate, lfo sync, scan dec) · **voice** (volume, spread, glide)
- weather (voice): **play** (wind, rain, surf, fire) · **wind** (strength, gusts, whistle, rumble) · **rain** (amount, drops, water) · **surf** (waves, sea, foam) · **fire** (crackle, pops, roar) · **tone** (low cut, high cut, width, swell)
- wind (voice): **play** (strength, gusts, whistle, tone) · **voice** (rumble, width, swell)
