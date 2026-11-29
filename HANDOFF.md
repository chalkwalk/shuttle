<!-- SPDX-License-Identifier: MIT -->
# Handoff

## State (2026-11-28)

Shuttle has its own repository since 2026-11-28: the rack of the elz_1 project (part 4 and
7 there), renamed, on Hako as a submodule (`hako/`). The repository is private; it goes public with
its written history (ROADMAP.md) when the user says. Branch `build` holds the move, task by task
(elz_1 `docs/superpowers/plans/2026-11-28-shuttle-repo.md`).

- **Builds and tests.** `make test` says ALL PASS (host). The unit suite (`make unit-test`, Shuttle
  running from RAM): all 23 scenarios and perf_check pass (2026-11-28).
- **The modules' memory** is 19.7 MB again (`tools/appmem.py`). On 2026-11-27 eight fixed copies
  of a song as text took 5 MB from it and a new song's fifth wavetable found no room, unseen until
  the unit suite ran here. The texts now share a 2 MB space (`app/texts.h`;
  docs/design/2026-11-28-text-space-design.md).
- **The unit** runs Hako (loader 0.2.0, launcher 8 since 2026-11-28, STOCK the default) and
  Shuttle installed from its catalogue; the example apps are off its disk. The rack's songs are
  converted (`tools/convert_rack.py`, from elz_1 `work/unit-backup-2026-11-28/`, never written to):
  Faded Wire is `SHUTTLE/DATA/PATCH/00000002.CFG`, its three scenes play.
- **Release.** `make release` writes `work/release/shuttle-VERSION.zip` and `work/site/run/` (the
  catalogue for Hako's Apps page); the recorded GM font fits beside STOCK (docs/GMFONT.md).
- **The site** builds (`make site`) with no broken links; CI (`.github/workflows/`) is written and
  has not run yet (the repository has no GitHub remote yet). The domain is ready:
  `shuttle.` is a CNAME to `chalkwalk.github.io` (website/static/CNAME), live once Pages publishes.

## Next

1. The rest of the move (the plan's Tasks 10-11): the written history, then elz_1 trimmed (with
   the user). Hako's new commits (to 85b8ad1) are pushed before Shuttle, on the user's word.
2. ROADMAP.md, "Before going public".
