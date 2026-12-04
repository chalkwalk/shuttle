<!-- SPDX-License-Identifier: MIT -->
# Roadmap

Open work only, most important first. What is done is in git and [JOURNAL.md](JOURNAL.md); where
the work stands today is [HANDOFF.md](HANDOFF.md).

## Next

1. **Public.** The repository on GitHub made public, the site live at
   shuttle.chalkwalkmusic.com (a DNS record, the owner's), the first release (`make release`) and
   its catalogue listed on Hako's Apps page.
2. **Phase 10 of the grammar, with the owner** ([docs/ux/PLAN.md](docs/ux/PLAN.md)): play it,
   the journeys' verdicts ([docs/CUJ.md](docs/CUJ.md)); replace while recording, punch-in effects
   and a fill designed together (D15), first sounds, the order of the TYPE list.
3. **On stage** ([docs/STAGE.md](docs/STAGE.md)): what is left of its stages (the USB host for
   gear, the clock, an upper MPE zone for a second MPE track).

## Later

- **Templates** (GOALS P5; the screen v2 design left them for after it): any saved song started
  from with its chains and sounds, its phrases, loops, states and scenes emptied, and no new file
  format. (A proposal, not yet confirmed by the owner.)
- **Modules in states** (the owner's play test, 2026-12-03): a state keeps which module each stage
  holds, so a scene or state can change a track's VOICE (or any stage) instantly. Every module a
  song uses stays loaded (code once a file; a parked one costs memory, not CPU); the ceiling is the
  song's module room (3 MB a deck today), shown on the song page, not a count. A swap changes only
  the state you are in until KEEP; at a switch held notes move to the new module and a parked
  effect's tail is cleared; a glide between two modules switches at the half; the estimate counts
  each track's dearest state; cueing loads them all behind. After `hold`
  (docs/design/2026-12-03-hold-design.md), with its own design.
- **The panel's velocity** (GOALS P12): a velocity you set for the panel's keys, in place of the
  fixed 100, as one of Shuttle's settings (the owner's pick); `accent`, which shapes velocity from
  the music, play-tested with it.

- **A shared math library for modules**, at the next ABI change: `sinf`, `tanhf`, `expf`, `powf`
  offered once through `mod_host` instead of linked into each module. Smaller modules, one place
  to tune; a rebuild of every module, so it waits for an ABI change anyway.
- **The web build as a song librarian** (GOALS, the web build: a possible future goal):
  songs moved between the unit and the computer, edited by name.
