# Screen v2, stage 5 (the ABI: view kinds and a canvas): implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a module says what picture each of its pages wants (a kind the host draws, or its
own canvas); the host stops choosing pictures by module name; the pictures fill the body
(x 6-233, y 46-224: between the side strips, above the band), and the side strips come.

**Architecture:** module ABI 2.3 appends `page_view`, `view` and `draw` to `struct mod_desc`
(`msdk/module.h`). `app/view.h` asks the shown slot's `view()` once a frame and copies the
kind's data into `struct shuttle_view`; `app/screen.h` draws each kind as a piece at the body's
size. A canvas module draws through `struct mod_canvas` (host calls, clipped to the body, a
pixel budget a draw). The host's own pages (MIX, SETUP, MASTER, LIST, SONGS, MOVES, SOURCE) stay
host code at their size until stage 6.

**Tech Stack:** C99 host and SDK; modules in C or C++17 (GCC and the TI compiler); host tests in C.

**Spec:** [2026-12-02-screen-v2-design.md](2026-12-02-screen-v2-design.md), "The ABI: view
kinds plus a canvas" and "Colours by function"; stage 4's rulings in the ledger
(`.superpowers/sdd/2026-12-02-screen-v2-plan/progress.md`): pictures sized to the body here,
the side strips moved here.

## Global Constraints

All of stage 1-4's plan's (worktree, `TMPDIR`, `-j4`, `ALL PASS`, the unit's rules, commits not
pushed, `hako/` untouched), and:
- `MOD_ABI` becomes `0x203u` (2.3); `MOD_ABI_MIN` stays `0x200u`: a 2.0-2.2 module runs, every
  page `MOD_VIEW_NONE`. Fields are appended at the end of `struct mod_desc`, nothing moved.
- Modules give colours only as `enum sc_role` values (no RGB): the canvas's colour argument is
  a role; the header the module sees is `msdk/module.h`'s copy of the roles (`MOD_R_*`, the
  same numbers as `enum sc_role`, checked by a host test).
- The body for kinds and the canvas: x 6-233, y 46-224 (the band 225-240 over its foot as now;
  side strips x 0-4 and 235-239, a pixel's gap each side).
- No name checks left: `grep -n 'name, "seq2"\|name, "euclid"\|name, "lanes"\|"env")' app/` is empty.
- seq (`slot_is_seq`) keeps its host pages and step entry; only its grid's picture becomes the
  STEPS kind, its data from the host's seq reader as today (seq is the host's own sequencer).

## Review Focus

- **A 2.2 module** (no `page_view`) on every stage: the default picture, no crash. Test: a
  desc with `abi = 0x202` and the new fields absent (the struct cut short) draws the keys/OUT.
- **A canvas that runs long or draws outside the body**: clipped, cut at the budget, the next
  frame deferred, the cut corner mark shown. Test in the canvas task.
- **A page change on a kind module while a kind is half drawn** (pieces in parts): no stale
  rows. Test: page from RINGS to NONE midway; the body holds no ring pixels.
- **`view()` returning the same change number**: nothing redrawn (the screen test's
  unchanged-frame check per kind).
- **The busy song**: kind pieces give way like the old (`sc_hurry` still draws knobs first).

---

### Task 5.0: The functional palette everywhere (the owner, 2026-12-02)

Every colour the app draws is a role named by its meaning (`R_FOCUS`, `R_MUTE`, `R_LATCH`,
`R_DUE`, `R_ROUTE`...), never a hue: the hue names (`S_AMBER`, `S_CYAN`, `S_RED`, `S_GREEN`,
`S_BLUE`) and stray RGB (`S_KEY_W`, `S_ROLL_IN`) go; the two themes give every role its colour.
A screen test fails on any hue name or RGB outside the theme table. Roles are appended from
here on (5.1 mirrors them as `MOD_R_*`).

### Task 5.1: ABI 2.3 in the SDK

**Files:** `msdk/module.h` (the enum, structs, fields, `MOD_ABI`), `docs/MODULES.md` (the new
fields), `tests/host/` a module ABI test (or `modcheck`'s), `msdk/module_gcc.c` if it lists fields.

**Interfaces (produces):**
- `enum { MOD_VIEW_NONE, MOD_VIEW_STEPS, MOD_VIEW_RINGS, MOD_VIEW_LANES, MOD_VIEW_ENV, MOD_VIEW_WAVE, MOD_VIEW_METER, MOD_VIEW_TEXT, MOD_VIEW_CANVAS };`
- `struct mod_view` (the builder sizes its union for: STEPS up to 64 steps, a kind byte each and
  the playing one; RINGS 2 rings of steps/pulses/offset/position; LANES 5 rows of the same and a
  note, the lit one; ENV up to 8 points 0-255 and where a held note is (-1 none); WAVE a column
  count, low/high arrays, 2 marks; METER up to 4 of name, level 0-255, role; TEXT up to 6 lines
  and the lit one).
- `struct mod_canvas { int w, h; void (*rect)(const struct mod_canvas *, int x, int y, int w, int h, unsigned role); void (*line)(const struct mod_canvas *, int x0, int y0, int x1, int y1, unsigned role); int (*text)(const struct mod_canvas *, int x, int y, const char *s, unsigned role, unsigned small); const uint8_t *held; unsigned low, nkeys; void *host; };`
- `struct mod_desc` appends `const uint8_t *page_view; int (*view)(void *mem, unsigned page, struct mod_view *out); void (*draw)(void *mem, unsigned page, const struct mod_canvas *c);`
- `#define MOD_R_*` = `enum sc_role`'s values.

- [ ] **Step 1:** Test: `MOD_ABI == 0x203`; `offsetof(struct mod_desc, page_view)` after `chop`;
  each `MOD_R_x == R_x` (host test including both headers); a module built against 2.3 with no
  `page_view` passes `modcheck`.
- [ ] **Step 2:** Run: FAILs (undeclared).
- [ ] **Step 3:** Implement the header and MODULES.md's section.
- [ ] **Step 4:** `run.sh` ALL PASS (every module rebuilt against 2.3).
- [ ] **Step 5:** Commit.

### Task 5.2: The kinds drawn by the host, at the body's size

**Files:** `app/screen.h` (a piece a kind, the body's geometry `SC_PIC_X0 6`, `SC_PIC_X1 234`,
`SC_PIC_Y0 46`, `SC_PIC_Y1 225`), `app/view.h` (call `view()` once a frame for the shown slot's
page when `page_view[page]` is a kind; copy into `struct shuttle_view.kind`), tests.

**Interfaces:** consumes 5.1; produces `v->kind` (`MOD_VIEW_*`), `v->kv` (a `struct mod_view`
copy), `v->kgen` (the change number), drawn by `sc_kind(v)`.

- [ ] **Step 1:** Screen tests, one a kind, each at the body's size (its ink within x 6-233,
  y 46-224, and reaching within 12 px of the body's bottom and sides where the kind fills):
  STEPS 16 steps, the playing one `S_LINE`, an accent `S_AMBER`; RINGS two rings, a pulse
  `S_AMBER` on the outer at its step; LANES 5 rows, the lit one `S_TEXT`; ENV a polyline in
  `S_AMBER` through the points scaled to the room, the held note's dot `S_TEXT`; WAVE columns
  `S_TEXT`, marks `S_AMBER`; METER 2 bars, the role's colour; TEXT 6 lines, the lit one
  `S_TEXT`, others `S_DIM`. Unchanged `kgen`: nothing sent. A 2.2 desc: the default picture.
- [ ] **Step 2:** Run: FAILs.
- [ ] **Step 3:** Implement the kinds (pieces in parts where one would run past 0.4 ms) and the
  view's `view()` call.
- [ ] **Step 4:** Tests, `run.sh` ALL PASS. Commit.

### Task 5.3: The modules on the kinds; the name checks gone

**Files:** `modules/euclid` (RINGS), `modules/lanes` (LANES), `modules/polysaw`,
`modules/wavetable`, `modules/macro` (their `env` pages: ENV), the samplers' wave (WAVE, from
`view_wave` today), seq's grid (STEPS, host data), `app/view.h` and `app/screen.h` (the
`VIEW_EUCLID`, `VIEW_LANES` branches by name, `sc_rings`, `sc_lane_row`, the `"env"` label check,
`sc_grid`'s own drawing replaced by STEPS), tests.

- [ ] **Step 1:** App tests: euclid loaded shows RINGS with its steps/pulses/offsets and the
  position moving as it plays; lanes LANES with the lit row; polysaw's env page ENV with 4
  points; seq STEPS with its playing step; the grep in Global Constraints empty (a test runs it).
- [ ] **Step 2:** Run: FAILs.
- [ ] **Step 3:** Implement each module's `page_view` and `view()`; delete the host branches.
- [ ] **Step 4:** Tests, `run.sh` ALL PASS; `work/host/modcheck` every module. Commit.

### Task 5.4: The canvas; seq2's roll in seq2

**Files:** `app/screen.h` (`struct mod_canvas`'s host calls: clip to the body, a pixel budget a
draw `SC_CANVAS_PX` set from the roll's measured cost, a cut draw's dim corner mark at the body's
top right and the next draw a frame later), `app/view.h` (`view_roll` goes), `modules/seq2`
(its roll drawn by `draw()`: the rising first take, the lit keys, the scale's lanes, bars and
beats, the cursor on the edit page, as `sc_roll` today), the cost line (the draw's time on the
module's cost), tests.

- [ ] **Step 1:** Tests: a test canvas module drawing past the body's edges leaves nothing
  outside x 6-233, y 46-224; one drawing more than the budget stops at it, shows the cut mark,
  and isn't drawn the next frame; `draw()` not called when `view()` returns the same number;
  seq2's roll tests (today's `roll_*` checks in `screen_test.c`) move to the module through
  the canvas and still pass (a held key lit, a first take's note rising, the playhead).
- [ ] **Step 2:** Run: FAILs.
- [ ] **Step 3:** Implement; delete `sc_roll`, `view_roll`, `VIEW_ROLL`'s fields.
- [ ] **Step 4:** Tests, `run.sh` ALL PASS; a RAM-run on the unit with seq2 when it is on
  (the canvas's cost measured: `SC_CANVAS_PX` set from it). Commit.

### Task 5.5: The side strips; captures; the round

**Files:** `app/screen.h` (the master strip: x 0-4, a stereo pair of 2 px bars and a 1 px gap,
green, amber over -6 dB, red over -1 dB, a held peak tick, `M` (5x8) at its top; the CPU strip:
x 235-239, 5 px on the load colour, blocks of 3 px and a 1 px gap in the fill colour (green;
`R_LOAD_NEAR` from 65 %), ticks at 50 and 75 %, a line at the peak, `%` at its top, redrawing
only the blocks between the old level and the new; both 53-353 ms like the meters), the top
bar's CPU line removed, `app/main.c` (a stereo master peak if only a mono one exists), tests,
`tools/lab_screen.py` (a busy song's state), `docs/MANUAL.md`'s screen lines for the strips.

- [ ] **Step 1:** Screen tests: master 0.97 draws `S_RED` near its top, 0.5 only green; CPU 70
  draws `R_LOAD_NEAR`, 40 the fill, a gap row between blocks is the strip's ground; CPU 40 to 42
  writes fewer pixels than a whole strip; no CPU line in the top bar; the strips not drawn in
  track scope (TRACKS' columns are full width).
- [ ] **Step 2:** Run: FAILs.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Tests, `run.sh` ALL PASS. Captures `screen-v2-s5` (host, or the unit when on)
  with euclid, lanes, an env page, seq, seq2 and a busy song; round `screen-v2-stage5` against
  `screen-v2-s4`. Commit.
- [ ] **Step 5: Owner's verdict.** On acceptance: install (unit on); plan stage 6.
