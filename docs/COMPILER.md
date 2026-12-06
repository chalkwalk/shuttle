<!-- SPDX-License-Identifier: MIT -->
# The modules' compiler

What was measured and changed in the C6x GCC that builds the modules, 2026-11-29 and 30. It was
kept in HANDOFF.md until 2026-12-05. The patches are Hako's (`hako/toolchain/`); the build that
uses them is Shuttle's Makefile.

**Where it stands (2026-12-05).** The shared toolchain (`hako/third_party/tic6x`, `--version`:
"GCC, hako: dp2 sched") has `gcc-c6x-dp2-cost.patch` and `gcc-c6x-sched.patch`; the Makefile adds
`-msms` and `-fmodulo-sched-allow-regmoves` when the compiler takes them. `gcc-sms.patch` (Hako
e05d962) is built only in a private tree, `work/gcc/inst` (`make HAKO_GCC=work/gcc/inst`); the
shared toolchain is rebuilt with it only on the owner's go (HANDOFF, Next). Not started: gap (4)
below, conditional moves in the C6x port.

## The record

pluck's cost (2026-11-29, 7e38fe8, PLUCK.MOD installed on the unit): 17 % less a block on
tools/modbench (84.6k cycles to 70.3k, four notes, L1 emptied), about 20 % less in the rack (the
engine's peak, struck again and again: 197-199 to 158-160 tenths of a %; four held notes about
+14 % of audio over idle). Most of it: plaits' strike filter, which runs on for ever, stops under
1e-14 (294 dB under the sound); a plain string runs staged (3 %); POLY_PAIRS dropped. The module's
README has the split.

The cost table measured again (2026-11-30, b86a305): tools/bench.py rewritten on tests/unit/shuttle.py
(loads by name into T1, 8 voices, USB MIDI on the lab's own port); every E and F row new but macro,
sampler and weather (bench.py can't set them up as their rows were: the commit says why).
tests/host/costs_check.py holds app/cost.h's copy equal to COSTS.CFG.

TI's compiler, tried for modules (2026-11-30; scratch in work/ti/, untracked: timod.py builds a module
with cl6x and TI's linker at the three bases, as elz_1's `make mods` did before ac312a8, mbti.py times
prebuilt modules in tools/modbench). Both /home/programming/ti-cgt-c6000_8.5.0.LTS and 8.3.15 build all
46 modules (C++14 is enough; GNU ld crashes on cl6x's objects, so TI's linker), about 30 % smaller.
modbench, L1 emptied, cycles a block, GCC / TI 8.5 (8.3.15 within a few % of 8.5 everywhere, terrain
and reverb 8.5's way): TI faster on plaits' poly engines (pluck 70.3k/46.2k, terrain 104.6k/70.8k,
chiptune 50.6k/41.3k, pd 75.7k/65.3k, fold 60.4k/53.7k), the beds (surf 20.4k/6.8k, fire 12.5k/4.9k,
rain 14.2k/6.8k, weather 16.7k/8.5k, organism 13.3k/8.0k, drone and wind -22 %) and some effects
(resonator 22.8k/9.8k, chorus 26.5k/16.0k, reverb 29.9k/20.0k, delay -10 %); slower on our C engines
shaped for GCC and some effects (polysaw +38 %, wavetable +21 %, fm2 +27 %, fm +61 %, acid +74 %,
modal +39 %, mallet +41 %, wavedrum +36 %, blow +83 %, drums x2, macro x2.6, drive x2.6, tape x2.4;
grains even). --opt_for_speed=5 --fp_reassoc=on -mt: under 3 %. The levels agree to the digit but
speech's (GCC 233966, TI 177466, the computer's GCC 43440: speech isn't deterministic across
platforms, unexplained). Not done: a `make TI_CGT=` option (a module's compiler chosen per module,
the faster; the cost table then per build), Shuttle's own code by TI, speech.

Why TI wins those (2026-11-30): GCC's C6x back end cannot software-pipeline a loop with float
arithmetic. Its SPLOOP pass (hwloop_optimize, gcc/config/c6x/c6x.cc, under -fmodulo-sched; the
generic -fmodulo-sched is turned off for this target) must split every multi-cycle instruction into
issue and shadow, and split_delayed_nonbranch splits only loads and integer multiplies ("We don't
handle floating point multiplies yet"; addsp/subsp/intsp, type fp4, not at all): one left and the
loop is given up. TI pipelines them: surf's wash loop 8 cycles a sample (ii = 8, the pole's mpysp +
addsp), GCC 33; its wave loop 11 against 64. -O3 -funroll-loops: 28 for the wash. Skewed by hand in C
(work/ti/skew/wash.c: each trip makes sample i+2's generator step, i+1's noise, pole 1 of i, pole 2
and the output of i-1; the same bits, checked over 1000 blocks): 16. Two ways on: skew the hot loops
of the beds and pluck so, or teach GCC's split to take fp4 and SFmode mpy4 (real_* twins of the float
patterns, as c6x-mult.md has for the integer ones; Hako already builds GCC with a patch of ours).
Scratch: work/ti/loops.py (a loop's cycles a trip from objdump -dl), work/ti/asm/ (TI's listings with
their pipeline notes).

GCC fixed instead (2026-11-30): hako/toolchain/gcc-c6x-sched.patch (Hako 1d7b402, on
Hako's origin; the table at its head). Found on the way: the schedulers before register allocation saw every
latency as zero (the reservations all name a side, which no insn has yet); with real ones
(`-mpre-latency`, the patch's default) fm2 -34 %, fm -21 %, resonator -23 %, fold -21 %. `-msms` (GCC's
swing modulo scheduler, each pipelined loop's values split between the A and B sides, SPLOOP on top
taking float loops) adds the beds: surf -59 % in all, rain -27 %, weather -23 %, wind -16 %. Every
module's output bit-identical to stock GCC's (tools/modbench built with -DMODBENCH_HASH: each row a
hash of the samples, not the level). The Makefile adds -msms when the compiler takes it, with
-mno-pre-latency for acid and chorus (+5 and +4 % otherwise); pluck stays 1 % slower. Built only in a
private tree, work/gcc/ (src: a copy of the shared gcc-15.2.0 with the patch; build: `make -j4
all-gcc`; inst: links to the shared toolchain with our cc1, cc1plus and driver: `make
HAKO_GCC=work/gcc/inst`). The shared third_party/tic6x is unchanged, so a normal build is as before.

The shared toolchain rebuilt with the patch the same day (the owner's go; the dp2-only one kept as
elz_1/third_party/tic6x-dp2): all 46 modules bit-identical to stock GCC's on the unit (pluck now -2 %:
libm rebuilt too). The cost table measured again with it (tools/bench.py; macro, sampler and weather
rows kept, their readings unusable); the host tests' over prompt answered where the new table brings
one; tests/unit/over_budget.py's scene rebalanced (fm, fm, wavetable, then blow: limit 3v; four
wavetables fit now). Host ALL PASS, the unit suite 23 of 23 (over_budget three times running). On
the unit for the owner's playtest: this build, app and modules, installed with `make install`.
Not reached:
surf's wash loop runs II 10 in SPLOOP against TI's 8 (the SPLOOP scheduler, greedy, gives up at 8 and 9).
The outliers against TI 8.5 looked at again (2026-11-30, TI's `cl6x -mw` report beside GCC's SMS
dumps): four gaps. (1) Out-of-SSA copies in a loop's latch (a biquad's rotated state) keep the loop
from being one block, so SMS skipped it: fire's and rain's band loops. hako/toolchain/gcc-sms.patch
moves them into the body (fire -17 %, organism -14 %, fm -4 %). (2) SMS took a store of x[i] to feed
the next iteration's load of x[i+1] (weather's cut filters 22 cycles a sample against TI's 12;
resonator 31 against 12); the same patch's --param sms-mem-distance=1 works it out from the
offsets, but on most loops the lower bound then leads SMS to worse schedules, so fire only (-21 %
in all). What still holds the weather filters is the auto-incremented pointer: its register can't
take SMS's register moves. (3) -fmodulo-sched-allow-regmoves, stock GCC's, off by default: surf
-17 %, organism -13 %, wind -8 %, resonator -7 %, in the Makefile now. (4) No conditional moves
in the C6x port (no movsicc/movsfcc, no float min/max), so a loop with an `if` or a clamp can't
be if-converted before pipelining and SMS skips it: pluck's string and limiter loops, chorus,
resonator's output, the weather ceiling. Not started (a day or two in c6x.md; predicate registers
are few). Everything measured with tools/modbench on the unit, every module's output hash the same.
gcc-sms.patch is built in work/gcc only (`make HAKO_GCC=work/gcc/inst`); the shared toolchain
waits for the owner's go to be rebuilt with it.
