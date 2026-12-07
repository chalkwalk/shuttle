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
