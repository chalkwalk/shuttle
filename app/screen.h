/* Shuttle's screen (docs/ux/PLAN.md 2.2): drawn into sdk/fb.h's framebuffer from a
 * struct shuttle_view, so it builds on the host too (tests/host/screen_test.c renders it).
 *
 *     0  status bar: patch, latch, octave/transpose, tempo, clock, transport and bar.beat, CPU
 *    26  the chain: five boxes, as the five stage buttons
 *    60  the focused stage: its name, module, licence
 *    98  its picture: Euclid rings, the notes sounding, levels
 *   226  page dots
 *   238  four parameter cells, as encoders 1-4
 *
 * Each region is redrawn only when what it shows has changed (a signature string). The
 * signatures are made every block, so text goes through sdk/fmt.h's snprintf, not the C
 * library's (about 50 us a call on the unit). */

#include "fmt.h"
#include "names.h"                          /* the songs' names: their words (SONG's name page) */
#include "font10.h"                         /* screen v2's small font, 6x10 (tools/font10.py) */
#define snprintf(...)   fmt_snprintf(__VA_ARGS__)

#define SC(r, g, b)     BGR565(r, g, b)
/* Two palettes: the song playing's, and the background song's view (the second deck: TRACKS +
 * PLAY), plum where the other is slate, so the view can't be taken for the song heard */
static unsigned sc_pal;                     /* 1: the background view's, as last drawn */
/* Colours by function (screen v2): every colour drawn is a role, named by what it means, never
 * by its hue; the two palettes are two themes of them, so one meaning's colour changes in one
 * place and a theme is a row. Append roles at the end: modules draw in their numbers (MOD_R_*). */
enum sc_role {
    R_BG,                /* the ground */
    R_PANEL,             /* the bars */
    R_CELL,              /* a cell */
    R_LINE,              /* a lit cell, a frame */
    R_TEXT,              /* words */
    R_DIM,               /* empty, off */
    R_MUTED,             /* labels */
    R_EDIT,              /* what the knobs set: their arcs, a modulated name, the picked cell */
    R_FOCUS,             /* the focused stage or track */
    R_CHOOSE,            /* choosing a module (TYPE) */
    R_INFO,              /* messages, a module's status word */
    R_ALERT,             /* a message that must be answered */
    R_WARN,              /* close to a limit: battery, the estimate */
    R_DANGER,            /* past it: clock lost, battery empty, the limiter's wall */
    R_LEVEL,             /* a level that fits */
    R_LEVEL_HOT,         /* near the top */
    R_LEVEL_CLIP,        /* clipped */
    R_METER,             /* a setting's meter (MIX's levels, GR, OUT) */
    R_ROUTE,             /* where sound or notes go (sends, MIDI out) */
    R_MUTE,              /* muted */
    R_LATCH,             /* held by the latch */
    R_GROUP,             /* played with the focused track */
    R_STATE,             /* a state on, voices sounding */
    R_SCENE,             /* a scene on */
    R_DUE,               /* waiting for the grid */
    R_DUB,               /* REC dubs */
    R_REPLACE,           /* REC replaces */
    R_RECORD,            /* recording now, a knob's moves recorded */
    R_PLAYHEAD,          /* where a pattern is */
    R_ACCENT,            /* a pattern's first hit, an accented step */
    R_PULSE,             /* a hit */
    R_CURSOR,            /* the step being edited */
    R_BEAT,              /* the beat within a step */
    R_POS,               /* a positive amount */
    R_NEG,               /* a negative amount */
    R_CURVE,             /* a response curve (EQ) */
    R_MARK,              /* a sample's start and end */
    R_NOTE,              /* a note */
    R_SOUNDING,          /* a note sounding, its key */
    R_FUTURE,            /* a note not reached yet */
    R_KEY_W,             /* a white key */
    R_KEY_B,             /* a black key */
    R_LANE_IN,           /* a lane in the scale */
    R_HALF,              /* half select */
    R_HALF_DIM,          /* half select, unlit */
    R_LOAD_OK,           /* the load: all fits */
    R_LOAD_EST,          /* the estimate over, what runs fine */
    R_LOAD_NEAR,         /* 65 % */
    R_LOAD_HIGH,         /* 85 % */
    R_LOAD_OVER,         /* something dropped */
    R_LOAD_FILL,         /* the CPU strip's blocks */
    R_ROLES
};
static uint16_t sc_theme[2][R_ROLES] = {
    {   /* 0: the song playing's (slate). The load (the owner, 2026-11-30): green all fits; yellow the
         * estimate over but what runs is fine; orangey yellow at 65 %; reddy orange at 85 %; red for
         * a second when something was dropped. The warm ones bright, red well over green. */
        SC(0, 0, 0),           /* BG */
        SC(27, 33, 48),        /* PANEL */
        SC(18, 23, 34),        /* CELL */
        SC(42, 50, 68),        /* LINE */
        SC(233, 237, 243),     /* TEXT */
        SC(58, 67, 88),        /* DIM */
        SC(126, 138, 163),     /* MUTED */
        SC(243, 195, 74),      /* EDIT */
        SC(243, 195, 74),      /* FOCUS */
        SC(99, 208, 230),      /* CHOOSE */
        SC(99, 208, 230),      /* INFO */
        SC(243, 195, 74),      /* ALERT */
        SC(243, 195, 74),      /* WARN */
        SC(255, 59, 48),       /* DANGER */
        SC(76, 217, 100),      /* LEVEL */
        SC(243, 195, 74),      /* LEVEL_HOT */
        SC(255, 59, 48),       /* LEVEL_CLIP */
        SC(243, 195, 74),      /* METER */
        SC(99, 208, 230),      /* ROUTE */
        SC(255, 59, 48),       /* MUTE */
        SC(99, 208, 230),      /* LATCH */
        SC(99, 208, 230),      /* GROUP */
        SC(76, 217, 100),      /* STATE */
        SC(99, 208, 230),      /* SCENE */
        SC(243, 195, 74),      /* DUE */
        SC(64, 128, 255),      /* DUB */
        SC(255, 59, 48),       /* REPLACE */
        SC(255, 59, 48),       /* RECORD */
        SC(243, 195, 74),      /* PLAYHEAD */
        SC(243, 195, 74),      /* ACCENT */
        SC(99, 208, 230),      /* PULSE */
        SC(99, 208, 230),      /* CURSOR */
        SC(99, 208, 230),      /* BEAT */
        SC(243, 195, 74),      /* POS */
        SC(99, 208, 230),      /* NEG */
        SC(243, 195, 74),      /* CURVE */
        SC(243, 195, 74),      /* MARK */
        SC(243, 195, 74),      /* NOTE */
        SC(76, 217, 100),      /* SOUNDING */
        SC(99, 208, 230),      /* FUTURE */
        SC(206, 210, 218),     /* KEY_W */
        SC(78, 86, 104),       /* KEY_B */
        SC(26, 30, 40),        /* LANE_IN */
        SC(160, 110, 245),     /* HALF */
        SC(72, 52, 124),       /* HALF_DIM */
        SC(18, 72, 42),        /* LOAD_OK */
        SC(176, 132, 0),       /* LOAD_EST */
        SC(214, 110, 0),       /* LOAD_NEAR */
        SC(222, 64, 16),       /* LOAD_HIGH */
        SC(200, 16, 16),       /* LOAD_OVER */
        SC(76, 217, 100),      /* LOAD_FILL */
    },
    {   /* 1: the background song's view (the second deck: TRACKS + PLAY), plum where the other is
         * slate, so the view can't be taken for the song heard */
        SC(22, 8, 30),         /* BG */
        SC(74, 34, 98),        /* PANEL */
        SC(52, 22, 70),        /* CELL */
        SC(110, 62, 138),      /* LINE */
        SC(233, 237, 243),     /* TEXT */
        SC(58, 67, 88),        /* DIM */
        SC(126, 138, 163),     /* MUTED */
        SC(243, 195, 74),      /* EDIT */
        SC(243, 195, 74),      /* FOCUS */
        SC(99, 208, 230),      /* CHOOSE */
        SC(99, 208, 230),      /* INFO */
        SC(243, 195, 74),      /* ALERT */
        SC(243, 195, 74),      /* WARN */
        SC(255, 59, 48),       /* DANGER */
        SC(76, 217, 100),      /* LEVEL */
        SC(243, 195, 74),      /* LEVEL_HOT */
        SC(255, 59, 48),       /* LEVEL_CLIP */
        SC(243, 195, 74),      /* METER */
        SC(99, 208, 230),      /* ROUTE */
        SC(255, 59, 48),       /* MUTE */
        SC(99, 208, 230),      /* LATCH */
        SC(99, 208, 230),      /* GROUP */
        SC(76, 217, 100),      /* STATE */
        SC(99, 208, 230),      /* SCENE */
        SC(243, 195, 74),      /* DUE */
        SC(64, 128, 255),      /* DUB */
        SC(255, 59, 48),       /* REPLACE */
        SC(255, 59, 48),       /* RECORD */
        SC(243, 195, 74),      /* PLAYHEAD */
        SC(243, 195, 74),      /* ACCENT */
        SC(99, 208, 230),      /* PULSE */
        SC(99, 208, 230),      /* CURSOR */
        SC(99, 208, 230),      /* BEAT */
        SC(243, 195, 74),      /* POS */
        SC(99, 208, 230),      /* NEG */
        SC(243, 195, 74),      /* CURVE */
        SC(243, 195, 74),      /* MARK */
        SC(243, 195, 74),      /* NOTE */
        SC(76, 217, 100),      /* SOUNDING */
        SC(99, 208, 230),      /* FUTURE */
        SC(206, 210, 218),     /* KEY_W */
        SC(78, 86, 104),       /* KEY_B */
        SC(26, 30, 40),        /* LANE_IN */
        SC(160, 110, 245),     /* HALF */
        SC(72, 52, 124),       /* HALF_DIM */
        SC(92, 40, 120),       /* LOAD_OK */
        SC(176, 132, 0),       /* LOAD_EST */
        SC(214, 110, 0),       /* LOAD_NEAR */
        SC(222, 64, 16),       /* LOAD_HIGH */
        SC(200, 16, 16),       /* LOAD_OVER */
        SC(76, 217, 100),      /* LOAD_FILL */
    },
};
#define SR(role)        (sc_theme[sc_pal][role])
/* the neutral roles by short names (what they are, not a hue) */
#define S_BG            SR(R_BG)
#define S_BAR           SR(R_PANEL)
#define S_CELL          SR(R_CELL)
#define S_LINE          SR(R_LINE)
#define S_DIM           SR(R_DIM)
#define S_MUTED         SR(R_MUTED)
#define S_TEXT          SR(R_TEXT)
#define S_HALF          SR(R_HALF)          /* half select (white keys in the scale): its own colour */
#define S_HALF_DIM      SR(R_HALF_DIM)
#define S_BAR_OK        SR(R_LOAD_OK)
#define S_BAR_EST       SR(R_LOAD_EST)
#define S_BAR_NEAR      SR(R_LOAD_NEAR)
#define S_BAR_HIGH      SR(R_LOAD_HIGH)
#define S_BAR_OVER      SR(R_LOAD_OVER)

enum { VIEW_EMPTY, VIEW_EUCLID, VIEW_KEYS, VIEW_FX, VIEW_MIX, VIEW_SEQ, VIEW_SETUP, VIEW_GRID, VIEW_MASTER, VIEW_LIST, VIEW_SOURCE,
       VIEW_LANES, VIEW_SONGS, VIEW_MOVES, VIEW_ROLL, VIEW_KIND };   /* KIND: a module's (2.3), v->kind */
struct sc_note { uint16_t start, len; uint8_t key, vel; };   /* VIEW_ROLL: a note of seq2's (96ths) */
#define SC_XM           0xFE                /* VIEW_LIST: the "lanes" line (no value of its own) */

struct track_col {                          /* a column of the track scope's screen */
    const char *name;                       /* its VOICE, "midi", or "-": empty */
    unsigned voices, limit;                 /* in use, its limit */
    unsigned level;                         /* % */
    unsigned state, deviated;               /* from 1; taken by hand, scenes pass it by */
    unsigned muted, focus, group;           /* group: the keys play it too */
    unsigned cost;                          /* tenths of a % */
    const char *due;                        /* what waits for the grid, or 0 */
    unsigned wait;                          /* beats until it lands (0: now, or stopped) */
    unsigned held;                          /* notes the latch holds */
    unsigned midi, out_ch;                  /* no voice (an external synth's); MIDI out's channel, 0 off */
    unsigned changed;                       /* played with since its state was kept: "*" */
    unsigned mute_dev;                      /* mute differs from the active scene: "+" */
};

/* A column's state: "S2", "+" picked by hand (scenes pass it by), "*" changed since kept; "S-" if none stored. */
static void sc_state_text(char *s, size_t n, const char *pre, const struct track_col *c)
{
    if (!c->state)
        snprintf(s, n, "%s-", pre);
    else
        snprintf(s, n, "%s%u%s%s", pre, c->state, c->deviated ? "+" : "", c->changed ? "*" : "");
}

struct shuttle_view {
    unsigned patch, patch_shown, bpm10, running, cpu, latch_on;
    char song[16];                          /* the song heard's short form (names.h): FaWi; BACKGROUND FaWi */
    char setst[24];                         /* the set: the list's place, the song behind (C2/5~ >MeQu60%!) */
    uint8_t battery;                        /* 0: AC (hidden), 1: BAT!, 2: B1, 3: B2, 4: B3 */
    unsigned latch_mask;                    /* bit t: track t + 1 holds a latch (the strip's cyan edge) */
    unsigned mute_mask;                     /* bit t: track t + 1 muted (the strip's red line) */
    float tpeak[5];                         /* each track's output peak now, 0-1 (the strip's meters) */
    unsigned mixer;                         /* track scope: a mixer page (TYPE is track 1) */
    unsigned bar, beat;                     /* the song position: bar and beat from 1 */
    int octave, transpose;
    const char *clock;                      /* "INT", "USB", "SYNC" */
    const char *stage_mod[5];               /* each stage's module, "-" none */
    unsigned mfx_byp;                       /* MIDI FX as a chain (`sc>c>a`): its parts bypassed, a bit each */
    unsigned focus, bypass;
    const char *pending;                    /* TYPE: the module shown, or 0 */
    unsigned pending_shelf;                 /* and it is on the shelf: drawn dim */
    const char *mod_name, *licence;         /* the focused stage's */
    const char *status;                     /* its module's state at a glance (abi 14), or 0 */
    const char *stage_label;                /* the focused stage's title, if not its own (MIDI FX) */
    const struct mod_param *params;
    const float *values;
    const char *(*label)(unsigned param, float value);  /* the module's words for values, or 0 */
    unsigned nparams, page;
    const uint8_t *map;                     /* or 0: page p's cells are map[4p .. 4p+3] (VIEW_NONE: empty), */
    unsigned npages;                        /* npages of them (MIX's groups, the set's) */
    const char *const *page_names;          /* VIEW_SETUP: the list, page shown lit */
    const uint8_t *list;                    /* VIEW_LIST (PLAN 4.3): its lines' parameters, */
    unsigned nlist, list_pos;               /* how many, the one encoder 1 sets */
#define SC_ROW          24
#define SONG_ROWS       5                   /* VIEW_SONGS: the song list's lines */
    const char (*src_rows)[2][SC_ROW];      /* VIEW_SOURCE (app/source.h): nlist lines, name and value;
                                             * VIEW_SONGS: the song list's lines, name and lists */
    int song_list;                          /* VIEW_SONGS: the list shown (0-21), -1 all songs */
    const int8_t *wave_lo, *wave_hi;        /* VIEW_KEYS: a sampler's slice in place of the set's columns, */
    unsigned nwave;                         /* nwave columns (0: the columns), each low to high, +-SC_WAVE_H; */
    int wave_mark[2];                       /* its start and end at x, -1 not in sight */
    unsigned pg_n, pg_cur;                  /* the page row: the shown thing's pages, the one shown */
    const char *pg_name[8];                 /* their names (0: numbers) */
    const char *const *short_names;         /* a knob's label where its name is longer than a cell
                                             * shows (7): the page's title gives the rest; or 0 */
    const char *page_title;                 /* a module's page's own name (abi 12), or 0 */
    unsigned idle;                          /* the knobs shown can't be heard (their stage bypassed): dim */
    unsigned nmodded;                       /* the parameters shown that an LFO, a control, the wheel or */
    uint16_t modded[8];                     /* aftertouch moves: their names drawn ~amber (LFO_REVIEW a) */
    unsigned nlaned;                        /* the parameters shown with knob moves recorded (lanes.h): */
    uint16_t laned[4];                      /* a red dot by the name */
    unsigned grid_first, grid_rows;         /* VIEW_GRID (abi 13): pages drawn as one table */
    const char *const *grid_cols;           /* its columns' names, or 0 */
    const struct mod_pick *pick;            /* a pick page (abi 2.1; VIEW_GRID): its choices as a table, */
    unsigned pick_c;                        /* the one chosen lit */
    int view;
    float euclid[7];                        /* mode, rhy steps, beats, offset, pat steps, beats, offset */
    int euclid_pos[2];                      /* the rhythm's step and the pattern's, -1 none */
    const struct sc_note *roll;             /* VIEW_ROLL (seq2): its notes, */
    unsigned roll_n, roll_len, roll_zoom;   /* how many, the loop (96ths; 0 empty), the steps shown, */
    unsigned roll_nkeys, roll_low, roll_bar;    /* the keys shown and the lowest, a bar (96ths), */
    unsigned roll_gen;                      /* the notes' change count, */
    int roll_pos;                           /* the playhead (96ths into the loop, -1 stopped), */
    const uint8_t *roll_held;               /* the keys held (velocity a key, 128) */
    const int *roll_down;                   /* a first take: where each held key went down (its pos; -1 up), or 0 */
    int roll_cur;                           /* the edit page's cursor: its 16th's start (96ths; -1 none), */
    unsigned roll_cur_key, roll_from;       /* its key, and where the window starts when stopped (96ths) */
    unsigned roll_scale;                    /* the song's scale: bit n pitch class n (0: the piano's) */
    const uint8_t *mv_v[4];                 /* VIEW_MOVES (the knob moves, app/lanes.h): each lane's points, */
    const char *mv_names[4];                /* its knob's name; */
    unsigned mv_n, mv_npts, mv_sel;         /* how many (also on VIEW_LIST's line), points a loop, the one picked; */
    int mv_x;                               /* the point playing, -1 none */
    float lanes[5][4];                      /* VIEW_LANES (lanes): each lane's steps, beats, offset, note */
    int lanes_pos[5];                       /* the step each is on, -1 none (stopped) */
    unsigned lanes_lit;                     /* the lane chosen (5: all) */
    const uint8_t *notes;                   /* 128: sounding */
    float levels[5];                        /* VIEW_MIX, the track's: level, send A, send B, pan (0-100, 50 the
                                             * centre); [4] 1 while it is muted */
    const char *send_fx[2];                 /* VIEW_MIX: the effect on send A and B, 0 none (a send level
                                             * with nothing there turns and nothing is heard: the user) */
    float peak;                             /* the output's peak, 0-1 */
    unsigned voices;
    const char *message;
    float wet;                              /* the effect shown: its share */
    const char *info;                       /* while choosing: what the module shown does, or 0 */
    unsigned track, tscope;                 /* the focused track 1-5 (0: none shown); track scope */
    unsigned keystrip;                      /* show the T/st/sc keystrip at y=220 (SET, or TRACKS/KEEP held) */
    const char *keystrip_label;             /* left label on the keystrip (song key or "KEEP") */
    unsigned half;                          /* half select on (ui.half): violet heads, label, a chip on the title */
    unsigned trk_used, st_used, sc_used;    /* keystrip: bits 0-4 used (empty=dim, used=text, active=lit) */
    unsigned trk_on;                        /* keystrip: the tracks that sound (bits 0-4), lit as the SET LEDs */
    unsigned estimate;                      /* every track at its voice limit, tenths of a % (0: none) */
    unsigned dropped;                       /* a late block or a governor's cut, this last second */
    unsigned rec_mode;                      /* REC's mark's colour: 'R' red (replace, a first take), 'D' blue (dub), 'N' grey (no recorder), 0 none */
    unsigned rec, blink;                    /* the focused track's recording (ui.rec: 1 armed, 2 recording,
                                             * 3 dubbing), and the armed blink's phase (1 shown) */
    unsigned bg;                            /* the background song's view (its palette) */
    unsigned tcpu;                          /* the focused track's share of a block, % (peak) */
    unsigned scene_no;                        /* the focused track's state, 1-7 (0: not shown) */
    unsigned set_no;                          /* the scene playing, 1-8 (0: none) */
    unsigned sc_due;                        /* the scene waiting for the grid, 1-8 (0: none): it blinks */
    const char *keyline;                    /* the bottom bar's left: key, scale, octave/transpose */
    unsigned set_dev;                         /* its mix ridden since: `Sc2*` */
    unsigned dirty;                           /* changed since saved: So01* */
    struct track_col col[5];                /* with tscope */
    unsigned kind;                          /* VIEW_KIND: the page's MOD_VIEW_* (2.3) */
    struct mod_view kv;                     /* its data, as the module's view() gave it */
    int kgen;                               /* view()'s change number */
    const float *seq;                       /* VIEW_SEQ: its steps */
    unsigned seq_len, seq_cur, seq_edit;    /* the length, the step being edited, the edit page's up */
    int seq_pos;                            /* the step playing, -1 none */
    int seq_beat, seq_beats;                /* a long step's beat playing (-1 none), of its beats */
    const char *(*seq_label)(unsigned param, float value);
    unsigned type_param;                    /* a page where TYPE is a knob too (five things on five
                                             * knobs: the EQ's bands, the mixer's tracks): its
                                             * parameter + 1, drawn as a fifth cell; 0 none */
    const signed char *mcells;              /* VIEW_MASTER: the parameters under TYPE (none: it pages) and 1-4, -1 none */
    float gr_db, wall_db;                   /* VIEW_MASTER: taken off by the compressor and soft limiter, the wall */
};

static const char *const view_stage[6] = { "SOURCE", "MIDI FX", "VOICE", "INSERT", "MIX", "SEND" };

#define VIEW_NONE       0xFF                /* a map's empty cell */
/* The parameter under encoder k (0-3) on the page shown, or -1. */
static int view_param(const struct shuttle_view *v, unsigned k)
{
    unsigned i = 4 * v->page + k;
    if (v->view == VIEW_MASTER && v->mcells)    /* the master's pages: encoders 1-4 (TYPE pages) */
        return v->mcells[k + 1] >= 0 && v->params && (unsigned)v->mcells[k + 1] < v->nparams ? v->mcells[k + 1] : -1;
    if (v->map)
        i = i < 4 * v->npages && v->map[i] != VIEW_NONE ? v->map[i] : v->nparams;
    return v->params && i < v->nparams ? (int)i : -1;
}
static unsigned view_pages(const struct shuttle_view *v) { return v->map ? v->npages : (v->nparams + 3) / 4; }

/* x with d decimals (0-2) into s, by integers: the C library's %f is software doubles, about
 * 40 us a number on this DSP, too slow to do for every cell in every block. */
static char *sc_fixed(char *s, float x, int d)
{
    static const unsigned scale[3] = { 1, 10, 100 };
    char tmp[16];
    uint32_t v;
    int n = 0, neg = x < 0;
    if (!(x == x))
        return strcpy(s, "nan");
    if (neg)
        x = -x;
    if (x > 4e7f)
        x = 4e7f;
    v = (uint32_t)(x * scale[d] + 0.5f);
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
        if (n == d)
            tmp[n++] = '.';
    } while (v || n <= d + (d > 0));
    if (neg && (n > 1 || tmp[0] != '0'))
        tmp[n++] = '-';
    {
        int i;
        for (i = 0; i < n; i++)
            s[i] = tmp[n - 1 - i];
        s[n] = 0;
    }
    return s;
}

static char sc_sig[60][160];              /* 0 status, 1 chain, 2 stage, 3 keys, 4 OUT, 5 stage body, 6-9 cells,
                                             * 10 the rings' markers, 12 scope clearing,
                                             * 13-17 its columns, 18 its message, 19-22 seq's grid, 23-28 a module's grid,
                                             * 29 the master's TYPE cell, 30 its picture, 31-34 the cells' values,
                                             * 35 what the body shows (levels, voices, message),
                                             * 36 the stage's status (seq's mode), 37 the status line's right, 41 the page row,
                                             * (44 was the naming screen, gone in phase 5), 45-49 the set strip's columns,
                                             * 58 the track strip, 59 the bottom bar (screen v2) */
/* A budget for one call of screen_draw (cycles; 0: none): a piece whose last drawing took more
 * waits for a call with more room (sc_skipped says one did), so drawing never runs past the
 * time the audio has left. The host, and the tests, set none. */
static uint32_t sc_budget;
/* From when the budget runs: the pieces' checks before the one drawn (their signatures, a
 * snprintf each) took 0.14 ms of it, and a piece measured against the whole budget ran
 * past it by that, three late blocks in a take (2026-11-08). Each is measured against
 * what is left. */
static uint32_t sc_from;
#define SC_OVER(id) (sc_budget && (uint64_t)sc_cost[id] + (uint32_t)(FB_CYCLES() - sc_from) > sc_budget)
#define SC_BODY_STRIP   38                  /* sc_cost only: the body's strips and wrapped lines, */
#define SC_BODY_PAGE    39                  /* and the page drawn on it (no signature of their own), */
#define SC_BODY_RING    40                  /* and euclid's second ring, after it */
#define SC_PAGE         41                  /* the page row (was the page popover's) */
#define SC_KEYS_ALL     42                  /* sc_cost only: the whole keyboard (60 keys, 0.46 ms), */
#define SC_MPIC_EQ      43                  /* and the master's EQ curve (58 lines of filter maths): */
                                            /* each far dearer than the same piece's other drawing */
#define SC_WAVE         44                  /* a sampler's slice (sc_keyboard; was the naming screen's) */
#define SC_GRID_FULL    45                  /* sc_cost only: a seq grid row drawn whole (sc_grid) */
#define SC_CRING        46                  /* sc_cost only: a cell's ring (46-49, a cell each), */
#define SC_CTEXT        50                  /* its value and unit (50-53), */
#define SC_VTEXT        54                  /* and its value alone after a turn (54-57; the ring 31-34): */
                                            /* parts of a knob each about as dear as the others, so one */
                                            /* fits where the whole didn't (the user, 2026-11-21) */
static uint32_t sc_cost[60];                /* each piece's drawing, its recent longest */
static int sc_skipped, sc_last = -1;        /* sc_last: the piece this call drew */
static uint32_t sc_t0;                      /* when it began drawing */

/* A piece left out for its cost: that cost a little less each time, so a piece learned too
 * dear once (a slow moment) is tried again in a few seconds; never retried, seq's grid row
 * stayed stale at 58 % (2026-11-04). */
/* sc_wait_*: while a control waits for the panel (sc_hurry), the last piece left out, its cost
 * and the budget left (the profile, prof.h). */
static int sc_hurry;
/* Dynamic CPU-scaled update ceiling for cosmetic / fast-moving elements (the user, 2026-11-22):
 * smoothly slows from fast_ms (~25 fps at 0 % CPU) to slow_ms (~3 fps at >=80 % CPU), using
 * coprime periods (41/331, 43/347, 47/359, 53/353, 67/367 ms) so elements don't pile up on the
 * same block. Never applied to user-action feedback (knobs, stage header, status msg, keystrip). */
/* Not cosmetic: what the player times against, seq's playhead and bar.beat, keep up with 16ths at
 * 150 BPM (100 ms) at any load. At 359 ms, seq lit 8 of 16 steps at 100 BPM (the user, 2026-11-29);
 * a playhead move is two cells, about ten a second. */
#define SC_PLAY_FAST_MS 47
#define SC_PLAY_SLOW_MS 97
#define SC_BAR_FAST_MS  67
#define SC_BAR_SLOW_MS  89
static uint32_t sc_rate_ms(unsigned cpu, uint32_t fast_ms, uint32_t slow_ms)
{
    unsigned load = cpu > 80 ? 80 : cpu;
    return fast_ms + (slow_ms - fast_ms) * load / 80u;
}
#ifndef _TMS320C6X
static int sc_rate_host;                    /* the host: off, but a test may try the unit's rates */
#endif
static int sc_too_soon(uint32_t at, unsigned cpu, uint32_t fast_ms, uint32_t slow_ms)
{
#ifdef _TMS320C6X
    return sc_hurry || FB_CYCLES() - at < sc_rate_ms(cpu, fast_ms, slow_ms) * CYCLES_PER_MS;
#else
    return sc_rate_host && FB_CYCLES() - at < sc_rate_ms(cpu, fast_ms, slow_ms) * 372000u;  /* (the unit's cycles) */
#endif
}
static int sc_floor;                        /* the floor's pass (view.h): a piece left out keeps its cost,
                                             * so a dear one isn't learned cheap and then drawn on it */
static uint32_t sc_wait_id, sc_wait_cost, sc_wait_left;
/* A piece left out other than the status line (0, its right 37: the CPU and the bar, new all the
 * time): with only those waiting, what a control changed is on the panel. */
static int sc_skipped_other;
static int sc_skip(unsigned id)
{
    if (id != 0 && id != 37)
        sc_skipped_other = 1;
    if (sc_hurry) {
        uint32_t used = (uint32_t)(FB_CYCLES() - sc_from);
        sc_wait_id = id, sc_wait_cost = sc_cost[id], sc_wait_left = sc_budget > used ? sc_budget - used : 0;
    }
    if (sc_cost[id] && !sc_floor)           /* (0 - 1 wrapped to 4e9: SC_OVER's sum then wrapped */
        sc_cost[id] -= sc_cost[id] / 512 + 1;   /* too, and the piece drew as if free, 2026-11-08) */
    sc_skipped = 1;
    return 0;
}

/* As sc_changed, its cost kept apart (cost: an SC_ id of its own) when this drawing of the
 * piece is much dearer than its usual one: learned from the cheap one it overran its budget
 * (a read-only audit by agy, 2026-11-08). */
static int sc_changed_as(unsigned id, unsigned cost, const char *sig)
{
    if (!strcmp(sc_sig[id], sig))
        return 0;
    if (SC_OVER(cost))
        return sc_skip(cost);               /* changed, but not now */
    snprintf(sc_sig[id], sizeof sc_sig[id], "%s", sig);
    sc_last = (int)cost, sc_t0 = FB_CYCLES();
    return 1;
}

static int sc_changed(unsigned id, const char *sig)
{
    return sc_changed_as(id, id, sig);
}

/* The next part of a piece drawn in parts: 1 if it fits now (as sc_changed). */
static int sc_more(unsigned id)
{
    if (SC_OVER(id))
        return sc_skip(id);
    sc_last = (int)id, sc_t0 = FB_CYCLES();
    return 1;
}

/* After a call that drew: what its drawing cost (from when it was let draw: the other pieces'
 * checks before it in the round are not its), for that piece's next time. */
static void sc_learn(void)
{
    uint32_t cycles = FB_CYCLES() - sc_t0;
    if (sc_last >= 0) {
        uint32_t *c = &sc_cost[sc_last];
        *c = cycles > *c ? cycles : *c - *c / 16;
        if (sc_last >= 13 && sc_last <= 17) {   /* the scope's columns: an empty one is cheap, */
            unsigned i;                     /* and one just filled drew 0.45 ms on an empty's 0.13 */
            for (i = 13; i <= 17; i++)      /* (a late block, 2026-11-08): each costs the dearest */
                if (sc_cost[i] < *c)
                    sc_cost[i] = *c;
        }
    }
}

/* The status line's message. One that runs off the screen is kept for the host tests to name
 * (the review 2026-11-27 C17: every text fits, a test says so). */
/* The body (screen v2, stage 4): 46-240, the header and the status row gone. The pictures keep
 * their size for now, moved up by SC_UP (old row 110 is 52); stage 5 draws them at the body's
 * size. Their readouts sit at its foot: the voices, OUT, a line of hints, and the message band
 * over its last rows while there is something to say. */
#define SC_BODY_Y       46
#define SC_BODY_END     241                 /* (the page row's) */
#define SC_UP           58
#define SC_FOOT_VOICES  172                 /* voices / muted */
#define SC_FOOT_OUT     190                 /* OUT and its meter (2 rows lower) */
#define SC_FOOT_HINT    209                 /* the page's hint line */
#define SC_MSG_Y        225                 /* the message band, 16 rows */
static unsigned sc_msg_over;
static char sc_msg_long[48];
static void sc_message(const char *m)
{
    if (m[0] == 1) {                        /* the lists' letters (view.h): 10 px each, as the white keys */
        int run = -1, shown = -1, l, n;
        char c[2] = "";
        for (n = 0; m[1 + n] && m[1 + n] != '|'; n++)
            ;
        if (m[1 + n] == '|' && m[2 + n] && m[3 + n])
            run = m[2 + n] == '-' ? -1 : m[2 + n] - 'A', shown = m[3 + n] == '-' ? -1 : m[3 + n] - 'A';
        for (l = 0; l < n; l++) {
            int x = 6 + 10 * l, used = m[1 + l] < 'a';
            c[0] = (char)('A' + l);
            fb_text(x, SC_MSG_Y + 1, c, l == run ? SR(R_INFO) : used ? S_TEXT : S_DIM, FB_CLEAR, 1);
            if (l == shown)
                fb_rect(x, SC_MSG_Y + 14, 7, 1, S_TEXT);
        }
        return;
    }
    if (m[0] == 2) {                        /* an alert (a take's last bar before its most): amber across */
        fb_rect(0, SC_MSG_Y, W, 16, SR(R_ALERT));
        fb_text(4, SC_MSG_Y + 1, m + 1, S_BG, SR(R_ALERT), 1);
        return;
    }
    if (fb_text_width(m, 1) > W - 8 && !sc_msg_over++)
        snprintf(sc_msg_long, sizeof sc_msg_long, "%s", m);
    fb_text(4, SC_MSG_Y + 1, m, SR(R_INFO), FB_CLEAR, 1);
}

/* Screen v2's small text (6x10, 6 px a letter, no gap of its own: the glyphs keep one): for
 * secondary words (units, labels, the set's place). bg FB_CLEAR leaves the background.
 * Returns the width drawn. */
static int sc_small(int x, int y, const char *s, uint16_t fg, uint16_t bg)
{
    int x0 = x;
    for (; *s; s++, x += 6) {
        unsigned ch = (unsigned char)*s, col, r;
        if (ch < 0x20 || ch > 0x7E)
            ch = '?';
        for (col = 0; col < 6; col++) {
            unsigned bits = FONT10_COLS[ch - 0x20][col];
            for (r = 0; r < FONT10_H; r++)
                if (bits >> r & 1)
                    fb_pixel(x + (int)col, y + (int)r, fg);
                else if (bg != FB_CLEAR)
                    fb_pixel(x + (int)col, y + (int)r, bg);
        }
    }
    return x - x0;
}

static int sc_small_width(const char *s)
{
    return 6 * (int)strlen(s);
}

/* The side strips' letters (5x8): 'M' over the master, '%' over the CPU. */
static void sc_cap(int x, int y, char c, uint16_t fg)
{
    const uint8_t *g = FONT10_CAPS[c == '%'];
    unsigned col, r;
    for (col = 0; col < 5; col++)
        for (r = 0; r < 8; r++)
            if (g[col] >> r & 1)
                fb_pixel(x + (int)col, y + (int)r, fg);
}

/* The top bar (screen v2, docs/design/2026-12-02-screen-v2-design.md): the song and the transport.
 * Left the song's short name (and * unsaved), then the set's place in the small font; right, at
 * fixed places so nothing moves: REC's circle, PLAY's icon, bar.beat, the tempo, the clock (its
 * letter left of a small clock; lost: crossed red), the battery on batteries. The fill is the
 * load's colour; until the CPU's side strip (stage 4) a line along the foot says the CPU. The
 * track, the latch, the octave, the state and the scene left it (the strip; the bottom bar). */
#define SC_TOP_H        16
#define SC_REC_X        121                 /* REC's circle: its centre */
#define SC_REC_Y        7
#define SC_PLAY_X       129                 /* PLAY's icon: 7 px */
#define SC_BEAT_X       138                 /* bar.beat: five letters */
#define SC_TEMPO_X      176                 /* the tempo: five letters */
#define SC_CLK_X        213                 /* the clock's letter, then its icon (9 px) */
#define SC_BAT_X        232                 /* the battery: 6 px */

static uint16_t sc_load_colour(const struct shuttle_view *v)
{
    /* What really runs wins over the estimate, which is a forecast: lates began at about 79 % on
     * the unit, and one flashes red itself. */
    return v->dropped ? S_BAR_OVER : v->cpu >= 85 ? S_BAR_HIGH : v->cpu >= 65 ? S_BAR_NEAR
           : v->estimate > 1000 ? S_BAR_EST : v->estimate ? S_BAR_OK : S_BAR;
}

/* Two pieces: the bar (seldom: the song, REC, the tempo, the clock) and the beat with the CPU
 * line (every beat, rate limited), which clears only its own place. */
static int sc_status(const struct shuttle_view *v)
{
    char sig[96], s[16];
    uint16_t bar = sc_load_colour(v);
    unsigned cpu = v->cpu > 99 ? 99 : v->cpu;
    int big = v->rec >= 2 || (v->rec == 1 && v->blink);
    snprintf(sig, sizeof sig, "%s%s|%s|%x|%u%c%d|%u|%u|%s|%u", v->song, v->dirty ? "*" : "", v->setst, bar, v->rec, v->rec_mode ? v->rec_mode : '-',
             big, v->running, v->bpm10, v->clock ? v->clock : "", v->battery);
    if (strcmp(sc_sig[0], sig)) {
        int x;
        if (!sc_changed(0, sig))
            return 0;
        fb_rect(0, 0, SC_BEAT_X, SC_TOP_H - 2, bar);
        fb_rect(SC_BEAT_X + 35, 0, W - SC_BEAT_X - 35, SC_TOP_H - 2, bar);
        fb_rect(0, SC_TOP_H - 2, W, 2, bar);
        snprintf(s, sizeof s, "%s%s", v->song, v->dirty ? "*" : "");
        x = 2 + fb_text(2, 1, s, S_TEXT, FB_CLEAR, 1);
        if (v->setst[0]) {                  /* the set's place, the next song (the review C18) */
            char st[24];
            int room = (SC_REC_X - 9 - x) / 6;
            snprintf(st, sizeof st, "%.*s", room > 0 ? room : 0, v->setst);
            sc_small(x + 2, 4, st, S_TEXT, FB_CLEAR);
        }
        if (v->rec_mode) {                  /* REC (the owner, 2026-12-01): always there, the large
                                             * circle's place kept. Its colour is how REC writes (blue
                                             * dub, red replace or a first take; grey: REC can't record
                                             * here), its size when: small if you press REC, large
                                             * blinking pending, large solid recording (white-edged, to
                                             * show on the red bar) */
            uint16_t ink = v->rec_mode == 'D' ? SR(R_DUB) : v->rec_mode == 'R' ? SR(R_REPLACE) : S_MUTED;
            if (big)
                fb_ring(SC_REC_X, SC_REC_Y, 5, 0, S_TEXT), fb_ring(SC_REC_X, SC_REC_Y, 4, 0, ink);
            else
                fb_ring(SC_REC_X, SC_REC_Y, 2, 0, ink);
        }
        if (v->running) {                   /* PLAY's state: a triangle playing, a square stopped */
            int c;
            for (c = 0; c < 5; c++)
                fb_rect(SC_PLAY_X + c, 3 + c, 1, 9 - 2 * c, S_TEXT);
        } else
            fb_rect(SC_PLAY_X, 4, 7, 7, S_TEXT);
        snprintf(s, sizeof s, "%3u.%u", v->bpm10 / 10, v->bpm10 % 10);
        fb_text(SC_TEMPO_X, 1, s, S_TEXT, FB_CLEAR, 1);
        {                                   /* the clock: I internal, E outside (USB, SYNC); lost: crossed */
            int lost = v->clock && !strcmp(v->clock, "LOST"), cx = SC_CLK_X + 11;
            if (!lost)
                sc_small(SC_CLK_X, 3, v->clock && !strcmp(v->clock, "INT") ? "I" : "E", S_TEXT, FB_CLEAR);
            fb_ring(cx, SC_REC_Y, 4, 3, S_TEXT);
            fb_rect(cx, SC_REC_Y - 2, 1, 3, S_TEXT), fb_rect(cx, SC_REC_Y, 2, 1, S_TEXT);
            if (lost)
                fb_line(cx - 6, SC_REC_Y + 5, cx + 5, SC_REC_Y - 5, SR(R_DANGER)), fb_line(cx - 5, SC_REC_Y + 5, cx + 6, SC_REC_Y - 5, SR(R_DANGER));
        }
        if (v->battery) {                   /* on batteries: a cell, filled by its level (BAT! red) */
            uint16_t c = v->battery == 1 ? SR(R_DANGER) : v->battery == 2 ? SR(R_WARN) : S_TEXT;
            int fill = v->battery == 1 ? 2 : 2 * (v->battery - 1) + 1;
            fb_frame(SC_BAT_X, 3, 6, 10, c), fb_rect(SC_BAT_X + 2, 2, 2, 1, c);
            fb_rect(SC_BAT_X + 1, 12 - fill, 4, fill, c);
        }
        sc_sig[37][0] = 0;                  /* the beat, on the new bar */
        return 1;
    }
    snprintf(sig, sizeof sig, "%u.%u|%u|%u|%x", v->bar % 1000, v->beat % 10, cpu, v->estimate, bar);
    {                                       /* the beat and the CPU: coprime rate ceiling */
        static uint32_t at;                 /* (SC_BAR_: 67 -> 89 ms), skipped if the bar just redrew (sc_sig[37] empty) */
        if (sc_sig[37][0] && sc_too_soon(at, v->cpu, SC_BAR_FAST_MS, SC_BAR_SLOW_MS))
            return 0;
        if (!sc_changed(37, sig))
            return 0;
        at = FB_CYCLES();
    }
    fb_rect(SC_BEAT_X, 0, 35, SC_TOP_H - 2, bar);
    fb_rect(0, SC_TOP_H - 2, W, 2, bar);
    snprintf(s, sizeof s, "%3u.%u", v->bar % 1000, v->beat % 10);
    fb_text(SC_BEAT_X, 1, s, S_TEXT, FB_CLEAR, 1);
    fb_rect(0, SC_TOP_H - 1, W * (int)cpu / 100, 1, S_TEXT);    /* (the bar's colour says how much) */
    if (v->estimate) {
        unsigned e = v->estimate > 1000 ? 1000 : v->estimate;
        fb_rect((int)(W * e / 1000) - 1, SC_TOP_H - 2, 2, 2, SR(R_WARN));
    }
    return 1;
}

/* The track strip (screen v2): under the top bar, a column a track over its button, its level
 * now (green, amber near the top), muted a red line in its place, the focused track framed
 * white, a latch a cyan edge along its top. A live readout: rate limited as the master's meters. */
/* The strip sits under the top bar, over the stage buttons: the screen goes from the song to
 * all tracks to the focused track to its page (2026-12-02: tried under the buttons, where it
 * joined TRACKS' columns, but it cut the buttons from the page they pick; the owner kept it here). */
#define SC_STRIP_Y      SC_TOP_H
#define SC_CHAIN_Y      24                  /* the stage buttons' boxes, SC_CHAIN_H tall (24-44, a gap) */
#define SC_CHAIN_H      21
#define SC_STRIP_H      7
#define SC_STRIP_COL    48
#define SC_STRIP_SIG    58                  /* (44-57 are taken: SC_WAVE, the cells' costs) */
static int sc_strip(const struct shuttle_view *v)
{
    char head[48], sig[96];
    unsigned t;
    size_t n;
    int lv[5];
    static uint32_t at;
    for (t = 0; t < 5; t++) {
        float p = v->tpeak[t] > 1 ? 1 : v->tpeak[t] < 0 ? 0 : v->tpeak[t];
        lv[t] = v->mute_mask >> t & 1 ? -1 : (int)(p * 41 + 0.5f);
    }
    snprintf(head, sizeof head, "%u|%x|%x|%x", v->track, v->mute_mask, v->latch_mask, v->trk_used);
    snprintf(sig, sizeof sig, "%s|%d %d %d %d %d", head, lv[0], lv[1], lv[2], lv[3], lv[4]);
    n = strlen(head);                       /* only a level changed: it can wait its turn */
    if (sc_sig[SC_STRIP_SIG][0] && !strncmp(sc_sig[SC_STRIP_SIG], head, n) && sc_sig[SC_STRIP_SIG][n] == '|'
        && sc_too_soon(at, v->cpu, 53, 353))
        return 0;
    if (!sc_changed(SC_STRIP_SIG, sig))
        return 0;
    at = FB_CYCLES();
    fb_rect(0, SC_STRIP_Y, W, SC_STRIP_H + 1, S_BG);
    for (t = 0; t < 5; t++) {
        int x = (int)t * SC_STRIP_COL, mx = x + 3, mw = SC_STRIP_COL - 7, my = SC_STRIP_Y + 2, foc = (int)t + 1 == (int)v->track;
        fb_rect(x, SC_STRIP_Y, SC_STRIP_COL - 1, SC_STRIP_H, foc ? S_LINE : S_CELL);
        fb_rect(mx, my, mw, 3, S_BG);
        if (lv[t] < 0)
            fb_rect(mx, my + 1, mw, 1, SR(R_MUTE));
        else if (lv[t] > 0) {
            int g = lv[t] < 31 ? lv[t] : 31;
            fb_rect(mx, my, g, 3, SR(R_LEVEL));
            if (lv[t] > 31)
                fb_rect(mx + 31, my, lv[t] - 31, 3, SR(R_LEVEL_HOT));
        }
        if (foc)
            fb_frame(x, SC_STRIP_Y, SC_STRIP_COL - 1, SC_STRIP_H, S_TEXT);
        if (v->latch_mask >> t & 1)
            fb_rect(x, SC_STRIP_Y, SC_STRIP_COL - 1, 1, SR(R_LATCH));
    }
    return 1;
}

/* The bottom bar (screen v2): the keyboard, always shown. Left, what the white keys play (key,
 * scale, octave/transpose), the whole bar violet in half select; right, the black keys in three
 * groups, each a letter in its colour on a dark chip and five cells: M the mutes (lit red), st the
 * focused track's states (the one playing lit green), sc the scenes (lit cyan, a waiting one
 * blinking). Empty slots dim. */
#define SC_BOT_Y        304
#define SC_BOT_H        16
#define SC_BOT_SIG      59
#define SC_BOT_X0       76                  /* where the groups begin: the key's text fits before */
static const char *const sc_bot_grp[3] = { "M", "st", "sc" };
static int sc_bot_x(unsigned g, unsigned i)  /* group g's cell i (0-4): its left */
{
    int x = SC_BOT_X0;
    unsigned k;
    for (k = 0; k < g; k++)
        x += sc_small_width(sc_bot_grp[k]) + 2 + 1 + 5 * 8 + 1;
    return x + sc_small_width(sc_bot_grp[g]) + 2 + 1 + 8 * (int)i;
}
static int sc_bottom(const struct shuttle_view *v)
{
    char sig[96], s[16];
    uint16_t bg = v->half ? S_HALF : S_BAR, off = v->half ? S_HALF_DIM : S_BG;
    unsigned g, i, due_on = v->sc_due && v->blink;
    snprintf(sig, sizeof sig, "%u|%.12s|%x|%x|%x|%x|%u|%u|%u%u|%u", v->half, v->keyline ? v->keyline : "", v->mute_mask, v->trk_used,
             v->st_used, v->sc_used, v->scene_no, v->set_no, v->set_dev, v->sc_due, due_on);
    if (!sc_changed(SC_BOT_SIG, sig))
        return 0;
    fb_rect(0, SC_BOT_Y, W, SC_BOT_H, bg);
    snprintf(s, sizeof s, "%.10s", v->keyline ? v->keyline : "");
    fb_text(3, SC_BOT_Y + 1, s, v->half ? S_BG : S_MUTED, FB_CLEAR, 1);
    for (g = 0; g < 3; g++) {
        uint16_t lit_c = g == 0 ? SR(R_MUTE) : g == 1 ? SR(R_STATE) : SR(R_SCENE);
        int cx = sc_bot_x(g, 0), lw = sc_small_width(sc_bot_grp[g]) + 2;
        fb_rect(cx - 1 - lw, SC_BOT_Y + 2, lw, SC_BOT_H - 4, S_BAR);      /* its dark chip */
        sc_small(cx - lw, SC_BOT_Y + 3, sc_bot_grp[g], g == 0 ? SR(R_MUTE) : lit_c, FB_CLEAR);
        for (i = 0; i < 5; i++) {
            unsigned used = (g == 0 ? v->trk_used : g == 1 ? v->st_used : v->sc_used) >> i & 1;
            int lit = g == 0 ? (int)(v->mute_mask >> i & 1) : g == 1 ? v->scene_no == i + 1
                      : v->set_no == i + 1 || (v->sc_due == i + 1 && due_on);
            int x = sc_bot_x(g, i);
            fb_rect(x, SC_BOT_Y, 7, SC_BOT_H, lit ? lit_c : off);
            snprintf(s, sizeof s, "%u", i + 1);
            fb_text(x, SC_BOT_Y + 1, s, lit ? S_BG : used ? S_TEXT : S_DIM, FB_CLEAR, 1);
            if (g == 2 && v->set_no == i + 1 && v->set_dev)     /* the scene's mix ridden since: a bar over it */
                fb_rect(x, SC_BOT_Y, 7, 2, S_TEXT);
        }
    }
    return 1;
}

static int sc_chain(const struct shuttle_view *v)
{
    char sig[96], name[8];                  /* six characters fit a box (the widest 41 px of ink) */
    unsigned i;
    snprintf(sig, sizeof sig, "%u %u %s %s %s %s %s %s |b%x", v->focus, v->bypass, v->pending ? v->pending : "",
             v->stage_mod[0], v->stage_mod[1], v->stage_mod[2], v->stage_mod[3], v->stage_mod[4], v->mfx_byp);
    if (!sc_changed(1, sig))
        return 0;
    fb_rect(0, SC_STRIP_Y + SC_STRIP_H + 1, W, SC_BODY_Y - (SC_STRIP_Y + SC_STRIP_H + 1), S_BG);
    /* five boxes over the track scope's five columns (SC_COL), each button's tab over its track:
     * the sends' A and B at the end went (the user, 2026-11-21: the set names them now) */
    for (i = 0; i < 5; i++) {
        int x = (int)i * 48, f = i == v->focus, by = v->bypass >> i & 1;
        const char *n = f && v->pending ? v->pending : v->stage_mod[i];
        uint16_t edge = f ? (v->pending ? SR(R_CHOOSE) : SR(R_FOCUS)) : S_DIM;
        snprintf(name, sizeof name, "%.6s", n);
        if (f)
            fb_rect(x, SC_CHAIN_Y, 46, SC_CHAIN_H, edge);
        else
            fb_frame(x, SC_CHAIN_Y, 46, SC_CHAIN_H, edge);
        if (i == 1 && v->mfx_byp && !(f && v->pending)) {  /* a chain: each part bypassed dimmed, struck */
            int tx = x + 23 - fb_text_width(name, 1) / 2, part = 0;
            char *c = name;
            while (*c) {
                char seg[8], *e = strchr(c, '>');
                int n = e ? (int)(e - c) : (int)strlen(c), w, off = v->mfx_byp >> part & 1;
                snprintf(seg, sizeof seg, "%.*s", n, c);
                w = fb_text(tx, SC_CHAIN_Y + 3, seg, off ? (f ? S_LINE : S_DIM) : f ? S_BG : S_TEXT, FB_CLEAR, 1);
                if (off)
                    fb_rect(tx, SC_CHAIN_Y + 10, w - 1, 2, f ? S_LINE : S_DIM);
                tx += w, c += n;
                if (*c == '>')
                    tx += fb_text(tx, SC_CHAIN_Y + 3, ">", f ? S_BG : S_TEXT, FB_CLEAR, 1), c++, part++;
            }
            continue;
        }
        fb_text_centre(x + 23, SC_CHAIN_Y + 3, name, f ? S_BG : by ? S_DIM : S_TEXT, FB_CLEAR, 1);
        if (by)
            fb_rect(x + 4, SC_CHAIN_Y + 10, 38, 2, f ? S_BG : S_DIM);
    }
    return 1;
}

/* Euclid's rings: the rhythm outside, the pattern inside (chalkwalk-music's E(k, n)). */
static int sc_hit(int pos, int steps, int pulses, int offset)
{
    int i;
    if (steps <= 0 || pulses <= 0)
        return 0;
    if (pulses > steps)
        pulses = steps;
    i = (pos - offset) % steps;
    if (i < 0)
        i += steps;
    return (i * pulses) % steps < pulses;
}

/* Where a ring's step i is: its dot's centre, its size, and the marker's place between
 * the rings (the outer ring's inside, the inner one's outside: nothing else is there) */
static void sc_ring_at(const struct shuttle_view *v, int ring, int i, int *x, int *y, int *mx, int *my)
{
    int n = (int)(v->euclid[1 + 3 * ring] + 0.5f), r = ring ? 30 : 54;
    int dot = n > 16 ? (ring ? 3 : 4) : (ring ? 5 : 7), m = ring ? r + dot + 3 : r - dot - 3;
    float a = 6.2831853f * i / (n > 0 ? n : 1);
    *x = 120 + (int)(r * sinf(a) + (a < 3.1416f ? 0.5f : -0.5f)), *y = 160 - SC_UP - (int)(r * cosf(a) + 0.5f);
    *mx = 120 + (int)(m * sinf(a) + (a < 3.1416f ? 0.5f : -0.5f)), *my = 160 - SC_UP - (int)(m * cosf(a) + 0.5f);
}

/* The step each ring is on, as a small mark beside its dot (only the marks change) */
/* A lane's step as the screen has it (VIEW_LANES): rows of dots, 6 px apart, from x 46 */
#define LANE_X(i)       (46 + 6 * (i))
#define LANE_Y(l)       (118 - SC_UP + 19 * (l))
static int sc_lane_marks(const struct shuttle_view *v)
{
    static int shown[5] = { -1, -1, -1, -1, -1 };
    char sig[40];
    int l;
    if (!sc_sig[10][0])                     /* the rows drawn afresh: no mark on them yet */
        for (l = 0; l < 5; l++)
            shown[l] = -1;
    snprintf(sig, sizeof sig, "L%d,%d,%d,%d,%d", v->lanes_pos[0], v->lanes_pos[1], v->lanes_pos[2],
             v->lanes_pos[3], v->lanes_pos[4]);
    if (!sc_changed(10, sig))
        return 0;
    for (l = 0; l < 5; l++) {               /* a bar under the step playing */
        int p = v->lanes_pos[l], n = (int)(v->lanes[l][0] + 0.5f);
        if (shown[l] >= 0)
            fb_rect(LANE_X(shown[l]) - 2, LANE_Y(l) + 4, 5, 2, S_BG);
        if (p >= 0 && p < n && p < 32)
            fb_rect(LANE_X(p) - 2, LANE_Y(l) + 4, 5, 2, SR(R_PLAYHEAD));
        shown[l] = p;
    }
    return 1;
}

/* One lane's row: its note, then a dot a step, the beats lit (the round's first amber) */
static void sc_lane_row(const struct shuttle_view *v, int l)
{
    static const char *const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    int n = (int)(v->lanes[l][0] + 0.5f), k = (int)(v->lanes[l][1] + 0.5f), off = (int)(v->lanes[l][2] + 0.5f);
    int note = (int)(v->lanes[l][3] + 0.5f), i, lit = v->lanes_lit == 5 || v->lanes_lit == (unsigned)l;
    char s[12];
    uint16_t on = lit ? S_TEXT : SR(R_PULSE);
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    snprintf(s, sizeof s, "%d %s%d", l + 1, names[note % 12], note / 12 - 1);   /* (48 = C3, Shuttle's names) */
    fb_text(6, LANE_Y(l) - 7, s, lit ? S_TEXT : S_MUTED, FB_CLEAR, 1);
    for (i = 0; i < n && i < 32; i++) {
        int h = sc_hit(i, n, k, off), first = h && ((i - off) % n + n) % n == 0;
        fb_ring(LANE_X(i), LANE_Y(l), h ? 2 : 1, 0, h ? (first ? SR(R_ACCENT) : on) : S_DIM);
    }
}

/* The lanes view's rows (VIEW_MOVES): a name, then the curve from x 64 to the edge, 14 px high */
#define MV_X0           64
#define MV_W            172
#define MV_H            14
#define MV_Y(i)         (130 - SC_UP + 17 * (int)(i))
static int sc_move_marks(const struct shuttle_view *v)
{
    static int shown = -1;
    char sig[16];
    int x = v->mv_x >= 0 && v->mv_npts ? MV_X0 + (int)((unsigned)v->mv_x * MV_W / v->mv_npts) : -1;
    unsigned i;
    if (!sc_sig[10][0])                     /* the rows drawn afresh: no mark on them yet */
        shown = -1;
    x = x < 0 ? -1 : x / 3 * 3;             /* (3 px a move: fewer redraws) */
    snprintf(sig, sizeof sig, "M%d", x);
    if (!sc_changed(10, sig))
        return 0;
    for (i = 0; i < v->mv_n && i < 4; i++) {
        if (shown >= 0)
            fb_rect(shown - 1, MV_Y(i) + MV_H + 2, 3, 2, S_BG);
        if (x >= 0)
            fb_rect(x - 1, MV_Y(i) + MV_H + 2, 3, 2, SR(R_PLAYHEAD));
    }
    shown = x;
    return 1;
}

static int sc_ring_marks(const struct shuttle_view *v)
{
    static int shown[2] = { -1, -1 };
    static uint32_t at;
    char sig[24];
    int ring, x, y, mx, my;
    if (v->view == VIEW_LANES && !v->pending) {
        if (sc_sig[10][0] && sc_too_soon(at, v->cpu, 43, 347))
            return 0;
        if (!sc_lane_marks(v))
            return 0;
        at = FB_CYCLES();
        return 1;
    }
    if (v->view == VIEW_MOVES && !v->pending) {
        if (sc_sig[10][0] && sc_too_soon(at, v->cpu, 43, 347))
            return 0;
        if (!sc_move_marks(v))
            return 0;
        at = FB_CYCLES();
        return 1;
    }
    if (v->view != VIEW_EUCLID || v->pending)
        return 0;
    if (!sc_sig[10][0])                     /* the rings drawn afresh: no mark on them yet */
        shown[0] = shown[1] = -1;
    else if (sc_too_soon(at, v->cpu, 43, 347))
        return 0;
    snprintf(sig, sizeof sig, "%d,%d", v->euclid_pos[0], v->euclid_pos[1]);
    if (!sc_changed(10, sig))
        return 0;
    at = FB_CYCLES();
    for (ring = 0; ring < 2; ring++) {
        int n = (int)(v->euclid[1 + 3 * ring] + 0.5f), p = v->euclid_pos[ring];
        if (shown[ring] >= 0 && shown[ring] < n && shown[ring] < 32) {
            sc_ring_at(v, ring, shown[ring], &x, &y, &mx, &my);
            fb_ring(mx, my, 2, 0, S_BG);
        }
        if (p >= 0 && p < n && p < 32) {
            sc_ring_at(v, ring, p, &x, &y, &mx, &my);
            fb_ring(mx, my, 2, 0, SR(R_PLAYHEAD));
        }
        shown[ring] = p;
    }
    return 1;
}

/* One ring (0 rhythm, 1 pattern: with the names and the mode); both at once were 0.57 ms. */
static void sc_rings(const struct shuttle_view *v, int ring)
{
    static const char *const modes[] = { "OFF", "UP", "DOWN", "UP-DOWN", "UP-DOWN+", "CONVERGE",
                                         "DIVERGE", "PLAYED", "RANDOM", "CHORD" };
    int cx = 120, cy = 160 - SC_UP, i;
    char s[24];
    {
        int n = (int)(v->euclid[1 + 3 * ring] + 0.5f), k = (int)(v->euclid[2 + 3 * ring] + 0.5f);
        int off = (int)(v->euclid[3 + 3 * ring] + 0.5f), r = ring ? 30 : 54;
        uint16_t on = ring ? SR(R_PULSE) : S_TEXT;
        fb_ring(cx, cy, r, r - 1, S_LINE);
        for (i = 0; i < n && i < 32; i++) {
            float a = 6.2831853f * i / n;
            int x = cx + (int)(r * sinf(a) + (a < 3.1416f ? 0.5f : -0.5f)), y = cy - (int)(r * cosf(a) + 0.5f);
            int hitp = sc_hit(i, n, k, off), dot = n > 16 ? (ring ? 3 : 4) : (ring ? 5 : 7);
            fb_ring(x, y, hitp ? dot : dot / 2, 0, hitp ? (i == 0 ? SR(R_ACCENT) : on) : S_DIM);
        }
        snprintf(s, sizeof s, "E(%d,%d)%s", k, n, off ? "+" : "");
        if (off)
            snprintf(s + strlen(s), sizeof s - strlen(s), "%d", off);
        fb_text(ring ? W - 6 - fb_text_width(s, 1) : 6, 104 - SC_UP, s, on, FB_CLEAR, 1);
    }
    if (!ring)
        return;
    fb_text(6, 120 - SC_UP, "RHYTHM", S_MUTED, FB_CLEAR, 1);
    fb_text(W - 6 - fb_text_width("PATTERN", 1), 120 - SC_UP, "PATTERN", S_MUTED, FB_CLEAR, 1);
    i = (int)(v->euclid[0] + 0.5f);
    fb_text_centre(cx, cy - 7, i >= 0 && i < 10 ? modes[i] : "?", S_MUTED, FB_CLEAR, 1);
}

static void sc_meter(int x, int y, int w, int h, float f, uint16_t c)
{
    int fill = (int)(f * w + 0.5f);
    fill = fill < 0 ? 0 : fill > w ? w : fill;
    fb_rect(x, y, fill, h, c);
    fb_rect(x + fill, y, w - fill, h, S_CELL);
}


static void sc_keystrip(const struct shuttle_view *v);
static uint32_t sc_kind_shape(const struct shuttle_view *v);
#define SC_KIND         36                  /* the kinds' signature (the old header status's slot) */
/* What the old header showed (the stage, its module, page, seq's steps): its signature only. */
static int sc_stage(const struct shuttle_view *v)
{
    static int part;                        /* the next part, 0 when it is drawn */
    char sig[160], s[40];
    unsigned i, np = view_pages(v);
    if (v->view == VIEW_ROLL && !v->pending) {  /* seq2's roll has the header's room too (sc_roll) */
        if (strcmp(sc_sig[2], "roll"))
            strcpy(sc_sig[2], "roll"), sc_sig[5][0] = 0, sc_sig[11][0] = 0, part = 0;
        return 0;
    }
    snprintf(sig, sizeof sig, "%u|%s|%s|%s|%d|%d|%s|%x|%.24s|", v->focus, v->stage_label ? v->stage_label : "",
             v->mod_name ? v->mod_name : "", v->licence ? v->licence : "",
             v->view, np > 1 ? (int)v->page : -1,
             v->pending ? v->pending : "", (unsigned)(uintptr_t)v->info, v->page_title ? v->page_title : "");
    if (v->view == VIEW_EUCLID)
        for (i = 0; i < 7; i++)
            snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "%d,", (int)(v->euclid[i] + 0.5f));
    if (v->view == VIEW_LANES) {
        snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "%u:", v->lanes_lit);
        for (i = 0; i < 5; i++)
            snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "%d,%d,%d,%d;", (int)(v->lanes[i][0] + 0.5f),
                     (int)(v->lanes[i][1] + 0.5f), (int)(v->lanes[i][2] + 0.5f), (int)(v->lanes[i][3] + 0.5f));
    }
    if (v->view == VIEW_SEQ)
        snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "|%u|%u", v->seq_cur / 16, v->seq_len);
    if (v->view == VIEW_KIND)               /* a kind's shape (not where it plays): the body again */
        snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "|K%u,%08x", v->kind, (unsigned)sc_kind_shape(v));
    {                                       /* what only the body shows: the body again, not the header */
        char b[96];
        snprintf(b, sizeof b, "v%u", v->view == VIEW_FX || v->view == VIEW_MIX || v->view == VIEW_KEYS ? v->voices : 0);
        if (v->view == VIEW_MIX || v->view == VIEW_FX)
            for (i = 0; i < 5; i++)
                snprintf(b + strlen(b), sizeof b - strlen(b), ",%d", (int)v->levels[i]);
        if (v->view == VIEW_MIX)
            snprintf(b + strlen(b), sizeof b - strlen(b), "|%.8s|%.8s", v->send_fx[0] ? v->send_fx[0] : "-",
                     v->send_fx[1] ? v->send_fx[1] : "-");
        if (v->view == VIEW_MOVES) {        /* the lanes: which, the one picked, their points */
            uint32_t h = 2166136261u;
            unsigned l, k;
            for (l = 0; l < v->mv_n && l < 4; l++)
                for (k = 0, h ^= (uint32_t)(uintptr_t)v->mv_names[l]; k < v->mv_npts; k++)
                    h = (h ^ v->mv_v[l][k]) * 16777619u;
            snprintf(b + strlen(b), sizeof b - strlen(b), "|M%u,%u,%u,%08x", v->mv_n, v->mv_sel, v->mv_npts, (unsigned)h);
        }
        if (v->view == VIEW_LIST)           /* the line it is on and its value: the lines again */
            snprintf(b + strlen(b), sizeof b - strlen(b), "|L%u,%g,%u", v->list_pos, v->values[v->list[v->list_pos]], v->mv_n);
        if (v->view == VIEW_SOURCE || v->view == VIEW_SONGS) {   /* the line it is on and every */
            uint32_t h = 2166136261u;       /* line's words, hashed (the songs': names too) */
            const char *c;
            for (i = 0; i < v->nlist; i++)
                for (c = v->src_rows[i][1]; *c; c++)
                    h = (h ^ (uint8_t)*c) * 16777619u;
            if (v->view == VIEW_SONGS)
                for (i = 0, h ^= (uint32_t)v->song_list; i < v->nlist; i++)
                    for (c = v->src_rows[i][0]; *c; c++)
                        h = (h ^ (uint8_t)*c) * 16777619u;
            snprintf(b + strlen(b), sizeof b - strlen(b), "|S%u,%08x", v->list_pos, (unsigned)h);
        }
        snprintf(b + strlen(b), sizeof b - strlen(b), "|%.50s|K%u,%x,%x,%x,%x,%u,%u,%u", v->message ? v->message : "",
                 v->keystrip + 2 * v->half, v->trk_used, v->trk_on, v->st_used, v->sc_used, v->track, v->scene_no, v->set_no + 256 * v->set_dev);
        if (strcmp(sc_sig[35], b)) {
            snprintf(sc_sig[35], sizeof sc_sig[35], "%s", b);
            sc_sig[5][0] = 0;
        }
    }
    /* no header now (screen v2, stage 4: the chain names the module, the page row its pages and
     * status, the picker its licence): what it showed changing redraws the body */
    if (!strcmp(sc_sig[2], sig))
        return 0;
    snprintf(sc_sig[2], sizeof sc_sig[2], "%s", sig);
    sc_sig[5][0] = 0, sc_sig[3][0] = sc_sig[4][0] = 0;
    (void)s, (void)part;
    return 0;
}

/* The stage's body, under the header sc_stage drew (split so neither takes a block). */
/* Text in lines of up to w pixels, broken between words; at most `lines` lines. */
/* One wrapped line; returns the text after it. */
static const char *sc_wrap_line(int x, int y, int w, const char *t, uint16_t c)
{
    char line[64];
    unsigned n = 0, brk = 0;
    while (t[n] && n < sizeof line - 1) {
        line[n] = t[n], line[n + 1] = 0;
        if (fb_text_width(line, 1) > w)
            break;
        if (t[n] == ' ')
            brk = n;
        n++;
    }
    if (t[n] && brk)
        n = brk;                            /* back to the last space */
    line[n] = 0;
    fb_text(x, y, line, c, FB_CLEAR, 1);
    t += n;
    while (*t == ' ')
        t++;
    return t;
}


static void sc_value_text(char *s, size_t n, const struct shuttle_view *v, unsigned i, int narrow);
/* seq2's page (VIEW_ROLL, docs/design/2026-12-01-seq2-design.md): from under the chain to the
 * status line, a roll with time downward and the playhead at its foot, then the keys. The notes
 * fall onto the keys and light them as they sound; the loop's start is an amber line, bars dim,
 * beats dotted. Drawn a band of 16 rows a call, all from the position the first band had. */
#define ROLL_T          SC_BODY_Y           /* the roll's top: the body's */
#define ROLL_K          (SC_MSG_Y - 17)     /* the keys' top: the playhead */
#define ROLL_B          SC_MSG_Y            /* under the keys: the message band's row */
static int roll_black(unsigned n) { return (0x54Au >> (n % 12)) & 1; }     /* C# D# F# G# A# */
/* a lane dark: out of the song's scale (none given: a black key's, C major's) */
static int roll_dark(const struct shuttle_view *v, unsigned n)
{
    return v->roll_scale ? !(v->roll_scale >> (n % 12) & 1) : roll_black(n);
}
static int roll_sounds(const struct shuttle_view *v, const struct sc_note *n, int pos)
{
    uint32_t L = v->roll_len, p;
    if (pos < 0 || !L)
        return 0;
    p = ((uint32_t)pos + L - n->start % L) % L;
    return p < n->len;
}
/* While a take records (the owner, 2026-12-01: know it's happening), the playhead over the keys in
 * the recording's colour: blue dubbing, red recording or replacing */
static void roll_rec_line(const struct shuttle_view *v, int y0, int y1)
{
    int a = ROLL_K - 2 > y0 ? ROLL_K - 2 : y0, b = ROLL_K < y1 ? ROLL_K : y1;
    if (v->rec >= 2 && a < b)
        fb_rect(0, a, W, b - a, v->rec == 3 ? SR(R_DUB) : SR(R_RECORD));
}

/* A first take has no loop to fall from, so its time runs upward (the owner, 2026-12-01: see the
 * bars go by): what was played rises from the keys, a held key's note grows from it, the bars and
 * beats rise with them (the take's start amber), and `REC bar N` in red at the top. */
static void roll_rising(const struct shuttle_view *v, int now, int y0, int y1, unsigned nk, int win, float pp)
{
    int t, ya, yb, bar = v->roll_bar ? (int)v->roll_bar : 384;
    unsigned i, k;
#define RXU(k)          ((int)((k) * W / nk))
#define RU(t)           (ROLL_K - 1 - (int)((now - (t)) * pp))
    for (t = (now - win > 0 ? now - win : 0) / 96 * 96; t <= now; t += 96) {
        int y = RU(t), x;
        if (y < y0 || y >= y1 || y < ROLL_T)
            continue;
        if (t == 0)
            fb_rect(0, y, W, 1, SR(R_PLAYHEAD));
        else if (t % bar == 0)
            fb_rect(0, y, W, 1, S_DIM);
        else
            for (x = 0; x < W; x += 4)
                fb_rect(x, y, 1, 1, S_DIM);
    }
    for (i = 0; i <= v->roll_n; i++) {      /* the notes kept, then (i == roll_n) the keys held */
        for (k = 0; k < nk; k++) {
            unsigned n = v->roll_low + k;
            int t0, t1;
            uint16_t ink;
            if (i < v->roll_n) {
                if (k || v->roll[i].key < v->roll_low || v->roll[i].key >= v->roll_low + nk)
                    continue;
                n = v->roll[i].key, t0 = v->roll[i].start, t1 = t0 + v->roll[i].len, ink = SR(R_NOTE);
            } else {
                if (!v->roll_down || !v->roll_held || n >= 128 || !v->roll_held[n] || v->roll_down[n] < 0)
                    continue;
                t0 = v->roll_down[n], t1 = now, ink = SR(R_RECORD);    /* (as its key, recording) */
            }
            if (t1 < now - win || t0 > now)
                continue;
            ya = RU(t0), yb = RU(t1);       /* (older is higher) */
            ya = ya < ROLL_T ? ROLL_T : ya, yb = yb > ROLL_K - 1 ? ROLL_K - 1 : yb;
            ya = ya < y0 ? y0 : ya, yb = yb >= y1 ? y1 - 1 : yb;
            if (ya <= yb) {
                unsigned c = n - v->roll_low;
                int w = RXU(c + 1) - RXU(c) - 2;
                fb_rect(RXU(c) + 1, ya, w > 0 ? w : 1, yb - ya + 1, ink);
            }
        }
    }
    if (y0 <= ROLL_T + 2 && y1 >= ROLL_T + 12) {
        char l[20];
        snprintf(l, sizeof l, "REC bar %d", now / bar + 1);
        fb_text(8, ROLL_T + 2, l, SR(R_RECORD), FB_CLEAR, 1);
    }
#undef RXU
#undef RU
}

static void roll_band(const struct shuttle_view *v, int pos, int y0, int y1)
{
    unsigned nk = v->roll_nkeys ? v->roll_nkeys : 37, k, i;
    int L = (int)v->roll_len, win = (int)(v->roll_zoom ? v->roll_zoom : 16) * 24, c, cmax;
    float pp = (float)(ROLL_K - 1 - ROLL_T) / (float)win;       /* px a 96th */
    int now = pos < 0 ? (int)v->roll_from : pos;
#define RX(k)           ((int)((k) * W / nk))
#define RY(t)           (ROLL_K - 1 - (int)(((t) - now) * pp))
    for (k = 0; k < nk; k++) {              /* the columns, and under ROLL_K the keys */
        unsigned n = v->roll_low + k, lit = 0;
        int x = RX(k), w = RX(k + 1) - x;
        if (y0 < ROLL_K)
            fb_rect(x, y0, w, (y1 < ROLL_K ? y1 : ROLL_K) - y0, roll_dark(v, n) ? S_BG : SR(R_LANE_IN));
        if (y1 > ROLL_K) {
            for (i = 0; i < v->roll_n && !lit; i++)
                lit = v->roll[i].key == n && roll_sounds(v, &v->roll[i], pos) ? 1 : 0;
            if (v->roll_held && n < 128 && v->roll_held[n] && (!lit || v->rec >= 2))
                lit = 2;                    /* (recording, your key's colour wins) */
            {
                int ky = y0 > ROLL_K ? y0 : ROLL_K, kh = y1 - ky, kb = ROLL_K + 10;   /* a black key's foot */
                /* (the owner, 2026-12-01) green sounding (the notes, your keys not recording); your
                 * keys recording: blue dubbing, red recording or replacing */
                uint16_t ink = lit == 2 && v->rec == 3 ? SR(R_DUB) : lit == 2 && v->rec == 2 ? SR(R_RECORD)
                             : lit ? SR(R_SOUNDING) : roll_black(n) ? SR(R_KEY_B) : SR(R_KEY_W);
                fb_rect(x, ky, w, kh, S_BG);
                fb_rect(x, ky, w - 1, kh - (y1 >= ROLL_B ? 1 : 0), ink);
                if (roll_black(n) && !lit && y1 > kb)   /* under it, the white keys' (shorter, as on a piano) */
                    fb_rect(x, ky > kb ? ky : kb, w - 1, y1 - (ky > kb ? ky : kb) - (y1 >= ROLL_B ? 1 : 0), SR(R_KEY_W));
            }
        }
    }
    if (y0 >= ROLL_K)
        return;
    if (!L) {                               /* empty: what to do, or a first take rising */
        if (pos >= 0 && v->rec >= 2)
            roll_rising(v, pos, y0, y1, nk, win, pp);
        else if (y0 == ROLL_T + 32)         /* (inside one band: the next clears its own rows) */
            fb_text(8, y0, "REC records a take", S_MUTED, FB_CLEAR, 1);
        roll_rec_line(v, y0, y1);
        return;
    }
    cmax = win / L + 2;
    for (c = -1; c <= cmax; c++) {          /* each pass in sight: its beats, bars, notes, start line */
        int base = c * L, t, y;
        for (t = 0; t < L; t += 96) {       /* beats dotted, bars a line (the loop's start: amber, after) */
            int x;
            y = RY(base + t);
            if (y < y0 || y >= y1 || y < ROLL_T || t == 0)
                continue;
            if (v->roll_bar && t % (int)v->roll_bar == 0)
                fb_rect(0, y, W, 1, S_DIM);
            else
                for (x = 0; x < W; x += 4)
                    fb_rect(x, y, 1, 1, S_DIM);
        }
        for (i = 0; i < v->roll_n; i++) {   /* the notes: a bar each, as long as it lasts */
            const struct sc_note *n = &v->roll[i];
            int t0 = base + n->start % L, t1 = t0 + n->len, ya, yb;
            if (n->key < v->roll_low || n->key >= v->roll_low + nk || t1 <= now || t0 > now + win)
                continue;
            ya = RY(t1) + 1, yb = RY(t0);   /* (top, bottom: inclusive) */
            ya = ya < ROLL_T ? ROLL_T : ya, yb = yb > ROLL_K - 1 ? ROLL_K - 1 : yb;
            ya = ya < y0 ? y0 : ya, yb = yb >= y1 ? y1 - 1 : yb;
            if (ya > yb)
                continue;
            k = n->key - v->roll_low;
            fb_rect(RX(k) + 1, ya, RX(k + 1) - RX(k) - 2 > 0 ? RX(k + 1) - RX(k) - 2 : 1, yb - ya + 1,
                    t0 <= now ? (t1 > now ? SR(R_SOUNDING) : SR(R_NOTE)) : SR(R_FUTURE));   /* sounding: green, as its key */
        }
        if (v->roll_cur >= 0 && v->roll_cur_key >= v->roll_low && v->roll_cur_key < v->roll_low + nk) {
            int t0 = base + v->roll_cur, ya = RY(t0 + 24) + 1, yb = RY(t0), x0, x1, yy;   /* the cursor: */
            k = v->roll_cur_key - v->roll_low, x0 = RX(k), x1 = RX(k + 1) - 1;            /* its 16th, a box */
            for (yy = ya < y0 ? y0 : ya; yy <= yb && yy < y1; yy++)
                if (yy >= ROLL_T && yy < ROLL_K) {
                    if (yy == ya || yy == yb)
                        fb_rect(x0, yy, x1 - x0 + 1, 1, S_TEXT);
                    else
                        fb_rect(x0, yy, 1, 1, S_TEXT), fb_rect(x1, yy, 1, 1, S_TEXT);
                }
        }
        y = RY(base);                       /* the loop's start: the line between passes */
        if (y >= y0 - 1 && y < y1 && y >= ROLL_T)
            fb_rect(0, y < y0 ? y0 : y, W, y < y0 || y + 1 >= y1 ? 1 : 2, SR(R_PLAYHEAD));
    }
    roll_rec_line(v, y0, y1);
#undef RX
#undef RY
}
static int sc_roll(const struct shuttle_view *v)
{
    static int band = -1, fpos, whole;
    static unsigned held_was;
    static uint32_t at;
    char sig[96];
    int y0, y1;
    unsigned i, held = 0;
    sc_sig[5][0] = 0;                       /* (the body again when the roll goes) */
    for (i = 0; v->roll_held && i < 128; i++)
        held = held * 31 + (v->roll_held[i] ? i + 1 : 0);
    if (held != held_was && sc_sig[11][0]) {    /* a key played: the keys alone, at once (the owner,
                                             * 2026-12-01: the whole roll waited up to a quarter second
                                             * and a short note never lit) */
        if (!sc_more(SC_BODY_STRIP))
            return 0;
        held_was = held;
        roll_band(v, v->roll_pos, ROLL_K, ROLL_B);
        return 1;
    }
    {   /* the black keys' strip under the roll, as on every page (half select: always; the owner,
         * 2026-12-01), redrawn alone when what it shows changes */
        static char ks[96];
        char k[96];
        snprintf(k, sizeof k, "%u|%u|%.10s|%x|%x|%x|%x|%u|%u|%u", v->keystrip, v->half, v->keystrip_label ? v->keystrip_label : "",
                 v->trk_on, v->trk_used, v->st_used, v->sc_used, v->track, v->scene_no, v->set_no + 256 * v->set_dev);
        if (band < 0 && strcmp(ks, k)) {
            if (!sc_more(SC_BODY_STRIP))
                return 0;
            strcpy(ks, k);
            if (v->keystrip)
                sc_keystrip(v);
            return 1;
        }
    }
    if (band < 0) {
        whole = !sc_sig[11][0];             /* come to it: under the keys too, and OUT again */
        int win = (int)(v->roll_zoom ? v->roll_zoom : 16) * 24, px;
        px = v->roll_pos < 0 ? -1 : (int)((float)v->roll_pos * (float)(ROLL_K - 1 - ROLL_T) / (float)win);
        snprintf(sig, sizeof sig, "R%d|%u|%u|%u|%u|%u|%u|%u|%d|%u|%u|%x", px, v->roll_len, v->roll_zoom, v->roll_nkeys,
                 v->roll_low, v->roll_bar, v->roll_gen, v->rec, v->roll_cur, v->roll_cur_key, v->roll_from, v->roll_scale);
        if (!strcmp(sc_sig[11], sig))
            return 0;
        if (sc_sig[11][0] && sc_too_soon(at, v->cpu, 60, 250))
            return 0;
        snprintf(sc_sig[11], sizeof sc_sig[11], "%s", sig);
        band = 0, fpos = v->roll_pos, at = FB_CYCLES(), held_was = held;
    }
    if (!sc_more(SC_BODY_STRIP))
        return 0;
    y0 = ROLL_T + 16 * band, y1 = y0 + 16 > ROLL_B ? ROLL_B : y0 + 16;
    roll_band(v, fpos, y0, y1);
    if (y1 >= ROLL_B && whole) {
        fb_rect(0, ROLL_B, W, SC_BODY_END - ROLL_B, S_BG);
        sc_sig[3][0] = sc_sig[4][0] = 0, whole = 0;
        if (v->keystrip)
            sc_keystrip(v);
    }
    band = y1 >= ROLL_B ? -1 : band + 1;
    return 1;
}

static int sc_body(const struct shuttle_view *v)
{
    char s[40];
    unsigned i;
    /* cleared in six strips, a call each: half the body was 0.35 ms, more than a busy song
     * leaves (at 70 % a page's body never drew, 2026-11-04) */
    static int part;
    static unsigned wrap_line, wrap_at;     /* what a module does: a line a call, the same way */
    static int ring2;                       /* euclid's pattern ring still to draw */
    static int lane_next;                   /* lanes: the next row to draw, 0 none */
    if (v->view == VIEW_ROLL && !v->pending)
        return sc_roll(v);
    if (sc_sig[5][0] && lane_next) {
        if (v->view != VIEW_LANES || v->pending) {
            lane_next = 0;
            return 0;
        }
        if (!sc_more(SC_BODY_RING))
            return 0;
        sc_lane_row(v, lane_next);
        lane_next = lane_next < 4 ? lane_next + 1 : 0;
        sc_sig[10][0] = 0;                  /* the marks again, over it */
        return 1;
    }
    if (sc_sig[5][0] && ring2) {
        if (v->view != VIEW_EUCLID || v->pending) {
            ring2 = 0;
            return 0;
        }
        if (!sc_more(SC_BODY_RING))
            return 0;
        ring2 = 0;
        sc_rings(v, 1);
        sc_sig[10][0] = 0;                  /* the marks again, over it */
        return 1;
    }
    if (sc_sig[5][0]) {
        if (!wrap_line)
            return 0;
        if (!v->pending || !v->info || !v->info[wrap_at] || wrap_line > 5) {
            wrap_line = 0;
            return 0;
        }
        if (!sc_more(SC_BODY_STRIP))
            return 0;
        wrap_at = (unsigned)(sc_wrap_line(6, 112 - SC_UP + 18 * (int)wrap_line, W - 12, v->info + wrap_at, S_TEXT)
                             - v->info);
        wrap_line++;
        return 1;
    }
    wrap_line = 0, ring2 = 0, lane_next = 0;
    /* Under the budget like every piece: drawn whatever the room, the page on it took 0.46 ms
     * on MIX and up to 0.9 on a busy song, and each page change made a late block (P8-3). */
    if (!sc_more(part < 8 ? SC_BODY_STRIP : SC_BODY_PAGE))
        return 0;
    if (part < 8) {                         /* the body, 46-240, in eight strips */
        int y = SC_BODY_Y + 25 * part;
        fb_rect(0, y, W, y + 25 > SC_BODY_END ? SC_BODY_END - y : 25, S_BG);
        part++;
        return 1;
    }
    part = 0;
    strcpy(sc_sig[5], "drawn");
    sc_sig[3][0] = sc_sig[4][0] = 0;        /* the keys and OUT may have drawn between the strips */
    if (v->pending) {                       /* choosing: the module, its licence at the right, then
                                             * what it does (the licence is the picker's, screen v2) */
        snprintf(s, sizeof s, "%.20s", v->pending);
        fb_text(6, 112 - SC_UP, s, v->pending_shelf ? S_DIM : SR(R_CHOOSE), FB_CLEAR, 1);
        if (v->licence)
            fb_text(W - 6 - fb_text_width(v->licence, 1), 112 - SC_UP, v->licence, S_DIM, FB_CLEAR, 1);
        if (v->info)
            wrap_line = 1, wrap_at = 0;     /* (from the next call) */
        else
            fb_text(6, 130 - SC_UP, "TYPE: choose a module", S_MUTED, FB_CLEAR, 1);
    } else switch (v->view) {
    case VIEW_EMPTY:
        fb_text(6, 140 - SC_UP, "TYPE: choose a module", S_MUTED, FB_CLEAR, 1);
        fb_text(6, 158 - SC_UP, "OK: load it", S_MUTED, FB_CLEAR, 1);
        break;
    case VIEW_SETUP:                        /* the list; UP, DOWN or TYPE move in it */
    {   /* five rows of the list, the page among them (the names are long: the full width) */
        unsigned first = v->page < 2 ? 0 : v->page - 2;
        if (v->npages > 5 && first > v->npages - 5)
            first = v->npages - 5;
        for (i = first; i < v->npages && i < first + 5; i++)
            fb_text(16, 112 - SC_UP + 15 * (int)(i - first), v->page_names[i], i == v->page ? S_TEXT : S_DIM, FB_CLEAR, 1);
        fb_text(6, SC_FOOT_HINT, "again: page  TRACKS + key: out", S_MUTED, FB_CLEAR, 1);
        break;
    }
    case VIEW_LIST:                         /* a MIX's list: six lines, the one encoder 1 sets lit */
    {
        unsigned first = v->list_pos < 2 ? 0 : v->list_pos - 2;
        if (v->nlist > 6 && first > v->nlist - 6)
            first = v->nlist - 6;
        for (i = first; i < v->nlist && i < first + 6; i++) {
            int y = 112 - SC_UP + 14 * (int)(i - first);
            unsigned c = i >= v->list_pos && i < v->list_pos + 4 ? S_TEXT : S_DIM;   /* encoders 1-4's */
            if (v->list[i] == SC_XM) {      /* the lanes line: how many, no knob of its own */
                if (v->mv_n)
                    snprintf(s, sizeof s, "%u", v->mv_n);
                else
                    snprintf(s, sizeof s, "none");
                fb_text(10, y, "lanes", S_DIM, FB_CLEAR, 1);
                fb_text(150, y, s, S_DIM, FB_CLEAR, 1);
                continue;
            }
            sc_value_text(s, sizeof s, v, v->list[i], 0);
            if (c == S_TEXT) {
                char e[2] = { (char)('1' + i - v->list_pos), 0 };
                fb_text(1, y, e, i == v->list_pos ? S_TEXT : S_MUTED, FB_CLEAR, 1);
            }
            fb_text(10, y, v->params[v->list[i]].name, c, FB_CLEAR, 1);
            fb_text(150, y, s, c, FB_CLEAR, 1);
        }
        fb_text(6, SC_FOOT_HINT, "TYPE: line  1-4: set them", S_MUTED, FB_CLEAR, 1);
        break;
    }
    case VIEW_MOVES:                        /* the lanes line: each lane a curve (its playhead: the marks) */
        if (!v->mv_n) {
            fb_text(6, 116 - SC_UP, "lanes: none on this track", S_TEXT, FB_CLEAR, 1);
            fb_text(6, 140 - SC_UP, "on a seq track, turn a knob", S_MUTED, FB_CLEAR, 1);
            fb_text(6, 156 - SC_UP, "while REC records: a lane", S_MUTED, FB_CLEAR, 1);
            break;
        }
        fb_text(6, 112 - SC_UP, "lanes", S_TEXT, FB_CLEAR, 1);
        for (i = 0; i < v->mv_n && i < 4; i++) {
            int y = MV_Y(i), x;
            unsigned lit = i == v->mv_sel, c = lit ? S_TEXT : S_MUTED;
            char nm[8];
            snprintf(nm, sizeof nm, "%s", v->mv_names[i] ? v->mv_names[i] : "?");
            if (lit)
                fb_text(1, y + 1, ">", S_TEXT, FB_CLEAR, 1);
            fb_text(9, y + 1, nm, c, FB_CLEAR, 1);
            fb_rect(MV_X0, y + MV_H + 1, MV_W, 1, S_DIM);    /* the floor, the playhead under it */
            for (x = 0; x < MV_W && v->mv_npts; x++) {
                unsigned pt = (unsigned)x * v->mv_npts / MV_W, u = v->mv_v[i][pt];
                if (u <= 254)
                    fb_rect(MV_X0 + x, y + MV_H - (int)(u * (MV_H - 2) / 254) - 1, 1, 2, lit ? SR(R_EDIT) : S_MUTED);
            }
        }
        fb_text(6, SC_FOOT_HINT, "1: pick  NO: delete  BACK: undo", S_MUTED, FB_CLEAR, 1);
        sc_sig[10][0] = 0;                  /* the playhead again, on the rows drawn afresh */
        break;
    case VIEW_SOURCE:                       /* a sample module's SOURCE page: six lines, as the list */
    {
        unsigned first = v->list_pos < 2 ? 0 : v->list_pos - 2;
        if (v->nlist > 6 && first > v->nlist - 6)
            first = v->nlist - 6;
        for (i = first; i < v->nlist && i < first + 6; i++) {
            int y = 112 - SC_UP + 14 * (int)(i - first);
            unsigned c = i == v->list_pos ? S_TEXT : S_DIM;
            fb_text(10, y, v->src_rows[i][0], c, FB_CLEAR, 1);
            fb_text(100, y, v->src_rows[i][1], c, FB_CLEAR, 1);
        }
        fb_text(6, SC_FOOT_HINT, "TYPE line  1 choose  OK do  VOICE: out", S_MUTED, FB_CLEAR, 1);
        break;
    }
    case VIEW_SONGS:                        /* the song list (SET's SONG): five lines, the one TYPE is on lit */
    {                                       /* (as VIEW_SETUP's: six ran under the status line) */
        for (i = 0; i < v->nlist && i < SONG_ROWS; i++) {
            int y = 112 - SC_UP + 15 * (int)i;
            unsigned c = i == v->list_pos ? S_TEXT : S_DIM;
            fb_text(10, y, v->src_rows[i][0], c, FB_CLEAR, 1);
            fb_text(166, y, v->src_rows[i][1], c, FB_CLEAR, 1);
        }
        fb_text(6, SC_FOOT_HINT, v->song_list < 0 ? "OK load  KEEP+white: into a list" : "TRACKS+key: all  KEEP+TYPE: move",
                S_MUTED, FB_CLEAR, 1);
        break;
    }
    case VIEW_LANES:                        /* a row now, the others a call each (lane_next) */
        sc_lane_row(v, 0);
        lane_next = 1;
        sc_sig[10][0] = 0;
        break;
    case VIEW_EUCLID:
        sc_rings(v, 0);
        ring2 = 1;
        sc_sig[10][0] = 0;                  /* the marks again, on the new rings */
        break;
    case VIEW_KEYS:                         /* the keys and OUT: their own regions */
        if (v->voices > 1) {
            snprintf(s, sizeof s, "%u voices", v->voices);
            fb_text(6, SC_FOOT_VOICES, s, S_MUTED, FB_CLEAR, 1);
        }
        fb_text(6, SC_FOOT_OUT, "OUT", S_MUTED, FB_CLEAR, 1);
        break;
    case VIEW_SEQ:
        sc_sig[19][0] = sc_sig[20][0] = sc_sig[21][0] = sc_sig[22][0] = 0;
        break;
    case VIEW_GRID:
        for (i = 23; i < 29; i++)
            sc_sig[i][0] = 0;
        break;
    case VIEW_MASTER:
        sc_sig[30][0] = 0;                  /* its picture: a piece of its own */
        break;
    case VIEW_KIND:
        sc_sig[SC_KIND][0] = 0;             /* its picture: sc_kind, on the cleared body */
        break;
    case VIEW_FX: {
        float wet = v->wet;
        fb_text(6, 130 - SC_UP, v->stage_label ? "RET" : "WET", S_MUTED, FB_CLEAR, 1);
        sc_meter(40, 132 - SC_UP, 194, 10, wet / 100.0f, SR(R_ROUTE));
        fb_text(6, SC_FOOT_OUT, "OUT", S_MUTED, FB_CLEAR, 1);
        break;
    }
    case VIEW_MIX: {
        static const char *const names[4] = { "LEVEL", "SEND A", "SEND B", "PAN" };   /* the track's own */
        int muted = v->levels[4] > 0.5f;
        for (i = 0; i < 4; i++) {
            int y = 112 - SC_UP + 20 * i, send = i == 1 || i == 2;
            const char *fx = send ? v->send_fx[i - 1] : 0;
            fb_text(6, y - 2, names[i], muted ? S_DIM : S_MUTED, FB_CLEAR, 1);
            sc_meter(48, y, 186, 9, v->levels[i] / 100.0f, muted || (send && !fx) ? S_DIM : SR(R_METER));
            if (send) {                     /* what the send goes to, on its bar's right end */
                const char *t = fx ? fx : "empty";
                fb_text(48 + 186 - 3 - fb_text_width(t, 1), y + 1, t, fx ? S_TEXT : S_MUTED, FB_CLEAR, 1);
            }
        }
        if (muted)
            fb_text(48, SC_FOOT_VOICES, "muted", S_DIM, FB_CLEAR, 1);
        fb_text(6, SC_FOOT_OUT, "OUT", S_MUTED, FB_CLEAR, 1);
        break;
    }
    }
    if (v->view == VIEW_SEQ && !v->pending) {  /* the steps shown, of how many (the header's once) */
        unsigned from = v->seq_cur / 16 * 16 + 1;
        snprintf(s, sizeof s, "%u-%u of %u", from, from + 15 < v->seq_len ? from + 15 : v->seq_len, v->seq_len);
        fb_text(W - 6 - fb_text_width(s, 1), SC_FOOT_HINT, s, S_MUTED, FB_CLEAR, 1);
    }
    if (v->message && *v->message) {
        fb_rect(0, SC_MSG_Y, W, 16, S_BAR);
        sc_message(v->message);
    }
    if (v->keystrip)
        sc_keystrip(v);
    return 1;
}

static float sc_norm(const struct mod_param *p, float x);
/* A time (ms or s) on an exponential knob moves evenly in log(t + 20 ms), not log(t): by ratio
 * alone, 1 to 20 ms (one sound to the ear) took a third of an envelope's turns (the user,
 * 2026-11-07: "way too much granularity at the short end"). Above ~100 ms it is as before. The
 * knob's step, its ring, a scene's glide and a modulation all use it. */
static float time_offset(const struct mod_param *p)
{
    if (p->curve != MOD_EXP)
        return 0;
    return !strcmp(p->unit, "ms") ? 20.0f : !strcmp(p->unit, "s") ? 0.02f : 0;
}
/* The master's picture: the EQ's curve (20 Hz - 20 kHz, +-12 dB), or what the compressor and
 * the soft limiter take off and what the wall does (0-12 dB). */
static float sc_eq_db(const struct shuttle_view *v, float hz)
{
    const float *m = v->values;             /* low, low x, mid, high x, high (MA_ order) */
    float w = 6.2831853f * hz / 48000.0f, c = cosf(w), sn = sinf(w), re[2], im[2], hr, hi;
    unsigned j;
    for (j = 0; j < 2; j++) {               /* the one-pole low-pass at each crossover */
        float a = 1 - expf(-6.2831853f * m[1 + 2 * j] / 48000.0f), dr = 1 - (1 - a) * c, di = (1 - a) * sn,
              d = dr * dr + di * di;
        re[j] = a * dr / d, im[j] = -a * di / d;
    }
    {
        float gl = powf(10, m[0] / 20), gm = powf(10, m[2] / 20), gh = powf(10, m[4] / 20);
        hr = gl * re[0] + gm * (re[1] - re[0]) + gh * (1 - re[1]);
        hi = gl * im[0] + gm * (im[1] - im[0]) - gh * im[1];
    }
    return 10 * log10f(hr * hr + hi * hi + 1e-12f);
}

static int sc_mpic(const struct shuttle_view *v)
{
    char sig[80], s[40];
    unsigned i;
    if (v->view != VIEW_MASTER || v->pending)
        return 0;
    if (v->page == 0)
        snprintf(sig, sizeof sig, "eq %g %g %g %g %g", v->values[0], v->values[1], v->values[2], v->values[3], v->values[4]);
    else {                                  /* GR / WALL live meters: coprime rate ceiling (53 -> 353 ms) */
        static uint32_t at;
        if (sc_sig[30][0] && sc_too_soon(at, v->cpu, 53, 353))
            return 0;
        snprintf(sig, sizeof sig, "gr %u %d %d", v->page, (int)(v->gr_db * 4), (int)(v->wall_db * 4));
        if (!sc_changed_as(30, 30, sig))
            return 0;
        at = FB_CYCLES();
        goto draw_mpic;
    }
    if (!sc_changed_as(30, SC_MPIC_EQ, sig))
        return 0;
draw_mpic:
    fb_rect(0, 110 - SC_UP, W, 95, S_BG);
    if (v->page == 0) {
        int px = -1, py = 0, x;
        fb_hspan(6, W - 6, 157 - SC_UP, S_LINE);    /* 0 dB */
        for (i = 0; i < 2; i++) {           /* the crossovers */
            int cx = 6 + (int)(228 * log10f(v->values[1 + 2 * i] / 20) / 3);
            fb_line(cx, 113 - SC_UP, cx, 201 - SC_UP, S_DIM);
        }
        for (x = 6; x <= W - 6; x += 4) {
            float db = sc_eq_db(v, 20 * powf(1000, (float)(x - 6) / 228));
            int y = 157 - SC_UP - (int)(db * 3.5f + (db < 0 ? -0.5f : 0.5f));
            y = y < 113 - SC_UP ? 113 - SC_UP : y > 201 - SC_UP ? 201 - SC_UP : y;
            if (px >= 0)
                fb_line(px, py, x, y, SR(R_CURVE));
            px = x, py = y;
        }
        fb_text(6, 113 - SC_UP, "+12", S_DIM, FB_CLEAR, 1);
        fb_text(6, 192 - SC_UP, "-12", S_DIM, FB_CLEAR, 1);
    } else {
        fb_text(6, 128 - SC_UP, "GR", S_MUTED, FB_CLEAR, 1);
        sc_meter(48, 130 - SC_UP, 186, 10, v->gr_db / 12, SR(R_METER));
        fb_text(6, 150 - SC_UP, "WALL", S_MUTED, FB_CLEAR, 1);
        sc_meter(48, 152 - SC_UP, 186, 10, v->wall_db / 12, SR(R_DANGER));
        snprintf(s, sizeof s, "%s %.1f dB  wall %.1f dB", "comp+soft", v->gr_db, v->wall_db);
        fb_text(6, 176 - SC_UP, s, S_MUTED, FB_CLEAR, 1);
    }
    return 1;
}

/* A sampler's slice where the set's columns are (Task 9): n columns from x SC_WAVE_X, each the
 * lowest and highest of its stretch of frames [a, b), in pixels from the middle (+-SC_WAVE_H).
 * At most 16 frames looked at a column: a long slice is seen, not read whole, in the screen's
 * time. chunk/per/first/ch/scale as struct mod_sample's (the first channel). */
#define SC_WAVE_N       236
#define SC_WAVE_X       2
#define SC_WAVE_H       19
#define SC_WAVE_MID     (141 - SC_UP)
static void sc_wave_cols(const int16_t *const *chunk, unsigned per, uint32_t first, unsigned ch, float scale,
                         uint32_t a, uint32_t b, int8_t *lo, int8_t *hi, unsigned n)
{
    unsigned c, sh = 0;
    float k = scale * SC_WAVE_H / 32768.0f, span = (float)(b - a) / (float)n;
    uint32_t mask = per - 1;                /* (per is a power of two: no divide, the C6748 has none) */
    while ((1u << sh) < per)
        sh++;
    for (c = 0; c < n; c++) {
        uint32_t f0 = a + (uint32_t)(span * (float)c), f1 = a + (uint32_t)(span * (float)(c + 1));
        uint32_t step, f;
        int l = 0, h = 0;
        f1 = f1 > b ? b : f1, f0 = f0 > f1 ? f1 : f0;
        step = ((f1 - f0) >> 4) + 1;
        for (f = f0; f < f1 || f == f0; f += step) {
            uint32_t g = f + first;
            int16_t x = chunk[g >> sh][(g & mask) * ch];
            int v = (int)(x * k + (x < 0 ? -0.5f : 0.5f));
            l = v < l ? v : l, h = v > h ? v : h;
            if (f1 <= f0)
                break;
        }
        lo[c] = (int8_t)(l < -SC_WAVE_H ? -SC_WAVE_H : l), hi[c] = (int8_t)(h > SC_WAVE_H ? SC_WAVE_H : h);
    }
}
/* The slice drawn whole when any of it changes, at most as often as the set's columns may */
static int sc_wave(const struct shuttle_view *v)
{
    static uint32_t at;
    char sig[32];
    uint32_t hsh = 2166136261u;
    unsigned c;
    for (c = 0; c < v->nwave; c++)
        hsh = (hsh ^ (uint8_t)v->wave_lo[c]) * 16777619u, hsh = (hsh ^ (uint8_t)v->wave_hi[c]) * 16777619u;
    snprintf(sig, sizeof sig, "%08x|%d|%d", (unsigned)hsh, v->wave_mark[0], v->wave_mark[1]);
    if (!strcmp(sc_sig[SC_WAVE], sig))
        return 0;
    if (sc_sig[SC_WAVE][0] && sc_too_soon(at, v->cpu, 67, 367))
        return 0;
    if (!sc_changed(SC_WAVE, sig))
        return 0;
    at = FB_CYCLES();
    fb_rect(0, 122 - SC_UP, W, 40, S_BG);
    fb_rect(SC_WAVE_X, SC_WAVE_MID, (int)v->nwave, 1, S_DIM);
    for (c = 0; c < v->nwave; c++)
        if (v->wave_hi[c] > v->wave_lo[c])
            fb_rect(SC_WAVE_X + (int)c, SC_WAVE_MID - v->wave_hi[c], 1, v->wave_hi[c] - v->wave_lo[c] + 1, S_TEXT);
    for (c = 0; c < 2; c++)
        if (v->wave_mark[c] >= 0 && v->wave_mark[c] < W)
            fb_rect(v->wave_mark[c], 122 - SC_UP, 1, 40, SR(R_MARK));
    return 1;
}

/* The set at a glance (VOICE), where a keyboard picture was (the review, 2026-11-11: "the screen
 * does not show the set"): a column a track, the track scope's made small: its voice, its state
 * (* taken by hand), muted, what waits for the grid, its level; the focused one lit. One region,
 * drawn whole when any of it changes (as the keyboard was: SC_KEYS_ALL its cost). */
static int sc_keyboard(const struct shuttle_view *v)
{
    char sig[64], s[12];
    unsigned t;
    int drew = 0;
    if (v->view != VIEW_KEYS || v->pending) /* choosing: the module's words are there instead */
        return 0;
    /* A column at a time, each its own piece (signature 45 + t, SC_KEYS_ALL its cost): drawn whole,
     * 0.15-0.3 ms at 90 %, it never fitted the room a pass had, and a page change waited on it
     * for seconds (2026-11-22). sc_sig[3] cleared (drawn over by another view): every column again. */
    if (!sc_sig[3][0]) {
        for (t = 0; t < 5; t++)
            sc_sig[45 + t][0] = 0;
        sc_sig[SC_WAVE][0] = 0;
        strcpy(sc_sig[3], "s");
    }
    if (v->nwave && v->wave_lo && v->wave_hi) { /* a sampler's slice in their place */
        for (t = 0; t < 5; t++)
            sc_sig[45 + t][0] = 0;          /* (the columns again whole when it goes) */
        return sc_wave(v);
    }
    if (sc_sig[SC_WAVE][0]) {               /* it went: the columns over it */
        sc_sig[SC_WAVE][0] = 0;
        fb_rect(0, 122 - SC_UP, W, 40, S_BG);
    }
    for (t = 0; t < 5; t++) {
        const struct track_col *c = &v->col[t];
        int x = 2 + (int)t * 47, empty = !c->name || !strcmp(c->name, "-");
        uint16_t ink = c->focus ? SR(R_FOCUS) : c->muted || empty ? S_DIM : S_TEXT;
        snprintf(sig, sizeof sig, "%.6s|%u%u%u%u%u%u|%u|%.5s", c->name ? c->name : "-", c->state,
                 c->deviated, c->changed, c->muted, c->mute_dev, c->focus, c->level / 10, c->due ? c->due : "");
        if (!sc_changed_as(45 + t, SC_KEYS_ALL, sig))
            continue;
        drew = 1;
        fb_rect(t ? x : 0, 122 - SC_UP, t < 4 ? 47 + (t ? 0 : x) : W - x, 40, S_BG);
        snprintf(s, sizeof s, "%.6s", empty ? "-" : c->name);
        fb_text_centre(x + 22, 124 - SC_UP, s, ink, FB_CLEAR, 1);
        if (c->due)
            snprintf(s, sizeof s, "%.5s", c->due);
        else if (c->muted && !empty)
            snprintf(s, sizeof s, c->mute_dev ? "mute+" : "mute");
        else if (!empty)
            sc_state_text(s, sizeof s, "S", c);
        else
            s[0] = 0;
        fb_text_centre(x + 22, 141 - SC_UP, s, c->due ? SR(R_DUE) : S_MUTED, FB_CLEAR, 1);
        if (!empty) {
            int w = (int)(c->level > 100 ? 100 : c->level) * 43 / 100;
            fb_rect(x, 158 - SC_UP, 43, 2, S_DIM);
            fb_rect(x, 158 - SC_UP, w, 2, c->muted ? S_MUTED : c->focus ? SR(R_FOCUS) : S_TEXT);
        }
    }
    return drew;
}

/* The OUT meter: it moves with the sound, so it is redrawn alone (in 40 steps). */
static int sc_out(const struct shuttle_view *v)
{
    char sig[24];
    int pk = (int)(v->peak * 40), red = v->peak > 0.98f;
    if (v->pending)
        return 0;
    if (v->view == VIEW_KEYS || v->view == VIEW_FX || v->view == VIEW_MIX)
        snprintf(sig, sizeof sig, "%d|%d|%d", v->view, pk, red);
    else
        return 0;
    /* OUT meter: dynamic CPU-scaled coprime ceiling (41 ms ~24 fps at 0% -> 331 ms ~3 fps at 80%+). */
    {
        static uint32_t at;
        if (sc_too_soon(at, v->cpu, 41, 331))
            return 0;
        if (!sc_changed(4, sig))
            return 0;
        at = FB_CYCLES();
    }
    if (v->view == VIEW_KEYS)
        sc_meter(36, SC_FOOT_OUT + 2, 198, 10, v->peak, red ? SR(R_LEVEL_CLIP) : SR(R_METER));
    else if (v->view == VIEW_FX)
        sc_meter(40, SC_FOOT_OUT + 2, 194, 10, v->peak, red ? SR(R_LEVEL_CLIP) : SR(R_METER));
    else
        sc_meter(48, SC_FOOT_OUT + 2, 186, 10, v->peak, red ? SR(R_LEVEL_CLIP) : SR(R_ROUTE));
    return 1;
}

static float sc_norm(const struct mod_param *p, float x)
{
    float f;
    if (p->max <= p->min)
        return 0;
    if (p->curve == MOD_EXP && p->min > 0) {
        float c = time_offset(p);
        f = logf((x + c) / (p->min + c)) / logf((p->max + c) / (p->min + c));
    }
    else
        f = (x - p->min) / (p->max - p->min);
    return f < 0 ? 0 : f > 1 ? 1 : f;
}

/* A knob's value as text: the label, or the number in the digits that fit. */
/* A unit qualifies a number: a value shown as a word ("off", "sine") goes without one (duck
 * read "off %", 2026-11-18). */
static int sc_numeric(const char *s)
{
    for (; *s; s++)
        if (*s >= '0' && *s <= '9')
            return 1;
    return 0;
}

static void sc_value_text(char *s, size_t n, const struct shuttle_view *v, unsigned i, int narrow)
{
    const struct mod_param *p = &v->params[i];
    float val = v->values[i];
    if (v->label && v->label(i, val))
        snprintf(s, n, "%.7s", v->label(i, val));
    else if (p->curve == MOD_INT || val >= 100.0f || val <= -100.0f)
        snprintf(s, n, "%d", (int)(val + (val < 0 ? -0.5f : 0.5f)));
    else if (val >= 10.0f || val <= -10.0f)
        sc_fixed(s, val, 1);
    else
        sc_fixed(s, val, narrow ? 1 : 2);
}

/* The span of the ring a value lights: from the left end, or from zero when the range spans
 * it (pan, EQ gain), so the middle reads as nothing rather than as half. At least a sliver. */
static void sc_value_span(const struct mod_param *p, float f, float *a, float *b)
{
    float z = p->min < 0 && p->max > 0 ? -p->min / (p->max - p->min) : 0;
    *a = f < z ? f : z, *b = f < z ? z : f;
    if (*b - *a < 0.02f)
        *a = *a > 0.01f ? *a - 0.01f : 0, *b = *a + 0.02f;
}

#define SC_ARC(cx, cy, r, a, b, c) fb_arc(cx, cy, r, r - 4, -2.3561945f + 4.712389f * (a), 4.712389f * ((b) - (a)), c)

/* What each cell's moving part shows now: the lit span and the value's width, so a turn
 * redraws only what moved (2026-11-04: a whole cell was 0.42 ms, more than a busy song
 * leaves; the ring and the clearing under it were half of that). */
static struct { float a, b; int tw, num; } sc_drawn[4];   /* (num: the value a number, its unit drawn) */

/* Parameter i is moved by a modulation source (its name is marked). */
static int sc_modded(const struct shuttle_view *v, unsigned i)
{
    unsigned j;
    for (j = 0; j < v->nmodded && j < 8; j++)
        if (v->modded[j] == i)
            return 1;
    return 0;
}

static int sc_laned(const struct shuttle_view *v, unsigned i)
{
    unsigned j;
    for (j = 0; j < v->nlaned && j < 4; j++)
        if (v->laned[j] == i)
            return 1;
    return 0;
}

/* One knob in its cell: parameter i of the view at x, cw wide (narrow: the EQ's five). k: the
 * cell's moving part to remember, or -1. */
/* A knob's name over its ring, in max letters: on a pick page, where encoder 1 and the table name
 * the choice, a name too long goes from its last word ("metal end": "end", not "metal e") */
static const char *sc_knob_word(const char *nm, int pick, int max)
{
    const char *sp = strrchr(nm, ' ');
    return pick && (int)strlen(nm) > max && sp && sp[1] ? sp + 1 : nm;
}

/* half: 0 the cell, its number and name; 1 the ring, the value, the unit (about 0.15 ms each). */
/* The knob cells (screen v2, stage 4): 50 px under the page row, the name at the top in 6x10,
 * the ring (radius 18) under it, the value and its unit inside in 6x10 (round 3: cut to their
 * content, the rest to the body). */
#define SC_KNOB_Y       252
#define SC_KNOB_H       50
#define SC_KNOB_R       18
#define SC_KNOB_CY      (SC_KNOB_Y + 13 + SC_KNOB_R)    /* the ring's bottom on the cell's last row */
#define SC_KNOB_VY      (SC_KNOB_CY - 6)    /* the value's top; its unit's under it */
#define SC_KNOB_ROOM    24                  /* the ring's inside at the value's top, less a pixel a side */
static void sc_knob(const struct shuttle_view *v, unsigned i, int x, int cw, const char *num, int narrow, int k, int half)
{
    char s[16];
    int mid = x + cw / 2, cy = SC_KNOB_CY, r = SC_KNOB_R;
    const struct mod_param *p;
    float a, b;
    if (half == 0) {
        fb_rect(x, SC_KNOB_Y, cw, SC_KNOB_H, S_CELL);
        (void)num;
    }
    if (!v->params || i >= v->nparams)
        return;
    p = &v->params[i];
    if (half == 0) {
        int m = sc_modded(v, i);
        const char *nm = v->short_names && v->short_names[i] ? v->short_names[i] : p->name;
        if (nm[0] == 'e' && nm[1] == '.' && nm[2] && v->page_title && !strcmp(v->page_title, "env"))
            nm += 2;                        /* on the page named env, "e.pick" is "pick" (the review,
                                             * 2026-11-11: e.time, e.pitch said nothing) */
        nm = sc_knob_word(nm, v->pick != 0, (narrow ? 6 : 7) - m);
        snprintf(s, sizeof s, "%s%.*s", m ? "~" : "", (narrow ? 6 : 7) - m, nm);
        sc_small(mid - sc_small_width(s) / 2, SC_KNOB_Y + 1, s, m ? SR(R_EDIT) : S_MUTED, S_CELL);
        if (sc_laned(v, i))
            fb_rect(x + 1, SC_KNOB_Y + 2, 3, 3, SR(R_RECORD));
        return;
    }
    if (half != 3) {                        /* (2: the ring alone, 3: the value alone, 1: both) */
        sc_value_span(p, sc_norm(p, v->values[i]), &a, &b);
        if (a > 0)
            SC_ARC(mid, cy, r, 0, a, S_LINE);
        SC_ARC(mid, cy, r, a, b, v->idle ? S_DIM : SR(R_EDIT));
        if (b < 1)
            SC_ARC(mid, cy, r, b, 1, S_LINE);
        if (k >= 0)
            sc_drawn[k].a = a, sc_drawn[k].b = b;
        if (half == 2)
            return;
    }
    sc_value_text(s, sizeof s, v, i, narrow);
    sc_small(mid - sc_small_width(s) / 2, SC_KNOB_VY, s, S_TEXT, S_CELL);
    if (k >= 0)
        sc_drawn[k].tw = sc_small_width(s), sc_drawn[k].num = sc_numeric(s);
    if (p->unit[0] && sc_numeric(s)) {
        snprintf(s, sizeof s, "%.4s", p->unit);
        sc_small(mid - sc_small_width(s) / 2, SC_KNOB_VY + 10, s, S_MUTED, S_CELL);
    }
}

/* The moving part of cell k, in two calls: the lit span's ends, then the value. 0 if the
 * value's text is too wide to clear inside the ring without touching it: then the whole cell. */
static int sc_value_fits(const struct shuttle_view *v, unsigned i, int narrow, int k, char *s, size_t n, int *tw)
{
    int room = SC_KNOB_ROOM;
    const struct mod_param *p = &v->params[i];
    (void)narrow;
    sc_value_text(s, n, v, i, narrow);
    *tw = sc_small_width(s);
    return !(*tw > room || sc_drawn[k].tw > room || (p->unit[0] && sc_numeric(s) != sc_drawn[k].num));
}                                           /* (a word to a number or back: its unit too, the whole cell) */
static int sc_knob_ring(const struct shuttle_view *v, unsigned i, int x, int cw, int narrow, int k)
{
    char s[16];
    int mid = x + cw / 2, cy = SC_KNOB_CY, r = SC_KNOB_R, tw;
    const struct mod_param *p = &v->params[i];
    float a, b, a0 = sc_drawn[k].a, b0 = sc_drawn[k].b;
    if (!sc_value_fits(v, i, narrow, k, s, sizeof s, &tw))
        return 0;
    sc_value_span(p, sc_norm(p, v->values[i]), &a, &b);
    /* unlit what's no longer in the span, light what's new: two short arcs at most a side */
    if (a0 < a)
        SC_ARC(mid, cy, r, a0, a < b0 ? a : b0, S_LINE);
    if (b0 > b)
        SC_ARC(mid, cy, r, b > a0 ? b : a0, b0, S_LINE);
    if (a < a0)
        SC_ARC(mid, cy, r, a, b < a0 ? b : a0, v->idle ? S_DIM : SR(R_EDIT));
    if (b > b0)
        SC_ARC(mid, cy, r, a > b0 ? a : b0, b, v->idle ? S_DIM : SR(R_EDIT));
    sc_drawn[k].a = a, sc_drawn[k].b = b;
    return 1;
}
static int sc_knob_text(const struct shuttle_view *v, unsigned i, int x, int cw, int narrow, int k)
{
    char s[16];
    int mid = x + cw / 2, room = SC_KNOB_ROOM, tw;
    if (!sc_value_fits(v, i, narrow, k, s, sizeof s, &tw))
        return 0;
    fb_rect(mid - room / 2, SC_KNOB_VY, room + 1, 10, S_CELL);
    sc_small(mid - tw / 2, SC_KNOB_VY, s, S_TEXT, S_CELL);
    sc_drawn[k].tw = tw;
    return 1;
}

/* One parameter cell (k 0-3, under encoders 1-4): a region each. Two pieces: the cell (its
 * name, its ring, the page's layout: about 0.4 ms, so in parts of about 0.15, a call each)
 * when the page or parameter changes, and its value (a few hundredths of a ms) when only that
 * moved, as while turning. A page whose TYPE is a knob too (type_param) has five narrow
 * cells, TYPE's drawn with encoder 1's. */
static int sc_cpart[4];                     /* a cell's next part, 0 when it is drawn */
static int sc_vpart[4];                     /* 1: a turned cell's ring drawn, its value next */
static int sc_cells_due(void)               /* a cell drawn only in part */
{
    return sc_cpart[0] | sc_cpart[1] | sc_cpart[2] | sc_cpart[3] | sc_vpart[0] | sc_vpart[1] | sc_vpart[2] | sc_vpart[3];
}
static int sc_cell(const struct shuttle_view *v, unsigned k)
{
    char sig[96], vsig[16] = "-";
    int pi = view_param(v, k), ti = (int)v->type_param - 1;
    unsigned i = pi < 0 ? v->nparams : (unsigned)pi;
    int five = ti >= 0 && (unsigned)ti < v->nparams;
    int step = five ? 48 : 54, cw = five ? 46 : 52;    /* (the TYPE knob drawn at the cells' left) */
    int x0 = five ? 49 : W - 4 * step + (step - cw);
    int x = x0 + (int)k * step;
    if (v->params && i < v->nparams) {      /* the value's bits: exact, and no formatting */
        uint32_t bits;
        memcpy(&bits, &v->values[i], 4);
        snprintf(sig, sizeof sig, "%s%s%s%s", v->params[i].name, sc_modded(v, i) ? "|~" : "", sc_laned(v, i) ? "|r" : "",
                 v->idle ? "|z" : "");
        snprintf(vsig, sizeof vsig, "%x", (unsigned)bits);
    }
    else
        strcpy(sig, "-");
    if (five && k == 0) {
        uint32_t bits;
        memcpy(&bits, &v->values[ti], 4);
        snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "|T%x", (unsigned)bits);
    }
    snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "|%u%u%u%u", k == 0 && v->pending != 0, v->tscope, v->mixer, five);
    if (sc_cpart[k] && !strcmp(sc_sig[6 + k], sig)) {
        int part = sc_cpart[k];             /* (each part its own cost) */
        if (!sc_more(part == 1 ? SC_CRING + k : part == 2 ? SC_CTEXT + k : 6 + k))
            return 0;
    } else if (!strcmp(sc_sig[6 + k], sig)) {   /* the cell stands: its value, if that moved */
        if (sc_vpart[k]) {                  /* the ring drawn: the value now */
            if (!sc_more(SC_VTEXT + k))
                return 0;
            sc_vpart[k] = 0;
            if (i < v->nparams && sc_knob_text(v, i, x, cw, five, (int)k))
                return 1;
        } else {
            if (!sc_changed(31 + k, vsig))
                return 0;
            if (i < v->nparams && sc_knob_ring(v, i, x, cw, five, (int)k))
                return sc_vpart[k] = 1, 1;
        }
        sc_sig[6 + k][0] = 0;               /* too wide to redraw alone: the whole cell, next turn */
        sc_sig[31 + k][0] = 0;
        return 1;
    } else {
        if (!sc_changed(6 + k, sig))
            return 0;
        sc_cpart[k] = 0, sc_vpart[k] = 0;
    }
    {
        /* the parts: the gaps and the cell; its ring; its value; then TYPE's, left of encoder 1 */
        int part = sc_cpart[k], n = 3 + (k == 0 && five ? 2 : k == 0);
        sc_cpart[k] = part + 1 < n ? part + 1 : 0;
        if (part == 1) {
            snprintf(sc_sig[31 + k], sizeof sc_sig[31 + k], "%s", vsig);
            sc_knob(v, i, x, cw, 0, five, (int)k, 2);
            return 1;
        }
        if (part == 2) {
            sc_knob(v, i, x, cw, 0, five, (int)k, 3);
            return 1;
        }
        if (part == 3 || part == 4) {
            if (five)                       /* TYPE: a knob like the others */
                sc_knob(v, (unsigned)ti, 1, cw, "TYPE", 1, -1, part - 3);
            else {                          /* TYPE: a cell like the others, off the edge */
                int tx = x - step;
                fb_rect(0, SC_KNOB_Y, tx + cw, SC_KNOB_H, S_CELL);
                fb_arc(tx + cw / 2, SC_KNOB_CY, SC_KNOB_R, SC_KNOB_R - 4, -2.3561945f, 4.712389f, v->pending ? SR(R_CHOOSE) : S_LINE);
                /* the stub's few pixels: TYPE in two lines inside its ring, as the others hold their value */
                sc_small(3, SC_KNOB_VY - 4, "TY", v->pending ? S_TEXT : S_MUTED, S_CELL);
                sc_small(3, SC_KNOB_VY + 6, "PE", v->pending ? S_TEXT : S_MUTED, S_CELL);
            }
            return 1;
        }
    }
    {                                       /* around the cell: the gaps, the rows above and below */
        int left = k == 0 ? 0 : x - 1, right = k == 3 ? W : x + step - 1;
        fb_rect(left, SC_KNOB_Y + SC_KNOB_H, right - left, 2, S_BG);
        fb_rect(left, SC_KNOB_Y, x - left, SC_KNOB_H, S_BG);
        fb_rect(x + cw, SC_KNOB_Y, right - x - cw, SC_KNOB_H, S_BG);
    }
    sc_knob(v, i, x, cw, k == 0 ? "1" : k == 1 ? "2" : k == 2 ? "3" : "4", five, (int)k, 0);
    return 1;
}

/* seq's grid: sixteen steps a page, a row a call. A step plays, a row or two change. */
static int sc_grid(const struct shuttle_view *v)
{
    char sig[80], s[16];
    unsigned r, c, page = v->seq_cur / 16;
    if (v->view != VIEW_SEQ || v->pending)
        return 0;
    for (r = 0; r < 4; r++) {
        unsigned at = page * 16 + 4 * r;
        int pos = v->seq_pos >= (int)at && v->seq_pos < (int)at + 4 ? v->seq_pos - (int)at : -1;
        const char *old = sc_sig[19 + r], *bar;
        int was = -2, only;
        size_t n;
        snprintf(sig, sizeof sig, "%u|%d|%d", v->seq_len, v->seq_cur >= at && v->seq_cur < at + 4
                 ? (int)(v->seq_cur - at) + 4 * (int)v->seq_edit : -1, (int)v->seq[at]);
        for (c = 1; c < 4; c++)
            snprintf(sig + strlen(sig), sizeof sig - strlen(sig), ",%d", (int)v->seq[at + c]);
        /* Only the playhead moved (the row as drawn, all but its place, the sig's tail): its two
         * cells, not four; the playhead moves every 16th, and the whole row, 0.04-0.09 ms, waited
         * ~0.5 s for room at 60-74 % (the profile, 2026-11-12). A whole row's cost is kept apart. */
        n = strlen(sig);
        only = !strncmp(old, sig, n) && old[n] == '|' && (bar = old + n + 1, 1);
        if (only) {
            static uint32_t play_at[4];     /* each row its own: the row entered draws in the pass
                                             * that cleared the one left, or the marker is gone a while */
            if (sc_too_soon(play_at[r], v->cpu, SC_PLAY_FAST_MS, SC_PLAY_SLOW_MS))
                continue;
            was = atoi(bar);
            snprintf(sig + n, sizeof sig - n, "|%d.%d", pos, pos >= 0 ? v->seq_beat : -1);
            if (!sc_changed_as(19 + r, 19 + r, sig))
                continue;
            play_at[r] = FB_CYCLES();
        } else {
            snprintf(sig + n, sizeof sig - n, "|%d.%d", pos, pos >= 0 ? v->seq_beat : -1);
            if (!sc_changed_as(19 + r, SC_GRID_FULL, sig))
                continue;
        }
        for (c = 0; c < 4; c++) {
            unsigned i = at + c, b = (unsigned)mod_round(v->seq[i]);
            if (only && (int)c != pos && (int)c != was)
                continue;
            int x = 2 + 59 * (int)c, y = 112 - SC_UP + 23 * (int)r, kind = b >> 7 & 3, in = i < v->seq_len;
            fb_rect(x, y, 56, 21, !in ? S_BG : (int)i == v->seq_pos ? S_LINE : S_CELL);
            if (!in)
                continue;
            snprintf(s, sizeof s, "%s", kind == 1 ? "." : v->seq_label ? v->seq_label(8 + i, v->seq[i]) : "?");
            fb_text_centre(x + 28, y + 6, s, kind == 1 ? S_DIM : b & 512 ? SR(R_ACCENT) : S_TEXT, FB_CLEAR, 1);
            if ((int)i == v->seq_pos && v->seq_beat >= 0 && v->seq_beats > 1) {
                /* a long step's beats along its foot, those played lit: where in it the song is */
                int b2, w = 52 / v->seq_beats;
                for (b2 = 0; b2 < v->seq_beats; b2++)
                    fb_rect(x + 2 + (52 - w * v->seq_beats) / 2 + w * b2, y + 18, w > 2 ? w - 1 : w, 2,
                            b2 <= v->seq_beat ? SR(R_BEAT) : S_DIM);
            }
            if (v->seq_edit && i == v->seq_cur)
                fb_frame(x, y, 56, 21, SR(R_CURSOR));
        }
        return 1;
    }
    return 0;
}

/* A pick table's column name from a choice's parameter, in w px: "ratio 1": "ratio", the row says
 * which; too wide, its last word ("kick start": "start", the row says the drum), cut if need be */
static const char *sc_col_name(char *s, size_t n, const char *name, int w)
{
    char *sp;
    size_t k;
    snprintf(s, n, "%s", name);
    sp = strrchr(s, ' ');
    if (sp && sp[1] >= '0' && sp[1] <= '9')
        *sp = 0;
    if (fb_text_width(s, 1) > w && (sp = strrchr(s, ' ')) != 0)
        memmove(s, sp + 1, strlen(sp + 1) + 1);
    for (k = strlen(s); k > 1 && fb_text_width(s, 1) > w; )
        s[--k] = 0;
    return s;
}

#define SC_GRID_ROWS    5                   /* (the grid's and a pick page's table) */
/* A pick page (abi 2.1, msdk/module.h): its choices as a table, the one chosen lit. cols > 1:
 * rows of choices, each cell knob 2's value (fm's matrix: an amount a cell); cols 1: a row a
 * choice, knobs 2-4's values across (fm's operators). The grid's regions (23-28), a row a call. */
/* the parameter choice c puts on knob k (1-3): an "all" shows the first choice's */
static unsigned pick_param(const struct mod_pick *pk, unsigned c, unsigned k)
{
    unsigned e = pk->map[3 * c + k - 1];
    return e == MOD_PICK_ALL ? pk->map[k - 1] : e;
}
static int sc_pick(const struct shuttle_view *v)
{
    const struct mod_pick *pk = v->pick;
    char sig[96], s[16];
    unsigned r, rr, c, cols = pk->cols ? pk->cols : 1, rows = (pk->n + cols - 1) / cols, lit, first;
    const int x0 = 52, cw = 46, y0 = 112 - SC_UP, rh = 20;
    if (rows > SC_GRID_ROWS)
        rows = SC_GRID_ROWS;
    lit = v->pick_c / cols;                 /* more rows than fit: scrolled so the chosen one shows */
    first = lit < rows ? 0 : lit - rows + 1;    /* (wavedrum's tom, hat, all, the user 2026-11-19) */
    snprintf(sig, sizeof sig, "pick %lx", (unsigned long)(uintptr_t)pk);
    if (sc_changed(23, sig)) {              /* the columns' names: the module's, or knobs 2-4's */
        fb_rect(0, y0 - 2, W, 16, S_BG);
        for (c = 0; c < 4; c++) {
            const char *name = 0;
            if (cols > 1)
                name = pk->col_names && c < cols ? pk->col_names[c] : 0;
            else if (c >= 1) {
                unsigned i = pick_param(pk, 0, c);
                if (i < v->nparams)
                    name = sc_col_name(s, sizeof s, v->params[i].name, cw - 2);
            }
            if (name)
                fb_text_centre(x0 + (int)c * cw + cw / 2 - 1, y0, name, S_MUTED, FB_CLEAR, 1);
        }
        return 1;
    }
    for (r = 0; r < rows; r++) {
        int y = y0 + 16 + rh * (int)r;
        unsigned lit_row = lit == (rr = first + r);
        snprintf(sig, sizeof sig, "%u:%u", rr, cols > 1 ? (lit_row ? v->pick_c % cols + 1 : 0) : lit_row);
        for (c = 0; c < 4; c++) {
            unsigned ch = cols > 1 ? rr * cols + c : rr, k = cols > 1 ? 1 : c;
            unsigned i = ch < pk->n && k >= 1 && (cols > 1 ? c < cols : 1) ? pick_param(pk, ch, k) : VIEW_NONE;
            uint32_t bits = 0;
            if (i < v->nparams && pk->map[3 * ch + k - 1] != MOD_PICK_ALL)
                memcpy(&bits, &v->values[i], 4);
            snprintf(sig + strlen(sig), sizeof sig - strlen(sig), ",%x", (unsigned)bits);
        }
        if (!sc_changed(24 + r, sig))
            continue;
        fb_rect(0, y - 2, W, rh, S_BG);
        if (cols > 1 && pk->row_names && pk->row_names[rr])
            fb_text(4, y + 3, pk->row_names[rr], lit_row ? S_TEXT : S_MUTED, FB_CLEAR, 1);
        else if (cols == 1) {
            const char *w = v->label ? v->label(pk->param, (float)rr) : 0;
            snprintf(s, sizeof s, "%u", rr + 1);
            fb_text(4, y + 3, w ? w : s, lit_row ? S_TEXT : S_MUTED, FB_CLEAR, 1);
        }
        if (cols == 1 && lit_row)           /* the row chosen: a bar under its values */
            fb_rect(x0 + cw, y - 1, 3 * cw - 3, rh - 3, S_LINE);
        for (c = cols > 1 ? 0 : 1; c < 4; c++) {
            unsigned ch = cols > 1 ? rr * cols + c : rr, k = cols > 1 ? 1 : c, i;
            int x = x0 + (int)c * cw;
            float val;
            if (ch >= pk->n || (cols > 1 && c >= cols) || pk->map[3 * ch + k - 1] == MOD_PICK_ALL)
                continue;
            i = pick_param(pk, ch, k);
            if (i >= v->nparams)
                continue;
            val = v->values[i];
            if (cols > 1 && ch == v->pick_c)   /* the cell chosen: an amber edge round it */
                fb_rect(x - 1, y - 2, cw - 1, rh - 1, SR(R_EDIT)), fb_rect(x, y - 1, cw - 3, rh - 3, S_LINE);
            else if (cols > 1)
                fb_rect(x, y - 1, cw - 3, rh - 3, S_CELL);
            sc_value_text(s, sizeof s, v, i, 1);
            if (cols > 1 && val > -0.05f && val < 0.05f)
                strcpy(s, ".");             /* nothing there: the amounts that are stand out */
            fb_text_centre(x + (cw - 3) / 2, y + 3, s,
                           cols == 1 ? (lit_row ? S_TEXT : S_MUTED) : ch == v->pick_c ? S_TEXT
                           : val > 0.5f ? SR(R_POS) : val < -0.5f ? SR(R_NEG) : S_DIM, FB_CLEAR, 1);
        }
        return 1;
    }
    return 0;
}

/* A module's grid (abi 13): its pages grid_first.. as one table, a row a page, the row the
 * knobs turn lit; the column names over it. A row a call (sigs 23-28: the names, five rows). */
static int sc_mgrid(const struct shuttle_view *v)
{
    char sig[96], s[16];
    unsigned r, c, n = v->grid_rows < SC_GRID_ROWS ? v->grid_rows : SC_GRID_ROWS;
    const int x0 = 52, cw = 46, y0 = 112 - SC_UP, rh = 20;
    if (v->view != VIEW_GRID || v->pending)
        return 0;
    if (v->pick)
        return sc_pick(v);
    if (sc_changed(23, "cols")) {
        for (c = 0; c < 4; c++) {
            const char *name = v->grid_cols ? v->grid_cols[c] : 0;
            if (!v->grid_cols)
                snprintf(s, sizeof s, "%u", c + 1), name = s;
            if (name)
                fb_text_centre(x0 + (int)c * cw + cw / 2 - 1, y0, name, S_MUTED, FB_CLEAR, 1);
        }
        return 1;
    }
    for (r = 0; r < n; r++) {
        unsigned page = v->grid_first + r, lit = page == v->page;
        int y = y0 + 16 + rh * (int)r;
        snprintf(sig, sizeof sig, "%u", lit);
        for (c = 0; c < 4; c++) {
            unsigned i = 4 * page + c < 4 * v->npages ? v->map[4 * page + c] : VIEW_NONE;
            uint32_t bits = 0;
            if (i < v->nparams)
                memcpy(&bits, &v->values[i], 4);
            snprintf(sig + strlen(sig), sizeof sig - strlen(sig), ",%x", i < v->nparams ? (unsigned)bits : 1u);
        }
        if (!sc_changed(24 + r, sig))
            continue;
        fb_rect(0, y - 2, W, rh, S_BG);
        if (v->page_names)
            fb_text(4, y + 3, v->page_names[page], lit ? S_TEXT : S_MUTED, FB_CLEAR, 1);
        for (c = 0; c < 4; c++) {
            unsigned i = v->map[4 * page + c];
            int x = x0 + (int)c * cw;
            float val;
            if (i >= v->nparams)
                continue;
            val = v->values[i];
            fb_rect(x, y - 1, cw - 3, rh - 3, lit ? S_LINE : S_CELL);
            if (v->label && v->label(i, val))
                snprintf(s, sizeof s, "%.6s", v->label(i, val));
            else
                snprintf(s, sizeof s, "%d", (int)(val + (val < 0 ? -0.5f : 0.5f)));
            fb_text_centre(x + (cw - 3) / 2, y + 3, s,
                           val > 0.5f ? SR(R_POS) : val < -0.5f ? SR(R_NEG) : S_DIM, FB_CLEAR, 1);
        }
        return 1;
    }
    return 0;
}

/* Track scope: five columns over what the stage showed. A column a call, cleared in slices
 * first, as a held MENU must not cost a late block. */
#define SC_COL          48
static void sc_col(const struct track_col *c, unsigned t, unsigned half)
{
    /* under the strip's column and in its marks (screen v2, stage 3): the same 47 px cell, focus
     * the lighter cell framed white, latch a cyan top edge, mute a red line where the level is */
    int x = (int)t * SC_COL, mid = x + SC_COL / 2, w = SC_COL - 1, on = c->name[1] != 0;
    uint16_t head = c->focus ? (half ? S_HALF : S_LINE) : half ? S_HALF_DIM : S_CELL;   /* (half: violet) */
    char s[16];
    fb_rect(x, SC_BODY_Y, SC_COL, 146, S_BG);
    fb_rect(x, SC_BODY_Y, w, 14, head);
    snprintf(s, sizeof s, "T%u", t + 1);
    /* the tag set as the black keys that pick the track lie: a pair, then three (the user,
     * 2026-11-20); only the tag moves, the column stays under its button and knob */
    static const int8_t key_ofs[5] = { 8, -8, 8, 0, -8 };
    fb_text_centre(mid - 1 + key_ofs[t], SC_BODY_Y, s, c->group ? SR(R_GROUP) : c->focus || half ? S_TEXT : S_MUTED, FB_CLEAR, 1);
    snprintf(s, sizeof s, "%.6s", c->name);   /* (eight pixels a letter, the column is 48) */
    fb_text_centre(mid - 1, 75 - 12, s, on ? S_TEXT : S_DIM, FB_CLEAR, 1);
    if (c->focus)
        fb_frame(x, SC_BODY_Y, w, 144, S_TEXT);
    if (!on)
        return;
    if (c->midi) {                          /* no voice: where its notes go instead */
        snprintf(s, sizeof s, c->out_ch ? "ch %u" : "no out", c->out_ch);
        fb_text_centre(mid - 1, 90 - 12, s, c->out_ch ? SR(R_ROUTE) : S_DIM, FB_CLEAR, 1);
    } else {
        snprintf(s, sizeof s, "%u/%u", c->voices, c->limit);
        fb_text_centre(mid - 1, 90 - 12, s, c->voices ? SR(R_STATE) : S_MUTED, FB_CLEAR, 1);
    }
    /* (no level here: the strip above is its live level, the knobs its setting) */
    sc_state_text(s, sizeof s, "St", c);
    fb_text_centre(mid - 1, 105 - 12, s, S_TEXT, FB_CLEAR, 1);
    fb_text_centre(mid - 1, 120 - 12, c->muted ? (c->mute_dev ? "MUTE+" : "MUTE") : (c->mute_dev ? "on+" : "on"),
                   c->muted ? SR(R_MUTE) : SR(R_STATE), FB_CLEAR, 1);
    if (c->due) {
        fb_text_centre(mid - 1, 135 - 12, c->due, SR(R_DUE), FB_CLEAR, 1);
        if (c->wait) {
            snprintf(s, sizeof s, "%u", c->wait);
            fb_text_centre(mid - 1, 149 - 12, s, SR(R_DUE), FB_CLEAR, 1);
        }
    } else if (c->held) {                /* held by the latch, muted or not: how many shows a loss */
        snprintf(s, sizeof s, "LAT%u", c->held);
        fb_text_centre(mid - 1, 135 - 12, s, SR(R_LATCH), FB_CLEAR, 1);
    }
    snprintf(s, sizeof s, "%u.%u%%", c->cost / 10, c->cost % 10);
    fb_text_centre(mid - 1, 186 - 12, s, S_MUTED, FB_CLEAR, 1);   /* (inside the focus frame, 46..189) */
}

/* The black-key strip (y=220..235): left label (song key or "KEEP") and three groups of five
 * matching the black keys with TRACKS held: mutes, the focused track's states, scenes. Empty=dim,
 * used=white, active=lit. The mutes are lit as the SET face's LEDs (the tracks that sound), and
 * the focused track's number is bold and underlined: the states beside it are its. */
/* The key strip's old row (220, over the knobs) is the page dots' only: the bottom bar shows the
 * black keys always now (screen v2, stage 2). Track scope leaves the row empty. */
static void sc_keystrip(const struct shuttle_view *v)
{
    (void)v;                                /* (its row is the body's now, stage 4) */
}

static int sc_tracks(const struct shuttle_view *v)
{
    static const int y[4] = { SC_BODY_Y, 111, 176, SC_BODY_END };
    char sig[96];
    unsigned t;
    int stage = sc_sig[12][0] ? sc_sig[12][0] - '0' : 0;
    if (stage < 3) {                        /* (a band of 53-72 rows: budgeted as a piece) */
        if (!sc_more(12))
            return 0;
        fb_rect(0, y[stage], W, y[stage + 1] - y[stage], S_BG);
        sc_sig[12][0] = (char)('1' + stage), sc_sig[12][1] = 0;
        if (stage == 2)
            sc_sig[13][0] = sc_sig[14][0] = sc_sig[15][0] = sc_sig[16][0] = sc_sig[17][0] = sc_sig[18][0] = 0;
        return 1;
    }
    for (t = 0; t < 5; t++) {
        const struct track_col *c = &v->col[t];
        snprintf(sig, sizeof sig, "%s|%u|%u|%u|%u|%u%u|%u%u|%u|%u|%u|%s|%u|%u|%u|%u", c->name, c->voices, c->limit, c->level, c->state,
                 c->deviated, c->changed, c->muted, c->mute_dev, c->focus, c->group, c->cost, c->due ? c->due : "", c->wait, c->held,
                 c->midi ? c->out_ch + 1 : 0, v->half);
        if (sc_changed(13 + t, sig)) {
            sc_col(c, t, v->half);
            return 1;
        }
    }
    snprintf(sig, sizeof sig, "%.40s|%.10s|%u|%x|%x|%x|%u", v->message && *v->message ? v->message : "-",
             v->keystrip_label ? v->keystrip_label : "", v->track * 32 + v->trk_on + 1024 * v->half, v->trk_used, v->st_used, v->sc_used,
             v->scene_no * 16 + v->set_no + 256 * v->set_dev);
    if (sc_changed(18, sig)) {
        if (v->message && *v->message && strncmp(v->message, "key ", 4)) {
            fb_rect(0, SC_MSG_Y, W, 16, S_BAR);
            sc_message(v->message);
        } else
            fb_rect(0, SC_MSG_Y, W, 16, S_BG);
        sc_keystrip(v);
        return 1;
    }
    return 0;
}

/* Out of the scope: the stage's regions draw themselves again. */
static int sc_tracks_off(void)
{
    if (!sc_sig[12][0])
        return 0;
    sc_sig[12][0] = sc_sig[2][0] = 0;
    return 1;
}

/* Draw what changed, one region a call, so drawing is spread over blocks (a whole screen
 * is several ms; a block is 1.33): returns the region drawn, 1-10 (status, chain, stage
 * header, keyboard, OUT, cells 1-4 as 6-9, stage body 10, the rings' marks 11), or 0 if nothing had changed. The signatures are
 * compared first, so a call with nothing to do is cheap. Call again next block while it
 * returns non-zero. */
#define SCREEN_REGIONS  13
/* One piece of the screen (k: its place in the round below): its region if it drew, else 0. */
/* The kinds (screen v2 stage 5, ABI 2.3): a module's page asks for a picture by kind and the host
 * draws it in its own look, at the body's size (x 6-233, y 46-224: between the side strips,
 * above the band). The shape (steps, pulses, labels, points) changing redraws the body; where it
 * plays (the step, a ring's position, a note on an envelope, a meter's level) only its marks. */
#define SC_PIC_X0       6
#define SC_PIC_X1       234                 /* (past the last column) */
#define SC_PIC_Y0       48
#define SC_PIC_Y1       223
#define SC_PIC_W        (SC_PIC_X1 - SC_PIC_X0)
#define SC_PIC_H        (SC_PIC_Y1 - SC_PIC_Y0)
static uint32_t sc_fnv(uint32_t h, const void *p, unsigned n)
{
    const uint8_t *b = (const uint8_t *)p;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}
static uint32_t sc_fnv_s(uint32_t h, const char *s)
{
    return s ? sc_fnv(h, s, (unsigned)strlen(s)) : h;
}
/* the shape: everything but where it plays */
static uint32_t sc_kind_shape(const struct shuttle_view *v)
{
    const struct mod_view *k = &v->kv;
    uint32_t h = 2166136261u;
    unsigned i;
    h = sc_fnv(h, &k->n, 1);
    switch (v->kind) {
    case MOD_VIEW_STEPS:
        h = sc_fnv(h, &k->at, 2), h = sc_fnv(h, &k->total, 2);
        for (i = 0; i < k->n && i < MOD_VIEW_STEPS_SHOWN; i++)
            h = sc_fnv(h, &k->u.step[i].kind, 2), h = sc_fnv(h, k->u.step[i].label, 8);
        break;
    case MOD_VIEW_RINGS:
    case MOD_VIEW_LANES:
        h = sc_fnv(h, &k->lit, 1);
        for (i = 0; i < k->n && i < 5; i++)
            h = sc_fnv(h, &k->u.ring[i], 4);
        break;
    case MOD_VIEW_ENV:
        h = sc_fnv(h, k->u.pt, sizeof k->u.pt);
        break;
    case MOD_VIEW_WAVE:
        h = sc_fnv(h, &k->at, 2), h = sc_fnv(h, k->u.wave.mark, 4);
        for (i = 0; k->u.wave.lo && k->u.wave.hi && i < (unsigned)k->at; i++)
            h = sc_fnv(h, &k->u.wave.lo[i], 1), h = sc_fnv(h, &k->u.wave.hi[i], 1);
        break;
    case MOD_VIEW_METER:
        for (i = 0; i < k->n && i < 4; i++)
            h = sc_fnv_s(h, k->u.meter[i].name), h = sc_fnv(h, &k->u.meter[i].role, 1);
        break;
    case MOD_VIEW_TEXT:
        h = sc_fnv(h, &k->lit, 1);
        for (i = 0; i < k->n && i < 6; i++)
            h = sc_fnv_s(h, k->u.line[i]);
        break;
    }
    return h;
}

/* STEPS: four rows of four cells filling the picture, the playing one lit */
#define SC_STEP_W       ((SC_PIC_W - 3 * 4) / 4)
#define SC_STEP_H       ((SC_PIC_H - 3 * 6) / 4)
static void sc_step_cell(const struct shuttle_view *v, unsigned i)
{
    const struct mod_view *k = &v->kv;
    int x = SC_PIC_X0 + (int)(i % 4) * (SC_STEP_W + 4), y = SC_PIC_Y0 + (int)(i / 4) * (SC_STEP_H + 6);
    unsigned kind = k->u.step[i].kind, b;
    char lab[9];
    if (i >= k->n) {
        fb_rect(x, y, SC_STEP_W, SC_STEP_H, S_BG);
        return;
    }
    fb_rect(x, y, SC_STEP_W, SC_STEP_H, i == k->lit ? S_LINE : S_CELL);
    memcpy(lab, k->u.step[i].label, 8), lab[8] = 0;
    if (!lab[0])
        strcpy(lab, kind == MOD_STEP_REST ? "-" : kind == MOD_STEP_TIE ? "~" : "");
    fb_text_centre(x + SC_STEP_W / 2, y + SC_STEP_H / 2 - 9, lab,
                   kind == MOD_STEP_REST ? S_DIM : kind == MOD_STEP_ACCENT ? SR(R_ACCENT) : kind == MOD_STEP_TIE ? S_MUTED : S_TEXT,
                   FB_CLEAR, 1);
    if (kind == MOD_STEP_SLIDE)             /* a slide: a line out of the cell's right */
        fb_rect(x + SC_STEP_W - 10, y + SC_STEP_H / 2 + 8, 8, 2, SR(R_ACCENT));
    for (b = 0; k->u.step[i].beats > 1 && b < k->u.step[i].beats && b < 8; b++) {
        int w = (SC_STEP_W - 8) / k->u.step[i].beats;
        fb_rect(x + 4 + (int)b * w, y + SC_STEP_H - 5, w > 2 ? w - 1 : w, 2,
                i == k->lit && b < k->u.step[i].beat ? SR(R_BEAT) : S_DIM);
    }
}

/* RINGS: up to two rings about the picture's middle, a dot a step, hits larger, the first hit
 * the accent; where each plays a mark outside its dot */
#define SC_RING_CX      (SC_PIC_X0 + SC_PIC_W / 2)
#define SC_RING_CY      (SC_PIC_Y0 + SC_PIC_H / 2)
static int sc_kring_r(unsigned ring) { return ring ? SC_PIC_H / 2 - 40 : SC_PIC_H / 2 - 10; }
static int sc_khit(unsigned i, unsigned steps, unsigned pulses, unsigned off)
{
    return steps && sc_hit((int)i, (int)steps, (int)pulses, (int)off);
}
static void sc_kring_at(unsigned ring, unsigned i, unsigned n, int out, int *x, int *y)
{
    float a = 6.2831853f * (float)i / (float)(n ? n : 1);
    int r = sc_kring_r(ring) + out;
    *x = SC_RING_CX + (int)(r * sinf(a) + (a < 3.1416f ? 0.5f : -0.5f));
    *y = SC_RING_CY - (int)(r * cosf(a) + 0.5f);
}
static void sc_kring(const struct shuttle_view *v, unsigned ring)
{
    const struct mod_view *k = &v->kv;
    unsigned n = k->u.ring[ring].steps, i, first = 1;
    int x, y;
    for (i = 0; i < n && i < 32; i++) {
        int h = sc_khit(i, n, k->u.ring[ring].pulses, k->u.ring[ring].offset);
        sc_kring_at(ring, i, n, 0, &x, &y);
        fb_ring(x, y, h ? 4 : 2, 0, h ? (first ? SR(R_ACCENT) : ring ? SR(R_PULSE) : S_TEXT) : S_DIM);
        if (h)
            first = 0;
    }
}

/* LANES: a row a lane down the picture, its note at the left, the lit lane bright */
#define SC_LANE_ROW     ((SC_PIC_H - 20) / 4)
#define SC_LANE_X0      (SC_PIC_X0 + 44)
static unsigned sc_klane_n(const struct mod_view *k)     /* the longest lane: the dots' spacing */
{
    unsigned l, n = 2;
    for (l = 0; l < k->n && l < 5; l++)
        n = k->u.ring[l].steps > n ? k->u.ring[l].steps : n;
    return n > 32 ? 32 : n;
}
static int sc_klane_x(const struct mod_view *k, unsigned i)
{
    return SC_LANE_X0 + 3 + (int)i * (SC_PIC_X1 - SC_LANE_X0 - 6) / (int)(sc_klane_n(k) - 1);
}
static int sc_klane_y(unsigned l) { return SC_PIC_Y0 + 10 + (int)l * SC_LANE_ROW; }
static void sc_klane(const struct shuttle_view *v, unsigned l)
{
    static const char *const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const struct mod_view *k = &v->kv;
    unsigned n = k->u.ring[l].steps, i, note = k->u.ring[l].note, lit = k->lit == 255 || k->lit == l, first = 1;
    char s[12];
    fb_rect(SC_PIC_X0, sc_klane_y(l) - 10, SC_PIC_W, 20, S_BG);
    snprintf(s, sizeof s, "%u %s%d", l + 1, names[note % 12], (int)(note / 12) - 1);
    fb_text(SC_PIC_X0, sc_klane_y(l) - 7, s, lit ? S_TEXT : S_MUTED, FB_CLEAR, 1);
    for (i = 0; i < n && i < 32; i++) {
        int h = sc_khit(i, n, k->u.ring[l].pulses, k->u.ring[l].offset);
        fb_ring(sc_klane_x(k, i), sc_klane_y(l), h ? 2 : 1, 0, h ? (first ? SR(R_ACCENT) : lit ? S_TEXT : SR(R_PULSE)) : S_DIM);
        if (h)
            first = 0;
    }
}

/* ENV: the points as a line across the picture over a floor; a held note a tick on the floor */
#define SC_ENV_FLOOR    (SC_PIC_Y1 - 14)
static int sc_kenv_x(unsigned x) { return SC_PIC_X0 + 4 + (int)(x * (SC_PIC_W - 8) / 255); }
static int sc_kenv_y(unsigned y) { return SC_ENV_FLOOR - (int)(y * (SC_ENV_FLOOR - SC_PIC_Y0 - 4) / 255); }
static void sc_kenv(const struct shuttle_view *v)
{
    const struct mod_view *k = &v->kv;
    unsigned i;
    fb_rect(SC_PIC_X0, SC_ENV_FLOOR + 1, SC_PIC_W, 1, S_LINE);
    for (i = 1; i < k->n && i < 8; i++) {
        int x0 = sc_kenv_x(k->u.pt[i - 1].x), y0 = sc_kenv_y(k->u.pt[i - 1].y);
        int x1 = sc_kenv_x(k->u.pt[i].x), y1 = sc_kenv_y(k->u.pt[i].y);
        fb_line(x0, y0, x1, y1, SR(R_CURVE)), fb_line(x0, y0 + 1, x1, y1 + 1, SR(R_CURVE));
    }
}

/* WAVE: columns about the picture's middle, its marks */
static void sc_kwave(const struct shuttle_view *v)
{
    const struct mod_view *k = &v->kv;
    unsigned n = k->at > 0 ? (unsigned)k->at : 0, c;
    int mid = SC_PIC_Y0 + SC_PIC_H / 2, half = SC_PIC_H / 2 - 4;
    if (!k->u.wave.lo || !k->u.wave.hi)
        return;
    for (c = 0; c < SC_PIC_W; c++) {
        unsigned i = n ? c * n / SC_PIC_W : 0;
        int lo, hi;
        if (i >= n)
            break;
        lo = mid - k->u.wave.hi[i] * half / 127, hi = mid - k->u.wave.lo[i] * half / 127;
        fb_rect(SC_PIC_X0 + (int)c, lo, 1, hi - lo + 1, S_TEXT);
    }
    for (c = 0; c < 2; c++)
        if (k->u.wave.mark[c] >= 0 && n)
            fb_rect(SC_PIC_X0 + k->u.wave.mark[c] * SC_PIC_W / (int)n, SC_PIC_Y0, 1, SC_PIC_H, SR(R_MARK));
}

/* METER: a row a meter, its name and its bar; TEXT: lines, the lit one bright */
#define SC_KMETER_Y(i)  (SC_PIC_Y0 + 8 + 30 * (int)(i))
static void sc_kmeters(const struct shuttle_view *v, int names)
{
    const struct mod_view *k = &v->kv;
    unsigned i;
    for (i = 0; i < k->n && i < 4; i++) {
        unsigned role = k->u.meter[i].role < R_ROLES ? k->u.meter[i].role : R_METER;
        if (names)
            fb_text(SC_PIC_X0, SC_KMETER_Y(i), k->u.meter[i].name ? k->u.meter[i].name : "", S_MUTED, FB_CLEAR, 1);
        sc_meter(SC_PIC_X0 + 50, SC_KMETER_Y(i) + 2, SC_PIC_W - 50, 10, k->u.meter[i].level / 255.0f, SR(role));
    }
}
static void sc_ktext(const struct shuttle_view *v)
{
    const struct mod_view *k = &v->kv;
    unsigned i;
    for (i = 0; i < k->n && i < 6; i++)
        fb_text(SC_PIC_X0, SC_PIC_Y0 + 4 + 22 * (int)i, k->u.line[i] ? k->u.line[i] : "",
                k->lit == 255 || k->lit == i ? S_TEXT : S_DIM, FB_CLEAR, 1);
}

/* The kind's piece: on a cleared body its shape, in parts; then where it plays, as it moves */
static int sc_kind(const struct shuttle_view *v)
{
    static int part, shown[5] = { -1, -1, -1, -1, -1 }, lit = -1, at = -1;
    static uint32_t when;
    const struct mod_view *k = &v->kv;
    char sig[48];
    unsigned i, nparts;
    if (v->view != VIEW_KIND || v->pending || !sc_sig[5][0])   /* (the body first: it clears) */
        return 0;
    nparts = v->kind == MOD_VIEW_STEPS ? 4 : v->kind == MOD_VIEW_RINGS ? 2 : v->kind == MOD_VIEW_LANES ? 5 : 1;
    if (!sc_sig[SC_KIND][0] || part) {      /* the shape, a part a call */
        if (!sc_more(SC_KIND))
            return 0;
        if (!part)
            shown[0] = shown[1] = shown[2] = shown[3] = shown[4] = -1, lit = -1, at = -1;
        switch (v->kind) {
        case MOD_VIEW_STEPS:
            for (i = 4 * (unsigned)part; i < 4 * (unsigned)part + 4; i++)
                sc_step_cell(v, i);
            lit = k->lit;
            break;
        case MOD_VIEW_RINGS: if ((unsigned)part < k->n) sc_kring(v, (unsigned)part); break;
        case MOD_VIEW_LANES: if ((unsigned)part < k->n) sc_klane(v, (unsigned)part); break;
        case MOD_VIEW_ENV: sc_kenv(v); break;
        case MOD_VIEW_WAVE: sc_kwave(v); break;
        case MOD_VIEW_METER: sc_kmeters(v, 1); break;
        case MOD_VIEW_TEXT: sc_ktext(v); break;
        }
        part = part + 1 < (int)nparts ? part + 1 : 0;
        if (!part)
            strcpy(sc_sig[SC_KIND], "shape"), sc_sig[SC_KIND + 0][6] = 0;
        return 1;
    }
    /* where it plays: the marks, rate limited like the meters */
    snprintf(sig, sizeof sig, "shape|%d|%d|%d|%d|%d|%d|%d", k->lit, k->at, k->u.ring[0].pos, k->u.ring[1].pos,
             v->kind == MOD_VIEW_LANES ? k->u.ring[2].pos : 0, v->kind == MOD_VIEW_LANES ? k->u.ring[3].pos : 0,
             v->kind == MOD_VIEW_LANES ? k->u.ring[4].pos : 0);
    if (v->kind == MOD_VIEW_METER)
        for (i = 0; i < k->n && i < 4; i++)
            snprintf(sig + strlen(sig), sizeof sig - strlen(sig), ",%u", k->u.meter[i].level / 4u);
    if (v->kind == MOD_VIEW_STEPS)
        snprintf(sig + strlen(sig), sizeof sig - strlen(sig), ",%u", k->lit < MOD_VIEW_STEPS_SHOWN ? k->u.step[k->lit].beat : 0u);
    if (!strcmp(sc_sig[SC_KIND], sig) || (strcmp(sc_sig[SC_KIND], "shape") && sc_too_soon(when, v->cpu, 43, 347)))
        return 0;
    snprintf(sc_sig[SC_KIND], sizeof sc_sig[SC_KIND], "%s", sig);
    when = FB_CYCLES();
    switch (v->kind) {
    case MOD_VIEW_STEPS:
        if (lit >= 0 && lit != k->lit)
            sc_step_cell(v, (unsigned)lit);
        if (k->lit < k->n)
            sc_step_cell(v, k->lit);
        lit = k->lit;
        break;
    case MOD_VIEW_RINGS:
    case MOD_VIEW_LANES:
        for (i = 0; i < k->n && i < 5; i++) {
            unsigned n = k->u.ring[i].steps;
            int p = k->u.ring[i].pos, x, y;
            if (v->kind == MOD_VIEW_RINGS) {
                if (shown[i] >= 0 && shown[i] < (int)n)
                    sc_kring_at(i, (unsigned)shown[i], n, 8, &x, &y), fb_ring(x, y, 2, 0, S_BG);
                if (p >= 0 && p < (int)n)
                    sc_kring_at(i, (unsigned)p, n, 8, &x, &y), fb_ring(x, y, 2, 0, SR(R_PLAYHEAD));
            } else {
                if (shown[i] >= 0 && shown[i] < (int)n)
                    fb_rect(sc_klane_x(k, (unsigned)shown[i]) - 2, sc_klane_y(i) + 5, 5, 2, S_BG);
                if (p >= 0 && p < (int)n)
                    fb_rect(sc_klane_x(k, (unsigned)p) - 2, sc_klane_y(i) + 5, 5, 2, SR(R_PLAYHEAD));
            }
            shown[i] = p;
        }
        break;
    case MOD_VIEW_ENV:
        if (at >= 0)
            fb_rect(sc_kenv_x((unsigned)at) - 1, SC_ENV_FLOOR + 3, 3, 6, S_BG);
        if (k->at >= 0)
            fb_rect(sc_kenv_x((unsigned)k->at) - 1, SC_ENV_FLOOR + 3, 3, 6, S_TEXT);
        at = k->at;
        break;
    case MOD_VIEW_METER:
        sc_kmeters(v, 0);
        break;
    }
    return 1;
}

/* The page row (screen v2): the pages of what is shown by name, the shown one lit on a chip,
 * the others dim, in 6x10 above the knobs; numbers when the module names none; at the right its
 * status word (macro's model, seq's mode), cyan. It replaces the header's page name, the page
 * dots and the page popover (the picture is no longer hidden while paging; the owner, 2026-12-02).
 * More pages than fit: the names around the shown one. */
#define SC_PAGE_Y       241
#define SC_PAGE_H       10
static int sc_page_w(const struct shuttle_view *v, unsigned i)
{
    char s[8];
    if (v->pg_name[i] && v->pg_name[i][0])
        snprintf(s, sizeof s, "%.6s", v->pg_name[i]);
    else
        snprintf(s, sizeof s, "%u", i + 1);
    return sc_small_width(s) + 4;           /* (2 a side: the chip) */
}
static unsigned sc_page_first(const struct shuttle_view *v, int room)
{
    unsigned first = 0, i;
    int w;
    for (;;) {                              /* from the left, as long as the shown one fits */
        for (w = 0, i = first; i <= v->pg_cur && i < v->pg_n; i++)
            w += sc_page_w(v, i) + 2;
        if (w <= room || first >= v->pg_cur)
            return first;
        first++;
    }
}
static int sc_page_room(const struct shuttle_view *v)
{
    char s[20];
    snprintf(s, sizeof s, "%.8s", v->status && !v->pending ? v->status : "");
    return W - 4 - (s[0] ? sc_small_width(s) + 6 : 0);
}
static int sc_page_x(const struct shuttle_view *v, unsigned i)  /* page i's chip: its left (-1: not shown) */
{
    unsigned k, first = sc_page_first(v, sc_page_room(v));
    int x = 2;
    if (i < first)
        return -1;
    for (k = first; k < i; k++)
        x += sc_page_w(v, k) + 2;
    return x;
}
static int sc_pagerow(const struct shuttle_view *v)
{
    char sig[160], s[20];
    unsigned i, n = v->pending || v->tscope ? 0 : v->pg_n > 8 ? 8 : v->pg_n;
    int room;
    snprintf(sig, sizeof sig, "%u|%u|%s", n, v->pg_cur, v->status && !v->pending && !v->tscope ? v->status : "");
    for (i = 0; i < n; i++)
        snprintf(sig + strlen(sig), sizeof sig - strlen(sig), "|%.6s", v->pg_name[i] ? v->pg_name[i] : "");
    if (!sc_changed(SC_PAGE, sig))
        return 0;
    fb_rect(0, SC_PAGE_Y, W, SC_PAGE_H + 1, S_BG);
    room = sc_page_room(v);
    if (n > 1 || (n == 1 && v->pg_name[0]))
        for (i = sc_page_first(v, room); i < n; i++) {
            int x = sc_page_x(v, i), w = sc_page_w(v, i), on = i == v->pg_cur;
            if (x + w > room)
                break;
            if (v->pg_name[i] && v->pg_name[i][0])
                snprintf(s, sizeof s, "%.6s", v->pg_name[i]);
            else
                snprintf(s, sizeof s, "%u", i + 1);
            if (on)
                fb_rect(x, SC_PAGE_Y, w, SC_PAGE_H, S_LINE);
            sc_small(x + 2, SC_PAGE_Y, s, on ? S_TEXT : S_DIM, on ? S_LINE : S_BG);
        }
    if (v->status && !v->pending && !v->tscope) {
        snprintf(s, sizeof s, "%.8s", v->status);
        sc_small(W - 2 - sc_small_width(s), SC_PAGE_Y, s, SR(R_INFO), S_BG);
    }
    return 1;
}

static int sc_piece(const struct shuttle_view *v, unsigned k)
{
    switch (k) {
    case 0: return sc_status(v) ? 1 : 0;
    case 1: return sc_chain(v) ? 2 : 0;
    case 2: return v->tscope ? (sc_tracks(v) ? 12 : 0) : sc_tracks_off() ? 12 : 0;
    case 3: return !v->tscope && sc_stage(v) ? 3 : 0;
    case 4: return !v->tscope && sc_body(v) ? 10 : 0;
    case 5: return !v->tscope && sc_mpic(v) ? 10 : 0;
    case 6: return !v->tscope && sc_ring_marks(v) ? 11 : 0;
    case 7: return !v->tscope && sc_grid(v) ? 11 : 0;
    case 8: return !v->tscope && sc_mgrid(v) ? 11 : 0;
    case 9: return !v->tscope && sc_keyboard(v) ? 4 : 0;
    case 10: return !v->tscope && sc_out(v) ? 5 : 0;
    case 15: return sc_pagerow(v) ? 10 : 0;
    case 16: return sc_strip(v) ? SC_STRIP_SIG : 0;
    case 17: return sc_bottom(v) ? SC_BOT_SIG : 0;
    case 18: return !v->tscope && sc_kind(v) ? 10 : 0;
    default: return sc_cell(v, k - 11) ? 6 + (int)(k - 11) : 0;
    }
}
#define SC_PIECES 19

/* In a round, from the piece after the last one drawn: with little room (a busy song) every
 * piece gets its turn. From the top each time, the status line (a new bar every beat) and
 * the chain took every turn there was, and the knobs at the end never drew (2026-11-04). */
static int screen_draw(const struct shuttle_view *v)
{
    static unsigned next;
    unsigned k;
    if (v->bg != sc_pal) {                  /* the other palette: every region again, each in its
                                             * turn (one fill of the whole screen: late blocks) */
        sc_pal = v->bg;
        memset(sc_sig, 0, sizeof sc_sig);
    }
    if (sc_hurry) {                         /* a control waits: must-have feedback first (knobs,
                                             * then stage/body/status/keystrip or track columns) */
        static const uint8_t pri_sound[] = { 11, 12, 13, 14, 3, 4, 1, 15 };
        static const uint8_t pri_set[]   = { 11, 12, 13, 14, 2, 1 };
        const uint8_t *p = v->tscope ? pri_set : pri_sound;
        unsigned np = v->tscope ? sizeof pri_set : sizeof pri_sound;
        for (k = 0; k < np; k++) {
            int r = sc_piece(v, p[k]);
            if (r)
                return r;
        }
    }
    for (k = 0; k < SC_PIECES; k++) {
        unsigned i = (next + k) % SC_PIECES;
        int r = sc_piece(v, i);
        if (r) {
            next = (i + 1) % SC_PIECES;
            return r;
        }
    }
    return 0;
}

static void screen_draw_all(const struct shuttle_view *v)
{
    while (screen_draw(v))
        ;
}

/* Everything again (after the panel was drawn by something else). */
static void screen_reset(void)
{
    memset(sc_sig, 0, sizeof sc_sig);
    fb_rect(0, 0, W, H, S_BG);
}
