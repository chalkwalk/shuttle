<!-- SPDX-License-Identifier: MIT -->
# Modules in states (design, 2026-12-04)

Written in an autonomous period from the ROADMAP item the owner and I settled on 2026-12-03
(e42f5c2). That item's points are the owner's. Everything marked **(my call)** is mine, listed
for the owner to confirm in `.autonomy/PLAN.md`.

## Why

Play testing Narrow Spiral (2026-12-03), the owner changed a track's VOICE and then switched
scenes, and expected the instrument to switch with the scene. It didn't, by design: a module
belongs to the track, and a state keeps only its settings (MANUAL, "A module is the track's").
The owner wants a state to keep *which* module each stage holds, so a scene can change a
track's sound (or its source, its effects) at once. That way a song can be one sound in the verse
and another in the chorus on the same track, without spending a second track.

## Goals, non-goals, anti-goals

- **Goals** (the owner's, from the ROADMAP item):
  - A state keeps the module in each stage. Launching a state or a scene that holds another
    module switches to it **at once**: no load gap, nothing hung.
  - Every module the song uses stays loaded. The code is held once a file; a parked instance
    costs memory, not CPU. The ceiling is the song's module room, not a count of modules.
  - A swap by hand changes only the state you are in, until KEEP.
  - At a switch, held notes move to the new module, and a parked effect comes back without its
    old tail.
  - A glide between two modules switches at the half.
  - ~~The estimate counts each track's dearest state.~~ Dropped (the owner, 2026-12-04: it told
    little; the estimate counts the modules playing).
  - Cueing a song loads all of its modules behind.
- **Non-goals**: parameter locks (the owner rejects them); morphing *between* two modules'
  sounds; more than one module a stage at once.
- **Anti-goals**:
  - a switch that clicks, gaps or leaves a note hanging;
  - a song that loads differently once it is saved;
  - memory that leaks with each switch until a full reload drops the sound (today's pool is a
    bump allocator, so it would);
  - an old song that changes when it loads.

## How it works today (what this changes)

- `struct slot` (app/main.c) is the live module: `file`, `desc`, `mem`, `value[]`. For VOICE, a
  mono engine also has `vmem[]`/`ninst` instances on the track.
- `struct scene_set` (a state) keeps `nv[s]` and `v[s][]` for each slot: values only.
- Instances come from one pool (msdk/modload.h), filled from the bottom; `mod_pool_reset` empties
  it at `load_all`. A swap (`swap_slot` → `load_slot`) takes new memory and never gives the old
  back. When the pool is full, `load_all` reloads everything with the sound stopped.
- A swap by hand (main.c, near `bk_slot`) clears every state's values for that slot (`nv[s] = 0`),
  because the values belonged to the old module.
- Songs: `<slot> <name> <values>` (the live module), `n`/`z` (its names, its block), and per state
  `C j bypass mix...` and `c j slot values`.

## Approaches

1. **Park instances, recreate in place (chosen).** Each track keeps a small table of parked
   instances: for each slot, a module file and the memory made for it (its voices too, for a
   VOICE). A switch parks the live instance's memory and takes the parked one for the new module,
   or makes one if there is none. The taken memory is **re-created in place** (`mod_create_in`:
   zeroed, `create`), then given the state's values and its block. Re-creating is what clears a
   parked effect's tail. It is as quick as a load without the allocation, and `load_fits` already
   says whether it fits before the next block (otherwise the two-block fade). Memory is taken once
   per (track, slot, module) and reused, so nothing leaks.
2. **Load at every switch** (`swap_slot` from the recall). Simplest, but it takes new pool memory
   at every switch: a set left running fills the pool, and the full reload that follows stops the
   sound in the middle of a performance. Rejected (anti-goal).
3. **Keep parked instances running, untouched, and switch pointers.** The truest "instant", with
   tails kept. But a parked module would have to run (costing CPU) or freeze mid-tail and play the
   stale tail on its return; the owner said a parked effect's tail is cleared. Not worth the cost.
   Rejected.

**(my call)** Approach 1. If a module's re-create in place is ever too slow (load_fits fails
often), we measure first, then keep its instance warm.

## The design

**A state keeps its modules.** `struct scene_set` gains `int16_t file[NSLOTS]`: the module file
each slot holds in that state (-1: empty). `scene_take` records the live slots' files.
`scene_recall_from` first switches every slot whose file differs (`slot_switch`), then sets the
values as today. Any slot the state didn't record (an old song, or a state from before) has
"`file` unset" (-2), which means the live module, so old songs behave as they did.

**`slot_switch(s, file)`.** It runs the notes as `swap_slot` does today: held keys end, the
outstanding notes of a MIDI stage end downstream, then are played again into the new module (the
VOICE's sounding notes, the keys, the per-stage `emit_` feed). The steps:
1. park the live instance (its file, mem, and for VOICE `vmem[]`/`ninst`);
2. unpark one for `file` if this track and slot have one, else take new pool memory;
3. create it in place;
4. set the state's values and block;
5. replay the notes.

A VOICE switch also moves sample sources as the hand swap does (`smp_park`). An empty target
(-1) parks the live module and leaves the slot empty.

**The park table: per track, per slot, 5 entries** (`NPARK`; 4 at first, my call). The panel
reaches five states, so a stage holds at most five modules in states and one more by hand: one
plays, five wait. The limit can't be reached from the panel, so it is never shown (the owner,
2026-12-04). (States 6 and 7, from older songs, could pass it: the oldest entry is then reused,
and its module made anew at its switch.) A full pool says `no module room` and keeps the live
module (no reload, no silence). Memory is reclaimed only at `load_all` (a song load), as today.

**A swap by hand** changes only the live slot, the track becomes `changed` (`*`), and the states
are left alone. Their values for other modules stay theirs. KEEP stores the new module into the
state. Launching another state brings that state's module back. **(my call)** This replaces
today's "every state's values for the old module cleared". BACK of a swap still works as today:
it gives back the slot, its states' values and its lanes. The lanes: a state's knob moves are
kept per state already. A lane on a parameter of a module that isn't there is skipped.

**A glide** (MIX glide, the hand morph): a slot whose module differs switches at the half (as a
stepped value does). Values of a slot whose module changes don't interpolate; they are set
after the switch.

**A song** writes, for each state, only the slots whose module differs from the live one:
`m j slot name` (`-`: none), then that state's `c j slot values` (for that module) and, if its
parked module has a block of its own, `y j slot hex` (as a `z` line's; the block is the module's in
that slot, kept in the park, not each state's: as today's one block a slot). (`N` and `Z` were
taken: `N` is the song's name.) **(built)** After that `c` line, `o j slot a|b|...`: the names of
the state's own module's values, so they load by name in a module changed since, as the live
module's do by its `n` line (2026-12-05). Those values are trimmed by their own module's defaults,
and the `n` line's names never move them. **(my call)** Writing only the differences
keeps every song made so far byte-for-byte the same on save, with no format version.
Loading: an `m` line sets that state's file. Every other slot of every state takes the live
module's file at the end of the load.

**Cueing.** `load_all` / the builder's pieces make the live modules, then one more piece for each
state slot whose module differs: memory allocated and created, parked. A song that doesn't fit
loads what fits. The states that need more say `no module room` when launched (as today's load
failure does).

**The estimate** (`cost.h`): the modules playing, as before. (Built first as the dearest of each
track's states; the owner dropped it on 2026-12-04: summed per stage it told little, and the song
is heard as it is made.)

**The screen.** No new field: the chain row shows the live modules, so a switch is seen there.
**(my call)** The song page's room line (the ROADMAP's "shown on the song page") is left for
after play testing.

## Tests (the host's, tests/host/shuttle_test.c)

- Two states, VOICE wavetable / fm: a recall switches the module; `scene_take` and a save/load
  round trip keep both; old songs (no `m` lines) load as before.
- A held chord moves across a VOICE switch (sounding notes replayed), and across a SOURCE switch
  with `hold` (the per-stage feed).
- 1000 switches back and forth don't grow the pool past the first two (no leak), and never call
  `load_all`.
- A swap by hand leaves the other states' modules and values alone; KEEP stores it; BACK restores.
- A glide switches at the half.
- A cue (deck behind) makes the parked instances; a cut switches without a load.

## Left to the builder

The exact park table layout; where the extra load pieces sit in the builder's order; the words of
`no module room`.
