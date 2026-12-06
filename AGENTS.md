<!-- SPDX-License-Identifier: MIT -->
# AGENTS.md: Shuttle orientation

`CLAUDE.md` and `GEMINI.md` are symlinks to this file. If this checkout sits in a workspace with
its own `AGENTS.md`, that one comes first.

Shuttle is a five-track instrument for the Sonicware ELZ_1, an app for
[Hako](https://hako.chalkwalkmusic.com) (the platform: loader, launcher, SDK, the `hako`
command), which is a git submodule at `hako/`. Read [README.md](README.md) first (the
player's view), then this.

| Part | Lives in | Read first |
|---|---|---|
| The app | `app/` (C99, on Hako's SDK) | [app/README.md](app/README.md), [DESIGN.md](DESIGN.md) |
| The module SDK and the modules | `msdk/`, `modules/` (C++17 allowed) | [modules/README.md](modules/README.md), [docs/MODULES.md](docs/MODULES.md) |
| Tests | `tests/host/` (`make test`), `tests/unit/` (`make unit-test`) | [docs/TESTING.md](docs/TESTING.md) |
| On the computer | `tools/hostrack/` (the desktop and web builds), `tools/` | the comment at the top of each tool |
| Songs | `songs/` (the demos, the converter) | [songs/README.md](songs/README.md) |
| The site | `website/` (Docusaurus; shuttle.chalkwalkmusic.com, with `/try`) | `website/README.md` |

## The documents, in order for new work

**PRINCIPLES -> GOALS -> DESIGN -> ROADMAP -> HANDOFF.** `HANDOFF.md` says where things stand;
rewrite its State and Next when you stop. `JOURNAL.md` is the story; read it before
"simplifying" something that looks odd. The grammar is [docs/ux/PLAN.md](docs/ux/PLAN.md); check
a panel change against [docs/CUJ.md](docs/CUJ.md).

## Ground rules

- The unit is real hardware with someone's headphones on it. Run builds from RAM (`make run`)
  first; install after (`make install`). Shuttle writes only in its own folder; flash nothing.
  Never switch SYNC OUT on (`clk out` SYNC): it is the headphones' jack. Keep sounds short and
  moderate. Record only the unit's own audio (the interface's inputs 1-2), never microphones;
  no cameras.
- Songs on the unit are scratch; tests may overwrite them. The songs worth keeping are the demo
  set (`songs/demo/`). Never touch the launcher or the unit's BOOT, PRESET and SYSTEM files.
- A shared unit: set Hako's `HAKO_LOCK` (and `HAKO_AUDIO`, `HAKO_AUDIO_CHANNELS` for listening);
  in the shared workspace its `AGENTS.md` gives the values (the device `elz1`).
- Host tests: `make test`, last line `ALL PASS: N tests`, nothing less. On the unit:
  `make unit-test`, last line `ALL PASS`.
- `export TMPDIR=$PWD/work/tmp` before builds and tests on a shared machine; builds `-j4`.
  `work/` is not tracked; `hako/third_party/` holds Hako's compiler.
- Hako is upstream: a change Shuttle needs in the SDK or the tools is Hako's commit, in Hako's
  repository with Hako's tests, then the submodule moves (PRINCIPLES §10).
- Code: C99 for the app and the SDK, C++17 allowed in modules (GCC); no heap on the unit;
  comments say why, in short plain sentences; match the surrounding code; an SPDX line in every
  new file.
- Nothing of Sonicware's: no bytes, addresses or artwork of the stock firmware.
- MIT for our code; code from others keeps its licence and is listed in THIRDPARTY.md. No GPL
  in what runs on the unit.
- Until the first public release there is no backward compatibility (PRINCIPLES §9).
