<!-- SPDX-License-Identifier: MIT -->
# Roadmap

Open work only, most important first. What is done is in git and [JOURNAL.md](JOURNAL.md); where
the work stands today is [HANDOFF.md](HANDOFF.md).

## Next

1. **The unit suite green on Hako.** The scenarios moved from elz_1 and run under `hako test`;
   those whose words or menus the app has changed since they last passed (2026-11-23) are
   brought up to the app as it is (HANDOFF lists them).
2. **Public.** The repository on GitHub made public, the site live at
   shuttle.chalkwalkmusic.com (a DNS record, the owner's), the first release (`make release`) and
   its catalogue listed on Hako's Apps page.
3. **Phase 10 of the grammar, with the owner** ([docs/ux/PLAN.md](docs/ux/PLAN.md)): play it,
   the journeys' verdicts ([docs/CUJ.md](docs/CUJ.md)); replace while recording, punch-in effects
   and a fill designed together (D15), first sounds, the order of the TYPE list.
4. **On stage** ([docs/STAGE.md](docs/STAGE.md)): what is left of its stages (the USB host for
   gear, the clock, an upper MPE zone for a second MPE track).

## Later

- **A shared math library for modules**, at the next ABI change: `sinf`, `tanhf`, `expf`, `powf`
  offered once through `mod_host` instead of linked into each module. Smaller modules, one place
  to tune; a rebuild of every module, so it waits for an ABI change anyway.
- **The web build as a song librarian** (GOALS, the web build: a possible future goal):
  songs moved between the unit and the computer, edited by name.
- **Launcher 8's free-space answer** on the unit (Hako): the Apps page then refuses an install
  that won't fit before writing anything.
