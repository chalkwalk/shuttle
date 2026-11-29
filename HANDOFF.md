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

## Next

1. Public: the repository made public, Pages set to deploy from Actions with the custom domain,
   the first release tagged and its catalogue on Hako's Apps page (ROADMAP.md).
2. Phase 10 of the grammar, with the owner (ROADMAP.md).
