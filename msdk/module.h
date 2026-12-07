/* Loadable modules: sound engines, effects and MIDI processors as separate files (NAME.MOD)
 * that a host app (app) loads at run time and mixes and matches. A module is C or C++,
 * built on its own (the .c and .cpp files in modules/NAME/, `make work/modules/NAME.MOD`) and
 * licensed on its own: it shares no code with the host, only this interface.
 *
 * The rules for a module:
 *   - export one `const struct mod_desc module_desc` (the linker keeps it as the entry);
 *   - call nothing of the host's but what struct mod_host gives it (the RTS library's
 *     functions it uses, sinf, memcpy..., are linked into the module itself);
 *   - keep its state in the memory the host gives create() (no heap, no static writable
 *     data that must differ between two instances: two instances share the module image);
 *   - C++: `extern "C" const mod_desc module_desc`; classes, virtual functions, templates
 *     and placement new are fine (modules/fm2), but no static constructors (nothing runs
 *     them: mkmod.py refuses .init_array; construct in create()), exceptions or heap.
 *
 * Audio is float, mono or stereo blocks of MOD_BLOCK frames at 48 kHz; parameters are
 * floats in their own ranges, set from the host's encoders and from MIDI CC.
 *
 * Loading (msdk/modload.h, tools/mkmod.py): a module is linked twice at two addresses and the
 * differences give its relocations: 32-bit absolute words, and MVKH instructions (the high
 * half of an address). Modules load at 64 KB-aligned addresses, so MVKL (the low half) never
 * changes. MOD_ABI is major.minor (0x200: 2.0). A minor adds at the end and a host runs the
 * modules of its major up to its minor; a module may check host->abi before using what a
 * minor added. A new major is a clean break: the host refuses every other major. 2.0
 * (2026-11-16, docs/ux/PLAN.md D9) begins again from ABI 16 (the release ABI, whose
 * additions 3-16 are all in 2.0 and need no check now): mod_desc.button and the record CCs
 * went, the record seam (mod_desc.record, MOD_F_REC_*) came. 2.1 (2026-11-18): pick pages
 * (mod_desc.npicks, picks), read by a host only from a module of 2.1 or later. 2.2 (2026-11-22,
 * docs/design/2026-11-22-sampler-design.md): samples: mod_host.sample and show, the
 * module's mod_desc.source and chop, MOD_F_SAMPLES; the desc's read only from 2.2 or later.
 * 2.3 (2026-12-02, docs/design/2026-12-02-screen-v2-design.md): pictures: mod_desc.page_view,
 * view and draw (struct mod_view, struct mod_canvas, MOD_R_*), read only from 2.3 or later.
 * 2.4 (2026-12-06, docs/design/2026-12-06-module-pages-design.md): tables: mod_desc.ntables and
 * tables (struct mod_table), read only from 2.4 or later. 2.5 (2026-12-07): mod_desc.prepare,
 * the start's work, read only from 2.5 or later.
 *
 * Every argument and return value across this interface is 32 bits or a float: no char,
 * short, uint8_t or bool. TI's compiler and GCC (both build modules) disagree about who
 * extends a narrow integer: GCC leaves its upper bits as they fall (0x90 went to the host
 * as 0xFFFFFF90), TI's code expects them extended, and the notes were lost. */

#ifndef ELZ_MODULE_H
#define ELZ_MODULE_H

#include <stdint.h>

#define MOD_ABI         0x205u              /* 2.5: the start's work (mod_desc.prepare) */
#define MOD_ABI_MIN     0x200u              /* the oldest a host of this one still runs: 2.0 */
#define MOD_BLOCK       64                  /* frames per call, as the audio DMA block */
#define MOD_RATE        48000

enum { MOD_ENGINE = 1, MOD_EFFECT = 2, MOD_MIDI = 3 };
enum { MOD_LIN = 0, MOD_EXP = 1, MOD_INT = 2 };     /* how a parameter's knob maps */

struct mod_param {
    char name[12];                          /* "cutoff" */
    char unit[4];                           /* "Hz", "%", "" */
    float min, max, def;
    uint8_t curve;                          /* MOD_LIN, MOD_EXP (min > 0), MOD_INT (steps) */
    uint8_t flags;                          /* MOD_P_... */
    uint8_t pad[2];
};
/* What a parameter is, beyond its range (the review 2026-11-11, 4.2: behaviour said in the
 * descriptor, not found by a name): */
#define MOD_P_HOLD      1u                  /* the module's hold or freeze (a knob on its page; the gesture went in the rethink) */
#define MOD_P_HIDDEN    2u                  /* on no page: the host does its job (a poly's voices, volume) */
#define MOD_P_NO_GLIDE  4u                  /* a glide to a state switches it at the half, as a step */
#define MOD_P_NO_STATE  8u                  /* states and scenes leave it as it is (set once) */

/* The host's timeline, the same for every module, updated before each block and
 * each clock event: a sequencer takes its step from pos (so it plays on in place after a
 * pause, and every module agrees where the bar is), an effect its delay or rate from
 * tick_len (tempo-synced). Read-only. */
struct mod_time {
    uint32_t running;                       /* the transport plays */
    uint32_t pos;                           /* the song position: ticks (24 a quarter) from
                                             * bar 1; in clock(MOD_CLK_TICK) the tick's own */
    float tick_len;                         /* frames a tick: the tempo */
    float bpm;
    uint32_t meter;                         /* the patch's meter: beats a bar ... */
    uint32_t unit;                          /* ... of a quarter (4) or an eighth (8) */
    /* the set's key, for modules that follow it (modtime.h's mt_key_*) */
    int32_t key_root;                       /* 0 C .. 11 B */
    int32_t key_mode;                       /* from Ionian, in fifths flatwards: -1 Lydian .. 5 Locrian */
};

/* A source's audio (2.2, mod_host.sample): int16, interleaved when stereo, in chunks of `per`
 * frames (Shuttle's pool keeps memory in chunks so that samples of any length come and go
 * without fragmenting it). Frame f is chunk[(f + first) / per] + (f + first) % per * ch. */
struct mod_sample {
    uint32_t frames, ch;                    /* ch 1 or 2 */
    uint32_t per;                           /* frames a chunk */
    uint32_t first;                         /* frame 0's place in chunk 0 */
    float scale;                            /* int16 full scale in float (1.0, or more for a bounce) */
    const int16_t *const *chunk;
};
#define MOD_SOURCES     16                  /* sources an instance may have */

/* What the host offers a module (passed to create; valid for the module's lifetime). */
struct mod_host {
    uint32_t abi;                           /* MOD_ABI */
    float rate;                             /* 48000 */
    uint32_t (*millis)(void);
    void (*log)(const char *msg);           /* a line on the host's screen, for debugging */
    /* MIDI processors emit through this (status, d1, d2; 1 or 2-byte messages too) */
    void (*midi_out)(void *host_ctx, unsigned status, unsigned d1, unsigned d2);
    void *host_ctx;
    /* a parameter the module changed itself (a step recorded), for the host to keep (in a
     * patch) and show; the host does not call set_param back. May be 0. */
    void (*param_out)(void *host_ctx, unsigned param, float value);
    const struct mod_time *time;            /* the timeline; may be 0 (a test's host) */
    /* where this instance's randomness starts. The set's seed, saved with the patch,
     * makes it: the same patch starts alike, and each voice and track differently. */
    uint32_t seed;
    /* may be 0: memory every instance of this module shares, size bytes, kept from
     * song to song while the module file is (gone with new files); zeroed the first time, 0
     * if there is no room or the size differs from the first asked. For what is costly to
     * make and the same for all (wavetable's banks): mark it made inside it. */
    void *(*shared)(void *host_ctx, uint32_t size);
    /* 2.2, may be 0 (a host without samples): source src (0 .. MOD_SOURCES-1) of this instance,
     * read-only: 1 and *out, or 0 when it is empty (none set, still loading, missing). Valid until
     * the module's source() is called for src. The audio is Shuttle's (its sample pool). */
    int (*sample)(void *host_ctx, unsigned src, struct mod_sample *out);
    /* 2.2, may be 0: the stretch the module is editing (frames of source src), for the host to
     * draw: at the point being moved, start and end the slice's. */
    void (*show)(void *host_ctx, unsigned src, uint32_t at, uint32_t start, uint32_t end);
};
/* For an RNG in create(): the host's seed. */
static inline uint32_t mod_seed(const struct mod_host *h)
{
    return h->seed;
}
/* A whole-number parameter, rounded to nearest. Not (int)(x + 0.5f): from 2^23 a float has
 * no halves, so x + 0.5f rounds to even and an odd x comes back one more (seq's packed
 * steps, whose long gates set the top bits, played a semitone high). The truncation and
 * the remainder are exact for any |x| < 2^31. */
static inline int mod_round(float x)
{
    int t = (int)x;
    float r = x - (float)t;
    return t + (r >= 0.5f) - (r <= -0.5f);
}

struct mod_pick;                            /* (2.1, below) */
struct mod_table;                           /* (2.4, below) */
struct mod_view;                            /* (2.3, below) */
struct mod_canvas;
struct mod_desc {
    uint32_t magic;                         /* MOD_MAGIC */
    uint32_t abi;                           /* MOD_ABI */
    uint32_t kind;                          /* MOD_ENGINE, MOD_EFFECT, MOD_MIDI */
    char name[16];                          /* shown in the host's menus */
    char author[24];
    char licence[16];                       /* "MIT", "Apache-2.0", "GPL-3.0-or-later" */
    uint32_t state_size;                    /* bytes create() needs */
    uint32_t nparams;
    const struct mod_param *params;

    /* create: set up an instance in mem (state_size bytes, 8-aligned, zeroed); returns 0 if
     * it cannot run (then the host unloads it) */
    int (*create)(void *mem, const struct mod_host *host);
    void (*set_param)(void *mem, unsigned i, float v);

    /* MOD_ENGINE: notes in, sound out; render() writes (not adds) n frames */
    void (*note_on)(void *mem, unsigned note, unsigned velocity);
    void (*note_off)(void *mem, unsigned note);
    void (*render)(void *mem, float *left, float *right, unsigned n);

    /* MOD_EFFECT: in place on the stereo block */
    void (*process)(void *mem, float *left, float *right, unsigned n);

    /* MOD_MIDI: every message passes through here; emit with host->midi_out (or not) */
    void (*midi_in)(void *mem, unsigned status, unsigned d1, unsigned d2);
    void (*tick)(void *mem, unsigned n);    /* each block, for clocks and arpeggios */

    void (*cc)(void *mem, unsigned cc, unsigned value);    /* optional: MIDI CC to engines/effects */
    uint32_t flags;                         /* MOD_F_... */

    /* optional, MOD_MIDI: the host's clock (sdk/clock.h), 24 ticks a quarter note. Once a
     * module has had an event here it follows the host's ticks instead of its own tempo.
     * MOD_CLK_TICK's arg is the tick's length in frames (the tempo); the host calls tick()
     * up to each event's frame first, so the event lands at its frame. */
    void (*clock)(void *mem, unsigned event, unsigned arg);

    /* optional: a parameter's value as a word for the screen ("Dorian", "snap"; Shuttle's
     * cells hold six letters), or 0 for
     * the number. Called by the host with the value as set; the string is the module's own
     * (constant, or a buffer of its own the host copies at once). */
    const char *(*label)(unsigned param, float value);
    /* optional, with MOD_F_REC_NOTES or MOD_F_REC_AUDIO: the record seam (docs/ux/PLAN.md 2.4).
     * The host owns the record act: its button, the grid, the count-in, the LED, the status
     * line; it tells the module what to do with a MOD_REC_ verb and the module returns its
     * state after it (MOD_RS_...). MOD_REC_STATE only asks (every block: keep it cheap). A
     * verb that doesn't apply is ignored (the state comes back). No button reaches a module. */
    int (*record)(void *mem, unsigned verb);
    /* what the module does, in a sentence or two (up to ~120 characters), shown while
     * choosing it; 0 for none */
    const char *info;
    /* optional (0 for none), engines: expression from a controller, for one note
     * (note 0-127, as it was played) or for all of them (note -1). MOD_X_BEND: semitones
     * (+-, the host applies its bend range); MOD_X_PRESSURE, MOD_X_TIMBRE (MPE Y, CC 74):
     * 0-1; MOD_X_RELEASE: the release velocity 0-1, just before that note's note_off. A
     * value holds until the next; a new note starts with the channel's (note -1) values. */
    void (*expr)(void *mem, int note, unsigned kind, float value);
    /* optional: where the module is, for the host to show as it plays: position
     * `what` (the module's own meaning; euclid: 0 the rhythm's step, 1 the pattern's), or -1
     * (none, or not playing). Cheap: the host may ask every frame it draws. */
    int (*pos)(void *mem, unsigned what);
    /* optional, polyphonic engines: play new notes on no more than n voices (1 to
     * the engine's own count; notes already sounding finish as they would). The host sets it
     * so a track's cost is bounded (docs/PERFORM.md); its default is all of them. */
    void (*voices)(void *mem, unsigned n);
    /* optional: the module's pages for a panel of four knobs, so the four that
     * matter come first without reordering params (songs keep values by name since 2026-11-11,
     * so reordering is safe now; a page map is still the way to choose the four).
     * npages pages; page_map[4 * p + k] is the parameter on knob k of page p (MOD_PAGE_NONE:
     * no knob there); page_names[p] names page p (six letters or so; 0 for none). npages 0:
     * the parameters in order, four a page. Every parameter should be on some page. */
    uint32_t npages;
    const uint8_t *page_map;
    const char *const *page_names;
    /* optional (grid_rows 0: none): pages grid_first .. grid_first + grid_rows - 1
     * are one table, a row a page, the page's four knobs its four columns (MOD_PAGE_NONE: no
     * cell). While one of them is shown the host draws them all, the row being turned lit, its
     * rows named by page_names and its columns by grid_cols (four names, or 0 for 1-4; a
     * column of no cells may be 0). For an amount from each of several things to each of
     * several (an FM matrix, a mixer): the knobs and paging stay as on any page. */
    uint32_t grid_first, grid_rows;
    const char *const *grid_cols;
    /* optional (0: none): 1 + the parameter that is the module's state at a glance
     * (macro's model). The host shows its value, in label()'s words, in its
     * header beside the stage's name, whatever page is shown. */
    uint32_t status;
    /* optional (0: none): what the module's settings need, in thousandths of its
     * measured cost (COSTS.CFG: the defaults, or the costliest); 1000 or 0: all of it. fm: the
     * operators in use. Measured on the unit, not guessed (PRINCIPLES §4). Cheap: asked often. */
    unsigned (*cost)(const void *mem);
    /* the module's version (the author's, 1 up; 0: none), so a host can tell one
     * release from the next (Shuttle doesn't show it yet: none of ours sets one). Names are the
     * module's identity: an author's own modules outside this repository take a prefix of theirs
     * (MODULES.md). */
    uint32_t version;
    /* optional (zeros: none): the cost measured on the unit (tools/bench.py), tenths
     * of a % of a block: an engine's with 0, 1, 2, 4 and 8 notes held, an effect's in [0]. The
     * host's own table, where it has the module, comes first; with neither it learns the cost. */
    uint16_t cost_m[5];
    uint16_t pad16;
    /* optional (both or neither): what the module keeps beyond its parameters (a
     * sequence, a sample's edits), an opaque block of up to MOD_STATE_MAX bytes the song keeps
     * for it (the review 4.2: a song was only parameters, so seq packs steps into floats).
     * save() writes it into buf (max bytes) and returns its length, 0 for nothing; load() is
     * given it back after create() and the parameters, in a song loaded or a track gone back.
     * Both are called between audio blocks, so keep them short; load() must take any bytes
     * (a file can be edited) without harm. A mono engine's instances are each given it. */
    unsigned (*save)(const void *mem, uint8_t *buf, unsigned max);
    void (*load)(void *mem, const uint8_t *buf, unsigned n);
    /* 2.1, optional (0: none): pick pages. On such a page encoder 1 chooses, and encoders 2-4
     * set what it has chosen: one page for a table of things too many for a page each (fm's
     * matrix, 20 amounts; its four operators). See struct mod_pick. */
    uint32_t npicks;
    const struct mod_pick *picks;
    /* 2.2, optional (0: none), with MOD_F_SAMPLES: source src now points at other audio, or at
     * none (freed, reloaded, missing): stop the voices reading it. Between audio blocks. */
    void (*source)(void *mem, unsigned src);
    /* 2.2, optional, with MOD_F_SAMPLES: the chop (spec section 4), run by the host: START plays
     * source src from its beginning and begins a list of cuts; CUT cuts at the module's playhead
     * now (snapped as it likes) for MIDI note key; END makes the slices; OFF drops the cuts.
     * Between audio blocks, so a cut is as exact as a block. */
    void (*chop)(void *mem, unsigned verb, unsigned src, unsigned key);
    /* 2.3, optional (0: every page MOD_VIEW_NONE, the host's own picture): the picture each page
     * wants, page_view[page] a MOD_VIEW_* (npages entries, or one more for a page past them). */
    const uint8_t *page_view;
    /* 2.3, with a kind on the shown page: fill out with the kind's data (struct mod_view) and
     * return a number that changes when the picture does; the host skips a frame whose number
     * it has drawn. Called at most once a frame, between audio blocks: keep it cheap. */
    int (*view)(void *mem, unsigned page, struct mod_view *out);
    /* 2.3, for a MOD_VIEW_CANVAS page: draw the picture through c (the body, its own origin;
     * colours as MOD_R_* roles). Called only when view() returned a new number. Clipped to the
     * body; past a budget of pixels a draw's calls do nothing and it is drawn a frame later. */
    void (*draw)(void *mem, unsigned page, const struct mod_canvas *c);
    /* 2.4, optional (0: none): groups of pages shown as tables. See struct mod_table. */
    uint32_t ntables;
    const struct mod_table *tables;
    /* 2.5, optional (0: none): work done at start-up, while the splash is up and nothing plays,
     * for what is costly to make and kept in shared memory (wavetable's banks). The host calls
     * it on the first instance it makes, again and again until it returns 100: each call a piece
     * of a few ms, returning the percent done, so the splash's bar moves. A host that never calls
     * it is fine: the module makes things as they are asked for. */
    int (*prepare)(void *mem);
};
enum { MOD_CHOP_START = 1, MOD_CHOP_CUT, MOD_CHOP_END, MOD_CHOP_OFF };

/* A pick page (2.1). Its encoder 1 is an ordinary parameter of the module, `param`, an integer
 * 0 .. n-1 (MOD_INT; label() names the choices), on the page's first knob as usual; the module
 * ignores it. Knobs 2-4 of the page then reach map[3 * c + k - 1] for choice c (MOD_PAGE_NONE: no
 * knob; MOD_PICK_ALL: every choice's parameter on that knob, moved together by the same detents,
 * the first one's value shown). The page_map's own entries for knobs 2-4 are not used.
 * The host draws the choices as a table: cols > 1, rows of cols choices, each cell knob 2's
 * value (rows and columns named by row_names and col_names, 0 for none); cols 1, a row a choice
 * named by label(), knobs 2-4's values across. The choice is lit. */
struct mod_pick {
    uint8_t page, param, n, cols;
    const uint8_t *map;
    const char *const *row_names;
    const char *const *col_names;
};
#define MOD_PICK_ALL    0xFE

/* A table (2.4): pages first .. first + rows - 1, a row a page, each page's four knobs its four
 * columns (MOD_PAGE_NONE: no cell). SELECT walks the rows as it pages any pages. While a row is
 * shown the host draws the whole table, the row being turned lit, rows named by page_names and
 * columns by cols (four names, or 0); the page row shows the table as one tab, `name` and the
 * row's number. A row page whose page_view asks for a picture gets it over the table (fm's
 * envelopes: the row's operator's). For four values of one kind for each of several things (an
 * FM matrix, an operator's envelope, a drum's settings). Tables don't overlap. */
struct mod_table {
    uint8_t first, rows, pad[2];
    const char *name;
    const char *const *cols;
};
#define MOD_STATE_MAX   1024
#define MOD_PAGE_NONE   0xFF

enum { MOD_X_BEND = 1, MOD_X_PRESSURE, MOD_X_TIMBRE, MOD_X_RELEASE, MOD_X_MUTE };

/* MOD_CLK_CONTINUE: playing on from time->pos after a stop */
enum { MOD_CLK_TICK = 1, MOD_CLK_START, MOD_CLK_STOP, MOD_CLK_CONTINUE };
/* The record seam's verbs (mod_desc.record). The host sends START and END on its grid. */
enum { MOD_REC_STATE = 0,                   /* nothing: what is the state */
       MOD_REC_ARM,                         /* the host waits for its grid (or PLAY) to start a take */
       MOD_REC_START,                       /* a take begins now: on an empty module the first, whose
                                             * length the recording sets; else an overdub (adds) */
       MOD_REC_END,                         /* the take ends (a first one at the end of its bar); armed:
                                             * not after all */
       MOD_REC_WIPE,                        /* recording: what passes is wiped from now; a note played
                                             * meanwhile: only that note (what was wiped comes back) */
       MOD_REC_WIPE_END,                    /* the wipe let go: what it wiped stays wiped */
       MOD_REC_KEEP_LAST,                   /* not armed: keep the last bars just played as a take */
       MOD_REC_RESTORE };                   /* wiping: what the wipe took comes back (a tap); else the
                                             * last take undone: the material as before it */
enum { MOD_RS_IDLE = 0, MOD_RS_ARMED, MOD_RS_RECORDING, MOD_RS_DUBBING };
#define MOD_RS_TAKE     0x100               /* or'd into the state: a take that can be undone (RESTORE) */
#define MOD_RS_WIPED    0x200               /* or'd while wiping: it has passed a step after the press's
                                             * own, so NO was held, not tapped: let go, the host keeps it
                                             * (WIPE_END), where a tap's sliver comes back (RESTORE). A
                                             * module without it: every wipe let go alone comes back. */

/* An engine that plays one note at a time: the host may run several instances of it and
 * give each its own notes (Shuttle's "voices"). */
#define MOD_F_MONO      1u
/* MOD_MIDI: a MIDI effect, changing the notes it is given (a quantiser, an arpeggio):
 * Shuttle's MIDI FX slot offers these (any MIDI module may be a source). */
#define MOD_F_MFX       2u
/* and only that: with nothing to change it does nothing, so the SOURCE slot doesn't offer it */
#define MOD_F_MFX_ONLY  4u
/* An engine that sounds with no notes, so a mute of the notes alone wouldn't quiet it: the host
 * tells it by expr(mem, -1, MOD_X_MUTE, 0 or 1), and it fades in its own time. */
#define MOD_F_DRONE     8u
/* The record seam (mod_desc.record): the module records notes (a sequencer, on SOURCE), or
 * audio (a looper, on VOICE). */
#define MOD_F_REC_NOTES 16u
#define MOD_F_REC_AUDIO 32u
/* Uses the host's samples (2.2): the host keeps its sources and gives it a SOURCE page. */
#define MOD_F_SAMPLES   64u
/* An engine whose sounds play out whatever the note-off (a drum hit, a one-shot slice): a
 * note-off frees nothing, so the host's governor doesn't take its notes to save time
 * (2026-11-23: cutting drum hits under load saved nothing; a bit only, no new field, so a
 * host that doesn't know it loses nothing). */
#define MOD_F_ONESHOT   128u
/* An engine that is one voice whatever it's given: notes only steer it (drone's move its root),
 * so the host offers no voice count, gives it one note at a time and counts its cost once
 * (the owner, 2026-11-30: "drone isn't really polyphonic"). A bit only: an older host runs it
 * as before. */
#define MOD_F_ONE_VOICE 256u

#define MOD_MAGIC       0x646F6D65u         /* "emod" */

/* The file: a header, the image as linked at address 0 (with .bss as zeros), then the
 * relocations, one word each: bits 0-29 the byte offset in the image, bits 30-31 the type.
 * Format 2 (mkmod.py since 2026-11-11): the image and relocations as one LZ4 block of
 * `reserved` bytes, the CRC the unpacked bytes' (msdk/modpack.h makes it format 1 on reading). */
struct mod_file_header {
    uint32_t magic;                         /* MOD_MAGIC */
    uint32_t format;                        /* 1; 2: LZ4 (above) */
    uint32_t size;                          /* image bytes */
    uint32_t desc;                          /* module_desc's offset in the image */
    uint32_t nrelocs;
    uint32_t crc;                           /* CRC-32 of the image and the relocations */
    uint32_t link_base;                     /* where the image's absolute values point (64 KB aligned) */
    uint32_t reserved;                      /* format 2: the LZ4 block's bytes */
};

enum { MOD_REL_ABS32 = 0, MOD_REL_MVKH = 1 };

/* 2.3: pictures. A page's picture is a kind the host draws from view()'s data, in the host's
 * look for every module, or (the last resort) the module's own canvas. */
enum { MOD_VIEW_NONE = 0,                   /* the host's default: the keys, or the output */
       MOD_VIEW_STEPS,                      /* a step sequence, the playing step lit */
       MOD_VIEW_RINGS,                      /* euclidean rings (up to 2) */
       MOD_VIEW_LANES,                      /* rows of steps (up to 5), one lit */
       MOD_VIEW_ENV,                        /* an envelope or a curve: points, where a note is */
       MOD_VIEW_WAVE,                       /* a sample's columns, its marks */
       MOD_VIEW_METER,                      /* up to 4 named meters */
       MOD_VIEW_TEXT,                       /* up to 6 lines, one lit */
       MOD_VIEW_CANVAS };                   /* the module's own: draw() */
enum { MOD_STEP_REST = 0, MOD_STEP_NOTE, MOD_STEP_ACCENT, MOD_STEP_SLIDE, MOD_STEP_TIE };
#define MOD_VIEW_STEPS_SHOWN 16             /* steps a picture shows: a window from `first` */
struct mod_view {
    uint8_t n;                              /* steps shown, rings, lanes, points, meters, lines */
    uint8_t lit;                            /* the playing step (in the window), the lit lane or
                                             * line; 255 none */
    int16_t at;                             /* ENV: a held note, 0-255 along the points (-1 none);
                                             * STEPS: the first step shown; WAVE: its columns */
    uint16_t total;                         /* STEPS: steps in all; ENV: 0 */
    uint8_t cursor;                         /* STEPS: the step being edited (in the window), 255 none */
    uint8_t pad;
    const char *cap[3];                     /* RINGS: a name under each ring, a word in the middle
                                             * (euclid's mode); 0 none */
    union {
        struct { uint8_t kind, beats, beat, pad; char label[8]; } step[MOD_VIEW_STEPS_SHOWN];
                                            /* STEPS: MOD_STEP_*, its beats (ratchets) and the one
                                             * playing (0 none), what it plays ("C3") */
        struct { uint8_t steps, pulses, offset, note; int16_t pos, pad; } ring[5];
                                            /* RINGS (2: rhythm, pattern), LANES (5): pos the
                                             * step playing, -1 stopped; note a lane's */
        struct { uint8_t x, y; } pt[8];     /* ENV: 0-255 across, 0-255 up */
        struct { const int8_t *lo, *hi; int16_t mark[2]; } wave;   /* WAVE: `at` columns of
                                             * +-127, marks at a column (-1 none) */
        struct { const char *name; uint8_t level, role, pad[2]; } meter[4];   /* METER: level
                                             * 0-255, role a MOD_R_* */
        const char *line[6];                /* TEXT */
    } u;
};
/* The canvas (MOD_VIEW_CANVAS): the body's room and the host's calls. Coordinates from the
 * body's top left; role a MOD_R_*; small 1 the 6x10 font, 0 font15 (7 px). text returns the
 * width drawn. held: the keys down (128, velocity, 0 up); low, nkeys: the keyboard shown. draw()
 * is called once a band of rows, clipped to it, so draw everything each call. */
struct mod_canvas {
    int w, h;
    void (*rect)(const struct mod_canvas *c, int x, int y, int w, int h, unsigned role);
    void (*line)(const struct mod_canvas *c, int x0, int y0, int x1, int y1, unsigned role);
    int (*text)(const struct mod_canvas *c, int x, int y, const char *s, unsigned role, unsigned small);
    const uint8_t *held;
    unsigned low, nkeys;
    unsigned scale;                         /* the song's scale: bit n pitch class n (0: none given) */
    unsigned frame;                         /* the same for every band of one picture (the host draws
                                             * a canvas in bands, each clipped): take what moves once */
    void *host;                             /* the host's */
};
/* Colours by function (the host's enum sc_role, the same numbers): a module names what a colour
 * means, and the theme gives it its colour. Appended only. */
enum {
    MOD_R_BG,
    MOD_R_PANEL,
    MOD_R_CELL,
    MOD_R_LINE,
    MOD_R_TEXT,
    MOD_R_DIM,
    MOD_R_MUTED,
    MOD_R_EDIT,
    MOD_R_FOCUS,
    MOD_R_CHOOSE,
    MOD_R_INFO,
    MOD_R_ALERT,
    MOD_R_WARN,
    MOD_R_DANGER,
    MOD_R_LEVEL,
    MOD_R_LEVEL_HOT,
    MOD_R_LEVEL_CLIP,
    MOD_R_METER,
    MOD_R_ROUTE,
    MOD_R_MUTE,
    MOD_R_LATCH,
    MOD_R_GROUP,
    MOD_R_STATE,
    MOD_R_SCENE,
    MOD_R_DUE,
    MOD_R_DUB,
    MOD_R_REPLACE,
    MOD_R_RECORD,
    MOD_R_PLAYHEAD,
    MOD_R_ACCENT,
    MOD_R_PULSE,
    MOD_R_CURSOR,
    MOD_R_BEAT,
    MOD_R_POS,
    MOD_R_NEG,
    MOD_R_CURVE,
    MOD_R_MARK,
    MOD_R_NOTE,
    MOD_R_SOUNDING,
    MOD_R_FUTURE,
    MOD_R_KEY_W,
    MOD_R_KEY_B,
    MOD_R_LANE_IN,
    MOD_R_HALF,
    MOD_R_HALF_DIM,
    MOD_R_LOAD_OK,
    MOD_R_LOAD_EST,
    MOD_R_LOAD_NEAR,
    MOD_R_LOAD_HIGH,
    MOD_R_LOAD_OVER,
    MOD_R_LOAD_FILL,
    MOD_R_LOAD_FILL_NEAR,
    MOD_R_ROLES
};

#endif
