// fm2: a six-voice two-operator matrix FM engine module (msdk/module.h): fm's engine
// (modules/fm/fmx.h) with two operators, for a cheaper voice. Built as C++, which keeps it
// the example that modules can be (fmx.h is C that is C++ too).
// SPDX-License-Identifier: MIT
#define FMX_OPS         2
#define FMX_NAME        "fm2"
#define FMX_TRIM        0.358f                  // 0.58 less 4.2 dB: as the old fm2, docs/LEVELS.md
#define FMX_INFO        "Two-operator matrix FM, 6 voices: each into the other and itself, " \
                        "an envelope each. Shelved: fm with two operators in use costs the same."
#include "../fm/fmx.h"
