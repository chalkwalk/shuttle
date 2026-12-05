/* Host test of msdk/ui.h: the panel's grammar (docs/ux/PLAN.md section 2) from controls.h events.
 * Every row of ui_grammar[] is played here: the test fails if a row's action was never seen. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: ui: " __VA_ARGS__); puts(""); exit(1); } } while (0)

/* controls.h's part */
enum { EV_KEY_DOWN = 1, EV_KEY_UP, EV_BTN_DOWN, EV_BTN_UP, EV_ENC };
enum {
    BTN_OSCILLATOR = 0, BTN_ARPSEQ = 1, BTN_MINUS = 2, BTN_MENU = 3,
    BTN_ENVELOPE = 4, BTN_PLUS = 6, BTN_DOWN = 7,
    BTN_FILTER = 8, BTN_SAVE = 10, BTN_UP = 11,
    BTN_EFFECTS = 12, BTN_TAP = 14, BTN_OK = 15,
};
enum { ENC_TYPE, ENC_1, ENC_2, ENC_3, ENC_4, NENC };
struct event { uint8_t type, id; int8_t delta; };

#include "ui.h"

#define TRACKS  UI_BTN_TRACKS
#define KEEP    UI_BTN_KEEP
#define NO      UI_BTN_NO
#define OK      UI_BTN_OK
#define REC     UI_BTN_REC
#define PLAY    UI_BTN_PLAY
#define S(n)    ui_stage_btn[n]             /* stage button n, 0-4 */
#define BK(j)   (8 * ((j) % 5) + 5 + (j) / 5)   /* black key j (0-14, from the lowest) */

static struct ui_action a;
static unsigned seen[UI_NACTIONS];
static int ev(uint8_t type, uint8_t id, int8_t delta)
{
    struct event e = { type, id, delta };
    int r = ui_event(&e, &a);
    if (r)
        seen[a.type]++;
    return r;
}
static int press(uint8_t b) { return ev(EV_BTN_DOWN, b, 0); }
static int release(uint8_t b) { return ev(EV_BTN_UP, b, 0); }
static int turn(uint8_t enc, int8_t d) { return ev(EV_ENC, enc, d); }
static int kdown(uint8_t k) { return ev(EV_KEY_DOWN, k, 0); }
static int kup(uint8_t k) { return ev(EV_KEY_UP, k, 0); }
static int tap(uint8_t b) { return press(b), release(b); }
static void wait(unsigned frames) { unsigned i; for (i = 0; i < frames; i += 64) ui_tick(64); }

int main(void)
{
    unsigned i, kw0;
    int w;
    for (kw0 = 0; kw0 < 40; kw0++)          /* the lowest white key */
        if (ui_key_semitone(kw0, &w) >= 0 && w == 0)
            break;

    /* SOUND (the face at start): a stage acts on its release, unless used while down */
    CHECK(ui.face == UI_SOUND_FACE, "starts on SOUND");
    CHECK(!press(S(2)), "a stage acted on its press");
    CHECK(release(S(2)) && a.type == UI_STAGE && a.stage == 2, "stage 3 tapped: %u %u", a.type, a.stage);
    ui.focus = 2;
    CHECK(tap(S(2)) && a.type == UI_STAGE && a.stage == 2, "again: the same action (the app pages on)");
    ui.focus = 1;
    CHECK(turn(ENC_3, 1) && a.type == UI_PARAM && a.stage == 1 && a.k == 2 && a.step == UI_SLOW, "encoder 3 on the focused stage");
    CHECK(turn(ENC_TYPE, -1) && a.type == UI_TYPE && a.stage == 1 && a.delta == -1, "TYPE: the focused stage's modules");
    press(S(3));
    CHECK(turn(ENC_1, 1) && a.type == UI_PARAM && a.stage == 3, "stage 4 held + 1: the peek");
    CHECK(!release(S(3)), "a stage used while held: no tap on its release");
    press(S(3));                            /* SELECT (2026-12-02): a held stage chooses its module, */
    CHECK(turn(ENC_TYPE, 1) && a.type == UI_HOLD_SELECT && a.stage == 3 && a.delta == 1, "stage 4 held + SELECT: its module");
    CHECK(turn(ENC_TYPE, -1) && a.type == UI_HOLD_SELECT && a.stage == 3 && a.delta == -1, "and back");
    CHECK(release(S(3)) && a.type == UI_HOLD_UP && a.stage == 3, "let go after SELECT: UI_HOLD_UP (%u)", a.type);
    press(S(3)), turn(ENC_1, 1);            /* letting go loads it; a peek's release stays nothing */
    CHECK(!release(S(3)), "a peek's release: an action");
    CHECK(!ui.stage_selected, "SELECT's mark left after the release");
    press(S(0));
    CHECK(press(OK) && a.type == UI_BYPASS && a.stage == 0, "stage 1 held + OK: bypass");
    release(OK);
    CHECK(!release(S(0)), "after its bypass: no tap");
    press(S(0));                            /* two stages: each its own tap */
    CHECK(!press(S(1)) && release(S(1)) && a.type == UI_STAGE && a.stage == 1, "a second stage: its tap");
    CHECK(release(S(0)) && a.type == UI_STAGE && a.stage == 0, "and the first: its tap");
    /* Keys are notes and nothing pairs a stage with a note (table 2.7): playing on while a stage
     * is pressed keeps its tap (the user, 2026-11-16: the stage did nothing with a key held) */
    kdown(kw0);
    CHECK(tap(S(2)) && a.type == UI_STAGE && a.stage == 2, "a key held: the stage still taps");
    press(S(1));
    CHECK(kdown(kw0 + 2) && a.type == UI_NOTE_ON, "a note while a stage is down: played");
    kup(kw0 + 2), kup(kw0);
    CHECK(release(S(1)) && a.type == UI_STAGE && a.stage == 1, "a note while a stage was down: still its tap");

    /* acceleration: detents 0.2 s apart are slow; 20 a second normal; 50 a second fast; a turn
     * back starts slow again */
    {
        unsigned st = 0;
        for (i = 0; i < 3; i++)
            wait(9600), turn(ENC_2, 1), st |= 1u << a.step;
        CHECK(st == 1u << UI_SLOW, "slow turn: steps %#x", st);
        for (i = 0; i < 4; i++)
            wait(2400), turn(ENC_2, 1);
        CHECK(a.step == UI_NORMAL, "20 a second: step %u", a.step);
        for (i = 0; i < 8; i++)
            wait(960), turn(ENC_2, 1);
        CHECK(a.step == UI_FAST, "50 a second: step %u", a.step);
        wait(960), turn(ENC_2, -1);
        CHECK(a.step == UI_SLOW, "turned back: step %u", a.step);
        wait(960), turn(ENC_3, 1);
        CHECK(a.step == UI_SLOW, "another encoder: step %u", a.step);
    }

    /* the keys are notes with nothing held, whatever the face (D2) */
    CHECK(kdown(kw0) && a.type == UI_NOTE_ON && a.k == UI_LOWEST, "the lowest white key: %u", a.k);
    CHECK(kup(kw0) && a.type == UI_NOTE_OFF && a.k == UI_LOWEST, "its note off");
    CHECK(kdown(BK(7)) && a.type == UI_NOTE_ON, "a black key: a note");
    kup(BK(7));
    CHECK(press(UI_BTN_UP) && a.type == UI_OCTAVE && ui.octave == 1 && !release(UI_BTN_UP), "UP: octave, on its press");
    CHECK(kdown(kw0) && a.k == UI_LOWEST + 12, "the octave moves the keys: %u", a.k);
    tap(UI_BTN_DOWN), tap(UI_BTN_DOWN);
    CHECK(ui.octave == -1, "DOWN twice: octave %d", ui.octave);
    CHECK(kup(kw0) && a.type == UI_NOTE_OFF && a.k == UI_LOWEST + 12, "the note off is the note that started");
    tap(UI_BTN_UP);

    /* OK: yes; with note keys held, keys + OK (free: OK when something is asked) */
    CHECK(press(OK) && a.type == UI_OK && !release(OK), "OK: yes, now, on its press");
    kdown(kw0);
    CHECK(press(OK) && a.type == UI_KEYS_OK, "a key held + OK: keys + OK");
    release(OK), kup(kw0);
    CHECK(press(OK) && a.type == UI_OK, "keys let go: OK again");
    release(OK);

    /* REC, PLAY, KEEP */
    CHECK(press(REC) && a.type == UI_REC && !a.aim && !release(REC), "REC: on the focused track");
    {
        uint32_t t0 = ui.now;
        CHECK(!press(PLAY), "PLAY acted on its press");
        wait(4800);
        CHECK(release(PLAY) && a.type == UI_PLAY && a.at == t0 && ui.now - t0 >= 4800,
              "PLAY: play / stop on its release, counted from its press (D24): at %u, pressed %u", a.at, t0);
    }
    press(PLAY);
    CHECK(turn(ENC_2, 1) && a.type == UI_TEMPO_TURN && a.delta == 1, "PLAY held + 2: the tempo");
    CHECK(!release(PLAY), "PLAY turned: no play on release");
    /* KEEP held 0.4 s alone and let go saves (the owner, 2026-12-04: on its release, so a black key
     * found late keeps a state, not the song; was at once, 2026-12-01); ui_save_ready says the 0.4 s
     * are reached (the screen's cue); a tap only says how */
    CHECK(!press(KEEP) && release(KEEP) && a.type == UI_SAVE_HINT, "KEEP tapped: the hint, not a save (%d)", a.type);
    press(KEEP), wait(UI_KEEP_HOLD - 640);
    CHECK(!ui_save_ready(), "KEEP held less than 0.4 s: ready to save");
    wait(1280);
    CHECK(ui_save_ready(), "KEEP held 0.4 s: not ready to save");
    wait(UI_RATE);
    CHECK(release(KEEP) && a.type == UI_SAVE && !ui_save_ready(), "KEEP held 0.4 s and let go: no save (%d)", a.type);
    press(KEEP), wait(UI_KEEP_HOLD + 640);
    CHECK(kdown(BK(7)) && a.type == UI_KEEP_STATE && !ui_save_ready(), "KEEP held long, a middle black: no state (%d)", a.type);
    kup(BK(7));
    CHECK(!release(KEEP), "KEEP held long + a black key, let go: saved too (%d)", a.type);
    ui.list_keys = 1;
    press(KEEP), wait(UI_KEEP_HOLD + 640);
    CHECK(release(KEEP) && a.type == UI_SAVE, "the song list: KEEP held and let go: no save");
    press(KEEP), wait(UI_KEEP_HOLD + 640), kdown(16), kup(16);
    CHECK(!release(KEEP), "the song list: KEEP + a white key, then let go: saved too");
    ui.list_keys = 0;
    /* KEEP with TRACKS held is a target's shift, not a save, however long it is held before the
     * key (the owner, 2026-12-04: TRACKS held, then KEEP, a scene: saved the song) */
    press(TRACKS), press(KEEP), wait(UI_KEEP_HOLD + 640);
    CHECK(!ui_save_ready(), "TRACKS held, KEEP held 0.4 s: ready to save");
    CHECK(kdown(BK(12)) && a.type == UI_KEEP_SCENE, "TRACKS held, KEEP + high black: no scene kept (%d)", a.type);
    kup(BK(12));
    CHECK(!release(KEEP), "TRACKS held, KEEP let go: acted (%d)", a.type);
    release(TRACKS);
    press(KEEP), press(TRACKS), wait(UI_KEEP_HOLD + 640);
    CHECK(!ui_save_ready(), "KEEP held, then TRACKS, 0.4 s: ready to save");
    CHECK(!release(TRACKS), "KEEP held, then TRACKS let go: a TRACKS tap (%d)", a.type);
    CHECK(!release(KEEP), "KEEP held, then TRACKS: let go, acted (%d)", a.type);
    press(TRACKS), press(KEEP);
    CHECK(!release(KEEP) && !release(TRACKS), "TRACKS held, KEEP tapped, both let go: acted (%d)", a.type);
    press(KEEP);
    CHECK(press(REC) && a.type == UI_KEEP_LAST, "KEEP + REC: keep the last bars");
    release(REC);
    CHECK(press(OK) && a.type == UI_KEEP_CUR, "KEEP + OK: update the current scene");
    release(OK);
    CHECK(kdown(BK(6)) && a.type == UI_KEEP_STATE && a.k == 1, "KEEP + middle black 2: keep state 2");
    CHECK(!kup(BK(6)), "a target's release: no note off");
    CHECK(kdown(BK(12)) && a.type == UI_KEEP_SCENE && a.k == 2, "KEEP + high black 3: keep scene 3");
    kup(BK(12));
    CHECK(kdown(BK(3)) && a.type == UI_BOUNCE && a.k == 3, "KEEP + low black 4: track 4 as audio");
    kup(BK(3));
    CHECK(kdown(kw0) && a.type == UI_LIST_ADD && a.k == 0, "KEEP + white: into that list, on any page (the user, 2026-11-27)");
    CHECK(!kup(kw0), "KEEP + white's release: no note off");
    CHECK(!release(KEEP), "KEEP used: no save on release");

    press(NO);
    CHECK(press(REC) && a.type == UI_REC_MODE, "NO + REC: replace or dub");
    release(REC);
    CHECK(release(NO) && a.type == UI_WIPE && a.delta == 0, "NO used by REC: no call_off on release");
    press(NO);
    CHECK(press(KEEP) && a.type == UI_UNKEEP, "NO + KEEP: throw away");
    CHECK(!release(KEEP), "KEEP after NO: no save on release");
    CHECK(release(NO) && a.type == UI_WIPE && a.delta == 0, "NO used by KEEP: no call_off on release");

    /* tap tempo: PLAY held + REC, taps 0.5 s apart from 100 BPM to 120 */
    ui_set_bpm(100);
    wait(96000);
    press(PLAY);
    {
        unsigned tempo = 0;
        for (i = 0; i < 6; i++) {
            if (press(REC) && a.type == UI_TEMPO)
                tempo++;
            release(REC), wait(24000);
        }
        CHECK(tempo == 5 && ui_bpm10() > 1190 && ui_bpm10() < 1210, "tap: %u tempos, %u BPM x10", tempo, ui_bpm10());
    }
    {                                       /* jittered taps average; too slow or fast restarts */
        static const unsigned gap[6] = { 30000, 24500, 23500, 24500, 23500, 24000 };
        ui_set_bpm(100), wait(96000);
        for (i = 0; i < 6; i++)
            press(REC), release(REC), wait(gap[i]);
        CHECK(ui_bpm10() > 1195 && ui_bpm10() < 1205, "jittered taps: %u BPM x10", ui_bpm10());
        press(REC), release(REC), wait(9600);   /* 0.2 s: too fast, a first tap */
        CHECK(!(press(REC), release(REC)), "a 300 BPM tap set the tempo");
        wait(80000);                        /* 1.7 s: too slow, a first tap again */
        CHECK(!(press(REC), release(REC)) && ui_bpm10() > 1195 && ui_bpm10() < 1205, "a 35 BPM tap set the tempo");
        wait(60000);
        CHECK(press(REC) && a.type == UI_TEMPO && ui_bpm10() >= 475 && ui_bpm10() <= 485, "1.25 s: %u BPM x10", ui_bpm10());
        release(REC);
    }
    CHECK(!release(PLAY), "PLAY used for the tempo: no play");

    /* NO: tapped, all off; held, a wipe while recording; + a key, that note out; + OK, panic */
    CHECK(press(NO) && a.type == UI_WIPE && a.delta == 1, "NO down: the wipe begins (the app: if recording)");
    CHECK(release(NO) && a.type == UI_NO && a.at == ui.now, "NO tapped alone: call off all (the app restores the wipe since `at`)");
    press(NO);
    CHECK(kdown(kw0) && a.type == UI_NOTE_OUT && a.k == UI_LOWEST, "NO held + a key: that note out");
    CHECK(!kup(kw0), "and no note off (no note started)");
    CHECK(release(NO) && a.type == UI_WIPE && !a.delta, "NO used: its release ends the wipe, no call-off");
    press(NO);
    CHECK(press(OK) && a.type == UI_PANIC, "NO held + OK: panic");
    release(OK);
    CHECK(release(NO) && a.type == UI_WIPE, "after the panic: no call-off");

    /* TRACKS: one tap on SOUND only says to tap twice (a stray tap changes nothing); a double tap
     * latches the SET face (its LED). Latched is TRACKS held without holding it: the buttons pick
     * tracks, the black keys are the grid, the encoders levels (A4, the owner 2026-12-01) */
    wait(UI_DOUBLE + 4800);
    CHECK(!press(TRACKS) && release(TRACKS) && a.type == UI_FACE_HINT && ui.face == UI_SOUND_FACE, "TRACKS tapped once: a hint, SOUND stays");
    wait(4800);
    CHECK(tap(TRACKS) && a.type == UI_FACE && ui.face == UI_SET_FACE, "TRACKS twice quickly: SET latched");
    CHECK(ui_leds() >> UI_LED_TRACKS & 1, "SET: TRACKS's LED lit");
    CHECK(!press(S(2)) && release(S(2)) && a.type == UI_FOCUS && a.k == 2, "SET: button 3 tapped picks track 3 (no mute)");
    CHECK(kdown(BK(2)) && a.type == UI_MUTE && a.stage == 2 && !a.delta, "SET latched: low black 3, track 3's mute");
    CHECK(!kup(BK(2)), "a grid key let go: no note off");
    wait(4800);
    CHECK(kdown(BK(2)) && a.type == UI_MUTE && a.delta == 1, "twice quickly: now");
    kup(BK(2)), wait(UI_DOUBLE + 4800);
    CHECK(kdown(BK(2)) && a.type == UI_MUTE && !a.delta, "a first tap again");
    kup(BK(2)), wait(UI_DOUBLE + 4800);
    CHECK(kdown(BK(2)) && a.type == UI_MUTE && !a.delta, "a slow second tap: only a tap, not now");
    kup(BK(2));
    CHECK(kdown(BK(7)) && a.type == UI_STATE && a.k == 2, "SET latched: middle black 3, state 3");
    kup(BK(7));
    CHECK(!kdown(BK(13)) && kup(BK(13)) && a.type == UI_SCENE && a.k == 3, "SET latched: high black 4, scene 4");
    CHECK(turn(ENC_TYPE, 1) && a.type == UI_LEVEL && a.k == 0, "SET: TYPE, under button 1, track 1's level");
    CHECK(turn(ENC_1, 1) && a.type == UI_LEVEL && a.k == 1, "SET: encoder 1, under button 2, track 2's");
    CHECK(turn(ENC_4, 1) && a.type == UI_LEVEL && a.k == 4, "SET: encoder 4, under button 5, track 5's");
    press(S(1));
    CHECK(turn(ENC_2, 1) && a.type == UI_SOUND && a.stage == 1 && a.k == 1, "track 2 held + 2: its sound");
    CHECK(!turn(ENC_TYPE, 1), "track 2 held + TYPE: nothing");
    CHECK(press(OK) && a.type == UI_SOLO && a.stage == 1, "track 2 held + OK: solo");
    release(OK);
    CHECK(press(REC) && a.type == UI_REC && a.aim == 2, "track 2 held + REC: record there");
    release(REC);
    ui.play_used = 0;                       /* (as after a plain PLAY: Shuttle's case) */
    CHECK(press(PLAY) && a.type == UI_RELAUNCH && a.stage == 1, "track 2 held + PLAY: relaunch");
    CHECK(!release(PLAY), "a relaunch: PLAY's release no play / stop");
    CHECK(!release(S(1)), "a track used: no mute on its release");
    press(NO);
    CHECK(press(S(3)) && a.type == UI_UNQUEUE && a.stage == 0 && a.k == 3, "NO held + track 4: its waiting mute off");
    CHECK(!release(S(3)), "and no focus on its release");
    CHECK(kdown(BK(3)) && a.type == UI_UNQUEUE && a.stage == 0 && a.k == 3, "NO held + low black 4: the same");
    kup(BK(3));
    release(NO);
    ui.track_leds = 0x5;
    CHECK((ui_leds() & 0x1F) == 0x5, "SET: the stage LEDs are the tracks: %x", ui_leds() & 0x1F);
    CHECK(kdown(kw0) && a.type == UI_NOTE_ON, "SET latched: the white keys are still notes");
    kup(kw0);

    /* TRACKS held: the SET face while held (latched: the same), and the black keys targets */
    press(TRACKS);
    CHECK(!press(S(4)), "SET + TRACKS held + button 5: nothing yet (held: its sound, a solo, a relaunch)");
    CHECK(release(S(4)) && a.type == UI_FOCUS && a.k == 4, "and its tap's release: track 5 picked (either face), no mute");
    CHECK(kdown(BK(1)) && a.type == UI_MUTE && a.stage == 1 && !a.delta, "TRACKS + low black 2: track 2's mute");
    CHECK(!kup(BK(1)), "a track key let go: no note off");
    wait(4800);
    CHECK(kdown(BK(1)) && a.type == UI_MUTE && a.delta == 1, "twice quickly: the mute now");
    kup(BK(1));
    CHECK(kdown(BK(6)) && a.type == UI_STATE && a.k == 1 && !a.delta, "TRACKS + middle black 2: state 2");
    kup(BK(6)), wait(4800);
    CHECK(kdown(BK(6)) && a.type == UI_STATE && a.delta == 1, "twice quickly: now");
    kup(BK(6));
    CHECK(!kdown(BK(11)), "a scene acts on its release");
    CHECK(kup(BK(11)) && a.type == UI_SCENE && a.k == 1, "TRACKS + high black 2 let go: scene 2");
    wait(4800);
    CHECK(!kdown(BK(11)) && kup(BK(11)) && a.type == UI_SCENE && a.delta == 1, "scene 2 twice quickly: now");
    kdown(BK(12));
    CHECK(turn(ENC_3, 1) && a.type == UI_MORPH && a.k == 2, "high black 3 held + 3: morph toward scene 3");
    CHECK(kup(BK(12)) && a.type == UI_MORPH_UP && a.k == 2, "let go after a turn: no launch");
    CHECK(kdown(kw0) && a.type == UI_NOTE_ON, "TRACKS held: the white keys stay notes");
    kup(kw0);
    CHECK(press(OK) && a.type == UI_SET, "TRACKS held + OK: the set, in or out (B1)");
    release(OK);
    CHECK(press(UI_BTN_PLAY) && a.type == UI_DECK_VIEW, "TRACKS held + PLAY: the background view");
    release(UI_BTN_PLAY);
    CHECK(press(UI_BTN_UP) && a.type == UI_TRANSPOSE && ui.transpose == 1, "TRACKS + UP: transpose");
    release(UI_BTN_UP);
    /* TRACKS and NO, in either order (D23): BACK when let go with nothing else; + a target: off */
    CHECK(!press(NO), "TRACKS, then NO: no wipe, nothing yet");
    CHECK(release(NO) && a.type == UI_BACK, "TRACKS + NO let go: BACK");
    CHECK(!release(TRACKS) && ui.face == UI_SET_FACE, "TRACKS after BACK: the face stays");
    CHECK(press(NO) && a.type == UI_WIPE && a.delta == 1, "NO down: the wipe begins");
    CHECK(press(TRACKS) && a.type == UI_WIPE && a.delta == -1, "NO, then TRACKS: the wipe undone");
    CHECK(release(TRACKS) && a.type == UI_BACK, "NO + TRACKS, TRACKS let go first: BACK");
    CHECK(!release(NO) && ui.face == UI_SET_FACE, "and NO's release: nothing");
    press(NO), press(TRACKS);               /* NO first: a waiting state off, no BACK */
    CHECK(kdown(BK(7)) && a.type == UI_UNQUEUE && a.stage == 1 && a.k == 2, "NO + TRACKS + middle black 3: that state off");
    kup(BK(7));
    CHECK(!release(TRACKS) && !release(NO), "after an unqueue: no BACK");
    press(TRACKS), press(NO);               /* TRACKS first: the same */
    CHECK(kdown(BK(12)) && a.type == UI_UNQUEUE && a.stage == 2 && a.k == 2, "TRACKS + NO + high black 3: that scene off");
    kup(BK(12));
    CHECK(!release(NO) && !release(TRACKS) && ui.face == UI_SET_FACE, "after an unqueue: no BACK, the face stays");
    CHECK(tap(TRACKS) && a.type == UI_FACE && ui.face == UI_SOUND_FACE, "latched, TRACKS tapped once: SOUND");
    CHECK(tap(TRACKS) && a.type == UI_FACE_HINT && ui.face == UI_SOUND_FACE, "and a quick tap after it: only the hint (no latch)");
    CHECK(!(ui_leds() >> UI_LED_TRACKS & 1), "SOUND: TRACKS's LED off");

    /* SOUND + TRACKS held: the buttons pick tracks too (a stray press only moves the focus, no mute);
     * one held + another: a key group */
    press(TRACKS);
    CHECK(!press(S(1)) && release(S(1)) && a.type == UI_FOCUS && a.k == 1, "TRACKS held + a tap on button 2: focus track 2");
    CHECK(!press(S(1)) && release(S(1)) && a.type == UI_HALF && a.k == 1, "and tapped again quickly: half select (2026-12-01)");
    wait(UI_RATE);
    CHECK(!press(S(1)), "button 2 held");
    CHECK(press(S(0)) && a.type == UI_GROUP && a.stage == 1 && a.k == 0 && a.delta == 1, "button 2 held + button 1: a group");
    CHECK(!release(S(0)) && !release(S(1)), "the buttons let go: no mute, no stage, no focus");
    CHECK(!press(S(3)), "button 4 held");
    CHECK(turn(ENC_2, 1) && a.type == UI_SOUND && a.stage == 3, "track 4 held + 2: its sound, as on SET");
    CHECK(!release(S(3)), "and no focus, no mute on its release");
    CHECK(!press(S(2)) && press(OK) && a.type == UI_SOLO && a.stage == 2, "track 3 held + OK: solo");
    CHECK(!release(S(2)), "no focus after the solo");
    CHECK(!release(TRACKS) && ui.face == UI_SOUND_FACE, "TRACKS let go after a pick: the face stays");

    /* the LEDs: stages (focus, bypass, activity), REC's (beat, armed, writing), OK's (waits) */
    ui.focus = 0, ui.bypass = 0;
    CHECK((ui_leds() & 0x1F) == 1, "focus LED %x", ui_leds() & 0x1F);
    ui_activity(0), ui_activity(1);
    CHECK((ui_leds() & 3) == 2, "activity inverts: %x", ui_leds() & 3);
    wait(48000 / 10);
    CHECK((ui_leds() & 3) == 1, "activity over: %x", ui_leds() & 3);
    ui.running = 1, ui.rec = 0;
    ui_set_bpm(120), ui.beat_at = ui.now, ui.beat_count = 0;
    {
        /* the user's scheme (2026-11-27): lit on each beat for a share of it, by the state: 20 %
         * playing, 55 % dubbing, 85 % recording or replacing; armed: lit (stopped or playing) */
        unsigned on = 0, armed = 0, rec = 0, dub = 0, waits = 0;
        for (i = 0; i < 24000; i += 64, ui_tick(64))
            on += ui_leds() >> UI_LED_REC & 1;
        CHECK(on > 65 && on < 85, "REC's LED playing, 20 %% of the beat: on %u of 375 blocks", on);
        ui.rec = 1;
        for (i = 0; i < 24000; i += 64, ui_tick(64))
            armed += ui_leds() >> UI_LED_REC & 1;
        CHECK(armed == 375, "REC's LED armed, lit: on %u of 375", armed);
        ui.rec = 3;
        for (i = 0; i < 24000; i += 64, ui_tick(64))
            dub += ui_leds() >> UI_LED_REC & 1;
        CHECK(dub > 195 && dub < 218, "REC's LED dubbing, 55 %%: %u of 375", dub);
        ui.rec = 2;
        for (i = 0; i < 24000; i += 64, ui_tick(64))
            rec += ui_leds() >> UI_LED_REC & 1;
        CHECK(rec > 308 && rec < 330, "REC's LED writing, 85 %%: %u of 375", rec);
        ui.running = 0, ui.rec = 1;
        CHECK(ui_leds() >> UI_LED_REC & 1, "REC's LED armed, stopped: lit");
        ui.rec = 0;
        CHECK(!(ui_leds() >> UI_LED_REC & 1), "REC's LED stopped, idle: dark");
        ui.running = 1;
        ui.rec = 0, ui.waits = 1;
        for (i = 0; i < 24000; i += 64, ui_tick(64))
            waits += ui_leds() >> UI_LED_OK & 1;
        CHECK(waits > 120 && waits < 255, "OK's LED, something waits: on %u of 375", waits);
        ui.waits = 0;
        CHECK(!(ui_leds() >> UI_LED_OK & 1), "OK's LED: nothing waits, off");
    }

    /* The song lists (the user, 2026-11-27): on the song list only, the white keys are the 22 lists */
    {
        unsigned kw[22], n = 0, k;
        for (k = 0; k < 40; k++)            /* (key ids run by the scan, not by the keyboard) */
            if (ui_key_semitone(k, &w) >= 0 && w >= 0 && w < 22)
                kw[w] = k, n++;
        CHECK(n == 22, "22 white keys: %u", n);
        ui.face = UI_SOUND_FACE;
        press(KEEP);                        /* off the song list: KEEP + a white key is a note */
        CHECK(kdown(kw[2]) && a.type == UI_LIST_ADD && a.k == 2, "off the list: KEEP + white the list too (the user, 2026-11-27)");
        CHECK(!kup(kw[2]), "and its release nothing");
        CHECK(turn(ENC_TYPE, 1) && a.type == UI_TYPE, "off the list: KEEP + TYPE as TYPE");
        release(KEEP);
        ui.list_keys = 1;
        press(KEEP);
        CHECK(kdown(kw[2]) && a.type == UI_LIST_ADD && a.k == 2, "KEEP + white 3: list C");
        CHECK(!kup(kw[2]), "its release: no note");
        CHECK(kdown(kw[21]) && a.type == UI_LIST_ADD && a.k == 21, "KEEP + the highest white: list V");
        kup(kw[21]);
        CHECK(turn(ENC_TYPE, -1) && a.type == UI_LIST_MOVE && a.delta == -1, "KEEP + TYPE: the song moves");
        CHECK(!release(KEEP), "KEEP used: no save on its release");
        press(NO);
        CHECK(kdown(kw[0]) && a.type == UI_LIST_DROP && a.k == 0, "NO + white 1: out of A");
        CHECK(!kup(kw[0]), "its release: nothing");
        release(NO);
        CHECK(a.type != UI_NO, "NO used: no tap");
        press(TRACKS);
        CHECK(kdown(kw[4]) && a.type == UI_LIST_SHOW && a.k == 4, "TRACKS + white 5: list E shown");
        kup(kw[4]);
        CHECK(!release(TRACKS) || a.type != UI_FACE, "TRACKS used: no face flip");
        CHECK(ui.face == UI_SOUND_FACE, "the face kept");
        CHECK(kdown(kw[3]) && a.type == UI_NOTE_ON, "on the list, nothing held: a note");
        kup(kw[3]);
        ui.list_keys = 0;
    }

    /* the table and the decoder agree: every row's action was seen; every action has a row */
    for (i = 0; i < UI_NGRAMMAR; i++) {
        const struct ui_rule *r = &ui_grammar[i];
        CHECK(r->control[0] && r->form[0] && r->meaning[0] && r->where[0], "ui_grammar row %u: a field empty", i);
        CHECK(seen[r->action], "ui_grammar row %u (%s, %s: %s): its action %u never played", i, r->control, r->form,
              r->meaning, r->action);
    }
    for (i = UI_NONE + 1; i < UI_NACTIONS; i++) {
        unsigned j, has = i == UI_NOTE_OFF || i == UI_MORPH_UP;     /* (the ends of a row's gesture) */
        for (j = 0; j < UI_NGRAMMAR; j++)
            has |= ui_grammar[j].action == i;
        CHECK(has, "action %u has no row in ui_grammar", i);
    }
    printf("PASS: ui: the grammar of docs/ux/PLAN.md (%u rows, every one played): two faces and TRACKS, the keys "
           "notes unless a shift is held, targets on the black keys, KEEP, OK and NO, REC, PLAY and tap tempo, "
           "the double tap as now only, octave and transpose, encoder speed, the three LEDs\n", (unsigned)UI_NGRAMMAR);
    return 0;
}
