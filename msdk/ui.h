/* The panel's grammar (docs/ux/PLAN.md section 2, PRINCIPLES §6 and §7): controls.h events in,
 * actions out. Include after controls.h. The app decides what an action does to its state; the
 * gesture is decided here, once, and ui_grammar[] below says all of it as a table, a row a
 * meaning, which tools/budget.py counts (PLAN.md section 3) and tests/host/ui_test.c plays.
 *
 * The buttons are positions; the overlay names them (D1). Right of the five stage buttons:
 *
 *     UP      KEEP      NO      REC*        * an LED
 *     DOWN    TRACKS*   OK*     PLAY
 *
 * Two faces (2.2): SOUND, the five buttons the focused chain's stages and 1-4 its page; SET, the
 * buttons tracks 1-5 (a tap a mute) and the five encoders their levels, encoder n under button n.
 * TRACKS held gives the SET face while held and makes the black keys targets: the low five
 * tracks' mutes, the middle five the focused track's states, the high five scenes. TRACKS tapped
 * twice latches the SET face, which is TRACKS held without holding it (the buttons pick tracks,
 * the black keys are the grid); one tap lets it go, and one tap on SOUND only says to tap twice
 * (A4, the owner 2026-12-01: a stray tap changed what the buttons meant). KEEP held makes the
 * black keys targets too, to keep something there. Otherwise they are notes.
 *
 * One timing window, the double tap (UI_DOUBLE), and it only means "now", on a thing that waits
 * for the grid (a mute, a state, a scene: delta 1). A tap and a hold are told apart by whether
 * anything else was pressed or turned while it was down, never by a clock, so a button that
 * also holds acts on its release (TRACKS, KEEP, PLAY, NO, the stage buttons, a scene key). Such an
 * act counts from its press (D24): ui_action.at is the press's time, and the app catches up to
 * it (PLAY from stop: the first step at the release, the clock from the press; a launch pressed
 * before a boundary and let go after it: that boundary's, its clips moved on by the overshoot).
 *
 * Time is in frames at 48 kHz: call ui_tick(frames) each audio block. ui_leds() gives the LED
 * word for controls.h's leds(). */
#ifndef UI_H
#define UI_H

#define UI_RATE         48000u
#define UI_DOUBLE       (UI_RATE * 4 / 10)  /* two taps of one target this close: now */
#define UI_KEEP_HOLD    (UI_RATE * 4 / 10)  /* KEEP held alone this long, let go, saves (a tap saved by
                                             * accident: the owner, 2026-12-01) */
#define UI_FLICK        (UI_RATE * 3 / 100) /* activity: a 30 ms pulse */
#define UI_LOWEST       48                  /* the lowest key at octave 0: C3 */
#define UI_SLOW         1                   /* encoder steps, in quarters of a normal one: */
#define UI_NORMAL       4                   /* turned slowly (under about 10 detents a second), */
#define UI_FAST         16                  /* normally, fast (over about 25) */
#define UI_ACC_WIN      (UI_RATE / 5)       /* the detents counted for the speed: the last 0.2 s */
#define UI_TAPS         5                   /* tap tempo: the average over up to this many taps */

/* The buttons by their names (2.1): which physical button each is. */
#define UI_BTN_UP       BTN_MINUS
#define UI_BTN_KEEP     BTN_PLUS
#define UI_BTN_NO       BTN_SAVE
#define UI_BTN_REC      BTN_TAP
#define UI_BTN_DOWN     BTN_MENU
#define UI_BTN_TRACKS   BTN_DOWN
#define UI_BTN_OK       BTN_UP
#define UI_BTN_PLAY     BTN_OK
/* The stage buttons and their LED bits, left to right; the three LEDs of the block (D20: by
 * REC, above TRACKS, above OK; confirmed on the unit 2026-11-16). */
static const uint8_t ui_stage_btn[5] = { BTN_OSCILLATOR, BTN_ENVELOPE, BTN_FILTER, BTN_EFFECTS, BTN_ARPSEQ };
static const uint8_t ui_stage_led[5] = { 0, 1, 2, 3, 4 };
#define UI_LED_REC      5                   /* the beat while playing; quick blinks armed; lit recording */
#define UI_LED_TRACKS   6                   /* lit: the SET face (the one latched mode) */
#define UI_LED_OK       7                   /* blinks: something waits for the grid, or is asked */

enum { UI_SOUND_FACE, UI_SET_FACE };

enum {
    UI_NONE,
    UI_STAGE,       /* SOUND: stage tapped (the app: focus it; focused already: its next page) */
    UI_MUTE,        /* SET: track `stage` tapped (or TRACKS + its low black): a mute on the grid; delta 1:
                     * a double tap, now */
    UI_TYPE,        /* SOUND: TYPE turned: the focused stage's modules (OK confirms) */
    UI_HOLD_SELECT, /* SOUND: a stage held + SELECT: its module list, delta either way (D34; was D25's pages) */
    UI_LEVEL,       /* SET: track k's level (TYPE track 1, 1-4 tracks 2-5) */
    UI_PARAM,       /* SOUND: encoder k on `stage`'s page (held: the peek, the focus stays) */
    UI_SOUND,       /* SET: track `stage` held + encoder k: its sound (its VOICE's page 1) */
    UI_MORPH,       /* a scene key held (TRACKS held) + encoder: toward scene k */
    UI_MORPH_UP,    /* that scene key let go after a turn: the morph stays, no launch */
    UI_TEMPO_TURN,  /* PLAY held + encoder: the tempo, delta and step */
    UI_TEMPO,       /* PLAY held + REC tapped: from the second tap, ui.beat_len is the tempo */
    UI_NOTE_ON, UI_NOTE_OFF,    /* k the note */
    UI_FOCUS,       /* TRACKS held + button k: focus track k (the focused one: the set, 2.6) */
    UI_GROUP,       /* TRACKS held, button `stage` held + button k: a key group (delta: taps) */
    UI_STATE,       /* TRACKS held + middle black: the focused track's state k; delta 1: now */
    UI_SCENE,       /* TRACKS held + high black, on its release: scene k; delta 1: now */
    UI_KEEP_STATE,  /* KEEP held + middle black: keep what plays as state k */
    UI_KEEP_SCENE,  /* KEEP held + high black: scene k */
    UI_KEEP_CUR,    /* KEEP held + OK: update the current scene in place */
    UI_BOUNCE,      /* KEEP held + low black: track k kept as audio (the bounce in place); k 0xFF: KEEP +
                     * PLAY, the focused track; stage: the other low black keys held (a chord) */
    UI_KEEP_LAST,   /* KEEP held + REC: keep the last bars just played */
    UI_OK,          /* yes; else all that waits, now */
    UI_BYPASS,      /* SOUND: a stage held + OK: bypass it */
    UI_SOLO,        /* SET: a track held + OK: solo it */
    UI_KEYS_OK,     /* note keys held + OK: OK if something is asked, else nothing (free:
                     * the latch it was is the hold module now, 2026-12-03) */
    UI_PANIC,       /* NO held + OK: all notes off */
    UI_NO,          /* NO tapped alone: call off all that waits or is asked; and what its press
                     * wiped since `at` comes back (D22: a tap wipes nothing) */
    UI_WIPE,        /* NO down (delta 1) and up after use (0): while recording, what passes is wiped;
                     * -1: TRACKS joined NO, it is BACK or an unqueue, what was wiped since `at` comes back */
    UI_UNQUEUE,     /* NO held + a waiting target: `stage` 0 a mute (k the track), 1 a state, 2 a scene */
    UI_NOTE_OUT,    /* NO held + a note key: that note out of the take (no sound) */
    UI_BACK,        /* TRACKS and NO held, in either order, let go with nothing else: BACK (the last
                     * destructive act; again: forward) (D23) */
    UI_REC,         /* REC: record on the focused track (aim 0) or on track aim - 1 (SET: one held) */
    UI_REC_MODE,    /* NO held + REC: replace <-> dub, every take's (the owner, 2026-12-01); NO's wipe
                     * since it went down undone, as BACK's */
    UI_PLAY,        /* PLAY tapped: play / stop */
    UI_RELAUNCH,    /* SET: track `stage` held + PLAY: its sequencers again */
    UI_SAVE,        /* KEEP held alone UI_KEEP_HOLD and let go: save the song (ui_save_ready: the cue) */
    UI_SAVE_HINT,   /* KEEP tapped alone: "hold KEEP to save" */
    UI_OCTAVE,      /* UP / DOWN: ui.octave moved, delta */
    UI_TRANSPOSE,   /* TRACKS held + UP / DOWN: ui.transpose moved, delta */
    UI_FACE,        /* TRACKS tapped twice on SOUND (latched: once): ui.face flipped */
    UI_FACE_HINT,   /* TRACKS tapped once on SOUND: "TRACKS twice: SET face", nothing changed */
    UI_HALF,        /* TRACKS + track k tapped twice: half <-> full select (ui.half flipped; the
                     * first tap was its focus) */
    UI_UNKEEP,      /* NO held + KEEP: throw away (Shuttle: the song its list shows, to the trash) */
    UI_SET,         /* TRACKS held + OK: the set, in (on its first page) or out (B1, the owner
                     * 2026-12-01; the cut back is BACK, "now" is OK alone) */
    UI_DECK_VIEW,   /* TRACKS held + PLAY (no track held): the SET face shows the background song */
    UI_LIST_ADD,    /* KEEP held + white key k (0-21), any page: the song (shown on the song list, else playing) into list k */
    UI_LIST_DROP,   /* NO held + white key k: the song out of list k */
    UI_LIST_SHOW,   /* TRACKS held + white key k: the list filtered to list k (again: all) */
    UI_LIST_MOVE,   /* KEEP held + TYPE: the song moved within the list shown, delta */
    UI_HOLD_UP,     /* SOUND: a stage let go after SELECT turned while it was held (D34: loads the choice) */
    UI_NACTIONS
};

struct ui_action {
    uint8_t type;
    uint8_t stage;                          /* the stage or track it acts on; UI_UNQUEUE: the kind */
    uint8_t k;                              /* encoder 0-3, track, state, scene, note */
    uint8_t step;                           /* encoders: UI_SLOW, UI_NORMAL or UI_FAST */
    int8_t delta;                           /* encoders, octave; 1: a double tap (now), a press */
    uint8_t aim;                            /* UI_REC: a track held, n + 1 (0: the focused one) */
    uint32_t at;                            /* when it counts from (ui.now's clock): the press, for
                                             * what acts on a release; else now (D24) */
};

/* PLAN.md table 2.7 as rows, a meaning a row (tools/budget.py reads the seven strings):
 * control | with (held: "shift:X" changes other controls, else a thing acted on) | where (the
 * face, or a state of the app) | form | meaning | window | flags ("key": a key that is no note),
 * and the action ui_event gives for it (tests/host/ui_test.c plays every row). */
struct ui_rule { const char *control, *with, *where, *form, *meaning, *window, *flags; uint8_t action; };
static const struct ui_rule ui_grammar[] = {
    { "stage", "", "SOUND", "tap", "focus the stage", "", "", UI_STAGE },
    { "stage", "", "SOUND", "tap", "the focused one again: its next page", "", "", UI_STAGE },
    { "stage", "", "SET", "tap", "focus that track (latched: as with TRACKS held)", "", "", UI_FOCUS },
    { "SELECT", "", "SOUND", "turn", "the focused stage's pages (empty: its module, OK loads)", "", "", UI_TYPE },
    { "SELECT", "", "SET", "turn", "track 1's level", "", "", UI_LEVEL },
    { "SELECT", "a stage", "SOUND", "hold + turn", "that stage's module (let go: load)", "", "", UI_HOLD_SELECT },
    { "stage", "SELECT", "SOUND", "hold + turn", "let go: load the module chosen (NO first: nothing)", "", "", UI_HOLD_UP },
    { "1-4", "", "SOUND", "turn", "the page", "", "", UI_PARAM },
    { "1-4", "", "SET", "turn", "levels of tracks 2-5", "", "", UI_LEVEL },
    { "1-4", "a stage", "SOUND", "hold + turn", "the peek: that stage's page", "", "", UI_PARAM },
    { "1-4", "NO", "SOUND", "hold + turn", "clear that knob's recorded moves (seq; BACK)", "", "", UI_PARAM },
    { "1-4", "a track", "SET", "hold + turn", "that track's sound (its VOICE's page 1)", "", "", UI_SOUND },
    { "1-4", "a scene key", "any", "hold + turn", "morph toward the scene", "", "", UI_MORPH },
    { "1-4", "PLAY", "any", "hold + turn", "the tempo", "", "", UI_TEMPO_TURN },
    { "black keys", "", "any", "tap", "notes", "", "", UI_NOTE_ON },
    { "stage", "TRACKS", "any", "hold + press", "focus that track", "", "", UI_FOCUS },
    { "stage", "TRACKS", "any", "hold + press", "one track held + another: a key group", "", "", UI_GROUP },
    { "stage", "TRACKS", "any", "double tap", "half select: black keys the grid, white keys the scale (again: full)", "0.4 s", "", UI_HALF },
    { "black keys", "shift:TRACKS", "any", "hold + press", "low five: that track's mute, on the grid", "", "key", UI_MUTE },
    { "black keys", "shift:TRACKS", "any", "double tap", "low five: the mute now", "0.4 s", "key", UI_MUTE },
    { "black keys", "shift:TRACKS", "any", "hold + press", "middle five: a state, on the grid", "", "key", UI_STATE },
    { "black keys", "shift:TRACKS", "any", "double tap", "middle five: the state now", "0.4 s", "key", UI_STATE },
    { "black keys", "shift:TRACKS", "any", "hold + press", "high five: a scene, on the grid", "", "key", UI_SCENE },
    { "black keys", "shift:TRACKS", "any", "double tap", "high five: the scene now", "0.4 s", "key", UI_SCENE },
    { "black keys", "", "SET", "tap", "the grid, as with TRACKS held (low: mutes)", "", "key", UI_MUTE },
    { "black keys", "shift:KEEP", "any", "hold + press", "middle five: keep a state there", "", "key", UI_KEEP_STATE },
    { "black keys", "shift:KEEP", "any", "hold + press", "high five: keep what is heard as a scene", "", "key", UI_KEEP_SCENE },
    { "black keys", "shift:KEEP", "any", "hold + press", "low five: the track kept as audio (bouncing: end there)", "", "key", UI_BOUNCE },
    { "PLAY", "shift:KEEP", "any", "hold + press", "the focused track kept as audio (bouncing: end)", "", "", UI_BOUNCE },
    { "white keys", "", "any", "tap", "notes", "", "", UI_NOTE_ON },
    { "OK", "", "any", "tap", "yes; else all that waits, now", "", "", UI_OK },
    { "OK", "a stage", "SOUND", "hold + press", "bypass the stage", "", "", UI_BYPASS },
    { "OK", "a track", "SET", "hold + press", "solo the track", "", "", UI_SOLO },
    { "OK", "keys", "any", "hold + press", "OK if something is asked; else free", "", "", UI_KEYS_OK },
    { "OK", "NO", "any", "hold + press", "panic: all notes off", "", "", UI_PANIC },
    { "OK", "shift:TRACKS", "any", "hold + press", "the set: in (on SONG page 1), or out", "", "", UI_SET },
    { "OK", "shift:KEEP", "any", "hold + press", "update the current scene", "", "", UI_KEEP_CUR },
    { "NO", "", "any", "tap", "call off all that waits or is asked", "", "", UI_NO },
    { "NO", "", "recording", "hold", "wipe what passes while held", "", "", UI_WIPE },
    { "NO", "", "any", "hold + press", "held + a waiting target: that one off", "", "", UI_UNQUEUE },
    { "NO", "", "recording", "hold + press", "held + a key: that note out of the take", "", "", UI_NOTE_OUT },
    { "NO", "shift:TRACKS", "any", "hold + press", "BACK: the last destructive act undone (again: redone)", "", "", UI_BACK },
    { "REC", "", "any", "tap", "record on the focused track", "", "", UI_REC },
    { "REC", "", "any", "double tap", "a take's end, now (seq: no dub after it)", "0.4 s", "", UI_REC },
    { "REC", "a track", "SET", "hold + press", "record on that track", "", "", UI_REC },
    { "REC", "PLAY", "any", "hold + press", "tap the tempo", "", "", UI_TEMPO },
    { "REC", "shift:KEEP", "any", "hold + press", "keep the last bars just played", "", "", UI_KEEP_LAST },
    { "REC", "NO", "any", "hold + press", "replace or dub: how takes over a loop record", "", "", UI_REC_MODE },
    { "PLAY", "", "any", "tap", "play / stop", "", "", UI_PLAY },
    { "PLAY", "a track", "SET", "hold + press", "relaunch the track", "", "", UI_RELAUNCH },
    { "PLAY", "shift:TRACKS", "any", "hold + press", "the background song's view (again: out)", "", "", UI_DECK_VIEW },
    { "KEEP", "", "any", "hold", "save the song", "0.4 s", "", UI_SAVE },
    { "KEEP", "", "any", "tap", "says to hold it", "", "", UI_SAVE_HINT },
    { "KEEP", "NO", "any", "hold + press", "throw away: the song the list shows, to the trash", "", "", UI_UNKEEP },
    { "UP / DOWN", "", "any", "tap", "octave", "", "", UI_OCTAVE },
    { "UP / DOWN", "shift:TRACKS", "any", "hold + press", "transpose", "", "", UI_TRANSPOSE },
    { "TRACKS", "", "SOUND", "double tap", "latch the SET face", "0.4 s", "", UI_FACE },
    { "TRACKS", "", "SOUND", "tap", "says to tap it twice", "", "", UI_FACE_HINT },
    { "TRACKS", "", "SET", "tap", "back to the SOUND face", "", "", UI_FACE },
    { "white keys", "shift:KEEP", "any", "hold + press", "the song into that key's list (A-V)", "", "key", UI_LIST_ADD },
    { "white keys", "NO", "song list", "hold + press", "the song out of that key's list", "", "key", UI_LIST_DROP },
    { "white keys", "shift:TRACKS", "song list", "hold + press", "show only that key's list (again: all)", "", "key", UI_LIST_SHOW },
    { "SELECT", "shift:KEEP", "song list", "hold + turn", "move the song within the list shown", "", "", UI_LIST_MOVE },
};
#define UI_NGRAMMAR     (sizeof ui_grammar / sizeof ui_grammar[0])

static struct {
    uint32_t now;                           /* frames */
    unsigned face;                          /* the latched face: UI_SOUND_FACE or UI_SET_FACE */
    unsigned tracks_down, tracks_used;      /* TRACKS held; something else pressed or turned meanwhile */
    unsigned keep_down, keep_used;
    unsigned keep_shift;                    /* KEEP and TRACKS down together: no save, no tap of either */
    unsigned no_down, no_used, no_quiet;    /* NO held; used; its release is nothing (a pair's end) */
    unsigned pair, pair_used;               /* TRACKS and NO both held: BACK when let go, unless
                                             * something was used after the second went down */
    unsigned play_down, play_used;
    uint32_t tracks_at, keep_at, no_at, play_at, stage_at, scene_at;   /* their presses (D24) */
    int held_stage, stage_used;             /* a stage button down (-1 none); used while down */
    int stage_selected;                     /* SELECT turned while it was held (its release: UI_HOLD_UP) */
    unsigned stage_extra;                   /* stages pressed while another was held: each a tap */
    unsigned key_track;                     /* a button held as a track pick (+1), its group's taps */
    unsigned stage_picked;                  /* buttons pressed into a group: no tap on their release */
    unsigned stage_pick;                    /* the held button came with TRACKS: its tap is a focus */
    unsigned group_taps;
    unsigned scene_held, scene_key, scene_turned, scene_now;   /* a high black down (+1) */
    unsigned target_keys;                   /* black keys down as targets (their release is no note) */
    unsigned list_keys;                     /* the app: the song list shows, its white keys are the lists */
    unsigned half;                          /* half select: the black keys the grid (as with TRACKS
                                             * held), the white keys white_semi (the key's scale) */
    int8_t white_semi[22];                  /* the app's: each white key's semitone above the lowest C */
    unsigned last_target;                   /* the last tapped thing that waits, and when (+1): the */
    uint32_t last_tap;                      /* double tap */
    unsigned notes_down;                    /* note keys down (OK latches them) */
    uint8_t key_note[40];                   /* the note each key started (to end the same one) */
    int octave, transpose;                  /* -2..2, -12..12 */
    uint32_t taps[UI_TAPS];                 /* tap tempo: the last taps (press times), oldest first */
    unsigned ntaps;
    uint32_t beat_len, beat_at;             /* frames a beat; when the beat count started */
    unsigned running, beat_count;           /* the app's: playing; the bar's beat at beat_at */
    unsigned rec;                           /* the app's: 0 idle, 1 armed, 2 writing (a take, replace), 3 dubbing (REC's LED) */
    unsigned waits;                         /* the app's: something waits or is asked (OK's LED) */
    unsigned focus, bypass;                 /* the app's: the focused stage, bypassed stages (bits) */
    const uint8_t *stage_bit;               /* the app's: each stage's bit in ui.bypass (0: its own) */
    unsigned track_leds;                    /* the app's: the stage LEDs in SET (the tracks that sound) */
    uint32_t act[5];                        /* the last activity per stage (+1: 0 is none) */
    uint32_t enc_t[5][8];                   /* encoders 1-4 and TYPE: their last detents' times (+1) */
    int8_t enc_dir[5];
} ui = { .held_stage = -1, .beat_len = UI_RATE / 2 };

static int ui_stage_of(unsigned btn)
{
    unsigned i;
    for (i = 0; i < 5; i++)
        if (ui_stage_btn[i] == btn)
            return i;
    return -1;
}

/* A key's semitone above the lowest C (0-36), and whether it is white (index in *white). */
static int ui_key_semitone(unsigned k, int *white)
{
    static const uint8_t wsemi[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const uint8_t bsemi[5] = { 1, 3, 6, 8, 10 };
    unsigned r = k / 8, c = k % 8;
    if (c < 5) {
        unsigned i = 5 * c + r;
        *white = i;
        return 12 * (i / 7) + wsemi[i % 7];
    } else {
        unsigned j = 5 * (c - 5) + r;
        *white = -1;
        return 12 * (j / 5) + bsemi[j % 5];
    }
}
/* A black key's place, 0-14 from the lowest (0-4 the low five, 5-9 the middle, 10-14 the high). */
static unsigned ui_black_of(unsigned k) { return 5 * (k % 8 - 5) + k / 8; }

/* Tempo in BPM × 10 (for the screen). */
static unsigned ui_bpm10(void) { return (unsigned)(UI_RATE * 600ull / ui.beat_len); }

static void ui_set_bpm(float bpm)
{
    if (bpm < 30) bpm = 30;
    if (bpm > 300) bpm = 300;
    ui.beat_len = (uint32_t)(UI_RATE * 60.0f / bpm);
}

/* The stage did something (a note out, a note played): its LED flickers. */
static void ui_activity(unsigned stage) { if (stage < 5) ui.act[stage] = ui.now + 1; }

static void ui_tick(unsigned frames) { ui.now += frames; }

/* The face the five buttons and encoders show now: SET latched or while TRACKS is held. */
static unsigned ui_face(void) { return ui.face == UI_SET_FACE || ui.tracks_down ? UI_SET_FACE : UI_SOUND_FACE; }

/* Target t tapped (a mute, a state, a scene: a code of the app's kind and number): 1 if it is the
 * second tap of a double tap (now). A slow second tap is a tap like any other. */
static int ui_double(unsigned t)
{
    int d = ui.last_tap && ui.last_target == t && ui.now + 1 - ui.last_tap < UI_DOUBLE;
    ui.last_tap = d ? 0 : ui.now + 1, ui.last_target = t;
    return d;
}

/* Encoder k (0-3, 4 TYPE) turned d: how far this detent goes, from how many came in the last
 * 0.2 s the same way (a turn back starts slow again). */
static unsigned ui_accel(unsigned k, int d)
{
    uint32_t *t = ui.enc_t[k];
    unsigned i, n = 0;
    int dir = d > 0 ? 1 : -1;
    if (ui.enc_dir[k] != dir)
        memset(t, 0, sizeof ui.enc_t[k]), ui.enc_dir[k] = (int8_t)dir;
    for (i = 7; i > 0; i--)
        t[i] = t[i - 1];
    t[0] = ui.now + 1;
    for (i = 0; i < 8 && t[i] && ui.now + 1 - t[i] < UI_ACC_WIN; i++)
        n++;
    return n >= 6 ? UI_FAST : n >= 2 ? UI_NORMAL : UI_SLOW;
}

/* Something else happened while these were down: none of them is a tap now. */
static void ui_used(void)
{
    ui.tracks_used |= ui.tracks_down, ui.keep_used |= ui.keep_down, ui.no_used |= ui.no_down;
    ui.play_used |= ui.play_down, ui.pair_used |= ui.pair;
    if (ui.held_stage >= 0)
        ui.stage_used = 1;
}

static int ui_key(const struct event *e, struct ui_action *a)
{
    int white, semi = ui_key_semitone(e->id, &white), n;
    unsigned bit = white < 0 ? 1u << ui_black_of(e->id) : 0;
    if (e->type == EV_KEY_DOWN) {
        if (white < 0 && (ui_face() == UI_SET_FACE || ui.keep_down || ui.half)) {  /* a target, not a note */
            unsigned b = ui_black_of(e->id), tier = b / 5, k = b % 5;
            int keep = ui.keep_down != 0;
            ui_used();
            ui.target_keys |= bit;
            if (keep) {
                a->type = tier == 0 ? UI_BOUNCE : tier == 1 ? UI_KEEP_STATE : UI_KEEP_SCENE, a->k = (uint8_t)k;
                if (tier == 0)              /* the other low keys still held: a chord, they bounce too */
                    a->stage = (uint8_t)(ui.target_keys & 0x1F & ~bit);
                return 1;
            }
            if (ui.no_down) {               /* NO held: a waiting mute, state or scene off */
                a->type = UI_UNQUEUE, a->stage = (uint8_t)tier, a->k = (uint8_t)k;
                return 1;
            }
            if (tier == 0) {                /* a track's mute (the user, 2026-11-26: a stray stage button
                                             * held with TRACKS muted a track; now it only picks one) */
                a->type = UI_MUTE, a->stage = (uint8_t)k, a->delta = (int8_t)ui_double(k);
                return 1;
            }
            if (tier == 1) {
                a->type = UI_STATE, a->k = (uint8_t)k, a->delta = (int8_t)ui_double(16 + k);
                return 1;
            }
            ui.scene_held = k + 1, ui.scene_key = e->id, ui.scene_turned = 0, ui.scene_at = ui.now;
            ui.scene_now = (unsigned)ui_double(32 + k);                         /* release (a turn: */
            return 0;                                                           /* the morph) */
        }
        if (white >= 0 && (ui.keep_down || (ui.list_keys && (ui.no_down || ui.tracks_down)))) {
            ui_used();                      /* the lists, not notes (the user, 2026-11-27): KEEP + white
                                             * from any page (the song playing), NO and TRACKS + white
                                             * on the song list only; its release is nothing (no key_note) */
            a->k = (uint8_t)white;
            if (ui.keep_down)
                a->type = UI_LIST_ADD;
            else if (ui.no_down && !ui.tracks_down)
                a->type = UI_LIST_DROP;
            else if (ui.tracks_down && !ui.no_down)
                a->type = UI_LIST_SHOW;
            else
                return 0;                   /* (TRACKS and NO: BACK's pair, no list) */
            return 1;
        }
        if (white >= 0 && (ui.half || ui_face() == UI_SET_FACE))   /* half, or TRACKS: the scale's degrees */
            semi = ui.white_semi[white];
        n = UI_LOWEST + 12 * ui.octave + ui.transpose + semi;
        if (n < 1 || n > 127)
            return 0;
        {                                   /* a note: nothing pairs a stage with one (2.7), so a */
            int su = ui.stage_used;         /* stage pressed while playing keeps its tap (the user, */
            ui_used();                      /* 2026-11-16: the stage did nothing mid-phrase) */
            ui.stage_used = su;
        }
        if (ui.no_down) {                   /* NO held + a key: that note out, not played */
            a->type = UI_NOTE_OUT, a->k = (uint8_t)n;
            return 1;
        }
        ui.key_note[e->id] = (uint8_t)n, ui.notes_down++;
        a->type = UI_NOTE_ON, a->k = (uint8_t)n;
        return 1;
    }
    if (ui.scene_held && e->id == ui.scene_key) {   /* (TRACKS may be up by now: still its end) */
        a->type = ui.scene_turned ? UI_MORPH_UP : UI_SCENE, a->k = (uint8_t)(ui.scene_held - 1);
        a->delta = (int8_t)ui.scene_now, ui.scene_held = 0, ui.target_keys &= ~bit, a->at = ui.scene_at;
        return 1;
    }
    if (bit && ui.target_keys & bit) {
        ui.target_keys &= ~bit;
        return 0;
    }
    if (!ui.key_note[e->id])
        return 0;
    a->type = UI_NOTE_OFF, a->k = ui.key_note[e->id];
    ui.key_note[e->id] = 0, ui.notes_down -= ui.notes_down > 0;
    return 1;
}

static int ui_enc(const struct event *e, struct ui_action *a)
{
    unsigned k = e->id == ENC_TYPE ? 4 : (unsigned)(e->id - ENC_1), face = ui_face();
    a->delta = e->delta, a->step = (uint8_t)ui_accel(k, e->delta);
    ui_used();
    if (k < 4 && ui.scene_held) {           /* a scene key held: toward it */
        ui.scene_turned = 1;
        a->type = UI_MORPH, a->k = (uint8_t)(ui.scene_held - 1);
        return 1;
    }
    if (k < 4 && ui.play_down) {            /* PLAY held: the tempo */
        a->type = UI_TEMPO_TURN;
        return 1;
    }
    if (k == 4 && ui.list_keys && ui.keep_down) {   /* the song list: the song moved in its list */
        a->type = UI_LIST_MOVE;
        return 1;
    }
    if (face == UI_SET_FACE) {
        if (ui.held_stage >= 0) {           /* a track held: its sound (TYPE: nothing there) */
            if (k == 4)
                return 0;
            a->type = UI_SOUND, a->stage = (uint8_t)ui.held_stage, a->k = (uint8_t)k;
            return 1;
        }
        a->type = UI_LEVEL, a->k = (uint8_t)(k == 4 ? 0 : k + 1);   /* encoder n under button n */
        return 1;
    }
    a->stage = (uint8_t)(ui.held_stage >= 0 ? (unsigned)ui.held_stage : ui.focus);
    if (k == 4) {                           /* a stage held: its module (D34); else SELECT on the focused one */
        a->type = ui.held_stage >= 0 ? UI_HOLD_SELECT : UI_TYPE;
        ui.stage_selected |= ui.held_stage >= 0;
        return 1;
    }
    a->type = UI_PARAM, a->k = (uint8_t)k;
    return 1;
}

static int ui_down(const struct event *e, struct ui_action *a)
{
    int st = ui_stage_of(e->id);
    unsigned face = ui_face();
    if (st >= 0) {
        if (ui.no_down && face == UI_SET_FACE) {    /* NO held + a waiting mute: off */
            ui_used();
            a->type = UI_UNQUEUE, a->stage = 0, a->k = (uint8_t)st;
            return 1;
        }
        ui.tracks_used |= ui.tracks_down, ui.keep_used |= ui.keep_down, ui.play_used |= ui.play_down;
        if (face == UI_SET_FACE) {          /* TRACKS held or SET latched: the buttons pick tracks */
            if (ui.key_track && ui.key_track != (unsigned)st + 1) {     /* one held + another: a group */
                ui.stage_picked |= 1u << st;
                a->type = UI_GROUP, a->stage = (uint8_t)(ui.key_track - 1), a->k = (uint8_t)st;
                a->delta = (int8_t)++ui.group_taps;
                ui.stage_used = 1;          /* (the held one: no focus at its release) */
                return 1;
            }
            /* the focus comes at a clean tap's release, so a button held for something else
             * (its sound, a solo, a relaunch, a group) leaves the focus where it was */
            ui.key_track = (unsigned)st + 1, ui.group_taps = 0, ui.stage_pick = 1;
            ui.held_stage = st, ui.stage_used = 0, ui.stage_selected = 0, ui.stage_at = ui.now;
            return 0;
        }
        if (ui.held_stage >= 0) {           /* with another held: each its own tap */
            ui.stage_extra |= 1u << st;
            return 0;
        }
        ui.held_stage = st, ui.stage_used = 0, ui.stage_selected = 0, ui.stage_at = ui.now;
        return 0;
    }
    switch (e->id) {
    case UI_BTN_TRACKS:
        ui.tracks_down = 1, ui.tracks_used = 0, ui.tracks_at = ui.now;
        if (ui.keep_down)                   /* KEEP and TRACKS together: shifts for a target, neither a
                                             * save nor a tap (the owner, 2026-12-04: one saved) */
            ui.keep_shift = 1;
        if (ui.no_down) {                   /* NO, then TRACKS: the pair (D23); NO's wipe undone */
            ui.tracks_used = ui.no_used = 1, ui.pair = 1, ui.pair_used = 0;
            a->type = UI_WIPE, a->delta = -1, a->at = ui.no_at;
            return 1;
        }
        return 0;
    case UI_BTN_KEEP:
        ui.keep_down = 1, ui.keep_used = 0, ui.keep_at = ui.now;
        ui.keep_shift = ui.tracks_down;     /* (TRACKS held, then KEEP: the same, as above) */
        if (ui.no_down) {                   /* NO held + KEEP: the opposite of keeping (no save at
                                             * its release: used) */
            ui_used();
            a->type = UI_UNKEEP;
            return 1;
        }
        return 0;
    case UI_BTN_NO:
        ui.no_at = ui.now;
        if (ui.tracks_down) {               /* TRACKS, then NO: the pair, no wipe */
            ui.tracks_used = 1, ui.no_down = 1, ui.no_used = 1, ui.pair = 1, ui.pair_used = 0;
            return 0;
        }
        ui_used();
        ui.no_down = 1, ui.no_used = 0;
        a->type = UI_WIPE, a->delta = 1;    /* (the app wipes only while recording) */
        return 1;
    case UI_BTN_OK:
        if (ui.no_down) {                   /* both answers at once: panic */
            ui_used();
            a->type = UI_PANIC;
            return 1;
        }
        if (ui.held_stage >= 0) {           /* a thing held + OK: switch it */
            ui.stage_used = 1;
            a->type = ui_face() == UI_SET_FACE ? UI_SOLO : UI_BYPASS, a->stage = (uint8_t)ui.held_stage;
            return 1;
        }
        if (ui.keep_down) {                 /* KEEP held + OK: update the current scene */
            ui_used();
            a->type = UI_KEEP_CUR;
            return 1;
        }
        if (ui.tracks_down) {               /* TRACKS held: the set, in or out */
            ui_used();
            a->type = UI_SET;
            return 1;
        }
        ui_used();
        a->type = ui.notes_down ? UI_KEYS_OK : UI_OK;
        return 1;
    case UI_BTN_REC:
        if (ui.no_down) {                   /* NO held + REC: replace or dub (its wipe given back) */
            ui_used();
            a->type = UI_REC_MODE, a->at = ui.no_at;
            return 1;
        }
        if (ui.keep_down) {
            ui_used();
            a->type = UI_KEEP_LAST;
            return 1;
        }
        if (ui.play_down) {                 /* PLAY held: a tempo tap (40-240 BPM, averaged) */
            uint32_t t = ui.now, n;
            ui_used();
            if (ui.ntaps && (t - ui.taps[ui.ntaps - 1] > UI_RATE * 3 / 2 || t - ui.taps[ui.ntaps - 1] < UI_RATE / 4))
                ui.ntaps = 0;               /* slower than 40 or faster than 240 BPM: start again */
            if (ui.ntaps == UI_TAPS) {
                memmove(ui.taps, ui.taps + 1, sizeof ui.taps[0] * (UI_TAPS - 1));
                ui.ntaps--;
            }
            ui.taps[ui.ntaps++] = t;
            if ((n = ui.ntaps) < 2)
                return 0;
            ui.beat_len = (ui.taps[n - 1] - ui.taps[0]) / (n - 1);
            ui.beat_at = t, ui.beat_count = 0;
            a->type = UI_TEMPO;
            return 1;
        }
        a->type = UI_REC;
        if (ui.held_stage >= 0 && face == UI_SET_FACE)
            a->aim = (uint8_t)(ui.held_stage + 1);
        ui_used();
        return 1;
    case UI_BTN_PLAY:
        if (ui.keep_down) {                 /* KEEP held + PLAY: the focused track kept as audio; again:
                                             * the bounce's end (the owner, 2026-12-07) */
            ui_used();
            a->type = UI_BOUNCE, a->k = 0xFF;
            return 1;
        }
        if (ui.held_stage >= 0 && face == UI_SET_FACE) {
            ui_used();
            a->type = UI_RELAUNCH, a->stage = (uint8_t)ui.held_stage;
            return 1;
        }
        if (ui.tracks_down) {               /* TRACKS held: the background song's view */
            ui_used();
            a->type = UI_DECK_VIEW;
            return 1;
        }
        ui_used();
        ui.play_down = 1, ui.play_used = 0, ui.play_at = ui.now;
        return 0;
    case UI_BTN_UP: case UI_BTN_DOWN: {
        int d = e->id == UI_BTN_UP ? 1 : -1, tr = ui.tracks_down != 0;
        ui_used();
        a->delta = (int8_t)d;
        if (tr) {
            ui.transpose += d;
            ui.transpose = ui.transpose < -12 ? -12 : ui.transpose > 12 ? 12 : ui.transpose;
            a->type = UI_TRANSPOSE;
        } else {
            ui.octave += d;
            ui.octave = ui.octave < -2 ? -2 : ui.octave > 2 ? 2 : ui.octave;
            a->type = UI_OCTAVE;
        }
        return 1;
    }
    }
    return 0;
}

static int ui_up(const struct event *e, struct ui_action *a)
{
    int st = ui_stage_of(e->id), tap;
    if (st >= 0) {
        if (ui.key_track == (unsigned)st + 1)
            ui.key_track = 0;
        if (ui.stage_picked >> st & 1) {    /* a group's second button: nothing on its release */
            ui.stage_picked &= ~(1u << st);
            return 0;
        }
        if (ui.stage_extra >> st & 1)       /* pressed while another was held */
            ui.stage_extra &= ~(1u << st), tap = 1;
        else if (st == ui.held_stage) {
            tap = !ui.stage_used, ui.held_stage = -1, a->at = ui.stage_at;
            if (ui.stage_selected && !ui.stage_pick) {   /* chosen while held: letting go loads it */
                ui.stage_selected = 0;
                a->type = UI_HOLD_UP, a->stage = (uint8_t)st;
                return 1;
            }
            ui.stage_selected = 0;
            if (ui.stage_pick) {            /* pressed with TRACKS held: a tap picks the track */
                ui.stage_pick = 0;
                if (!tap)
                    return 0;
                a->type = ui_double(80 + (unsigned)st) ? UI_HALF : UI_FOCUS, a->k = (uint8_t)st;
                return 1;
            }
        } else
            return 0;
        if (!tap)
            return 0;
        a->type = UI_STAGE, a->stage = (uint8_t)st;
        return 1;
    }
    if (ui.pair && (e->id == UI_BTN_TRACKS || e->id == UI_BTN_NO)) {
        int back = !ui.pair_used;           /* the pair's end: BACK, unless a target was used */
        ui.pair = 0, ui.tracks_used = 1, ui.no_quiet = 1;
        if (e->id == UI_BTN_TRACKS)
            ui.tracks_down = 0;
        else
            ui.no_down = 0, ui.no_quiet = 0;
        if (back)
            a->type = UI_BACK;
        return back;
    }
    switch (e->id) {
    case UI_BTN_TRACKS:
        tap = !ui.tracks_used && !(ui.keep_down && ui.keep_shift), ui.tracks_down = 0;
        ui.keep_used |= ui.keep_down && ui.keep_shift;          /* (and KEEP's: no save) */
        if (!tap)
            return 0;
        a->at = ui.tracks_at;
        if (ui.face == UI_SET_FACE)         /* latched: one tap lets it go (a quick tap after it: */
            ui.face = UI_SOUND_FACE, ui.last_tap = 0, a->type = UI_FACE;    /* a first tap) */
        else if (ui_double(64))             /* twice quickly: latched */
            ui.face = UI_SET_FACE, a->type = UI_FACE;
        else
            a->type = UI_FACE_HINT;
        return 1;
    case UI_BTN_KEEP:
        tap = !ui.keep_used && !ui.keep_shift, ui.keep_down = 0;
        ui.tracks_used |= ui.keep_shift & ui.tracks_down;     /* (and TRACKS's release: no tap) */
        if (!tap)
            return 0;
        a->type = ui.now - ui.keep_at >= UI_KEEP_HOLD ? UI_SAVE : UI_SAVE_HINT, a->at = ui.keep_at;
        return 1;
    case UI_BTN_NO:
        if (ui.no_quiet) {                  /* the end of a pair TRACKS let go of first */
            ui.no_quiet = 0, ui.no_down = 0;
            return 0;
        }
        tap = !ui.no_used, ui.no_down = 0;
        a->type = tap ? UI_NO : UI_WIPE, a->delta = 0, a->at = ui.no_at;
        return 1;
    case UI_BTN_PLAY:                       /* (a press that relaunched: never down) */
        tap = ui.play_down && !ui.play_used, ui.play_down = 0;
        if (!tap)
            return 0;
        a->type = UI_PLAY, a->at = ui.play_at;
        return 1;
    }
    return 0;
}

/* KEEP held alone UI_KEEP_HOLD: letting go now saves (the screen's cue; the owner, 2026-12-04: the
 * save on the release, so a black key found late keeps a state, not the song) */
static int ui_save_ready(void)
{
    return ui.keep_down && !ui.keep_used && !ui.keep_shift && ui.now - ui.keep_at >= UI_KEEP_HOLD;
}

/* An event from controls.h into at most one action; returns 0 if nothing for the app. */
static int ui_event(const struct event *e, struct ui_action *a)
{
    memset(a, 0, sizeof *a);
    a->at = ui.now;
    if (e->type == EV_KEY_DOWN || e->type == EV_KEY_UP)
        return e->id < 40 ? ui_key(e, a) : 0;
    if (e->type == EV_ENC)
        return ui_enc(e, a);
    if (e->type == EV_BTN_DOWN)
        return ui_down(e, a);
    if (e->type == EV_BTN_UP)
        return ui_up(e, a);
    return 0;
}

/* The LED word for leds(). */
static unsigned ui_leds(void)
{
    unsigned m = 0, i;
    uint32_t t = ui.now;
    for (i = 0; i < 5; i++) {
        int on = i == ui.focus;
        if (ui_face() == UI_SET_FACE) {     /* the tracks that sound, as the app says */
            if (ui.track_leds >> i & 1)
                m |= 1u << ui_stage_led[i];
            continue;
        }
        if (ui.bypass >> (ui.stage_bit ? ui.stage_bit[i] : i) & 1)
            on = t / (UI_RATE / 2) % 2;     /* slow blink */
        else if (ui.act[i] && t + 1 - ui.act[i] < UI_FLICK)
            on = !on;                       /* activity: inverted for a moment */
        if (on)
            m |= 1u << ui_stage_led[i];
    }
    if (ui.rec == 1)
        m |= 1u << UI_LED_REC;              /* armed (stopped, or waiting for the grid): lit */
    else if (ui.running) {                  /* lit on each beat for a share of it, by what REC does: */
        uint32_t in = (t - ui.beat_at) % ui.beat_len;   /* 85 % writing (a take, replace), 55 % */
        unsigned duty = ui.rec == 2 ? 85 : ui.rec == 3 ? 55 : 20;   /* dubbing, 20 % playing (the */
        if ((uint64_t)in * 100 < (uint64_t)ui.beat_len * duty)      /* user's scheme, 2026-11-27) */
            m |= 1u << UI_LED_REC;
    }
    if (ui.face == UI_SET_FACE)
        m |= 1u << UI_LED_TRACKS;
    if (ui.waits && t / (UI_RATE / 4) % 2)
        m |= 1u << UI_LED_OK;
    return m;
}

#endif
