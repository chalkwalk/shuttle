# Screen v2, stages 1-4 (the layout): implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Shuttle's screen in the v2 layout (top bar, track strip, chain, body with side strips
and a message band, page row, 50 px knobs, bottom bar), one region a stage, each judged by the
owner from unit screenshots before the next.

**Architecture:** All drawing stays in `app/screen.h`'s piece scheduler (`screen_draw`, pieces
with signatures, rate limits); `app/view.h` fills `struct shuttle_view`; the mix loop in
`app/main.c` adds per-track peaks. A 6x10 font header is generated into `app/`. Stages 5 (the
ABI), 6 (uniform menus) and 7 (documents) get plans of their own once stage 4 is accepted.

**Tech Stack:** C99 (app), Python 3 + PIL (font tool, lab capture), host tests in C.

**Spec:** [2026-12-02-screen-v2-design.md](2026-12-02-screen-v2-design.md) (approved by the
owner 2026-12-02); mocks `tools/uimock.py` (`c` = the baseline), browse set `shuttle-screen-v2`.

## Global Constraints

- Worktree `/home/programming/shuttle/build-chalkwalk/wt`; `export TMPDIR=$PWD/work/tmp`; builds `-j4`.
- A host result is `tests/host/run.sh`'s last line `ALL PASS: N tests`; nothing less.
- Screen test: `gcc -O1 -Ihako/sdk -Imsdk -Iapp -Wno-unused-function -Wno-unknown-pragmas tests/host/screen_test.c -lm -o work/tmp/scr && work/tmp/scr work/tmp/scrout`.
- App test: `make -j4 work/host/shuttle_test && work/host/shuttle_test work/tmp/dbg/s.img > work/tmp/st.log; grep FAIL work/tmp/st.log`.
- `hako/` is a submodule: never edited from here.
- Unit: `HAKO_LOCK=/home/programming/tools/devlease.py:elz1`; RAM-run `timeout 120 python3 -I hako/tools/bin/hako run work/app/APP.BIN`; install `hako install work/app/SHUTTLE.APP` only after the owner's verdict; release the lease after. Nothing flashed; launcher, BOOT, PRESET, SYSTEM untouched; never record inputs 3-4; never SYNC OUT on.
- Commit each verified step, never push; message ends with the Co-Authored-By line.
- Colours: `SC(r,g,b)` BGR565; the palette's names as today (`S_BG`, `S_BAR`, `S_CELL`, `S_DIM`, `S_MUTED`, `S_TEXT`, `S_AMBER`, `S_CYAN`, `S_RED`, `S_GREEN`, `S_BLUE`, `S_HALF`, `S_HALF_DIM`, `S_BAR_OK`...); colours by function come in stage 4.
- Every new region is a piece (or part of one) with a signature (`sc_changed`) so an unchanged frame sends nothing (the screen test checks it); live readouts limited with `sc_too_soon` like the master's meters (53 -> 353 ms).
- The rows (spec): top 0-15, strip 16-22 (+gap 23), chain 24-45, body 46-240, page row 241-250 (+gap), knobs 252-301 (+2), bottom 304-319. Until stage 4 the body takes what is left between regions already moved.

## Review Focus

- **Busy song (CPU near 85 %)**: new pieces must give way like the old (the floor, `sc_hurry`); the knobs still answer first. Test: hurry order still draws knob cells first with the new pieces present.
- **Track scope and the host's pages** (MIX, SETUP, MASTER, LIST, SONGS, MOVES, SOURCE) after each stage: nothing drawn over the new bars, nothing left stale in rows a region gave up. Test: draw each view after a sound-scope frame, check the moved rows hold the new region's pixels, not old ones.
- **Set list loaded vs not; battery vs AC; no recorder on the track**: the top bar's fields keep fixed places. Test per state.
- **Half select toggled while a message band shows**: the bottom bar recolours, the band stays.
- **Web build**: `make -j4 web` still builds after each stage (run.sh does it).

---

### Task 0: The capture script and the 6x10 font

**Files:**
- Create: `tools/lab_screen.py` (captures the named states on the unit into a folder, then builds a blind round with `/home/programming/blindweb/make_round.py` against a previous folder)
- Create: `tools/font10.py` (like `hako/tools/fontfixed.py`, from `/usr/share/fonts/X11/misc/6x10-ISO8859-1.pcf.gz`, refusing a source without "Public domain font"), output `app/font10.h`: `FONT10_H 10`, `FONT10_COLS[95][6]` (uint16 columns, bit 0 the top row), plus `FONT10_CAPS` with the two 5x8 glyphs `M` and `%` (from `5x8.pcf.gz`)
- Modify: `app/screen.h`: `static int sc_small(int x, int y, const char *s, uint16_t fg, uint16_t bg)` (returns width; 6 px a char) and `static int sc_small_width(const char *s)`
- Test: `tests/host/screen_test.c`

**Interfaces:**
- Produces: `sc_small`, `sc_small_width`, `sc_cap(int x, int y, char c, uint16_t fg)` (5x8 M or %); `tools/lab_screen.py OUT [--against PREV] [--round NAME]` with states `playing-dub`, `half-off`, `stopped-replace`, `clock-lost` (only if the clock can be made lost from the lab; else skipped with a note), `tracks`, `message`, `mix`.

- [ ] **Step 1:** Write the screen test: `sc_small(10, 10, "Ab", S_TEXT, S_BG)` returns 12, writes some `S_TEXT` pixel inside x 10-21, y 10-19 and none outside y 10-19; `sc_small_width("abc") == 18`.
- [ ] **Step 2:** Run the screen test. Expected: compile error (no `sc_small`).
- [ ] **Step 3:** Write `tools/font10.py`, generate `app/font10.h`, include it from `screen.h`, implement the three functions.
- [ ] **Step 4:** Run the screen test. Expected: no FAIL; `run.sh` ends `ALL PASS`.
- [ ] **Step 5:** Write `tools/lab_screen.py` using `tests/unit/shuttle.py`'s helpers (`u`, `new_song`, `load`, `playing`, `down`, `up`, `lab.shot`); run it once on the unit with today's screen into `/home/programming/shuttle-blind/screen-v2-s0` (the "before" for stage 1). Expected: one PNG a state.
- [ ] **Step 6:** Commit (`tools/font10.py app/font10.h app/screen.h tests/host/screen_test.c tools/lab_screen.py`).

### Task 1 (stage 1): The top bar

**Files:** Modify `app/screen.h` (`sc_status`, `sc_latch_block`, the half chip), `app/view.h` (fill the new fields), test `tests/host/screen_test.c`, `tests/host/shuttle_test.c`; docs `docs/MANUAL.md` (the top line paragraph).

**Interfaces:**
- Consumes: `sc_small`.
- Produces: the top bar in rows 0-15; `struct shuttle_view` gains `char setpos[8]` (`3/8`) and `char nextsong[8]` (`FaWi`) split from today's `setst`, `unsigned clock_kind` (0 internal, 1 external, 2 lost).

- [ ] **Step 1:** Screen tests (each a CHECK on `fb` after `status_all`):
  - the bar's fill at (100, 2) is `S_BAR_OK` and row 16 is not the bar's;
  - song `CyPh` + dirty draws text starting x <= 4; with `setpos` "3/8" and `nextsong` "FaWi" text appears right of it, and with both empty the region x 50-110 is all fill;
  - REC circle: with `rec_mode` 'D', `rec` 2 the pixel at the circle's centre is `S_BLUE`; 'R' gives `S_RED`; 'N' grey; small when `rec` 0 (centre colour, but the pixel 4 px right of centre is fill);
  - PLAY: running draws no `S_TEXT` at the square's top-left corner (a triangle's), stopped does;
  - clock: `clock_kind` 2 puts `S_RED` in the clock's box; 0 and 1 draw different pixels in the letter's cell;
  - no track name: a frame with `track` 2 and `track` 3 differ nowhere in rows 0-15;
  - no violet: with `half` 1 no `S_HALF` pixel in rows 0-15.
- [ ] **Step 2:** Run. Expected: FAILs on the new checks.
- [ ] **Step 3:** Rewrite `sc_status` to the spec's top bar (left song + `*` in font15, `setpos>nextsong` in 6x10; right from x ~= 122: REC circle (today's sizes), PLAY icon, bar.beat, tempo, clock letter + icon, battery); delete `sc_latch_block` and the half chip; `view.h` fills `setpos`, `nextsong`, `clock_kind`. Shift every region below by the 6 rows given back (body +6).
- [ ] **Step 4:** Run the screen test, the app test, `run.sh`. Expected: `ALL PASS`. Fix tests that read old rows (update their coordinates, not their meaning).
- [ ] **Step 5:** RAM-run on the unit; `tools/lab_screen.py /home/programming/shuttle-blind/screen-v2-s1 --against screen-v2-s0 --round screen-v2-stage1`. Expected: the round in blindweb.
- [ ] **Step 6:** Commit; release the lease.
- [ ] **Step 7: Owner's verdict.** Stop; give the owner the round's link. On acceptance: install, next task. On rejection: rework on top and repeat steps 4-7.

### Task 2 (stage 2): The bottom bar

**Files:** `app/screen.h` (`sc_keystrip` becomes the always-shown bottom bar at rows 304-319; the strip's transient label goes), `app/view.h` (`keystrip` always on in sound and track scope), tests, `docs/MANUAL.md`.

**Interfaces:** Produces the bottom bar; `struct shuttle_view` gains `char keyline[16]` (`C Ion +1/0`) and `unsigned mute_mask`; `trk_on` no longer drawn (the strip shows levels in task 3).

- [ ] **Step 1:** Screen tests: row 310 at x 2 is `S_BAR` with `half` 0 and `S_HALF` with `half` 1 (whole bar); the `M` group's cell for a muted track is `S_RED`, an unmuted one not; `st` cell for `scene_no` lit `S_GREEN`; `sc` cell for `set_no` lit `S_CYAN`; a waiting scene's cell differs between `blink` 0 and 1; each group letter sits on a dark chip (`S_BAR`) even when `half` 1; the bar is drawn in TRACKS and on MIX too; an unchanged frame redraws nothing.
- [ ] **Step 2:** Run. Expected: FAILs.
- [ ] **Step 3:** Implement; the knobs move up so the bar fits (body shrinks by the bar's 16 rows less the key strip's row it replaces).
- [ ] **Step 4:** Tests and `run.sh`. Expected: `ALL PASS`.
- [ ] **Step 5:** RAM-run, `tools/lab_screen.py .../screen-v2-s2 --against screen-v2-s1 --round screen-v2-stage2`.
- [ ] **Step 6:** Commit; release.
- [ ] **Step 7: Owner's verdict** (as task 1).

### Task 3 (stage 3): The track strip, per-track peaks, TRACKS aligned

**Files:** `app/main.c` (the mix loop: `trk_peak[t]` as `key_peak` is kept, one compare a sample, decayed per block like `out_peak`), `app/view.h` (`v.tpeak[5]`, `v.latch_mask`, `v.mute_mask`), `app/screen.h` (new piece: the strip at rows 16-22; `sc_tracks` / `sc_col` columns aligned to the strip's five 48 px columns and using its marks), tests, MANUAL.

**Interfaces:** Produces `float tpeak[5]` in `struct shuttle_view`; a strip piece id added to `sc_piece` (and `SC_PIECES` + 1) with its own rate limit.

- [ ] **Step 1:** App test: a track playing a note has `tpeak[t] > 0.01` after a few blocks, a muted silent track 0. Screen tests: the focused column has a white frame (pixel at its top-left `S_TEXT`); a muted track's column has `S_RED` on its middle row; a latched one `S_CYAN` on its top row; level 0.8 draws amber past 75 % of the meter's width; TRACKS' column t left edge equals the strip's column t left edge; an unchanged frame sends nothing; with `cpu` 90 the strip is skipped before the knobs (the hurry order).
- [ ] **Step 2:** Run. Expected: FAILs.
- [ ] **Step 3:** Implement (body loses 8 rows).
- [ ] **Step 4:** Tests and `run.sh`. Expected: `ALL PASS`. Measure the mix loop's cost change with the existing cost table test (no more than 0.1 % of a block).
- [ ] **Step 5:** RAM-run, `tools/lab_screen.py .../screen-v2-s3 --against screen-v2-s2 --round screen-v2-stage3` (TRACKS included).
- [ ] **Step 6:** Commit; release.
- [ ] **Step 7: Owner's verdict.**

### Task 4 (stage 4): Knobs, page row, body, message band, side strips, colours by function

**Files:** `app/screen.h` (knob cells 50 px with 6x10 names, ring radius 18; the header row and its pieces (`sc_stage`, `sc_stage_status`) go; the status line becomes the message band over the body's foot; `sc_dots` and `sc_pop` go, the page row comes; the side strips; the palette as functions), `app/view.h` (`page_names` for the row, the module picker's licence right-justified), `app/main.c` (the page popover's timer `pop_until` goes), tests, MANUAL, README.

**Interfaces:** Produces `enum sc_role { R_BG, R_PANEL, R_CELL, R_TEXT, R_DIM, R_MUTED, R_EDIT, R_PLAY, R_SCENE, R_REPLACE, R_DUB, R_HALF, R_HALF_DIM, R_MUTE, R_LATCH, R_WARN, R_LOAD_OK, R_LOAD_NEAR, R_LOAD_OVER, R_LOAD_FILL, R_ROLES }` and `static uint16_t sc_theme[2][R_ROLES]` (today's two palettes as themes); `#define S_x` names become `sc_theme[sc_pal][R_x]` lookups through one macro `SR(role)`. Stage 5's canvas consumes `enum sc_role`.

- [ ] **Step 1:** Screen tests: knob cell height 50 and the ring's bottom inside it; page row: the shown page's name lit (`S_TEXT` in its box), another dim, a module with no names shows `1 2 3`; the module's `status` word at the row's right in cyan; no popover after paging (rows of the body unchanged except the picture); the message band: `message` "x" draws `S_BAR` across the body's foot rows and an empty message leaves the picture there; the alert (`\2...`) amber; the master strip: level 0.97 draws `S_RED` near its top, 0.5 only green; the CPU strip: `cpu` 70 draws the near-load colour, 40 the fill colour, a gap row between blocks is the strip's background; changing `cpu` from 40 to 42 redraws only the strip's changed blocks (count the data writes: fewer than for a full strip); `sc_theme[1]` changes `SR(R_TEXT)`; no licence in sound scope; the picker's row shows the licence at its right.
- [ ] **Step 2:** Run. Expected: FAILs.
- [ ] **Step 3:** Implement; the body now 46-240.
- [ ] **Step 4:** Tests and `run.sh`. Expected: `ALL PASS`.
- [ ] **Step 5:** RAM-run, `tools/lab_screen.py .../screen-v2-s4 --against screen-v2-s3 --round screen-v2-stage4`; also captures a busy song (CPU high) to judge the strips.
- [ ] **Step 6:** Commit; release.
- [ ] **Step 7: Owner's verdict.** On acceptance: install; write the plan for stage 5 (the ABI) from the spec.
