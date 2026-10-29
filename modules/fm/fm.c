/* fm: a six-voice matrix FM engine module (msdk/module.h) of up to four operators: every
 * operator modulates every other, and itself, by an amount either way, and goes to the output
 * by an amount; an envelope each. Only the operators in use cost (fmx.h): two cost what fm2
 * did, which is why fm2 is on the shelf (docs/CURATION.md). Until 2026-11-05 it was fm4; songs
 * naming fm4 load it (Shuttle's renamed[]). The amounts are Shuttle's grid. In place of the
 * old fm4's eight algorithms (2026-11-02): those are grids too (a stack is 4>3, 3>2, 2>1, out 1).
 * SPDX-License-Identifier: MIT */
#define FMX_OPS         4
#define FMX_NAME        "fm"
#define FMX_TRIM        0.45f                   /* 0.58 less 2.2 dB: as the old fm4, docs/LEVELS.md */
#define FMX_INFO        "Matrix FM, 6 voices, up to four operators: any into any, either way, " \
                        "an envelope each; only those in use cost. Bells, keys, basses, brass."
#include "fmx.h"
