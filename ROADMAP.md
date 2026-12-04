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
- **Modules in states, what is left** (built 2026-12-04, docs/design/2026-12-04-modules-in-states-design.md):
  the song's module room shown on the song page; a parked module's values matched by name (today by
  place: a module that gains or moves a parameter would misplace a state's values). (A big effect's switch was measured on
  2026-12-04: delay's 576 KB zeroed at a launch makes no late block, tests/unit/state_fx.py.)
- **The panel's velocity** (GOALS P12): a velocity you set for the panel's keys, in place of the
  fixed 100, as one of Shuttle's settings (the owner's pick); `accent`, which shapes velocity from
  the music, play-tested with it.

- **A shared math library for modules**, at the next ABI change: `sinf`, `tanhf`, `expf`, `powf`
  offered once through `mod_host` instead of linked into each module. Smaller modules, one place
  to tune; a rebuild of every module, so it waits for an ABI change anyway.
- **The web build as a song librarian** (GOALS, the web build: a possible future goal):
  songs moved between the unit and the computer, edited by name.
