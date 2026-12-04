<!-- SPDX-License-Identifier: MIT -->
# Modules in states: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use `- [ ]`.

**Goal:** a track's state keeps which module each stage holds; launching it switches the module
at once, with nothing hung and no memory leaked.

**Architecture:** `struct scene_set` gains `file[NSLOTS]`. A per-track park table keeps the pool
memory made for each (slot, module), reused and re-created in place at a switch (`slot_switch`,
built on `swap_slot`'s note handling). Songs write only the states' differing modules (`m`, `y`
lines), so songs made so far are unchanged.

**Tech stack:** C99 (app/), the host test `tests/host/shuttle_test.c` (`make test`), the unit
suite (`tests/unit/`).

**Spec:** docs/design/2026-12-04-modules-in-states-design.md

## Global constraints

- C99, no heap on the unit; comments say why in short plain sentences; SPDX in new files.
- Nothing in hako/. Host suite `HOST_TEST_SKIP=webkeys make -j4 test` (webkeys fails on main
  already); `export TMPDIR=$PWD/work/tmp`; -j4.
- Old songs load and save byte-for-byte as before (the demos are the check: save each, diff).
- A switch never calls `load_all` while there is room, and never leaves a note on.

## Review focus

1. A switch while notes are held on a mono engine with several instances (voices > 1): every
   instance parked and re-made, the notes moved.
2. A state whose module is missing from the disk (`missing`): the switch keeps the slot's
   missing name and values, and the save writes them back.
3. The send slots (S_FX2 on T1/T2) are the set's, not a state's: never switched by a state.
4. A switch during a glide or a hand morph, and BACK right after a switch by a launch.
5. The deck behind (cueing): its parked memory is made in its own pool pieces, and a cut never
   loads.

---

### Task 1: A state keeps its modules; a recall switches them

**Files:** app/main.c (`struct scene_set`, `scene_take`, `scene_recall_from`, a new
`slot_switch` beside `swap_slot`, the park table in `struct track`), tests/host/shuttle_test.c.

**Interfaces:**
- `scene_set.file[NSLOTS]` (int16_t; -2 unset = the live module, -1 empty, else a files[] index).
- `static int slot_switch(unsigned s, int file)`: the slot to that module, its memory from the
  park table or the pool; 1 done, 0 no room (the live module kept, status `no module room`).
- `struct park { int16_t file; uint8_t ninst; void *mem[VOICES_MAX]; uint32_t size; uint32_t used; }`,
  `trk->park_[NSLOTS][NPARK]`, NPARK 4.

- [ ] Write the tests:
  - T1 wavetable in state 0, fm in state 1 (a hand swap, then KEEP into 1): recall 0 →
    wavetable, recall 1 → fm, values each its own.
  - A chord held across the switch keeps sounding (`sound_vel`).
  - 200 switches leave `mod_pool_mark()` where it was after the first two.
  - A send slot is never switched.
- [ ] Run them: they fail (no switch).
- [ ] Implement the data, `scene_take`, the switch in the recall, and the park table; the hand swap
  stops clearing other states' values (now theirs).
- [ ] The tests pass; the suite passes.
- [ ] Commit: "States keep their modules: a recall switches them (parked, made in place)".

### Task 2: Songs keep them

**Files:** app/songs.h, app/songload.h, tests/host/shuttle_test.c (or a new song test).

- [ ] Tests: a song with two states of different VOICEs saves `m j 1 fm a|b|...` and loads back
  to the same; the demos saved again are byte-for-byte the same; a module missing from the disk
  in a state keeps its name and values through a save.
- [ ] Implement `m`/`y` writing (only where the state's file differs from the live one) and reading;
  at the end of a track's load, unset states take the live file.
- [ ] The tests pass; the suite passes. Commit: "Songs: a state's own modules (m, y lines)".

### Task 3: By hand, KEEP, BACK, glides

**Files:** app/main.c (the hand swap, `bk_slot`/BACK, `morph_apply`, `hand_apply`).

- [ ] Tests: a hand swap changes only the live slot (`*`), the other states keep theirs; KEEP
  stores it; BACK after the swap restores the slot; a glide between states with different
  modules switches at the half (not before), the hand morph likewise.
- [ ] Implement; the tests pass; the suite passes. Commit: "Modules in states: by hand, KEEP, BACK, glides".

### Task 4: Cueing and the estimate

**Files:** app/modfiles.h (`load_all_deck`, pieces), app/build.h, app/cost.h.

- [ ] Tests: a song cued behind has its states' modules parked (a cut then switches without
  growing the pool); the estimate counts the dearest state's engine.
- [ ] Implement extra pieces after LOAD_PIECES for the parked modules; `cost_track` takes the max
  over the states' engines.
- [ ] The tests pass; the suite passes. Commit: "Modules in states: cued behind, counted at the dearest".

### Task 5: On the unit, and the documents

- [ ] RAM-run; a scenario `tests/unit/state_modules.py`: T1 wavetable in state 1, fm in state 2, a
  chord held by `hold`, playing; launching each state switches the sound with no gap under -50
  dBFS in the chord (listen on inputs 1-2 only).
- [ ] MANUAL ("A module is the track's" rewritten), DESIGN, ROADMAP (item done), JOURNAL, HANDOFF.
- [ ] Commit: "Modules in states: on the unit; docs".
