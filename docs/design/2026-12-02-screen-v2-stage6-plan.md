# Screen v2, stage 6 (the host's menus made uniform): implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** each kind of host menu has one look and one behaviour. Four lists become one list piece;
the picker may become that list (the owner's Q3); there is one hint line. The table and the knob
page are already one each.

**Architecture:** a list piece `sc_list(v)` in `app/screen.h` draws any list from a
`struct sc_list` that `app/view.h` fills: rows, lit row, detail, encoder numbers, letter index,
scroll. VIEW_SETUP, VIEW_SONGS, VIEW_LIST and VIEW_SOURCE (and the picker, if Q3) set it instead of
drawing their own rows in `sc_body`. It is drawn a row a call, as the pieces are, with the rows'
signature so that moving the lit line redraws two rows.

**Tech Stack:** C99 host; host tests in C; `tools/lab_menus.py` for the captures.

**Spec:** [2026-12-02-screen-v2-design.md](2026-12-02-screen-v2-design.md), "Making the host's
pages uniform"; the audit [2026-12-02-screen-v2-menus-audit.md](2026-12-02-screen-v2-menus-audit.md)
and the owner's answers to its Q1-Q5 (in the audit's last section: no letter index, a thumb always shown;
the picker as a list with its full descriptions under it).

## Global Constraints

All of stage 5's plan's (worktree, `TMPDIR`, `-j4`, `ALL PASS`, the unit's rules, commits not
pushed, `hako/` untouched, the functional palette: roles only), and:
- The list's geometry: rows 15 px from y 54, 10 rows above the hint line (y 209); text from x 16
  (x 7 the encoder numbers), detail right-justified to x 229, the thumb at x 231-232 on a 1 px track,
  always drawn (the full height when the list fits). Nothing at x 0-5 or 234-239 (the side strips).
- Roles: the lit row's chip `R_CELL`, its text `R_TEXT`; other rows `R_DIM`; encoder lines
  `R_TEXT`; the hint `R_MUTED`; the track `R_LINE`, the thumb `R_MUTED`.
- Behaviour, every list: TYPE moves the line, and the window keeps two rows of context above and
  below the lit line where it can. OK, NO and BACK do what they did on each page (no gesture
  changes beyond the picker's, Q3).
- Each list's lab rows (`tools/lab.py` text) keep their words. The unit's tests read them.

## Review Focus

- **A list shorter than the window** (MIX's list of 6 on the set; 2 sources): the thumb the track's
  full height, no empty rows drawn lit.
- **A list longer than 255 items or a name wider than the row:** cut at the detail, never drawn
  over it or past x 233.
- **The lit line moving by one:** two rows redrawn, not the list (the writes counted).
- **A page change mid-list** (rows drawn in parts): no stale rows, as the kinds' test.
- **A busy song:** the list gives way like the other pieces (`sc_hurry` draws the knobs first).

---

### Task 6.0: The audit (done 2026-12-02, commit with this plan)

`tools/lab_menus.py` (captures), `docs/design/2026-12-02-screen-v2-menus-audit.md`, blindweb browse
set `shuttle-screen-v2-menus`. The owner answers Q1-Q5.

### Task 6.1: The list piece

**Files:** `app/screen.h` (`struct sc_list` in `shuttle_view`, `sc_list`, a piece number and
signature slot), tests in `tests/host/screen_test.c`.

**Interfaces (produces):**
- `struct sc_list { unsigned n, lit, rows; const char *(*row)(const struct shuttle_view *, unsigned i, const char **detail); uint8_t nums; const char *hint; };`
  where `nums` means lines `lit..lit+3` are numbered 1-4 and `R_TEXT`, and `rows` is the window
  (10; the picker's 5).
- `v->lst` (a `struct sc_list`), drawn when `v->lst.row` is set; `sc_list_first(n, lit, rows)`
  gives the window's first row.

- [ ] **Step 1: Tests**:
  - 30 rows with lit 0: rows 0-9 drawn and row 0 on the chip.
  - Lit 15: the window is rows 13-22.
  - The detail ends at x 229.
  - No ink at x 0-5 or 234-239.
  - The thumb: with 30 rows a third of the track, at its top for lit 0 and its foot for lit 29;
    with 6 rows the track's full height.
  - With `nums`, the digits 1-4 at x 7 on lit..lit+3.
  - Lit moving 15 to 16 writes at most two rows' pixels.
  - A long name is cut before its detail.
  - Unchanged: nothing sent.
- [ ] **Step 2:** Run. Expected: FAILs (undeclared).
- [ ] **Step 3:** Implement `sc_list`, a row a call.
- [ ] **Step 4:** Both screen builds PASS. Commit.

### Task 6.2: The four lists on it

**Files:** `app/view.h` (each view's `lst`: SETUP's page names, SONGS' rows, the MIX list with
`nums`, SOURCE's rows), `app/screen.h` (their row drawing in `sc_body` deleted; `SONG_ROWS` 10),
`app/main.c`/`app/source.h` where a page reads its rows count, tests.

- [ ] **Step 1: Tests:**
  - App test: each view sets `lst` with the right n and lit.
  - Screen test: the source list's existing incremental check, now run on `sc_list`.
  - The songs list shows 10 rows.
  - A grep test: no `fb_text` of list rows left in `sc_body`'s cases.
- [ ] **Step 2:** FAILs. **Step 3:** Implement. **Step 4:** `run.sh` ALL PASS. Commit.

### Task 6.3: The picker as the list

**Files:** `app/view.h` (the picker's `lst`: the modules of the stage's kind, the licence the
detail, `rows` 5), `app/screen.h` (the lit module's description under the list, up to five lines at
y 134-208, wrapped a line a call as today), tests.

- [ ] **Step 1: Tests:**
  - TYPE turned on VOICE: the list holds the voices, with the pending one lit.
  - The licence is right-justified on its row.
  - The list's five rows at y 54-128, and the description's lines at y 134-208, each line whole
    (a long description is cut at five lines, as today).
  - App test: OK loads and NO cancels, as now.
- [ ] **Step 2-4:** as above. Commit.

### Task 6.4: One hint line

**Files:** `app/screen.h` (`sc_hint(v)`: `v->lst.hint` or the view's hint at y 209 in `R_MUTED`;
the hint `fb_text` calls in `sc_body` replaced), tests (one hint per view; none in the band).

- [ ] Steps as above. Commit.

### Task 6.5: Captures; the round

- [ ] `run.sh` ALL PASS three times in a row; RAM-run on the unit.
- [ ] `tools/lab_menus.py screen-v2-s6` and `tools/lab_screen.py screen-v2-s6s`.
- [ ] Rounds: `screen-v2-stage6`, s6 against `screen-v2-menus`, built by `lab_screen.make_round`
  with lab_menus' STATES (add a `--states menus` switch).
- [ ] Commit.
- [x] **The owner's verdict.** Accepted (7/7), installed; stage 7 (the documents) done 2026-12-03.
