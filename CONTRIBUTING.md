<!-- SPDX-License-Identifier: MIT -->
# Contributing

Thank you. Shuttle is opinionated on purpose (PRINCIPLES.md): one way to do each thing, a small
grammar that composes. A change to how it plays should be argued from PRINCIPLES and checked
against the journeys in docs/CUJ.md.

- **Bugs:** say what you ran (`hako hello` prints the build), what you did on the panel and what
  you heard or saw. A screenshot (`hako screen shot`) or the song file helps.
- **Modules** are the easiest way in: [modules/README.md](modules/README.md). A module comes with
  its host test, its cost measured on the unit (`tools/bench.py --engines NAME`, its rows into
  app/COSTS.CFG and app/cost.h, which the host suite holds equal) and a line in docs/CATALOGUE.md.
- **Changes:** one idea a pull request. `make test` must end in `ALL PASS`; a change to anything
  that runs on the unit says how it was tried there (`make unit-test`, or by hand).
- **Style:** C99 for the app, C++17 allowed in modules, the surrounding code's layout, comments
  that say why in short plain sentences, an SPDX line in every new file. No heap on the unit.
- **Clean room:** nothing from Sonicware's firmware: no bytes, addresses or artwork.
- **Licence:** contributions are MIT, as the rest. Code from others keeps its own licence and is
  listed in THIRDPARTY.md; nothing GPL runs on the unit.
