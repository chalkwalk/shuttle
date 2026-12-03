# SELECT: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the first encoder (SELECT) pages a stage that holds a module; a held stage + SELECT
chooses that stage's module, and letting go loads it.

**Architecture:** `msdk/ui.h` turns events into actions. A held stage + SELECT becomes
`UI_HOLD_SELECT` (was `UI_PAGE`). The release of a stage held for SELECT becomes a new
`UI_HOLD_UP`, and a held stage + OK stays `UI_BYPASS`. `app/actions.h` decides on those: one
app-side flag, `hold_pick` (the stage whose list a hold opened, -1 none), tells a hold's OK from
a bypass and its release from nothing. `UI_TYPE` pages when the focused stage holds a module and
the page gives SELECT no job of its own.

**Tech Stack:** C99; host tests (`tests/host/ui_test.c`, `shuttle_test.c`); the unit's Python
helpers (`tools/perform.py`).

**Spec:** [2026-12-02-select-design.md](2026-12-02-select-design.md) (approved 2026-12-02).

## Global Constraints

As screen v2's plans (worktree, `TMPDIR`, `-j4`, `ALL PASS`, commits not pushed, `hako/` untouched,
the unit's rules), and:
- SELECT's order (the spec): the over-budget question; a page's own job (list line, songs, the
  master EQ's low, the SET face's T1 level); an empty stage opens the module list (OK loads);
  otherwise it pages, both ways, stopping at the ends.
- A held stage + SELECT chooses a module only where the stage takes modules (a track's SOURCE,
  MFX, VOICE, INSERT; the set's SEND A and SEND B). Elsewhere (a track's MIX; the set's SONG,
  INSERT, MIX) it pages, as today.
- "Has a module": `slots[s].file >= 0` or `slot_is_seq(s)`. For MFX, "empty" means `mfx_list()`
  gives no effect at all.

## Review Focus

- **Letting go after NO while holding:** nothing loads, and NO doesn't wipe a recording take.
- **Holding a stage, turning SELECT, and letting go on the module already loaded:** nothing loads,
  and no swap is recorded for BACK.
- **The over-budget question on letting go:** asked, the list closed. OK or NO then answers it as now.
- **Holding a stage that isn't focused:** the focus moves to it at the first turn, and the load
  goes into that stage, not the stage focused before.
- **Holding, paging MIX with SELECT, then pressing OK:** a bypass as today (no list was open).

---

### Task 1: The actions (`msdk/ui.h`)

**Files:** `msdk/ui.h`, `tests/host/ui_test.c`.

**Interfaces (produces):** `UI_HOLD_SELECT` replaces `UI_PAGE` (same place in the enum).
`UI_HOLD_UP`, appended, has `a->stage` set to the stage let go. `ui.stage_selected` is set when
SELECT turns while a stage is held, and cleared at the release. The help table's row says "that
stage's module (let go: load)".

- [ ] **Step 1: Tests in `ui_test.c`:**
  - Stage 4 held + SELECT +1 gives `UI_HOLD_SELECT` with stage 3 and delta 1, and -1 gives delta -1.
  - Letting go of stage 4 then gives `UI_HOLD_UP` with stage 3 (not `UI_STAGE`).
  - Stage 4 held + encoder 1 turned, then let go: no action (as today).
  - Stage 4 tapped: `UI_STAGE`.
- [ ] **Step 2:** Run. Expected: FAIL (`UI_HOLD_SELECT` undeclared).
- [ ] **Step 3:** Implement, renaming `UI_PAGE` in `app/actions.h` (behaviour unchanged here).
- [ ] **Step 4:** `run.sh` ALL PASS. Commit.

### Task 2: SELECT pages; a held stage chooses; letting go loads (`app/actions.h`)

**Files:** `app/actions.h` (`UI_TYPE`, `UI_HOLD_SELECT`, `UI_HOLD_UP`, `UI_BYPASS`, `UI_WIPE`,
the pending guard), `app/main.c` if `browse` needs the stage, `tests/host/shuttle_test.c`
(`load_named` holds the focused stage and presses OK; new tests).

**Interfaces:** `static int hold_pick = -1;` in actions.h; `static int stage_takes_modules(unsigned st)`;
`static int stage_has_module(unsigned st)`; `static void page_stage(unsigned st, int d)` (the old
`UI_PAGE` body, for both actions).

- [ ] **Step 1: App tests (in `shuttle_test.c`):**
  - **VOICE loaded:** SELECT +1 moves VOICE's page from 0 to 1, and -1 back to 0. Nothing is
    pending and the module is unchanged.
  - **VOICE empty:** SELECT shows a pending module, and OK loads it.
  - **Held VOICE:** SELECT +1 makes a module pending; letting go loads it, and BACK gives the old
    one back.
  - **Held VOICE, turned and turned back to the loaded module:** letting go loads nothing.
  - **Held VOICE, NO pressed:** letting go loads nothing; while recording, the take isn't wiped.
  - **Held VOICE, OK pressed:** loads at once. SELECT again makes the next module pending, and
    letting go loads that one.
  - **Held SOURCE while VOICE is focused:** the focus is SOURCE at the first turn, and the load
    goes into SOURCE.
  - **Held MIX, SELECT:** MIX's pages; then OK is a bypass as today.
  - **MFX with one effect:** SELECT pages through to its empty slot page and back, with nothing
    pending. Held MFX + SELECT on the empty page adds an effect.
  - **On a list page:** SELECT still moves the line.
  - **Set's SEND A loaded:** SELECT pages, and a held SEND A + SELECT chooses its module.
  - The existing tests pass, with `load_named` holding the stage.
- [ ] **Step 2:** Run. Expected: FAILs.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `run.sh` ALL PASS. Commit.

### Task 3: The words: SELECT, the hints, the overlay, the documents

**Files:**
- `app/screen.h`, `app/view.h`, `app/actions.h`, `app/main.c`, `msdk/ui.h`: every TYPE the user
  reads becomes SELECT. Hints: a loaded stage says `hold VOICE + SELECT: another module` (the
  focused stage named); MFX's empty page says `hold MFX + SELECT: add an effect`.
- `tools/overlay.py`: the label and the reference card's rows; the PDFs and SVGs regenerated.
- `docs/ux/PLAN.md`: D34, with D25 marked superseded.
- `docs/CUJ.md`: B9.
- `docs/MANUAL.md`, `README.md`'s grammar.
- Tests that read those words.

- [ ] **Step 1: Tests:**
  - A grep test: no user-facing `"...TYPE..."` string left in `app/` or `msdk/ui.h`.
  - Screen test: the loaded stage's hint names the stage.
  - App test: MFX's empty page shows its line.
- [ ] **Step 2:** FAILs. **Step 3:** Implement. **Step 4:** `run.sh` ALL PASS. Commit.

### Task 4: The unit

**Files:** `tools/perform.py` (`load()` holds the stage button while it turns, then presses OK
and lets go), the unit tests that turn TYPE to choose.

- [ ] `run.sh` ALL PASS three times in a row.
- [ ] RAM-run on the unit. Check by hand over lab:
  - paging VOICE with SELECT;
  - hold VOICE + SELECT, let go: loads;
  - NO while holding: nothing loads;
  - OK while holding: loads, the list stays open;
  - MFX's empty page.
- [ ] `tools/lab_screen.py` and `tools/lab_menus.py` still run.
- [ ] Install. Commit. Report to the owner.
