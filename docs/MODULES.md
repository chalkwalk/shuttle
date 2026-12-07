# Writing a module

A module is an engine, an effect or a MIDI processor in a file of its own (`NAME.MOD`)
that the [Shuttle](../app/README.md) loads at run time. It is built against one header,
[`msdk/module.h`](../msdk/module.h) (MIT), and licensed however its author likes; Shuttle
shows the licence on the module's page. See [Hako's SDK](https://hako.chalkwalkmusic.com/docs/sdk) for where modules
fit.

## Quick start: on the computer, with only gcc

No unit and no cross-compiler are needed to write a module, check it, hear it and play it:

    cp -r modules/tremolo modules/wobble       # then: rename the file wobble.c, and .name = "wobble"
    make work/host/modcheck && work/host/modcheck wobble       # the checks any module must pass
    make deskrack && work/host/deskrack -s voice=pluck -s fxa=wobble -n 60 out.wav   # hear it
    make web                                   # Shuttle in a browser, wobble in its lists (emcc)
    tests/host/run.sh                          # everything; the last line must say ALL PASS

Every folder in `modules/` is picked up by these, with nothing to list. For the unit, build it with
the C6x compiler (Building, below: `make work/modules/wobble.MOD`) and send it
(`hako install work/modules/wobble.MOD --as SHUTTLE/MODULES/WOBBLE.MOD`).

**Out of the tree**, in a folder or repository of its own, `msdk/module.mk` does the same two jobs:

    make -f /path/to/shuttle/msdk/module.mk      # modcheck on the computer (gcc)
    make -f /path/to/shuttle/msdk/module.mk mod  # build/NAME.MOD for the unit (the C6x GCC)

NAME is the folder's name, SRC its `.c` and `.cpp` files, FLAGS any `-I`/`-D` for both builds;
the unit's build is the tree's own (the same sources give the same `.MOD`, byte for byte).

**A module is native code with the whole unit.** It runs on the DSP beside Shuttle, with no
isolation: after a crash the launcher comes back and the set is restored, but nothing stops one. Load only modules you trust or built yourself.

## The smallest one

`modules/tremolo/tremolo.c` (in the tree, and checked by `make modcheck` with the rest: copy
that folder to start one):

```c
/* tremolo: an amplitude LFO effect. SPDX-License-Identifier: MIT */
#include <math.h>
#include "module.h"

enum { P_RATE, P_DEPTH, NP };

static const struct mod_param params[NP] = {
    { "rate",  "Hz", 0.1f, 20, 5, MOD_EXP },
    { "depth", "%",  0, 100, 50,  MOD_LIN },
};

struct state {
    float p[NP];
    float phase;
};

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;                  /* zeroed by the host */
    unsigned i;
    (void)host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    return 1;
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    if (i < NP)
        s->p[i] = v;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float inc = s->p[P_RATE] / MOD_RATE, depth = s->p[P_DEPTH] / 100.0f;
    unsigned i;
    for (i = 0; i < n; i++) {
        float g = 1.0f - depth * 0.5f * (1.0f + sinf(6.2831853f * s->phase));
        left[i] *= g;
        right[i] *= g;
        if ((s->phase += inc) >= 1.0f)
            s->phase -= 1.0f;
    }
}

const struct mod_desc module_desc = {     /* fields by name: the rest are 0, "none" */
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_EFFECT,
    .name = "tremolo", .author = "your name", .licence = "MIT",
    .state_size = sizeof(struct state), .nparams = NP, .params = params,
    .create = create, .set_param = set_param, .process = process,
    .info = "The volume swung by an LFO: rate and depth. The template to copy (modules/tremolo).",
};
```

Then:

    make work/modules/tremolo.MOD                    # or make modules: every modules/*/
    hako install work/modules/tremolo.MOD --as SHUTTLE/MODULES/TREMOLO.MOD   # onto the unit

and in Shuttle, EFFECTS then TYPE until it shows `tremolo`. (Or copy the file to
`SHUTTLE/MODULES/` on the USB disk and eject.)

## The rules

- **One export**: `const struct mod_desc module_desc`. In C++ it is
  `extern "C" const mod_desc module_desc`. The linker keeps it and whatever it reaches.
- **State**:
  - It lives in the memory `create()` gets: `state_size` bytes, 8-aligned, zeroed.
  - No heap and no writable statics that two instances would share: Shuttle runs several
    instances of a mono engine from one image.
  - Big buffers (delay lines, samples) belong in the state too. The pool is about 21 MB.
- **Nothing of the host's but `mod_host`**: `log`, `millis`, and `midi_out` for MIDI
  processors. The C library (`sinf`, `memcpy`, ...) is linked into the module itself.
- **C++ is fine**: classes, templates, virtual functions, placement `new` (to set up an
  object with virtual functions inside the state). Not allowed:
  - static constructors: `mkmod.py` refuses `.init_array`, so construct in `create()`;
  - exceptions;
  - `new`/`delete`.
- **Audio**:
  - Blocks of 64 frames (`MOD_BLOCK`) at 48 kHz (`MOD_RATE`), float, nominally ±1.
  - `render()` writes its output and `process()` works in place.
  - Each block is 1.33 ms for everything; Shuttle's `cpu` line shows the share used.
- **Parameters**: floats in their own ranges.
  - `MOD_LIN` moves 1 % of the range per encoder detent.
  - `MOD_EXP` moves a sixteenth of an octave (min > 0).
  - `MOD_INT` moves by 1.
  - `set_param()` can come at any time between blocks, and again after a reload, with
    the values Shuttle kept.
  - `label(param, value)`, optional: a word for the value ("Dorian", "snap"), shown in
    place of the number; six letters fit a cell. Return 0 for the number.
    `modules/scale` is the example.
  - A module that changes a parameter itself (a step recorded) tells the host with
    `host->param_out(host->host_ctx, param, value)` (it may be 0 on a test's host):
     Shuttle keeps it, so the screen shows it and a saved patch has it; it does not call
    `set_param` back. Up to ABI 15 a song kept only parameters, so whatever a module should
    remember was one (`modules/seq`'s steps are 64 of them, packed into floats).
  - **Its own state** (optional): `save(mem, buf, max)` writes up to
    `MOD_STATE_MAX` (1024) bytes and returns how many; `load(mem, buf, n)` gets them back
    after `create()` and the parameters, when a song loads or a track goes back. The song
    keeps them as a `z` line (hex). Both run between audio blocks: keep them short. `load`
    must take any bytes without harm (a song file can be edited by hand). Give both or neither.
  - **Songs keep values by name** (2026-11-11): each module's line in a song has an `n` line
    after it, the names of its values in order. A module of yours may add, remove, rename or
    reorder parameters between versions: a song made with the old one gives each value to the
    parameter of that name, drops those gone, and the new ones start at their defaults. A
    rename loses that value, so rename rarely. Names are unique within a module and have no
    `|` (modcheck fails either). Songs from before the `n` lines load by place, as they did. A
    state with a module of its own keeps its values' names the same way, in an `o` line.
  - A **hold**: a parameter flagged `MOD_P_HOLD` (or one named `freeze` or `hold`), `MOD_INT`, 0-1
    (`modules/reverb`'s freeze). Since the rethink it is a knob on the module's page like any other:
    put it on a page the player reaches (the gesture that flipped it, a stage held + TAP, was cut).
- **Notes** (engines): `note_on(note, velocity)` and `note_off(note)`. A monophonic engine
  sets `MOD_F_MONO` in `flags`, and Shuttle then runs voices of it (MIX, `voices`).
- **MIDI processors**:
  - Every message comes to `midi_in()`; send on with `host->midi_out(host->host_ctx, ...)`.
  - `tick(n)` advances time by n frames (a block, or part of one).
  - `clock(event, arg)`, optional: the host's clock (`hako/sdk/clock.h`), 24 ticks a quarter
    note: `MOD_CLK_TICK` (arg: the tick's length in frames), `MOD_CLK_START`,
    `MOD_CLK_STOP`. The host calls `tick()` up to each event's frame first, so a step taken
    on a tick lands at its frame. While the transport runs (`host->time->running`) a module
    should step on the ticks (on `pos`'s grid), so it plays in phase with USB MIDI clock and
    SYNC IN; while it is stopped, on its own at the host's tempo (`msdk/modtime.h`:
    `mt_running`, `mt_tick_len`), from the first key. `modules/euclid` is the example.
  - `pos(mem, what)` (optional): where the module is (its own meaning), for the
    host to show as it plays; euclid gives the rhythm's step (0) and the pattern's (1).
  - `voices(mem, n)` (optional, polyphonic engines): new notes on no more than
    n voices, so the host can bound what a track costs (Shuttle's MIX `voices`); polysaw,
    wavetable and fm have it.
  - `host->seed`: where this instance's randomness starts, from the set's seed: start an RNG
    in create() with `mod_seed(host)`.
  - `host->shared(host_ctx, size)` (may be 0): one block of memory for every
    instance of the module, kept from song to song (until the module files change), zeroed
    the first time. For tables that cost much to make and are the same for all: wavetable
    keeps each bank there once built, so its create takes 59 ms once instead of every time.
    Put a magic word in it and check it; work without it when it is 0.
  - `prepare(mem)` (2.5, optional): the rest of that costly work, done at start-up while the
    splash is up. Shuttle calls it on the first instance it makes, again and again until it
    returns 100; do a piece of a few ms each call and return the percent done, which moves the
    splash's bar. wavetable makes every bank there (about 2 s), so a bank turned to plays at
    once. A host that never calls it is fine: make things as they are asked for.
  - `host->time` (0 on a test's host), the host's timeline, the same for
    every module: `running`, `pos` (the song position, ticks from bar 1; in
    `clock(MOD_CLK_TICK)` the tick's own), `tick_len` and `bpm` (the tempo), and the
    patch's meter (`meter` beats of `unit` 4 or 8, MIX's `meter` and `unit`). A sequencer
    that takes its step from `pos` plays on in place after a pause (`MOD_CLK_CONTINUE`)
    and after the computer's Song Position, and agrees
    with every other module where the bar is (`modules/euclid`, `seq`, `metric`'s
    "patch" meter). Effects can take a synced time from `tick_len`.
  - CCs reach engines and effects through `cc()`, if they have one.
  - **The record seam** (`record(mem, verb)`, optional; `docs/ux/PLAN.md` 2.4): a module that
    records sets `MOD_F_REC_NOTES` (a sequencer, on SOURCE) or `MOD_F_REC_AUDIO` (a looper, on
    VOICE) and gives `record`. Shuttle owns the record act: its REC button, the grid, the
    count-in, the LED and the messages; it tells the module what to do and the module returns
    its state after (`MOD_RS_IDLE`, `ARMED`, `RECORDING`, `DUBBING`, with `MOD_RS_TAKE` or'd in
    while a take can be undone). The verbs: `MOD_REC_STATE` (only asks, every block: keep it
    cheap), `ARM` (waiting for the grid or PLAY), `START` (on the grid line: a first take on an
    empty module, whose length the recording sets, else an overdub that adds), `END` (a first
    take at the end of its bar; armed: not after all), `WIPE` and `WIPE_END` (NO held: what
    passes is wiped; a note played meanwhile takes only that note), `KEEP_LAST` (keep what was
    just played) and `RESTORE` (wiping: what the wipe took comes back; else the last take
    undone). A verb that doesn't apply is ignored. No button reaches a module. `modules/seq` is the example.
  - Shuttle has two MIDI stages: SOURCE, which plays (`euclid`, `melody`), and MIDI FX
    after it, which changes what it plays (`scale`; up to three in a chain, each one's output
    the next one's input). Any MIDI module may be the source;
    set `MOD_F_MFX` in `flags` for one that belongs in MIDI FX too (it only offers those).
  - `info`: what the module does in a sentence or two (up to ~110 characters), shown while
    choosing it.
  - `npages`, `page_map`, `page_names` (optional): the module's
    pages for the panel's four knobs, so the four that matter come first without reordering
    `params`. `page_map[4 * p + k]` is the parameter on knob k
    of page p, `MOD_PAGE_NONE` for an empty knob; `page_names[p]` is shown in the header
    (six letters or so). Every parameter should be on some page (Shuttle's host test checks
    it). `npages` 0: the parameters in order, four a page, as before. `modules/fm` has one.
    **Page 1 is the four knobs a player turns on stage**, not the ones set once: `drone` opens
    on tone, motion, choir, breath, not root and octave; an effect's `mix` goes last, since on a
    send it is the return, held at 100. A page called `env` may name its knobs `e.pitch` and
     Shuttle shows `pitch` there. (The review, 2026-11-11; `drone`, `organism`, `acid`,
    `polysaw`, `resonator`, `chorus`, `drive`, `reverb` and `pluck` were reordered for it.)
  - `grid_first`, `grid_rows`, `grid_cols` (optional): pages
    `grid_first` .. `grid_first + grid_rows - 1` are one table, a row a page, its four knobs
    the columns. While one of them is shown Shuttle draws them all, the row being turned lit,
    rows named by `page_names`, columns by `grid_cols` (four names, or 0 for 1-4). For an
    amount from each of several things to each of several (an FM matrix, a mixer); the knobs
    and paging are as on any page, so a module's controls stay Shuttle's. (`fm` had one
    until 2.1: five pages for its matrix; it uses a pick page now.)
  - `npicks`, `picks` (optional, 2.1): pick pages, for a table of things too many for a page
    each. On a pick page encoder 1 is a chooser, an ordinary parameter of the module (`MOD_INT`,
    0 .. n-1, named by `label()`, ignored by the module), and encoders 2-4 set what it chose:
    `map[3 * c + k - 1]` for choice `c`, knob `k` (`MOD_PAGE_NONE`: none; `MOD_PICK_ALL`: every
    choice's parameter on that knob, moved together by the same detents). Shuttle draws the
    choices as a table under the knobs, the one chosen lit: with `cols` > 1 rows of choices,
    each cell knob 2's value (rows named by `row_names`, columns by `col_names`); with `cols` 1
    a row a choice and knobs 2-4's values across. Give the page map the first choice's
    parameters on knobs 2-4, for a host before 2.1. A chooser is never an LFO's target, nor
    the knob touched last. `modules/fm` (`fmx.h`, the user's design 2026-11-18) has three:
    `matrix` (20 cells: the amount, and the sustain of the operator it comes from), `ops`
    (ratio, fine, detune) and `env` (attack, decay, release; `all`). `modcheck` checks them.
  - `status` (optional): 1 + the parameter shown in the header beside the stage's
    name (macro's model).
  - `cost(mem)` (optional): the share of the module's measured
    cost (COSTS.CFG) its current settings need, in thousandths; 0 or 1000: all of it. Shuttle's
    estimate and over-budget prompt scale the table by it. `fm` reports the operators in use
    (1000, 770, 571, 325 for four to one, measured with elz_1's `tools/scenarios/archive/fm_ops.py`). Measure
    the shares on the unit; don't guess them (PRINCIPLES §4).
  - `version`: yours, from 1 up (0: none). The name stays the module's identity;
    one of your own outside this repository takes a prefix of yours.
  - `cost_m[5]` (optional): the cost you measured on the unit with `tools/bench.py`,
    tenths of a % of a block: an engine's with 0, 1, 2, 4 and 8 notes, an effect's in `[0]`. 
    Shuttle's own table (COSTS.CFG) comes first; without either it assumes 5 % until it learns.
  - **A parameter's `flags`** (the byte after `curve`), so Shuttle
    knows what it is without guessing from its name:
    - `MOD_P_HOLD`: your hold or freeze (0 or 1, MOD_INT). The flag says what it is; Shuttle has
      no gesture for it since the rethink, so keep it on a page.
    - `MOD_P_HIDDEN`: on no page, Shuttle does its job (poly.h's `volume`: the mixer's). Give a
      `page_map` that leaves it out; modcheck fails one on a page, or hidden with no map.
    - `MOD_P_NO_GLIDE`: a glide to a state switches it halfway, as a stepped one.
    - `MOD_P_NO_STATE`: states and scenes leave it where it is: set once.

## The ABI: what stays

A module says which version of `msdk/module.h` it was built for (`abi` in its descriptor):
`MOD_ABI`, major.minor in one word (`0x200` is 2.0, `0x201` 2.1, `0x202` 2.2, `0x203` 2.3, `0x205` 2.5). The promise, for module authors:

- **A module keeps working within its major.** Shuttle runs every module from `MOD_ABI_MIN`
  to `MOD_ABI` (2.0 to 2.5 now) and refuses others with a reason on screen ("built for another
  ABI"). A minor only **adds at the end** of `mod_desc`, `mod_host` and `mod_time`; nothing is
  moved, retyped or given a new meaning, so a module built for 2.0 keeps working on 2.1.
- **The host reads nothing past where your descriptor ends.** Once `MOD_ABI` passes 2.0, every
  field a minor adds is read only when the module's `abi` is at least that minor, and every
  optional entry point is checked for 0.
- **Your module checks the host's.** What `mod_host` and `mod_time` gain after 2.0 must be read
  after `host->abi >=` the minor that added it.
- **A new major is a clean break**, and a decision for the user, written here and in the
  JOURNAL, never a side effect. 2.0 was one (2026-11-16, `docs/ux/PLAN.md` D9): it began again
  from ABI 16, the release ABI, with `mod_desc.button` and the record CCs gone and the record
  seam in their place; everything 3-16 added is in 2.0, so no module checks for it.

| ABI | Added |
|---|---|
| 2.0 | ABI 16 as it was (below), with `mod_desc.button` replaced by `mod_desc.record` (the record seam) and `MOD_F_REC_NOTES`, `MOD_F_REC_AUDIO`; `MOD_BTN_*` and the record CCs (`MOD_CC_CLEAR`, `UNDO`, `EDIT`, `RUB`) gone |
| 2.1 | `mod_desc.npicks`, `picks` (`struct mod_pick`, `MOD_PICK_ALL`): pick pages (2026-11-18) |
| 2.2 | samples (2026-11-22, `docs/design/2026-11-22-sampler-design.md`): `mod_host.sample` (a source's audio, `struct mod_sample`, read-only, from Shuttle's pool) and `show` (the stretch being edited, for Shuttle to draw); `mod_desc.source` (a source changed: stop its voices) and `chop` (`MOD_CHOP_*`, the chop Shuttle runs); `MOD_F_SAMPLES` (Shuttle keeps the module's `MOD_SOURCES` sources and gives it a SOURCE page); the slice table's record in `msdk/slices.h` |
| 2.3 | pictures (2026-12-02, `docs/design/2026-12-02-screen-v2-design.md`): `mod_desc.page_view` (a page's picture, `MOD_VIEW_*`: a kind Shuttle draws in its own look, or `MOD_VIEW_CANVAS`), `view` (the kind's data, `struct mod_view`, and a change number: unchanged, nothing redrawn) and `draw` (the canvas: `struct mod_canvas`'s rect, line and text on the body, clipped, a pixel budget a draw); colours only as `MOD_R_*` roles (what a colour means, never RGB), so a theme recolours every module; `msdk/modview.h` helps fill an envelope (`mod_view_adsr`, `mod_view_adsr_at`) and a change number (`mod_view_hash`); euclid, lanes and the env pages of polysaw, wavetable and macro use it. The canvas is drawn in bands of 16 rows from the foot up, each clipped, every band of a picture with the same `frame` (take what moves once a frame); it is given the keys held, the keyboard's lowest key and the song's `scale`; seq2's roll is one |

**A sample module** (2.2, `MOD_F_SAMPLES`; `modules/sampler` is the first): Shuttle owns the
audio. It keeps the module's `MOD_SOURCES` sources (WAVs from the stick, its own bounces and
takes) in its pool, loads them in pieces between blocks, saves them with the song (`Q` lines) and
draws a SOURCE page after the module's own (counted in the page budget: `modcheck --pages`). The
module reads a source through `mod_host.sample` (16-bit chunks of `per` frames; check it every
time: a source can go), hears of a change through `source`, runs the chop through `chop`, and
asks for the stretch it is editing to be drawn through `show`. Its own state (`save`/`load`) is
the slice table of `msdk/slices.h`, which Shuttle also reads and writes (tempo, fit, an
instrument's `SLICES.TXT`), so a sample module keeps that record.

Before 2.0 (the history: none of these loads now):

| ABI | Added |
|---|---|
| 1 | the first: engines, effects, MIDI modules; `create`, `set_param`, `cc`, `flags`, `clock` |
| 2 | `midi_in` and `midi_out` take `unsigned`, not `uint8_t` (GCC and TI disagreed about narrow integers); `label` |
| 3 | `mod_host.param_out`: a parameter the module changed itself; `mod_desc.button`: TAP, OK and the latch offered to a source |
| 4 | `mod_host.time` (the timeline) and `MOD_CLK_CONTINUE` |
| 5 | `mod_desc.info` (a sentence shown while choosing) and `MOD_F_MFX` |
| 6 | `mod_desc.expr`: per-note expression, and a drone's mute |
| 7 | `mod_desc.pos`: where a sequencer is, for the screen |
| 8 | `mod_desc.voices`: new notes on no more than n voices |
| 9 | `mod_time.key_root`, `key_mode`: the set's key |
| 10 | `mod_host.seed`: randomness that a song repeats |
| 11 | `mod_host.shared`: one block of memory for every instance |
| 12 | `mod_desc.npages`, `page_map`, `page_names`: the module's own pages |
| 13 | `mod_desc.grid_first`, `grid_rows`, `grid_cols`: pages shown as a grid |
| 14 | `mod_desc.status`: the parameter shown beside the stage's name |
| 15 | `mod_desc.cost`: what the settings need, for the estimate |
| 16 | `mod_param.flags` (hold, hidden, no glide, no state); `mod_desc.version`, `cost_m`; `save` and `load` (a block of the module's own in the song). Songs keep values by name (Shuttle's side: any ABI) |

## Building

`make work/modules/NAME.MOD` compiles `modules/NAME/*.c` and `*.cpp` with GCC and
`-msdata=none` (no DP-relative data: B14 is the host's). It links them three times,
at three 64 KB-aligned addresses, and `tools/mkmod.py` derives the relocations from the
differences and checks them against the third link. The file it writes is compressed (format 2:
the image and relocations as one LZ4 block, Hako's `hako/tools/hako/lz4.py`; about three quarters of the bytes); 
Shuttle unpacks each as it reads the disk at start-up (`hako/sdk/lz4.h`, `msdk/modpack.h`) and checks the
CRC of what came out, so a load mid-set is as before. `MKMOD_PLAIN=1` writes the old format 1.

- A module with code in subdirectories (vendored libraries) lists its sources and flags in
  the Makefile: `MOD_SRC_NAME` and `GMOD_FLAGS_NAME` (see `macro`).
- `mkmod.py` stops with a reason if the module has DP-relative data, static constructors,
  or code that calls out of the module. DP-relative is checked twice: by section, and in
  the code itself (a load, store or address through B14, from GNU objdump when GCC is
  installed), since GCC's `module.ld` folds near sections into far ones.
- **No pointer in a packed struct**, nor anywhere not on a 4-byte boundary. The relocations
  are found word by word, 4-aligned, so such a pointer makes `mkmod.py` stop with an offset
  that is "neither an address nor an MVKH" (and `modload.h` refuses any relocation not
  4-aligned).
- Shuttle loads a module only at a 64 KB-aligned address (`MVKH` relocations move the high
  half of an address alone); `mod_relocate()` refuses any other distance.

### With GCC (C++17)

TI's compiler stops at C++14. GCC 15 still has its C6x back end: Hako's `hako/toolchain/build-gcc-tic6x.sh`
builds it with newlib into `hako/third_party/tic6x` (about an hour), and `make work/modules/NAME.MOD`
(or `make modules`) builds the same sources with it. The module format doesn't care which
compiler made the ELF: GNU ld links at the same three bases (`msdk/module.ld`) and
`mkmod.py` packs and checks it the same way. `make install` puts them in `SHUTTLE/MODULES/`,
what Shuttle reads, and needs GCC: since 2026-11-16 nothing on the disk is TI's, and since
2026-11-28 nothing is built by TI's compiler at all.

- **The compiler is patched** (`hako/toolchain/gcc-c6x-dp2-cost.patch`, applied by the build
  script). GCC 15's C6x back end gives SPDP (float to double, 2 cycles) no latency against
  a branch, so its post-reload scheduler could issue one in a branch's last delay slot and
  predicate it for the fall-through only, though the branch target used the result too. The
  GCC-built Shuttle's clock then added a float's raw bits for its tick length and euclid ran at
  audio rate. With the patch that code is right; the seven modules came out byte for byte the
  same as before it, so none of them had been hit. `-fno-schedule-insns2` also avoids it,
  but costs a lot: polysaw 27%, macro 78%. The Makefile stops if the compiler lacks the
  patch: the build script names it `GCC, hako: dp2` (in `--version`) and leaves
  `hako/third_party/tic6x/HAKO_PATCHES`; a compiler patched another way passes with that file
  holding `gcc-c6x-dp2-cost`.

- `-msdata=none` keeps data off B14; `-fno-exceptions -fno-rtti`; newlib's libm and libgcc
  take the place of TI's run-time library.
- libstdc++ is freestanding: `<array>`, `<algorithm>`, `<type_traits>`, `<utility>`,
  `<limits>`, `<cstdint>` and the like, no `<vector>`, `<string>` or `<iostream>` (there is
  no heap anyway). `hako/sdk/gcc/cmath` stands in for `<cmath>`.
- `msdk/module_gcc.c` is linked into each: `__errno` and `sqrtf`, whose newlib versions (as
  first built, without `-msdata=none`) are DP-relative. The build script now builds the
  target libraries with `-msdata=none`; anything else DP-relative stops the link
  ("SB-relative relocation") rather than going wrong at run time.
- **Narrow integers don't cross the interface.** GCC's C6x port passes a `uint8_t`
  argument with its upper bits undefined (the callee extends it); TI's compiler expects the
  caller to have extended it. So a GCC module's `midi_out(0x90, ...)` reached the TI-built
  Shuttle as 0xFFFFFF90 and arp and euclid were silent, while the audio modules (floats and
  `unsigned`) were fine. `midi_in`/`midi_out` take `unsigned` since MOD_ABI 2 and Shuttle
  masks what it receives; keep any new entry point to 32-bit integers, pointers and floats.
- (2026-10-29) The seven modules of then built both ways. Sizes (bytes, `.MOD`): delay 2140 TI / 1312 GCC,
  arp 3132 / 3076, euclid 6560 / 7344, reverb 5580 / 3364, polysaw 7988 / 13976 and
  fm2 9556 / 13072 (newlib's `sinf`/`expf` are bigger than TI's), macro 248552 / 250968.
- Speed, measured on the unit (2026-10-29, Shuttle's `cpu %`, the peak of 16 blocks, with an
  eight-note chord held; the same Shuttle, only the module folder differs):

  | engine | TI 8.3 `-O2` | GCC 15 `-O2 -ffast-math` |
  |---|---|---|
  | polysaw (8 voices) | 21% | 17% |
  | macro (4 instances, idle or playing) | 90%, about 2 late blocks a second (clicks) | 41%, none |

  TI `-O3 --fp_mode=relaxed` brings macro only to 85%. Polysaw's recordings (UMC404HD
  input 1) match to 0.3 dB across the spectrum; macro's are within 2-4 dB a band (its
  default model isn't sample-repeatable), the TI one with 10 clicks in 3.5 s. Despite the
  bigger code, GCC wins: for macro by over half.

## Testing on the computer

The module's C or C++ compiles with gcc as it is: link it with a small test that calls the
descriptor like Shuttle does (`tests/host/modules_test.c`, `macro_test.cpp`,
`reverb_test.cpp`). A test `tests/host/NAME_test.c` (or `.cpp`) that #includes what it tests (as
`weathermix_test.c` includes `weather.c`) is found, built and run by `tests/host/run.sh` with
nothing to add; a test needing other objects or flags is named in run.sh. `run.sh` runs them all, and checks every built `.MOD`
relocates to the image its link gave.

To hear it: `make deskrack` builds Shuttle's chain for the computer with every module in
`modules/` compiled in (`tools/deskrack.c`), and writes a WAV file:

    work/host/deskrack -L                                       the modules and parameters
    work/host/deskrack -s source=euclid -s fxa=delay -s fxb=reverb -t 4 out.wav
    work/host/deskrack -s voice=macro -v voice.model=8 -n 57 out.wav
    work/host/deskrack -s source=euclid -s mfx=scale -v mfx.shift=2 out.wav  in thirds
    work/host/deskrack -p P03.CFG -m song.mid out.wav           a patch from the unit's disk

It runs the source on Shuttle's internal clock (MIX's tempo), the voices, the effects'
wet shares and MIX as `app/main.c` does; a MIDI file's tempo changes are followed.

**`make modcheck`** runs every module (or `work/host/modcheck NAME...` some) through the checks
any module must pass, whoever wrote it: a descriptor in shape (magic, abi, kind, names, each
default inside its range, an exponential range above 0 unless it is a time, pages naming real
parameters), `create()` accepting, and output finite and under 16 at the defaults, at every
minimum and at every maximum (notes for an engine, noise for an effect, notes and ticks for a
MIDI module, whose MIDI out must be MIDI). It warns, without failing, of an engine (not a drone)
still sounding 4 s after its notes, an effect 6 s after its input, labels over six letters, a
parameter on no page, subnormal output, no licence. `tests/host/run.sh` runs it.

## Porting existing code

`macro` (24 synthesis models) and `reverb` are ports of MIT Eurorack code. The pattern:

- Vendor the upstream files unchanged in `modules/NAME/mi/` with their licence, and say
  where they came from in the module's README.
- Stub what touched the original hardware (`macro`: the flash user data).
- Wrap the DSP object in a `State` struct, `new (&s->obj) Obj()` in `create()`.
- Feed it from `render()` in the block sizes it wants (macro renders 4 × 16 frames).

Respect the upstream's name rules too: Mutable Instruments asks that derivatives not
use its name or the original product names.
