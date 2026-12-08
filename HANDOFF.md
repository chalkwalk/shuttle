<!-- SPDX-License-Identifier: MIT -->
# Handoff

Where things stand. The story of how they got here is in [JOURNAL.md](JOURNAL.md) and git; the
autonomous periods' logs are in `.autonomy/` (untracked). Rewrite State and Next when you stop.

## State (2026-12-07)

Shuttle has had its own repository since 2026-11-28; before that it was the "rack" app of the elz_1
project (JOURNAL.md). Hako, the platform, is the submodule `hako/` (pinned at e05d962). Work is on
`main`, unpushed since bec099b (2026-12-03). The owner pushes.
From 2026-12-05 the work goes on under the account mounty (earlier sessions ran as chalkwalk).

- **2026-12-07, with the owner** (JOURNAL.md has the why):
  - *Bounce gestures* (f1820e2): KEEP + PLAY bounces the focused track (again: ends it); low keys
    held together under KEEP bounce together; KEEP + another track's key ends it there, the
    sources kept muted (a track with a sound is asked first). The strip and TRACKS' columns frame
    a key group (cyan, amber the focused member) and a bounce's sources (red).
  - *The unit's disk*: the owner's unit has the recorded TimGM6mb font (48 dB, 2.30 MB), which
    `make install` keeps through `local.mk` (untracked, `GM_FNT`; docs/GMFONT.md). Shelved modules
    are no longer installed or released (tools/shelved.py reads app/modfiles.h): ten came off, 285 KB
    is free with the font. SHUTTLE/DATA/RECOVER.CFG takes 576 KB: the next thing to look at if room
    runs short.
  - *wavetable*: every bank is made at start-up on the splash, through module ABI 2.5's
    `prepare()` (1.25 s on the unit with TimGM6mb; `prep_cycles`, peeked, times it), so a bank turned
    to plays at once. The font banks are made from a 2 s middle C played through tsf as gm plays it
    (gm's tsf set-up is now modules/gm/tsfhost.h, shared), 16 frames each, each averaged over its
    stretch of the note; the shared block is 1.8 MB (was 2.6). New `scan att` (the scan envelope's
    rise); the `scan` page holds the scan's rise, fall, LFO amount and rate; `lfo sync` is on
    `source`. tools/wtbanks.c measures what a font's banks hold. The owner listened: fine.
  - The unit runs 7222263's SHUTTLE.APP and 4fe640e's modules (all but the shelved). The unit
    suite hasn't run on them; acoustic_wt passes.
- **Module pages** (2026-12-06, built from the owner's notes, on the unit since 2026-12-07): module ABI 2.4
  tables (fm, fm2, wavedrum, lanes, weather: a row a page, walked by SELECT, drawn as one table, one
  tab `env 2`; fm's envelope drawn over its table), and one page order a stage for every module.
  [docs/design/2026-12-06-module-pages-design.md](docs/design/2026-12-06-module-pages-design.md)
  lists every module's pages and the calls made. `make test` ALL PASS 76; the unit build compiles.
- **Bounce and loops** (2026-12-06 night): a shared send bus is fed whenever the bounced tracks
  send to it (2c3b226); the loop engine costs 2.5 %, not the unknown 5 % a voice (d43d72a: three
  loops asked to confirm at 40 % real); a loop keeps its bars across stop and PLAY by its `phase`,
  a knob too (b86de49). bounce_unit passes on the unit with this app (RAM run).
- **Tests on the unit**, as of 17583a1 (the night of 2026-12-04): the unit suite
  (`make unit-test`, 29 scenarios) and perf_check pass, perf_check 3 of 3 twice. Run perf_check with
  plain python3, never under `hako test`: its child scripts need the port.
- **The unit** runs Hako (loader 0.2.0) with Shuttle installed (above). Songs on the unit are all scratch: the ones worth keeping are the demo set,
  `songs/demo/` (Faded Wire is DE000001, Lunar Maple DE000044).
- **Memory.** The modules have 18.7 MB (`tools/appmem.py`, in the host suite, fails under 16 MB). The
  songs' texts share a 2 MB space (`app/texts.h`).
- **The compiler.** The shared toolchain has Hako's dp2 and sched patches; `gcc-sms.patch` is built
  only in `work/gcc/inst` (3.5 GB, untracked). Measurements and the gaps left:
  [docs/COMPILER.md](docs/COMPILER.md).
- **Release and site.** `make release` writes the zip and the catalogue for Hako's Apps page;
  `make site` builds with no broken links. The Pages deploy and the wiki sync run only once the
  repository is public; `shuttle.chalkwalkmusic.com` is ready (website/static/CNAME).
- **Done lately** (2026-12-02 to 05; JOURNAL.md has the why): screen v2 (seven stages, blind rounds
  accepted, the soft box picker); SELECT; the latch as the `hold` module; modules in states (parked
  rooms, a state's own module's values by name in an `o` line); bounce among states; KEEP saves on
  release after 0.4 s; the picker's description and room; the panel's `key vel` (the set's list);
  late blocks on page changes found and fixed; the governor no longer cuts notes for a screen
  drawing in the slack.
- **Tools**: `tools/profile.py` and `tools/latelog.py` (why something is late or slow; TESTING.md),
  `tools/levels.py` (loudness per voice; LEVELS.md), `tools/lab_screen.py` and `tools/lab_menus.py`
  (captures for blind rounds in /home/programming/shuttle-blind/). The plans' ledgers (screen v2's
  rulings and deferred minors among them) are in `.superpowers/sdd/`, untracked.

## Next

**For the owner to decide** (details and options in `.autonomy/PLAN.md`, Questions and Decisions):
- Confirm what the night of 2026-12-04 did on its own: `key vel` on the set's list; the `o` line;
  the governor's no-wait rule; installing main on the unit.
- **A cued state launch into wavetable is a late block every time** (tests/unit/state_cued.py, not in
  SUITE). wavetable's load is judged not to fit, so it fades out, and at the bar that fade counts as
  late. Recommended: do its memory zeroing ahead and make the fade at the bar count as meant. The
  audio core, so not changed alone.
- **The panel above about 75 %**: every gesture can wait 1-4 s (the audio leaves the panel no floor).
  Recommended: keep the budget's question as the guard, and make it say the panel will be slow.
- **wavedrum is about 5 dB louder than drums** (LEVELS.md). Trim it or not.
- **The song list no longer names the list it shows** (`all songs`, `list C`): it lost its place with
  the old header in screen v2; the manual says nothing of it now.
- latch_to_hold's no-latch states (perhaps hold bypassed per state); separate send costs.

**From 2026-12-07**: the unit suite on what the unit now runs, with its headphone out on the
interface's inputs 1-2: 26 of 29 pass. looper_aux, sync_in and stereo need the interface's outputs
1-2 cabled to AUX IN as well (they heard nothing come back); run them when it is. pan_synth (new,
in SUITE) checks left and right with a synth instead: it passes. lanes_beat's first-page check was
the test's (now play: rate, gate, accent). wavetable's font banks sound fine to the owner
with both fonts; were they ever rough, find each snapshot's pitch before its DFT (vibrato and
detuned layers move the levels). `make catalogue` remakes docs/CATALOGUE.md. The lasting
key-group hint was skipped (the frames show the group).

**From the night of 2026-12-06** (`.autonomy/PLAN.md`): pause (gone by the grammar; back or not);
the looper's phase, as the bounce loop's (recommended).

**For the owner to try at the unit**: the new module pages (installed): fm's ops, matrix and env tables,
wavedrum's four tables, the stage tapped again to jump past a table, and the page orders (the
design note's calls). Then bounce (one per state) and KEEP on release. The cost estimate
was too cautious at about 50 % (2026-11-30 playtest): revisit the governor and the over prompt
(table, learned peaks, COST_BUDGET 750) with the compiler review below.

**Open from the owner's playtests** (2026-11-30, still to do):
- The songs' sort order isn't discoverable.
- Moving a track (a drone on T2 to T4).
- Tempo, key and a new song are a long way off; the set-flow work (2026-12-01) answered part of it.
- The overlay: circles to cut out for the black keys.
- wavedrum's table headers are hard to read (now four tables of four: check them).
- seq keys that play nothing, repro wanted (perhaps the REC-replace bug fixed in 8302496).
- Hako's app list: a link to each app's site and a screenshot (Hako's).
- tests/unit/scrolltest needs someone watching the unit (its README).

**Then** ([ROADMAP.md](ROADMAP.md)):
1. The compiler, when the owner wants it reviewed: the shared toolchain rebuilt with gcc-sms.patch,
   rain and weather tried with regmoves again, the cost table measured again (tools/bench.py), the
   governor and over prompt eased. Then conditional moves, if wanted (docs/COMPILER.md, gap 4).
2. Public: the repository public, Pages from Actions with the domain, the first release tagged and
   its catalogue on Hako's Apps page.
3. Phase 10 of the grammar, with the owner.

Ideas talked over, not decided: a track's twin (its bounce as a layer: ten voices from five tracks),
audio loop capture, a MIDI face.
