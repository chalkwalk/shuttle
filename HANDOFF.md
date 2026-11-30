<!-- SPDX-License-Identifier: MIT -->
# Handoff

## State (2026-11-28)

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
README has the split. Left: app/COSTS.CFG's pluck row is the old cost (E pluck 7 58 109 198 199),
so room and the governor think pluck dearer than it is; tools/bench.py, which makes that table,
no longer drives Shuttle (it loads by the old FILTER gesture and its MIDI notes don't play the
track): mend it, then measure the table again. Measuring a module on the unit: tools/modbench, built
and run as work/mb/mb.py did (untracked; the sweep tool stayed in elz_1).

Bugs:
- A latched note the governor drops never returns: a drone track goes silent for good.
- NO + a knob, meant to clear that knob's lane, clears the sequence's notes too.
- seq gets into a state where keys play nothing (repro wanted).
- Stock fails to start after Shuttle -> launcher -> STOCK: hangs at "starting Sonicware's firmware",
  the power button dead (on batteries: a battery pulled). Hako's (launcher), likely a peripheral
  left running.
- Two songs named "Faded Wire" on the unit.
- Auto power-off on AC too: make it about 8 hours (on AC at least).
- drone is very expensive (measure).
Clear requests:
- seq v1: a playhead marker through the steps as the song plays (a 1-step 4/1 lane in a polymeter
  can't be timed without it).
- REC mode's view: default to scrolling/paginating.
- The overlay: circles to cut out for the black keys (the one in pieces most of all).
- wavedrum's table headers are hard to read.
- Hako's app list: a link to each app's site, ideally a screenshot; the site's text reads too terse
  (the app list page first).
- Liquid Ember: the owner's new song for the demo set (saved on the unit).
For the owner (design):
- Record / overdub / play are easy to mix up and a take gets wiped: advertise the mode, make entering
  record deliberate and scoped to the focused track; the owner doesn't know when to press REC, how
  many times, to what effect.
- Changing the songs' sort order isn't discoverable.
- Moving a track (a drone on T2 should be movable to T4).
- Seeing the lanes: which parameters are automated, the curve as it plays.
- seq v2 (discussed before).

## Next

1. Public: the repository made public, Pages set to deploy from Actions with the custom domain,
   the first release tagged and its catalogue on Hako's Apps page (ROADMAP.md).
2. Phase 10 of the grammar, with the owner (ROADMAP.md).
