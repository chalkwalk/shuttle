/* Host test of Shuttle itself (app/main.c, unchanged) on tools/hostrack: booted
 * from a FAT image holding the modules' .MOD files, driven through its panel and MIDI a
 * block at a time, checked by its state, its lab text and its output.
 *   shuttle_test DISK.img */
#define main shuttle_main
#include "main.c"
#undef main
#undef snprintf
#include "hostrack.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: shuttle: " __VA_ARGS__); puts(""); exit(1); } } while (0)
/* a mute as the stage button's live layer would leave it, the scene's layer off (the mutes are two
 * layers: main.c, struct track) */
static void tmute(unsigned t, unsigned on) { tracks[t].live_mute = (uint8_t)on, tracks[t].scene_mute = 0, mute_apply(t); }

static const uint8_t stage_btn[5] = { BTN_OSCILLATOR, BTN_ENVELOPE, BTN_FILTER, BTN_EFFECTS, BTN_ARPSEQ };
/* The panel by the grammar's names (msdk/ui.h, docs/ux/PLAN.md 2.1) */
#define B_UP        UI_BTN_UP
#define B_DOWN      UI_BTN_DOWN
#define B_KEEP      UI_BTN_KEEP
#define B_TRACKS    UI_BTN_TRACKS
#define B_NO        UI_BTN_NO
#define B_OK        UI_BTN_OK
#define B_REC       UI_BTN_REC
#define B_PLAY      UI_BTN_PLAY
#define BLACK(j)    (8 * ((j) % 5) + 5 + (j) / 5)   /* black key j (0-14, from the lowest) */
static void with(uint8_t held, uint8_t b) { hr_down(held), hr_press(b), hr_up(held); }
static void with_key(uint8_t held, unsigned j) { hr_down(held), hr_key_down(BLACK(j)), hr_key_up(BLACK(j)), hr_up(held); }
static void face(unsigned f)                /* the SOUND or the SET face, latched (SET: TRACKS twice) */
{
    if (ui.face != f && f == UI_SET_FACE)
        hr_press(B_TRACKS);
    if (ui.face != f)
        hr_press(B_TRACKS);
}
static void play_stop(void) { hr_press(B_PLAY); }
static void tap_black(unsigned j) { hr_key_down(BLACK(j)), hr_key_up(BLACK(j)); }
static void pick(unsigned k) { hr_down(B_TRACKS), hr_down(stage_btn[k]), hr_up(stage_btn[k]), hr_up(B_TRACKS); }   /* TRACKS + button k */
static void set_go(void) { if (!set_focus) with(B_TRACKS, B_OK); }   /* the set: TRACKS + OK (B1) */
static void set_back(void) { if (set_focus) with(B_TRACKS, B_OK); }
static int cut_wait(unsigned n, unsigned max);
static void song_new(void)                  /* the set, SONG, TYPE to "a new song", OK; back */
{
    unsigned k;
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    while (empty_asked < 0)
        hr_turn(ENC_TYPE, -1);
    k = (unsigned)empty_asked;
    hr_press(B_OK);
    if (new_sure)                           /* (unsaved changes: asked once more) */
        hr_press(B_OK);
    if (song_due == k)                      /* playing on the grid: a cut to it (the review B11) */
        cut_wait(k, 6000);
    set_back();
}
static void song_load(unsigned n)           /* the set, SONG, TYPE to So n, OK; back */
{
    unsigned i;
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    for (i = 0; i < 200 && (patch_shown != n || empty_asked >= 0); i++)
        hr_turn(ENC_TYPE, 1), hr_run(40);   /* (slowly: fast, five songs a detent) */
    hr_press(B_OK), set_back();
}
/* A module's set_param, watched: what reached it, not what Shuttle meant to send. */
static struct mod_desc spy_d;
static void (*spy_real)(void *, unsigned, float);
static unsigned spy_i;
static float spy_v;
static void spy_set(void *m, unsigned i, float v)
{
    if (i == spy_i)
        spy_v = v;
    spy_real(m, i, v);
}
static void spy_on(struct slot *sl, unsigned i)
{
    spy_d = *sl->desc, spy_real = spy_d.set_param, spy_d.set_param = spy_set, spy_i = i, spy_v = -12345;
    sl->desc = &spy_d;
}

/* (by the old numbers of the slots: 1 VOICE, 2 the insert, 3 send A) */
static void stage(unsigned s)               /* (the old numbers; 3, the sends: the set's SEND A) */
{
    if (s == 3) {
        set_go(), hr_press(stage_btn[1]);
        return;
    }
    set_back();
    hr_press(stage_btn[s == 1 ? 2 : s == 2 ? 3 : s]);
}
/* Black key k (0-14) with KEEP held, or TRACKS held: 1-5 tracks, 6-10 states, 11-15 scenes. */
static unsigned sk_kb[15];
static void sk_init(void)
{
    unsigned k;
    for (k = 0; k < 15; k++)
        sk_kb[k] = 8 * (k % 5) + 5 + k / 5;
}
/* What these tests change, put back after: every track's states, state, marks and values, the
 * set's scenes. */
static struct { struct scene_set sc[NTRACKS][NSCENES]; unsigned st[NTRACKS], dev[NTRACKS];
                float v[NTRACKS][NSLOTS][MAX_VALUES]; uint8_t sets[sizeof sets]; int on; } sk_was;
static void sk_save(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++) {
        memcpy(sk_was.sc[t], tracks[t].scenes_, sizeof sk_was.sc[t]);
        sk_was.st[t] = tracks[t].scene_, sk_was.dev[t] = tracks[t].deviated;
        for (unsigned s = 0; s < NSLOTS; s++)
            memcpy(sk_was.v[t][s], tracks[t].slots_[s].value, sizeof sk_was.v[t][s]);
    }
    memcpy(sk_was.sets, sets, sizeof sets), sk_was.on = set_on;
}
static void sk_restore(void)
{
    unsigned t, s, i;
    for (t = 0; t < NTRACKS; t++) {
        track_use(t);
        memcpy(tracks[t].scenes_, sk_was.sc[t], sizeof sk_was.sc[t]);
        tracks[t].scene_ = sk_was.st[t], tracks[t].deviated = sk_was.dev[t], tracks[t].changed = 0;
        for (s = 0; s < NSLOTS; s++)
            for (i = 0; slots[s].mem && i < slots[s].nvalues; i++)
                if (slots[s].value[i] != sk_was.v[t][s][i])
                    slot_set(s, i, sk_was.v[t][s][i]);
    }
    track_use(focus_track);
    memcpy(sets, sk_was.sets, sizeof sets), set_on = sk_was.on;
    hr_run(5);
}
/* No states kept and no scenes: every track on its first state. */
static void sk_clear(void)
{
    unsigned t, j;
    for (t = 0; t < NTRACKS; t++) {
        for (j = 0; j < NSCENES; j++)
            tracks[t].scenes_[j].used = 0;
        tracks[t].scene_ = 0, tracks[t].changed = 0, tracks[t].deviated = 0;
    }
    memset(sets, 0, sizeof sets), set_on = -1;
}
/* KEEP held 0.4 s alone and let go: the save (a tap only says so: the owner, 2026-12-01) */
static void hr_keep(void) { hr_down(B_KEEP), hr_run(UI_KEEP_HOLD / 48 + 20), hr_up(B_KEEP); }
static void sk_keep(unsigned k) { hr_down(B_KEEP), hr_key_down(sk_kb[k]), hr_key_up(sk_kb[k]), hr_up(B_KEEP), hr_run(5); }
static void sk_launch(unsigned k) { hr_down(B_TRACKS), hr_key_down(sk_kb[k]), hr_key_up(sk_kb[k]), hr_up(B_TRACKS), hr_run(5); }

static void scene_steps(int d) { scene_step(d); hr_block(); hr_block(); }
/* MIX's parameter x: its page shown (MIX's or Setup's), the encoder it is under */
static unsigned mix_goto(unsigned x)
{
    unsigned i;
    for (i = 0; i < sizeof mix_map; i++)
        if (mix_map[i] == x) {
            set_paged_show(0), mix_page = i / 4;
            return i % 4;
        }
    for (i = 0; i < sizeof set_map; i++)
        if (set_map[i] == x) {
            set_paged_show(1), set_page = i / 4;
            return i % 4;
        }
    for (i = 0; i < sizeof track_list; i++) /* a list's line (PLAN 4.3): its page, the line on it */
        if (track_list[i] == x) {
            set_paged_show(0), mix_page = 1, list_pos[0] = i;
            return 0;
        }
    for (i = 0; i < sizeof set_list; i++)
        if (set_list[i] == x) {
            set_paged_show(1), set_page = SET_PAGES - 1, list_pos[1] = i;
            return 0;
        }
    printf("FAIL: shuttle: MIX %s on no page\n", mix_params[x].name);
    exit(1);
}
static void ui_set_local(unsigned v)        /* as the knob does it: the change has effects */
{
    unsigned was = mix_page, k = mix_goto(X_LOCAL);
    while ((unsigned)(mix[X_LOCAL] + 0.5f) != v)
        turn(S_MIX, k, (unsigned)(mix[X_LOCAL] + 0.5f) < v ? 1 : -1, UI_NORMAL);
    set_paged_show(0), mix_page = was;
}

/* hold's set in the SOURCE of the track in hand (its 16 hidden params after freeze, pass, restart) */
static unsigned hold_note(unsigned k)
{
    const struct slot *h = &slots[S_MIDI];
    unsigned v;
    if (!h->mem || strcmp(h->desc->name, "hold") || 3 + k >= h->nvalues)
        return 128;
    v = (unsigned)(h->value[3 + k] + 0.5f);
    return v ? v >> 7 : 128;
}
static unsigned hold_count(void)
{
    unsigned k, c = 0;
    for (k = 0; k < 16; k++)
        c += hold_note(k) < 128;
    return c;
}
static int hold_has(unsigned n)
{
    unsigned k;
    for (k = 0; k < 16; k++)
        if (hold_note(k) == n)
            return 1;
    return 0;
}
static unsigned hold_first(void)
{
    unsigned n;
    for (n = 0; n < 128 && !hold_has(n); n++)
        ;
    return n;
}
static unsigned keys_down(void)
{
    unsigned n, c = 0;
    for (n = 0; n < 128; n++)
        c += trk->key_on_[n] != 0;
    return c;
}
static unsigned held_sounding(void)
{
    unsigned n, c = 0;
    for (n = 0; n < 128; n++)
        c += sounding[n] != 0;
    return c;
}
/* ms of blocks; the quietest 10 ms's RMS (a gap in the sound shows as ~0) */
static float min_block_rms(unsigned ms)
{
    unsigned b, nb = ms / 10 + 1;
    float lo = 1e9f;
    for (b = 0; b < nb; b++) {
        hr_run(10);
        if (hr_rms < lo)
            lo = hr_rms;
    }
    return lo;
}
/* the output's pitch: upward zero crossings of left + right over ms, as Hz */
static float out_hz(unsigned ms)
{
    unsigned b, i, up = 0, nb = ms * 48 / BLOCK_FRAMES;
    float last = 0;
    for (b = 0; b < nb; b++) {
        hr_block();
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float x = (float)hr_out_block[2 * i] + (float)hr_out_block[2 * i + 1];
            up += last < 0 && x >= 0;
            last = x;
        }
    }
    return up * 1000.0f / (nb * BLOCK_FRAMES / 48.0f);
}
/* the output's level at f Hz (Goertzel, left + right) over ms */
static float out_at(float f, unsigned ms)
{
    unsigned b, i, nb = ms * 48 / BLOCK_FRAMES;
    float w = 2.0f * cosf(6.2831853f * f / 48000.0f), s1 = 0, s2 = 0;
    for (b = 0; b < nb; b++) {
        hr_block();
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float x = ((float)hr_out_block[2 * i] + (float)hr_out_block[2 * i + 1]) / 4294967296.0f, s0 = x + w * s1 - s2;
            s2 = s1, s1 = s0;
        }
    }
    return sqrtf(s1 * s1 + s2 * s2 - w * s1 * s2) / (nb * BLOCK_FRAMES);
}
/* TYPE +d then OK on the focused stage; the slot's module name after */
/* The focused stage's button (the set's sends: SEND A's and B's) */
static uint8_t focus_btn(void) { return stage_btn[set_focus ? set_stage : ui.focus < 5 ? ui.focus : 0]; }
/* The focused stage's module d on (SELECT, D34: the stage held + SELECT, OK while held loads) */
static const char *choose(int d)
{
    int s = stage_slot(ui.focus);
    uint8_t b = focus_btn();
    hr_down(b), hr_turn(ENC_TYPE, d), hr_press(B_OK), hr_up(b);
    hr_run(40);                     /* (a hand's pace: turned fast, the lists move five a detent) */
    s = stage_slot(ui.focus);
    return slots[s].mem ? slots[s].desc->name : "-";
}


/* Work in hand: the title says so, a stop keeps it in its own file, a new start offers it, and
 * no song is written over. The limiter: nothing past its ceiling, nothing touched below it. */
static void stage_safety(void)
{
    FILINFO fi;
    unsigned k;
    float was;
    CHECK(!song_dirty, "safety: a song just started counts as changed");
    hr_down(BTN_ENVELOPE), hr_up(BTN_ENVELOPE);      /* a look at a stage, a mute: no edit */
    tmute(1, 1), tmute(1, 0), hr_run(50);
    CHECK(!song_dirty, "safety: looking and muting count as an edit");
    ui.focus = ST_VOICE;
    was = slots[S_ENGINE].value[0];
    hr_turn(ENC_1, 3), hr_run(20);
    CHECK(song_dirty, "safety: a turned knob is not an edit");
    hr_run(600);
    CHECK(strchr(con_want[0], '*'), "safety: no mark on the lab line: %s", con_want[0]);
    {   /* Kept while playing, within seconds, with no silence and no file write: RECOVER.CFG's
         * records (rec_step), the older one written each time */
        static char got[REC_HALF];
        unsigned sil = hr_silences, wr = hr_disk_writes;
        char want[40];
        CHECK(rec_addr[0] && rec_addr[1], "safety: no records: %x %x", rec_addr[0], rec_addr[1]);
        CHECK(rec_read(got, sizeof got) <= 0, "safety: unsaved work before any");
        if (!ui.running)
            play_stop(), hr_run(50);
        hr_run(7000);
        CHECK(ui.running && rec_read(got, sizeof got) > 0 && rec_writes, "safety: not kept while playing (%u written)", rec_writes);
        snprintf(want, sizeof want, "1 %s %g", slots[S_ENGINE].desc->name, slots[S_ENGINE].value[0]);
        CHECK(strstr(got, want) != 0, "safety: the record isn't the edit: %s", want);
        CHECK(hr_silences == sil && hr_disk_writes == wr, "safety: keeping stopped the sound (%u) or wrote files (%u)",
              hr_silences - sil, hr_disk_writes - wr);
        {                                   /* MIX's send: the song's, not a Shuttle setting written
                                             * with a silence 2 s after (dropouts, 2026-11-08) */
            unsigned f = ui.focus, pg = mix_page;
            float sd = trk->send;
            ui.focus = S_MIX, mix_page = 0;
            hr_turn(ENC_2, 5), hr_run(3000);
            CHECK(trk->send != sd && hr_silences == sil && hr_disk_writes == wr && !settings_due,
                  "safety: MIX send A turned: send %g, a silence (%u), files (%u)", trk->send, hr_silences - sil,
                  hr_disk_writes - wr);
            trk->send = sd, ui.focus = f, mix_page = pg;
        }
        {                                   /* a Shuttle setting while playing: in place, no gap */
            static char got[SET_SIZE + 1];
            FIL f;
            UINT n = 0;
            float h = mix[X_SPREAD];
            char want[24];
            CHECK(set_blk != 0, "settings: SET.CFG's block not found");
            mix[X_SPREAD] = h > 0.5f ? 0 : 1, settings_due = ui.now + 1;
            hr_run(1000);
            CHECK(!settings_due && !set_busy && hr_silences == sil && hr_disk_writes == wr,
                  "settings: due %u busy %u, a silence (%u), files (%u)", settings_due, set_busy,
                  hr_silences - sil, hr_disk_writes - wr);
            if (f_open(&f, SET_PATH, FA_READ) == FR_OK)
                f_read(&f, got, SET_SIZE, &n), f_close(&f);
            got[n] = 0;
            snprintf(want, sizeof want, "R %g", mix[X_GLOBAL]);
            CHECK(n == SET_SIZE && !strncmp(got, want, strlen(want)), "settings: not written: %u %.20s", n, got);
            mix[X_SPREAD] = h;
        }
        {                                   /* a SET.CFG from before phase 5 ("S", with the three
                                             * settings that went first): not read, the defaults stay
                                             * (its 1 for "type hint" must not give the unit the disk) */
            static const char old[] = "S 1 1 0 1 0 48 0 1 0 0 1";
            FIL f;
            UINT w;
            float d = mix[X_DISK];
            CHECK(f_open(&f, "1:/RSOLD.CFG", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, old, sizeof old - 1, &w) == FR_OK
                  && f_close(&f) == FR_OK, "settings: the old file not written");
            mix[X_DISK] = 0;
            settings_load_from("1:/RSOLD.CFG");
            CHECK(mix[X_DISK] == 0, "settings: an old SET.CFG read: disk %g", mix[X_DISK]);
            mix[X_DISK] = d;
            f_unlink("1:/RSOLD.CFG");
        }
    }
    k = patch;
    CHECK(song_dirty, "safety: keeping isn't saving");
    {                                       /* a new start: offered, MENU or OK */
        static char got[REC_HALF];
        float edited = slots[S_ENGINE].value[0];
        slots[S_ENGINE].value[0] = was;
        slot_set(S_ENGINE, 0, was);
        song_dirty = 0, recover_asked = 2;
        hr_press(B_OK), hr_run(50);
        CHECK(!recover_asked && fabsf(slots[S_ENGINE].value[0] - edited) < 1e-3f && song_dirty, "safety: OK didn't restore: %g, %g",
              (double)slots[S_ENGINE].value[0], (double)edited);
        recover_asked = 2;
        hr_press(BTN_ENVELOPE), hr_run(5);
        CHECK(!recover_asked && rec_read(got, sizeof got) > 0, "safety: the hands moved on, the record stays");
        recover_asked = 2;
        ui.focus = ST_VOICE;
        song_dirty = 0;                     /* (as at a start: the record is the only copy) */
        hr_press(B_NO), hr_run(600);        /* NO: not now, nothing dropped (the user, 2026-11-27): a song
                                             * never saved (no id): the record stays, asked next start */
        CHECK(!recover_asked && rec_read(got, sizeof got) > 0 && strstr(status, "for next start"),
              "safety: NO, no id: the record %d, '%s'", rec_read(got, sizeof got), status);
        {                                   /* a saved song's: its .UNS, back as left at its load */
            char tmp[40];
            unsigned on = song_on[k];
            patch_path(tmp, k), song_on[k] = 1, song_dirty = 1, recover_final();
            song_dirty = 0, recover_asked = 2;
            hr_press(B_NO), hr_run(600);
            CHECK(!recover_asked && rec_read(got, sizeof got) == 0 && strstr(status, "at its load"),
                  "safety: NO: the record %d, '%s'", rec_read(got, sizeof got), status);
            song_on[k] = on;
        }
        waits_flush();
        {
            char u[40];
            FILINFO fi;
            uns_path(u, k);
            CHECK(f_stat(u, &fi) == FR_OK, "safety: NO dropped the unsaved work (no %s)", u);
        }
        song_edit();
        reload_leave_hook();
        CHECK(rec_read(got, sizeof got) > 0, "safety: leaving keeps nothing");
        CHECK(patch == k, "safety: patch moved");
        cfg_save(patch);
        hr_run(300);
        if (keep_song || keep_take) {       /* playing: the record is the song till the stop, which writes it */
            unsigned was_running = ui.running;
            CHECK(rec_read(got, sizeof got) > 0, "safety: SAVE playing: no record meanwhile");
            play_stop(), hr_run(3000);
            if (was_running)
                play_stop(), hr_run(20);
        }
        CHECK(!song_dirty && !keep_song && rec_read(got, sizeof got) == 0, "safety: SAVE leaves the mark or the record");
        {                                   /* a song left while playing: written while playing */
            unsigned w = rec_writes;
            CHECK(ui.running && patch_exists(patch), "safety: not playing a saved song");
            song_edit();
            load_patch(patch);
            hr_run(300);
            CHECK(ui.running && rec_writes > w && rec_read(got, sizeof got) > 0, "safety: a song left: not kept (%u)", rec_writes - w);
        }
        {                                   /* a write that fails half way leaves the one before */
            unsigned n0 = (unsigned)rec_read(got, sizeof got), f = rec_fails;
            static char before[REC_HALF];
            memcpy(before, got, n0);
            static char torn[1000];
            memset(torn, '#', sizeof torn);
            fbg_fail_at = 2;                /* (after the first block: the text runs on past it) */
            CHECK(rec_queue(torn, sizeof torn), "safety: no record queued");
            hr_run(300);
            fbg_fail_at = 0;
            CHECK(rec_fails > f && rec_read(got, sizeof got) == (int)n0 && !memcmp(got, before, n0),
                  "safety: a failed write lost the one before (%u failed)", rec_fails - f);
            rec_setup();                    /* and at the next start, the same */
            CHECK(rec_read(got, sizeof got) == (int)n0, "safety: after a failed write, a start reads %d", rec_read(got, sizeof got));
        }
        {                                   /* an older plain RECOVER.CFG: its text becomes a record */
            static const char plain[] = "M 80\nP 1\n";
            FIL f;
            UINT w;
            CHECK(f_open(&f, RECOVER_PATH, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, plain, sizeof plain - 1, &w) == FR_OK
                  && f_close(&f) == FR_OK, "safety: plain file not written");
            rec_setup();
            CHECK(rec_addr[0] && rec_read(got, sizeof got) == (int)sizeof plain - 1 && !memcmp(got, plain, sizeof plain - 1),
                  "safety: the plain file's text is lost");
            CHECK(f_stat(RECOVER_PATH, &fi) == FR_OK && fi.fsize == REC_FILE, "safety: RECOVER.CFG %u bytes", (unsigned)fi.fsize);
            CHECK(!rec_queue(rec_text, REC_HALF), "safety: a text too big for a record taken");
        }
        {                                   /* the 256 KB file before (two 128 KB records): the newer
                                             * whole one's text becomes a record of the new file */
            static char prev[REC_PREV_FILE];
            static const char a[] = "M 70\nP 2\n", b[] = "M 90\nP 3\n";
            FIL f;
            UINT w;
            memset(prev, 0xFF, sizeof prev);
            snprintf(prev, REC_HEAD, "#REC %08x %06u %08x", 5u, (unsigned)sizeof a - 1, (unsigned)rec_sum(a, sizeof a - 1));
            memcpy(prev + REC_HEAD, a, sizeof a - 1);
            snprintf(prev + REC_PREV_HALF, REC_HEAD, "#REC %08x %06u %08x", 6u, (unsigned)sizeof b - 1, (unsigned)rec_sum(b, sizeof b - 1));
            memcpy(prev + REC_PREV_HALF + REC_HEAD, b, sizeof b - 1);
            CHECK(f_open(&f, RECOVER_PATH, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, prev, sizeof prev, &w) == FR_OK
                  && f_close(&f) == FR_OK, "safety: the 256 KB file not written");
            rec_setup();
            CHECK(rec_addr[0] && rec_read(got, sizeof got) == (int)sizeof b - 1 && !memcmp(got, b, sizeof b - 1),
                  "safety: the 256 KB file's newer record is lost (%d)", rec_read(got, sizeof got));
            CHECK(f_stat(RECOVER_PATH, &fi) == FR_OK && fi.fsize == REC_FILE, "safety: RECOVER.CFG %u bytes", (unsigned)fi.fsize);
            recover_clear(), hr_run(100);
        }
        song_dirty = 0;
    }
    {                                       /* far too loud: the ceiling holds */
        unsigned i, b, over = 0;
        float keep = mix[X_MASTER], pk = 0;
        mix[X_MASTER] = 1000;               /* past the knob, to be sure of it */
        for (i = 0; i < 6; i++)
            route(0x90, 48 + 7 * i, 127);
        for (b = 0; b < 400; b++) {
            hr_block();
            for (i = 0; i < 2 * BLOCK_FRAMES; i++) {
                float x = fabsf((float)hr_out_block[i] / 2147483648.0f);
                if (x > pk) pk = x;
                over += x > 0.9701f;
            }
        }
        printf("  limiter: peak %.3f, gain %.3f\n", (double)pk, (double)lim_gain);
        CHECK(lim_gain < 0.99f || pk > 0.9f, "limiter: the test never reached it, peak %g", (double)pk);
        CHECK(!over, "limiter: %u samples past the ceiling, peak %g", over, (double)pk);
        for (i = 0; i < 6; i++)
            route(0x80, 48 + 7 * i, 0);
        mix[X_MASTER] = keep;
        hr_run(1500);
        CHECK(lim_gain > 0.99f, "limiter: stays down at %g", (double)lim_gain);
    }
    if (slots[S_ENGINE].mem) {              /* Setup spread: a block's note-ons over three blocks */
        unsigned a0, a1, a2, a3;
        mix[X_SPREAD] = 1;
        route(0x90, 60, 100), route(0x90, 64, 100), route(0x90, 67, 100);
        a0 = held_sounding(), hr_block(), a1 = held_sounding(), hr_block(), a2 = held_sounding();
        hr_block(), a3 = held_sounding();
        printf("  spread: a chord's notes sounding block by block %u %u %u %u\n", a0, a1, a2, a3);
        /* (routed between blocks: the first plays in the coming block, the others the two after) */
        CHECK(a0 == 1 && a1 == 1 && a2 == 2 && a3 == 3, "spread: %u %u %u %u, not 1 1 2 3", a0, a1, a2, a3);
        route(0x80, 60, 0), route(0x80, 64, 0), route(0x80, 67, 0);
        CHECK(!held_sounding() && !spread_qn, "spread: the offs waited (%u)", held_sounding());
        route(0x90, 60, 100), route(0x90, 72, 100), route(0x80, 72, 0);  /* an off before its on went */
        hr_block(), hr_block(), hr_block();
        CHECK(held_sounding() == 1 && sounding[60] && !spread_qn, "spread: a note on and off at once stuck");
        route(0x80, 60, 0), hr_block();
        mix[X_SPREAD] = 0;
        route(0x90, 60, 100), route(0x90, 64, 100), route(0x90, 67, 100);
        CHECK(held_sounding() == 3, "spread off: the chord isn't at once (%u)", held_sounding());
        route(0x80, 60, 0), route(0x80, 64, 0), route(0x80, 67, 0), hr_run(500);
    }
    cfg_write(CFG_PATH, 1);
    song_dirty = 0;
}

/* Every way of disabling a MIDI module, through the panel, with its notes sounding, alone
 * and with a MIDI effect after the source: nothing may stay on, here or on the track's out. */
static unsigned left_on(void)
{
    unsigned n, c = held_sounding();
    for (n = 0; n < 128; n++)
        c += trk->out_on_[n] != 0;
    return c;
}
static void matrix_load(unsigned s, const char *name)
{
    slots[s].file = name ? find_file(name, MOD_MIDI) : -1;
    swap_slot(s);
    CHECK(!name || slots[s].mem, "matrix: %s not loaded", name);
}
static int param_of(unsigned s, const char *name)
{
    const struct mod_desc *d = slots[s].desc;
    unsigned i;
    for (i = 0; d && i < d->nparams; i++)
        if (!strcmp(d->params[i].name, name))
            return (int)i;
    return -1;
}
static void matrix_set(unsigned s, const char *name, float v)
{
    int i = param_of(s, name);
    if (i >= 0)
        slots[s].value[i] = v, slot_set(s, (unsigned)i, v);
}
static void disable_matrix(void)
{
    static const char *const src[] = { "arp", "euclid", "turing", "melody", "seq", "chord", "scale", "metric" };
    static const char *const fx[] = { 0, "chord", "scale" };
    static const char *const hows[] = { "bypass", "mode off", "none", "another module" };
    enum { BYPASS, MODE_OFF, UNLOAD, SWAP, HOW };
    unsigned sl, m, f, how, keys_up, b, i, bad = 0, tried = 0;
    for (sl = 0; sl < 2; sl++)
        for (m = 0; m < sizeof src / sizeof *src; m++)
            for (f = 0; f < (sl ? 1u : 3u); f++)
                for (how = 0; how < HOW; how++)
                    for (keys_up = 0; keys_up < 2; keys_up++) {
                        unsigned s = sl ? S_MFX : S_MIDI, st = sl ? ST_MFX : ST_SOURCE;
                        int mode;
                        panic();
                        ui.bypass = 0, ui.focus = st;
                        matrix_load(S_MIDI, 0), matrix_load(S_MFX, 0);
                        matrix_load(s, src[m]);
                        if (fx[f])
                            matrix_load(S_MFX, fx[f]), matrix_set(S_MFX, "strum", 30);
                        matrix_set(s, "gate", 100), matrix_set(s, "comp", 1);
                        if (!strcmp(src[m], "seq"))
                            for (i = 0; i < 8; i++) {
                                int p = param_of(s, "step 1");
                                if (p >= 0)
                                    slots[s].value[p + i] = 60 + i, slot_set(s, (unsigned)p + i, 60 + i);
                            }
                        if (!ui.running)
                            play_stop(), hr_run(50);
                        midi_input(0x90, 61, 100);
                        for (b = 0; b < 4000 && !held_sounding(); b++)
                            hr_block();
                        if (!held_sounding()) {
                            midi_input(0x80, 61, 0);
                            continue;
                        }
                        tried++;
                        if (keys_up)
                            midi_input(0x80, 61, 0);
                        mode = param_of(s, "mode");
                        switch (how) {
                        case BYPASS:
                            hr_down(stage_btn[st]), hr_press(B_OK), hr_up(stage_btn[st]);
                            CHECK(ui.bypass, "matrix: no bypass");
                            break;
                        case MODE_OFF:
                            if (mode < 0)
                                break;
                            slots[s].param_page = (unsigned)mode / 4;
                            for (i = 0; i < 5; i++)
                                turn(st, (unsigned)mode % 4, -1, UI_NORMAL);
                            break;
                        case UNLOAD:
                            matrix_load(s, 0);
                            break;
                        case SWAP:
                            matrix_load(s, strcmp(src[m], "arp") ? "arp" : "scale");
                            break;
                        }
                        if (!keys_up)
                            midi_input(0x80, 61, 0);
                        hr_run(2000);
                        if (how == MODE_OFF && mode < 0)
                            continue;
                        if (hr_rms > 0.0005f && !left_on())
                            hr_run(10000);          /* a tail dies away, a held voice doesn't */
                        if (how == BYPASS)          /* back, with the song stopped: still nothing */
                            hr_down(stage_btn[st]), hr_press(B_OK), hr_up(stage_btn[st]);
                        if (how == BYPASS || how == MODE_OFF) {
                            if (ui.running)
                                play_stop();
                            hr_run(1500), hr_run(500);
                        }
                        if (left_on() || hr_rms > 0.0005f) {
                            printf("HUNG: %s in %s, then %s, %s, key %s: rms %.4f:", src[m], sl ? "MFX" : "source",
                                   fx[f] ? fx[f] : "no effect", hows[how], keys_up ? "up first" : "up after", hr_rms);
                            for (b = 0; b < 128; b++)
                                if (sounding[b])
                                    printf(" %u", b);
                            puts("");
                            bad++;
                        }
                    }
    /* the other way: a key down with the mode off plays through; it must end when lifted
     * after the mode came on, whichever mode */
    for (sl = 0; sl < 2; sl++)
        for (m = 0; m < sizeof src / sizeof *src; m++) {
            unsigned s = sl ? S_MFX : S_MIDI, st = sl ? ST_MFX : ST_SOURCE, on;
            int mode;
            panic();
            ui.focus = st;
            matrix_load(S_MIDI, 0), matrix_load(S_MFX, 0);
            matrix_load(s, src[m]);
            mode = param_of(s, "mode");
            if (mode < 0)
                continue;
            for (on = 1; on <= (unsigned)slots[s].desc->params[mode].max; on++) {
                panic();
                matrix_set(s, "mode", 0), hr_run(500);
                midi_input(0x90, 61, 100), hr_run(30);
                if (!held_sounding())
                    printf("  (%s off: the key is silent)\n", src[m]);
                matrix_set(s, "mode", (float)on), hr_run(500);
                midi_input(0x80, 61, 0);
                if (ui.running)
                    play_stop();
                hr_run(1500);
                if (left_on()) {
                    printf("HUNG: %s in %s: key down with the mode off, up in mode %u\n", src[m], sl ? "MFX" : "source", on);
                    bad++;
                }
                if (!ui.running)
                    play_stop(), hr_run(50);
            }
        }
    panic();
    ui.bypass = 0;
    matrix_load(S_MIDI, 0), matrix_load(S_MFX, 0);
    if (ui.running)
        play_stop(), hr_run(50);
    ui.focus = ST_VOICE;
    if (!ui.running)                        /* as it boots */
        play_stop(), hr_run(50);
    printf("  disabling a MIDI module: %u cases with notes sounding, %u left a note on\n", tried, bad);
    CHECK(!bad, "a disabled MIDI module left a note on");
}

/* TYPE until `name`, then OK, on the focused stage; 1 if it was found */
static int load_named(const char *name)
{
    unsigned k;
    uint8_t b = focus_btn();
    hr_down(b);                     /* (SELECT, D34: the stage held chooses its module) */
    for (k = 0; k < 200; k++) {     /* (every module on the disk, both ways round) */
        hr_turn(ENC_TYPE, 1), hr_run(40);   /* (a hand's pace: fast, five a detent) */
        if (pending >= 0 && !strcmp(files[pending].title, name)) {
            hr_press(B_OK), hr_up(b), hr_run(5);
            return 1;
        }
    }
    hr_down(B_NO), hr_up(B_NO), hr_up(b);
    return 0;
}


static int kind_view(void *mem, unsigned page, struct mod_view *out)
{
    (void)mem, (void)page;
    out->n = 2, out->u.ring[0].steps = 8, out->u.ring[0].pulses = 3, out->u.ring[1].steps = 16;
    return 7;
}

/* ABI 16's parameter flags (the review 4.2): NO_STATE left by a state, NO_GLIDE switched at
 * the glide's half, HIDDEN no LFO target, cost_m used where the table has no row. The engine's
 * descriptor copied with the flags set, so any engine will do. */
static void param_flags(void)
{
    static struct mod_desc d;
    static struct mod_param q[MAX_VALUES];
    struct slot *sl = &slots[S_ENGINE];
    const struct mod_desc *was;
    int a = -1, b = -1, was_f = sl->file;
    unsigned i, f;
    for (f = 0; f < nfiles && strcmp(files[f].title, "pluck"); f++)
        ;
    CHECK(f < nfiles, "flags: no pluck");
    sl->file = (int)f, sl->nvalues = 0;
    reload_all(), hr_run(5);
    sl = &slots[S_ENGINE], was = sl->desc;
    CHECK(sl->mem, "flags: no engine");
    for (i = 0; i < sl->nvalues; i++)
        if (was->params[i].curve == MOD_LIN && was->params[i].max > was->params[i].min)
            a < 0 ? (a = (int)i) : b < 0 ? (b = (int)i) : 0;
    CHECK(b >= 0, "flags: %s has no two linear parameters", was->name);
    d = *was, memcpy(q, was->params, sizeof(struct mod_param) * was->nparams);
    d.params = q, d.abi = 16;
    q[a].flags = MOD_P_NO_STATE, q[b].flags = MOD_P_NO_GLIDE | MOD_P_HIDDEN;
    sl->desc = &d;
    slot_set(S_ENGINE, (unsigned)a, sl->value[a] = q[a].min), slot_set(S_ENGINE, (unsigned)b, sl->value[b] = q[b].min);
    scene_store(5);
    slot_set(S_ENGINE, (unsigned)a, sl->value[a] = q[a].max), slot_set(S_ENGINE, (unsigned)b, sl->value[b] = q[b].max);
    scene_store(6);
    scene_recall(5);
    CHECK(sl->value[a] == q[a].max && sl->value[b] == q[b].min, "flags: a state set %s (NO_STATE) or not %s: %g %g",
          q[a].name, q[b].name, sl->value[a], sl->value[b]);
    morph_begin(6), morph.len = 100 * BLOCK_FRAMES;
    morph.at = 40 * BLOCK_FRAMES, morph_apply(0.4f);
    CHECK(sl->value[b] == q[b].min, "flags: NO_GLIDE moved before the half: %g", sl->value[b]);
    morph_apply(0.6f);
    CHECK(sl->value[b] == q[b].max, "flags: NO_GLIDE not switched at the half: %g", sl->value[b]);
    morph.on = 0;
    CHECK(!tgt_offered(S_ENGINE, (unsigned)b), "flags: a hidden parameter an LFO target");
    memset(d.cost_m, 0, sizeof d.cost_m), d.flags &= ~MOD_F_MONO;
    snprintf((char *)d.name, sizeof d.name, "nosuchmod");
    CHECK(cost_engine(&d, 4) == COST_UNKNOWN * 4, "flags: cost with no row nor cost_m");
    d.cost_m[0] = 10, d.cost_m[1] = 20, d.cost_m[2] = 30, d.cost_m[3] = 50, d.cost_m[4] = 90;
    CHECK(cost_engine(&d, 4) == 50 && cost_engine(&d, 3) == 40, "flags: cost_m not used: %u", cost_engine(&d, 4));
    /* a row that dips (drone's 52 52 53 52 53): unsigned, 3 voices wrapped to 2^31 and every
     * song with a drone went yellow (the owner, 2026-11-30) */
    d.cost_m[0] = 52, d.cost_m[1] = 52, d.cost_m[2] = 53, d.cost_m[3] = 52, d.cost_m[4] = 53;
    CHECK(cost_engine(&d, 3) >= 52 && cost_engine(&d, 3) <= 53, "flags: a dipping row at 3: %u", cost_engine(&d, 3));
    d.flags |= MOD_F_MONO, d.cost_m[1] = 40;
    CHECK(cost_engine(&d, 2) >= 40 && cost_engine(&d, 2) <= 52, "flags: a mono row that falls: %u", cost_engine(&d, 2));
    d.flags &= ~MOD_F_MONO;
    d.cost_m[0] = 33;
    CHECK(cost_fx(&d) == 33, "flags: an effect's cost_m");
    sl->desc = was;
    sl->file = was_f, sl->nvalues = 0;
    reload_all(), hr_run(5);
}

/* ABI 16's state block: save() into the song as a "z" line, read back, given to load() (each
 * instance), and kept for a module the disk hasn't. A copy of pluck's descriptor given both. */
static uint8_t blk_got[64];
static unsigned blk_n, blk_calls;
static unsigned blk_save(const void *mem, uint8_t *buf, unsigned max)
{
    (void)mem;
    if (max < 5)
        return 0;
    memcpy(buf, "\x01\xABz\x00\xFF", 5);
    return 5;
}
static void blk_load(void *mem, const uint8_t *buf, unsigned n)
{
    (void)mem;
    blk_n = n < sizeof blk_got ? n : sizeof blk_got, memcpy(blk_got, buf, blk_n), blk_calls++;
}
static void state_block(void)
{
    static struct mod_desc d;
    static char text[CFG_MAX], line[40];
    struct slot *sl;
    const struct mod_desc *was;
    unsigned n, f;
    char *at;
    track_use(0);
    for (f = 0; f < nfiles && strcmp(files[f].title, "pluck"); f++)
        ;
    slots[S_ENGINE].file = (int)f, slots[S_ENGINE].nvalues = 0;
    reload_all(), hr_run(5);
    track_use(0);
    sl = &slots[S_ENGINE], was = sl->desc;
    CHECK(sl->mem, "state block: no pluck");
    d = *was, d.abi = 16, d.save = blk_save, d.load = blk_load;
    sl->desc = &d;
    n = cfg_text(text, sizeof text, 1, 0, ~0u, 0, 1);
    snprintf(line, sizeof line, "\nz %u 01ab7a00ff\n", S_ENGINE);
    CHECK(strstr(text, line) != 0, "state block: no z line saved");
    cfg_from = text, cfg_from_n = n, cfg_load(0);
    track_use(0);
    sl = &slots[S_ENGINE];
    CHECK(sl->nblk == 5 && !memcmp(sl->blk, "\x01\xABz\x00\xFF", 5), "state block: read back %u bytes", sl->nblk);
    sl->mem = vmem[0], sl->desc = &d, blk_calls = 0;
    slot_load_blk(S_ENGINE);
    CHECK(blk_calls == ninst && blk_n == 5 && !memcmp(blk_got, "\x01\xABz\x00\xFF", 5) && !sl->nblk,
          "state block: load() %u calls for %u instances, %u bytes", blk_calls, ninst, blk_n);
    sl->desc = was;
    {                                       /* a module the disk hasn't: its block saved again */
        static char t2[CFG_MAX];
        snprintf(line, sizeof line, "\n%u pluck ", S_ENGINE);
        at = strstr(text, line);
        CHECK(at != 0, "state block: no pluck line");
        memcpy(t2, text, n + 1);
        memcpy(t2 + (at - text) + 1 + (S_ENGINE > 9) + 2, "nosuc", 5);   /* "1 pluck" -> "1 nosuc" */
        cfg_from = t2, cfg_from_n = n, cfg_load(0), reload_all(), hr_run(5);
        track_use(0);
        CHECK(!slots[S_ENGINE].mem && slots[S_ENGINE].nblk == 5, "state block: not kept for a missing module (%u)", slots[S_ENGINE].nblk);
        n = cfg_text(t2, sizeof t2, 1, 0, ~0u, 0, 1);
        snprintf(line, sizeof line, "\nz %u 01ab7a00ff\n", S_ENGINE);
        CHECK(strstr(t2, line) != 0, "state block: a missing module's block not saved again");
    }
    slots[S_ENGINE].file = (int)f, slots[S_ENGINE].nvalues = 0, slots[S_ENGINE].nblk = 0, slots[S_ENGINE].missing[0] = 0;
    reload_all(), hr_run(5);
    track_use(focus_track);
}

/* delay's beat: more note values, in order of length (the owner, 2026-12-01: "no 1/4 triplets");
 * a song from before has "sync" (the old list), kept hidden and turned into beat as it's set. */
static void delay_beats(void)
{
    unsigned t, i, ib = 99, nf;
    float was;
    struct slot *sl = 0;
    for (t = 0; t < 2 && !sl; t++)
        if (tracks[t].slots_[S_FX2].mem && !strcmp(tracks[t].slots_[S_FX2].desc->name, "delay"))
            track_use(t), sl = &slots[S_FX2];
    CHECK(sl != 0, "delay beats: no send delay");
    for (i = 0; i < sl->desc->nparams; i++)
        if (!strcmp(sl->desc->params[i].name, "beat"))
            ib = i;
    CHECK(ib < 99, "delay beats: no beat");
    for (i = 0; i <= (unsigned)sl->desc->params[ib].max && strcmp(sl->desc->label(ib, (float)i), "1/4T"); i++)
        ;
    CHECK(i <= (unsigned)sl->desc->params[ib].max, "delay beats: no 1/4T");
    was = sl->value[ib], nf = sl->nfname;   /* a song from before: "sync" there, the old list's 8 (1/4.) */
    for (i = 0; i < sl->desc->nparams; i++)
        sl->fname[i] = pname_hash(i == ib ? "sync" : sl->desc->params[i].name, 12);
    sl->nfname = sl->desc->nparams, sl->value[ib] = 8;
    slot_by_name(S_FX2);
    CHECK(!strcmp(sl->desc->label(ib, sl->value[ib]), "1/4."), "delay beats: an old 1/4. read as %s",
          sl->desc->label(ib, sl->value[ib]));
    sl->nfname = nf, sl->value[ib] = was;
    track_use(focus_track);
}

/* seq's and melody's step lengths: dotted and triplet values, in order (the owner, 2026-12-01); a
 * song from before has "rate" (-4..5: 4/1 2/1 1/1 1/2 1/4 1/8 1/8T 1/16 1/16T 1/32), turned into
 * "step len" as it loads, in its states too. Loaded on an empty track's SOURCE and taken away. */
/* Half select (the owner, 2026-12-01): TRACKS + a stage tapped twice half-selects that track, and
 * again full. Half: the black keys are the grid without TRACKS, the white keys play the key's
 * scale (D Dorian: D E F ...); single picks keep it. With no key, half sets C major and says so.
 * MIX's list keeps the default ("keys": full or half, Shuttle's own, SET.CFG). */
static unsigned white_key(unsigned i);
static void dbl_pick(unsigned k)
{
    hr_down(B_TRACKS);
    hr_down(stage_btn[k]), hr_up(stage_btn[k]), hr_down(stage_btn[k]), hr_up(stage_btn[k]);
    hr_up(B_TRACKS), hr_run(2);
}
static void half_test(void)
{
    float key = mix[X_KEY], mode = mix[X_MODE];
    unsigned base, was = focus_track, m0;
    CHECK(X_KEYS >= X_GLOBAL && !strcmp(mix_label(X_KEYS, 0), "full") && !strcmp(mix_label(X_KEYS, 1), "half"),
          "half: the keys setting");
    mix[X_KEYS] = 0, keys_default();
    CHECK(!ui.half, "half: on by default");
    mix[X_KEY] = KEY_NONE, mix[X_MODE] = 3, key_land(), hr_run(2);
    dbl_pick(1);
    CHECK(ui.half && focus_track == 1, "half: TRACKS + a double tap: half %u, T%u", ui.half, focus_track + 1);
    CHECK(key_root_of(mix[X_KEY]) == 0 && (int)mix[X_MODE] == 1 && strstr(status, "C major"),
          "half: no key: C major set (key %g mode %g, '%s')", mix[X_KEY], mix[X_MODE], status);
    mix[X_KEY] = 2, mix[X_MODE] = 3, key_land(), hr_run(2);     /* D Dorian */
    base = (unsigned)(UI_LOWEST + 12 * ui.octave + ui.transpose);
    hr_key_down(white_key(0)), hr_key_down(white_key(1)), hr_key_down(white_key(2));
    CHECK(ui.key_note[white_key(0)] == base + 2 && ui.key_note[white_key(1)] == base + 4 && ui.key_note[white_key(2)] == base + 5,
          "half: white keys in D Dorian: %u %u %u (base %u)", ui.key_note[white_key(0)], ui.key_note[white_key(1)],
          ui.key_note[white_key(2)], base);
    hr_key_up(white_key(0)), hr_key_up(white_key(1)), hr_key_up(white_key(2)), hr_run(2);
    {   /* the owner (2026-12-01): the keys stay near their own pitches. A root of F# or higher starts
         * the scale below the lowest C (G major: the lowest C plays the G under it, the fourth white
         * key C itself); F and lower above it */
        static const struct { float key; int k0, k3; } kc[3] = { { 7, -5, 0 }, { 6, -6, -1 }, { 5, 5, 10 } };
        unsigned c;
        for (c = 0; c < 3; c++) {
            mix[X_KEY] = kc[c].key, mix[X_MODE] = 1, key_land(), hr_run(2);
            hr_key_down(white_key(0)), hr_key_down(white_key(3));
            CHECK((int)ui.key_note[white_key(0)] - (int)base == kc[c].k0 && (int)ui.key_note[white_key(3)] - (int)base == kc[c].k3,
                  "half: root %g major: the lowest C plays %+d, the fourth %+d (not %+d, %+d)", kc[c].key,
                  (int)ui.key_note[white_key(0)] - (int)base, (int)ui.key_note[white_key(3)] - (int)base, kc[c].k0, kc[c].k3);
            hr_key_up(white_key(0)), hr_key_up(white_key(3)), hr_run(2);
        }
        mix[X_KEY] = 2, mix[X_MODE] = 3, key_land(), hr_run(2);
    }
    ui.half = 0;                            /* TRACKS held: the scale too (the owner: as before) */
    hr_down(B_TRACKS), hr_key_down(white_key(0));
    CHECK(ui.key_note[white_key(0)] == base + 2, "half: TRACKS held: a white key not in the scale (%u)", ui.key_note[white_key(0)]);
    hr_key_up(white_key(0)), hr_up(B_TRACKS), hr_run(2);
    ui.half = 1;
    m0 = tracks[0].live_mute;
    tap_black(0), hr_run(2);
    CHECK(tracks[0].live_mute != m0, "half: a black key alone isn't T1's mute");
    tap_black(0), hr_run(2);
    pick(2);
    CHECK(ui.half && focus_track == 2, "half: a single pick left half");
    hr_run(500), dbl_pick(2);
    CHECK(!ui.half && focus_track == 2 && strstr(status, "full"), "half: again: full (half %u, '%s')", ui.half, status);
    hr_key_down(white_key(1));
    CHECK(ui.key_note[white_key(1)] == base + 2, "half: full: a white key not its own note (%u)", ui.key_note[white_key(1)]);
    hr_key_up(white_key(1)), hr_run(2);
    mix[X_KEYS] = 1, keys_default();
    CHECK(ui.half, "half: the default half");
    mix[X_KEYS] = 0, keys_default();
    mix[X_KEY] = key, mix[X_MODE] = mode, key_land(), pick(was), hr_run(2);
}

/* The panel's velocity (GOALS P12, ROADMAP): the keys sense none, so they play at Shuttle's
 * setting "key vel" (SET.CFG; 100 as before), into the track and to MIDI out. */
static void key_vel_test(void)
{
    unsigned n;
    CHECK(X_KEYVEL >= X_GLOBAL && mix_params[X_KEYVEL].def == 100 && mix_params[X_KEYVEL].min == 1
          && mix_params[X_KEYVEL].max == 127, "key vel: not Shuttle's setting, 1-127, 100");
    track_use(focus_track);
    mix[X_KEYVEL] = 40;
    hr_key_down(white_key(0)), hr_run(2);
    n = ui.key_note[white_key(0)];
    CHECK(keys_vel[n] == 40, "key vel: 40 set, the key played %u", keys_vel[n]);
    hr_key_up(white_key(0)), hr_run(2);
    mix[X_KEYVEL] = mix_params[X_KEYVEL].def;
    hr_key_down(white_key(0)), hr_run(2);
    CHECK(keys_vel[n] == 100, "key vel: the default played %u", keys_vel[n]);
    hr_key_up(white_key(0)), hr_run(2);
}

static void step_lens(void)
{
    static const char *const mods[2] = { "seq", "melody" };
    static const struct { float old; const char *w; } cases[4] = { { -4, "4/1" }, { -1, "1/2" }, { 2, "1/8T" }, { 5, "1/32" } };
    unsigned m, t, i, c, ib, nf;
    for (t = NTRACKS; t-- > 0 && !track_empty(t);)
        ;
    CHECK(t < NTRACKS, "step lens: no empty track");
    track_use(t);
    for (m = 0; m < 2; m++) {
        struct slot *sl = &slots[S_MIDI];
        sl->file = find_file(mods[m], MOD_MIDI), sl->nvalues = 0;
        CHECK(sl->file >= 0 && load_slot(S_MIDI), "step lens: %s not loaded", mods[m]);
        for (ib = 0; ib < sl->desc->nparams && strcmp(sl->desc->params[ib].name, "step len"); ib++)
            ;
        CHECK(ib < sl->desc->nparams, "step lens: %s has no step len", mods[m]);
        for (c = 0; c < 4; c++) {
            nf = sl->nfname;
            for (i = 0; i < sl->desc->nparams; i++)
                sl->fname[i] = pname_hash(i == ib ? "rate" : sl->desc->params[i].name, 12);
            sl->nfname = sl->nvalues = sl->desc->nparams, sl->value[ib] = cases[c].old;
            scenes[1].nv[S_MIDI] = sl->desc->nparams, scenes[1].v[S_MIDI][ib] = cases[c].old;
            slot_by_name(S_MIDI);
            CHECK(sl->desc->label(ib, sl->value[ib]) && !strcmp(sl->desc->label(ib, sl->value[ib]), cases[c].w),
                  "step lens: %s's old rate %g read as %s, want %s", mods[m], cases[c].old, sl->desc->label(ib, sl->value[ib]), cases[c].w);
            CHECK(!strcmp(sl->desc->label(ib, scenes[1].v[S_MIDI][ib]), cases[c].w), "step lens: %s's state kept the old rate", mods[m]);
            sl->nfname = nf;
        }
        scenes[1].nv[S_MIDI] = 0;
        sl->file = -1, load_slot(S_MIDI);
    }
    track_use(focus_track);
}

/* The LFO's rates gained the dotted values and 1/16T (2026-12-01): a song saves the list's version
 * in each track's "O" line; one from before has none, and its rates are moved into the new list. */
static char lfo_buf[65536];
static void file_put(const char *path, const char *t);
static void lfo_list(void)
{
    FIL f;
    UINT got = 0;
    char *o, *e, line[96];
    float a, b, r, w;
    float was;
    unsigned q;
    focus_track = 0, track_use(0);
    was = mix[X_L1RATE];
    for (q = 0; q < LFO_NSYNC && strcmp(mix_label(X_L1RATE, (float)q), "1/4T"); q++)
        ;
    CHECK(q < LFO_NSYNC, "LFO list: no 1/4T");
    CHECK(!strcmp(mix_label(X_L1RATE, 7), "1/2.") && !strcmp(mix_label(X_L1RATE, LFO_NSYNC - 1), "1/16T"),
          "LFO list: 1/2. and 1/16T: %s, %s", mix_label(X_L1RATE, 7), mix_label(X_L1RATE, LFO_NSYNC - 1));
    mix[X_L1RATE] = (float)q;
    CHECK(cfg_write("1:/LFONEW.CFG", 0), "LFO list: save");
    CHECK(f_open(&f, "1:/LFONEW.CFG", FA_READ) == FR_OK, "LFO list: open");
    f_read(&f, lfo_buf, sizeof lfo_buf - 1, &got), f_close(&f);
    lfo_buf[got] = 0;
    o = strstr(lfo_buf, "\nO ");
    CHECK(o && (e = strchr(o + 1, '\n')) && sscanf(o + 3, "%g %g %g %g", &a, &b, &r, &w) == 4 && r == (float)q
          && !strncmp(e - 2, " 2", 2), "LFO list: the O line %.40s", o ? o + 1 : "-");
    snprintf(line, sizeof line, "\nO %g %g 9 %g", a, b, w);   /* the old list's 9: 1/4T; no version */
    {
        static char out[65536];
        size_t n0 = (size_t)(o - lfo_buf);
        snprintf(out, sizeof out, "%.*s%s%s", (int)n0, lfo_buf, line, e);
        file_put("1:/LFOOLD.CFG", out);
    }
    CHECK(cfg_load("1:/LFOOLD.CFG"), "LFO list: load the old");
    reload_all(), hr_run(5), track_use(0);
    CHECK(!strcmp(mix_label(X_L1RATE, mix[X_L1RATE]), "1/4T"), "LFO list: an old 1/4T read as %s",
          mix_label(X_L1RATE, mix[X_L1RATE]));
    mix[X_L1RATE] = was;
    CHECK(cfg_load("1:/LFONEW.CFG"), "LFO list: load back");
    reload_all(), hr_run(5), track_use(0);
    mix[X_L1RATE] = was;
    f_unlink("1:/LFONEW.CFG"), f_unlink("1:/LFOOLD.CFG");
}

/* A drone engine chosen: its whole cost "with no notes", never a voice's (wind's row measures a
 * note 0.1 % under none, and the difference wrapped round: "429496729.5%/voice", 2026-11-11). */
static void drone_cost(void)
{
    set_paged_show(0);
    ui.focus = ST_SOURCE;
    hr_press(stage_btn[2]), hr_run(5);
    CHECK(ui.focus == ST_VOICE, "drone cost: the voice not focused (%u)", ui.focus);
    slots[S_ENGINE].file = find_file("wind", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;   /* (shelved: not */
    CHECK(slots[S_ENGINE].file >= 0, "drone cost: no wind");          /* in the list, by name) */
    swap_slot(S_ENGINE);
    hr_run(5);
    CHECK(strstr(status, "wind ") && strstr(status, "% with no notes") && !strstr(status, "/voice"),
          "drone cost: %s", status);
    CHECK(load_named("weather"), "drone cost: no weather to load");     /* its default: rain alone, */
    hr_run(5);                              /* its share of the four's row (cost(), 467) */
    CHECK(strstr(status, "weather 8.6% with no notes"), "drone cost: weather (rain alone): %s", status);
    {                                       /* what it takes is learned with no notes: it sounds
                                             * whole (five drones were 88 % on a table's 26 %, 2026-11-30) */
        unsigned t = focus_track, t0 = cost_table(t, 1), pn = poly_n;
        poly_n = 0, tracks[t].seen = 0, tracks[t].seen_n = 0;
        tcyc[t] = (uint32_t)((uint64_t)BLOCK_CYCLES * (t0 + 300) / 1000);
        tracks[t].muted = 1, cost_learn(t);
        CHECK(cost_track(t, 1) == t0, "drone cost: learned while muted: %u, table %u", cost_track(t, 1), t0);
        tracks[t].muted = 0, cost_learn(t);
        {                                   /* (a send's track: its effect on top, run after the tracks) */
            unsigned sx = t < 2 && tracks[t].slots_[S_FX2].mem ? cost_fx(tracks[t].slots_[S_FX2].desc) : 0;
            CHECK(cost_track(t, 1) >= t0 + 295 + sx && cost_track(t, 1) <= t0 + 305 + sx,
                  "drone cost: not learned with no notes: %u, table %u", cost_track(t, 1), t0);
        }
        poly_n = pn, tracks[t].seen = 0, tracks[t].seen_n = 0;
    }
}

/* A song change keeps a send's instance when the new song names the same module there (the
 * review 2.4: the tails were cut): the same memory, its tail in it; another module, made anew. */
static unsigned nonzero(const void *p, unsigned n)
{
    const uint8_t *b = p;
    unsigned c = 0;
    while (n--)
        c += *b++ != 0;
    return c;
}
static void send_kept_test(void)
{
    struct slot *a;
    void *m0;
    unsigned n0, n1, sz, f;
    float sd;
    focus_track = 0, track_use(0);
    reload_all(), hr_run(5);
    a = &tracks[0].slots_[S_FX2];
    CHECK(a->mem && send_bottom, "send kept: no send A (%p) or not at the bottom (%d)", a->mem, send_bottom);
    sz = a->desc->state_size;
    sd = trk->send, trk->send = 100;
    hr_key_down(8), hr_run(200), hr_key_up(8), hr_run(20);  /* (white key 2: a note into send A) */
    n0 = nonzero(a->mem, sz), m0 = a->mem;
    CHECK(n0 > sz / 64, "send kept: %s's state nearly empty after a note (%u of %u)", a->desc->name, n0, sz);
    CHECK(cfg_write("1:/SENDKEEP.CFG", 0), "send kept: save");
    CHECK(cfg_load("1:/SENDKEEP.CFG"), "send kept: load");
    reload_all();
    a = &tracks[0].slots_[S_FX2];
    n1 = a->mem ? nonzero(a->mem, sz) : 0;
    CHECK(a->mem == m0 && (send_kept & 1) && n1 > n0 / 2, "send kept: %s made anew (%p, was %p; kept %u; %u of %u bytes, were %u)",
          a->desc ? a->desc->name : "-", a->mem, m0, send_kept, n1, sz, n0);
    for (f = 0; f < nfiles && (files[f].kind != MOD_EFFECT || !strcmp(files[f].title, a->desc->name)); f++)
        ;
    CHECK(f < nfiles, "send kept: no other effect");
    a->file = (int)f, a->nvalues = 0;
    reload_all();
    a = &tracks[0].slots_[S_FX2];
    CHECK(!(send_kept & 1) && a->mem && !strcmp(a->desc->name, files[f].title), "send kept: another module kept the old (%u, %s)",
          send_kept, a->desc ? a->desc->name : "-");
    CHECK(cfg_load("1:/SENDKEEP.CFG"), "send kept: load back");
    reload_all(), hr_run(5);
    trk->send = sd;
    f_unlink("1:/SENDKEEP.CFG");
}

/* ... and its tail plays through the switch: the tracks fade, then a block of the tails alone,
 * then the load with no silence (the fade to nothing ended the old song at 0 every time). */
static float tail_end(void)                 /* the block's last frame (the fade made it 0) */
{
    return fabsf(hr_out_block[2 * (BLOCK_FRAMES - 1)] / 2147483648.0f);
}
static void send_tail_test(void)
{
    char path[40];
    float g = mix[X_GRID], sd, low = 1, e[8];
    unsigned n, k = 0, was = patch, run = ui.running != 0;
    focus_track = 0, track_use(0);
    reload_all(), hr_run(5);
    if (!ui.running)
        play_stop(), hr_run(20);
    patch_path(path, 90);
    CHECK(cfg_write(path, 0), "send tail: save P90");
    mix[X_GRID] = 1, sd = trk->send, trk->send = 100;
    hr_key_down(8), hr_run(300), hr_key_up(8), hr_run(5);
    song_due = 90, cue_read(90);
    for (n = 0; n < 3000 && patch != 90; n++) {
        hr_block();
        e[k++ % 8] = tail_end();
    }
    CHECK(patch == 90, "send tail: the song never came (%u)", patch);
    for (n = 0; n < 3; n++)
        hr_block(), e[k++ % 8] = tail_end();
    for (n = 0; n < 8; n++)
        low = e[n] < low ? e[n] : low;
    CHECK((send_kept & 1) && low > 0, "send tail: a hole at the switch (kept %u; the quietest block's last frame %g)", send_kept, low);
    trk->send = sd, mix[X_GRID] = g;
    f_unlink(path);
    if (!run)
        play_stop(), hr_run(20);
    (void)was;
}

/* The hand morph (item 19; the user, 2026-11-12; the review 2.2): a scene key launches on its
 * release; held, an encoder moves the set from where it is toward that scene, letting go leaves
 * it there, OK takes it. The state that was playing keeps its own values. */
/* Modules in states (docs/design/2026-12-04-modules-in-states-design.md): a state keeps the module
 * of each slot; a recall switches to it, the notes held going across; switching back and forth
 * takes nothing new from the pool (the park); a send is the set's, never a state's. */
static int file_of(const char *name)
{
    unsigned f;
    for (f = 0; f < nfiles && strcmp(files[f].title, name); f++)
        ;
    return f < nfiles ? (int)f : -1;
}
static void state_modules(void)
{
    int fp = file_of("pluck"), ff = file_of("fm"), was_f, fx;
    unsigned k, n, held;
    uint32_t mark;
    __typeof__(scenes[0]) keep[2];
    focus_track = 0, track_use(0);
    keep[0] = scenes[0], keep[1] = scenes[1];
    was_f = slots[S_ENGINE].file;
    if (ui.running)
        play_stop(), hr_run(50);
    CHECK(fp >= 0 && ff >= 0, "modules in states: no pluck or fm");
    slots[S_ENGINE].file = fp, slots[S_ENGINE].nvalues = 0;
    reload_all(), hr_run(5);
    track_use(0);
    scene = 0, scene_store(0);
    CHECK(scenes[0].has_file >> S_ENGINE & 1 && scenes[0].file[S_ENGINE] == fp, "modules in states: state 1 didn't keep pluck");
    CHECK(!(scenes[0].has_file >> S_FX2 & 1), "modules in states: T1's send kept by a state");
    slots[S_ENGINE].nvalues = 0;
    slot_change(S_ENGINE, ff), hr_run(2);
    slots[S_ENGINE].value[0] = slots[S_ENGINE].desc->params[0].max, slot_set(S_ENGINE, 0, slots[S_ENGINE].value[0]);
    scene = 1, scene_store(1);
    scene = 0, scene_recall(0), hr_run(2);
    CHECK(slots[S_ENGINE].mem && slots[S_ENGINE].file == fp, "modules in states: state 1 didn't bring pluck back (%s)",
          slots[S_ENGINE].desc ? slots[S_ENGINE].desc->name : "none");
    scene = 1, scene_recall(1), hr_run(2);
    CHECK(slots[S_ENGINE].mem && slots[S_ENGINE].file == ff && slots[S_ENGINE].value[0] == slots[S_ENGINE].desc->params[0].max,
          "modules in states: state 2 didn't bring fm back with its value");
    /* a glide: the module switches at the half (a hand morph back below it too) */
    scene = 0, scene_recall(0), hr_run(2);
    morph_begin(1);
    morph_apply(0.3f);
    CHECK(slots[S_ENGINE].file == fp, "modules in states: a glide switched before the half");
    morph_apply(0.6f);
    CHECK(slots[S_ENGINE].file == ff && slots[S_ENGINE].value[0] == slots[S_ENGINE].desc->params[0].max,
          "modules in states: a glide didn't switch at the half");
    morph_apply(0.4f);
    CHECK(slots[S_ENGINE].file == fp, "modules in states: a morph back below the half kept the new module");
    morph.on = 0, morph_apply(1.0f), scene = 1;
    CHECK(slots[S_ENGINE].file == ff, "modules in states: a glide's end not on the new module");
    /* by hand: a swap changes the live slot only; the other state keeps its module and values */
    scene = 0, scene_recall(0), hr_run(2);
    slot_change(S_ENGINE, file_of("wavetable")), hr_run(2);
    CHECK(scenes[1].file[S_ENGINE] == ff && scenes[0].file[S_ENGINE] == fp && scenes[1].nv[S_ENGINE],
          "modules in states: a swap by hand changed the states");
    scene = 1, scene_recall(1), hr_run(2);
    CHECK(slots[S_ENGINE].file == ff, "modules in states: after a swap by hand, state 2 didn't bring fm");
    scene = 0, scene_recall(0), hr_run(2);
    CHECK(slots[S_ENGINE].file == fp, "modules in states: the swap by hand wasn't kept: state 1 is pluck again");
    /* the panel's swap (SELECT on VOICE), then BACK: the module as it was, the states untouched */
    {
        uint32_t m0;
        stage(1), hr_run(3);
        CHECK(load_named("wavetable") && slots[S_ENGINE].file == file_of("wavetable"), "modules in states: no wavetable by SELECT");
        CHECK(scenes[1].file[S_ENGINE] == ff && scenes[1].nv[S_ENGINE], "modules in states: SELECT's swap cleared state 2");
        m0 = mod_pool_mark();
        bk_back(), hr_run(3);
        CHECK(slots[S_ENGINE].file == fp && mod_pool_mark() == m0, "modules in states: BACK after SELECT: %s, pool +%u",
              slots[S_ENGINE].desc ? slots[S_ENGINE].desc->name : "none", (unsigned)(mod_pool_mark() - m0));
    }
    /* a chord held goes across */
    midi_input(0x90, 60, 100), midi_input(0x90, 64, 100), hr_run(2);
    scene = 0, scene_recall(0), hr_run(4);
    for (n = 0, held = 0; n < 128; n++)
        held += sound_vel[n] != 0;
    CHECK(slots[S_ENGINE].file == fp && held == 2 && sound_vel[60] && sound_vel[64], "modules in states: the chord didn't go across (%u)", held);
    midi_input(0x80, 60, 0), midi_input(0x80, 64, 0), hr_run(2);
    /* back and forth: the pool doesn't grow */
    mark = mod_pool_mark();
    for (k = 0; k < 200; k++)
        scene = k & 1, scene_recall(k & 1), hr_run(1);
    CHECK(mod_pool_mark() == mark && slots[S_ENGINE].mem, "modules in states: 200 switches took %u bytes from the pool",
          (unsigned)(mod_pool_mark() - mark));
    /* saved: only the state with a module of its own says so; read back, the same */
    {
        static char t1[CFG_MAX], t2[CFG_MAX], line[48];
        unsigned n1, n2;
        char *at;
        scene = 0, scene_recall(0), hr_run(2);  /* live pluck (state 1); state 2 keeps fm */
        n1 = cfg_text(t1, sizeof t1, 1, 0, ~0u, 0, 1);
        snprintf(line, sizeof line, "\nm 1 %u fm\n", S_ENGINE);
        CHECK(strstr(t1, line) != 0, "modules in states: no m line for state 2's fm");
        snprintf(line, sizeof line, "\nm 0 %u ", S_ENGINE);
        CHECK(!strstr(t1, line), "modules in states: an m line for state 1 (it plays the live module)");
        cfg_from = t1, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
        track_use(0);
        CHECK(scenes[1].has_file >> S_ENGINE & 1 && scenes[1].file[S_ENGINE] == ff && scenes[0].file[S_ENGINE] == fp,
              "modules in states: read back, states keep %d %d", scenes[0].file[S_ENGINE], scenes[1].file[S_ENGINE]);
        n2 = cfg_text(t2, sizeof t2, 1, 0, ~0u, 0, 1);
        CHECK(n1 == n2 && !memcmp(t1, t2, n1), "modules in states: saved again, not the same");
        CHECK(park_has(trk, S_ENGINE, ff), "modules in states: read back, fm's room not made at the load");
        {
            uint32_t m = mod_pool_mark();
            scene = 1, scene_recall(1), hr_run(2);
            CHECK(mod_pool_mark() == m, "modules in states: the first switch after a load took from the pool");
        }
        CHECK(slots[S_ENGINE].file == ff, "modules in states: read back, state 2 doesn't bring fm");
        {                                   /* the estimate: the modules playing, not a waiting state's
                                             * (the owner, 2026-12-04: a dearest-state sum told little) */
            unsigned c_fm, c_pl, c_all, h0 = scenes[0].has_file, h1 = scenes[1].has_file;
            scenes[0].has_file = scenes[1].has_file = 0, c_fm = cost_table(0, 1);
            scenes[0].has_file = (uint8_t)h0, scene = 0, scene_recall(0), hr_run(2);
            scenes[0].has_file = 0, c_pl = cost_table(0, 1);
            scenes[0].has_file = (uint8_t)h0, scenes[1].has_file = (uint8_t)h1, c_all = cost_table(0, 1);
            CHECK(c_fm != c_pl, "modules in states: fm and pluck cost the same (%u): the estimate test can't tell", c_fm);
            CHECK(c_all == c_pl, "modules in states: estimate %u with pluck playing (pluck %u, fm waiting %u)", c_all, c_pl, c_fm);
        }
        {                                   /* no room: the live module plays on, said */
            uint32_t left = hr_pool_left;
            unsigned q;
            for (q = 0; q < NPARK; q++)
                if (trk->park_[S_ENGINE][q].file1 == ff + 1)
                    trk->park_[S_ENGINE][q].file1 = 0;
            hr_pool_left = 0;
            scene = 1, scene_recall(1), hr_run(2);
            CHECK(slots[S_ENGINE].file == fp && slots[S_ENGINE].mem && strstr(status, "no module room"),
                  "modules in states: no room: %s, '%s'", slots[S_ENGINE].desc ? slots[S_ENGINE].desc->name : "none", status);
            hr_pool_left = left;
            scene = 1, scene_recall(1), hr_run(2);
            CHECK(slots[S_ENGINE].file == ff, "modules in states: room again, no fm");
        }
        {                                   /* a parked module's block: "y", read back to the park */
            struct park *pk;
            unsigned q, got = 0;
            scene = 0, scene_recall(0), hr_run(2);
            for (q = 0; q < NPARK; q++)
                if (trk->park_[S_ENGINE][q].file1 == ff + 1)
                    pk = &trk->park_[S_ENGINE][q], memcpy(pk->blk, "\x01\xab", 2), pk->nblk = 2, got = 1;
            CHECK(got, "modules in states: fm not parked");
            n1 = cfg_text(t1, sizeof t1, 1, 0, ~0u, 0, 1);
            snprintf(line, sizeof line, "\ny 1 %u 01ab\n", S_ENGINE);
            CHECK(strstr(t1, line) != 0, "modules in states: no y line for the parked fm's block");
            cfg_from = t1, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
            track_use(0);
            for (q = 0, got = 0; q < NPARK; q++)
                got |= trk->park_[S_ENGINE][q].file1 == ff + 1 && trk->park_[S_ENGINE][q].nblk == 2
                       && !memcmp(trk->park_[S_ENGINE][q].blk, "\x01\xab", 2);
            CHECK(got, "modules in states: the y line not read back into the park");
            n2 = cfg_text(t2, sizeof t2, 1, 0, ~0u, 0, 1);
            CHECK(n1 == n2 && !memcmp(t1, t2, n1), "modules in states: with a y line, saved again not the same");
        }
        /* a song from before (no m lines) saves without any */
        for (at = t1; (at = strstr(at, "\nm ")) != 0; )
            memset(at + 1, '#', strcspn(at + 1, "\n")), at++;   /* ("#...": a line the loader skips) */
        cfg_from = t1, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
        track_use(0);
        n2 = cfg_text(t2, sizeof t2, 1, 0, ~0u, 0, 1);
        CHECK(!strstr(t2, "\nm "), "modules in states: a song with no m lines gained one");
        CHECK(scenes[1].file[S_ENGINE] == slots[S_ENGINE].file, "modules in states: an old song's state isn't on the live module");
        /* a state's module the disk hasn't: kept by name, saved again */
        snprintf(line, sizeof line, "\nm 1 %u fm\n", S_ENGINE);
        n1 = cfg_text(t1, sizeof t1, 1, 0, ~0u, 0, 1);
        scenes[1].file[S_ENGINE] = ff, scene_recall(0);
        n1 = cfg_text(t1, sizeof t1, 1, 0, ~0u, 0, 1);
        at = strstr(t1, line);
        CHECK(at != 0, "modules in states: no m line to make missing");
        if (at) {
            memcpy(at + 7 + (S_ENGINE > 9), "zz", 2);   /* "\nm 1 1 fm" -> "\nm 1 1 zz" */
            cfg_from = t1, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
            track_use(0);
            CHECK(scenes[1].file[S_ENGINE] == -1 && !strcmp(scenes[1].mname[S_ENGINE], "zz"), "modules in states: a missing one not kept (%d %s)",
                  scenes[1].file[S_ENGINE], scenes[1].mname[S_ENGINE]);
            n2 = cfg_text(t2, sizeof t2, 1, 0, ~0u, 0, 1);
            snprintf(line, sizeof line, "\nm 1 %u zz\n", S_ENGINE);
            CHECK(strstr(t2, line) != 0, "modules in states: a missing one not saved again");
            scene = 1, scene_recall(1), hr_run(2);
            CHECK(!slots[S_ENGINE].mem && !strcmp(slots[S_ENGINE].missing, "zz"), "modules in states: a missing one's state didn't say so");
            scene = 0, scene_recall(0), hr_run(2);
            CHECK(slots[S_ENGINE].file == fp, "modules in states: back from a missing one");
        }
    }
    /* a send isn't a state's */
    fx = file_of("chorus");
    if (fx >= 0) {
        int sf = slots[S_FX2].file;
        scenes[1].has_file |= 1u << S_FX2, scenes[1].file[S_FX2] = (int16_t)fx;
        scene = 1, scene_recall(1), hr_run(2);
        CHECK(slots[S_FX2].file == sf, "modules in states: a state switched T1's send");
    }
    /* the five states the panel reaches, five VOICEs, and a sixth by hand: the park holds them all,
     * so launching round and round takes nothing more (the owner, 2026-12-04: no limit to mention) */
    {
        static const char *const nm[6] = { "pluck", "fm", "wavetable", "polysaw", "fm2", "mallet" };
        __typeof__(scenes[0]) k5[5];
        int f6[6];
        unsigned j, r;
        uint32_t m;
        for (j = 0; j < 6; j++)
            f6[j] = file_of(nm[j]);
        CHECK(f6[2] >= 0 && f6[3] >= 0 && f6[4] >= 0 && f6[5] >= 0, "modules in states: no six engines for the park test");
        for (j = 0; j < 5; j++)
            k5[j] = scenes[j];
        for (j = 0; j < 5; j++) {
            slot_change(S_ENGINE, f6[j]), hr_run(2);
            scene = j, scene_store(j);
        }
        slot_change(S_ENGINE, f6[5]), hr_run(2);    /* by hand, kept in no state */
        for (r = 0; r < 2; r++)
            for (j = 0; j < 5; j++)
                scene = j, scene_recall(j), hr_run(2);
        m = mod_pool_mark();
        for (r = 0; r < 10; r++)
            for (j = 0; j < 5; j++) {
                scene = j, scene_recall(j), hr_run(2);
                CHECK(slots[S_ENGINE].file == f6[j], "modules in states: state %u didn't bring %s", j + 1, nm[j]);
            }
        CHECK(mod_pool_mark() == m, "modules in states: five states and one by hand: the pool grew %u bytes",
              (unsigned)(mod_pool_mark() - m));
        for (j = 2; j < 5; j++)
            scenes[j] = k5[j];
    }
    scenes[0] = keep[0], scenes[1] = keep[1], scene = 0;
    slots[S_ENGINE].file = was_f, slots[S_ENGINE].nvalues = 0;
    reload_all(), hr_run(5);
    track_use(focus_track);
}

/* A state's own module's values in a song (ROADMAP, modules in states: what was left): saved with
 * that module's names ("o j s a|b|..."), so they load by name in a module changed since; never
 * trimmed or matched by the live module's defaults and names. Live fm, state 2 pluck. */
static void name_swap(char *at)             /* "x j s a|b|rest" (or "n s a|b|"): to "b|a|rest" */
{
    char *a = strchr(at, ' '), *b, *c, tmp[32];
    unsigned la, lb;
    a = strchr(a + 1, ' ') + 1;
    if (at[0] != 'n')
        a = strchr(a, ' ') + 1;
    b = strchr(a, '|') + 1, c = strchr(b, '|');
    la = (unsigned)(b - 1 - a), lb = (unsigned)(c - b);
    memcpy(tmp, a, la);
    memmove(a, b, lb), a[lb] = '|', memcpy(a + lb + 1, tmp, la);
}
static void state_names_test(void)
{
    int fp = file_of("pluck"), ff = file_of("fm"), was_f;
    static char t1[CFG_MAX], t2[CFG_MAX], line[48];
    static float want[MAX_VALUES];
    const struct mod_desc *dp, *df;
    unsigned n1, k, np, i, cut = MAX_VALUES, bad = 0;
    char *at;
    __typeof__(scenes[0]) keep[2];
    focus_track = 0, track_use(0);
    keep[0] = scenes[0], keep[1] = scenes[1];
    was_f = slots[S_ENGINE].file;
    if (ui.running)
        play_stop(), hr_run(50);
    slots[S_ENGINE].file = fp, slots[S_ENGINE].nvalues = 0;
    reload_all(), hr_run(5);
    track_use(0);
    dp = slots[S_ENGINE].desc, np = dp->nparams;
    slot_change(S_ENGINE, ff), hr_run(2);
    df = slots[S_ENGINE].desc;
    CHECK(np <= df->nparams, "state names: pluck has more parameters than fm (%u, %u)", np, df->nparams);
    /* pluck's values: its own defaults, but from `cut` on fm's defaults there (in pluck's range, one
     * at least not pluck's own): a song trimming by fm's defaults dropped those */
    for (i = np; i-- > 0;) {
        float d = df->params[i].def;
        if (!(d >= dp->params[i].min && d <= dp->params[i].max))
            break;
        if (d != dp->params[i].def)
            cut = i;
    }
    CHECK(cut < np, "state names: no value of pluck's can be fm's default and not its own");
    for (i = 0; i < np; i++)
        want[i] = i >= cut ? df->params[i].def : dp->params[i].def;
    scene = 0, scene_store(0);              /* state 1: fm (live) */
    slot_change(S_ENGINE, fp), hr_run(2);
    for (i = 0; i < np; i++)
        slot_set(S_ENGINE, i, slots[S_ENGINE].value[i] = want[i]);
    scene = 1, scene_store(1);              /* state 2: pluck, its own */
    scene = 0, scene_recall(0), hr_run(2);
    CHECK(slots[S_ENGINE].file == ff, "state names: state 1 isn't fm");
    n1 = cfg_text(t1, sizeof t1, 1, 0, ~0u, 0, 1);
    cfg_from = t1, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
    track_use(0);
    scene = 1, scene_recall(1), hr_run(2);
    for (i = 0; i < np; i++)
        bad += slots[S_ENGINE].value[i] != want[i];
    CHECK(slots[S_ENGINE].file == fp && !bad, "state names: state 2's pluck read back with %u values changed (fm's defaults from %u)",
          bad, cut);
    /* its names saved; read back from swapped names, the values follow them */
    want[0] = 20, want[1] = 70;
    slot_set(S_ENGINE, 0, slots[S_ENGINE].value[0] = 20), slot_set(S_ENGINE, 1, slots[S_ENGINE].value[1] = 70);
    scene_store(1);
    scene = 0, scene_recall(0), hr_run(2);
    n1 = cfg_text(t1, sizeof t1, 1, 0, ~0u, 0, 1);
    snprintf(line, sizeof line, "\no 1 %u %s|%s|", S_ENGINE, dp->params[0].name, dp->params[1].name);
    at = strstr(t1, line);
    CHECK(at != 0, "state names: no o line for state 2's pluck");
    memcpy(t2, t1, n1 + 1);
    name_swap(t2 + (at - t1) + 1);
    cfg_from = t2, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
    track_use(0);
    scene = 1, scene_recall(1), hr_run(2);
    CHECK(slots[S_ENGINE].value[0] == 70 && slots[S_ENGINE].value[1] == 20,
          "state names: by its names, state 2's pluck %g %g (70 20)", slots[S_ENGINE].value[0], slots[S_ENGINE].value[1]);
    /* the live module's names changed (fm's first two swapped): state 2's pluck untouched */
    snprintf(line, sizeof line, "\nn %u ", S_ENGINE);
    at = strstr(t1, line);
    CHECK(at != 0, "state names: no n line for fm");
    memcpy(t2, t1, n1 + 1);
    name_swap(t2 + (at - t1) + 1);
    cfg_from = t2, cfg_from_n = n1, cfg_load(0), reload_all(), hr_run(5);
    track_use(0);
    CHECK(scenes[1].nv[S_ENGINE] >= 2 && scenes[1].v[S_ENGINE][0] == 20 && scenes[1].v[S_ENGINE][1] == 70,
          "state names: fm's names moved state 2's pluck values (%u: %g %g)", scenes[1].nv[S_ENGINE],
          scenes[1].v[S_ENGINE][0], scenes[1].v[S_ENGINE][1]);
    scene = 1, scene_recall(1), hr_run(2);
    for (i = 0, k = 0; i < np; i++)
        k += slots[S_ENGINE].value[i] != want[i];
    CHECK(slots[S_ENGINE].file == fp && !k, "state names: state 2's pluck after fm's names moved: %u values changed", k);
    scenes[0] = keep[0], scenes[1] = keep[1], scene = 0;
    slots[S_ENGINE].file = was_f, slots[S_ENGINE].nvalues = 0;
    reload_all(), hr_run(5);
    track_use(focus_track);
}

static void hand_morph(void)
{
    struct slot *sl;
    __typeof__(sets[0]) keep[2] = { sets[0], sets[1] };
    int a = -1, on0 = set_on, was_f = slots[S_ENGINE].file;
    unsigned i, f, t, kb10 = 8 * (10 % 5) + 5 + 10 / 5, kb11 = 8 * (11 % 5) + 5 + 11 / 5;
    float lo, hi, v;
    int was_run = ui.running != 0;
    focus_track = 0, track_use(0);
    if (ui.running)                         /* stopped: launches at once, not at the grid */
        play_stop(), hr_run(50);
    CHECK(!ui.running, "morph: the transport plays (the test wants launches at once)");
    for (f = 0; f < nfiles && strcmp(files[f].title, "pluck"); f++)
        ;
    CHECK(f < nfiles, "morph: no pluck");
    slots[S_ENGINE].file = (int)f, slots[S_ENGINE].nvalues = 0;
    reload_all(), hr_run(5);
    sl = &slots[S_ENGINE];
    CHECK(sl->mem, "morph: no engine");
    for (i = 0; i < sl->nvalues && a < 0; i++)
        if (sl->desc->params[i].curve == MOD_LIN && sl->desc->params[i].max > sl->desc->params[i].min && !pflags(sl->desc, i))
            a = (int)i;
    CHECK(a >= 0, "morph: no linear parameter");
    lo = sl->desc->params[a].min, hi = sl->desc->params[a].max;
    slot_set(S_ENGINE, (unsigned)a, sl->value[a] = lo), scene_store(0);
    slot_set(S_ENGINE, (unsigned)a, sl->value[a] = hi), scene_store(1);
    scene_recall(0), scene = 0, morph.on = 0;
    for (t = 0; t < NTRACKS; t++) {         /* scene 1: T1's state 1; scene 2: its state 2 */
        tracks[t].deviated = 0;
        sets[0].state[t] = sets[1].state[t] = (uint8_t)tracks[t].scene_;
        sets[0].mute[t] = sets[1].mute[t] = (uint8_t)tracks[t].scene_mute;
    }
    sets[0].state[0] = 0, sets[1].state[0] = 1, sets[0].used = sets[1].used = 1, set_on = 0;
    face(UI_SET_FACE), hr_run(5);           /* (latched: OK alone takes it; TRACKS + OK is the set) */
    hr_key_down(kb11), hr_run(5);
    CHECK(scene == 0 && sl->value[a] == lo, "morph: scene 2 launched on its press (state %u, %g)", scene, sl->value[a]);
    hr_turn(ENC_1, 3), hr_run(5);
    v = sl->value[a];
    CHECK(scene == 0 && v > lo && v < hi, "morph: a turn didn't move toward scene 2 (state %u, %g of %g-%g)", scene, v, lo, hi);
    hr_key_up(kb11), hr_run(5);
    CHECK(scene == 0 && sl->value[a] == v && set_on == 0, "morph: letting go launched or moved it (state %u, %g, scene %d)",
          scene, sl->value[a], set_on);
    hr_press(B_OK), hr_run(5);
    CHECK(scene == 1 && sl->value[a] == hi && set_on == 1, "morph: OK didn't take scene 2 (state %u, %g, scene %d)",
          scene, sl->value[a], set_on);
    CHECK(scene_val(&scenes[0], S_ENGINE, (unsigned)a) == lo, "morph: state 1 kept the in-between value %g",
          scene_val(&scenes[0], S_ENGINE, (unsigned)a));
    hr_key_down(kb10), hr_run(5);
    CHECK(scene == 1, "morph: scene 1 launched on its press");
    hr_key_up(kb10), hr_run(5);
    CHECK(scene == 0 && sl->value[a] == lo && set_on == 0, "morph: scene 1 not launched on its release (state %u, %g)", scene, sl->value[a]);
    face(UI_SOUND_FACE), hr_run(5);
    sets[0] = keep[0], sets[1] = keep[1], set_on = on0;
    slots[S_ENGINE].file = was_f, slots[S_ENGINE].nvalues = 0, reload_all(), hr_run(5);
    if (was_run)
        play_stop(), hr_run(50);
}

/* MIX holds what you play with on one knob page; the wiring, set once (the track's MIDI in and
 * out, its wheel and pressure), is on the list page after it (PLAN 4.3; it was on Setup's track
 * pages, the user 2026-11-12), and it is the focused track's. */
static void wiring_in_setup(void)
{
    static const uint8_t moved[] = { X_WHL_TO, X_WHL_AMT, X_PRS_TO, X_PRS_AMT, X_INCH, X_MOUT, X_MOUT_CH, X_PGM };
    unsigned i, j, on_knobs, in_list;
    unsigned st = ui.focus;
    float was0, was1;
    CHECK(MIX_PAGES == 2, "wiring: MIX has %u pages, not 2 (phase 6: one knob page, then the list)", (unsigned)MIX_PAGES);
    for (i = 0; i < sizeof moved; i++) {
        for (j = 0, on_knobs = 0; j < sizeof mix_map || j < sizeof set_map; j++)
            on_knobs |= (j < sizeof mix_map && mix_map[j] == moved[i]) | (j < sizeof set_map && set_map[j] == moved[i]);
        for (j = 0, in_list = 0; j < sizeof track_list; j++)
            in_list |= track_list[j] == moved[i];
        CHECK(!on_knobs && in_list, "wiring: %s on a knob page %u, on the track's list %u", mix_params[moved[i]].name, on_knobs, in_list);
    }
    track_use(0), was0 = mix[X_MOUT_CH];
    focus_track = 1, track_use(1), was1 = mix[X_MOUT_CH];
    stage(4), hr_run(5);
    CHECK(mix_goto(X_MOUT_CH) == 0 && list_page() && !set_paged, "wiring: midi out not on the track's list");
    hr_run(60);
    CHECK(strstr(sc_sig[2], "T2 list"), "wiring: the list's title: %s", sc_sig[2]);
    hr_turn(ENC_1, mix[X_MOUT_CH] < 16 ? 1 : -1), hr_run(5);
    CHECK(mix[X_MOUT_CH] != was1, "wiring: the list's turn didn't reach T2's midi out (%g)", mix[X_MOUT_CH]);
    track_use(0);
    CHECK(mix[X_MOUT_CH] == was0, "wiring: the list's turn on T2 moved T1's midi out (%g, was %g)", mix[X_MOUT_CH], was0);
    track_use(1), mix[X_MOUT_CH] = was1;
    ui.focus = st, mix_page = 0;
    focus_track = 0, track_use(0), hr_run(5);
}

/* The screen keeps room for this 16th's peak or the next's (ui_room): the next after a bar's
 * last 16th is the downbeat, not a step past the bar's end. It looked at step 16 of a 4/4 bar,
 * never heard, so the downbeat's chords found the screen drawing: two late blocks at a
 * downbeat, now and then (perf_check, 2026-11-12, latelog: 93.1.01 and 147.1.01). */
static void peak_steps(void)
{
    static const unsigned meter[] = { 4, 7, 8, 3 }, unit[] = { 4, 8, 4, 4 }, steps[] = { 16, 14, 32, 12 };
    unsigned i, was_m = host_time.meter, was_u = host_time.unit;
    for (i = 0; i < 4; i++) {
        unsigned bar = (unit[i] == 8 ? CLOCK_PPQN / 2 : CLOCK_PPQN) * meter[i], last;
        host_time.meter = meter[i], host_time.unit = unit[i];
        last = peak_step(bar - 1);
        CHECK(last == steps[i] - 1, "peak steps: %u/%u's last 16th is step %u", meter[i], unit[i], last);
        CHECK(peak_next(last) == 0, "peak steps: after %u/%u's last 16th comes step %u, not the downbeat",
              meter[i], unit[i], peak_next(last));
        CHECK(peak_next(0) == 1, "peak steps: after %u/%u's downbeat, %u", meter[i], unit[i], peak_next(0));
    }
    host_time.meter = was_m, host_time.unit = was_u;
}

/* NO + OK (UI_PANIC) quiets the unit (the review 2.5): every track's notes end, not
 * only the focused one's, and a drone engine, which sounds with no notes, is muted (a live mute). */
static void panic_quiet(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++)
        tracks[t].muted = tracks[t].live_mute = tracks[t].scene_mute = 0, tracks[t].gated = 0, tracks[t].gain = 1;
    solo_t = -1;
    track_use(0);
    slots[S_ENGINE].file = find_file("wind", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
    swap_slot(S_ENGINE);
    track_use(1);
    slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
    swap_slot(S_ENGINE);
    route(0x90, 60, 100);                   /* a note held on track 2 */
    track_use(focus_track = 0);
    hr_run(1500);
    CHECK(hr_peak > 1e-3, "panic: nothing sounding before (%g)", hr_peak);
    /* the track strip's meters (screen v2): each track's own peak, after its level and mute */
    CHECK(trk_peak[0] > 1e-3 && trk_peak[1] > 1e-3 && trk_peak[2] < 1e-6, "strip: the tracks' peaks %g %g %g",
          trk_peak[0], trk_peak[1], trk_peak[2]);
    with(B_NO, B_OK);
    hr_run(8000);                           /* (wind swells away over its swell) */
    hr_run(300);
    CHECK(hr_peak < 1e-4, "panic: still sounding after NO + OK (%g): track 1 muted %u, track 2's note",
          hr_peak, tracks[0].muted);
    CHECK(tracks[0].muted && tracks[0].live_mute && !tracks[1].muted, "panic: the drone track not muted, or the other muted");
    CHECK(trk_peak[0] < 1e-4, "strip: the muted drone still metered (%g)", trk_peak[0]);
    CHECK(!strcmp(status, "notes off, 1 drone muted"), "panic: the status line: %s", status);
    {                                       /* TAP + OK: all on again, the drone back */
        for (t = 0; t < NTRACKS; t++)
            tracks[t].live_mute = tracks[t].scene_mute = 0, mute_apply(t);
        hr_run(4000);
        CHECK(hr_peak > 1e-3 && !tracks[0].muted, "panic: the drone not back after unmuting (%g)", hr_peak);
    }
    track_use(1);
    slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
    track_use(0);
    slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
    track_use(focus_track);
    hr_run(100);
}

/* Bounce (docs/BOUNCE.md, bounce.h): two drones recorded for 2 bars from the next bar, then
 * swapped at the bar for a loop on T5: the sources emptied, the loop playing from the bar's
 * frame, bus A fed (T3 outside the bounce uses it, the sources' levels differ), bus B baked; no
 * jump at the swap; the loop starts again on its bars; stopping the transport calls one off. */
static void bounce_drone(unsigned t, const char *name, float send)
{
    track_clear_quiet(t);
    slots[S_ENGINE].file = find_file(name, MOD_ENGINE);
    swap_slot(S_ENGINE);
    CHECK(slots[S_ENGINE].mem, "bounce: %s not loaded on T%u", name, t + 1);
    trk->level = 70, trk->pan = 0, trk->send = send, trk->send2 = 0;
}
static float out_jump(void)                 /* the block's largest step from frame to frame */
{
    static float last;
    float j = 0;
    unsigned i;
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float x = hr_out_block[2 * i] / 2147483648.0f, d = fabsf(x - last);
        j = d > j ? d : j, last = x;
    }
    return j;
}
/* A bounce among a track's states (the owner, 2026-12-04: "one bounce per state, and states
 * without a bounce still use the base synth?"): T1 a synth with a knob lane, kept as states 1 and
 * 2; bounced in place (KEEP + its black key's arm); the bounce kept as state 1. State 2 then
 * brings the synth back at once (parked, as a swap by hand leaves it), with its lane, and state 1
 * the loop again. Each failure is said, then counted. */
static unsigned lane_pts(unsigned l);
static void bounce_states_test(void)
{
    unsigned n, lim, bad = 0, run = ui.running != 0, i;
    int wf, lf;
    uint16_t lt;
    __typeof__(scenes[0]) keep0, keep1;
    if (!ui.running)
        play_stop(), hr_run(20);
    for (n = 0; n < NTRACKS; n++)
        track_clear_quiet(n), tracks[n].send = tracks[n].send2 = 0, tracks[n].live_mute = tracks[n].scene_mute = 0, mute_apply(n);
    bounce_drone(0, "wind", 0);
    track_use(focus_track = 0);
    wf = slots[S_ENGINE].file;
    keep0 = scenes[0], keep1 = scenes[1];
    lt = (uint16_t)tgt(S_ENGINE, 0);        /* a knob's lane on the synth: eight points */
    trk->lanes_.tgt[0] = lt;
    for (i = 0; i < 8; i++)
        trk->lanes_.v[0][i] = trk->lanes_.v[0][i] == LANE_EMPTY ? 0 : trk->lanes_.v[0][i];
    CHECK(lane_pts(0) >= 8, "bounce in states: no lane to keep (%u points)", lane_pts(0));
    scene = 1, scene_store(1);
    scene = 0, scene_store(0);
    CHECK(scenes[1].lanes.tgt[0] == lt && (scenes[1].has_file >> S_ENGINE & 1) && scenes[1].file[S_ENGINE] == wf,
          "bounce in states: state 2 didn't keep the synth and its lane");
    hr_run(200);
    lim = 4 * bar_frames_now() / BLOCK_FRAMES + 100;
    CHECK(bounce_arm(1, 1, 0), "bounce in states: not armed (%s)", status);
    for (n = 0; n < lim && (bnc.st != BN_IDLE || slots[S_ENGINE].desc != &loop_desc); n++)
        hr_block(), track_use(0);
    CHECK(slots[S_ENGINE].desc == &loop_desc, "bounce in states: T1 not the loop (%u blocks, %s)", n, status);
    lf = slots[S_ENGINE].file;
    scene = 0, scene_store(0);              /* KEEP + state 1: the bounce is state 1's */
    CHECK(scenes[0].file[S_ENGINE] == lf, "bounce in states: state 1 didn't keep the loop");
    if (scenes[1].lanes.tgt[0] != lt)
        printf("  bounce in states: the bounce cleared state 2's lane\n"), bad++;
    if (!park_has(trk, S_ENGINE, wf))
        printf("  bounce in states: the synth freed, not parked: state 2 loads it at its launch\n"), bad++;
    {
        unsigned late = audio_late;
        scene = 1, scene_recall(1), hr_run(20);
        CHECK(slots[S_ENGINE].file == wf && slots[S_ENGINE].mem, "bounce in states: state 2 didn't bring the synth back (%d)",
              slots[S_ENGINE].file);
        if (trk->lanes_.tgt[0] != lt)
            printf("  bounce in states: state 2 came back without its lane\n"), bad++;
        if (audio_late != late)
            printf("  bounce in states: state 2's launch made %u late blocks\n", audio_late - late), bad++;
    }
    scene = 0, scene_recall(0), hr_run(20);
    CHECK(slots[S_ENGINE].desc == &loop_desc && ((struct loop_state *)slots[S_ENGINE].mem)->id >= 0,
          "bounce in states: state 1 didn't bring the loop back");
    scenes[0] = keep0, scenes[1] = keep1, scene = 0;
    for (n = 0; n < NTRACKS; n++)
        track_clear_quiet(n);
    track_use(focus_track = 0);
    if (!run)
        play_stop(), hr_run(20);
    CHECK(!bad, "bounce in states: %u of the above", bad);
}
static void bounce_test(void)
{
    unsigned t, n, used0 = pool_bytes_used(), run = ui.running != 0;
    float before = 0, at = 0;
    unsigned lim;
    uint32_t first;
    struct loop_state *ls;
    const struct pool_sample *d;
    if (!ui.running)
        play_stop(), hr_run(20);
    for (t = 0; t < NTRACKS; t++)
        track_clear_quiet(t), tracks[t].send = tracks[t].send2 = 0, tracks[t].live_mute = tracks[t].scene_mute = 0, mute_apply(t);
    bounce_drone(0, "wind", 0);
    bounce_drone(1, "drone", 30);
    bounce_drone(2, "rain", 20);
    track_use(focus_track = 0);
    hr_run(500);
    lim = 6 * bar_frames_now() / BLOCK_FRAMES + 100;     /* bars enough for any wait here */
    /* a shared bus is fed whenever the sources send to it, equal levels too (2026-12-06), and
     * left at 0 with no stem when they send nothing */
    CHECK(bounce_arm(2, 2, -1) && bnc.treat[0] == BT_FED, "bounce: T2 alone (send 30), bus A %u", bnc.treat[0]);
    bnc.st = BN_IDLE;
    CHECK(bounce_arm(1, 2, -1) && bnc.treat[0] == BT_AVG && bnc.lvl[0] == 0, "bounce: T1 alone (send 0), bus A %u",
          bnc.treat[0]);
    bnc.st = BN_IDLE;
    CHECK(bounce_arm(3, 2, -1), "bounce: not armed (%s)", status);
    CHECK(bnc.dest == 4 && bnc.treat[0] == BT_FED && bnc.treat[1] == BT_BAKED,
          "bounce: to T%d, bus A %u, B %u", bnc.dest + 1, bnc.treat[0], bnc.treat[1]);
    for (n = 0; n < lim && bnc.swap_at < 0; n++) {
        hr_block();
        if (bnc.swap_at < 0) {
            float j = out_jump();
            before = bnc.st == BN_REC && j > before ? j : before;
        }
    }
    CHECK(bnc.swap_at >= 0, "bounce: no swap (%u blocks, state %u, %s)", n, bnc.st, status);
    at = out_jump();
    printf("  bounce: a bar %u frames (%.0f BPM); the largest step %.4f while recording, ",
           bar_frames_now(), host_time.bpm, before);
    printf("at the swap (frame %d of its block) ", bnc.swap_at);
    hr_block();
    at = fmaxf(at, out_jump());
    printf("%.4f\n", at);
    CHECK(at < 2 * before + 0.01f, "bounce: a jump at the swap (%.4f; %.4f while recording)", at, before);
    CHECK(!track_has(0) && !track_has(1) && track_has(2), "bounce: the sources not emptied, or T3 gone");
    CHECK(tracks[4].slots_[S_ENGINE].desc == &loop_desc, "bounce: T5 is not the loop");
    CHECK(cost_slot(&tracks[4].slots_[S_ENGINE], track_lim(4)) <= 25, "bounce: the loop costed %u tenths",
          cost_slot(&tracks[4].slots_[S_ENGINE], track_lim(4)));
    CHECK(strstr(status, "T5: mix ") && strstr(status, "RAM only"), "bounce: the song's first says not where it lives: %s", status);
    ls = tracks[4].slots_[S_ENGINE].mem;
    CHECK(ls->id >= 0, "bounce: the loop names no take");
    first = pool.s[ls->id].num;
    d = &pool.s[ls->id];
    CHECK(d->bars == 2 && fabsf((float)d->frames - 2.0f * bar_frames_now()) <= 2 && d->link[0] >= 0 && d->link[1] < 0
          && pool.s[d->link[0]].frames == d->frames && !strncmp(d->name, "mix ", 4),
          "bounce: the take: %s, %u bars, %u frames (a bar %u), feeds %d %d", d->name, d->bars, d->frames,
          bar_frames_now(), d->link[0], d->link[1]);
    CHECK(tracks[4].send == 0 && tracks[4].level == 100, "bounce: T5's send A %g (fed: 0), level %g", tracks[4].send, tracks[4].level);
    {                                       /* the feed: mono, both sides alike; stereo (forced) plays its sides */
        CHECK(pool.s[d->link[0]].ch == 1, "bounce: feed A %u channels", pool.s[d->link[0]].ch);
        hr_block();
        for (n = 0; n < BLOCK_FRAMES && loop_feed[4][0][0][n] == loop_feed[4][0][1][n]; n++)
            ;
        CHECK(n == BLOCK_FRAMES, "bounce: a mono feed's sides differ (frame %u)", n);
    }
    for (n = 0; n < lim && ls->bar < 2; n++)   /* its second bar tick: it starts again there */
        hr_block();
    CHECK(ls->bar == 2 && bar_at >= 0 && ls->pos == BLOCK_FRAMES - (unsigned)bar_at,
          "bounce: the loop not started again on its bar (bar %u, at %d, pos %u)", ls->bar, bar_at, ls->pos);
    /* its phase: the bar it came in on, so after a stop (back to bar 1) and PLAY it plays on the
     * bars it was recorded on; phase 1 here: bar 1 plays its second bar (the owner, 2026-12-06) */
    CHECK(ls->phase == bnc.swap_bar % 2 && tracks[4].slots_[S_ENGINE].value[1] == (float)ls->phase,
          "bounce: the loop's phase %u (came in on the song's bar %u)", ls->phase, bnc.swap_bar);
    {
        unsigned ph = ls->phase;
        track_use(4), slots[S_ENGINE].value[1] = 1, slot_set(S_ENGINE, 1, 1), track_use(focus_track);
        play_stop(), hr_run(20);
        CHECK(!clk.running, "bounce: not stopped");
        hr_press(B_PLAY);
        for (n = 0; n < lim && (!clk.running || ls->fresh); n++)
            hr_block();
        CHECK(bar_no == 0 && ls->bar == 1 && ls->pos >= d->frames / 2 && ls->pos <= d->frames / 2 + BLOCK_FRAMES,
              "bounce: phase 1 from bar 1: bar %u, pos %u of %u (song bar %u)", ls->bar, ls->pos, d->frames, bar_no);
        for (n = 0; n < lim && ls->bar < 2; n++)   /* its end: from its start on the song's bar 2 */
            hr_block();
        CHECK(bar_no == 1 && ls->pos == BLOCK_FRAMES - (unsigned)bar_at, "bounce: phase 1: bar 2 not its start (pos %u)", ls->pos);
        track_use(4), slots[S_ENGINE].value[1] = (float)ph, slot_set(S_ENGINE, 1, (float)ph), track_use(focus_track);
    }

    /* saving with a loop (phase 7, A6): with no USB stick KEEP asks first; with one it writes the
     * take and its feed to the stick's LOOPS/ as WAV; a second KEEP writes nothing new; with no
     * room it asks first (NO: nothing written; OK: the song without them); a take gone from RAM
     * (a power cycle) comes back from its file, bit for bit */
    {
        unsigned w = hr_disk_writes, nb = d->frames, fid = d->link[0], fnum = pool.s[fid].num;
        static float a0[2][200000], a1[2][200000];
        int id;
        track_use(focus_track = 4);
        CHECK(!strcmp(slot_label(S_ENGINE), "loop RAM"), "bounce: T5's box says %s", slot_label(S_ENGINE));
        track_use(focus_track = 0);
        CHECK(loops_unsaved() == 0x10, "bounce: unsaved loops %#x", loops_unsaved());
        CHECK(nb <= 200000, "bounce: the take too long for the test (%u)", nb);
        pool_read(ls->id, 0, nb, a0[0], a0[1]);
        hr_keep(), hr_run(5);        /* no stick: asked, as before */
        CHECK(save_asked == 2 && !strcmp(status, "no stick: skip loop T5? OK / NO") && hr_disk_writes == w,
              "bounce: SAVE with a loop, no stick: %d, %s", save_asked, status);
        hr_press(B_NO), hr_run(5);
        {                                   /* a stick: the test disk's copy, its modules deleted for room */
            DIR dd;
            FILINFO fi;
            char p[40];
            hr_stick = malloc((size_t)hr_disk_n * 512), hr_stick_n = hr_disk_n;
            memcpy(hr_stick, hr_disk, (size_t)hr_disk_n * 512);
            CHECK(loops_stick(), "bounce: the stick not mounted");
            if (f_opendir(&dd, "0:/SHUTTLE/MODULES") == FR_OK) {
                while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
                    snprintf(p, sizeof p, "0:/SHUTTLE/MODULES/%s", fi.fname), f_unlink(p);
                f_closedir(&dd);
            }
        }
        {                                   /* playing: the take written at the stop, the sound never
                                             * stopped for it (the review 2026-11-27, A5) */
            unsigned sil = hr_silences;
            CHECK(ui.running, "bounce: not playing at KEEP");
            hr_keep(), hr_run(5);
            CHECK(!save_asked && hr_silences == sil && loops_unsaved() && strstr(status, "loops at the stop"),
                  "bounce: KEEP playing with a loop: %u silences, unsaved %#x (%s)", hr_silences - sil, loops_unsaved(), status);
            play_stop(), hr_run(20), keep_flush();  /* (the stop's flush, at once) */
        }
        CHECK(!save_asked && !loops_unsaved() && d->saved && pool.s[fid].saved, "bounce: KEEP with a loop: %s (unsaved %#x)",
              status, loops_unsaved());
        {                                   /* a WAV any tool reads: 16 bit, 48 kHz, its channels */
            FIL f;
            UINT r;
            uint8_t hd[44];
            char p[24];
            loop_path(p, d->num);
            CHECK(f_open(&f, p, FA_READ) == FR_OK && f_read(&f, hd, 44, &r) == FR_OK && r == 44 && !memcmp(hd, "RIFF", 4)
                  && !memcmp(hd + 8, "WAVEfmt ", 8) && hd[20] == 1 && hd[22] == d->ch && wav_u32(hd + 24) == 48000 && hd[34] == 16
                  && wav_u32(hd + 4) + 8 == f_size(&f), "bounce: %s is not a WAV of the take", p);
            f_close(&f);
        }
        w = hr_disk_writes;
        hr_keep(), hr_run(5);
        CHECK(strstr(status, "saved") && !strstr(status, "loop"), "bounce: a second KEEP wrote the loop again: %s", status);
        pool.s[ls->id].saved = 0, loops_force_full = 1, w = hr_disk_writes;
        hr_keep(), hr_run(5);
        CHECK(save_asked == 2 && !strcmp(status, "no room: skip loop T5? OK / NO") && hr_disk_writes == w,
              "bounce: SAVE with no room: %d, %s", save_asked, status);
        hr_press(B_NO), hr_run(5);
        CHECK(!save_asked && hr_disk_writes == w, "bounce: NO saved (%s)", status);
        hr_keep(), hr_run(5), hr_press(B_OK), hr_run(5);
        CHECK(!save_asked && (hr_disk_writes > w || keep_song || keep_take) && !strstr(status, "loop"), "bounce: OK did not go on to save (%s)", status);
        loops_force_full = 0, pool.s[ls->id].saved = 1;
        {                                   /* the power cycle: the take and its feed out of RAM */
            struct slot *e = &tracks[4].slots_[S_ENGINE];
            float v = e->value[0];
            uint32_t num = d->num;
            pool_free(fid), pool_free(ls->id);
            CHECK(pool_by_num(num) < 0 && pool_by_num(fnum) < 0, "bounce: the take still in RAM");
            track_use(4), e->desc->set_param(e->mem, 0, v), track_use(focus_track);
            id = pool_by_num(num);
            CHECK(id >= 0 && ls->id == id && pool.s[id].frames == nb && pool.s[id].bars == 2 && pool.s[id].link[0] >= 0
                  && pool.s[pool.s[id].link[0]].num == fnum && pool.s[id].saved, "bounce: the take not back from the disk (%d, %u frames)",
                  id, id >= 0 ? pool.s[id].frames : 0);
            if (id >= 0) {
                pool_read(id, 0, nb, a1[0], a1[1]);
                CHECK(!memcmp(a0[0], a1[0], nb * sizeof(float)) && !memcmp(a0[1], a1[1], nb * sizeof(float)),
                      "bounce: the take from the disk differs");
            }
            d = &pool.s[ls->id];
            {                               /* start-up: the next number past the disk's files */
                unsigned was = pool.letters;
                pool.letters = 0, loops_scan();
                CHECK(pool.letters > num && pool.letters > fnum, "bounce: after the scan, the next number %u, not past the files'",
                      pool.letters);
                pool.letters = was > pool.letters ? was : pool.letters;
            }
        }
    }

    if (!ui.running)                        /* (stopped above for KEEP's loops: playing again) */
        play_stop(), hr_run(5);
    /* the tempo lock: a change asks, MENU keeps it, OK unlocks (the loop runs free); back to
     * where it fits, locked again, and its next restart is a cut faded from the old run */
    {
        struct ui_action ta = { UI_TEMPO, 0, 0, 0, 0, 0 };
        float bpm = mix[X_TEMPO], cut = 0;
        unsigned saw = 0;
        CHECK(tempo_locked() && strstr(mix_label(X_TEMPO, bpm), "lk"), "tempo: not locked by the loop");
        ui_set_bpm(bpm * 1.1f), act(&ta);
        CHECK(mix[X_TEMPO] == bpm && tempo_asked && strstr(status, "OK unlocks"), "tempo: a change not asked (%g, %s)", mix[X_TEMPO], status);
        hr_press(B_NO), hr_run(2);
        CHECK(!tempo_asked && tempo_locked() && mix[X_TEMPO] == bpm, "tempo: MENU did not keep the lock");
        ui_set_bpm(bpm * 1.1f), act(&ta), hr_press(B_OK), hr_run(2);
        CHECK(!tempo_asked && !tempo_locked() && strstr(status, "tempo free"), "tempo: OK did not unlock (%s)", status);
        ui_set_bpm(bpm * 1.1f), act(&ta);
        CHECK(fabsf(mix[X_TEMPO] - bpm * 1.1f) < 0.2f && !tempo_locked() && !loops_fit(), "tempo: unlocked, not changed (%g)", mix[X_TEMPO]);
        for (n = 0; n < lim; n++)           /* free: no restart on its bars */
            hr_block(), saw |= ls->xf_pos >= 0;
        CHECK(!saw && hr_rms > 1e-4f, "tempo: free, the loop restarted (or went quiet)");
        ui_set_bpm(bpm), act(&ta);
        CHECK(tempo_locked() && strstr(status, "locked again"), "tempo: back where it fits, not locked (%s)", status);
        for (n = 0; n < lim && !saw; n++) {
            hr_block();
            if (ls->xf_pos >= 0 || saw)
                cut = fmaxf(cut, out_jump()), saw = 1;
            else
                out_jump();
        }
        hr_block(), cut = fmaxf(cut, out_jump());
        CHECK(saw && cut < 2 * before + 0.01f, "tempo: the relock's cut not faded (seen %u, step %.4f; %.4f recording)", saw, cut, before);
        printf("  tempo: the relock's cut, the largest step %.4f\n", cut);
    }

    /* an external clock: the loop doesn't wrap; its end fades out, then silence till its bar */
    {
        static float l[BLOCK_FRAMES], r[BLOCK_FRAMES];
        uint32_t len = pool.s[ls->id].frames;
        unsigned i, z = 1;
        track_use(4);
        ls->hold = 1, ls->pos = len - 32, ls->blk = 0, ls->restart = -1, ls->xf_pos = -1;
        loop_render(ls, l, r, BLOCK_FRAMES);
        for (i = 32; i < BLOCK_FRAMES; i++)
            z &= l[i] == 0 && r[i] == 0;
        CHECK(z && ls->pos >= len && fabsf(l[31]) <= 0.05f, "loop held: no gap past the end (%g)", l[31]);
        ls->hold = 0, ls->pos = 0, ls->blk = 0;
        track_use(focus_track);
    }
    hr_run(200);
    CHECK(hr_rms > 1e-4f, "bounce: the loop is silent (%g)", hr_rms);

    /* everything at once: every bus baked, one stem; then one called off by a stop */
    CHECK(bounce_arm(0x1F, 1, -1), "bounce: all not armed (%s)", status);
    CHECK(bnc.treat[0] == BT_BAKED && bnc.treat[1] == BT_BAKED && bnc.dest == 4, "bounce: all: %u %u to T%d",
          bnc.treat[0], bnc.treat[1], bnc.dest + 1);
    for (n = 0; n < lim && bnc.st != BN_IDLE; n++)
        hr_block();
    hr_block();                             /* (the sources fade out over the block after the swap) */
    ls = tracks[4].slots_[S_ENGINE].mem;
    CHECK(bnc.st == BN_IDLE && !track_has(2) && tracks[4].slots_[S_ENGINE].desc == &loop_desc && ls->id >= 0
          && pool.s[ls->id].link[0] < 0 && pool.s[ls->id].bars == 1, "bounce: all: %s", status);
    /* the reverb rang with the sources: its return shut (the loop holds that tail), not restarted;
     * a send into it opens it again */
    hr_run(2);
    CHECK(bus_hush[0] && bus_g[0] == 0 && tracks[0].slots_[S_FX2].quiet < FX_SLEEP,
          "bounce: the baked reverb not hushed (%u, %g, quiet %u)", bus_hush[0], bus_g[0], tracks[0].slots_[S_FX2].quiet);
    n = pool_bytes_used();
    bounce_drone(0, "wind", 0);
    trk->send = 50, hr_run(3);
    CHECK(!bus_hush[0] && bus_g[0] == 1, "bounce: a send did not open the hushed reverb");
    trk->send = 0;
    CHECK(pool_by_num(first) >= 0, "bounce: the first take gone before the next arm");
    CHECK(bounce_arm(1, 4, -1), "bounce: one not armed (%s)", status);
    CHECK(pool_by_num(first) >= 0, "bounce: the arm freed the first take (only recording may)");
    hr_press(B_NO), hr_run(5);
    CHECK(bnc.st == BN_IDLE && pool_by_num(first) >= 0, "bounce: an arm called off freed the first take (%s)", status);
    CHECK(bounce_arm(1, 4, -1), "bounce: one not armed again (%s)", status);
    while (bnc.st != BN_REC)
        hr_block();
    CHECK(pool_by_num(first) < 0 && pool_by_num(pool.s[ls->id].num) >= 0, "bounce: recording kept the first take (named by nothing)");
    hr_run(100);
    n = pool.s[bnc.id[0]].num;
    play_stop(), hr_run(20);
    CHECK(bnc.st == BN_IDLE && pool_by_num(n) < 0 && strstr(status, "called off"), "bounce: a stop: %u, %s", bnc.st, status);

    /* a loop naming a take neither the pool nor the disk has (a file deleted): never silent
     * without a word: "loop?" on its box, "gone" on its page, the status line once */
    {
        struct slot *e = &tracks[4].slots_[S_ENGINE];
        float was = e->value[0];
        unsigned f = focus_track;
        track_use(focus_track = 4);
        e->value[0] = (float)pool.letters + 50, e->desc->set_param(e->mem, 0, e->value[0]);  /* (none on the disk either) */
        hr_run(2);
        CHECK(!strcmp(slot_label(S_ENGINE), "loop?") && !strcmp(loop_label(0, e->value[0]), "gone")
              && strstr(status, "T5: loop missing"), "bounce: a missing take: %s, %s", slot_label(S_ENGINE), status);
        e->value[0] = was, e->desc->set_param(e->mem, 0, was);
        hr_run(2);
        CHECK(!strcmp(slot_label(S_ENGINE), "loop RAM") && !strcmp(loop_label(0, was), pool.s[ls->id].name),
              "bounce: the take back: %s", slot_label(S_ENGINE));
        track_use(focus_track = f);
    }

    /* the gesture: TRACKS held, hold black 1 and tap black 2 (a key group); KEEP + black 1 arms
     * it in place (D16: the loop on T2, the group's highest), again ends it at the next bar; BACK takes it back; NO calls one off */
    for (t = 0; t < NTRACKS; t++)
        track_clear_quiet(t), tracks[t].send = tracks[t].send2 = 0;
    bounce_drone(0, "wind", 0);
    bounce_drone(1, "drone", 0);
    track_use(focus_track = 0);
    play_stop(), hr_run(20);   /* (the stop above) */
    hr_down(B_TRACKS), hr_down(stage_btn[0]), hr_run(2), hr_down(stage_btn[1]), hr_run(2), hr_up(stage_btn[1]);
    hr_up(stage_btn[0]), hr_up(B_TRACKS), hr_run(2);
    CHECK(key_group == 3 && !set_focus, "bounce: the key group %u (the set %d)", key_group, set_focus);
    with_key(B_KEEP, 0), hr_run(2);
    CHECK(bnc.st == BN_ARMED && bnc.src == 3 && strstr(status, "bounce T1+T2 > T2 at the bar"),
          "bounce: the gesture: state %u, tracks %u, \"%s\"", bnc.st, bnc.src, status);
    for (n = 0; n < lim && bnc.st != BN_REC; n++)
        hr_block();
    hr_run(1000);
    CHECK(strstr(status, "bounce > T2 bar 1  KEEP+PLAY: end"), "bounce: recording says \"%s\"", status);
    {                                       /* in place, the loop's track was a source: no jump at the swap
                                             * (it once came in at the gain the source faded to, 0: a
                                             * click of 0.17 on the unit, 2026-11-17) */
        float rec_j = 0, swap_j = 0;
        out_jump();
        for (n = 0; n < 200; n++)
            hr_block(), rec_j = fmaxf(rec_j, out_jump());
        with_key(B_KEEP, 0), hr_run(2);
        CHECK(bnc.stop && strstr(status, "the last"), "bounce: not ending (\"%s\")", status);
        out_jump();
        for (n = 0; n < lim && bnc.st != BN_IDLE; n++)
            hr_block(), swap_j = fmaxf(swap_j, out_jump());
        CHECK(tracks[1].gain > 0.99f, "bounce in place: the loop's track comes in at gain %.3f, not 1 (a dip at the swap)",
              tracks[1].gain);
        for (n = 0; n < 8; n++)
            hr_block(), swap_j = fmaxf(swap_j, out_jump());
        CHECK(swap_j < 2 * rec_j + 0.01f, "bounce in place: a jump at the swap (%.4f; %.4f while recording)", swap_j, rec_j);
    }
    ls = tracks[1].slots_[S_ENGINE].mem;
    CHECK(tracks[1].slots_[S_ENGINE].desc == &loop_desc && ls->id >= 0 && pool.s[ls->id].bars == 1 && !track_has(0),
          "bounce: by the gesture: \"%s\"", status);
    with(B_TRACKS, B_NO);                   /* BACK: the snapshot the arm took, the sources again */
    for (n = 0; n < lim && (back_due || !track_has(0)); n++)
        hr_block();
    CHECK(track_has(0) && track_has(1) && !strcmp(tracks[0].slots_[S_ENGINE].desc->name, "wind")
          && tracks[1].slots_[S_ENGINE].desc && !strcmp(tracks[1].slots_[S_ENGINE].desc->name, "drone"), "bounce: undone? T1 %s, T2 %s (\"%s\")",
          tracks[0].slots_[S_ENGINE].desc ? tracks[0].slots_[S_ENGINE].desc->name : "-",
          tracks[1].slots_[S_ENGINE].desc ? tracks[1].slots_[S_ENGINE].desc->name : "-", status);
    with_key(B_KEEP, 0), hr_run(2);
    CHECK(bnc.st == BN_ARMED && bnc.src == 3, "bounce: T1 (its group: T1+T2) not armed (\"%s\")", status);
    hr_press(B_NO), hr_run(5);
    CHECK(bnc.st == BN_IDLE && strstr(status, "bounce: called off"), "bounce: NO: \"%s\"", status);
    pick(0), hr_run(2);       /* a focus lets the group go */
    if (set_focus)
        set_back();
    CHECK(!key_group, "bounce: the group not let go (%u)", key_group);

    /* KEEP + PLAY: the focused track; low keys held together under KEEP: all of them; while
     * recording, KEEP + another track's key: the loop there (asked first: it has a sound), the
     * sources kept, muted (the owner, 2026-12-07) */
    bounce_drone(2, "wind", 0);
    track_use(focus_track = 0);
    with(B_KEEP, B_PLAY), hr_run(2);
    CHECK(bnc.st == BN_ARMED && bnc.src == 1 && ui.running, "bounce: KEEP + PLAY: state %u, tracks %u, playing %u (\"%s\")",
          bnc.st, bnc.src, ui.running, status);
    CHECK(bounce_sources() == 1, "bounce: its sources not shown (%x)", bounce_sources());
    with(B_KEEP, B_PLAY), hr_run(2);
    CHECK(bnc.st == BN_IDLE && ui.running, "bounce: KEEP + PLAY again before the bar: not called off (\"%s\")", status);
    hr_down(B_KEEP), hr_key_down(BLACK(0)), hr_run(2), hr_key_down(BLACK(1)), hr_run(2);
    hr_key_up(BLACK(1)), hr_key_up(BLACK(0)), hr_up(B_KEEP), hr_run(2);
    CHECK(bnc.st == BN_ARMED && bnc.src == 3, "bounce: a chord of T1 and T2: state %u, tracks %u (\"%s\")", bnc.st, bnc.src, status);
    for (n = 0; n < lim && bnc.st != BN_REC; n++)
        hr_block();
    hr_run(1000);
    with_key(B_KEEP, 2), hr_run(2);
    CHECK(bnc.st == BN_REC && !bnc.stop && bnc_ask == 2 && strstr(status, "T3 has a sound"),
          "bounce: ending on T3 (a sound) not asked (\"%s\")", status);
    hr_press(B_NO), hr_run(2);
    CHECK(bnc.st == BN_REC && !bnc.stop && bnc_ask < 0, "bounce: NO to the question ended it (\"%s\")", status);
    with_key(B_KEEP, 2), hr_run(2), hr_press(B_OK), hr_run(2);
    CHECK(bnc.stop && bnc.keep && bnc.dest == 2, "bounce: OK did not end it on T3 (\"%s\")", status);
    for (n = 0; n < lim && bnc.st != BN_IDLE; n++)
        hr_block();
    hr_run(4);
    CHECK(tracks[2].slots_[S_ENGINE].desc == &loop_desc && !tracks[2].muted, "bounce: no loop on T3 (\"%s\")", status);
    CHECK(tracks[0].slots_[S_ENGINE].desc && !strcmp(tracks[0].slots_[S_ENGINE].desc->name, "wind") && tracks[0].muted
          && tracks[1].slots_[S_ENGINE].desc && !strcmp(tracks[1].slots_[S_ENGINE].desc->name, "drone") && tracks[1].muted,
          "bounce: the sources not kept muted (T1 %u, T2 %u; \"%s\")", tracks[0].muted, tracks[1].muted, status);
    CHECK(strstr(status, "sources muted") || strstr(status, "RAM only"), "bounce: the end kept says \"%s\"", status);
    for (t = 0; t < NTRACKS; t++)
        tracks[t].live_mute = 0, mute_apply(t);

    for (t = 0; t < NTRACKS; t++)
        track_clear_quiet(t), tracks[t].level = 100, tracks[t].send = 0;
    for (n = 0; n < POOL_MAX; n++)
        pool_free((int)n);
    CHECK(pool_bytes_used() == used0, "bounce: the pool not empty again");
    free(hr_stick), hr_stick = 0, hr_stick_n = 0;   /* the stick out */
    CHECK(!loops_stick(), "bounce: the stick still seen");
    track_use(focus_track = 0);
    if (run)
        play_stop(), hr_run(20);
}

/* The computer deletes RECOVER.CFG and SET.CFG and fills the disk, so their sectors are
 * another file's, then ejects: Shuttle's records and settings written in place must not land in
 * it (2026-11-18: an old Shuttle's record went into the new SHUTTLE.APP). */
static uint8_t fill_byte(unsigned f, uint32_t i) { return (uint8_t)(i * 7 + f * 13 + (i >> 9)); }
static void eject_test(void)
{
    static uint8_t blk[512];
    unsigned i, nf, wr0 = rec_writes, bad = 0;
    char p[32];
    FIL f;
    UINT n;
    CHECK(rec_addr[0] && set_blk, "eject: nothing written in place to start with (%x %x)", rec_addr[0], set_blk);
    msc.mounted = 1, msc.writes++;          /* the computer: */
    CHECK(f_unlink(p_rec) == FR_OK && f_unlink(p_set) == FR_OK, "eject: the files not deleted");
    for (nf = 0; nf < 64; nf++) {           /* files of 256 KB until the disk is full */
        uint32_t at = 0;
        snprintf(p, sizeof p, "1:/SHUTTLE/F%02u.BIN", nf);
        if (f_open(&f, p, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
            break;
        for (n = 512; n == 512 && at < 256 * 1024; at += n) {
            for (i = 0; i < 512; i++)
                blk[i] = fill_byte(nf, at + i);
            if (f_write(&f, blk, 512, &n) != FR_OK)
                n = 0;
        }
        f_close(&f);
        if (at < 256 * 1024) {
            nf++;
            break;
        }
    }
    msc.mounted = 0, msc.ejected++;
    hr_run(5);
    track_use(focus_track = 0), ui.focus = ST_VOICE;
    hr_turn(ENC_1, 2), hr_run(20);          /* an edit: a record; a setting: SET.CFG */
    if (!ui.running)
        play_stop(), hr_run(50);
    settings_due = ui.now + 1;
    hr_run(7000);
    play_stop(), hr_run(20);
    for (i = 0; i < nf; i++) {              /* each file as written, then gone */
        uint32_t at = 0, k;
        snprintf(p, sizeof p, "1:/SHUTTLE/F%02u.BIN", i);
        if (f_open(&f, p, FA_READ) == FR_OK) {
            while (f_read(&f, blk, 512, &n) == FR_OK && n) {
                for (k = 0; k < n; k++)
                    bad += blk[k] != fill_byte(i, at + k);
                at += n;
            }
            f_close(&f);
        }
        f_unlink(p);
    }
    CHECK(!bad, "eject: %u bytes of the computer's files written over (%u files; %u records after)", bad, nf,
          rec_writes - wr0);
    settings_save();
    rec_setup();
}

/* Shuttle's own folder (the bundle, 2026-11-18): started from the internal disk (1:/SHUTTLE) it reads
 * its modules there only, a stick's SHUTTLE/ left alone; started from a stick (0:/SHUTTLE) it reads the
 * stick's modules and keeps its songs there. Taken out, what was read stays loaded; a song keeps
 * its modules by name through it all. */
static void stick_test(void)
{
    uint8_t *img = malloc((size_t)hr_disk_n * 512);
    char mods[64];
    unsigned i, n;
    int c;
    CHECK(!hr_stick && img, "stick: one already in");
    CHECK(!strcmp(p_mods, "1:/SHUTTLE/MODULES") && !strcmp(p_cfg, "1:/SHUTTLE/DATA/SHUTTLE.CFG"),
          "stick: the default home's paths %s %s", p_mods, p_cfg);
    CHECK(!strcmp(p_sroot, "0:/SHUTTLE/DATA") && !strcmp(p_loops, "0:/SHUTTLE/DATA/LOOPS"),   /* (the user, 2026-11-23: an
          app's files under its folder; on the stick, the same folder) */
          "stick: the internal Shuttle's stick paths %s %s, not under SHUTTLE/DATA", p_sroot, p_loops);
    track_use(focus_track = 0), bounce_drone(0, "drone", 0);   /* a voice to keep by name */
    track_use(1), bounce_drone(1, "fm", 0), track_use(0);      /* and another track's */
    memcpy(img, hr_disk, (size_t)hr_disk_n * 512);      /* the stick: the disk as it is, chord on it */
    snprintf(mods, sizeof mods, "%s/CHORD.MOD", p_mods);
    CHECK(f_rename(mods, "1:/SHUTTLE/CHORD.BAK") == FR_OK, "stick: CHORD.MOD not on the disk");
    rescan_keep();
    CHECK(find_file("chord", MOD_MIDI) < 0, "stick: chord still found without it");
    hr_stick = img, hr_stick_n = hr_disk_n;
    hr_run(5);
    CHECK(find_file("chord", MOD_MIDI) < 0, "stick: an internal Shuttle read the stick's modules");
    strcpy(hr_home, "0:/SHUTTLE"), home_find();           /* now as if started from the stick */
    CHECK(!home_internal() && !strcmp(p_mods, "0:/SHUTTLE/MODULES") && !strcmp(p_cfg, "0:/SHUTTLE/DATA/SHUTTLE.CFG")
          && !strcmp(p_loops, "0:/SHUTTLE/DATA/LOOPS"), "stick: a stick home's paths %s %s %s", p_mods, p_cfg, p_loops);
    rescan_keep();
    c = find_file("chord", MOD_MIDI);
    CHECK(c >= 0 && !strncmp(files[c].path, "0:/SHUTTLE/", 8), "stick: chord not found on it (%d %s)", c, c >= 0 ? files[c].path : "-");
    for (i = n = 0; i < nfiles; i++)
        if (!strcmp(files[i].title, "fm"))
            n++, c = (int)i;
    CHECK(n == 1 && !strncmp(files[c].path, "0:", 2), "stick: fm %u times, from %s", n, files[c].path);
    CHECK(slots[S_ENGINE].mem && !strcmp(slots[S_ENGINE].desc->name, "drone"), "stick: T1's voice lost in the rescan");
    CHECK(tracks[1].slots_[S_ENGINE].mem && !strcmp(tracks[1].slots_[S_ENGINE].desc->name, "fm"),
          "stick: T2's voice not kept by name (%s)", tracks[1].slots_[S_ENGINE].desc ? tracks[1].slots_[S_ENGINE].desc->name : "-");
    CHECK(settings_save(), "stick: settings not saved to the stick");
    {                                       /* KEEP playing on a stick's Shuttle: no gap, the file at the stop
                                             * (the review 2026-11-27, A5: it wrote at once, silencing) */
        unsigned q0, was_run = ui.running, n0 = patch;
        char path[40];
        FILINFO fi;
        if (!ui.running)
            play_stop(), hr_run(20);
        q0 = audio_silences;
        hr_keep(), hr_run(5);
        CHECK(audio_silences == q0 && strstr(status, "saved"), "stick: KEEP playing: %u gaps, '%s'", audio_silences - q0, status);
        play_stop(), hr_run(20), keep_flush();
        patch_path(path, patch);
        CHECK(!strncmp(path, "0:", 2) && f_stat(path, &fi) == FR_OK, "stick: KEEP's file not on the stick at the stop (%s)", path);
        if (ui.running != was_run)
            play_stop(), hr_run(20);
        (void)n0;
    }
    {
        FILINFO fi;
        CHECK(f_stat("0:/SHUTTLE/DATA/SET.CFG", &fi) == FR_OK, "stick: no SET.CFG on the stick");
    }
    hr_stick = 0, hr_stick_n = 0;
    hr_run(5);
    CHECK(find_file("chord", MOD_MIDI) >= 0, "stick: out, and chord gone at once");
    CHECK(strstr(status, "songs are on it"), "stick: out, the status says %s", status);
    free(img);
    hr_home[0] = 0, home_find();
    CHECK(f_rename("1:/SHUTTLE/CHORD.BAK", mods) == FR_OK, "stick: CHORD.MOD not put back");
    rescan_keep();
    c = find_file("chord", MOD_MIDI);
    CHECK(c >= 0 && !strncmp(files[c].path, "1:", 2), "stick: chord not back on the disk (%d %s; %u files, %s)", c, c >= 0 ? files[c].path : "-", nfiles, status);
    track_clear_quiet(1), track_clear_quiet(0);
}

/* The sample service (samples.h, ABI 2.2): a WAV from the stick's SAMPLES/ loaded into the pool
 * in small pieces between blocks and read by an engine through mod_host.sample; a file too big
 * refused whole; a bounce named by a sampler not freed by pool_gc till the sampler lets it go. */
static void smp_le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static uint32_t smp_wav_bext;                /* a DAW's chunk of this many bytes before fmt (0 none) */
static uint32_t smp_wav(const char *path, unsigned ch, uint32_t frames, uint32_t claim)
{
    FIL f;
    UINT w;
    uint8_t h[44];
    static int16_t buf[2 * 4096];
    uint32_t n, done = 0, bytes = frames * ch * 2;
    wav_tag(h, "RIFF", 36 + bytes + (smp_wav_bext ? 8 + smp_wav_bext : 0)), memcpy(h + 8, "WAVE", 4);
    wav_tag(h + 12, "fmt ", 16);
    h[20] = 1, h[21] = 0, h[22] = (uint8_t)ch, h[23] = 0;              /* PCM, its channels */
    smp_le32(h + 24, 48000), smp_le32(h + 28, 48000 * ch * 2);
    h[32] = (uint8_t)(ch * 2), h[33] = 0, h[34] = 16, h[35] = 0;        /* a frame's bytes, 16 bit */
    wav_tag(h + 36, "data", claim ? claim : bytes);
    if (f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        return 0;
    f_write(&f, h, 12, &w);
    if (smp_wav_bext) {
        static uint8_t junk[8192];
        uint8_t t[8];
        wav_tag(t, "bext", smp_wav_bext), f_write(&f, t, 8, &w);
        memset(junk, 'b', sizeof junk);
        for (n = 0; n < smp_wav_bext; n += w)
            f_write(&f, junk, smp_wav_bext - n < sizeof junk ? smp_wav_bext - n : sizeof junk, &w);
        if (smp_wav_bext & 1)
            f_write(&f, junk, 1, &w);       /* (RIFF's pad) */
    }
    f_write(&f, h + 12, 32, &w);
    while (done < frames) {
        n = frames - done < 4096 ? frames - done : 4096;
        for (uint32_t i = 0; i < n * ch; i++)
            buf[i] = (int16_t)(((done + i / ch) * 7 + (i % ch) * 1000) % 30000 - 15000);
        f_write(&f, buf, n * ch * 2, &w);
        done += n;
    }
    f_close(&f);
    return frames;
}
static void samples_test(void)
{
    const struct mod_host *h = &hosts[3][S_ENGINE];
    struct mod_sample ms;
    uint32_t free0, big;
    unsigned k, most = 0, bad = 0;
    int id;
    CHECK(h->sample == host_sample && h->show == host_show, "samples: the host's 2.2 calls not set");
    CHECK(!hr_stick, "samples: a stick already in");
    hr_stick = malloc((size_t)hr_disk_n * 512), hr_stick_n = hr_disk_n;
    memcpy(hr_stick, hr_disk, (size_t)hr_disk_n * 512);
    CHECK(loops_stick(), "samples: the stick not mounted");
    {
        DIR dd;
        FILINFO fi;
        char p[40];
        if (f_opendir(&dd, "0:/SHUTTLE/MODULES") == FR_OK) {   /* (room on the copy) */
            while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
                snprintf(p, sizeof p, "0:/SHUTTLE/MODULES/%s", fi.fname), f_unlink(p);
            f_closedir(&dd);
        }
    }
    f_mkdir("0:/SHUTTLE"), f_mkdir("0:/SHUTTLE/DATA"), f_mkdir("0:/SHUTTLE/DATA/SAMPLES");
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/T.WAV", 2, 30000, 0) == 30000, "samples: the test WAV not written");
    CHECK(smp_set_file(3, 0, "SAMPLES/T.WAV") && smp[3][0].loading, "samples: not queued");
    CHECK(!h->sample(h->host_ctx, 0, &ms), "samples: readable while loading");
    for (k = 0; k < 2000 && smp[3][0].loading; k++) {
        hr_run(1);
        if (smp_step_bytes > most)
            most = smp_step_bytes;
    }
    CHECK(!smp[3][0].loading && !smp[3][0].missing, "samples: still loading after %u ms (%s)", k, status);
    CHECK(most && most <= 4096, "samples: a pass read %u bytes", most);
    CHECK(h->sample(h->host_ctx, 0, &ms) && ms.frames == 30000 && ms.ch == 2 && ms.scale == 1.0f,
          "samples: not readable as loaded (%u frames, %u ch)", (unsigned)ms.frames, (unsigned)ms.ch);
    for (uint32_t f = 0; f < 30000; f += 37) {
        const int16_t *p = ms.chunk[(f + ms.first) / ms.per] + (f + ms.first) % ms.per * ms.ch;
        if (p[0] != (int16_t)((f * 7) % 30000 - 15000) || p[1] != (int16_t)((f * 7 + 1000) % 30000 - 15000))
            bad++;
    }
    CHECK(!bad, "samples: %u frames read back wrong", bad);
    CHECK(!h->sample(h->host_ctx, 1, &ms) && !h->sample(h->host_ctx, MOD_SOURCES, &ms), "samples: an empty source readable");

    free0 = pool_bytes_free();              /* a file claiming more than the pool's room: refused whole */
    big = pool_bytes_free() / 4 + 100000;
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/BIG.WAV", 2, 1000, big * 4) == 1000, "samples: the big WAV not written");
    smp_set_file(3, 2, "SAMPLES/BIG.WAV");
    for (k = 0; k < 50 && smp[3][2].loading; k++)
        hr_run(1);
    CHECK(smp[3][2].missing && strstr(status, "no room") && pool_bytes_free() == free0,
          "samples: too big not refused whole (%s, %u -> %u free)", status, (unsigned)free0, (unsigned)pool_bytes_free());
    smp_set_file(3, 3, "SAMPLES/NONE.WAV");
    for (k = 0; k < 50 && smp[3][3].loading; k++)
        hr_run(1);
    CHECK(smp[3][3].missing && strstr(status, "missing"), "samples: a missing file: %s", status);
    {                                       /* a WAV that fits but would leave no room for a 5-bar take */
        static float z[8192];               /* (the looper's own reserve, the user's 2026-11-16): refused */
        int fill = pool_new("mix", 2, 1.0f);
        while (pool.nfree > 4 && pool_append(fill, 8192, z, z) == 8192)
            ;
        CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/R.WAV", 1, 20000, 0) == 20000, "samples: the small WAV not written");
        smp_set_file(3, 5, "SAMPLES/R.WAV");
        for (k = 0; k < 50 && smp[3][5].loading; k++)
            hr_run(1);
        CHECK(pool.nfree >= 1 && smp[3][5].missing && strstr(status, "no room"),
              "samples: a WAV taking the take's room not refused (%u free, %s)", pool.nfree, status);
        pool_free(fill);
        smp_set_file(3, 5, "SAMPLES/R.WAV");
        for (k = 0; k < 200 && smp[3][5].loading; k++)
            hr_run(1);
        CHECK(!smp[3][5].missing, "samples: the small WAV not read with room (%s)", status);
        smp_clear(3, 5), f_unlink("0:/SHUTTLE/DATA/SAMPLES/R.WAV");
    }
    smp_wav_bext = 6001;                    /* a DAW's export: kilobytes before fmt (bext, odd) */
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/DAW.WAV", 1, 2000, 0) == 2000, "samples: the DAW WAV not written");
    smp_wav_bext = 0;
    smp_set_file(3, 4, "SAMPLES/DAW.WAV");
    for (k = 0; k < 200 && smp[3][4].loading; k++)
        hr_run(1);
    CHECK(!smp[3][4].missing && h->sample(h->host_ctx, 4, &ms) && ms.frames == 2000 && ms.chunk[ms.first / ms.per][ms.first % ms.per] == -15000
          && ms.chunk[(ms.first + 1) / ms.per][(ms.first + 1) % ms.per] == 7 - 15000,
          "samples: a WAV with a big chunk before fmt not read (%s)", status);

    id = pool_new("mix", 2, 4.0f);          /* a bounce (bars set: pool_gc's), named by T4's source 1 */
    {
        static float l[1000], r[1000];
        pool_append(id, 1000, l, r);
        pool.s[id].bars = 1;
    }
    CHECK(smp_set_pool(3, 1, pool.s[id].num) && h->sample(h->host_ctx, 1, &ms) && ms.frames == 1000 && ms.scale == 4.0f,
          "samples: a pool source not readable");
    pool_gc();
    CHECK(pool.s[id].name[0], "samples: pool_gc freed a bounce a sampler names");
    smp_clear(3, 1);
    pool_gc();
    CHECK(!pool.s[id].name[0], "samples: the bounce not freed once let go");
    hr_run(1);
    CHECK(!h->sample(h->host_ctx, 1, &ms), "samples: a cleared source readable");

    id = smp[3][0].id;                      /* a source's pool sample freed under it: missing, not read */
    pool_free(id);
    hr_run(2);
    CHECK(smp[3][0].missing && !h->sample(h->host_ctx, 0, &ms), "samples: a freed source still readable");
    for (k = 0; k < MOD_SOURCES; k++)
        smp_clear(3, k);
    f_unlink("0:/SHUTTLE/DATA/SAMPLES/T.WAV"), f_unlink("0:/SHUTTLE/DATA/SAMPLES/BIG.WAV"), f_unlink("0:/SHUTTLE/DATA/SAMPLES/DAW.WAV");
    free(hr_stick), hr_stick = 0, hr_stick_n = 0;
}

/* The sampler's table read back through its save (msdk/slices.h): the slices used, of source src
 * (-1: any); so its source's tune and tempo */
static unsigned src_table(struct mod_source *so, struct mod_slice *q)
{
    static uint8_t b[MOD_STATE_MAX];
    struct slot *sl = &slots[S_ENGINE];
    unsigned mode, n = sl->desc->save(sl->mem, b, sizeof b);
    memset(so, 0, MOD_SOURCES * sizeof *so), memset(q, 0, SLICE_MAX * sizeof *q);
    return slices_unpack(b, n, so, q, SLICE_MAX, &mode);
}
static unsigned src_used(int src)
{
    struct mod_source so[MOD_SOURCES];
    struct mod_slice q[SLICE_MAX];
    unsigned i, c = 0, n = src_table(so, q);
    for (i = 0; i < n; i++)
        c += q[i].end > q[i].start && (src < 0 || q[i].src == (unsigned)src);
    return c;
}
static void src_go(unsigned row)            /* TYPE to a line of the SOURCE page */
{
    unsigned k;
    for (k = 0; k < 40 && src_row != row; k++)
        hr_turn(ENC_TYPE, src_row < row ? 1 : -1), hr_run(40);  /* (slowly: fast, five a detent) */
}

/* The SOURCE page (Task 6): a WAV from SAMPLES/ into src 1 by the panel; a chop of it by keys,
 * OK ends it, BACK takes it back, NO calls it off; the tempo tapped for the source, not the song;
 * fit to the song's tempo */
/* A sample sent over SysEx into the pool (labsample.h, tools/sendsample.py): taken whole, offered
 * on the SOURCE lists only once it is, and nothing written over the GM font's RAM. */
/* The lab's "forget song n" (0x1B): a test script clears the songs it saved, so the unit's 99
 * slots don't fill from test runs (they did, 2026-11-24). */
/* Songs by id (docs/design/2026-11-25-song-names-design.md): a song's file is named by
 * its id from the counter, the index (SONGS.IDX) keeps its slot, name and stamps; a load and a save
 * stamp it; the index lost is rebuilt from the files; old Pnn.CFG files become slot nn under an
 * id, their text as it was, SHUTTLE.CFG's "P nn" and the set list's numbers still theirs. */
/* The song list's orders (MIX's list, order): last loaded, last saved, created, newest first; by
 * name, the alphabet's. "a new song" between the ends. The short form for the title bar. */
static void song_order_test(void)
{
    static uint8_t on[SONG_MAX];
    static uint32_t id[SONG_MAX], ld[SONG_MAX], sv[SONG_MAX];
    static char nm[SONG_MAX][NAME_LEN], was_name[NAME_LEN];
    static const unsigned want[4][3] = { { 3, 4, 5 }, { 4, 5, 3 }, { 5, 4, 3 }, { 4, 5, 3 } };
    float was_order = mix[X_ORDER];
    unsigned o, i, was_patch = patch;
    memcpy(on, song_on, sizeof on), memcpy(id, song_id, sizeof id), memcpy(ld, song_ld, sizeof ld);
    memcpy(sv, song_sv, sizeof sv), memcpy(nm, song_names, sizeof nm), snprintf(was_name, sizeof was_name, "%s", song_name);
    memset(song_on, 0, sizeof song_on);
    song_on[3] = 1, song_id[3] = 5, song_ld[3] = 30, song_sv[3] = 10, snprintf(song_names[3], NAME_LEN, "cyan Moon");
    song_on[4] = 1, song_id[4] = 6, song_ld[4] = 20, song_sv[4] = 40, snprintf(song_names[4], NAME_LEN, "Amber Fox");
    song_on[5] = 1, song_id[5] = 7, song_ld[5] = 10, song_sv[5] = 20, snprintf(song_names[5], NAME_LEN, "Blue Sky");
    for (o = 0; o < 4; o++) {
        unsigned n = 0;
        mix[X_ORDER] = (float)o;
        for (i = 0; i < 3; i++) {
            n = song_next(n, 1);
            CHECK(n == want[o][i], "order %s: song %u is slot %u, not %u", mix_label(X_ORDER, (float)o), i + 1, n, want[o][i]);
        }
        CHECK(!song_next(n, 1) && song_next(0, -1) == want[o][2] && song_next(want[o][1], -1) == want[o][0],
              "order %s: the ends, or back", mix_label(X_ORDER, (float)o));
    }
    patch = 3, snprintf(song_name, sizeof song_name, "Faded Wire");
    CHECK(!strcmp(song_short(3), "FaWi") && !strcmp(song_short(4), "AmFo") && !strcmp(song_called(4), "Amber Fox"),
          "short forms: %s %s", song_short(3), song_short(4));
    song_name[0] = 0;
    CHECK(!strcmp(song_short(3), "new") && !strcmp(song_called(3), "new"), "no name: %s", song_short(3));
    patch = was_patch, snprintf(song_name, sizeof song_name, "%s", was_name), mix[X_ORDER] = was_order;
    memcpy(song_on, on, sizeof on), memcpy(song_id, id, sizeof id), memcpy(song_ld, ld, sizeof ld);
    memcpy(song_sv, sv, sizeof sv), memcpy(song_names, nm, sizeof nm);
}

/* Two decks (docs/design/2026-11-26-second-deck-design.md, Task 1): work done inside
 * deck_enter(deck_bg()) lands in the background deck only; the current deck's song, its text and
 * its tempo, unchanged; Shuttle's own settings (MIX from X_GLOBAL) are the same in both. */
static char deck_t0[CFG_MAX], deck_t1[CFG_MAX];
static void deck_test(void)
{
    unsigned n0, n1, i;
    int seq = find_file("seq", MOD_MIDI), had = tracks[0].slots_[S_MIDI].file;
    float tempo = mix[X_TEMPO], g = mix[X_GLOBAL];
    struct track *was_trk = trk;
    n0 = cfg_text(deck_t0, CFG_MAX, 0, 0, ~0u, 0, 0);
    mix[X_GLOBAL] = g + 1;
    deck_enter(deck_bg());
    CHECK(mix[X_GLOBAL] == g + 1, "deck: a global not seen behind");
    CHECK(trk >= decks[deck_bg()].tracks_ && trk < decks[deck_bg()].tracks_ + NTRACKS, "deck: trk not behind");
    track_use(0);
    CHECK(host_for(S_ENGINE)->host_ctx == &decks[deck_bg()].tracks_[0].slots_[S_ENGINE],
          "deck: a module made behind would name the current deck's slot");
    slots[S_MIDI].file = seq, slots[S_MIDI].nvalues = 0;
    mix[X_TEMPO] = 97;
    deck_leave();
    mix[X_GLOBAL] = g;
    CHECK(trk == was_trk, "deck: trk not back");
    CHECK(mix[X_TEMPO] == tempo, "deck: the tempo behind leaked: %.1f", mix[X_TEMPO]);
    CHECK(tracks[0].slots_[S_MIDI].file == had, "deck: T1's MIDI slot changed in front");
    CHECK(decks[deck_bg()].tracks_[0].slots_[S_MIDI].file == seq, "deck: T1's MIDI slot not set behind");
    n1 = cfg_text(deck_t1, CFG_MAX, 0, 0, ~0u, 0, 0);
    CHECK(n0 == n1 && !memcmp(deck_t0, deck_t1, n0), "deck: the current song's text changed (%u, %u bytes)", n0, n1);
    deck_enter(deck_bg());                  /* (behind as it was left) */
    CHECK(mix[X_TEMPO] == 97, "deck: the tempo behind lost: %.1f", mix[X_TEMPO]);
    for (i = 0; i < NTRACKS; i++)           /* empty again, for the tests after */
        tracks[i].slots_[S_MIDI].file = -1;
    deck_leave();
}

/* The song's text into a buffer too short for it (the text space gives a block of the room there
 * is: texts.h): nothing past the buffer is written, and the length is the whole text's, so the
 * caller sees it did not fit (what it wrote is not used); the same text when it fits. */
static void text_short_test(void)
{
    static char big[CFG_MAX], small[CFG_MAX];
    unsigned n, k, cuts[] = { 1, 5, 40, 90, 0 }, c;
    track_use(0);
    slots[S_ENGINE].file = find_file("wavetable", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    trk->lanes_.tgt[0] = 1, memset(trk->lanes_.v[0], 0x40, sizeof trk->lanes_.v[0]);  /* a knob lane: its W line */
    n = cfg_text(big, CFG_MAX, 0, 0, ~0u, 0, 0);
    CHECK(n > 600 && n < CFG_MAX && strstr(big, "\nW "), "text short: the whole text %u bytes", n);
    for (c = 0; c < 5; c++) {
        k = cuts[c] ? n * cuts[c] / 100 : n - 2;    /* (n - 2: the last line cut) */
        memset(small, 'Q', sizeof small);
        CHECK(cfg_text(small, k, 0, 0, ~0u, 0, 0) == n, "text short: %u bytes into %u: not the whole length", n, k);
        {
            unsigned d = k;
            while (d < sizeof small && small[d] == 'Q')
                d++;
            CHECK(d == sizeof small, "text short: %u bytes into %u: written at %u", n, k, d);
        }
    }
    memset(small, 'Q', sizeof small);       /* room for it and its 0: the same text */
    CHECK(cfg_text(small, n + 1, 0, 0, ~0u, 0, 0) == n && !memcmp(small, big, n) && small[n + 1] == 'Q',
          "text short: %u bytes into %u: not the same text", n, n + 1);
    trk->lanes_.tgt[0] = 0;
    slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
}

/* The text space full (texts.h): KEEP says it was not saved and writes nothing; a load says there
 * is no room and leaves the song playing as it was (not "empty: OK starts new song"); with the
 * room back, both work. */
static char *text_hold[TEXT_BLOCKS];
static unsigned text_held;
static void text_fill(void)
{
    while (text_held < TEXT_BLOCKS && text_room() > 0 && (text_hold[text_held] = text_alloc(text_room())))
        text_held++;
}
static void text_unfill(void)
{
    while (text_held)
        text_free(text_hold[--text_held]);
}
static void text_full_test(void)
{
    unsigned n, was = patch;
    int wt = find_file("wavetable", MOD_ENGINE);
    if (ui.running)
        play_stop(), hr_run(20);
    track_use(0);
    slots[S_ENGINE].file = wt, slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    n = slot_free();
    CHECK(n && !patch_exists(n), "text full: no free slot");
    text_fill();
    snprintf(status, sizeof status, "-");
    cfg_save(n);                            /* (the status read now: a cost line may follow it) */
    CHECK(!patch_exists(n) && strstr(status, "SAVE FAILED"), "text full: KEEP with no room: %s (So%u %s)", status, n,
          patch_exists(n) ? "in the lists" : "not there");
    hr_run(2);
    text_unfill();
    cfg_save(n), hr_run(2);
    CHECK(patch_exists(n) && patch == n, "text full: KEEP with the room back: %s", status);
    slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);     /* the song now differs from So n's file */
    bk_drop(), bk_text_set(0, 0), cfg_room(CFG_MAX);    /* (their blocks given back: they would have room) */
    text_fill();
    load_patch(n);
    CHECK(strstr(status, "no room") && !tracks[0].slots_[S_ENGINE].mem && empty_asked != (int)n,
          "text full: a load with no room: %s (T1 %s, asked %d)", status,
          tracks[0].slots_[S_ENGINE].mem ? tracks[0].slots_[S_ENGINE].desc->name : "-", empty_asked);
    text_unfill();
    load_patch(n), hr_run(2);
    CHECK(tracks[0].slots_[S_ENGINE].mem && tracks[0].slots_[S_ENGINE].file == wt, "text full: the load with the room back: %s",
          status);
    lab_forget_song(n);
    if (was && patch_exists(was))
        load_patch(was), hr_run(2);
    track_use(0), slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
}

/* Room for the song's text, not for BACK's copy too (the review, 2026-11-28): BACK says so and
 * changes nothing; the song playing keeps its own number, and BACK its copy. */
static void back_full_test(void)
{
    unsigned size, n, was = patch, fake = 77, big;
    char *t = text_for_writing(&size), *keep;
    n = t ? cfg_text(t, size, 0, 0, ~0u, 0, 0) : 0;
    CHECK(text_fit(t, size, n), "back full: the song as text (%u)", n);
    bk_text_set(t, n), bk_song = fake, bk_dirty = 0;
    keep = bk_text;
    cfg_room(CFG_MAX);                      /* the loader's block given back: the load must find room */
    text_fill();                            /* all held; then the first (largest) gap less n + 256 */
    text_free(text_hold[0]);
    big = text_room();
    text_hold[0] = text_alloc(big - (n + 256));
    snprintf(status, sizeof status, "-");
    back_apply();
    CHECK(patch == was && bk_song == fake && bk_text == keep && strstr(status, "no room"),
          "back full: the playing song now So%u (was So%u), BACK's song So%u, its copy %s, the status '%s'",
          patch, was, bk_song, bk_text == keep ? "kept" : "replaced", status);
    text_unfill();
    bk_drop(), bk_text_set(0, 0), cfg_room(CFG_MAX);
}

/* KEEP while playing with room to begin the song's text but not to end it (the review,
 * 2026-11-28): SAVE FAILED, and nothing stamped: the new song not in the lists, the one playing
 * still its old number and still unsaved, so a later load asks. */
static void keep_full_test(void)
{
    unsigned n, was = patch, wt_was;
    int wt = find_file("wavetable", MOD_ENGINE);
    char name_was[NAME_LEN];
    track_use(0);
    wt_was = (unsigned)slots[S_ENGINE].file;
    slots[S_ENGINE].file = wt, slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    song_dirty = 1;
    n = slot_free();
    snprintf(name_was, sizeof name_was, "%s", song_names[n]);
    if (!ui.running)
        play_stop(), hr_run(20);
    cfg_room(CFG_MAX);
    text_fill();                            /* a gap of 300 bytes: the song's text is longer */
    text_free(text_hold[0]);
    text_hold[0] = text_alloc(text_room() - 300);
    snprintf(status, sizeof status, "-");
    cfg_save(n);
    hr_run(800);                            /* keep_step: a line a block */
    CHECK(strstr(status, "SAVE FAILED") && !patch_exists(n) && patch == was && song_dirty && !strcmp(song_names[n], name_was),
          "keep full: the status '%s', So%u %s, the song playing So%u (was So%u), %s, So%u's name '%s'", status, n,
          patch_exists(n) ? "in the lists" : "not there", patch, was, song_dirty ? "unsaved" : "marked saved",
          n, song_names[n]);
    text_unfill();
    play_stop(), hr_run(20);
    slots[S_ENGINE].file = (int)wt_was, swap_slot(S_ENGINE);
    cfg_room(CFG_MAX), song_dirty = 0;
}

/* A song cued while its KEEP waits for the stop, with no room for the copy then (the review,
 * 2026-11-28): the cue does not go to the disk for the file KEEP is about to replace. */
static void cue_keep_test(void)
{
    unsigned n = slot_free(), was = patch;
    int wt = find_file("wavetable", MOD_ENGINE), old = slots[S_ENGINE].file;
    track_use(0);
    if (ui.running)
        play_stop(), hr_run(20);
    cfg_save(n), hr_run(2);                 /* So n on the disk, as it is now */
    play_stop(), hr_run(20);
    slots[S_ENGINE].file = wt, slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    mix[X_TEMPO] += 7, set_tempo(mix[X_TEMPO]), song_edit();   /* (the text differs from the file) */
    cfg_save(n), hr_run(800);               /* KEEP while playing: the new text waits for the stop */
    CHECK(keep_song == n + 1, "cue keep: KEEP waits (%u, So%u)", keep_song, n + 1);
    cfg_room(CFG_MAX);
    text_fill();
    cue_read(n);                            /* no room for KEEP's copy now */
    text_unfill();
    hr_run(200);                            /* the room back: a disk read would find the old file */
    CHECK(cue_song != n || (cue_n == keep_n && !memcmp(cue_text, keep_text, keep_n)),
          "cue keep: So%u cued from the disk's old file while KEEP's text waits", n);
    cue_song = 0, cue_stop(), cue_drop();
    play_stop(), hr_run(20);                /* (KEEP's file written at the stop) */
    slots[S_ENGINE].file = old, swap_slot(S_ENGINE);
    mix[X_TEMPO] -= 7, set_tempo(mix[X_TEMPO]);
    if (was && patch_exists(was))
        load_patch(was), hr_run(2);
}

/* Unsaved work the record can't take, with no room for the text kept for a stop (the review,
 * 2026-11-28): said, never dropped without a word. */
static void snap_full_test(void)
{
    uint32_t a0 = rec_addr[0];
    rec_addr[0] = 0;                        /* (no records: the plain way at a stop, which needs room) */
    cfg_room(CFG_MAX);
    text_fill();
    mix[X_TEMPO] += 3, set_tempo(mix[X_TEMPO]), song_edit();
    snprintf(status, sizeof status, "-");
    for (int i = 0; i < 90 && !strstr(status, "unsaved work"); i++)   /* (a pass: 4 s of rest, then a line each 8 blocks) */
        hr_run(100);
    CHECK(strstr(status, "unsaved work") && strstr(status, "room"), "snap full: the status '%s'", status);
    text_unfill();
    rec_addr[0] = a0;
    mix[X_TEMPO] -= 3, set_tempo(mix[X_TEMPO]), song_dirty = 0;
}

/* TYPE + OK with the modules' memory full (the fifth wavetable of a new song on the unit,
 * 2026-11-28): the status says the module found no room, not "T1 empty" over it. */
static void load_full_test(void)
{
    unsigned focus = ui.focus, ft = focus_track, dirty = song_dirty;
    int was = tracks[0].slots_[S_ENGINE].file;
    track_use(0), focus_track = 0;
    ui.focus = ST_VOICE;
    hr_pool_size = (19u << 20) - hr_pool_left + (100u << 10);   /* what is there and 100 KB: wavetable's 271 never fits */
    hr_pool_left = 100u << 10;
    pending = find_file("wavetable", MOD_ENGINE);
    snprintf(status, sizeof status, "-");
    commit_pending();
    CHECK(!slots[S_ENGINE].mem && strstr(status, "wavetable") && strstr(status, "memory"),
          "load full: the status '%s' (VOICE %s)", status, slots[S_ENGINE].mem ? slots[S_ENGINE].desc->name : "-");
    hr_pool_size = 19u << 20;
    slots[S_ENGINE].file = was, reload_all();   /* (the pool its size again) */
    pending = -2, ui.focus = focus, focus_track = ft, track_use(ft);
    bk_drop(), song_dirty = dirty;          /* (its BACK copy and edit: not the tests' after) */
}

/* A pool per deck (Task 2): a song loaded behind takes its instances from the background deck's
 * pool; the current deck's instances stay where they are, theirs, and keep playing. */
static void deck_pool_test(void)
{
    void *front[NTRACKS][NSLOTS], *back[NTRACKS][NSLOTS];
    unsigned t, s, nf = 0, nb = 0;
    int seq = find_file("seq", MOD_MIDI);
    float v8;
    for (t = 0; t < 4; t++) {               /* in front: four seqs */
        track_use(t);
        slots[S_MIDI].file = seq, slots[S_MIDI].nvalues = 0;
        swap_slot(S_MIDI);
    }
    track_use(0);
    slot_set(S_MIDI, 8, 2048 + 50), slots[S_MIDI].value[8] = 2048 + 50;
    v8 = slots[S_MIDI].value[8];
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++)
            nf += (front[t][s] = tracks[t].slots_[s].mem) != 0;
    deck_enter(deck_bg());                  /* behind: three seqs and a reverb send */
    for (t = 0; t < 3; t++)
        tracks[t].slots_[S_MIDI].file = seq, tracks[t].slots_[S_MIDI].nvalues = 0;
    tracks[0].slots_[S_FX2].file = find_file("reverb", MOD_EFFECT), tracks[0].slots_[S_FX2].nvalues = 0;
    load_all_deck();
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++)
            if ((back[t][s] = tracks[t].slots_[s].mem) != 0) {
                nb++;
                CHECK(mod_pool_owns(back[t][s]), "deck pool: T%u slot %u behind not in its pool", t + 1, s);
            }
    deck_leave();
    CHECK(nf >= 4 && nb >= 4, "deck pool: %u in front, %u behind", nf, nb);
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++) {
            CHECK(tracks[t].slots_[s].mem == front[t][s], "deck pool: T%u slot %u in front moved", t + 1, s);
            CHECK(!front[t][s] || mod_pool_owns(front[t][s]), "deck pool: T%u slot %u in front freed", t + 1, s);
        }
    hr_run(50);
    CHECK(tracks[0].slots_[S_MIDI].value[8] == v8 && tracks[0].slots_[S_MIDI].mem, "deck pool: T1's seq in front lost");
    deck_enter(deck_bg());                  /* behind emptied again, its pool too */
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++)
            tracks[t].slots_[s].file = -1;
    load_all_deck();
    deck_leave();
    for (t = 0; t < 4; t++) {
        track_use(t);
        slots[S_MIDI].file = -1;
        swap_slot(S_MIDI);
    }
    track_use(focus_track);
}

/* Building behind, in pieces (Task 3): a saved song of four seqs and a sampler with a file is built
 * as the background deck while the current song plays, one piece a call: at most one module made,
 * at most 16 lines parsed, at most one sector read; the current song's text unchanged; KEEP halfway
 * saves the current song only; a song that can't be built is refused with nothing changed. */
static unsigned file_bytes(const char *path, char *buf, unsigned size)
{
    FIL f;
    UINT got = 0;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return 0;
    f_read(&f, buf, size, &got), f_close(&f);
    return got;
}
static char dbt_fa[CFG_MAX], dbt_fb[CFG_MAX];
static void deck_build_test(void)
{
    unsigned a, b, t, s, k, n0, n1, fa0, fa1, longest = 0, run = 0, steps = 0, kept = 0, was = patch;
    int was_run = ui.running, more = 1, seq = find_file("seq", MOD_MIDI);
    uint32_t piece = build_piece;
    char pa[40], pb[40];
    for (a = SONG_MAX - 1; a > 1 && (song_on[a] || a == was); a--)
        ;
    for (t = 0; t < 4; t++) {               /* the song to build: four seqs, steps in each */
        track_use(t);
        slots[S_MIDI].file = seq;
        swap_slot(S_MIDI);
        slots[S_MIDI].nvalues = slots[S_MIDI].desc->nparams;
        for (s = 0; s < 64; s++)
            slots[S_MIDI].value[8 + s] = (float)(48 + (s * 5 + t) % 24 + 2048), slot_set(S_MIDI, 8 + s, slots[S_MIDI].value[8 + s]);
    }
    CHECK(!hr_stick, "build: a stick already in");     /* a stick for the sample (as samples_test) */
    hr_stick = malloc((size_t)hr_disk_n * 512), hr_stick_n = hr_disk_n;
    memcpy(hr_stick, hr_disk, (size_t)hr_disk_n * 512);
    {
        DIR dd;
        FILINFO fi;
        char p[40];
        if (f_opendir(&dd, "0:/SHUTTLE/MODULES") == FR_OK) {   /* (room on the copy) */
            while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
                snprintf(p, sizeof p, "0:/SHUTTLE/MODULES/%s", fi.fname), f_unlink(p);
            f_closedir(&dd);
        }
    }
    f_mkdir("0:/SHUTTLE"), f_mkdir("0:/SHUTTLE/DATA"), f_mkdir("0:/SHUTTLE/DATA/SAMPLES");
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/DB.WAV", 1, 20000, 0) == 20000, "build: the WAV not written");
    track_use(4);                           /* and a sampler on T5 with a file */
    slots[S_ENGINE].file = find_file("sampler", MOD_ENGINE);
    swap_slot(S_ENGINE);
    CHECK(slots[S_ENGINE].mem && smp_set_file(4, 0, "SAMPLES/DB.WAV"), "build: no sampler");
    for (k = 0; k < 2000 && smp[4][0].loading; k++)
        hr_run(1);
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    for (b = a - 1; b > 1 && (song_on[b] || song_tr[b] || song_gone[b] || b == was); b--)
        ;                                   /* (not a thrown song's slot: KEEP never writes there) */
    cfg_save(b), hr_run(20);                /* (b: a song whose file goes) */
    for (t = 0; t < NTRACKS; t++)           /* back to the song that was, empty of these */
        for (s = 0; s < NSLOTS; s++)
            tracks[t].slots_[s].file = -1;
    smp_clear(4, 0);
    load_all();
    if (was)
        load_patch(was), hr_run(20);
    if (!ui.running)
        play_stop(), hr_run(20);
    patch_path(pa, a), patch_path(pb, b);
    fa0 = file_bytes(pa, dbt_fa, sizeof dbt_fa);
    for (k = 0, run = 0; k < fa0; k++, run++)       /* the longest line: what 16 lines may be */
        if (dbt_fa[k] == '\n')
            longest = run > longest ? run : longest, run = 0;
    f_unlink(pb);
    snprintf(status, sizeof status, "-");
    CHECK(!deck_build_start(b) && strstr(status, song_short(b)) && !decks[deck_bg()].building,
          "build: a song without its file not refused (%s)", status);
    msc.mounted = 1, snprintf(status, sizeof status, "-");
    CHECK(!deck_build_start(a) && strcmp(status, "-") && !decks[deck_bg()].building, "build: refused with the disk on USB (%s)", status);
    msc.mounted = 0;
    CHECK(!patch || !deck_build_start(patch), "build: the song playing built behind");
    n0 = cfg_text(deck_t0, CFG_MAX, 0, 0, ~0u, 0, 0);
    build_piece = BLOCK_CYCLES * 2;         /* the main loop never has room: the test takes each step */
    CHECK(deck_build_start(a) && decks[deck_bg()].building && !decks[deck_bg()].ready, "build: not begun (%s; a %u b %u patch %u was %u)", status, a, b, patch, was);
    for (k = 0; k < 4000 && more; k++) {
        unsigned long c0 = work[WK_CREATE], p0 = work[WK_PARSE], s0 = work[WK_SECTOR];
        more = deck_build_step(), steps++;
        CHECK(work[WK_CREATE] - c0 <= 1 && work[WK_PARSE] - p0 <= 16 * (longest + 1) && work[WK_SECTOR] - s0 <= 1,
              "build: step %u too big: %lu creates, %lu bytes parsed (16 lines: %u), %lu sectors", k,
              work[WK_CREATE] - c0, work[WK_PARSE] - p0, 16 * (longest + 1), work[WK_SECTOR] - s0);
        if (!kept && deck_build_pct() >= 50 && was) {   /* KEEP halfway: the current song's only */
            uint32_t sv = song_sv[was];
            cfg_save(was), keep_all(), hr_run(2);
            CHECK(song_sv[was] > sv && patch == was, "build: KEEP halfway did not save the current song");
            kept = 1;
        }
        hr_run(1);
    }
    CHECK(!more && deck_build_pct() == 100 && decks[deck_bg()].ready && steps > 10, "build: not ready after %u steps (%u%%)", steps, deck_build_pct());
    CHECK(!was || kept, "build: KEEP halfway not tried");
    n1 = cfg_text(deck_t1, CFG_MAX, 0, 0, ~0u, 0, 0);
    CHECK(n0 == n1 && !memcmp(deck_t0, deck_t1, n0), "build: the current song's text changed (%u, %u bytes)", n0, n1);
    fa1 = file_bytes(pa, dbt_fb, sizeof dbt_fb);
    CHECK(fa0 == fa1 && !memcmp(dbt_fa, dbt_fb, fa0), "build: the background's file changed");
    deck_enter(deck_bg());
    for (t = 0, k = 0; t < 4; t++)
        k += tracks[t].slots_[S_MIDI].mem != 0;
    CHECK(k == 4 && tracks[4].slots_[S_ENGINE].mem && patch == a, "build: behind %u seqs, sampler %p, song %u", k,
          tracks[4].slots_[S_ENGINE].mem, patch);
    CHECK(tracks[0].slots_[S_MIDI].value[8] == (float)(48 + 0 + 2048), "build: T1's step behind %.0f", tracks[0].slots_[S_MIDI].value[8]);
    deck_leave();
    for (k = 0; k < 3000 && (decks[deck_bg()].smp_[4][0].loading); k++) {   /* its sample, a piece a step */
        unsigned long s0 = work[WK_SECTOR];
        deck_build_step();
        CHECK(work[WK_SECTOR] - s0 <= 1, "build: a sample step read %lu sectors", work[WK_SECTOR] - s0);
        hr_run(1);
    }
    CHECK(!decks[deck_bg()].smp_[4][0].loading && decks[deck_bg()].smp_[4][0].id >= 0, "build: the sample behind not read");
    build_piece = piece;                    /* again, by the main loop on its own while playing */
    CHECK(deck_build_start(a), "build: not begun again");
    for (k = 0; k < 3000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    CHECK(decks[deck_bg()].ready, "build: the main loop did not build it (%u%%)", deck_build_pct());
    deck_build_clear();                     /* behind emptied, for the tests after */
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    CHECK(lab_forget_song(a) == 0, "build: its song not deleted");
    patch_scan();                           /* (b's file went before: out of the list) */
    f_unlink("0:/SHUTTLE/DATA/SAMPLES/DB.WAV");
    free(hr_stick), hr_stick = 0, hr_stick_n = 0;   /* the stick out */
}

/* The slow starts in pieces (Task 4): a song with big states (delay on send A, wavetable on T2,
 * grains on T3's FX A) built behind: no step clears more than 16 KB or makes more than one module,
 * and the delay built so plays bit for bit as one made at once. */
static void deck_zero_test(void)
{
    unsigned a, c, k, steps = 0, was = patch;
    int more = 1;
    uint32_t piece = build_piece;
    unsigned long z = 0, big;
    static float l0[BLOCK_FRAMES], r0[BLOCK_FRAMES], l1[BLOCK_FRAMES], r1[BLOCK_FRAMES];
    for (a = SONG_MAX - 1; a > 1 && (song_on[a] || a == was); a--)
        ;
    track_use(0), slots[S_FX2].file = find_file("delay", MOD_EFFECT), swap_slot(S_FX2);
    track_use(1), slots[S_ENGINE].file = find_file("wavetable", MOD_ENGINE), swap_slot(S_ENGINE);
    track_use(2), slots[S_FX1].file = find_file("grains", MOD_EFFECT), swap_slot(S_FX1);
    CHECK(tracks[0].slots_[S_FX2].mem && tracks[1].slots_[S_ENGINE].mem && tracks[2].slots_[S_FX1].mem, "zero: modules not made");
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    tracks[0].slots_[S_FX2].file = tracks[1].slots_[S_ENGINE].file = tracks[2].slots_[S_FX1].file = -1;
    load_all();
    for (c = a - 1; c > 1 && (song_on[c] || c == was); c--)
        ;
    cfg_save(c), hr_run(20);                /* (a song in front other than a: the empty one) */
    build_piece = BLOCK_CYCLES * 2;         /* the test takes each step */
    CHECK(deck_build_start(a), "zero: not begun (%s; a %u patch %u was %u on1 %u)", status, a, patch, was, song_on[1]);
    for (k = 0; k < 4000 && more; k++) {
        unsigned long c0 = work[WK_CREATE], z0 = work[WK_ZERO];
        more = deck_build_step(), steps++, z += work[WK_ZERO] - z0;
        CHECK(work[WK_CREATE] - c0 <= 1 && work[WK_ZERO] - z0 <= 16384, "zero: step %u: %lu creates, %lu bytes cleared",
              k, work[WK_CREATE] - c0, work[WK_ZERO] - z0);
    }
    CHECK(!more && decks[deck_bg()].ready, "zero: not built after %u steps", steps);
    big = files[find_file("delay", MOD_EFFECT)].desc->state_size + files[find_file("grains", MOD_EFFECT)].desc->state_size
        + files[find_file("wavetable", MOD_ENGINE)].desc->state_size;
    CHECK(z >= big, "zero: %lu bytes cleared in pieces of %lu", z, big);
    deck_enter(deck_bg());
    {
        struct slot *sl = &tracks[0].slots_[S_FX2];
        void *m;
        unsigned i;
        CHECK(sl->mem && tracks[1].slots_[S_ENGINE].mem && tracks[2].slots_[S_FX1].mem, "zero: behind not made");
        m = mod_instance(sl->desc, seed_host(S_FX2, 0));
        CHECK(m != 0, "zero: no delay made at once");
        for (i = 0; m && i < sl->nvalues; i++)
            sl->desc->set_param(m, i, (int)i == sl->mix_i ? 100 : sl->value[i]);
        for (k = 0; m && k < 40; k++) {     /* an impulse, then its echoes */
            for (i = 0; i < BLOCK_FRAMES; i++)
                l0[i] = l1[i] = r0[i] = r1[i] = k == 0 && i == 0 ? 1.0f : 0.0f;
            sl->desc->process(sl->mem, l0, r0, BLOCK_FRAMES), sl->desc->process(m, l1, r1, BLOCK_FRAMES);
            CHECK(!memcmp(l0, l1, sizeof l0) && !memcmp(r0, r1, sizeof r0), "zero: the delay built in pieces differs, block %u", k);
        }
    }
    deck_leave();
    build_piece = piece;
    deck_build_clear();
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "zero: its songs not deleted");
}

/* The trash (docs/design/2026-11-25-song-names-design.md, "The trash"; the gesture the
 * user's, 2026-11-26): NO held + KEEP on the SONG list throws the song it shows away: out of the
 * list at once, its file to PATCH/TRASH/ at the stop, its name kept; BACK brings it back; the list
 * shows "trash: N" after "a new song" and the songs in it; OK restores one, OK on the entry asks and
 * empties; thrown away from the trash, gone. An index rebuilt keeps the trash. */
static int song_file_at(const char *dir, unsigned n)
{
    char path[48];
    FILINFO fi;
    snprintf(path, sizeof path, "%s/%08X.CFG", dir, (unsigned)song_id[n]);
    return f_stat(path, &fi) == FR_OK;
}
static unsigned song_free_slot(void)
{
    unsigned a;
    for (a = SONG_MAX - 1; a > 1 && (song_id[a] || a == patch); a--)
        ;
    return a;
}
static void song_list_to(unsigned n)        /* the set's SONG, TYPE to song n (or trash_at n) */
{
    unsigned i;
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    for (i = 0; i < 400 && patch_shown != n && trash_at != (int)n; i++)
        hr_turn(ENC_TYPE, 1), hr_run(40);
}
/* The song lists' helpers (lists_test and the cut's list run) */
static char sl_buf[512];
static const char *file_text(const char *path)
{
    FIL f;
    UINT got = 0;
    sl_buf[0] = 0;
    if (f_open(&f, path, FA_READ) == FR_OK) {
        f_read(&f, sl_buf, sizeof sl_buf - 1, &got), f_close(&f);
        sl_buf[got] = 0;
    }
    return sl_buf;
}
static void file_put(const char *path, const char *t)
{
    FIL f;
    UINT got;
    f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE), f_write(&f, t, strlen(t), &got), f_close(&f);
}
static unsigned white_key(unsigned i)       /* white key i (0-21, from the lowest): its id */
{
    unsigned k;
    int w;
    for (k = 0; k < 40; k++)
        if (ui_key_semitone(k, &w) >= 0 && w == (int)i)
            return k;
    return 0;
}
static void with_white(uint8_t held, unsigned i)
{
    hr_down(held), hr_key_down(white_key(i)), hr_key_up(white_key(i)), hr_up(held), hr_run(2);
}
static unsigned list_songs(unsigned *a, unsigned *b, unsigned *c)  /* three songs saved; the one loaded kept */
{
    char was_name[NAME_LEN];
    unsigned home = patch;
    snprintf(was_name, sizeof was_name, "%s", song_name);
    cfg_save(home), hr_run(5);
    *a = song_free_slot(), snprintf(song_name, sizeof song_name, "Amber Fox"), cfg_save(*a), hr_run(5);
    *b = song_free_slot(), snprintf(song_name, sizeof song_name, "Blue Kite"), cfg_save(*b), hr_run(5);
    *c = song_free_slot(), snprintf(song_name, sizeof song_name, "Cold Rain"), cfg_save(*c), hr_run(5);
    snprintf(song_name, sizeof song_name, "%s", was_name), cfg_save(home), hr_run(5);
    return home;
}
static void lists_clear(void)
{
    char path[40];
    unsigned l;
    for (l = 0; l < NLISTS; l++)
        list_path(path, l), f_unlink(path);
    f_unlink(p_setlist);
    list_run = list_view = -1, list_detour = 0, lists_load();
}
/* The cut (Task 5): OK on a song builds it behind, OK again cuts to it on the grid; TRACKS + OK cuts
 * between the decks, BACK after a cut cues the cut back; the old song stays behind, ready. */
static unsigned cut_songs(unsigned *c)      /* two songs saved: a (two seqs) and c (one), c loaded */
{
    unsigned a, t, was = patch;
    int seq = find_file("seq", MOD_MIDI);
    for (a = SONG_MAX - 1; a > 1 && (song_on[a] || a == was); a--)
        ;
    for (*c = a - 1; *c > 1 && (song_on[*c] || *c == was); (*c)--)
        ;
    for (t = 0; t < 2; t++)
        track_use(t), slots[S_MIDI].file = seq, swap_slot(S_MIDI);
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    track_use(1), slots[S_MIDI].file = -1, swap_slot(S_MIDI), track_use(focus_track);
    cfg_save(*c), hr_run(20);
    return a;
}
static int cut_wait(unsigned n, unsigned max)    /* blocks until song n plays (and its tracks started) */
{
    unsigned k, t, due = 1;
    for (k = 0; k < max && patch != n; k++)
        hr_run(1);
    for (; k < max && due; k++)
        for (hr_run(1), due = 0, t = 0; t < NTRACKS; t++)
            due |= tracks[t].relaunch_due;
    return patch == n;
}
/* A new song while playing (the user, 2026-11-27, the review B11): OK on SONG's "a new song" is a cut
 * on the grid to an empty song built behind (its tails ring on), at the tempo heard, the sends ready,
 * and the panel lands on T1's VOICE to choose a sound. */
/* The first start (no SHUTTLE.CFG): a curated engine, never one on the shelf (the review 2026-11-27, 31). */
static void first_engine_test(void)
{
    int f = first_engine();
    CHECK(f >= 0 && !files[f].shelf && files[f].kind == MOD_ENGINE, "first engine: %d %s (shelf %u)", f,
          f >= 0 ? files[f].title : "-", f >= 0 ? files[f].shelf : 0);
}

static void new_song_cut_test(void)
{
    unsigned a, c, k, t, i, grid = (unsigned)mix[X_GRID], empty = 1;
    int was_run = ui.running;
    float bpm;
    a = cut_songs(&c);                      /* (c playing) */
    mix[X_GRID] = 2;
    if (!ui.running)
        play_stop(), hr_run(20);
    deck_build_clear();
    bpm = mix[X_TEMPO];
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    for (i = 0; i < 200 && empty_asked < 0; i++)
        hr_turn(ENC_TYPE, -1), hr_run(20);
    CHECK(empty_asked >= 0, "new cut: no \"a new song\"");
    k = (unsigned)empty_asked, song_dirty = 0;
    hr_press(B_OK), hr_run(5);
    CHECK(patch == c && deck_bg_song() == k && song_due == k, "new cut: not cued: So%u, behind %u, due %u (new %u) '%s'",
          patch, deck_bg_song(), song_due, k, status);
    {                                       /* OK again (a double tap): now, not at the bar (the user) */
        unsigned at = (unsigned)clk.pos, bar = (unsigned)bar_ticks();
        hr_press(B_OK);
        for (i = 0; i < 400 && patch != k; i++)
            hr_run(1);
        CHECK(patch == k && (unsigned)clk.pos - at < bar, "new cut: OK again not now (So%u after %u of %u ticks) '%s'",
              patch, (unsigned)clk.pos - at, bar, status);
    }
    CHECK(cut_wait(k, 6000), "new cut: no cut (So%u) '%s'", patch, status);
    for (t = 0; t < NTRACKS; t++)
        empty &= track_empty(t);
    CHECK(empty && tracks[0].slots_[S_FX2].mem && tracks[1].slots_[S_FX2].mem && fabsf(mix[X_TEMPO] - bpm) < 0.01f,
          "new cut: empty %u, sends %p %p, tempo %g (was %g)", empty, tracks[0].slots_[S_FX2].mem,
          tracks[1].slots_[S_FX2].mem, mix[X_TEMPO], bpm);
    CHECK(focus_track == 0 && ui.focus == ST_VOICE && !set_focus, "new cut: the panel: T%u, focus %u, set %d",
          focus_track + 1, ui.focus, set_focus);
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "new cut: its songs not deleted");
}
/* TRACKS + OK pressed late, just after a queued mute fired: not a cut (the user, round 2, the review's
 * 13); half a second on, it cuts as before. */
static void late_cut_test(void)
{
    unsigned a, c, k, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    uint32_t fired;
    a = cut_songs(&c);
    mix[X_GRID] = 1;
    if (!ui.running)
        play_stop(), hr_run(20);
    set_go();
    song_list_to(a), hr_press(B_OK), hr_run(1);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    set_back();
    CHECK(decks[deck_bg()].ready && patch_shown == patch && !song_due, "late: a behind not ready (%s)", status);
    tracks[1].mute_due = 1;                 /* a mute queued (TRACKS + a low black) */
    for (k = 0; k < 4000 && tracks[1].mute_due; k++)
        hr_run(1);
    fired = ui.now;                         /* (TRACKS + OK, late for the mute, cut: the set now, B1) */
    (void)fired;
    hr_press(B_NO), hr_run(1);
    if (tracks[1].muted)
        tracks[1].mute_due = 1, hr_run(400);
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "late: its songs not deleted");
}
/* The send bypass (T1's and T2's FX B) is the set's switch: not in a state, not in the song (the
 * user, round 2, the review's 15). */
/* Up to three MIDI FX a track (the user, round 3): MIDI FX's pages run on from one to the next,
 * then `+ add`; TYPE fills the one shown; they run in the order added; each has its own bypass
 * (the stage held + OK, on the one shown); the chain row joins them; the song keeps the order. */
static void mfx_chain_names(char *out, size_t z)
{
    unsigned l[NMFX], n = mfx_list(trk, l), i;
    out[0] = 0;
    for (i = 0; i < n; i++)
        snprintf(out + strlen(out), z - strlen(out), "%s%s", i ? ">" : "", slots[l[i]].desc->name);
}
static void mfx_to_add(void)                /* MIDI FX again until the `+ add` page */
{
    unsigned k;
    for (k = 0; k < 40 && slots[stage_slot(ST_MFX)].mem; k++)
        hr_press(stage_btn[ST_MFX]);
}
static void mfx_three_test(void)
{
    char names[64];
    unsigned k, one;
    int s;
    song_new();
    hr_press(stage_btn[ST_VOICE]);
    CHECK(load_named("wavetable") && slots[S_ENGINE].mem, "mfx3: no wavetable");
    hr_press(stage_btn[ST_MFX]);
    CHECK(ui.focus == ST_MFX && stage_slot(ST_MFX) == S_MFX && !slots[S_MFX].mem, "mfx3: MIDI FX not on its first, empty");
    CHECK(load_named("scale") && slots[S_MFX].mem, "mfx3: scale not loaded");
    mfx_to_add();
    s = stage_slot(ST_MFX);
    CHECK(s != S_MFX && !slots[s].mem && !strcmp(stage_page_name(), "+ add"), "mfx3: no `+ add` after scale's pages (%d, '%s')",
          s, stage_page_name());
    CHECK(load_named("chord") && slots[s].mem, "mfx3: chord not added");
    mfx_to_add();
    CHECK(load_named("arp"), "mfx3: arp not added");
    mfx_chain_names(names, sizeof names);
    CHECK(!strcmp(names, "scale>chord>arp"), "mfx3: the chain '%s'", names);
    for (k = 0; k < 40 && slots[stage_slot(ST_MFX)].mem && stage_slot(ST_MFX) != S_MFX; k++)
        hr_press(stage_btn[ST_MFX]);        /* three: no `+ add`, round to the first */
    CHECK(stage_slot(ST_MFX) == S_MFX, "mfx3: three, not round to the first (%d)", stage_slot(ST_MFX));
    CHECK(strchr(stage_module(ST_MFX), '>') && strlen(stage_module(ST_MFX)) <= 6, "mfx3: the chain row says '%s'",
          stage_module(ST_MFX));
    /* the chain: arp off, scale and chord: one key, a chord */
    for (k = 0; k < 40 && strcmp(slots[stage_slot(ST_MFX)].desc->name, "arp"); k++)
        hr_press(stage_btn[ST_MFX]);
    with(stage_btn[ST_MFX], B_OK);          /* the one shown bypassed, the others not */
    CHECK(ui.bypass & slot_bypass_bit((unsigned)stage_slot(ST_MFX)) && !(ui.bypass & slot_bypass_bit(S_MFX)),
          "mfx3: arp's bypass %x", ui.bypass);
    {                                       /* dimmed in the chain row, that one alone (the user, round 3) */
        unsigned l[NMFX], j, n = mfx_list(trk, l), f2 = 9, b2 = 9;
        char want[8];
        for (j = 0; j < n && l[j] != (unsigned)stage_slot(ST_MFX); j++)
            ;
        hr_run(100);
        snprintf(want, sizeof want, "|b%x", 1u << j);
        sscanf(sc_sig[1], "%u %u", &f2, &b2);
        CHECK(strstr(sc_sig[1], want) && !(b2 >> ST_MFX & 1), "mfx3: the chain row's bypass: %s (want %s)", sc_sig[1], want);
    }
    hr_key_down(12), hr_run(30);
    one = held_sounding();
    hr_key_up(12), hr_run(200);
    CHECK(one >= 3, "mfx3: scale>chord gave %u notes", one);
    for (k = 0; k < 40 && strcmp(slots[stage_slot(ST_MFX)].desc->name, "chord"); k++)
        hr_press(stage_btn[ST_MFX]);
    with(stage_btn[ST_MFX], B_OK);
    hr_key_down(12), hr_run(30);
    one = held_sounding();
    hr_key_up(12), hr_run(200);
    CHECK(one == 1, "mfx3: chord bypassed, still %u notes", one);
    with(stage_btn[ST_MFX], B_OK);          /* (the chord back) */
    /* taken out: the others close up; one added goes last; BACK brings the one taken out back */
    s = stage_slot(ST_MFX);
    hr_down(stage_btn[ST_MFX]);             /* MFX held + SELECT to `-`, OK (D34) */
    for (k = 0; k < 200 && pending != -1; k++)
        hr_turn(ENC_TYPE, -1);
    hr_press(B_OK), hr_up(stage_btn[ST_MFX]), hr_run(5);
    CHECK(!slots[s].mem, "mfx3: chord not taken out ('%s')", status);
    mfx_chain_names(names, sizeof names);
    CHECK(!strcmp(names, "scale>arp"), "mfx3: after chord out '%s'", names);
    with(B_TRACKS, B_NO), hr_run(5);
    mfx_chain_names(names, sizeof names);
    CHECK(!strcmp(names, "scale>chord>arp"), "mfx3: BACK gave '%s'", names);
    with(B_TRACKS, B_NO), hr_run(5);
    mfx_to_add();
    CHECK(load_named("accent"), "mfx3: accent not added");
    mfx_chain_names(names, sizeof names);
    CHECK(!strcmp(names, "scale>arp>accent"), "mfx3: added after a gap '%s'", names);
    /* the song keeps them, in order, with their bypasses */
    hr_keep(), hr_run(50);
    load_patch(patch), hr_run(50);
    mfx_chain_names(names, sizeof names);
    CHECK(!strcmp(names, "scale>arp>accent") && ui.bypass & slot_bypass_bit(mfx_slot_at(trk, 1)), "mfx3: loaded '%s' (bypass %x)",
          names, ui.bypass);
}
/* The page on a track switch (the owner, 2026-12-01): the stage you are on, if the new track has
 * it; leaving an empty stage (filling it track by track): that stage; else VOICE. A song loaded:
 * VOICE. */
/* Off with unsaved changes (the owner, 2026-12-01): the question waits 5 s; KEEP held 0.4 s saves,
 * a tap doesn't; nothing pressed: off (the work in RECOVER as before) */
static void power_ask_test(void)
{
    uint32_t held = 0, ms;
    int r = 0;
    for (ms = 0; ms < 4999 && !r; ms++)
        r = pwr_answer(ms, 0, &held);
    CHECK(!r && pwr_answer(PWR_ASK_MS, 0, &held) < 0, "power off: the question didn't end at 5 s (%d)", r);
    held = 0;
    for (ms = 1000; ms < 1300; ms++)        /* a tap of KEEP: no save */
        CHECK(!pwr_answer(ms, 1, &held), "power off: KEEP for %u ms saved", ms - 1000);
    CHECK(!pwr_answer(1300, 0, &held), "power off: a tap let go");
    for (ms = 2000, r = 0; ms < 3000 && !r; ms++)
        r = pwr_answer(ms, 1, &held);
    CHECK(r > 0 && ms - 2000 >= 400 && ms - 2000 <= 402, "power off: KEEP held saved after %u ms (%d)", ms - 2000, r);
    held = 0;                               /* held into the last moment: still saves */
    CHECK(!pwr_answer(4700, 1, &held) && pwr_answer(5100, 1, &held) > 0, "power off: a hold across the end not taken");
    {   /* the battery at BAT! (its lowest reading): warned at once and each minute; off (the question
         * first) after PWR_BAT_CRIT_S; a flicker to B1 keeps the count, B2 or outside power ends it */
        uint32_t since = 0, t, warns = 0, off = 0;
        CHECK(pwr_low(3, 10, &since) == 0 && pwr_low(-1, 11, &since) == 0, "battery: warned while full");
        CHECK(pwr_low(0, 100, &since) == 1, "battery: BAT! not warned at once");
        for (t = 101; t < 100 + PWR_BAT_CRIT_S && !off; t++) {
            int w = pwr_low(t % 7 ? 0 : 1, t, &since);
            warns += w == 1, off = w == 2;
        }
        CHECK(!off && warns == PWR_BAT_CRIT_S / 60 - 1 + (PWR_BAT_CRIT_S % 60 != 0), "battery: %u warnings, off %u before the end", warns, off);
        CHECK(pwr_low(0, 100 + PWR_BAT_CRIT_S, &since) == 2, "battery: not off after %u s at BAT!", PWR_BAT_CRIT_S);
        CHECK(pwr_low(2, 2000, &since) == 0 && pwr_low(0, 2001, &since) == 1, "battery: B2 didn't end it");
    }
}

static void page_rule_test(void)
{
    int fm = find_file("fm", MOD_ENGINE), seq = find_file("seq", MOD_MIDI);
    unsigned t;
    if (ui.running)
        play_stop(), hr_run(50);
    for (t = 0; t < 3; t++) {               /* T1 fm + seq, T2 fm, T3 empty */
        track_use(t);
        slots[S_ENGINE].file = t < 2 ? fm : -1, swap_slot(S_ENGINE);
        slots[S_MIDI].file = t == 0 ? seq : -1, swap_slot(S_MIDI);
        slots[S_FX1].file = -1, swap_slot(S_FX1);
    }
    if (set_focus)                          /* (out of the set: leaving it gives its own page back) */
        with(B_TRACKS, ui_stage_btn[focus_track]), hr_run(5);
    if (focus_track)                        /* (T1 again would be the set) */
        with(B_TRACKS, ui_stage_btn[0]), hr_run(5);
    ui.focus = ST_SOURCE;
    with(B_TRACKS, ui_stage_btn[1]), hr_run(5);
    CHECK(focus_track == 1 && ui.focus == ST_VOICE && strstr(status, "T2 VOICE"),
          "page rule: T1's SOURCE to T2 (no source): page %u (%s)", ui.focus, status);
    ui.focus = ST_INSERT;                   /* T2's empty INSERT: on purpose */
    with(B_TRACKS, ui_stage_btn[2]), hr_run(5);
    CHECK(focus_track == 2 && ui.focus == ST_INSERT, "page rule: an empty INSERT left: page %u", ui.focus);
    with(B_TRACKS, ui_stage_btn[0]), hr_run(5);
    CHECK(ui.focus == ST_INSERT, "page rule: empty INSERT again to T1: page %u", ui.focus);
    ui.focus = ST_VOICE;
    with(B_TRACKS, ui_stage_btn[1]), hr_run(5);
    CHECK(focus_track == 1 && ui.focus == ST_VOICE, "page rule: VOICE to VOICE: page %u", ui.focus);
    with(B_TRACKS, ui_stage_btn[0]), hr_run(5);
    ui.focus = ST_SOURCE;
    with(B_TRACKS, ui_stage_btn[2]), hr_run(5);
    CHECK(focus_track == 2 && ui.focus == ST_VOICE, "page rule: T1's SOURCE to empty T3: page %u", ui.focus);
    with(B_TRACKS, ui_stage_btn[0]), hr_run(5);
    ui.focus = ST_SOURCE;
    load_patch(patch), hr_run(20);
    CHECK(ui.focus == ST_VOICE, "a song loaded: page %u, not VOICE", ui.focus);
}
/* Saving (the owner, 2026-12-01): a KEEP tap only says how; held 0.4 s it saves; BACK right after a
 * save puts the file as it was back (the work stays, unsaved), again: forward. */
static void save_back_test(void)
{
    unsigned a, c;
    a = cut_songs(&c);
    if (ui.running)
        play_stop(), hr_run(50);
    load_patch(c), hr_run(20);
    tracks[0].level = 40, song_edit(), hr_keep(), hr_run(20);
    CHECK(!song_dirty && strstr(status, "saved"), "save: %s", status);
    tracks[0].level = 70, song_edit(), hr_run(5);
    hr_press(B_KEEP), hr_run(5);
    CHECK(song_dirty && !strcmp(status, "hold KEEP to save"), "save: a KEEP tap saved (%s)", status);
    {                                       /* held past 0.4 s: nothing yet, the cue (the message, the
                                             * title's * flashing); the save as it is let go (the owner,
                                             * 2026-12-04) */
        unsigned on = 0, off = 0, k;
        hr_down(B_KEEP), hr_run(UI_KEEP_HOLD / 48 + 20);
        CHECK(song_dirty && strstr(status, "let go: save"), "save: KEEP held 0.4 s: saved, or no cue (%s)", status);
        for (k = 0; k < 40; k++) {
            on += view_dirty() != 0, off += !view_dirty();
            hr_run(25);
        }
        CHECK(on > 5 && off > 5, "save: KEEP held 0.4 s: the * not flashing (%u on, %u off)", on, off);
        CHECK(song_dirty, "save: saved before KEEP was let go");
        hr_up(B_KEEP), hr_run(20);
    }
    CHECK(!song_dirty && strstr(status, "BACK"), "save: no BACK offered (%s)", status);
    with(B_TRACKS, B_NO), hr_run(5);
    CHECK(song_dirty && tracks[0].level == 70 && strstr(status, "back"), "save BACK: dirty %u, level %g (%s)",
          song_dirty, tracks[0].level, status);
    load_patch(c), hr_run(20);
    CHECK(tracks[0].level == 40, "save BACK: the file has level %g, not the one before the save (40)", tracks[0].level);
    tracks[0].level = 70, song_edit(), hr_keep(), hr_run(20);
    with(B_TRACKS, B_NO), hr_run(5);
    with(B_TRACKS, B_NO), hr_run(5);        /* forward: the save again */
    CHECK(!song_dirty && strstr(status, "forward"), "save BACK, forward: dirty %u (%s)", song_dirty, status);
    load_patch(c), hr_run(20);
    CHECK(tracks[0].level == 70, "save forward: the file has level %g (70)", tracks[0].level);
    /* playing: the file waits for the stop; BACK before it calls the save off */
    hr_press(B_PLAY), hr_run(100);
    tracks[0].level = 55, song_edit(), hr_keep(), hr_run(200);
    with(B_TRACKS, B_NO), hr_run(5);
    CHECK(song_dirty && strstr(status, "back"), "save BACK playing: dirty %u (%s)", song_dirty, status);
    play_stop(), hr_run(3000);
    load_patch(c), hr_run(20);
    CHECK(tracks[0].level == 70, "save BACK playing: the file has level %g (70: the save called off)", tracks[0].level);
    /* saved playing, written at the stop; playing again, BACK: the old file back at the next stop */
    hr_press(B_PLAY), hr_run(100);
    tracks[0].level = 33, song_edit(), hr_keep(), hr_run(200);
    play_stop(), hr_run(3000);
    hr_press(B_PLAY), hr_run(100);
    with(B_TRACKS, B_NO), hr_run(5);
    CHECK(song_dirty && strstr(status, "back"), "save BACK after its stop: dirty %u (%s)", song_dirty, status);
    play_stop(), hr_run(3000);
    load_patch(c), hr_run(20);
    CHECK(tracks[0].level == 70, "save BACK after its stop: the file has level %g (70)", tracks[0].level);
    (void)a;
}
/* The mix in scenes (the user, round 3): every scene holds each track's level, pan and sends; a
 * launch (or a morph) sets them, under a mute too; a fader ridden after shows `Sc1*` until KEEP +
 * the scene stores it; the master stays the song's; the song keeps them (G lines). */
static void scene_mix_test(void)
{
    unsigned a, c, t;
    float master;
    a = cut_songs(&c);
    load_patch(a), hr_run(20);
    if (ui.running)
        play_stop(), hr_run(50);
    mix[X_GLIDE] = 0;
    master = mix[X_MASTER];
    for (t = 0; t < NTRACKS; t++)
        tracks[t].level = 50 + 5 * t, tracks[t].pan = 0, tracks[t].send = 10, tracks[t].send2 = 0;
    with_key(B_KEEP, 10), hr_run(5);        /* scene 1: these */
    CHECK(sets[0].used && fabsf(sets[0].mix[1][0] - 55) < 0.01f, "scene mix: scene 1 kept no mix (%g)", sets[0].mix[1][0]);
    tracks[0].level = 20, tracks[1].pan = -40, tracks[1].send = 70, tracks[1].send2 = 30;
    with_key(B_KEEP, 11), hr_run(5);        /* scene 2: those */
    CHECK(!scene_mix_ridden(), "scene mix: ridden after KEEP");
    with_key(B_TRACKS, 10), hr_run(20);     /* scene 1 */
    CHECK(set_on == 0 && fabsf(tracks[0].level - 50) < 0.01f && fabsf(tracks[1].pan) < 0.01f && fabsf(tracks[1].send - 10) < 0.01f
          && fabsf(tracks[1].send2) < 0.01f, "scene mix: scene 1 set %g %g %g %g", tracks[0].level, tracks[1].pan,
          tracks[1].send, tracks[1].send2);
    CHECK(!scene_mix_ridden() && fabsf(mix[X_MASTER] - master) < 0.01f, "scene mix: ridden at the launch, or the master moved");
    tracks[1].level += 12;                  /* a fader ridden: Sc1* */
    CHECK(scene_mix_ridden(), "scene mix: a fader ridden, no *");
    with_key(B_KEEP, 10), hr_run(5);        /* KEEP + scene 1: stored, the * gone */
    CHECK(!scene_mix_ridden() && fabsf(sets[0].mix[1][0] - 67) < 0.01f, "scene mix: KEEP did not store the ride (%g)", sets[0].mix[1][0]);
    tracks[1].live_mute = 1, mute_apply(1); /* a mute held: the launch sets the level all the same */
    with_key(B_TRACKS, 11), hr_run(20);
    CHECK(set_on == 1 && fabsf(tracks[0].level - 20) < 0.01f && fabsf(tracks[1].pan + 40) < 0.01f && fabsf(tracks[1].send - 70) < 0.01f,
          "scene mix: scene 2 set %g %g %g", tracks[0].level, tracks[1].pan, tracks[1].send);
    tracks[1].live_mute = 0, mute_apply(1);
    /* a morph by hand moves them part way; the glide moves them over its time */
    hr_down(B_TRACKS), hr_key_down(BLACK(10));
    for (t = 0; t < 8; t++)
        hr_turn(ENC_1, 1), hr_run(60);      /* (slowly: a few percent a detent) */
    CHECK(tracks[0].level > 21 && tracks[0].level < 49, "scene mix: a hand morph left T1 at %g", tracks[0].level);
    hr_key_up(BLACK(10)), hr_up(B_TRACKS), hr_run(5);
    hr_press(B_OK), hr_run(5);
    CHECK(fabsf(tracks[0].level - 50) < 0.01f, "scene mix: the morph taken, T1 %g", tracks[0].level);
    mix[X_GLIDE] = 2, mix[X_GRID] = 0;
    play_stop(), hr_run(20);
    with_key(B_TRACKS, 11), hr_run(100);
    CHECK(tracks[0].level < 49 && tracks[0].level > 21 && !scene_mix_ridden(), "scene mix: gliding, T1 %g", tracks[0].level);
    hr_run(3000);
    CHECK(fabsf(tracks[0].level - 20) < 0.01f, "scene mix: the glide's end, T1 %g", tracks[0].level);
    play_stop(), hr_run(20);
    mix[X_GLIDE] = 0;
    /* the song keeps them */
    hr_keep(), hr_run(50);
    load_patch(c), hr_run(20), load_patch(a), hr_run(20);
    CHECK(sets[0].used && fabsf(sets[0].mix[1][0] - 67) < 0.01f && fabsf(sets[1].mix[1][1] + 40) < 0.01f,
          "scene mix: not kept by the song (%g %g)", sets[0].mix[1][0], sets[1].mix[1][1]);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "scene mix: its songs not deleted");
    {                                       /* the scene strip marks a ridden mix (the user: `Sc1*`
                                             * seldom fits the title): a bar over its cell */
        static struct shuttle_view v;
        static uint16_t was[2 * W];
        unsigned i, d = 0;
        v.set_no = 2, v.sc_used = 3, v.set_dev = 0;
        sc_bottom(&v);                      /* (the bottom bar's sc group, screen v2) */
        memcpy(was, fb + SC_BOT_Y * W, sizeof was);
        v.set_dev = 1;
        sc_bottom(&v);
        for (i = 0; i < 2 * W; i++)
            d += fb[SC_BOT_Y * W + i] != was[i];
        CHECK(d >= 4 && d <= 20, "scene mix: the strip's mark changed %u pixels of its top rows", d);
    }
}
/* Knob recording (the user, 2026-11-27, third round): a seq track's stage knobs turned while REC
 * records are kept as lanes in the state, 4 points a step, played back interpolated; the hand wins
 * until a loop after its last turn; NO held + a turn clears a lane (BACK brings it back). */
static unsigned lane_pts(unsigned l)
{
    unsigned i, n = 0;
    for (i = 0; i < LANE_PTS; i++)
        n += trk->lanes_.v[l][i] != LANE_EMPTY;
    return n;
}
static void lane_range(unsigned ms, int ci, float *lo, float *hi)
{
    unsigned n;
    *lo = 1e9f, *hi = -1e9f;
    for (n = 0; n < ms / 10; n++) {
        float v = slots[S_ENGINE].value[ci];
        *lo = v < *lo ? v : *lo, *hi = v > *hi ? v : *hi;
        hr_run(10);
    }
}
static void lane_scale_test(void)          /* a point on an exponential knob: as fine low as high */
{
    static const struct mod_param cut = { "cutoff", "Hz", 30, 8000, 350, MOD_EXP, 0, { 0 } };
    static const struct mod_param tune = { "tune", "st", -12, 12, 0, MOD_INT, 0, { 0 } };
    float v;
    v = lane_val(&cut, lane_pt(&cut, 100));
    CHECK(fabsf(v - 100) < 3, "lanes: 100 Hz kept as %g", v);
    v = lane_val(&cut, lane_pt(&cut, 5000));
    CHECK(fabsf(v - 5000) < 150, "lanes: 5000 Hz kept as %g", v);
    v = lane_val(&tune, 127.4f);            /* between two points: a whole step */
    CHECK(v == (float)(int)v, "lanes: a stepped knob at %g", v);
}
/* A lane's timers go with the lane: a knob newly recorded into a slot another used is not held off
 * by its hand, its glide or its last point; a state's lanes come in fresh; a bounce's clear takes
 * the states' lanes too (the review of round 3) */
static void lane_timer_test(void)
{
    static struct scene_set c;
    unsigned l, g;
    track_use(focus_track = 0);
    CHECK(slots[S_ENGINE].mem != 0, "lane timers: no engine on T1");
    g = tgt(S_ENGINE, 0);
    lane_clear(&trk->lanes_, 0), trk->lanes_.tgt[0] = (uint16_t)g, trk->lanes_.v[0][0] = 10;
    for (l = 0; l < NLANES; l++)
        trk->lane_hand[l] = blk_n, trk->lane_glide[l] = blk_n, trk->lane_wr[l] = 5, trk->lane_wr_at[l] = blk_n;
    CHECK(lane_no_turn(S_ENGINE, 0) && !trk->lanes_.tgt[0], "lane timers: NO + turn did not clear");
    CHECK(trk->lane_hand[0] == 0 && trk->lane_glide[0] == 0 && trk->lane_wr[0] == -1, "lane timers: kept by a cleared lane (%u %u %d)",
          trk->lane_hand[0], trk->lane_glide[0], trk->lane_wr[0]);
    for (l = 0; l < NLANES; l++)
        trk->lane_hand[l] = blk_n, trk->lane_wr[l] = 5;
    scene_take(&c), scene_recall_from(&c);
    CHECK(trk->lane_hand[2] == 0 && trk->lane_wr[3] == -1, "lane timers: kept over a state's recall");
    bk_drop();
    lane_clear(&scenes[2].lanes, 1), scenes[2].lanes.tgt[1] = (uint16_t)g;
    track_clear_quiet(0);
    CHECK(!scenes[2].lanes.tgt[1], "lane timers: a cleared track kept a state's lane");
    track_use(focus_track);
}
/* seq2 (docs/design/2026-12-01-seq2-design.md) in the app: REC from a stop arms, a key starts the
 * take, REC ends it at its bar; the length is set, the notes kept, and its page is the roll with
 * them on it; BACK takes the take back. */
/* seq2's notes, from its block ('S' '2' version count, then 6 bytes a note) */
static unsigned s2_notes(void)
{
    static uint8_t b[MOD_STATE_MAX];
    const struct slot *sl = &slots[S_MIDI];
    unsigned n = sl->mem && sl->desc->save ? sl->desc->save(sl->mem, b, sizeof b) : 0;
    return n >= 4 && b[0] == 'S' && b[1] == '2' ? b[3] : 0;
}
static void seq2_app_test(void)
{
    int was = slots[S_MIDI].file, f = find_file("seq2", MOD_MIDI);
    unsigned i, n0;
    struct shuttle_view rv;
    if (ui.running)
        play_stop(), hr_run(50);
    track_use(focus_track = 0), set_paged = 0;
    CHECK(f >= 0, "seq2: not on the disk");
    slots[S_MIDI].file = f, slots[S_MIDI].nvalues = 0, swap_slot(S_MIDI), hr_run(5);
    CHECK(slots[S_MIDI].mem && !strcmp(slots[S_MIDI].desc->name, "seq2") && rec_k(0) == S_MIDI, "seq2: not loaded (%d)", rec_k(0));
    mix[X_GRID] = 0;
    hr_press(B_REC), hr_run(5);
    CHECK(rec_mark(0) == 'R', "REC's mark armed on an empty track (a first take, dub mode): %c", rec_mark(0));
    CHECK(rec_state(0) == MOD_RS_ARMED, "seq2: REC from a stop not armed (%u)", rec_state(0));
    for (i = 0; i < 3; i++)                 /* three notes, the first starts it */
        hr_key_down(white_key(7 + 2 * i)), hr_run(60), hr_key_up(white_key(7 + 2 * i)), hr_run(60);
    CHECK(ui.running && rec_state(0) == MOD_RS_RECORDING, "seq2: a key didn't start the take (%u, %u)", ui.running, rec_state(0));
    hr_key_down(white_key(14)), hr_run(30);
    memset(&rv, 0, sizeof rv);
    {   /* (the roll in a first take: drawn by seq2 with the keys held given it) */
        unsigned kn = UI_LOWEST + 12 * ui.octave + 24;
        CHECK(view_kind(&rv, &slots[S_MIDI]) && rv.kind == MOD_VIEW_CANVAS && rv.kdraw && rv.kheld && rv.kheld[kn],
              "seq2: the roll not its canvas with the held key (%u)", rv.kind);
    }
    hr_key_up(white_key(14)), hr_run(5);
    hr_press(B_REC), hr_run(5);
    for (i = 0; i < 4000 && rec_state(0) != MOD_RS_IDLE; i++)
        hr_run(1);
    CHECK(rec_state(0) == MOD_RS_IDLE && param_named(S_MIDI, "length", 0) >= 16, "seq2: the take didn't close (%u, length %g)",
          rec_state(0), param_named(S_MIDI, "length", 0));
    memset(&rv, 0, sizeof rv), view_kind(&rv, &slots[S_MIDI]);
    CHECK(rv.view == VIEW_KIND && rv.kind == MOD_VIEW_CANVAS && s2_notes() == 4, "seq2: the roll has %u notes", s2_notes());
    CHECK(rec_mark(0) == 'D', "REC's mark after a take in dub: %c", rec_mark(0));
    rec_replace = 1;
    CHECK(rec_mark(0) == 'R', "REC's mark after a take in replace: %c", rec_mark(0));
    rec_replace = 0;
    CHECK(rv.klow == UI_LOWEST + 12 * ui.octave, "seq2: the roll starts at %u, the keys at %d",
          rv.klow, UI_LOWEST + 12 * ui.octave);
    {   /* the owner (2026-12-01): the roll follows the octave shift, so 1 or 2 octaves can look anywhere */
        int o = ui.octave;
        ui.octave = 1, memset(&rv, 0, sizeof rv), view_kind(&rv, &slots[S_MIDI]);
        CHECK(rv.klow == UI_LOWEST + 12, "seq2: octave +1 left the roll at %u", rv.klow);
        ui.octave = o;
    }
    n0 = s2_notes();
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(5);   /* BACK */
    CHECK(s2_notes() < n0, "seq2: BACK left %u notes", s2_notes());
    play_stop(), hr_run(50);
    {   /* the edit page (item 6): the cursor on the roll, the window on it; encoder 3 up from "-"
         * adds a note there, down to "-" takes it out */
        unsigned at;
        ui.focus = ST_SOURCE, pending = -2, slots[S_MIDI].param_page = 0;
        memset(&rv, 0, sizeof rv), view_kind(&rv, &slots[S_MIDI]);
        CHECK(rv.kpage == 0, "seq2: the roll page not page 0 to draw()");
        slots[S_MIDI].param_page = 1;
        hr_turn(ENC_1, 1), hr_run(30), hr_turn(ENC_1, 1), hr_run(30);
        at = (unsigned)param_named(S_MIDI, "at", 0);
        memset(&rv, 0, sizeof rv), view_kind(&rv, &slots[S_MIDI]);
        n0 = s2_notes();
        CHECK(at == 2 && rv.kpage == 1, "seq2: the cursor: at %u, page %u to draw()", at, rv.kpage);
        hr_turn(ENC_3, 1), hr_run(30);
        CHECK(s2_notes() == n0 + 1 && param_named(S_MIDI, "note len", 0) == 1, "seq2: encoder 3 added no note (%u, len %g)",
              s2_notes(), param_named(S_MIDI, "note len", 0));
        hr_turn(ENC_3, -1), hr_run(30);
        CHECK(s2_notes() == n0, "seq2: down to - left the note (%u)", s2_notes());
        slots[S_MIDI].param_page = 0;
    }
    {   /* KEEP + REC on seq2 (item 6): what was just played kept by the module, as a take (BACK) */
        slots[S_MIDI].nvalues = 0, swap_slot(S_MIDI), hr_run(5);   /* a fresh seq2 */
        play_stop(), hr_run(20);
        for (i = 0; i < 3; i++)
            hr_key_down(white_key(7 + 2 * i)), hr_run(60), hr_key_up(white_key(7 + 2 * i)), hr_run(60);
        hr_run(2500);
        with(B_KEEP, B_REC), hr_run(5);
        CHECK(s2_notes() == 3 && param_named(S_MIDI, "length", 0) >= 16 && strstr(status, "kept"),
              "seq2: KEEP + REC kept %u notes, length %g ('%s')", s2_notes(), param_named(S_MIDI, "length", 0), status);
        hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(5);
        CHECK(s2_notes() == 0, "seq2: BACK after KEEP + REC left %u notes", s2_notes());
        play_stop(), hr_run(20);
    }
    slots[S_MIDI].file = was, slots[S_MIDI].nvalues = 0, swap_slot(S_MIDI), hr_run(5);
}
static void knob_lane_test(void)
{
    unsigned a, c, i, n;
    int ci;
    float v0, v1, lo, hi, vh;
    struct slot *en;
    a = cut_songs(&c);                      /* (c: T1 a seq) */
    if (ui.running)
        play_stop(), hr_run(50);
    track_use(focus_track = 0), ui.focus = ST_VOICE, set_paged = 0;
    slots[S_ENGINE].file = find_file("wavetable", MOD_ENGINE), swap_slot(S_ENGINE);
    en = &slots[S_ENGINE], en->param_page = 0;
    ci = slot_cell(en, 0);
    CHECK(en->mem && ci >= 0 && slot_is_seq(S_MIDI), "lanes: no engine knob (%d) or seq", ci);
    seq_set(SEQ_LEN, 4), seq_set(2, STEP_LEN_DEF);  /* 4 steps of 1/16 */
    for (i = 0; i < 4; i++)
        seq_set(SEQ_STEP + i, 60 + i + 2048);
    mix[X_GRID] = 0;
    en->value[ci] = en->desc->params[ci].min, slot_set(S_ENGINE, (unsigned)ci, en->value[ci]);
    v0 = en->value[ci];
    CHECK(!trk->lanes_.tgt[0], "lanes: a new song's lane");
    play_stop(), hr_run(50);
    hr_press(B_REC), hr_run(5);
    CHECK(rec_state(0) == MOD_RS_DUBBING, "lanes: REC not dubbing (%u)", rec_state(0));
    for (i = 0; i < 16; i++)                /* a sweep up over a loop (4 steps: 0.5 s) */
        hr_turn(ENC_1, 2), hr_run(30);
    v1 = en->value[ci];
    CHECK(trk->lanes_.tgt[0] == tgt(S_ENGINE, (unsigned)ci) && lane_pts(0) >= 10 && lane_pts(0) <= 16,
          "lanes: the turns made no lane (%u, %u points)", trk->lanes_.tgt[0], lane_pts(0));
    CHECK(v1 > v0, "lanes: the knob did not move (%g %g)", v0, v1);
    ui.focus = S_MIX, hr_turn(ENC_1, 1), hr_run(20), ui.focus = ST_VOICE;
    CHECK(!trk->lanes_.tgt[1], "lanes: MIX's knob made a lane");
    hr_press(B_REC), hr_press(B_REC), hr_run(5);   /* a double tap: the end */
    CHECK(rec_state(0) == MOD_RS_IDLE, "lanes: REC not off (%u)", rec_state(0));
    hr_run(1200);                           /* the hand's loop and the glide back */
    lane_range(600, ci, &lo, &hi);
    CHECK(hi - lo > 0.4f * (v1 - v0), "lanes: playback swept %g..%g (recorded %g..%g)", lo, hi, v0, v1);
    CHECK(strstr(sc_sig[6], "|r") != 0, "lanes: no mark on the knob: %s", sc_sig[6]);
    hr_turn(ENC_1, -3), hr_run(10);         /* the hand wins: */
    vh = en->value[ci];
    lane_range(200, ci, &lo, &hi);
    CHECK(lo == vh && hi == vh, "lanes: the hand lost (%g: %g..%g)", vh, lo, hi);
    hr_run(1200);                           /* a loop on: the lane again */
    lane_range(600, ci, &lo, &hi);
    CHECK(hi - lo > 0.4f * (v1 - v0), "lanes: the lane not back (%g..%g)", lo, hi);
    /* four lanes; the fifth told */
    trk->lanes_.tgt[1] = (uint16_t)tgt(S_FX1, 0), trk->lanes_.tgt[2] = (uint16_t)tgt(S_FX1, 1);
    trk->lanes_.tgt[3] = (uint16_t)tgt(S_FX1, 2);
    hr_press(B_REC), hr_run(5);
    hr_turn(ENC_1 + 1, 1), hr_run(20);
    CHECK(strstr(status, "lanes full") != 0, "lanes: a fifth: %s", status);
    hr_press(B_REC), hr_press(B_REC), hr_run(5);
    trk->lanes_.tgt[1] = trk->lanes_.tgt[2] = trk->lanes_.tgt[3] = 0;
    play_stop(), hr_run(50);
    /* NO held + a turn: cleared, the value left; BACK: back */
    vh = en->value[ci];
    hr_down(B_NO), hr_turn(ENC_1, 3), hr_run(5), hr_up(B_NO), hr_run(5);
    CHECK(!trk->lanes_.tgt[0] && en->value[ci] == vh && strstr(status, "cleared"), "lanes: NO + turn: %u, %g (was %g), %s",
          trk->lanes_.tgt[0], en->value[ci], vh, status);
    hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
    CHECK(trk->lanes_.tgt[0] == tgt(S_ENGINE, (unsigned)ci) && lane_pts(0) >= 10, "lanes: BACK: %u, %s", trk->lanes_.tgt[0], status);
    /* a state keeps them; recalled */
    scene_store(1);
    CHECK(scenes[1].lanes.tgt[0] == trk->lanes_.tgt[0], "lanes: a state did not keep them");
    memset(&trk->lanes_, 0, sizeof trk->lanes_);
    scene_recall(1);
    CHECK(trk->lanes_.tgt[0] == tgt(S_ENGINE, (unsigned)ci) && lane_pts(0) >= 10, "lanes: a recall: %u", trk->lanes_.tgt[0]);
    /* the song keeps them */
    hr_keep(), hr_run(50);
    load_patch(a), hr_run(20), load_patch(c), hr_run(20);
    track_use(0);
    n = lane_pts(0);
    CHECK(trk->lanes_.tgt[0] && n >= 10 && scenes[1].lanes.tgt[0], "lanes: not kept by the song (%u, %u points)",
          trk->lanes_.tgt[0], n);
    /* a new module there drops them; BACK brings them back */
    ui.focus = ST_VOICE, pending = find_file("fm", MOD_ENGINE), commit_pending(), hr_run(20);
    CHECK(!trk->lanes_.tgt[0], "lanes: a new engine kept the old one's lane");
    hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
    CHECK(trk->lanes_.tgt[0] && !strcmp(slots[S_ENGINE].desc->name, "wavetable"), "lanes: BACK of the swap: %u, %s",
          trk->lanes_.tgt[0], slots[S_ENGINE].desc->name);
    /* replace clears a lane as it passes */
    play_stop(), hr_run(50);
    hr_press(B_REC), hr_run(500), hr_down(B_NO), hr_press(B_REC), hr_up(B_NO), hr_run(5);  /* dub, NO + REC: replace */
    CHECK(rec_state(0) == MOD_RS_DUBBING && strstr(status, "replace"), "lanes: replace: %s", status);
    hr_run(700);
    CHECK(lane_pts(0) == 0, "lanes: replace left %u points", lane_pts(0));
    hr_press(B_REC), hr_press(B_REC), hr_run(5);
    hr_down(B_NO), hr_press(B_REC), hr_up(B_NO), hr_run(5);    /* (back to dub) */
    play_stop(), hr_run(50);
    mix[X_GRID] = 2;
    load_patch(a), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "lanes: its songs not deleted");
}
static void send_bypass_test(void)
{
    static struct scene_set c;
    static char buf[16384];
    unsigned keep = focus_track, total, was;
    const char *b;
    track_use(0);
    was = ui.bypass;
    ui.bypass |= 1u << S_FX2;
    scene_take(&c);
    CHECK(!(c.bypass & 1u << S_FX2), "send byp: a state took it (%x)", c.bypass);
    c.bypass |= 1u << S_FX2, ui.bypass &= ~(1u << S_FX2);
    scene_recall_from(&c);
    CHECK(!(ui.bypass & 1u << S_FX2), "send byp: a state recalled it (%x)", ui.bypass);
    ui.bypass |= 1u << S_FX2;
    track_use(keep);
    cfg_text(buf, sizeof buf, 1, 0, ~0u, &total, 1);
    b = strstr(buf, "\nT 0 ");
    b = b ? strstr(b, "\nB ") : 0;
    CHECK(b && !(strtoul(b + 3, 0, 10) & 1u << S_FX2), "send byp: saved in the song (%.12s)", b ? b : "-");
    track_use(0), ui.bypass = was, track_use(keep);
}
/* A level pushed past 100 turns the others down; BACK puts their levels back, again forward (the
 * user, round 2, the review's 14). */
static void level_push_test(void)
{
    unsigned a, c, t;
    float was[NTRACKS], pushed[NTRACKS];
    a = cut_songs(&c);
    load_patch(a), hr_run(20);
    CHECK(!track_empty(0) && !track_empty(1), "push: a has no two tracks");
    tracks[0].level = 100, tracks[1].level = 80;
    for (t = 0; t < NTRACKS; t++)
        was[t] = tracks[t].level;
    strip_turn(0, 0, 8, 4);                 /* T1 past 100: the others give way */
    strip_turn(0, 0, 8, 4);
    for (t = 0; t < NTRACKS; t++)
        pushed[t] = tracks[t].level;
    CHECK(tracks[1].level < 79 && bk.kind == BK_LEVELS, "push: T2 %g, BACK kind %u '%s'", tracks[1].level, bk.kind, status);
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(1);
    for (t = 0; t < NTRACKS; t++)
        CHECK(fabsf(tracks[t].level - was[t]) < 0.01f, "push: BACK: T%u %g, not %g '%s'", t + 1, tracks[t].level, was[t], status);
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(1);
    for (t = 0; t < NTRACKS; t++)
        CHECK(fabsf(tracks[t].level - pushed[t]) < 0.01f, "push: forward: T%u %g, not %g", t + 1, tracks[t].level, pushed[t]);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "push: its songs not deleted");
}
static void deck_cut_test(void)
{
    unsigned a, c, k, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    a = cut_songs(&c);
    if (mix[X_GRID] < 0.5f)
        mix[X_GRID] = 1;                    /* (a grid: the cut waits for it) */
    if (!ui.running)
        play_stop(), hr_run(20);
    CHECK(patch == c && ui.running && launch_grid, "cut: set up (patch %u, c %u)", patch, c);
    song_list_to(c), hr_press(B_OK), hr_run(2);     /* the song playing: refused */
    CHECK(strstr(status, "is playing") && !decks[deck_bg()].building && !song_due, "cut: OK on the song playing (%s)", status);
    song_list_to(a), hr_press(B_OK), hr_run(1);
    CHECK(decks[deck_bg()].building && strstr(status, "loading") && patch == c, "cut: OK did not build behind (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    CHECK(decks[deck_bg()].ready && strstr(status, "ready"), "cut: not ready (%s)", status);
    memset(work, 0, sizeof work);
    hr_press(B_OK), hr_run(1);              /* OK again: the cut, on the grid */
    CHECK(song_due == a && patch == c && strstr(status, "at the grid"), "cut: not cued (%s, due %u)", status, song_due);
    CHECK(cut_wait(a, 6000) && deck_saved[deck_bg()].patch == c && decks[deck_bg()].ready, "cut: not cut (patch %u)", patch);
    CHECK(!work[WK_CREATE] && !work[WK_PARSE], "cut: the cut made %lu modules, parsed %lu bytes", work[WK_CREATE], work[WK_PARSE]);
    CHECK(bk.kind == BK_CUT, "cut: BACK has not the cut");
    with(B_TRACKS, B_NO), hr_run(1);        /* BACK: back, on the grid */
    CHECK(song_due == c && patch == a, "cut: BACK did not cue the cut back (due %u, %s)", song_due, status);
    CHECK(cut_wait(c, 6000) && deck_saved[deck_bg()].patch == a, "cut: not back (patch %u)", patch);
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(1);   /* BACK again: forward, cued */
    CHECK(song_due == a && patch == c, "cut: BACK again did not cue the cut forward (due %u, %s)", song_due, status);
    CHECK(cut_wait(a, 6000), "cut: BACK's cut not made (patch %u)", patch);
    with(B_TRACKS, B_NO), hr_run(1);        /* cued, then a stop: the cut at once */
    CHECK(song_due == c, "cut: not cued before the stop");
    play_stop(), hr_run(3);
    CHECK(patch == c && !ui.running && !song_due, "cut: a stop lost the cut (patch %u, due %u)", patch, song_due);
    CHECK(strstr(status, "stopped: ") && strstr(status, " loaded"), "cut: the stop's cut not said (%s)", status);
    play_stop(), hr_run(20);
    with(B_TRACKS, B_NO), hr_run(1);        /* to a */
    CHECK(cut_wait(a, 6000), "cut: to a");
    lists_clear();                          /* list C: a, c, a; playing a, its first */
    list_add(2, a), list_add(2, c), lists[2][2] = song_id[a], list_len[2] = 3, list_run = 2, list_at = 0;
    deck_build_clear();                     /* behind: empty, the list fills it */
    set_go();                               /* c from C's view, built behind by hand, cut */
    if (set_stage)
        hr_press(stage_btn[0]);
    with_white(B_TRACKS, 2);
    while (patch_shown != c)
        hr_turn(ENC_TYPE, 1), hr_run(40);
    hr_press(B_OK);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    hr_press(B_OK);
    CHECK(cut_wait(c, 6000), "cut: to c in the list");
    CHECK(decks[deck_bg()].building || (decks[deck_bg()].ready && deck_saved[deck_bg()].patch == a),
          "cut: the set list's next not built behind (bg song %u)", deck_saved[deck_bg()].patch);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    CHECK(decks[deck_bg()].ready && deck_saved[deck_bg()].patch == a && patch_shown == a, "cut: the next not ready behind");
    with_white(B_TRACKS, 2), set_back();
    lists_clear();
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    CHECK(lab_forget_song(a) == 0, "cut: its song not deleted");
    load_patch(c), hr_run(20);              /* (c stays loaded: forgotten, a new song from it) */
    CHECK(lab_forget_song(c) == 0, "cut: its other song not deleted");
}

/* Saves across cuts (the review 2026-11-27): KEEP twice across a cut, no stop between, keeps both
 * (A4); the unsaved work of a song cut away from, its deck then reused, is kept as PATCH/<id>.UNS
 * and read in its place at its next load, unsaved (A1); a KEEP of it drops that file. */
static void cut_build(unsigned n)
{
    unsigned k;
    deck_build_start(n);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    deck_cue_cut();
    cut_wait(n, 4000);
}
/* Modules in states, cued: a song whose state holds another VOICE, built behind and cut to, has
 * that module's room made behind; its launch then takes nothing from the pool. */
static void state_modules_cue(void)
{
    unsigned a, c, was = patch;
    int fp = find_file("pluck", MOD_ENGINE), ff = find_file("fm", MOD_ENGINE);
    uint32_t m;
    a = cut_songs(&c);                      /* (two free numbers; c loaded) */
    focus_track = 0, track_use(0);
    slots[S_ENGINE].nvalues = 0, slot_change(S_ENGINE, fp), hr_run(2);
    scene = 0, scene_store(0);
    slots[S_ENGINE].nvalues = 0, slot_change(S_ENGINE, ff), hr_run(2);
    scene = 1, scene_store(1);
    scene = 0, scene_recall(0), hr_run(2);
    cfg_save(a), hr_run(20);
    load_patch(c), hr_run(20);
    cut_build(a);
    CHECK(patch == a, "states cued: no cut to the song (%u)", patch);
    track_use(0);
    CHECK(slots[S_ENGINE].file == fp && park_has(trk, S_ENGINE, ff), "states cued: fm's room not made behind (%d)", slots[S_ENGINE].file);
    m = mod_pool_mark();
    scene = 1, scene_recall(1), hr_run(2);
    CHECK(slots[S_ENGINE].file == ff && mod_pool_mark() == m, "states cued: the launch took from the pool or no fm");
    track_use(focus_track);
    load_patch(was ? was : c), hr_run(20);
    lab_forget_song(a), lab_forget_song(c);
}
static void cut_save_test(void)
{
    char p[40];
    FILINFO fi;
    unsigned a, c, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    a = cut_songs(&c);
    if (mix[X_GRID] < 0.5f)
        mix[X_GRID] = 1;
    if (!ui.running)
        play_stop(), hr_run(20);
    mix[X_TEMPO] = 101, set_tempo(101), song_edit();
    hr_keep(), hr_run(5);            /* c kept at 101: the file at the stop */
    cut_build(a);
    CHECK(patch == a, "saves: no cut to a (%u)", patch);
    mix[X_TEMPO] = 102, set_tempo(102), song_edit();
    hr_keep(), hr_run(5);            /* a kept at 102: c's text still waits */
    mix[X_TEMPO] = 104, set_tempo(104), song_edit();    /* then a changed, unsaved */
    cut_build(c);
    CHECK(patch == c, "saves: no cut to c (%u)", patch);
    deck_build_clear();                     /* a's deck reused (a list's next built there) */
    play_stop(), hr_run(KEEP_STOPPED + 20);
    load_patch(c), hr_run(20);
    CHECK((int)(mix[X_TEMPO] + 0.5f) == 101 && !song_dirty, "saves: c's first KEEP lost: %g", mix[X_TEMPO]);
    load_patch(a), hr_run(20);
    CHECK((int)(mix[X_TEMPO] + 0.5f) == 104 && song_dirty, "saves: a's unsaved work lost: %g, unsaved %u", mix[X_TEMPO], song_dirty);
    CHECK(strstr(status, "as left") && strstr(status, "BACK: as saved"), "saves: as left, no BACK hint '%s'", status);
    patch_path(p, a), strcpy(p + strlen(p) - 3, "UNS");
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(5);  /* BACK: as saved, the .UNS dropped */
    CHECK(patch == a && (int)(mix[X_TEMPO] + 0.5f) == 102 && !song_dirty && f_stat(p, &fi) != FR_OK,
          "saves: BACK not as saved: So%u %g, unsaved %u, .UNS %s '%s'", patch, mix[X_TEMPO], song_dirty,
          f_stat(p, &fi) == FR_OK ? "kept" : "gone", status);
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(5);  /* forward: as left again */
    CHECK(patch == a && (int)(mix[X_TEMPO] + 0.5f) == 104 && song_dirty, "saves: forward: %g, unsaved %u", mix[X_TEMPO], song_dirty);
    cfg_save(a), hr_run(5);                 /* kept: the .UNS goes */
    CHECK(f_stat(p, &fi) != FR_OK, "saves: %s left after a KEEP", p);
    load_patch(a), hr_run(20);
    CHECK((int)(mix[X_TEMPO] + 0.5f) == 104 && !song_dirty, "saves: a as kept: %g, unsaved %u", mix[X_TEMPO], song_dirty);
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    CHECK(lab_forget_song(a) == 0, "saves: its song not deleted");
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(c) == 0, "saves: its other song not deleted");
}

/* The fallback (Task 5, Review focus 1): no room for a piece (build_piece above any block's room);
 * cued, the cut finds the background unbuilt and builds it in the stall, as today's switch. */
static void cut_fallback_test(void)
{
    unsigned a, c, k, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    uint32_t piece = build_piece;
    a = cut_songs(&c);
    if (mix[X_GRID] < 0.5f)
        mix[X_GRID] = 1;
    if (!ui.running)
        play_stop(), hr_run(20);
    build_piece = BLOCK_CYCLES * 2;
    song_list_to(a), hr_press(B_OK), hr_run(20);
    CHECK(decks[deck_bg()].building && !decks[deck_bg()].ready && deck_build_pct() < 10, "fallback: built with no room (%u%%)", deck_build_pct());
    hr_press(B_OK), hr_run(1);              /* OK, OK: cued before it is ready */
    CHECK(song_due == a && strstr(status, "cued"), "fallback: not cued (%s)", status);
    hr_run(3000);                           /* not at the grid: it waits for the build (the review, A7) */
    CHECK(patch != a && song_due == a, "fallback: cut at the grid unbuilt (patch %u)", patch);
    hr_press(B_OK);                         /* again: now, the rest of the build in the stall */
    for (k = 0; k < 6000 && patch != a; k++) {
        hr_run(1);
        if (patch == a)
            CHECK(busy_void > 0, "fallback: the stall not marked");
    }
    CHECK(patch == a && deck_saved[deck_bg()].patch == c && tracks[0].slots_[S_MIDI].mem && tracks[1].slots_[S_MIDI].mem,
          "fallback: the new song not playing (patch %u)", patch);
    build_piece = piece;
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    CHECK(lab_forget_song(a) == 0, "fallback: its song not deleted");
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(c) == 0, "fallback: its other song not deleted");
}

/* Tails and the fade (Task 6): T1 with a delay insert and a reverb send, a chord held, cut to an
 * empty song: the engines fade over the last beat to nothing at the cut; after it the old song's
 * insert and send ring on, fed silence, until under -90 dBFS (or 10 s); a build meanwhile waits. */
static int32_t out_peak_block(void)
{
    int32_t m = 0;
    unsigned i;
    for (i = 0; i < 2 * BLOCK_FRAMES; i++)
        m = abs(hr_out_block[i]) > m ? abs(hr_out_block[i]) : m;
    return m;
}
static void cut_tail_test(void)
{
    unsigned a, b, c, k, was = patch, loud = 0, ramp = 0, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    float f_prev = 1, f_last = 1;
    const int32_t db90 = 67900;             /* -90 dBFS of the output's full scale */
    for (a = SONG_MAX - 1; a > 1 && (song_on[a] || a == was); a--)
        ;
    for (b = a - 1; b > 1 && (song_on[b] || b == was); b--)
        ;
    for (c = b - 1; c > 1 && (song_on[c] || c == was); c--)
        ;
    track_use(0);
    slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE), swap_slot(S_ENGINE);
    slots[S_FX1].file = find_file("delay", MOD_EFFECT), swap_slot(S_FX1);
    slots[S_FX2].file = find_file("reverb", MOD_EFFECT), swap_slot(S_FX2);
    trk->send = 60;
    CHECK(slots[S_ENGINE].mem && slots[S_FX1].mem && slots[S_FX2].mem, "tail: T1 not made");
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    tracks[0].slots_[S_ENGINE].file = tracks[0].slots_[S_FX1].file = tracks[0].slots_[S_FX2].file = -1;
    load_all();
    cfg_save(b), hr_run(20), cfg_save(c), hr_run(20);   /* two empty songs */
    load_patch(a), hr_run(20);
    mix[X_GRID] = 2;                        /* the bar */
    if (!ui.running)
        play_stop(), hr_run(20);
    CHECK(deck_build_start(b), "tail: b not begun (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    track_use(0), route(0x90, 60, 100), route(0x90, 64, 100), route(0x90, 67, 100), track_use(focus_track);
    hr_run(100);
    CHECK(out_peak_block() > db90 * 1000, "tail: the chord not heard (%d)", out_peak_block());
    CHECK(deck_cue_cut() && song_due == b, "tail: not cued");
    for (k = 0; k < 6000 && patch == a; k++) {
        f_last = deck_fade;
        hr_run(1);
        if (patch == a) {
            CHECK(deck_fade <= f_prev + 1e-6f, "tail: the fade rose: %.4f after %.4f", deck_fade, f_prev);
            ramp += deck_fade < 1.0f, f_prev = deck_fade;
        }
    }
    /* (f_last: the last block's start; that block ramps it to 0, then the cut) */
    CHECK(patch == b && f_last <= 0.005f && ramp >= 2, "tail: the fade at the cut %.4f over %u blocks (patch %u)", f_last, ramp, patch);
    CHECK(tail_blocks > 0 && deck_fade == 1.0f, "tail: no tail after the cut (%u), fade %.3f", tail_blocks, deck_fade);
    for (k = 0; k < 50; k++)
        hr_run(1), loud |= out_peak_block() > db90 * 100;
    CHECK(loud, "tail: silent after the cut");
    CHECK(deck_build_start(c), "tail: c not begun");
    hr_run(20);
    CHECK(decks[deck_bg()].building && deck_build_pct() == 0 && tail_blocks > 0, "tail: the build went on in the tail (%u%%)", deck_build_pct());
    for (k = 0; k < 8000 && tail_blocks; k++)
        hr_run(1);
    CHECK(!tail_blocks && k < 7600 && out_peak_block() < db90, "tail: not over in 10 s (%u blocks, %d)", k, out_peak_block());
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    CHECK(decks[deck_bg()].ready, "tail: the build after the tail not done");
    {                                       /* cued late, in the last tick: it still fades, over 2 blocks */
        unsigned end = deck_cut_end();
        for (k = 0; k < 6000 && clk.pos + 1 < end; k++)
            hr_run(1), end = deck_cut_end();
        f_prev = 1, ramp = 0;
        deck_cue_cut();
        for (k = 0; k < 400 && patch == b; k++) {
            f_last = deck_fade;
            hr_run(1);
            if (patch == b)
                ramp += deck_fade < 1.0f, f_prev = deck_fade;
        }
        CHECK(patch == c && f_last <= 0.5f && ramp >= 2, "tail: a late cue's fade %.4f over %u blocks", f_last, ramp);
    }
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(a), hr_run(20);
    CHECK(lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "tail: its songs not deleted");
    CHECK(lab_forget_song(a) == 0, "tail: its song not deleted");
}

/* Tempo and key at the cue (the second deck, Task 7): a at 120 in C, b at 90 in A. */
static int tempo_near(float want, float tol) { return fabsf(mix[X_TEMPO] - want) <= tol; }
static void cut_to(unsigned n)              /* cue the cut to song n (behind, built) and wait for it */
{
    unsigned k;
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    deck_cue_cut();
    cut_wait(n, 30000);
}
static void grid_wait(unsigned left)        /* till `left` ticks before a grid point */
{
    unsigned k, g = grid_ticks();
    for (k = 0; k < 40000 && (g - clk.pos % g) % g != left; k++)
        hr_run(1);
}
static void cut_tempo_test(void)
{
    unsigned a, b, k, was = patch, grid = (unsigned)mix[X_GRID], bar = beat_ticks() * 4, cue_blk = 0;
    int was_run = ui.running;
    float ct = mix[X_CUT_TEMPO], cb = mix[X_CUT_BARS], ck = mix[X_CUT_KEY], at_cut = 0, mid = 0;
    for (a = SONG_MAX - 1; a > 1 && (song_on[a] || a == was); a--)
        ;
    for (b = a - 1; b > 1 && (song_on[b] || b == was); b--)
        ;
    mix[X_METER] = 4;
    set_tempo(90), mix[X_KEY] = 9, cfg_save(b), hr_run(20);
    set_tempo(120), mix[X_KEY] = 0, cfg_save(a), hr_run(20);
    load_patch(a), hr_run(20);
    if (!ui.running)
        play_stop(), hr_run(20);
    mix[X_GRID] = 2, mix[X_CUT_KEY] = 0;    /* the bar */
    CHECK(patch == a && tempo_near(120, 0.01f) && ui.running, "tempo: set up (So%u %.1f)", patch, mix[X_TEMPO]);
    /* transfer: b comes in at the tempo playing; behind again, its own */
    mix[X_CUT_TEMPO] = 1, deck_build_start(b), cut_to(b);
    CHECK(patch == b && tempo_near(120, 0.01f), "tempo: transfer: So%u at %.2f", patch, mix[X_TEMPO]);
    mix[X_CUT_TEMPO] = 0, cut_to(a);
    CHECK(patch == a && tempo_near(120, 0.01f) && fabsf(deck_saved[deck_bg()].mix[X_TEMPO] - 90) < 0.01f,
          "tempo: back from a transfer: So%u at %.2f, b behind at %.2f", patch, mix[X_TEMPO], deck_saved[deck_bg()].mix[X_TEMPO]);
    /* jump: its own, at once */
    cut_to(b);
    CHECK(patch == b && tempo_near(90, 0.01f), "tempo: jump: So%u at %.2f", patch, mix[X_TEMPO]);
    cut_to(a);
    /* meet: cued at a 4-bar grid's start: 120 to 105 over the 4 bars, 105 to 90 over the 4 after */
    mix[X_GRID] = 4, mix[X_CUT_TEMPO] = 2;
    grid_wait(grid_ticks() - 2);
    deck_cue_cut();
    for (k = 0; k < 30000 && patch == a; k++) {
        hr_run(1);
        if (!mid && (grid_ticks() - clk.pos % grid_ticks()) % grid_ticks() == 2 * bar)
            mid = mix[X_TEMPO];
        if (patch == a)
            at_cut = mix[X_TEMPO];
    }
    CHECK(patch == b && fabsf(at_cut - 105) < 0.5f && fabsf(mid - 112.5f) < 1.0f,
          "tempo: meet before the cut: %.2f halfway, %.2f at it (So%u)", mid, at_cut, patch);
    CHECK(tempo_near(105, 0.5f) && fabsf(deck_saved[deck_bg()].mix[X_TEMPO] - 120) < 0.01f,
          "tempo: meet at the cut: %.2f, a behind at %.2f", mix[X_TEMPO], deck_saved[deck_bg()].mix[X_TEMPO]);
    {
        uint32_t from = clk.pos;
        for (k = 0; k < 30000 && clk.pos - from < 2 * bar; k++)
            hr_run(1);
        CHECK(tempo_near(97.5f, 1.0f), "tempo: meet after the cut, 2 bars on: %.2f", mix[X_TEMPO]);
        for (k = 0; k < 30000 && clk.pos - from < 4 * bar + 2; k++)
            hr_run(1);
        CHECK(tempo_near(90, 0.01f), "tempo: meet, 4 bars after the cut: %.2f", mix[X_TEMPO]);
    }
    /* meet cued with 2 bars left: over the 2 */
    mix[X_CUT_TEMPO] = 0, mix[X_GRID] = 2, cut_to(a);
    mix[X_GRID] = 4, mix[X_CUT_TEMPO] = 2;
    grid_wait(2 * bar - 2);
    deck_cue_cut(), hr_run(1);
    CHECK(tempo_near(120, 0.3f), "tempo: meet with 2 bars left, at the cue: %.2f", mix[X_TEMPO]);
    for (k = 0, at_cut = 0; k < 30000 && patch == a; k++, cue_blk++) {
        hr_run(1);
        if (patch == a)
            at_cut = mix[X_TEMPO];
    }
    CHECK(patch == b && fabsf(at_cut - 105) < 0.5f, "tempo: meet with 2 bars left: %.2f at the cut", at_cut);
    for (k = 0; k < 30000 && !tempo_near(90, 0.01f); k++)
        hr_run(1);
    /* glide first (4 bars): b's 90 to a's 120 over 4 bars from the press, no cut till the next */
    mix[X_CUT_TEMPO] = 3, mix[X_CUT_BARS] = 0, mix[X_GRID] = 2;
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    {
        uint32_t from = clk.pos;
        CHECK(deck_cue_cut() && !song_due, "tempo: glide first: the press cued the cut (due %u)", song_due);
        for (k = 0; k < 30000 && clk.pos - from < 2 * bar; k++)
            hr_run(1);
        CHECK(tempo_near(105, 1.0f) && patch == b, "tempo: glide, 2 bars on: %.2f (So%u)", mix[X_TEMPO], patch);
        for (k = 0; k < 30000 && clk.pos - from < 4 * bar + 2; k++)
            hr_run(1);
        CHECK(tempo_near(120, 0.01f) && patch == b && !song_due, "tempo: glide, 4 bars on: %.2f (So%u)", mix[X_TEMPO], patch);
        hr_run(3000);
        CHECK(patch == b, "tempo: glide: cut with no press");
        cut_to(a);
        CHECK(patch == a && tempo_near(120, 0.01f) && fabsf(deck_saved[deck_bg()].mix[X_TEMPO] - 90) < 0.01f,
              "tempo: glide, the cut: So%u at %.2f, b behind at %.2f", patch, mix[X_TEMPO], deck_saved[deck_bg()].mix[X_TEMPO]);
    }
    /* a glide called off: NO, a tempo by hand, a stop, a load; the tempo stays where it got to */
    {
        unsigned w;
        float got;
        for (w = 0; w < 4; w++) {
            uint32_t from;
            if (!ui.running)
                play_stop(), hr_run(20);
            for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
                hr_run(1);
            mix[X_CUT_TEMPO] = 3, mix[X_CUT_BARS] = 0;
            from = clk.pos;
            CHECK(deck_cue_cut() && ramp_on == RAMP_GLIDE, "glide off %u: not begun", w);
            for (k = 0; k < 30000 && clk.pos - from < bar; k++)
                hr_run(1);
            if (w == 0)
                hr_press(B_NO);
            else if (w == 1)
                set_tempo(100), tempo_after();
            else if (w == 2)
                play_stop(), hr_run(20);
            else
                load_patch(patch), hr_run(20);
            got = mix[X_TEMPO];
            hr_run(3000);
            CHECK(!ramp_on && !glide_song && fabsf(mix[X_TEMPO] - got) < 0.01f,
                  "glide off %u: still gliding (%u, So%u) %.2f to %.2f", w, ramp_on, glide_song, got, mix[X_TEMPO]);
        }
        mix[X_CUT_TEMPO] = 0, set_tempo(120);
        if (!ui.running)
            play_stop(), hr_run(20);
        for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
            hr_run(1);
    }
    /* key: match moves b (A) to C, +3; ignore leaves it */
    mix[X_CUT_TEMPO] = 0, mix[X_CUT_KEY] = 1;
    CHECK(key_interval(9, 0) == 3 && key_interval(0, 7) == -5 && key_interval(0, 6) == 6 && key_interval(4, 4) == 0,
          "key: intervals %d %d %d %d", key_interval(9, 0), key_interval(0, 7), key_interval(0, 6), key_interval(4, 4));
    cut_to(b);
    CHECK(patch == b && decks[deck_cur].xpose == 3 && host_time.key_root == 0,
          "key: match: So%u by %+d, sounding %d", patch, decks[deck_cur].xpose, (int)host_time.key_root);
    hr_run(2);                              /* a source that follows the key writes in b's own, A: its
                                             * notes are moved after (else moved twice, to D#) */
    CHECK(host_for(S_MIDI)->time->key_root == 9 && host_for(S_ENGINE)->time->key_root == 0,
          "key: match: the source sees %d, the engine %d", (int)host_for(S_MIDI)->time->key_root,
          (int)host_for(S_ENGINE)->time->key_root);
    cut_to(a);
    CHECK(patch == a && decks[deck_cur].xpose == 0 && host_time.key_root == 0, "key: match back: %+d", decks[deck_cur].xpose);
    mix[X_CUT_KEY] = 0, cut_to(b);
    CHECK(patch == b && decks[deck_cur].xpose == 0 && host_time.key_root == 9, "key: ignore: %+d, sounding %d",
          decks[deck_cur].xpose, (int)host_time.key_root);
    /* no key (a new song's): a match moves nothing if either song has none (two songs in D, one
     * left at no key: no shift); modules see C */
    CHECK(mix_params[X_KEY].def == KEY_NONE && !strcmp(mix_label(X_KEY, KEY_NONE), "none"),
          "no key: not the default (%g) or not shown (%s)", mix_params[X_KEY].def, mix_label(X_KEY, KEY_NONE));
    mix[X_CUT_KEY] = 1, mix[X_KEY] = KEY_NONE, key_land(), hr_run(2);   /* (b heard, a behind in C; a key
                                                                         * lands on the grid: at once here) */
    CHECK(host_time.key_root == 0 && host_for(S_MIDI)->time->key_root == 0, "no key: modules see %d, the source %d",
          (int)host_time.key_root, (int)host_for(S_MIDI)->time->key_root);
    cut_to(a);
    CHECK(patch == a && decks[deck_cur].xpose == 0, "no key: from none, a moved %+d", decks[deck_cur].xpose);
    deck_saved[deck_bg()].mix[X_KEY] = KEY_NONE;
    cut_to(b);
    CHECK(patch == b && decks[deck_cur].xpose == 0 && host_time.key_root == 0, "no key: to none, b moved %+d, sounding %d",
          decks[deck_cur].xpose, (int)host_time.key_root);
    mix[X_KEY] = 9, key_land();
    /* a song loaded the usual way into a deck a cut brought another to: none of that one's tempo
     * or key comes with it (the unit: FaWi went behind at MeQu's 95, the deck's old tempo_own) */
    mix[X_CUT_KEY] = 1, cut_to(a);          /* (b heard in A: a moved -3 to it) */
    CHECK(patch == a && decks[deck_cur].xpose == -3 && decks[deck_cur].tempo_own > 0, "load: set up: %+d", decks[deck_cur].xpose);
    play_stop(), hr_run(20);
    load_patch(b), hr_run(20);
    CHECK(patch == b && !decks[deck_cur].xpose && host_time.key_root == 9, "load: b kept a's key shift: %+d, sounding %d",
          decks[deck_cur].xpose, (int)host_time.key_root);
    play_stop(), hr_run(20);
    mix[X_CUT_KEY] = 0, deck_build_start(a), cut_to(a);
    CHECK(patch == a && fabsf(deck_saved[deck_bg()].mix[X_TEMPO] - 90) < 0.01f,
          "load: b went behind at %.2f, not its own 90", deck_saved[deck_bg()].mix[X_TEMPO]);
    {                                       /* the cue setup is Shuttle's: SET.CFG keeps it */
        static char buf[SET_SIZE];
        FIL f;
        UINT w;
        mix[X_CUT_TEMPO] = 2, mix[X_CUT_BARS] = 1, mix[X_CUT_KEY] = 1;
        settings_text(buf);
        CHECK(f_open(&f, "1:/RSRT.CFG", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, buf, SET_SIZE, &w) == FR_OK
              && f_close(&f) == FR_OK, "cue setup: not written");
        mix[X_CUT_TEMPO] = mix[X_CUT_BARS] = mix[X_CUT_KEY] = 0;
        settings_load_from("1:/RSRT.CFG");
        CHECK(mix[X_CUT_TEMPO] == 2 && mix[X_CUT_BARS] == 1 && mix[X_CUT_KEY] == 1, "cue setup: read back %g %g %g",
              mix[X_CUT_TEMPO], mix[X_CUT_BARS], mix[X_CUT_KEY]);
        f_unlink("1:/RSRT.CFG");
    }
    mix[X_CUT_TEMPO] = ct, mix[X_CUT_BARS] = cb, mix[X_CUT_KEY] = ck;
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(a), hr_run(20);
    CHECK(lab_forget_song(b) == 0, "tempo: its songs not deleted");
    CHECK(lab_forget_song(a) == 0, "tempo: its song not deleted");
}

/* The background view (the second deck, Task 8): TRACKS + PLAY shows the song behind on the SET
 * face in its own palette; its entry scene and mutes are picked there, not the current song's. */
static void deck_view_test(void)
{
    unsigned a, c, k, grid = (unsigned)mix[X_GRID], m1;
    int was_run = ui.running, on;
    sets[2].used = 1;                       /* (a third scene, in both songs) */
    a = cut_songs(&c);
    mix[X_GRID] = 2;
    if (!ui.running)
        play_stop(), hr_run(20);
    deck_build_clear();
    with(B_TRACKS, B_PLAY), hr_run(5);
    CHECK(!view_bg && strstr(status, "no song behind"), "view: none behind: %u (%s)", view_bg, status);
    CHECK(deck_build_start(a), "view: a not begun (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    set_go();                               /* SONG's second page stays swing and the name (the review 19) */
    if (set_stage)
        hr_press(stage_btn[0]);
    set_page = 1;
    CHECK(strcmp(set_page_title(), "cue"), "view: SONG's second page is the cue with a song behind");
    set_page = 0, set_back();
    face(UI_SOUND_FACE);
    with(B_TRACKS, B_PLAY), hr_run(60);
    CHECK(view_bg && ui.face == UI_SET_FACE, "view: TRACKS + PLAY: %u, face %u", view_bg, ui.face);
    CHECK(strstr(sc_sig[0], "BACKGROUND") && sc_pal == 1 && S_BAR == sc_theme[1][R_PANEL],
          "view: its title and palette (%s, %u)", sc_sig[0], sc_pal);
    on = set_on, m1 = tracks[1].muted;
    sk_launch(12), tap_black(1), hr_run(5);  /* (the high five: scene 3; the low: a mute) */
    CHECK(set_on == on && set_due < 0 && tracks[1].muted == m1 && !tracks[1].mute_due,
          "view: the current song's scene or mute changed: Sc%d T2 %u", set_on + 1, tracks[1].muted);
    CHECK(decks[deck_bg()].entry_scene == 3 && (decks[deck_bg()].entry_mute & 0x82) == 0x82,
          "view: entry Sc%d, mutes %02x", decks[deck_bg()].entry_scene, decks[deck_bg()].entry_mute);
    hr_run(60);
    {                                       /* the key strip lights its entry scene (the strip's sig ends in it) */
        const char *e = strrchr(sc_sig[18], '|');
        CHECK(e && atoi(e + 1) % 16 == 3, "view: its entry scene not shown (%s)", sc_sig[18]);
    }
    {                                       /* the cut's setup in the view, encoders 1-3 (the review 19) */
        float ct = mix[X_CUT_TEMPO], ck = mix[X_CUT_KEY], l1 = tracks[1].level, l3 = tracks[3].level;
        mix[X_CUT_TEMPO] = 0, mix[X_CUT_KEY] = 0, song_dirty = 0;
        hr_turn(ENC_1, 1), hr_run(5);
        CHECK(!song_dirty, "view: the cut's setup (Shuttle's) marked the song unsaved (the review 32)");
        CHECK((int)(mix[X_CUT_TEMPO] + 0.5f) == 1 && strstr(status, "transfer") && tracks[1].level == l1,
              "view: encoder 1 the cut's tempo: %g '%s', T2 level %g", mix[X_CUT_TEMPO], status, tracks[1].level);
        hr_turn(ENC_3, 1), hr_run(5);
        CHECK(mix[X_CUT_KEY] > 0.5f && strstr(status, "match") && tracks[3].level == l3,
              "view: encoder 3 the cut's key: %g '%s'", mix[X_CUT_KEY], status);
        hr_run(60);
        CHECK(!strncmp(sc_sig[6], "cut tempo|", 10) && !strncmp(sc_sig[8], "cut key|", 8),
              "view: the cut's setup not on the knobs (%s / %s)", sc_sig[6], sc_sig[8]);
        mix[X_CUT_TEMPO] = ct, mix[X_CUT_KEY] = ck;
    }
    /* a flip to SOUND leaves the view: TRACKS + black there is the song heard's (the review, A2) */
    face(UI_SOUND_FACE), hr_run(5);
    CHECK(!view_bg, "view: still on after a flip to SOUND (TRACKS + black would set the entry)");
    deck_cue_cut();
    CHECK(cut_wait(a, 4000), "view: no cut (So%u)", patch);
    hr_run(60);
    CHECK(set_on == 2 && tracks[1].muted && !view_bg && sc_pal == 0 && !decks[deck_cur].entry_scene && !decks[deck_cur].entry_mute,
          "view: after the cut: Sc%d, T2 muted %u, view %u, palette %u", set_on + 1, tracks[1].muted, view_bg, sc_pal);
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "view: its songs not deleted");
    sets[2].used = 0;
}

/* A loop track's take on the stick is one long read: never behind (it would stall the song heard);
 * at the cut, read as a load reads it (the review, Critical 1) */
static void deck_loop_test(void)
{
    unsigned a, c, k, r0, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    a = cut_songs(&c);                      /* (c playing; a: two seqs) */
    load_patch(a), hr_run(20);
    track_use(2);
    slots[S_ENGINE].file = find_file("loop", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    CHECK(slots[S_ENGINE].mem, "loop: not made");
    slots[S_ENGINE].value[0] = 777;         /* a take not in RAM (from the stick, were there one) */
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    load_patch(c), hr_run(20);
    mix[X_GRID] = 2;
    if (!ui.running)
        play_stop(), hr_run(20);
    r0 = loop_reads;
    CHECK(deck_build_start(a), "loop: not begun (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    CHECK(decks[deck_bg()].ready && loop_reads == r0, "loop: its take read behind (%u reads)", loop_reads - r0);
    deck_cue_cut();
    CHECK(cut_wait(a, 4000) && loop_reads > r0, "loop: its take not read at the cut (%u)", loop_reads - r0);
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "loop: its songs not deleted");
}

/* The old song's RAM-only bounce, behind after a cut, is still its own: the new song's next
 * bounce (pool_gc) or a looper's room (lp_reclaim) doesn't free it (the review, Important 2) */
static void deck_pool_keep_test(void)
{
    unsigned a, c, k, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running, id;
    a = cut_songs(&c);
    load_patch(a), hr_run(20);
    id = pool_new("mix", 2, 1.0f);
    CHECK(id >= 0, "pool keep: no entry");
    pool.s[id].bars = 1;                    /* a bounce, named by a's T3 loop track */
    track_use(2);
    slots[S_ENGINE].file = find_file("loop", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    slots[S_ENGINE].value[0] = (float)(pool.s[id].num + 1);
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    mix[X_GRID] = 2;
    if (!ui.running)
        play_stop(), hr_run(20);
    CHECK(deck_build_start(c), "pool keep: c not begun (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    deck_cue_cut();
    CHECK(cut_wait(c, 4000), "pool keep: no cut");
    pool_gc();
    CHECK(pool.s[id].name[0] && loop_named(pool.s[id].num), "pool keep: the old song's bounce freed behind");
    deck_build_clear();                     /* (nothing names it now: freed) */
    pool_gc();
    CHECK(!pool.s[id].name[0], "pool keep: a bounce nothing names kept");
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "pool keep: its songs not deleted");
}

/* "Now" (TRACKS + OK on a cued cut): no beat to fade over, so today's fade, the output to nothing
 * before the stall, and no tails after it (the review, Important 3) */
static void cut_now_test(void)
{
    unsigned a, c, k, n, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    int32_t before = 0, peak = 0;
    a = cut_songs(&c);
    track_use(0);
    slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE), swap_slot(S_ENGINE);
    track_use(focus_track);
    for (n = 0; n < NTRACKS; n++)
        tracks[n].send = tracks[n].send2 = 0;
    mix[X_GRID] = 4;                        /* (4 bars: far from the grid) */
    if (!ui.running)
        play_stop(), hr_run(20);
    CHECK(deck_build_start(a), "now: a not begun (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    track_use(0), route(0x90, 60, 100), track_use(focus_track);
    hr_run(50);
    deck_cue_cut();
    hr_run(2);
    peak = out_peak_block();
    hr_down(B_OK);                          /* cued: OK, now */
    before = hr_out_block[2 * BLOCK_FRAMES - 2];       /* (a cut in the press's own block) */
    for (k = 0; k < 8 && patch == c; k++)   /* the block the cut came in: the old song's last */
        hr_run(1), before = hr_out_block[2 * BLOCK_FRAMES - 2];
    hr_up(B_OK);
    CHECK(patch == a, "now: no cut (So%u)", patch);
    CHECK(peak > 0 && abs(before) < peak / 8 + 2 && tail_blocks,   /* (the song behind ready: no stall, the tails ring) */
          "now: not faded at the cut, or a stall: %d of %d, tails %u", before, peak, tail_blocks);
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "now: its songs not deleted");
}

/* A build that fails with its cut cued: the cut called off, the song playing on (not loaded the slow
 * way at the grid, or a broken one) */
static void deck_fail_test(void)
{
    unsigned a, c, k, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    a = cut_songs(&c);
    mix[X_GRID] = 1;
    if (!ui.running)
        play_stop(), hr_run(20);
    CHECK(deck_build_start(a) && decks[deck_bg()].building, "fail: a not begun (%s)", status);
    CHECK(deck_cue_cut() && song_due == a, "fail: no cut cued (%u)", song_due);
    deck_build_fail("unreadable");          /* (as a disk error would) */
    CHECK(!song_due && patch_shown == patch, "fail: the cut still cued (So%u, shown So%u)", song_due, patch_shown);
    for (k = 0; k < 3000 && patch == c; k++)
        hr_run(1);
    CHECK(patch == c, "fail: So%u loaded anyway", patch);
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "fail: its songs not deleted");
}

/* BACK after a cut, with another song built behind since (a set list's next, a load behind): not a
 * cut to that one; the cut back is only to the song the cut left */
static void deck_back_test(void)
{
    unsigned a, c, d, k, grid = (unsigned)mix[X_GRID];
    int was_run = ui.running;
    a = cut_songs(&c);
    for (d = c - 1; d > 1 && (song_on[d] || d == patch); d--)
        ;
    cfg_save(d), hr_run(20);
    load_patch(c), hr_run(20);
    mix[X_GRID] = 1;
    if (!ui.running)
        play_stop(), hr_run(20);
    CHECK(deck_build_start(a), "back: a not begun (%s)", status);
    cut_to(a);
    CHECK(patch == a && bk.kind == BK_CUT, "back: no cut (So%u)", patch);
    CHECK(deck_build_start(d), "back: d not begun (%s)", status);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(1);   /* BACK */
    CHECK(song_due != d, "back: BACK cued a cut to So%u, not the song the cut left (So%u)", d, c);
    song_due = 0, patch_shown = patch;
    deck_build_clear();
    mix[X_GRID] = (float)grid;
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(c), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(d) == 0 && lab_forget_song(c) == 0, "back: its songs not deleted");
}

/* No key survives a save and a load */
static void key_none_test(void)
{
    unsigned n, was = patch;
    for (n = SONG_MAX - 1; n > 1 && (song_on[n] || n == was); n--)
        ;
    mix[X_KEY] = KEY_NONE, key_land(), hr_run(2);
    cfg_save(n), hr_run(20);
    mix[X_KEY] = 3;
    load_patch(n), hr_run(20);
    CHECK(mix[X_KEY] == KEY_NONE && host_time.key_root == 0, "no key: read back as %g (sounding %d)", mix[X_KEY],
          (int)host_time.key_root);
    load_patch(was), hr_run(20);
    CHECK(lab_forget_song(n) == 0, "no key: its song not deleted");
}

/* SHUTTLE.CFG naming a song that is gone (an id no file has): KEEP makes a new song, never takes over
 * the slot left from before. It did: the user's KEEP of "Static Basin" over a SHUTTLE.CFG naming a
 * deleted song took the thrown-away Rising Fox's slot and id, and the stop moved it out of the trash
 * (2026-11-27). */
static void missing_id_test(void)
{
    static char text[24576];
    char was_name[NAME_LEN], *i;
    unsigned a, home, n;
    uint32_t id_a;
    FIL f;
    UINT got = 0;
    CHECK(!ui.running, "missing id: playing at the start");
    snprintf(was_name, sizeof was_name, "%s", song_name);
    home = patch, cfg_save(home), hr_run(5);
    a = song_free_slot(), snprintf(song_name, sizeof song_name, "Rusty Lamp"), cfg_save(a), hr_run(5);
    snprintf(song_name, sizeof song_name, "%s", was_name), cfg_save(home), hr_run(5);
    song_list_to(a), with(B_NO, B_KEEP), hr_run(5), hr_press(B_NO), set_back();
    id_a = song_id[a];
    CHECK(song_tr[a] && song_file_at(p_trash, a), "missing id: Rusty Lamp not in the trash");
    CHECK(cfg_write("1:/MISS.CFG", 1) && f_open(&f, "1:/MISS.CFG", FA_READ) == FR_OK, "missing id: no text");
    f_read(&f, text, sizeof text - 1, &got), f_close(&f), text[got] = 0;
    CHECK((i = strstr(text, "\nI ")) != 0, "missing id: no I line");
    memcpy(i + 3, "0000FFF0", 8);           /* an id no song has */
    f_open(&f, "1:/MISS.CFG", FA_CREATE_ALWAYS | FA_WRITE), f_write(&f, text, got, &got), f_close(&f);
    patch = a;                              /* the slot left from before (at a start: whatever it was) */
    CHECK(cfg_load("1:/MISS.CFG"), "missing id: not loaded");
    n = patch;
    CHECK(n != a && n != home && !song_on[n], "missing id: KEEP would save over So%u (thrown %u, home %u)", n, a, home);
    snprintf(song_name, sizeof song_name, "Static Lamp"), cfg_save(patch), hr_run(5);
    CHECK(song_id[a] == id_a && song_tr[a] && song_file_at(p_trash, a) && !strcmp(song_names[a], "Rusty Lamp"),
          "missing id: the thrown song taken over (id %08X, in the trash %u, '%s')", (unsigned)song_id[a], song_tr[a],
          song_names[a]);
    CHECK(song_id[patch] && song_id[patch] != id_a && patch_exists(patch), "missing id: no new song (%08X)",
          (unsigned)song_id[patch]);
    {                                       /* and however KEEP comes to aim at a thrown song: a new one */
        unsigned m = patch;
        patch = a, snprintf(song_name, sizeof song_name, "Pale Lamp"), cfg_save(a), hr_run(5);
        CHECK(song_id[a] == id_a && song_tr[a] && song_file_at(p_trash, a) && !strcmp(song_names[a], "Rusty Lamp")
              && patch != a && patch_exists(patch), "KEEP into a thrown song's slot: '%s' in the trash, patch So%u",
              song_names[a], patch);
        CHECK(lab_forget_song(patch) == 0, "missing id: the guard's song not deleted");
        patch = m;
    }
    f_unlink("1:/MISS.CFG");
    n = patch;
    snprintf(song_name, sizeof song_name, "%s", was_name), load_patch(home), hr_run(20);
    CHECK(lab_forget_song(n) == 0, "missing id: its new song not deleted");
    song_list_to(a), with(B_NO, B_KEEP), hr_run(5), hr_press(B_OK), hr_run(5), hr_press(B_NO), set_back();   /* Rusty Lamp gone for good */
    CHECK(!song_id[a] && !song_tr[a], "missing id: Rusty Lamp still in the trash");
}

/* The song lists (the user, 2026-11-27): 22, A to V, a white key each. In memory by id, written as
 * names to DATA/LISTS/X.CFG only stopped; a rename follows the song; a thrown song stays, a song
 * gone for good drops out; SETLIST.CFG becomes list A. */
static void lists_test(void)
{
    char path[40], pa[40], buf[64];
    unsigned a, b, c, home;
    CHECK(!ui.running, "lists: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    list_path(path, 2), list_path(pa, 0);
    CHECK(list_add(2, a) == 0 && list_add(2, b) == 0 && list_add(2, a) == 1, "lists: added %u", list_len[2]);
    hr_run(5);
    CHECK(!strcmp(file_text(path), "Amber Fox\nBlue Kite\n"), "lists: C.CFG says '%s'", sl_buf);
    lists_load();
    CHECK(list_len[2] == 2 && list_slot(lists[2][0]) == a && list_slot(lists[2][1]) == b, "lists: read back %u", list_len[2]);
    CHECK(list_add(0, a) == 0 && !strcmp(lists_of(a, buf), "AC") && !strcmp(lists_of(c, buf), ""), "lists: of a '%s'",
          lists_of(a, buf));
    play_stop(), hr_run(20);                /* playing: the file at the stop */
    CHECK(ui.running, "lists: not playing");
    CHECK(list_drop(2, a) == 0, "lists: a not dropped");
    hr_run(20);
    CHECK(strstr(file_text(path), "Amber Fox") != 0, "lists: written playing: '%s'", sl_buf);
    play_stop(), hr_run(20);
    CHECK(!strcmp(file_text(path), "Blue Kite\n"), "lists: at the stop: '%s'", sl_buf);
    snprintf(buf, sizeof buf, "%s", song_name);
    snprintf(song_name, sizeof song_name, "Dark Moon"), cfg_save(b), hr_run(5);      /* renamed: follows */
    CHECK(!strcmp(file_text(path), "Dark Moon\n"), "lists: renamed stopped: '%s'", sl_buf);
    play_stop(), hr_run(20);
    snprintf(song_name, sizeof song_name, "Pale Moon"), cfg_save(b), hr_run(20);     /* playing: at the stop */
    CHECK(!strcmp(file_text(path), "Dark Moon\n"), "lists: renamed playing, written at once: '%s'", sl_buf);
    play_stop(), hr_run(3000);
    CHECK(!strcmp(file_text(path), "Pale Moon\n"), "lists: renamed, at the stop: '%s'", sl_buf);
    snprintf(song_name, sizeof song_name, "%s", buf), cfg_save(home), hr_run(5);
    song_list_to(b), with(B_NO, B_KEEP), hr_run(5), hr_press(B_NO), set_back();       /* thrown: stays */
    CHECK(song_tr[b], "lists: b not thrown");
    hr_run(20), lists_load();
    CHECK(list_len[2] == 1 && list_slot(lists[2][0]) == b && strstr(file_text(path), "Pale Moon"), "lists: thrown, the list %u '%s'",
          list_len[2], sl_buf);
    song_list_to(b), with(B_NO, B_KEEP), hr_run(5), hr_press(B_OK), hr_run(5), hr_press(B_NO), set_back();   /* gone for good: out */
    CHECK(!song_id[b], "lists: b not gone");
    hr_run(20);
    CHECK(!file_text(path)[0], "lists: gone, the list still says '%s'", sl_buf);
    lists_load();
    CHECK(list_len[2] == 0, "lists: gone, still %u in C", list_len[2]);
    f_unlink(pa), file_put(p_setlist, "# the set\nAmber Fox\n");   /* SETLIST.CFG: list A, once */
    lists_load();
    CHECK(!file_text(p_setlist)[0] && !strcmp(file_text(pa), "# the set\nAmber Fox\n") && list_len[0] == 1
          && list_slot(lists[0][0]) == a, "lists: SETLIST.CFG not list A (%u, '%s')", list_len[0], sl_buf);
    file_put(pa, "Amber Fox\nNo Such Song\n");
    status[0] = 0, lists_load();
    CHECK(list_len[0] == 1 && strstr(status, "No Such Song") && strstr(status, "list A"), "lists: a line unmatched: %u '%s'",
          list_len[0], status);
    lists_clear();
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(c) == 0, "lists: its songs not deleted");
}

/* On the song list: KEEP + a white key adds the song (again: says so, never out), NO + it takes it
 * out, TRACKS + it shows only that list (again: all), KEEP + TYPE moves the song in it. */
static void list_browse_test(void)
{
    char buf[64];
    unsigned a, b, c, k, seen = 0;
    CHECK(!ui.running, "browse: playing at the start");
    list_songs(&a, &b, &c);
    lists_clear();
    song_list_to(a);
    CHECK(ui.list_keys, "browse: the song list's keys not on");
    with_white(B_KEEP, 2);
    CHECK(list_find(2, a) == 0 && strstr(status, "C 1st"), "browse: KEEP + C: %d '%s'", list_find(2, a), status);
    with_white(B_KEEP, 2);
    CHECK(list_len[2] == 1 && strstr(status, "already C 1st"), "browse: again: %u '%s'", list_len[2], status);
    song_list_to(b), with_white(B_KEEP, 2);
    CHECK(list_find(2, b) == 1 && strstr(status, "C 2nd"), "browse: b: '%s'", status);
    song_list_to(c), with_white(B_KEEP, 21);
    CHECK(list_find(21, c) == 0, "browse: KEEP + the highest white: not V");
    ui.keep_down = 1, ui.keep_used = 0;
    snprintf(buf, sizeof buf, "%s", list_held_text());
    ui.keep_down = 0;
    CHECK(!strcmp(buf, "Cold Rain in V"), "browse: KEEP held says '%s'", buf);
    {                                       /* the rows on screen, all songs: the line on c, its lists */
        struct shuttle_view rv;
        memset(&rv, 0, sizeof rv), songs_view(&rv);
        CHECK(rv.view == VIEW_SONGS && rv.nlist >= 4 && rv.nlist <= SONG_ROWS && rv.list_pos < rv.nlist
              && strstr(rv.src_rows[rv.list_pos][0], "Cold Rain") && !strcmp(rv.src_rows[rv.list_pos][1], "V"),
              "browse: the rows: %u lines, on %u '%s' '%s'", rv.nlist, rv.list_pos, rv.src_rows[rv.list_pos][0],
              rv.src_rows[rv.list_pos][1]);
        sc_list_set(&rv);
        CHECK(rv.lst.row && rv.lst.n == rv.nlist && rv.lst.lit == rv.list_pos && rv.lst.th_n >= rv.nlist
              && rv.lst.th_first < rv.lst.th_n, "browse: the list: %u of %u from %u", rv.lst.n, rv.lst.th_n, rv.lst.th_first);
    }
    with_white(B_TRACKS, 2);
    CHECK(list_view == 2 && patch_shown == a && list_cur == 0, "browse: TRACKS + C: view %d shown %u", list_view, patch_shown);
    {                                       /* under C: its two, in order, numbered */
        struct shuttle_view rv;
        memset(&rv, 0, sizeof rv), songs_view(&rv);
        CHECK(rv.nlist == 2 && rv.list_pos == 0 && !strcmp(rv.src_rows[0][0], "1. Amber Fox") && !strcmp(rv.src_rows[1][0], "2. Blue Kite")
              && rv.song_list == 2, "browse: C's rows: %u '%s' '%s'", rv.nlist, rv.src_rows[0][0], rv.src_rows[1][0]);
        CHECK(rv.lst.th_n == 2 && rv.lst.th_first == 0, "browse: C's thumb: %u from %u", rv.lst.th_n, rv.lst.th_first);
    }
    for (k = 0; k < 5; k++) {
        hr_turn(ENC_TYPE, 1), hr_run(40);
        seen |= (patch_shown == a) | (patch_shown == b) << 1 | (patch_shown != a && patch_shown != b) << 2;
    }
    CHECK(seen == 3, "browse: TYPE under C left it (%u)", seen);
    while (patch_shown != b)
        hr_turn(ENC_TYPE, 1), hr_run(40);
    hr_down(B_KEEP), hr_turn(ENC_TYPE, -1), hr_run(5), hr_up(B_KEEP), hr_run(5);
    CHECK(list_find(2, b) == 0 && list_find(2, a) == 1 && list_cur == 0 && patch_shown == b && strstr(status, "C 1st"),
          "browse: KEEP + TYPE: b at %d, '%s'", list_find(2, b), status);
    with_white(B_NO, 2);
    CHECK(list_find(2, b) < 0 && list_len[2] == 1 && list_view == 2 && patch_shown == a && strstr(status, "out of C"),
          "browse: NO + C: %u, shown %u '%s'", list_len[2], patch_shown, status);
    with_white(B_TRACKS, 2);
    CHECK(list_view == -1, "browse: TRACKS + C again: still %d", list_view);
    with_white(B_TRACKS, 4);
    CHECK(list_view == -1 && strstr(status, "list E empty"), "browse: an empty list: %d '%s'", list_view, status);
    set_back(), hr_run(2);
    CHECK(!ui.list_keys, "browse: off the list, its keys still on");
    with_white(B_KEEP, 4);                  /* KEEP + white from any page (the user, 2026-11-27) */
    CHECK(list_len[4] == (patch_exists(patch) ? 1u : 0u), "browse: off the list, KEEP + white: %u", list_len[4]);
    with_white(B_NO, 4);                    /* ... but NO + white stays the song list's */
    CHECK(list_len[4] == (patch_exists(patch) ? 1u : 0u), "browse: off the list, NO + white took out");
    lists_clear();
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "browse: its songs not deleted");
}

/* The running list: loaded from a list's view, the list runs from there; from all songs, a detour:
 * the list waits, its next one press away; BACK to the song left ends the detour where it was. */
static void list_run_test(void)
{
    unsigned a, b, c, home;
    CHECK(!ui.running, "run: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    list_add(2, a), list_add(2, b), list_add(2, c);
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    with_white(B_TRACKS, 2);
    CHECK(list_view == 2 && patch_shown == a, "run: C not shown (%u)", patch_shown);
    hr_press(B_OK), hr_run(20);
    CHECK(patch == a && list_run == 2 && list_at == 0 && !list_detour && patch_shown == b
          && strstr(status, "list C1/3 next Blue Kite: OK"), "run: from C's view: run %d at %d, '%s'", list_run, list_at, status);
    CHECK(list_cur == 1, "run: the list's line not at the next (%d)", list_cur);
    with_white(B_TRACKS, 2);                /* all songs: a detour */
    song_list_to(home), hr_press(B_OK), hr_run(20);
    CHECK(patch == home && list_run == 2 && list_at == 0 && list_detour && patch_shown == b && strstr(status, "~"),
          "run: a detour: at %d detour %d '%s'", list_at, list_detour, status);
    hr_press(B_OK), hr_run(20);             /* OK: the list's next */
    CHECK(patch == b && list_at == 1 && !list_detour && patch_shown == c, "run: next after a detour: patch %u at %d", patch, list_at);
    CHECK(list_view == -1, "run: not on all songs (%d)", list_view);
    song_list_to(home), hr_press(B_OK), hr_run(20);
    CHECK(list_detour, "run: second detour not one");
    hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(20);   /* BACK to the song left */
    CHECK(patch == b && !list_detour && list_at == 1 && patch_shown == c, "run: BACK after a detour: patch %u detour %d at %d",
          patch, list_detour, list_at);
    with_white(B_TRACKS, 2);                /* C's view: another song of it, the place moves */
    while (patch_shown != a)
        hr_turn(ENC_TYPE, 1), hr_run(40);
    hr_press(B_OK), hr_run(20);
    CHECK(patch == a && list_at == 0 && !list_detour, "run: back in C: at %d", list_at);
    cfg_write(CFG_PATH, 1);                 /* SHUTTLE.CFG: the list and its place */
    list_run = -1, list_at = 5;
    CHECK(cfg_load(CFG_PATH) && list_run == 2 && list_at == 0, "run: SHUTTLE.CFG's L line: run %d at %d", list_run, list_at);
    set_back();
    load_patch(home), hr_run(20);
    lists_clear();
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "run: its songs not deleted");
}

/* While a list runs, OK's other meanings come first (the review 2026-11-27, A3): off the song list
 * the list's next is its own (list_next_song), not MEMORY; OK's light doesn't blink for it; TYPE +
 * OK loads the module; OK with nothing else goes to the next. */
static void list_ok_test(void)
{
    unsigned a, b, c, home;
    CHECK(!ui.running, "ok: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    list_add(2, a), list_add(2, b), list_add(2, c);
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    with_white(B_TRACKS, 2);
    hr_press(B_OK), hr_run(20);
    CHECK(patch == a && list_run == 2, "ok: C not running (%d)", list_run);
    set_back(), hr_run(20);
    list_land(a, 0), hr_run(20);            /* a landing off the song list, as a cut's while playing */
    CHECK(patch_shown == patch && list_next_song == b && !ui.waits,
          "ok: off the song list: shown %u next %u, OK blinks %u", patch_shown, list_next_song, ui.waits);
    hr_run(60);                             /* the title: the song heard, the set's place (the review, C18) */
    CHECK(strstr(sc_sig[0], song_short(a)) && strstr(sc_sig[0], "C1/3") && !strstr(sc_sig[0], "?"),
          "ok: the title (%s)", sc_sig[0]);
    hr_press(stage_btn[2]), hr_run(5);      /* VOICE held + SELECT to another module, OK loads it */
    hr_down(stage_btn[2]), hr_turn(ENC_TYPE, 1), hr_run(20);
    CHECK(pending > -2, "ok: SELECT picked nothing");
    hr_press(B_OK), hr_up(stage_btn[2]), hr_run(20);
    if (!strncmp(status, "over:", 5))       /* the module over the budget (it depends on the table): do it */
        hr_turn(ENC_TYPE, 1), hr_press(B_OK), hr_run(20);
    CHECK(pending == -2 && patch == a, "ok: TYPE + OK: pending %d, song %u (a %u), %s", pending, patch, a, status);
    hr_press(B_OK), hr_run(40);             /* nothing else waits: the list's next */
    if (strstr(status, "unsaved"))
        hr_press(B_OK), hr_run(40);
    CHECK(patch == b && list_at == 1, "ok: OK alone: song %u at %d (%s)", patch, list_at, status);
    load_patch(home), hr_run(20);
    lists_clear(), list_run = -1, list_next_song = 0;
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "ok: its songs not deleted");
}

/* A list's name (the review 2026-11-27, extras): a `# title:` line read, kept when the unit writes
 * the list, shown on the song list's header; TRACKS held on SONG: the letters, as the white keys. */
static void list_title_test(void)
{
    unsigned a, b, c, home;
    char path[40], buf[256];
    FIL f;
    UINT n;
    CHECK(!ui.running, "title: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    list_path(path, 2);
    n = (UINT)snprintf(buf, sizeof buf, "# title: Friday gig\n%s\n# a note\n%s\n", song_names[a], song_names[b]);
    CHECK(f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK, "title: C not written");
    f_write(&f, buf, n, &n), f_close(&f);
    lists_load();
    CHECK(list_len[2] == 2 && !strcmp(list_title[2], "Friday gig"), "title: read: %u '%s'", list_len[2], list_title[2]);
    list_add(2, c), lists_flush();
    memset(buf, 0, sizeof buf);
    CHECK(f_open(&f, path, FA_READ) == FR_OK, "title: C gone");
    f_read(&f, buf, sizeof buf - 1, &n), f_close(&f);
    CHECK(!strncmp(buf, "# title: Friday gig\n", 20), "title: not kept: '%s'", buf);
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    with_white(B_TRACKS, 2), hr_run(60);
    CHECK(list_view == 2 && strstr(sc_sig[2], "C Friday gig"), "title: not on the header (%s)", sc_sig[2]);
    {
        unsigned face = ui.face;
        list_add(4, patch_shown);           /* KEEP held: the lists the song is in (C and E) */
        hr_down(B_KEEP), hr_run(60);
        CHECK(strstr(sc_sig[35], "\001abCdE") || strstr(sc_sig[18], "\001abCdE"), "title: KEEP's letters (%s / %s)",
              sc_sig[35], sc_sig[18]);
        hr_down(B_NO), hr_up(B_NO), hr_up(B_KEEP), hr_run(20);  /* (NO used it: no save) */
        list_drop(4, patch_shown);
        hr_down(B_TRACKS), hr_run(60);      /* the letters: C has songs, as the white keys */
        CHECK(strstr(sc_sig[18], "\001abC"), "title: the letters (%s)", sc_sig[18]);
        hr_up(B_TRACKS), hr_run(20);
        if (ui.face != face)                /* (a tap: the face back) */
            hr_press(B_TRACKS), hr_run(20);
    }
    set_back();
    lists_clear();
    CHECK(!list_title[2][0], "title: kept after the file went ('%s')", list_title[2]);
    (void)home;
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "title: its songs not deleted");
}

/* KEEP + a white key from any page (the user, 2026-11-27): the song playing into that list, no note;
 * NO and TRACKS + white stay the song list's. */
static void list_anywhere_test(void)
{
    unsigned a, b, c, home, notes;
    CHECK(!ui.running, "anywhere: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    load_patch(a), hr_run(20);
    set_back();
    hr_press(stage_btn[2]), hr_run(5);      /* VOICE: not the song list */
    CHECK(!ui.list_keys, "anywhere: the song list's keys on VOICE");
    notes = ui.notes_down;
    hr_down(B_KEEP), hr_key_down(white_key(3)), hr_run(5);
    CHECK(ui.notes_down == notes, "anywhere: KEEP + white played a note");
    hr_key_up(white_key(3)), hr_up(B_KEEP), hr_run(5);
    CHECK(list_find(3, a) == 0 && strstr(status, "D 1st"), "anywhere: KEEP + D: %d '%s'", list_find(3, a), status);
    lists_clear();
    load_patch(home), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "anywhere: its songs not deleted");
}

/* A song copied (the user, 2026-11-27): KEEP on SONG's "a new song" saves the song as heard as a
 * new one (its own id, a name of its own) and goes on with the copy; the song it came from keeps
 * its file as saved. */
static void song_copy_test(void)
{
    unsigned a, b, c, home, k = 0, i;
    float v0;
    CHECK(!ui.running, "copy: playing at the start");
    home = list_songs(&a, &b, &c);
    load_patch(a), hr_run(20);
    v0 = mix[X_TEMPO];
    set_tempo(v0 + 7), song_edit();         /* an edit not kept */
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    for (i = 0; i < 200 && empty_asked < 0; i++)
        hr_turn(ENC_TYPE, -1), hr_run(20);
    CHECK(empty_asked >= 0, "copy: no \"a new song\" (%s)", status);
    k = (unsigned)empty_asked;
    hr_keep(), hr_run(20);
    CHECK(patch == k && patch_exists(k) && patch_exists(a) && song_id[k] && song_id[k] != song_id[a]
          && strcmp(song_names[k], song_names[a]) && !song_dirty && strstr(status, "copy"),
          "copy: patch %u (new %u, from %u), ids %08X %08X, '%s' '%s', dirty %u, '%s'", patch, k, a,
          (unsigned)song_id[k], (unsigned)song_id[a], song_names[k], song_names[a], song_dirty, status);
    CHECK(fabsf(mix[X_TEMPO] - (v0 + 7)) < 0.01f, "copy: the edit not in it (%g)", mix[X_TEMPO]);
    set_back();
    load_patch(a), hr_run(20);
    CHECK(fabsf(mix[X_TEMPO] - v0) < 0.01f, "copy: the first song changed (%g, was %g)", mix[X_TEMPO], v0);
    load_patch(k), hr_run(20);
    CHECK(fabsf(mix[X_TEMPO] - (v0 + 7)) < 0.01f, "copy: not saved (%g)", mix[X_TEMPO]);
    load_patch(home), hr_run(20);
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0 && lab_forget_song(k) == 0,
          "copy: its songs not deleted");
}

/* A list's run ends after its last song (the user, 2026-11-27, the review A8: it could never be
 * stopped); TRACKS + its key in its view is all songs, the run going on (a detour's way). */
static void list_stop_test(void)
{
    unsigned a, b, c, home;
    CHECK(!ui.running, "stop: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    list_add(2, a), list_add(2, b), list_add(2, c);
    set_go();
    if (set_stage)
        hr_press(stage_btn[0]);
    with_white(B_TRACKS, 2);
    hr_press(B_OK), hr_run(20);
    CHECK(list_run == 2 && list_view == 2, "stop: C not running (%d)", list_run);
    with_white(B_TRACKS, 2);
    CHECK(list_view == -1 && list_run == 2, "stop: TRACKS + C: view %d run %d", list_view, list_run);
    with_white(B_TRACKS, 2);
    while (patch_shown != c)
        hr_turn(ENC_TYPE, 1), hr_run(40);
    hr_press(B_OK), hr_run(20);             /* its last: the run ends there */
    CHECK(patch == c && list_run == -1 && !list_detour && strstr(status, "the last"),
          "stop: the last: run %d '%s'", list_run, status);
    with_white(B_TRACKS, 2);
    song_list_to(home), hr_press(B_OK), hr_run(20);
    CHECK(patch == home && !list_detour && !strstr(status, "~"), "stop: after the end a load is a detour '%s'", status);
    with_white(B_TRACKS, 2);                /* NO on SONG's list, nothing waiting: the run stops (the user, round 2) */
    hr_press(B_OK), hr_run(20);
    CHECK(list_run == 2, "stop: C not running again (%d '%s')", list_run, status);
    hr_press(B_NO), hr_run(5);
    CHECK(list_run == -1 && !list_detour && strstr(status, "list C stopped"), "stop: NO: run %d '%s'", list_run, status);
    hr_press(B_NO), hr_run(5);
    CHECK(strstr(status, "nothing to call off") != 0, "stop: NO again: '%s'", status);
    set_back();
    lists_clear();
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "stop: its songs not deleted");
}

/* The review's findings (2026-11-27): a rescan keeps the changes not yet written; a list read again
 * keeps the set's place by song; TRACKS + OK in a detour goes back to the song left; the keys are
 * the lists only on the song list's page; unmatched lines kept; a gone song's cut keeps the line;
 * a new song is a detour; the letters fit the screen. */
static void list_review_test(void)
{
    char path[40];
    unsigned a, b, c, home, k, l;
    int grid = (int)(mix[X_GRID] + 0.5f);
    CHECK(!ui.running, "review: playing at the start");
    home = list_songs(&a, &b, &c);
    lists_clear();
    list_path(path, 2);
    play_stop(), hr_run(20);                /* 1: a change made playing, then a rescan */
    list_add(5, a), lists_load();
    CHECK(list_find(5, a) == 0, "review: a rescan lost an unwritten change (%u in F)", list_len[5]);
    play_stop(), hr_run(20);
    lists_clear();
    list_add(2, a), list_add(2, b), list_add(2, c), hr_run(5);   /* 2: read again, the place by song */
    list_run = 2, list_at = 1, list_detour = 0, list_view = 2, list_cur = 2;
    file_put(path, "Blue Kite\nAmber Fox\nCold Rain\n"), lists_load();
    CHECK(list_at == 0 && list_cur == 2, "review: read again, the place by number (at %d, line %d)", list_at, list_cur);
    file_put(path, "Amber Fox\nNo Such Song\nBlue Kite\n"), lists_load();    /* 5: unmatched lines kept */
    list_add(2, c), hr_run(5);
    CHECK(strstr(file_text(path), "No Such Song") && strstr(sl_buf, "Cold Rain"), "review: an unmatched line dropped: '%s'", sl_buf);
    lists_clear();
    list_add(2, a), list_add(2, b), list_view = 2, list_cur = 1;   /* 6: a gone song cut: the line kept in */
    lists_touch(b), song_gone[b] = 1, lists_flush(), song_gone[b] = 0;
    CHECK(list_len[2] == 1 && list_cur == 0, "review: cut gone, the line at %d of %u", list_cur, list_len[2]);
    lists_clear();
    for (l = 0; l < NLISTS; l++)            /* 8: in every list, the letters fit */
        list_add(l, b);
    {
        struct shuttle_view rv;
        list_view = -1, song_list_to(b);
        memset(&rv, 0, sizeof rv), songs_view(&rv);
        CHECK(strlen(rv.src_rows[rv.list_pos][1]) <= 12, "review: letters '%s' run off the screen", rv.src_rows[rv.list_pos][1]);
    }
    hr_press(stage_btn[0]), hr_run(2);      /* 4: SONG's second page: the keys are notes */
    CHECK(set_page != 0 && !ui.list_keys, "review: the list keys on SONG's page %u", set_page);
    with_white(B_KEEP, 4);
    hr_press(stage_btn[0]), hr_run(2);
    CHECK(set_page == 0 && ui.list_keys, "review: back on the list, keys %u page %u", ui.list_keys, set_page);
    set_back();
    lists_clear();
    list_add(2, b), list_add(2, c);         /* 3: TRACKS + OK in a detour: back to the song left */
    set_go();
    with_white(B_TRACKS, 2), hr_press(B_OK), hr_run(20);
    CHECK(patch == b && list_run == 2 && list_at == 0, "review: C not running (patch %u)", patch);
    mix[X_GRID] = 1;                        /* (a grid: the second deck, as the cut test) */
    play_stop(), hr_run(20);
    with_white(B_TRACKS, 2);                /* all songs, home: built, then cut */
    song_list_to(home), hr_press(B_OK);
    for (k = 0; k < 4000 && !decks[deck_bg()].ready; k++)
        hr_run(1);
    hr_press(B_OK);
    CHECK(cut_wait(home, 6000) && list_detour, "review: the detour not made (patch %u, detour %d)", patch, list_detour);
    with(B_TRACKS, B_NO), hr_run(1);
    CHECK(song_due == b || cut_wait(b, 1), "review: BACK in a detour: due %u, '%s'", song_due, status);
    CHECK(cut_wait(b, 6000) && !list_detour && list_at == 0, "review: not back (patch %u, detour %d)", patch, list_detour);
    play_stop(), hr_run(20);
    mix[X_GRID] = (float)grid;
    deck_build_clear();
    song_new();                             /* 7: a new song is a detour */
    CHECK(list_run == 2 && list_detour, "review: a new song not a detour (%d)", list_detour);
    set_back();
    load_patch(home), hr_run(20);
    lists_clear();
    CHECK(lab_forget_song(a) == 0 && lab_forget_song(b) == 0 && lab_forget_song(c) == 0, "review: its songs not deleted");
}

static void trash_test(void)
{
    char was_name[NAME_LEN];
    unsigned a, b, c, i, home;
    uint32_t id_c;
    CHECK(!ui.running, "trash: playing at the start");
    snprintf(was_name, sizeof was_name, "%s", song_name);
    home = patch, cfg_save(home), hr_run(5);   /* (a save loads the song saved: home saved again after) */
    a = song_free_slot(), snprintf(song_name, sizeof song_name, "Rusty Gate"), cfg_save(a), hr_run(5);
    b = song_free_slot(), snprintf(song_name, sizeof song_name, "Pale Owl"), cfg_save(b), hr_run(5);
    snprintf(song_name, sizeof song_name, "%s", was_name), cfg_save(home), hr_run(5);
    CHECK(a != b && patch_exists(a) && patch_exists(b) && a != patch && b != patch, "trash: songs %u %u (%d %d) patch %u home %u: %s", a, b, patch_exists(a), patch_exists(b), patch, home, status);

    song_list_to(a);
    CHECK(patch_shown == a, "trash: the list not on So%u (%s)", a, status);
    with(B_NO, B_KEEP), hr_run(5);
    CHECK(!patch_exists(a) && song_tr[a] && strstr(status, "trash") && strstr(status, "BACK"), "trash: thrown away: %s", status);
    CHECK(song_file_at(p_trash, a) && !song_file_at(p_patch, a), "trash: the file not moved at the stop");
    CHECK(name_taken("Rusty Gate"), "trash: a thrown song's name free");
    for (i = 0; i < 400; i++) {             /* the list skips it */
        hr_turn(ENC_TYPE, 1), hr_run(40);
        CHECK(patch_shown != a, "trash: the list shows a thrown song");
        if (trash_at > 0)
            break;
    }
    CHECK(trash_at == (int)a && strstr(status, "x ") && strstr(status, "restores"), "trash: not in the trash part: %s", status);
    hr_turn(ENC_TYPE, -1), hr_run(40);
    CHECK(trash_at == 0 && strstr(status, "trash: 1"), "trash: the entry: %s", status);
    hr_turn(ENC_TYPE, -1), hr_run(40);
    CHECK(trash_at < 0 && empty_asked >= 0, "trash: before the entry, a new song: %s", status);
    hr_press(B_NO), set_back();

    with(B_TRACKS, B_NO), hr_run(5);        /* BACK: restored, the file back at the stop */
    CHECK(patch_exists(a) && !song_tr[a] && song_file_at(p_patch, a) && !song_file_at(p_trash, a), "trash: BACK: %s", status);
    with(B_TRACKS, B_NO), hr_run(5);        /* again: away */
    CHECK(!patch_exists(a) && song_tr[a] && song_file_at(p_trash, a), "trash: BACK forward: %s", status);

    song_list_to(a);                        /* OK on it in the trash: restored, the list on it */
    CHECK(trash_at == (int)a, "trash: not found in the trash");
    hr_press(B_OK), hr_run(5);
    CHECK(patch_exists(a) && patch_shown == a && song_file_at(p_patch, a), "trash: OK restores: %s", status);
    hr_press(B_NO), set_back();

    song_list_to(patch);                    /* the song loaded: not thrown away */
    with(B_NO, B_KEEP), hr_run(5);
    CHECK(patch_exists(patch) && strstr(status, "not now"), "trash: the loaded song: %s", status);
    set_back();

    play_stop(), hr_run(50);                /* playing: out of the list at once, the file at the stop */
    song_list_to(b);
    with(B_NO, B_KEEP), hr_run(50);
    CHECK(!patch_exists(b) && song_tr[b] && song_file_at(p_patch, b) && !song_file_at(p_trash, b), "trash: moved in play");
    set_back(), play_stop(), hr_run(20);
    CHECK(song_file_at(p_trash, b), "trash: not moved at the stop");

    song_list_to(b);                        /* thrown from the trash: gone */
    CHECK(trash_at == (int)b, "trash: b not in the trash");
    with(B_NO, B_KEEP), hr_run(5);          /* asked once: the one act with no BACK (the user, 2026-11-27) */
    CHECK(song_id[b] && song_tr[b] && strstr(status, "gone for good? OK"), "trash: not asked: %s", status);
    hr_press(B_OK), hr_run(5);
    CHECK(!song_id[b] && !song_tr[b] && strstr(status, "gone"), "trash: gone for good: %s", status);
    hr_press(B_NO), set_back();

    song_list_to(a), with(B_NO, B_KEEP), hr_run(5);     /* the index lost: the trash still the trash */
    c = song_free_slot(), snprintf(song_name, sizeof song_name, "Wet Stone"), cfg_save(c), hr_run(5);
    snprintf(song_name, sizeof song_name, "%s", was_name), cfg_save(home), hr_run(5);
    song_list_to(c), with(B_NO, B_KEEP), hr_run(5), hr_press(B_NO), set_back();
    id_c = song_id[c];
    CHECK(trash_count() == 2, "trash: %u in it, not 2", trash_count());
    f_unlink(p_idx), idx_dirty = 0, patch_scan();
    for (c = 1; c < SONG_MAX && song_id[c] != id_c; c++)
        ;
    CHECK(c < SONG_MAX && song_tr[c] && !patch_exists(c) && trash_count() == 2 && !strcmp(song_names[c], "Wet Stone"),
          "trash: the index rebuilt lost it");

    song_list_to(0);                        /* OK on the entry asks; OK again empties */
    for (i = 0; i < 400 && trash_at != 0; i++)
        hr_turn(ENC_TYPE, 1), hr_run(40);
    hr_press(B_OK);
    CHECK(trash_asked && strstr(status, "empty 2"), "trash: empty asked: %s", status);
    hr_press(B_OK), hr_run(5);
    CHECK(!trash_count() && !song_id[c] && !song_file_at(p_trash, c), "trash: emptied: %s", status);
    hr_press(B_NO), set_back();
}

/* A song switch's work grows with the song (WORK, main.c): four seqs, about 200 values each saved by
 * name, cost a hash or two a value, not one per value before it (10 ms a seq on the unit, 0.1 on the
 * computer: JOURNAL 2026-11-26). And a cued file read only where a pass has room, the rest at the
 * switch, no sector read twice. */
static void switch_work_test(void)
{
    unsigned a, t, s, params = 0, was = patch, sectors;
    int was_run = ui.running;
    uint32_t piece = cue_piece;
    for (a = SONG_MAX - 1; a > 1 && song_on[a]; a--)
        ;
    for (t = 0; t < 4; t++) {
        track_use(t);
        slots[S_MIDI].file = find_file("seq", MOD_MIDI);
        swap_slot(S_MIDI);
        CHECK(slots[S_MIDI].mem, "work: no seq on T%u", t + 1);
        slots[S_MIDI].nvalues = slots[S_MIDI].desc->nparams;
        for (s = 0; s < 64; s++)            /* steps (the slot's values, as saved): several sectors */
            slots[S_MIDI].value[8 + s] = (float)(48 + (s * 7 + t) % 24 + 2048), slot_set(S_MIDI, 8 + s, slots[S_MIDI].value[8 + s]);
    }
    track_use(focus_track);
    cfg_save(a), hr_run(20);
    memset(work, 0, sizeof work);
    load_patch(a), hr_run(20);
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++)
            if (tracks[t].slots_[s].desc)
                params += tracks[t].slots_[s].desc->nparams;
    CHECK(params > 4 * 150, "work: four seqs, %u values", params);
    CHECK(work[WK_HASH] <= 2 * params + 64 && work[WK_PARAM] <= 4 * params + 64 && work[WK_CREATE] <= 4 * NTRACKS
          && work[WK_PARSE] > 0 && work[WK_PARSE] < CFG_MAX,
          "work of a switch, %u values: %lu hashes, %lu values set, %lu creates, %lu bytes parsed",
          params, work[WK_HASH], work[WK_PARAM], work[WK_CREATE], work[WK_PARSE]);
    load_patch(was), hr_run(20);
    if (!ui.running)
        play_stop(), hr_run(20);
    cue_read(a), cue_piece = BLOCK_CYCLES * 2;      /* no pass has room for a piece */
    hr_run(50);
    CHECK(cue_want == a && !cue_open && !cue_got && !cue_song, "cue: read with no room (%u %u)", cue_open, cue_got);
    cue_piece = piece, hr_run(2);
    CHECK(cue_open && cue_want == a && !cue_song && cue_got <= 512, "cue: with room, a piece a pass (open %u, %u bytes)", cue_open, cue_got);
    memset(work, 0, sizeof work);
    load_patch(a), hr_run(20);                      /* the rest in the switch's stall */
    sectors = work[WK_SECTOR];
    CHECK(patch == a && sectors > 0 && sectors <= cue_n / 512 + 1 && work[WK_PARSE] == cue_n,
          "cue: the rest read at the switch, once: %u sectors for %u bytes (patch %u)", sectors, cue_n, patch);
    if (ui.running != was_run)
        play_stop(), hr_run(20);
    load_patch(was), hr_run(20);
    CHECK(lab_forget_song(a) == 0, "work: its song not deleted");
}

static void song_id_test(void)
{
    char path[40], p2[40], p3[40], old[48], buf[256];
    FILINFO fi;
    FIL f;
    UINT got;
    unsigned a, b, k, sil, wr;
    uint32_t ida, idb, c0;
    static const char text[] = "F 2\nN Faded Wire\nM 120\nS 1 2 3\n";
    for (a = SONG_MAX - 1; a > 1 && song_on[a]; a--)
        ;
    for (b = a - 1; b > 1 && song_on[b]; b--)
        ;
    c0 = song_clock;
    load_patch(1), hr_run(20);              /* (a song loaded: a and b are saved from it) */
    cfg_save(a), cfg_save(b), hr_run(20);
    ida = song_id[a], idb = song_id[b];
    patch_path(path, a);
    snprintf(buf, sizeof buf, "%s/%08X.CFG", p_patch, (unsigned)ida);
    CHECK(ida && idb > ida && !strcmp(path, buf) && f_stat(path, &fi) == FR_OK && song_clock > c0,
          "ids: %08X %08X, %s (the clock %u from %u)", (unsigned)ida, (unsigned)idb, path, (unsigned)song_clock, (unsigned)c0);
    CHECK(song_sv[b] > song_sv[a] && song_ld[a] >= song_sv[a], "saved stamps: %u %u", (unsigned)song_sv[a], (unsigned)song_sv[b]);
    load_patch(a), hr_run(20);
    CHECK(patch == a && song_ld[a] > song_sv[b], "a load stamps: %u (saved %u)", (unsigned)song_ld[a], (unsigned)song_sv[b]);
    play_stop(), hr_run(20);                /* a load while playing: stamped, the index then written in
                                             * place, no silence for it (a load itself stops the sound
                                             * a moment, as ever: a cue is the way without) */
    load_patch(b);
    sil = hr_silences, wr = hr_disk_writes;
    hr_run(600);
    CHECK(ui.running && song_ld[b] > song_ld[a] && hr_silences == sil && hr_disk_writes == wr && !idx_dirty && !idx_busy,
          "a load playing: %u silences, %u writes, index dirty %llx busy %u", hr_silences - sil, hr_disk_writes - wr,
          (unsigned long long)idx_dirty, idx_busy);
    play_stop(), hr_run(20);
    f_unlink(SONGS_IDX), song_names[a][0] = 0, song_id[a] = 0;   /* the index lost: rebuilt from the files */
    patch_scan();
    for (k = 1; k < SONG_MAX && song_id[k] != ida; k++)
        ;
    CHECK(k < SONG_MAX && song_on[k] && song_names[k][0] && f_stat(SONGS_IDX, &fi) == FR_OK,
          "rebuilt: id %08X at %u, named '%s'", (unsigned)ida, k, k < SONG_MAX ? song_names[k] : "");
    lab_forget_song(k);
    for (k = 1; k < SONG_MAX && song_id[k] != idb; k++)
        ;
    if (k < SONG_MAX)
        lab_forget_song(k);
    {   /* the old files: P87 as slot 87, its text as it was; SHUTTLE.CFG and the set list by number */
        unsigned n = 87;
        while (song_on[n])
            n--;
        snprintf(old, sizeof old, "%s/P%02u.CFG", p_patch, n);
        CHECK(cfg_write_text(old, text, sizeof text - 1), "P%02u not written", n);
        lists_clear();
        list_path(p3, 0);                   /* a set list by number: SETLIST.CFG, list A now */
        CHECK(f_open(&f, p_setlist, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK, "SETLIST");
        snprintf(buf, sizeof buf, "%u\n", n);
        f_write(&f, buf, strlen(buf), &got), f_close(&f);
        patch_scan();
        patch_path(p2, n);
        CHECK(f_stat(old, &fi) != FR_OK && song_on[n] && song_id[n] && !strcmp(song_names[n], "Faded Wire"),
              "P%02u converted: %s, id %08X, '%s'", n, f_stat(old, &fi) == FR_OK ? "still there" : "gone",
              (unsigned)song_id[n], song_names[n]);
        CHECK(f_open(&f, p2, FA_READ) == FR_OK && f_read(&f, buf, sizeof buf, &got) == FR_OK && got == sizeof text - 1
              && !memcmp(buf, text, got), "P%02u's text not kept (%u bytes)", n, (unsigned)got);
        f_close(&f);
        CHECK(list_len[0] == 1 && list_slot(lists[0][0]) == n, "the set list by number: %u", list_len[0]);
        snprintf(buf, sizeof buf, "Faded Wire\n");  /* by name too */
        f_open(&f, p3, FA_CREATE_ALWAYS | FA_WRITE), f_write(&f, buf, strlen(buf), &got), f_close(&f);
        lists_load();
        CHECK(list_len[0] == 1 && list_slot(lists[0][0]) == n, "the list by name: %u", list_len[0]);
        snprintf(buf, sizeof buf, "FaWi\n");        /* and by its short form */
        f_open(&f, p3, FA_CREATE_ALWAYS | FA_WRITE), f_write(&f, buf, strlen(buf), &got), f_close(&f);
        lists_load();
        CHECK(list_len[0] == 1 && list_slot(lists[0][0]) == n, "the list by short form: %u", list_len[0]);
        lists_clear();
        lab_forget_song(n);
    }
    patch_scan();
    printf("songs by id: files by id, stamped by loads and saves (none of it silences play), the index rebuilt, P87 converted\n");
}

static void lab_forget_test(void)
{
    char path[40];
    FILINFO fi;
    unsigned k;
    for (k = 99; k > 1 && song_on[k]; k--)
        ;
    patch_path(path, k);
    CHECK(!song_on[k] && cfg_write_text(path, "F 2\n", 4), "forget: a song not written at %u", k);
    patch_scan();
    CHECK(song_on[k], "forget: So%02u not seen", k);
    CHECK(lab_forget_song(k) == 0 && !song_on[k] && f_stat(path, &fi) != FR_OK, "forget: So%02u still there", k);
    CHECK(lab_forget_song(k) != 0, "forget: a song not there, forgotten");
    CHECK(lab_forget_song(0) != 0 && lab_forget_song(100) != 0, "forget: a number out of range taken");
}

static void lab_sample_test(void)
{
    uint8_t *ram0 = FONT_RAM, keep[16], *d;
    unsigned seq, k, free0 = pool.nfree;
    int id, b;
    uint32_t frames = 70000;                /* two chunks and a bit, stereo: 280000 bytes */
    memcpy(keep, ram0, sizeof keep);
    CHECK(!lsmp_ram(0), "lab sample: the RAM messages taken with nothing begun");
    CHECK(lsmp_begin(3, 100, "x") && lsmp_begin(2, 0, "x"), "lab sample: a bad header taken");
    CHECK(!lsmp_begin(2, frames, "bass"), "lab sample: refused (%s)", lsmp_begin(2, frames, "bass"));
    id = lsmp.id;
    CHECK(id >= 0 && !smp_pool_offered((unsigned)id), "lab sample: offered while it comes");
    for (seq = 0; seq * 512 < frames * 4; seq++) {
        d = lsmp_ram(seq);
        CHECK(d && (d < ram0 || d >= ram0 + RELOAD_RAM_SIZE), "lab sample: block %u nowhere or in the font's RAM", seq);
        for (k = 0; k < 256; k++)           /* frame f's left is f & 0x7FFF, its right minus that */
            ((int16_t *)d)[k] = (int16_t)(k & 1 ? -(int)((seq * 128 + k / 2) & 0x7FFF) : (int)((seq * 128 + k / 2) & 0x7FFF));
    }
    d = lsmp_ram(5000);                     /* past the end: a place of no consequence */
    CHECK(d && (d < ram0 || d >= ram0 + RELOAD_RAM_SIZE), "lab sample: a block past the end in the font's RAM");
    CHECK(lsmp_end() == id && !lsmp_ram(0), "lab sample: not ended");
    CHECK(pool.s[id].frames == frames && pool.s[id].ch == 2 && !strncmp(pool.s[id].name, "bass ", 5),
          "lab sample: %u frames, %u ch, '%s'", (unsigned)pool.s[id].frames, pool.s[id].ch, pool.s[id].name);
    CHECK(smp_pool_offered((unsigned)id), "lab sample: not offered once whole");
    for (k = 0; k < frames; k += 9973) {
        int16_t *p = pool_at(&pool.s[id], k);
        CHECK(p[0] == (int16_t)(k & 0x7FFF) && p[1] == -p[0], "lab sample: frame %u is %d %d", k, p[0], p[1]);
    }
    CHECK(!memcmp(keep, ram0, sizeof keep) && strstr(status, "bass"), "lab sample: the font touched, or unsaid (%s)", status);
    CHECK(lsmp_end() < 0, "lab sample: ended twice");
    /* a second begun before the first ended: the first half freed */
    CHECK(!lsmp_begin(1, 1000, "a") && !lsmp_begin(1, 1000, "b") && (b = lsmp_end()) >= 0, "lab sample: begun again refused");
    CHECK(!strncmp(pool.s[b].name, "b ", 2), "lab sample: the second is '%s'", pool.s[b].name);
    pool_free(b), pool_free(id);
    CHECK(pool.nfree == free0, "lab sample: %u chunks lost", free0 - pool.nfree);
}

static void source_test(void)
{
    struct slot *sl;
    struct mod_source so[MOD_SOURCES];
    struct mod_slice q[SLICE_MAX];
    int was = slots[S_ENGINE].file;
    unsigned k, t = focus_track;
    int ran;
    float song;
    hr_stick = malloc((size_t)hr_disk_n * 512), hr_stick_n = hr_disk_n;
    memcpy(hr_stick, hr_disk, (size_t)hr_disk_n * 512);
    CHECK(loops_stick(), "source: the stick not mounted");
    {
        DIR dd;
        FILINFO fi;
        char p[40];
        if (f_opendir(&dd, "0:/SHUTTLE/MODULES") == FR_OK) {   /* (room on the copy) */
            while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
                snprintf(p, sizeof p, "0:/SHUTTLE/MODULES/%s", fi.fname), f_unlink(p);
            f_closedir(&dd);
        }
    }
    f_mkdir("0:/SHUTTLE"), f_mkdir("0:/SHUTTLE/DATA"), f_mkdir("0:/SHUTTLE/DATA/SAMPLES");
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/A.WAV", 1, 96000, 0) == 96000, "source: the test WAV not written");
    slots[S_ENGINE].file = find_file("sampler", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
    CHECK(slots[S_ENGINE].file >= 0 && load_slot(S_ENGINE) && slots[S_ENGINE].mem, "source: sampler not loaded");
    sl = &slots[S_ENGINE];
    CHECK(cost_engine(sl->desc, 1) == 70 && cost_engine(sl->desc, 4) == 136,
          "source: the sampler's cost not COSTS.CFG's (%d)", (int)cost_engine(sl->desc, 1));   /* 2026-11-23 */
    hr_press(stage_btn[ST_VOICE]);
    if (ui.focus != ST_VOICE)
        hr_press(stage_btn[ST_VOICE]);
    for (k = 0; k < 8 && sl->param_page != sl->desc->npages; k++)
        hr_press(stage_btn[ST_VOICE]);      /* the stage again: its next page */
    CHECK(sl->param_page == sl->desc->npages && src_page(), "source: no SOURCE page after the module's %u", sl->desc->npages);

    src_go(R_SRC);                          /* src 1: encoder 1 to A.WAV, OK */
    for (k = 0; k < 10 && !strstr(src_text[R_SRC][1], "A.WAV"); k++)
        hr_turn(ENC_1, 1);
    CHECK(strstr(src_text[R_SRC][1], "A.WAV"), "source: A.WAV not offered (%s)", src_text[R_SRC][1]);
    {                                       /* resting half a second on a WAV: its first seconds heard,
                                             * quietly (the user, round 2, the review's 28); OK stops it */
        uint32_t at = ui.now;
        hr_run(2);
        CHECK(prv.st != 2, "preview: at once, not after a rest (%d)", prv.st);
        while (ui.now - at < UI_RATE * 3 / 4)
            hr_run(1);
        hr_peak = 0, hr_run(40);
        CHECK(prv.st == 2 && prv.t == (int)t && prv.have > 0 && hr_peak > 1e-3, "preview: not heard (st %d, %u frames, peak %g)",
              prv.st, prv.have, hr_peak);
    }
    hr_press(B_OK);
    CHECK(prv.st == 0, "preview: OK did not stop it (%d)", prv.st);
    for (k = 0; k < 3000 && smp[t][0].loading; k++)
        hr_run(1);
    CHECK(smp[t][0].kind == SMP_FILE && !smp[t][0].loading && !smp[t][0].missing && src_used(0) == 1,
          "source: src 1 not loaded by the panel (%s; %u slices)", status, src_used(0));
    src_lines();                            /* (as drawn) */
    CHECK(!strcmp(src_text[R_SRC][1], "A C3"), "source: src 1's line says %s, not its name and key (A C3)", src_text[R_SRC][1]);
    hr_run(50);                             /* lab rows 7-10: the page's lines from TYPE's on, as the knobs' are */
    CHECK(strstr(con_want[7], ">src 1") && strstr(con_want[7], "A C3") && strstr(con_want[8], "src 2"),
          "source: lab rows 7-8 are '%s' '%s'", con_want[7], con_want[8]);
    {                                       /* the list: not a file's own pool sample, not the ring or a feed */
        char w[24], p[64];
        uint32_t num;
        int ring = pool_new("ring", 2, 1.0f), feed = pool_new("feed", 1, 1.0f);
        for (k = 1; smp_list(k, w, sizeof w, p, sizeof p, &num); k++)
            CHECK(strncmp(w, "pool smp", 8) && strncmp(w, "pool ring", 9) && strncmp(w, "pool feed", 9),
                  "source: the list offers %s", w);
        pool_free(ring), pool_free(feed);
    }
    {                                       /* a loop held in RAM is previewed too, from the pool (the
                                             * user, round 3) */
        static float tone[48000];
        int id = pool_new("take", 1, 1.0f);
        uint32_t at;
        for (k = 0; k < 48000; k++)
            tone[k] = 0.5f * sinf((float)k * 0.05f);
        CHECK(id >= 0 && pool_append(id, 48000, tone, 0) == 48000, "preview: no pool take");
        src_go(R_SRC);
        for (k = 0; k < 20 && !strstr(src_text[R_SRC][1], "pool take"); k++)
            hr_turn(ENC_1, 1);
        CHECK(strstr(src_text[R_SRC][1], "pool take"), "preview: the take not offered (%s)", src_text[R_SRC][1]);
        at = ui.now;
        while (ui.now - at < UI_RATE * 3 / 4)
            hr_run(1);
        hr_peak = 0, hr_run(20);
        CHECK(prv.st == 2 && prv.t == (int)t && hr_peak > 1e-3, "preview: a pool take not heard (st %d, peak %g)",
              prv.st, hr_peak);
        hr_run(1100);                       /* (a second long: played out) */
        CHECK(prv.st == 0, "preview: a pool take did not end (%d)", prv.st);
        for (k = 0; k < 20 && !strstr(src_text[R_SRC][1], "A.WAV"); k++)
            hr_turn(ENC_1, -1);
        src_go(R_CHOP);
        CHECK(prv.st == 0, "preview: leaving the line did not stop it (%d)", prv.st);
        pool_free(id);
    }

    src_go(R_CHOP);                         /* a chop: armed, three keys, OK */
    CHECK(src_n == 0, "source: the chop's source is not the one just set (%u)", src_n + 1);
    hr_press(B_OK);
    CHECK(chop_st == 1 && strstr(status, "chop: keys start"), "source: not armed (%s)", status);
    hr_run(50);
    CHECK(strstr(status, "chop: keys start"), "source: the banner went while armed (%s)", status);
    for (k = 0; k < 3; k++)
        hr_key_down((uint8_t)(2 * k)), hr_run(150), hr_key_up((uint8_t)(2 * k)), hr_run(10);
    CHECK(chop_st == 2 && sl->desc->pos(sl->mem, 1) == 3, "source: %d cuts", sl->desc->pos(sl->mem, 1));
    hr_press(B_OK);
    CHECK(chop_st == 0 && src_used(0) == 3 && sl->desc->pos(sl->mem, 0) < 0,
          "source: OK did not end the chop in three slices (%u, %s)", src_used(0), status);
    CHECK(strstr(status, "3 cuts, keys "), "source: the chop's end does not say its keys (%s)", status);
    with(B_TRACKS, B_NO);                   /* (TRACKS + NO: BACK) */
    CHECK(src_used(0) == 1, "source: BACK did not bring the table before the chop (%u)", src_used(0));
    with(B_TRACKS, B_NO);
    CHECK(src_used(0) == 3, "source: BACK again did not bring the chop (%u)", src_used(0));
    {                                       /* the keys and the status after a chop (the user, 2026-11-23:
                                             * "confusing how the sources map to the keys") */
        struct mod_source so[MOD_SOURCES];
        struct mod_slice q[SLICE_MAX];
        unsigned kk, empty = 99, white;
        int semi;
        src_lines();
        CHECK(strstr(src_text[R_SRC][1], "A C3-"), "source: a chopped source's line has no key range (%s)", src_text[R_SRC][1]);
        src_go(R_TEMPO), src_go(R_CHOP);    /* the SOURCE page's status, left: not kept on the next page */
        CHECK(!strncmp(status, "1/22", 4), "source: the chop line not said (%s)", status);
        hr_press(stage_btn[ST_VOICE]), hr_run(5);
        CHECK(!src_page() && strncmp(status, "1/22", 4), "source: the SOURCE page's status kept on the next page (%s)", status);
        src_n = 5;                          /* a slice's key: the status names it, the chop line follows */
        hr_key_down(4), hr_run(20), hr_key_up(4), hr_run(5);
        semi = ui_key_semitone(4, (int *)&white);
        {
            char want[8];
            static const char *const nm[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            snprintf(want, sizeof want, "%s%d ", nm[(48 + semi) % 12], (48 + semi) / 12 - 1);
            CHECK(!strncmp(status, want, strlen(want)) && strstr(status, " A ") && strstr(status, " s"),
                  "source: a slice's key not said (%s, wanted %s...)", status, want);
        }
        CHECK(src_n == 0, "source: the chop line's source did not follow the slice played (src %u)", src_n + 1);
        src_table(so, q);                   /* a key with no slice: said, not silence */
        for (kk = 39; kk > 0 && empty == 99; kk--) {
            semi = ui_key_semitone(kk, (int *)&white);
            if (48 + semi - SLICE_BASE < SLICE_MAX && q[48 + semi - SLICE_BASE].end <= q[48 + semi - SLICE_BASE].start)
                empty = kk;
        }
        hr_key_down((uint8_t)empty), hr_run(20), hr_key_up((uint8_t)empty), hr_run(5);
        CHECK(strstr(status, "no slice"), "source: a key with no slice said nothing (%s)", status);
        hr_key_down(4), hr_run(20), hr_key_up(4), hr_run(5);   /* (a real slice chosen again, for what follows) */
        while (!src_page())
            hr_press(stage_btn[ST_VOICE]);
    }
    {   /* only the panel's keys move the slice knob: a note from elsewhere (MIDI in here, an arp's or
         * seq's alike) plays and leaves the knobs (the user, 2026-11-23: with an arp the knobs jumped
         * from slice to slice); the slice's line gives way to the page's after 2 s, stopped too
         * (it hid the hint and stayed); the knob's "all" says so and keys leave it there */
        const int ki = src_slice_knob(&slots[S_ENGINE]);
        float k0;
        CHECK(ki >= 0, "source: no slice knob");
        k0 = slots[S_ENGINE].value[ki];
        hr_midi_in(0x90, (uint8_t)(SLICE_BASE + (k0 < 0.5f ? 1 : 0)), 100), hr_run(20);
        hr_midi_in(0x80, (uint8_t)(SLICE_BASE + (k0 < 0.5f ? 1 : 0)), 0), hr_run(5);
        CHECK(slots[S_ENGINE].value[ki] == k0, "source: a MIDI note moved the slice knob (%g, was %g)",
              slots[S_ENGINE].value[ki], k0);
        hr_key_down(4), hr_run(20), hr_key_up(4), hr_run(5);
        CHECK(src_slice_said[0] && !strcmp(status, src_slice_said), "source: a key's slice not said (%s)", status);
        hr_run(2100);
        CHECK(!src_slice_said[0] && !strncmp(status + (status[1] == '/' ? 1 : 2), "/22", 3),
              "source: the slice's line did not give way to the page's (%s)", status);
        slots[S_ENGINE].value[ki] = -1, slot_set(S_ENGINE, (unsigned)ki, -1), hr_run(5);
        CHECK(!strncmp(status, "all 3 slices", 12), "source: the slice knob's all not said (%s)", status);
        hr_key_down(4), hr_run(20), hr_key_up(4), hr_run(5);
        CHECK(slots[S_ENGINE].value[ki] == -1, "source: a key took the knob off all (%g)", slots[S_ENGINE].value[ki]);
        slots[S_ENGINE].value[ki] = k0, slot_set(S_ENGINE, (unsigned)ki, k0), hr_run(2100);
    }

    hr_press(B_OK);                         /* armed, NO before a key: nothing */
    hr_press(B_NO);
    CHECK(chop_st == 0 && src_used(0) == 3 && !strstr(status, "chop: a key"), "source: NO armed (%u, %s)", src_used(0), status);
    hr_press(B_OK);                         /* a key, NO: the chop dropped */
    hr_key_down(20), hr_run(100), hr_key_up(20), hr_run(5);
    hr_press(B_NO);
    CHECK(chop_st == 0 && src_used(0) == 3 && sl->desc->pos(sl->mem, 0) < 0, "source: NO did not drop the chop (%u)", src_used(0));
    with(B_TRACKS, B_NO);                   /* a chop called off took no BACK copy: BACK still undoes the last */
    CHECK(src_used(0) == 1, "source: after a chop called off, BACK did not undo the chop before it (%u)", src_used(0));
    with(B_TRACKS, B_NO);
    CHECK(src_used(0) == 3, "source: forward again: %u", src_used(0));
    hr_press(B_OK);                         /* OK with the last cut's key still down (keys + OK): the */
    hr_key_down(32), hr_run(50);            /* chop ends, the key not the track's */
    hr_press(B_OK);
    CHECK(chop_st == 0, "source: OK with a key down did not end the chop (%u, %s)", chop_st, status);
    hr_key_up(32), hr_run(5);
    CHECK(!tracks[focus_track].key_on_[32], "source: the chop's key reached the track");
    with(B_TRACKS, B_NO);                   /* (that chop undone: the table as before) */

    ran = ui.running;
    song = mix[X_TEMPO];                    /* the tempo row: PLAY held + REC taps, 500 ms */
    src_go(R_TEMPO);
    hr_down(B_PLAY);
    for (k = 0; k < 4; k++)
        hr_press(B_REC), hr_run(498);
    hr_up(B_PLAY), hr_run(5);
    src_table(so, q);
    CHECK(so[0].tempo >= 1195 && so[0].tempo <= 1205 && mix[X_TEMPO] == song && ui.running == ran,
          "source: taps gave src 1 %u/10 BPM, the song %g", so[0].tempo, mix[X_TEMPO]);

    {                                       /* fit: src 1 at 90, the song at 120: +4.98 st */
        static uint8_t b[MOD_STATE_MAX];
        unsigned n = src_table(so, q), mode = 0;
        so[0].tempo = 900;
        n = slices_pack(so, q, n, mode, b, sizeof b);
        sl->desc->load(sl->mem, b, n);
    }
    set_tempo(120);
    src_go(R_FIT);
    hr_press(B_OK);
    src_table(so, q);
    CHECK(so[0].tune == 498 && strstr(status, "4.98"), "source: fit gave %d cents (%s)", so[0].tune, status);
    set_tempo(song);

    {                                       /* the slice under the knobs (Task 9): zoomed round the
                                             * start while it is turned, then the whole slice */
        struct shuttle_view wv;
        for (k = 0; k < 8 && !page_has(sl, "start"); k++)
            hr_press(stage_btn[ST_VOICE]);
        CHECK(page_has(sl, "start"), "wave: no page with start");
        hr_turn(ENC_1, 2), hr_run(5);
        memset(&wv, 0, sizeof wv), wv.view = VIEW_KEYS;
        view_wave(&wv, sl);
        {
            struct mod_sample ms;
            uint32_t at = smp_shown.at, a, b;
            int want;
            CHECK(smp_shown.t == (int)t && at == smp_shown.start && host_sample(&slots[S_ENGINE], smp_shown.src, &ms),
                  "wave: the start's turn not shown (at %u, start %u)", (unsigned)at, (unsigned)smp_shown.start);
            a = at > WAVE_ZOOM ? at - WAVE_ZOOM : 0, b = at + WAVE_ZOOM > ms.frames ? ms.frames : at + WAVE_ZOOM;
            want = (int)((uint64_t)(at - a) * (SC_PIC_W - 1) / (b - a));
            CHECK(wv.view == VIEW_KIND && wv.kind == MOD_VIEW_WAVE && wv.kv.at == SC_PIC_W && wv.kv.u.wave.mark[0] == want,
                  "wave: not zoomed round the start (%d columns, mark %d, %d wanted)", wv.kv.at, wv.kv.u.wave.mark[0], want);
        }
        hr_run(700);
        memset(&wv, 0, sizeof wv), wv.view = VIEW_KEYS;
        view_wave(&wv, sl);
        CHECK(wv.kind == MOD_VIEW_WAVE && wv.kv.u.wave.mark[0] > 0 && wv.kv.u.wave.mark[0] < 40
              && wv.kv.u.wave.mark[1] > SC_PIC_W - 40 && wv.kv.u.wave.mark[1] < SC_PIC_W,
              "wave: not the whole slice after (marks %d, %d)", wv.kv.u.wave.mark[0], wv.kv.u.wave.mark[1]);
        hr_press(stage_btn[ST_VOICE]);      /* another page: none */
        memset(&wv, 0, sizeof wv), wv.view = VIEW_KEYS;
        view_wave(&wv, sl);
        CHECK(wv.view != VIEW_KIND && !wv.kind, "wave: on a page without start");
    }
    {                                       /* 20 WAVs: a turn reads the folder once or twice, a draw not at all */
        unsigned ops, j;
        char p[40];
        for (j = 0; j < 20; j++)
            snprintf(p, sizeof p, "0:/SHUTTLE/DATA/SAMPLES/F%02u.WAV", j), smp_wav(p, 1, 100, 0);
        hr_press(stage_btn[ST_VOICE]);
        for (k = 0; k < 8 && !src_page(); k++)
            hr_press(stage_btn[ST_VOICE]);
        src_go(R_SRC + 5);
        ops = smp_disk_ops;
        hr_turn(ENC_1, 1), hr_turn(ENC_1, 1);
        CHECK(smp_disk_ops - ops <= 4 && strstr(src_text[R_SRC + 5][1], "> "), "list: two turns read the folder %u times (%s)",
              smp_disk_ops - ops, src_text[R_SRC + 5][1]);
        ops = smp_disk_ops;
        for (j = 0; j < 10; j++) {
            struct shuttle_view rv;
            memset(&rv, 0, sizeof rv), src_view(&rv);
        }
        CHECK(smp_disk_ops == ops && strstr(src_text[R_SRC + 5][1], "> "), "list: ten draws read the folder %u times",
              smp_disk_ops - ops);
        src_cand = -1;
        for (j = 0; j < 20; j++)
            snprintf(p, sizeof p, "0:/SHUTTLE/DATA/SAMPLES/F%02u.WAV", j), f_unlink(p);
        while (src_page())
            hr_press(stage_btn[ST_VOICE]);
    }
    hr_press(stage_btn[ST_VOICE]);          /* round to the module's first page */
    {                                       /* the sampler swapped out: its sources go with it (BACK's */
        int id = smp[t][0].id, smp_file = sl->file;     /* copy holds them), so no Q lines, RAM freed */
        static char cfg[65536];             /* when BACK lets go; BACK brings them back */
        CHECK(id >= 0 && smp[t][0].kind == SMP_FILE, "swap: no source to swap out");
        pending = was, hr_press(B_OK), hr_run(5);
        CHECK(slots[S_ENGINE].file == was, "swap: the sampler not swapped out (%s)", status);
        cfg_text(cfg, sizeof cfg, 1, 0, ~0u, 0, 1);
        CHECK(!smp[t][0].kind && !strstr(cfg, "\nQ "), "swap: the sources stay on the track (kind %u)", smp[t][0].kind);
        CHECK(pool.s[id].name[0], "swap: the sample freed while BACK holds it");
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(slots[S_ENGINE].file == smp_file && smp[t][0].kind == SMP_FILE && smp[t][0].id == id && src_used(0) >= 1,
              "swap: BACK did not bring the sources (%u, %s)", smp[t][0].kind, status);
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(slots[S_ENGINE].file == was && !smp[t][0].kind, "swap: forward kept the sources");
        pending = was, hr_press(B_OK), hr_run(5);   /* a swap after: BACK's copy let go */
        CHECK(!pool.s[id].name[0] || pool.s[id].num != smp[t][0].num, "swap: the swapped-out sample not freed");
    }
    track_use(t), slots[S_ENGINE].file = was, slots[S_ENGINE].nvalues = 0, load_slot(S_ENGINE);
    for (k = 0; k < MOD_SOURCES; k++)
        smp_clear(t, k);
    f_unlink("0:/SHUTTLE/DATA/SAMPLES/A.WAV");
    free(hr_stick), hr_stick = 0, hr_stick_n = 0;
}

/* A sampler's sources in the song (Task 7): "Q t i F path", "Q t i P num"; loaded back with the
 * same table; a file gone stays missing with its slices and is saved back as it was; a one-track
 * load takes only its track's */
static int song_has(const char *path, const char *line)
{
    static char b[CFG_MAX + 1];
    FIL f;
    UINT n = 0;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return 0;
    f_read(&f, b, sizeof b - 1, &n), f_close(&f);
    b[n] = 0;
    return strstr(b, line) != 0;
}
static void song_sources_test(void)
{
    static uint8_t b0[MOD_STATE_MAX], b1[MOD_STATE_MAX];
    struct slot *sl;
    unsigned k, t = focus_track, t2 = (focus_track + 1) % NTRACKS, n0, n1;
    int was = slots[S_ENGINE].file, id;
    uint32_t num;
    char line[64];
    float lfo_to = mix[X_L1TO];
    mix[X_L1TO] = 0;                        /* (an LFO on the sampler's level would move the table with time) */
    hr_stick = malloc((size_t)hr_disk_n * 512), hr_stick_n = hr_disk_n;
    memcpy(hr_stick, hr_disk, (size_t)hr_disk_n * 512);
    CHECK(loops_stick(), "song sources: the stick not mounted");
    {
        DIR dd;
        FILINFO fi;
        char p[40];
        if (f_opendir(&dd, "0:/SHUTTLE/MODULES") == FR_OK) {
            while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
                snprintf(p, sizeof p, "0:/SHUTTLE/MODULES/%s", fi.fname), f_unlink(p);
            f_closedir(&dd);
        }
    }
    f_mkdir("0:/SHUTTLE"), f_mkdir("0:/SHUTTLE/DATA"), f_mkdir("0:/SHUTTLE/DATA/SAMPLES");
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/Q.WAV", 1, 20000, 0) == 20000, "song sources: the WAV not written");
    slots[S_ENGINE].file = find_file("sampler", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
    CHECK(slots[S_ENGINE].file >= 0 && load_slot(S_ENGINE) && slots[S_ENGINE].mem, "song sources: sampler not loaded");
    sl = &slots[S_ENGINE];
    id = pool_new("mix", 1, 1.0f);
    {
        static float l[3000];
        pool_append(id, 3000, l, l);
        pool.s[id].bars = 1;
    }
    num = pool.s[id].num;
    CHECK(smp_set_file(t, 0, "SAMPLES/Q.WAV") && smp_set_pool(t, 1, num), "song sources: not set");
    for (k = 0; k < 2000 && smp[t][0].loading; k++)
        hr_run(1);
    CHECK(src_used(0) == 1 && src_used(1) == 1, "song sources: no slice each (%u, %u)", src_used(0), src_used(1));
    n0 = sl->desc->save(sl->mem, b0, sizeof b0);

    CHECK(cfg_write("1:/SRC.CFG", 0), "song sources: save");
    snprintf(line, sizeof line, "Q %u 0 F SAMPLES/Q.WAV\n", t);
    CHECK(song_has("1:/SRC.CFG", line), "song sources: no \"%s\" line", "Q t 0 F");
    snprintf(line, sizeof line, "Q %u 1 P %u\n", t, (unsigned)num);
    CHECK(song_has("1:/SRC.CFG", line), "song sources: no \"%s\" line", "Q t 1 P");

    CHECK(loops_save() >= 1, "song sources: the bounce source not saved to LOOPS/");   /* (finding 6) */
    for (k = 0; k < MOD_SOURCES; k++)       /* gone, then the song again */
        smp_clear(t, k);
    pool_free(id);                          /* (as after a power cut) */
    CHECK(cfg_load("1:/SRC.CFG"), "song sources: load");
    load_all();
    for (k = 0; k < 2000 && smp[t][0].loading; k++)
        hr_run(1);
    sl = &slots[S_ENGINE];
    n1 = sl->mem ? sl->desc->save(sl->mem, b1, sizeof b1) : 0;
    CHECK(smp[t][0].kind == SMP_FILE && !smp[t][0].missing && !strcmp(smp[t][0].path, "SAMPLES/Q.WAV")
          && smp[t][1].kind == SMP_POOL && smp[t][1].num == num && !smp[t][1].missing,
          "song sources: not loaded back (%u %u %u / %u %u)", smp[t][0].kind, smp[t][0].missing, smp[t][0].loading,
          smp[t][1].kind, smp[t][1].missing);
    CHECK(n1 == n0 && !memcmp(b0, b1, n0), "song sources: the table differs after the load (%u, %u bytes)", n0, n1);

    f_unlink("0:/SHUTTLE/DATA/SAMPLES/Q.WAV");           /* the file gone: missing, its slices kept, saved back */
    CHECK(cfg_load("1:/SRC.CFG"), "song sources: load 2");
    load_all();
    for (k = 0; k < 200 && smp[t][0].loading; k++)
        hr_run(1);
    CHECK(smp[t][0].missing && smp[t][0].kind == SMP_FILE && src_used(0) == 1, "song sources: a file gone (%u, %u slices)",
          smp[t][0].missing, src_used(0));
    CHECK(cfg_write("1:/SRC2.CFG", 0), "song sources: save 2");
    snprintf(line, sizeof line, "Q %u 0 F SAMPLES/Q.WAV\n", t);
    CHECK(song_has("1:/SRC2.CFG", line), "song sources: a missing file not saved back");

    smp_clear(t, 1);                        /* one track's load: only its own */
    track_use(t2), smp_set_pool(t2, 0, num), track_use(focus_track);
    cfg_track = (int)t;
    CHECK(cfg_load("1:/SRC.CFG"), "song sources: one track load");
    cfg_track = -1;
    load_all();
    CHECK(smp[t][1].kind == SMP_POOL && smp[t][1].num == num && smp[t2][0].kind == SMP_POOL,
          "song sources: one track's load (T%u src 2: %u; T%u src 1: %u)", t + 1, smp[t][1].kind, t2 + 1, smp[t2][0].kind);

    for (k = 0; k < MOD_SOURCES; k++)
        smp_clear(t, k), smp_clear(t2, k);
    track_use(t), slots[S_ENGINE].file = was, slots[S_ENGINE].nvalues = 0, load_slot(S_ENGINE);
    if ((id = pool_by_num(num)) >= 0)
        pool_free(id);
    f_unlink("1:/SRC.CFG"), f_unlink("1:/SRC2.CFG");
    free(hr_stick), hr_stick = 0, hr_stick_n = 0;
    track_use(t), mix[X_L1TO] = lfo_to;
}

/* Instruments on the stick (Task 8): saved from a sampler with a bounce and a file source (two
 * WAVs equal to the sources, SLICES.TXT parsing to the same table); loaded on another track (the
 * same table and sources), BACK undoes it; too big: refused, the old kept; no room: said, nothing
 * written */
static int instr_run(unsigned ms)           /* the save or load going on: run till it ends */
{
    unsigned k;
    for (k = 0; k < ms && (smp_saving() || smp_loading_instr()); k++)
        hr_run(1);
    return k < ms;
}
static void instr_test(void)
{
    static uint8_t b0[MOD_STATE_MAX], b1[MOD_STATE_MAX];
    static char txt[4096];
    struct mod_source so[MOD_SOURCES];
    struct mod_slice q[SLICE_MAX];
    struct mod_sample m0, m1;
    struct slot *sl;
    unsigned k, t = focus_track, t2 = (focus_track + 1) % NTRACKS, n0, n1, mode, bad = 0;
    int was = slots[S_ENGINE].file, was2 = tracks[t2].slots_[S_ENGINE].file, id;
    FIL f;
    UINT got;
    float lfo_to[2];                        /* (an LFO an earlier test aimed at the engine: off here,
                                             * it moved the slices' level while the test ran) */
    track_use(t2), lfo_to[1] = mix[X_L1TO], mix[X_L1TO] = 0;
    track_use(t), lfo_to[0] = mix[X_L1TO], mix[X_L1TO] = 0;
    hr_stick = malloc((size_t)hr_disk_n * 512), hr_stick_n = hr_disk_n;
    memcpy(hr_stick, hr_disk, (size_t)hr_disk_n * 512);
    CHECK(loops_stick(), "instr: the stick not mounted");
    {
        DIR dd;
        FILINFO fi;
        char p[40];
        if (f_opendir(&dd, "0:/SHUTTLE/MODULES") == FR_OK) {
            while (f_readdir(&dd, &fi) == FR_OK && fi.fname[0])
                snprintf(p, sizeof p, "0:/SHUTTLE/MODULES/%s", fi.fname), f_unlink(p);
            f_closedir(&dd);
        }
    }
    f_mkdir("0:/SHUTTLE"), f_mkdir("0:/SHUTTLE/DATA"), f_mkdir("0:/SHUTTLE/DATA/SAMPLES");
    CHECK(smp_wav("0:/SHUTTLE/DATA/SAMPLES/I.WAV", 2, 15000, 0) == 15000, "instr: the WAV not written");
    slots[S_ENGINE].file = find_file("sampler", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
    CHECK(slots[S_ENGINE].file >= 0 && load_slot(S_ENGINE) && slots[S_ENGINE].mem, "instr: sampler not loaded");
    sl = &slots[S_ENGINE];
    id = pool_new("mix", 1, 1.0f);           /* a bounce: a ramp */
    {
        static float l[4000];
        for (k = 0; k < 4000; k++)
            l[k] = (float)k / 4000.0f - 0.5f;
        pool_append(id, 4000, l, l);
        pool.s[id].bars = 1;
    }
    CHECK(smp_set_pool(t, 0, pool.s[id].num) && smp_set_file(t, 1, "SAMPLES/I.WAV"), "instr: not set");
    for (k = 0; k < 2000 && smp[t][1].loading; k++)
        hr_run(1);
    n0 = sl->desc->save(sl->mem, b0, sizeof b0);

    loops_force_full = 1;                   /* no room: said, nothing written */
    CHECK(smp_save_instr(t) && instr_run(100) && strstr(status, "no room"), "instr: no room not said (%s)", status);
    loops_force_full = 0;
    CHECK(f_stat("0:/SHUTTLE/DATA/INSTR/I001", 0) != FR_OK, "instr: a folder left on no room");

    smp_disk_ops = 0;                       /* OK does no disk work but SLICES.TXT's read (finding 5) */
    CHECK(smp_save_instr(t) && smp_disk_ops == 0, "instr: the save's OK did %u disk acts", smp_disk_ops);
    for (k = 0, n1 = 0; k < 5000 && smp_saving(); k++) {
        smp_disk_ops = 0, hr_run(1);
        n1 = smp_disk_ops > n1 ? smp_disk_ops : n1;
    }
    CHECK(!smp_saving() && n1 <= 4, "instr: not saved (%s), or a pass did %u disk acts", status, n1);
    CHECK(strstr(status, "INSTR/I001"), "instr: the folder not said (%s)", status);
    CHECK(f_open(&f, "0:/SHUTTLE/DATA/INSTR/I001/SLICES.TXT", FA_READ) == FR_OK, "instr: no SLICES.TXT");
    f_read(&f, txt, sizeof txt - 1, &got), f_close(&f), txt[got] = 0;
    {
        struct mod_source ps[MOD_SOURCES];
        struct mod_slice pq[SLICE_MAX];
        unsigned pm = 9, ns = slices_unpack(b0, n0, so, q, SLICE_MAX, &mode);
        int pn = slices_parse(txt, ps, pq, SLICE_MAX, &pm);
        CHECK(pn == (int)ns && ns >= 2, "instr: SLICES.TXT %d slices of %u", pn, ns);
        {                                   /* (packed: the structs' padding is not the table) */
            static uint8_t a[MOD_STATE_MAX], c[MOD_STATE_MAX];
            unsigned na = slices_pack(ps, pq, ns, pm, a, sizeof a), nc = slices_pack(so, q, ns, mode, c, sizeof c);
            CHECK(pm == mode && na == nc && !memcmp(a, c, na), "instr: SLICES.TXT is not the table (%u, %u bytes)", na, nc);
        }
    }
    CHECK(smp[t][0].kind == SMP_FILE && !strcmp(smp[t][0].path, "INSTR/I001/S00.WAV")
          && !strcmp(smp[t][1].path, "INSTR/I001/S01.WAV"), "instr: the sources not the copies now (%s, %s)",
          smp[t][0].path, smp[t][1].path);

    track_use(t2);                          /* on another track: the same table and sources */
    slots[S_ENGINE].file = find_file("sampler", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
    CHECK(load_slot(S_ENGINE) && slots[S_ENGINE].mem, "instr: sampler not loaded on T%u", t2 + 1);
    smp_disk_ops = 0;
    CHECK(smp_load_instr(t2, "INSTR/I001") && smp_disk_ops <= 1, "instr: the load's OK did %u disk acts", smp_disk_ops);
    for (k = 0, n1 = 0; k < 5000 && smp_loading_instr(); k++) {
        smp_disk_ops = 0, hr_run(1);
        n1 = smp_disk_ops > n1 ? smp_disk_ops : n1;
    }
    CHECK(!smp_loading_instr() && n1 <= 4, "instr: not loaded (%s), or a pass did %u disk acts", status, n1);
    sl = &slots[S_ENGINE];
    n1 = sl->desc->save(sl->mem, b1, sizeof b1);
    CHECK(n1 == n0 && !memcmp(b0, b1, n0), "instr: the table differs (%u, %u bytes)", n0, n1);
    for (k = 0; k < 2; k++) {
        const struct mod_host *h1 = &hosts[t][S_ENGINE], *h2 = &hosts[t2][S_ENGINE];
        uint32_t fr;
        CHECK(h1->sample(h1->host_ctx, k, &m0) && h2->sample(h2->host_ctx, k, &m1) && m0.frames == m1.frames && m0.ch == m1.ch,
              "instr: source %u not the same (%u, %u frames)", k, (unsigned)m0.frames, (unsigned)m1.frames);
        for (fr = 0; fr < m0.frames; fr += 13) {
            const int16_t *a = m0.chunk[(fr + m0.first) / m0.per] + (fr + m0.first) % m0.per * m0.ch;
            const int16_t *b = m1.chunk[(fr + m1.first) / m1.per] + (fr + m1.first) % m1.per * m1.ch;
            float x = a[0] * m0.scale, y = b[0] * m1.scale;
            bad += x - y > 2 || y - x > 2;
        }
    }
    CHECK(!bad, "instr: %u frames differ", bad);

    smp_set_file(t2, 5, "SAMPLES/I.WAV");   /* a file loading as BACK comes (finding 3) */
    hr_run(1);
    with(B_TRACKS, B_NO);                   /* BACK: T2 as it was */
    sl = &slots[S_ENGINE];
    CHECK(smp[t2][0].kind == SMP_NONE && smp[t2][1].kind == SMP_NONE, "instr: BACK left the sources");
    for (k = 0; k < 2000 && smp_job.t >= 0; k++)
        hr_run(1);
    CHECK(smp[t2][5].kind == SMP_NONE && smp[t2][5].id < 0, "instr: the load under BACK landed on the old source 6 (kind %u, id %d)",
          smp[t2][5].kind, smp[t2][5].id);
    with(B_TRACKS, B_NO);                   /* forward: the instrument, and its source 6 loads again */
    for (k = 0; k < 2000 && smp[t2][5].loading; k++)
        hr_run(1);
    CHECK(smp[t2][0].kind == SMP_FILE && smp[t2][5].kind == SMP_FILE && smp[t2][5].id >= 0, "instr: forward did not bring it back");
    with(B_TRACKS, B_NO);
    CHECK(cfg_write("1:/IN.CFG", 0), "instr: a song saved");  /* a song load calls off a load (finding 4) */
    CHECK(smp_load_instr(t2, "INSTR/I001"), "instr: not begun (%s)", status);
    CHECK(cfg_load("1:/IN.CFG"), "instr: the song not loaded");
    load_all();
    hr_run(300);
    CHECK(!smp_loading_instr() && smp[t2][0].kind == SMP_NONE, "instr: the instrument landed after a song load");
    f_unlink("1:/IN.CFG");

    {                                       /* too big: refused, the old kept */
        int big;
        static float z[8192];
        smp_set_file(t2, 3, "SAMPLES/I.WAV");
        for (k = 0; k < 2000 && smp[t2][3].loading; k++)
            hr_run(1);
        big = pool_new("mix", 2, 1.0f);
        while (pool_bytes_free() >= 2 * POOL_CHUNK && pool_append(big, 8192, z, z) == 8192)
            ;
        smp_load_instr(t2, "INSTR/I001");
        hr_run(60);
        CHECK(!smp_loading_instr() && strstr(status, "no room"), "instr: too big not refused (%s)", status);
        CHECK(smp[t2][3].kind == SMP_FILE && !smp[t2][3].missing && smp[t2][3].id >= 0, "instr: the old source not kept");
        pool_free(big);
    }

    {                                       /* a Shuttle whose home is on the stick: its DATA/ (finding 1) */
        char w[24], keep[sizeof p_sroot];
        memcpy(keep, p_sroot, sizeof keep);
        f_mkdir("0:/RD");
        snprintf(p_sroot, sizeof p_sroot, "0:/RD");
        CHECK(smp_save_instr(t) && instr_run(5000), "instr: not saved under a stick home (%s)", status);
        CHECK(f_stat("0:/RD/INSTR/I001/SLICES.TXT", 0) == FR_OK && instr_list(0, w, sizeof w) && !strcmp(w, "I001"),
              "instr: not in the home's INSTR/");
        CHECK(!strcmp(smp[t][0].path, "INSTR/I001/S00.WAV"), "instr: the sources not the home's copies (%s)", smp[t][0].path);
        memcpy(p_sroot, keep, sizeof keep);
    }
    for (k = 0; k < MOD_SOURCES; k++)
        smp_clear(t, k), smp_clear(t2, k);
    track_use(t2), slots[S_ENGINE].file = was2, slots[S_ENGINE].nvalues = 0, load_slot(S_ENGINE);
    track_use(t), slots[S_ENGINE].file = was, slots[S_ENGINE].nvalues = 0, load_slot(S_ENGINE);
    track_use(t2), mix[X_L1TO] = lfo_to[1];
    track_use(t), mix[X_L1TO] = lfo_to[0];
    track_use(focus_track);
    pool_free(id);
    free(hr_stick), hr_stick = 0, hr_stick_n = 0;
}

int main(int argc, char **argv)
{
    static const uint8_t chord[3] = { 0, 16, 32 };  /* C E G (C3) */
    const char *name;
    float before, gap;
    unsigned i, n;

    if (argc >= 4 && !strcmp(argv[1], "--song")) {
        /* A song as a player gets it (songs/demo, a song converted from the rack): it loads, its
         * scenes are there, it sounds when played. With --missing NAME: the song names a module
         * the disk hasn't: that slot is kept empty and said so, the other tracks still play. */
        unsigned sc = 0, miss = 0, k, t;
        char said[40];
        const char *want_missing = argc == 6 && !strcmp(argv[4], "--missing") ? argv[5] : 0;
        CHECK(hr_boot(argv[2]), "song: no disk image %s", argv[2]);
        hr_run(100);
        CHECK(cfg_load(argv[3]), "song: %s not loaded (%s)", argv[3], status);
        snprintf(said, sizeof said, "%s", status);   /* what the load said, before the cost line */
        reload_all(), set_tempo(mix[X_TEMPO]), hr_run(50);     /* (as the panel's load does: main.c) */
        for (k = 0; k < NSETS; k++)
            sc += sets[k].used;
        for (t = 0; t < NTRACKS; t++)
            for (k = 0; k < NSLOTS; k++)
                if (tracks[t].slots_[k].missing[0]) {
                    miss++;
                    CHECK(want_missing && !strcmp(tracks[t].slots_[k].missing, want_missing),
                          "song: T%u names %s, not on the disk", t + 1, tracks[t].slots_[k].missing);
                }
        if (want_missing)
            CHECK(miss == 1 && strstr(said, "not on disk, kept"), "song: missing %s: %u slots, it said %s", want_missing, miss, said);
        hr_press(B_PLAY), hr_run(4000);
        if (getenv("SONG_DEBUG"))
            for (k = 0; k < 17; k++)
                printf("%2u %s\n", k, con_want[k]);
        CHECK(ui.running && hr_rms > 0.002f && hr_peak < 1.5f, "song: played 4 s: running %d, rms %.4f, peak %.3f", ui.running, hr_rms, hr_peak);
        printf("song %s: %u scenes, %u missing, rms %.4f\n", song_name, sc, miss, hr_rms);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--empty")) {
        /* A disk with Shuttle's folder but no modules (a RAM run on a fresh unit, an install that
         * stopped half-way): it says so and where they go, and runs on, never hangs. */
        CHECK(hr_boot(argv[2]), "empty: no disk image %s", argv[2]);
        hr_run(100);
        CHECK(strstr(status, "no modules") && strstr(status, "Apps page"), "empty: the status says %s", status);  /* (how to get them) */
        n = hr_blocks, hr_run(30);
        CHECK(hr_blocks >= n + 20 && hr_peak < 1e-6f, "empty: %lu blocks run, peak %g", hr_blocks - n, hr_peak);
        hr_press(B_OK), hr_turn(ENC_1, 3), hr_key_down(0), hr_run(50), hr_key_up(0), hr_run(50);
        CHECK(!sc_msg_over, "empty: the status runs off the screen (\"%s\", %d of %d px)", sc_msg_long, fb_text_width(sc_msg_long, 1), W - 8);
        printf("PASS: shuttle with no modules: says \"%s\", runs on, the panel answers\n", status);
        return 0;
    }
    CHECK(argc == 2 && hr_boot(argv[1]), "usage: shuttle_test DISK.img | --empty DISK.img");
    hr_run(100);
    CHECK(nfiles == NMODS + 3, "%u modules found, not %u (%s)", nfiles, (unsigned)NMODS + 3, status); /* + aux, loop and looper, built in */
    CHECK(slots[S_ENGINE].mem && !strcmp(slots[S_ENGINE].desc->name, "wavetable"), "no wavetable at start (the review 2026-11-27, 31)");
    {                                       /* the disk's SHUTTLE/GM.FNT unpacked by Shuttle's own loader */
        uint32_t fl;
        CHECK(gm_ram_font(&fl) && fl > 200000, "SHUTTLE/GM.FNT not unpacked at start (%s)", status);
    }
    { char w[24]; snprintf(w, sizeof w, "%s 120.0", song_short(patch_shown));
      CHECK(!strncmp(con_want[0], w, strlen(w)), "lab line 0: %s (want %s)", con_want[0], w); }
    CHECK(!ui.running && !clk.running && strstr(con_want[0], "STOP"), "a start plays by itself: %s", con_want[0]);
    /* SYNC OUT switched with the codec not answering (as on the unit, 2026-11-18): Shuttle says
     * so, and the switch back still goes through. */
    hr_sync_fail = 1, mix[X_CLK_OUT] = 2, hr_block();
    CHECK(hr_sync_out == 1 && strstr(status, "SYNC OUT: no answer from codec"), "sync out, no codec: %u, %s", hr_sync_out, status);
    hr_sync_fail = 0, mix[X_CLK_OUT] = 0, hr_block();
    CHECK(hr_sync_out == 0, "sync out: not switched back off");
    status[0] = 0;
    stage_safety();
    disable_matrix();

    /* a chord held: it sounds */
    for (i = 0; i < 3; i++)
        hr_key_down(chord[i]);
    hr_run(300);
    before = hr_rms;
    CHECK(before > 0.01f && held_sounding() == 3, "chord: rms %.4f, %u sounding", before, held_sounding());
    before = min_block_rms(1000);           /* three detuned saws beat: a swap's gap is measured
                                             * against the chord's own troughs, not one moment */

    /* U1: FX A and FX B changed while it is held: no gap, the notes still sounding */
    stage(2);
    name = choose(1);
    gap = min_block_rms(200);
    CHECK(strcmp(name, "-") && held_sounding() == 3 && gap > 0.5f * before,
          "FX A swap to %s: quietest block %.4f (before %.4f), %u sounding", name, gap, before, held_sounding());
    stage(3);
    name = choose(2);
    gap = min_block_rms(200);
    CHECK(strcmp(name, "-") && held_sounding() == 3 && gap > 0.5f * before,
          "FX B swap to %s: quietest %.4f, %u sounding", name, gap, held_sounding());
    if (0) printf("%s %s %.3f %.3f\n",
           slots[S_FX1].desc->name, slots[S_FX2].desc->name, gap, before);

    /* a full pool: the module's state finds no room, so every slot is made again from an
     * empty pool and the new one with them (images are kept apart: only the state counts) */
    n = (unsigned)slots[S_FX1].file;
    hr_pool_left = 100;
    slots[S_FX1].file = find_file("delay", MOD_EFFECT);
    swap_slot(S_FX1);
    CHECK(slots[S_FX1].mem && !strcmp(slots[S_FX1].desc->name, "delay") && hr_pool_left > 100,
          "full pool: %s, %u left, %s", slots[S_FX1].desc ? slots[S_FX1].desc->name : "-", hr_pool_left, status);
    slots[S_FX1].file = (int)n;
    swap_slot(S_FX1);

    /* U1: a new engine plays the held notes again */
    stage(1);
    for (n = 0; n < 20 && slots[S_ENGINE].mem; n++)     /* none first: the notes wait for the next engine */
        name = choose(1);
    hr_run(50);
    CHECK(!slots[S_ENGINE].mem && !held_sounding(), "VOICE none: %s", name);
    for (n = 0; n < 6; n++) {
        unsigned w;
        name = choose(1);
        if (!strncmp(status, "over:", 5)) {     /* over the budget at the track's voices: do it (the */
            hr_turn(ENC_TYPE, 1), hr_press(B_OK);   /* table of 2026-11-30 put blow and fm there) */
            name = slots[S_ENGINE].mem ? slots[S_ENGINE].desc->name : "-";
        }
        if (!strcmp(name, "aux") || !strcmp(name, "loop") || !strcmp(name, "looper")) {
            n--;                            /* (built-ins playing no notes: an input, the loops) */
            continue;
        }
        hr_run(300);
        for (w = 0; w < 20 && hr_rms <= 0.005f; w++)   /* a slow one rises (drone: no send helps now) */
            hr_run(100);
        CHECK(slots[S_ENGINE].mem && held_sounding() == (one_voice(&slots[S_ENGINE]) ? 1u : 3u) && hr_rms > 0.005f,
              "VOICE swap to %s: %u sounding, rms %.4f (%s)", name, held_sounding(), hr_rms, status);
    }
    slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);  /* (shelved: not
                                             * in the list, 2026-12-03; loaded by name, as a song does) */
    hr_run(300);
    CHECK(held_sounding() == 3, "back to polysaw: %u sounding", held_sounding());

    for (i = 0; i < 3; i++)
        hr_key_up(chord[i]);

    {   /* a time knob (the user: too fine at the short end): 1 to 20 ms in a few normal detents,
         * 300 ms to 1 s about as before (by ratio: 70 and 28) */
        static const struct mod_param att = { "attack", "ms", 1, 5000, 5, MOD_EXP };
        float v = 1;
        unsigned n = 0, m = 0;
        while (v < 20 && n < 200)
            v = knob_step(&att, v, 1, UI_NORMAL), n++;
        for (v = 300; v < 1000 && m < 200; m++)
            v = knob_step(&att, v, 1, UI_NORMAL);
        CHECK(n <= 16 && m >= 24 && m <= 30, "attack 1-20 ms: %u detents; 300-1000 ms: %u", n, m);
        CHECK(fabsf(sc_norm(&att, 1)) < 1e-6f && fabsf(sc_norm(&att, 5000) - 1) < 1e-6f, "the ring's ends");
    }
    {   /* a 2.3 module's page asks for a picture by kind (screen v2 stage 5): view() copied in; a
         * page with none, a 2.2 module (its desc cut short before page_view): the host's picture */
        static const uint8_t pv[2] = { MOD_VIEW_NONE, MOD_VIEW_RINGS };
        static struct mod_desc d;
        static struct slot ks;
        struct mod_desc *cut;
        struct shuttle_view kv;
        memset(&kv, 0, sizeof kv);
        d.abi = 0x203u, d.npages = 2, d.page_view = pv, d.view = kind_view;
        ks.desc = &d, ks.param_page = 1, ks.nvalues = 8;   /* (two pages of four) */
        CHECK(view_kind(&kv, &ks) && kv.view == VIEW_KIND && kv.kind == MOD_VIEW_RINGS && kv.kgen == 7
              && kv.kv.n == 2 && kv.kv.u.ring[0].steps == 8, "a RINGS page: not its view (%d %u %d)", kv.view, kv.kind, kv.kgen);
        ks.param_page = 0, memset(&kv, 0, sizeof kv);
        CHECK(!view_kind(&kv, &ks) && kv.view != VIEW_KIND, "a page with no kind: VIEW_KIND");
        ks.param_page = 5;
        CHECK(!view_kind(&kv, &ks), "a page past npages: read past page_view");
        cut = malloc(offsetof(struct mod_desc, page_view));   /* (2.2: page_view not there at all) */
        memcpy(cut, &d, offsetof(struct mod_desc, page_view)), cut->abi = 0x202u;
        ks.desc = cut, ks.param_page = 1;
        CHECK(!view_kind(&kv, &ks), "a 2.2 module: a kind");
        free(cut);
    }
    {   /* the modules on the kinds (screen v2 stage 5.3): euclid RINGS, lanes LANES, polysaw's env
         * page ENV, seq's grid STEPS from the host's data; no picture chosen by a module's name */
        struct slot *sm = &slots[S_MIDI], *se = &slots[S_ENGINE];
        struct shuttle_view kv;
        int was_m = sm->file, was_e = se->file;
        unsigned pg, i;
        FILE *g;
        char line[256];
        sm->file = find_file("euclid", MOD_MIDI), sm->nvalues = 0, reload_all(), hr_run(5);
        CHECK(sm->mem, "kinds: no euclid");
        for (pg = 0; pg < slot_pages(sm); pg++) {
            memset(&kv, 0, sizeof kv), sm->param_page = pg;
            CHECK(view_kind(&kv, sm) && kv.kind == MOD_VIEW_RINGS && kv.kv.n == 2, "kinds: euclid page %u not RINGS", pg);
        }
        CHECK(kv.kv.u.ring[0].steps == (unsigned)param_named(S_MIDI, "rhy steps", 0)
              && kv.kv.u.ring[0].pulses == (unsigned)param_named(S_MIDI, "rhy beats", 0)
              && kv.kv.u.ring[1].steps == (unsigned)param_named(S_MIDI, "pat steps", 0)
              && kv.kv.cap[2] && kv.kv.u.ring[0].pos == -1, "kinds: euclid's rings not its parameters");
        sm->file = find_file("lanes", MOD_MIDI), sm->nvalues = 0, reload_all(), hr_run(5);
        memset(&kv, 0, sizeof kv), sm->param_page = 0;
        CHECK(sm->mem && view_kind(&kv, sm) && kv.kind == MOD_VIEW_LANES && kv.kv.n == 5
              && kv.kv.u.ring[0].steps == (unsigned)param_named(S_MIDI, "1 steps", 0), "kinds: lanes not LANES");
        se->file = find_file("polysaw", MOD_ENGINE), se->nvalues = 0, reload_all(), hr_run(5);
        memset(&kv, 0, sizeof kv), se->param_page = 2;
        CHECK(se->mem && view_kind(&kv, se) && kv.kind == MOD_VIEW_ENV && kv.kv.n == 5 && kv.kv.u.pt[1].y == 255
              && kv.kv.at == -1, "kinds: polysaw's env page not ENV");
        memset(&kv, 0, sizeof kv), se->param_page = 0;
        CHECK(!view_kind(&kv, se), "kinds: polysaw's filter page a kind");
        sm->file = find_file("seq", MOD_MIDI), sm->nvalues = 0, reload_all(), hr_run(5);
        CHECK(sm->mem && slot_is_seq(S_MIDI), "kinds: no seq");
        sm->value[SEQ_LEN] = 32, sm->value[SEQ_STEP + 0] = 60 + 2048 + 512, sm->value[SEQ_STEP + 1] = 60 + 128;
        sm->value[SEQ_STEP + 18] = 64 + 2048;
        trk->seq_cur = 18, sm->param_page = 2;
        memset(&kv, 0, sizeof kv), view_seq(&kv, sm);
        CHECK(kv.view == VIEW_KIND && kv.kind == MOD_VIEW_STEPS && kv.kv.at == 16 && kv.kv.total == 32 && kv.kv.n == 16
              && kv.kv.cursor == 2, "kinds: seq's grid not STEPS on its second page (at %d of %u, cursor %u)",
              kv.kv.at, kv.kv.total, kv.kv.cursor);
        trk->seq_cur = 0, sm->param_page = 0;
        memset(&kv, 0, sizeof kv), view_seq(&kv, sm);
        CHECK(kv.kv.u.step[0].kind == MOD_STEP_ACCENT && kv.kv.u.step[1].kind == MOD_STEP_REST && kv.kv.cursor == 255
              && kv.kv.lit == 255, "kinds: seq's steps (%u %u, cursor %u lit %u)", kv.kv.u.step[0].kind,
              kv.kv.u.step[1].kind, kv.kv.cursor, kv.kv.lit);
        sm->file = was_m, se->file = was_e, sm->nvalues = se->nvalues = 0, reload_all(), hr_run(5);
        /* the host chooses no picture by a module's name (the plan's grep: view.h and screen.h) */
        g = popen("grep -n 'name, \"seq2\"\\|name, \"euclid\"\\|name, \"lanes\"\\|\"env\")' "
                  "app/view.h app/screen.h", "r");
        CHECK(g, "kinds: grep");
        i = 0;
        while (fgets(line, sizeof line, g))
            printf("by name: %s", line), i++;
        pclose(g);
        CHECK(!i, "kinds: %u pictures still chosen by a module's name", i);
        /* the first encoder is SELECT (D34): no "TYPE" left in what the player reads */
        g = popen("grep -n '\"[^\"]*TYPE[^\"]*\"' app/*.h app/main.c msdk/ui.h"
                  " | grep -v -E '^[^:]+:[0-9]+:[[:space:]]*(\\*|/\\*)'", "r");
        CHECK(g, "SELECT: grep");
        i = 0;
        while (fgets(line, sizeof line, g))
            printf("TYPE still: %s", line), i++;
        pclose(g);
        CHECK(!i, "SELECT: %u strings still say TYPE", i);
    }
    {   /* the band leaves out what the strip, the chain and REC's circle say (screen v2): a record
         * state alone goes, a prompt (what a press does now) stays */
        CHECK(msg_redundant("T1 DUBBING | REC: end") && msg_redundant("T2 REC off") && msg_redundant("T3 RECORDING | REC: dub")
              && msg_redundant("T1 REPLACING | REC: end") && msg_redundant("T5 RECORDING | REC: end at bar"),
              "a record state alone still shown");
        CHECK(!msg_redundant("T1 ARMED | PLAY or a key starts") && !msg_redundant("T1 DUBBING | ends at grid OK: now")
              && !msg_redundant("T1 RECORDING | ends with the bar") && !msg_redundant("hold KEEP to save")
              && !msg_redundant("T1 REC: replace") && !msg_redundant(""),
              "a prompt left out of the band");
    }
    {   /* paging (the popover went, screen v2: the page row shows the pages always): MIX again
         * pages; MIX held + TYPE pages both ways, the ends stop it (D25); UP stays the octave */
        int oct;
        unsigned pn, *ppg;
        const char *const *pnames;
        const struct slot *psp;
        if (ui.focus != S_MIX)
            hr_press(stage_btn[4]), hr_run(5);
        mix_page = 0;
        hr_press(stage_btn[4]), hr_run(5);
        ppg = pager(&pn, &pnames, &psp);
        CHECK(mix_page == 1 && ppg == &mix_page && pn == MIX_PAGES && pnames == mix_page_name,
              "MIX again: page %u; the page row isn't MIX's pages", mix_page);
        hr_down(stage_btn[4]), hr_turn(ENC_TYPE, -1), hr_up(stage_btn[4]), hr_run(5);
        CHECK(mix_page == 0 && ui.focus == S_MIX, "MIX held + TYPE back: page %u", mix_page);
        hr_down(stage_btn[4]), hr_turn(ENC_TYPE, -1), hr_up(stage_btn[4]), hr_run(5);
        CHECK(mix_page == 0, "back past the first: page %u (the ends stop it)", mix_page);
        hr_down(stage_btn[4]), hr_turn(ENC_TYPE, 1), hr_up(stage_btn[4]), hr_run(5);
        CHECK(mix_page == 1, "on: page %u", mix_page);
        hr_run(1100);
        oct = ui.octave;
        hr_press(B_UP), hr_run(5);
        CHECK(mix_page == 1 && ui.octave == oct + 1, "UP after it: page %u, octave %d", mix_page, ui.octave);
        hr_press(B_DOWN), hr_run(5);
        mix_page = 0;
        hr_press(stage_btn[4]), hr_run(5);
        hr_turn(ENC_TYPE, 1), hr_run(5);    /* TYPE: choosing */
        hr_press(B_NO), hr_run(600);    /* (calls the choice off; past the double tap) */
        mix_page = 0;
    }
    hr_run(500);
    CHECK(held_sounding() == 0, "keys up: %u still sounding", held_sounding());

    /* U2: buttons 1+2 select the MIDI FX slot; TYPE offers only MIDI effects there, and
     * loads into it (not the source) */
    {                                       /* SOURCE offers what makes notes, not what only changes them */
        char seen[200] = "";
        int first = -3;
        stage(0);
        for (n = 0; n < 24; n++) {
            hr_turn(ENC_TYPE, 1), hr_run(40);   /* (slowly: fast, five a detent) */
            if (pending == first)
                break;
            if (first == -3)
                first = pending;
            snprintf(seen + strlen(seen), sizeof seen - strlen(seen), "%s ", pending >= 0 ? files[pending].title : "-");
        }
        hr_press(B_NO);
        CHECK(strstr(seen, "euclid") && strstr(seen, "melody") && strstr(seen, "seq") && strstr(seen, "arp")
              && !strstr(seen, "scale") && !strstr(seen, "metric") && !strstr(seen, "chord"), "SOURCE list: %s", seen);
    }
    {                                       /* VOICE: the curated set only (the owner, 2026-12-03: the
                                             * shelf left out of the list; a song still loads one) */
        char seen[300] = "";
        int first = -3;
        unsigned was = ui.focus;
        ui.focus = ST_VOICE;                /* browse() itself: the panel's history untouched */
        for (n = 0; n < 30; n++) {
            browse(1);
            if (pending == first)
                break;
            if (first == -3)
                first = pending;
            snprintf(seen + strlen(seen), sizeof seen - strlen(seen), "%s%s ", pending >= 0 ? files[pending].title : "-",
                     pending >= 0 && files[pending].shelf && pending != slots[S_ENGINE].file ? "(s)" : "");
        }                                   /* (the one loaded, shelved or not, stays in its list) */
        pending = -2, status[0] = 0, ui.focus = was;
        CHECK(!strstr(seen, "(s)") && strstr(seen, "fm ") && strstr(seen, "wavetable") && strstr(seen, "- "),
              "VOICE list: %s", seen);
    }
    {                                       /* TRACKS tapped while choosing (beside OK: the owner,
                                             * 2026-12-04, hit it for OK): the choice stays, OK loads it */
        unsigned was = ui.focus;
        int before = -3;
        ui.focus = ST_VOICE, hr_run(5);
        before = slots[S_ENGINE].file;
        browse(1);                          /* (as TYPE turned) */
        {
            int lit = pending;
            CHECK(lit > -2 && lit != before, "TRACKS while choosing: nothing chosen (%d)", lit);
            hr_press(B_TRACKS), hr_run(5);
            CHECK(pending == lit && ui.face == UI_SOUND_FACE, "TRACKS while choosing: the choice dropped (%d, not %d)",
                  pending, lit);
            hr_press(B_NO), hr_run(5);  /* (not loaded: the song as it was) */
            CHECK(pending == -2 && slots[S_ENGINE].file == before, "TRACKS while choosing: NO left it (%d)", pending);
        }
        status[0] = 0, ui.focus = was, hr_run(5);
    }
    hr_down(BTN_OSCILLATOR), hr_down(BTN_ENVELOPE), hr_up(BTN_ENVELOPE), hr_up(BTN_OSCILLATOR);
    CHECK(ui.focus != ST_MFX, "1+2: free now, focus %u", ui.focus);
    hr_press(BTN_ENVELOPE);
    CHECK(ui.focus == ST_MFX && stage_slot(ui.focus) == S_MFX, "button 2: focus %u", ui.focus);
    CHECK(slots[S_ENGINE].mem && !strcmp(stage_module(ST_VOICE), slots[S_ENGINE].desc->name) && !strcmp(stage_module(ST_INSERT),
          slots[S_FX1].mem ? slots[S_FX1].desc->name : "-"), "the chain's boxes: VOICE says %s", stage_module(ST_VOICE));
    {
        char seen[200] = "";
        int first = -3;
        for (n = 0; n < 12; n++) {
            hr_turn(ENC_TYPE, 1), hr_run(40);  /* (slowly: fast, five a detent) */
            if (pending == first)
                break;
            if (first == -3)
                first = pending;
            CHECK(pending < 0 || (files[pending].kind == MOD_MIDI && files[pending].flags & MOD_F_MFX),
                  "MIDI FX offers %s", files[pending].title);
            snprintf(seen + strlen(seen), sizeof seen - strlen(seen), "%s ", pending >= 0 ? files[pending].title : "-");
        }
        CHECK(strstr(seen, "arp") && strstr(seen, "chord") && strstr(seen, "euclid") && !strstr(seen, "melody"),
              "MIDI FX list: %s", seen);

    }
    while (pending < 0 || strcmp(files[pending].title, "chord"))
        hr_turn(ENC_TYPE, 1), hr_run(40);  /* (slowly: fast, five a detent) */
    hr_run(30);                             /* the screen (and its text) a region a block */
    CHECK(files[pending].info && strstr(con_want[2], "chord"), "pending chord: info %p, lab '%s'",
          (void *)files[pending].info, con_want[6]);
    hr_press(B_OK);
    CHECK(slots[S_MFX].mem && !strcmp(slots[S_MFX].desc->name, "chord") && !slots[S_MIDI].mem,
          "chord: MFX %s, source %s", slots[S_MFX].mem ? slots[S_MFX].desc->name : "-",
          slots[S_MIDI].mem ? slots[S_MIDI].desc->name : "-");
    hr_key_down(0);                         /* one key, a chord out of the effect */
    hr_run(100);
    CHECK(held_sounding() >= 3, "chord effect: %u sounding from one key", held_sounding());
    hr_key_up(0);
    hr_run(300);
    CHECK(held_sounding() == 0, "chord effect: %u left after the key", held_sounding());
    {                                       /* euclid in MIDI FX: its rhythm over the notes held there */
        int was = slots[S_MFX].file;
        unsigned k, changes = 0, most = 0, last = 0;
        slots[S_MFX].file = find_file("euclid", MOD_MIDI), swap_slot(S_MFX);
        CHECK(slots[S_MFX].mem && !strcmp(slots[S_MFX].desc->name, "euclid"), "euclid in MIDI FX: not loaded");
        hr_key_down(0), hr_key_down(4), hr_key_down(7);
        for (k = 0; k < 40; k++) {          /* 2 s: one note at a time, up the chord, stepping */
            unsigned c = held_sounding();
            hr_run(50);
            changes += c != last, last = c, most = c > most ? c : most;
        }
        hr_key_up(0), hr_key_up(4), hr_key_up(7);
        hr_run(500);
        CHECK(most == 1 && changes >= 4 && held_sounding() == 0, "euclid in MIDI FX: at most %u sounding, %u changes, %u left",
              most, changes, held_sounding());
        slots[S_MFX].file = was, swap_slot(S_MFX);
    }

    /* MIDI out (MIX midi out, out ch, local): the keys, the source's notes (keys, with no
     * source) or the chain's (the chord effect's three), on out ch; MIDI in not echoed;
     * local off: out only; every note out ended */
    {
        unsigned mode, ons[4], k, voiced;
        for (mode = MOUT_OFF; mode <= MOUT_CHAIN; mode++) {
            unsigned sent = hr_nout;
            mix[X_MOUT] = mode, mix[X_MOUT_CH] = 3;
            hr_key_down(0);
            hr_run(100);
            hr_key_up(0);
            hr_run(300);
            for (ons[mode] = 0, k = sent; k < hr_nout; k++)
                ons[mode] += hr_out[k][0] == 0x92 && hr_out[k][2];
        }
        CHECK(ons[0] == 0 && ons[1] == 1 && ons[2] == 1 && ons[3] >= 3,
              "midi out off/keys/source/chain: %u %u %u %u notes on ch 3", ons[0], ons[1], ons[2], ons[3]);
        {
            unsigned sent = hr_nout;
            mix[X_MOUT] = MOUT_KEYS;
            hr_midi_in(0x90, 60, 100);
            hr_run(50);
            hr_midi_in(0x80, 60, 0);
            hr_run(50);
            CHECK(hr_nout == sent, "midi out keys: MIDI in echoed (%u sent)", hr_nout - sent);
        }
        mix[X_MOUT] = MOUT_CHAIN, mix[X_LOCAL] = 0;
        hr_key_down(0);
        hr_run(100);
        voiced = held_sounding();
        for (k = 0, ons[0] = 0; k < 128; k++)
            ons[0] += out_on[k];
        hr_key_up(0);
        hr_run(300);
        CHECK(voiced == 0 && ons[0] >= 3, "local off: %u sounding, %u out", voiced, ons[0]);
        for (k = 0, ons[0] = 0; k < 128; k++)
            ons[0] += out_on[k];
        CHECK(ons[0] == 0, "midi out: %u notes left on", ons[0]);
        mix[X_MOUT] = MOUT_KEYS, mix[X_MOUT_CH] = 1, mix[X_LOCAL] = 1;

        /* local remote: the keys go out and the voice stays silent; what comes back plays,
         * and is not sent again whatever midi out says, so it cannot go round */
        {
            unsigned sent, mode_;
            for (mode_ = MOUT_OFF; mode_ <= MOUT_CHAIN; mode_++) {
                mix[X_MOUT] = mode_, mix[X_MOUT_CH] = 1;
                ui_set_local(LOCAL_REMOTE);
                sent = hr_nout;
                hr_key_down(0);
                hr_run(100);
                voiced = held_sounding();
                CHECK(voiced == 0 && hr_nout == sent + 1 && hr_out[sent][0] == 0x90,
                      "remote %u: key: %u sounding, %u sent", mode_, voiced, hr_nout - sent);
                sent = hr_nout;
                hr_midi_in(0x90, 60, 100);
                hr_run(100);
                CHECK(held_sounding() >= 1 && hr_nout == sent,
                      "remote %u: back: %u sounding, %u sent again", mode_, held_sounding(), hr_nout - sent);
                hr_midi_in(0x80, 60, 0);
                hr_run(300);
                sent = hr_nout;
                hr_key_up(0);
                hr_run(100);
                CHECK(hr_nout == sent + 1 && (hr_out[sent][0] == 0x80 || (hr_out[sent][0] == 0x90 && !hr_out[sent][2])),
                      "remote %u: key off: %u sent", mode_, hr_nout - sent);
                CHECK(held_sounding() == 0, "remote %u: %u left", mode_, held_sounding());
                hr_key_down(0);                 /* a held note out ends with the setting */
                hr_run(50);
                ui_set_local(LOCAL_ON);
                for (k = 0, ons[0] = 0; k < 128; k++)
                    ons[0] += out_on[k];
                CHECK(ons[0] == 0, "remote left: %u notes on out there", ons[0]);
                hr_key_up(0);
                hr_run(100);
            }
            ui_set_local(LOCAL_ON);
            mix[X_MOUT] = MOUT_KEYS, mix[X_MOUT_CH] = 1;
        }
    }

    /* U3, with SELECT (D34): a held stage's browse is dropped by a parameter knob (which does its
     * own job) and by a button other than the keys, and the release then loads nothing; NO cancels;
     * the keys play on meanwhile */
    stage(1);
    {
        int c1 = slot_cell(&slots[S_ENGINE], 0);   /* knob 1's parameter (a page map may move it) */
        float v = slots[S_ENGINE].value[c1];
        int was = slots[S_ENGINE].file;
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1);
        CHECK(pending > -2, "SELECT held: nothing pending");
        hr_key_down(0), hr_key_up(0);
        CHECK(pending > -2, "a key dropped the browse");
        hr_turn(ENC_1, 1);
        CHECK(pending == -2 && slots[S_ENGINE].value[c1] != v, "knob 1: pending %d, value %g -> %g",
              pending, v, slots[S_ENGINE].value[c1]);
        hr_up(stage_btn[ST_VOICE]);
        CHECK(slots[S_ENGINE].file == was, "the release after knob 1 loaded");
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1);
        hr_press(B_DOWN);
        CHECK(pending == -2, "DOWN kept the browse");
        hr_up(stage_btn[ST_VOICE]), hr_press(B_UP);
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1);
        hr_press(B_NO), hr_up(stage_btn[ST_VOICE]);
        CHECK(pending == -2 && !strcmp(slots[S_ENGINE].desc->name, "polysaw") && !rec_wiping, "NO: pending %d, %s",
              pending, slots[S_ENGINE].desc->name);
    }
    {   /* SELECT (D34): a loaded stage pages; a held stage chooses, letting go loads; back to the
         * loaded one loads nothing; OK while held loads and the list stays; another stage held:
         * the focus goes there; MIX held pages, its OK a bypass */
        struct slot *e = &slots[S_ENGINE];
        int orig = e->file, was, next;
        unsigned pg = e->param_page, byp, n_bk;
        stage(1);
        e->file = find_file("fm", MOD_ENGINE), e->nvalues = 0, swap_slot(S_ENGINE), hr_run(5);  /* (in the list's middle:
                                             * polysaw, shelved, sits at its end, round to "-") */
        was = e->file, e->param_page = 0;
        hr_turn(ENC_TYPE, 1);
        CHECK(e->param_page == 1 && pending == -2 && e->file == was, "SELECT on VOICE: page %u, pending %d",
              e->param_page, pending);
        hr_turn(ENC_TYPE, -1), hr_turn(ENC_TYPE, -1);
        CHECK(e->param_page == 0, "SELECT back: page %u (the ends stop it)", e->param_page);
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1);
        next = pending;
        CHECK(next >= 0 && e->file == was, "VOICE held + SELECT: pending %d", next);
        CHECK(strstr(status, "let go") != NULL, "VOICE held + SELECT: the prompt says let go (%s)", status);
        CHECK(msg_redundant("let go: load  NO: keep") && msg_redundant("OK loads it, NO cancels") && !msg_redundant("on the shelf: let go loads it"),
              "the picker's prompt: shown in the band besides its hint line (a shelved one's word kept)");
        {                                   /* the picker as a list (screen v2 6.3): the voices, the one
                                             * looked at lit, its own licence on its row */
            struct shuttle_view rv;
            unsigned k, fits = 0;
            const char *d = 0, *nm = "";
            memset(&rv, 0, sizeof rv), rv.pending = files[next].title, picker_list(&rv);
            for (k = 0; k < nfiles; k++)
                fits += files[k].kind == slot_kind[S_ENGINE] && !(files[k].flags & MOD_F_MFX_ONLY)
                        && (!files[k].shelf || (int)k == e->file);
            if (rv.lst.row)
                nm = rv.lst.row(&rv, rv.lst.lit, &d);
            CHECK(rv.lst.rows >= 5 && rv.lst.n == fits + 1 && !strcmp(nm, files[next].title)
                  && (!files[next].desc || (d && !strcmp(d, files[next].desc->licence))),
                  "picker: %u rows of %u (%u voices), lit '%s' '%s'", rv.lst.rows, rv.lst.n, fits, nm, d ? d : "");
            nm = rv.lst.row ? rv.lst.row(&rv, 0, &d) : "";
            CHECK(!strcmp(nm, "-"), "picker: its first row the empty stage ('%s')", nm);
            for (k = 1, nm = ""; k < rv.lst.n && strcmp(nm, "aux"); k++)
                nm = rv.lst.row(&rv, k, &d);
            CHECK(!strcmp(nm, "aux") && d && !strcmp(d, "MIT"), "picker: a built-in's licence too ('%s' '%s')",
                  nm, d ? d : "");
            {                               /* the room: what the lit one takes and what is left, after
                                             * what it does (the owner, 2026-12-04: a resource seen as it's
                                             * spent); too big, said so */
                const struct mod_desc *dd = files[next].desc;
                const char *pi = pick_info(next);
                uint32_t left = hr_pool_left;
                size_t li = strlen(files[next].info);
                CHECK(dd && pi && !strncmp(pi, files[next].info, li) && strstr(pi + li, " Takes ") && strstr(pi + li, " left."),
                      "picker: the room not said after what %s does ('%s')", files[next].title, pi ? pi : "");
                hr_pool_left = 1u << 10;
                pi = pick_info(next);
                CHECK(pi && strstr(pi, "too big for the 1 KB left"), "picker: no room not said ('%s')", pi ? pi : "");
                hr_pool_left = (5u << 20) + (3u << 20) / 10;
                pi = pick_info(next);
                CHECK(pi && strstr(pi, "5.3 MB left"), "picker: MB not said as such ('%s')", pi ? pi : "");
                hr_pool_left = (12u << 20);     /* every module's words and the room in the picker's lines */
                {
                    unsigned over = 0;
                    for (k = 0; k < nfiles; k++)
                        if (files[k].desc && sc_wrap_n(pi = pick_info((int)k), W - 12, 99) > SC_PICK_LINES)
                            printf("  picker: %s's words and room run to %u lines: %s\n", files[k].title, sc_wrap_n(pi, W - 12, 99), pi), over++;
                    CHECK(!over, "picker: %u modules' words and room run past %u lines", over, SC_PICK_LINES);
                }
                hr_pool_left = left;
            }
            {                               /* its shape: soft box (the owner, 2026-12-03; the screen
                                             * test's), the lit row third as it opens */
                unsigned dn = sc_wrap_n(files[next].info, W - 12, SC_PICK_LINES);
                struct shuttle_view sv;
                CHECK(files[next].info && dn > 0, "picker: %s says nothing", files[next].title);
                pick_soft = 2;                  /* (as it opens: the turns before left it) */
                memset(&sv, 0, sizeof sv), sv.pending = files[next].title, sv.info = files[next].info;
                picker_list(&sv);
                CHECK(sv.lst.mid && sv.lst.rows == 10 - dn && sv.lst.above == 2 && sv.lst.gap == dn && sv.lst.chip_n == dn,
                      "picker: %u rows, %u above, %u room, chip over %u (%u lines)", sv.lst.rows, sv.lst.above,
                      sv.lst.gap, sv.lst.chip_n, dn);
            }
            {                               /* the shelf left out (the owner, 2026-12-03); the one loaded
                                             * (polysaw, shelved) kept, muted */
                unsigned sh = 0, mu = 0, at = 0;
                for (k = 1; k < rv.lst.n; k++) {
                    int f = pick_cand[k];
                    sh += files[f].shelf && f != e->file;
                    if (rv.lst.muted && rv.lst.muted(&rv, k))
                        mu++, at = k;
                }
                CHECK(sh == 0 && mu == 0, "picker: %u shelved listed, %u muted (row %u)", sh, mu, at);
            }
        }
        hr_up(stage_btn[ST_VOICE]), hr_run(5);
        CHECK(e->file == next && pending == -2, "letting go: %d loaded, %d wanted", e->file, next);
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(e->file == was, "BACK after the hold's load: %d", e->file);
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1), hr_run(40), hr_turn(ENC_TYPE, -1), hr_run(5);
        {                                   /* on the loaded one the list stays, the row marked, and
                                             * letting go loads nothing (the owner, 2026-12-03) */
            struct shuttle_view rv;
            const char *d, *nm;
            memset(&rv, 0, sizeof rv), rv.pending = "x", picker_list(&rv);
            nm = rv.lst.row ? rv.lst.row(&rv, rv.lst.lit, &d) : "";
            CHECK(pending == was && !strncmp(nm, "> ", 2) && strstr(status, "loaded"),
                  "back to the loaded one: pending %d (%d), row '%s', '%s'", pending, was, nm, status);
            nm = rv.lst.row(&rv, rv.lst.lit + 1, &d);
            CHECK(strncmp(nm, "> ", 2), "only the loaded row marked ('%s')", nm);
        }
        n_bk = bk_gen_n;
        hr_up(stage_btn[ST_VOICE]), hr_run(5);
        CHECK(e->file == was && pending == -2 && bk_gen_n == n_bk, "back to the loaded one, let go: %d loaded, "
              "pending %d, BACK's copy %u (%u before)", e->file, pending, bk_gen_n, n_bk);
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1), hr_press(B_NO), hr_run(5);
        CHECK(pending == -2 && !strcmp(status, "not loaded"), "NO while held: %d, '%s'", pending, status);
        hr_up(stage_btn[ST_VOICE]), hr_run(5);
        CHECK(e->file == was && !strcmp(status, "not loaded"), "let go after NO: %d, '%s'", e->file, status);
        hr_down(stage_btn[ST_VOICE]), hr_turn(ENC_TYPE, 1), hr_press(B_OK), hr_run(5);
        CHECK(e->file == next, "OK while held: %d", e->file);
        hr_turn(ENC_TYPE, 1);
        CHECK(pending >= 0 && pending != next, "the list closed after OK (%d)", pending);
        next = pending;
        hr_up(stage_btn[ST_VOICE]), hr_run(5);
        CHECK(e->file == next, "the next one on letting go: %d", e->file);
        e->file = orig, e->nvalues = 0, swap_slot(S_ENGINE), hr_run(5);    /* (shelved: loaded by name, not
                                             * in the list; its own values, as a load from the list) */
        CHECK(e->file == orig, "polysaw back: %d", e->file);
        hr_down(stage_btn[ST_SOURCE]), hr_turn(ENC_TYPE, 1);
        next = pending;
        CHECK(ui.focus == ST_SOURCE, "SOURCE held + SELECT: focus %u", ui.focus);
        hr_up(stage_btn[ST_SOURCE]), hr_run(5);
        CHECK(slots[S_MIDI].file == next, "SOURCE held: %d into SOURCE (%d)", slots[S_MIDI].file, next);
        with(B_TRACKS, B_NO), hr_run(5), stage(1);
        mix_page = 0, byp = ui.bypass;
        hr_down(stage_btn[S_MIX]), hr_turn(ENC_TYPE, 1);
        CHECK(mix_page == 1 && pending == -2, "MIX held + SELECT: page %u", mix_page);
        hr_press(B_OK), hr_up(stage_btn[S_MIX]), hr_run(5);
        CHECK(ui.bypass != byp, "MIX held + OK after SELECT: no bypass");
        hr_down(stage_btn[S_MIX]), hr_press(B_OK), hr_up(stage_btn[S_MIX]), hr_run(5);
        CHECK(ui.bypass == byp, "MIX's bypass not back");
        mix_page = 0, stage(1), e->param_page = pg;
    }
    {   /* the picker fast (the owner, 2026-12-03: cyclic lists with acceleration, to try): slowly one
         * module a detent, fast five; "-" (the empty stage) a stop the rest of the flick stays on */
        struct shuttle_view rv;
        struct slot *e = &slots[S_ENGINE];
        int was = e->file;
        unsigned k, n, at0, at1;
        stage(1), e->file = find_file("acid", MOD_ENGINE), e->nvalues = 0, swap_slot(S_ENGINE), hr_run(300);
        hr_down(stage_btn[ST_VOICE]);
        for (k = 0; k < 5; k++)
            hr_turn(ENC_TYPE, 1);
        memset(&rv, 0, sizeof rv), rv.pending = "x", picker_list(&rv), n = rv.lst.n, at0 = rv.lst.lit;
        hr_turn(ENC_TYPE, 1);               /* the sixth in 0.2 s: fast */
        memset(&rv, 0, sizeof rv), rv.pending = "x", picker_list(&rv), at1 = rv.lst.lit;
        CHECK(e->file >= 0 && n > 12 && pending >= 0 && at1 == at0 + 5, "picker fast: row %u to %u of %u", at0, at1, n);
        for (k = 0; k < 40; k++)
            hr_turn(ENC_TYPE, 1);
        CHECK(pending == -1, "picker fast: past '-' (%d)", pending);
        hr_run(300), hr_turn(ENC_TYPE, 1), hr_run(40);
        memset(&rv, 0, sizeof rv), rv.pending = "x", picker_list(&rv);
        CHECK((pending > -2 ? pending : e->file) == pick_cand[1], "picker: slowly on from '-': %d, not row 1 (%d)",
              pending, pick_cand[1]);   /* (acid: row 1 and the one loaded, so nothing pending) */
        hr_press(B_NO), hr_up(stage_btn[ST_VOICE]), hr_run(5);
        {                                   /* an empty stage shows its list at once, on "-", saying so
                                             * (the owner, 2026-12-03); a loaded one only when held */
            struct shuttle_view av;
            const char *d, *nm;
            e->file = -1, swap_slot(S_ENGINE), hr_run(5);
            memset(&av, 0, sizeof av), av.view = VIEW_EMPTY, picker_auto(&av), picker_list(&av);
            nm = av.lst.row ? av.lst.row(&av, av.lst.lit, &d) : "";
            CHECK(av.pending && av.pending_on && av.info && strstr(av.info, "no module") && !strcmp(nm, "> -"),
                  "empty VOICE: the list at once ('%s', '%s')", nm, av.info ? av.info : "");
            hr_turn(ENC_TYPE, 1), hr_run(40);
            CHECK(pending == pick_cand[1], "empty VOICE: SELECT on from '-' (%d)", pending);
            hr_press(B_NO), hr_run(5);
            e->file = find_file("acid", MOD_ENGINE), e->nvalues = 0, swap_slot(S_ENGINE), hr_run(5);
            memset(&av, 0, sizeof av), av.view = VIEW_KEYS, picker_auto(&av);
            CHECK(!av.pending, "loaded VOICE: no list until held");
        }
        e->file = find_file("polysaw", MOD_ENGINE), e->nvalues = 0, swap_slot(S_ENGINE), hr_run(300);  /* shelved */
        {                                   /* soft (the owner, 2026-12-03): the lit row starts on the
                                             * third, a detent on moves it up one (to the second), a detent
                                             * back down one (to the fourth); a fast turn goes straight there */
            static const signed char turn[] = { 1, -1, -1, -1, 1, 1, 1, -8, 8 }, want[] = { 1, 2, 3, 3, 2, 1, 1, 3, 1 };
            hr_down(stage_btn[ST_VOICE]), hr_run(40);
            CHECK(pick_soft_now() == 2, "picker soft: opens on the third row (%d above)", pick_soft_now());
            for (k = 0; k < sizeof turn; k++) {
                hr_turn(ENC_TYPE, turn[k]), hr_run(40);
                CHECK(pick_soft_now() == want[k], "picker soft: turn %u (%d): %d above, not %d", k, turn[k], pick_soft_now(), want[k]);
            }
        }
        memset(&rv, 0, sizeof rv), rv.pending = "x", picker_list(&rv);
        for (k = 1, n = 0, at0 = 0; k < rv.lst.n; k++)
            if (rv.lst.muted(&rv, k))
                n++, at0 = k;
        CHECK(e->file >= 0 && files[e->file].shelf && n == 1 && pick_cand[at0] == e->file,
              "picker: the loaded polysaw (shelved) listed, muted: %u muted", n);
        hr_press(B_NO), hr_up(stage_btn[ST_VOICE]), hr_run(5);
        e->file = was, e->nvalues = 0, swap_slot(S_ENGINE), hr_run(5);
    }
    {   /* SELECT on MIDI FX (D34): with an effect it pages, onto the empty page (the add) and back out;
         * held there, it adds one. The set's SEND A: loaded, SELECT pages; held, it chooses */
        unsigned l[NMFX], n, k;
        struct slot *x;
        hr_press(stage_btn[ST_MFX]);
        if (!mfx_list(trk, l))
            CHECK(load_named("arp"), "MFX: no arp");
        n = mfx_list(trk, l);
        for (k = 0; k < 40 && slots[stage_slot(ST_MFX)].mem; k++)
            hr_turn(ENC_TYPE, 1);
        CHECK(n < NMFX && !slots[stage_slot(ST_MFX)].mem && pending == -2, "SELECT to MFX's empty page (%u, pending %d)",
              n, pending);
        hr_turn(ENC_TYPE, -1);
        CHECK(slots[stage_slot(ST_MFX)].mem && pending == -2, "SELECT back out of MFX's empty page");
        hr_turn(ENC_TYPE, 1);
        hr_down(stage_btn[ST_MFX]), hr_turn(ENC_TYPE, 1);
        CHECK(pending >= 0, "MFX held on its empty page: nothing pending");
        hr_up(stage_btn[ST_MFX]), hr_run(5);
        CHECK(mfx_list(trk, l) == n + 1, "MFX held on its empty page: %u effects, %u before", mfx_list(trk, l), n);
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(mfx_list(trk, l) == n, "BACK: the effect added still there");
        set_go(), hr_press(stage_btn[1]), hr_run(5);
        x = &tracks[0].slots_[S_FX2];
        if (x->file >= 0) {
            hr_turn(ENC_TYPE, 1);
            CHECK(pending == -2, "SEND A loaded: SELECT chose a module (%d)", pending);
        }
        hr_down(stage_btn[1]), hr_turn(ENC_TYPE, 1);
        CHECK(pending > -2, "SEND A held + SELECT: nothing pending");
        hr_down(B_NO), hr_up(B_NO), hr_up(stage_btn[1]), hr_run(5);
        CHECK(pending == -2, "SEND A: NO left %d pending", pending);
        set_back(), stage(1);
    }

    /* states (still "scenes" here): a track's sets of values switch at once, no reload */
    {
        void *mem = slots[S_ENGINE].mem;
        float v1, v2;
        const int c2 = slot_cell(&slots[S_ENGINE], 1);    /* knob 2's parameter (a page map may move it) */
        unsigned sent = hr_nout;
        hr_turn(ENC_2, 10);
        v1 = slots[S_ENGINE].value[c2];
        scene_store(scene);                 /* kept (KEEP + its state): a tweak reaches a state only so */
        scene_steps(1);
        CHECK(scene == 1 && slots[S_ENGINE].value[c2] == v1, "scene 2 (new) is a copy: %g", slots[S_ENGINE].value[c2]);
        hr_turn(ENC_2, -20);
        v2 = slots[S_ENGINE].value[c2];
        scene_store(scene);
        scene_steps(-1);
        CHECK(scene == 0 && slots[S_ENGINE].value[c2] == v1, "scene 1 back: %g, not %g", slots[S_ENGINE].value[c2], v1);
        scene_steps(1);
        CHECK(scene == 1 && slots[S_ENGINE].value[c2] == v2, "scene 2 back: %g, not %g", slots[S_ENGINE].value[c2], v2);
        CHECK(slots[S_ENGINE].mem == mem, "a scene reloaded the engine");
        CHECK(hr_nout >= sent + 3 && hr_out[hr_nout - 1][0] == 0xB0 && hr_out[hr_nout - 1][1] == SCENE_CC
              && hr_out[hr_nout - 1][2] == 1, "scene not sent as CC 85");
        hr_midi_in(0xB0, SCENE_CC, 0);      /* from USB: scene 1, not echoed */
        sent = hr_nout;
        hr_run(10);
        CHECK(scene == 0 && slots[S_ENGINE].value[c2] == v1 && hr_nout == sent, "CC 85 0: scene %u", scene + 1);
        {                                   /* the map: by channel, the focused track left alone */
            unsigned was = tracks[1].scene_, lg = launch_grid;
            mix[X_GRID] = 0;
            hr_midi_in(0xB1, SCENE_CC, 2);
            hr_run(10);
            CHECK(tracks[1].scene_ == 2 && scene == 0 && trk == &tracks[focus_track], "CC 85 ch 2: T2 %u, T1 %u", tracks[1].scene_, scene);
            hr_midi_in(0xB1, SCENE_CC, was);
            hr_midi_in(0xB2, MUTE_CC, 127);
            hr_run(5);
            CHECK(tracks[2].muted && !tracks[0].muted, "CC 86 ch 3: T3 muted %u", tracks[2].muted);
            hr_midi_in(0xB2, MUTE_CC, 0);
            hr_run(5);
            CHECK(!tracks[2].muted, "CC 86 0: T3 still muted");
            mix[X_GRID] = 2;                /* (the clock runs: it waits for the grid) */
            hr_midi_in(0xB2, MUTE_CC, 127);
            hr_run(2);
            CHECK(ui.running ? tracks[2].mute_due && !tracks[2].muted : tracks[2].muted, "CC 86 on the grid");
            hr_midi_in(0xB2, MUTE_CC, 0);
            hr_run(2);
            CHECK(!tracks[2].mute_due, "CC 86: changed its mind");
            tracks[2].muted = 0, mix[X_GRID] = 0;
            hr_midi_in(0xB0, SET_CC, 7);    /* empty: nothing */
            hr_run(2);
            CHECK(set_due < 0 && set_on != 7, "CC 87: an empty scene ran");
            sets[3].used = 1;
            hr_midi_in(0xB0, SET_CC, 3);
            hr_run(2);
            CHECK(set_on == 3 && set_due < 0, "CC 87 3: on %d due %d", set_on, set_due);
            sets[3].used = 0, set_on = -1, mix[X_GRID] = lg;
        }
        hr_midi_in(0xB0, SCENE_CC, 127);    /* 8-127: the range split in eight */
        hr_run(10);
        CHECK(scene == NSCENES - 1, "CC 85 127: scene %u", scene + 1);
        hr_midi_in(0xB0, SCENE_CC, 1);
        hr_run(10);
        CHECK(scene == 1 && slots[S_ENGINE].value[c2] == v2, "CC 85 1: scene %u", scene + 1);

        /* glide (MIX): the change takes the time set, halfway at half of it; a knob ends it */
        {
            float mid;
            mix[X_GLIDE] = 2;            /* half a bar: a second at 120 in 4/4 */
            CHECK(glide_frames() == MOD_RATE, "glide: half a bar is %u frames (%g bpm, %u/%u)", (unsigned)glide_frames(),
                  host_time.bpm, (unsigned)host_time.meter, (unsigned)host_time.unit);
            scene_steps(-1);             /* to scene 1 over a second */
            CHECK(scene == 0 && fabsf(slots[S_ENGINE].value[c2] - v2) < 0.1f * fabsf(v1 - v2) + 1e-3f,
                  "glide: jumped at once to %g (from %g to %g)", slots[S_ENGINE].value[c2], v2, v1);
            hr_run(480);
            mid = slots[S_ENGINE].value[c2];
            CHECK(fabsf(mid - (v1 + v2) / 2) < 0.1f * fabsf(v1 - v2), "glide: %g halfway from %g to %g", mid, v2, v1);
            hr_run(600);
            CHECK(slots[S_ENGINE].value[c2] == v1 && !morph.on, "glide: ends at %g, not %g", slots[S_ENGINE].value[c2], v1);
            scene_steps(1);              /* back to 2, and a knob at once: the glide's end, then the knob */
            hr_run(100);
            CHECK(morph.on, "glide back: not gliding");
            hr_turn(ENC_1, 1);
            CHECK(!morph.on && slots[S_ENGINE].value[c2] == v2, "a knob mid-glide: %g, not %g", slots[S_ENGINE].value[c2], v2);
            hr_midi_in(0xB0, SCENE_CC, 0);  /* CC 85 glides too */
            hr_run(300);
            CHECK(morph.on && scene == 0, "CC 85: no glide");
            hr_midi_in(0xB0, SCENE_CC, 1);  /* back mid-glide: from where it was */
            hr_run(10);
            CHECK(fabsf(slots[S_ENGINE].value[c2] - v2) > 0.05f * fabsf(v1 - v2), "turned back mid-glide: jumped to %g", slots[S_ENGINE].value[c2]);
            hr_run(1100);
            CHECK(slots[S_ENGINE].value[c2] == v2 && scenes[0].v[S_ENGINE][c2] == v1, "after the turn back: %g (scene 1 keeps %g)",
                  slots[S_ENGINE].value[c2], scenes[0].v[S_ENGINE][c2]);
            mix[X_GLIDE] = 0;
        }
    }

    {                                       /* seq's steps past six digits: written whole */
        char b[24];
        cfg_val(b, sizeof b, 6297672.0f);
        CHECK(!strcmp(b, " 6297672"), "a step written as %s", b);
        cfg_val(b, sizeof b, 0.25f);
        CHECK(!strcmp(b, " 0.25"), "a value written as %s", b);
    }
    /* KEEP: P01 written (with its scenes), a second song, Program Change between them */
    {                                       /* a song without a name: KEEP gives it one and saves */
        char first[NAME_LEN], path[40], line[40];
        FIL f;
        UINT got = 0, got_n = 0;
        unsigned ran = ui.running;          /* (stopped: KEEP writes the file at once) */
        if (ran)
            play_stop(), hr_run(20);
        song_name[0] = 0;
        hr_keep(), hr_run(5);
        CHECK(song_name[0] && strchr(song_name, ' ') && !strncmp(status, "saved ", 6) && strstr(status, song_name),
              "KEEP unnamed: named and saved: %s (%s)", song_name, status);
        snprintf(first, sizeof first, "%s", song_name);
        patch_path(path, 1);
        CHECK(f_open(&f, path, FA_READ) == FR_OK && f_read(&f, line, sizeof line - 1, &got) == FR_OK, "P01 read");
        f_close(&f);
        line[got] = 0;
        CHECK(!strncmp(line, "F 2\nN ", 6) && !strncmp(line + 6, first, strlen(first)) && line[6 + strlen(first)] == '\n',
              "P01's first lines: %.20s", line);
        song_name[0] = 0, patch_scan();
        CHECK(!strcmp(song_names[1], first), "the scan: P01 is %s", song_names[1]);
        load_patch(1), hr_run(20);
        CHECK(!strcmp(song_name, first) && strstr(status, first), "loaded: %s (%s)", song_name, status);
        hr_keep(), hr_run(5);        /* named: KEEP saves, the name kept */
        CHECK(!strcmp(song_name, first) && !strncmp(status, "saved ", 6), "KEEP named: %s", status);
        {                                   /* KEEP playing: no silence, no file till the stop (the
                                             * user, 2026-11-21: the music froze on a save) */
            unsigned sil, wr;
            char want[NAME_LEN];
            static char got[REC_HALF];
            play_stop(), hr_run(20);
            snprintf(want, sizeof want, "%s", "Mellow Quartz");
            snprintf(song_name, sizeof song_name, "%s", want);
            sil = hr_silences, wr = hr_disk_writes;
            hr_keep(), hr_run(5);
            CHECK(ui.running && (keep_song == 2 || keep_take == 2) && hr_silences == sil && hr_disk_writes == wr && !strncmp(status, "saved Mellow", 12),
                  "KEEP playing: %u silences, %u writes, waits %u (%s)", hr_silences - sil, hr_disk_writes - wr, keep_song, status);
            hr_run(3000);                   /* the record, written while it plays */
            snprintf(want, sizeof want, "\nI %08X\n", (unsigned)song_id[1]);   /* (the song by its id) */
            CHECK(rec_read(got, sizeof got) > 0 && strstr(got, "N Mellow Quartz") && strstr(got, want) && hr_silences == sil,
                  "KEEP playing: the record holds the song (%u silences)", hr_silences - sil);
            patch_path(path, 1);
            f_open(&f, path, FA_READ), f_read(&f, line, sizeof line - 1, &got_n), f_close(&f);
            line[got_n] = 0;
            CHECK(!strstr(line, "Mellow"), "KEEP playing: the file written already: %.20s", line);
            play_stop(), hr_run(3000);
            f_open(&f, path, FA_READ), f_read(&f, line, sizeof line - 1, &got_n), f_close(&f);
            line[got_n] = 0;
            CHECK(!keep_song && !keep_take && strstr(line, "N Mellow Quartz") && rec_read(got, sizeof got) <= 0,
                  "stopped: the file %.20s, waits %u, the record cleared", line, keep_song);
            snprintf(song_name, sizeof song_name, "%s", first);
            hr_keep(), hr_run(5);
        }
        {                                   /* a record past flashbg's 64 blocks (a song with its
                                             * states full: 100 KB, the user): written in jobs, whole */
            static char big[100000], back[REC_HALF];
            unsigned i, n = sizeof big;
            for (i = 0; i < n; i++)
                big[i] = (char)('a' + (i * 7 + i / 300) % 26);
            CHECK(rec_queue(big, n), "a 100 KB record refused");
            for (i = 0; i < 400 && (rec_waiting || rec_busy); i++)
                hr_run(10);
            CHECK(!rec_busy && rec_read(back, sizeof back) == (int)n && !memcmp(back, big, n),
                  "a 100 KB record: busy %u, read %d", rec_busy, rec_read(back, sizeof back));
            recover_clear();
            for (i = 0; i < 100 && (rec_waiting || rec_busy); i++)
                hr_run(10);
        }
        if (ran && !ui.running)
            play_stop(), hr_run(20);
    }
    CHECK(patch_exists(1), "KEEP: no P01 (%s)", status);
    status[0] = 0;
    song_new(), hr_run(5);                  /* a second song: the set, SONG, "a new song", OK */
    CHECK(patch == 2 && !patch_exists(2) && !slots[S_FX1].mem && !set_focus, "a new song: So%02u (%s)", patch, status);
    {   /* the SONG list fast (the user, 2026-11-23: with many songs "a new song" was a long turn
         * away): a fast turn moves five songs a detent and stops on "a new song"; slow, one */
        static uint8_t was[SONG_MAX];
        static uint32_t was_ld[SONG_MAX];   /* (no stamps: the list by slot, as before the orders) */
        unsigned n, start;
        memcpy(was, song_on, sizeof was), memcpy(was_ld, song_ld, sizeof was_ld), memset(song_ld, 0, sizeof song_ld);
        for (n = 3; n <= 60; n++)
            song_on[n] = 1;
        set_go();
        if (set_stage)
            hr_press(stage_btn[0]);
        start = patch_shown;
        for (n = 0; n < 3; n++)
            hr_turn(ENC_TYPE, 1), hr_run(100);
        /* (start, unsaved, stands where "a new song" does: the list from its top, 1, 3, 4) */
        CHECK(!patch_exists(start) && patch_shown == 4 && empty_asked < 0, "song list slow: So%02u from So%02u", patch_shown, start);
        for (n = 0; n < 40; n++)            /* a flick: 40 detents a block apart */
            hr_turn(ENC_TYPE, 1);
        CHECK(empty_asked >= 0 && strstr(status, "a new song"), "song list fast: not on a new song (So%02u, %s)",
              patch_shown, status);
        hr_run(300);
        hr_turn(ENC_TYPE, 1);
        CHECK(empty_asked < 0 && patch_shown == 1, "song list: slow from a new song, So%02u", patch_shown);
        hr_run(300);
        patch_shown = 30, empty_asked = -1; /* (So30 shown) fast down: five after the first six, held there */
        for (n = 0; n < 16; n++)
            hr_turn(ENC_TYPE, -1);
        CHECK(empty_asked >= 0, "song list fast back: a new song passed (So%02u)", patch_shown);
        hr_run(300);
        hr_turn(ENC_TYPE, -1);
        CHECK(empty_asked < 0 && patch_shown == 60, "song list: from a new song down, So%02u", patch_shown);
        memcpy(song_on, was, sizeof was), memcpy(song_ld, was_ld, sizeof was_ld);
        set_back();
    }
    {   /* a new song's T2 holds only send B's delay (the set's, in its slot): no track there, its LED
         * dark, and a tap on the SET face mutes nothing (the user, 2026-11-23: the 2nd LED on as
         * though there were a track; track 2 then started muted) */
        unsigned b, lit = 0;
        for (b = 0; b < 750; b++)
            hr_run(1), lit += ui.track_leds >> 1 & 1;
        CHECK(tracks[1].slots_[S_FX2].mem && !lit, "new song: T2's LED lit %u/750 with only send B", lit);
        face(UI_SET_FACE), tap_black(1), hr_run(5);
        CHECK(!tracks[1].muted && !tracks[1].mute_due && strstr(status, "empty"), "an empty T2 muted: %s", status);
        face(UI_SOUND_FACE), hr_run(5);
    }
    if (!slots[S_ENGINE].mem)               /* (empty: a voice for what follows, as So01's) */
        slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    hr_keep(), hr_run(5);
    CHECK(patch == 2 && patch_exists(2), "KEEP on So02: patch %u (%s)", patch, status);
    hr_run(600);
    {                                       /* unsaved changes: "a new song" asks first (the user,
                                             * 2026-11-23: "the new definitely needs a confirmation") */
        unsigned was = patch;
        song_edit();
        set_go();
        if (set_stage)
            hr_press(stage_btn[0]);
        while (empty_asked < 0)
            hr_turn(ENC_TYPE, -1);
        hr_press(B_OK), hr_run(5);
        CHECK(patch == was && slots[S_ENGINE].mem && strstr(status, "unsaved") && strstr(status, "OK"),
              "new song: unsaved changes not asked (So%02u, %s)", patch, status);
        hr_press(B_NO), hr_run(5);
        CHECK(patch == was && empty_asked < 0 && slots[S_ENGINE].mem, "new song: NO did not keep the song (%s)", status);
        while (empty_asked < 0)
            hr_turn(ENC_TYPE, -1);
        hr_press(B_OK), hr_run(5), hr_press(B_OK), hr_run(5);
        if (song_due)                       /* playing on the grid: a cut to it (the review B11) */
            cut_wait(song_due, 6000);
        CHECK(patch != was && !slots[S_ENGINE].mem, "new song: OK twice did not start one (So%02u, %s)", patch, status);
        set_back();
        with(B_TRACKS, B_NO);               /* (BACK: So02 as it was, for what follows; on the grid's bar) */
        for (unsigned k = 0; k < 100 && patch != was; k++)
            hr_run(50);
        CHECK(patch == was && slots[S_ENGINE].mem, "new song: BACK did not bring So%02u back (%s)", was, status);
    }
    {                                       /* Program Change in loads no song (the user, 2026-11-27:
                                             * the songs are ids, its numbers mean nothing) */
        unsigned was = patch;
        hr_midi_in(0xC0, was == 1 ? 1 : 0, 0), hr_run(20);
        CHECK(patch == was, "PC in loaded a song: %u (was %u)", patch, was);
    }
    load_patch(1);                          /* P01 */
    hr_run(20);
    CHECK(patch == 1 && slots[S_FX1].mem && !strcmp(slots[S_FX1].desc->name, "chorus"),
          "PC 0: patch %u, FX A %s", patch, slots[S_FX1].mem ? slots[S_FX1].desc->name : "-");
    CHECK(scene == 1, "P01: scene %u", scene + 1);
    load_patch(2);
    hr_run(20);
    CHECK(patch == 2 && !slots[S_FX1].mem, "PC 1: patch %u", patch);
    {
        unsigned sent = hr_nout;
        set_go();                           /* the set, SONG: TYPE to So01 */
        while (patch_shown != 1 || empty_asked >= 0)
            hr_turn(ENC_TYPE, -1);
        hr_run(2000);                       /* nothing loads by itself: the set may be unsaved */
        CHECK(patch == 2 && patch_shown == 1 && strstr(status, "OK loads"), "SONG's TYPE loaded by itself: %u (%s)", patch, status);
        hr_press(B_NO), hr_run(50);
        CHECK(patch == 2 && patch_shown == 2, "NO didn't call it off: %u %u", patch, patch_shown);
        {                                   /* playing: OK builds So01 behind; OK again cues the cut
                                             * for the bar; NO drops the cue (the second deck) */
            unsigned bar_runs;
            CHECK(ui.running && launch_grid, "the cue test wants the clock running");
            hr_turn(ENC_TYPE, 1), hr_run(5), hr_press(B_OK), hr_run(2);   /* (the list newest first: So01 after So02) */
            CHECK(patch == 2 && !song_due && deck_bg_song() == 1, "cue: So%u, behind %u (%s)", patch, deck_bg_song(), status);
            for (bar_runs = 0; !decks[deck_bg()].ready && bar_runs < 4000; bar_runs++)
                hr_run(1);
            hr_press(B_OK), hr_run(2);
            CHECK(patch == 2 && song_due == 1, "cue: So%u, due %u", patch, song_due);
            hr_press(B_NO), hr_run(50);
            CHECK(!song_due && patch_shown == 2 && decks[deck_bg()].ready, "cue: NO left it: due %u", song_due);
            hr_turn(ENC_TYPE, 1), hr_run(5), hr_press(B_OK);
            CHECK(song_due == 1, "cue: OK on the song behind did not cue it (%s)", status);
            for (n = 0; n < NTRACKS; n++)   /* the tracks' fade, not a kept send's tail */
                tracks[n].send = tracks[n].send2 = 0;
            route(0x90, 60, 100);           /* something sounding, to hear the cut */
            {
                int32_t before = 0;
                for (bar_runs = 0; patch == 2 && bar_runs < 4000; bar_runs++) {
                    before = hr_out_block[0];
                    hr_run(1);
                }
                CHECK(before != 0 && abs(hr_out_block[2 * BLOCK_FRAMES - 2]) < abs(before) / 8 + 2,
                      "cue: no fade before the switch: %d then %d", before, hr_out_block[2 * BLOCK_FRAMES - 2]);
            }
            CHECK(patch == 1 && !song_due && bar_runs > 0, "cue: So%u after %u, due %u", patch, bar_runs, song_due);
            for (bar_runs = 0; tracks[0].relaunch_due && bar_runs < 100; bar_runs++)
                hr_run(1);
            CHECK(!tracks[0].relaunch_due && on_grid(tracks[0].pos0), "cue: from %u, not the grid", tracks[0].pos0);
            hr_turn(ENC_TYPE, 1), hr_run(5), hr_press(B_OK), hr_press(B_OK), hr_run(2);
            CHECK(cut_wait(2, 50), "cue: OK twice on the song behind: now (So%u)", patch);
            /* built while the flash is busy (an erase: no read may start): it waits, is read once
             * the flash is free, and its cut comes in on the grid */
            for (n = 0; (idx_busy || idx_dirty) && n < 4000; n++)
                hr_run(1);                  /* (the load's stamp written first: its flash job would end the fake) */
            deck_build_clear();             /* (So01 built again, from its file) */
            spiflash_inflight = 1;
            hr_turn(ENC_TYPE, 1), hr_run(5), hr_press(B_OK), hr_run(8);
            CHECK(decks[deck_bg()].building && deck_build_pct() == 0, "cue, flash busy: built %u%%", deck_build_pct());
            spiflash_inflight = 0;
            for (bar_runs = 0; !decks[deck_bg()].ready && bar_runs < 4000; bar_runs++)
                hr_run(1);
            CHECK(decks[deck_bg()].ready, "cue, flash free: not built");
            hr_press(B_OK);
            CHECK(cut_wait(1, 4000) && !song_due, "cue after the flash: So%u, due %u", patch, song_due);
            hr_turn(ENC_TYPE, 1), hr_run(5), hr_press(B_OK), hr_run(2);
            CHECK(cut_wait(2, 4000), "cue: back: So%u", patch);
        }
        hr_turn(ENC_TYPE, 1), hr_run(50), hr_press(B_OK), hr_run(2);
        cut_wait(1, 4000);
        {                                   /* no Program Change out for a song (the user, round 2) */
            unsigned e, pc = 0;
            for (e = sent; e < hr_nout; e++)
                pc += (hr_out[e][0] & 0xF0) == 0xC0;
            CHECK(patch == 1 && !pc, "SONG's TYPE: patch %u, %u Program Changes out", patch, pc);
        }
        set_back();
    }
    /* LFOs (MIX): LFO 1 aimed at VOICE's cutoff by its knob, moving it around the knob's value
     * (kept); saved with the patch; let go, the knob's value again */
    {
        unsigned t = 0, k, ci = 0;
        float lo = 1e9f, hi = -1e9f, base, ph;
        while (strcmp(slots[S_ENGINE].desc->params[ci].name, "cutoff"))
            ci++;
        {   /* the knob touched last is the first offer from none (2026-11-09) */
            static const uint8_t enc[4] = { ENC_1, ENC_2, ENC_3, ENC_4 };
            struct slot *se = &slots[S_ENGINE];
            unsigned pg, kn = 4, was_page = se->param_page;
            float was;
            for (pg = 0; pg < slot_pages(se) && kn == 4; pg++)
                for (se->param_page = pg, kn = 0; kn < 4 && slot_cell(se, kn) != (int)ci; kn++)
                    ;
            CHECK(kn < 4, "cutoff on no page");
            if (kn < 4) {
                was = se->value[ci];
                stage(1), se->param_page = pg - 1;
                hr_turn(enc[kn], 1), hr_turn(enc[kn], -1), hr_run(2);
                se->param_page = was_page, slot_set(S_ENGINE, ci, se->value[ci] = was);
                mix[X_L1TO] = 0, stage(4);
                CHECK(mix_goto(X_L1TO) == 0, "LFO 1 to not under encoder 1 (last knob)");
                hr_turn(ENC_1, 1);
                CHECK((unsigned)mix[X_L1TO] == tgt(S_ENGINE, ci), "LFO 1 to from none: %g, not the cutoff touched (%s)",
                      mix[X_L1TO], status);
                hr_turn(ENC_1, -1);         /* a detent back from the offer: none again, not the list's */
                CHECK(mix[X_L1TO] == 0, "LFO 1 to, back from the offer: %g (%s)", mix[X_L1TO], status);  /* one before (2026-11-18) */
                hr_turn(ENC_1, 1);
                CHECK((unsigned)mix[X_L1TO] == tgt(S_ENGINE, ci), "LFO 1 to, offered again: %g", mix[X_L1TO]);
                hr_run(60);                 /* the list line's status says which slot (PLAN 4.3) */
                CHECK(strstr(status, "VOICE"), "LFO line's status: %s", status);
                stage(1), se->param_page = pg - 1, hr_run(60);  /* its knob marked while the LFO is on it */
                CHECK(strstr(sc_sig[6 + kn], "|~"), "the cutoff's cell isn't marked: %s", sc_sig[6 + kn]);
                mix[X_L1TO] = 0, hr_run(60);
                CHECK(!strstr(sc_sig[6 + kn], "|~"), "the cutoff's cell still marked: %s", sc_sig[6 + kn]);
                se->param_page = was_page, stage(4);
            }
        }
        stage(4);
        CHECK(mix_goto(X_L1TO) == 0, "LFO 1 to not under encoder 1");
        for (k = 0; k < 200 && t != S_ENGINE * 32 + ci + 1; k++) {
            hr_turn(ENC_1, 1);
            t = (unsigned)mix[X_L1TO];
        }
        CHECK(t == S_ENGINE * 32 + ci + 1 && !strcmp(status, "LFO: VOICE cutoff"), "LFO 1 to: %u (%s)", t, status);
        CHECK(!strcmp(mix_label(X_L1TO, mix[X_L1TO]), "cutoff"), "LFO 1 to's label: %s", mix_label(X_L1TO, mix[X_L1TO]));
        mix[X_L1AMT] = 50, mix[X_L1RATE] = LFO_NSYNC + 13;     /* 4 Hz, half the range */
        CHECK(!strcmp(mix_label(X_L1RATE, mix[X_L1RATE]), "4Hz"), "rate label %s", mix_label(X_L1RATE, mix[X_L1RATE]));
        base = slots[S_ENGINE].value[ci];
        for (k = 0; k < 250; k++) {
            hr_run(1);
            lo = msrc[0].sent < lo ? msrc[0].sent : lo, hi = msrc[0].sent > hi ? msrc[0].sent : hi;
        }
        CHECK(slots[S_ENGINE].value[ci] == base && lo < base * 0.5f && hi > base * 1.5f,
              "LFO 1 on %s cutoff %g: %g..%g", slots[S_ENGINE].desc->name, base, lo, hi);
        hr_key_down(0);
        hr_run(100);
        CHECK(hr_rms > 0.01f, "LFO: silent");
        hr_key_up(0);
        ph = lfos[0].phase;                 /* 4 Hz: a quarter of a cycle in 62.5 ms */
        hr_run(62);
        ph = lfos[0].phase - ph;
        ph -= (float)(int)(ph + 1.0f) - 1.0f;
        CHECK(fabsf(ph - 0.25f) < 0.03f, "4 Hz: %g of a cycle in 62 ms", ph);
        hr_keep();                 /* the song it is on: no question */
        hr_run(10);
        CHECK(!strncmp(status, "saved ", 6), "LFO: SAVE: %s", status);
        mix[X_L1TO] = 0;
        hr_run(10);
        CHECK(!msrc[0].t, "LFO 1 let go: still on %u", msrc[0].t);
        mix[X_L1AMT] = 25;
        load_patch(2);                      /* P02, then P01 again: the LFO with it */
        hr_run(20);
        CHECK(patch == 2 && mix[X_L1TO] == 0, "P02: patch %u, LFO to %g", patch, mix[X_L1TO]);
        load_patch(1);
        hr_run(20);
        CHECK(mix[X_L1TO] == t && mix[X_L1AMT] == 50 && msrc[0].t == t, "P01's LFO: to %g amt %g", mix[X_L1TO], mix[X_L1AMT]);
        {                                   /* the focus on T2: T1's LFO goes on (the user, 2026-11-10: */
            float lo2 = 1e9f, hi2 = -1e9f, ph2;     /* "they should continue"); MIX shows T2's own */
            focus_track = 1, track_use(1);
            CHECK(mix[X_L1TO] == 0, "T2's LFO 1: to %g, T1's shown", mix[X_L1TO]);
            ph2 = tracks[0].lfos_[0].phase;
            for (k = 0; k < 250; k++) {
                hr_run(1);
                lo2 = fminf(lo2, tracks[0].msrc_[0].sent), hi2 = fmaxf(hi2, tracks[0].msrc_[0].sent);
            }
            CHECK(tracks[0].lfos_[0].phase != ph2 && lo2 < base * 0.5f && hi2 > base * 1.5f,
                  "T1's LFO off focus: %g..%g on cutoff %g (phase %g -> %g)", lo2, hi2, base, ph2, tracks[0].lfos_[0].phase);
            focus_track = 0, track_use(0);
            CHECK(mix[X_L1TO] == t, "T1's LFO 1 back: to %g", mix[X_L1TO]);
        }
        {   /* The slowest rates; drift. (LFO 1's second target went with D17, phase 6: its checks too.) */
            float prev = 0, jump = 0, rjump = 0;
            CHECK(!strcmp(mix_label(X_L1RATE, 0), "64 bar") && !strcmp(mix_label(X_L1RATE, LFO_NSYNC), "200 s"),
                  "slowest rates: %s, %s", mix_label(X_L1RATE, 0), mix_label(X_L1RATE, LFO_NSYNC));
            for (k = 0; k < 5 * 375; k++) { /* 4 Hz: drift glides (small steps), random jumps (four times
                                             * as long: its steps come from Shuttle's one generator, and
                                             * two in a row were small once a 49th module shifted it) */
                float v;
                mix[X_L1WAVE] = k < 375 ? 5 : 4;
                hr_run(1);
                v = logf(msrc[M_LFO1].sent);
                if (k && k != 375) {
                    float j = fabsf(v - prev);
                    if (k < 375)
                        jump = j > jump ? j : jump;
                    else
                        rjump = j > rjump ? j : rjump;
                }
                prev = v;
            }
            CHECK(jump < 0.1f && rjump > 0.3f, "drift's largest step %g (random's %g)", jump, rjump);
            mix[X_L1WAVE] = 0;
        }
        mix[X_L1TO] = 0;
    }
    /* MIX disk: to the unit only once the computer has let go; DISK from the computer too */
    {
        static const uint8_t enc[4] = { ENC_1, ENC_2, ENC_3, ENC_4 };
        unsigned dk;
        stage(4);
        hr_run(500), set_go();          /* the set, its MIX: held + TYPE back, round to its last page, disk */
        hr_press(stage_btn[4]);
        CHECK(set_focus && set_paged, "the set's MIX: no Setup (%s)", status);
        hr_run(100);                        /* (the text copy comes every few regions) */
        CHECK(strstr(con_want[12], " set"), "the lab row doesn't say the set: %s", con_want[12]);
        hr_down(stage_btn[4]), hr_turn(ENC_TYPE, -1), hr_up(stage_btn[4]);
        dk = mix_goto(X_DISK);
        CHECK(set_page == SET_PAGES - 1, "Setup: disk on page %u", set_page);
        msc.mounted = 1;
        hr_turn(enc[dk], 1);
        CHECK(mix[X_DISK] == 0 && !msc.unit && strstr(status, "eject"), "disk while mounted: %g (%s)", mix[X_DISK], status);
        msc.mounted = 0;
        hr_turn(enc[dk], 1);
        CHECK(mix[X_DISK] == 1 && msc.unit, "disk to the unit: %g %u (%s)", mix[X_DISK], msc.unit, status);
        CHECK(reload_disk_hook && reload_disk_hook(0), "DISK 0 refused");
        hr_run(2);
        CHECK(!msc.unit && mix[X_DISK] == 0, "DISK 0: %u", msc.unit);
        CHECK(reload_disk_hook(1), "DISK 1 refused");
        hr_run(2);
        CHECK(msc.unit && mix[X_DISK] == 1, "DISK 1: %u", msc.unit);
        reload_disk_hook(0);
        hr_run(2);
        hr_down(stage_btn[4]), hr_turn(ENC_TYPE, -1), hr_up(stage_btn[4]);   /* back a page (MIX has one: */
        CHECK(set_page == SET_PAGES - 1 && ui.octave == 0, "Setup: back to page %u, octave %d", set_page, ui.octave);
                                            /* its list, since the page budget); out of the set, as it was */
        hr_run(500), set_back();
        CHECK(!set_paged && !set_focus && ui.focus == 4, "Setup still open (focus %u)", ui.focus);
        hr_run(500), set_go();          /* the owner (2026-12-01): TRACKS alone leaves the set too */
        CHECK(set_focus, "the set: not in");
        hr_run(500), hr_press(B_TRACKS), hr_run(5);
        CHECK(!set_focus && ui.focus == 4 && ui.face == UI_SOUND_FACE, "a TRACKS tap: still in the set (%d, focus %u, face %u, %s)",
              set_focus, ui.focus, ui.face, status);
        hr_run(500);
        /* Setup over a module's stage: the setting changes and acts, the module is left alone
         * (Setup's knobs once set the MIX value but sent it on to the voice's module instead) */
        {
            float was[32];
            unsigned n = slots[S_ENGINE].nvalues < 32 ? slots[S_ENGINE].nvalues : 32;
            stage(1);                       /* VOICE */
            memcpy(was, slots[S_ENGINE].value, n * sizeof was[0]);
            hr_run(500), set_go(), hr_press(stage_btn[4]);    /* the set's MIX, from VOICE */
            CHECK(set_paged && ui.focus == 2, "Setup over VOICE: open %d focus %u", set_paged, ui.focus);
            dk = mix_goto(X_DISK);
            hr_turn(enc[dk], 1);
            CHECK(mix[X_DISK] == 1 && msc.unit, "Setup over VOICE: disk %g, unit %u (%s)", mix[X_DISK], msc.unit, status);
            CHECK(!memcmp(was, slots[S_ENGINE].value, n * sizeof was[0]), "Setup over VOICE: the voice's values moved");
            hr_turn(enc[dk], -1);
            CHECK(mix[X_DISK] == 0 && !msc.unit, "Setup over VOICE: disk back %g, unit %u", mix[X_DISK], msc.unit);
            dk = mix_goto(X_USB);
            hr_turn(enc[dk], 1);
            CHECK(mix[X_USB] == 1 && settings_due, "Setup over VOICE: usb %g, due %u", mix[X_USB], settings_due);
            hr_turn(enc[dk], -1);
            hr_run(500), set_back();
            CHECK(!set_paged && ui.focus == 2, "Setup over VOICE still open");
            stage(4);
        }
    }
    /* song format 2 (docs/ux/PLAN.md D9, the one clean break): a song starts "F 2"; a file
     * without it is an old song, refused before anything changes, and said so */
    {
        static const char f1[] = "M 80 4 120 0 100 100 100 100\n1 polysaw 1 50 777 20 2 5 300 60 300 60\n";
        static char t[CFG_MAX];
        FIL f;
        UINT w;
        unsigned was = patch, n;
        int eng = slots[S_ENGINE].file;
        n = cfg_text(t, sizeof t, 1, 0, ~0u, 0, 1);
        CHECK(n > 4 && !strncmp(t, "F 2\n", 4), "format 2: a song's text starts %.8s", t);
        CHECK(f_open(&f, "1:/SHUTTLE/DATA/PATCH/P08.CFG", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, f1, sizeof f1 - 1, &w) == FR_OK
              && f_close(&f) == FR_OK, "P08: not written");
        status[0] = 0;
        CHECK(!cfg_load("1:/SHUTTLE/DATA/PATCH/P08.CFG") && patch == was && slots[S_ENGINE].file == eng && strstr(status, "old song"),
              "format 2: an old song read (patch %u, engine %d, '%s')", patch, slots[S_ENGINE].file, status);
        f_unlink("1:/SHUTTLE/DATA/PATCH/P08.CFG");
    }
    /* a patch from before its engine gained parameters (polysaw's spread): its values kept,
     * the new ones at their defaults */
    {
        static const char old[] = "F 2\nM 80 4 120 0 100 100 100 100\n1 polysaw 1 50 777 20 2 5 300 60 300 60\n";
        FIL f;
        UINT w;
        char p9[40];
        patch_path(p9, 9);                  /* (slot 9's file, by its id) */
        CHECK(f_open(&f, p9, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, old, sizeof old - 1, &w) == FR_OK
              && f_close(&f) == FR_OK, "slot 9: not written");
        load_patch(9);
        CHECK(patch == 9 && slots[S_ENGINE].nvalues == slots[S_ENGINE].desc->nparams && slots[S_ENGINE].value[2] == 777
              && slots[S_ENGINE].value[0] == 1 && slots[S_ENGINE].value[slots[S_ENGINE].nvalues - 1] == slots[S_ENGINE].desc->params[slots[S_ENGINE].nvalues - 1].def,
              "older patch: patch %u, %u values, cutoff %g", patch, slots[S_ENGINE].nvalues, slots[S_ENGINE].value[2]);
    }
    /* expression from USB: pitch bend (MIX bend range) to polysaw; the wheel and aftertouch
     * aimed at its cutoff (summed); poly aftertouch: the most of the held notes */
    {
        unsigned ci = 0;
        float f0, f1, base, w;
        while (strcmp(slots[S_ENGINE].desc->params[ci].name, "cutoff"))
            ci++;
        slots[S_ENGINE].value[ci] = 500, slot_set(S_ENGINE, ci, 500);
        hr_midi_in(0x90, 57, 100);          /* A3 */
        hr_run(100);
        f0 = out_hz(500);
        CHECK(fabsf(f0 - 220) < 6, "A3 at %g Hz", f0);
        hr_midi_in(0xE0, 0x7F, 0x7F);       /* bend up: 2 semitones */
        hr_run(20);
        f1 = out_hz(500);
        CHECK(fabsf(f1 - 246.9f) < 6, "bend +2: %g Hz", f1);
        mix[X_BEND] = 12, bend_send();
        hr_run(20);
        f1 = out_hz(500);
        CHECK(fabsf(f1 - 440) < 8, "bend +12: %g Hz", f1);
        hr_midi_in(0xE0, 0, 0x40);          /* the middle */
        hr_run(20);
        f1 = out_hz(500);
        CHECK(fabsf(f1 - 220) < 6, "bend back: %g Hz", f1);
        mix[X_BEND] = 2;
        base = slots[S_ENGINE].value[ci];
        mix[X_WHL_TO] = mix[X_PRS_TO] = S_ENGINE * 32 + ci + 1;
        mix[X_WHL_AMT] = mix[X_PRS_AMT] = 50;
        hr_midi_in(0xB0, 1, 127);           /* the wheel up: half the range (by ratio) */
        hr_run(10);
        w = msrc[M_WHEEL].sent;
        CHECK(fabsf(w / base - powf(16000.0f / 40.0f, 0.5f)) < 0.01f * w / base, "wheel: cutoff %g from %g", w, base);
        hr_midi_in(0xA0, 57, 127);          /* poly aftertouch on the note: summed with the wheel */
        hr_run(10);
        CHECK(fabsf(msrc[M_WHEEL].sent - 16000) < 1, "wheel + press: %g", msrc[M_WHEEL].sent);
        hr_midi_in(0x80, 57, 0);            /* its note ends: its pressure too */
        hr_run(10);
        CHECK(fabsf(msrc[M_WHEEL].sent - w) < 1, "press after note off: %g, not %g", msrc[M_WHEEL].sent, w);
        hr_midi_in(0xB0, 121, 0);           /* reset all controllers: the knob's value */
        hr_run(10);
        CHECK(msrc[M_WHEEL].sent == base, "after reset: %g, not %g", msrc[M_WHEEL].sent, base);
        mix[X_WHL_TO] = mix[X_PRS_TO] = 0;
        hr_run(10);
        CHECK(!msrc[M_WHEEL].t && !msrc[M_PRESS].t, "wheel and press let go");
    }
    /* per note (abi 6 expr): poly aftertouch on one of two notes makes that one louder; a
     * hard release velocity ends a note sooner than a soft one */
    {
        float a0, e0, a1, e1, soft, hard;
        hr_midi_in(0x90, 57, 100), hr_midi_in(0x90, 64, 100);  /* A3, E4 */
        hr_run(300);
        a0 = out_at(220, 300), e0 = out_at(329.6f, 300);
        hr_midi_in(0xA0, 57, 127);
        hr_run(20);
        a1 = out_at(220, 300), e1 = out_at(329.6f, 300);
        CHECK(a1 > 1.3f * a0 && fabsf(e1 - e0) < 0.1f * e0, "poly pressure on A3: A3 %g -> %g, E4 %g -> %g", a0, a1, e0, e1);
        hr_midi_in(0x80, 57, 0), hr_midi_in(0x80, 64, 0);
        hr_run(1500);
        hr_midi_in(0x90, 57, 100);
        hr_run(300);
        hr_midi_in(0x80, 57, 1);            /* soft */
        hr_run(150);
        soft = out_at(220, 50);
        hr_run(1500);
        hr_midi_in(0x90, 57, 100);
        hr_run(300);
        hr_midi_in(0x80, 57, 127);          /* hard */
        hr_run(150);
        hard = out_at(220, 50);
        CHECK(hard < 0.5f * soft, "release velocity: 150 ms after, hard %g, soft %g", hard, soft);
        hr_run(1500);
    }
    /* MPE: a member channel's bend, sent before its note-on, bends that note only (MIX mpe
     * bend 48); depth joins Z then Y; MIX midi in on one channel ignores the others */
    {
        float a, b, c;
        mix[X_MIDI] = MIDI_MPE;
        hr_midi_in(0xE1, 0x00, 0x50);       /* channel 2: +12 semitones of 48 */
        hr_midi_in(0x91, 57, 100);          /* A3, so it sounds A4 */
        hr_midi_in(0x92, 64, 100);          /* channel 3: E4, unbent */
        hr_run(300);
        a = out_at(440, 300), b = out_at(220, 300), c = out_at(329.6f, 300);
        CHECK(a > 5 * b && c > 0.3f * a, "MPE bend: 440 %g, 220 %g, 329.6 %g", a, b, c);
        hr_midi_in(0xD1, 127, 0);           /* Z full */
        hr_run(10);
        CHECK(press_key[57] == 127 && press_key[64] == 0, "MPE Z: %u %u", press_key[57], press_key[64]);
        mix[X_MPE_Y] = 1;                   /* depth: Z full is half way, Y the rest */
        hr_midi_in(0xD1, 127, 0);
        hr_run(10);
        CHECK(press_key[57] == 64, "depth, Z only: %u", press_key[57]);
        hr_midi_in(0xB1, 74, 127);
        hr_run(10);
        CHECK(press_key[57] == 127, "depth, Z and Y: %u", press_key[57]);
        hr_midi_in(0x81, 57, 0), hr_midi_in(0x82, 64, 0);
        hr_run(10);
        CHECK(mpe[1].note < 0 && mpe[2].note < 0 && !sounding[57] && !sounding[64], "MPE note offs");
        mix[X_MPE_Y] = 0, mix[X_MIDI] = 5;   /* channel 5 only */
        hr_midi_in(0x90, 60, 100);
        hr_run(10);
        CHECK(!sounding[60], "midi in ch 5: channel 1 played");
        hr_midi_in(0x94, 60, 100);
        hr_run(10);
        CHECK(sounding[60], "midi in ch 5: its note not played");
        hr_midi_in(0x84, 60, 0);
        mix[X_MIDI] = 0;
        hr_midi_in(0xE0, 0, 0x40);
        hr_run(1500);
    }
    {                                       /* a polyphonic engine: no more notes than MIX voices */
        static const uint8_t n[6] = { 60, 62, 64, 65, 67, 69 };
        unsigned k;
        CHECK(slots[S_ENGINE].mem && !(slots[S_ENGINE].desc->flags & MOD_F_MONO), "voice limit: no poly engine");
        mix[X_VOICES] = 3;
        for (k = 0; k < 4; k++)
            hr_midi_in(0x90, n[k], 100), hr_run(5);
        CHECK(held_sounding() == 3 && !sounding[60] && sounding[65], "voice limit 3: %u sounding, 60 %u",
              held_sounding(), sounding[60]);
        hr_midi_in(0x80, 62, 0), hr_run(5);     /* one off: the next takes its place, none stolen */
        hr_midi_in(0x90, 67, 100), hr_run(5);
        CHECK(held_sounding() == 3 && sounding[64] && sounding[65] && sounding[67], "voice limit after an off");
        hr_midi_in(0x90, 64, 100), hr_run(5);   /* the same note again: no steal */
        CHECK(held_sounding() == 3 && sounding[65], "voice limit: a repeated note stole");
        hr_midi_in(0x90, 69, 100), hr_run(5);   /* the oldest (65) gives way */
        CHECK(held_sounding() == 3 && !sounding[65] && sounding[69], "voice limit: oldest not stolen");
        hr_midi_in(0xB0, 123, 0), hr_run(5);
        CHECK(!held_sounding(), "CC 123: %u still sounding", held_sounding());
        mix[X_VOICES] = 4;
    }
    {                                       /* track 2: its own engine, played, summed with track 1 */
        hr_midi_in(0xB0, 123, 0), hr_run(1500);
        track_use(1);
        slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE);
        load_all();
        CHECK(trk == &tracks[0] && tracks[1].slots_[S_ENGINE].mem && tracks[0].slots_[S_ENGINE].mem,
              "track 2: not loaded, or track 1 lost its engine");
        track_use(1), route(0x90, 69, 100), track_use(0);
        hr_run(300);
        CHECK(tracks[1].sounding_[69] && !tracks[0].sounding_[69] && hr_rms > 0.005f, "track 2 note: rms %.4f", hr_rms);
        {                                   /* its pan: hard left, nothing right; its level 0: silence */
            unsigned k;
            float rpk = 0;
            tracks[1].pan = -100, hr_run(20);
            for (k = 0; k < BLOCK_FRAMES; k++)
                rpk = fmaxf(rpk, fabsf((float)hr_out_block[2 * k + 1]));
            CHECK(rpk == 0 && hr_rms > 0.002f, "track 2 panned left: right %g, rms %.4f", rpk, hr_rms);
            tracks[1].pan = 0, tracks[1].level = 0, hr_run(20);
            CHECK(hr_rms < 1e-6f, "track 2 at level 0: rms %.5f", hr_rms);
            tracks[1].level = 100;
        }
        hr_midi_in(0x90, 60, 100), hr_run(50);  /* USB MIDI: the focused track (1) */
        CHECK(tracks[0].sounding_[60] && !tracks[1].sounding_[60], "USB note on the wrong track");
        hr_midi_in(0x91, 62, 100), hr_run(50);  /* channel 2: track 2's */
        CHECK(tracks[1].sounding_[62] && !tracks[0].sounding_[62], "channel 2 not on track 2");
        hr_midi_in(0x81, 62, 0), hr_midi_in(0x92, 64, 100), hr_run(50);  /* 3: track 3 is empty: track 1 */
        CHECK(tracks[0].sounding_[64] && !tracks[1].sounding_[64], "channel 3 (an empty track's) not on track 1");
        hr_midi_in(0x82, 64, 0), hr_midi_in(0x80, 60, 0);
        hr_run(1500);
        {                                   /* T2's MIDI in the MPE zone: every channel its, track 1 focused;
                                             * a member's bend that note's; saved with the song */
            track_use(1), mix[X_INCH] = MIDI_MPE, track_use(0);
            CHECK(track_ch(1) == MIDI_MPE && track_ch(0) == 1 && tracks[1].midi_ch == MIDI_MPE, "in ch MPE: %u %u",
                  track_ch(1), track_ch(0));
            hr_midi_in(0xE2, 0x00, 0x50);   /* channel 3: +0.25 of the range, before its note */
            hr_midi_in(0x92, 57, 100), hr_midi_in(0x90, 64, 100), hr_run(50);
            CHECK(tracks[1].sounding_[57] && tracks[1].sounding_[64] && !tracks[0].sounding_[57]
                  && !tracks[0].sounding_[64], "MPE track: channels 1 and 3 not both on track 2");
            CHECK(mpe[2].note == 57 && fabsf(mpe[2].x - 0.25f) < 0.01f, "MPE track: member 3 %d %g", mpe[2].note, mpe[2].x);
            hr_midi_in(0x82, 57, 0), hr_midi_in(0x80, 64, 0), hr_run(50);
            CHECK(!tracks[1].sounding_[57] && !tracks[1].sounding_[64] && mpe[2].note < 0, "MPE track: note offs");
            CHECK(cfg_write("1:/MPE.CFG", 0), "MPE track: save");
            track_use(1), mix[X_INCH] = 2, track_use(0);
            CHECK(cfg_load("1:/MPE.CFG") && track_ch(1) == MIDI_MPE, "MPE track: loaded as %u", track_ch(1));
            track_use(1), mix[X_INCH] = 2, track_use(0);
            hr_midi_in(0x91, 62, 100), hr_run(50);
            CHECK(tracks[1].sounding_[62], "in ch 2 again: channel 2 not on track 2");
            hr_midi_in(0x81, 62, 0), hr_run(1500);
        }
        play_stop(), hr_run(100);  /* the clock runs from boot: pause */
        CHECK(!ui.running, "transport not paused");
        hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS);   /* TRACKS + black 2: muted at once */
        CHECK(tracks[1].muted && tracks[1].sounding_[69], "track 2 not muted (or its note ended)");
        hr_midi_in(0x91, 72, 100), hr_run(20);
        CHECK(!tracks[1].sounding_[72], "a muted track took a new note");
        track_use(1), route(0x80, 69, 0), track_use(0);     /* the note on before the mute: its off passes */
        CHECK(!tracks[1].sounding_[69], "a muted track's note did not end");
        hr_run(3000), hr_run(20);           /* its tail rings out, then nothing */
        CHECK(hr_rms < 1e-6f, "track 2 muted, tail over: rms %.5f", hr_rms);
        hr_midi_in(0x81, 72, 0);            /* an off for a note that never played: nothing happens */
        {                                   /* MIDI out, as the voice: nothing hangs, nothing new */
            float mo = mix[X_MOUT];
            unsigned sent;
            track_use(1), mix[X_MOUT] = MOUT_CHAIN;
            sent = hr_nout, tracks[1].muted = 0, route(0x90, 74, 90), tracks[1].muted = 1;
            CHECK(hr_nout == sent + 1, "chain: the note did not go out");
            route(0x90, 76, 90);
            CHECK(hr_nout == sent + 1, "chain: a muted track sent a note");
            route(0x80, 76, 0);
            CHECK(hr_nout == sent + 1, "chain: an off for a note never sent");
            route(0x80, 74, 0);
            CHECK(hr_nout == sent + 2, "chain: the note hangs on the synth");
            mix[X_MOUT] = mo, track_use(0);
        }
        {                                   /* MIDI out is the track's: its mode, channel, notes */
            unsigned sent = hr_nout, on;
            float mo[2] = { mix[X_MOUT], mix[X_MOUT_CH] }, m1[2];
            track_use(1), m1[0] = mix[X_MOUT], m1[1] = mix[X_MOUT_CH], mix[X_MOUT] = MOUT_CHAIN, mix[X_MOUT_CH] = 7;
            track_use(0), mix[X_MOUT] = MOUT_OFF, mix[X_MOUT_CH] = 4;
            tracks[1].muted = 0, track_use(1), route(0x90, 74, 90);
            track_use(0), route(0x90, 75, 90);
            CHECK(hr_nout == sent + 1 && hr_out[sent][0] == 0x96 && hr_out[sent][1] == 74,
                  "per track: %u sent, %02x", hr_nout - sent, hr_nout > sent ? hr_out[sent][0] : 0);
            CHECK(mix[X_MOUT] == MOUT_OFF && mix[X_MOUT_CH] == 4 && !out_on[74], "T1 took T2's midi out");
            on = tracks[1].out_on_[74];
            CHECK(on, "T2's note isn't T2's");
            mix[X_MOUT] = MOUT_KEYS;        /* a change on T1 leaves T2's note on */
            out_off();
            CHECK(tracks[1].out_on_[74], "T1's off ended T2's note");
            out_all_off();                  /* a patch: every track's, on its own channel */
            CHECK(!tracks[1].out_on_[74] && hr_out[hr_nout - 1][0] == 0x86 && trk == &tracks[0],
                  "all off: %02x", hr_out[hr_nout - 1][0]);
            track_use(1), route(0x80, 74, 0), tracks[1].muted = 1, mix[X_MOUT] = m1[0], mix[X_MOUT_CH] = m1[1];
            track_use(0), mix[X_MOUT] = mo[0], mix[X_MOUT_CH] = mo[1];
        }
        hr_run(500);                        /* past the double tap */
        hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS);
        hr_run(20);
        CHECK(!tracks[1].muted, "track 2 not back");
        track_use(1), route(0x90, 69, 100), track_use(0), hr_run(50);
        CHECK(hr_rms > 0.002f, "track 2 back: rms %.4f", hr_rms);
        {                                   /* hold's chord sounds on through a mute */
            unsigned k = 20, n, on = 128, ran = ui.running;
            hr_run(500);
            if (!ran)
                play_stop(), hr_run(50);
            matrix_load(S_MIDI, "hold"), hr_key_down(k), hr_key_up(k), hr_run(20);
            for (n = 0; n < 128; n++)
                if (sounding[n])
                    on = n;
            CHECK(on < 128 && hold_has(on), "hold: no note");
            tmute(0, 1), hr_run(20);
            tmute(0, 0), hr_run(20);
            CHECK(sounding[on] && hold_has(on), "unmute: hold's chord did not come back");
            matrix_load(S_MFX, "scale"), hr_run(20);   /* a new MIDI FX gets what hold has sounding */
            CHECK(held_sounding() == 1, "a new MIDI FX dropped hold's chord (%u)", held_sounding());
            matrix_load(S_MFX, 0), hr_run(20);
            CHECK(held_sounding() == 1, "a MIDI FX gone dropped hold's chord (%u)", held_sounding());
            matrix_load(S_MIDI, 0), hr_run(20);
            CHECK(held_sounding() == 0, "hold gone, its chord sounds on (%u)", held_sounding());
            if (!ran)
                play_stop(), hr_run(50);
        }
        {                                   /* a generator: counts through the mute, on the grid */
            unsigned b, heard = 0;
            track_use(1);
            slots[S_MIDI].file = find_file("arp", MOD_MIDI);
            CHECK(slots[S_MIDI].file >= 0 && load_slot(S_MIDI), "arp: not loaded");
            midi_input(0x90, 60, 100);
            track_use(0);
            play_stop(), hr_run(500);
            CHECK(ui.running, "arp: not playing");
            tracks[1].mute_due = 1;
            for (b = 0; b < 3000 && tracks[1].mute_due; b++)
                hr_block();
            CHECK(tracks[1].muted, "arp: no mute");
            for (b = 0; b < 400; b++) {     /* after the bar's note ends, no note: */
                hr_block();
                if (b > 120 && tracks[1].sounding_[60])
                    heard = 1;
            }
            CHECK(!heard, "arp: a muted track played");
            tracks[1].mute_due = 1;
            for (b = 0; b < 3000 && tracks[1].mute_due; b++)
                hr_block();
            hr_block(), hr_block();
            CHECK(!tracks[1].muted && tracks[1].sounding_[60], "arp: the bar's note missed on the way back");
            track_use(1), midi_input(0x80, 60, 0), slots[S_MIDI].file = -1, load_slot(S_MIDI), track_use(0);
            play_stop(), hr_run(500);
            CHECK(!ui.running, "arp: not paused");
        }
        {                                   /* playing: a mute waits for the bar */
            unsigned b;
            play_stop();       /* the transport plays */
            hr_run(500);                    /* past the double tap above */
            CHECK(ui.running, "transport did not start");
            hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS);
            CHECK(tracks[1].mute_due && !tracks[1].muted, "playing: the mute did not wait");
            for (b = 0; b < 3000 && tracks[1].mute_due; b++)
                hr_block();
            CHECK(tracks[1].muted && host_time.pos % (CLOCK_PPQN * 4) < 2, "mute landed at tick %u", (unsigned)host_time.pos);
            hr_down(B_TRACKS), tap_black(1), tap_black(1), hr_up(B_TRACKS);
            CHECK(!tracks[1].muted && !tracks[1].mute_due, "a double tap: not back at once");
            hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS), hr_press(B_OK);
            CHECK(tracks[1].muted && !tracks[1].mute_due, "OK: the waiting mute not fired");
            hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS);
            for (b = 0; b < 3000 && tracks[1].mute_due; b++)
                hr_block();                 /* (landed: unmuted, at a bar line) */
            hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS);
            hr_run(450);                    /* past the double tap, before the next bar: a slow second */
            hr_down(B_TRACKS), tap_black(1), hr_up(B_TRACKS);    /* tap does nothing (D8) */
            CHECK(tracks[1].mute_due && !tracks[1].muted, "a slow second tap called the mute off");
            tracks[1].mute_due = 0, tracks[1].muted = 0;
            play_stop();       /* paused */
            hr_run(100);
        }
        {                                   /* states and the set's scenes (stopped: at once) */
            unsigned kw[22], kb[15], k;     /* white and black keys' ids; the scope is the blacks: */
            int w;                          /* 1-5 tracks, 6-10 states, 11-15 scenes */
            for (k = 0; k < 40; k++)
                if (ui_key_semitone(k, &w) >= 0 && w >= 0 && w < 22)
                    kw[w] = k;
            for (k = 0; k < 15; k++)
                kb[k] = 8 * (k % 5) + 5 + k / 5;
            tmute(1, 1);
            hr_down(B_TRACKS), hr_down(B_KEEP), hr_run(20);
            CHECK(strstr(status, "KEEP: bounce 1-5"), "KEEP held: no hint (%s)", status);
            hr_key_down(kb[10]), hr_key_up(kb[10]);
            hr_up(B_KEEP), hr_up(B_TRACKS);   /* MENU + SAVE + black 11: scene 1 stored */
            CHECK(sets[0].used && sets[0].mute[1] && !sets[0].mute[0] && sets[0].state[0] == tracks[0].scene_,
                  "scene 1 not stored");
            tracks[1].muted = 0;
            hr_down(B_TRACKS), hr_key_down(kb[6]), hr_key_up(kb[6]), hr_up(B_TRACKS);  /* black 7: state 2 */
            CHECK(tracks[0].scene_ == 1 && tracks[0].deviated, "T1 state 2 not recalled (%u)", tracks[0].scene_);
            hr_down(B_TRACKS), hr_key_down(kb[10]), hr_key_up(kb[10]), hr_up(B_TRACKS);  /* scene 1 again */
            CHECK(tracks[0].scene_ == sets[0].state[0] && tracks[1].muted && !tracks[0].deviated,
                  "scene 1 not recalled over the track's own state");
            {   /* an empty track: a scene makes it no state and sends nothing for it (review 2026-11-22) */
                unsigned e, u0 = 0, u1 = 0, s;
                for (e = 0; e < NTRACKS && !track_empty(e); e++) {}
                CHECK(e < NTRACKS, "scenes: no empty track to try");
                if (e < NTRACKS) {
                    sets[0].state[e] = 5;
                    for (s = 0; s < NSCENES; s++) u0 += tracks[e].scenes_[s].used;
                    tracks[0].deviated = 1;
                    hr_down(B_TRACKS), hr_key_down(kb[10]), hr_key_up(kb[10]), hr_up(B_TRACKS);
                    for (s = 0; s < NSCENES; s++) u1 += tracks[e].scenes_[s].used;
                    CHECK(u1 == u0 && tracks[e].scene_ != 5, "scenes: empty T%u got a state (%u -> %u, on %u)",
                          e + 1, u0, u1, tracks[e].scene_);
                    sets[0].state[e] = 0;
                }
            }
            CHECK(cfg_write("1:/SET.CFG", 0), "scenes: save");
            memset(sets, 0, sizeof sets);
            CHECK(cfg_load("1:/SET.CFG") && sets[0].used && sets[0].mute[1] && !sets[1].used, "scenes: not loaded");
            load_all();
            {   /* one track's load keeps the scene lit; no scene lit is saved as none (review 2026-11-22) */
                sets[1] = sets[0], set_on = 0;
                CHECK(cfg_write("1:/SET.CFG", 0), "scenes: save 2");
                set_on = 1, cfg_track = 0;
                CHECK(cfg_load("1:/SET.CFG"), "scenes: one track load");
                cfg_track = -1;
                load_all();
                CHECK(set_on == 1, "scenes: one track's load lit the song's scene (%d)", set_on);
                for (unsigned t = 0; t < NTRACKS; t++)  /* the tracks as scene 1 has them: matched, were it not told */
                    sets[0].state[t] = (uint8_t)tracks[t].scene_;
                set_on = -1;
                CHECK(cfg_write("1:/SET.CFG", 0), "scenes: save 3");
                CHECK(cfg_load("1:/SET.CFG"), "scenes: load 3");
                load_all();
                CHECK(set_on == -1, "scenes: none lit came back as %d", set_on);
                sets[1].used = 0, set_on = -1;
            }
            f_unlink("1:/SET.CFG");
            tracks[1].muted = 0;
            hr_down(B_TRACKS), hr_key_down(kb[0]), hr_key_down(kb[1]), hr_key_up(kb[1]), hr_key_up(kb[0]);
            hr_up(B_TRACKS);                /* two tracks' black keys together: both mute, no group */
            CHECK(!key_group && tracks[0].muted && tracks[1].muted, "two tracks: group %x, mutes %u %u",
                  key_group, tracks[0].muted, tracks[1].muted);
            tracks[0].muted = tracks[1].muted = 0, tracks[0].live_mute = tracks[0].scene_mute = tracks[1].live_mute = tracks[1].scene_mute = 0;
            hr_run(500);
            hr_down(B_TRACKS), hr_down(stage_btn[0]), hr_press(stage_btn[1]), hr_up(stage_btn[0]);
            hr_up(B_TRACKS);                /* hold button 1, tap button 2: the keys play both */
            CHECK(key_group == 3 && !tracks[0].muted && !tracks[1].muted, "key group %x", key_group);
            pick(0), hr_run(50);  /* a focus lets the group go (the focused one: only that) */
            CHECK(!key_group && !set_focus && focus_track == 0 && strstr(status, "follow the focus"),
                  "a focus: group %x, the set %d, says %s", key_group, set_focus, status);
            hr_run(500);
            hr_down(B_TRACKS), hr_down(stage_btn[0]), hr_press(stage_btn[1]), hr_up(stage_btn[0]);
            hr_up(B_TRACKS);
            CHECK(key_group == 3 && !set_focus, "key group again %x", key_group);
            hr_key_down(kw[2]), hr_run(50);
            k = UI_LOWEST + 4;
            CHECK(tracks[0].sounding_[k] && tracks[1].sounding_[k], "key group: not on both tracks");
            hr_key_up(kw[2]), hr_run(50);
            CHECK(!tracks[0].keys_vel_[k] && !tracks[1].keys_vel_[k], "key group: a key stuck");
            ui.octave = 1;                  /* each track its own octave */
            pick(1);
            CHECK(focus_track == 1 && !key_group && ui.octave == 0, "T2: octave %d, group %x", ui.octave, key_group);
            pick(0);
            CHECK(focus_track == 0 && ui.octave == 1, "T1: its octave back (%d)", ui.octave);
            hr_run(500), pick(0);   /* the focused track's button: only its name (B1; a pause: not half select) */
            CHECK(!set_focus && focus_track == 0 && status[0] == 'T' && status[1] == '1', "the focused one: %d '%s'", set_focus, status);
            set_go();         /* TRACKS + OK: the set, on SONG page 1 */
            CHECK(set_focus && set_stage == 0 && set_paged && focus_track == 0, "the set: %d %u %d", set_focus, set_stage, set_paged);
            /* PLAN 2.6 and 4.1: SONG's page 1 is tempo, key, scale, grid; the set's MIX's, the master level */
            CHECK(mix_cell(0) == X_TEMPO && mix_cell(1) == X_KEY && mix_cell(2) == X_MODE && mix_cell(3) == X_GRID,
                  "SONG page 1: %d %d %d %d", mix_cell(0), mix_cell(1), mix_cell(2), mix_cell(3));
            {                               /* SONG: the name, two words on encoders 3 and 4 of "feel & name"
                                             * (PLAN 2.6 had 1 and 2; the page budget, 2026-11-18) */
                char was[NAME_LEN], w[NAME_LEN];
                unsigned dirty = song_dirty, side, i, j, far = SONG_MAX - 1;
                snprintf(was, sizeof was, "%s", song_name);
                snprintf(song_name, sizeof song_name, "Faded Wire"), name_base_take();
                hr_press(stage_btn[0]), hr_run(5);
                CHECK(!strcmp(set_page_name[set_page], "feel & name") && mix_cell(0) == X_SWING && mix_cell(1) == X_GLIDE
                      && mix_cell(2) == X_NAME1 && mix_cell(3) == X_NAME2,
                      "SONG's name page: %s, %d %d %d %d", set_page_name[set_page], mix_cell(0), mix_cell(1), mix_cell(2), mix_cell(3));
                mixv_values();              /* their cells named and ranged (the table held 4 of 6: 8740415) */
                CHECK(!strcmp(mixv_params[X_NAME1].name, "word 1") && !strcmp(mixv_params[X_NAME2].name, "word 2")
                      && mixv_params[X_NAME2].max == NAME_SHOWN - 1,
                      "the name's cells: '%s' '%s' max %g", mixv_params[X_NAME1].name, mixv_params[X_NAME2].name, mixv_params[X_NAME2].max);
                /* ten words a side (the spec, 2026-11-25): the song's own first, none twice, all of the lists */
                CHECK(!strcmp(name_offered(0, 0), "Faded") && !strcmp(name_offered(1, 0), "Wire"),
                      "the name's own words not first: %s %s", name_offered(0, 0), name_offered(1, 0));
                for (side = 0; side < 2; side++)
                    for (i = 0; i < NAME_SHOWN; i++) {
                        unsigned in = 0;
                        for (j = 0; j < NAME_WORDS; j++)
                            in |= !strcmp(name_words[side][j], name_offered(side, i));
                        for (j = 0; j < i; j++)
                            CHECK(strcmp(name_offered(side, i), name_offered(side, j)), "a word offered twice: %s", name_offered(side, i));
                        CHECK(in, "a word offered not of the list: %s", name_offered(side, i));
                    }
                CHECK(!song_on[far], "the name test wants slot %u free", far);
                hr_turn(ENC_3, 1), hr_turn(ENC_4, 2), hr_run(5);
                snprintf(w, sizeof w, "%s %s", name_offered(0, 1), name_offered(1, 2));
                CHECK(!strcmp(song_name, w) && song_dirty, "the name by encoders: '%s', not '%s' (dirty %u)", song_name, w, song_dirty);
                CHECK(!strcmp(mix_label(X_NAME1, 1), name_offered(0, 1)), "the name's word shown: %s", mix_label(X_NAME1, 1));
                CHECK(!strcmp(name_offered(0, 0), "Faded"), "the own word moved with the knob: %s", name_offered(0, 0));
                /* another song's pair is passed over: word 1 on from 1 would make slot far's name */
                snprintf(song_names[far], NAME_LEN, "%s %s", name_offered(0, 2), name_offered(1, 2)), song_on[far] = 1;
                hr_turn(ENC_3, 1), hr_run(5);
                snprintf(w, sizeof w, "%s %s", name_offered(0, 3), name_offered(1, 2));
                CHECK(!strcmp(song_name, w), "a taken name not passed: '%s', not '%s' (%s taken)", song_name, w, song_names[far]);
                song_on[far] = 0, song_names[far][0] = 0;
                name_base_gen = ~0u;
                snprintf(song_name, sizeof song_name, "%s", was), song_dirty = dirty;
                hr_press(stage_btn[0]), hr_run(5);
                CHECK(!strcmp(set_page_name[set_page], "song"), "SONG's pages round: %s", set_page_name[set_page]);
            }
            hr_run(500), pick(0);
            CHECK(!set_focus && !set_paged && focus_track == 0, "back from the set: %d %d", set_focus, set_paged);
            ui.octave = 0;
            /* the set and the latched SET face, one at a time (the user, 2026-11-20: in from the SET face
             * the tabs named the set's stages while the buttons muted) */
            face(UI_SET_FACE);
            set_go();
            CHECK(set_focus && ui.face == UI_SOUND_FACE, "the set from the SET face: set %d face %u", set_focus, ui.face);
            hr_press(stage_btn[1]), hr_run(5);
            CHECK(set_stage == 1 && !tracks[1].muted && !tracks[1].mute_due, "SEND A's button in the set: stage %u, T2 kept", set_stage);
            hr_press(B_TRACKS), hr_run(5);
            CHECK(!set_focus && ui.face == UI_SOUND_FACE && strstr(status, "out of the set"), "TRACKS tapped once in the set: not out (%d %u %s)",
                  set_focus, ui.face, status);   /* (the owner, 2026-12-01: TRACKS alone leaves the set) */
            hr_press(B_TRACKS), hr_run(5);
            CHECK(!set_focus && ui.face == UI_SET_FACE, "TRACKS twice in the set: the SET face, the set left (%d %u)", set_focus, ui.face);
            face(UI_SOUND_FACE);
            {                               /* each track its own voice limit, saved */
                float was = mix[X_VOICES];
                mix[X_VOICES] = 2;
                pick(1);
                CHECK(mix[X_VOICES] == tracks[1].vlim, "T2's voices %g", mix[X_VOICES]);
                mix[X_VOICES] = 6;
                pick(0);
                CHECK(mix[X_VOICES] == 2 && tracks[1].vlim == 6, "T1's voices %g, T2's %g", mix[X_VOICES], tracks[1].vlim);
                CHECK(cfg_write("1:/VL.CFG", 0) && cfg_load("1:/VL.CFG"), "voices: save, load");
                load_all();
                CHECK(mix[X_VOICES] == 2 && tracks[1].vlim == 6, "voices loaded: %g, %g", mix[X_VOICES], tracks[1].vlim);
                f_unlink("1:/VL.CFG");
                mix[X_VOICES] = was;
                tracks[1].vlim = was;       /* (the estimate below: both at one limit) */
            }
            {                               /* the SET face latched: the scene keys (TRACKS held), OK fires */
                unsigned was = patch, g = launch_grid;
                int due = set_due;
                mix[X_GRID] = 0;
                sets[1].used = 1, sets[3].used = 1, set_on = 1;
                memcpy(sets[1].state, sets[0].state, sizeof sets[1].state);
                memcpy(sets[3].state, sets[0].state, sizeof sets[3].state);
                memcpy(sets[1].mute, sets[0].mute, sizeof sets[1].mute);
                memcpy(sets[3].mute, sets[0].mute, sizeof sets[3].mute);
                hr_run(500);
                face(UI_SET_FACE), hr_run(20);
                CHECK(ui_tscope() && ui.face == UI_SET_FACE, "not the SET face");
                {                           /* latched, the black keys are the grid, as with TRACKS held (A4) */
                    unsigned held = held_sounding();
                    hr_key_down(kb[13]), hr_run(20);
                    CHECK(held_sounding() == held, "SET latched: black 14 a note");
                    hr_key_up(kb[13]), hr_run(500);
                    CHECK(set_on == 3, "SET latched: black 14 not scene 4 (scene %d)", set_on);
                }
                with_key(B_TRACKS, 13), hr_run(500);
                CHECK(patch == was && patch_shown == was && set_on == 3, "TRACKS + black 14: patch %u/%u, scene %d", patch, patch_shown, set_on);
                with(B_TRACKS, B_UP), hr_run(20);
                CHECK(ui.transpose == 1, "TRACKS + UP: transpose %d", ui.transpose);
                with(B_TRACKS, B_DOWN), hr_run(500);
                mix[X_GRID] = g;
                play_stop(), hr_run(500);   /* playing */
                CHECK(ui.running, "not playing");
                with_key(B_TRACKS, 11), hr_run(20);    /* on the grid: OK fires it, and the panic drops it */
                CHECK(set_due == 1 && patch_shown == was, "black 12: not waiting (%d)", set_due);
                hr_press(B_OK), hr_run(20);
                CHECK(set_due < 0 && set_on == 1, "OK: the scene not fired (%d %d)", set_due, set_on);
                hr_run(500);
                with_key(B_TRACKS, 13), hr_press(B_OK), hr_run(20);
                CHECK(set_on == 3 && set_due < 0, "TRACKS + black 14, OK: %d %d", set_on, set_due);
                hr_run(500);
                with_key(B_TRACKS, 11), hr_run(20);
                CHECK(set_due == 1, "not waiting again");
                {                           /* a panic in a queue: nothing stays waiting */
                    unsigned t;
                    tracks[2].mute_due = 1, with(B_NO, B_OK), hr_run(20);
                    for (t = 0; t < NTRACKS; t++)
                        CHECK(!tracks[t].mute_due && tracks[t].state_due < 0 && set_due < 0, "panic: T%u still waits", t + 1);
                    CHECK(strstr(status, "notes off") && !strstr(status, "at the grid"), "panic: it says %s", status);
                }
                hr_run(500);                /* NO: what waits is called off, the face stays */
                with_key(B_TRACKS, 11), hr_run(20);
                CHECK(set_due == 1 && strstr(status, "NO: off"), "black 12 again: due %d, says %s", set_due, status);
                hr_press(B_NO), hr_run(20);
                CHECK(set_due < 0 && ui_tscope() && !strncmp(status, "called off", 10), "NO: due %d, face %d, says %s",
                      set_due, ui_tscope(), status);
                hr_run(500);
                play_stop(), hr_run(500);   /* stopped */
                face(UI_SOUND_FACE), hr_run(500);
                CHECK(!ui_tscope(), "still the SET face");
                sets[1].used = sets[3].used = 0, set_on = -1, set_due = due;
            }
            {                               /* the set's key: lands on the grid, and only there */
                unsigned g = launch_grid, n = 0;
                unsigned ran = clk.running;
                clock_start(1);
                mix[X_GRID] = 2, hr_run(5);
                if (host_time.pos % grid_ticks() > grid_ticks() - 8)
                    hr_run(800);
                mix[X_KEY] = 9, mix[X_MODE] = 4, hr_run(1);
                CHECK(host_time.key_root == 0 && host_time.key_mode == 0, "the key before the bar: %d %d", host_time.key_root, host_time.key_mode);
                for (; n < 20000 && host_time.key_root == 0; n++)
                    hr_run(1);
                CHECK(host_time.key_root == 9 && host_time.key_mode == 3 && host_time.pos % grid_ticks() < 2,
                      "the key landed at tick %u of the bar", host_time.pos % grid_ticks());
                CHECK(!strcmp(status, "key A Aeol"), "the key's message: %s", status);
                CHECK(track_time[0].key_root == 9, "a track's modules see the key");
                mix[X_GRID] = 0;
                mix[X_KEY] = 0, mix[X_MODE] = 1, hr_run(2);
                CHECK(host_time.key_root == 0 && host_time.key_mode == 0, "the grid at now: the key at once");
                mix[X_KEY] = 2, clock_pause(), hr_run(2);
                CHECK(host_time.key_root == 2, "stopped: the key at once");
                mix[X_KEY] = 0, hr_run(2);
                if (ran)
                    clock_start(1);
                mix[X_GRID] = g, status[0] = 0;
            }
            {                               /* the estimate: two polysaws at the limit, and room */
                unsigned lim = (unsigned)(mix[X_VOICES] + 0.5f), e = cost_estimate(NTRACKS);
                CHECK(e == 2 * cost_engine(tracks[0].slots_[S_ENGINE].desc, lim) && e > 0,
                      "estimate %u (polysaw at %u: %u)", e, lim, cost_engine(tracks[0].slots_[S_ENGINE].desc, lim));
                {                           /* macro by its model, not one figure for 24 */
                    static const struct mod_desc md = { .name = "macro", .flags = MOD_F_MONO };
                    struct slot ms;
                    memset(&ms, 0, sizeof ms);
                    ms.desc = &md, ms.value[0] = 12;
                    CHECK(cost_slot(&ms, 4) == 379, "macro model 12 at 4: %u", cost_slot(&ms, 4));
                    ms.value[0] = 15;
                    CHECK(cost_slot(&ms, 4) == 174, "macro model 15 at 4: %u", cost_slot(&ms, 4));
                    CHECK(cost_slot(&ms, 2) == 2 + 172 / 2, "macro model 15 at 2: %u", cost_slot(&ms, 2));
                }
                CHECK(cost_engine(tracks[0].slots_[S_ENGINE].desc, 3) == (43 + 78) / 2, "polysaw at 3 notes");   /* COSTS.CFG 2026-11-30, the sched patch */
                mix[X_VOICES] = lim + 1, hr_run(30);
                CHECK(strstr(status, "%/voice room "), "no room shown: %s", status);
                mix[X_VOICES] = lim, hr_run(30);
            }
            {                               /* the estimate sharpened by what's seen at the limit */
                unsigned lim = (unsigned)(mix[X_VOICES] + 0.5f), t0 = cost_table(0, 1), pn = poly_n;
                poly_n = (uint8_t)(lim - 1), tcyc[0] = (uint32_t)((uint64_t)BLOCK_CYCLES * (t0 + 200) / 1000);
                cost_learn(0);
                CHECK(cost_track(0, 1) == t0, "seen below the limit counted: %u", cost_track(0, 1));
                poly_n = (uint8_t)lim, cost_learn(0);
                CHECK(cost_track(0, 1) >= t0 + 195 && cost_track(0, 1) <= t0 + 205, "more than the table: %u, table %u",
                      cost_track(0, 1), t0);
                tcyc[0] = (uint32_t)((uint64_t)BLOCK_CYCLES * t0 / 2000);
                tracks[0].seen = 0, cost_learn(0);
                CHECK(cost_track(0, 1) == t0, "less than the table, at once: %u", cost_track(0, 1));
                tracks[0].seen_n = COST_TRUST - 1, tracks[0].seen = 0, cost_learn(0);
                CHECK(cost_track(0, 1) >= t0 / 2 * 5 / 4 - 5 && cost_track(0, 1) < t0, "less, after a while: %u, table %u",
                      cost_track(0, 1), t0);
                {
                    float was = tracks[0].seen;
                    tcyc[0] = 0, cost_learn(0);
                    CHECK(tracks[0].seen < was && tracks[0].seen > was * 0.999f, "a peak decays slowly");
                }
                mix[X_VOICES] = lim + 1;
                CHECK(cost_track(0, 1) == cost_table(0, 1), "a new limit kept the old measure");
                cost_learn(0);
                CHECK(tracks[0].seen_n == 0, "a new limit: seen again");
                mix[X_VOICES] = lim, poly_n = pn, tracks[0].seen = 0, tracks[0].seen_n = 0;
                CHECK(cost_estimate(NTRACKS) == 2 * t0, "estimate back on the table");
            }
            {                               /* relaunch: SET, track 2 held + PLAY, its timeline from 0 on the bar */
                unsigned b;
                play_stop(), hr_run(400);     /* playing */
                CHECK(ui.running && host_time.pos > 0, "relaunch: not playing");
                face(UI_SOUND_FACE);        /* (TRACKS held borrows the SET face) */
                hr_down(B_TRACKS), hr_down(stage_btn[1]), hr_press(B_PLAY), hr_up(stage_btn[1]), hr_up(B_TRACKS);
                CHECK(tracks[1].relaunch_due && clk.source == CLK_INT, "relaunch: not waiting (or the clock changed)");
                for (b = 0; b < 3000 && tracks[1].relaunch_due; b++)
                    hr_block();
                CHECK(!tracks[1].relaunch_due && tracks[1].pos0 && tracks[1].pos0 % (CLOCK_PPQN * 4) == 0
                      && track_time[1].pos < CLOCK_PPQN && track_time[0].pos == host_time.pos,
                      "relaunch: pos0 %u, T2 at %u, T1 at %u", (unsigned)tracks[1].pos0,
                      (unsigned)track_time[1].pos, (unsigned)track_time[0].pos);
                play_stop(), hr_run(100);     /* paused */
            }
            {                               /* aux on track 3: AUX IN through the tone */
                unsigned j;
                float on, cut;
                track_use(2);
                slots[S_ENGINE].file = find_file("aux", MOD_ENGINE);
                CHECK(slots[S_ENGINE].file >= 0 && load_slot(S_ENGINE) && slots[S_ENGINE].mem, "aux: not loaded");
                track_use(0);
                tracks[0].muted = tracks[1].muted = 1, hr_run(20);
                for (j = 0; j < BLOCK_FRAMES; j++)  /* a constant: all in the low band */
                    hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0);
                hr_run(50), on = hr_rms;
                track_use(2), slots[S_ENGINE].value[1] = -15, slot_set(S_ENGINE, 1, -15), track_use(0);
                hr_run(50), cut = hr_rms;
                CHECK(on > 0.05f && cut < on * 0.3f, "aux: rms %.4f, low cut to %.4f", on, cut);
                memset(hr_in_block, 0, sizeof hr_in_block);
                track_use(2), slots[S_ENGINE].file = -1, load_slot(S_ENGINE), track_use(0);
                tracks[0].muted = tracks[1].muted = 0, tracks[0].live_mute = tracks[0].scene_mute = tracks[1].live_mute = tracks[1].scene_mute = 0;
            }
            {                               /* the looper (docs/ux/LOOPER_SEQ.md) on track 3, on the record
                                             * seam (phase 7): REC goes round record, play, overdub, play;
                                             * KEEP + REC keeps the last bars; BACK the last layer */
                unsigned j, fr, nb;
                float rec_rms, play_rms, dub_rms;
                struct looper_state *lp;
                char lp_box[8];
                track_use(2);
                slots[S_ENGINE].file = find_file("looper", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;   /* (as TYPE: not aux's values) */
                CHECK(slots[S_ENGINE].file >= 0 && load_slot(S_ENGINE) && slots[S_ENGINE].mem
                      && slots[S_ENGINE].desc == &looper_desc, "looper: not loaded");
                lp = slots[S_ENGINE].mem;
                track_use(0);
                tracks[0].muted = tracks[1].muted = 1, hr_run(20);
                CHECK(!clk.running, "looper: the clock should be stopped here");
                for (j = 0; j < BLOCK_FRAMES; j++)  /* a sine a block (750 Hz) */
                    hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                track_use(2), rec_here(), track_use(0);
                CHECK(lp->st == LP_REC, "looper: REC records (stopped: at once) %u", lp->st);
                hr_run(500), rec_rms = hr_rms;  /* half a second, heard as it comes in */
                tracks[2].changed = 0;
                track_use(2), rec_here(), track_use(0);
                hr_run(2);
                CHECK(tracks[2].changed, "looper: a take ended by REC did not mark T3 changed");
                fr = lp->id >= 0 ? pool.s[lp->id].frames : 0;
                CHECK(lp->st == LP_DUB && fr > 23000 && fr < 25000 && !pool.s[lp->id].bars
                      && tracks[2].slots_[S_ENGINE].value[0] == (float)(pool.s[lp->id].num + 1) && song_dirty
                      && strstr(status, "DUB") && strstr(status, "REC: play"),
                      "looper: REC again keeps a free take of %u frames and dubs on, a classic looper's way (the user, "
                      "2026-11-23) (%u, %s)", fr, lp->st, status);
                memset(hr_in_block, 0, sizeof hr_in_block);
                track_use(2), rec_here(), track_use(0);
                CHECK(lp->st == LP_PLAY, "looper: REC a third time ends the dub: it plays (%u, %s)", lp->st, status);
                hr_run(1000), play_rms = hr_rms;    /* the input gone: the loop alone, round twice */
                CHECK(play_rms > rec_rms * 0.8f && play_rms < rec_rms * 1.2f, "looper: plays %.4f, recorded %.4f", play_rms, rec_rms);
                for (j = 0; j < BLOCK_FRAMES; j++)
                    hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                track_use(2), rec_here(), track_use(0);
                CHECK(lp->st == LP_DUB, "looper: REC overdubs (%u)", lp->st);
                track_use(2), strcpy(lp_box, slot_label(S_ENGINE)), track_use(0);
                CHECK(!strcmp(lp_box, "DUB"), "looper: the box says %s, not DUB", lp_box);
                hr_run(600);                    /* a pass and more: the same sine summed in */
                track_use(2), rec_here(), track_use(0);
                memset(hr_in_block, 0, sizeof hr_in_block);
                hr_run(1000), dub_rms = hr_rms;
                CHECK(lp->st == LP_PLAY && dub_rms > play_rms * 1.8f && dub_rms < play_rms * 2.2f,
                      "looper: the overdub doubled it: %.4f from %.4f", dub_rms, play_rms);
                {                           /* a dub shorter than a pass: the rest as it was; BACK
                                             * takes it back bit for bit, every chunk back in the pool */
                    static float b0[2][60000], b1[2][60000];
                    unsigned nf = pool.s[lp->id].frames, nfree0, k, same_out = 1, changed = 0;
                    uint32_t ds, dn;
                    CHECK(nf <= 60000, "looper: take too long for the test (%u)", nf);
                    pool_read(lp->id, 0, nf, b0[0], b0[1]);
                    for (k = 0; k < BLOCK_FRAMES; k++)
                        hr_in_block[2 * k] = hr_in_block[2 * k + 1] = (int32_t)(0.1 * 2147483648.0 * sin(2 * M_PI * k / BLOCK_FRAMES));
                    track_use(2), rec_here(), track_use(0);
                    nfree0 = pool.nfree;    /* (the dub before kept for good: its old chunks freed) */
                    hr_run(200);            /* a sine summed into 200 ms of the loop */
                    track_use(2), rec_here(), track_use(0);
                    ds = lp->dub_start, dn = lp->dub_n;
                    hr_run(100);            /* (what waits from the old chunks, filled) */
                    CHECK(lp->layer && !lp->ncp && pool.nfree < nfree0 && dn < nf, "looper: a layer (%u, %u waiting, %u of %u)", lp->layer, lp->ncp, dn, nf);
                    pool_read(lp->id, 0, nf, b1[0], b1[1]);
                    for (k = 0; k < nf; k++) {
                        int in = (k + nf - ds) % nf < dn;
                        if (!in && (b1[0][k] != b0[0][k] || b1[1][k] != b0[1][k]))
                            same_out = 0;
                        changed += in && b1[0][k] != b0[0][k];
                    }
                    CHECK(same_out && changed > dn / 2, "looper: the dub changed only its part: outside the same %u, inside changed %u of %u", same_out, changed, dn);
                    bk_state(0, 5);         /* a later copy (a state overwritten): BACK takes that first */
                    track_use(2), back(), track_use(0);
                    CHECK(lp->layer && strstr(status, "state 6"), "looper: BACK passed the later copy for the layer (%s)", status);
                    track_use(2), back(), track_use(0);     /* (forward again) */
                    bk.kind = BK_NONE;      /* no copy: the layer is BACK's again */
                    k = (unsigned)rec_verb(2, MOD_REC_STATE) & MOD_RS_TAKE;
                    track_use(2), back(), track_use(0);
                    CHECK(k && strstr(status, "last layer back"), "looper: BACK took nothing back (%s)", status);
                    pool_read(lp->id, 0, nf, b1[0], b1[1]);
                    CHECK(!memcmp(b0, b1, sizeof b0) && pool.nfree == nfree0 && !lp->layer && lp->st == LP_PLAY,
                          "looper: BACK undid the dub: same %u, free chunks %u of %u (%s)", !memcmp(b0, b1, sizeof b0), pool.nfree, nfree0, status);
                    CHECK(!(rec_verb(2, MOD_REC_STATE) & MOD_RS_TAKE), "looper: after BACK, still a layer to take back");
                    memset(hr_in_block, 0, sizeof hr_in_block);
                }
                {                           /* length: x2 makes it twice as long, the second half the
                                             * first; then x1 again, and x1/2 gives the take as it was */
                    static float h0[2][60000];
                    unsigned nf = pool.s[lp->id].frames, k;
                    track_use(2), slots[S_ENGINE].value[4] = 2, slot_set(S_ENGINE, 4, 2), track_use(0);
                    CHECK(lp->mult == 2, "looper: x2 begun (%u)", lp->mult);
                    hr_run(100);
                    CHECK(!lp->mult && pool.s[lp->id].frames == 2 * nf && tracks[2].slots_[S_ENGINE].value[4] == 1,
                          "looper: x2: %u frames of %u, length %g (%s)", pool.s[lp->id].frames, 2 * nf,
                          tracks[2].slots_[S_ENGINE].value[4], status);
                    pool_read(lp->id, 0, nf, h0[0], h0[1]);
                    pool_read(lp->id, nf, nf, h0[0] + nf, h0[1] + nf);
                    for (k = 0; k < nf && h0[0][k] == h0[0][nf + k] && h0[1][k] == h0[1][nf + k]; k++)
                        ;
                    CHECK(k == nf, "looper: x2: the second half differs at %u", k);
                    track_use(2), slots[S_ENGINE].value[4] = 0, slot_set(S_ENGINE, 4, 0), track_use(0);
                    CHECK(lp_len(lp) == nf && !strcmp(looper_label(4, 0), "x1/2"), "looper: x1/2 plays %u of %u", lp_len(lp), 2 * nf);
                    hr_run(600);
                    CHECK(lp->pos < nf, "looper: x1/2: at %u", lp->pos);
                    track_use(2), slots[S_ENGINE].value[4] = 1, slot_set(S_ENGINE, 4, 1), track_use(0);
                    CHECK(lp_len(lp) == 2 * nf, "looper: x1 again: %u", lp_len(lp));
                }
                {                           /* speed: x2 twice as far a block, x1/2 half, rev back */
                    static const int want[4] = { -100, 50, 100, 200 };
                    unsigned sp, len = lp_len(lp);
                    for (sp = 0; sp < 4; sp++) {
                        uint32_t p0;
                        int moved;
                        track_use(2), slots[S_ENGINE].value[5] = (float)sp, slot_set(S_ENGINE, 5, (float)sp), track_use(0);
                        hr_block(), p0 = lp->pos;
                        for (j = 0; j < 10; j++)
                            hr_block();
                        moved = (int)((lp->pos + len - p0) % len);
                        if (moved > (int)len / 2)
                            moved -= (int)len;
                        CHECK(abs(moved - want[sp] * 10 * BLOCK_FRAMES / 100) <= 1, "looper: speed %s moved %d in 10 blocks",
                              looper_label(5, (float)sp), moved);
                    }
                    track_use(2), slots[S_ENGINE].value[5] = 3, slot_set(S_ENGINE, 5, 3), rec_here(), track_use(0);
                    CHECK(lp->st == LP_PLAY && strstr(status, "x1 only"), "looper: REC for a dub off x1: %s", status);
                    track_use(2), slots[S_ENGINE].value[5] = 2, slot_set(S_ENGINE, 5, 2), track_use(0);
                }
                track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                CHECK(lp->st == LP_EMPTY && lp->id < 0, "looper: take none: empty (%u)", lp->st);
                {                           /* `start` at a level (the user, 2026-11-23: AUX sampling, both):
                                             * stopped, REC arms; the take begins 10 ms before the sound */
                    uint32_t hit;
                    int16_t *q;
                    const double dc = 0.05;  /* the unit's ADC rests off zero (-26 dBFS, found on the unit
                                             * 2026-11-23): an offset isn't a sound */
                    for (j = 0; j < BLOCK_FRAMES; j++)
                        hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(dc * 2147483648.0);
                    track_use(2), slots[S_ENGINE].value[8] = 3, slot_set(S_ENGINE, 8, 3), track_use(0);
                    CHECK(!strcmp(looper_label(8, 3), "-36 dB") && !strcmp(looper_label(8, 0), "REC"),
                          "looper: start labels %s %s", looper_label(8, 3), looper_label(8, 0));
                    hr_run(200);            /* (the offset there before REC, as on the unit) */
                    track_use(2), rec_here(), track_use(0);
                    hr_run(200);
                    CHECK(lp->st == LP_ARMED && strstr(status, "T3 waits for -36 dB"),
                          "looper: start at a level, stopped: armed in silence (%u), %s", lp->st, status);
                    for (j = 32; j < BLOCK_FRAMES; j++)    /* sound from frame 32 of the next block */
                        hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)((dc + 0.25) * 2147483648.0);
                    hr_block();
                    hit = lp_ring.w0 + 32;
                    CHECK(lp->st == LP_REC && lp->a == hit - 480, "looper: the sound began the take (%u) at %u, not %u",
                          lp->st, lp->a, hit - 480);
                    hr_run(300);
                    track_use(2), rec_here(), track_use(0);
                    hr_run(2);
                    track_use(2), rec_here(), track_use(0);     /* (and REC again: the dub it went on into, ended) */
                    hr_run(100);            /* (the dub's chunk filled from the take before it is read) */
                    CHECK(lp->st == LP_PLAY && lp->id >= 0, "looper: a level's take not kept (%u)", lp->st);
                    q = pool_at(&pool.s[lp->id], 470);
                    CHECK(abs(q[0] - (int)(dc * 32767)) < 100 && abs(pool_at(&pool.s[lp->id], 490)[0]) > 4000,
                          "looper: 10 ms of quiet, then the sound: %d %d", q[0], pool_at(&pool.s[lp->id], 490)[0]);
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                    track_use(2), slots[S_ENGINE].value[8] = 0, slot_set(S_ENGINE, 8, 0), track_use(0);
                }
                for (j = 0; j < BLOCK_FRAMES; j++)  /* KEEP + REC: the last bar, after the fact */
                    hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                track_use(2), slots[S_ENGINE].value[3] = 1, slot_set(S_ENGINE, 3, 1), track_use(0);
                hr_run(bar_frames_now() * 3 / 2 / 48);
                rec_verb(2, MOD_REC_KEEP_LAST);
                CHECK(lp->st == LP_PLAY && lp->id >= 0 && pool.s[lp->id].frames == bar_frames_now() && !pool.s[lp->id].bars,
                      "looper: KEEP + REC kept the last bar: %u, %u frames of %u (%s)", lp->st,
                      lp->id >= 0 ? pool.s[lp->id].frames : 0, bar_frames_now(), status);
                memset(hr_in_block, 0, sizeof hr_in_block);
                hr_run(500);
                CHECK(hr_rms > play_rms * 0.8f && hr_rms < play_rms * 1.2f, "looper: the kept bar plays %.4f (%.4f)", hr_rms, play_rms);
                track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                {                           /* the seam: a take cut mid-sound plays round without a click
                                             * (heard on the unit 2026-11-23; Lockstep's looper needed the same) */
                    unsigned ph = 0, b;
                    float pk = 0, step = 0, prev = 0;
                    int have = 0;
                    track_use(2), rec_here(), track_use(0);
                    for (b = 0; b < 701; b++) {  /* a sine of 100 frames: the take's 44864 frames end mid-cycle */
                        for (j = 0; j < BLOCK_FRAMES; j++, ph++)
                            hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * ph / 100));
                        hr_block();
                    }
                    track_use(2), rec_here(), track_use(0);
                    memset(hr_in_block, 0, sizeof hr_in_block);
                    hr_run(20);
                    track_use(2), rec_here(), track_use(0);     /* (and REC again: the dub it went on into, ended) */
                    CHECK(lp->st == LP_PLAY && lp->id >= 0 && pool.s[lp->id].frames % 100, "looper: the seam's take (%u, %u frames)",
                          lp->st, lp->id >= 0 ? pool.s[lp->id].frames : 0);
                    for (b = 0; b < 1100; b++) {        /* more than one pass, so the seam is in it */
                        hr_block();
                        for (j = 0; j < BLOCK_FRAMES; j++) {
                            float x = hr_out_block[2 * j] / 2147483648.0f;
                            if (have && fabsf(x - prev) > step)
                                step = fabsf(x - prev);
                            if (fabsf(x) > pk)
                                pk = fabsf(x);
                            prev = x, have = 1;
                        }
                    }
                    CHECK(pk > 0.01f && step < 0.1f * pk, "looper: the seam clicks: a step of %.4f at a peak of %.4f", step, pk);
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                }
                {                           /* BACK while the take's own dub runs: the dub ends and goes,
                                             * the take plays as recorded (not Shuttle's other copy) */
                    float rec1, back1;
                    for (j = 0; j < BLOCK_FRAMES; j++)
                        hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                    track_use(2), rec_here(), track_use(0);
                    hr_run(500), rec1 = hr_rms;
                    track_use(2), rec_here(), track_use(0);
                    hr_run(700);            /* the sine summed in over a pass and more */
                    CHECK(lp->st == LP_DUB, "looper: BACK's dub (%u)", lp->st);
                    bk_state(0, 5);         /* (a copy of something else, older: BACK must not take that) */
                    track_use(2), back(), track_use(0);
                    memset(hr_in_block, 0, sizeof hr_in_block);
                    hr_run(1000), back1 = hr_rms;
                    CHECK(lp->st == LP_PLAY && strstr(status, "last layer back") && back1 > rec1 * 0.8f && back1 < rec1 * 1.2f,
                          "looper: BACK in the take's dub: %u, plays %.4f of %.4f recorded (%s)", lp->st, back1, rec1, status);
                    bk.kind = BK_NONE;
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                }
                {                           /* "this take is 2 bars": the tempo from a free take; the clock starts it on bar 1 */
                    float bpm0 = mix[X_TEMPO], want;
                    uint32_t fr;
                    for (j = 0; j < BLOCK_FRAMES; j++)
                        hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                    track_use(2), rec_here(), track_use(0);
                    hr_run(3000);
                    track_use(2), rec_here(), track_use(0);
                    memset(hr_in_block, 0, sizeof hr_in_block);
                    hr_run(2);
                    track_use(2), rec_here(), track_use(0);     /* (and REC again: the dub it went on into, ended) */
                    CHECK(lp->st == LP_PLAY && lp->id >= 0 && !pool.s[lp->id].bars && !clk.running, "looper: a free take (%u)", lp->st);
                    fr = pool.s[lp->id].frames, want = 60.0f * 48000.0f * 2 * 4 / (float)fr;
                    track_use(2), slots[S_ENGINE].value[6] = 16, slot_set(S_ENGINE, 6, 16), track_use(0);
                    CHECK(strstr(status, "out of range") && mix[X_TEMPO] == bpm0 && tracks[2].slots_[S_ENGINE].value[6] == 0,
                          "looper: 16 bars of %u frames refused: %s, %g", fr, status, mix[X_TEMPO]);
                    track_use(2), slots[S_ENGINE].value[6] = 2, slot_set(S_ENGINE, 6, 2), track_use(0);
                    CHECK(fabsf(mix[X_TEMPO] - want) < 0.01f && pool.s[lp->id].bars == 2 && abs((int)(2 * bar_frames_now()) - (int)fr) <= 2
                          && strstr(status, "2 bars: tempo"), "looper: 2 bars: tempo %g (%g), bar %u of %u frames: %s",
                          mix[X_TEMPO], want, bar_frames_now(), fr, status);
                    CHECK(tempo_locked() && !tempo_try() && strstr(status, "tempo locked by loops"),
                          "looper: a take on the bars locks the tempo as a loop does: %s", status);
                    tempo_asked = 0;
                    track_use(2), slots[S_ENGINE].value[6] = 1, slot_set(S_ENGINE, 6, 1), track_use(0);
                    CHECK(fabsf(mix[X_TEMPO] - want / 2) < 0.01f, "looper: its own bars go past the lock: %g, %s", mix[X_TEMPO], status);
                    track_use(2), slots[S_ENGINE].value[6] = 2, slot_set(S_ENGINE, 6, 2), track_use(0);
                    hr_run(700);            /* (somewhere in the take) */
                    play_stop();
                    {                       /* (paused, it goes on mid-song: the bar line's number places it) */
                        uint32_t bw = lp_ring.bar_w, bt = beat_ticks() * (host_time.meter ? host_time.meter : 4), at;
                        for (nb = 0; lp_ring.bar_w == bw && nb < 3000; nb++)
                            hr_block();
                        at = ((clk.pos - 1) / bt % 2) * bar_frames_now() + (lp_ring.w - lp_ring.bar_w);
                        CHECK(clk.running && lp->pos == at, "looper: the clock's first bar line placed it: at %u, not %u (bar %u)",
                              lp->pos, at, (clk.pos - 1) / bt + 1);
                        hr_run(bar_frames_now() / 48);  /* a bar on: the same, a bar further */
                        while (lp_ring.bar_w == bw || (lp_ring.w - lp_ring.bar_w) > BLOCK_FRAMES)
                            hr_block(), bw = 0;
                        at = ((clk.pos - 1) / bt % 2) * bar_frames_now() + (lp_ring.w - lp_ring.bar_w);
                        CHECK(lp->pos == at, "looper: and on in phase: at %u, not %u", lp->pos, at);
                    }
                    play_stop(), hr_run(20);
                    track_use(2), slots[S_ENGINE].value[6] = 0, slot_set(S_ENGINE, 6, 0), track_use(0);
                    CHECK(!pool.s[lp->id].bars && !lp->bars_on, "looper: bars free again");
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                    set_tempo(bpm0);
                }
                play_stop(), hr_run(20);   /* playing: whole bars */
                CHECK(clk.running, "looper: the clock should run");
                {                           /* `start` at a level, running: armed past bar lines in silence;
                                             * the sound mid-bar begins it on the bar line before, whole bars */
                    uint32_t bf = bar_frames_now();
                    memset(hr_in_block, 0, sizeof hr_in_block);
                    track_use(2), slots[S_ENGINE].value[8] = 3, slot_set(S_ENGINE, 8, 3), rec_here(), track_use(0);
                    hr_run(bf * 3 / 2 / 48);
                    CHECK(lp->st == LP_ARMED && strstr(status, "T3 waits for"),
                          "looper: start at a level, running: armed in silence (%u), %s", lp->st, status);
                    for (nb = 0; nb < 3000 && (lp_ring.w - lp_ring.bar_w < bf / 2 || lp_ring.w - lp_ring.bar_w > bf); nb++)
                        hr_block();                 /* to mid-bar */
                    for (j = 0; j < BLOCK_FRAMES; j++)
                        hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                    hr_block();
                    CHECK(lp->st == LP_REC && lp->a == lp_ring.bar_w && lp->bars == 0,
                          "looper: the sound mid-bar began the take (%u) at %u, the bar line %u (%u bars)", lp->st, lp->a,
                          lp_ring.bar_w, lp->bars);
                    track_use(2), rec_here(), track_use(0);
                    for (nb = 0; lp->st != LP_DUB && nb < 3000; nb++)
                        hr_block();
                    CHECK(lp->st == LP_DUB && pool.s[lp->id].bars == 1 && abs((int)pool.s[lp->id].frames - (int)bf) <= 2,
                          "looper: a level's take on the bars: %u bars, %u frames", pool.s[lp->id].bars, pool.s[lp->id].frames);
                    track_use(2), rec_here(), track_use(0);     /* (the dub it went on into, ended on the grid) */
                    for (nb = 0; lp->st != LP_PLAY && nb < 3000; nb++)
                        hr_block();
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                    track_use(2), slots[S_ENGINE].value[8] = 0, slot_set(S_ENGINE, 8, 0), track_use(0);
                    hr_run(20);
                }
                for (j = 0; j < BLOCK_FRAMES; j++)
                    hr_in_block[2 * j] = hr_in_block[2 * j + 1] = (int32_t)(0.25 * 2147483648.0 * sin(2 * M_PI * j / BLOCK_FRAMES));
                track_use(2), rec_here(), track_use(0);
                CHECK(lp->st == LP_ARMED, "looper: running, REC arms (%u)", lp->st);
                track_use(2), strcpy(lp_box, slot_label(S_ENGINE)), track_use(0);
                CHECK(!strcmp(lp_box, "arm"), "looper: the box says %s, not arm", lp_box);
                for (nb = 0; lp->st == LP_ARMED && nb < 3000 && tracks[2].rec_due; nb++)
                    hr_block();                     /* the grid's START: still armed, for its bar */
                CHECK(lp->st != LP_ARMED || !strstr(status, "DUBBING"), "looper: armed, the grid said %s", status);
                for (nb = 0; lp->st == LP_ARMED && nb < 3000; nb++)
                    hr_block();
                CHECK(lp->st == LP_REC, "looper: the take began on a bar (%u)", lp->st);
                track_use(2), strcpy(lp_box, slot_label(S_ENGINE)), track_use(0);
                CHECK(!strcmp(lp_box, "REC"), "looper: the box says %s, not REC", lp_box);
                hr_run(bar_frames_now() * 5 / 4 / 48); /* into the second bar */
                track_use(2), rec_here(), track_use(0);
                for (nb = 0; lp->st != LP_DUB && nb < 3000; nb++)
                    hr_block();
                CHECK(lp->st == LP_DUB && lp->dub_start == 0 && pool.s[lp->id].bars == 2 && abs((int)pool.s[lp->id].frames - (int)(2 * bar_frames_now())) <= 2,
                      "looper: ended on the bar, dubbing on from its start: %u bars, %u frames of %u", pool.s[lp->id].bars, pool.s[lp->id].frames,
                      2 * bar_frames_now());
                track_use(2), rec_here(), track_use(0); /* (the dub, ended on the grid) */
                for (nb = 0; lp->st != LP_PLAY && nb < 3000; nb++)
                    hr_block();
                {                           /* running, REC on a loop that plays: an overdub at once (the
                                             * owner, 2026-12-01: a dub with nothing played costs nothing);
                                             * REC again ends it on the grid (PLAN 2.4) */
                    unsigned g = (unsigned)mix[X_GRID];
                    mix[X_GRID] = 2;
                    CHECK(rec_has_loop(2), "looper: a take that plays isn't a loop to dub over");
                    track_use(2), rec_here(), track_use(0);
                    CHECK(lp->st == LP_DUB && !lp->dub_armed && !tracks[2].rec_due,
                          "looper: running, REC on a loop: not an overdub at once (%u, %u): %s", lp->st, rec_state(2), status);
                    rec_tap_t = 0;                  /* (the next REC isn't a double tap) */
                    track_use(2), rec_here(), track_use(0);
                    CHECK(lp->st == LP_DUB && tracks[2].rec_due == MOD_REC_END, "looper: REC: the dub ends at the grid (%s)", status);
                    for (nb = 0; lp->st != LP_PLAY && nb < 3000; nb++)
                        hr_block();
                    CHECK(lp->st == LP_PLAY && lp->layer, "looper: the dub ended on the grid, a layer (%u)", lp->st);
                    track_use(2), back(), track_use(0);
                    CHECK(!lp->layer && strstr(status, "last layer back"), "looper: BACK took the running dub back (%s)", status);
                    mix[X_GRID] = (float)g;
                }
                {                           /* a state launches the take on the grid: on the bar, its 2 bars whole */
                    unsigned bf = bar_frames_now(), was = tracks[2].scene_, g = (unsigned)mix[X_GRID], at[3], k = 0;
                    uint32_t bw;
                    track_use(2), scene_store(6), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                    CHECK(lp->id < 0, "looper: take none");
                    mix[X_GRID] = 2, tracks[2].state_due = 6;
                    for (nb = 0; lp->id < 0 && nb < 3000; nb++)
                        hr_block();
                    bw = lp_ring.bar_w, at[k++] = lp->pos;
                    for (nb = 0; k < 3 && nb < 6000; nb++) {
                        hr_block();
                        if (lp_ring.bar_w != bw)
                            bw = lp_ring.bar_w, at[k++] = lp->pos;
                    }
                    /* each at the end of a block with a bar line: lp_ring.w - bar_w into the bar */
                    CHECK(k == 3 && at[0] == lp_ring.w - lp_ring.bar_w && at[1] == bf + at[0] && at[2] == at[0],
                          "looper: launched on the bar, 2 bars whole: %u %u %u (in the bar %u, bar %u)", at[0], at[1], at[2],
                          lp_ring.w - lp_ring.bar_w, bf);
                    {                       /* set by hand between bar lines: in phase, as if begun on the last */
                        float n2 = tracks[2].slots_[S_ENGINE].value[0];
                        track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                        hr_run(bar_frames_now() * 3 / 2 / 48);
                        while (lp_ring.w - lp_ring.bar_w < 1000)
                            hr_block();
                        track_use(2), slots[S_ENGINE].value[0] = n2, slot_set(S_ENGINE, 0, n2), track_use(0);
                        hr_block();
                        CHECK(lp->pos == lp_ring.w - lp_ring.bar_w || lp->pos == bf + lp_ring.w - lp_ring.bar_w,
                              "looper: set mid-bar, in phase: at %u, %u into the bar", lp->pos, lp_ring.w - lp_ring.bar_w);
                    }
                    mix[X_GRID] = (float)g, tracks[2].scene_ = was;
                }
                track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                hr_run(bar_frames_now() * 3 / 2 / 48);  /* running, KEEP + REC: the last whole bar, in phase */
                rec_verb(2, MOD_REC_KEEP_LAST);
                CHECK(lp->st == LP_PLAY && pool.s[lp->id].bars == 1 && pool.s[lp->id].frames == bar_frames_now()
                      && lp->pos == (lp_ring.w - lp_ring.bar_w) % bar_frames_now(),
                      "looper: running, KEEP + REC kept a bar: %u bars, %u frames, at %u (%s)", pool.s[lp->id].bars,
                      pool.s[lp->id].frames, lp->pos, status);
                {                           /* the pool (the user, 2026-11-16): a looper's takes outlive a
                                             * bounce's clean-up while named; with less than 5 bars of room
                                             * left a take frees the oldest takes nothing names */
                    uint32_t cur = pool.s[lp->id].num, n6 = cur, old = ~0u;
                    struct scene_set *c7 = &tracks[2].scenes_[5], c7was = *c7;
                    c7->used = 1, c7->nv[S_ENGINE] = 1, c7->v[S_ENGINE][0] = (float)(cur + 1);   /* a state names this take */
                    unsigned naux = 0;
                    int hog, k;
                    pool_gc();
                    CHECK(pool.s[lp->id].name[0] && pool_by_num(n6) >= 0, "looper: a bounce's clean-up freed a named take (%d, %d)",
                          pool.s[lp->id].name[0], pool_by_num(n6));
                    for (k = 0; k < POOL_MAX; k++)
                        if (!strncmp(pool.s[k].name, "aux ", 4) && pool.s[k].num != n6 && pool.s[k].num != cur) {
                            naux++;
                            if (pool.s[k].num < old)
                                old = pool.s[k].num;
                        }
                    CHECK(naux >= 2, "looper: takes to free: %u", naux);
                    hog = pool_new("hog", 2, 1.0f);
                    while (pool.nfree > 2)  /* the pool nearly full */
                        pool.s[hog].chunk[pool.s[hog].nchunks++] = pool.freel[--pool.nfree];
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                    hr_run(bar_frames_now() * 5 / 2 / 48);  /* (the ring emptied by the last take: a whole bar again) */
                    rec_verb(2, MOD_REC_KEEP_LAST);
                    CHECK(lp->st == LP_PLAY && pool.s[lp->id].frames == bar_frames_now() && pool_by_num(old) < 0
                          && pool_by_num(n6) >= 0 && strstr(status, "freed"),
                          "looper: a full pool freed the oldest (%d) for a take (%u, %u frames), kept the named (%d, %d): %s",
                          pool_by_num(old), lp->st, pool.s[lp->id].frames, pool_by_num(n6), pool_by_num(cur), status);
                    pool_free(hog), *c7 = c7was;
                }
                {                           /* `from` (D27): T1's output, not AUX; heard once (no monitor),
                                             * KEEP + REC keeps a bar of it, and it plays with T1 muted */
                    struct slot keep0 = tracks[0].slots_[S_ENGINE];
                    float src_rms, loop_rms;
                    track_use(0), slots[S_ENGINE].file = find_file("aux", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
                    CHECK(load_slot(S_ENGINE) && slots[S_ENGINE].desc == &aux_desc, "looper from T1: aux not on T1");
                    tracks[0].muted = 0, tracks[0].live_mute = tracks[0].scene_mute = 0;
                    track_use(2), slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0);
                    slots[S_ENGINE].value[7] = 1, slot_set(S_ENGINE, 7, 1);
                    CHECK(!strcmp(looper_label(7, 1), "T1") && lp->src == 1, "looper: from T1 (%u)", lp->src);
                    track_use(0);
                    hr_run(bar_frames_now() * 3 / 2 / 48), src_rms = hr_rms;    /* T1 alone: the looper hears it, adds nothing */
                    CHECK(lp_rsrc.src == 1 && lp_wants, "looper: the ring's input %u, wants %u", lp_rsrc.src, lp_wants);
                    rec_verb(2, MOD_REC_KEEP_LAST);
                    CHECK(lp->st == LP_PLAY && lp->id >= 0 && pool.s[lp->id].frames == bar_frames_now(),
                          "looper from T1: KEEP + REC kept a bar (%u, %s)", lp->st, status);
                    tracks[0].muted = 1, hr_run(bar_frames_now() * 2 / 48), loop_rms = hr_rms;
                    CHECK(src_rms > 0.02f && loop_rms > src_rms * 0.8f && loop_rms < src_rms * 1.2f,
                          "looper from T1: plays %.4f, T1 was %.4f", loop_rms, src_rms);
                    track_use(2), slots[S_ENGINE].value[7] = 0, slot_set(S_ENGINE, 7, 0);
                    slots[S_ENGINE].value[0] = 0, slot_set(S_ENGINE, 0, 0), track_use(0);
                    track_use(0), slots[S_ENGINE].file = keep0.file, slots[S_ENGINE].nvalues = keep0.nvalues;
                    memcpy(slots[S_ENGINE].value, keep0.value, sizeof keep0.value), load_slot(S_ENGINE);
                }
                memset(hr_in_block, 0, sizeof hr_in_block);
                play_stop(), hr_run(20);   /* paused again */
                track_use(2), slots[S_ENGINE].file = -1, load_slot(S_ENGINE), track_use(0);
                hr_run(2);
                CHECK(lp_ring.id < 0, "looper: the ring went with the last looper");
                for (j = 0; j < POOL_MAX; j++)  /* its takes out of the pool (the bounce tests' is empty) */
                    if (!strncmp(pool.s[j].name, "aux ", 4))
                        pool_free((int)j);
                tracks[0].muted = tracks[1].muted = 0, tracks[0].live_mute = tracks[0].scene_mute = tracks[1].live_mute = tracks[1].scene_mute = 0;
            }
            {                               /* a late block: the governor takes a voice */
                track_use(1), route(0x80, 69, 0), track_use(0);    /* T2's held note: 50 is now its oldest */
                hr_run(200), audio_late++, hr_run(2);   /* nothing sounds: no voice to give, nothing said */
                CHECK(!strstr(status, "lost a voice"), "governor with no notes: %s", status);
                hr_run(60);                         /* but the late block itself: the title red a second */
                CHECK(fb[120 + W] == S_BAR_OVER, "a late block: the title %04x, not red %04x", fb[120 + W], S_BAR_OVER);
                hr_run(1000);
                CHECK(fb[120 + W] != S_BAR_OVER, "a late block: still red after a second (%04x)", fb[120 + W]);
                hr_run(200);
                hr_midi_in(0x91, 50, 100), hr_midi_in(0x91, 53, 100), hr_midi_in(0x90, 57, 100), hr_run(100);
                CHECK(tracks[1].sounding_[50] && tracks[1].sounding_[53] && tracks[0].sounding_[57], "governor: notes");
                busy_void = 2, audio_late++, hr_run(2);    /* in a load's window: counted, nothing cut */
                CHECK(!strstr(status, "lost a voice") && tracks[1].sounding_[50], "governor in a load's window: %s", status);
                busy_void = 0;                      /* the window over (its countdown: 256 blocks a step) */
                /* what a note frees decides, not the track's number (2026-11-23): T2 the dearer a
                 * note here, its oldest goes, and its limit drops to the one it keeps */
                ecyc_fix[0] = BLOCK_CYCLES / 10, ecyc_fix[1] = BLOCK_CYCLES * 4 / 10;
                audio_late++, hr_run(2);
                CHECK(!strncmp(status, "late: T2 to 1 voice", 19) && !tracks[1].sounding_[50] && tracks[1].sounding_[53]
                      && tracks[0].sounding_[57] && tracks[1].gov_cap == 1,
                      "governor: %s (T2's oldest should have gone, its limit 1: %u)", status, tracks[1].gov_cap);
                audio_late++, hr_run(2);
                CHECK(tracks[1].sounding_[53], "governor: again within 0.1 s");
                hr_run(400);                        /* a control unseen for 0.4 s (the user, 2026-11-22: "the UI
                                                     * is so slow that I can't reasonably use the device"): a voice */
                /* a key's wait is not one: it ends only once the whole screen is drawn, which under
                 * load is seconds after the key's own change (8 s after a load at 88 %, 2026-12-01) */
                status[0] = 0, ui_ev_enc = 0, ui_ev_at = (TSCL - 2 * UI_WAIT_GOV) | 1, hr_run(2);
                CHECK(!strstr(status, "slow panel") && tracks[1].sounding_[53], "governor, a key's wait: %s", status);
                ui_ev_at = 0, hr_run(400);
                ui_ev_enc = 1, ui_ev_at = (TSCL - 2 * UI_WAIT_GOV) | 1, hr_run(2);
                CHECK(!strncmp(status, "slow panel: T2", 14) && !tracks[1].sounding_[53] && tracks[0].sounding_[57],
                      "governor, a control unseen: %s", status);
                hr_midi_in(0x91, 53, 100), hr_run(400);
                ui_ev_enc = 1, ui_ev_at = (TSCL - UI_WAIT_GOV / 4) | 1, hr_run(2);   /* a control just turned: nothing */
                CHECK(tracks[1].sounding_[53], "governor: a control waiting 0.1 s took a voice: %s", status);
                ui_ev_at = 0;
                hr_midi_in(0x81, 53, 0), hr_midi_in(0x80, 57, 0), hr_run(100);
                /* a slow panel with no note to end (five drones at 88 %: drone sounds with no note, so
                 * the governor found nothing and said nothing, the panel 10.8 s behind, 2026-11-30):
                 * it says so */
                status[0] = 0, ui_ev_enc = 1, ui_ev_at = (TSCL - 2 * UI_WAIT_GOV) | 1, hr_run(2);
                CHECK(strstr(status, "no voice to cut") != 0, "governor, a slow panel and nothing to cut: %s", status);
                ui_ev_at = 0, hr_run(400);
                {   /* the governor by cost and by ear (2026-11-23): T2 a higher number but nearly free
                     * per note, T1 the dear one: T1's note goes (it went by number: T2's). */
                    unsigned c;
                    tracks[1].gov_cap = 0;
                    hr_midi_in(0x91, 50, 100), hr_midi_in(0x91, 53, 100), hr_midi_in(0x90, 57, 100), hr_run(400);
                    ecyc_fix[0] = BLOCK_CYCLES * 4 / 10, ecyc_fix[1] = BLOCK_CYCLES / 100;
                    audio_late++, hr_run(2);
                    CHECK(!tracks[0].sounding_[57] && tracks[1].sounding_[50] && tracks[1].sounding_[53]
                          && !strncmp(status, "late: T1 lost", 13),
                          "governor by cost: T1's dear note should go, not T2's (%s)", status);
                    /* a key under the player's fingers is missed four times more: T1's held on the
                     * panel, T2's from MIDI, T2 a little less dear a note: T2's goes */
                    hr_run(400);
                    ecyc_fix[0] = BLOCK_CYCLES * 4 / 10, ecyc_fix[1] = BLOCK_CYCLES * 4 / 10;
                    hr_key_down(4), hr_run(20);
                    for (c = 0; c < 128 && !tracks[0].key_on_[c]; c++) {}
                    CHECK(c < 128 && tracks[0].sounding_[c], "governor: the panel's key not sounding on T1");
                    audio_late++, hr_run(2);
                    CHECK(c < 128 && tracks[0].sounding_[c] && (!tracks[1].sounding_[50] || !tracks[1].sounding_[53]),
                          "governor: a key under the fingers went (%s)", status);
                    hr_key_up(4), hr_run(20);
                    /* an engine whose note-off frees nothing (a drum hit, a one-shot slice): never
                     * asked, however dear */
                    {
                        static struct mod_desc os;
                        const struct mod_desc *was = tracks[1].slots_[S_ENGINE].desc;
                        tracks[1].gov_cap = 0;          /* (the last cut held T2 to one voice) */
                        hr_midi_in(0x91, 50, 100), hr_midi_in(0x91, 53, 100), hr_midi_in(0x90, 57, 100), hr_run(400);
                        os = *was, os.flags |= MOD_F_ONESHOT, tracks[1].slots_[S_ENGINE].desc = &os;
                        ecyc_fix[0] = BLOCK_CYCLES / 10, ecyc_fix[1] = BLOCK_CYCLES * 6 / 10;
                        audio_late++, hr_run(2);
                        tracks[1].slots_[S_ENGINE].desc = was;
                        CHECK(tracks[1].sounding_[50] && tracks[1].sounding_[53] && !tracks[0].sounding_[57],
                              "governor: a one-shot engine's note taken (%s)", status);
                    }
                    /* a held note with no off coming (a held drone; the user, 2026-11-30: "it goes
                     * silent and never returns"): what the governor ended sounds again after 3 s
                     * without a cut, while what holds it still does; once let go, it stays gone */
                    tracks[1].gov_cap = 0;
                    hr_midi_in(0x81, 50, 0), hr_midi_in(0x81, 53, 0), hr_midi_in(0x80, 57, 0), hr_run(100);
                    hr_midi_in(0x91, 50, 90), hr_run(400);
                    ecyc_fix[0] = BLOCK_CYCLES / 100, ecyc_fix[1] = BLOCK_CYCLES * 6 / 10;
                    audio_late++, hr_run(2);
                    CHECK(!tracks[1].sounding_[50], "governor: the drone not taken (%s)", status);
                    memset(ecyc_fix, 0, sizeof ecyc_fix);
                    hr_run(3100);
                    CHECK(tracks[1].sounding_[50] && tracks[1].sound_vel_[50] == 90,
                          "governor: the drone's note did not come back after 3 s (%u)", tracks[1].sound_vel_[50]);
                    ecyc_fix[1] = BLOCK_CYCLES * 6 / 10, audio_late++, hr_run(2);
                    memset(ecyc_fix, 0, sizeof ecyc_fix);
                    hr_midi_in(0x81, 50, 0), hr_run(3100);
                    CHECK(!tracks[1].sounding_[50], "governor: a note let go came back");
                    /* the limit comes back a voice every 3 s without a cut */
                    tracks[1].gov_cap = 1, tracks[1].gov_at = blk_n;
                    hr_run(3100);
                    CHECK(tracks[1].gov_cap == 2, "governor: the limit not back a voice after 3 s (%u)", tracks[1].gov_cap);
                    tracks[1].gov_cap = 0;
                    memset(ecyc_fix, 0, sizeof ecyc_fix);
                    hr_midi_in(0x81, 50, 0), hr_midi_in(0x81, 53, 0), hr_midi_in(0x80, 57, 0), hr_run(100);
                }
            }
            {                               /* the track LEDs: the focused one on 3/4 of a second when it
                                             * sounds, 1/4 when muted; the others on or off */
                unsigned on[2] = { 0, 0 }, other = 0, b;
                for (b = 0; b < 750; b++) {
                    hr_run(1);
                    on[0] += ui.track_leds & 1, other += ui.track_leds >> 1 & 1;
                }
                track_mute(0, 1), hr_run(2);
                for (b = 0; b < 750; b++) {
                    hr_run(1);
                    on[1] += ui.track_leds & 1;
                }
                track_mute(0, 0), hr_run(2);
                CHECK(focus_track == 0 && on[0] > 520 && on[0] < 600 && on[1] > 150 && on[1] < 230 && other == 750,
                      "track LEDs: focused %u/750 sounding, %u/750 muted, T2 %u/750", on[0], on[1], other);
            }
            {                               /* a scene keeps what you hear (docs/design/
                                             * 2026-11-21-scene-store-design.md): changed marks */
                const int c2 = slot_cell(&slots[S_ENGINE], 1);
                float v;
                CHECK(!ui.running && focus_track == 0 && c2 >= 0, "changed: set-up");
                unsigned fo = ui.focus;
                sk_save();
                sk_init();
                memset(sets, 0, sizeof sets), set_on = -1;  /* (no scene to ask about) */
                ui.focus = ST_VOICE, hr_run(2);
                tracks[0].changed = 0;
                hr_turn(ENC_2, 3), hr_run(5);
                CHECK(tracks[0].changed && !tracks[1].changed, "changed: a knob did not mark T1 (%s, focus %u, set %u, face %u)", status, ui.focus, set_focus, ui_face());
                sk_keep(5 + tracks[0].scene_);
                CHECK(!tracks[0].changed, "changed: KEEP + its state did not clear it");
                hr_run(200);
                CHECK(!tracks[0].changed, "changed: marked with no hands");
                hr_turn(ENC_2, 3), hr_run(5);
                sk_launch(5 + (tracks[0].scene_ + 1) % 5);
                CHECK(!tracks[0].changed, "changed: a state launched did not clear it");
                v = slots[S_ENGINE].value[c2];
                host_param_out(&slots[S_ENGINE], (unsigned)c2, v > 0.5f ? 0.1f : 0.9f), hr_run(2);
                CHECK(tracks[0].changed, "changed: a module's own change (a recorded step) did not mark");
                v = slots[S_ENGINE].value[c2];
                CHECK(cfg_write("1:/CHG.CFG", 0), "changed: save");
                tracks[0].changed = 0;
                CHECK(cfg_load("1:/CHG.CFG"), "changed: load");
                load_all(), hr_run(5);
                CHECK(tracks[0].changed && slots[S_ENGINE].value[c2] == v, "changed: not back from the song (%u, %g, %g)",
                      tracks[0].changed, slots[S_ENGINE].value[c2], v);
                f_unlink("1:/CHG.CFG");
                ui.focus = fo;
                sk_restore();
            }
            {                               /* leaving a changed state: back as kept; BACK: the tweaks */
                const int c2 = slot_cell(&slots[S_ENGINE], 1);
                unsigned fo = ui.focus, a, b;
                float v1, v2, v3;
                sk_save();
                memset(sets, 0, sizeof sets), set_on = -1;
                ui.focus = ST_VOICE, hr_run(2);
                a = tracks[0].scene_, b = (a + 1) % 5;
                sk_keep(5 + a), v1 = slots[S_ENGINE].value[c2];
                hr_turn(ENC_2, v1 > 0.5f ? -6 : 6), hr_run(5), v2 = slots[S_ENGINE].value[c2];
                CHECK(v2 != v1 && tracks[0].changed, "leaving: the turn");
                sk_launch(5 + b), sk_launch(5 + a);
                CHECK(tracks[0].scene_ == a && slots[S_ENGINE].value[c2] == v1 && tracks[0].scenes_[a].v[S_ENGINE][c2] == v1
                      && !tracks[0].changed, "leaving a changed state: %g heard, %g kept (want %g)",
                      slots[S_ENGINE].value[c2], tracks[0].scenes_[a].v[S_ENGINE][c2], v1);
                hr_turn(ENC_2, v1 > 0.5f ? -6 : 6), hr_run(5), v2 = slots[S_ENGINE].value[c2];
                sk_launch(5 + b);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                CHECK(tracks[0].scene_ == a && slots[S_ENGINE].value[c2] == v2 && tracks[0].changed
                      && tracks[0].scenes_[a].v[S_ENGINE][c2] == v1, "BACK after a launch: state %u, %g (want %g), %s",
                      tracks[0].scene_ + 1, slots[S_ENGINE].value[c2], v2, status);
                CHECK(cfg_write("1:/CHG.CFG", 0), "leaving: save");
                CHECK(cfg_load("1:/CHG.CFG"), "leaving: load");
                load_all(), hr_run(5);
                CHECK(slots[S_ENGINE].value[c2] == v2 && tracks[0].scenes_[a].v[S_ENGINE][c2] == v1 && tracks[0].changed,
                      "a song saved changed: %g heard, %g kept", slots[S_ENGINE].value[c2], tracks[0].scenes_[a].v[S_ENGINE][c2]);
                f_unlink("1:/CHG.CFG");
                tracks[0].scenes_[a].used = 0;  /* never kept: leaving keeps what played */
                hr_turn(ENC_2, v1 > 0.5f ? -3 : 3), hr_run(5), v3 = slots[S_ENGINE].value[c2];
                sk_launch(5 + b), sk_launch(5 + a);
                CHECK(slots[S_ENGINE].value[c2] == v3, "leaving a state never kept: %g, not %g", slots[S_ENGINE].value[c2], v3);
                ui.focus = fo;
                sk_restore();
            }
            {                               /* KEEP + a scene key keeps what is heard */
                const int c2 = slot_cell(&slots[S_ENGINE], 1);
                unsigned fo = ui.focus, t, j, n0, n1;
                float v0, v;
                sk_save();
                ui.focus = ST_VOICE, hr_run(2);
                sk_clear();
                sk_keep(10);                /* no states yet: each track's own, kept */
                for (t = 0; t < NTRACKS; t++)
                    CHECK(track_empty(t) || (tracks[t].scenes_[0].used && sets[0].state[t] == 0),
                          "scene store, no states: T%u (%s)", t + 1, status);
                CHECK(!strncmp(status, "scene 1 stored", 14), "scene store: %s", status);
                v0 = slots[S_ENGINE].value[c2];
                hr_turn(ENC_2, v0 > 0.5f ? -6 : 6), hr_run(5), v = slots[S_ENGINE].value[c2];
                sk_keep(11);                /* T1 changed: its next free state */
                CHECK(tracks[0].scene_ == 1 && tracks[0].scenes_[1].used && sets[1].state[0] == 1 && !tracks[0].changed
                      && tracks[0].scenes_[0].v[S_ENGINE][c2] == v0 && (track_empty(1) || sets[1].state[1] == 0)
                      && strstr(status, "T1 S2"), "scene store, T1 changed: state %u, %s", tracks[0].scene_ + 1, status);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                CHECK(!sets[1].used && !tracks[0].scenes_[1].used && tracks[0].scene_ == 0 && tracks[0].changed
                      && slots[S_ENGINE].value[c2] == v, "BACK after a scene store: %u %u state %u (%s)", sets[1].used,
                      tracks[0].scenes_[1].used, tracks[0].scene_ + 1, status);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                CHECK(sets[1].used && tracks[0].scenes_[1].used && tracks[0].scene_ == 1, "BACK again: the store (%s)", status);
                sk_launch(10);
                CHECK(slots[S_ENGINE].value[c2] == v0, "scene 1: %g, not %g", slots[S_ENGINE].value[c2], v0);
                sk_launch(11);
                CHECK(slots[S_ENGINE].value[c2] == v, "scene 2: %g, not what was heard %g", slots[S_ENGINE].value[c2], v);
                for (t = n0 = 0; t < NTRACKS; t++)
                    for (j = 0; j < NSCENES; j++)
                        n0 += tracks[t].scenes_[j].used;
                sk_keep(12);                /* every track as kept: no state made */
                for (t = n1 = 0; t < NTRACKS; t++)
                    for (j = 0; j < NSCENES; j++)
                        n1 += tracks[t].scenes_[j].used;
                CHECK(sets[2].used && n1 == n0, "scene store, all as kept: %u states, were %u", n1, n0);
                memset(sets, 0, sizeof sets), set_on = -1;
                for (j = 0; j < 5; j++)     /* T1's five used: its own overwritten */
                    if (j != tracks[0].scene_)
                        scene_store(j);
                hr_turn(ENC_2, v > 0.5f ? -3 : 3), hr_run(5), v = slots[S_ENGINE].value[c2];
                sk_keep(10);
                CHECK(tracks[0].scene_ == 1 && tracks[0].scenes_[1].v[S_ENGINE][c2] == v && sets[0].state[0] == 1
                      && strstr(status, "T1 S2 updated"), "scene store, five full: %s", status);
                ui.focus = fo;
                sk_restore();
            }
            {                               /* the question: before another scene changes */
                const int c2 = slot_cell(&slots[S_ENGINE], 1);
                unsigned fo = ui.focus, j;
                uint8_t was[sizeof sets[1]];
                float v;
                sk_save();
                ui.focus = ST_VOICE, hr_run(2);
                sk_clear();
                sk_keep(10), sk_keep(11);   /* scenes 1 and 2, every track on S1 */
                CHECK(keep_ask < 0 && set_on == 1, "the question: set-up (%d, %s)", keep_ask, status);
                sk_keep(12);
                CHECK(keep_ask < 0 && set_on == 2, "asked for an empty key: %s", status);
                sk_keep(12);
                CHECK(keep_ask < 0 && set_on == 2, "asked refining the scene playing: %s", status);
                sk_launch(10);
                memcpy(was, &sets[1], sizeof was);
                sk_keep(11);
                CHECK(keep_ask == 1 && !memcmp(was, &sets[1], sizeof was) && set_on == 0 && strstr(status, "over scene 2"),
                      "over another scene: not asked (%d, %s)", keep_ask, status);
                hr_press(B_NO), hr_run(5);
                CHECK(keep_ask < 0 && set_on == 0, "NO: still asked (%d)", keep_ask);
                sk_keep(11), sk_keep(11);
                CHECK(keep_ask < 0 && set_on == 1, "KEEP + the key again: not stored (%d, %s)", keep_ask, status);
                sk_launch(10), sk_keep(11), hr_press(B_OK), hr_run(5);
                CHECK(keep_ask < 0 && set_on == 1, "OK: not stored (%d, %s)", keep_ask, status);
                sk_launch(10), sk_keep(11);
                v = slots[S_ENGINE].value[c2];
                hr_turn(ENC_2, v > 0.5f ? -2 : 2), hr_run(5);
                CHECK(keep_ask < 0 && set_on == 0, "a knob did not drop the question (%d)", keep_ask);
                for (j = 0; j < 5; j++)     /* T1's five used, S1 in scenes 1-3: refining scene 1 */
                    if (j != tracks[0].scene_)  /* overwrites a state the others use */
                        scene_store(j);
                CHECK(tracks[0].changed && tracks[0].scene_ == 0, "the question: T1 changed on S1");
                sk_keep(10);
                CHECK(keep_ask == 0 && strstr(status, "T1 S1 also in scene 2"), "a shared state: not asked (%d, %s)",
                      keep_ask, status);
                hr_press(B_NO), hr_run(5);
                sk_keep(5);                 /* KEEP + state 1: in scenes 2 and 3 */
                CHECK(keep_ask == 8 && strstr(status, "T1 S1"), "KEEP + a state of another scene: not asked (%d, %s)",
                      keep_ask, status);
                sk_keep(5);
                CHECK(keep_ask < 0 && !tracks[0].changed, "KEEP + the state again: not kept (%d, %s)", keep_ask, status);
                keep_ask = 1, set_due = 0, launch(), hr_run(5);
                CHECK(keep_ask < 0, "a launch at the grid did not drop the question (%d)", keep_ask);
                /* a grid line with nothing waiting changes nothing asked about: the question stays
                 * (playing, it was dropped at every bar; the second press asked again and KEEP + OK
                 * kept a scene in a free slot, the user, 2026-11-27) */
                keep_ask = 8, launch_pos = clk.pos, launch(), hr_run(5);
                CHECK(keep_ask == 8, "an empty grid line dropped the question (%d)", keep_ask);
                keep_ask = -1;
                sk_clear(), sk_keep(10);    /* a scene launched over a tweak: the status says BACK */
                hr_turn(ENC_2, 2), hr_run(5), sk_keep(11);
                sk_launch(10), hr_turn(ENC_2, 2), hr_run(5), sk_launch(11);
                CHECK(strstr(status, "scene 2") && strstr(status, "BACK"), "a scene launch that dropped tweaks: %s", status);
                /* refining the playing scene updates an unshared state in place (doesn't burn free states) */
                sk_clear(), sk_keep(10);
                v = slots[S_ENGINE].value[c2];
                hr_turn(ENC_2, v > 0.5f ? -4 : 4), hr_run(5), v = slots[S_ENGINE].value[c2];
                sk_keep(10);                /* still S1, updated in place; S2 still unused */
                CHECK(tracks[0].scene_ == 0 && !tracks[0].scenes_[1].used && !tracks[0].changed
                      && tracks[0].scenes_[0].v[S_ENGINE][c2] == v && strstr(status, "T1 S1 updated"),
                      "refine current scene in place: state %u, S2 used %u (%s)", tracks[0].scene_ + 1,
                      tracks[0].scenes_[1].used, status);
                /* KEEP + OK updates current scene in place */
                hr_turn(ENC_2, v > 0.5f ? -4 : 4), hr_run(5), v = slots[S_ENGINE].value[c2];
                hr_down(B_KEEP), hr_press(B_OK), hr_up(B_KEEP), hr_run(5);
                CHECK(tracks[0].scene_ == 0 && !tracks[0].scenes_[1].used && !tracks[0].changed
                      && tracks[0].scenes_[0].v[S_ENGINE][c2] == v && strstr(status, "scene 1 stored"),
                      "KEEP + OK: state %u, S2 used %u (%s)", tracks[0].scene_ + 1, tracks[0].scenes_[1].used, status);
                /* relaunching the same state / scene recalls stored state (drops tweaks, BACK restores) */
                hr_turn(ENC_2, v > 0.5f ? -4 : 4), hr_run(5);
                CHECK(slots[S_ENGINE].value[c2] != v && tracks[0].changed, "relaunch setup");
                sk_launch(10);              /* relaunch scene 1 -> T1 still S1, tweaks dropped */
                CHECK(slots[S_ENGINE].value[c2] == v && !tracks[0].changed && strstr(status, "BACK"),
                      "relaunch same scene: %g (want %g), %s", slots[S_ENGINE].value[c2], v, status);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                CHECK(slots[S_ENGINE].value[c2] != v && tracks[0].changed, "BACK after same-scene relaunch");
                sk_launch(5);               /* relaunch state 1 directly -> tweaks dropped */
                CHECK(slots[S_ENGINE].value[c2] == v && !tracks[0].changed && strstr(status, "state 1")
                      && strstr(status, "BACK"), "relaunch same state: %g (want %g), %s",
                      slots[S_ENGINE].value[c2], v, status);
                /* KEEP + different state switches to it, clears *, marks + (off-scene); BACK restores */
                sk_launch(10);              /* back on scene 1 (deviated cleared) */
                hr_turn(ENC_2, v > 0.5f ? -4 : 4), hr_run(5);
                sk_keep(6);                 /* KEEP + S2 while on S1* in scene 1 */
                CHECK(tracks[0].scene_ == 1 && !tracks[0].changed && tracks[0].deviated,
                      "KEEP + S2: state %u chg %u dev %u", tracks[0].scene_ + 1, tracks[0].changed, tracks[0].deviated);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                CHECK(tracks[0].scene_ == 0 && tracks[0].changed && !tracks[0].deviated,
                      "BACK after KEEP + S2: state %u chg %u dev %u", tracks[0].scene_ + 1, tracks[0].changed, tracks[0].deviated);
                /* unstored track: saving song doesn't create S1; launching empty S1 creates it; set_on persists */
                sk_clear();
                CHECK(cfg_write("1:/NOSTATE.CFG", 0) && cfg_load("1:/NOSTATE.CFG"), "no-state save/load");
                load_all(), hr_run(5);
                CHECK(!tracks[0].scenes_[0].used && set_on < 0, "song save created S1 or set_on (%u, %d)",
                      tracks[0].scenes_[0].used, set_on);
                sk_launch(5);               /* TRACKS + S1 on unstored track: creates S1 */
                CHECK(tracks[0].scenes_[0].used && tracks[0].scene_ == 0, "launch empty S1 did not create it");
                sk_keep(10), sk_keep(11);   /* scenes 1 and 2, scene 2 active */
                CHECK(set_on == 1 && cfg_write("1:/NOSTATE.CFG", 0), "set_on save");
                set_on = -1;
                CHECK(cfg_load("1:/NOSTATE.CFG") && set_on == 1, "set_on not restored (%d)", set_on);
                load_all(), hr_run(5);
                f_unlink("1:/NOSTATE.CFG");
                ui.focus = fo;
                sk_restore();
            }
            {                               /* the review's: a table's row turned, shift + TYPE's level,
                                             * a module's clamp in a recall, a hand morph */
                int mf = slots[S_MIDI].file;
                unsigned fo = ui.focus, j, a, b;
                sk_save();
                sk_clear();
                slots[S_MIDI].file = find_file("lanes", MOD_MIDI), slots[S_MIDI].nvalues = 0;
                CHECK(slots[S_MIDI].file >= 0 && load_slot(S_MIDI) && slot_table_on(&slots[S_MIDI], 1), "review: lanes");
                ui.focus = ST_SOURCE, slots[S_MIDI].param_page = 1;     /* rhythm, lane 1 */
                hr_run(2), tracks[0].changed = 0;
                hr_turn(ENC_2, 1), hr_run(5);
                CHECK(tracks[0].changed, "review: a table's row turned did not mark (%s)", status);
                tracks[0].changed = 0;
                level(ST_VOICE, -3);
                CHECK(tracks[0].changed, "review: shift + TYPE's level did not mark");
                for (j = 0; j < slots[S_MIDI].nvalues && strcmp(slots[S_MIDI].desc->params[j].name, "1 steps"); j++)
                    ;
                CHECK(j + 1 < slots[S_MIDI].nvalues, "review: lanes has no \"1 steps\"");
                a = tracks[0].scene_, b = (a + 1) % 5;
                slot_set(S_MIDI, j, 16), slots[S_MIDI].value[j] = 16;
                slot_set(S_MIDI, j + 1, 8), slots[S_MIDI].value[j + 1] = 8, hr_run(2);
                scene_store(a), scene_store(b);
                slot_set(S_MIDI, j, 4), slots[S_MIDI].value[j] = 4, hr_run(2);   /* (beats clamped to 4) */
                scene_store(b);
                sk_launch(5 + a), sk_launch(5 + b);
                CHECK(slots[S_MIDI].value[j] == 4 && !tracks[0].changed, "review: a recall's clamp marked T1 changed (%g)",
                      slots[S_MIDI].value[j]);
                sk_clear();                 /* a hand morph to a scene: what plays is its state */
                sk_keep(10);
                hr_turn(ENC_2, 2), hr_run(5), sk_keep(11);
                sk_launch(10), hr_turn(ENC_2, 2), hr_run(5);
                CHECK(tracks[0].changed && tracks[0].scene_ == 0, "review: morph set-up");
                hr_down(B_TRACKS), hr_key_down(sk_kb[11]), hr_turn(ENC_2, 40), hr_run(5);
                hr_key_up(sk_kb[11]), hr_up(B_TRACKS), hr_run(5), hr_press(B_OK), hr_run(5);
                CHECK(tracks[0].scene_ == 1 && !tracks[0].changed, "review: after a hand morph: state %u, changed %u (%s)",
                      tracks[0].scene_ + 1, tracks[0].changed, status);
                slots[S_MIDI].file = mf, slots[S_MIDI].nvalues = 0, load_slot(S_MIDI);
                ui.focus = fo;
                sk_restore();
            }
        }
        hr_midi_in(0xB0, 123, 0);
        {   /* SET, a track held: 1-4 are its sound, its VOICE's page 1 (2.7). The performance controls
             * that were there, and their checks, went in phase 6 (D11, 4.2). */
            struct slot *e2 = &tracks[1].slots_[S_ENGINE];
            struct slot c2 = *e2;
            int i0;
            c2.param_page = 0, i0 = e2->mem ? slot_cell(&c2, 0) : -1;
            CHECK(i0 >= 0, "T2's VOICE has no knob 1 on page 1");
            if (i0 >= 0) {
                float v0 = e2->value[i0];
                unsigned pg = e2->param_page;
                face(UI_SET_FACE), hr_run(5);
                hr_down(BTN_ENVELOPE), hr_run(5);
                hr_turn(ENC_1, v0 > (e2->desc->params[i0].min + e2->desc->params[i0].max) / 2 ? -3 : 3), hr_run(20);
                CHECK(e2->value[i0] != v0 && e2->param_page == pg && focus_track == 0,
                      "SET, T2 held + encoder 1: its %s %g (was %g)", e2->desc->params[i0].name, e2->value[i0], v0);
                CHECK(strstr(sc_sig[6], e2->desc->params[i0].name) != 0, "SET, T2 held: knob 1 not its %s: %s",
                      e2->desc->params[i0].name, sc_sig[6]);
                hr_up(BTN_ENVELOPE), hr_run(5);
                CHECK(!tracks[1].muted, "SET: T2 muted by a hold that turned");
                face(UI_SOUND_FACE), hr_run(20);
                track_use(1), slot_set(S_ENGINE, (unsigned)i0, v0), track_use(0);
            }
            {                               /* SET: encoder 4 is T5's level */
                float l5 = tracks[4].level;
                face(UI_SET_FACE), hr_turn(ENC_1 + 3, -4), hr_run(20);
                CHECK(tracks[4].level < l5 && strstr(status, "T5 level"), "SET: encoder 4 not T5's level (%s)", status);
                face(UI_SOUND_FACE), hr_run(20);
                tracks[4].level = l5;
                CHECK(!tracks[0].muted, "SET: T1 muted");
            }
            {                               /* MIX's first page: the focused track's level, sends, pan */
                float l = trk->level, pn = trk->pan, l2 = tracks[1].level;
                unsigned pg = mix_page;
                int so = set_paged;
                mix_page = 0, set_paged = 0;
                turn(S_MIX, 0, -1, 4), turn(S_MIX, 3, 1, 4);
                CHECK(trk->level < l && trk->pan > pn && tracks[1].level == l2, "MIX level page: %g %g", trk->level, trk->pan);
                trk->level = l, trk->pan = pn, mix_page = pg, set_paged = so;
            }
        }
        {                                   /* seq: 64 steps, the grid's edit page, x2, kept in a patch */
            unsigned t = trk - tracks, f;
            struct slot *sq;
            CHECK(t == 0, "seq test: on track %u", t);
            for (f = 0; f < nfiles && strcmp(files[f].title, "seq"); f++)
                ;
            CHECK(f < nfiles, "seq test: no seq module");
            int was_f = slots[S_MIDI].file;
            slots[S_MIDI].file = (int)f, slots[S_MIDI].nvalues = 0;
            reload_all();
            sq = &slots[S_MIDI];
            CHECK(sq->nvalues == SEQ_RMODE + 1 && slot_is_seq(S_MIDI), "seq: %u values", sq->nvalues);
            {                               /* the one record act (PLAN 2.4), on the record seam */
                float g0 = mix[X_GRID];
                unsigned i, n, j;
#define UNTIL(c, ms) for (n = 0; !(c) && n < (ms) / 10; n++) hr_run(10)
                if (ui.running)
                    play_stop(), hr_run(50);
                CHECK(sq->value[SEQ_LEN] == 0, "a new seq's length: %g, not rec (0)", sq->value[SEQ_LEN]);
                hr_press(B_REC), hr_run(5);     /* stopped: armed */
                CHECK(strstr(status, "ARMED | PLAY") && rec_state(0) == MOD_RS_ARMED && ui.rec == 1 && ui.ntaps == 0,
                      "REC stopped: %s, state %u, LED %u (%u taps)", status, rec_state(0), ui.rec, ui.ntaps);
                hr_press(B_REC), hr_run(5);     /* again: not after all */
                CHECK(strstr(status, "REC off") && rec_state(0) == MOD_RS_IDLE && ui.rec == 0, "REC again: %s, %u",
                      status, rec_state(0));
                hr_press(B_REC), play_stop(), hr_run(50);   /* armed, PLAY: an empty seq's first take, */
                CHECK(!mix[X_CLICK] || strstr(status, "count-in"), "PLAY armed: no count-in (%s)", status);
                UNTIL(rec_state(0) != MOD_RS_ARMED, 3000);  /* after the count-in (the click on) */
                CHECK(ui.running && rec_state(0) == MOD_RS_RECORDING && ui.rec == 2 && strstr(status, "RECORDING | REC: end at bar"),
                      "PLAY armed: %s, state %u, LED %u", status, rec_state(0), ui.rec);
                CHECK(sq->value[SEQ_LEN] == 16, "recording: the length its first bar, %g (64 shown before)", sq->value[SEQ_LEN]);
                hr_key_down(2), hr_run(60), hr_key_up(2);
                hr_down(B_NO), hr_run(100);     /* NO held while recording: what passes is wiped */
                CHECK(strstr(status, "wipe") && rec_wiping == 1, "NO held: %s", status);
                hr_up(B_NO), hr_run(5);         /* let go with nothing else: a tap, the wipe undone (D22) */
                CHECK(!rec_wiping && rec_state(0) == MOD_RS_RECORDING && !strstr(status, "nothing to call off"),
                      "NO let go: %s, state %u", status, rec_state(0));
                hr_press(B_REC), hr_run(5);     /* the first take ends at the end of its bar (a dub then) */
                CHECK(strstr(status, "ends with the bar") && rec_state(0) == MOD_RS_RECORDING, "REC to end: %s", status);
                hr_press(B_REC), hr_run(5);     /* a double tap: no dub after it (the user, round 3) */
                CHECK(strstr(status, "no dub") && rec_state(0) == MOD_RS_RECORDING, "REC twice: %s", status);
                UNTIL(rec_state(0) != MOD_RS_RECORDING, 3000);
                CHECK(rec_state(0) == MOD_RS_IDLE && strstr(status, "T1 take: 16 steps  BACK"), "the first take: %s, %u",
                      status, rec_state(0));
                for (i = n = 0; i < 16; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(n == 1 && sq->value[SEQ_LEN] == 16, "the first take: %u notes, length %g", n, sq->value[SEQ_LEN]);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);    /* BACK: the take */
                for (i = n = 0; i < 16; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(strstr(status, "back: T1's take") && !n && sq->value[SEQ_LEN] == 0, "BACK after a take: %s, %u notes, length %g",
                      status, n, sq->value[SEQ_LEN]);
                /* A first take ended with one REC goes on as a dub, like the looper (the user, round 3);
                 * a double tap ends that now, and BACK takes back the take and the dub at once. */
                mix[X_GRID] = 0;
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_RECORDING, "a first take, playing: %u", rec_state(0));
                hr_key_down(5), hr_run(60), hr_key_up(5), hr_run(300);
                hr_press(B_REC), hr_run(5);
                UNTIL(rec_state(0) != MOD_RS_RECORDING, 3000);
                CHECK(rec_state(0) == MOD_RS_DUBBING && sq->value[SEQ_RMODE] < 0.5f && strstr(status, "DUBBING | REC: end")
                      && ui.rec == 3, "after a first take: %s, %u, LED %u", status, rec_state(0), ui.rec);
                hr_run(500);
                hr_press(B_REC), hr_run(5), hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_IDLE && sq->value[SEQ_RMODE] < 0.5f, "its dub double tapped: %s, %u",
                      status, rec_state(0));
                for (i = n = 0; i < 16; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(n == 1 && sq->value[SEQ_LEN] == 16, "the take and dub: %u notes, length %g", n, sq->value[SEQ_LEN]);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                CHECK(strstr(status, "back: T1's take") && sq->value[SEQ_LEN] == 0, "BACK after take + dub: %s, length %g",
                      status, sq->value[SEQ_LEN]);
                {   /* a first take left open: its last bar before the most (64 steps) counts down in
                     * the status line's alert, then it ends with no dub (the owner, 2026-12-01) */
                    unsigned seen = 0, last = 0;
                    hr_run(UI_DOUBLE + 10);
                    hr_press(B_REC), hr_run(5);
                    CHECK(rec_state(0) == MOD_RS_RECORDING, "the most: a first take (%u)", rec_state(0));
                    hr_key_down(5), hr_run(60), hr_key_up(5);
                    for (i = 0; i < 20000 && rec_state(0) == MOD_RS_RECORDING; i++) {
                        hr_run(1);
                        if (status[0] == 2 && strstr(status, "LAST BAR"))
                            seen++, last = (unsigned)(status[strlen(status) - 1] - '0');
                    }
                    hr_run(5);
                    CHECK(seen && last == 1 && rec_state(0) == MOD_RS_IDLE && sq->value[SEQ_LEN] == 64 && strstr(status, "64 steps"),
                          "the most: countdown seen %u (last %u), state %u, length %g, '%s'", seen, last, rec_state(0),
                          sq->value[SEQ_LEN], status);
                    hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                }
                mix[X_GRID] = 2;                /* playing, on the bar: REC waits for it */
                hr_press(B_REC), hr_run(5);
                CHECK(strstr(status, "ARMED | at the grid") && trk->rec_due == MOD_REC_START && ui.rec == 1 && ui.waits,
                      "REC playing: %s", status);
                hr_press(B_NO), hr_run(5);      /* NO: called off */
                CHECK(!trk->rec_due && rec_state(0) == MOD_RS_IDLE, "NO: the take still waits (%u)", rec_state(0));
                seq_set(SEQ_STEP + 3, 64 + 2048);   /* with a step: an overdub, at once (the owner, 2026-12-01:
                                                     * a dub with nothing played costs nothing, so no wait) */
                CHECK(rec_has_loop(0), "a seq with a step: no loop to dub over");
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_DUBBING && strstr(status, "DUBBING | REC: end") && !trk->rec_due, "dub at once: %s, %u",
                      status, rec_state(0));
                hr_press(B_REC), hr_run(5);     /* REC: the end, on the grid; again quickly: now */
                CHECK(trk->rec_due == MOD_REC_END && strstr(status, "DUBBING | ends at grid") && rec_state(0) == MOD_RS_DUBBING,
                      "REC dubbing: %s", status);
                hr_press(B_REC), hr_run(5);     /* a double tap: now */
                CHECK(rec_state(0) == MOD_RS_IDLE && strstr(status, "REC off") && !trk->rec_due, "REC twice: %s, %u",
                      status, rec_state(0));
                rec_replace = 1;                /* replace waits for the grid (it wipes); a double tap: now */
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_ARMED && trk->rec_due == MOD_REC_START && strstr(status, "at the grid"),
                      "replace: not waiting for the grid (%u, %s)", rec_state(0), status);
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_DUBBING && sq->value[SEQ_RMODE] > 0.5f && !trk->rec_due,
                      "replace double tapped: not now (%u, mode %g, %s)", rec_state(0), sq->value[SEQ_RMODE], status);
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5), hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_IDLE, "replace: a double tap didn't end it (%u)", rec_state(0));
                rec_replace = 0, hr_run(UI_DOUBLE + 10);
                mix[X_GRID] = 0;                /* the grid now: at once; stopping ends a take */
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_DUBBING, "REC, grid now: %u", rec_state(0));
                play_stop(), hr_run(50);
                CHECK(!ui.running && rec_state(0) == MOD_RS_IDLE, "stopped: the take went on (%u)", rec_state(0));
                hr_press(B_REC), hr_run(5);     /* armed, the first key starts it all */
                hr_key_down(4), hr_run(50);
                CHECK(ui.running && rec_state(0) == MOD_RS_DUBBING, "the first key: running %d, %u", ui.running, rec_state(0));
                hr_key_up(4), hr_run(5);
                CHECK(sq->value[SEQ_STEP] != (float)(60 + 128 + 2048) && ((unsigned)sq->value[SEQ_STEP] >> 7 & 3) == 0,
                      "the first key: not on step 1 (%g)", sq->value[SEQ_STEP]);
                play_stop(), hr_run(50);
                /* NO held while REC is armed: wipes from the downbeat once REC starts */
                seq_set(SEQ_LEN, 4);
                for (i = 0; i < 4; i++)
                    seq_set(SEQ_STEP + i, 60 + i + 2048);
                mix[X_GRID] = 2;
                play_stop(), hr_run(5);
                rec_replace = 1;                /* (a start that waits for the grid: a replace; a dub starts at once) */
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_ARMED, "wipe-armed: armed (%u)", rec_state(0));
                hr_down(B_NO), hr_run(5);
                CHECK(strstr(status, "holds into REC"), "wipe-armed status: %s", status);
                UNTIL(rec_state(0) == MOD_RS_DUBBING && rec_wiping == 1, 3000);
                CHECK(rec_wiping == 1 && strstr(status, "wipe: what passes"), "wipe-armed started: %u %s", rec_wiping, status);
                hr_run(600);
                hr_up(B_NO), hr_run(5);
                CHECK(!rec_wiping, "wipe-armed released: %u", rec_wiping);
                for (i = n = 0; i < 4; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(n < 4, "wipe-armed cleared steps (%u left)", n);
                play_stop(), hr_run(50), rec_replace = 0;
                /* REC's mode (the owner, 2026-12-01): NO + REC flips replace / dub for every take,
                 * recording or not (not saved: a start is dub); a take over steps records in it. Replace
                 * wipes what passes, every pass, until REC ends it (it no longer turns to dub itself). */
                seq_set(SEQ_LEN, 4);
                for (i = 0; i < 4; i++)
                    seq_set(SEQ_STEP + i, 60 + i + 2048);
                sq->param_page = 3;
                CHECK(slot_cell(sq, 2) != SEQ_RMODE, "seq page 4 knob 3 still rec mode");
                seq_set(SEQ_RMODE, 1);          /* (a song's old value: the take is dub all the same) */
                mix[X_GRID] = 0;
                CHECK(!rec_replace, "REC's mode: a start is not dub");
                play_stop(), hr_run(5);
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_DUBBING && strstr(status, "DUBBING | REC: end") && sq->value[SEQ_RMODE] < 0.5f
                      && ui.rec == 3, "dub start: %s (rmode %g, LED %u)", status, sq->value[SEQ_RMODE], ui.rec);
                hr_down(B_NO), hr_press(B_REC), hr_up(B_NO), hr_run(5);     /* NO + REC: replace, at once */
                CHECK(rec_replace && rec_state(0) == MOD_RS_DUBBING && sq->value[SEQ_RMODE] > 0.5f && strstr(status, "replace")
                      && ui.rec == 2, "NO + REC dubbing: replace (%u, rmode %g, LED %u, '%s')", rec_state(0), sq->value[SEQ_RMODE],
                      ui.rec, status);
                hr_run(1500);                   /* three loops of 0.5 s, nothing played: all wiped, still replace */
                for (i = n = 0; i < 4; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(n == 0 && sq->value[SEQ_RMODE] > 0.5f, "replace: %u steps left, rmode %g", n, sq->value[SEQ_RMODE]);
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_IDLE, "replace: REC did not end it (%u) '%s'", rec_state(0), status);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                for (i = n = 0; i < 4; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(n == 4, "BACK restored after replace (%u)", n);
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5);         /* replace now: a take starts in it */
                CHECK(rec_state(0) == MOD_RS_DUBBING && sq->value[SEQ_RMODE] > 0.5f && strstr(status, "REPLACING"),
                      "a take in replace: %u %g '%s'", rec_state(0), sq->value[SEQ_RMODE], status);
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5);
                hr_down(B_TRACKS), hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
                hr_down(B_NO), hr_press(B_REC), hr_up(B_NO), hr_run(5);     /* stopped too: back to dub */
                CHECK(!rec_replace && strstr(status, "dub"), "NO + REC: back to dub ('%s')", status);
                play_stop(), hr_run(50);
                /* NO held (wiping) + REC while dubbing: the mode flips, the take goes on, and what NO
                 * wiped before REC came comes back (as BACK's pair); nothing cleared */
                play_stop(), hr_run(UI_DOUBLE + 10);
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_DUBBING, "wipe+REC: recording (%u)", rec_state(0));
                hr_down(B_NO), hr_run(300);
                hr_press(B_REC), hr_run(5);
                hr_up(B_NO), hr_run(5);
                for (i = n = 0; i < 4; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(rec_state(0) == MOD_RS_DUBBING && rec_replace && n == 4 && sq->value[SEQ_LEN] == 4,
                      "wipe+REC: %u, replace %u, %u steps, length %g '%s'", rec_state(0), rec_replace, n, sq->value[SEQ_LEN], status);
                hr_down(B_NO), hr_press(B_REC), hr_up(B_NO), hr_run(5);     /* (back to dub) */
                hr_run(UI_DOUBLE + 10), hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_IDLE, "wipe+REC: REC didn't end it (%u)", rec_state(0));
                hr_run(UI_DOUBLE + 10);         /* (the next REC: not a double tap of that one) */
                /* NO held + a knob, dubbing: that knob's lane cleared, and the notes the NO's wipe
                 * passed meanwhile come back (the user, 2026-11-30: it cleared the notes too) */
                hr_press(B_REC), hr_run(5);
                CHECK(rec_state(0) == MOD_RS_DUBBING, "NO + a knob: dubbing (%u)", rec_state(0));
                for (i = j = 0; i < 4; i++)
                    j += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                lane_clear(&trk->lanes_, 0), trk->lanes_.tgt[0] = (uint16_t)tgt(S_ENGINE, 0), trk->lanes_.v[0][0] = 10;
                hr_down(B_NO), hr_run(1500);
                for (i = n = 0; i < 4; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(rec_wiping == 1 && j && n < j, "NO held dubbing: no wipe (%u notes of %u; %s)", n, j, status);
                CHECK(lane_no_turn(S_ENGINE, 0) && !trk->lanes_.tgt[0], "NO + a knob dubbing: the lane kept");
                hr_up(B_NO), hr_run(5);
                for (i = n = 0; i < 4; i++)
                    n += !((unsigned)sq->value[SEQ_STEP + i] >> 7 & 3);
                CHECK(n == j && !rec_wiping && rec_state(0) == MOD_RS_DUBBING, "NO + a knob dubbing: %u notes of %u left, "
                      "wiping %u, state %u (%s)", n, j, rec_wiping, rec_state(0), status);
                {                           /* recording, the grid's page follows the playhead (the
                                             * user, 2026-11-30); not recording, it stays on the step edited */
                    struct shuttle_view gv;
                    sq->value[SEQ_LEN] = 32, slot_set(S_MIDI, SEQ_LEN, 32);
                    trk->seq_cur = 2;
                    UNTIL(sq->desc->pos(sq->mem, 0) >= 20, 3000);
                    memset(&gv, 0, sizeof gv), view_seq(&gv, sq);
                    CHECK(gv.seq_pos >= 16 && gv.seq_cur / 16 == 1, "recording: the grid on page %u, the playhead at %d",
                          gv.seq_cur / 16 + 1, gv.seq_pos);
                    hr_press(B_REC), hr_run(5), hr_press(B_REC), hr_run(5);     /* (a double tap: off) */
                    CHECK(rec_state(0) == MOD_RS_IDLE, "page follow: REC off (%u)", rec_state(0));
                    UNTIL(sq->desc->pos(sq->mem, 0) >= 20, 3000);
                    memset(&gv, 0, sizeof gv), view_seq(&gv, sq);
                    CHECK(gv.seq_pos >= 16 && gv.seq_cur == 2, "not recording: the grid at %u, not the step edited", gv.seq_cur);
                    sq->value[SEQ_LEN] = 4, slot_set(S_MIDI, SEQ_LEN, 4);
                }
                play_stop(), hr_run(50);
                /* Live keys through a mute on a track with seq: seq silent, live key heard */
                tracks[0].live_mute = 1, mute_apply(0);
                play_stop(), hr_run(400);
                hr_peak = 0, hr_run(400);
                CHECK(hr_peak < 1e-4, "muted seq still sounded (%g)", hr_peak);
                hr_key_down(4), hr_run(100);
                CHECK(hr_peak > 1e-3, "live key through muted seq was silent (%g)", hr_peak);
                hr_key_up(4), hr_run(50);
                tracks[0].live_mute = 0, mute_apply(0);
                play_stop(), hr_run(50);
                /* the same with MIX fade: the level fades to the mute, a live key opens it again
                 * (review 2026-11-22: the key passed the gate at level 0) */
                track_use(0), mix[X_FADE] = 0.2f, track_use(focus_track);
                tracks[0].live_mute = 1, mute_apply(0);
                play_stop(), hr_run(800);       /* faded out */
                hr_peak = 0, hr_run(400);
                CHECK(hr_peak < 1e-4, "muted, faded seq still sounded (%g)", hr_peak);
                hr_key_down(4), hr_run(100);
                CHECK(hr_peak > 1e-3, "live key through a faded mute was silent (%g)", hr_peak);
                hr_key_up(4), hr_run(50);
                tracks[0].live_mute = 0, mute_apply(0);
                track_use(0), mix[X_FADE] = 0, track_use(focus_track);
                /* and with no source playing (seq bypassed: a track played from the keys alone, as
                 * live drums on wavedrum): the mute lets the keys through as well (the user,
                 * 2026-11-23: "I thought we agreed that you could play a muted track") */
                ui.bypass |= 1u << S_MIDI;
                tracks[0].live_mute = 1, mute_apply(0);
                hr_run(400), hr_peak = 0;
                hr_key_down(4), hr_run(100);
                CHECK(hr_peak > 1e-3, "live key through a mute, no source: silent (%g)", hr_peak);
                hr_key_up(4), hr_run(50);
                tracks[0].live_mute = 0, mute_apply(0);
                ui.bypass &= ~(1u << S_MIDI);
                play_stop(), hr_run(50);
                /* on batteries "quiet" is no sound, no transport and no notes out: a set driving only
                 * external synths isn't switched off (review 2026-11-22) */
                {
                    uint32_t was = blk_n;
                    pwr_out_blk = 0, out_peak = 0;
                    blk_n = 700u * 750u;
                    ui.running = 1, pwr_poll_blk = 0, pwr_service();
                    CHECK(pwr_out_blk == blk_n, "pwr: the transport running counts as playing (%u)", (unsigned)pwr_out_blk);
                    ui.running = 0, pwr_out_blk = 0;
                    out_send(0x90, 60, 100), out_send(0x80, 60, 0);
                    CHECK(pwr_out_blk == blk_n, "pwr: a note out counts as playing (%u)", (unsigned)pwr_out_blk);
                    blk_n = was, pwr_out_blk = was, pwr_poll_blk = was;
                }
                /* Battery power saving: AC full/no-off, battery 15% dim -> 80% dim over 3 min, 10m quiet / 1h idle off */
                {
                    int off = 0;
                    /* on outside power (the jack, or a computer's USB): off only after 8 h untouched and
                     * 10 min quiet (the user, 2026-11-30: it went off "even on AC power") */
                    CHECK(pwr_step(0, PWR_OFF_EXT_S, 9999, 9999, &off) == PWR_BL_FULL && !off, "pwr AC: full, on at 9999 s");
                    CHECK(pwr_step(0, PWR_OFF_EXT_S, 8 * 3600 - 1, 9 * 3600, &off) == PWR_BL_FULL && !off, "pwr AC: on under 8 h");
                    CHECK(pwr_step(0, PWR_OFF_EXT_S, 8 * 3600, 600, &off) == PWR_BL_FULL && off, "pwr AC: off at 8 h untouched, quiet");
                    CHECK(pwr_step(0, PWR_OFF_EXT_S, 9 * 3600, 10, &off) == PWR_BL_FULL && !off, "pwr AC: on at 9 h untouched, playing");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 0, 0, &off) == PWR_BL_BAT && !off, "pwr bat 0s: 15%% dim");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 90, 0, &off) == (PWR_BL_BAT + PWR_BL_MIN + 1) / 2 && !off, "pwr bat 90s: midpoint");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 180, 0, &off) == PWR_BL_MIN && !off, "pwr bat 180s: 80%% dim floor");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 599, 599, &off) == PWR_BL_MIN && !off, "pwr bat 599s quiet: still on");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 600, 600, &off) == PWR_BL_MIN && off, "pwr bat 600s quiet: auto off");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 600, 10, &off) == PWR_BL_MIN && !off, "pwr bat 600s playing: stays on");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 3599, 0, &off) == PWR_BL_MIN && !off, "pwr bat 3599s playing: stays on");
                    CHECK(pwr_step(1, PWR_OFF_EXT_S, 3600, 0, &off) == PWR_BL_MIN && off, "pwr bat 3600s playing: auto off");
                    /* the setting and the computer (the owner, 2026-12-02): auto off on outside power
                     * off, 1, 2, 4 or 8 h (8 h at first); never while a computer has the USB port; on
                     * batteries the hour stays whatever it says */
                    CHECK(X_AUTO_OFF >= X_GLOBAL && mix_params[X_AUTO_OFF].def == 4
                          && !strcmp(mix_label(X_AUTO_OFF, 0), "off") && !strcmp(mix_label(X_AUTO_OFF, 1), "1 h")
                          && !strcmp(mix_label(X_AUTO_OFF, 4), "8 h"), "pwr: the auto off setting");
                    {
                        unsigned k, in = 0;
                        for (k = 0; k < sizeof set_list; k++)
                            in |= set_list[k] == X_AUTO_OFF;
                        CHECK(in, "pwr: auto off on the set's list");
                    }
                    CHECK(pwr_ext_s(0, 4) == 8 * 3600 && pwr_ext_s(0, 3) == 4 * 3600 && pwr_ext_s(0, 2) == 2 * 3600
                          && pwr_ext_s(0, 1) == 3600 && pwr_ext_s(0, 0) == 0, "pwr: the setting's hours");
                    CHECK(pwr_ext_s(1, 4) == 0 && pwr_ext_s(1, 1) == 0, "pwr: a computer: never");
                    CHECK(pwr_step(0, 0, 99 * 3600, 99 * 3600, &off) == PWR_BL_FULL && !off, "pwr AC, never: on at 99 h");
                    CHECK(pwr_step(0, 3600, 3600, 600, &off) == PWR_BL_FULL && off, "pwr AC, 1 h: off at 1 h, quiet");
                    CHECK(pwr_step(0, 3600, 3599, 600, &off) == PWR_BL_FULL && !off, "pwr AC, 1 h: on under it");
                    CHECK(pwr_step(1, 0, 3600, 0, &off) == PWR_BL_MIN && off, "pwr bat, the setting off: the hour stays");
                }
                mix[X_GRID] = g0;
                for (i = 0; i < SEQ_MAX; i++)   /* (a new seq's again, for what follows) */
                    seq_set(SEQ_STEP + i, 60 + 128 + 2048), seq_set(SEQ_CHORD + i, 0), seq_set(SEQ_TIME + i, 0);
                seq_set(SEQ_LEN, 16);
#undef UNTIL
            }
            sq->param_page = 2;
            seq_set(SEQ_LEN, 0), trk->seq_cur = 0;     /* "rec": a step by hand sets the length it is in */
            seq_turn(1, 1);
            CHECK(sq->value[SEQ_LEN] == 16 && sq->value[8] == (float)(60 + 2048), "a step on rec: length %g", sq->value[SEQ_LEN]);
            seq_set(SEQ_STEP, 60 + 128 + 2048);
            seq_set(SEQ_LEN, 1), seq_turn(3, -1);
            CHECK(sq->value[SEQ_LEN] == 0, "length 1 down, empty: rec (%g)", sq->value[SEQ_LEN]);
            seq_set(SEQ_LEN, 4), trk->seq_cur = 0;
            seq_turn(1, 1);                 /* a note from the rest */
            CHECK(sq->value[8] == (float)(60 + 2048), "note from rest %g", sq->value[8]);
            seq_turn(1, 2);
            CHECK(((unsigned)sq->value[8] & 127) == 62, "note up %g", sq->value[8]);
            seq_set(8, (float)(60 + 2048 + 8192 * 68));     /* C4 to G4: the chord moves whole */
            seq_turn(1, 2);
            CHECK(sq->value[8] == (float)(62 + 2048 + 8192 * 70), "chord up %g", sq->value[8]);
            seq_set(8, (float)(48 + 2048 + 8192 * 85)), seq_set(SEQ_CHORD, (float)(1 << 3 | 1 << 6 | 1 << 16 | 1 << 19));
            mix[X_VOICES] = 8, seq_turn(0, 1), seq_turn(0, -1);    /* to a chord step: its notes, by hand */
            CHECK(!strcmp(status, "C3 E3 G3 | E5 G5 C6"), "chord status '%s'", status);
            mix[X_VOICES] = 4, seq_turn(0, 1), seq_turn(0, -1);    /* fewer voices: said */
            CHECK(!strcmp(status, "6>4v: C3 E3 G3 | E5 G5 C6"), "chord status, 4 voices '%s'", status);
            mix[X_VOICES] = mix_params[X_VOICES].def;
            seq_set(SEQ_CHORD, 0);
            seq_set(8, (float)(62 + 2048));
            seq_turn(2, 1);
            CHECK(seq_kind((unsigned)sq->value[8]) == 2, "kind: accent");
            seq_turn(2, 3);
            CHECK(seq_kind((unsigned)sq->value[8]) == 5, "kind: tie");
            seq_turn(2, -1), seq_turn(2, -1), seq_turn(2, -1);
            CHECK(seq_kind((unsigned)sq->value[8]) == 2, "kind: back to accent");
            seq_turn(0, -1);
            CHECK(trk->seq_cur == 3, "cursor wraps in the length: %u", trk->seq_cur);
            {                               /* step entry (PLAN 2.4, D6, D13): stopped, on the step page,
                                             * the keys sound the step; with REC lit they write it */
                int w;
                unsigned n0 = (unsigned)(UI_LOWEST + 12 * ui.octave + ui.transpose + ui_key_semitone(0, &w)), n4, n2, i;
                float keep[8];
                unsigned f0 = ui.focus;
                n4 = (unsigned)(UI_LOWEST + 12 * ui.octave + ui.transpose + ui_key_semitone(4, &w));
                n2 = (unsigned)(UI_LOWEST + 12 * ui.octave + ui.transpose + ui_key_semitone(2, &w));
                for (i = 0; i < 8; i++)
                    keep[i] = sq->value[SEQ_STEP + i], seq_set(SEQ_STEP + i, 60 + 128 + 2048);
                seq_set(SEQ_LEN, 8), trk->seq_cur = 0;
                if (ui.running)
                    play_stop(), hr_run(50);
                ui.focus = ST_SOURCE;
                CHECK(step_page(), "step entry: not the step page");
                hr_key_down(0), hr_run(5), hr_key_up(0), hr_run(5);     /* REC unlit: heard, not written (E4) */
                CHECK(sq->value[SEQ_STEP] == (float)(60 + 128 + 2048) && trk->seq_cur == 0, "REC unlit: step 1 %g",
                      sq->value[SEQ_STEP]);
                hr_press(B_REC), hr_run(5);
                CHECK(step_entry() && !ui.running, "REC on the step page: no step entry (%u)", rec_state(0));
                hr_key_down(0), hr_run(5), hr_key_up(0), hr_run(5);     /* a key: the step, the cursor on */
                CHECK(sq->value[SEQ_STEP] == (float)(n0 + 2048) && trk->seq_cur == 1 && !ui.running,
                      "step entry: step 1 %g, cursor %u", sq->value[SEQ_STEP], trk->seq_cur);
                hr_key_down(0), hr_key_down(4), hr_run(5), hr_key_up(0), hr_run(5);  /* a chord: at its last key */
                CHECK(sq->value[SEQ_STEP + 1] == (float)(60 + 128 + 2048) && trk->seq_cur == 1, "a chord: written early %g",
                      sq->value[SEQ_STEP + 1]);
                hr_key_up(4), hr_run(5);
                CHECK(sq->value[SEQ_STEP + 1] == (float)(n0 + 2048 + 8192 * (n4 + 1)) && trk->seq_cur == 2,
                      "a chord: step 2 %g, cursor %u", sq->value[SEQ_STEP + 1], trk->seq_cur);
                seq_turn(0, 1);                 /* moving past: a rest stays */
                CHECK(sq->value[SEQ_STEP + 2] == (float)(60 + 128 + 2048) && trk->seq_cur == 3, "moved past: %g",
                      sq->value[SEQ_STEP + 2]);
                hr_key_down(2), hr_run(5), seq_turn(0, 1), seq_turn(0, 1);  /* held as the cursor moves: ties */
                hr_key_up(2), hr_run(5);
                CHECK(sq->value[SEQ_STEP + 3] == (float)(n2 + 2048) && (((unsigned)sq->value[SEQ_STEP + 4] >> 7 & 3) == 2)
                      && (((unsigned)sq->value[SEQ_STEP + 5] >> 7 & 3) == 2) && trk->seq_cur == 6,
                      "ties: steps 4-6 %g %g %g, cursor %u", sq->value[SEQ_STEP + 3], sq->value[SEQ_STEP + 4],
                      sq->value[SEQ_STEP + 5], trk->seq_cur);
                hr_press(B_REC), hr_run(5);     /* REC off: the keys only sound again */
                hr_key_down(0), hr_run(5), hr_key_up(0), hr_run(5);
                CHECK(sq->value[SEQ_STEP + 6] == (float)(60 + 128 + 2048) && rec_state(0) == MOD_RS_IDLE, "REC off: step 7 %g",
                      sq->value[SEQ_STEP + 6]);
                for (i = 0; i < 8; i++)
                    seq_set(SEQ_STEP + i, keep[i]);
                seq_set(SEQ_LEN, 4), trk->seq_cur = 3, ui.focus = f0;
            }
            seq_turn(0, 1);
            seq_set(SEQ_CHORD, 1 << 4);     /* a chord over step 1: copied with it, and its time */
            seq_set(SEQ_TIME, -5);
            hr_run(500);
            seq_turn(3, 1);
            CHECK(sq->value[SEQ_LEN] == 8 && sq->value[8 + 4] == sq->value[8] && sq->value[SEQ_CHORD + 4] == 1 << 4
                  && sq->value[SEQ_TIME + 4] == -5,
                  "x2: length %g, chord %g, time %g", sq->value[SEQ_LEN], sq->value[SEQ_CHORD + 4], sq->value[SEQ_TIME + 4]);
            seq_turn(3, 1);
            CHECK(sq->value[SEQ_LEN] == 8, "x2 twice in a flick");
            hr_run(500), seq_turn(3, 1), hr_run(500), seq_turn(3, 1), hr_run(500), seq_turn(3, 1), hr_run(500), seq_turn(3, 1);
            CHECK(sq->value[SEQ_LEN] == 64 && sq->value[8 + 60] == sq->value[8], "x2 to 64: %g", sq->value[SEQ_LEN]);
            hr_run(500), seq_turn(3, 1);
            CHECK(sq->value[SEQ_LEN] == 64, "past 64");
            CHECK(cfg_write("1:/SEQ.CFG", 0), "seq: save");
            seq_set(8 + 60, 0);
            CHECK(cfg_load("1:/SEQ.CFG"), "seq: load");
            load_all();
            sq = &slots[S_MIDI];
            CHECK(sq->value[8 + 60] == sq->value[8] && sq->value[SEQ_LEN] == 64 && sq->value[SEQ_CHORD + 60] == 1 << 4
                  && sq->value[SEQ_TIME + 60] == -5, "seq: step 61, its chord or its time not kept in the patch");
            for (unsigned z = 0; z < SEQ_MAX; z++)          /* (the times x2 copied on: none, */
                seq_set(SEQ_TIME + z, 0);                   /* so the states end at the chords) */
            {                               /* (two states not playing: a save keeps the one playing) */
            unsigned j1 = (scene + 1) % 5, j2 = (scene + 2) % 5;
            seq_set(SEQ_CHORD + 63, 0), scene_store(j1);    /* written short: what a state */
            seq_set(SEQ_CHORD + 63, 7), scene_store(j2);    /* leaves out is the default */
            CHECK(cfg_write("1:/SEQ.CFG", 0), "seq: save 2");
            CHECK(cfg_load("1:/SEQ.CFG"), "seq: load 2");
            load_all();
            sq = &slots[S_MIDI];
            CHECK(scenes[j1].nv[S_MIDI] < 136 && scenes[j2].nv[S_MIDI] == 136 && sq->nvalues == SEQ_RMODE + 1,
                  "short: state %u %u, state %u %u, slot %u values", j1 + 1, scenes[j1].nv[S_MIDI], j2 + 1,
                  scenes[j2].nv[S_MIDI], sq->nvalues);
            scene_recall(j2);
            CHECK(sq->value[SEQ_CHORD + 63] == 7, "state %u's chord: %g", j2 + 1, sq->value[SEQ_CHORD + 63]);
            scene_recall(j1);
            CHECK(sq->value[SEQ_CHORD + 63] == 0, "state %u's chord, left out: %g", j1 + 1, sq->value[SEQ_CHORD + 63]);
            }
            f_unlink("1:/SEQ.CFG");
            sq->param_page = 0;
            slots[S_MIDI].file = was_f, slots[S_MIDI].nvalues = 0;
            reload_all();
            hr_run(100);
        }
        {                                   /* the click: while recording in time, alone; the count-in */
            unsigned f, was_on = ui.running, fl;
            for (f = 0; f < nfiles && strcmp(files[f].title, "seq"); f++)
                ;
            fl = (unsigned)slots[S_MIDI].file;
            CHECK(!click_wanted(), "click with nothing recording");
            slots[S_MIDI].file = (int)f, slots[S_MIDI].nvalues = 0;
            reload_all();
            CHECK(!click_wanted(), "click while only playing");
            {                               /* NO held + a key while recording: out of the steps, no note */
                int w, sm = ui_key_semitone(0, &w);
                unsigned n = (unsigned)(UI_LOWEST + 12 * ui.octave + ui.transpose + sm), i, taps = ui.ntaps, kh = keys_down();
                float g0 = mix[X_GRID];
                for (i = 0; strcmp(slots[S_MIDI].desc->params[i].name, "step 1"); i++)
                    ;
                slots[S_MIDI].value[i] = (float)(n + 2048), slot_set(S_MIDI, i, (float)(n + 2048));
                if (!ui.running)
                    play_stop(), hr_run(50);
                mix[X_GRID] = 0, hr_press(B_REC), hr_run(5), mix[X_GRID] = g0;  /* recording now */
                CHECK(click_recording() == 0 && click_wanted(), "no click, recording alone");
                hr_down(B_NO), hr_key_down(0), hr_run(3), hr_key_up(0), hr_up(B_NO), hr_run(3);
                CHECK(slots[S_MIDI].value[i] == (float)(60 + 128 + 2048) && strstr(status, " out"),
                      "NO + key recording: step 1 = %g, %s", slots[S_MIDI].value[i], status);
                CHECK(keys_down() == kh && ui.ntaps == taps, "NO + key recording: played or tapped");
                mix[X_GRID] = 0, hr_press(B_REC), hr_run(5), hr_press(B_REC), hr_run(5), mix[X_GRID] = g0;  /* (replace, the end) */
                CHECK(rec_state(0) == MOD_RS_IDLE, "REC: still recording");
                play_stop(), hr_run(50);
                hr_press(B_REC), hr_run(5);     /* armed: the count-in wants it */
                CHECK(click_recording() == 0, "armed: no click");
            }
            mix[X_CLICK] = 0;
            CHECK(!click_wanted(), "click off clicked");
            mix[X_CLICK] = 1;
            {                               /* another source keeps time */
                struct slot *o = &tracks[1].slots_[S_MIDI];
                void *m = o->mem;
                o->mem = o->mem ? o->mem : (void *)o;
                CHECK(!click_wanted(), "click with another source running");
                o->mem = m;
            }
            if (ui.running)
                play_stop(), hr_run(50);
            play_stop();
            CHECK(!ui.running && preroll_left && strstr(status, "count-in"), "no count-in: %s, left %u", status, preroll_left);
            hr_run(1000);
            CHECK(!ui.running && hr_peak > 0.03f, "the count-in: running, or silent (%g)", (double)hr_peak);
            hr_run(1100);
            CHECK(ui.running && !preroll_left && rec_state(0) >= MOD_RS_RECORDING, "the count-in never ended (%u)", rec_state(0));
            play_stop(), hr_run(50);
            hr_press(B_REC), hr_run(5);     /* (stopping ended the take: armed again) */
            play_stop(), hr_run(50);
            play_stop(), hr_run(2200);
            CHECK(!ui.running && !preroll_left, "the count-in not dropped by a second press");
            hr_press(B_REC), hr_run(5);     /* armed still: not after all */
            CHECK(rec_state(0) == MOD_RS_IDLE, "REC: still armed (%u)", rec_state(0));
            {                               /* seq's grid, drawn as it plays (only the playhead's
                                             * cells when only it moved): as a whole redraw */
                static uint16_t inc[W * H];
                unsigned st, diff = 0, moved = 0, f2 = ui.focus;
                int last = -1;
                slots[S_MIDI].value[0] = 1, slot_set(S_MIDI, 0, 1);
                if (!ui.running)
                    play_stop();
                hr_press(BTN_OSCILLATOR), hr_run(50);
                for (st = 0; st < 24; st++) {
                    hr_run(40);
                    while (show())
                        ;
                    if (slots[S_MIDI].desc->pos(slots[S_MIDI].mem, 0) != last)
                        moved++, last = slots[S_MIDI].desc->pos(slots[S_MIDI].mem, 0);
                    memcpy(inc, fb, sizeof inc);
                    screen_reset();
                    while (show())
                        ;
                    diff += memcmp(inc, fb, sizeof inc) != 0;
                }
                printf("  seq grid: %u of 24 steps drawn in parts as a whole redraw (%u playhead moves)\n", 24 - diff, moved);
                CHECK(shown_stage() == ST_SOURCE && moved >= 8, "seq grid: not shown or not playing (stage %u, %u moves)",
                      shown_stage(), moved);
                CHECK(!diff, "seq grid: %u of 24 steps differ from a whole redraw", diff);
                play_stop(), hr_run(50);
                ui.focus = f2;
            }
            if (was_on)
                slots[S_MIDI].value[0] = 1, slot_set(S_MIDI, 0, 1), play_stop(), hr_run(50);
            slots[S_MIDI].file = (int)fl, slots[S_MIDI].nvalues = 0;
            reload_all();
            hr_run(100);
            CHECK(ui.running == was_on, "transport left %d", ui.running);
        }
        {                                   /* an empty number, OK: a new song, nothing in it */
            unsigned was = patch, run0 = ui.running;
            char kept[40];
            CHECK(!patch_exists(97), "P97 is there");
            patch_path(kept, 96);
            CHECK(cfg_write(kept, 0), "keeping the patch");
            load_patch(97);
            CHECK(patch == was && empty_asked == 97 && strstr(status, "OK starts"), "empty number: %s", status);
            hr_press(B_NO), hr_run(600);
            CHECK(empty_asked < 0 && patch == was && tracks[0].slots_[S_ENGINE].mem, "the offer stayed, or it cleared");
            set_tempo(84.25f);
            load_patch(97), hr_press(B_OK), hr_run(30);
            if (new_sure)                   /* (unsaved changes: asked once more) */
                hr_press(B_OK), hr_run(30);
            CHECK(empty_asked < 0 && patch == 97 && !strcmp(status, "a new song: T1 VOICE  BACK: undo") && ui.focus == ST_VOICE && !set_focus, "new set: %s", status);
            CHECK(mix[X_TEMPO] == 84.25f, "new set: the tempo went to %g", mix[X_TEMPO]);
            for (unsigned t = 0; t < NTRACKS; t++)  /* nothing, but the sends: ready, returns full */
                for (unsigned k = 0; k < NSLOTS; k++)
                    if (t < 2 && k == S_FX2) {
                        const struct slot *sl = &tracks[t].slots_[k];
                        CHECK(sl->mem && !strcmp(sl->desc->name, t ? "delay" : "reverb") && sl->mix_i >= 0 &&
                              sl->value[sl->mix_i] == 100, "new set: send %c is %s", 'A' + t, sl->desc ? sl->desc->name : "empty");
                    } else
                        CHECK(!tracks[t].slots_[k].mem, "new set: T%u slot %u has a module", t + 1, k);
            CHECK(ui.running == run0 && !patch_exists(97), "new set: the transport changed (%d), or it wrote a file", ui.running);
            {                               /* sends: 0 on every track, and still 0 after a save and */
                char p97[40];               /* a load (an empty track isn't written: it came back at 100) */
                for (unsigned t = 0; t < NTRACKS; t++)
                    CHECK(tracks[t].send == 0 && tracks[t].send2 == 0, "new set: T%u sends %g %g", t + 1,
                          tracks[t].send, tracks[t].send2);
                patch_path(p97, 97);
                CHECK(cfg_write(p97, 0) && cfg_load(p97), "So97 written and read");
                for (unsigned t = 0; t < NTRACKS; t++)
                    CHECK(tracks[t].send == 0, "So97 again: T%u send A %g", t + 1, tracks[t].send);
                f_unlink(p97);
            }
            load_patch(96);
            CHECK(patch == 96 && tracks[1].slots_[S_ENGINE].mem, "back to the patch");
            patch = patch_shown = was;
            f_unlink(kept);
        }
        {                                   /* saved and loaded with its level, pan, send */
            unsigned e1 = tracks[0].slots_[S_ENGINE].file;
            tracks[1].level = 70, tracks[1].pan = -30, tracks[1].send = 40, tracks[1].send2 = 25;
            tracks[1].mout_ = MOUT_SOURCE, tracks[1].mout_ch_ = 9;
            mix[X_MOUT] = MOUT_CHAIN, mix[X_MOUT_CH] = 5;
            {                               /* the snapshot: a line at a time, as a file would say */
                static char whole[CFG_MAX], again[CFG_MAX];
                unsigned n, k, total, m;
                float lev = tracks[0].level;
                for (k = 0; k < 2; k++) {       /* two passes: both copies */
                    snap.wait = 0;
                    do
                        snap.wait = 0, snap_step();
                    while (snap.line);
                }
                n = cfg_text(whole, sizeof whole, 1, 0, ~0u, &total, 0);
                m = snap_mem[snap.w ^ 1].len;
                CHECK(snap_mem[0].magic == SNAP_MAGIC && snap_mem[1].magic == SNAP_MAGIC, "snapshot: both whole");
                CHECK(m == n && !memcmp(snap_mem[snap.w ^ 1].text, whole, n), "snapshot: %u bytes, the set %u", m, n);
                CHECK(snap_mem[0].seq != snap_mem[1].seq, "snapshot: which is newest?");
                tracks[0].level = lev * 0.5f;
                CHECK(!snap_recover() && tracks[0].level == lev * 0.5f, "recovered with no crash");
                snap_flag = SNAP_CRASHED;
                CHECK(snap_recover() && snap.recovered, "snapshot: not recovered");
                CHECK(fabsf(tracks[0].level - lev) < 0.01f, "snapshot: level %f, was %f", tracks[0].level, lev);
                CHECK(!snap_flag, "the flag stayed");
                {                           /* in a module's code: named (mod_at, kept through the restart) */
                    track_use(0);
                    CHECK(slots[S_ENGINE].mem, "crash name: no engine on T1");
                    crash_at = mod_tag(S_ENGINE);
                    {                       /* the module it was in comes back empty, and says so */
                        int f = slots[S_ENGINE].file;
                        crash_skip();
                        CHECK(slots[S_ENGINE].file == -1 && crash_skipped, "crash: T1's engine kept (%d)", slots[S_ENGINE].file);
                        snap.wait = 0;
                        do
                            snap.wait = 0, snap_step();
                        while (snap.line);
                        CHECK(strstr(status, "T1 ") && strstr(status, files[f].title) && strstr(status, "crashed: left out"),
                              "crash name: %s", status);
                        slots[S_ENGINE].file = f, crash_skipped = 0;
                        crash_at = 0, crash_skip();     /* Shuttle's own code: nothing left out */
                        CHECK(slots[S_ENGINE].file == f && !crash_skipped, "a crash in Shuttle emptied a slot");
                    }
                    crash_at = 0, status[0] = 0;
                    track_use(focus_track);
                }
                snap.recovered = 0;
                n = cfg_text(again, sizeof again, 1, 0, ~0u, 0, 0);
                CHECK(n == m && !memcmp(again, whole, n), "the set isn't what was kept");
                /* a damaged copy is passed over for the older, and each is used once */
                snap_flag = SNAP_CRASHED;
                k = snap_mem[0].magic == SNAP_MAGIC ? 0 : 1;
                CHECK(snap_mem[k].magic == SNAP_MAGIC && !snap_mem[k ^ 1].magic, "a copy used twice");
                snap_mem[k].text[10] ^= 1;
                CHECK(!snap_recover() && !snap_mem[k].magic, "a damaged copy was loaded");
                snap_flag = SNAP_CRASHED;
                CHECK(!snap_recover(), "recovered from nothing");
                snap.recovered = 0;
            }
            CHECK(cfg_write("1:/TRK.CFG", 0), "tracks: save");
            tracks[1].slots_[S_ENGINE].file = -1, tracks[1].level = 100;
            CHECK(cfg_load("1:/TRK.CFG"), "tracks: load");
            load_all();
            CHECK(tracks[1].slots_[S_ENGINE].mem && !strcmp(tracks[1].slots_[S_ENGINE].desc->name, "polysaw")
                  && tracks[1].level == 70 && tracks[1].pan == -30 && tracks[1].send == 40 && tracks[1].send2 == 25
                  && tracks[0].slots_[S_ENGINE].file == (int)e1 && trk == &tracks[0],
                  "tracks: track 2 not back as saved");
            CHECK(!tracks[2].slots_[S_ENGINE].mem, "tracks: an empty track came back with something");
            CHECK(tracks[1].mout_ == MOUT_SOURCE && tracks[1].mout_ch_ == 9 && mix[X_MOUT] == MOUT_CHAIN && mix[X_MOUT_CH] == 5,
                  "midi out per track not back: T2 %g/%g, T1 %g/%g", tracks[1].mout_, tracks[1].mout_ch_, mix[X_MOUT], mix[X_MOUT_CH]);
            mix[X_MOUT] = MOUT_KEYS, mix[X_MOUT_CH] = 1, tracks[1].mout_ = MOUT_KEYS, tracks[1].mout_ch_ = 2;
            f_unlink("1:/TRK.CFG");
        }
        track_use(1), route(0x80, 69, 0), slots[S_ENGINE].file = -1, track_use(0);
        load_all();
        hr_run(1500);
        CHECK(hr_rms < 1e-4f && !tracks[1].slots_[S_ENGINE].mem, "track 2 emptied: rms %.5f", hr_rms);
    }
    {                                       /* the mixer: the SET face, TYPE and 1-4 the levels of tracks
                                             * 1-5; a track's pan and sends (its strip: their gesture
                                             * comes with the set's MIX, phase 5; the strip is called) */
#define BK(j)   (8 * ((j) % 5) + 5 + (j) / 5)
        float l0 = tracks[0].level, l4 = tracks[4].level, p2 = tracks[2].pan, l1 = tracks[1].level, l2 = tracks[2].level;
        unsigned f = focus_track;
        int s0 = set_paged;
        face(UI_SET_FACE), hr_run(5);
        CHECK(ui.face == UI_SET_FACE, "the SET face");
        hr_turn(ENC_TYPE, -4), hr_turn(ENC_4, -4);
        CHECK(tracks[0].level < l0 && tracks[4].level < l4 && tracks[1].level == l1 && focus_track == f,
              "mixer levels: T1 %g T5 %g T2 %g", tracks[0].level, tracks[4].level, tracks[1].level);
        strip_turn(2, 3, 3, 1);             /* T3's strip */
        CHECK(tracks[2].pan > p2 && tracks[0].level < l0 && strstr(status, "T3 pan"), "strip pan: T3 %g (%s)", tracks[2].pan, status);
        hr_turn(ENC_2, -3);                 /* (encoder n under button n: 2 is T3) */
        CHECK(tracks[2].level < l2 && strstr(status, "T3 level"), "strip level: T3 %g (%s)", tracks[2].level, status);
        {                                   /* past 100: a bigger share, the other sounding tracks down
                                             * by one ratio, the empty ones left (the user, 2026-11-14) */
            float was[NTRACKS], orig[NTRACKS], r = -1;
            unsigned t, n = 0, same = 1;
            for (t = 0; t < NTRACKS; t++)
                orig[t] = tracks[t].level, was[t] = tracks[t].level = t == 2 ? 95 : 80;
            hr_turn(ENC_2, 40);
            CHECK(tracks[2].level == 100 && strstr(status, "T3 louder: others -"), "share: T3 %g (%s)", tracks[2].level, status);
            for (t = 0; t < NTRACKS; t++) {
                if (t == 2)
                    continue;
                if (track_empty(t)) {
                    same &= tracks[t].level == was[t];
                    continue;
                }
                n++;
                if (r < 0)
                    r = tracks[t].level / was[t];
                same &= fabsf(tracks[t].level / was[t] - r) < 1e-4f && r < 0.99f;
            }
            CHECK(n > 0 && same, "share: %u others, not all down by one ratio (%g) or an empty one moved", n, r);
            hr_turn(ENC_2, -4);
            CHECK(tracks[2].level < 100 && strstr(status, "T3 level"), "share: back down, T3 %g (%s)", tracks[2].level, status);
            for (t = 0; t < NTRACKS; t++)
                tracks[t].level = orig[t];
        }
        {                                   /* a send says when it is empty */
            unsigned b;
            for (b = 0; b < 2; b++) {
                const char *fx = send_fx_name(b);
                float s3 = b ? tracks[2].send2 : tracks[2].send;
                strip_turn(2, b + 1, 2, 1);
                CHECK((b ? tracks[2].send2 : tracks[2].send) > s3
                      && (fx ? !strstr(status, "empty") : strstr(status, "the send is empty") != 0),
                      "strip send %c: %s (%s)", 'A' + b, status, fx ? fx : "none");
                if (b)
                    tracks[2].send2 = s3;
                else
                    tracks[2].send = s3;
            }
        }
        face(UI_SOUND_FACE), hr_run(5);
        CHECK(set_paged == s0 && focus_track == f, "the SOUND face again: Setup toggled, focus %u", focus_track);
        tracks[0].level = l0, tracks[4].level = l4, tracks[2].pan = p2, tracks[2].level = l2;
#undef BK
    }
    {   /* swing: a track's ticks late by their place in the 8th, in order, across blocks */
        float tl = clk.tick_len, sw = mix[X_SWING], so = mix[X_SWOFF];
        uint32_t b0 = block_at, base = block_at + BLOCK_FRAMES, got[13];
        unsigned pos = 0, k, n, ok = 1;
        struct clock_ev in, out[SWING_Q];
        clk.tick_len = 1000, mix[X_SWING] = 70, mix[X_SWOFF] = 5;  /* 75 %: the off 16th 3 ticks late */
        swing_q[trk - tracks].n = 0;
        memset(got, 0xFF, sizeof got);
        for (k = 0; k < 400 && pos <= 13; k++) {
            unsigned m = 0;
            block_at += BLOCK_FRAMES;
            if (pos <= 12 && base + pos * 1000 < block_at + BLOCK_FRAMES)
                in.type = CLK_EV_TICK, in.pos = pos, in.at = (uint16_t)(base + pos * 1000 - block_at), m = 1, pos++;
            n = swing_events(&in, m, out);
            while (n--)
                if (out[n].pos <= 12)
                    got[out[n].pos] = block_at + out[n].at - base;
            if (pos > 12 && !swing_q[trk - tracks].n)
                break;
        }
        for (k = 0; k <= 12; k++) {
            uint32_t want = k * 1000 + (k <= 6 ? k : 12 - k) * 500;
            ok &= got[k] + 64 > want && got[k] < want + 64 && (!k || got[k] > got[k - 1]);
        }
        CHECK(ok, "swing 75 %%: ticks at %u %u %u %u %u %u %u .. %u", got[0], got[1], got[2], got[3], got[4], got[5], got[6], got[12]);
        mix[X_SWING] = 50, mix[X_SWOFF] = 0, swing_q[trk - tracks].n = 0;
        in.type = CLK_EV_TICK, in.pos = 6, in.at = 10, block_at += BLOCK_FRAMES;
        CHECK(swing_events(&in, 1, out) == 1 && out[0].at == 10, "straight: a tick as it came");
        clk.tick_len = tl, mix[X_SWING] = sw, mix[X_SWOFF] = so, block_at = b0, swing_q[trk - tracks].n = 0;
    }
    {   /* seq loaded with the transport stopped stays still (it stepped on its own clock, and
         * a mode turned past wipe emptied the steps it passed) */
        int was = ui.running, f0 = slots[S_MIDI].file;
        if (ui.running)
            play_stop(), hr_run(50);
        CHECK(!ui.running, "seq stopped: the transport still runs");
        slots[S_MIDI].file = find_file("seq", MOD_MIDI);
        swap_slot(S_MIDI);
        CHECK(slots[S_MIDI].mem && slots[S_MIDI].desc->pos, "seq stopped: no seq");
        slot_set(S_MIDI, 8, 60 + 2048);     /* step 1: C4 */
        hr_run(800);                        /* about a second */
        CHECK(slots[S_MIDI].desc->pos(slots[S_MIDI].mem, 0) == -1, "seq stopped: it steps on by itself (step %d)",
              slots[S_MIDI].desc->pos(slots[S_MIDI].mem, 0));
        slots[S_MIDI].file = f0;
        swap_slot(S_MIDI);
        if (was)
            play_stop(), hr_run(50);
    }
    {   /* seq recording: PLAY still the transport (a rest is encoder 1 moving past, E1) */
        int was = ui.running, f0 = slots[S_MIDI].file;
        slots[S_MIDI].file = find_file("seq", MOD_MIDI);
        swap_slot(S_MIDI);
        slot_set(S_MIDI, 0, 6), hr_run(20);  /* rec */
        status[0] = 0;
        play_stop(), hr_run(50);
        CHECK(ui.running == !was && !strstr(status, "saved") && !strstr(status, "rest"),
              "seq rec: PLAY not the transport (running %d, %s)", ui.running, status);
        play_stop(), hr_run(50);
        CHECK(ui.running == was, "seq rec: PLAY again");
        slots[S_MIDI].file = f0;
        swap_slot(S_MIDI);
    }
    {   /* the mutes in two layers (GRAMMAR decision 4): a live drop survives the next scene; a press
         * flips what is heard (a scene's mute too); storing a scene takes what is heard; and solo, a
         * track's stage button held + OK in the scope, alone at once, again off */
        unsigned t, a = NTRACKS, b = NTRACKS, run0 = ui.running, g = (unsigned)mix[X_GRID];
        __typeof__(sets[0]) keep = sets[NSETS - 1];
        int on0 = set_on;
        for (t = 0; t < NTRACKS; t++)
            if (!track_empty(t))
                b = a < NTRACKS && b == NTRACKS ? t : b, a = a == NTRACKS ? t : a;
        int loaded = b == NTRACKS;
        CHECK(a < NTRACKS, "no track with something in it");
        if (loaded) {                       /* a second for it: pluck, taken away after */
            b = (a + 1) % NTRACKS;
            track_use(b), slots[S_ENGINE].file = find_file("pluck", MOD_ENGINE), swap_slot(S_ENGINE), track_use(focus_track);
        }
        if (ui.running)
            play_stop(), hr_run(50);
        for (t = 0; t < NTRACKS; t++)
            tmute(t, 0);
        tmute(b, 1), set_store(NSETS - 1);  /* a scene with b muted: into its layer, the live one cleared */
        CHECK(tracks[b].scene_mute && !tracks[b].live_mute && sets[NSETS - 1].mute[b] && !sets[NSETS - 1].mute[a],
              "stored: b scene %u live %u", tracks[b].scene_mute, tracks[b].live_mute);
        tmute(b, 0), mute_flip(a);          /* a muted by hand (off-scene override) */
        CHECK(tracks[a].muted && tracks[a].live_mute, "a press: a %u", tracks[a].muted);
        set_due = NSETS - 1, launch_pos = clk.pos, launch();
        CHECK(!tracks[a].muted && !tracks[a].live_mute && tracks[b].muted && tracks[b].scene_mute,
              "the scene: a %u (scene unmuted) b %u (scene muted)", tracks[a].muted, tracks[b].muted);
        mute_flip(b);
        CHECK(!tracks[b].muted && !tracks[b].scene_mute, "a press on the scene's mute: b %u", tracks[b].muted);
        mute_flip(a);                       /* mute a again for the solo checks below */
        hr_down(B_TRACKS), hr_down(stage_btn[b]), hr_press(B_OK), hr_up(stage_btn[b]), hr_up(B_TRACKS), hr_run(20);
        CHECK(solo_t == (int)b && !tracks[b].muted && tracks[a].muted && strstr(status, "solo"), "solo: %d, b %u a %u (%s)",
              solo_t, tracks[b].muted, tracks[a].muted, status);
        for (t = 0; t < NTRACKS; t++)
            CHECK(t == b || tracks[t].muted, "solo: T%u heard", t + 1);
        hr_down(B_TRACKS), hr_down(stage_btn[b]), hr_press(B_OK), hr_up(stage_btn[b]), hr_up(B_TRACKS), hr_run(20);
        CHECK(solo_t < 0 && tracks[a].muted && !tracks[b].muted, "solo off: %d, a %u b %u", solo_t, tracks[a].muted, tracks[b].muted);
        hr_down(B_TRACKS), hr_down(stage_btn[a]), hr_press(B_OK), hr_up(stage_btn[a]), hr_up(B_TRACKS), hr_run(20);
        hr_down(B_TRACKS), tap_black(b), hr_up(B_TRACKS), hr_run(20);
        CHECK(solo_t < 0 && !tracks[b].muted && tracks[a].muted && !strcmp(status, "solo off"),
              "a mute press in a solo ends it, nothing else: %d, b %u (%s)", solo_t, tracks[b].muted, status);
        for (t = 0; t < NTRACKS; t++)
            tmute(t, 0);
        if (loaded)
            track_use(b), slots[S_ENGINE].file = -1, swap_slot(S_ENGINE), track_use(focus_track);
        sets[NSETS - 1] = keep, set_on = on0, mix[X_GRID] = (float)g;
        if (run0 && !ui.running)
            play_stop(), hr_run(50);
    }
    {   /* MIX fade (the review R2.3): a mute takes a faded track's level down over the fade, its notes
         * still let through until it is down, then shut; an unmute opens them at once and brings the
         * level up over the fade; at 0 a mute is the cut it was */
        unsigned t = (focus_track + 1) % NTRACKS;
        int f0 = tracks[t].slots_[S_ENGINE].file;
        track_use(t), slots[S_ENGINE].file = find_file("pluck", MOD_ENGINE), swap_slot(S_ENGINE);
        mix[X_FADE] = 1, track_use(focus_track);
        tmute(t, 0), hr_run(20);
        CHECK(tracks[t].gain == 1 && !tracks[t].gated, "fade: not at full before (%g)", tracks[t].gain);
        tmute(t, 1), hr_run(500);
        CHECK(tracks[t].muted && tracks[t].gain > 0.3f && tracks[t].gain < 0.7f && !tracks[t].gated,
              "fade: half way, the level %g gated %u", tracks[t].gain, tracks[t].gated);
        track_use(t);
        CHECK(mute_passes(0x90, 60, 100) && mute_passes(0x80, 60, 0), "fade: a note held back mid-fade");
        track_use(focus_track), hr_run(600);
        CHECK(tracks[t].gain == 0 && tracks[t].gated, "fade: after it, the level %g gated %u", tracks[t].gain, tracks[t].gated);
        track_use(t);
        CHECK(!mute_passes(0x90, 60, 100), "fade: a note let through once faded");
        track_use(focus_track), tmute(t, 0);
        CHECK(!tracks[t].gated, "fade: the unmute held the notes back");
        hr_run(500);
        CHECK(tracks[t].gain > 0.3f && tracks[t].gain < 0.7f, "fade: back half way, the level %g", tracks[t].gain);
        hr_run(600);
        CHECK(tracks[t].gain == 1, "fade: back, the level %g", tracks[t].gain);
        track_use(t), mix[X_FADE] = 0, track_use(focus_track);
        tmute(t, 1), hr_run(5);
        CHECK(tracks[t].gated, "fade 0: a mute does not shut the notes at once");
        tmute(t, 0), hr_run(5);
        track_use(t), slots[S_ENGINE].file = f0, swap_slot(S_ENGINE), track_use(focus_track);
    }
    {   /* MIX duck (the review 3.4): the key track's sound pushes a track with a duck amount down, more
         * for more, not the key itself; back over the release when the key goes quiet; key off: none */
        unsigned d = (focus_track + 1) % NTRACKS, k = (focus_track + 2) % NTRACKS;
        int fd = tracks[d].slots_[S_ENGINE].file, fk = tracks[k].slots_[S_ENGINE].file;
        float lk = tracks[k].level, half, full;
        track_use(d), slots[S_ENGINE].file = find_file("pluck", MOD_ENGINE), swap_slot(S_ENGINE), mix[X_DUCK] = 50;
        track_use(k), slots[S_ENGINE].file = find_file("drone", MOD_ENGINE), swap_slot(S_ENGINE), mix[X_DUCK] = 100;
        track_use(focus_track), tmute(d, 0), tmute(k, 0);
        tracks[k].level = 100, mix[X_DKEY] = k + 1, mix[X_DREL] = 100, hr_run(1500);
        half = tracks[d].duck_g;
        CHECK(half < 0.97f && half >= 0.5f - 1e-4f && tracks[k].duck_g == 1, "duck 50: %g (the key %g, env %g)",
              half, tracks[k].duck_g, duck_env);
        track_use(d), mix[X_DUCK] = 100, track_use(focus_track), hr_run(20);
        full = tracks[d].duck_g;
        CHECK(full < half - 0.02f, "duck 100: %g, 50 %g", full, half);
        tracks[k].level = 0, hr_run(1000);  /* the key quiet: back over the release (100 ms) */
        CHECK(tracks[d].duck_g > 0.99f, "duck: not back after the key went quiet (%g)", tracks[d].duck_g);
        tracks[k].level = 100, hr_run(500);
        CHECK(tracks[d].duck_g < 0.97f, "duck: the key back, no duck (%g)", tracks[d].duck_g);
        mix[X_DKEY] = 0, hr_run(5);
        CHECK(tracks[d].duck_g == 1, "duck key off: still ducked (%g)", tracks[d].duck_g);
        CHECK(!strcmp(mix_label(X_DKEY, k + 1), (const char *[]){ "", "T1", "T2", "T3", "T4", "T5" }[k + 1]), "duck key label");
        tracks[k].level = lk, mix[X_DREL] = mix_params[X_DREL].def;
        track_use(d), mix[X_DUCK] = 0, slots[S_ENGINE].file = fd, swap_slot(S_ENGINE);
        track_use(k), mix[X_DUCK] = 0, slots[S_ENGINE].file = fk, swap_slot(S_ENGINE), track_use(focus_track);
    }
    {   /* a value shown as a word goes without its unit: duck off read "off %" (2026-11-18) */
        unsigned was = mix_page, lp = list_pos[0], c = mix_goto(X_DUCK);
        ui.focus = S_MIX;                   /* (a song loaded lands on VOICE since 2026-12-01) */
        mix[X_DUCK] = 0, hr_run(100);
        CHECK(strstr(con_want[7 + c], "duck") && strstr(con_want[7 + c], "off") && !strchr(con_want[7 + c], '%'),
              "duck off, no unit: %s", con_want[7 + c]);
        mix[X_DUCK] = 50, hr_run(100);
        CHECK(strstr(con_want[7 + c], "50") && strchr(con_want[7 + c], '%'), "duck 50, its unit: %s", con_want[7 + c]);
        {   /* the list's status line follows encoder 1: "duck: off" stayed after a turn up */
            unsigned f = ui.focus;
            ui.focus = S_MIX, mix[X_DUCK] = 0, list_scroll(0, UI_SLOW);
            CHECK(strstr(status, "duck: off"), "the line said: %s", status);
            hr_turn(ENC_1, 8), hr_run(5);
            CHECK(mix[X_DUCK] > 0.5f && strstr(status, "duck: ") && !strstr(status, "off"), "the line after a turn (%g): %s", mix[X_DUCK], status);
            ui.focus = f, status[0] = 0;
        }
        {   /* encoders 2-4 set the three lines below the cursor (the user, round 2, the review's 29) */
            unsigned f = ui.focus;
            float v0 = mix[X_VOICE];
            mix_goto(X_SRC), ui.focus = S_MIX, mix[X_DUCK] = 0;
            CHECK(track_list[list_pos[0]] == X_SRC && track_list[list_pos[0] + 3] == X_DUCK, "list: the lines moved");
            hr_turn(ENC_4, 8), hr_run(5);
            CHECK(mix[X_DUCK] > 0.5f && strstr(status, "duck: "), "list: encoder 4 on the line 3 below (%g): %s", mix[X_DUCK], status);
            hr_turn(ENC_2, -8), hr_run(5);
            CHECK(mix[X_VOICE] != v0, "list: encoder 2 on the next line (%g, was %g): %s", mix[X_VOICE], v0, status);
            mix[X_VOICE] = v0, ui.focus = f, status[0] = 0;
        }
        {   /* the list goes round its ends (the owner, 2026-12-03: cyclic lists, to try); turned fast,
             * five lines a detent, and its first line a stop the rest of the flick stays on */
            unsigned f = ui.focus, n, *pos, k;
            hr_run(300), set_paged_show(0), mix_page = 1, ui.focus = S_MIX, list_lines(&n, &pos);
            *pos = n - 1;                   /* encoders 2-4 go round with it (the owner, 2026-12-03) */
            CHECK(mix_cell(1) == (int)track_list[0] && mix_cell(2) == (int)track_list[1],
                  "list: on its last line, encoders 2 and 3 on %d %d, not its first two", mix_cell(1), mix_cell(2));
            hr_turn(ENC_TYPE, 1), hr_run(40);
            CHECK(*pos == 0, "list: round its end: line %u of %u", *pos, n);
            hr_turn(ENC_TYPE, -1), hr_run(300);
            CHECK(*pos == n - 1, "list: round its start: line %u of %u", *pos, n);
            *pos = 1;
            for (k = 0; k < 6; k++)         /* five detents one line each, the sixth fast */
                hr_turn(ENC_TYPE, 1);
            CHECK(n > 12 && *pos == 11, "list fast: line %u of %u, not 11", *pos, n);
            for (k = 0; k < 10; k++)
                hr_turn(ENC_TYPE, 1);
            CHECK(*pos == 0, "list fast: past its first line (%u)", *pos);
            hr_run(300), hr_turn(ENC_TYPE, 1), hr_run(40);
            CHECK(*pos == 1, "list: slowly on from its first line (%u)", *pos);
            ui.focus = f, status[0] = 0;
        }
        mix[X_DUCK] = 0, set_paged_show(0), mix_page = was, list_pos[0] = lp, hr_run(5);
    }
    {   /* The lanes view (the owner, 2026-11-30: "a way to view the lanes, with a graph of the value and
         * an obvious way to delete it"): MIX's list has a "lanes" line; on it the page shows each
         * recorded knob as a curve, encoder 1 picks one, NO deletes it, BACK brings it back. */
        unsigned f = ui.focus, was = mix_page, lp = list_pos[0], i, k;
        struct lanes keep = trk->lanes_;
        const struct slot *se = &slots[S_ENGINE];
        for (i = 0; i < sizeof track_list && track_list[i] != XM; i++)
            ;
        CHECK(i < sizeof track_list, "lanes: no line in MIX's list");
        CHECK(se->mem && se->nvalues >= 2, "lanes: no engine with two knobs");
        lanes_clear(&trk->lanes_);
        set_paged_show(0), mix_page = 1, list_pos[0] = i, ui.focus = S_MIX, list_scroll(0, UI_SLOW), hr_run(5);
        CHECK(strstr(status, "lanes: none"), "lanes: none recorded said %s", status);
        trk->lanes_.tgt[0] = (uint16_t)tgt(S_ENGINE, 0), trk->lanes_.tgt[2] = (uint16_t)tgt(S_ENGINE, 1);
        for (k = 0; k < 64; k++)
            trk->lanes_.v[0][k] = (uint8_t)(4 * k), trk->lanes_.v[2][k] = (uint8_t)(254 - 4 * k);
        list_scroll(0, UI_SLOW), hr_run(100);
        CHECK(strstr(status, "lanes: 2"), "lanes: two said %s", status);
        CHECK(strstr(con_want[7], ">") && strstr(con_want[7], se->desc->params[0].name)
              && strstr(con_want[8], se->desc->params[1].name), "lanes: the rows %s | %s", con_want[7], con_want[8]);
        hr_turn(ENC_1, 1), hr_run(100);
        CHECK(strstr(con_want[8], ">") && strstr(status, se->desc->params[1].name), "lanes: encoder 1 picked %s (%s)",
              con_want[8], status);
        hr_press(B_NO), hr_run(5);
        CHECK(!trk->lanes_.tgt[2] && trk->lanes_.tgt[0], "lanes: NO deleted %u, %u", trk->lanes_.tgt[0], trk->lanes_.tgt[2]);
        hr_down(B_TRACKS), hr_press(B_NO), hr_up(B_TRACKS), hr_run(5);
        CHECK(trk->lanes_.tgt[2] == tgt(S_ENGINE, 1) && trk->lanes_.v[2][1] == 250, "lanes: BACK brought back %u",
              trk->lanes_.tgt[2]);
        trk->lanes_ = keep, ui.focus = f, set_paged_show(0), mix_page = was, list_pos[0] = lp, status[0] = 0, hr_run(5);
    }
    {   /* keys + OK is free now (the latch is the hold module's): nothing latches, nothing is said */
        int f0 = slots[S_MIDI].file;
        float g0 = mix[X_GRID];
        unsigned n, held = 0;
        slots[S_MIDI].file = find_file("seq", MOD_MIDI);
        swap_slot(S_MIDI);
        if (!ui.running)
            play_stop(), hr_run(50);
        status[0] = 0, hr_key_down(0), hr_press(B_OK), hr_key_up(0), hr_run(5);
        for (n = 0; n < 128; n++)
            held += keys_vel[n] != 0;
        CHECK(!held && !strstr(status, "latch"), "keys + OK: %u keys held on, '%s'", held, status);
        mix[X_GRID] = 0, hr_press(B_REC), hr_run(5);    /* a take, ended by the stop: as below wants */
        status[0] = 0, hr_key_down(0), hr_press(B_OK), hr_key_up(0), hr_run(5);
        CHECK(!strstr(status, "latch"), "keys + OK in a take: '%s'", status);
        play_stop(), hr_run(50);
        CHECK(rec_state(focus_track) == MOD_RS_IDLE, "stopped: still recording");
        {   /* a take: NO keeps it (nothing waits); BACK (TRACKS + NO) puts the steps back as they
             * were (D3, Shuttle's copy); again: forward, the take's steps */
            static float before[MAX_VALUES], after[MAX_VALUES];
            unsigned nv;
            set_paged_show(0);
            play_stop(), hr_run(50);
            nv = slots[S_MIDI].nvalues, memcpy(before, slots[S_MIDI].value, sizeof before);
            hr_press(B_REC), hr_run(5);
            hr_midi_in(0x90, 60, 100), hr_run(5), hr_midi_in(0x80, 60, 0), hr_run(5);
            hr_press(B_REC), hr_run(5);
            CHECK(rec_verb(focus_track, MOD_REC_STATE) & MOD_RS_TAKE, "the key made no take");
            hr_press(B_NO), hr_run(600);
            CHECK(rec_verb(focus_track, MOD_REC_STATE) & MOD_RS_TAKE && !set_paged, "take: NO dropped it or opened Setup (%s)",
                  status);
            memcpy(after, slots[S_MIDI].value, sizeof after);
            CHECK(memcmp(before, after, nv * sizeof *before), "the take changed no step");
            with(B_TRACKS, B_NO), hr_run(5);
            CHECK(!memcmp(before, slots[S_MIDI].value, nv * sizeof *before) && strstr(status, "back: T1's take"),
                  "take: BACK kept it (%s)", status);
            with(B_TRACKS, B_NO), hr_run(5);
            CHECK(!memcmp(after, slots[S_MIDI].value, nv * sizeof *after) && strstr(status, "forward: T1's take"),
                  "take: BACK again, not forward (%s)", status);
            set_paged_show(0);
            play_stop(), hr_run(50);
        }
        mix[X_GRID] = g0;
        slots[S_MIDI].file = f0;
        swap_slot(S_MIDI);
    }
    {   /* the stage levels, lines of MIX's list (PLAN 4.3): the focused track's; each track keeps its own, in the song */
        unsigned o = (focus_track + 1) % NTRACKS;
        float src = mix[X_SRC], vo = mix[X_VOICE], other = tracks[o].voice_;
        unsigned st = ui.focus, mp = mix_page;
        int so = set_paged;
        ui.focus = S_MIX;
        CHECK(mix_goto(X_SRC) == 0 && list_page(), "MIX: SOURCE on no list line");
        hr_turn(ENC_1, -6);
        CHECK(mix_goto(X_VOICE) == 0 && list_page(), "MIX: VOICE on no list line");
        hr_turn(ENC_1, -6);
        CHECK(mix[X_SRC] < src && mix[X_VOICE] < vo && tracks[o].voice_ == other,
              "stage levels: src %g from %g, voice %g from %g, T%u's %g", mix[X_SRC], src, mix[X_VOICE], vo, o + 1, tracks[o].voice_);
        ui.focus = st, mix_page = mp, set_paged_show(so);
        track_use(0), mix[X_FXA] = 40, mix[X_BEND] = 5, track_use(focus_track);
        CHECK(cfg_write("1:/STG.CFG", 0), "stage levels: save");
        track_use(0), mix[X_FXA] = 100, mix[X_BEND] = 2, track_use(focus_track);
        CHECK(cfg_load("1:/STG.CFG"), "stage levels: load");
        track_use(0);
        CHECK(mix[X_FXA] == 40 && mix[X_BEND] == 5, "track 1's ins wet and bend not kept: %g %g", mix[X_FXA], mix[X_BEND]);
        mix[X_FXA] = 100, mix[X_BEND] = 2;
        track_use(focus_track), mix[X_SRC] = src, mix[X_VOICE] = vo;
    }
    {                                       /* the sends: the set's, reached from any track, each its level */
        unsigned k, t, had = 0;
        float dry, wet;
        for (t = 0; t < NTRACKS; t++)
            tracks[t].muted = tracks[t].mute_due = 0, tracks[t].live_mute = tracks[t].scene_mute = 0;
        focus_track = 3, track_use(3), ui.focus = ST_VOICE;    /* from T4: the set, SEND A (2.6) */
        set_go(), hr_press(stage_btn[1]);
        CHECK(set_focus && ui.focus == ST_SEND && !send_sel, "the set's SEND A: focus %u send %u", ui.focus, send_sel);
        CHECK(stage_slot(ui.focus) == S_FX2, "the send's slot");
        hr_turn(ENC_TYPE, 1), hr_press(B_OK), hr_run(5);
        CHECK(!set_paged && tracks[0].slots_[S_FX2].mem && !tracks[3].slots_[S_FX2].mem && focus_track == 3 && trk == &tracks[3],
              "send A from T4 (setup %d): T1's %p T4's %p, focus %u", set_paged, (void *)tracks[0].slots_[S_FX2].mem,
              (void *)tracks[3].slots_[S_FX2].mem, focus_track);
        hr_press(stage_btn[2]);
        CHECK(send_sel == 1, "SEND B: send %u", send_sel);
        had = (unsigned)(tracks[1].slots_[S_FX2].file + 1);    /* (what BACK must give back, + 1) */
        for (k = 0; k < 30; k++) {
            hr_turn(ENC_TYPE, 1), hr_run(40);  /* (slowly: fast, five a detent) */
            if (pending >= 0 && !strcmp(files[pending].title, "delay")) {
                hr_press(B_OK);
                break;
            }
        }
        hr_run(5);
        CHECK(tracks[1].slots_[S_FX2].mem && !strcmp(tracks[1].slots_[S_FX2].desc->name, "delay"), "send B not on T2's");
        /* BACK of a send chosen from T4: the copy is the send's slot (T2's), not T4's, and its words
         * name the send and what each press puts back (the unit, 2026-11-18: "forward: T1's reverb") */
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK((unsigned)(tracks[1].slots_[S_FX2].file + 1) == had && !tracks[3].slots_[S_FX2].mem && strstr(status, "back: SEND B"),
              "BACK of send B from T4: file %d (was %d), T4's %p, %s", tracks[1].slots_[S_FX2].file, (int)had - 1,
              (void *)tracks[3].slots_[S_FX2].mem, status);
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(tracks[1].slots_[S_FX2].mem && !strcmp(tracks[1].slots_[S_FX2].desc->name, "delay") && strstr(status, "forward: SEND B delay"),
              "BACK again, send B's delay forward: %s", status);
        had = 0;
        hr_run(100);                        /* (the text copy comes every few regions) */
        CHECK(strstr(con_want[6], "delay"), "the text row: %s", con_want[6]);
        {                                   /* new on a send: the return at 100 %, delay synced to 1/8., stereo */
            struct slot *sb = &tracks[1].slots_[S_FX2];
            unsigned i;
            for (i = 0; i < sb->nvalues; i++) {
                const char *n = sb->desc->params[i].name;
                if (!strcmp(n, "mix"))
                    CHECK(sb->value[i] == 100, "a new send's return: %g", sb->value[i]);
                if (!strcmp(n, "beat"))
                    CHECK(sb->value[i] == 8 && !strcmp(sb->desc->label(i, 8), "1/8."), "a new send delay's beat: %g", sb->value[i]);
                if (!strcmp(n, "mode"))     /* stereo, not the module's ping-pong (the owner, 2026-11-30) */
                    CHECK(sb->value[i] == 2, "a new send delay's mode: %g", sb->value[i]);
            }
        }
        {                                   /* SEND B again pages the send, round to its first */
            struct slot *sb = &tracks[1].slots_[S_FX2];
            unsigned pages = (sb->nvalues + 3) / 4;
            hr_press(stage_btn[2]);
            CHECK(ui.focus == ST_SEND && send_sel == 1 && sb->param_page == (pages > 1), "SEND B again: page %u", sb->param_page);
            for (k = 1; k < pages; k++)
                hr_press(stage_btn[2]);
            CHECK(!sb->param_page && send_sel == 1 && ui.focus == ST_SEND, "SEND B past its last: focus %u send %u page %u",
                  ui.focus, send_sel, sb->param_page);
            hr_press(stage_btn[1]);
            CHECK(ui.focus == ST_SEND && send_sel == 0 && !tracks[0].slots_[S_FX2].param_page, "SEND A: focus %u send %u",
                  ui.focus, send_sel);
            {                               /* the master: INSERT's two pages, the EQ and the dynamics (a pick
                                             * page with the master level and return); the set's MIX its list */
                float lo = master_v[MA_LO], lx = master_v[MA_LOF], lv = mix[X_MASTER];
                hr_press(stage_btn[4]);
                CHECK(set_paged && set_page == set_page_list[4][0] && list_page() && !master_page(),
                      "the set's MIX: its list, page %u", set_page);
                hr_press(stage_btn[3]);
                CHECK(master_page() == 1, "INSERT: the master's EQ, page %u", set_page);
                for (k = 0; k < 12; k++)    /* the EQ: TYPE is low, 1 low x */
                    hr_turn(ENC_TYPE, 1), hr_turn(ENC_1, 1), hr_run(2);
                CHECK(master_page() == 1, "TYPE on the EQ paged: %u", master_page());
                hr_run(300);
                CHECK(master_v[MA_LO] > lo && master_v[MA_LOF] > lx && song_dirty, "master EQ knobs: %g %g", master_v[MA_LO], master_v[MA_LOF]);
                hr_run(100);
                CHECK(strstr(con_want[6], "EQ") && strstr(con_want[7], "low x"), "the text rows: %s / %s",
                      con_want[6], con_want[7]);
                hr_press(stage_btn[3]);
                CHECK(master_page() == 2 && dyn_part == 0 && master_cells_now()[2] == MA_THR,
                      "INSERT again: the dynamics, at comp, %u %u", master_page(), dyn_part);
                hr_turn(ENC_1, 1);          /* encoder 1 chooses: times (attack, release, drive) */
                CHECK(dyn_part == 1 && master_cells_now()[4] == MA_DRIVE, "the chooser: times, %u", dyn_part);
                for (k = 0; k < 6; k++)     /* the compressor's drive, on 4 */
                    hr_turn(ENC_4, 1), hr_run(2);
                hr_run(300);
                CHECK(master_v[MA_DRIVE] > 0 && master_p.drive_db == master_v[MA_DRIVE], "drive on 4: %g %g",
                      master_v[MA_DRIVE], master_p.drive_db);
                for (k = 0; k < 6; k++)     /* past the last part: it stops there (master) */
                    hr_turn(ENC_1, 1);
                CHECK(dyn_part == DY_PARTS - 1 && master_cells_now()[2] == DY_LEVEL, "the chooser at its end: %u", dyn_part);
                hr_turn(ENC_2, -5), hr_run(2);
                CHECK(mix[X_MASTER] < lv, "the master level from the dynamics page: %g (was %g)", mix[X_MASTER], lv);
                mix[X_MASTER] = lv;
                hr_run(100);
                CHECK(strstr(con_want[6], "dynamics"), "the dynamics page's title: %s", con_want[6]);
                hr_run(50);
                CHECK(!strncmp(sc_sig[1], "3 ", 2) && strstr(sc_sig[1], "song sendA sendB insert mix"),
                      "the set's tabs: its stages, INSERT lit (%s)", sc_sig[1]);
                hr_down(stage_btn[3]), hr_turn(ENC_TYPE, 1), hr_up(stage_btn[3]);
                CHECK(master_page() == 2, "past the dynamics: TYPE stops at the last page, %u", master_page());
                hr_down(stage_btn[3]), hr_turn(ENC_TYPE, -1), hr_up(stage_btn[3]);
                CHECK(master_page() == 1, "TYPE back: the EQ, %u", master_page());
                {                           /* M2: the master against bypass (the set's INSERT held + OK,
                                             * as a track's stage); the wall stays; a song clears it */
                    unsigned on = 0, off = 0;
                    hr_down(stage_btn[3]), hr_press(B_OK), hr_up(stage_btn[3]);
                    CHECK(master_byp && strstr(status, "master"), "master bypass: %u '%s'", master_byp, status);
                    for (k = 0; k < 800; k++) {
                        hr_run(1);
                        if (hr_leds >> 3 & 1)
                            on++;
                        else
                            off++;
                    }
                    CHECK(on > 100 && off > 100, "INSERT's LED blinks while the master is bypassed: %u %u", on, off);
                    CHECK(!master_s.eq_on && master_gr < 0.01f, "bypassed: the EQ still on (%u)", master_s.eq_on);
                    hr_down(stage_btn[3]), hr_press(B_OK), hr_up(stage_btn[3]);
                    hr_run(2);
                    CHECK(!master_byp && master_s.eq_on, "the master back: %u %u", master_byp, master_s.eq_on);
                    hr_down(stage_btn[1]), hr_press(B_OK), hr_up(stage_btn[1]);     /* SEND A: T1's FX B */
                    CHECK(strstr(status, "SEND A bypassed") && (focus_track == 0 ? ui.bypass : tracks[0].bypass) & 1u << S_FX2,
                          "the set's SEND A held + OK: its bypass (%s)", status);
                    for (k = on = off = 0; k < 800; k++) {
                        hr_run(1);
                        if (hr_leds >> 1 & 1)
                            on++;
                        else
                            off++;
                    }
                    CHECK(on > 100 && off > 100, "SEND A's LED blinks while bypassed: %u %u", on, off);
                    hr_down(stage_btn[1]), hr_press(B_OK), hr_up(stage_btn[1]);
                    CHECK(strstr(status, "SEND A on") && !((focus_track == 0 ? ui.bypass : tracks[0].bypass) & 1u << S_FX2),
                          "SEND A back on (%s)", status);
                }
                CHECK(cfg_write("1:/MST.CFG", 0), "master: save");
                {
                    float dr = master_v[MA_DRIVE];
                    master_v[MA_LO] = 0, master_v[MA_THR] = -30, master_v[MA_DRIVE] = 0, master_byp = 1;
                    CHECK(cfg_load("1:/MST.CFG"), "master: load");
                    CHECK(!master_byp, "a song load clears the master's bypass");
                    load_all();
                    CHECK(master_v[MA_LO] > 0 && master_v[MA_THR] == -10 && master_v[MA_DRIVE] == dr,
                          "master: not kept: %g %g %g", master_v[MA_LO], master_v[MA_THR], master_v[MA_DRIVE]);
                }
                f_unlink("1:/MST.CFG");
                master_v[MA_LO] = 0, master_v[MA_LOF] = 200, master_v[MA_DRIVE] = 0;
                hr_run(500), set_back();
                CHECK(!set_paged && !set_focus && ui.focus == ST_VOICE, "out of the set: focus %u", ui.focus);
            }
            mix_page = 0;
            hr_press(stage_btn[4]);         /* ARP/SEQ: MIX, the track's level and sends on its first page */
            CHECK(ui.focus == S_MIX && mix_page == 0 && mix_cell(1) == X_TSEND, "ARP/SEQ: focus %u page %u",
                  ui.focus, mix_page);
        }
        hr_press(stage_btn[2]);
        CHECK(ui.focus == ST_VOICE, "VOICE");
        hr_press(stage_btn[4]);
        CHECK(ui.focus == S_MIX, "and MIX is MIX again");
        hr_down(stage_btn[4]), hr_press(B_OK), hr_up(stage_btn[4]);
        CHECK(ui.bypass & 1u << S_MIX && !(ui.bypass & MFX_BYPASS), "MIX's bypass: %x", ui.bypass);
        ui.bypass = 0;
        focus_track = 0, track_use(0);
        had = (unsigned)ui.bypass;
        (void)had;
        tracks[0].send = tracks[0].send2 = 0;
        hr_key_down(0), hr_run(100), hr_key_up(0), hr_run(150);     /* a delay on send B: a tail only through it */
        hr_run(1200), dry = hr_rms;
        tracks[0].send2 = 100;
        hr_key_down(0), hr_run(100), hr_key_up(0), hr_run(150);
        hr_run(100), wet = hr_rms;
        CHECK(wet > 4 * dry + 1e-4f, "send B: no tail: %g, %g", (double)dry, (double)wet);
        tracks[0].send2 = 0;
        {                                   /* a true send: the dry never moves, the return is all of it */
            struct slot *sb = &tracks[1].slots_[S_FX2];
            const struct mod_desc *real = sb->desc;
            float base, sent, ret;
            int mi = sb->mix_i;
            CHECK(mi >= 0 && !strcmp(sb->desc->params[mi].name, "mix"), "send: no return on the delay");
            track_use(1), spy_on(sb, (unsigned)mi), slot_set(S_FX2, (unsigned)mi, 40), track_use(0);
            CHECK(spy_v == 100, "send: the effect's mix is %g, not 100", (double)spy_v);
            sb->desc = real;
            sb->value[mi] = 0;              /* the dry alone: the last test's tail muted (stereo's is loud) */
            hr_key_down(0), hr_run(300);    /* one note: the next is another voice, its level too */
            hr_run(1000), base = hr_rms;
            tracks[0].send2 = 100;
            hr_run(1000), sent = hr_rms;
            CHECK(fabsf(sent - base) < 0.03f * base, "send at return 0 moved the dry: %g, %g", (double)base, (double)sent);
            track_use(1), ui.bypass |= 1u << S_FX2, track_use(0);
            sb->value[mi] = 100;
            hr_run(1000), ret = hr_rms;
            CHECK(fabsf(ret - base) < 0.03f * base, "a bypassed send moved the dry: %g, %g", (double)base, (double)ret);
            track_use(1), ui.bypass &= ~(1u << S_FX2), track_use(0);
            hr_key_up(0);
            tracks[0].send2 = 0;
            hr_run(1500);
        }
    }
    {                                       /* hold's notes into euclid through mutes and OK: what the user lost */
        unsigned k, n, t, sn;
        focus_track = 0, track_use(0), mix[X_GRID] = 2;
        for (t = 0; t < NTRACKS; t++)
            tracks[t].muted = tracks[t].mute_due = 0, tracks[t].live_mute = tracks[t].scene_mute = 0;
        stage(0);
        matrix_load(S_MIDI, "hold"), matrix_load(S_MFX, "euclid");
        if (!ui.running)
            play_stop(), hr_run(50);
        hr_key_down(0), hr_key_down(16), hr_key_up(16), hr_key_up(0), hr_run(800);  /* held by hold */
#define PLAYS(what) do { for (sn = 0, n = 0; n < 2000; n++) { hr_block(); for (k = 0; k < 128; k++) sn += sound_vel[k] != 0; } \
            CHECK(hold_count() == 2 && sn > 100 && !tracks[0].muted, what ": %u held, sounded %u, muted %u", hold_count(), sn, \
                  tracks[0].muted); } while (0)
        PLAYS("before");
        /* out of the scope, OK with a mute waiting fires it: the set stays */
        hr_down(B_TRACKS), tap_black(0), hr_up(B_TRACKS), hr_run(2);
        CHECK(tracks[0].mute_due, "a mute waits");
        hr_press(B_OK), hr_run(5);
        CHECK(hold_count() == 2 && tracks[0].muted && !tracks[0].mute_due, "OK out of the scope: %u held, muted %u", hold_count(),
              tracks[0].muted);
        hr_run(600);
        hr_down(B_TRACKS), tap_black(0), hr_up(B_TRACKS), hr_run(2);
        hr_press(B_OK), hr_run(5);
        PLAYS("OK, OK out of the scope");
        /* in it, OK and OK quickly, each firing a change: no panic (T3 a voice: an empty track
         * has nothing to mute, since 2026-11-23) */
        if (track_empty(2)) {
            track_use(2);
            slots[S_ENGINE].file = find_file("wavetable", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
            track_use(focus_track), hr_run(5);
        }
        face(UI_SET_FACE);                  /* (the scope latched: TRACKS + OK is the set, B1) */
        tap_black(0), hr_run(2), hr_press(B_OK), hr_run(5);
        tap_black(2), hr_run(2), hr_press(B_OK), hr_run(5);
        CHECK(tracks[0].muted && tracks[2].muted, "both mutes fired");
        hr_run(600);
        tap_black(0), hr_run(2), hr_press(B_OK), hr_run(5);
        tap_black(2), hr_run(2), hr_press(B_OK), hr_run(5);
        face(UI_SOUND_FACE), hr_run(5);
        PLAYS("OK twice firing");
        /* the grid at now: quick taps each do it */
        mix[X_GRID] = 0;
        hr_down(B_TRACKS);
        tap_black(0), hr_run(5);
        CHECK(tracks[0].muted, "now: the first tap");
        tap_black(0), hr_run(5);
        hr_up(B_TRACKS), hr_run(5);
        mix[X_GRID] = 2;
        PLAYS("two quick taps at now");
        {                                   /* a track with no voice: its column says where its notes go */
            static struct shuttle_view tv;
            unsigned ft = focus_track;
            float mo, mc;
            track_use(4);
            CHECK(!slots[S_ENGINE].mem && !slots[S_MIDI].mem, "T5 isn't empty for the midi column");
            matrix_load(S_MIDI, "seq");
            mo = mix[X_MOUT], mc = mix[X_MOUT_CH];
            mix[X_MOUT] = MOUT_SOURCE, mix[X_MOUT_CH] = 3;
            track_use(ft);
            view_tracks(&tv);
            CHECK(tv.col[4].midi && tv.col[4].out_ch == 3 && !tv.col[0].midi, "midi column: %u ch %u (T1 %u)",
                  tv.col[4].midi, tv.col[4].out_ch, tv.col[0].midi);
            track_use(4), mix[X_MOUT] = MOUT_OFF, track_use(ft);
            view_tracks(&tv);
            CHECK(tv.col[4].midi && !tv.col[4].out_ch, "midi column, out off: ch %u", tv.col[4].out_ch);
            track_use(4), mix[X_MOUT] = mo, mix[X_MOUT_CH] = mc, matrix_load(S_MIDI, 0), track_use(ft);
        }
        hr_press(BTN_FILTER), hr_run(2);    /* (a control aimed at a knob, and its checks, went in phase 6) */
        hr_press(BTN_ARPSEQ), hr_run(2);
        {                                   /* five held notes, drums, euclid, through a mute */
            unsigned e, nn, seen[128];
            static const unsigned keys[5] = { 0, 8, 16, 24, 32 };
#define DISTINCT(what, want) do { unsigned from = (hr_nout = 0), c = 0; memset(seen, 0, sizeof seen); hr_run(6000); \
                for (e = from; e < hr_nout; e++) if ((hr_out[e][0] & 0xF0) == 0x90 && hr_out[e][2]) seen[hr_out[e][1]] = 1; \
                for (e = 0; e < 128; e++) { c += seen[e]; } printf("  %s: %u distinct notes, %u held, muted %u\n", what, c, hold_count(), tracks[0].muted); \
                CHECK(c >= want, what ": %u distinct notes", c); } while (0)
            for (e = 0; e < nfiles && strcmp(files[e].title, "drums"); e++)
                ;
            slots[S_ENGINE].file = (int)e, slots[S_ENGINE].nvalues = 0;
            reload_all(), hr_run(20);
            CHECK(slots[S_ENGINE].mem && !strcmp(slots[S_ENGINE].desc->name, "drums"), "drums for the hold test");
            mix[X_MOUT] = MOUT_CHAIN, mix[X_GRID] = 2;
            for (nn = 0; nn < 5; nn++)
                hr_key_down(keys[nn]), hr_run(5);
            for (nn = 0; nn < 5; nn++)      /* five keys, let go: a new set of five */
                hr_key_up(keys[nn]), hr_run(5);
            CHECK(hold_count() == 5, "five keys: %u held", hold_count());
            DISTINCT("five held", 4);
            hr_down(B_TRACKS), tap_black(0), hr_up(B_TRACKS);    /* mute, on the grid */
            hr_run(2500);
            CHECK(tracks[0].muted, "not muted");
            hr_run(500);
            hr_down(B_TRACKS), tap_black(0), hr_up(B_TRACKS);
            hr_run(2500);
            DISTINCT("after a mute", 4);
            mix[X_GRID] = 0;
            hr_down(B_TRACKS), tap_black(0), hr_up(B_TRACKS), hr_run(800);
            hr_down(B_TRACKS), tap_black(0), hr_up(B_TRACKS), hr_run(800);
            DISTINCT("after a mute at once", 4);
            /* a key on the muted track: frozen, the set stays (what a latch did by itself) */
            matrix_set(S_MIDI, "freeze", 1);
            tmute(0, 1), hr_run(50);
            hr_key_down(0), hr_run(20), hr_key_up(0), hr_run(20);
            CHECK(hold_count() == 5 && !keys_down(), "frozen: a key on the muted track: %u held, %u keys", hold_count(), keys_down());
            tmute(0, 0), hr_run(50);
            DISTINCT("after a key on the muted track", 4);
            matrix_set(S_MIDI, "freeze", 0), hr_run(5);
            hr_key_down(8), hr_run(5), hr_key_up(8), hr_run(5);  /* latching: a new chord, as ever */
            CHECK(hold_count() == 1, "a key, latching: %u held", hold_count());
            matrix_load(S_MFX, 0), matrix_load(S_MIDI, "euclid"), hr_run(20);  /* (as before hold: euclid the source) */
            mix[X_GRID] = 2, mix[X_MOUT] = MOUT_KEYS;
        }
        {                                   /* a scene stored before a track existed keeps it out */
            unsigned kb11 = 8 * (10 % 5) + 5 + 10 / 5;     /* black 11: scene 1 */
#define SCENE_KEY kb11
            CHECK(track_empty(4) && !track_empty(0), "the test wants T5 empty");
            hr_down(B_TRACKS), hr_down(B_KEEP), hr_key_down(SCENE_KEY), hr_key_up(SCENE_KEY), hr_up(B_KEEP), hr_up(B_TRACKS), hr_run(5);
            CHECK(sets[0].used && sets[0].mute[4] && !sets[0].mute[0], "empty stored: T5 mute %u, T1 %u", sets[0].mute[4], sets[0].mute[0]);
            mix[X_GRID] = 0;
            hr_down(B_TRACKS), hr_key_down(SCENE_KEY), hr_key_up(SCENE_KEY), hr_up(B_TRACKS), hr_run(5);
            CHECK(!tracks[4].muted, "T5, still empty, muted by a scene: its first sound wouldn't play");
            tracks[4].slots_[S_ENGINE] = tracks[0].slots_[S_ENGINE];     /* it has a voice now */
            hr_down(B_TRACKS), hr_key_down(SCENE_KEY), hr_key_up(SCENE_KEY), hr_up(B_TRACKS), hr_run(5);
            CHECK(tracks[4].muted, "T5, made since, kept playing through the scene");
            memset(&tracks[4].slots_[S_ENGINE], 0, sizeof tracks[4].slots_[S_ENGINE]), tmute(4, 0);
            mix[X_GRID] = 2;
        }
        {   /* The set's seed: a patch keeps it and each instance differs; none in the file, a fresh one. */
            uint32_t a, b;
            mix[X_SEED] = 1234;
            CHECK(cfg_write("1:/SEED.CFG", 0), "seed: save");
            mix[X_SEED] = 77;
            CHECK(cfg_load("1:/SEED.CFG") && (int)mix[X_SEED] == 1234, "seed: the patch's is %g", mix[X_SEED]);
            a = seed_of(S_ENGINE, 0), b = seed_of(S_ENGINE, 1);
            CHECK(a != b, "seed: two voices start alike");
            CHECK(a == seed_of(S_ENGINE, 0), "seed: not the same for the same patch");
            mix[X_SEED] = 1235;
            CHECK(a != seed_of(S_ENGINE, 0), "seed: another set starts alike");
            mix[X_SEED] = -1;
            load_all();
            CHECK(mix[X_SEED] >= 0, "seed: a set with none stays without one");
        }
    }
    {   /* A list run: loaded from its view, MEMORY at the next; a song twice, its place by order */
        static const char list[] = "# tonight\n1 9\n  1  # again\n";
        char p3[40];
        lists_clear();
        list_path(p3, 0), home_dirs(), f_mkdir(p_lists);
        file_put(p3, list);
        patch_scan();
        CHECK(list_len[0] == 3 && list_slot(lists[0][0]) == 1 && list_slot(lists[0][1]) == 9 && list_slot(lists[0][2]) == 1,
              "list read: %u", list_len[0]);
        ui.list_keys = 1;                   /* (as on the song list: MEMORY follows the set) */
        list_view = 0, list_cur = 0, list_pick_set(1), load_patch(1);
        CHECK(patch == 1 && patch_shown == 9 && !strncmp(status, "list A1/3 next ", 15) && (strstr(status, song_called(9)) || strstr(status, song_short(9))),
              "list: %u %u %s", patch, patch_shown, status);
        list_pick_set(9), load_patch(9);
        CHECK(patch_shown == 1 && list_at == 1 && list_cur == 2, "list 2: shown %u at %d", patch_shown, list_at);
        list_pick_set(1), load_patch(1);
        CHECK(list_at == 2 && strstr(status, "the last"), "list 3: at %d %s", list_at, status);
        lists_clear(), patch_scan(), load_patch(1);
        CHECK(list_run < 0 && patch_shown == 1, "no list: shown %u", patch_shown);
        ui.list_keys = 0;
    }
    {   /* BACK (PLAN 2.5, D3): one copy, taken just before each destructive act (a module swapped,
         * a state or a scene overwritten, a song loaded); TRACKS + NO puts it back, and again swaps
         * forward, so a BACK by accident costs nothing. The undo ring, its points, the track as
         * saved and the undo of an undo went with D3 (their checks with them). */
        int lg = launch_grid, wt = find_file("wavetable", MOD_ENGINE), was, k;
        float v2;
        load_patch(1), mix[X_GRID] = 0, hr_run(600);
        if (ui.running)
            hr_press(B_PLAY), hr_run(20);
        {                                   /* cfg_val's own whole numbers: as the C library's */
            static const float cv[] = { 0, -0.0f, 1, -1, 7, 60, 999999, -999999, 1e6f, 1000001, 16777215, -16777216,
                                        2e9f, -2e9f, 3e9f, 0.5f, -2.25f, 1234.5f, 1e-7f, 123456.7f, 1.5e7f };
            char a[40], b[40];
            unsigned q;
            for (q = 0; q < sizeof cv / sizeof cv[0]; q++) {
                float v = cv[q];
                int na = cfg_val(a, sizeof a, v);
                int nb = (v >= 1e6f || v <= -1e6f) && v < 2e9f && v > -2e9f && v == (float)(long)v
                             ? snprintf(b, sizeof b, " %ld", (long)v) : snprintf(b, sizeof b, " %g", v);
                CHECK(na == nb && !strcmp(a, b), "cfg_val(%g): '%s' (%d), the library's '%s' (%d)", v, a, na, b, nb);
                na = cfg_val(a, 4, v), nb = (int)strlen(b);
                CHECK(na == nb && strlen(a) == (nb < 3 ? (unsigned)nb : 3u) && !strncmp(a, b, 3), "cfg_val(%g) cut to 4: '%s'", v, a);
            }
        }
        focus_track = 0, track_use(0), ui.focus = ST_VOICE;
        if (slots[S_ENGINE].file == wt)
            wt = find_file("polysaw", MOD_ENGINE);
        was = slots[S_ENGINE].file;
        {                                   /* a value of its own, in its range */
            const struct mod_param *q = &slots[S_ENGINE].desc->params[2];
            v2 = mod_round((q->min + q->max) / 2);
            v2 = slots[S_ENGINE].value[2] = v2 == slots[S_ENGINE].value[2] ? q->min : v2;
        }
        slot_set(S_ENGINE, 2, v2);
        pending = wt, hr_press(B_OK), hr_run(5);    /* a module swapped: destructive */
        CHECK(slots[S_ENGINE].file == wt && strstr(status, "BACK"), "BACK: a swap, said: %s", status);
        hr_down(B_TRACKS), hr_run(60);      /* TRACKS held: what BACK (+ NO) would take back (the review 21) */
        CHECK(strstr(sc_sig[18], "NO: back T1") && strstr(sc_sig[18], files[was].title), "BACK: TRACKS held: %s (%s, %u %u %u kind %u)", sc_sig[18], back_held_text() ? back_held_text() : "0", ui.tracks_down, ui.tracks_used, ui.keep_down, bk.kind);
        hr_down(B_NO), hr_up(B_NO), hr_up(B_TRACKS), hr_run(5);
        CHECK(slots[S_ENGINE].file == was && slots[S_ENGINE].value[2] == v2 && strstr(status, "back: "),
              "BACK: the swap back: file %d of %d, value %g, %s", slots[S_ENGINE].file, was, slots[S_ENGINE].value[2], status);
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(slots[S_ENGINE].file == wt && strstr(status, "forward: "), "BACK again: forward: file %d, %s",
              slots[S_ENGINE].file, status);
        with(B_TRACKS, B_NO), hr_run(5);    /* (the old one again, for the rest) */
        CHECK(slots[S_ENGINE].file == was, "BACK a third time: back again (%s)", status);
        {                                   /* a state overwritten; the first store of one is not */
            unsigned j = 4;                 /* (state 5, kept and put back after) */
            static struct scene_set keep;
            keep = scenes[j], scenes[j].used = 0;
            slots[S_ENGINE].value[2] = 11, slot_set(S_ENGINE, 2, 11);
            with_key(B_KEEP, 5 + j), hr_run(5);
            CHECK(scenes[j].used && scenes[j].v[S_ENGINE][2] == 11 && !strstr(status, "BACK"), "a state stored: %s", status);
            slots[S_ENGINE].value[2] = 22, slot_set(S_ENGINE, 2, 22);
            with_key(B_KEEP, 5 + j), hr_run(5);
            CHECK(scenes[j].v[S_ENGINE][2] == 22 && strstr(status, "BACK"), "a state overwritten: said %s", status);
            slots[S_ENGINE].value[2] = 33, slot_set(S_ENGINE, 2, 33);  /* a knob: not destructive */
            with(B_TRACKS, B_NO), hr_run(5);
            CHECK(scenes[j].v[S_ENGINE][2] == 11 && slots[S_ENGINE].file == was && slots[S_ENGINE].value[2] == 33,
                  "BACK: the state as it was (one copy: the swap stays): %g, file %d, knob %g (%s)",
                  scenes[j].v[S_ENGINE][2], slots[S_ENGINE].file, slots[S_ENGINE].value[2], status);
            with(B_TRACKS, B_NO), hr_run(5);
            CHECK(scenes[j].v[S_ENGINE][2] == 22, "BACK again: the state forward: %g", scenes[j].v[S_ENGINE][2]);
            scenes[j] = keep;
        }
        {                                   /* a scene overwritten */
            unsigned j = 4, used = sets[j].used;   /* (scene 5, put back after) */
            uint8_t st[NTRACKS], mu[NTRACKS];
            memcpy(st, sets[j].state, sizeof st), memcpy(mu, sets[j].mute, sizeof mu);
            sets[j].used = 0, tracks[0].live_mute = 0;
            with_key(B_KEEP, 10 + j), hr_run(5);
            CHECK(sets[j].used && !sets[j].mute[0] && (!strstr(status, "BACK") || strstr(status, " new")),
                  "a scene stored: %s", status);  /* (BACK: only for the states it made) */
            tracks[0].scene_mute = 1;
            with_key(B_KEEP, 10 + j), hr_run(5);
            CHECK(sets[j].mute[0] && strstr(status, "BACK"), "a scene overwritten: said %s", status);
            with(B_TRACKS, B_NO), hr_run(5);
            CHECK(sets[j].used && !sets[j].mute[0], "BACK: the scene as it was: T1 muted %u (%s)", sets[j].mute[0], status);
            with(B_TRACKS, B_NO), hr_run(5);
            CHECK(sets[j].mute[0], "BACK again: the scene forward (%s)", status);
            sets[j].used = used, tracks[0].scene_mute = tracks[0].live_mute = 0;
            memcpy(sets[j].state, st, sizeof st), memcpy(sets[j].mute, mu, sizeof mu);
        }
        /* a song loaded: the song left comes back as it was, under its own number, unsaved
         * changes and all (the user, 2026-11-15: back across a load) */
        tracks[0].level = 27, song_dirty = 1, load_patch(9);
        CHECK(patch == 9 && strstr(status, "BACK"), "a load: So%02u, said %s", patch, status);
        mix[X_GRID] = 0;
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(patch == 1 && tracks[0].level == 27 && song_dirty && strstr(status, song_called(1)),
              "BACK across the load: So%02u, level %g, dirty %u (%s)", patch, tracks[0].level, song_dirty, status);
        mix[X_GRID] = 0;                    /* (So01's own grid came back with it) */
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(patch == 9 && tracks[0].level != 27 && strstr(status, "forward"), "BACK again: So%02u (%s)", patch, status);
        if (!ui.running)                    /* playing: a song comes back on the grid, as a load does */
            hr_press(B_PLAY);
        hr_run(50);
        mix[X_GRID] = 2;
        {
            unsigned g = 0;
            while (!on_grid(clk.pos) && g++ < 5000)
                hr_run(1);
            hr_run(100);
        }
        load_all_t = 0;
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(back_due && song_due == 1 && patch == 9, "BACK at the grid: due %u, song %u, So%02u (%s)", back_due, song_due, patch, status);
        hr_press(B_NO), hr_run(5);
        CHECK(!back_due && !song_due && patch == 9, "BACK called off: %u %u", back_due, song_due);
        with(B_TRACKS, B_NO), hr_run(5);
        for (k = 0; back_due && k < 4000; k++)
            hr_run(1);
        CHECK(!back_due && patch == 1 && k > 0, "BACK on the grid: So%02u after %d", patch, k);
        if (ui.running)
            hr_press(B_PLAY), hr_run(20);
        mix[X_GRID] = 0;
        bk_drop();                          /* (none: as at power-on) */
        with(B_TRACKS, B_NO), hr_run(5);
        CHECK(patch == 1 && strstr(status, "nothing to take back"), "BACK with no copy: %s", status);
        mix[X_GRID] = lg;
    }
    {   /* Pages with SELECT (D34, was D25's held stage): FILTER tapped, SELECT goes through VOICE's
         * pages, the ends stop it, nothing is chosen */
        unsigned last;
        int was;
        slots[S_ENGINE].file = find_file("wavetable", MOD_ENGINE);
        swap_slot(S_ENGINE);
        was = slots[S_ENGINE].file;
        last = slot_pages(&slots[S_ENGINE]) - 1;   /* (the module's pages, not its values by fours) */
        ui.focus = 0, slots[S_ENGINE].param_page = 0;
        hr_press(BTN_FILTER), hr_turn(ENC_TYPE, 1), hr_turn(ENC_TYPE, 1);
        CHECK(shown_stage() == 2 && slots[S_ENGINE].param_page == 2, "SELECT pages: shown %u, page %u", shown_stage(), slots[S_ENGINE].param_page);
        hr_turn(ENC_TYPE, 9);
        CHECK(slots[S_ENGINE].param_page == last, "SELECT pages: past the end, page %u of %u", slots[S_ENGINE].param_page, last);
        hr_turn(ENC_TYPE, -20);
        CHECK(slots[S_ENGINE].param_page == 0 && slots[S_ENGINE].file == was && pending == -2,
              "SELECT pages: back to page 1 (page %u, pending %d)", slots[S_ENGINE].param_page, pending);
    }
    {   /* The peek: a stage held + 1-4 shows that stage while held and goes back on the release;
         * held + TYPE + 1-4 pages it for the peek only; the next peek opens on the page worked on
         * (no peek page memory: the user, 2026-11-20) */
        float v0;
        unsigned mp = mix_page;
        stage(1), hr_run(20);                           /* VOICE worked on */
        CHECK(ui.focus == 2, "peek: VOICE focus %u", ui.focus);
        mix_page = 0;
        hr_down(BTN_ARPSEQ), hr_turn(ENC_TYPE, 3), hr_run(20);
        CHECK(shown_stage() == S_MIX && mix_page == 1 && strstr(sc_sig[2], "T1 list"),
              "peek: ARP/SEQ + TYPE: shown %u, page %u, title \"%s\"", shown_stage(), mix_page, sc_sig[2]);
        hr_turn(ENC_1, 1), hr_turn(ENC_1, -1), hr_up(BTN_ARPSEQ), hr_run(20);
        CHECK(ui.focus == 2 && shown_stage() == 2 && mix_page == 0,
              "peek: let go after 1-4: focus %u, shown %u, MIX's page %u (back to level)", ui.focus, shown_stage(), mix_page);
        hr_down(BTN_ARPSEQ), hr_turn(ENC_1, 1), hr_run(20);
        CHECK(shown_stage() == S_MIX && mix_page == 0,
              "peek: ARP/SEQ + 1 again: page %u, title \"%s\" (the page worked on, nothing remembered)", mix_page, sc_sig[2]);
        hr_turn(ENC_1, -1), hr_up(BTN_ARPSEQ), hr_run(20);
        CHECK(ui.focus == 2 && mix_page == 0, "peek: let go again: focus %u, page %u", ui.focus, mix_page);
        stage(0), hr_run(20);                           /* SOURCE worked on; VOICE peeked */
        v0 = slots[S_ENGINE].value[slot_cell(&slots[S_ENGINE], 0)];
        hr_down(BTN_FILTER), hr_turn(ENC_1, 2), hr_run(20);
        CHECK(shown_stage() == 2 && slots[S_ENGINE].value[slot_cell(&slots[S_ENGINE], 0)] != v0,
              "peek: FILTER + 1: shown %u, value %g (was %g)", shown_stage(), slots[S_ENGINE].value[slot_cell(&slots[S_ENGINE], 0)], v0);
        hr_turn(ENC_1, -2), hr_up(BTN_FILTER), hr_run(20);
        CHECK(ui.focus == 0 && shown_stage() == 0, "peek: FILTER let go: focus %u", ui.focus);
        mix_page = mp;
    }
    {   /* A module's own pages (abi 12): every map valid and whole; fm's turned, paged, aimed, its grid (13) */
        unsigned f, i, k;
        for (f = 0; f < nfiles; f++) {
            const char *err;
            const struct mod_desc *d = file_desc((int)f, &err);
            uint8_t seen[MAX_VALUES] = { 0 };
            if (!d || !d->npages)
                continue;
            CHECK(d->page_map, "%s: pages but no map", d->name);
            for (i = 0; i < 4 * d->npages; i++) {
                CHECK(d->page_map[i] == MOD_PAGE_NONE || d->page_map[i] < d->nparams, "%s: page map %u is %u",
                      d->name, i, d->page_map[i]);
                if (d->page_map[i] < d->nparams)
                    seen[d->page_map[i]] = 1;
            }
            if (d->abi >= 0x201 && d->picks)    /* what pick pages reach (2.1) */
                for (k = 0; k < d->npicks; k++)
                    for (i = 0; i < 3u * d->picks[k].n; i++)
                        if (d->picks[k].map[i] < d->nparams)
                            seen[d->picks[k].map[i]] = 1;
            /* modules/macro/poly.h leaves some off on purpose, kept for old sets: volume (the
             * mixer's), colour, attack and sustain with no gate, an aux that says little ("aux"
             * by its old name); an engine's own, past the 14, are on its pages */
            for (i = 0; i < d->nparams; i++)
                CHECK(seen[i] || (d->params[i].flags & MOD_P_HIDDEN)    /* (on no page by its flag: the host sets it) */
                      || (d->nparams >= 14 && !strcmp(d->author, "after Emilie Gillet")
                                  && (!strcmp(d->params[i].name, "volume") || !strcmp(d->params[i].name, "colour")
                                      || !strcmp(d->params[i].name, "aux") || !strcmp(d->params[i].name, "attack")
                                      || !strcmp(d->params[i].name, "sustain"))),
                      "%s: %s is on no page", d->name, d->params[i].name);
        }
        CHECK(find_file("fm4", MOD_ENGINE) == find_file("fm", MOD_ENGINE) && find_file("fm", MOD_ENGINE) >= 0,
              "a song naming fm4 doesn't find fm");
        slots[S_ENGINE].file = find_file("fm4", MOD_ENGINE);   /* as an old song would */
        swap_slot(S_ENGINE);
        {                                   /* abi 15: the cost follows the operators in use */
            const struct mod_desc *d = slots[S_ENGINE].desc;
            unsigned full, two, q;
            for (q = 0; q < 21; q++)        /* its own first sound: four in use (the slot's numbers */
                slot_set(S_ENGINE, q, d->params[q].def);    /* here are a test's, put back after) */
            full = cost_slot(&slots[S_ENGINE], 4);
            slot_set(S_ENGINE, 18, 0);       /* out 3 */
            slot_set(S_ENGINE, 11, 0);       /* 4>3 */
            two = cost_slot(&slots[S_ENGINE], 4);
            CHECK(full == cost_engine(d, 4) && two * 1000 >= full * 570 && two * 1000 <= full * 590,
                  "fm's cost: four in use %u (table %u), two %u", full, cost_engine(d, 4), two);
            for (q = 0; q < 21; q++)
                slot_set(S_ENGINE, q, slots[S_ENGINE].value[q]);
        }
        CHECK(slot_mapped(&slots[S_ENGINE]) && slot_pages(&slots[S_ENGINE]) == 14, "fm: not paged");
        ui.focus = 2, slots[S_ENGINE].param_page = 0;
        hr_run(40);                         /* (the body clears in six pieces) */
        CHECK(strstr(con_want[3], "fm [play]"), "fm: lab row 3: %s", con_want[3]);   /* PLAN 4.2: the playable four */
        CHECK(strstr(con_want[7], "depth") && strstr(con_want[10], "volume"), "fm: page 1: %s / %s", con_want[7], con_want[10]);
        {   /* the tables (abi 2.4, the owner 2026-12-06): a row a page, SELECT walks the rows */
            struct slot *sl = &slots[S_ENGINE];
            const struct mod_desc *d = sl->desc;
            struct shuttle_view gv;
            unsigned q, a4 = 0, atk2 = 0;
            float was;
            for (q = 0; q < d->nparams; q++) {
                if (!strcmp(d->params[q].name, "4>1")) a4 = q;
                if (!strcmp(d->params[q].name, "atk 2")) atk2 = q;
            }
            memset(&gv, 0, sizeof gv);
            view_slot_pages(&gv, sl);
            CHECK(!gv.grid_rows && !gv.pick, "fm: a table on the play page");
            sl->param_page = 5;             /* the matrix's first row: into operator 1 */
            memset(&gv, 0, sizeof gv);
            view_slot_pages(&gv, sl);
            CHECK(gv.grid_first == 5 && gv.grid_rows == 4 && gv.map[4 * 5 + 3] == a4, "fm: matrix not a table (%u, %u)",
                  gv.grid_first, gv.grid_rows);
            hr_run(40);
            CHECK(strstr(con_want[3], "fm [into 1]") && strstr(con_want[10], "4>1"), "fm: matrix: %s / %s",
                  con_want[3], con_want[10]);
            was = sl->value[a4];
            hr_turn(ENC_4, 3), hr_run(2);
            CHECK(sl->value[a4] != was, "fm: knob 4 didn't turn 4>1");
            slot_set(S_ENGINE, a4, sl->value[a4] = was);
            hr_turn(ENC_TYPE, 5), hr_run(2);    /* SELECT on through the rows: into the env table */
            CHECK(sl->param_page == 10 && d->page_map[4 * 10] == atk2, "fm: SELECT 5 rows on: page %u", sl->param_page);
            CHECK(tgt_offered(S_ENGINE, a4) && tgt_offered(S_ENGINE, atk2), "fm: an LFO's offers");
            memset(&gv, 0, sizeof gv);
            view_slot_pages(&gv, sl);
            CHECK(gv.grid_first == 9 && view_kind(&gv, sl) && gv.view == VIEW_KIND && gv.kind == MOD_VIEW_ENV,
                  "fm: env's row: its envelope over the table");
        }
        slots[S_ENGINE].param_page = 0;
        {   /* past the 32nd parameter (2026-11-09: fm's envelopes, 33-54, were out of reach) */
            const struct mod_desc *d = slots[S_ENGINE].desc;
            unsigned ai = 0, pg, kn = 4, f, sk;
            while (ai < d->nparams && strcmp(d->params[ai].name, "atk 1"))
                ai++;
            CHECK(ai >= 32 && ai < d->nparams, "fm: atk 1 is parameter %u", ai);
            for (pg = 0; pg < d->npages && kn == 4; pg++)
                for (kn = 0; kn < 4 && d->page_map[4 * pg + kn] != ai; kn++)
                    ;
            pg--;
            CHECK(kn < 4, "fm: atk 1 on no page");
            if (kn < 4 && ai >= 32) {
                float lt = mix[X_L1TO], la = mix[X_L1AMT];   /* the LFO reaches it (a control did, till phase 6) */
                CHECK(!strcmp(lfo_target_name(tgt(S_ENGINE, ai), 1), "VOICE atk 1"), "fm: atk 1 named %s",
                      lfo_target_name(tgt(S_ENGINE, ai), 1));
                mix[X_L1TO] = (float)tgt(S_ENGINE, ai), mix[X_L1AMT] = 100, hr_run(5);
                CHECK(msrc[M_LFO1].t == tgt(S_ENGINE, ai), "fm: the LFO on atk 1 doesn't play (on %u)", msrc[M_LFO1].t);
                mix[X_L1TO] = lt, mix[X_L1AMT] = la, hr_run(5);
            }
            for (f = 0, sk = nfiles; f < nfiles; f++)   /* seq on SOURCE: LFO 1's list reaches VOICE */
                if (!strcmp(files[f].title, "seq"))  /* past seq's settings, not through its steps */
                    sk = f;
            if (sk < nfiles) {
                int was = slots[S_MIDI].file;
                unsigned n;
                slots[S_MIDI].file = (int)sk, swap_slot(S_MIDI), hr_run(10);
                mix[X_L1TO] = 0, stage(4);
                CHECK(mix_goto(X_L1TO) == 0, "LFO 1 to not under encoder 1 (seq)");
                for (n = 1; n <= 40 && !(mix[X_L1TO] > 0 && tgt_slot((unsigned)mix[X_L1TO]) == S_ENGINE); n++)
                    hr_turn(ENC_1, 1);
                CHECK(n - 1 <= 9, "LFO 1 to: %u turns from none to VOICE past seq (%s)", n - 1, status);
                mix[X_L1TO] = 0;
                slots[S_MIDI].file = was, swap_slot(S_MIDI), hr_run(10), stage(1);
            }
        }
        for (k = 1; k < 5; k++)             /* the stage again: its next tab (a table at once) */
            hr_press(BTN_FILTER), hr_run(2);
        CHECK(slots[S_ENGINE].param_page == 13, "fm: paged to %u", slots[S_ENGINE].param_page);
        hr_run(20);
        CHECK(strstr(con_want[3], "[voice]") && strstr(con_want[7], "spread") && strstr(con_want[8], "glide"),
              "fm4 voice page: %s / %s / %s", con_want[3], con_want[7], con_want[8]);
        hr_press(BTN_FILTER), hr_run(2);
        CHECK(slots[S_ENGINE].param_page == 0, "fm: didn't wrap: %u", slots[S_ENGINE].param_page);
        hr_turn(ENC_TYPE, 16);              /* SELECT (D34): to its last page, the end stops it */
        CHECK(slots[S_ENGINE].param_page == 13, "fm: SELECT to the end %u", slots[S_ENGINE].param_page);
        slots[S_ENGINE].param_page = 0;
    }
    {                                       /* a state's program: out to the external synth */
        static char text[CFG_MAX];
        unsigned k, n;
#define PC_SENT(pg) ({ int f_ = 0; for (k = 0; k < hr_nout; k++) f_ |= hr_out[k][0] == 0xC2 && hr_out[k][1] == (pg) - 1; f_; })
        track_use(1);
        mix[X_MOUT] = MOUT_KEYS, mix[X_MOUT_CH] = 3, mix[X_PGM] = 5, mix[X_GLIDE] = 0;
        hr_nout = 0, hr_run(2);
        CHECK(PC_SENT(5), "program: 5 not sent on ch 3 (%u out)", hr_nout);
        hr_nout = 0, hr_run(2);
        CHECK(!PC_SENT(5), "program: sent again unchanged");
        track_use(1), scene_go(1, 0), mix[X_PGM] = 9;
        hr_nout = 0, hr_run(2);
        CHECK(PC_SENT(9), "program: turned to 9, not sent");
        track_use(1), scene_go(0, 0), hr_nout = 0, hr_run(2);
        CHECK(PC_SENT(5), "program: state 1's not sent");
        track_use(1), scene_go(1, 0), hr_nout = 0, hr_run(2);
        CHECK(PC_SENT(9), "program: state 2's not sent");
        track_use(1), n = cfg_text(text, sizeof text, 1, 0, ~0u, 0, 1);
        cfg_from = text, cfg_from_n = n, cfg_load(0), reload_all();
        hr_nout = 0, hr_run(2);
        track_use(1);
        CHECK(PC_SENT(9) && mix[X_PGM] == 9, "program: not again after a load (%g)", (double)mix[X_PGM]);
        mix[X_MOUT] = MOUT_OFF, mix[X_PGM] = 7, hr_nout = 0, hr_run(2);
        CHECK(!PC_SENT(7), "program: sent with midi out off");
        track_use(1), scene_go(0, 0);
        mix[X_PGM] = 0, mix[X_MOUT] = MOUT_KEYS, mix[X_MOUT_CH] = 2;
        scenes[0].used = scenes[1].used = 0;
        track_use(focus_track);
#undef PC_SENT
    }
    {   /* a song naming a module the disk hasn't: the slot plays empty, the song keeps it, says so */
        static char orig[CFG_MAX], text2[CFG_MAX], text3[CFG_MAX], line[32];
        unsigned n = cfg_text(orig, sizeof orig, 1, 0, ~0u, 0, 1), k;
        const char *name, *at;
        track_use(0);
        name = slots[S_ENGINE].desc->name;
        snprintf(line, sizeof line, "\n%u %s ", S_ENGINE, name);
        at = strstr(orig, line);
        CHECK(at != 0, "missing module: no engine line for %s", name);
        if (at) {
            k = (unsigned)(at - orig);
            memcpy(text2, orig, k);
            k += (unsigned)snprintf(text2 + k, sizeof text2 - k, "\n%u nosuch ", S_ENGINE);
            memcpy(text2 + k, at + strlen(line), n - (unsigned)(at - orig) - strlen(line));
            k += n - (unsigned)(at - orig) - (unsigned)strlen(line);
            status[0] = 0;
            cfg_from = text2, cfg_from_n = k, cfg_load(0), reload_all(), hr_run(5);
            track_use(0);
            CHECK(slots[S_ENGINE].file < 0 && !slots[S_ENGINE].mem && !strcmp(slots[S_ENGINE].missing, "nosuch"),
                  "missing module: file %d, kept '%s'", slots[S_ENGINE].file, slots[S_ENGINE].missing);
            CHECK(strstr(status, "nosuch") && strstr(status, "not on disk"), "missing module: not said: %s", status);
            CHECK(!strcmp(slot_label(S_ENGINE), "nosuch?"), "missing module: shown as '%s'", slot_label(S_ENGINE));
            n = cfg_text(text3, sizeof text3, 1, 0, ~0u, 0, 1);
            snprintf(line, sizeof line, "\n%u nosuch ", S_ENGINE);
            CHECK(strstr(text3, line) != 0, "missing module: dropped from the saved song");
            slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE);     /* another in its place */
            swap_slot(S_ENGINE), hr_run(5);
            n = cfg_text(text3, sizeof text3, 1, 0, ~0u, 0, 1);
            CHECK(!strcmp(slot_label(S_ENGINE), "polysaw"), "missing module: polysaw shown as '%s'", slot_label(S_ENGINE));
            CHECK(slots[S_ENGINE].mem && !slots[S_ENGINE].missing[0] && !strstr(text3, line),
                  "missing module: still kept under polysaw");
            cfg_from = orig, cfg_from_n = (unsigned)strlen(orig), cfg_load(0), reload_all(), hr_run(5);
        }
        track_use(focus_track);
    }
    {   /* values by name (the "n" line, the review 4.2): a song whose module has since moved two
         * parameters and renamed a third loads each value where its name is now, the renamed one in
         * its place (reverb's input -> drive) */
        static char orig[CFG_MAX], text2[CFG_MAX], line[32];
        unsigned n, k;
        char *at, *bar1, *bar2, *bar3, *eol;
        struct slot *sl;
        track_use(0);
        slots[S_ENGINE].file = find_file("pluck", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;
        swap_slot(S_ENGINE), hr_run(5);
        sl = &slots[S_ENGINE];
        CHECK(sl->mem && !strcmp(sl->desc->params[0].name, "bridge") && !strcmp(sl->desc->params[1].name, "pick"),
              "by name: pluck's first two are not bridge, pick");
        slot_set(S_ENGINE, 0, sl->value[0] = 20), slot_set(S_ENGINE, 1, sl->value[1] = 70);
        slot_set(S_ENGINE, 2, sl->value[2] = sl->desc->params[2].min);
        scene = 0, scene_store(0);
        n = cfg_text(orig, sizeof orig, 1, 0, ~0u, 0, 1);
        snprintf(line, sizeof line, "\nn %u bridge|pick|", S_ENGINE);
        at = strstr(orig, line);
        CHECK(at != 0, "by name: no n line for pluck");
        memcpy(text2, orig, n + 1);
        at = text2 + (at - orig) + 1;       /* "n 1 pick|bridge|zz|...": swapped, the third renamed */
        bar1 = strchr(at, '|'), bar2 = strchr(bar1 + 1, '|'), bar3 = strchr(bar2 + 1, '|'), eol = strchr(at, '\n');
        CHECK(bar2 && bar2 < eol, "by name: n line too short");
        if (!bar3 || bar3 > eol)            /* (three names: the third the line's last) */
            bar3 = eol;
        k = (unsigned)snprintf(line, sizeof line, "n %u pick|bridge|zz", S_ENGINE);
        memmove(at + k, bar3, strlen(bar3) + 1);
        memcpy(at, line, k);
        cfg_from = text2, cfg_from_n = (unsigned)strlen(text2), cfg_load(0), reload_all(), hr_run(5);
        track_use(0);
        sl = &slots[S_ENGINE];
        CHECK(sl->value[0] == 70 && sl->value[1] == 20 && sl->value[2] == sl->desc->params[2].min
              && sl->desc->params[2].min != sl->desc->params[2].def,
              "by name: bridge %g pick %g (70, 20), the renamed one %g (kept in its place: %g, not its default)",
              sl->value[0], sl->value[1], sl->value[2], sl->desc->params[2].min);
        CHECK(scenes[0].v[S_ENGINE][0] == 70 && scenes[0].v[S_ENGINE][1] == 20, "by name: state 1 not matched (%g %g)",
              scenes[0].v[S_ENGINE][0], scenes[0].v[S_ENGINE][1]);
        cfg_from = orig, cfg_from_n = (unsigned)strlen(orig), cfg_load(0), reload_all(), hr_run(5);
        track_use(0);
        CHECK(slots[S_ENGINE].value[0] == 20 && slots[S_ENGINE].value[1] == 70, "by name: the song as saved, not as it was");
        track_use(focus_track);
    }
    {   /* macro's models browsed: each one's cost a voice (COSTS.CFG M line: model 15 174 at 4) */
        slots[S_ENGINE].file = find_file("macro", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;  /* its defaults */
        swap_slot(S_ENGINE);
        ui.focus = 2, slots[S_ENGINE].param_page = 0;
        hr_turn(ENC_1, 15 - (int)(slots[S_ENGINE].value[0] + 0.5f)), hr_run(30);
        CHECK((int)(slots[S_ENGINE].value[0] + 0.5f) == 15 && strstr(status, "macro 4.3%/voice"), "macro model %g: %s",
              slots[S_ENGINE].value[0], status);
        hr_turn(ENC_1, -3), hr_run(30);
        CHECK(strstr(status, "macro 9.4%/voice"), "macro model %g: %s", slots[S_ENGINE].value[0], status);
    }
    {   /* macro, a mono engine: its voices are instances: made again once the knob rests, not each step
         * (each was every track reloaded, the sound stopped: gemini_review.md, 2026-11-16) */
        unsigned page = mix_page, k = mix_goto(X_VOICES), n0 = ninst, j;
        CHECK(slots[S_ENGINE].mem && slots[S_ENGINE].desc->flags & MOD_F_MONO, "voices: macro not mono");
        float v0 = mix[X_VOICES];
        for (j = 0; j < 3; j++)
            turn(S_MIX, k, n0 > 2 ? -1 : 1, UI_NORMAL), hr_run(20);
        CHECK(ninst == n0 && (unsigned)(mix[X_VOICES] + 0.5f) != n0, "voices: remade at once (%u, was %u)", ninst, n0);
        hr_run(800);
        CHECK(ninst == (unsigned)(mix[X_VOICES] + 0.5f), "voices: %u instances once rested, knob %g", ninst, mix[X_VOICES]);
        while (mix[X_VOICES] != v0)
            turn(S_MIX, k, mix[X_VOICES] < v0 ? 1 : -1, UI_NORMAL);
        hr_run(800);
        CHECK(ninst == n0, "voices: %u back, was %u", ninst, n0);
        set_paged_show(0), mix_page = page;
    }
    {   /* An effect with nothing in or out for 3.5 s sleeps; a note wakes it; echoes still on
         * their way keep it awake. */
        unsigned k;
        for (k = S_MIDI; k <= S_MFX; k++)
            if (slot_kind[k] == MOD_MIDI && slots[k].file >= 0)
                slots[k].file = -1, swap_slot(k);
        slots[S_ENGINE].file = find_file("polysaw", MOD_ENGINE), slots[S_ENGINE].nvalues = 0;  /* its defaults */
        swap_slot(S_ENGINE);
        slots[S_FX1].file = find_file("delay", MOD_EFFECT);
        swap_slot(S_FX1);
        midi_input(0xB0 | (trk->midi_ch - 1), 123, 0);
        hr_run(4000);
        CHECK(slots[S_FX1].mem && slots[S_FX1].quiet >= FX_SLEEP, "fx asleep: quiet %u blocks of %u", slots[S_FX1].quiet, (unsigned)FX_SLEEP);
        midi_input(0x90 | (trk->midi_ch - 1), 60, 100), hr_run(100);
        CHECK(slots[S_FX1].quiet == 0 && hr_rms > 0.001f, "fx woken: quiet %u, rms %.4f", slots[S_FX1].quiet, hr_rms);
        midi_input(0x80 | (trk->midi_ch - 1), 60, 0), hr_run(1500);
        CHECK(slots[S_FX1].quiet < FX_SLEEP, "fx asleep 1.5 s after a note: echoes lost");
    }
    {                                       /* an empty INSERT's page: TAP + SAVE is still the transport */
        int was;
        slots[S_FX1].file = -1, swap_slot(S_FX1);
        hr_press(BTN_EFFECTS), hr_run(50);
        was = ui.running;
        play_stop(), hr_run(500);
        CHECK(ui.running == !was, "empty INSERT: TAP + SAVE did nothing (running %d)", ui.running);
        play_stop(), hr_run(500);
        CHECK(ui.running == was, "empty INSERT: TAP + SAVE again did nothing");
    }
    {                                       /* a choice open (TYPE turned, nothing loaded): the same */
        int was = ui.running, k;
        for (k = 0; k < 12; k++)
            hr_turn(ENC_TYPE, 1), hr_run(5);
        play_stop(), hr_run(500);
        CHECK(ui.running == !was, "a choice open: TAP + SAVE did nothing (pending %d)", pending);
        play_stop(), hr_run(500);
        CHECK(ui.running == was, "a choice open: TAP + SAVE again did nothing");
    }
    {                                       /* over the budget: asked first (limit, do it, cancel) */
        unsigned t, k, was4n;
        int was4;
        float was4v[MAX_VALUES];
        int f = find_file("fm", MOD_ENGINE);   /* (polysaw until the table of 2026-11-30: 161 at 8,
                                             * four fitted) */
        for (t = 0; t < 3; t++) {           /* two fms and a polysaw at 8: 65.3 % by the table */
            focus_track = t, track_use(t), mix[X_VOICES] = 8;
            slots[S_ENGINE].file = t < 2 ? f : find_file("polysaw", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
        }
        focus_track = 3, track_use(3), ui.focus = ST_VOICE, mix[X_VOICES] = 8;
        slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
        pending = f, hr_press(B_OK), hr_run(5);  /* a fourth: 89.9 %; one voice of it fits */
        CHECK(over_ask && !slots[S_ENGINE].mem && over_room >= 1 && over_room < 8 && strstr(status, "limit "), "over: not asked (%s)", status);
        hr_press(B_NO), hr_run(5);
        CHECK(!over_ask && !slots[S_ENGINE].mem && pending == -2, "over: MENU did not cancel (%s)", status);
        pending = f, hr_press(B_OK), hr_run(5);
        hr_turn(ENC_TYPE, 1), hr_run(5);
        CHECK(over_ask && over_pick == 1 && strstr(status, "do it"), "over: TYPE did not pick (%s)", status);
        hr_turn(ENC_TYPE, -1), hr_run(5);
        hr_press(B_OK), hr_run(5);
        CHECK(slots[S_ENGINE].mem && (unsigned)(mix[X_VOICES] + 0.5f) == over_room && cost_estimate(NTRACKS) <= COST_BUDGET,
              "over: limit gave %u voices, %u", (unsigned)(mix[X_VOICES] + 0.5f), cost_estimate(NTRACKS));
        slots[S_ENGINE].file = -1, swap_slot(S_ENGINE), mix[X_VOICES] = 8;
        pending = f, hr_press(B_OK), hr_run(5), hr_turn(ENC_TYPE, 1), hr_run(5), hr_press(B_OK), hr_run(5);
        CHECK(slots[S_ENGINE].mem && (unsigned)(mix[X_VOICES] + 0.5f) == 8, "over: do it did not load at 8");
        /* a drone over it (three fms and a polysaw at 8, then organism): no voices to give, so no "limit" */
        focus_track = 3, track_use(3), mix[X_VOICES] = 8;
        slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
        slots[S_ENGINE].file = f, slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
        focus_track = 4, track_use(4), ui.focus = ST_VOICE;
        was4 = slots[S_ENGINE].file, was4n = slots[S_ENGINE].nvalues;
        memcpy(was4v, slots[S_ENGINE].value, sizeof was4v);
        slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
        pending = find_file("organism", MOD_ENGINE), hr_press(B_OK), hr_run(5);
        CHECK(pending >= 0 && over_ask && over_room == 0 && over_pick == 2 && !strstr(status, "limit"),
              "over, a drone: offered %u voices (%s)", over_room, status);
        hr_turn(ENC_TYPE, 1), hr_run(5);
        CHECK(over_ask && over_pick == 1 && strstr(status, "do it"), "over, a drone: TYPE gave %u (%s)", over_pick, status);
        hr_turn(ENC_TYPE, 1), hr_run(5);
        CHECK(over_pick == 2, "over, a drone: TYPE went to %u, not round to cancel", over_pick);
        hr_press(B_NO), hr_run(5);
        CHECK(!over_ask && !slots[S_ENGINE].mem, "over, a drone: MENU did not cancel (%s)", status);
        for (t = 0; t < 4; t++)             /* back as it was */
            track_use(t), slots[S_ENGINE].file = -1, swap_slot(S_ENGINE);
        track_use(4), slots[S_ENGINE].file = was4, slots[S_ENGINE].nvalues = was4n;
        memcpy(slots[S_ENGINE].value, was4v, sizeof was4v), swap_slot(S_ENGINE);
        focus_track = 0, track_use(0), status[0] = 0;
        (void)k;
    }
    {   /* hold's set: silent while stopped, its own in each state, saved; black 11/12 the next free */
        unsigned n, a = 128, b = 128, k, s;
        int f = find_file("polysaw", MOD_ENGINE);
        focus_track = 0, track_use(0);
        slots[S_ENGINE].file = f, slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
        matrix_load(S_MIDI, "hold");
        for (s = 0; s < NSCENES; s++)
            scenes[s].used = s == scene;
        for (s = 0; s < NSETS; s++)
            sets[s].used = 0;
        set_on = -1;
        if (!ui.running)
            play_stop();
        hr_run(500);
        hr_key_down(20), hr_key_up(20), hr_run(20);
        a = hold_first();
        CHECK(a < 128 && sounding[a], "hold: not sounding while running");
        play_stop(), hr_run(20);
        CHECK(!ui.running && !sounding[a] && hold_has(a), "stop: hold's set not silent and kept (%u %u)", sounding[a], hold_has(a));
        play_stop(), hr_run(20);
        CHECK(ui.running && sounding[a], "start: hold's set not back");
        play_stop(), hr_run(20);
        hr_key_down(22), hr_run(20);        /* stopped, played by hand: sounds while held */
        b = hold_first();
        CHECK(b < 128 && b != a && !hold_has(a) && sounding[b], "stopped: a new chord not sounding");
        hr_key_up(22), hr_run(20);
        play_stop(), hr_run(20);   /* running */
        CHECK(sounding[b], "started: the new chord not sounding");
        s = scene;
        scene_store(scene);                 /* chord b kept (a tweak reaches a state only by KEEP) */
        {                                   /* SAVE held + an empty state's key: a copy there, then go */
            unsigned j, kj;
            for (j = 0; j < 5 && scenes[j].used; j++)
                ;
            CHECK(j < 5, "the test wants a free state");
            kj = 8 * ((5 + j) % 5) + 5 + (5 + j) / 5;   /* black 6 + j */
            hr_down(B_TRACKS), hr_down(B_KEEP), hr_key_down(kj), hr_key_up(kj), hr_up(B_KEEP);
            hr_key_down(kj), hr_key_up(kj), hr_key_down(kj), hr_key_up(kj), hr_up(B_TRACKS), hr_run(20);   /* twice: now */
            CHECK(scene == j && scene != s && scenes[scene].used && hold_has(b) && sounding[b],
                  "SAVE + black %u: not a copy (%s)", 6 + j, status);
        }
        k = scene;
        hr_key_down(20), hr_key_up(20), hr_run(20);     /* the new state's chord: a */
        CHECK(hold_has(a) && !hold_has(b) && sounding[a], "the new state's chord");
        scene_store(scene);                 /* chord a kept */
        scene_go(s, 0), hr_run(20);
        CHECK(hold_has(b) && !hold_has(a) && sounding[b] && !sounding[a], "back: the first state's chord");
        scene_go(k, 0), hr_run(20);
        CHECK(hold_has(a) && !hold_has(b) && sounding[a] && !sounding[b], "again: the second state's chord");
        for (n = 0; n < 5; n++) {           /* SAVE + black 11-15: the scenes stored */
            unsigned kn = 8 * ((10 + n) % 5) + 5 + (10 + n) / 5;
            hr_down(B_TRACKS), hr_down(B_KEEP), hr_key_down(kn), hr_key_up(kn), hr_up(B_KEEP), hr_up(B_TRACKS), hr_run(5);
            if (strstr(status, "OK / NO"))   /* (one in use: OK overwrites) */
                hr_press(B_OK), hr_run(5);
            CHECK(sets[n].used && sets[n].state[0] == scene, "SAVE + black %u: scene %u not stored (%s)", 11 + n, n + 1, status);
        }
        scene_go(k, 0), hr_run(20);
        CHECK(cfg_write("1:/HOLD.CFG", 0), "hold: save");
        {
            static char txt[CFG_MAX];
            unsigned len = cfg_text(txt, sizeof txt, 0, 0, ~0u, 0, 0);
            txt[len < sizeof txt ? len : sizeof txt - 1] = 0;
            CHECK(!strstr(txt, "\nH ") && strstr(txt, "\n0 hold"), "hold: an H line, or no hold line");
        }
        play_stop(), hr_run(20);   /* stopped */
        CHECK(cfg_load("1:/HOLD.CFG"), "hold: load");
        load_all(), hr_run(20);
        track_use(0);
        CHECK(hold_has(a) && !hold_has(b) && !sounding[a], "loaded: hold's set not kept, or sounding stopped");
        play_stop(), hr_run(20);
        track_use(0);
        CHECK(sounding[a], "loaded, started: hold's set not sounding");
        scene_go(s, 0), hr_run(20);
        CHECK(hold_has(b) && sounding[b] && !sounding[a], "loaded: the first state's chord");
        f_unlink("1:/HOLD.CFG");
        play_stop(), hr_run(20);
        matrix_load(S_MIDI, 0), route(0xB0, 123, 0), hr_run(20);
        slots[S_ENGINE].file = -1, swap_slot(S_ENGINE), status[0] = 0;
    }
    {   /* a track's state leaves the set's alone: tempo, master, send B's return */
        unsigned s0, s1, k;
        float t0 = mix[X_TEMPO], m0 = mix[X_MASTER], b0 = mix[X_FXB];
        focus_track = 0, track_use(0);
        for (k = 0; k < NSCENES; k++)
            scenes[k].used = k == scene;
        s0 = scene;
        set_tempo(100), mix[X_MASTER] = 50, mix[X_FXB] = 30;
        scene_go((s0 + 1) % NSCENES, 0), s1 = scene;     /* stores s0 at 100 BPM */
        set_tempo(130), mix[X_MASTER] = 70, mix[X_FXB] = 60;
        scene_go(s0, 0), hr_run(20);
        CHECK(mix[X_TEMPO] == 130 && mix[X_MASTER] == 70 && mix[X_FXB] == 60,
              "a state brought back the set's: tempo %g, master %g, return %g", mix[X_TEMPO], mix[X_MASTER], mix[X_FXB]);
        (void)s1;
        set_tempo(t0), mix[X_MASTER] = m0, mix[X_FXB] = b0;
    }
    {   /* dim what can't act (item 7): a bypassed stage's knobs are drawn dim, and lit again
         * when it is back */
        unsigned by0, k;
        int en0;
        face(UI_SOUND_FACE);
        focus_track = 0, track_use(0);
        by0 = ui.bypass, en0 = slots[S_ENGINE].file;
        if (!slots[S_ENGINE].mem)
            slots[S_ENGINE].file = find_file("pluck", MOD_ENGINE), slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
        stage(1);                                       /* VOICE (the old numbers): an engine there */
        CHECK(slots[S_ENGINE].mem != NULL, "dim: no engine on T1");
        hr_run(60);
        for (k = 0; k < 4; k++)
            CHECK(!strstr(sc_sig[6 + k], "|z"), "dim: VOICE on, cell %u dim: %s", k, sc_sig[6 + k]);
        hr_down(BTN_FILTER), hr_press(B_OK), hr_up(BTN_FILTER), hr_run(60);
        CHECK(ui.bypass & 1u << S_ENGINE, "dim: VOICE not bypassed (FILTER + OK)");
        for (k = 0; k < 4; k++)
            CHECK(sc_sig[6 + k][0] == '-' || strstr(sc_sig[6 + k], "|z"), "dim: VOICE bypassed, cell %u lit: %s", k, sc_sig[6 + k]);
        hr_down(BTN_FILTER), hr_press(B_OK), hr_up(BTN_FILTER), hr_run(60);
        CHECK(!(ui.bypass & 1u << S_ENGINE) && !strstr(sc_sig[6], "|z"), "dim: back on, cell 0: %s", sc_sig[6]);
        ui.bypass = by0;
        if (slots[S_ENGINE].file != en0)
            slots[S_ENGINE].file = en0, slots[S_ENGINE].nvalues = 0, swap_slot(S_ENGINE);
    }
    {   /* capture (FM1.md, instrument 1): on an empty SOURCE what the keys play is kept; KEEP +
         * REC makes the last phrase seq's steps. Played a little early
         * and late, two bars: seq must play the same notes on the same 1/16 steps, in phase. */
        static const unsigned step[7] = { 0, 3, 6, 10, 18, 24, 28 }, key[7] = { 0, 1, 2, 3, 4, 2, 0 };
        static const int slop[7] = { 0, 1, -1, 2, -2, 1, 0 };   /* ticks off the step */
        static unsigned at[2][32], nt[2][32], nn[2];
        unsigned k, j, t, bar, same = 1, down = 0;
        uint32_t s0, w;
        uint8_t was[128];
        unsigned long b0 = hr_blocks;
        /* track 1's position: the clock's (track_time is only a track with a module's) */
#define TP1 (host_time.pos - tracks[1].pos0)
#define NOT_STUCK (hr_blocks - b0 < 100000)
        focus_track = 1, track_use(1);
        for (t = 0; t < NTRACKS; t++)
            tracks[t].muted = tracks[t].mute_due = 0, tracks[t].live_mute = tracks[t].scene_mute = 0;
        stage(0);
        if (slots[S_MIDI].mem)
            slots[S_MIDI].file = -1, swap_slot(S_MIDI);
        if (!ui.running)
            play_stop(), hr_run(50);
        bar = (host_time.meter ? host_time.meter : 4) * beat_ticks();
        hr_run(100);
        s0 = (TP1 / bar + 1) * bar;
        s0 += s0 / bar % 2 ? 0 : bar;       /* an odd bar: seq's steps count from the song's 0 */
        while (TP1 + 3 < s0 && NOT_STUCK)  /* (the first note is played on time, the rest off) */
            hr_block();
        memcpy(was, sound_vel, sizeof was), nn[0] = 0;
        for (j = 0; TP1 < s0 + 2 * bar + 6 && NOT_STUCK; ) {   /* the phrase, as heard */
            uint32_t p = TP1;
            if (j < 7 && !down && (int32_t)(p - (s0 + 6 * step[j])) >= slop[j])
                hr_key_down((uint8_t)key[j]), down = 1;
            else if (down && p >= s0 + 6 * step[j] + 4)
                hr_key_up((uint8_t)key[j]), down = 0, j++;
            else
                hr_block();
            for (k = 0; k < 128; k++) {
                if (sound_vel[k] && !was[k] && nn[0] < 32)
                    at[0][nn[0]] = (TP1 + 3 - s0) / 6, nt[0][nn[0]++] = k;
                was[k] = sound_vel[k];
            }
        }
        CHECK(nn[0] == 7, "capture: played %u notes, not 7", nn[0]);
        with(B_KEEP, B_REC);                /* KEEP + REC: the last bars played, kept (the TYPE pick went) */
        CHECK(slot_is_seq(S_MIDI) && strstr(status, "captured 2 bars: 32 x 1/16") && prt.start == s0,
              "capture: seq %d, \"%s\", from %u (played from %u)", slot_is_seq(S_MIDI), status, prt.start, s0);
        w = (TP1 / (2 * bar) + 1) * (2 * bar) + s0 % (2 * bar);   /* the phrase's place */
        while (w < TP1)
            w += 2 * bar;
        while (TP1 < w && NOT_STUCK)
            hr_block();
        memcpy(was, sound_vel, sizeof was), nn[1] = 0;
        while (TP1 < w + 2 * bar && NOT_STUCK) {
            hr_block();
            for (k = 0; k < 128; k++) {
                if (sound_vel[k] && !was[k] && nn[1] < 32)
                    at[1][nn[1]] = (TP1 - w) / 6, nt[1][nn[1]++] = k;
                was[k] = sound_vel[k];
            }
        }
        for (j = 0; j < nn[0] && nn[0] == nn[1]; j++)
            same &= at[0][j] == at[1][j] && at[0][j] == step[j] && nt[0][j] == nt[1][j];
        if (!same || nn[0] != nn[1])
            for (j = 0; j < nn[0] || j < nn[1]; j++)
                printf("  %2u: played %2u/%3u  seq %2u/%3u\n", j, at[0][j], nt[0][j], at[1][j], nt[1][j]);
        CHECK(same && nn[0] == nn[1], "capture: seq played %u notes, %u were played, not the same", nn[1], nn[0]);
        slots[S_MIDI].file = -1, swap_slot(S_MIDI);
        focus_track = 0, track_use(0);
#undef TP1
#undef NOT_STUCK
    }
    param_flags();
    state_block();
    panic_quiet();
    delay_beats();
    step_lens();
    lfo_list();
    drone_cost();
    peak_steps();
    wiring_in_setup();
    hand_morph();
    state_modules();
    state_names_test();
    send_kept_test();
    send_tail_test();
    bounce_test();
    bounce_states_test();
    eject_test();
    stick_test();
    samples_test();
    lab_sample_test();
    lab_forget_test();
    song_id_test();
    song_order_test();
    source_test();
    song_sources_test();
    instr_test();
    switch_work_test();
    trash_test();
    lists_test();
    list_browse_test();
    list_run_test();
    list_ok_test();
    list_title_test();
    song_copy_test();
    list_anywhere_test();
    list_stop_test();
    list_review_test();
    missing_id_test();
    text_short_test();
    text_full_test();
    load_full_test();
    back_full_test();
    keep_full_test();
    cue_keep_test();
    snap_full_test();
    deck_test();
    deck_pool_test();
    deck_build_test();
    deck_zero_test();
    deck_cut_test();
    late_cut_test();
    send_bypass_test();
    mfx_three_test();
    scene_mix_test();
    save_back_test();
    page_rule_test();
    power_ask_test();
    half_test();
    key_vel_test();
    lane_scale_test();
    knob_lane_test();
    seq2_app_test();
    lane_timer_test();
    level_push_test();
    cut_save_test();
    state_modules_cue();
    new_song_cut_test();
    first_engine_test();
    cut_fallback_test();
    cut_tail_test();
    cut_tempo_test();
    deck_view_test();
    deck_loop_test();
    deck_pool_keep_test();
    cut_now_test();
    deck_fail_test();
    deck_back_test();
    key_none_test();
    {                                       /* TYPE's lists: alphabetical, the shelf after */
        unsigned i;
        for (i = 1; i < nfiles; i++)
            CHECK(files[i - 1].shelf < files[i].shelf
                  || (files[i - 1].shelf == files[i].shelf && title_cmp(files[i - 1].title, files[i].title) <= 0),
                  "type order: %s before %s", files[i - 1].title, files[i].title);
        CHECK(nfiles > 20, "type order: only %u modules", nfiles);
    }
    CHECK(!sc_msg_over, "a status text runs off the screen (%u times; the first: \"%s\", %d of %d px)", sc_msg_over,
          sc_msg_long, fb_text_width(sc_msg_long, 1), W - 8);   /* (the review 2026-11-27 C17) */
    printf("PASS: shuttle (app/main.c on tools/hostrack, the grammar of docs/ux/PLAN.md): held notes through FX/VOICE swaps and no engine, MIDI FX list and slot, TYPE guard (TYPE then OK loads), scenes and CC 85, scene glide, KEEP (a name assigned), a new song from the set's SONG, Program Change in and out, LFOs, disk owner, song format 2 (an old song refused, untouched), a module grown since the song, bend / wheel / aftertouch, per-note pressure and release velocity, MPE, midi channel, MIDI out, voice limit, CC 123, tracks, the SET face and its levels, mutes on the grid, states and scenes on TRACKS + black, key group, the set (TRACKS + OK: SONG page 1 tempo, key, scale, grid, its name page two words on encoders 1 and 2; the sends; INSERT the master section; MIX the master level first), SET.CFG as R (an older S not read), estimate, governor, aux, the looper on the record seam (REC: a free take, played, overdubbed; a take of whole bars; KEEP + REC the last bars; BACK its last layer; `from` another track), relaunch (track held + PLAY), a second track (saved and loaded, its MIDI channel, its MIDI in the MPE zone, muted and back, on the bar, double tap, OK), effects asleep, a stage held + TYPE its pages, set list, BACK (one copy: a swap, a state, a scene, a song loaded; again forward; on the grid), over the budget asked (NO calls it off), hold (latching, silent while stopped, its own set in each state, saved), keys + OK free, the next free state and scene, the record seam on seq (REC armed, on the grid, OK now, PLAY or the first key starting it, a first take's bar, an overdub, stopping ends it, NO held wipes, its tap, NO + a key, the count-in), step entry on the step page with REC (a key, a chord, a tie, a rest by moving past, audition unlit), KEEP + REC a capture, BACK a take, the parameter flags and cost_m, values by name, the state block, NO + OK quiets every track and the drones, the downbeat's peak looked ahead to, MIX's knob page and list (one LFO, the wiring and the stage levels on the list, scrolled by TYPE; a track held in SET turns its VOICE page 1), the set's list, scenes launched on release and morphed by hand, a send kept through a song change and its tail heard through the switch, a bounce of two drones to a loop on T5 (saved with the song to a USB stick's LOOPS/ and read back, asked with no stick or no room; fed and baked sends, no jump at the swap, again on its bars, called off by a stop; by the panel: TRACKS + a black key (group), KEEP + black in place on the group's highest track, BACK to before it, NO off), Shuttle's folder (1:/SHUTTLE reads its own modules only; a Shuttle started from a stick's 0:/SHUTTLE reads its modules and keeps its settings there, its modules kept when it goes)\n");
    return 0;
}
