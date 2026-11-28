<!-- SPDX-License-Identifier: MIT -->
# The site

shuttle.chalkwalkmusic.com, built with [Docusaurus](https://docusaurus.io/) (Node 20 or later).

    make site            # the pages from the repository's documents, then website/build/

- `docs/intro.md`, `docs/install.md` and `docs/try.mdx` are written here.
- `docs/manual.md`, `tutorial.md`, `songs.md`, `gm-font.md` and `modules.md` are made by
  `tools/sitedocs.py` from `docs/MANUAL.md`, `docs/TUTORIAL.md`, `songs/README.md`,
  `docs/GMFONT.md` and `docs/MODULES.md`, and are not tracked: edit the documents, not them. Links
  to other synced documents stay links between pages; links to anything else in the repository
  go to GitHub.
- `.github/workflows/deploy.yml` publishes `website/build` with `work/web` (`make web`) at `/try`
  and `work/site/run` (`make site-files`: `catalogue.json` and the `SHUTTLE` folder it names, for
  Hako's Apps page) at `/run`. `wiki-sync.yml` copies the pages to the GitHub wiki.
- `npm run start` in `website/` serves it with live reload while writing (run `tools/sitedocs.py`
  first).
