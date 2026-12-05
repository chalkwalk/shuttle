<!-- SPDX-License-Identifier: MIT -->
# Handoff

## State (2026-11-28; the latest day is the next section)

Shuttle's own repository since 2026-11-28; before that it was the "rack" app of the elz_1 project
(JOURNAL.md). Hako, the platform, is a submodule (`hako/`). The history on `main` is written in
dated layers, one per stage of the work (JOURNAL.md says why).

- **Builds and tests.** `make test` says ALL PASS (host). The unit suite (`make unit-test`, Shuttle
  running from RAM): all 23 scenarios and perf_check pass (2026-11-28).
- **The modules' memory** is 19.7 MB (`tools/appmem.py`, in the host suite, fails under 16 MB).
  The songs' texts share a 2 MB space (`app/texts.h`; docs/design/2026-11-28-text-space-design.md).
- **The unit** runs Hako (loader 0.2.0, launcher 8) with Shuttle installed from its catalogue.
- **Release.** `make release` writes `work/release/shuttle-VERSION.zip` and `work/site/run/` (the
  catalogue for Hako's Apps page); the computed GM font fits beside STOCK (docs/GMFONT.md).
- **The site** builds (`make site`) with no broken links. The Pages deploy and the wiki sync run
  only once the repository is public (`.github/workflows/`); the domain `shuttle.chalkwalkmusic.com`
  is ready (website/static/CNAME).

## 2026-12-04 (day and night; .autonomy/PLAN.md has the night's log)

Everything is on `main` (`hold` and `states` merged that morning). `make test`: ALL PASS, 76 tests,
webkeys included again (16acd84). The unit suite (27 scenarios) and perf_check pass on main.
- **Modules in states** (merged): a state keeps which module each stage holds; parked rooms (five a
  stage) make a switch cost nothing new. The estimate counts the modules playing.
- **The picker**: the lit module's description and its room ("Takes 6 KB; 2.3 MB left.") in four
  lines, rows 2-5; 24 modules' words trimmed to fit (81116a3).
- **TRACKS and KEEP** (f8efd77, d4ba706): TRACKS by mistake in the picker keeps the pick. KEEP held
  alone saves on its release after 0.4 s (the title's `*` flashes, the band says "let go: save");
  a black key pressed while it is held keeps that instead; with TRACKS held it never saves.
- **Bounce among states** (6441c20): a bounce in place parks the sources' modules (it freed them)
  and keeps the knob moves of states that keep them. One bounce per state works: the loop in one
  state, the synth in the others, no late block or gap on the unit (tests/unit/bounce_states.py).
- **Demo**: Lunar Maple (the owner's), DE000044.
- **A state's own module's values by name** (c61b4a8): an `o` line after its `c` line. Fixed on
  the way: such values were trimmed by the live module's defaults, and moved by its names.
- **The panel's velocity** (b10d9dd): the set's list `key vel` (1-127, 100 at first), one of
  Shuttle's settings. On the unit, a chord at 30 is 10 dB quieter (tests/unit/key_vel.py).
- **The panel under load** (bba8dda): the picker's rows (the list piece) now come right after the
  knob cells while a control waits, and a turn in a list counts as shown when its rows are sent.
  Measured with the app's profile (prof.h, read by peek): at 66 % a picker detent's worst 53 -> 40
  ms. At 78 % (five drones, past the budget's question) every gesture can wait 1-4 s: the audio
  leaves no floor for the panel (a question in .autonomy/PLAN.md).
- **perf_check's late block in play** (a1b061c): a module picture's marks (seq's lit step, rings,
  meters) drew outside the screen's budget, up to 0.46 ms on a pass with 0.2 ms left. Now under it;
  perf_check 3 of 3 PASS. (Run perf_check with plain python3, never under `hako test`: its child
  scripts need the port.)
- **Open: a cued state launch into wavetable is a late block, every time** (tests/unit/state_cued.py,
  not in SUITE; bounce_states fails when its double tap meets a bar). wavetable's load is judged not
  to fit, so it fades out (audio_drain); from the audio pass at the bar that fade counts as late.
  Measurements and options in .autonomy/PLAN.md's Questions (bounce_states now taps early in a bar).
- **Tools from elz_1**: profile.py, latelog.py, levels.py (wavedrum ~5 dB over drums: a question).
- **Page changes while playing** (61e0bf3, 4fb3240): a round of the screen's piece checks now stops
  when the budget is spent (the checks alone took 0.44 ms on 0.23 of room: a late block); and the
  governor no longer counts "no wait in 0.34 s" as starved while the screen drew more than its
  floor (30 page changes at 66 % cut 20 notes; now none). The unit suite (29) and perf_check pass.
- **The unit**: main installed (17583a1's SHUTTLE.APP; fd12366's modules and GM.FNT).
- **Next**: the owner tries bounce (one per state) and the KEEP release on the unit. Ideas talked
  over, not decided: a track's twin (its bounce as a layer: ten voices from five tracks), audio loop
  capture, a MIDI face. Still open: the panel above ~75 % (PLAN's question), latch_to_hold's no-latch states (PLAN-2026-12-04-morning.md's Questions), separate
  send costs.

## Overnight 2026-12-01 (autonomous, branch feedback-2026-11-30; .autonomy/PLAN.md has the log)

All host tests ALL PASS (74). On the unit (installed): SHUTTLE.APP from d904977, DELAY.MOD, SEQ2.MOD.
- seq: REC to replace no longer silences the keys (take_slot wrote one past take[] into `wiping`);
  replace turns into dub after one loop from the first note's bar; record messages read `now | next`.
  8302496.
- The title bar's REC mark: a red disc recording, a ring dubbing, blinking armed. d482306.
- Synced lengths: delay `beat` (14 values with dotted and triplets), the LFO's 19 synced rates; old
  songs converted on load (modfiles.h remapped[], the LFO line's version). 2919424.
- The lanes view: MIX's list line `lanes`, the knob moves as curves with a playhead; encoder 1 picks
  a lane, NO deletes it (BACK brings it back). fedc078.
- seq2 (beside seq): notes as played, a piano roll with the notes falling onto the keys; a first
  take sets the length at its bar's end; dub, RESTORE, quantize at playback. First build, rough:
  docs/design/2026-12-01-seq2-design.md lists what is next (editing on the page first).
  aefbfaa, bf5ab8b.
- tests/unit/scrolltest: does the panel scroll by itself (DCS 0x33/0x37)? **Needs someone watching
  the unit** (its README). 843ab78.
- The panel at 85 %+ (below, Next): measured, and the governor fixed. d904977.
- **For the owner to pick:** docs/design/2026-12-01-set-flow-design.md: the set by TRACKS + OK,
  safer saving, TRACKS held vs latched (six questions). 28bc1a8.

## Morning 2026-12-01 (autonomous to 14:00, same branch; .autonomy/PLAN.md has the log)

All eight items the owner approved are done. Host tests ALL PASS (74). Installed on the unit:
SHUTTLE.APP from 60eeb37, SEQ.MOD, SEQ2.MOD. In the order they were done:
- **Saving**: hold KEEP 0.4 s alone saves (a tap hints); the old file kept as .BAK, BACK right
  after a save puts it back.
- **VOICE landing**: power-on, song load and new song land on VOICE; the track-switch page rule.
- **TRACKS**: the buttons always pick; latched, the black keys are the grid; double tap latches;
  TRACKS + OK goes in or out of the set. 58b954a.
- **Power-off question** (5 s; hold KEEP saves) and low battery. 99790ce. **The owner should try
  it**: the power button once, with unsaved changes.
- **seq step rates**: dotted and triplet steps. 4fb10bb.
- **seq2**: editing on the page, the wipe, scale lanes, KEEP + REC. Hardware scroll set aside
  (the roll measured at 5-6 % of the CPU against VOICE's 2 %).
- **Half select**: TRACKS + a track tapped twice: the white keys play the scale, the black keys
  stay the grid, C major when there is no key; MIX `keys` sets the default. 8f0d9e0.
- **REC**: REC is record on/off; **NO then REC** flips a global replace/dub (`R`/`D` on the top
  line, not saved); NO + REC no longer clears (hold NO through a dub instead); a first take left
  running counts its last bar down in amber and stops at the most. ac876db, f906ba8, 60eeb37.

## Screen v2 (2026-12-02/03; the plans in docs/design/2026-12-02-screen-v2-*): done, on `main`

**All seven stages done (2026-12-03) and merged to `main` locally (not pushed).** Stages 1-6
accepted by the owner's blind rounds; the picker's follow-ups chosen at the unit (soft box);
installed: SHUTTLE.APP of 7cb9ab0. Stage 7, the documents: PRINCIPLES (the north star's three
kinds of set, §15 "Hands first; a look at the screen pays", §18's screen budget, §7's latch if
always shown, §13 the view kinds; JOURNAL 2026-12-03), GOALS (G1, P5 templates, P6 the rig
ordered, P8, P12 velocity, P13 the screen; MIDI-only tracks and themes non-goals), ROADMAP
(templates, the panel's velocity), DESIGN's screen, the MANUAL, README (its two screenshots,
from `tools/lab_screen.py --host`), TUTORIAL, CUJ, MODULES to the new screen. **For the owner:**
the song list no longer names the list it shows (`all songs`, `list C`): that was the old
header's right, gone in stage 4; it needs a place (the manual says nothing of it now).
The work goes on in /home/programming/shuttle (main) from here; the worktree and its branch
(feedback-2026-11-30) are removed. Its ledgers are in `.superpowers/sdd/` (untracked), and its
compiler build with `gcc-sms.patch` in `work/gcc/inst` (the only one with that patch so far).

Stages 1-5 done and accepted by the owner's blind rounds (stage 5: 11/11). **Installed on the unit**
(2026-12-02 evening): SHUTTLE.APP from 729cff8, every module rebuilt at ABI 2.3, GM.FNT.
- Stage 5: module ABI 2.3 (`page_view`, `view`, `draw`): the kinds the host draws (STEPS, RINGS,
  LANES, ENV, WAVE, METER, TEXT) and seq2's roll on its own canvas; no picture chosen by a module's
  name; the side strips (master level left, CPU right). The canvas budget measured on the unit:
  seq2's roll 0.16 ms a band, SC_CANVAS_PX kept.
- **SELECT (D34, done 2026-12-02, installed: SHUTTLE.APP from 16d0f3e):** the first encoder is SELECT;
  it pages a stage with a module (both ways, stopping at the ends), opens the list on an empty one;
  a held stage + SELECT chooses its module and letting go loads it (NO first: nothing; OK: load and
  go on; BACK undoes). docs/design/2026-12-02-select-design.md and -select-plan.md; checked by hand
  on the unit. The loaded stage's hint (`hold VOICE + SELECT: another module`) waits for stage 6.4.
- Stage 6 (the host's menus made uniform): **accepted 2026-12-03 (7/7 pairs) and installed**
  (SHUTTLE.APP of 221cf54). One list piece (`sc_list`: ten rows, a chip, details right-justified, a
  thumb always), the four lists and the picker on it, one hint line (`sc_hint`); built-in modules'
  licence (MIT) in the picker. Rulings in the plan's ledger
  (.superpowers/sdd/2026-12-02-screen-v2-stage6-plan/progress.md, untracked).
- **Follow-ups from the stage 6 round (2026-12-03, installed):** every SELECT list goes round its
  ends, accelerated (fast: five rows a detent, the first row a stop; `list_step`, `browse_step`),
  showing its top again after a thin line (encoders 2-4 on MIX's list wrap too); shelved modules
  left out of the picker (`file_offered`; one loaded by a song stays, muted); the picker stays on
  the loaded row (marked `> name`, loading nothing) and on `-` (described), and opens at once on an
  empty stage; MIX's list keeps all four numbered lines in view. The picker's shape, after a round
  (`picker-shapes-round`: the box 3/3, centred over anchored and fixed) and the owner's trial of a
  temporary setting: **soft box** (`sc_pick_shape`, `pick_soft`): the description boxed under the
  lit row, which opens third and eases to the second as you turn on, the fourth as you turn back.
  The setting is gone (SET.CFG ignores its old trailing value).
- Captures: `tools/lab_screen.py` (the stage states, `--host` on the computer) and
  `tools/lab_menus.py` (each kind of menu), into /home/programming/shuttle-blind/.

## The owner's findings at the unit (2026-11-30), in work

Done on branch feedback-2026-11-30 (host tests ALL PASS; not yet installed): the drone the governor
ended comes back; NO + a knob clears only the lane; auto power-off on outside power (a computer's
USB too) after 8 h; seq's long steps show their beats; recording, the grid follows the playhead;
pick tables' column names and knob names fit. Stock after Shuttle: fixed in Hako (its branch
stock-after-apps, its HANDOFF). Measured: drone on the unit (tests/unit/drone_cost.py: the choir about
twice the partials); the five-track sweep (tests/unit/sweep5.py, results in work/scenarios/sweep5.txt). 2026-11-29, Shuttle
6a16fc7 from the disk: the baseline (wavedrum, wind, polysaw bass, polysaw 4-note chords, polysaw lead)
needs 49 %; no swap made a late block or a governor cut, the worst 65 % (pluck as bass or lead).
Per swap: bass acid +2, wavetable +2, fm2 +5, chiptune +6, pd +9, fm +10, pluck +16; lead wavetable +2,
blow +2, fm2 +4, chiptune +5, pd +12, mallet +13, fm +14, pluck +16; chords wavetable 0, fm2 +9, blow +9,
fm +15 (fold, gm, pd, mallet, modal below the baseline: likely their notes decay, unchecked); drums
+6; beds within 3 of wind; sampler not valid (no sample). The lab-seen knob time is the lab's own
(345 ms always): read row 15's ui avg/max instead.

pluck's cost (2026-11-29, 7e38fe8, PLUCK.MOD installed on the unit): 17 % less a block on
tools/modbench (84.6k cycles to 70.3k, four notes, L1 emptied), about 20 % less in the rack (the
engine's peak, struck again and again: 197-199 to 158-160 tenths of a %; four held notes about
+14 % of audio over idle). Most of it: plaits' strike filter, which runs on for ever, stops under
1e-14 (294 dB under the sound); a plain string runs staged (3 %); POLY_PAIRS dropped. The module's
README has the split.

The cost table measured again (2026-11-30, b86a305): tools/bench.py rewritten on tests/unit/shuttle.py
(loads by name into T1, 8 voices, USB MIDI on the lab's own port); every E and F row new but macro,
sampler and weather (bench.py can't set them up as their rows were: the commit says why).
tests/host/costs_check.py holds app/cost.h's copy equal to COSTS.CFG.

TI's compiler, tried for modules (2026-11-30; scratch in work/ti/, untracked: timod.py builds a module
with cl6x and TI's linker at the three bases, as elz_1's `make mods` did before ac312a8, mbti.py times
prebuilt modules in tools/modbench). Both /home/programming/ti-cgt-c6000_8.5.0.LTS and 8.3.15 build all
46 modules (C++14 is enough; GNU ld crashes on cl6x's objects, so TI's linker), about 30 % smaller.
modbench, L1 emptied, cycles a block, GCC / TI 8.5 (8.3.15 within a few % of 8.5 everywhere, terrain
and reverb 8.5's way): TI faster on plaits' poly engines (pluck 70.3k/46.2k, terrain 104.6k/70.8k,
chiptune 50.6k/41.3k, pd 75.7k/65.3k, fold 60.4k/53.7k), the beds (surf 20.4k/6.8k, fire 12.5k/4.9k,
rain 14.2k/6.8k, weather 16.7k/8.5k, organism 13.3k/8.0k, drone and wind -22 %) and some effects
(resonator 22.8k/9.8k, chorus 26.5k/16.0k, reverb 29.9k/20.0k, delay -10 %); slower on our C engines
shaped for GCC and some effects (polysaw +38 %, wavetable +21 %, fm2 +27 %, fm +61 %, acid +74 %,
modal +39 %, mallet +41 %, wavedrum +36 %, blow +83 %, drums x2, macro x2.6, drive x2.6, tape x2.4;
grains even). --opt_for_speed=5 --fp_reassoc=on -mt: under 3 %. The levels agree to the digit but
speech's (GCC 233966, TI 177466, the computer's GCC 43440: speech isn't deterministic across
platforms, unexplained). Not done: a `make TI_CGT=` option (a module's compiler chosen per module,
the faster; the cost table then per build), Shuttle's own code by TI, speech.

Why TI wins those (2026-11-30): GCC's C6x back end cannot software-pipeline a loop with float
arithmetic. Its SPLOOP pass (hwloop_optimize, gcc/config/c6x/c6x.cc, under -fmodulo-sched; the
generic -fmodulo-sched is turned off for this target) must split every multi-cycle instruction into
issue and shadow, and split_delayed_nonbranch splits only loads and integer multiplies ("We don't
handle floating point multiplies yet"; addsp/subsp/intsp, type fp4, not at all): one left and the
loop is given up. TI pipelines them: surf's wash loop 8 cycles a sample (ii = 8, the pole's mpysp +
addsp), GCC 33; its wave loop 11 against 64. -O3 -funroll-loops: 28 for the wash. Skewed by hand in C
(work/ti/skew/wash.c: each trip makes sample i+2's generator step, i+1's noise, pole 1 of i, pole 2
and the output of i-1; the same bits, checked over 1000 blocks): 16. Two ways on: skew the hot loops
of the beds and pluck so, or teach GCC's split to take fp4 and SFmode mpy4 (real_* twins of the float
patterns, as c6x-mult.md has for the integer ones; Hako already builds GCC with a patch of ours).
Scratch: work/ti/loops.py (a loop's cycles a trip from objdump -dl), work/ti/asm/ (TI's listings with
their pipeline notes).

GCC fixed instead (2026-11-30): hako/toolchain/gcc-c6x-sched.patch (Hako commit 1d7b402, local, not
pushed; the table at its head). Found on the way: the schedulers before register allocation saw every
latency as zero (the reservations all name a side, which no insn has yet); with real ones
(`-mpre-latency`, the patch's default) fm2 -34 %, fm -21 %, resonator -23 %, fold -21 %. `-msms` (GCC's
swing modulo scheduler, each pipelined loop's values split between the A and B sides, SPLOOP on top
taking float loops) adds the beds: surf -59 % in all, rain -27 %, weather -23 %, wind -16 %. Every
module's output bit-identical to stock GCC's (tools/modbench built with -DMODBENCH_HASH: each row a
hash of the samples, not the level). The Makefile adds -msms when the compiler takes it, with
-mno-pre-latency for acid and chorus (+5 and +4 % otherwise); pluck stays 1 % slower. Built only in a
private tree, work/gcc/ (src: a copy of the shared gcc-15.2.0 with the patch; build: `make -j4
all-gcc`; inst: links to the shared toolchain with our cc1, cc1plus and driver: `make
HAKO_GCC=work/gcc/inst`). The shared third_party/tic6x is unchanged, so a normal build is as before.
The shared toolchain rebuilt with the patch the same day (the owner's go; the dp2-only one kept as
elz_1/third_party/tic6x-dp2): all 46 modules bit-identical to stock GCC's on the unit (pluck now -2 %:
libm rebuilt too). The cost table measured again with it (tools/bench.py; macro, sampler and weather
rows kept, their readings unusable); the host tests' over prompt answered where the new table brings
one; tests/unit/over_budget.py's scene rebalanced (fm, fm, wavetable, then blow: limit 3v; four
wavetables fit now). Host ALL PASS, the unit suite 23 of 23 (over_budget three times running). On
the unit for the owner's playtest: this build, app and modules, installed with `make install`.
Not reached:
surf's wash loop runs II 10 in SPLOOP against TI's 8 (the SPLOOP scheduler, greedy, gives up at 8 and 9).
The outliers against TI 8.5 looked at again (2026-11-30, TI's `cl6x -mw` report beside GCC's SMS
dumps): four gaps. (1) Out-of-SSA copies in a loop's latch (a biquad's rotated state) keep the loop
from being one block, so SMS skipped it: fire's and rain's band loops. hako/toolchain/gcc-sms.patch
moves them into the body (fire -17 %, organism -14 %, fm -4 %). (2) SMS took a store of x[i] to feed
the next iteration's load of x[i+1] (weather's cut filters 22 cycles a sample against TI's 12;
resonator 31 against 12); the same patch's --param sms-mem-distance=1 works it out from the
offsets, but on most loops the lower bound then leads SMS to worse schedules, so fire only (-21 %
in all). What still holds the weather filters is the auto-incremented pointer: its register can't
take SMS's register moves. (3) -fmodulo-sched-allow-regmoves, stock GCC's, off by default: surf
-17 %, organism -13 %, wind -8 %, resonator -7 %, in the Makefile now. (4) No conditional moves
in the C6x port (no movsicc/movsfcc, no float min/max), so a loop with an `if` or a clamp can't
be if-converted before pipelining and SMS skips it: pluck's string and limiter loops, chorus,
resonator's output, the weather ceiling. Not started (a day or two in c6x.md; predicate registers
are few). Everything measured with tools/modbench on the unit, every module's output hash the same.
gcc-sms.patch is built in work/gcc only (`make HAKO_GCC=work/gcc/inst`); the shared toolchain
waits for the owner's go to be rebuilt with it.

Bugs:
- A latched note the governor drops never returns: a drone track goes silent for good.
- NO + a knob, meant to clear that knob's lane, clears the sequence's notes too.
- seq gets into a state where keys play nothing (repro wanted).
- Stock fails to start after Shuttle -> launcher -> STOCK: hangs at "starting Sonicware's firmware",
  the power button dead (on batteries: a battery pulled). Hako's (launcher), likely a peripheral
  left running.
- Two songs named "Faded Wire" on the unit.
- Auto power-off on AC too: done (8 h; then 2026-12-02: never with a computer as USB host, the set's `auto off` off/1/2/4/8 h).
- drone is very expensive (measure).
Clear requests:
- seq v1: a playhead marker through the steps as the song plays (a 1-step 4/1 lane in a polymeter
  can't be timed without it).
- REC mode's view: default to scrolling/paginating.
- The overlay: circles to cut out for the black keys (the one in pieces most of all).
- wavedrum's table headers are hard to read.
- Hako's app list: a link to each app's site, ideally a screenshot; the site's text reads too terse
  (the app list page first).
- Liquid Ember: the owner's new song for the demo set: done 2026-11-30 (songs/demo/DE000005.CFG), with
  Iron Comet (DE00001A), the owner's playtest song on the patched compiler.
- A delay new on a send starts in stereo (the owner, 2026-11-30): done (modfiles.h send_def; an insert
  and every saved song keep their own mode).
From the playtest on the patched compiler (2026-11-30): the load is much lower, but
- the cost estimate is too cautious: at about 50 % it refused drone as a second track after wavedrum,
  then acid as a third, then wavetable as a fourth. Revisit the governor and over prompt (table,
  learned peaks, COST_BUDGET 750) after the next compiler work, as the owner asked.
- Tempo, key and a new song are a long way off: hold TRACK, press the track already focused (five
  choices), then OSCILLATOR for the feel and name page. Design a quicker way, with the menus made
  consistent (talked of before); not now.
- Saving a song may be too easy to do by accident; circle back.
- The title bar shows red at 50 % CPU (peaks 59 %): red is the estimate over 100 % (screen.h: estimate
  > 1000, or the CPU at 75 %, or a second after the governor acts), not the load. The estimate is
  each track at its worst, blended with learned peaks, on a table measured before regmoves. For the
  performance, fluidity and usability review at the unit, with the owner. Done the same day (the
  owner's design): five colours, green all fits, yellow the estimate over with the CPU under 65 %,
  orangey yellow at 65 %, reddy orange at 85 %, red for a second after a late block or a governor's
  cut (a late block flashes now even when the governor has nothing to cut). To see at the unit:
  whether yellow and orangey yellow read apart, and the text on each.
  The owner (same day): 20 % headroom may be enough not to have to cut; the estimate's budget
  (COST_BUDGET, 75 %: voice limits and the over prompt) perhaps to 80 %, settled by testing at the
  unit (the governor itself cuts only on a late block or a slow panel, not at a percentage).
For the owner (design):
- Record / overdub / play are easy to mix up and a take gets wiped: advertise the mode, make entering
  record deliberate and scoped to the focused track; the owner doesn't know when to press REC, how
  many times, to what effect.
- Changing the songs' sort order isn't discoverable.
- Moving a track (a drone on T2 should be movable to T4).
- Seeing the lanes: which parameters are automated, the curve as it plays.
- seq v2 (discussed before).

## Next

- (2026-11-30, evening, b493a10, installed) The estimate fixed: a dipping table row wrapped to 2^31
  at 3 voices (every drone song yellow); drones learn their real cost when unmuted; drone is one
  voice (MOD_F_ONE_VOICE; MIX shows "one"). Title: white text, brighter warm colours, the right side
  no longer painted over. On the unit, five drones with choir/breath/stack up: estimate 87.5 %, CPU
  78 %, no lates, the panel fine. **The panel above about 85 %** (measured 2026-12-01,
  tests/unit/drone_panel.py, d904977): knob turns reach the panel in 14-21 ms at 88-90 %, playing
  or stopped (the floor works there). The 10.8 s was a key's wait, which ends only once the whole
  screen is drawn (8 s after a load at 88 %); it also cut voices as "a control unseen" (now only a
  knob's wait does). Drones sound with no note, so the governor had nothing to end and said
  nothing; now `slow panel: no voice to cut`. Row 15's ui max is now the last 8-16 s's. Above
  100 % (5 drones + reverb, after the "over: do it" prompt) no floor fits and the rows freeze:
  only less sound helps there (the prompt is the guard). Still open: the owner's "slow from about
  75 %" was not seen in knob turns; look again at the unit with the owner (which gesture felt slow).

0. The owner's playtest on the patched compiler (making Iron Comet, 2026-11-30): all seemed okay,
   seq's sub-steps helped a lot, "feeling better all around". The compiler left as it is for now,
   to be reviewed again later (the owner). When it is: the shared toolchain rebuilt with gcc-sms.patch (as on
   2026-11-30, the old one kept beside it); then rain and weather tried with regmoves again (with
   the patch: -5 and -1 %), the cost table measured again (tools/bench.py), and the governor and
   over prompt eased (the owner: too cautious now). Then gap (4), conditional moves, if wanted.
1. Public: the repository made public, Pages set to deploy from Actions with the custom domain,
   the first release tagged and its catalogue on Hako's Apps page (ROADMAP.md).
2. Phase 10 of the grammar, with the owner (ROADMAP.md).
