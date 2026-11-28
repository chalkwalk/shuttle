<!-- SPDX-License-Identifier: MIT -->
# Journal

The story: what was tried, what failed, why things are as they are. Newest last. Read it before
"simplifying" something that looks odd.

## Before this repository

Shuttle began, on 2026-10-29, as the **rack**, one of the apps of the elz_1 project (a
reverse-engineering and custom-firmware project for the ELZ_1, private). It grew there into the
five-track instrument this README describes: the module ABI, the chain per track, the cost line
and the governor, the grammar's rethink (2026-11-16, docs/ux/PLAN.md), the looper and the
bounce, songs by name, the second deck, song lists. The reasons behind each of those are in the
design documents in `docs/` and `docs/design/`, which came across with the code.

In November 2026 the platform under it (the loader, the launcher, the SDK, the `hako` command)
became its own clean-room project, **Hako**, and the rack, renamed **Shuttle**, moved into its
own repository on Hako's SDK, with Hako as a git submodule (2026-11-28).

## The written history

This repository's history was written at the move: a few commits, each built and tested from
its own files, in the order the parts grew (the modules and their SDK, the app, the tests, the
web build, songs, the documents). They are not the day-to-day commits of elz_1, which stay
there, and their dates are the days those parts reached the state committed. One thing is
anachronistic on purpose: every commit builds on the Hako submodule of the move, though most of
the work was done on elz_1's own SDK before Hako existed. The submodule is what a checkout of
any commit can build with.

## 2026-11-28: on Hako

- **The rename.** "rack" was the app's working name; it became Shuttle in the code, on the
  screen (the splash says "Shuttle on Hako") and on the disk (`SHUTTLE/`, `SHUTTLE.CFG`,
  `SET.CFG`). Shuttle never reads `RACK/`: old songs come across once with
  `tools/convert_rack.py` (songs/README.md).
- **The demo songs** are files in `songs/demo/` with ids from `DE000001`, so copying them never
  replaces an owner's songs, which count up from `00000001`; the song counter jumps past them.
- **Path buffers** grew from 40 to 64 bytes (`PATH_LEN`): `1:/SHUTTLE/DATA/PATCH/...` is longer
  than the rack's paths, and the trash test overflowed the old ones.
- **"No modules"**: with no `SHUTTLE/MODULES/` Shuttle starts silent and says
  "no modules in SHUTTLE/MODULES" on the status line (40 characters, checked to fit the screen).
- **The unit scenarios** moved to `tests/unit/` and run under `hako test`, which holds the unit's
  MIDI port for the whole run. A script that ran another as its own process (perf_check,
  sampler_unit's sendsample) waited forever for the port: perf_check now runs after the suite on
  its own, and sendsample is called in the same process.
- **The release** measures its room on a disk made like the unit's, beside Hako's files and the
  stock synth's file. Hako's default disk no longer carries its example apps (the owner: they
  only take room). With the recorded TimGM6mb font, about 650 KB stay free beside STOCK
  ([docs/GMFONT.md](docs/GMFONT.md)); the plan had guessed it wouldn't fit.
