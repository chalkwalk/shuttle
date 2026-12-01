/* SPDX-License-Identifier: MIT */
/* Step lengths for the step modules (seq, melody) and the host: note values in ticks (24 a
 * quarter), longest first, the dotted ones and the triplets in their places (the owner,
 * 2026-12-01). A parameter "step len" holds the index. A song from before saved "rate" (-4..5:
 * 4/1 2/1 1/1 1/2 1/4 1/8 1/8T 1/16 1/16T 1/32); the host turns it into "step len" as it loads
 * (remapped[] in Shuttle's app/modfiles.h). */
#ifndef STEPRATE_H
#define STEPRATE_H

#define STEP_LENS       16
#define STEP_LEN_DEF    13                  /* 1/16 */
static const unsigned step_len_ticks[STEP_LENS] = { 384, 192, 96, 72, 48, 36, 32, 24, 18, 16, 12, 9, 8, 6, 4, 3 };
static const char *const step_len_name[STEP_LENS] = { "4/1", "2/1", "1/1", "1/2.", "1/2", "1/4.", "1/2T", "1/4", "1/8.",
                                                      "1/4T", "1/8", "1/16.", "1/8T", "1/16", "1/16T", "1/32" };

/* index i's ticks; out of range, the default's */
static unsigned step_len(int i) { return step_len_ticks[i < 0 || i >= STEP_LENS ? STEP_LEN_DEF : i]; }

#endif
