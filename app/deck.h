/* Shuttle (main.c), the two decks (docs/design/2026-11-26-second-deck-design.md): the
 * current deck is heard, the background deck is a second song loaded behind it. Part of main.c,
 * included once after modfiles.h, so it sees every name it swaps. SPDX-License-Identifier: MIT
 *
 * What a deck owns: everything a song is (what cfg_text writes and cfg_load sets) and its live
 * state. The tracks (240 KB: by far the most) live in decks[].tracks_, and `tracks` means
 * decks[deck_on].tracks_ (main.c, where struct track is). The rest is small (under 1 KB) and stays
 * in its usual globals for the deck the names mean now; the other deck's copy waits in
 * deck_saved[]. deck_enter swaps them: a piece of work on the background deck runs between two
 * blocks inside deck_enter(deck_bg()) .. deck_leave(), and the main loop is not interrupted, so no
 * block ever sees the flip.
 *
 * Swapped by value: mix[] (the song's part and the focused track's, which track_use keeps there;
 * Shuttle's settings from X_GLOBAL are copied across, one set for both), sets[], set_on and
 * set_due, the hand morph (hand_set, hand_f, hand_in), master_v[], the song's identity (patch,
 * song_name, song_dirty, recover_kept), the panel's track (focus_track, key_group, solo_t, trk, and
 * ui.bypass/octave/transpose, the focused track's), and the sends kept at the pool's bottom
 * (send_mem, send_desc, send_pmark, send_kept, send_bottom), and the module pool's room
 * (msdk/modload.h mod_pool_state: on the unit the instances' room is split in two at deck_init).
 * Not a deck's: the settings, the clock, the UI, the module files, the AUX ring, the latch (the
 * player's hands). */
#ifndef SHUTTLE_DECK_H
#define SHUTTLE_DECK_H

struct deck_song {
    float mix[NMIX];
    struct set_scene sets[NSETS];
    int set_on, set_due, hand_set;
    float hand_f;
    unsigned hand_in;
    float master_v[NMASTER];
    unsigned patch, song_dirty, recover_kept;
    char song_name[NAME_LEN];
    unsigned focus_track, key_group, trk;
    int solo_t;
    unsigned bypass;
    int octave, transpose;
    void *send_mem[2];
    const struct mod_desc *send_desc[2];
    uint32_t send_pmark[2];
    unsigned send_kept;
    int send_bottom;
    struct mod_pool_state pool;
};
static struct deck_song deck_saved[2];      /* the deck the names don't mean now: its small state */
static unsigned deck_entered;               /* inside deck_enter: one level only */

static void deck_take(struct deck_song *d)  /* the names, into d */
{
    memcpy(d->mix, mix, sizeof mix), memcpy(d->sets, sets, sizeof sets);
    d->set_on = set_on, d->set_due = set_due, d->hand_set = hand_set, d->hand_f = hand_f, d->hand_in = hand_in;
    memcpy(d->master_v, master_v, sizeof master_v);
    d->patch = patch, d->song_dirty = song_dirty, d->recover_kept = recover_kept;
    memcpy(d->song_name, song_name, sizeof song_name);
    d->focus_track = focus_track, d->key_group = key_group, d->solo_t = solo_t;
    d->trk = (unsigned)(trk - tracks);
    d->bypass = ui.bypass, d->octave = ui.octave, d->transpose = ui.transpose;
    memcpy(d->send_mem, send_mem, sizeof send_mem), memcpy(d->send_desc, send_desc, sizeof send_desc);
    memcpy(d->send_pmark, send_pmark, sizeof send_pmark);
    d->send_kept = send_kept, d->send_bottom = send_bottom;
    mod_pool_save(&d->pool);
}
static void deck_give(const struct deck_song *d)    /* d, into the names (tracks: already deck_on's) */
{
    float keep[NMIX - X_GLOBAL];
    memcpy(keep, &mix[X_GLOBAL], sizeof keep);      /* Shuttle's settings: one set */
    memcpy(mix, d->mix, sizeof mix), memcpy(&mix[X_GLOBAL], keep, sizeof keep);
    memcpy(sets, d->sets, sizeof sets);
    set_on = d->set_on, set_due = d->set_due, hand_set = d->hand_set, hand_f = d->hand_f, hand_in = d->hand_in;
    memcpy(master_v, d->master_v, sizeof master_v);
    patch = d->patch, song_dirty = d->song_dirty, recover_kept = d->recover_kept;
    memcpy(song_name, d->song_name, sizeof song_name);
    focus_track = d->focus_track, key_group = d->key_group, solo_t = d->solo_t;
    trk = &tracks[d->trk < NTRACKS ? d->trk : 0];
    ui.bypass = d->bypass, ui.octave = d->octave, ui.transpose = d->transpose;
    memcpy(send_mem, d->send_mem, sizeof send_mem), memcpy(send_desc, d->send_desc, sizeof send_desc);
    memcpy(send_pmark, d->send_pmark, sizeof send_pmark);
    send_kept = d->send_kept, send_bottom = d->send_bottom;
    mod_pool_load(&d->pool);
}

/* The names mean deck d now (no change if they already do). */
static void deck_switch(unsigned d)
{
    if ((d &= 1) == deck_on)
        return;
    deck_take(&deck_saved[deck_on]);
    deck_on = d;
    deck_give(&deck_saved[d]);
}
static unsigned deck_bg(void) { return deck_cur ^ 1; }
static void deck_enter(unsigned d)
{
    if (deck_entered) {                     /* (a bug: never nested) */
        host_log("deck_enter nested");
        return;
    }
    deck_entered = 1;
    deck_switch(d);
}
static void deck_leave(void)
{
    deck_entered = 0;
    deck_switch(deck_cur);
}

/* At start-up: the background deck as a new song would be (every track empty). */
static void deck_init(void)
{
    unsigned t, s;
    deck_take(&deck_saved[1]);
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++)
            decks[1].tracks_[t].slots_[s].file = -1;
    deck_saved[1].trk = 0, deck_saved[1].focus_track = 0, deck_saved[1].patch = 0, deck_saved[1].song_name[0] = 0;
    for (s = 0; s < 2; s++)
        deck_saved[1].send_mem[s] = 0, deck_saved[1].send_desc[s] = 0;
    deck_saved[1].send_bottom = 0, deck_saved[1].send_kept = 0, deck_saved[1].set_on = -1;
#ifdef _TMS320C6X
    {   /* Each deck a quarter of the room from the bottom (64 KB aligned); the rest above them is the
         * modules' kept blocks' (mod_keep: wavetable's banks and the like, made at a module's first
         * create, 4.9 MB once FaWi and MeQu had played) and the images', which may not come down
         * past the second deck (mod_code_floor). Measured 2026-11-26: FaWi's instances 1068 KB,
         * MeQu's 875 KB, of a room of 14 MB: a quarter (3.5 MB), at most 3 MB. */
        uint32_t q = ((mod_code_low - mod_pool_low) / 4) & ~0xFFFFu;
        if (q > 3u << 20)                   /* (3 MB: three times a song's; the kept blocks need the room more) */
            q = 3u << 20;
        mod_pool_high = mod_pool_low + q;
        deck_saved[1].pool.low = deck_saved[1].pool.next = mod_pool_low + q, deck_saved[1].pool.high = mod_pool_low + 2 * q;
        mod_code_floor = mod_pool_low + 2 * q;
    }
#else
    deck_saved[1].pool.p = &hr_pools[1];
#endif
}
/* The tempo ramps at a cut (build.h): a glide first, a meet, the 4 bars after one. A stop, a load,
 * a tempo by hand and NO call them off, the tempo left where it got to. */
enum { RAMP_OFF, RAMP_MEET, RAMP_AFTER, RAMP_GLIDE };
static unsigned ramp_on, glide_song;
static void tempo_ramp_off(void) { ramp_on = RAMP_OFF, glide_song = 0; }

#endif
