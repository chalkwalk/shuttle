/* Shuttle: the host for loadable modules (msdk/module.h). Five tracks of five stages, the five
 * buttons left to right, and a sixth chain for the set (README "Panel names", docs/ux/PLAN.md 2;
 * the panel's grammar is msdk/ui.h's):
 *
 *   keys / USB MIDI -> SOURCE -> MIDI FX -> VOICE -> INSERT -> MIX -> sends -> master -> out
 *
 * Modules are NAME.MOD files in MODULES/ on the internal disk (or its root), read at start
 * and after the computer has written the disk and ejected it. A stage button focuses its
 * stage (again: its next page); TYPE browses the stage's modules and OK loads the one shown
 * (NO calls it off); 1-4 set parameters. A track's MIX is one knob page and its list; the
 * set's SONG, sends, master (INSERT) and MIX hold the rest. USB: MIDI in (notes, CC) and the
 * disk, as the other apps; three power clicks go back to the launcher.
 *
 * Changing a module loads only it at the pool's free end (msdk/modload.h); a full pool or a song
 * reloads them all, each slot's values kept by Shuttle and set again. Songs are PATCH/Pnn.CFG
 * (the set's SONG: TYPE, OK); KEEP writes the song and SHUTTLE.CFG, the setup read at start.
 *
 * A mono engine (MOD_F_MONO) runs as several instances, "voices" (1-8, on MIX's list), each given
 * its own notes: the free one, else the oldest. */

#ifndef SHUTTLE_HOME
#define SHUTTLE_HOME "1:/SHUTTLE"               /* Shuttle's folder when no launcher says (a RAM run, an older
                                           * launcher); -DRACK_HOME='"1:/GCC"' to compare the GCC builds */
#endif
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define CON_Y0 4
#define RELOAD_RAM_BASE 0xC3900000u         /* 6 MB at the top of the app's block, below the launcher */
#define RELOAD_RAM_SIZE 0x00600000u         /* (0xC3F00000): a font for modules/gm, sent over SysEx */
#define GM_TABLES       0xC3800000u         /* 1 MB below it: the font's tables (modules/gm) */
/* The set's snapshots, below them (snap_step): what a crash leaves to start again from. At fixed
 * addresses at the top of the block, so a restart (any build) finds them, and neither the
 * launcher nor its loading of Shuttle touches them; the flag says a rescue really happened.
 * The module pool is the rest: from the end of Shuttle's own memory (__app_end, and 1 MB of
 * heap) up to SNAP_FLAG. Until 2026-11-15 (the launcher at 0xC2400000) all of this was 1 MB
 * higher and the pool started at 0xC2D00000. */
#define SNAP_SLOT       0x00128000u         /* a copy of the set as text, with its header (seq's chords and times, the "n" and "z" lines; 832 KB
                                             * until three MIDI FX made seven slots, 2026-11-27: 1088 KB; knob moves,
                                             * the "W" lines, the same night: 1184 KB) */
#define SNAP_FLAG       (GM_TABLES - 2 * SNAP_SLOT - 0x1000u)
#define SNAP_CRASHED    0x52455343u
#define RESCUE_HOOK()   (*(volatile uint32_t *)SNAP_FLAG = SNAP_CRASHED)
#define MOD_POOL_HIGH   SNAP_FLAG
#define MOD_AT_ADDR     (SNAP_FLAG + 4)     /* the module running now (mod_tag), 0 Shuttle's own code */
#define AUDIO_SQUARES_QUIET                  /* splash.h is the start-up screen */
#ifdef _TMS320C6X
static void lab_idle(void);
static void text_idle(void);
#define LAB_IDLE()      (lab_idle(), text_idle())
#define LAB_VIDEO                           /* sdk/lab.h: the screen as a stream */
/* the set's usb (X_USB): "comp", the computer's device as always; "auto", the host when no
 * computer's 5 V is on the port, for USB-MIDI gear (sdk/usbhost.h; app.h's dual role). The
 * device listens in ID mode then, which auto needs to see VBUS; forced device otherwise. */
#define APP_USB_DUAL
static unsigned usb_dev_mode = 2u;
#define USB_DEV_OTGMODE usb_dev_mode
#endif
#define APP_RESUME                          /* three clicks keep the set: the launcher's menu can come back to it (sdk/resume.h) */
#ifndef AUDIO_NBUF
#define AUDIO_NBUF      3                   /* a block of slack for the screen (sdk/audio_hw.h; 2026-11-22) */
#endif
#include "app.h"                            /* the foundation: USB, disk, power, launcher, lab */
#define FB_DMA                              /* the panel by the LCD controller's DMA (fb.h) */
#include "fb.h"
#ifdef FB_DMA
/* While waiting for a block: the next band, or the rows of it that fit before the block is due,
 * less 0.1 ms. Work in the wait delays noticing the block's end by its length; a block noticed
 * late takes that from the audio. (Until 2026-11-15: a whole band with 0.4 ms to spare, but a
 * band took up to 0.47 ms.) */
#define IDLE_MARGIN     (CYCLES_PER_MS / 10)
static void shuttle_idle(void)
{
#ifdef _TMS320C6X
    int32_t room = (int32_t)(audio_finish + AUDIO_BLOCK_CYCLES - TSCL) - (int32_t)IDLE_MARGIN;
    if (room > 0)
        fb_idle((uint32_t)room);
#else
    fb_idle(~0u);
#endif
}
#endif
#include "ui.h"                             /* the panel's grammar (docs/ux/PLAN.md section 2) */
/* The SET face shows the tracks (the scope that was): the views ask this. */
static int ui_tscope(void) { return ui_face() == UI_SET_FACE; }
#include "clock.h"
#define FFDISK_STALL() audio_silence()
#include "ffdisk.h"
#include "flashbg.h"
#include "modload.h"
#include "modpack.h"
#include "voices.h"
#include "screen.h"
#include "splash.h"
#include "flac.h"

#define MAX_FILES       256                 /* the modules on the disk + aux, loop and looper: out of reach (a 33rd was dropped unseen at 32, a 49th at 48; ~110 bytes each). FILE_POOL fills first */
#define PATH_LEN        64                  /* a path on the disk: "1:/SHUTTLE/DATA/PATCH/TRASH/00000001.CFG" is 40 and its 0 */
#define MAX_VALUES      208                 /* a module's parameters (seq: 202) */
#define SEQ_LEN         1                   /* seq's parameters: its length, */
#define SEQ_STEP        8                   /* and the first step */
#define SEQ_MAX         64
#define SEQ_OPEN        16                  /* what seq's length 0 ("rec": a take sets it) plays */
#define SEQ_CHORD       (SEQ_STEP + SEQ_MAX)    /* a step's chord, the notes over its first */
#define SEQ_QUANT       (SEQ_CHORD + SEQ_MAX)   /* its fourth page: quantize, chance, rec mode */
#define SEQ_CHANCE      (SEQ_QUANT + 1)
#define SEQ_TIME        (SEQ_QUANT + 2)     /* a step's time as played */
#define SEQ_RMODE       (SEQ_TIME + SEQ_MAX)    /* 0 dub, 1 replace */
#define SEQ_PAGES       4                   /* its own two, the step editor, the feel */
#define FILE_POOL       (3u << 20)          /* the module files, kept in RAM: 46 took 1.5 MB unpacked (GCC, 2026-11-25), so about 90 fit; the rest of DDR is the instance pool */
#define BLOCK_CYCLES    (BLOCK_FRAMES * (CYCLES_PER_MS / 48))  /* 64 frames at 48 kHz */

/* The slots, and the stages on the five buttons, all the focused track's. Slots keep their
 * old numbers, as patches name them. The two sends are the set's, not a track's: they live in
 * the FX B slots of tracks 1 and 2 (send_track), reached by buttons 4+5 together (ST_SEND). */
enum { S_MIDI, S_ENGINE, S_FX1, S_FX2, S_MFX, S_MFX2, S_MFX3, NSLOTS };
#define NMFX            3                   /* up to three MIDI FX a track (the user, 2026-11-27, third
                                             * round), in the order added: a track's mfx_ord */
static int is_mfx(unsigned s) { return s >= S_MFX && s < S_MFX + NMFX; }
/* A modulation target (an LFO's, a control's, the wheel's, aftertouch's "to"): 0 none, else slot s
 * parameter i. Songs before 2026-11-09 knew only i < 32, as s * 32 + i + 1; those numbers stay, and
 * the rest come after them (fm's envelopes, 33-54, were out of reach). */
#define TGT_LOW         (NSLOTS * 32)
#define TGT_HIGH        (MAX_VALUES - 32)
#define TGT_MAX         (TGT_LOW + NSLOTS * TGT_HIGH)
static unsigned tgt(unsigned s, unsigned i)
{
    return i < 32 ? s * 32 + i + 1 : TGT_LOW + s * TGT_HIGH + (i - 32) + 1;
}
static unsigned tgt_slot(unsigned t)
{
    return t <= TGT_LOW ? (t - 1) / 32 : (t - 1 - TGT_LOW) / TGT_HIGH;
}
static unsigned tgt_param(unsigned t)
{
    return t <= TGT_LOW ? (t - 1) % 32 : (t - 1 - TGT_LOW) % TGT_HIGH + 32;
}
enum { ST_SOURCE, ST_MFX, ST_VOICE, ST_INSERT, S_MIX, ST_SEND, NSTAGES };
static const char *const stage_name[NSTAGES] = { "SOURCE", "MIDI FX", "VOICE", "INSERT", "MIX", "SEND" };
static unsigned send_sel;                   /* which send ST_SEND shows, 0 A, 1 B */
static const unsigned slot_kind[NSLOTS] = { MOD_MIDI, MOD_ENGINE, MOD_EFFECT, MOD_EFFECT, MOD_MIDI, MOD_MIDI, MOD_MIDI };
#define MFX_BYPASS      (1u << 5)           /* ui.bypass: stages 0-4, then the MIDI effects, one each */
#define MFX_BYPASS_ALL  (7u << 5)

/* The slot a stage shows, -1 for MIX. MIDI FX shows one of its three (mfx_shown_slot). */
static int mfx_shown_slot(void);
static int stage_slot(unsigned st)
{
    static const signed char slot[NSTAGES] = { S_MIDI, S_MFX, S_ENGINE, S_FX1, -1, S_FX2 };
    return st == ST_MFX ? mfx_shown_slot() : st < NSTAGES ? slot[st] : -1;
}

static unsigned slot_bypass_bit(unsigned s) { return is_mfx(s) ? MFX_BYPASS << (s - S_MFX) : 1u << s; }
static unsigned stage_bypass_bit(unsigned st)   /* (bit 4 is MIX's: S_MIX is a stage, not a slot) */
{
    return st == S_MIX ? 1u << S_MIX : slot_bypass_bit((unsigned)stage_slot(st));
}

/* MIX's parameters, Shuttle's own */
enum { X_MASTER, X_VOICES, X_TEMPO, X_CLOCK, X_KEY, X_MODE, X_METER, X_UNIT, X_SRC, X_VOICE, X_FXA, X_FXB,
       X_L1TO, X_L1AMT, X_L1RATE, X_L1WAVE,
       X_WHL_TO, X_WHL_AMT, X_PRS_TO, X_PRS_AMT, X_BEND, X_PPQN_IN, X_CLK_OUT, X_PPQN_OUT, X_GLIDE, X_MOUT, X_MOUT_CH, X_LOCAL, X_SEED, X_SWING, X_SWOFF, X_INCH, X_GRID, X_FADE, X_DUCK, X_DKEY, X_DREL, X_DISK, X_MIDI, X_MPE_BEND, X_MPE_Y, X_CLICK, X_PGM, X_USB, X_SPREAD, X_ORDER, X_CUT_TEMPO, X_CUT_BARS, X_CUT_KEY, X_KEYS, X_AUTO_OFF, X_KEYVEL, NMIX };
/* One LFO a track, one target (PLAN D17, phase 6: the second LFO, the second targets and the four
 * performance controls went; a track held in SET turns its VOICE's page 1 instead, 2.7) */
#define NLFO            1
#define X_LFO(l)        (X_L1TO + 4 * (l))  /* the LFO's: to, amount, rate, wave */
#define NLFOV           4                   /* a track's LFO values, X_L1TO on */
static int lfo_is_to(unsigned i) { return i == 0; }
/* the order of the "M" line in a song */
static const uint8_t mix_file[NMIX] = {
    X_MASTER, X_VOICES, X_TEMPO, X_CLOCK, X_SRC, X_VOICE, X_FXA, X_FXB, X_PPQN_IN, X_CLK_OUT,
    X_PPQN_OUT, X_METER, X_UNIT, X_GLIDE,
    X_L1TO, X_L1AMT, X_L1RATE, X_L1WAVE, X_DISK,
    X_WHL_TO, X_WHL_AMT, X_PRS_TO, X_PRS_AMT, X_BEND, X_MIDI, X_MPE_BEND, X_MPE_Y,
    X_MOUT, X_MOUT_CH, X_LOCAL,
    X_CLICK,
    X_KEY, X_MODE,
    X_SEED,                                 /* (older patches: none, so a fresh one) */
    X_PGM,                                  /* (each track's: its T line) */
    X_USB,                                  /* (Shuttle's: SET.CFG) */
    X_SWING, X_SWOFF,                       /* (older songs: straight) */
    X_GRID,                                 /* (older songs: a bar) */
    X_FADE,                                 /* (each track's: its L line; older songs: a cut) */
    X_DUCK, X_DKEY, X_DREL,                 /* (the duck: each track's amount on its L line) */
    X_SPREAD,                               /* (Shuttle's: SET.CFG) */
    X_ORDER,                                /* (Shuttle's: SET.CFG) */
    X_CUT_TEMPO, X_CUT_BARS, X_CUT_KEY,     /* (Shuttle's: SET.CFG) */
    X_KEYS,                                 /* (Shuttle's: SET.CFG) */
    X_AUTO_OFF,                             /* (Shuttle's: SET.CFG) */
    X_KEYVEL,                               /* (Shuttle's: SET.CFG) */
};
enum { MOUT_OFF, MOUT_KEYS, MOUT_SOURCE, MOUT_CHAIN };  /* MIX midi out: what USB MIDI out plays */
enum { LOCAL_OFF, LOCAL_ON, LOCAL_REMOTE };   /* MIX local; remote: the keys only out, MIDI in plays */
#define MIDI_MPE        17                  /* MIX midi: 0 omni, 1-16 that channel, 17 MPE */
/* LFO rates: synced (quarter notes a cycle; a bar is the meter's) then free (Hz) */
/* (the slowest, 64 bar and 200 s, for slow music: docs/ux/LFO_AMBIENT.md b) */
/* (the dotted values and 1/16T since 2026-12-01: a song saved before has the old list's, which
 * its track's "O" line says, and lfo_rate_old() turns them into these) */
#define LFO_NSYNC       19
#define LFO_NRATE       38
static const float lfo_q[LFO_NSYNC] = { -64, -32, -16, -8, -4, -2, -1, 3, 2, 1.5f, 4.0f / 3, 1, 0.75f, 2.0f / 3, 0.5f,
                                        0.375f, 1.0f / 3, 0.25f, 1.0f / 6 };  /* < 0: bars */
static const char *const lfo_sync_name[LFO_NSYNC] = { "64 bar", "32 bar", "16 bar", "8 bar", "4 bar", "2 bar", "1 bar",
                                                      "1/2.", "1/2", "1/4.", "1/2T", "1/4", "1/8.", "1/4T", "1/8",
                                                      "1/16.", "1/8T", "1/16", "1/16T" };
#define LFO_LIST        2                   /* the list's version, in each "O" line */
static float lfo_rate_old(float v)          /* the list before (13 synced, 32 in all) in this one */
{
    static const uint8_t to[13] = { 0, 1, 2, 3, 4, 5, 6, 8, 11, 13, 14, 16, 17 };
    unsigned k = v < 0 ? 0 : (unsigned)(v + 0.5f);
    return k < 13 ? to[k] : k < 32 ? (float)(k + LFO_NSYNC - 13) : LFO_NRATE - 1;
}
static const float lfo_hz[LFO_NRATE - LFO_NSYNC] = { 0.005f, 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.3f, 0.5f, 0.7f, 1, 1.5f, 2,
                                                     3, 4, 6, 8, 12, 16, 20 };
#define LFO_NWAVE       6                   /* drift: a smooth random walk (LFO_AMBIENT.md c) */
static const char *const lfo_wave_name[LFO_NWAVE] = { "sine", "tri", "saw", "square", "random", "drift" };
#define X_GLOBAL        X_DISK              /* from here: Shuttle's settings, not the patch's */
#define KEY_NONE        12                  /* the key: none (a new song's): modules see C, a cut's key
                                             * match moves nothing to or from it */
static int key_root_of(float k) { int r = (int)(k + 0.5f); return r >= KEY_NONE ? -1 : r; }   /* -1: none */
static const struct mod_param mix_params[NMIX] = {
    { "master", "%", 0, 100, 80, MOD_LIN },
    { "voices", "", 1, VOICES_MAX, 4, MOD_INT },
    { "tempo", "BPM", 30, 300, 120, MOD_INT },
    { "clock", "", 0, CLK_NSOURCES - 1, CLK_INT, MOD_INT },  /* internal, USB MIDI, SYNC IN */
    { "key", "", 0, KEY_NONE, KEY_NONE, MOD_INT },           /* the set's: modules whose root and bright say "key" */
    { "mode", "", 0, 6, 1, MOD_INT },           /* Lydian .. Locrian */
    { "meter", "", 1, 16, 4, MOD_INT },         /* the patch's: beats a bar, for the modules */
    { "unit", "", 0, 1, 0, MOD_INT },           /* of a quarter (0) or an eighth (1) */
    { "src vel", "%", 0, 100, 100, MOD_LIN },   /* the source's velocities */
    { "voice", "%", 0, 100, 100, MOD_LIN },
    { "ins wet", "%", 0, 100, 100, MOD_LIN },   /* the insert's wet share (every track's) */
    { "return", "%", 0, 100, 100, MOD_LIN },    /* both sends' return */
    { "lfo1 to", "", 0, TGT_MAX, 0, MOD_INT },  /* a slot's parameter: tgt(s, i) (0 none) */
    { "lfo1 amt", "%", -100, 100, 25, MOD_LIN },    /* 100: the whole range (by ratio, exponential ones) */
    { "lfo1 rate", "", 0, LFO_NRATE - 1, 6, MOD_INT },
    { "lfo1 wave", "", 0, LFO_NWAVE - 1, 0, MOD_INT },
    { "wheel to", "", 0, TGT_MAX, 0, MOD_INT }, /* the mod wheel (CC 1) on a parameter, as the LFOs */
    { "wheel amt", "%", -100, 100, 50, MOD_LIN },   /* 100: the wheel up moves it the whole range */
    { "press to", "", 0, TGT_MAX, 0, MOD_INT }, /* aftertouch (channel, or the most of the poly) */
    { "press amt", "%", -100, 100, 50, MOD_LIN },
    { "bend", "st", 0, 48, 2, MOD_INT },            /* pitch bend's range, to engines that take it */
    { "sync in", "ppq", 1, 24, 2, MOD_INT },    /* SYNC IN pulses a quarter note */
    { "clk out", "", 0, 3, 0, MOD_INT },        /* 1 USB MIDI clock, 2 SYNC OUT, 3 both */
    { "sync out", "ppq", 1, 24, 2, MOD_INT },
    { "glide", "", 0, 7, 0, MOD_INT },         /* scene changes glide over: off, a beat, 1/2 bar .. 16 bars */
    { "midi out", "", 0, 3, MOUT_KEYS, MOD_INT },   /* USB MIDI out: off, the keys, the source's */
    { "out ch", "", 1, 16, 1, MOD_INT },            /* notes, or the chain's (what the voice plays) */
    { "local", "", 0, 2, LOCAL_ON, MOD_INT },   /* off: only MIDI out plays; remote: below */
    { "seed", "", -1, 999999, -1, MOD_INT },    /* the set's randomness; -1: a fresh one (seed_pick) */
    { "swing", "%", 50, 75, 50, MOD_INT },      /* the set's: where the off 16th falls in its 8th */
    { "swing ofs", "%", -25, 25, 0, MOD_INT },  /* each track's, added to the set's (its L line) */
    { "in ch", "", 1, MIDI_MPE, 1, MOD_INT },   /* each track's USB MIDI in: a channel, or the MPE zone
                                                 * (its T line; trk->midi_ch away from the track) */
    { "changes", "", 0, 4, 2, MOD_INT },        /* the launch grid: now, a beat, a bar, 2, 4 bars */
    { "fade", "s", 0, 30, 0, MOD_LIN },         /* each track's: a mute fades out and in over it (0: cut) */
    { "duck", "%", 0, 100, 0, MOD_LIN },        /* each track's: how far the key track's hits push it down */
    { "duck key", "", 0, 5, 0, MOD_INT },       /* the track whose sound ducks the others: off, T1-T5 */
    { "release", "ms", 20, 1000, 180, MOD_EXP },/* how fast a ducked track comes back */
    { "disk", "", 0, 1, 0, MOD_INT },           /* who writes the USB disk: the computer, the unit */
    { "midi in", "", 0, MIDI_MPE, 0, MOD_INT }, /* USB MIDI: any channel, one, or MPE (lower zone) */
    { "mpe bend", "st", 0, 96, 48, MOD_INT },   /* MPE: a note's own bend range */
    { "mpe y", "", 0, 1, 0, MOD_INT },          /* timbre; or depth: pressure (Z) then Y, one press */
    { "click", "", 0, 2, 1, MOD_INT },          /* off, while recording in time, always */
    { "program", "", 0, 128, 0, MOD_INT },      /* Program Change out on out ch: off, 1-128; a state's */
    { "usb", "", 0, 1, 0, MOD_INT },            /* the computer's device; auto: gear's host without one */
    { "spread", "", 0, 1, 1, MOD_INT },         /* a block's note-ons to engines over 3 blocks (spread_hold); on:
                                                 * the user, 2026-11-13, after spread-1 and strum-1 */
    { "order", "", 0, 3, 0, MOD_INT },          /* the song list's: last loaded, last saved, created, name */
    /* The cue setup (the second deck): the tempo at a cut, its glide's bars, the key */
    { "cut tempo", "", 0, 3, 0, MOD_INT },      /* jump, transfer, meet (4 + 4 bars), glide first */
    { "glide", "", 0, 1, 0, MOD_INT },          /* glide first's: 4 or 8 bars */
    { "cut key", "", 0, 1, 0, MOD_INT },        /* ignore, match (the nearest, within +-6) */
    { "keys", "", 0, 1, 0, MOD_INT },           /* at start: full or half select (ui.half) */
    { "auto off", "", 0, 4, 4, MOD_INT },       /* on outside power: off, 1, 2, 4, 8 h untouched (pwr_ext_s) */
    { "key vel", "", 1, 127, 100, MOD_INT },    /* the panel's keys' velocity: they sense none (GOALS P12) */
};
static const char *const mix_short[NMIX] = {
    [X_L1TO] = "to", [X_L1AMT] = "amount", [X_L1RATE] = "rate", [X_L1WAVE] = "wave",
    [X_WHL_TO] = "wheel", [X_WHL_AMT] = "amount", [X_PRS_TO] = "press", [X_PRS_AMT] = "amount",
    [X_MOUT] = "out", [X_MOUT_CH] = "channel", [X_PPQN_OUT] = "out ppq", [X_PPQN_IN] = "in ppq",
    [X_MPE_BEND] = "mpe rng", [X_SWOFF] = "swing", [X_DKEY] = "key",
};
static const char *lfo_target_name(unsigned t, int full);

/* the glide in bars, as everything else lands on the grid (the review 2.2; till 2026-11-11 0-10 s) */
static const char *const glide_name[8] = { "off", "beat", "1/2 bar", "bar", "2 bars", "4 bars", "8 bars", "16 bars" };
/* MIX shows the track and what plays it, in named groups of four; the song's, the clock's,
 * MIDI's and the unit's settings are the set's (PLAN 2.6). Only the view: mix[] and the files
 * are as they were. */
#define XN              VIEW_NONE
#define XM              SC_XM               /* MIX's list: the "lanes" line (the knob moves, lanes.h); no value */
/* Two scopes, each in its own place (the user, 2026-11-03: "confusing to have some mix be
 * track centric and some global"). MIX is the focused track's: what follows the track
 * (track_use swaps it) and what acts on its modules (the LFOs, controls, wheel, pressure).
 * The set (the sixth chain, PLAN 2.6) is everyone's: SONG page 1 tempo, key, scale, grid;
 * INSERT the master section; its MIX page 1 the master level and the global few, then the
 * clock, MIDI, the unit's own (SET.CFG). One exception, named so: the focused track's
 * wiring (its MIDI in and out, wheel and pressure: set once) is on the set's MIX "track:"
 * pages, so the track's MIX keeps only what is played; phase 6's list takes it. */
/* The track's own level, sends and pan: on MIX's first page, but not in mix[] (the mixer and
 * the song's T line keep them in the track); MIX's view and its knobs see them past NMIX. And
 * the song's name, its two words (names.h) by number: on SONG, encoders 1 and 2 (PLAN 2.6). */
enum { X_TLEVEL = NMIX, X_TSEND, X_TSEND2, X_TPAN, X_NAME1, X_NAME2, NMIXV };
/* Each MIX ends in its list (PLAN 4.3, phase 6): one line a value, TYPE moves in it, encoder 1
 * sets the line it is on (XL in a map: the list's line). Set-and-forget lives here, so the knob
 * pages keep what is played: the track's MIX one page, the set's MIX one page. */
#define XL              (VIEW_NONE - 1)
static const uint8_t track_list[] = {       /* the track's: its voices, stages, LFO, wiring */
    X_VOICES, X_BEND, X_SWOFF, X_FADE, X_SRC, X_VOICE, X_FXA, X_DUCK, XM,
    X_L1TO, X_L1AMT, X_L1RATE, X_L1WAVE,
    X_INCH, X_MOUT, X_MOUT_CH, X_PGM, X_WHL_TO, X_WHL_AMT, X_PRS_TO, X_PRS_AMT,
};
static const uint8_t set_list[] = {         /* the set's: the meter, the clock, MIDI, the duck's key, the unit */
    X_METER, X_UNIT,                        /* (on SONG's second page until the page budget, 2026-11-18) */
    X_CLOCK, X_PPQN_IN, X_CLK_OUT, X_PPQN_OUT, X_MIDI, X_MPE_BEND, X_MPE_Y, X_LOCAL,
    X_DKEY, X_DREL, X_DISK, X_USB, X_SPREAD, X_ORDER,
    X_CLICK, X_SEED,                        /* (were on the set's MIX page) */
    X_CUT_TEMPO, X_CUT_BARS, X_CUT_KEY,     /* (and on SONG's second page while a song is behind) */
    X_KEYS, X_KEYVEL, X_AUTO_OFF,
};
static unsigned list_pos[2];                /* the line each list is on: the track's (one for all), the set's */
static const uint8_t mix_map[] = {
    X_TLEVEL, X_TSEND, X_TSEND2, X_TPAN,
    XL, XN, XN, XN,
};
static const char *const mix_page_name[] = { "level", "list" };
/* The set's five pages (the page budget, five a face: the user, 2026-11-18; there were nine):
 * SONG's two, INSERT's two (the EQ; the dynamics, a pick page with the master level and return),
 * and MIX's list. */
static const uint8_t set_map[] = {
    X_TEMPO, X_KEY, X_MODE, X_GRID,         /* SONG (the grid: when changes land) */
    X_SWING, X_GLIDE, X_NAME1, X_NAME2,     /* the feel, and the song's name: two words */
    XN, XN, XN, XN,     XN, XN, XN, XN,     /* INSERT, the master section's: master_cells_now() */
    XL, XN, XN, XN,                         /* MIX: its list (set_list); the track's wiring is the track's list */
};
static const char *const set_page_name[] = { "song", "feel & name", "EQ", "dynamics", "list" };
static const uint8_t set_master[] = { 0, 0, 1, 2, 0 };     /* the master section's pages */
#define MIX_PAGES       (sizeof mix_map / 4)
#define SET_PAGES       (sizeof set_map / 4)
typedef char set_lists_agree[SET_PAGES == sizeof set_master && SET_PAGES == sizeof set_page_name
                             / sizeof *set_page_name ? 1 : -1];
static unsigned mix_page;
static int set_paged;                      /* the set's pages shown (set_map) */
static unsigned set_page;
/* The MIX parameter under encoder k on the track MIX's page or the set's, or -1. */
static unsigned deck_bg_song(void);
static unsigned deck_build_pct(void);
static int first_engine(void);
/* The cut's setup is on encoders 1-3 in the background view (TRACKS + PLAY), beside its entry scene
 * and mutes; the set's list has it too. (It was SONG's second page while a song waited behind, which
 * in a list's run was always: swing and the name out of reach. The review 2026-11-27, 19.) */
static const uint8_t cue_map[3] = { X_CUT_TEMPO, X_CUT_BARS, X_CUT_KEY };
static int deck_bg_fresh(void);
static const char *set_page_title(void) { return set_page_name[set_page]; }
static int list_page(void);
static int mix_cell(unsigned k)
{
    unsigned i = set_paged ? 4 * set_page + k : 4 * mix_page + k;
    unsigned x = set_paged ? (i < sizeof set_map ? set_map[i] : XN) : (i < sizeof mix_map ? mix_map[i] : XN);
    unsigned n = set_paged ? sizeof set_list : sizeof track_list, p = list_pos[set_paged ? 1 : 0];
    const uint8_t *l = set_paged ? set_list : track_list;
    if (x == XL)
        x = l[p];
    else if (x == XN && k >= 1 && k < 4 && list_page() && n)
        x = l[(p + k) % n];                 /* encoders 2-4: the three lines below (the user, round 2),
                                             * round the list's end as SELECT goes (2026-12-03) */
    return x == XN || x == XM ? -1 : (int)x;
}
/* The page shown is a list (the track's MIX or the set's), and its lines */
static int list_page(void)
{
    return set_paged ? set_map[4 * set_page] == XL : ui.focus == S_MIX && mix_map[4 * mix_page] == XL;
}
static const uint8_t *list_lines(unsigned *n, unsigned **pos)
{
    *n = set_paged ? sizeof set_list : sizeof track_list, *pos = &list_pos[set_paged ? 1 : 0];
    return set_paged ? set_list : track_list;
}
static void set_paged_show(int open)
{
    set_paged = open;
}
/* The set focused (PLAN 2.6: TRACKS + the focused track's key): its five stages on the buttons,
 * set_stage the one shown; set_ret the track's stage to come back to (actions.h). */
static int set_focus;
static unsigned set_stage, set_ret;
/* A song loaded lands on VOICE (the owner, 2026-12-01: the engine is what is touched next); from the
 * set, when it is left. */
static void land_voice(void)
{
    if (set_focus)
        set_ret = ST_VOICE;
    else
        ui.focus = ST_VOICE;
}
static const char *const set_stage_name[5] = { "SONG", "SEND A", "SEND B", "INSERT", "MIX" };
static unsigned rec_wiping;                 /* NO held wipes on this track (+1; 0 none): msdk/ui.h UI_WIPE */
static uint32_t grid_at, grid_pos;          /* the last grid line: when (ui.now) and where (D24) */
/* MIX's words */
static const char *const key_names[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char *const mode_names[7] = { "Lydian", "Ionian", "Mixo", "Dorian", "Aeol", "Phryg", "Locr" };
static int tempo_locked(void), tempo_try(void);  /* (bounce.h) */
static void tempo_after(void);
static const char *name_offered(unsigned side, unsigned k);
static int name_taken(const char *name);
static void name_base_take(void);
static int focus_one_voice(void);
static const char *mix_label(unsigned i, float x)
{
    static const char *const outs[4] = { "off", "USB", "SYNC", "both" };
    unsigned v = (unsigned)(x + 0.5f);
    switch (i) {
    case X_VOICES:  return focus_one_voice() ? "one" : 0;
    case X_TEMPO:                           /* the loops' lock shown where the tempo is */
        if (tempo_locked()) {
            static char lk[12];
            snprintf(lk, sizeof lk, "%.0f lk", x);
            return lk;
        }
        return 0;
    case X_KEY:     return v < 12 ? key_names[v] : v == KEY_NONE ? "none" : 0;
    case X_MODE:    return v < 7 ? mode_names[v] : 0;
    case X_GRID:    return v < 5 ? (const char *[]){ "now", "beat", "bar", "2 bars", "4 bars" }[v] : 0;
    case X_CUT_TEMPO: return v < 4 ? (const char *[]){ "jump", "transfer", "meet", "glide" }[v] : 0;
    case X_CUT_BARS: return v ? "8 bars" : "4 bars";
    case X_CUT_KEY: return v ? "match" : "ignore";
    case X_KEYS:    return v ? "half" : "full";
    case X_AUTO_OFF: return v < 5 ? (const char *[]){ "off", "1 h", "2 h", "4 h", "8 h" }[v] : 0;
    case X_CLICK:   return v < 3 ? (const char *[]){ "off", "rec", "on" }[v] : 0;
    case X_CLOCK:   return v < CLK_NSOURCES ? (const char *[]){ "int", "USB", "SYNC" }[v] : 0;
    case X_CLK_OUT: return v < 4 ? outs[v] : 0;
    case X_UNIT:    return v ? "/8" : "/4";
    case X_GLIDE:   return v < 8 ? glide_name[v] : 0;
    case X_DKEY:    return v <= 5 ? (const char *[]){ "off", "T1", "T2", "T3", "T4", "T5" }[v] : 0;
    case X_DUCK:    return x < 0.5f ? "off" : 0;
    case X_LOCAL:   return v < 3 ? (const char *[]){ "off", "on", "remote" }[v] : 0;
    case X_MOUT:    return v < 4 ? (const char *[]){ "off", "keys", "source", "chain" }[v] : 0;
    case X_DISK:    return v ? "unit" : "comp";
    case X_NAME1:   return v < NAME_SHOWN ? name_offered(0, v) : "-";
    case X_NAME2:   return v < NAME_SHOWN ? name_offered(1, v) : "-";
    case X_USB:     return v ? "auto" : "comp";
    case X_SPREAD:  return v ? "2.7 ms" : "off";
    case X_ORDER:   return v < 4 ? (const char *[]){ "loaded", "saved", "created", "name" }[v] : 0;
    case X_PGM:     return v ? 0 : "off";
    case X_MIDI:
        if (v == 0 || v >= MIDI_MPE)
            return v ? "MPE" : "omni";
        {
            static char ch[8];
            snprintf(ch, sizeof ch, "ch %u", v);
            return ch;
        }
    case X_MPE_Y:   return v ? "depth" : "timbre";
    case X_INCH:
        if (v >= MIDI_MPE)
            return "MPE";
        {
            static char ch[8];
            snprintf(ch, sizeof ch, "ch %u", v);
            return ch;
        }
    case X_L1TO: case X_WHL_TO: case X_PRS_TO: return lfo_target_name(v, 0);
    case X_L1RATE:
        if (v < LFO_NSYNC)
            return lfo_sync_name[v];
        if (v < LFO_NRATE) {
            static char hz[12];
            float f = lfo_hz[v - LFO_NSYNC];
            if (f < 0.05f)                  /* the slowest by their time a cycle: "200 s", not "0.005Hz" */
                snprintf(hz, sizeof hz, "%g s", 1 / f);
            else
                snprintf(hz, sizeof hz, "%gHz", f);
            return hz;
        }
        return 0;
    case X_L1WAVE: return v < LFO_NWAVE ? lfo_wave_name[v] : 0;
    }
    return 0;
}
static const char *const clock_name[CLK_NSOURCES] = { "INT", "USB", "SYNC" };
static const unsigned stage_level[NSTAGES] = { X_SRC, X_SRC, X_VOICE, X_FXA, X_MASTER, X_FXB };
static float mix[NMIX];

struct modfile {
    char path[48];                          /* 0:/SHUTTLE2/MODULES/ + 15 + .MOD */
    char title[16];
    unsigned kind, abi, flags, shelf;       /* shelf: off the curated set (shelved, below) */
    const char *info;                       /* what it does, or 0 */
    uint32_t len;
    const uint8_t *data;
    const struct mod_desc *desc;            /* loaded (modload.h): kept until the files change */
    void *shared;                           /* its instances' block (mod_host.shared), and size */
    uint32_t shared_size;
    uint32_t start;                         /* cycles one instance takes to make, the most seen
                                             * (warm_starts at start-up, then each load); 0 unknown */
    uint32_t create;                        /* of those, create()'s own, its state already zeroed
                                             * (build.h: the rest is cleared in pieces before it) */
};
static struct modfile files[MAX_FILES];
static unsigned nfiles;
static uint8_t file_pool[FILE_POOL] NOINIT;

struct slot {
    int file;                               /* index in files[], -1 none */
    const struct mod_desc *desc;
    void *mem;
    float value[MAX_VALUES];                        /* the parameters, kept across reloads */
    unsigned nvalues;
    unsigned param_page;
    int mix_i;                              /* in a send: the "mix" parameter, its return; -1 none */
    unsigned quiet;                         /* an effect: blocks with nothing in or out (asleep) */
    const struct mod_desc *tempo_of;        /* slot_tempo's answer, tempo_i, is for this module */
    unsigned tempo_n;                       /* ... and this count of values (0: not looked yet) */
    int tempo_i, tempo_file;                /* ... from this file (another can load at the same place) */
    char missing[16];                       /* a module the song names but the disk hasn't: its name; */
    /* its values stay in value[] and are saved again (cfg_text). Below: the song's "n" line, the
     * names its values were saved under (hashed), so a module that gained, lost or moved a
     * parameter gets each value by name (load_slot; the review 4.2). 0: by place, as before. */
    uint32_t fname[MAX_VALUES];
    unsigned nfname;
    /* the song's "z" line: the module's own block (abi 16 save/load), given to it at load_slot;
     * kept for a module the disk hasn't, so the song saves it again */
    uint8_t blk[MOD_STATE_MAX];
    unsigned nblk;
};
/* Which module is running: a word beside the crash flag, kept through a rescue, so Shuttle
 * can say after a crash whose code it was in. Set around every call into a module (two stores). */
#ifdef _TMS320C6X
#define mod_at          (*(volatile uint32_t *)MOD_AT_ADDR)
#else
static uint32_t mod_at;
#endif
#define MOD_AT_TAG      0x4D000000u
#define mod_tag_t(t, s) (MOD_AT_TAG | ((uint32_t)(tracks[t].slots_[s].file + 1) & 0xFFFu) << 8 | (uint32_t)(t) << 4 | (uint32_t)(s))
#define mod_tag(s)      mod_tag_t(trk - tracks, s)
#define IN_SLOT(s, ...) do { uint32_t w_ = mod_at; mod_at = mod_tag(s); __VA_ARGS__; mod_at = w_; } while (0)
/* The same for a call into another track's module (the samples, the chop, BACK): the crash
 * line names the track the code ran for, not the one on screen */
#define IN_TRACK(t, s, ...) do { uint32_t w_ = mod_at; mod_at = mod_tag_t(t, s); __VA_ARGS__; mod_at = w_; } while (0)
/* Work counted for the host's tests: what a song switch does, by kind, so a test can say it grows
 * with the song and not with its square (seq's names searched from the top cost 10 ms a seq on the
 * unit and 0.1 ms on the computer, where no timing would show it: JOURNAL 2026-11-26). Nothing on
 * the unit: the macro is empty there. */
enum { WK_HASH, WK_PARAM, WK_PARSE, WK_TEXT, WK_CREATE, WK_SECTOR, WK_ZERO, WK_N };
#ifdef _TMS320C6X
#define WORK(k, n)      ((void)0)
#else
static unsigned long work[WK_N];
#define WORK(k, n)      ((void)(work[k] += (n)))
#endif
static uint32_t crash_at;                   /* mod_at when a crash restarted Shuttle */
static int crash_skipped;                   /* its module came back empty (crash_skip) */

/* A parameter's MOD_P_ flags (abi 16; the bytes were padding before, so none). */
static unsigned pflags(const struct mod_desc *d, unsigned i)
{
    return i < d->nparams ? d->params[i].flags : 0;
}

/* A module's pages (abi 12: its own map and names; before: its parameters four a page). A
 * module with a MOD_P_HIDDEN parameter gives a map without it (modcheck says so). */
static int slot_mapped(const struct slot *sl)
{
    return sl->mem && sl->desc->npages && sl->desc->page_map;
}
/* A sample module (abi 2.2): Shuttle adds its SOURCE page after its own (source.h) */
static int slot_samples(const struct slot *sl)
{
    return slot_mapped(sl) && sl->desc->abi >= 0x202u && sl->desc->flags & MOD_F_SAMPLES && sl->desc->chop;
}
static unsigned slot_pages(const struct slot *sl)
{
    if (slot_mapped(sl))
        return sl->desc->npages + (unsigned)slot_samples(sl);
    return sl->nvalues ? (sl->nvalues + 3) / 4 : 1;
}
/* A pick page (abi 2.1, msdk/module.h): encoder 1 chooses, 2-4 set what it chose. The page
 * shown's, or 0; pick_choice: what its chooser says now. */
static const struct mod_pick *slot_pick_on(const struct slot *sl, unsigned page)
{
    unsigned n;
    if (!slot_mapped(sl) || sl->desc->abi < 0x201u || !sl->desc->picks)
        return 0;
    for (n = 0; n < sl->desc->npicks; n++) {
        const struct mod_pick *pk = &sl->desc->picks[n];
        if (pk->page == page && pk->param < sl->nvalues && pk->n && pk->map)
            return pk;
    }
    return 0;
}
static const struct mod_pick *slot_pick(const struct slot *sl) { return slot_pick_on(sl, sl->param_page); }
/* A table (abi 2.4, msdk/module.h): the one page is a row of, or 0. Rows past the module's
 * pages or a table of none are not tables. */
static const struct mod_table *slot_table_on(const struct slot *sl, unsigned page)
{
    unsigned n;
    if (!slot_mapped(sl) || sl->desc->abi < 0x204u || !sl->desc->tables)
        return 0;
    for (n = 0; n < sl->desc->ntables; n++) {
        const struct mod_table *t = &sl->desc->tables[n];
        if (t->rows && page >= t->first && page - t->first < t->rows && t->first + t->rows <= sl->desc->npages)
            return t;
    }
    return 0;
}
/* Its pages' names, a sample module's with "source" after them (0: none) */
static const char *const *slot_names(const struct slot *sl)
{
    static const char *nm[65];
    unsigned n;
    if (!slot_mapped(sl) || !sl->desc->page_names)
        return 0;
    if (!slot_samples(sl) || (n = sl->desc->npages) >= 64)
        return sl->desc->page_names;
    memcpy(nm, sl->desc->page_names, n * sizeof *nm), nm[n] = "source";
    return nm;
}
static unsigned pick_choice(const struct slot *sl, const struct mod_pick *pk)
{
    float v = sl->value[pk->param];
    unsigned c = v > 0 ? (unsigned)(v + 0.5f) : 0;
    return c < pk->n ? c : pk->n - 1u;
}

/* the parameter on knob k of the page shown, or -1 */
static int slot_cell(const struct slot *sl, unsigned k)
{
    unsigned i;
    const struct mod_pick *pk;
    if (slot_samples(sl) && sl->param_page >= sl->desc->npages)
        return -1;                          /* the SOURCE page: no knobs (source.h) */
    i = slot_mapped(sl) ? sl->desc->page_map[4 * sl->param_page + k] : 4 * sl->param_page + k;
    pk = k >= 1 && k < 4 ? slot_pick(sl) : 0;
    if (pk)
        i = pick_param(pk, pick_choice(sl, pk), k);
    if (sl->mem && !strcmp(sl->desc->name, "seq"))   /* seq: its own pages (slot_is_seq) */
        return sl->param_page < 2 ? (k < 4 ? (int)(4 * sl->param_page + k) : -1)
             : sl->param_page == 3 ? (k < 2 && SEQ_QUANT + k < sl->nvalues ? (int)(SEQ_QUANT + k) : -1) : -1;
                                            /* (rec mode: REC's cycle, no knob: the user, round 2) */
    return k < 4 && sl->param_page < slot_pages(sl) && i < sl->nvalues ? (int)i : -1;
}

/* Scenes: a patch's eight sets of values for the same modules (MIX's levels and tempo, the
 * audio stages' bypasses too), switched at once by shift + MEMORY -/+: only set_param, no
 * reload, so nothing sounding stops. A scene not yet used starts as a copy of the one left. */
#define NSCENES         7                   /* a track's states, the name from before tracks */
#define NPARK           5                   /* a slot's parked modules: the panel's five states' and one by
                                             * hand, so a set never runs out of them (slot_park) */
#define NSETS           8                   /* the song's scenes */
#define SCENE_BYPASS    0x1Eu               /* VOICE, FX A, FX B, MIX (a MIDI slot's would end notes) */
/* what a state of the track in hand keeps: on T1 and T2 FX B is a send, whose bypass is the set's
 * switch, in no state (the user, round 2, the review's 15) */
#define STATE_BYPASS    (trk - tracks < 2 ? SCENE_BYPASS & ~(1u << S_FX2) : SCENE_BYPASS)
static const uint8_t scene_mix[] = { X_MASTER, X_TEMPO, X_SRC, X_VOICE, X_FXA, X_FXB,
                                     X_L1AMT, X_L1RATE, X_PGM };   /* older patches: the first 6 */
#define NSCENE_MIX      (sizeof scene_mix)
#define SCENE_L1RATE    7                   /* X_L1RATE's place in it */
/* Kept in a state, but the set's: a track's state doesn't bring them back. States were
 * the song's scenes once; a track's state changing the tempo, the master or send B's return
 * broke "each setting has one home" (seen on the unit, 2026-11-05: 84.2 BPM to 120 on T1's
 * state 1). */
#define SCENE_SET_WIDE(x) ((x) == X_MASTER || (x) == X_TEMPO || (x) == X_FXB)
/* Knob moves recorded on a seq track (the user, 2026-11-27, third round; lanes.h): four lanes, each
 * a stage knob (tgt, 0: none) and 4 points a step over seq's 64 steps (0-254 along the knob's ring,
 * by ratio on an exponential one; LANE_EMPTY: not written, the knob left as it is). A state keeps
 * them, as it keeps the values. */
#define NLANES          4
#define LANE_PTS        256
#define LANE_EMPTY      255
struct lanes {
    uint16_t tgt[NLANES];
    uint8_t v[NLANES][LANE_PTS];
};
struct scene_set {
    uint8_t used;
    uint8_t nv[NSLOTS];                     /* values kept for each slot's module (0: none) */
    uint8_t has_file;                       /* the slots whose module it keeps (bits): a recall
                                             * switches to file[s] (docs/design/2026-12-04-modules-
                                             * in-states-design.md); one not kept follows the live */
    int16_t file[NSLOTS];                   /* those modules (files[], -1 none) */
    char mname[NSLOTS][16];                 /* -1 for a module the disk hasn't: its name (kept, saved) */
    unsigned bypass;
    float mix[NSCENE_MIX];
    float v[NSLOTS][MAX_VALUES];
    struct lanes lanes;
};
static void scene_store(unsigned j);
static void scene_take(struct scene_set *c);
struct glide {                              /* a scene change gliding (MIX glide) */
    unsigned on, to;
    unsigned hand, half, from_bypass;       /* a hand morph's (hand_turn): this track takes part (its
                                             * state left was stored at its start); past the half;
                                             * the bypasses it came from */
    uint32_t at, len;                       /* frames */
    float from[NSLOTS][MAX_VALUES], from_mix[NSCENE_MIX];
    int16_t from_file[NSLOTS];              /* the modules it came from, and their values' count: a */
    uint8_t from_nv[NSLOTS];                /* slot whose module changes switches at the half, both ways */
};
static void morph_finish(void);
static int hand_set = -1;                   /* a hand morph's scene (-1 none), how far (0-1), its */
static float hand_f;                        /* tracks (bits): hand_turn, below */
static unsigned hand_in;
static int pending = -2;                    /* TYPE: the module shown, not yet loaded (-2 none) */
static int keep_ask = -1;                   /* a KEEP that would change another scene, asked first:
                                             * scene k (k), state k (8 + k); KEEP + it again or OK
                                             * yes (the user 2026-11-21: "reflexively save the
                                             * scene, and overwrite their bridge by accident") */
static int over_ask;                        /* a load over the budget asks first (docs/PERFORM.md): */
static unsigned over_pick, over_room;       /* 0 limit the voices to over_room, 1 do it, 2 cancel */
static int over_go;                         /* answered: the next commit loads without asking */
static uint32_t settings_due;               /* a setting changed: SHUTTLE.CFG written then */
#define SET_SIZE        512
static uint8_t set_img[SET_SIZE];           /* the block being written (kept until done) */
static uint32_t set_blk;                    /* its flash address (0: not found: the plain way) */
static unsigned set_busy;
static unsigned patch = 1, patch_shown = 1; /* the patch loaded, the one MEMORY -/+ points at: OK loads it */
static int save_asked;                      /* SAVE waits for OK */
static int tempo_asked;                     /* a tempo change met the loops' lock: OK unlocks (bounce.h) */
static int empty_asked = -1;                /* an empty number chosen: OK starts a new set there */
static int new_sure;                        /* ... and its OK, with unsaved changes, asked again (the user,
                                             * 2026-11-23: "the new definitely needs a confirmation") */
/* The song as edited, against the one on the disk. What a performance moves (states, scenes,
 * mutes) doesn't count: only what was changed on purpose. The unsaved work goes to one file of
 * its own, never over a song, whenever the sound isn't playing: stopped and quiet, on leaving,
 * on another song, on powering off. */
/* Shuttle's folder, its bundle (sdk/launch.h, the user 2026-11-18): SHUTTLE.APP, MODULES/ and
 * GM.FNT, and DATA/ that Shuttle writes: the songs (PATCH/), SHUTTLE.CFG, SET.CFG (settings),
 * RECOVER.CFG, SETLIST.CFG; and on a stick its loops (DATA/LOOPS). The launcher says which folder
 * ("1:/SHUTTLE", "0:/SHUTTLE2" on a stick); without it SHUTTLE_HOME. A bundle is whole: no modules or font
 * from anywhere else (one on the stick and one inside read together was a muddle, 2026-11-18).
 * A Shuttle on the internal disk keeps its loops on a stick's LOOPS/, as the disk keeps no audio. */
#define HOME_MAX        17                  /* "0:/SHUTTLE2": a folder of up to 13 more */
static char home[HOME_MAX] = SHUTTLE_HOME;
static char p_data[PATH_LEN], p_cfg[PATH_LEN], p_set[PATH_LEN], p_setlist[PATH_LEN], p_lists[PATH_LEN], p_rec[PATH_LEN], p_recnew[PATH_LEN], p_patch[PATH_LEN], p_idx[PATH_LEN];
static char p_trash[PATH_LEN];                    /* PATCH/TRASH: the songs thrown away (songs.py trash) */
static char p_mods[PATH_LEN], p_font[PATH_LEN], p_loops[PATH_LEN], p_sroot[PATH_LEN];   /* p_sroot: where SAMPLES/ and INSTR/ are */
static char p_shome[PATH_LEN];                    /* Shuttle's folder on the stick (its home's, 0:): what it keeps there */
static int home_internal(void) { return home[0] != '0'; }   /* (only the internal disk's flash is
                                                             * written in place: a stick's sectors aren't it) */
static void home_find(void)
{
    char d[HOME_MAX];
    snprintf(home, sizeof home, "%s", launch_home(d, sizeof d) ? d : SHUTTLE_HOME);
    snprintf(p_data, sizeof p_data, "%s/DATA", home);   /* (each from home: the lengths are known) */
    snprintf(p_cfg, sizeof p_cfg, "%s/DATA/SHUTTLE.CFG", home);
    snprintf(p_set, sizeof p_set, "%s/DATA/SET.CFG", home);
    snprintf(p_setlist, sizeof p_setlist, "%s/DATA/SETLIST.CFG", home);   /* (before the lists: list A) */
    snprintf(p_lists, sizeof p_lists, "%s/DATA/LISTS", home);
    snprintf(p_rec, sizeof p_rec, "%s/DATA/RECOVER.CFG", home);
    snprintf(p_recnew, sizeof p_recnew, "%s/DATA/RECOVER.NEW", home);
    snprintf(p_patch, sizeof p_patch, "%s/DATA/PATCH", home);
    snprintf(p_trash, sizeof p_trash, "%s/DATA/PATCH/TRASH", home);
    snprintf(p_idx, sizeof p_idx, "%s/DATA/SONGS.IDX", home);
    snprintf(p_mods, sizeof p_mods, "%s/MODULES", home);
    snprintf(p_font, sizeof p_font, "%s/GM.FNT", home);
    /* The stick's files (samples, instruments, loops) under Shuttle's own folder there, the same
     * name as its home's (1:/SHUTTLE: 0:/SHUTTLE/DATA), never loose in the stick's root (the user,
     * 2026-11-23: an app's files live in its folder); a Shuttle started from the stick: its own DATA */
    snprintf(p_shome, sizeof p_shome, "0:%s", strchr(home, ':') ? strchr(home, ':') + 1 : "/SHUTTLE");
    snprintf(p_sroot, sizeof p_sroot, "%s/DATA", p_shome);
    snprintf(p_loops, sizeof p_loops, "%s/DATA/LOOPS", p_shome);
}
static void home_dirs(void)                 /* DATA/ and PATCH/ before a write (there already: nothing) */
{
    f_mkdir(p_data);
    f_mkdir(p_patch);
}
static void stick_dirs(void)                /* Shuttle's folder and DATA/ on the stick, before a write there */
{
    f_mkdir(p_shome);
    f_mkdir(p_sroot);
}
#define RECOVER_PATH    p_rec
#define RECOVER_QUIET   3750                /* blocks stopped and silent first: 5 s */
static unsigned song_dirty, recover_kept, recover_asked, recover_quiet, disk_busy;
static unsigned load_gen;                   /* a song (or a going back) loaded: one more */
static unsigned changes;                    /* counts what may change a track's text */
static void song_edit(void) { song_dirty = 1, recover_kept = 0, changes++; }
static void track_changed(unsigned t);
/* The song's name: "N Amber Fox", its file's first line (an older Shuttle skips the line). Empty
 * for a song from before names: its next SAVE asks for one (naming, at cfg_save). */
static char song_name[NAME_LEN];
/* The songs on the disk (2026-11-25: by id, not by number; the design in
 * docs/design/2026-11-25-song-names-design.md). A song's file is named by its id, a
 * number from a counter on the disk that only goes up; a load and a save each take the counter's
 * next value as the song's stamps. Shuttle knows a song by its slot here (`patch` and the rest):
 * the index, SONGS.IDX (songs.h), keeps each slot's id, so a slot stays the song's. Slot 0: none. */
#define SONG_MAX        1008                /* the index's records: 63 blocks of 16 */
static char song_names[SONG_MAX][NAME_LEN]; /* each song's name, for the list (patch_scan) */
static uint32_t song_id[SONG_MAX];          /* its id (0: the slot is free) */
static uint32_t song_ld[SONG_MAX], song_sv[SONG_MAX];  /* the counter at its last load, save */
static uint32_t song_clock;                 /* the counter: the last value taken */
/* The trash (the design's "The trash"): NO held + KEEP on a song the SONG list shows. A song
 * thrown away leaves the list at once and keeps its slot, id and name (no new song takes the
 * name, so it comes back without a clash); its file moves to PATCH/TRASH/ at the stop (a FAT
 * rename is a gap in the sound). Thrown away again from the trash: gone for good, at the stop. */
static uint8_t song_tr[SONG_MAX];           /* in the trash */
static uint8_t song_ft[SONG_MAX];           /* its file is in PATCH/TRASH/ now */
static uint8_t song_gone[SONG_MAX];         /* gone for good: its file deleted at the stop */
static unsigned songs_moving;               /* a file to move or delete at the stop */
static int trash_at = -1;                   /* the SONG list in the trash: 0 its entry, else a slot */
static unsigned trash_asked;                /* OK on the entry: "empty N songs? OK" */
static unsigned trash_del;                  /* NO + KEEP on a song in the trash: "gone for good? OK" */
static float out_peak;                      /* the output's peak, falling slowly */
static float out_lr[2];                     /* its left and right (the master strip), the same */
static char status[40] = "";
/* The status line is one line of 33 characters (7 px each on 232): a text fits it, its hints
 * ("NO: off") only where there is room (the review 2026-11-27 C17; shuttle_test fails on any wider). */
static int status_fits(const char *s) { return fb_text_width(s, 1) <= W - 8; }
static int status_hint(const char *h)
{
    char t[sizeof status + 8];
    snprintf(t, sizeof t, "%s  %s", status, h);
    if (strlen(t) >= sizeof status || !status_fits(t))
        return 0;
    memcpy(status, t, strlen(t) + 1);
    return 1;
}
static unsigned cpu_peak;                   /* the modules' share of a block, % (peak of 16) */
static unsigned tcpu_peak;                  /* the focused track's part of it (a timer read it has) */
static uint32_t busy_pct;                   /* the real total: every cycle not waiting for a block (the
                                             * audio, the controls, saving, USB), over ~0.34 s, less the
                                             * screen's (elastic: it fills what is free; screen_pct) */
static uint32_t screen_cyc, screen_pct;     /* the screen's drawing and flushing: elastic (it takes
                                             * what is free, so it is left out of busy_pct; lab row 15 s) */
static int starved;                         /* a window without one wait: the governor's */
static uint32_t blk_n, show_blk;            /* blocks counted; the block the panel last had a turn */
#define PANEL_STARVED 375                   /* 0.5 s of blocks: the panel waited too long (the governor) */
/* A control unseen this long gives up a voice (the user, 2026-11-22: "when the CPU usage gets high,
 * the UI is so slow that I can't reasonably use the device ... I need to work blind"). The panel's
 * passes ran (so it was not "starved") but left every piece out, the knob unseen for 5 s at 104 %. */
#define UI_WAIT_GOV   (300u * CYCLES_PER_MS)
static int busy_void;                       /* windows not counted as starved: a module was made (load_slot) */
static int pass_stall;                      /* this pass stalled on purpose (a module made, a file written
                                             * stopped and quiet): its time isn't the audio's peak */
/* Each slot's cycles: this block's, the most in the current window of SLOT_WIN blocks and in
 * the one before (the lab's row 13 shows the larger, in tenths of a % of a block: what
 * tools/bench.py reads). */
#define SLOT_WIN        512                 /* about 0.7 s */
static uint32_t slot_cyc[NSLOTS], slot_win[NSLOTS], slot_prev[NSLOTS];
static unsigned slot_blocks;
#include "master.h"                         /* the set's EQ, compressor, soft limiter */
#include "pool.h"                           /* the sample pool (docs/BOUNCE.md) */
#include "texts.h"                          /* the songs' texts in one space, each its real size */
#define TEXT_SPACE      (2u << 20)          /* 2 MB: a hundred songs of 17 KB, or the largest there can be (CFG_MAX) alone */
static char text_mem[TEXT_SPACE] NOINIT;
static int smp_named(uint32_t num);         /* samples.h: a sampler reads this pool sample (not freed) */
static int smp_pool_named(uint32_t num);    /* samples.h: a sampler's source names this bounce or take */
static void smp_instr_off(void);            /* samples.h: an instrument loading or saving, called off */
static int smp_pool_unsaved(unsigned t, unsigned i);    /* samples.h: ... and the stick hasn't it */
static void smp_step(void);                 /* samples.h: a piece of a WAV loading, between blocks */
static void chop_step(void);
static void prv_step(void);                /* source.h: the chop, each block */
static void smp_clear(unsigned t, unsigned i);  /* samples.h: a source to nothing */
static int smp_text(unsigned t, unsigned i, char *b, size_t z);    /* samples.h: a source's song line */
static void smp_song(const char *p);        /* samples.h: a song's "Q" line read */
static void smp_bk_free(void);              /* samples.h: BACK's copy of a track's sources let go */
static void smp_bk_swap(unsigned t);        /* samples.h: ... and swapped back */
static void src_shown(unsigned t, unsigned src, uint32_t start, uint32_t end);  /* source.h: a slice shown, said */
static void src_key(unsigned note);          /* source.h: a panel key chooses its slice */
static void smp_park(unsigned t);           /* samples.h: ... and given it by an engine swap */
static int smp_wave(unsigned t, struct mod_sample *m, unsigned *src, uint32_t *at, uint32_t *start, uint32_t *end,
                    uint32_t *when);            /* samples.h: what a sampler asked to be shown */
static int host_sample(void *ctx, unsigned src, struct mod_sample *o);
static void host_show(void *ctx, unsigned src, uint32_t at, uint32_t start, uint32_t end);
/* The master section's settings, the set's (a song's "Y" line): three pages after the sends,
 * five knobs each, TYPE then 1-4. The brick wall (shuttle_block) is the last two of the limiters'. */
enum { MA_LO, MA_LOF, MA_MID, MA_HIF, MA_HI, MA_THR, MA_RATIO, MA_ATT, MA_REL, MA_MAKE,
       MA_SOFT, MA_SREL, MA_CEIL, MA_WREL, MA_DRIVE, NMASTER };
/* The knobs' labels where a name is cut by the cell (7 characters): the page's title
 * ("lfo 1", "controls 1-2", "limiters") says whose. The full names stay for the lab. */
static const char *const master_short[NMASTER + 3] = { [MA_SREL] = "release", [MA_CEIL] = "wall", [MA_WREL] = "release" };
                                            /* (+3: the dynamics page's DY_* cells, below) */

static const struct mod_param master_params[NMASTER] = {
    { "low", "dB", -12, 12, 0, MOD_LIN },   { "low x", "Hz", 40, 1000, 200, MOD_EXP },
    { "mid", "dB", -12, 12, 0, MOD_LIN },   { "high x", "Hz", 1000, 16000, 4000, MOD_EXP },
    { "high", "dB", -12, 12, 0, MOD_LIN },
    { "thresh", "dB", -40, 0, -10, MOD_LIN }, { "ratio", ":1", 1, 10, 1.5f, MOD_LIN },   /* barely on */
    { "attack", "ms", 1, 100, 30, MOD_EXP }, { "release", "ms", 20, 1000, 300, MOD_EXP },
    { "makeup", "dB", 0, 12, 0, MOD_LIN },
    { "soft", "dB", -12, 0, -1, MOD_LIN },  { "soft rel", "ms", 10, 1000, 100, MOD_EXP },  /* very light */
    { "ceiling", "dB", -6, 0, -0.3f, MOD_LIN }, { "wall rel", "ms", 10, 1000, 100, MOD_EXP },
    { "drive", "dB", 0, 24, 0, MOD_LIN },   /* the compressor's, beside makeup (D29) */
};
/* INSERT's pages of it, TYPE first: the EQ on all five knobs, its bands left to right as they
 * sit in the spectrum (TYPE is low there; UP and DOWN still page); the rest four knobs each,
 * TYPE moving in the list as all of the set's pages. */
#define MASTER_PAGES    2
/* The dynamics page is a pick page (as a module's, msdk/module.h 2.1): encoder 1 chooses a part,
 * 2-4 set it. Its parts take the master level and the send's return too (DY_*: past the master
 * section's own, read and set through mix[]), so the set has five pages, not nine. */
enum { DY_LEVEL = NMASTER, DY_RETURN, DY_PART, NDYN };
typedef char master_short_fits[NDYN == NMASTER + 3 ? 1 : -1];
#define DY_PARTS        5
static const char *const dyn_part_name[DY_PARTS] = { "comp", "times", "limiter", "wall", "master" };
static const signed char dyn_parts[DY_PARTS][3] = {
    { MA_THR, MA_RATIO, MA_MAKE }, { MA_ATT, MA_REL, MA_DRIVE }, { MA_SOFT, MA_SREL, -1 },
    { MA_CEIL, MA_WREL, -1 }, { DY_LEVEL, DY_RETURN, -1 } };
static unsigned dyn_part;                   /* the part chosen (not saved: where the hand was) */
static const signed char master_eq_cells[5] = { MA_LO, MA_LOF, MA_MID, MA_HIF, MA_HI };
static float master_v[NMASTER] = { 0, 200, 0, 4000, 0, -10, 1.5f, 30, 300, 0, -1, 100, -0.3f, 100, 0 };
/* the master section's page INSERT shows (1-4), or 0 */
static unsigned master_page(void) { return set_paged && set_page < SET_PAGES ? set_master[set_page] : 0; }
/* the cells of the master's page shown: TYPE, then 1-4 (-1 none) */
static const signed char *master_cells_now(void)
{
    static signed char c[5];
    if (master_page() == 1)
        return master_eq_cells;
    c[0] = -1, c[1] = DY_PART;
    c[2] = dyn_parts[dyn_part][0], c[3] = dyn_parts[dyn_part][1], c[4] = dyn_parts[dyn_part][2];
    return c;
}
static struct master_set master_p;
static struct master master_s;
static uint32_t master_max, master_shown;   /* its cycles, the most a block over about a second */
static float master_gr, wall_gr;            /* dB taken off, as shown: falling slowly */
/* The master bypassed (the set's INSERT held + OK, PLAN 10.4 M2: hear it against bypass): the EQ, the
 * compressor, drive and the soft limiter out; the wall stays, so nothing passes the ceiling. Not
 * saved: a check while tuning, shown by INSERT's slow blink and its knobs drawn dim. */
static uint8_t master_byp;

static void master_defaults(void)
{
    unsigned i;
    for (i = 0; i < NMASTER; i++)
        master_v[i] = master_params[i].def;
    master_byp = 0;                         /* a song never comes in with its master bypassed */
}

static unsigned slot_peak(unsigned s)       /* tenths of a % of a block */
{
    uint32_t c = slot_win[s] > slot_prev[s] ? slot_win[s] : slot_prev[s];
    return (unsigned)((uint64_t)c * 1000 / BLOCK_CYCLES);
}
#define MAXVOICES       VOICES_MAX

/* Tracks (docs/PERFORM.md): five chains, each its own slots, scenes and notes. The code
 * below works on `trk` (the names here are its fields): the focused track, except while
 * the audio block runs each track in turn (track_use). Track 1 is the old single chain. */
#define NTRACKS         5
static float trk_peak[NTRACKS];             /* each track's, after its level and mute (the strip) */
/* MIX's modulation (mod_block): each track's two LFOs, and the mod wheel and aftertouch (the
 * focused track's); a source's state is the track's, so every track's LFOs run (the user,
 * 2026-11-10: "they should continue"), focused or not */
enum { M_LFO1, M_WHEEL, M_PRESS, NMSRC };
struct lfo {
    float phase, rnd, was;                  /* was: the random value before rnd (drift glides from it) */
    uint32_t cycle;                         /* synced: the transport's cycle it is in */
    unsigned running;
};
struct mod_src {
    unsigned t;                             /* the target it moves (MIX "to"), 0 none */
    const struct mod_desc *desc;            /* that slot's module then */
    float sent;                             /* the value last given there (NaN: give it again) */
};
struct track {
    struct slot slots_[NSLOTS];
    struct scene_set scenes_[NSCENES];
    unsigned scene_;                         /* the scene playing */
    struct glide morph_;
    uint8_t key_on_[128];                    /* a key down whose press this track took: only its
                                              * release ends it here (the focus may have moved) */
    float mout_, mout_ch_, pgm_;             /* MIX midi out, out ch, program: each track's */
    float src_, voice_, fxa_, bend_;         /* its stage levels (src vel, voice, ins wet) and bend */
    float swoff_;                            /* its swing, on the set's */
    float fade_;                            /* MIX fade: seconds a mute fades over (0: a cut on the notes) */
    float duck_, duck_g;                    /* MIX duck: how far the key pushes it; its gain from that now */
    uint8_t gated;                          /* its notes held back (a mute; with a fade, once faded out) */
    uint8_t live_open;                      /* muted, a live key went through: its level up again (fade) */
    uint8_t gov_cap;                        /* the governor's voice limit under load (0: none; cost.h) */
    uint32_t gov_at;                        /* the block it was set or last raised, or a note cut */
    uint8_t gov_park_[16];                  /* notes the governor ended, still held (bit n): they come back */
    int pgm_sent;                            /* the Program Change sent last (0: none, or a new song) */
    uint8_t out_on_[128];                    /* the notes it has on, USB MIDI out */
    uint8_t sounding_[128];                  /* notes the voice is playing, for the screen */
    uint8_t open_[128];                      /* notes let past the mute, with their offs to come */
    uint8_t poly_order_[VOICES_MAX];         /* a polyphonic engine's notes on, oldest first */
    unsigned poly_n_;
    uint8_t sound_vel_[128];                 /* notes into VOICE (engine or none), velocities: a new engine plays them */
    uint8_t keys_vel_[128];                  /* notes held into the chain (keys, USB) */
    /* The memory made for modules a state switched away from, for each slot: a switch back
     * makes the module again in it (re-created: a parked effect's tail is gone), so switching
     * takes no new memory from the pool, which only a song load empties (slot_park). */
    struct park {
        int16_t file1;                      /* its module + 1 (files[]), 0 free (a deck starts zeroed) */
        uint8_t nmem;                       /* instances: a mono engine's voices */
        uint32_t used;                      /* when it was last parked (the oldest goes first) */
        void *mem[VOICES_MAX];
        uint8_t blk[MOD_STATE_MAX];         /* its own block (abi 16 save), as it was parked */
        unsigned nblk;
    } park_[NSLOTS][NPARK];
    uint8_t emit_[1 + NMFX][128];            /* what SOURCE (0) and each MIDI FX slot (1 + n) has
                                             * sounding: its note-ons not yet ended (swap_slot) */
    void *vmem_[MAXVOICES];                 /* the engine's instances (vmem[0] its slot's mem) */
    unsigned ninst_;
    struct voices vs_;
    uint8_t quiet[VOICES_MAX];              /* blocks an instance has been free and silent */
    unsigned bypass;                        /* ui.bypass while it is not the one in ui */
    float level, pan, send, send2;          /* %, -100 (left) .. 100, % through sends A, B */
    unsigned midi_ch;                       /* USB MIDI in on this channel (1-16) comes here, or the MPE
                                             * zone (MIDI_MPE); the worked-on track's is mix[X_INCH] */
    unsigned muted;                         /* its notes stop at route() (its modules still run:
                                             * in time when back); track_mute() sets it */
    unsigned mute_due;                      /* a mute or unmute waiting for the launch grid */
    /* The mutes in two layers (GRAMMAR decision 4, Lockstep's): the live one, the stage buttons in
     * the scope, which a scene leaves alone, so "drop the drums, then the next scene" keeps them
     * dropped; and the scene's, which a scene sets. The track is silent if either is on (muted,
     * above, is what is heard; a solo overrides both). */
    uint8_t live_mute, scene_mute;
    int drone_muted;                        /* what a drone was last told (MOD_F_DRONE) */
    float gain;                             /* where the mute's fade is, 0-1 (aux: it has no notes) */
    int state_due;                          /* a state (its scene) waiting for the grid, or -1 */
    unsigned deviated;                      /* a state chosen by hand: scenes pass it by */
    unsigned changed;                       /* played with since its state was kept or recalled (a
                                             * flag where the hands change it, no comparisons: the
                                             * user, 2026-11-21); "*" on its column */
    int octave, transpose;                  /* ui.octave, ui.transpose while it is not the one in ui */
    float lfo[NLFOV];                       /* its LFO's to, amount, rate, wave (X_LFO) */
    struct lfo lfos_[NLFO];
    struct mod_src msrc_[NMSRC];
    float seen;                             /* its slowly decaying peak with every voice in use, tenths of a % */
    unsigned seen_n;                        /* blocks of that; reset by a new engine or voice limit */
    const struct mod_desc *seen_d;
    unsigned seen_lim;
    unsigned seq_cur;                       /* seq's grid: the step being edited */
    uint8_t se_note[8];                     /* step entry: the chord gathered (keys held together), */
    unsigned se_n, se_down, se_written;     /* its notes, keys still down, written already (a tie) */
    unsigned se_copied;                     /* BACK's copy taken since REC armed it */
    float vlim;                             /* its voice limit (MIX voices) while it is not the one in mix */
    uint32_t pos0;                          /* the song position it was relaunched at (its modules' 0) */
    unsigned relaunch_due;                  /* a relaunch waiting for the grid */
    unsigned rec_due;                       /* a record verb waiting for the grid (MOD_REC_START, END), 0 */
    unsigned rec_was;                       /* its recorder's state last block (the status line's) */
    unsigned dub_after;                     /* seq's first take ends with one REC: a dub follows it */
    uint32_t take_at;                       /* a first take: the song position it began at (ticks) */
    unsigned count_was;                     /* its last bar's countdown last said (beats left), 0 none */
    uint8_t mfx_ord[NMFX];                  /* its MIDI FX slots in the order added (as S_MFX + n; not a
                                             * permutation, as zeroed: S_MFX, S_MFX2, S_MFX3) */
    unsigned mfx_shown;                     /* the one MIDI FX shows, S_MFX + n */
    struct lanes lanes_;                    /* its knob moves (lanes.h), and playing them: */
    int lane_step;                          /* seq's step last seen (-1: not playing) */
    uint32_t lane_t0, lane_len;             /* the block it began; a step's blocks, measured */
    uint32_t lane_hand[NLANES];             /* the block the hand last turned it (0: the lane plays) */
    uint32_t lane_glide[NLANES];            /* the block the lane took it back (a short glide) */
    float lane_from[NLANES];                /* where the glide starts */
    int16_t lane_wr[NLANES];                /* the point last written by a turn while recording (-1) */
    uint32_t lane_wr_at[NLANES];            /* and when */
    float lane_u[NLANES];                   /* the point played last (-1: none): unchanged, nothing to do */
};
struct set_scene {                          /* the set's scenes: each track's state and mute */
    unsigned used;
    uint8_t state[NTRACKS], mute[NTRACKS];
    float mix[NTRACKS][4];                  /* and its mix (the user, 2026-11-27, third round): each
                                             * track's level, pan, send A, send B; the master is the song's */
    unsigned has_mix;                       /* (a song's scene without its G line: the song's levels) */
};
static struct set_scene sets[NSETS];

/* The two decks (deck.h): a deck's tracks; `tracks` the deck the names mean now (deck_on), which
 * is the one heard (deck_cur) except inside deck_enter. */
/* A sample module's source (samples.h): a song's, so a deck's. */
enum { SMP_NONE, SMP_POOL, SMP_FILE };
struct smp_src {
    uint8_t kind;                           /* SMP_NONE, SMP_POOL, SMP_FILE */
    uint8_t loading;                        /* a file being read into the pool: empty till whole */
    uint8_t missing;                        /* named but not there (no stick, no file, no room, freed) */
    uint8_t own;                            /* its pool sample is ours (read from a file): freed with it */
    uint32_t num;                           /* the pool sample's number once there (pool_sample.num) */
    int16_t id;                             /* its place in the pool, -1 none */
    char path[PATH_LEN];                          /* a file's, from p_sroot ("SAMPLES/BREAK.WAV") */
};
static struct deck {
    struct track tracks_[NTRACKS];
    struct smp_src smp_[NTRACKS + 1][MOD_SOURCES];  /* its sample sources (samples.h `smp`) */
    const int16_t *smp_tab_[NTRACKS + 1][MOD_SOURCES][POOL_MAXCH];  /* and their chunks (`smp_tab`) */
    unsigned building, ready;               /* build.h: a song being built here; built, a cut away */
    unsigned fresh;                         /* built by a press, not played yet: SONG shows the cue setup */
    int entry_scene;                        /* the scene it comes in on, + 1 (0: as saved): its view's */
    uint8_t entry_mute;                     /* the tracks it comes in with muted (bits), 0x80: picked */
    int xpose;                              /* its source's notes moved by (the cue's key match, build.h) */
    float tempo_own;                        /* its song's tempo when a cut brought it (0: loaded), so a
                                             * transfer or a meet leaves it as it was once it goes behind */
} decks[2] NOINIT;                          /* (not in the image: 800 KB of zeros; shuttle_start clears it
                                             * before anything else) */
static unsigned deck_cur, deck_on;
#define tracks          (decks[deck_on].tracks_)

/* A track's lanes: the one on target g, or -1 */
static int lane_of(const struct lanes *ln, unsigned g)
{
    unsigned l;
    for (l = 0; g && l < NLANES; l++)
        if (ln->tgt[l] == g)
            return (int)l;
    return -1;
}
static void lane_clear(struct lanes *ln, unsigned l)
{
    ln->tgt[l] = 0;
    memset(ln->v[l], LANE_EMPTY, LANE_PTS);
}
static void lanes_clear(struct lanes *ln)
{
    unsigned l;
    for (l = 0; l < NLANES; l++)
        lane_clear(ln, l);
}
static void lanes_drop(struct lanes *ln, unsigned s)    /* slot s's module goes: its lanes with it */
{
    unsigned l;
    for (l = 0; l < NLANES; l++)
        if (ln->tgt[l] && tgt_slot(ln->tgt[l]) == s)
            lane_clear(ln, l);
}
/* A lane's timers start afresh with a lane new in its place (a reused slot isn't held off by the
 * hand, glide or last point of the one before) */
static void lane_rt_clear(struct track *q, unsigned l)
{
    q->lane_hand[l] = q->lane_glide[l] = q->lane_wr_at[l] = 0, q->lane_wr[l] = -1, q->lane_u[l] = -1;
}
static void lanes_rt_clear(struct track *q)
{
    unsigned l;
    for (l = 0; l < NLANES; l++)
        lane_rt_clear(q, l);
}
static void lanes_swap(struct lanes *a, struct lanes *b)
{
    static struct lanes x;
    x = *a, *a = *b, *b = x;
}

/* The mix a scene holds, set by its launch or morph; hands win after (a fader ridden: `Sc2*`) */
static float *smix_at(unsigned t, unsigned i)
{
    struct track *q = &tracks[t];
    return i == 0 ? &q->level : i == 1 ? &q->pan : i == 2 ? &q->send : &q->send2;
}
static void smix_take(float m[NTRACKS][4])
{
    unsigned t, i;
    for (t = 0; t < NTRACKS; t++)
        for (i = 0; i < 4; i++)
            m[t][i] = *smix_at(t, i);
}
static struct {
    unsigned on;                            /* a launch's glide to the scene's mix */
    uint32_t at, len;
    float from[NTRACKS][4], to[NTRACKS][4];
} smix;
static void smix_put(float f)               /* from -> to, f of the way */
{
    unsigned t, i;
    for (t = 0; t < NTRACKS; t++)
        for (i = 0; i < 4; i++)
            *smix_at(t, i) = smix.from[t][i] + (smix.to[t][i] - smix.from[t][i]) * f;
}
static uint32_t glide_frames(void);
static void smix_go(unsigned k)             /* scene k launched: its mix, over the glide */
{
    if (!sets[k].has_mix)
        return;
    smix_take(smix.from);
    memcpy(smix.to, sets[k].mix, sizeof smix.to);
    smix.at = 0, smix.len = glide_frames();
    smix.on = smix.len > 0;
    if (!smix.on)
        smix_put(1.0f);
}
static void smix_step(void)                 /* each block */
{
    if (!smix.on)
        return;
    smix.at += BLOCK_FRAMES;
    if (smix.at >= smix.len)
        smix.on = 0, smix_put(1.0f);
    else
        smix_put((float)smix.at / smix.len);
}

static unsigned song_due, song_go;          /* a song cued for the grid; its load is to start */
static unsigned song_tails, tail_stage, tail_known;     /* the sends the song keeps (bits: their tails
                                             * play through the switch, song_send_keeps); the tails'
                                             * block before the load (1); song_tails worked out */
static unsigned recover_go;                 /* OK took the unsaved work: after a faded block */
static uint32_t song_at;                    /* the grid position it starts on */
static int go_heard;                        /* song_go was set when this block's output was made */
static uint32_t load_worst, load_all_t;     /* a song's load: its slowest module start, all of it */
static uint32_t load_rec_t, load_read_t;    /* of that: keeping the unsaved work, reading the file */
static const char *load_worst_name;
static uint32_t load_split[4];
static uint32_t load_last;
static const char *load_last_name;
#ifdef LAB_HOTCOLD
static uint32_t hc_cold, hc_hot, hc_shown_cold, hc_shown_hot, hc_n;    /* below, HC_TWICE */
#endif              /* the slowest's: copy, cache sync, create, other voices */
static int set_due = -1, set_on = -1;       /* the scene waiting for the grid; the one playing */
/* A fader ridden since the scene playing was launched or kept: `Sc2*` */
static int scene_mix_ridden(void)
{
    unsigned t, i;
    int k = set_on;
    if (k < 0 || !sets[k].used || !sets[k].has_mix || smix.on || hand_set >= 0)
        return 0;
    for (t = 0; t < NTRACKS; t++)
        for (i = 0; i < 4; i++)
            if (fabsf(*smix_at(t, i) - sets[k].mix[t][i]) > 0.01f)
                return 1;
    return 0;
}
#define smp             (decks[deck_on].smp_)
#define smp_tab         (decks[deck_on].smp_tab_)
static unsigned loop_reads;                 /* loop_read from the disk (a host test counts them) */
static int deck_behind(void) { return deck_on != deck_cur; }    /* the names mean the background deck */
/* The cut's sound (docs/design/2026-11-26-second-deck-design.md, goals 4 and 5): before
 * it, the current song's engines and sources fade over the last beat (deck_fade, this block's end;
 * deck_fade_was, its start), so its inserts ring on naturally; after it, the old song's inserts
 * and sends run behind, fed silence, until they are quiet (tail_blocks left). */
static unsigned view_bg;                    /* the SET face shows the background song (TRACKS + PLAY) */
static float deck_fade = 1.0f, deck_fade_was = 1.0f;
static double deck_fade_t0;                 /* the tick the fade began from (a late cue: inside the beat) */
static unsigned tail_blocks, tail_quiet;
#define TAIL_MAX        (10u * 750u)        /* 10 s of blocks */
#define TAIL_QUIET      375u                /* 0.5 s under -90 dBFS: over */
/* The tails take only the room the new song leaves (the unit: FaWi at 70 % and MeQu's inserts
 * and sends behind it ran late for seconds): the block so far and the tails' last cost over
 * TAIL_ROOM, and they fade out over that block and end (over 8 blocks, the unit's were 8 late). */
#define TAIL_ROOM       (BLOCK_CYCLES * 3u / 4u)
static uint32_t tail_cyc, tail_t0;          /* tail_t0: this block began */
static uint32_t tail_acc, tail_last;        /* the inserts' and sends' time, this block and the last:
                                             * at a cut, what the tails will cost (tail_cyc's first) */
static float tail_g = 1.0f;
static struct track *trk = &decks[0].tracks_[0];
static uint8_t prof_ons[NTRACKS];          /* note-ons to engines this block, by track (prof.h) */
static unsigned focus_track;                /* the one the panel edits (0-4) */
static unsigned key_group;                  /* the tracks the keys play (bits; 0: the focused one) */
static uint32_t gov_flash;                  /* the governor acted: the title flashes red until then */
static char late_part = '-';                /* the last late block: the slowest part of its pass, */
static uint32_t late_part_t, late_total, late_idle;   /* its cycles, the pass's, the idle call's (late_note) */
static char late_prev_part = '-';           /* the pass before it: its slowest part, its total */
static uint32_t late_prev_t, late_prev_total;
/* When changes land: 0 now, 1 a beat, 2 a bar, 3 2 bars, 4 4 bars. The song's, on the set's SONG
 * page (it was the scope's black 1-5 until the scope took the black keys, docs/GRAMMAR.md). */
#define launch_grid     ((unsigned)(mix[X_GRID] + 0.5f))
static void launch(void);
static void relaunch(unsigned t, uint32_t pos);
static unsigned grid_ticks(void);
static uint32_t launch_pos;                 /* the grid tick launch() runs at */
static uint32_t fired_at;                   /* when launch() last fired something queued (0: never) */
struct ui_action;
static void key_note(const struct ui_action *a);
static void keys_end(void);
static unsigned cost_estimate(unsigned skip);
static void cost_room(void);
#define slots           (trk->slots_)

/* Track q's MIDI FX slot at place i of its order: a permutation of the three, else as numbered */
static unsigned mfx_slot_at(const struct track *q, unsigned i)
{
    unsigned m = 0, k;
    for (k = 0; k < NMFX; k++)
        m |= q->mfx_ord[k] < NMFX ? 1u << q->mfx_ord[k] : 8u;
    return S_MFX + (m == 7 ? q->mfx_ord[i] : i);
}
/* Its MIDI FX in the chain's order, those loaded first (how many returned), then the empty ones:
 * the first empty is the `+ add` page */
static unsigned mfx_list(const struct track *q, unsigned *l)
{
    unsigned i, n = 0, e = NMFX;
    unsigned tmp[NMFX];
    for (i = 0; i < NMFX; i++) {
        unsigned s = mfx_slot_at(q, i);
        if (q->slots_[s].mem)
            l[n++] = s;
        else
            tmp[--e] = s;
    }
    for (i = n; i < NMFX; i++)              /* (the empty ones in their order too) */
        l[i] = tmp[NMFX - 1 - (i - n)];
    return n;
}
/* Slot s (empty) is being filled: it goes after the ones loaded, so the order is the order added */
static void mfx_append(struct track *q, unsigned s)
{
    unsigned l[NMFX], n = mfx_list(q, l), i, j = 0;
    uint8_t o[NMFX];
    for (i = 0; i < n; i++)
        o[j++] = (uint8_t)(l[i] - S_MFX);
    o[j++] = (uint8_t)(s - S_MFX);
    for (i = n; i < NMFX; i++)
        if (l[i] != s)
            o[j++] = (uint8_t)(l[i] - S_MFX);
    memcpy(q->mfx_ord, o, sizeof o);
}
static int mfx_shown_slot(void)
{
    unsigned l[NMFX], n = mfx_list(trk, l), s = trk->mfx_shown;
    if (!is_mfx(s) || !slots[s].mem)        /* (an empty one shown: the `+ add` page) */
        s = l[n < NMFX ? n : 0];
    return (int)s;
}
#define scenes          (trk->scenes_)
#define scene           (trk->scene_)
static void track_changed(unsigned t) { if (t < NTRACKS) tracks[t].changed = 1; }
#define morph           (trk->morph_)
#define out_on          (trk->out_on_)
#define sounding        (trk->sounding_)
#define poly_order      (trk->poly_order_)
#define poly_n          (trk->poly_n_)
#define sound_vel       (trk->sound_vel_)
#define keys_vel        (trk->keys_vel_)
#define vmem            (trk->vmem_)
#define ninst           (trk->ninst_)
#define vs              (trk->vs_)
#define lfos            (trk->lfos_)
#define msrc            (trk->msrc_)

/* The track worked on: its stage levels and bend as a new track's. */
static void track_stage_defaults(void)
{
    mix[X_SRC] = mix_params[X_SRC].def, mix[X_VOICE] = mix_params[X_VOICE].def;
    mix[X_FXA] = mix_params[X_FXA].def, mix[X_BEND] = mix_params[X_BEND].def;
    mix[X_SWOFF] = 0, mix[X_FADE] = 0, mix[X_DUCK] = 0;
}

/* Work on track t (the bypass bits go with it: ui.bypass is the one worked on). */
static void track_use(unsigned t)
{
    if (trk == &tracks[t])
        return;
    trk->bypass = ui.bypass, trk->octave = ui.octave, trk->transpose = ui.transpose;
    trk->vlim = mix[X_VOICES], trk->mout_ = mix[X_MOUT], trk->mout_ch_ = mix[X_MOUT_CH], trk->pgm_ = mix[X_PGM];
    trk->src_ = mix[X_SRC], trk->voice_ = mix[X_VOICE], trk->fxa_ = mix[X_FXA], trk->bend_ = mix[X_BEND];
    trk->swoff_ = mix[X_SWOFF], trk->fade_ = mix[X_FADE], trk->duck_ = mix[X_DUCK], trk->midi_ch = (unsigned)(mix[X_INCH] + 0.5f);
    memcpy(trk->lfo, &mix[X_L1TO], sizeof trk->lfo);
    trk = &tracks[t];
    ui.bypass = trk->bypass, ui.octave = trk->octave, ui.transpose = trk->transpose;
    mix[X_VOICES] = trk->vlim, mix[X_MOUT] = trk->mout_, mix[X_MOUT_CH] = trk->mout_ch_, mix[X_PGM] = trk->pgm_;
    mix[X_SRC] = trk->src_, mix[X_VOICE] = trk->voice_, mix[X_FXA] = trk->fxa_, mix[X_BEND] = trk->bend_;
    mix[X_SWOFF] = trk->swoff_, mix[X_FADE] = trk->fade_, mix[X_DUCK] = trk->duck_, mix[X_INCH] = trk->midi_ch;
    memcpy(&mix[X_L1TO], trk->lfo, sizeof trk->lfo);
}

/* a track's LFOs as a new one's: aimed at nothing */
static void lfo_defaults(float *v)
{
    unsigned i;
    for (i = 0; i < NLFOV; i++)
        v[i] = lfo_is_to(i) ? 0 : mix_params[X_L1TO + i].def;
}

/* Track t's MIDI in channel (1-16, MIDI_MPE the zone): the track worked on keeps it in mix[] */
static unsigned track_ch(unsigned t)
{
    return &tracks[t] == trk ? (unsigned)(mix[X_INCH] + 0.5f) : tracks[t].midi_ch;
}

static FATFS fs;

/* --- the module host's services --- */
static void route(uint8_t st, uint8_t d1, uint8_t d2);
static void expr_note(int note, unsigned kind, float value);

static uint32_t host_millis(void) { return TSCL / CYCLES_PER_MS; }
static void host_log(const char *s) { snprintf(status, sizeof status, "%s", s); }
static void mfx_input(uint8_t st, uint8_t d1, uint8_t d2);
static void mfx_from(unsigned p, uint8_t st, uint8_t d1, uint8_t d2);
static void host_midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    unsigned was = (unsigned)(trk - tracks), t, on = was;
    st &= 0xFF, d1 &= 0x7F, d2 &= 0x7F;     /* what a module sends, kept to MIDI's ranges */
    for (t = 0; t < NTRACKS; t++)           /* on its own track */
        if ((struct slot *)ctx >= tracks[t].slots_ && (struct slot *)ctx < tracks[t].slots_ + NSLOTS)
            on = t;
    /* Its track in use, with its own bypass, voices, fade and MIDI out (route reads them from ui
     * and mix[]): nearly always it is already, as modules are called in their track; a clock
     * stop sent through a slot of another (modfiles.h) is not (the review, 2026-11-16) */
    if (on != was)
        track_use(on);
    if ((st & 0xF0) == 0x90 && d2)
        ui_activity(S_MIDI);
    if (ctx == (void *)&slots[S_MIDI] && decks[deck_on].xpose && ((st & 0xE0) == 0x80 || (st & 0xF0) == 0xA0)
        && !(slots[S_ENGINE].mem && (slots[S_ENGINE].desc->flags & MOD_F_ONESHOT))) {
        int n = (int)d1 + decks[deck_on].xpose;    /* the key matched at the cut: not drums, not slices */
        d1 = n < 0 ? 0 : n > 127 ? 127 : (unsigned)n;
    }
    {                                       /* what it has sounding (swap_slot plays it again) */
        uint8_t *row = ctx == (void *)&slots[S_MIDI] ? trk->emit_[0]
                       : (struct slot *)ctx >= &slots[S_MFX] && (struct slot *)ctx < &slots[S_MFX + NMFX]
                       ? trk->emit_[1 + ((struct slot *)ctx - &slots[S_MFX])] : 0;
        if (row && (st & 0xE0) == 0x80)
            row[d1] = (st & 0xF0) == 0x90 ? (uint8_t)d2 : 0;
    }
    if (ctx == (void *)&slots[S_MIDI])      /* from the source: through the MIDI effects */
        mfx_input(st, d1, d2);
    else if ((struct slot *)ctx >= &slots[S_MFX] && (struct slot *)ctx < &slots[S_MFX + NMFX]) {
        unsigned l[NMFX], n = mfx_list(trk, l), p;   /* a MIDI effect's: on to the next */
        for (p = 0; p < n && ctx != (void *)&slots[l[p]]; p++)
            ;
        mfx_from(p + 1, st, d1, d2);
    } else
        route(st, d1, d2);
    if (on != was)
        track_use(was);
}
/* A parameter a module changed itself (a recorded step): kept, so the screen and a saved
 * patch have it. */
static void host_param_out(void *ctx, unsigned i, float v)
{
    struct slot *sl = ctx;
    const struct mod_param *q;
    if (!sl || !sl->desc || i >= sl->nvalues)
        return;
    q = &sl->desc->params[i];
    v = v > q->max ? q->max : v < q->min ? q->min : v;
    if (sl->value[i] != v) {
        unsigned t;
        song_edit();
        for (t = 0; t < NTRACKS; t++)       /* (a recorded step: its track's sound changed) */
            if (sl >= tracks[t].slots_ && sl < tracks[t].slots_ + NSLOTS && !(pflags(sl->desc, i) & MOD_P_NO_STATE))
                track_changed(t);
    }
    sl->value[i] = v;
}
/* Each slot has its own, which names it: the source's output goes on to the MIDI effect,
 * and param_out knows whose parameter it is */
static struct mod_time host_time;           /* the timeline (module.h) */
static struct mod_time track_time[NTRACKS];       /* what each track's modules see: host_time, its pos
                                             * counted from the track's relaunch (pos0) */
static struct mod_time src_time[NTRACKS];   /* the source's: the song's own key (a key match moves its
                                             * notes after it, build.h: not twice); src_sync after each
                                             * change to track_time */
static void src_sync(unsigned t)
{
    int r = key_root_of(mix[X_KEY]);
    src_time[t] = track_time[t], src_time[t].key_root = r < 0 ? 0 : r;
}
/* The set's key, for the modules (from MIX, at once: a patch's, or nothing playing) */
static void key_land(void)
{
    static const signed char lydian[7] = { 0, 2, 4, 6, 7, 9, 11 };
    static const signed char flat_at[7] = { 7, 5, 3, 1, 6, 4, 2 };  /* (modtime.h's mt_scale) */
    int r = key_root_of(mix[X_KEY]), i, b;
    host_time.key_root = r < 0 ? 0 : (r + decks[deck_on].xpose + 12) % 12, host_time.key_mode = (int32_t)(mix[X_MODE] + 0.5f) - 1;
    /* half select's white keys: the scale as heard, its root the lowest C's. A root of F# or higher
     * starts below that C, the rest above, so each key stays within half an octave of its own pitch
     * (the owner, 2026-12-01: B major put the lowest C on the B near a third of the way up) */
    int lo = host_time.key_root >= 6 ? host_time.key_root - 12 : host_time.key_root;
    for (i = 0, b = host_time.key_mode + 1; i < 22; i++)
        ui.white_semi[i] = (int8_t)(lo + i / 7 * 12 + lydian[i % 7] - (i % 7 && flat_at[i % 7] <= b));
}
/* half or full select at start: MIX's "keys" (the gesture changes it till the next start only) */
static void keys_default(void) { ui.half = mix[X_KEYS] > 0.5f; }
static struct mod_host host_decks[2][NTRACKS][NSLOTS];   /* each slot's: host_ctx names it (hosts_init); a
                                             * deck's, so a module made behind names its own slot */
#define hosts           (host_decks[deck_on])
/* mod_host.shared: one block a module file, for all its instances, kept with its image */
static void *host_shared(void *ctx, uint32_t size)
{
    const struct slot *sl = ctx;
    struct modfile *m;
    if (sl->file < 0 || (unsigned)sl->file >= nfiles || !size)
        return 0;
    m = &files[sl->file];
    if (!m->shared && (m->shared = mod_keep(size)))
        m->shared_size = size;
    return m->shared && m->shared_size == size ? m->shared : 0;
}
static const struct mod_host *host_for(unsigned s) { return &hosts[trk - tracks][s]; }
static void hosts_init(void)
{
    static const struct mod_host h = { MOD_ABI, MOD_RATE, host_millis, host_log, host_midi_out, 0, host_param_out,
                                       &host_time, 0, host_shared, host_sample, host_show };
    unsigned d, t, s;
    for (d = 0; d < 2; d++)
        for (t = 0; t < NTRACKS; t++)
            for (s = 0; s < NSLOTS; s++)
                host_decks[d][t][s] = h, host_decks[d][t][s].host_ctx = &decks[d].tracks_[t].slots_[s],
                host_decks[d][t][s].time = s == S_MIDI ? &src_time[t] : &track_time[t];
}

/* The set's seed. A saved patch keeps its own, so it starts as it did; a set with none (a new
 * one, the first boot, a patch older than this) gets a fresh one. The noise is the codec's
 * input and the CPU clock against the codec's, so it waits for audio: at boot SEED_BLOCKS
 * blocks, then the modules load again. The chip has no random generator we know of, and the stock
 * firmware's seeds are constants (JOURNAL). The chip's die ID adds that no two units start
 * alike. seed_kept outlives a restart, not the power: each restart stirs in the last one's
 * pool and can't draw the seed before. On the computer tests want the same each time. */
#ifdef _TMS320C6X
#define SEED_BLOCKS     64
#define SEED_CHIP()     (REG32(0x01C14008) ^ REG32(0x01C1400C) * 3 ^ REG32(0x01C14010) * 5 ^ REG32(0x01C14014) * 7)
#else
#define SEED_BLOCKS     0
#define SEED_CHIP()     0
#endif
static uint32_t entropy, seed_blocks, lfo_rng = 22222;
static uint32_t reload_due;                 /* a knob that remakes the tracks: when it has rested */
static uint32_t seed_kept[2] NOINIT;        /* the pool, the last seed drawn */

static uint32_t seed_mix(uint32_t x)
{
    x ^= x >> 15, x *= 0x2C1B3C6Du;
    x ^= x >> 12, x *= 0x297A2D39u;
    return x ^ x >> 15;
}

static void seed_stir(const int32_t *in)
{
    unsigned i;
    for (i = 0; i < 2 * BLOCK_FRAMES; i++)
        entropy = (entropy ^ (uint32_t)in[i]) * 0x01000193u;
    entropy = seed_mix(entropy ^ TSCL);
}

static void seed_pick(void)
{
    uint32_t v = seed_mix(entropy ^ TSCL) % 1000000;    /* six digits: a patch keeps them (%g) */
    if (v == seed_kept[1])
        v = (v + 1) % 1000000;
    seed_kept[1] = v;
    mix[X_SEED] = (float)v;
    entropy += 0x9E3779B9u;                 /* two picks in one block differ */
}

/* What this slot's instance n of this track starts from: the same patch, the same. */
static uint32_t seed_of(unsigned s, unsigned n)
{
    return seed_mix(seed_mix((uint32_t)(int32_t)mix[X_SEED] + 1u) ^ (((uint32_t)(trk - tracks) << 16 | s << 8 | n) * 0x9E3779B1u));
}

static const struct mod_host *seed_host(unsigned s, unsigned n)
{
    hosts[trk - tracks][s].seed = seed_of(s, n);
    return host_for(s);
}

/* After the MIDI slots: to the engine and the effects. */
/* USB MIDI out (MIX midi out, out ch, each track's): the notes on there, so a change of what
 * is sent, a patch or panic can end them (an external synth would hold them for ever) */
/* Remote: the panel is a keyboard for what comes back (a sequencer on USB): the keys go out
 * and nothing else does, whatever midi out says, or what came back would go round again. */
static int local_remote(void) { return mix[X_LOCAL] > LOCAL_ON + 0.5f; }
static unsigned mout(void) { return local_remote() ? MOUT_KEYS : (unsigned)(mix[X_MOUT] + 0.5f); }
static uint32_t pwr_out_blk;                /* the block something was last heard or sent (pwr_service) */
static void out_send(uint8_t st, uint8_t d1, uint8_t d2)
{
    unsigned type = st & 0xF0, ch = (unsigned)(mix[X_MOUT_CH] + 0.5f) - 1;
    d1 &= 127;
    if (type == 0x90 && d2)
        out_on[d1] = 1, pwr_out_blk = blk_n;    /* a note out is playing too (an external synth) */
    else if (type == 0x80 || type == 0x90) {
        if (!out_on[d1])
            return;
        out_on[d1] = 0;
    }
    midi_send(type | (ch & 15), d1, d2);
}
static void out_off(void)                   /* this track's */
{
    unsigned n;
    for (n = 0; n < 128; n++)
        if (out_on[n])
            out_send(0x80, n, 0);
}
static void out_all_off(void)
{
    unsigned t, was = (unsigned)(trk - tracks);
    for (t = 0; t < NTRACKS; t++)
        track_use(t), out_off();
    track_use(was);
}

/* A track faded (MIX fade, not a drone, which swells itself, nor aux, which has no notes): its
 * mute takes its level down over the fade and shuts the gate after (shuttle_block), and an unmute
 * opens it at once and brings the level up (the review, 2026-11-11: a layer that stops dead on a
 * bar line is the wrong sound in a slow piece). The track worked on. */
static const struct mod_desc aux_desc, loop_desc, looper_desc;  /* (below; bounce.h, looper.h) */
/* an engine that plays with no notes (aux, a loop): a mute is its level, not its gate */
#define NOTELESS(d)     ((d) == &aux_desc || (d) == &loop_desc || (d) == &looper_desc)
static int track_fades(void)
{
    return mix[X_FADE] > 0.01f && !(slots[S_ENGINE].mem && (slots[S_ENGINE].desc->flags & MOD_F_DRONE
                                                            || NOTELESS(slots[S_ENGINE].desc)));
}

/* its notes shut: muted, and faded out if it fades */
static int track_shut(void) { return trk->muted && (trk->gated || !track_fades()); }

/* A mute is a gate on notes, after the MIDI effect, so it serves MIDI tracks as well: nothing
 * new starts, and what has started gets its off, so nothing hangs here or on a synth. On a track
 * live keyboard notes (live_key_in) pass through the mute so the player can rehearse, hit REC,
 * and unmute (Period 27 item 6; on every track since 2026-11-23, not only one with a source). The
 * rest (CCs) goes on, so all is as it should be when the track comes back. */
static int live_key_in;                     /* 1 while key_note() feeds a live keyboard press */
static int keys_pass(void)                  /* a live key: a mute lets it through */
{
    /* (was only with a source playing: live drums on a muted wavedrum track were silent, the user
     * 2026-11-23. A track played from the keys alone is muted for what it plays by itself: a
     * looper's take, MIDI in) */
    return live_key_in;
}
static void track_gate(unsigned on);
static int mute_passes(unsigned type, uint8_t d1, uint8_t d2)
{
    unsigned n = d1 & 127;
    if (type != 0x80 && type != 0x90)
        return 1;
    if (type == 0x90 && d2) {
        if (track_shut() && !keys_pass())
            return 0;
        if (trk->muted && keys_pass())      /* with a fade the level went to 0: up again for the
                                             * keys (review 2026-11-22), till the track is unmuted;
                                             * the source's notes shut now, faded out or not */
            trk->live_open = 1, track_gate(1);
        trk->open_[n] = 1;
        return 1;
    }
    if (track_shut() && !trk->open_[n])
        return 0;
    trk->open_[n] = 0;
    return 1;
}

/* the set's spread (the user, 2026-11-12: "experiment with the 1/3 back, 1/3 forward thing to see how
 * it sounds"): the profile showed a block's audio cost is its note-ons (a downbeat's eight: 69 % of
 * a block, up to 92), so with it on, the note-ons to engines that land in one block go out over
 * three: the first, fourth, ... now, the second, fifth a block later, the third, sixth two (2.7 ms
 * at most; a lone note stays exact). Early isn't possible (no look-ahead), so it is late only: the
 * same spread. Only what the engines play: USB MIDI out stays where it was. A note's off waits
 * behind its on. */
#define SPREAD_Q        64
static struct { uint8_t t, st, d1, d2, due; } spread_q[SPREAD_Q];
static unsigned spread_n, spread_qn;        /* note-ons this block (all tracks); the queue's length */
static uint8_t spread_wait[NTRACKS][128];   /* a note-on queued: the block it goes in (0: none) */
static uint8_t spread_blk = 1;              /* the block's number, 1-255 (0: none) */
static void route_voice(uint8_t st, uint8_t d1, uint8_t d2);
static int spread_hold(uint8_t st, uint8_t d1, uint8_t d2)  /* 1: queued for later */
{
    unsigned t = (unsigned)(trk - tracks), type = st & 0xF0, d;
    uint8_t *w = &spread_wait[t][d1 & 127];
    if (type == 0x90 && d2) {
        d = spread_n++ % 3;
        if (!d || mix[X_SPREAD] < 0.5f || spread_qn == SPREAD_Q || *w)
            return 0;
        d = spread_blk + d > 255 ? spread_blk + d - 255 : spread_blk + d;
    } else if ((type == 0x80 || type == 0x90) && *w && spread_qn < SPREAD_Q)
        d = *w, *w = 0;                     /* (its on's block; queued after it) */
    else
        return 0;
    spread_q[spread_qn].t = (uint8_t)t, spread_q[spread_qn].st = st, spread_q[spread_qn].d1 = d1;
    spread_q[spread_qn].d2 = d2, spread_q[spread_qn++].due = (uint8_t)d;
    if (type == 0x90 && d2)
        *w = (uint8_t)d;
    return 1;
}
static void spread_run(unsigned t)          /* track t's due notes, before its block (track_use(t)) */
{
    unsigned i, j;
    for (i = j = 0; i < spread_qn; i++) {
        if (spread_q[i].t == t && spread_q[i].due == spread_blk) {
            uint8_t st = spread_q[i].st, d1 = spread_q[i].d1;
            if ((st & 0xF0) == 0x90 && spread_q[i].d2 && spread_wait[t][d1 & 127] == spread_blk)
                spread_wait[t][d1 & 127] = 0;
            route_voice(st, d1, spread_q[i].d2);
        } else
            spread_q[j++] = spread_q[i];
    }
    spread_qn = j;
}
static void spread_next(void)               /* after the block's tracks */
{
    spread_n = 0;
    spread_blk = spread_blk == 255 ? 1 : spread_blk + 1;
}
static void spread_drop(void)               /* a load, a stop of everything: none waits */
{
    spread_qn = spread_n = 0;
    memset(spread_wait, 0, sizeof spread_wait);
}

static void route(uint8_t st, uint8_t d1, uint8_t d2)
{
    struct slot *e = &slots[S_ENGINE];
    unsigned type = st & 0xF0;
    if (!mute_passes(type, d1, d2))
        return;
    if (mout() == MOUT_CHAIN && (type == 0x80 || type == 0x90))
        out_send(st, d1, d2);               /* what the voice plays, out too */
    if (mix[X_LOCAL] < 0.5f && (type == 0x80 || type == 0x90))
        return;                             /* local off: the notes only out */
    if (type == 0x90 || type == 0x80) {     /* kept with no engine too: the next one plays them */
        sound_vel[d1 & 127] = type == 0x90 ? d2 : 0;
        trk->gov_park_[(d1 & 127) >> 3] &= (uint8_t)~(1u << (d1 & 7));    /* played again, or let go */
    }
    if (!e->mem || spread_hold(st, d1, d2))
        return;
    route_voice(st, d1, d2);
}

/* An engine that is one voice (MOD_F_ONE_VOICE): MIX's voices means nothing to it */
static int one_voice(const struct slot *e)
{
    return e->mem && e->desc->flags & MOD_F_ONE_VOICE;
}
static int focus_one_voice(void) { return one_voice(&slots[S_ENGINE]); }
/* Track t's voice limit: MIX's (the focused track's live value), one for a one-voice engine */
static unsigned track_lim(unsigned t)
{
    if (one_voice(&tracks[t].slots_[S_ENGINE]))
        return 1;
    return (unsigned)((&tracks[t] == trk ? mix[X_VOICES] : tracks[t].vlim) + 0.5f);
}
/* MIX's voices, or fewer while the governor holds the track down (cost.h) */
static unsigned voice_lim(void)
{
    unsigned lim = track_lim((unsigned)(trk - tracks));
    return trk->gov_cap && trk->gov_cap < lim ? trk->gov_cap : lim;
}
static void route_voice(uint8_t st, uint8_t d1, uint8_t d2)    /* route()'s part for the engine */
{
    struct slot *e = &slots[S_ENGINE];
    unsigned i, type = st & 0xF0;
    if (!e->mem)
        return;
    if (type == 0x80 && d2)                 /* release velocity, just before the note ends */
        expr_note(d1 & 127, MOD_X_RELEASE, d2 / 127.0f);
    if (!(e->desc->flags & MOD_F_MONO) && (type == 0x80 || type == 0x90)) {
        /* a polyphonic engine has its own voices, but no more notes than MIX's voices (fewer
         * under the governor): the oldest gives way (so its cost is known, docs/PERFORM.md) */
        unsigned k, j, lim = voice_lim();
        for (k = j = 0; k < poly_n; k++)    /* the notes still on, but not this one */
            if (sounding[poly_order[k]] && poly_order[k] != (d1 & 127))
                poly_order[j++] = poly_order[k];
        poly_n = j;
        if (type == 0x90 && d2) {
            while (poly_n && poly_n >= (lim < 1 ? 1 : lim > VOICES_MAX ? VOICES_MAX : lim)) {
                IN_SLOT(S_ENGINE, e->desc->note_off(e->mem, poly_order[0]));
                sounding[poly_order[0]] = 0;
                memmove(poly_order, poly_order + 1, --poly_n);
            }
            poly_order[poly_n++] = d1 & 127;
            if (e->desc->voices)  /* and its releases on no more voices */
                IN_SLOT(S_ENGINE, e->desc->voices(e->mem, lim));
            IN_SLOT(S_ENGINE, e->desc->note_on(e->mem, d1, d2));
            prof_ons[trk - tracks]++;
        } else
            IN_SLOT(S_ENGINE, e->desc->note_off(e->mem, d1));
        sounding[d1 & 127] = type == 0x90 && d2;
        if (type == 0x90 && d2)
            ui_activity(ST_VOICE);
    } else if (type == 0x90 && d2) {
        int ended;
        unsigned v = voices_on(&vs, d1, &ended);
        if (ended >= 0)                     /* stolen: its note ends first */
            IN_SLOT(S_ENGINE, e->desc->note_off(vmem[v], ended));
        IN_SLOT(S_ENGINE, e->desc->note_on(vmem[v], d1, d2));
        prof_ons[trk - tracks]++;
        sounding[d1 & 127] = 1;
        ui_activity(ST_VOICE);
    } else if (type == 0x80 || type == 0x90) {
        int v = voices_off(&vs, d1);
        sounding[d1 & 127] = 0;
        if (v >= 0)
            IN_SLOT(S_ENGINE, e->desc->note_off(vmem[v], d1));
    } else if (type == 0xB0) {
        for (i = 0; i < ninst; i++)
            if (e->desc->cc)
                IN_SLOT(S_ENGINE, e->desc->cc(vmem[i], d1, d2));
        for (i = S_FX1; i <= S_FX2; i++)
            if (slots[i].mem && slots[i].desc->cc)
                IN_SLOT(i, slots[i].desc->cc(slots[i].mem, d1, d2));
    }
}

/* The MIDI effects from place p of the chain on (those bypassed passed), then the engine */
static void mfx_from(unsigned p, uint8_t st, uint8_t d1, uint8_t d2)
{
    unsigned l[NMFX], n = mfx_list(trk, l);
    for (; p < n; p++) {
        struct slot *m = &slots[l[p]];
        if (m->desc->midi_in && !(ui.bypass & slot_bypass_bit(l[p]))) {
            IN_SLOT(l[p], m->desc->midi_in(m->mem, st, d1, d2));
            return;
        }
    }
    route(st, d1, d2);
}
/* The MIDI effects, if there are any, then the engine. */
static void mfx_input(uint8_t st, uint8_t d1, uint8_t d2)
{
    if (mout() == MOUT_SOURCE && ((st & 0xF0) == 0x80 || ((st & 0xF0) == 0x90 && (!trk->muted || keys_pass()))))
        out_send(st, d1, d2);               /* the source's (the keys', with none); offs always */
    mfx_from(0, st, d1, d2);
}

/* From the keys and USB: through the MIDI slots there are. */
static void cap_note(unsigned st, unsigned d1, unsigned d2);
static int slot_is_seq(int s);
static void midi_input(uint8_t st, uint8_t d1, uint8_t d2)
{
    struct slot *m = &slots[S_MIDI];
    if ((st & 0xF0) == 0x90 || (st & 0xF0) == 0x80)
        keys_vel[d1 & 127] = (st & 0xF0) == 0x90 ? d2 : 0;
    if ((!m->mem || slot_is_seq(S_MIDI)) && ((st & 0xF0) == 0x90 || (st & 0xF0) == 0x80))
        cap_note(st, d1, d2);               /* what is played is kept (capture: KEEP + REC) */
    if ((st & 0xF0) == 0x90 && d2) {
        unsigned v = (unsigned)(d2 * mix[X_SRC] / 100.0f + 0.5f);
        d2 = v < 1 ? 1 : v > 127 ? 127 : v;
    }
    if (m->mem && m->desc->midi_in && !(ui.bypass >> S_MIDI & 1))
        IN_SLOT(S_MIDI, m->desc->midi_in(m->mem, st, d1, d2));
    else
        mfx_input(st, d1, d2);
}

/* A key's note: into the track, or with local remote out only. */
static void key_in(uint8_t st, uint8_t n, uint8_t v)
{
    if (local_remote())
        out_send(st, n, v);
    else
        midi_input(st, n, v);
}

/* The record seam (msdk/module.h, docs/ux/PLAN.md 2.4). Track t's recorder: its SOURCE's module
 * if it records notes, else its VOICE's if it records audio (the looper, phase 7), and not
 * bypassed: the slot, or -1. */
static int rec_k(unsigned t)
{
    static const uint8_t ks[2] = { S_MIDI, S_ENGINE };
    static const uint32_t fl[2] = { MOD_F_REC_NOTES, MOD_F_REC_AUDIO };
    struct track *q = &tracks[t];
    unsigned by = q == trk ? ui.bypass : q->bypass, j;
    for (j = 0; j < 2; j++) {
        const struct slot *m = &q->slots_[ks[j]];
        if (m->desc && m->mem && m->desc->record && m->desc->flags & fl[j] && !(by & slot_bypass_bit(ks[j])))
            return ks[j];
    }
    return -1;
}
static struct slot *rec_slot(unsigned t)
{
    int k = rec_k(t);
    return k < 0 ? 0 : &tracks[t].slots_[k];
}

/* A verb to track t's recorder, in its track (a crash is that track's): the state after it
 * (MOD_RS_..., MOD_RS_TAKE or'd in); 0 with none. */
static void bk_slot(unsigned t, unsigned k, const char *what);
static unsigned rec_state(unsigned t);
static void slot_set(unsigned s, unsigned i, float v);  /* (modfiles.h) */
/* Track t's seq as its recorder: its rec mode (0 dub, 1 replace), -1 not a seq that records. */
/* REC's replace or dub, every take's over a loop (NO + REC flips it; not saved: a start is dub;
 * the owner, 2026-12-01). The recorder's own `rec mode` follows it (seq's, seq2's). */
static unsigned rec_replace;
static int rmode_idx(unsigned t)            /* track t's notes recorder's `rec mode`, -1 none */
{
    const struct slot *sm = &tracks[t].slots_[S_MIDI];
    unsigned i;
    if (rec_k(t) != S_MIDI || !sm->mem)
        return -1;
    if (!strcmp(sm->desc->name, "seq"))
        return sm->nvalues > SEQ_RMODE ? SEQ_RMODE : -1;
    for (i = 0; i < sm->desc->nparams && i < sm->nvalues; i++)
        if (!strcmp(sm->desc->params[i].name, "rec mode"))
            return (int)i;
    return -1;
}
static int seq_rmode_of(unsigned t)
{
    int i = rmode_idx(t);
    return i < 0 ? -1 : tracks[t].slots_[S_MIDI].value[i] > 0.5f;
}
static void seq_rmode(unsigned t, int on)
{
    unsigned was = (unsigned)(trk - tracks);
    int i = rmode_idx(t);
    if (i < 0 || seq_rmode_of(t) == on)
        return;
    track_use(t);
    slots[S_MIDI].value[i] = (float)on, slot_set(S_MIDI, (unsigned)i, (float)on);
    track_use(was);
}
static unsigned rec_dub_on;                 /* the dub after a first take: BACK's copy is the take's */
static int rec_verb(unsigned t, unsigned verb)
{
    int k = rec_k(t);
    struct slot *m = rec_slot(t);
    unsigned was = (unsigned)(trk - tracks);
    int r = 0;
    if (!m)
        return 0;
    if ((verb == MOD_REC_ARM || verb == MOD_REC_START) && rec_state(t) < MOD_RS_RECORDING)
        seq_rmode(t, rec_dub_on ? 0 : (int)rec_replace), tracks[t].dub_after = 0;   /* REC's mode (a first
                                             * take's dub after it: always a dub) */
    if (verb == MOD_REC_START && rec_state(t) < MOD_RS_RECORDING && k == S_MIDI && !rec_dub_on) {  /* a take: BACK's copy */
        char what[20];                      /* (audio's: the looper keeps its last layer itself) */
        snprintf(what, sizeof what, "T%u's take", t + 1);
        bk_slot(t, S_MIDI, what);
    }
    if (verb == MOD_REC_ARM)                /* (step entry: its copy at its first step) */
        tracks[t].se_copied = 0;
    track_use(t);
    IN_SLOT((unsigned)k, r = m->desc->record(m->mem, verb));
    track_use(was);
    return r;
}

static unsigned rec_state(unsigned t) { return (unsigned)rec_verb(t, MOD_REC_STATE) & 0xFFu; }

/* The record state on the status line, always as what it does now | what REC (or the wait)
 * does next ("T1 REC: replace  REC: the end" read as either: the owner, 2026-12-01). end: 1 a
 * first take ending with its bar, 2 the same with no dub after it. */
static void rec_words(unsigned t, unsigned end)
{
    unsigned st = rec_state(t), n = t + 1;
    int rm = seq_rmode_of(t);
    if (st == MOD_RS_ARMED)
        snprintf(status, sizeof status, tracks[t].rec_due == MOD_REC_START ? "T%u ARMED | at the grid  OK: now"
                 : !ui.running ? "T%u ARMED | PLAY or a key starts" : "T%u ARMED | on the next bar", n);
    else if (st == MOD_RS_RECORDING)
        snprintf(status, sizeof status, end == 2 ? "T%u RECORDING | to bar end, no dub"
                 : end ? "T%u RECORDING | ends with the bar"
                 : rec_k(t) == S_ENGINE ? "T%u RECORDING | REC: dub" : "T%u RECORDING | REC: end at bar", n);
    else if (st == MOD_RS_DUBBING)
        snprintf(status, sizeof status, tracks[t].rec_due == MOD_REC_END ? "T%u DUBBING | ends at grid OK: now"
                 : rm > 0 ? "T%u REPLACING | REC: end" : "T%u DUBBING | REC: end", n);
    else
        snprintf(status, sizeof status, "T%u REC off", n);
}

/* A take on track t starts or ends now (REC, its grid line, OK, PLAY), said on the status line */
static unsigned looper_waits(unsigned t);  /* looper.h */
static const char *looper_label(unsigned i, float v);
static void rec_go(unsigned t, unsigned verb)
{
    unsigned st = (unsigned)rec_verb(t, verb) & 0xFFu;
    tracks[t].rec_due = 0;
    if (verb == MOD_REC_START) {
        if (t == focus_track && ui.no_down && st >= MOD_RS_RECORDING) {
            rec_verb(t, MOD_REC_WIPE);
            rec_wiping = t + 1;
            ui.no_used = 1;                 /* held across the start: release ends the wipe, not call_off */
            snprintf(status, sizeof status, "T%u wipe: what passes", t + 1);
        } else if (st == MOD_RS_ARMED) {    /* (a looper on the bars: its own bar line; or the sound) */
            if (looper_waits(t))
                snprintf(status, sizeof status, "T%u waits for %s  NO: off", t + 1,
                         looper_label(8, (float)looper_waits(t)));
            else
                rec_words(t, 0);
        } else
            rec_words(t, 0);
    } else if (st == MOD_RS_IDLE)
        rec_words(t, 0);
}

/* Track t's source records the keys now (a take) */
static int track_records(unsigned t)
{
    return rec_state(t) >= MOD_RS_RECORDING;
}

/* Which came last, BACK's copy or a looper's layer (the looper keeps its own): each gets the next
 * number, and BACK takes back the later (a layer, then a module swapped: BACK put back the layer,
 * not the swap; the review 2026-11-19) */
static unsigned bk_gen_n, loop_gen[NTRACKS];
#include "steprate.h"                       /* (step lengths: rec_most, phrase_steps) */
static unsigned beat_ticks(void);
/* The most a first take of track t's notes recorder can be, in ticks (seq 64 steps of its step
 * length, seq2 128 16ths), 0 none known; and a parameter of it by name */
static float rec_param(unsigned t, const char *name, float def)
{
    const struct slot *sm = &tracks[t].slots_[S_MIDI];
    unsigned i;
    for (i = 0; sm->mem && i < sm->desc->nparams && i < sm->nvalues; i++)
        if (!strcmp(sm->desc->params[i].name, name))
            return sm->value[i];
    return def;
}
static uint32_t rec_most(unsigned t)
{
    const struct slot *sm = &tracks[t].slots_[S_MIDI];
    if (rec_k(t) != S_MIDI || !sm->mem)
        return 0;
    if (!strcmp(sm->desc->name, "seq"))
        return 64u * step_len((int)(rec_param(t, "step len", STEP_LEN_DEF) + 0.5f));
    if (!strcmp(sm->desc->name, "seq2"))
        return 128u * 6u;
    return 0;
}
/* Each block: a take that ended by itself (a first take at its bar, or at 64 steps) is said.
 * Shuttle owns the status line (PLAN 2.4). */
static void rec_block(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++) {
        unsigned st = rec_state(t);
        if (tracks[t].rec_was >= MOD_RS_RECORDING && st < MOD_RS_RECORDING && rec_k(t) == S_ENGINE)
            loop_gen[t] = ++bk_gen_n;       /* a looper's take or layer ended: BACK's, if latest */
        if (st == MOD_RS_RECORDING && tracks[t].rec_was != MOD_RS_RECORDING)
            tracks[t].take_at = host_time.pos, tracks[t].count_was = 0;
        if (st == MOD_RS_RECORDING && clk.running && !tracks[t].dub_after) {   /* left open: its last bar */
            uint32_t most = rec_most(t), gone = host_time.pos - tracks[t].take_at, beat = beat_ticks();
            uint32_t bar = (host_time.meter ? host_time.meter : 4) * beat;
            if (most && gone < most && most - gone <= bar) {    /* before the most, counted down (the owner) */
                unsigned b = (most - gone + beat - 1) / beat;
                if (b != tracks[t].count_was)
                    tracks[t].count_was = b, snprintf(status, sizeof status, "\2T%u LAST BAR: %u", t + 1, b);
            }
        }
        if (tracks[t].rec_was == MOD_RS_RECORDING && st == MOD_RS_IDLE && rec_k(t) == S_MIDI) {
            unsigned len = (unsigned)(rec_param(t, "length", 0) + 0.5f);
            if (tracks[t].dub_after && clk.running) {   /* one REC ended it: a dub on, like the looper
                                                         * (the user, round 3); BACK takes both back */
                rec_dub_on = 1, rec_go(t, MOD_REC_START), rec_dub_on = 0;
                st = rec_state(t);
                rec_words(t, 0);
                (void)len;
            } else
                snprintf(status, sizeof status, "T%u take: %u steps  BACK: undo", t + 1, len);
            tracks[t].dub_after = 0;
        }
        tracks[t].rec_was = st;
    }
}

/* Nothing on it: no source, no voice, no MIDI effect. */
static int track_empty(unsigned t)
{
    const struct track *q = &tracks[t];
    return !q->slots_[S_MIDI].mem && !q->slots_[S_ENGINE].mem && !q->slots_[S_MFX].mem && !q->slots_[S_MFX2].mem
           && !q->slots_[S_MFX3].mem;
}

static void track_mute(unsigned t, unsigned on);
static unsigned bounce_sources(void);    /* the bounce's sources while armed or running (bounce.h) */
static int solo_t = -1;                     /* the track soloed (a stage button held + OK in the scope), -1 none */
/* the heard mute from the layers and the solo */
static void mute_apply(unsigned t)
{
    track_mute(t, solo_t >= 0 ? t != (unsigned)solo_t : tracks[t].live_mute || tracks[t].scene_mute);
}
/* a stage button's flip, of what is heard: heard, a live mute; silent, both layers off */
static void mute_flip(unsigned t)
{
    struct track *q = &tracks[t];
    if (!q->muted)
        q->live_mute = 1;
    else
        q->live_mute = q->scene_mute = 0;
    mute_apply(t);
}
/* the notes' gate (track t worked on): shut or open (what holds notes, a source or hold, keeps
 * counting; the gate does the rest) */
static void track_gate(unsigned on)
{
    trk->gated = (uint8_t)on;
}

static void track_mute(unsigned t, unsigned on)
{
    if (tracks[t].muted == on)
        return;
    track_use(t);
    trk->muted = on, trk->live_open = 0;
    if (!on || !track_fades())              /* (faded: the gate shuts when the level is down) */
        track_gate(on);
    track_use(focus_track);
}

/* --- aux: a built-in engine that plays AUX IN (docs/PERFORM.md, item 5E) ---
 * Chosen in VOICE's TYPE list like a module (a file entry with no data), it makes a track
 * an effects channel for external audio: a gain and a cheap 3-band tone (one-pole splits at
 * 250 Hz and 3 kHz), then the track's FX A, level, pan and send. With the clock on SYNC IN
 * the left channel is the pulses: aux takes the right, on both sides. */
static const int32_t *aux_in;               /* this block's input (shuttle_block) */
struct aux_state { float g, gl, gm, gh, lo[2], hi[2]; };
static const struct mod_param aux_params[4] = {
    { "gain", "dB", -24, 24, 0, MOD_LIN, 0 }, { "low", "dB", -15, 15, 0, MOD_LIN, 0 },
    { "mid", "dB", -15, 15, 0, MOD_LIN, 0 }, { "high", "dB", -15, 15, 0, MOD_LIN, 0 },
};
static int aux_create(void *mem, const struct mod_host *h)
{
    struct aux_state *a = mem;
    (void)h;
    a->g = a->gl = a->gm = a->gh = 1;
    return 1;
}
static void aux_set(void *mem, unsigned i, float v)
{
    struct aux_state *a = mem;
    float g = powf(10.0f, v / 20.0f);
    if (i == 0) a->g = g; else if (i == 1) a->gl = g; else if (i == 2) a->gm = g; else if (i == 3) a->gh = g;
}
static void aux_note(void *mem, unsigned n, unsigned v) { (void)mem, (void)n, (void)v; }
static void aux_note_off(void *mem, unsigned n) { (void)mem, (void)n; }
static void aux_render(void *mem, float *l, float *r, unsigned n)
{
    struct aux_state *a = mem;
    const float kl = 1 - expf(-6.2831853f * 250 / 48000), kh = 1 - expf(-6.2831853f * 3000 / 48000);
    int mono = clk.source == CLK_SYNC;      /* SYNC IN: the left (the tip) is the pulses, the right
                                             * (the ring) the audio, on both sides (a PO's audio) */
    unsigned i, c;
    for (i = 0; i < n; i++)
        for (c = 0; c < 2; c++) {
            float x = aux_in ? (float)aux_in[2 * i + (mono ? 1 : c)] * (1.0f / 2147483648.0f) : 0, lo, hi;
            a->lo[c] += kl * (x - a->lo[c]), a->hi[c] += kh * (x - a->hi[c]);
            lo = a->lo[c], hi = x - a->hi[c];
            (c ? r : l)[i] = a->g * (a->gl * lo + a->gm * (x - lo - hi) + a->gh * hi);
        }
}
static const struct mod_desc aux_desc = {
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_ENGINE, .name = "aux", .author = "elz_1",
    .licence = "MIT", .state_size = sizeof(struct aux_state), .nparams = 4, .params = aux_params,
    .create = aux_create, .set_param = aux_set, .note_on = aux_note, .note_off = aux_note_off,
    .render = aux_render,
};
static void add_builtins(void)
{
    if (nfiles < MAX_FILES) {
        struct modfile *m = &files[nfiles++];
        memset(m, 0, sizeof *m);
        snprintf(m->title, sizeof m->title, "aux");
        m->kind = MOD_ENGINE, m->abi = MOD_ABI;
        m->info = "AUX IN, through a gain and a 3-band tone: effects for external audio";
    }
    if (nfiles < MAX_FILES) {               /* a bounce's (docs/BOUNCE.md, bounce.h) */
        struct modfile *m = &files[nfiles++];
        memset(m, 0, sizeof *m);
        snprintf(m->title, sizeof m->title, "loop");
        m->kind = MOD_ENGINE, m->abi = MOD_ABI;
        m->info = "a bounce from the pool, in time with the bars";
    }
    if (nfiles < MAX_FILES) {               /* the AUX looper (looper.h) */
        struct modfile *m = &files[nfiles++];
        memset(m, 0, sizeof *m);
        snprintf(m->title, sizeof m->title, "looper");
        m->kind = MOD_ENGINE, m->abi = MOD_ABI;
        m->info = "AUX IN through, and looped: REC records, plays, overdubs";
    }
}

static int stick_was;                    /* a stick was in (stick_watch) */
static void stick_wait(void);
static void stick_up(void);
static int park_make_next(void);
#include "modfiles.h"                    /* the module files: the disk scan, loading a slot, values matched by name */
#include "deck.h"                        /* the two decks: the current one heard, a song loaded behind it */

/* Play on what was held through a reload: the keys into the chain again (new MIDI modules,
 * or everything new: a new source plays its own notes again) or the notes the engine was
 * sounding on a new engine (the old modules before it end them as they would have). */
static void replay(const uint8_t *keys, const uint8_t *notes)
{
    unsigned n;
    for (n = 0; keys && n < 128; n++)
        if (keys[n])
            midi_input(0x90, n, keys[n]);
    for (n = 0; notes && n < 128; n++)
        if (notes[n])
            route(0x90, n, notes[n]);
}

/* MIDI FX slot s's place in the order (NMFX: not in it), and into feed what the stage before it
 * has sounding (none: nothing) */
static unsigned mfx_feed(unsigned s, uint8_t *feed)
{
    unsigned l[NMFX], c = mfx_list(trk, l), at;
    for (at = 0; at < c && l[at] != s; at++)
        ;
    memset(feed, 0, 128);
    if (at == c)
        return NMFX;
    if (at > 0)
        memcpy(feed, trk->emit_[1 + (l[at - 1] - S_MFX)], 128);
    else if (slots[S_MIDI].mem)
        memcpy(feed, trk->emit_[0], 128);
    return at;
}

/* One slot's module changed (TYPE, OK): only it is made again, at the pool's free end, so
 * the rest play on (a full pool: everything afresh). Held notes are kept: a new engine
 * plays the sounding notes again; a new MIDI module gets the held keys again (they leave
 * the old one first), and a new MIDI FX what the stage before it has sounding (hold's chord
 * would end there, and nothing would start it again). A generator's own notes end here: it
 * never comes back to end them. A performance machine: nothing is lost, and nothing hangs. */
static void swap_slot(unsigned s)
{
    uint8_t keys[128], notes[128], feed[128];
    unsigned n, at = 0, mfx = is_mfx(s);
    changes++;
    memcpy(keys, keys_vel, sizeof keys);
    for (n = 0; n < 128; n++)
        notes[n] = sound_vel[n];
    if (mfx)                                /* its place in the order, what feeds it (it goes: the next) */
        at = mfx_feed(s, feed), memset(trk->emit_[1 + (s - S_MFX)], 0, sizeof feed);   /* (its own end below) */
    else if (s == S_MIDI)
        memset(trk->emit_[0], 0, sizeof feed);
    if (slot_kind[s] == MOD_MIDI)
        for (n = 0; n < 128; n++)
            if (keys[n])
                midi_input(0x80, n, 0);
    if (slot_kind[s] == MOD_MIDI) {         /* what it made itself: no key will ever end those */
        for (n = 0; n < 128; n++) {
            if (s == S_MIDI)
                mfx_input(0x80, n, 0);
            else
                route(0x80, n, 0);
        }
    }
    /* A load that fits before the next block is made with the sound going on; one that
     * doesn't (or never measured) fades out first: two blocks (2.7 ms), not a click */
    if (!load_fits(s))
        audio_drain();
    if (s == S_ENGINE)
        memset(sounding, 0, sizeof sounding);
    if (!load_slot(s)) {                    /* the pool is full: all again, from empty */
        load_nmem = 0;                      /* (a parked room, given for this slot only) */
        audio_drain();
        load_all();
        memset(sounding, 0, sizeof sounding), memset(sound_vel, 0, sizeof sound_vel);
        memset(keys_vel, 0, sizeof keys_vel), memset(trk->emit_, 0, sizeof trk->emit_);
        replay(keys, 0);
        return;
    }
    if (s == S_ENGINE)
        replay(0, notes);
    else if (slot_kind[s] == MOD_MIDI)
        replay(keys, 0);
    if (mfx) {                              /* in its place now (a new one): fed from there */
        uint8_t now[128];
        unsigned a = mfx_feed(s, now);
        if (a < NMFX)
            at = a, memcpy(feed, now, sizeof feed);
    }
    for (n = 0; mfx && n < 128; n++)
        if (feed[n])
            mfx_from(at, 0x90, (uint8_t)n, feed[n]);
}

/* A state may keep the module of every slot but a send (T1's and T2's FX B: the set's). */
static int slot_stated(unsigned s) { return !(s == S_FX2 && trk - tracks < 2); }

/* The park (struct track's park_): slot s's live module's memory kept, to be made again in
 * place when a state switches back to it, so a set switching states all night takes nothing
 * new from the pool. Kept, not cleared: swap_slot still ends its notes through it. */
static uint32_t park_clock;
static void slot_park(unsigned s)
{
    struct slot *sl = &slots[s];
    struct park *p = trk->park_[s], *o = p;
    unsigned k, i, n, nb = 0;
    if (!sl->mem || sl->file < 0 || !slot_stated(s))
        return;
    for (k = 0; k < NPARK && p[k].file1 != sl->file + 1; k++)
        ;                                   /* its own place (a song's block for it), */
    if (k < NPARK)
        o = &p[k];
    else
        for (k = 0; k < NPARK; k++) {       /* else a free one, else the oldest (whose memory is */
            if (!p[k].file1) {              /* then the pool's until the song loads again: a */
                o = &p[k];                  /* fifth module in one stage) */
                break;
            }
            if (p[k].used < o->used)
                o = &p[k];
        }
    n = s == S_ENGINE ? ninst : 1;
    o->file1 = (int16_t)(sl->file + 1), o->nmem = (uint8_t)n, o->used = ++park_clock;
    for (i = 0; i < n; i++)
        o->mem[i] = s == S_ENGINE ? vmem[i] : sl->mem;
    if (sl->desc->save && sl->desc->load)   /* its block: a seq's steps come back with it */
        IN_SLOT(s, nb = sl->desc->save(sl->mem, o->blk, sizeof o->blk));
    o->nblk = nb > sizeof o->blk ? 0 : nb;
}

/* A parked room for slot s's module `file`, zeroed and given to the next load_slot (load_mem);
 * its block too, unless the slot has one already (BACK's). 0: none parked. */
static int slot_unpark(unsigned s, int file)
{
    struct park *p = trk->park_[s];
    const struct mod_desc *d;
    const char *err;
    unsigned k, i;
    if (file < 0 || !(d = file_desc(file, &err)))
        return 0;
    for (k = 0; k < NPARK && p[k].file1 != file + 1; k++)
        ;
    if (k == NPARK)
        return 0;
    for (i = 0; i < p[k].nmem; i++)         /* (none: a song's block only, no memory yet) */
        mod_zero(p[k].mem[i], d->state_size), load_mem[i] = p[k].mem[i];
    load_nmem = p[k].nmem;
    if (!slots[s].nblk)
        memcpy(slots[s].blk, p[k].blk, p[k].nblk), slots[s].nblk = p[k].nblk;
    p[k].file1 = 0;
    return 1;
}

/* Slot s to module `to`, as swap_slot, the live module parked first (under its own file: set
 * the slot's file only here) and a parked room taken. */
static void slot_change(unsigned s, int to)
{
    slot_park(s);
    slots[s].file = to;
    slot_unpark(s, to);
    swap_slot(s);
    load_nmem = 0;
}

static void set_tempo(float bpm);
/* A parked room for slot s's module `file` on track q (memory made, not a song's block only). */
static int park_has(const struct track *q, unsigned s, int file)
{
    unsigned k;
    for (k = 0; k < NPARK; k++)
        if (q->park_[s][k].file1 == file + 1 && q->park_[s][k].nmem)
            return 1;
    return 0;
}

/* The rooms of one module a state holds that is neither live nor parked yet, made and parked
 * (not zeroed: a switch zeroes them): at a song's load, and behind for a cued one, so a launch
 * later takes nothing from the pool. 1: one made; 0: none left, or no room (a switch to it then
 * says so). */
static int park_make_next(void)
{
    unsigned t, j, s, k, i, n, w = (unsigned)(trk - tracks);
    for (t = 0; t < NTRACKS; t++)
        for (s = 0; s < NSLOTS; s++)
            for (j = 0; j < NSCENES; j++) {
                struct track *q = &tracks[t];
                const struct scene_set *c = &q->scenes_[j];
                struct park *pk = 0;
                const struct mod_desc *d;
                const char *err;
                int f = c->file[s];
                if (!c->used || !(c->has_file >> s & 1) || f < 0 || f == q->slots_[s].file
                        || (s == S_FX2 && t < 2) || park_has(q, s, f) || !(d = file_desc(f, &err)))
                    continue;
                for (k = 0; k < NPARK && !pk; k++)      /* its song block's place, or a free one */
                    if (q->park_[s][k].file1 == f + 1)
                        pk = &q->park_[s][k];
                for (k = 0; k < NPARK && !pk; k++)
                    if (!q->park_[s][k].file1)
                        pk = &q->park_[s][k];
                if (!pk)
                    continue;                           /* (a fifth module: made at its switch) */
                track_use(t);
                n = s == S_ENGINE && (d->flags & MOD_F_MONO) ? (unsigned)(mix[X_VOICES] + 0.5f) : 1;
                track_use(w);
                if (n < 1 || n > VOICES_MAX)
                    n = 1;
                if (mod_pool_free() < (d->state_size + 64) * n)
                    return 0;
                for (i = 0; i < n; i++)
                    if (!(pk->mem[i] = mod_room(d)))
                        return 0;
                if (pk->file1 != f + 1)
                    pk->nblk = 0;
                pk->file1 = (int16_t)(f + 1), pk->nmem = (uint8_t)n, pk->used = 0;
                return 1;
            }
    return 0;
}

/* Slot s to module `file` with these values (a state's, or a glide's start): the notes go
 * across; mname: a module the disk hasn't, kept by name as a song's (or 0). */
static void slot_to(unsigned s, int file, const float *v, unsigned nv, const char *mname)
{
    struct slot *sl = &slots[s];
    unsigned i;
    const struct mod_desc *d;
    const char *err;
    if (file >= 0 && !park_has(trk, s, file) && (d = file_desc(file, &err))
            && mod_pool_free() < (d->state_size + 64) * (s == S_ENGINE && (d->flags & MOD_F_MONO)
                                                          ? (unsigned)(mix[X_VOICES] + 0.5f) : 1u)) {
        snprintf(status, sizeof status, "T%u: no module room for %s", (unsigned)(trk - tracks) + 1, files[file].title);
        return;                             /* the live one plays on: never a reload mid-set */
    }
    sl->nvalues = nv;
    for (i = 0; i < nv; i++)
        sl->value[i] = v[i];
    sl->nblk = 0, sl->nfname = 0, sl->missing[0] = 0, sl->param_page = 0;
    if (is_mfx(s) && file >= 0 && !sl->mem)
        mfx_append(trk, s);                 /* (after the others, as `+ add`) */
    slot_change(s, file);
    if (file < 0 && mname && mname[0])
        memcpy(sl->missing, mname, sizeof sl->missing);
    if (slot_kind[s] == MOD_MIDI)
        set_tempo(mix[X_TEMPO]);
}
/* A state's module for slot s, if it isn't the live one (a recall). */
static int state_differs(const struct scene_set *c, unsigned s)
{
    return (c->has_file >> s & 1) && slot_stated(s) && (c->file[s] != slots[s].file
            || (c->file[s] < 0 && strcmp(c->mname[s], slots[s].missing)));
}
static void state_switch(unsigned s, const struct scene_set *c)
{
    slot_to(s, c->file[s], c->v[s], c->nv[s], c->mname[s]);
}

/* As load_all, keeping the held keys (a patch, the voices count, new module files): they
 * go into the new chain again. */
static void reload_all(void)
{
    static uint8_t keys[NTRACKS][128];      /* every track's held keys, played again */
    unsigned t;
    for (t = 0; t < NTRACKS; t++)
        memcpy(keys[t], tracks[t].keys_vel_, sizeof keys[t]);
    load_all();
    for (t = 0; t < NTRACKS; t++) {
        track_use(t);
        memset(sounding, 0, sizeof sounding), memset(sound_vel, 0, sizeof sound_vel);
        memset(keys_vel, 0, sizeof keys_vel), memset(trk->emit_, 0, sizeof trk->emit_);
        replay(keys[t], 0);
    }
    track_use(focus_track);
}

#include "cfgnum.h"                      /* numbers in songs, without the C library (50 us a %g on the unit) */
#include "songs.h"                       /* songs as text: writing them, RECOVER.CFG, the set list, Shuttle's settings */
/* the set's usb: auto on or off (X_USB). On: the device goes to ID mode, where a computer's 5 V
 * shows, and the port turns host when none does (usbhost_auto). Off: the device, forced, as
 * before; from the host role at once. A role change resets only the controller (no stall). */
static void usb_auto_set(int on)
{
#ifdef APP_USB_DUAL
    usb_dev_mode = on ? 0u : 2u;
    usbhost_auto(on);                       /* off while the host: the device again, now */
    if (!usbh_host_role)
        usbh_set_mode(usb_dev_mode);
#else
    (void)on;
#endif
}

static int shuttle_disk(int unit)
{
    if (unit) {
        if (!msc_take()) {
            mix[X_DISK] = 0;
            host_log("disk: eject it on the computer first");
            return 0;
        }
        mix[X_DISK] = 1;
        settings_save();
        snprintf(status, sizeof status, "disk: the unit's (KEEP any time)");
    } else {
        mix[X_DISK] = 0;
        if (msc.unit)
            settings_save();
        if (idx_dirty)                      /* the song index as Shuttle knows it, before the */
            idx_save();                     /* computer reads it (patch_scan reads it back) */
        msc_give();
        snprintf(status, sizeof status, "disk: the computer's");
    }
    return 1;
}

/* DISK from the computer (reload.h): taken at once if it can be, the file written from the
 * loop (shuttle_block), not inside the USB handling */
static int disk_req = -1;
static int shuttle_disk_sysex(int unit)
{
    if (unit && !msc_take())
        return 0;
    disk_req = unit;
    return 1;
}

/* BACK's copy (PLAN 2.5, D3; below, at bk_back): what the last destructive act replaced. */
enum { BK_NONE, BK_SLOT, BK_STATE, BK_SCENE, BK_SONG, BK_DROP, BK_TRASH, BK_CUT, BK_LEVELS, BK_SAVE };
static int deck_cue_cut(void), deck_cue(int setup);   /* (build.h) */
static struct {
    unsigned kind, t, k;                    /* track t's slot k, or state k; scene k */
    unsigned fwd;                           /* BACK was the last: the copy is what the act made */
    unsigned swap;                          /* BK_SLOT from a module chosen: the words name the module */
    unsigned fresh;                         /* taken just now: the cost line says BACK too */
    char what[20];                          /* the act, as the status line names it */
    struct slot sl;                         /* BK_SLOT: the slot as it was */
    uint8_t snv[NSCENES];                   /* ... and its states' values kept for it */
    struct lanes lanes[NSCENES + 1];        /* ... and the track's knob moves, its states' then its own */
    struct scene_set st;                    /* BK_STATE */
    unsigned set_used;                      /* BK_SCENE: the scene, and the mutes its store moved */
    uint8_t set_state[NTRACKS], set_mute[NTRACKS], live[NTRACKS], smute[NTRACKS];
    float set_mix[NTRACKS][4];              /* (and its mix) */
    unsigned set_has_mix;
    unsigned st_mask;                       /* ... and the states its store made or overwrote: */
    uint8_t st_k[NTRACKS], st_on[NTRACKS], st_chg[NTRACKS];     /* which, the track's then, changed */
    struct scene_set sts[NTRACKS];          /* each as it was */
    unsigned gen;                           /* when it was taken (bk_gen_n) */
    unsigned drop_mask, drop_at;            /* BK_DROP: the tracks whose tweaks a launch dropped, when */
    uint8_t drop_from[NTRACKS], drop_chg[NTRACKS];  /* the state each left; changed then */
    struct scene_set drop[NTRACKS];         /* what each played */
    float lv[NTRACKS];                      /* BK_LEVELS: the levels before a push past 100 */
} bk;
static char *bk_text;                       /* BK_SONG: the song as it was, as text (a block: texts.h) */
static unsigned bk_n, bk_dirty, bk_song;
static void bk_text_set(char *t, unsigned n) { text_free(bk_text), bk_text = t, bk_n = n; }
static void bk_drop(void);
static unsigned bk_uns;                     /* BK_SONG: going back to this song as saved drops its .UNS */
static int bk_saved_of(unsigned n);
static void bk_drop_take(unsigned t);
static void bk_note(void);

/* BACK of a save (the owner, 2026-12-01): the file a save replaced, as text in bk_text, so BACK
 * right after puts it back and the work stays, unsaved. Kept in RAM, not as a file beside the song:
 * BACK reaches only the last act anyway. Playing, the save's file waits for the stop: the old one is
 * read then (bk_text 0 until), and a BACK before it calls the save off. */
static char *disk_text(const char *path, unsigned *n)
{
    FIL f;
    UINT got = 0;
    char *t = 0;
    *n = 0;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return 0;
    if (f_size(&f) <= CFG_MAX && (t = text_alloc((uint32_t)f_size(&f) + 1)) != 0) {
        if (f_read(&f, t, (UINT)f_size(&f), &got) != FR_OK || got != f_size(&f))
            text_free(t), t = 0;
        else
            t[got] = 0, *n = got;
    }
    f_close(&f);
    return t;
}
static void bk_save_take(unsigned n)        /* song n is being saved over its file */
{
    bk_drop();
    bk.kind = BK_SAVE, bk.k = n;
    bk_text_set(0, 0);
    snprintf(bk.what, sizeof bk.what, "save of %s", song_short(n));
}
static void bk_save_old(unsigned n)         /* just before song n's file is written: the old kept */
{
    char p[PATH_LEN];
    if (bk.kind != BK_SAVE || bk.k != n || bk.fwd || bk_text)
        return;
    patch_path(p, n);
    bk_text = disk_text(p, &bk_n);
    if (!bk_text)                           /* (none, or no room: nothing BACK can give) */
        bk_drop();
}

/* Save the setup as patch n (and SHUTTLE.CFG). */
static unsigned cue_song;                   /* the song whose file cue_text holds */
static void cue_stop(void);
/* KEEP while playing: the file waits for the stop (its writes stall the flash, and the audio
 * was silenced for them: the music froze, the user 2026-11-21). The song goes at once into
 * RECOVER.CFG's record, written while it plays, so a power cut meanwhile keeps it. */
static char *keep_text;                     /* the song file's text, as KEEP found it (a block: texts.h) */
static unsigned keep_n, keep_song, keep_cap;    /* its length; the song + 1 (0: nothing waits); its room */
static void keep_drop(void) { text_free(keep_text), keep_text = 0, keep_cap = 0; }
static unsigned keep_quiet;                 /* blocks stopped since */
static unsigned keep_take, keep_line, keep_lines;   /* the song + 1 being taken; its next line; of */
#define KEEP_QUIET      190                 /* stopped and silent this long (0.25 s), */
#define KEEP_STOPPED    1500                /* or stopped this long (2 s: a drone never is) */

/* Songs' texts that wait for the stop too (the review 2026-11-27): a KEEP's file when another KEEP,
 * after a cut, needs keep_text (A4: the first was lost); a song's unsaved work when it is cut away
 * from (A1: its deck may be reused, a list's next built there), written as its .UNS. */
static unsigned loops_wait;                 /* (loopdisk.h: KEEP's takes, at the stop) */
static int loops_save(void);
#define WAIT_MAX        8
enum { WAIT_KEEP = 1, WAIT_UNS };
static struct { unsigned song, len, kind; char *text; } waits[WAIT_MAX];   /* each text a block (texts.h) */
static unsigned nwaits;
static void wait_drop(unsigned n, unsigned kind)    /* (kind 0: both) */
{
    unsigned i;
    for (i = 0; i < nwaits; i++)
        if (waits[i].song == n && (!kind || waits[i].kind == kind))
            waits[i].song = 0, text_free(waits[i].text), waits[i].text = 0;
}
static int wait_add(unsigned n, unsigned kind, char *t, unsigned len)   /* t: its block, now the wait's */
{
    unsigned i;
    wait_drop(n, kind == WAIT_KEEP ? 0 : kind);     /* (a KEEP is newer than its unsaved work) */
    for (i = 0; i < WAIT_MAX && waits[i].song; i++)
        ;
    if (i == WAIT_MAX) {
        text_free(t);
        return 0;
    }
    waits[i].song = n, waits[i].text = t, waits[i].len = len, waits[i].kind = kind;
    if (i >= nwaits)
        nwaits = i + 1;
    return 1;
}
static int wait_put(unsigned n, unsigned kind, const char *t, unsigned len)
{
    char *c = text_alloc(len + 1);
    if (!c)
        return 0;
    memcpy(c, t, len), c[len] = 0;
    return wait_add(n, kind, c, len);
}
/* The song playing's unsaved work, as it is cut away from (in the cut's stall: whole). */
static int wait_unsaved(unsigned n)
{
    unsigned total = 0, size, len;
    char *t = text_for_writing(&size);
    len = t ? cfg_text(t, size, 0, 0, ~0u, &total, 1) : 0;
    return text_fit(t, size, len) && wait_add(n, WAIT_UNS, t, len);
}
static int wait_has(unsigned n, unsigned kind)
{
    unsigned i;
    for (i = 0; i < nwaits; i++)
        if (waits[i].song == n && waits[i].kind == kind)
            return 1;
    return 0;
}
static unsigned uns_gone;                   /* a song whose .UNS BACK dropped: deleted when the disk may be written */
static void uns_gone_flush(void)
{
    char p[PATH_LEN];
    if (!uns_gone || ui.running || msc.mounted || disk_busy)
        return;
    uns_path(p, uns_gone), f_unlink(p);
    uns_gone = 0;
}
static void waits_flush(void)               /* stopped: each written */
{
    uns_gone_flush();
    char p[PATH_LEN];
    unsigned i, bad = 0;
    if (!nwaits || msc.mounted || disk_busy)
        return;
    home_dirs();
    for (i = 0; i < nwaits; i++) {
        unsigned n = waits[i].song;
        if (!n)
            continue;
        if (waits[i].kind == WAIT_KEEP)
            patch_path(p, n);
        else
            uns_path(p, n);
        if (!cfg_write_text(p, waits[i].text, waits[i].len))
            bad = n;
        else if (waits[i].kind == WAIT_KEEP && !wait_has(n, WAIT_UNS))  /* (one there is newer) */
            uns_path(p, n), f_unlink(p);
    }
    for (i = 0; i < nwaits; i++)
        text_free(waits[i].text);
    nwaits = 0;
    memset(waits, 0, sizeof waits);
    if (bad)
        snprintf(status, sizeof status, "SAVE FAILED: %s not written", song_short(bad));
}

static void keep_all(void);
static void sl_note(unsigned n)             /* song n is about to take song_name: renamed, its lists */
{                                           /* are written again (stopped: lists_flush) */
    const char *old = n < SONG_MAX ? song_names[n] : "";
    if (old[0] && !name_same(old, song_name))
        lists_touch(n);
}
static void keep_flush(void)
{
    char path[PATH_LEN];
    unsigned n, newer;
    int k;
    keep_all();
    if (loops_wait && !msc.mounted && !disk_busy && loops_save() < 0)   /* KEEP's takes, played meanwhile */
        snprintf(status, sizeof status, "LOOPS NOT SAVED: no stick or room");
    n = keep_song - 1;
    newer = keep_song && wait_has(n, WAIT_UNS);     /* changed after this KEEP, then cut away from */
    waits_flush();                          /* (older than KEEP's own text: first) */
    if (!keep_song || msc.mounted || disk_busy)
        return;
    keep_song = 0, keep_quiet = 0;
    home_dirs();
    bk_save_old(n);                         /* (BACK of this save: the file it replaces) */
    patch_path(path, n);
    k = cfg_write_text(path, keep_text, keep_n);
    keep_drop();
    if (!k) {
        snprintf(status, sizeof status, "SAVE FAILED: %s not written", song_short(n));
        return;
    }
    if (!newer)
        uns_path(path, n), f_unlink(path);  /* (kept: its unsaved work is this) */
    cfg_write(CFG_PATH, 1);
    msc.attention = 1;
    if (!song_dirty)                        /* (changed since: that is still unsaved work) */
        recover_clear();
}

/* KEEP's text, a line a call where a block has room (a whole song at once was 8 late blocks
 * on the user's 10 KB one); whole, it is the record's too, with its "P n" after the M line. */
/* What a KEEP while playing stamped at once, for keep_step to put back if the text then finds no
 * room: never a song in the lists without its file, nor marked saved (the review, 2026-11-28). */
static struct {
    unsigned n, on, patch, shown, dirty, kept, bk_dirty;
    uint32_t sv, ld;
    char name[NAME_LEN];
} keep_undo;
static void keep_undo_now(void)
{
    unsigned n = keep_undo.n;
    if (n < SONG_MAX) {
        song_on[n] = (uint8_t)keep_undo.on, song_sv[n] = keep_undo.sv, song_ld[n] = keep_undo.ld;
        snprintf(song_names[n], NAME_LEN, "%s", keep_undo.name);
        idx_touch(n);
    }
    patch = keep_undo.patch, patch_shown = keep_undo.shown;
    song_dirty = 1, recover_kept = keep_undo.kept;      /* (unsaved: a load asks again) */
    if (bk.kind == BK_SONG)
        bk_dirty = keep_undo.bk_dirty;
}
static void keep_step(void)
{
    unsigned k, total = 0;
    if (!keep_take)
        return;
    k = cfg_text(keep_text + (keep_n < keep_cap ? keep_n : keep_cap), keep_n < keep_cap ? keep_cap - keep_n : 0, 0, keep_line,
                 1, &total, 1);
    keep_n += k, keep_line++, keep_lines = total;
    if (keep_n >= keep_cap) {               /* longer than the room there was */
        snprintf(status, sizeof status, "SAVE FAILED: no room for %s", song_short(keep_take - 1));
        keep_take = 0, keep_drop();
        keep_undo_now();
        return;
    }
    if (keep_line < keep_lines)
        return;
    text_trim(keep_text, keep_n + 1);
    keep_song = keep_take, keep_take = 0, keep_quiet = 0;
    {                                       /* the record: the same text, the song's id in it */
        const char *m = strstr(keep_text, "\nM");
        const char *e = m ? strchr(m + 1, '\n') : 0;
        unsigned at = e ? (unsigned)(e + 1 - keep_text) : keep_n;
        char id[16];
        int p = snprintf(id, sizeof id, "I %08X\n", (unsigned)(keep_song - 1 < SONG_MAX ? song_id[keep_song - 1] : 0));
        if (rec_room(keep_n + (unsigned)p + 1)) {
            memcpy(rec_text, keep_text, at);
            memcpy(rec_text + at, id, (unsigned)p);
            memcpy(rec_text + at + p, keep_text + at, keep_n - at);
            rec_n = at + (unsigned)p + keep_n - at;
            if (rec_queue(rec_text, rec_n))
                rec_n = 0, rec_done();      /* (too big: the plain way at the stop, after the file) */
        }
    }
}
static void keep_all(void)                  /* (a load or leaving: the rest of it now) */
{
    while (keep_take)
        keep_step();
}

static void cfg_save(unsigned n)
{
    char path[PATH_LEN];
    unsigned had_on = 0;
    uint32_t had_sv = 0, had_ld = 0;
    if (n && n < SONG_MAX && (song_tr[n] || song_gone[n])) {
        unsigned f = slot_free();           /* never into a thrown song: a new one (the user, 2026-11-27: */
        if (f)                              /* "when I keep, it doesn't save somewhere unexpected") */
            n = f;
    }
    cue_song = 0, cue_stop();               /* a cued file may be the one written */
    if (msc.mounted) {                      /* the computer caches the FAT: eject it first */
        host_log("SAVE: eject the USB disk first (or MIX disk: unit)");
        return;
    }
    if (n < SONG_MAX) {                     /* saved: stamped (the index: songs.h) */
        char p[PATH_LEN];
        patch_path(p, n);                   /* (a new song takes its id) */
        had_on = song_on[n], had_sv = song_sv[n], had_ld = song_ld[n];
        song_on[n] = 1, song_sv[n] = song_ld[n] = song_tick();
        idx_touch(n);
    }
#define SAVE_UNDONE()   do { if (n < SONG_MAX) song_on[n] = (uint8_t)had_on, song_sv[n] = had_sv, song_ld[n] = had_ld; } while (0)
    if (ui.running) {                       /* playing: the file at the stop, the record now (a stick's
                                             * Shuttle too: any write stops the sound; the review A5) */
        keep_all();                         /* another song's KEEP still waiting (a cut since): */
        if (keep_song && keep_song != n + 1 && !wait_put(keep_song - 1, WAIT_KEEP, keep_text, keep_n)) {
            snprintf(status, sizeof status, "SAVE: stop first (%s waits)", song_short(keep_song - 1));
            SAVE_UNDONE();
            return;                         /* (no room: never lose the first) */
        }
        {                                   /* the new text's room first: no room, the KEEP before stays */
            unsigned cap;
            char *t = text_for_writing(&cap);
            if (!t) {
                snprintf(status, sizeof status, "SAVE: no room for the song's text");
                SAVE_UNDONE();
                return;
            }
            wait_drop(n, 0);
            keep_drop();
            keep_text = t, keep_cap = cap;
        }
        keep_take = n + 1, keep_song = 0, keep_line = keep_n = 0;   /* (keep_step: a line a block) */
        keep_undo.n = n, keep_undo.on = had_on, keep_undo.sv = had_sv, keep_undo.ld = had_ld;
        keep_undo.patch = patch, keep_undo.shown = patch_shown, keep_undo.dirty = song_dirty;
        keep_undo.kept = recover_kept, keep_undo.bk_dirty = bk_dirty;
        snprintf(keep_undo.name, NAME_LEN, "%s", n < SONG_MAX ? song_names[n] : "");
        patch = patch_shown = n;
        sl_note(n);
        snprintf(song_names[n < SONG_MAX ? n : 0], NAME_LEN, "%s", song_name);
        name_base_take();                   /* (the knobs from the name as saved, by the id) */
        snprintf(status, sizeof status, "saved %s", song_called(n));
        song_dirty = recover_kept = 0;
        if (bk.kind == BK_SONG)
            bk_dirty = 1;
        if (had_on)                         /* over a file: BACK can give it back (read at the stop) */
            bk_save_take(n), bk_note();
        return;
    }
    keep_song = keep_take = 0;              /* (this write is newer than one waiting) */
    wait_drop(n, 0);
    home_dirs();
    if (had_on)                             /* over a file: the old one kept for BACK */
        bk_save_take(n), bk_save_old(n);
    uns_path(path, n), f_unlink(path);      /* (its unsaved work: this, now kept) */
    patch_path(path, n);
    if (!cfg_write(path, 0)) {              /* the song stays the one it was: nothing moved */
        snprintf(status, sizeof status, "SAVE FAILED: %s not written", song_short(n));
        SAVE_UNDONE();                      /* (not a song in the lists: it has no file) */
        return;
    }
    patch = patch_shown = n;
    sl_note(n);
    snprintf(song_names[n < SONG_MAX ? n : 0], NAME_LEN, "%s", song_name);
    name_base_take();
    snprintf(status, sizeof status, "saved %s", song_called(n));
    if (!cfg_write(CFG_PATH, 1))
        snprintf(status, sizeof status, "saved %s, not SHUTTLE.CFG", song_short(n));
    msc.attention = 1;                      /* the computer's cache of the disk is old now */
    song_dirty = recover_kept = 0;
    if (bk.kind == BK_SONG)                 /* the song as it was differs from this file, maybe */
        bk_dirty = 1;
    if (bk.kind == BK_SAVE && bk.k == n)
        bk_note();
    recover_clear();
#undef SAVE_UNDONE
}

/* A name for a song that has none: two words of names.h, from seed (the user, 2026-11-16: a name
 * is assigned and the save just happens; renamed on SONG, phase 5). */
static void name_pick(char *out, size_t n)
{
    unsigned a, b;                          /* the knobs' first free pair (as they offer it) */
    for (a = 0; a < NAME_SHOWN * NAME_SHOWN; a++) {
        b = (a % NAME_SHOWN + a / NAME_SHOWN) % NAME_SHOWN;
        snprintf(out, n, "%s %s", name_offered(0, a / NAME_SHOWN), name_offered(1, b));
        if (!name_taken(out))
            return;
    }
}

/* The slots' modules and values, MIX and the bypasses from a file. 1 if it was there.
 * No path: nothing, every track empty, for a new set. */
static const char *cfg_from;                /* a snapshot to load in place of a file */
static unsigned cfg_from_n;
static int cfg_track = -1;                  /* >= 0: only that track's lines, the rest stays */

#include "songload.h"                    /* reading a song (cfg_load) */

/* A MIDI module's "tempo" parameter, -1 if it has none: Shuttle's tempo goes there. Looked
 * for once a module: a state's recall asked it for each of seq's 136 values, 136 names compared
 * each time, 4.1 ms with the audio waiting: a dropout at every state change (2026-11-06). */
static int slot_tempo(unsigned s)
{
    struct slot *sl = &slots[s];
    unsigned i;
    if (!sl->mem)
        return -1;
    if (sl->tempo_of == sl->desc && sl->tempo_n == sl->nvalues + 1 && sl->tempo_file == sl->file)
        return sl->tempo_i;
    sl->tempo_of = sl->desc, sl->tempo_n = sl->nvalues + 1, sl->tempo_file = sl->file, sl->tempo_i = -1;
    for (i = 0; i < sl->nvalues; i++)
        if (!strcmp(sl->desc->params[i].name, "tempo")) {
            sl->tempo_i = (int)i;
            break;
        }
    return sl->tempo_i;
}

static void set_tempo(float bpm)
{
    static const unsigned midi_slots[1 + NMFX] = { S_MIDI, S_MFX, S_MFX2, S_MFX3 };
    unsigned k;
    ui_set_bpm(bpm);
    mix[X_TEMPO] = bpm;
    if (clk.source == CLK_INT)
        clock_set_bpm(bpm);
    for (k = 0; k < 1 + NMFX; k++) {
        unsigned s = midi_slots[k];
        int i = slot_tempo(s);
        if (i >= 0) {
            const struct mod_param *p = &slots[s].desc->params[i];
            float v = bpm < p->min ? p->min : bpm > p->max ? p->max : bpm;
            slots[s].value[i] = v;
            slot_set(s, i, v);
        }
    }
}

static void scene_store(unsigned j)
{
    scene_take(&scenes[j]);
    if (j == scene)
        trk->changed = 0;                   /* kept: what plays is the state */
}

/* What the track in hand plays, as a state (a copy: BACK's, or a state's). */
static void scene_take(struct scene_set *c)
{
    unsigned s, i;
    c->used = 1;
    c->bypass = ui.bypass & STATE_BYPASS;
    for (i = 0; i < NSCENE_MIX; i++)
        c->mix[i] = mix[scene_mix[i]];
    c->has_file = 0;
    for (s = 0; s < NSLOTS; s++) {
        if (slot_stated(s)) {
            c->has_file |= (uint8_t)(1u << s), c->file[s] = (int16_t)slots[s].file;
            memcpy(c->mname[s], slots[s].file < 0 ? slots[s].missing : "", slots[s].file < 0 ? sizeof c->mname[s] : 1);
        }
        c->nv[s] = slots[s].mem ? (uint8_t)slots[s].nvalues : 0;
        for (i = 0; i < c->nv[s]; i++)
            c->v[s][i] = slots[s].value[i];
    }
    c->lanes = trk->lanes_;
}

/* a scene's value i of slot s: one it doesn't have (written short, or older) the default */
static float scene_val(const struct scene_set *c, unsigned s, unsigned i)
{
    return i < c->nv[s] ? c->v[s][i] : slots[s].desc->params[i].def;
}

static unsigned recall_sets;                /* the values the last recall set (prof.h) */
static void scene_recall_from(const struct scene_set *c);
static void scene_recall(unsigned j) { scene_recall_from(&scenes[j]); }
static void scene_recall_from(const struct scene_set *c)
{
    unsigned s, i;
    changes++, recall_sets = 0;
    for (s = 0; s < NSLOTS; s++)            /* its modules first, then the values */
        if (state_differs(c, s))
            state_switch(s, c);
    for (s = 0; s < NSLOTS; s++)
        if (slots[s].mem && c->nv[s] && c->nv[s] <= slots[s].nvalues)     /* (fewer: the rest at */
            for (i = 0; i < slots[s].nvalues; i++) {                        /* their defaults) */
                float v = scene_val(c, s, i);
                /* The value first: most are unchanged, and the parameter's flags are in the
                 * module's table in DDR, a cache miss each (seq's 202: 0.15 ms of a block in
                 * the grid's tick on the unit, a late block with a downbeat, 2026-11-16) */
                if (slots[s].value[i] == v)
                    continue;
                if (slot_kind[s] == MOD_MIDI && (int)i == slot_tempo(s))
                    continue;               /* a MIDI module's tempo is the set's */
                if (pflags(slots[s].desc, i) & MOD_P_NO_STATE)
                    continue;               /* set once: scenes leave it */
                slots[s].value[i] = v, recall_sets++;
                slot_set(s, i, v);
            }
    for (i = 0; i < NSCENE_MIX; i++)
        if (!SCENE_SET_WIDE(scene_mix[i]))
            mix[scene_mix[i]] = c->mix[i];
    ui.bypass = (ui.bypass & ~STATE_BYPASS) | (c->bypass & STATE_BYPASS);
    trk->lanes_ = c->lanes, lanes_rt_clear(trk);
    trk->changed = 0;                       /* after slot_set: a module's clamp during recall isn't a tweak */
}

/* A glide to scene j (MIX glide): from the values now, a step each block (morph_step);
 * continuous parameters move (exponential ones by ratio), stepped ones switch halfway, the
 * bypasses at once. Turning a knob, SAVE or a patch finishes it first. */
static unsigned beat_ticks(void);
static uint32_t glide_frames(void)          /* MIX glide, at the tempo now (0: none) */
{
    unsigned g = (unsigned)(mix[X_GLIDE] + 0.5f), beat = beat_ticks(), meter = host_time.meter ? host_time.meter : 4;
    unsigned ticks = !g ? 0 : g == 1 ? beat : g == 2 ? beat * meter / 2 : (beat * meter) << (g - 3);
    return (uint32_t)((float)ticks * host_time.tick_len);
}

static void morph_begin(unsigned j)
{
    unsigned s, i;
    for (s = 0; s < NSLOTS; s++)
        memcpy(morph.from[s], slots[s].value, sizeof morph.from[s]),
        morph.from_file[s] = (int16_t)slots[s].file, morph.from_nv[s] = (uint8_t)slots[s].nvalues;
    for (i = 0; i < NSCENE_MIX; i++)
        morph.from_mix[i] = mix[scene_mix[i]];
    ui.bypass = (ui.bypass & ~STATE_BYPASS) | (scenes[j].bypass & STATE_BYPASS);
    morph.to = j, morph.at = 0, morph.len = glide_frames();
    morph.on = 1;
    trk->changed = 0;                       /* heading for the state as kept */
}

static void morph_apply(float f)
{
    const struct scene_set *c = &scenes[morph.to];
    unsigned s, i;
    changes++;
    for (s = 0; s < NSLOTS; s++) {
        int ti;
        if ((c->has_file >> s & 1) && slot_stated(s) && c->file[s] != morph.from_file[s]) {
            if (f >= 0.5f && state_differs(c, s))   /* another module: it switches at the half, */
                state_switch(s, c);                 /* and back below it (a hand morph); no values */
            else if (f < 0.5f && slots[s].file != morph.from_file[s])   /* move between two */
                slot_to(s, morph.from_file[s], morph.from[s], morph.from_nv[s], 0);
            continue;
        }
        ti = slot_kind[s] == MOD_MIDI ? slot_tempo(s) : -1;
        if (!slots[s].mem || !c->nv[s] || c->nv[s] > slots[s].nvalues)
            continue;
        for (i = 0; i < slots[s].nvalues; i++) {
            const struct mod_param *q;
            float a = morph.from[s][i], b = scene_val(c, s, i), v;
            unsigned fl;
            if (a == b && slots[s].value[i] == b)
                continue;                   /* not moving: before the parameter's table (DDR, a
                                             * cache miss each; seq has 202), every block of a glide */
            q = &slots[s].desc->params[i], fl = pflags(slots[s].desc, i);
            int step = q->curve == MOD_INT || (fl & MOD_P_NO_GLIDE);
            if ((int)i == ti || (fl & MOD_P_NO_STATE))      /* a MIDI module's tempo: Shuttle's, below */
                continue;
            if (f >= 1.0f || (step && f >= 0.5f))
                v = b;
            else if (step)
                v = a;
            else if (q->curve == MOD_EXP && a > 0 && b > 0) {
                float c = time_offset(q);
                v = (a + c) * powf((b + c) / (a + c), f) - c;
            }
            else
                v = a + f * (b - a);
            if (v != slots[s].value[i]) {
                slots[s].value[i] = v;
                slot_set(s, i, v);
            }
        }
    }
    for (i = 0; i < NSCENE_MIX; i++)        /* a program doesn't glide: the new one at once */
        if (!SCENE_SET_WIDE(scene_mix[i]))
            mix[scene_mix[i]] = f >= 1.0f || scene_mix[i] == X_PGM ? c->mix[i]
                                : morph.from_mix[i] + f * (c->mix[i] - morph.from_mix[i]);
}

/* each block, while gliding */
static void morph_step(void)
{
    if (!morph.on)
        return;
    morph.at += BLOCK_FRAMES;
    if (morph.at >= morph.len) {
        morph.on = 0;
        morph_apply(1.0f);
    } else
        morph_apply((float)morph.at / morph.len);
}

/* the glide's end now (before an edit, a save, ...) */
static void morph_finish(void)
{
    if (morph.on) {
        morph.on = 0;
        morph_apply(1.0f);
    }
}

/* The hand morph (the user, 2026-11-12; the review 2.2: "nothing moves the whole set slowly"):
 * a scene key held and an encoder turned moves every track the scene would change from where
 * it is toward the scene's state, as the glide does (continuous values move, stepped ones, the
 * bypasses, the chord and the mutes switch at the half). Letting go leaves it there; OK takes
 * the scene (hand_commit); a launch or a state chosen drops it. Each state left is stored when
 * the morph begins, so it keeps its own values, not the in-between ones. */
static uint8_t hand_mute[NTRACKS][2];       /* each one's scene mute: from, to */

static void hand_begin(unsigned k)
{
    unsigned t, s, i, st;
    hand_in = 0;
    for (t = 0; t < NTRACKS; t++) {
        if (tracks[t].deviated)             /* a state chosen by hand: scenes pass it by */
            continue;
        track_use(t);
        hand_in |= 1u << t;
        hand_mute[t][0] = (uint8_t)tracks[t].scene_mute;
        hand_mute[t][1] = (uint8_t)(sets[k].mute[t] && !track_empty(t));
        st = sets[k].state[t];
        morph_finish();
        morph.hand = 0;
        if (st == scene || st >= NSCENES || !scenes[st].used)
            continue;
        if (trk->changed && scenes[scene].used)
            bk_drop_take(t);                /* the state as kept: the morph starts from what plays */
        else
            scene_store(scene);
        for (s = 0; s < NSLOTS; s++)
            memcpy(morph.from[s], slots[s].value, sizeof morph.from[s]),
            morph.from_file[s] = (int16_t)slots[s].file, morph.from_nv[s] = (uint8_t)slots[s].nvalues;
        for (i = 0; i < NSCENE_MIX; i++)
            morph.from_mix[i] = mix[scene_mix[i]];
        morph.to = st, morph.hand = 1, morph.half = 0, morph.from_bypass = ui.bypass & STATE_BYPASS;
    }
    track_use(focus_track);
    hand_set = (int)k, hand_f = 0;
    smix.on = 0;                            /* the mix: from what plays toward the scene's */
    smix_take(smix.from);
    memcpy(smix.to, sets[k].has_mix ? sets[k].mix : smix.from, sizeof smix.to);
}

static void hand_apply(void)
{
    unsigned t, half = hand_f >= 0.5f;
    for (t = 0; t < NTRACKS; t++) {
        if (!(hand_in >> t & 1))
            continue;
        track_use(t);
        if (morph.hand) {
            morph_apply(hand_f);
            ui.bypass = (ui.bypass & ~STATE_BYPASS) | ((half ? scenes[morph.to].bypass : morph.from_bypass) & STATE_BYPASS);
            morph.half = half;
        }
        if (tracks[t].scene_mute != hand_mute[t][half])
            tracks[t].scene_mute = hand_mute[t][half], mute_apply(t);
    }
    track_use(focus_track);
    smix_put(hand_f);
}

static void hand_turn(unsigned k, int d, unsigned step)
{
    if (!sets[k].used) {
        snprintf(status, sizeof status, "scene %u empty: KEEP+key stores", k + 1);
        return;
    }
    if (hand_set != (int)k)
        hand_begin(k);
    hand_f += (float)(d * (int)step) / 100.0f;
    hand_f = hand_f < 0 ? 0 : hand_f > 1 ? 1 : hand_f;
    hand_apply();
    snprintf(status, sizeof status, "scene %u %d%%  OK: take it", k + 1, (int)(hand_f * 100.0f + 0.5f));
}

static void hand_commit(void)
{
    unsigned t;
    if (hand_set < 0)
        return;
    hand_f = 1, hand_apply();
    for (t = 0; t < NTRACKS; t++) {
        if (!(hand_in >> t & 1))
            continue;
        track_use(t);
        if (morph.hand)
            morph.hand = 0, scene = morph.to;
        tracks[t].deviated = 0, tracks[t].changed = 0;  /* (taken: what plays is that state) */
    }
    track_use(focus_track);
    set_on = hand_set, hand_set = -1, hand_in = 0;
    snprintf(status, sizeof status, "scene %u", set_on + 1);
}

static void hand_drop(void)                 /* a scene launched: the tracks part way back to their */
{                                           /* states first, so one the scene leaves is not between */
    unsigned t;
    for (t = 0; t < NTRACKS; t++) {
        if (!(hand_in >> t & 1))
            continue;
        track_use(t);
        if (morph.hand)
            morph.hand = 0, scene_recall(scene);
    }
    track_use(focus_track);
    hand_set = -1, hand_in = 0;
}

/* LFOs on MIX: each moves one parameter of one slot around its knob's value (the value
 * kept, saved and shown stays the knob's), a block at a time. Synced rates follow the
 * tempo and, while the transport plays, start their cycles on its beats. */
static int lfo_valid(unsigned t)
{
    unsigned s = t ? tgt_slot(t) : 0, i = t ? tgt_param(t) : 0;
    return t && t <= TGT_MAX && s < NSLOTS && slots[s].mem && i < slots[s].nvalues
           && !(slot_kind[s] == MOD_MIDI && (int)i == slot_tempo(s));
}

static const char *lfo_target_name(unsigned t, int full)
{
    static const char *const sname[NSLOTS] = { "SOURCE", "VOICE", "FX A", "FX B", "MIDI FX", "MIDI FX 2", "MIDI FX 3" };
    static char name[32];
    if (!t)
        return "none";
    if (!lfo_valid(t))
        return "-";
    snprintf(name, sizeof name, "%s%s%s", full ? sname[tgt_slot(t)] : "", full ? " " : "",
             slots[tgt_slot(t)].desc->params[tgt_param(t)].name);
    return name;
}

/* A target the list offers: one a knob reaches. seq's third page is its step editor, and its
 * parameters past the eighth are steps (packed data, nothing to sweep); they were offered
 * before, 24 of them between SOURCE's last setting and VOICE. A target set some other way still
 * plays (lfo_valid), so songs keep theirs. */
static int slot_is_seq(int s);
static int tgt_offered(unsigned s, unsigned i)
{
    const struct slot *sl = &slots[s];
    unsigned k;
    if (!lfo_valid(tgt(s, i)))
        return 0;
    if (slot_is_seq((int)s))
        return i < 8 || i == SEQ_QUANT || i == SEQ_CHANCE;
    if (pflags(sl->desc, i) & MOD_P_HIDDEN)
        return 0;
    if (!slot_mapped(sl))
        return 1;
    for (k = 0; k < sl->desc->npages; k++) {
        const struct mod_pick *pk = slot_pick_on(sl, k);
        unsigned c;
        if (!pk) {
            for (c = 0; c < 4; c++)
                if (sl->desc->page_map[4 * k + c] == i)
                    return 1;
            continue;
        }
        if (i == pk->param)                 /* a chooser: what it chooses is the sound */
            return 0;
        for (c = 0; c < 3u * pk->n; c++)
            if (pk->map[c] == i)
                return 1;
    }
    return 0;
}

/* the next target from t in direction d (0 none at the low end), in slot then parameter order */
static unsigned lfo_step(unsigned t, int d)
{
    int s = t ? (int)tgt_slot(t) : d > 0 ? 0 : -1, i = t ? (int)tgt_param(t) : -1;
    for (;;) {
        i += d;
        if (i < 0) {
            if (--s < 0)
                return 0;
            i = MAX_VALUES - 1;
        } else if (i >= MAX_VALUES) {
            if (++s >= NSLOTS)
                return t;
            i = 0;
        }
        if (s >= 0 && tgt_offered((unsigned)s, (unsigned)i))
            return tgt((unsigned)s, (unsigned)i);
    }
}

/* a new random value for a cycle; drift glides from the last one to it over the cycle (a cosine:
 * no corner where one leg meets the next) */
static void lfo_new_rnd(struct lfo *o)
{
    lfo_rng = lfo_rng * 1664525u + 1013904223u;
    o->was = o->rnd, o->rnd = (int32_t)lfo_rng * (1.0f / 2147483648.0f);
}

/* LFO l's value this block, -1..1 */
static float lfo_out(unsigned l)
{
    struct lfo *o = &lfos[l];
    unsigned b = X_LFO(l), r = (unsigned)(mix[b + 2] + 0.5f), w = (unsigned)(mix[b + 3] + 0.5f);
    if (r < LFO_NSYNC) {
        float qn = lfo_q[r] < 0 ? -lfo_q[r] * (host_time.meter ? host_time.meter : 4) * (host_time.unit == 8 ? 0.5f : 1.0f)
                                : lfo_q[r];
        uint32_t ticks = (uint32_t)(qn * CLOCK_PPQN + 0.5f);
        o->phase += BLOCK_FRAMES / (qn * CLOCK_PPQN * host_time.tick_len);
        if (host_time.running && ticks && (!o->running || host_time.pos / ticks != o->cycle)) {
            if (o->phase >= 0.5f)           /* a cycle begins: a new random value too */
                lfo_new_rnd(o);
            o->cycle = host_time.pos / ticks;
            o->phase = (float)(host_time.pos % ticks) / ticks;
        }
    } else
        o->phase += lfo_hz[r < LFO_NRATE ? r - LFO_NSYNC : 0] * BLOCK_FRAMES / 48000.0f;
    o->running = host_time.running;
    if (o->phase >= 1.0f) {
        o->phase -= (float)(int)o->phase;
        lfo_new_rnd(o);
    }
    switch (w) {
    case 0:  return sinf(6.2831853f * o->phase);
    case 1:  return o->phase < 0.5f ? 4.0f * o->phase - 1.0f : 3.0f - 4.0f * o->phase;
    case 2:  return 2.0f * o->phase - 1.0f;
    case 3:  return o->phase < 0.5f ? 1.0f : -1.0f;
    case 5:  return o->was + (o->rnd - o->was) * (0.5f - 0.5f * cosf(3.14159265f * o->phase));
    default: return o->rnd;
    }
}

/* Each block: every source's share of its target's range (an LFO +-half its amount, the
 * wheel and aftertouch 0 to their amount), summed where several aim at one parameter. */
/* A parameter moved by a share of its range (by ratio, if exponential). */
static float mod_value(const struct mod_param *q, float base, float sum)
{
    float c = time_offset(q);
    float v = q->curve == MOD_EXP && q->min > 0 ? (base + c) * powf((q->max + c) / (q->min + c), sum) - c
                                                : base + sum * (q->max - q->min);
    v = v < q->min ? q->min : v > q->max ? q->max : v;
    return q->curve == MOD_INT ? (float)(int)(v + (v < 0 ? -0.5f : 0.5f)) : v;
}

/* The track worked on (trk), each block, focused or not: its LFOs; and on the focused track the
 * wheel and aftertouch too (theirs are the panel's, MIX on the focused track) */
static void mod_block(void)
{
    float d[NMSRC], press = press_ch, lo[NLFO];
    unsigned t[NMSRC], k, j, n, focused = trk == &tracks[focus_track];
    for (k = 0; k < NLFO; k++)              /* once a block each: both its targets see one value */
        lo[k] = lfo_out(k);
    for (n = 0; n < 128; n++)
        if (press_key[n] / 127.0f > press)
            press = press_key[n] / 127.0f;
    for (k = 0; k < NMSRC; k++) {
        float amt = mix[msrc_to[k] + 1] / 100.0f;
        t[k] = (unsigned)(mix[msrc_to[k]] + 0.5f);
        d[k] = k < M_WHEEL ? 0.5f * amt * lo[k] : amt * (k == M_WHEEL ? wheel : press);
        if (!lfo_valid(t[k]) || (k >= M_WHEEL && !focused))
            t[k] = 0;
    }
    for (k = 0; k < NMSRC; k++) {           /* a target left (no other source on it): the knob's value */
        struct mod_src *o = &msrc[k];
        unsigned ot = o->t, keep = 0;
        if (!ot || (ot == t[k] && slots[tgt_slot(ot)].desc == o->desc))
            continue;
        o->t = 0;
        for (j = 0; j < NMSRC; j++)
            keep |= t[j] == ot;
        if (!keep && lfo_valid(ot) && slots[tgt_slot(ot)].desc == o->desc)
            slot_set_raw(tgt_slot(ot), tgt_param(ot), slots[tgt_slot(ot)].value[tgt_param(ot)]);
    }
    for (k = 0; k < NMSRC; k++) {
        unsigned s, i;
        float sum = 0, v;
        if (!t[k])
            continue;
        for (j = 0; j < k && t[j] != t[k]; j++)
            ;
        if (j < k)                          /* summed with an earlier source's */
            continue;
        s = tgt_slot(t[k]), i = tgt_param(t[k]);
        if (msrc[k].t != t[k])
            msrc[k].t = t[k], msrc[k].desc = slots[s].desc, msrc[k].sent = NAN;
        for (j = k; j < NMSRC; j++)
            if (t[j] == t[k]) {
                sum += d[j];
                if (j > k)
                    msrc[j].t = t[j], msrc[j].desc = slots[s].desc;
            }
        v = mod_value(&slots[s].desc->params[i], slots[s].value[i], sum);
        if (v != msrc[k].sent) {            /* (NaN never equals: given again) */
            slot_set_raw(s, i, v);
            msrc[k].sent = v;
        }
    }
}

/* Expression to the engine, if it takes it (abi 6 expr): for a note (the instance playing
 * it, a mono engine's) or for all (note -1, every instance) */
static void expr_note(int note, unsigned kind, float value)
{
    struct slot *e = &slots[S_ENGINE];
    unsigned k;
    if (!e->mem || !e->desc->expr)
        return;
    for (k = 0; k < ninst; k++)
        if (note < 0 || !(e->desc->flags & MOD_F_MONO) || (vs.gate[k] && vs.note[k] == note))
            IN_SLOT(S_ENGINE, e->desc->expr(vmem[k], note, kind, value));
}

/* Pitch bend, in semitones, and the channel's pressure and timbre (a new engine gets them) */
static void bend_send(void)
{
    expr_note(-1, MOD_X_BEND, bend * mix[X_BEND]);
}

/* MPE (MIX midi in: MPE, the lower zone): channel 1 is the manager (the whole keyboard's
 * bend, pressure, CC 74, as without MPE), 2-16 each play a note, and their bend (X),
 * pressure (Z) and CC 74 (Y) are that note's. A controller sends them before the note-on
 * too, so they are given to the note again once it has started. MIX mpe y "depth": Z then
 * Y as one press (an Osmose key: Z over the first half of its travel, Y the rest); Y still
 * comes as timbre. */
static struct {
    int note;                               /* the channel's note, -1 none */
    float x, y, z;                          /* bend -1..1, Y and Z 0-1 */
} mpe[16];

static void mpe_send(unsigned c)
{
    int n = mpe[c].note;
    float press = mix[X_MPE_Y] > 0.5f ? 0.5f * (mpe[c].z + mpe[c].y) : mpe[c].z;
    if (n < 0)
        return;
    press_key[n] = (uint8_t)(press * 127.0f + 0.5f);   /* for "press to" too: the most held */
    expr_note(n, MOD_X_BEND, mpe[c].x * mix[X_MPE_BEND]);
    expr_note(n, MOD_X_PRESSURE, press);
    expr_note(n, MOD_X_TIMBRE, mpe[c].y);
}

/* A member channel's message (MPE): 1 if taken here; notes go on (0) to the chain */
static int mpe_input(uint8_t st, uint8_t d1, uint8_t d2)
{
    unsigned c = st & 15, type = st & 0xF0;
    switch (type) {
    case 0x90:
        if (d2) {
            mpe[c].note = d1 & 127;
            return 0;
        }                                   /* (velocity 0: a note-off) */
        /* fall through */
    case 0x80:
        if (mpe[c].note == (d1 & 127))
            mpe[c].note = -1;
        return 0;
    case 0xE0:
        mpe[c].x = ((int)(d2 << 7 | d1) - 8192) / 8192.0f;
        break;
    case 0xD0:
        mpe[c].z = d1 / 127.0f;
        break;
    case 0xB0:
        if (d1 != 74)
            return 0;
        mpe[c].y = d2 / 127.0f;
        break;
    default:
        return 0;
    }
    mpe_send(c);
    return 1;
}

/* Expression from USB MIDI Shuttle keeps itself: 1 if it took the message */
static int expr_input(uint8_t st, uint8_t d1, uint8_t d2)
{
    if ((mix[X_MIDI] > MIDI_MPE - 0.5f || mix[X_INCH] > MIDI_MPE - 0.5f) && (st & 15) && st < 0xF0
            && mpe_input(st, d1, d2))
        return 1;
    switch (st & 0xF0) {
    case 0xE0:
        bend = ((int)(d2 << 7 | d1) - 8192) / 8192.0f;
        bend_send();
        return 1;
    case 0xD0:
        press_ch = d1 / 127.0f;
        expr_note(-1, MOD_X_PRESSURE, press_ch);
        return 1;
    case 0xA0:
        press_key[d1 & 127] = d2;
        expr_note(d1 & 127, MOD_X_PRESSURE, d2 / 127.0f);
        return 1;
    case 0x80: case 0x90:
        if ((st & 0xF0) == 0x80 || !d2)
            press_key[d1 & 127] = 0;
        return 0;
    case 0xB0:
        if (d1 == 1)                        /* the mod wheel: passed on as well (CC to modules) */
            wheel = d2 / 127.0f;
        else if (d1 == 74)                  /* timbre (MPE Y): to the engine's expr, and on as CC */
            expr_note(-1, MOD_X_TIMBRE, d2 / 127.0f);
        else if (d1 == 121)                 /* reset all controllers */
            wheel = press_ch = bend = 0, memset(press_key, 0, sizeof press_key), bend_send(),
            expr_note(-1, MOD_X_PRESSURE, 0), expr_note(-1, MOD_X_TIMBRE, 0);
        return 0;
    }
    return 0;
}

/* MIDI for the performance: CC 85 the state (0-6, or
 * 0-127 in seven bands); Shuttle sends it when it changes on the panel. */
#define SCENE_CC        85
#define MUTE_CC         86                  /* on a track's channel: 64 and up mutes */
#define SET_CC          87                  /* any channel: a scene of the set, as its key */

/* Scene `to`; told: it came from USB MIDI (not sent back) */
static uint32_t sg_part[4];                 /* the last scene_go: start, stored, recalled, end (prof.h) */
static void scene_go(unsigned to, int told)
{
    unsigned was = scenes[to].used, dropped = 0;
    sg_part[0] = sg_part[1] = sg_part[2] = sg_part[3] = TSCL;
    if (to == scene && scenes[to].used && !trk->changed)
        return;
    if (!told)                              /* on the track's channel, so it comes back right */
        midi_send(0xB0 | ((track_ch((unsigned)(trk - tracks)) - 1) & 15), SCENE_CC, to);
    if (morph.on || morph.hand)             /* mid-glide (by time or hand): the values now are the */
        morph.on = morph.hand = 0;          /* new start; the scene left was stored when it began */
    else if (trk->changed && scenes[scene].used) {
        if (was)                            /* changed: the state stays as kept, the tweaks BACK's */
            bk_drop_take((unsigned)(trk - tracks)), dropped = 1;
    } else                                  /* (new: what plays goes on in it) */
        scene_store(scene);
    sg_part[1] = TSCL;
    if (was && glide_frames())
        morph_begin(to), trk->lanes_ = scenes[to].lanes, lanes_rt_clear(trk);    /* (its knob moves at once: not glided) */
    else if (was)
        scene_recall(to);
    else
        scene_store(to);                    /* new: what was playing, to change from there */
    sg_part[2] = TSCL;
    scene = to;
    if (!was)
        trk->changed = 0;                   /* what plays is the new state */
    snprintf(status, sizeof status, "state %u%s", scene + 1, was ? "" : " (new)");
    if (dropped)
        bk_note();
    sg_part[3] = TSCL;
}

/* shift + MEMORY -/+: the next or previous scene */
static void scene_step(int d) { scene_go((unsigned)((int)scene + d + NSCENES) % NSCENES, 0); }

static void load_patch_from(unsigned n, int told);
static void load_patch(unsigned n) { load_patch_from(n, 0); }
/* A cued song's file, read when it is cued: at the grid the read (2 ms) is already done. */
static char *cue_text;                     /* a block (texts.h): the file's size, or KEEP's text */
static unsigned cue_n, cue_cap;
static void cue_drop(void) { text_free(cue_text), cue_text = 0, cue_cap = 0; }   /* (cue_n: what was read, kept) */
/* A cued song's file is read a piece a pass (cue_step, from rec_step): read at once it took
 * 2.5 ms of a 1.33 ms block, a late block at each cue. A piece is a sector from the SPI flash,
 * 0.4-0.5 ms: taken only where the pass has that much room (ui_room, as BACK's copy and the
 * screen are). Read regardless, a song at 70 % ran each pass after OK over its block, a late
 * block a sector (MeQu: 27, 2026-11-26). What is still unread at the grid the load reads in its
 * own stall (cue_finish), where the sound is faded already. */
static FIL cue_f;
static unsigned cue_want, cue_got, cue_open;
static uint32_t cue_piece = CYCLES_PER_MS * 6 / 10;  /* a piece's cost: the worst lately seen */
static void cue_stop(void)
{
    if (cue_open)
        f_close(&cue_f);
    cue_open = cue_want = 0;
}
static void cue_read(unsigned n)
{
    cue_stop(), cue_drop();
    cue_song = 0, cue_want = n, cue_got = 0;
    if (keep_take == n + 1)
        keep_all();
    if (keep_song == n + 1) {               /* KEEP's, not on the disk yet */
        cue_want = 0;                       /* (no room for the copy: the load reads the file, after KEEP's) */
        if ((cue_text = text_alloc(keep_n + 1))) {
            memcpy(cue_text, keep_text, keep_n);
            cue_song = n, cue_n = keep_n, cue_cap = keep_n + 1;
        }
    }
}
static void cue_piece_read(void)            /* the open, or a sector */
{
    UINT k = 0;
    uint32_t t0 = TSCL, c;
    if (!cue_open) {                        /* the open is a pass of its own */
        char path[PATH_LEN];
        patch_path(path, cue_want);
        if (f_open(&cue_f, path, FA_READ) != FR_OK)
            cue_want = 0;
        else if (f_size(&cue_f) >= CFG_MAX || !(cue_text = text_alloc(cue_cap = (unsigned)f_size(&cue_f) + 1)))
            f_close(&cue_f), cue_want = 0, cue_cap = 0;     /* too long to be a song, or no room: read at the load */
        else
            cue_open = 1;
    } else if (f_read(&cue_f, cue_text + cue_got, cue_got + 512 <= cue_cap ? 512 : (UINT)(cue_cap - cue_got), &k) != FR_OK
               || cue_got + k >= cue_cap)
        cue_stop();                         /* unreadable, or too long to be a song */
    else if (WORK(WK_SECTOR, 1), cue_got += k, k < 512)    /* the end */
        cue_song = cue_want, cue_n = cue_got, cue_stop();
    load_read_t = c = TSCL - t0;
    cue_piece = c > cue_piece ? c : cue_piece - cue_piece / 32;  /* (a slow one forgotten slowly) */
    if (cue_piece < CYCLES_PER_MS / 5)
        cue_piece = CYCLES_PER_MS / 5;
}
static int cue_room(void) { return !ui.running || ui_room() > (int32_t)cue_piece; }
static void cue_step(void)
{
    if (!cue_want || spiflash_inflight || !cue_room())   /* (an erase running: read once it ends) */
        return;
    cue_piece_read();
}
static void cue_finish(unsigned n)          /* the rest of song n's file, now (the load's stall) */
{
    while (cue_want == n)
        cue_piece_read();
}

/* Which sends the cued song keeps (bits; load_all decides the same way): the module playing on
 * track 1's or 2's send named on that track's send in the song's file. Bottom up, as the pool:
 * send B only with send A kept, or A empty now and in the song. Then the tails play through the
 * switch (song_tails); a send not kept fades with the tracks, as before. */
static unsigned song_send_keeps(void)
{
    unsigned keep = 0, named = 0, cur = 0, s;
    const char *p = cue_text, *end = cue_text + cue_n, *e;
    char name[16];
    if (!song_due || cue_song != song_due || back_due || !send_bottom || !cue_text)
        return 0;
    for (; p < end; p = e + 1) {
        if (!(e = memchr(p, '\n', (size_t)(end - p))))
            e = end;
        if (p[0] == 'T' && p[1] == ' ')
            cur = (unsigned)atoi(p + 2);
        else if (cur < 2 && p[0] >= '0' && p[0] <= '9' && sscanf(p, "%u %15s", &s, name) == 2 && s == S_FX2) {
            const struct slot *q = &tracks[cur].slots_[S_FX2];
            named |= 1u << cur;
            if (q->mem && q->mem == send_mem[cur] && !strcmp(q->desc->name, name))
                keep |= 1u << cur;
        }
    }
    if (!(keep & 1) && ((named & 1) || tracks[0].slots_[S_FX2].mem))
        keep &= ~2u;
    return keep;
}

static void bk_song_now(void);
static void bk_note(void);
static void load_patch_from(unsigned n, int told)
{
    char path[PATH_LEN];
    int uns, k;
    uint32_t t0 = TSCL;
    song_due = back_due = 0, load_worst = 0, load_worst_name = "";
    spread_drop();
    patch_path(path, n);
    uns = uns_find(path, n);                /* left unsaved: as it was left */
    if (patch_exists(n))
        recover_write();
    load_rec_t = TSCL - t0;
    if (patch_exists(n))                    /* the song left: BACK's copy (an empty one only */
        bk_song_now();                      /* asks: its OK takes the copy) */
    cue_finish(n);                          /* (begun at the cue: not read twice) */
    if (cue_song == n && !uns)
        cfg_from = cue_text, cfg_from_n = cue_n;
    cue_song = 0, cue_stop();
    cfg_no_room = 0;
    k = cfg_load(path);
    cue_drop();                             /* (cfg_load took its copy) */
    if (!k && cfg_no_room) {                /* the song playing stays as it was */
        snprintf(status, sizeof status, "%s: no room for the song's text", song_short(n));
        patch_shown = patch;
        return;
    }
    if (!k) {
        snprintf(status, sizeof status, "%s empty: OK starts new song", song_short(n));
        empty_asked = (int)n, new_sure = 0;
        patch_shown = patch;
        return;
    }
    patch = patch_shown = n;
    song_dirty = (unsigned)uns, recover_kept = 0, load_gen++;
    land_voice();
    if (n < SONG_MAX)                       /* loaded: stamped (the index, in place: songs.h) */
        song_ld[n] = song_tick(), idx_touch(n);
    key_land();
    reload_all();
    set_tempo(mix[X_TEMPO]);                /* (no Program Change out for the song: the user, round 2) */
    load_all_t = TSCL - t0;
    if (uns && bk_saved_of(n)) {            /* as left: BACK gives it as saved and drops the .UNS (the user,
                                             * round 2); again: as left */
        snprintf(status, sizeof status, "%s: as left  BACK: as saved", song_called(n));
        if (!status_fits(status))
            snprintf(status, sizeof status, "%s: as left  BACK: as saved", song_short(n));
        bk.fresh = 1;
    } else {
        snprintf(status, sizeof status, uns ? "%s as left: unsaved" : "%s", song_called(n));
        bk_note();
    }
    list_land(n, 0);
}

/* BACK (PLAN 2.5, D3). Shuttle keeps one copy, taken just before each destructive act: a take
 * or step entry (the source slot), a module swapped (its slot), a state or a scene overwritten,
 * a song loaded or started, or a bounce (the song, as text). Nothing else is undone: a knob
 * turned is played, not destroyed. TRACKS + NO puts the copy back and keeps what it replaced
 * in its place, so BACK again swaps forward, and a BACK by accident costs nothing. The undo
 * ring, its points, the undo of an undo and the track as saved went with D3 (2026-11-16). */

/* A bounce's copy of the song is taken as the crash copy is, a line where a block has room (the
 * whole song is 1.3 ms on the unit: late blocks at a busy set, 2026-11-09), and becomes the copy
 * only when its last line is in; a song loaded meanwhile drops it, a BACK first finishes it at
 * once. A load takes its copy at once (the load stalls the sound anyway). */
static struct {
    int scope;                              /* 0 being taken, -1 none */
    unsigned line, n, total, dirty, gen, song;
    unsigned starved;                       /* passes with no room for a line */
    unsigned cap;
    char *text;                             /* its block (texts.h): the room there was, trimmed when whole */
} mt = { -1 };
static void mark_end(void) { mt.scope = -1, text_free(mt.text), mt.text = 0; }

static void bk_drop(void) { bk_uns = 0, bk.kind = BK_NONE, bk.fwd = 0, bk.swap = 0, back_due = 0, mark_end(), bk.gen = ++bk_gen_n; smp_bk_free(); }

/* A slot's module in words: a send by its name (it lives in T1's or T2's FX B slot), else the
 * track's; sep between the track and the module ("T3 acid", "T3's acid"). */
static void slot_words(char *w, size_t n, unsigned t, unsigned k, const char *sep)
{
    const struct slot *sl = &tracks[t].slots_[k];
    const char *nm = sl->mem ? sl->desc->name : "empty";
    if (k == S_FX2 && t < 2)
        snprintf(w, n, "SEND %c %.12s", 'A' + t, nm);
    else
        snprintf(w, n, "T%u%s%.12s", t + 1, sep, nm);
}

/* After an act that took a copy: the status line says BACK has it. */
static void bk_note(void)
{
    if (!status_hint("BACK: undo"))
        status_hint("BACK");
    bk.fresh = 1;
}

/* A copy of a slot holds its module's own block (abi 16 save) as it is now, so BACK brings back
 * what save holds too (a sampler's slices: a chop), not only its values */
static void bk_blk(struct slot *c, unsigned t, unsigned k)
{
    unsigned n = 0;
    if (c->mem && c->desc->save && c->desc->load) {
        IN_TRACK(t, k, n = c->desc->save(c->mem, c->blk, sizeof c->blk));
        c->nblk = n > sizeof c->blk ? 0 : n;
    }
}
static void bk_slot(unsigned t, unsigned k, const char *what)
{
    unsigned j;
    bk_drop();
    bk.kind = BK_SLOT, bk.t = t, bk.k = k;
    bk.sl = tracks[t].slots_[k];
    bk_blk(&bk.sl, t, k);
    for (j = 0; j < NSCENES; j++)
        bk.snv[j] = tracks[t].scenes_[j].nv[k], bk.lanes[j] = tracks[t].scenes_[j].lanes;
    bk.lanes[NSCENES] = tracks[t].lanes_;
    snprintf(bk.what, sizeof bk.what, "%s", what);
}

static void bk_state(unsigned t, unsigned k)
{
    bk_drop();
    bk.kind = BK_STATE, bk.t = t, bk.k = k, bk.st = tracks[t].scenes_[k];
    bk.st_on[0] = (uint8_t)tracks[t].scene_, bk.st_chg[0] = (uint8_t)tracks[t].changed;
    bk.st_k[0] = (uint8_t)tracks[t].deviated;
    snprintf(bk.what, sizeof bk.what, "T%u state %u", t + 1, k + 1);
}

static void bk_scene(unsigned k)
{
    unsigned t;
    bk_drop();
    bk.kind = BK_SCENE, bk.k = k, bk.set_used = sets[k].used, bk.st_mask = 0;
    memcpy(bk.set_mix, sets[k].mix, sizeof bk.set_mix), bk.set_has_mix = sets[k].has_mix;
    for (t = 0; t < NTRACKS; t++) {
        bk.set_state[t] = sets[k].state[t], bk.set_mute[t] = sets[k].mute[t];
        bk.live[t] = tracks[t].live_mute, bk.smute[t] = tracks[t].scene_mute;
    }
    snprintf(bk.what, sizeof bk.what, "scene %u", k + 1);
}

/* A changed track leaving its state goes back to it as kept (the user's (ii), 2026-11-21): its
 * tweaks reach a state only by KEEP. What it played is BACK's, the tracks of one launch (a
 * scene's, landing at one moment) in one copy. The track in hand is t's. */
static void bk_drop_take(unsigned t)
{
    if (bk.kind != BK_DROP || bk.drop_at != ui.now || bk.drop_mask >> t & 1) {
        bk_drop();
        bk.kind = BK_DROP, bk.drop_mask = 0, bk.drop_at = ui.now;
        snprintf(bk.what, sizeof bk.what, "the tweaks");
    }
    bk.drop_mask |= 1u << t, bk.drop_from[t] = (uint8_t)tracks[t].scene_, bk.drop_chg[t] = 1;
    scene_take(&bk.drop[t]);
}

/* BACK's copy, song n as saved (its file), for a load of its .UNS: 1 if read. BACK to it drops
 * the .UNS (bk_uns). */
static int bk_saved_of(unsigned n)
{
    char p[PATH_LEN];
    FIL f;
    UINT got = 0;
    char *t = 0;
    patch_path(p, n);
    if (f_open(&f, p, FA_READ) != FR_OK)
        return 0;
    if (f_size(&f) >= CFG_MAX || !(t = text_alloc((uint32_t)f_size(&f) + 1))
            || f_read(&f, t, (UINT)f_size(&f), &got) != FR_OK)
        got = 0;
    f_close(&f);
    if (!got) {
        text_free(t);
        return 0;
    }
    bk_drop();
    bk_text_set(t, got), bk_dirty = 0, bk_song = n, bk_uns = n;
    bk.kind = BK_SONG;
    return 1;
}

static void bk_song_now(void)
{
    unsigned size, n;
    char *t;
    bk_drop();
    bk_text_set(0, 0);                      /* (the old copy's room, for this one) */
    t = text_for_writing(&size);
    n = t ? cfg_text(t, size, 0, 0, ~0u, 0, 0) : 0;
    WORK(WK_TEXT, n);
    if (!text_fit(t, size, n))
        return;                             /* no room for the copy: BACK has none */
    bk_text_set(t, n), bk_dirty = song_dirty, bk_song = patch;
    bk.kind = BK_SONG;
}

static void mark_take(void)
{
    mark_end();
    if (!(mt.text = text_for_writing(&mt.cap)))
        return;                             /* no room for the copy: BACK has none */
    mt.scope = 0, mt.line = 0, mt.n = 0, mt.total = 1, mt.dirty = song_dirty, mt.gen = load_gen;
    mt.starved = 0, mt.song = patch;
}

/* Lines of the song's copy being taken: one at least, more while room is left (all: now). */
static void mark_step(int now)
{
    if (mt.scope < 0)
        return;
    if (mt.gen != load_gen) {               /* another song loaded: that load took the copy */
        mark_end();
        return;
    }
    /* A line only where there is room for one, as the crash copy's (a line taken anyway was
     * late blocks at a busy set: the panel and a line in one pass, 2026-11-15); after 64 passes
     * (85 ms) with none, one anyway, so the copy always gets in. */
    if (!now && ui_room() <= (int32_t)(CYCLES_PER_MS / 2) && ++mt.starved < 64)
        return;
    mt.starved = 0;
    do {
        mt.n += cfg_text(mt.text + (mt.n < mt.cap ? mt.n : mt.cap), mt.n < mt.cap ? mt.cap - mt.n : 0, 0, mt.line, 1,
                         &mt.total, 0);
        mt.line++;
        if (mt.n >= mt.cap) {               /* longer than the room there was: no copy */
            mark_end();
            return;
        }
        if (mt.line >= mt.total) {
            unsigned n = mt.n, d = mt.dirty, so = mt.song;
            char *t = mt.text;
            mt.text = 0;
            text_fit(t, n + 1, n);
            bk_drop();
            bk_text_set(t, n), bk_dirty = d, bk_song = so;
            bk.kind = BK_SONG;
            return;
        }
    } while (now || ui_room() > (int32_t)(CYCLES_PER_MS / 2));
}

/* The song's copy in place of the song, and the song it replaced kept as the copy. */
static void back_apply(void)
{
    uint32_t t0 = TSCL;
    unsigned n, d = song_dirty, was = patch, size;
    char *t = text_for_writing(&size);      /* the song now, the copy after */
    back_due = 0, song_due = 0;
    n = t ? cfg_text(t, size, 0, 0, ~0u, 0, 0) : 0;
    if (!text_fit(t, size, n) || !bk_text) {
        if (bk_text)
            snprintf(status, sizeof status, "no room for the song's text: BACK not done");
        else
            text_free(t);
        return;
    }
    cfg_from = bk_text, cfg_from_n = bk_n;
    if (!cfg_load(0) && cfg_no_room) {      /* nothing emptied yet: the song playing stays as it is */
        text_free(t);
        snprintf(status, sizeof status, "no room for the song's text: BACK not done");
        return;
    }
    patch = patch_shown = bk_song;          /* under its own number */
    key_land();
    reload_all();
    set_tempo(mix[X_TEMPO]);
    song_dirty = bk_dirty;
    load_all_t = TSCL - t0;
    bk_text_set(t, n), bk_dirty = d, bk_song = was;
    recover_kept = 0, load_gen++;
    snprintf(status, sizeof status, "%s: %s", bk.fwd ? "forward" : "back", song_called(patch));
    bk.fwd ^= 1;
    if (patch != was)                       /* BACK across a load: to the set's song, the detour ends */
        list_land(patch, 1);
    if (bk_uns == patch && !song_dirty) {   /* as saved: its .UNS goes (stopped now, else at the stop) */
        wait_drop(patch, WAIT_UNS);
        uns_gone = patch;
        uns_gone_flush();
        snprintf(status, sizeof status, "%s as saved", song_called(patch));
    }
}

/* Track t's slot k and the copy change places: the same module keeps playing with the values
 * set (a take, step entry), another is made again (a swap). A take still open ends first. */
static struct slot bk_tmp;
static void cost_room(void);
static void bk_slot_swap(void)
{
    struct track *q = &tracks[bk.t];
    struct slot *sl = &q->slots_[bk.k];
    unsigned i, j;
    bk_tmp = *sl;
    bk_blk(&bk_tmp, bk.t, bk.k);
    if (bk.k == S_MIDI) {
        q->rec_due = 0;
        for (j = 0; j < 3 && rec_state(bk.t) >= MOD_RS_RECORDING; j++)    /* (a wipe, then the take) */
            rec_verb(bk.t, MOD_REC_RESTORE);
        if (rec_state(bk.t) == MOD_RS_ARMED)
            rec_verb(bk.t, MOD_REC_END);
    }
    track_use(bk.t);
    if (sl->mem && sl->file == bk.sl.file && sl->nvalues == bk.sl.nvalues) {
        for (i = 0; i < sl->nvalues; i++)
            if (sl->value[i] != bk.sl.value[i])
                sl->value[i] = bk.sl.value[i], slot_set(bk.k, i, sl->value[i]);
        if (bk.sl.nblk && sl->desc->load)   /* its block as it was (the same module) */
            IN_TRACK(bk.t, bk.k, sl->desc->load(sl->mem, bk.sl.blk, bk.sl.nblk));
    } else {
        sl->nvalues = bk.sl.nvalues, sl->param_page = bk.sl.param_page;
        memcpy(sl->value, bk.sl.value, sizeof sl->value);
        memcpy(sl->missing, bk.sl.missing, sizeof sl->missing);
        memcpy(sl->fname, bk.sl.fname, sizeof sl->fname), sl->nfname = bk.sl.nfname;
        memcpy(sl->blk, bk.sl.blk, sizeof sl->blk), sl->nblk = bk.sl.nblk;
        slot_change(bk.k, bk.sl.file);
        if (slot_kind[bk.k] == MOD_MIDI)
            set_tempo(mix[X_TEMPO]);
        if (bk.t == focus_track)            /* its cost said now, so BACK's words stay after it */
            cost_room();
    }
    for (j = 0; j < NSCENES; j++) {
        uint8_t x = q->scenes_[j].nv[bk.k];
        q->scenes_[j].nv[bk.k] = bk.snv[j], bk.snv[j] = x;
        lanes_swap(&q->scenes_[j].lanes, &bk.lanes[j]);
    }
    lanes_swap(&q->lanes_, &bk.lanes[NSCENES]), lanes_rt_clear(q);
    if (bk.k == S_ENGINE)                   /* an instrument's load: its sources too */
        smp_bk_swap(bk.t);
    bk.sl = bk_tmp;
    track_use(focus_track);
}

static struct scene_set bk_st;
static void bk_back(void)
{
    const char *dir = bk.fwd ? "forward" : "back";
    unsigned t;
    mark_step(1);                           /* a copy being taken: in first */
    switch (bk.kind) {
    case BK_NONE:
        snprintf(status, sizeof status, "nothing to take back");
        return;
    case BK_SLOT:
        bk_slot_swap();
        if (bk.swap)                        /* what this press put in place, not the act's words */
            slot_words(bk.what, sizeof bk.what, bk.t, bk.k, "'s ");
        break;
    case BK_STATE: {
        struct track *q = &tracks[bk.t];
        uint8_t on = (uint8_t)q->scene_, chg = (uint8_t)q->changed, dev = (uint8_t)q->deviated;
        bk_st = q->scenes_[bk.k], q->scenes_[bk.k] = bk.st, bk.st = bk_st;
        q->scene_ = bk.st_on[0], q->changed = bk.st_chg[0], q->deviated = bk.st_k[0];
        bk.st_on[0] = on, bk.st_chg[0] = chg, bk.st_k[0] = dev;
        break;
    }
    case BK_SCENE:
        for (t = 0; t < NTRACKS; t++) {
            uint8_t a = sets[bk.k].state[t], b = sets[bk.k].mute[t], c = tracks[t].live_mute, d = tracks[t].scene_mute;
            sets[bk.k].state[t] = bk.set_state[t], sets[bk.k].mute[t] = bk.set_mute[t];
            tracks[t].live_mute = bk.live[t], tracks[t].scene_mute = bk.smute[t];
            bk.set_state[t] = a, bk.set_mute[t] = b, bk.live[t] = c, bk.smute[t] = d;
        }
        t = sets[bk.k].used, sets[bk.k].used = bk.set_used, bk.set_used = t;
        {                                   /* its mix: swapped too */
            float m[NTRACKS][4];
            memcpy(m, sets[bk.k].mix, sizeof m), memcpy(sets[bk.k].mix, bk.set_mix, sizeof m), memcpy(bk.set_mix, m, sizeof m);
            t = sets[bk.k].has_mix, sets[bk.k].has_mix = bk.set_has_mix, bk.set_has_mix = t;
        }
        for (t = 0; t < NTRACKS; t++)       /* the states it made: as they were (what plays stays) */
            if (bk.st_mask >> t & 1) {
                struct track *q = &tracks[t];
                uint8_t on = (uint8_t)q->scene_, chg = (uint8_t)q->changed;
                bk_st = q->scenes_[bk.st_k[t]], q->scenes_[bk.st_k[t]] = bk.sts[t], bk.sts[t] = bk_st;
                q->scene_ = bk.st_on[t], q->changed = bk.st_chg[t];
                bk.st_on[t] = on, bk.st_chg[t] = chg;
            }
        break;
    case BK_DROP:                           /* the tweaks a launch dropped: the state they were on, */
        for (t = 0; t < NTRACKS; t++)       /* as played; again: where the launch went */
            if (bk.drop_mask >> t & 1) {
                static struct scene_set now;
                unsigned was = tracks[t].scene_, chg = tracks[t].changed;
                track_use(t);
                scene_take(&now);
                morph.on = morph.hand = 0;
                tracks[t].scene_ = bk.drop_from[t];
                scene_recall_from(&bk.drop[t]);
                tracks[t].changed = bk.drop_chg[t];
                bk.drop[t] = now, bk.drop_from[t] = (uint8_t)was, bk.drop_chg[t] = (uint8_t)chg;
            }
        track_use(focus_track);
        break;
    case BK_LEVELS:                         /* a push past 100: the levels as they were; again: pushed */
        for (t = 0; t < NTRACKS; t++) {
            float l = tracks[t].level;
            tracks[t].level = bk.lv[t], bk.lv[t] = l;
        }
        break;
    case BK_TRASH:                          /* a song thrown away: back in the list; again: away */
        if (song_gone[bk.k] || !song_id[bk.k]) {
            snprintf(status, sizeof status, "nothing to take back");
            return;
        }
        song_tr[bk.k] ^= 1, song_on[bk.k] ^= 1, songs_moving = 1, trash_at = -1, trash_asked = 0;
        snprintf(status, sizeof status, "%s: %s %s", dir, song_short(bk.k), song_tr[bk.k] ? "to the trash" : "restored");
        bk.fwd ^= 1;
        return;                             /* (the song playing is as it was: not an edit) */
    case BK_SAVE:                           /* a save: the file as it was, the work unsaved; again: saved */
        if (bk.k != patch) {
            snprintf(status, sizeof status, "nothing to take back");
            return;
        }
        if (bk.fwd) {                       /* forward: the save again */
            cfg_save(bk.k);
            if (bk.kind == BK_SAVE)
                snprintf(status, sizeof status, "forward: %s saved", song_short(bk.k));
            return;
        }
        if (keep_take == bk.k + 1 || keep_song == bk.k + 1) {   /* playing, not yet written: off */
            keep_undo_now();
            keep_take = keep_song = 0, keep_drop();
        } else if (bk_text) {               /* written: the old file back (playing: at the stop) */
            char p[PATH_LEN];
            patch_path(p, bk.k);
            if (ui.running ? !wait_put(bk.k, WAIT_KEEP, bk_text, bk_n) : !cfg_write_text(p, bk_text, bk_n)) {
                snprintf(status, sizeof status, "BACK: %s not written", song_short(bk.k));
                return;
            }
            song_dirty = 1, recover_kept = 0;
        } else {
            snprintf(status, sizeof status, "nothing to take back");
            return;
        }
        bk_text_set(0, 0);
        bk.fwd = 1;
        snprintf(status, sizeof status, "back: %s as before the save", song_short(bk.k));
        return;
    case BK_CUT:                            /* after a cut: the cut back, on the grid (its song behind) */
        if (deck_bg_song() != bk.k || !decks[deck_bg()].ready || !deck_cue(0))   /* (as it was: no glide,
                                                                                  * no meet; another behind since: not that) */
            snprintf(status, sizeof status, "nothing to take back");
        return;
    case BK_SONG:                           /* playing: on the grid, as a load (NO calls it off) */
        if (!launch_grid || !ui.running)
            back_apply();
        else {
            back_due = 1, song_due = patch_shown = bk_song, empty_asked = -1;
            snprintf(status, sizeof status, "%s: %s at the grid", dir, song_short(bk_song));
        }
        return;
    }
    snprintf(status, sizeof status, "%s: %s", dir, bk.what);
    bk.fwd ^= 1;
    song_edit();
}

/* TRACKS held, nothing else yet: what BACK (TRACKS + NO) would take back, from a note to a whole
 * song (the review 2026-11-27, 21), or 0 with nothing to. */
static const char *back_held_text(void)
{
    static char t[40];
    const char *dir = bk.fwd ? "forward" : "back";
    switch (bk.kind) {
    case BK_NONE: return 0;
    case BK_SONG: snprintf(t, sizeof t, "NO: %s to %s", dir, song_short(bk_song)); break;
    case BK_CUT: snprintf(t, sizeof t, "NO: %s to %s", dir, song_short(bk.k)); break;
    case BK_TRASH: snprintf(t, sizeof t, "NO: %s %s from the trash", dir, song_short(bk.k)); break;
    default: snprintf(t, sizeof t, "NO: %s %s", dir, bk.what);
    }
    return t;
}

/* All notes off: the source's held notes, the engine's voices. */
/* The other tracks' notes still to end after OK held or CC 123 (bits): one track a pass, as
 * each is 128 offs into its modules, and all five in one pass took 2.5 ms of a 1.33 ms block on
 * the unit (2026-11-11 22:30, a late block at each OK held: tools/latelog.py, part u). */
static unsigned panic_rest;
static unsigned panic_first;                /* the track whose pass comes first (+1; 0 the lowest) */
static unsigned panic_skip;                 /* the pass of the act that asked: none in it */
static void panic(void)
{
    unsigned n;
    for (n = 0; n < 128; n++) {
        midi_input(0x80, n, 0);
        mfx_input(0x80, n, 0);
        route(0x80, n, 0);
    }
    memset(trk->key_on_, 0, sizeof trk->key_on_);   /* keys still down: ended */
    out_off();
}

/* TYPE: the next module of the stage's kind, or none; shown, loaded on OK. */
/* File i can go in slot st: its kind; the MIDI FX slot MIDI effects only, the others none of those */
static int file_fits(int st, int i)
{
    return files[i].kind == slot_kind[st] && (is_mfx((unsigned)st) ? files[i].flags & MOD_F_MFX
                                              : !(files[i].flags & MOD_F_MFX_ONLY));
}

/* File i is offered for slot st: it fits, and is not on the shelf unless it is the one loaded
 * (the owner, 2026-12-03: the shelf left out of the list; a song still loads one by name) */
static int file_offered(int st, int i)
{
    return file_fits(st, i) && (!files[i].shelf || i == slots[st].file);
}

/* A list's SELECT (the owner, 2026-12-03: every list round its ends, to try, and accelerated):
 * turned slowly, a row a detent; fast, LIST_FAST rows, and row 0 a stop that the rest of the
 * flick stays on, as the song list's "a new song" (2026-11-23). Row p of n after a detent d. */
#define LIST_FAST       5
static unsigned list_step(unsigned p, unsigned n, int d, unsigned step, int8_t *held)
{
    int dir = d > 0 ? 1 : -1;
    unsigned k;
    if (step < UI_FAST || dir != *held)
        *held = 0;
    if (*held || !n || !d)
        return p < n ? p : 0;
    for (k = step >= UI_FAST ? LIST_FAST : 1; k--;) {
        p = (p + n + (unsigned)dir) % n;
        if (!p && step >= UI_FAST) {
            *held = (int8_t)dir;
            break;
        }
    }
    return p;
}

static void browse(int dir)
{
    int st = stage_slot(ui.focus);
    int i, tries;
    if (st < 0)
        return;
    i = pending > -2 ? pending : slots[st].file;
    for (tries = 0; tries <= (int)nfiles; tries++) {
        i += dir;
        if (i < -1)
            i = nfiles - 1;
        if (i >= (int)nfiles)
            i = -1;
        if (i == -1 || file_offered(st, i))
            break;
    }
    pending = i;                            /* the one loaded too: the list stays, marked, and OK or
                                             * letting go there loads nothing (the owner, 2026-12-03) */
    /* SELECT, then OK loads (PLAN 2.6: one behaviour; auto load as a setting went in phase 5) */
    snprintf(status, sizeof status, i == slots[st].file ? "loaded" : pending >= 0 && files[pending].shelf
             ? "on the shelf: OK loads it" : "OK loads it, NO cancels");
}

#define COST_BUDGET     750                 /* green below 75 % of a block (tenths) */
/* SELECT through the modules (list_step's rule): fast, LIST_FAST a detent and "-" (the empty
 * stage) a stop */
/* The picker's lit row (soft, the owner, 2026-12-03): rows above it, 1-3 (the second row to the
 * fourth; the fourth the lowest a five-line description leaves a row under). It opens on 2; a
 * detent on takes one off, a detent back adds one, a fast turn goes straight to the end: more of
 * what is coming shown, without a jump of rows when the turn reverses. */
static int pick_soft = 2;
static int pick_soft_now(void) { return pending > -2 ? pick_soft : 2; }  /* (nothing turned yet: 2) */
static void browse_step(int d, unsigned step)
{
    static int8_t held;
    int st = stage_slot(ui.focus), dir = d > 0 ? 1 : -1;
    unsigned k;
    if (st < 0)
        return;
    if (step < UI_FAST || dir != held)
        held = 0;
    if (held)
        return;
    if (pending == -2)                      /* (the picker opening) */
        pick_soft = 2;
    pick_soft = step >= UI_FAST ? (dir > 0 ? 1 : 3) : pick_soft - dir < 1 ? 1 : pick_soft - dir > 3 ? 3 : pick_soft - dir;
    if (step < UI_FAST) {
        browse(d);
        return;
    }
    for (k = 0; k < LIST_FAST; k++) {
        browse(dir);
        if ((pending > -2 ? pending : slots[st].file) == -1) {
            held = (int8_t)dir;
            return;
        }
    }
}

static unsigned cost_engine(const struct mod_desc *d, unsigned n);
static unsigned cost_slot(const struct slot *s, unsigned n);
static unsigned cost_fx(const struct mod_desc *d);

/* The focused track with the module chosen in slot s (desc d) and n voices, plus the other
 * tracks as estimated, tenths of a %. */
static unsigned over_cost(int s, const struct mod_desc *d, unsigned n)
{
    unsigned c = cost_estimate((unsigned)(trk - tracks));  /* the others, and this one's effects */
    const struct slot *e = &slots[S_ENGINE];
    if (s == S_ENGINE)
        c += d ? cost_engine(d, n) : 0;
    else {
        c += e->mem ? cost_slot(e, n) : 0;
        if ((s == S_FX1 || s == S_FX2) && slots[s].mem)
            c -= cost_fx(slots[s].desc);    /* the one it replaces */
        if ((s == S_FX1 || s == S_FX2) && d)
            c += cost_fx(d);
    }
    return c;
}

static void over_say(void)
{
    static const char *const pick[3] = { "limit", "do it", "cancel" };
    if (over_pick == 0)
        snprintf(status, sizeof status, "over: [limit %uv] OK / NO", over_room);
    else
        snprintf(status, sizeof status, "over: [%s] OK, SELECT others", pick[over_pick]);
}

/* Would the module chosen go over the budget, and cost more than what it replaces? Then ask:
 * limit the track's voices to what fits, load it anyway, or not (TYPE picks, OK, MENU). */
static int over_check(int s)
{
    const char *err;
    const struct mod_desc *d = pending >= 0 ? file_desc(pending, &err) : 0;
    unsigned lim = (unsigned)(mix[X_VOICES] + 0.5f), was, now, n;
    if (slot_kind[s] == MOD_MIDI || !d || d->kind != slot_kind[s])
        return 0;
    now = over_cost(s, d, lim);
    was = over_cost(s, slots[s].mem ? slots[s].desc : 0, lim);
    if (now <= COST_BUDGET || now <= was)
        return 0;
    for (n = lim - 1; n >= 1 && over_cost(s, d, n) > COST_BUDGET; n--)
        ;
    {   /* no engine, or a drone (what it costs with no notes is nearly all of it): no voices to give */
        const struct mod_desc *en = s == S_ENGINE ? d : slots[S_ENGINE].mem ? slots[S_ENGINE].desc : 0;
        over_room = en && !(en->flags & MOD_F_DRONE) ? n : 0;
    }
    over_pick = over_room ? 0 : 2;
    return 1;
}

static void commit_pending(void)
{
    int s = stage_slot(ui.focus), to;
    unsigned t;
    struct slot *sl;
    if (s < 0)
        return;
    if (pending == slots[s].file) {         /* the one loaded: the list closes, nothing loads (no BACK) */
        pending = -2, status[0] = 0;
        return;
    }
    if (!over_go && over_check(s)) {        /* the answer comes by TYPE, OK, MENU (act_on) */
        over_ask = 1;
        over_say();
        return;
    }
    over_go = 0;
    sl = &slots[s];
    t = (unsigned)(trk - tracks);           /* the track in hand: a send's (act's track_use), not the focus's */
    {
        char what[20];
        slot_words(what, sizeof what, t, (unsigned)s, "'s ");
        bk_slot(t, (unsigned)s, what);
        bk.swap = 1;
    }
    if (s == S_ENGINE)                      /* the sources go with the old module (BACK holds them) */
        smp_park(t);
    if (is_mfx((unsigned)s) && !sl->mem && pending >= 0)
        mfx_append(trk, (unsigned)s), trk->mfx_shown = (unsigned)s;   /* (`+ add`: after the others) */
    to = pending;                           /* (the file set by slot_change: the old one parked) */
    sl->nvalues = 0;                        /* defaults for the new one */
    pending = -2;
    {                                       /* a state keeping its module keeps its values; */
        unsigned j;                         /* one following the live: they were the old one's */
        for (j = 0; j < NSCENES; j++)
            if (!(scenes[j].has_file >> s & 1))
                scenes[j].nv[s] = 0, lanes_drop(&scenes[j].lanes, (unsigned)s);
        lanes_drop(&trk->lanes_, (unsigned)s);  /* and its knob moves (BACK has them) */
    }
    slot_change((unsigned)s, to);
    if (slot_kind[s] == MOD_MIDI)
        set_tempo(mix[X_TEMPO]);
    if (sl->file < 0 || sl->mem)            /* (not loaded: load_slot's reason stays, "out of module memory") */
        slot_words(status, sizeof status, t, (unsigned)s, " ");
    bk_note();
    song_edit(), track_changed(t);
}

/* Encoder k (0-3) on stage st's current four parameters; step: how far, in quarters of the
 * normal one (msdk/ui.h: UI_SLOW, UI_NORMAL, UI_FAST): 1 % of the range, 1/16 of an octave
 * for exponential ones; integers by 1 (by 4 fast, with more than 32 values). */
static int slot_is_seq(int s)
{
    return s == S_MIDI && slots[s].mem && !strcmp(slots[s].desc->name, "seq");
}

/* seq's third page edits its grid: the step, its note, what kind, and the length (up: twice
 * as long, the steps copied on, to make variations of; down: half). Turning steps it; a
 * state holds all of this, so a variation can be a state of the track. */
static void seq_set(unsigned i, float v)
{
    slots[S_MIDI].value[i] = v;
    slot_set(S_MIDI, i, v);
}

/* seq's length as it plays: 0 ("rec", the first take sets it) plays SEQ_OPEN */
static unsigned seq_len_of(const struct slot *sl)
{
    unsigned n = (unsigned)(sl->value[SEQ_LEN] + 0.5f);
    return n ? n : SEQ_OPEN;
}

/* The phrase capture makes seq's steps of (KEEP + REC, below): its notes on the track's
 * ticks from start, span ticks of them. */
#define PHRASE_MAX      256
static struct {
    uint32_t start, span;
    unsigned n;
    struct { uint32_t at, t_on, frames; uint8_t note, vel, open; } note[PHRASE_MAX];
} prt;
static unsigned beat_ticks(void);

/* seq's step lengths (its "step len"): msdk/steprate.h's list */

/* the phrase into seq's steps on the track worked on: seq loaded, its values set. The grid:
 * 1/16 if every note is on one, else 1/16T, else 1/32 (rounded); a gate from how long the
 * note sounded; an accent over the phrase's usual velocity, a chord as seq keeps one. */
static void phrase_steps(const char *what)
{
    static const unsigned infer[3] = { 13, 14, 15 };    /* 1/16, 1/16T, 1/32: steprate.h's indexes */
    float step_frames;
    unsigned g = 0, gt, ri, i, k, len, vel = 0, nv = 0, acc;
    int f = find_file("seq", MOD_MIDI);
    for (k = 0; k < 3 && !g; k++) {         /* the coarsest grid every note is on */
        for (i = 0; i < prt.n && prt.note[i].at % step_len_ticks[infer[k]] == 0; i++)
            ;
        if (i == prt.n)
            g = k + 1;
    }
    ri = infer[g ? g - 1 : 2];
    gt = step_len_ticks[ri];
    len = prt.span / gt;
    len = len < 1 ? 1 : len > SEQ_MAX ? SEQ_MAX : len;
    step_frames = gt * clk.tick_len;
    for (i = 0; i < prt.n; i++)             /* the usual velocity: the average */
        vel += prt.note[i].vel, nv++;
    vel = nv ? (vel + nv / 2) / nv : 90;
    acc = vel + 16;
    for (i = 0; i < 128; i++)               /* (seq plays held keys through) */
        if (keys_vel[i])
            midi_input(0x80, (uint8_t)i, 0), keys_vel[i] = 0;
    slots[S_MIDI].file = f, slots[S_MIDI].nvalues = 0;
    for (k = 0; k < NSCENES; k++)           /* the scenes' values were the generator's */
        scenes[k].nv[S_MIDI] = 0;
    swap_slot(S_MIDI);
    if (!slot_is_seq(S_MIDI))
        return;
    seq_set(SEQ_LEN, (float)len);
    seq_set(2, (float)ri);                  /* (seq's step len: steprate.h's index) */
    seq_set(7, (float)(vel < 1 ? 1 : vel > 127 ? 127 : vel));
    for (k = 0; k < len; k++) {
        unsigned lo = 128, hi = 0, gate = 1, a = 0, chord = 0;
        for (i = 0; i < prt.n; i++) {       /* the notes nearest this step */
            unsigned s = (prt.start + prt.note[i].at + gt / 2) / gt % len;
            if (s != k)                     /* (seq's step is the song position's: from 0) */
                continue;
            lo = prt.note[i].note < lo ? prt.note[i].note : lo;
            hi = prt.note[i].note > hi ? prt.note[i].note : hi;
            a |= prt.note[i].vel >= acc;
            if (prt.note[i].frames || !prt.note[i].open) {  /* quarters of a step, less one */
                float q = prt.note[i].frames / step_frames * 4;
                unsigned gq = q < 1.5f ? 0 : (unsigned)(q - 0.5f);
                gate = gq > 31 ? 31 : gq;
            } else
                gate = 3;                   /* still sounding at the end: all the step */
        }
        if (lo > 127)
            continue;                       /* a rest, as a new seq has */
        for (i = 0; i < prt.n; i++) {       /* a chord: within an octave over the lowest, or under the top */
            unsigned s = (prt.start + prt.note[i].at + gt / 2) / gt % len, n = prt.note[i].note;
            if (s != k || n == lo || n == hi)
                continue;
            if (n - lo <= 12)
                chord |= 1u << (n - lo - 1);
            else if (hi - n <= 12)
                chord |= 1u << (12 + hi - n - 1);
        }
        seq_set(SEQ_STEP + k, (float)(lo + 512u * a + 2048u * (gate & 3) + 2097152u * (gate >> 2 & 7)
                                      + (hi > lo ? 8192u * (hi + 1) : 0)));
        if (chord && SEQ_CHORD + k < slots[S_MIDI].nvalues)
            seq_set(SEQ_CHORD + k, (float)chord);
    }
    snprintf(status, sizeof status, "T%u %s: %u x %s%s", (unsigned)(trk - tracks) + 1, what, len,
             step_len_name[ri], "");
    song_edit(), track_changed((unsigned)(trk - tracks));
}

/* Capture (docs/FM1.md, instrument 1; PLAN 2.4's keep-last for notes): what the keys play
 * while the transport runs is kept, the last 128 notes a track, with no source or a seq.
 * KEEP + REC then makes the last phrase seq's steps at once, on an empty SOURCE or a seq with
 * nothing in it (a seq with steps keeps them: REC adds to them). The phrase: back from the
 * last note until a bar with no note, at most 4 bars, rounded up to 1, 2 or 4 whole bars
 * ending at the bar line after the last note; on the 1/16 grid (rounded), gates as played. */
#define CAP_N           128
static struct cap {
    unsigned n, head;
    struct { float at; uint32_t t_on, frames; uint8_t note, vel, open; } e[CAP_N];
} cap[NTRACKS];

/* the clock's position now, in ticks with the fraction. Not the track's: its 0 (pos0) moves
 * when it is launched again, and a note kept from before would land in the new phrase. */
static float cap_now(void)
{
    return (float)ui.beat_count * CLOCK_PPQN + (float)(ui.now - ui.beat_at) * CLOCK_PPQN / (float)ui.beat_len;
}

/* a kept note's place on track t now (ticks on the 1/16 grid); before the track's 0: none */
static int cap_at(unsigned t, float at, uint32_t *q)
{
    float r = at - (float)tracks[t].pos0;
    if (r < -3)                             /* (a note a little early for the 0: on it) */
        return 0;
    *q = (uint32_t)((r < 0 ? 0 : r) / 6 + 0.5f) * 6;
    return 1;
}

static void cap_note(unsigned st, unsigned d1, unsigned d2)
{
    struct cap *c = &cap[trk - tracks];
    unsigned i, k;
    if ((st & 0xF0) == 0x90 && d2) {
        if (!ui.running)
            return;
        k = c->head, c->head = (c->head + 1) % CAP_N, c->n += c->n < CAP_N;
        c->e[k].at = cap_now(), c->e[k].t_on = ui.now, c->e[k].frames = 0;
        c->e[k].note = (uint8_t)d1, c->e[k].vel = (uint8_t)d2, c->e[k].open = 1;
        return;
    }
    for (i = 0; i < c->n; i++) {            /* the newest open one of this note ends */
        k = (c->head + CAP_N - 1 - i) % CAP_N;
        if (c->e[k].open && c->e[k].note == d1) {
            c->e[k].open = 0, c->e[k].frames = ui.now - c->e[k].t_on;
            break;
        }
    }
}

/* the last phrase of track t into prt (start, span, notes on the 1/16 grid); its bars, 0: none */
static unsigned cap_phrase(unsigned t)
{
    struct cap *c = &cap[t];
    uint32_t bar = (host_time.meter ? host_time.meter : 4) * beat_ticks(), e, s, q, first, last;
    unsigned i, k, bars;
    if (!c->n)
        return 0;
    k = (c->head + CAP_N - 1) % CAP_N;
    if (!cap_at(t, c->e[k].at, &last))
        return 0;
    first = last;
    for (i = 1; i < c->n; i++) {            /* back to a bar with no note, or 4 bars */
        k = (c->head + CAP_N - 1 - i) % CAP_N;
        if (!cap_at(t, c->e[k].at, &q) || q > first || first - q >= bar || last - q >= 4 * bar)
            break;
        first = q;
    }
    e = (last / bar + 1) * bar;
    bars = (e - first / bar * bar) / bar;
    bars = bars <= 1 ? 1 : bars <= 2 ? 2 : 4;
    while (bars > 1 && bars * bar / 6 > SEQ_MAX)
        bars /= 2;
    s = e >= bars * bar ? e - bars * bar : 0;
    prt.start = s, prt.span = bars * bar, prt.n = 0;
    for (i = c->n; i-- > 0 && prt.n < PHRASE_MAX;) {     /* oldest first */
        k = (c->head + CAP_N - 1 - i) % CAP_N;
        if (!cap_at(t, c->e[k].at, &q) || q < s || q >= e)
            continue;
        prt.note[prt.n].at = q - s, prt.note[prt.n].t_on = c->e[k].t_on;
        prt.note[prt.n].frames = c->e[k].open ? ui.now - c->e[k].t_on : c->e[k].frames;
        prt.note[prt.n].note = c->e[k].note, prt.note[prt.n].vel = c->e[k].vel, prt.note[prt.n++].open = 0;
    }
    return prt.n ? bars : 0;
}

static unsigned cap_count(unsigned t) { return cap[t].n; }

static void capture_now(void)
{
    unsigned t = (unsigned)(trk - tracks), bars, i;
    char what[24];
    if (slots[S_MIDI].mem && !slot_is_seq(S_MIDI)) {
        snprintf(status, sizeof status, "T%u %s: no REC (seq records)", t + 1, slots[S_MIDI].desc->name);
        return;
    }
    for (i = 0; slot_is_seq(S_MIDI) && i < SEQ_MAX; i++)
        if (!((unsigned)mod_round(slots[S_MIDI].value[SEQ_STEP + i]) >> 7 & 3)) {
            snprintf(status, sizeof status, "T%u seq has steps: REC adds", t + 1);
            return;
        }
    bars = cap_phrase(t);
    if (!bars) {
        snprintf(status, sizeof status, "capture: nothing played");
        return;
    }
    {
        char was[20];
        snprintf(was, sizeof was, "T%u's capture", t + 1);
        bk_slot(t, S_MIDI, was);
    }
    snprintf(what, sizeof what, "captured %u bar%s", bars, bars > 1 ? "s" : "");
    phrase_steps(what);
    cap[t].n = cap[t].head = 0;
}

static unsigned seq_kind(unsigned c)        /* rest, note, accent, slide, both, tie */
{
    unsigned k = c >> 7 & 3;
    return k == 2 ? 5 : k ? 0 : 1 + !!(c & 512) + 2 * !!(c & 1024);
}

/* the status line for a chord step: its notes by hand ("C3 E3 G3 | E5 G5 C6"), as seq plays
 * them (modules/seq: the lowest + 12 bits over it, the top + 12 bits under it) */
static void seq_chord_status(unsigned i)
{
    struct slot *sl = &slots[S_MIDI];
    unsigned c = (unsigned)mod_round(sl->value[SEQ_STEP + i]), root = c & 127, top = (c >> 13 & 255) - 1, m = 0, b, n = 0;
    unsigned nt[2 * 12 + 2], hand2 = 0, k;
    if (c >> 7 & 3 || top > 127 || top == root)
        return;                             /* a rest, a tie, one note: the cell says it */
    if (top > root && SEQ_CHORD + i < sl->nvalues)
        m = (unsigned)mod_round(sl->value[SEQ_CHORD + i]);
    nt[n++] = root;
    for (b = 0; b < 12; b++)
        if (m >> b & 1 && root + b + 1 < top)
            nt[n++] = root + b + 1;
    hand2 = n;
    for (b = 12; b-- > 0; )                 /* the high hand, low to high */
        if (m >> (12 + b) & 1 && top - b - 1 > root + 12)
            nt[n++] = top - b - 1;
    nt[n++] = top;
    status[0] = 0;
    {                                       /* more notes than the track's voices: some go unheard */
        unsigned v = (unsigned)(mix[X_VOICES] + 0.5f);
        if (n > v && slots[S_ENGINE].mem)   /* (no engine: the notes go out by MIDI, all of them) */
            snprintf(status, sizeof status, "%u>%uv: ", n, v);
    }
    for (k = 0; k < n; k++) {
        size_t l = strlen(status);
        if (l + 8 >= sizeof status) {
            snprintf(status + l, sizeof status - l, " ..");
            break;
        }
        snprintf(status + l, sizeof status - l, "%s%s%d", k == hand2 && hand2 < n - 1 && top - root > 24 ? " | " : k ? " " : "",
                 key_names[nt[k] % 12], (int)(nt[k] / 12) - 1);
    }
}

/* Step entry (PLAN 2.4, D6, D13): on seq's step page the keys sound the step under the cursor;
 * stopped with REC lit (armed) they write it. A key, or keys together (a chord), are written
 * when the last is let go, with seq's rec gate, accent and slide, and the cursor moves on; keys
 * held while encoder 1 moves the cursor make the steps it comes to ties. Moving past a step
 * writes nothing (a new seq's steps are rests). Running, REC lit is a take: seq's own. */
static int step_page(void)
{
    return slot_is_seq(S_MIDI) && stage_slot(ui.focus) == S_MIDI && slots[S_MIDI].param_page == 2 && pending <= -2
           && !set_paged && !set_focus;
}

static int step_entry(void)
{
    return step_page() && !ui.running && rec_state(focus_track) == MOD_RS_ARMED;
}

/* seq's packing of a step (modules/seq): notes nt[0..n-1] (any order), kind (0 note, 2 tie),
 * with its rec gate, accent and slide; *chord: the step's chord bits */
static unsigned seq_pack(const uint8_t *nt, unsigned n, unsigned kind, unsigned *chord)
{
    const float *v = slots[S_MIDI].value;
    unsigned lo = 127, hi = 0, k, g = (unsigned)(v[4] + 0.5f);     /* rec gate, rec acc, rec slide */
    for (k = 0; k < n; k++)
        lo = nt[k] < lo ? nt[k] : lo, hi = nt[k] > hi ? nt[k] : hi;
    *chord = 0;
    for (k = 0; k < n; k++) {               /* within an octave over the lowest, or under the top */
        unsigned x = nt[k];
        if (x == lo || x == hi)
            continue;
        if (x - lo <= 12)
            *chord |= 1u << (x - lo - 1);
        else if (hi - x <= 12)
            *chord |= 1u << (12 + hi - x - 1);
    }
    return lo | kind << 7 | (v[5] > 0.5f ? 512u : 0) | (v[6] > 0.5f ? 1024u : 0) | 2048u * (g & 3) | 2097152u * (g >> 2 & 7)
           | (kind == 0 && hi > lo ? (hi + 1) << 13 : 0);
}

/* step i of the focused track's seq becomes the chord held (kind 0), or a tie of it (2) */
static void step_write(unsigned i, unsigned kind)
{
    unsigned chord, c = seq_pack(trk->se_note, trk->se_n, kind, &chord);
    if (!trk->se_copied) {                  /* the entry's first step: BACK's copy */
        char what[20];
        snprintf(what, sizeof what, "T%u's steps", focus_track + 1);
        bk_slot(focus_track, S_MIDI, what);
        trk->se_copied = 1;
    }
    if (slots[S_MIDI].value[SEQ_LEN] < 0.5f)    /* steps by hand: the length they're in, set */
        seq_set(SEQ_LEN, (float)SEQ_OPEN);
    if (SEQ_CHORD + i < slots[S_MIDI].nvalues)
        seq_set(SEQ_CHORD + i, (float)(kind ? 0 : chord));
    if (SEQ_TIME + i < slots[S_MIDI].nvalues)
        seq_set(SEQ_TIME + i, 0);           /* (on the step) */
    seq_set(SEQ_STEP + i, (float)c);
    song_edit(), track_changed((unsigned)(trk - tracks));
}

/* a key on the step page (after it has sounded): gathered while step entry is on */
static void step_key(const struct ui_action *a)
{
    unsigned len = seq_len_of(&slots[S_MIDI]), k;
    if (!step_entry()) {
        trk->se_n = trk->se_down = trk->se_written = 0;
        if (a->type == UI_NOTE_ON && step_page())
            status[0] = 0, seq_chord_status(trk->seq_cur);  /* the step's chord, to play against */
        return;
    }
    if (a->type == UI_NOTE_ON) {
        for (k = 0; k < trk->se_n && trk->se_note[k] != a->k; k++)
            ;
        if (k == trk->se_n && trk->se_n < sizeof trk->se_note)
            trk->se_note[trk->se_n++] = (uint8_t)a->k;
        trk->se_down++;
        return;
    }
    if (!trk->se_down || --trk->se_down)    /* the chord ends with its last key */
        return;
    len = len ? len : 1;
    trk->seq_cur = trk->seq_cur >= len ? 0 : trk->seq_cur;
    if (!trk->se_written)
        step_write(trk->seq_cur, 0);
    seq_chord_status(trk->seq_cur);
    {
        size_t l = strlen(status);
        char head[12];
        snprintf(head, sizeof head, "%u: ", trk->seq_cur + 1);
        if (l + strlen(head) < sizeof status && fb_text_width(status, 1) + fb_text_width(head, 1) <= W - 8)
            memmove(status + strlen(head), status, l + 1), memcpy(status, head, strlen(head));
    }
    trk->seq_cur = (trk->seq_cur + 1) % len;
    trk->se_n = trk->se_written = 0;
}

static int all_rests_of(const struct slot *sl)
{
    unsigned i;
    for (i = 0; i < SEQ_MAX && SEQ_STEP + i < sl->nvalues; i++)
        if (((unsigned)mod_round(sl->value[SEQ_STEP + i]) >> 7 & 3) != 1)
            return 0;
    return 1;
}

static void seq_turn(unsigned k, int d)
{
    struct slot *sl = &slots[S_MIDI];
    unsigned len = seq_len_of(sl), open = sl->value[SEQ_LEN] < 0.5f, i, c;
    static uint32_t len_at;
    trk->seq_cur = trk->seq_cur >= len ? 0 : trk->seq_cur;
    if (k == 0) {
        if (d > 0 && trk->se_down && step_entry()) {   /* keys held: their chord, then ties */
            int j;
            if (!trk->se_written)
                step_write(trk->seq_cur, 0), trk->se_written = 1;
            for (j = 0; j < d; j++)
                trk->seq_cur = (trk->seq_cur + 1) % len, step_write(trk->seq_cur, 2);
            snprintf(status, sizeof status, "%u: tie", trk->seq_cur + 1);
            return;
        }
        trk->seq_cur = (unsigned)((int)trk->seq_cur + d + (int)len) % len;
        status[0] = 0;
        seq_chord_status(trk->seq_cur);
        return;
    }
    i = SEQ_STEP + trk->seq_cur, c = (unsigned)mod_round(sl->value[i]);
    if (open && k < 3)                      /* a step by hand: the length it is in, set (step_write) */
        seq_set(SEQ_LEN, (float)SEQ_OPEN);
    if (k == 1) {                           /* a note from a rest, then by semitones */
        int n = (int)(c & 127) + d;
        if (c >> 7 & 3)
            c = 60 | (c & 0xE01800);     /* its gate kept */
        else {                              /* a chord's top moves with it: the shape kept */
            unsigned t = c >> 13 & 255, r = (unsigned)(n < 0 ? 0 : n > 127 ? 127 : n);
            int t2 = (int)t + (int)r - (int)(c & 127);
            if (t && (t2 < 1 || t2 > 128))
                r = c & 127;                /* the top would leave the keys: no move */
            else if (t)
                c = (c & ~(255u << 13)) | (unsigned)t2 << 13;
            c = (c & ~127u) | r;
        }
        seq_set(i, (float)c);
        seq_chord_status(trk->seq_cur);
    } else if (k == 2) {
        int t = (int)seq_kind(c) + d;
        t = t < 0 ? 0 : t > 5 ? 5 : t;
        c &= ~(unsigned)(0x180 | 512 | 1024);
        c |= t == 0 ? 128u : t == 5 ? 256u : (t == 2 || t == 4 ? 512u : 0) | (t >= 3 ? 1024u : 0);
        seq_set(i, (float)c);
    } else if ((int32_t)(ui.now - len_at) >= 0) {   /* a detent at a time: not 8 to 64 in one flick */
        len_at = ui.now + UI_RATE * 3 / 10 + 1;
        if (open && d > 0) {                /* "rec" up: a length to write steps in */
            seq_set(SEQ_LEN, (float)SEQ_OPEN);
            snprintf(status, sizeof status, "%u steps", SEQ_OPEN);
        } else if (open) {
        } else if (d > 0 && len * 2 <= SEQ_MAX) {
            for (i = 0; i < len; i++) {
                if (SEQ_CHORD + len + i < sl->nvalues)
                    seq_set(SEQ_CHORD + len + i, sl->value[SEQ_CHORD + i]);
                if (SEQ_TIME + len + i < sl->nvalues)
                    seq_set(SEQ_TIME + len + i, sl->value[SEQ_TIME + i]);
                seq_set(SEQ_STEP + len + i, sl->value[SEQ_STEP + i]);
            }
            seq_set(SEQ_LEN, (float)(len * 2));
            snprintf(status, sizeof status, "%u steps: the first %u copied on", len * 2, len);
        } else if (d < 0 && len >= 2) {
            seq_set(SEQ_LEN, (float)(len / 2));
            snprintf(status, sizeof status, "%u steps", len / 2);
        } else if (d < 0 && all_rests_of(sl)) {     /* below 1, empty: "rec" again */
            seq_set(SEQ_LEN, 0);
            snprintf(status, sizeof status, "length rec: set by the first take");
        }
    }
}


/* a knob's detent on a parameter: by ratio on an exponential one, by 1 (or 4 fast) on whole
 * numbers, else a share of the range (step: UI_SLOW, UI_NORMAL, UI_FAST) */
static float knob_step(const struct mod_param *p, float v, int d, unsigned step)
{
    if (p->curve == MOD_EXP) {
        float f = step <= UI_SLOW ? 1.0108893f : step >= UI_FAST ? 1.1892071f : 1.0442738f;  /* 2^(1/64, 1/16, 1/4) */
        float c = time_offset(p);
        v = (v + c) * (d > 0 ? f : 1.0f / f) - c;
    } else if (p->curve == MOD_INT)
        v = (float)((int)(v + (v < 0 ? -0.5f : 0.5f)) + d * (step >= UI_FAST && p->max - p->min >= 32 ? 4 : 1));
    else
        v += d * (p->max - p->min) * (float)step / 400.0f;
    return v < p->min ? p->min : v > p->max ? p->max : v;
}

/* The master's pages as the screen sees them: its own parameters, then DY_LEVEL, DY_RETURN (the
 * set's, from mix[]) and the chooser; their values as now; the chooser's words */
static struct mod_param dyn_params[NDYN];
static const float *dyn_values(void)
{
    static float v[NDYN];
    if (!dyn_params[0].name[0]) {
        static const struct mod_param part = { "part", "", 0, DY_PARTS - 1, 0, MOD_INT };
        memcpy(dyn_params, master_params, sizeof master_params);
        dyn_params[DY_LEVEL] = mix_params[X_MASTER], dyn_params[DY_RETURN] = mix_params[X_FXB];
        dyn_params[DY_PART] = part;
    }
    memcpy(v, master_v, sizeof master_v);
    v[DY_LEVEL] = mix[X_MASTER], v[DY_RETURN] = mix[X_FXB], v[DY_PART] = (float)dyn_part;
    return v;
}
static const char *dyn_label(unsigned i, float x)
{
    unsigned v = (unsigned)(x + 0.5f);
    return i == DY_PART && v < DY_PARTS ? dyn_part_name[v] : 0;
}

/* a knob on the master's page shown: k 0 TYPE, 1-4 the encoders */
static void master_turn(unsigned k, int d, unsigned step)
{
    int i;
    if (!master_page())
        return;
    i = master_cells_now()[k];
    if (i < 0)
        return;
    if (i == DY_PART) {                     /* the chooser: a part, stopping at the ends */
        int n = (int)dyn_part + (d > 0 ? 1 : -1);
        dyn_part = (unsigned)(n < 0 ? 0 : n >= DY_PARTS ? DY_PARTS - 1 : n);
        return;
    }
    if (i == DY_LEVEL || i == DY_RETURN) {  /* the set's own, on this page too */
        unsigned x = i == DY_LEVEL ? X_MASTER : X_FXB;
        mix[x] = knob_step(&mix_params[x], mix[x], d, step);
        song_edit();
        return;
    }
    master_v[i] = knob_step(&master_params[i], master_v[i], d, step);
    if (master_params[i].curve == MOD_LIN && fabsf(master_v[i]) < 0.05f)
        master_v[i] = 0;                    /* a dB knob passing 0 rests there: flat is flat */
    song_edit();
}

/* MIX's parameters with the track's four after them, and their values as now */
static struct mod_param mixv_params[NMIXV];
static const char *mixv_short[NMIXV];
/* The name page's knobs (docs/design/2026-11-25-song-names-design.md): each offers ten
 * words, the song's own first (as it was loaded, saved or named), then nine of its list picked by
 * the song: by its id, or an unsaved song's seed. The same ten each visit, so a song's names are
 * few enough to know by turning. */
static char name_base[NAME_LEN];            /* the name the knobs start from */
static unsigned name_base_gen = ~0u;        /* the load it was taken at (load_gen) */
static uint32_t name_seed;                  /* an unsaved song's (name_pick's), 0 none yet */
static void name_word(const char *name, unsigned side, char w[NAME_LEN])
{
    char a[NAME_LEN] = "", b[NAME_LEN] = "";
    sscanf(name, "%15s %15s", a, b);
    snprintf(w, NAME_LEN, "%s", side ? b : a);
}
static uint32_t song_seed(void)
{
    if (patch < SONG_MAX && song_id[patch])
        return song_id[patch] * 2654435761u;
    if (!name_seed)
        name_seed = ((uint32_t)TSCL ^ ui.now ^ (patch << 8)) | 1;
    return name_seed;
}
static void name_base_take(void)            /* the song as it is now: the knobs' first words */
{
    snprintf(name_base, sizeof name_base, "%s", song_name);
    name_base_gen = load_gen;
}
static const char *name_offered(unsigned side, unsigned k)
{
    static char base[2][NAME_LEN];
    uint8_t row[NAME_SHOWN];
    unsigned i, n = 0;
    side &= 1;
    if (name_base_gen != load_gen)          /* another song since: its name, a fresh seed */
        name_seed = 0, name_base_take();
    name_word(name_base, side, base[side]);
    if (base[side][0] && n++ == k)
        return base[side];
    name_row(song_seed() ^ (side ? 0x5bd1e995u : 0), side, row);
    for (i = 0; i < NAME_SHOWN; i++)
        if (!name_same(name_words[side][row[i]], base[side]) && n++ == k)
            return name_words[side][row[i]];
    return "-";
}
/* another song's name already (a short form stands for one song) */
static int name_taken(const char *name)
{
    unsigned k;
    for (k = 1; k < SONG_MAX; k++)
        if (k != patch && (patch_exists(k) || song_in(k, 1)) && name_same(song_names[k], name))
            return 1;
    return 0;
}
/* the song's name as the knobs' positions (NAME_SHOWN: a word not offered, or none) */
static float name_v[2];
static void name_read(void)
{
    char w[NAME_LEN];
    unsigned side, i;
    for (side = 0; side < 2; side++) {
        name_word(song_name, side, w);
        for (i = 0; i < NAME_SHOWN && !(w[0] && name_same(name_offered(side, i), w)); i++)
            ;
        name_v[side] = (float)i;
    }
}
static float *track_value(unsigned x)
{
    if (x == X_NAME1 || x == X_NAME2)
        return name_read(), &name_v[x - X_NAME1];
    return x == X_TLEVEL ? &trk->level : x == X_TSEND ? &trk->send : x == X_TSEND2 ? &trk->send2 : &trk->pan;
}

static const float *mixv_values(void)
{
    static const struct mod_param tp[NMIXV - NMIX] = {
        { "level", "%", 0, 100, 100, MOD_INT }, { "send A", "%", 0, 100, 0, MOD_INT },
        { "send B", "%", 0, 100, 0, MOD_INT }, { "pan", "", -100, 100, 0, MOD_INT },
        { "word 1", "", 0, NAME_SHOWN - 1, 0, MOD_INT }, { "word 2", "", 0, NAME_SHOWN - 1, 0, MOD_INT },
    };
    static float v[NMIXV];
    unsigned x;
    if (!mixv_params[0].name[0]) {
        memcpy(mixv_params, mix_params, sizeof mix_params);
        memcpy(mixv_params + NMIX, tp, sizeof tp);
        memcpy(mixv_short, mix_short, sizeof mix_short);
    }
    memcpy(v, mix, sizeof mix);
    for (x = NMIX; x < NMIXV; x++)
        v[x] = *track_value(x);
    return v;
}

/* The knob turned last on a stage page (its module too): a target's first offer from none, so an
 * LFO is aimed by touching the knob, then one turn of its "to" (the user had never used the LFOs:
 * the list was the only way, a detent a parameter through every slot). */
static unsigned last_knob;
static const struct mod_desc *last_knob_desc;
static unsigned to_step(unsigned v, int d)
{
    static unsigned offered;                /* the offer just taken: a detent back is none again (a */
    if (v && v == offered && d < 0)         /* turn back is the way back; it went to the target */
        return offered = 0;                 /* before the offer in the list, 2026-11-18) */
    offered = 0;
    if (!v && d > 0 && lfo_valid(last_knob) && slots[tgt_slot(last_knob)].desc == last_knob_desc
            && tgt_offered(tgt_slot(last_knob), tgt_param(last_knob)))
        return offered = last_knob;
    return lfo_step(v, d > 0 ? 1 : -1);
}

#include "lanes.h"                       /* knob moves recorded on a seq track */

static void turn(unsigned st, unsigned k, int d, unsigned step)
{
    const struct mod_param *p;
    float v, v0, *val;
    unsigned i;
    int s = stage_slot(st);
    int mixp = s < 0 || set_paged;         /* the track MIX or the set's pages (over any stage: not s's) */
    morph_finish();                         /* a knob: the glide's end, then the change */
    if (mixp) {
        int x = mix_cell(k);
        if (k == 0 && moves_line()) {       /* the lanes line: encoder 1 picks a lane */
            moves_turn(d);
            return;
        }
        if (x < 0)
            return;
        i = (unsigned)x;
        if (i >= NMIX) {                    /* the track's level, sends, pan */
            mixv_values();
            p = &mixv_params[i], val = track_value(i);
        } else
            p = &mix_params[i], val = &mix[i];
    } else {
        struct slot *sl = &slots[s];
        if (slot_is_seq(s) && sl->param_page == 2) {
            seq_turn(k, d), track_changed((unsigned)(trk - tracks));
            return;
        }
        int c = slot_cell(sl, k);
        const struct mod_pick *pk = sl->mem && k >= 1 && k < 4 ? slot_pick(sl) : 0;
        if (!sl->mem || c < 0)
            return;
        if (pk && pk->map[3 * pick_choice(sl, pk) + k - 1] == MOD_PICK_ALL) {
            unsigned ch;                    /* "all": each choice's, by the same detents */
            for (ch = 0; ch < pk->n; ch++) {
                unsigned e = pk->map[3 * ch + k - 1];
                if (e < sl->nvalues)
                    sl->value[e] = knob_step(&sl->desc->params[e], sl->value[e], d, step), slot_set((unsigned)s, e, sl->value[e]);
            }
            last_knob = tgt((unsigned)s, (unsigned)c), last_knob_desc = sl->desc;
            track_changed((unsigned)(trk - tracks));
            return;
        }
        i = (unsigned)c, p = &sl->desc->params[i], val = &sl->value[i];
        if (ui.no_down && lane_no_turn((unsigned)s, i))
            return;                         /* NO held: that knob's moves cleared */
        if (!(k == 0 && slot_pick(sl)))     /* (a pick page's chooser isn't a sound to aim at) */
            last_knob = tgt((unsigned)s, i), last_knob_desc = sl->desc;
    }
    v = v0 = *val;
    if (mixp && (i == X_NAME1 || i == X_NAME2)) {  /* a word of the name: round its ten */
        unsigned side = i - X_NAME1, n[2], tries;
        char nm[NAME_LEN];
        name_read();
        n[0] = (unsigned)name_v[0], n[1] = (unsigned)name_v[1];
        if (n[side] >= NAME_SHOWN)          /* (no word yet: the first turn lands on an end) */
            n[side] = d > 0 ? NAME_SHOWN - 1 : 0;
        if (n[1 - side] >= NAME_SHOWN)      /* (no name yet: the other word its first) */
            n[1 - side] = 0;
        n[side] = (n[side] + NAME_SHOWN * 8 + (unsigned)(d % (int)NAME_SHOWN)) % NAME_SHOWN;
        for (tries = 0; tries < NAME_SHOWN; tries++) {  /* another song's pair: on past it */
            snprintf(nm, sizeof nm, "%s %s", name_offered(0, n[0]), name_offered(1, n[1]));
            if (!name_taken(nm))
                break;
            n[side] = (n[side] + NAME_SHOWN + (d > 0 ? 1u : NAME_SHOWN - 1)) % NAME_SHOWN;
        }
        if (tries == NAME_SHOWN) {
            snprintf(status, sizeof status, "name: every pair taken");
            return;
        }
        snprintf(song_name, sizeof song_name, "%s", nm);
        song_edit();
        snprintf(status, sizeof status, "name: %s  KEEP saves", song_name);
        return;
    }
    if (mixp && (i == X_L1TO || i == X_WHL_TO || i == X_PRS_TO)) {
        unsigned m;                         /* a source's target: */
        for (m = 0; m < NMSRC && msrc_to[m] != i; m++)
            ;
        *val = (float)to_step((unsigned)(v + 0.5f), d);   /* the knob touched last, then the list */
        snprintf(status, sizeof status, "%s: %s", msrc_name[m], lfo_target_name((unsigned)*val, 1));
        return;
    }
    if (mixp && i == X_VOICES && one_voice(&slots[S_ENGINE])) {
        snprintf(status, sizeof status, "%.9s is one voice", slots[S_ENGINE].desc->name);
        return;                             /* (the track's own count kept for the next engine) */
    }
    v = knob_step(p, v, d, step);
    *val = v;
    if (v != v0 && (mixp ? !set_paged && (i == X_SRC || i == X_VOICE || i == X_FXA || i == X_L1AMT || i == X_L1RATE
                                          || i == X_PGM)
                         : !(pflags(slots[s].desc, i) & MOD_P_NO_STATE)))
        track_changed((unsigned)(trk - tracks));    /* what a state keeps (the set's: not) */
    if (mixp) {
        if (i == X_TEMPO && clk.source == CLK_INT) {
            if (tempo_try())
                set_tempo(v), tempo_after();
            else
                *val = v0;
        }
        else if (i == X_VOICES && slots[S_ENGINE].mem && slots[S_ENGINE].desc->flags & MOD_F_MONO) {
            if (v != v0)                    /* instances (a polyphonic engine's limit needs none), */
                reload_due = ui.now + UI_RATE / 2 + 1;  /* made when the knob has rested: each step */
        }                                   /* was all five tracks remade (2026-11-16) */
        else if (i == X_SEED)
            reload_due = ui.now + UI_RATE / 2 + 1;  /* heard when the knob has rested */
        else if (i == X_BEND)
            bend_send();
        else if (i == X_MOUT || i == X_MOUT_CH) {   /* the notes out end where they began */
            float now = *val;
            *val = v0;
            out_off();
            *val = now;
        } else if (i == X_LOCAL) {          /* what was begun the old way ends now */
            float now = *val;
            int remote = now > LOCAL_ON + 0.5f || v0 > LOCAL_ON + 0.5f;
            unsigned n, t;
            *val = LOCAL_ON;                /* so route lets the note-offs through */
            for (t = 0; t < NTRACKS; t++) {
                track_use(t);
                if (now < LOCAL_ON - 0.5f || now > LOCAL_ON + 0.5f)
                    for (n = 0; n < 128; n++)
                        if (sounding[n] || sound_vel[n])
                            route(0x80, n, 0);
                if (remote) {               /* the keys out, meant the other way */
                    out_off();
                    memset(trk->key_on_, 0, sizeof trk->key_on_);
                }
            }
            track_use(focus_track);
            *val = now;
        }
        else if (i == X_DISK) {
            if ((v > 0.5f) != (msc.unit != 0))
                shuttle_disk(v > 0.5f);
        } else if (i == X_USB) {
            usb_auto_set(v > 0.5f);
            settings_due = ui.now + UI_RATE * 2 + 1;
        } else if (i >= X_GLOBAL && i < NMIX)   /* (not the track's level, sends, pan: numbered */
            settings_due = ui.now + UI_RATE * 2 + 1;    /* after; the song's) written when the knob has rested */
    } else {
        if (slot_kind[s] == MOD_MIDI && (int)i == slot_tempo(s) && !tempo_try()) {
            *val = v0;                      /* (the loops' lock: asked) */
            return;
        }
        slot_set(s, i, v);
        if (slot_kind[s] == MOD_MIDI && (int)i == slot_tempo(s))
            set_tempo(v), tempo_after();    /* Shuttle's, and the other MIDI slot's */
        lane_turned((unsigned)s, i, v);
    }
}

/* shift + TYPE: the stage's level, in MIX */
static void level(unsigned st, int d)
{
    unsigned i = stage_level[st];
    float v;
    morph_finish();
    v = mix[i] + d;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (v != mix[i])
        track_changed((unsigned)(trk - tracks));    /* (a stage's level is the state's) */
    mix[i] = v;
    snprintf(status, sizeof status, "%s level %u%%", stage_name[st], (unsigned)(mix[i] + 0.5f));
}

static void deck_view_patch(struct shuttle_view *v);     /* (build.h) */
static const char *list_held_text(void);  /* (actions.h: the lists a song is in, KEEP held) */
static unsigned list_target(void);        /* (actions.h: the song the list keys mean) */
static int rec_has_loop(unsigned t);       /* (looper.h) */
#include "view.h"                        /* the screen's view of Shuttle (screen.h draws it) and the console text */

#include "bounce.h"                       /* bounce and the loop engine (before the actions: NO calls one off) */
#include "looper.h"                       /* the AUX looper */
#include "loopdisk.h"                     /* the song's audio on the disk */
#include "samples.h"                      /* the sample service: sources for sample modules (ABI 2.2) */
#include "build.h"                        /* a song built behind the one playing (the background deck) */
#include "labsample.h"                    /* a sample into the pool over SysEx: a lab tool */
#include "source.h"                       /* a sample module's SOURCE page and the chop flow */
#include "actions.h"                     /* the panel's actions (ui.h decides the gesture, act() does it) */

/* Start: the disk, the modules, the setup, the audio. */
#include "snapshot.h"                    /* what a crash leaves: the set as text in RAM, a line at a time */
static void power_last(void);            /* (below: the power-off question) */

/* Back from the launcher's menu as it was (sdk/resume.h; app.h's app_back has set up the board,
 * panel, keys and disk again): the audio as at start, the disk's FAT read again (the computer may
 * have written it meanwhile; the module files already loaded stay), the USB setting, the whole
 * screen drawn again. The set, the transport and the modules are as they were. */
static void shuttle_back(void)
{
    audio_start_dma(report);
    f_unmount("1:");
    f_mount(&fs, "1:", 1);
    if (mix[X_USB] > 0.5f || !home_internal())
        usb_auto_set(1);
    fb_invalidate();
    screen_reset();
}

static void shuttle_start(void)
{
    unsigned i, s;
    memset(decks, 0, sizeof decks);         /* (NOINIT: the tracks start as zeros, as they did as statics) */
    crash_at = snap_flag == SNAP_CRASHED ? mod_at : 0;  /* whose code the crash was in (0: Shuttle's) */
    mod_at = 0;

    BOOT_STEP(1);
    text_init(text_mem, sizeof text_mem);   /* (before anything reads a song: RECOVER's at the start) */
    app_begin();
    splash_show();
    BOOT_STEP(7);
#ifdef _TMS320C6X
    /* the stock app's DDR, free in our image (PLATFORM.md), in whole chunks: 0x01410000 ends 46 KB
     * below the flashed loader at 0xC141B480 (the pool rounded down to it anyway; said here) */
    pool_init((void *)0xC0000000u, 0x01410000u);
    {
        extern char __app_end[];            /* the end of .noinit (sdk/gcc/app.ld) */
        uint32_t low = ((uint32_t)__app_end + 0x1FFFFFu) & ~0xFFFFFu;   /* 1 MB or more for malloc */
#ifdef __GNUC__
        extern char *app_heap_end;          /* sdk/gcc/start.c: malloc stays below the pool */
        app_heap_end = (char *)low;
#endif
        mod_pool_init(low);
    }
#else
    {
        static uint8_t *mem;
        uint32_t n = 20u << 20;
        if (!mem)
            mem = malloc(n);
        pool_init(mem, mem ? n : 0);
    }
#endif
    for (s = 0; s < NMIX; s++)
        mix[s] = mix_params[s].def;
    hosts_init();
    for (i = 0; i < NTRACKS; i++)
        for (s = 0; s < NSLOTS; s++)
            tracks[i].slots_[s].file = -1;
    for (i = 0; i < NTRACKS; i++)
        tracks[i].level = 100, tracks[i].send = 0, tracks[i].send2 = 0, tracks[i].midi_ch = i + 1, tracks[i].gain = 1,
        tracks[i].state_due = -1, tracks[i].vlim = mix_params[X_VOICES].def,
        tracks[i].src_ = mix_params[X_SRC].def, tracks[i].voice_ = mix_params[X_VOICE].def,
        tracks[i].fxa_ = mix_params[X_FXA].def, tracks[i].bend_ = mix_params[X_BEND].def, tracks[i].swoff_ = 0,
        tracks[i].fade_ = 0, tracks[i].duck_ = 0, tracks[i].duck_g = 1;
    for (i = 0; i < NTRACKS; i++)
        lfo_defaults(tracks[i].lfo);
    home_find();                            /* Shuttle's folder (sdk/launch.h) */
    if (!home_internal())                   /* on a stick: the port is the stick's, whatever `usb` says, */
        usb_auto_set(1), stick_up();        /* and the stick up before anything is read from it */
    scan();
    patch_scan();
    loops_stick();                          /* (a stick in: new takes numbered past its files) */
    stick_was = stick_in();                 /* (what the scan saw is no news to stick_watch) */
    splash_step();
    BOOT_STEP(8);
    for (i = X_GLOBAL; i < NMIX; i++)
        mix[i] = mix_params[i].def;
    settings_load();
    keys_default();
    settings_find();
    if (!set_blk && !msc.mounted)           /* none yet, or the old short one: one block now */
        settings_save();                    /* (the start-up: silent anyway) */
    reload_disk_hook = shuttle_disk_sysex;
#if defined(_TMS320C6X) && defined(LAB)
    reload_ram_hook = lsmp_ram, lab_app_command = lsmp_command;
#endif
    for (i = 0; i < 16; i++)
        mpe[i].note = -1;
    if (mix[X_DISK] > 0.5f)                 /* the unit's: before the computer looks */
        msc_take();
    if (!home_internal())
        mix[X_USB] = 1;                     /* (Shuttle's folder on a stick: auto, as it is) */
    else if (mix[X_USB] > 0.5f) {
        usb_auto_set(1);
        stick_wait();                       /* a stick in at start: for its loops */
    }
    reload_leave_hook = recover_final;
    resume_hook = shuttle_back;
    power_off_hook = power_last;            /* (the question, then recover_final) */
    if (snap_recover()) {
        song_edit();
        crash_skip();
    } else if (!cfg_load(CFG_PATH))         /* no SHUTTLE.CFG: a first sound */
        slots[S_ENGINE].file = first_engine();
    {
        FILINFO fi;
        rec_setup();
        recover_asked = !song_dirty && (rec_addr[0] ? rec_room(REC_HALF + 1) && rec_read(rec_text, rec_cap) > 0
                                                    : f_stat(RECOVER_PATH, &fi) == FR_OK);
        rec_done();
    }
    key_land();
    font_unpack();
    font_tables();
    files_load();
    deck_init();                            /* (deck.h: the background deck empty) */
    warm_starts();
    load_all();
    list_land(patch, 0);                    /* the boot's or the crash's song: MEMORY at the next */
    splash_step();
    BOOT_STEP(9);
    clock_set_source((unsigned)(mix[X_CLOCK] + 0.5f));
    clk.running = 0, clk.pos = 0;           /* stopped, at bar 1 (sdk/clock.h starts running): sound */
    set_tempo(mix[X_TEMPO]);                /* when asked (TAP + SAVE, the leader's start), never by a restart alone */
    ui.focus = ST_VOICE;
    {
        static const uint8_t bit[5] = { S_MIDI, 5, S_ENGINE, S_FX1, S_MIX };
        ui.stage_bit = bit;
    }
    ui.running = clk.running;
    audio_start_dma(report);
    BOOT_STEP(11);
    fill(0, 0, W, H, C_BLACK);
    fb_invalidate();                        /* the panel: whatever was drawn before */
    screen_reset();
#ifdef FB_DMA
    app_idle_hook = shuttle_idle;              /* the next band while waiting for a block */
#endif
    BOOT_STEP(12);
}

#ifdef LAB_HOTCOLD
/* A lab build only: each render or process runs twice, the first on a copy (caches as they
 * come), the second for real (its code and state just used): the difference is what the
 * caches cost, the most a longer block could save. The sound is wrong (time runs twice). */
#define HC_TWICE(call_scratch, call_real) do { uint32_t t0_ = TSCL; call_scratch; \
    uint32_t t1_ = TSCL; call_real; hc_hot += TSCL - t1_; hc_cold += t1_ - t0_; } while (0)
static float hc_l[BLOCK_FRAMES], hc_r[BLOCK_FRAMES];
#else
#define HC_TWICE(call_scratch, call_real) call_real
#endif

/* An effect sleeps when nothing has gone in or come out for longer than any of them
 * remembers (grains keeps 3 s, delay 1.5 s), so no echo still on its way is lost; the first
 * block with sound in wakes it, its state as it was (silent). -74 dBFS, as a voice's. */
#define FX_SLEEP        (MOD_RATE * 7 / 2 / BLOCK_FRAMES)  /* 3.5 s of blocks */
#define FX_QUIET        2e-4f
static float block_peak(const float *l, const float *r)
{
    float pk = 0;
    unsigned i;
    for (i = 0; i < BLOCK_FRAMES; i++)
        pk = fmaxf(pk, fabsf(l[i]) + fabsf(r[i]));
    return pk;
}
static int fx_asleep(struct slot *sl, const float *l, const float *r)
{
    if (!(block_peak(l, r) < FX_QUIET))
        sl->quiet = 0;
    return sl->quiet >= FX_SLEEP;
}
static void fx_out(struct slot *sl, const float *l, const float *r)
{
    if (!(block_peak(l, r) < FX_QUIET))
        sl->quiet = 0;
    else if (sl->quiet < FX_SLEEP)
        sl->quiet++;
}

/* A baked bus hushed after a bounce (bounce.h: bus_hush) */
/* Before the sends run (the copies the tracks sent): a send into a hushed bus opens it */
static void bus_hush_in(const float *sl, const float *sr, const float *bl, const float *br)
{
    if (bnc_fading)                         /* (the sources' own sends, fading out with them) */
        return;
    if (bus_hush[0] && !(block_peak(sl, sr) < FX_QUIET))
        bus_hush[0] = 0;
    if (bus_hush[1] && !(block_peak(bl, br) < FX_QUIET))
        bus_hush[1] = 0;
}
/* After: the returns at their gain, gliding over the block */
static void bus_hush_out(float *sl, float *sr, float *bl, float *br)
{
    unsigned b, i;
    for (b = 0; b < 2; b++) {
        float *l = b ? bl : sl, *r = b ? br : sr, want, g0 = bus_g[b], dg;
        if (bus_hush[b] && tracks[b].slots_[S_FX2].quiet >= FX_SLEEP)
            bus_hush[b] = 0;                /* rung out: nothing left to hide */
        want = bus_hush[b] ? 0.0f : 1.0f;
        if (g0 == 1 && want == 1)
            continue;
        dg = (want - g0) / BLOCK_FRAMES;
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float g = g0 + dg * (float)(i + 1);
            l[i] *= g, r[i] *= g;
        }
        bus_g[b] = want;
    }
}

/* Effect slot s of the track worked on, in place; its level is its wet share. */
static void fx_run(unsigned s, float *l, float *r)
{
    static float dl[BLOCK_FRAMES], dr[BLOCK_FRAMES];
    float w = mix[X_FXA] / 100.0f;
    uint32_t t_slot;
    unsigned i;
    if (!slots[s].mem || ui.bypass & 1u << s || fx_asleep(&slots[s], l, r))
        return;                             /* asleep: the quiet block goes on as it is */
    memcpy(dl, l, BLOCK_FRAMES * sizeof *l), memcpy(dr, r, BLOCK_FRAMES * sizeof *r);
    t_slot = TSCL;
    IN_SLOT(s, HC_TWICE((memcpy(hc_l, l, sizeof hc_l), memcpy(hc_r, r, sizeof hc_r), slots[s].desc->process(slots[s].mem, hc_l, hc_r, BLOCK_FRAMES)),
             slots[s].desc->process(slots[s].mem, l, r, BLOCK_FRAMES)));
    slot_cyc[s] += TSCL - t_slot;
    if (!block_ok(l, r)) {              /* the dry block goes on; the effect restarts */
        memcpy(l, dl, BLOCK_FRAMES * sizeof *l), memcpy(r, dr, BLOCK_FRAMES * sizeof *r);
        slot_revive(s);
        return;
    }
    fx_out(&slots[s], l, r);
    if (w < 1.0f)
        for (i = 0; i < BLOCK_FRAMES; i++)
            l[i] = dl[i] + w * (l[i] - dl[i]), r[i] = dr[i] + w * (r[i] - dr[i]);
}

/* A send: what the tracks sent, in; only the effect, out, at its return. Bypassed or empty,
 * nothing: the tracks' dry sound never left them. */
static void send_run(float *l, float *r)
{
    struct slot *sl = &slots[S_FX2];
    float w = mix[X_FXB] / 100.0f;
    uint32_t t_slot;
    unsigned i;
    if (!sl->mem || ui.bypass & 1u << S_FX2 || fx_asleep(sl, l, r)) {
        memset(l, 0, BLOCK_FRAMES * sizeof *l), memset(r, 0, BLOCK_FRAMES * sizeof *r);
        return;
    }
    if (sl->mix_i >= 0)
        w *= sl->value[sl->mix_i] / 100.0f;
    t_slot = TSCL;
    IN_SLOT(S_FX2, HC_TWICE((memcpy(hc_l, l, sizeof hc_l), memcpy(hc_r, r, sizeof hc_r), sl->desc->process(sl->mem, hc_l, hc_r, BLOCK_FRAMES)),
             sl->desc->process(sl->mem, l, r, BLOCK_FRAMES)));
    slot_cyc[S_FX2] += TSCL - t_slot;
    if (!block_ok(l, r)) {                  /* the effect restarts */
        memset(l, 0, BLOCK_FRAMES * sizeof *l), memset(r, 0, BLOCK_FRAMES * sizeof *r);
        slot_revive(S_FX2);
        return;
    }
    fx_out(sl, l, r);
    for (i = 0; i < BLOCK_FRAMES; i++)
        l[i] *= w, r[i] *= w;
}

/* Swing: a track's clock events late by where they fall in their 8th (12 ticks): none on
 * the beat's 16th, the most on the off one (the set's swing plus the track's offset: 50 %
 * straight, 66 % triplets, 75 % a dotted 16th), linearly between, so the ticks stay in
 * order. A late tick waits in the track's queue, into a later block if it must. */
#define SWING_Q         32
static struct { struct clock_ev ev[SWING_Q]; uint32_t due[SWING_Q]; unsigned n; } swing_q[NTRACKS];
static uint32_t block_at;                   /* frames since start: this block's first */

static unsigned swing_events(const struct clock_ev *ev, unsigned nev, struct clock_ev *out)
{
    unsigned t = (unsigned)(trk - tracks), k, i, n = 0;
    float pct = mix[X_SWING] + mix[X_SWOFF];
    float late = (12.0f * (pct < 50 ? 50 : pct > 75 ? 75 : pct) / 100.0f - 6.0f) * clk.tick_len;
    for (k = 0; k < nev; k++) {
        uint32_t due = block_at + ev[k].at;
        if (ev[k].type == CLK_EV_TICK) {
            unsigned p = ev[k].pos % 12;
            due += (uint32_t)(late * (float)(p < 6 ? p : 12 - p) / 6.0f + 0.5f);
        } else                              /* a start, stop or continue: what waits goes first */
            for (i = 0; i < swing_q[t].n; i++)
                swing_q[t].due[i] = due;
        if (swing_q[t].n < SWING_Q)
            swing_q[t].ev[swing_q[t].n] = ev[k], swing_q[t].due[swing_q[t].n++] = due;
    }
    for (i = 0; i < swing_q[t].n && (int32_t)(swing_q[t].due[i] - (block_at + BLOCK_FRAMES)) < 0; i++) {
        out[n] = swing_q[t].ev[i];
        out[n].at = (uint16_t)((int32_t)(swing_q[t].due[i] - block_at) > 0 ? swing_q[t].due[i] - block_at : 0);
        if (n && out[n].at < out[n - 1].at)
            out[n].at = out[n - 1].at;      /* (the swing turned while it waited) */
        n++;
    }
    swing_q[t].n -= i;
    memmove(swing_q[t].ev, swing_q[t].ev + i, swing_q[t].n * sizeof *swing_q[t].ev);
    memmove(swing_q[t].due, swing_q[t].due + i, swing_q[t].n * sizeof *swing_q[t].due);
    return n;
}

/* The track worked on (trk) for one block: its scene glide, MIDI slots on the clock's
 * events (swung), voice and effects, into l and r. */
static uint32_t ecyc[NTRACKS];              /* each track's engine, this block (the governor's) */
#ifndef _TMS320C6X
static uint32_t ecyc_fix[NTRACKS];          /* host tests: an engine's time set (the computer's isn't the unit's) */
#endif
static void track_block(const struct clock_ev *ev_in, unsigned nev_in, float *l, float *r)
{
    static struct clock_ev ev[SWING_Q];
    unsigned nev = swing_events(ev_in, nev_in, ev);
    uint32_t pos_was = host_time.pos;
    struct slot *en = &slots[S_ENGINE];
    uint32_t t_slot;
    unsigned i;
    struct mod_time *tt = &track_time[trk - tracks];
    morph_step();
    mod_block();                        /* its LFOs (and the focused track's wheel, aftertouch) */
    if (host_time.pos < trk->pos0)      /* the song went back (reset): relaunched no longer */
        trk->pos0 = 0;
    *tt = host_time, tt->pos -= trk->pos0;
    src_sync((unsigned)(trk - tracks));
    {                                   /* the MIDI slots, their ticks split at the clock's events */
        static const unsigned ms[1 + NMFX] = { S_MIDI, S_MFX, S_MFX2, S_MFX3 };
        struct slot *m;
        int live[1 + NMFX];
        unsigned pos[1 + NMFX] = { 0 }, k, j;
        for (j = 0; j < 1 + NMFX; j++)
            live[j] = slots[ms[j]].mem && !(ui.bypass & slot_bypass_bit(ms[j]));
        for (k = 0; k < nev; k++) {
            for (j = 0; j < 1 + NMFX; j++) {
                m = &slots[ms[j]];
                if (!live[j] || !m->desc->clock)
                    continue;
                uint32_t tc = TSCL;
                if (ev[k].at > pos[j] && m->desc->tick)
                    IN_SLOT(ms[j], m->desc->tick(m->mem, ev[k].at - pos[j]));
                pos[j] = ev[k].at;
                host_time.pos = ev[k].pos;
                tt->pos = ev[k].pos >= trk->pos0 ? ev[k].pos - trk->pos0 : ev[k].pos;
                src_sync((unsigned)(trk - tracks));
                IN_SLOT(ms[j], m->desc->clock(m->mem, ev[k].type == CLK_EV_TICK ? MOD_CLK_TICK : ev[k].type == CLK_EV_START
                               ? MOD_CLK_START : ev[k].type == CLK_EV_STOP ? MOD_CLK_STOP : MOD_CLK_CONTINUE,
                               (unsigned)(clk.tick_len + 0.5f)));
                slot_cyc[ms[j]] += TSCL - tc;
                if (j == 0 && ev[k].type != CLK_EV_TICK && rec_slot((unsigned)(trk - tracks))) {
                    unsigned t = (unsigned)(trk - tracks), st = rec_state(t);
                    if (ev[k].type != CLK_EV_STOP && st == MOD_RS_ARMED)
                        rec_go(t, MOD_REC_START);   /* PLAY (or the first key) starts the armed take */
                    else if (ev[k].type == CLK_EV_STOP && st >= MOD_RS_RECORDING)
                        rec_go(t, MOD_REC_END);     /* stopping ends it */
                }
            }
        }
        /* the rest of the block: a module on the clock always (its gates end while
         * stopped), an older one on its own tempo only while running */
        for (j = 0; j < 1 + NMFX; j++) {
            m = &slots[ms[j]];
            if (live[j] && m->desc->tick && pos[j] < BLOCK_FRAMES && (m->desc->clock || ui.running)) {
                uint32_t tc = TSCL;
                IN_SLOT(ms[j], m->desc->tick(m->mem, BLOCK_FRAMES - pos[j]));
                slot_cyc[ms[j]] += TSCL - tc;
            }
        }
        host_time.pos = pos_was;            /* (the clock's, for the next track: this one's is swung) */
    }
    if (ninst && en->desc->flags & MOD_F_DRONE && trk->drone_muted != (int)trk->muted) {
        trk->drone_muted = trk->muted;      /* it sounds with no notes: a mute must reach it */
        if (en->desc->expr)
            IN_SLOT(S_ENGINE, en->desc->expr(en->mem, -1, MOD_X_MUTE, (float)trk->muted));
    }
    t_slot = TSCL;
    if (ninst == 1)
        IN_SLOT(S_ENGINE, HC_TWICE(en->desc->render(en->mem, hc_l, hc_r, BLOCK_FRAMES), en->desc->render(en->mem, l, r, BLOCK_FRAMES)));
    else if (ninst) {                   /* the voices summed, at 1/sqrt(n) */
        static float vl[BLOCK_FRAMES], vr[BLOCK_FRAMES];
        float g = 1.0f / sqrtf((float)ninst);
        unsigned k;
        memset(l, 0, BLOCK_FRAMES * sizeof *l), memset(r, 0, BLOCK_FRAMES * sizeof *r);
        for (k = 0; k < ninst; k++) {
            float pk = 0;
            if (!vs.gate[k] && trk->quiet[k] >= 8)
                continue;                   /* asleep: no note, its tail gone (macro is 10 % each) */
            IN_SLOT(S_ENGINE, HC_TWICE(en->desc->render(vmem[k], hc_l, hc_r, BLOCK_FRAMES), en->desc->render(vmem[k], vl, vr, BLOCK_FRAMES)));
            for (i = 0; i < BLOCK_FRAMES; i++) {
                l[i] += g * vl[i];
                r[i] += g * vr[i];
                pk = fmaxf(pk, fabsf(vl[i]) + fabsf(vr[i]));
            }
            trk->quiet[k] = vs.gate[k] || !(pk < 2e-4f) ? 0 : trk->quiet[k] < 255 ? trk->quiet[k] + 1 : 255;
        }
    }
    slot_cyc[S_ENGINE] += TSCL - t_slot;
    ecyc[trk - tracks] = TSCL - t_slot;
#ifndef _TMS320C6X
    if (ecyc_fix[trk - tracks])
        ecyc[trk - tracks] = ecyc_fix[trk - tracks];
#endif
    if (ninst && !block_ok(l, r)) {     /* poisoned: silence, and start it again */
        memset(l, 0, BLOCK_FRAMES * sizeof *l), memset(r, 0, BLOCK_FRAMES * sizeof *r);
        slot_revive(S_ENGINE);
    }
    if (!ninst || ui.bypass & 1u << S_ENGINE)
        memset(l, 0, BLOCK_FRAMES * sizeof *l), memset(r, 0, BLOCK_FRAMES * sizeof *r);
    else if (mix[X_VOICE] < 100.0f) {
        float g = mix[X_VOICE] / 100.0f;
        for (i = 0; i < BLOCK_FRAMES; i++)
            l[i] *= g, r[i] *= g;
    }
    if (deck_fade < 1.0f || deck_fade_was < 1.0f) {     /* the cut's fade: before the insert */
        float d = (deck_fade - deck_fade_was) / BLOCK_FRAMES;
        for (i = 0; i < BLOCK_FRAMES; i++)
            l[i] *= deck_fade_was + d * (float)(i + 1), r[i] *= deck_fade_was + d * (float)(i + 1);
    }
    {
        uint32_t c = TSCL;
        fx_run(S_FX1, l, r);            /* the insert (FX B is the send: shuttle_block) */
        tail_acc += TSCL - c;
    }
}

/* The notes the keys hold, ended on every track they play: a release would come to another
 * track, so left out, a note sounded on (reload_all: 2026-11-06). */
static void keys_end(void)
{
    unsigned t, n;
    for (t = 0; t < NTRACKS; t++)
        if ((key_group ? key_group : 1u << focus_track) >> t & 1) {
            track_use(t);
            memset(trk->key_on_, 0, sizeof trk->key_on_);
            for (n = 0; n < 128; n++)
                if (keys_vel[n])
                    midi_input(0x80, n, 0);
        }
    track_use(focus_track);
}

#include "cost.h"                        /* cost: the measured table, the estimate, the governor */
#include "prof.h"                        /* the headroom profile: every block's audio time, for tools/profile.py */

/* The click: a soft two-partial tick, an A on the bar and an E on the beats, so it sits in a
 * tune in A and isn't a mistake anywhere else. There is one output, so it plays only while it
 * helps: recording in time with no other source keeping time (MIX `click` rec), and the count-in. */
static struct { float a1, a2, ca, b1, b2, cb, env; } click;
static void click_hit(int bar)
{
    float w = 2 * 3.1415927f * (bar ? 880.0f : 659.25f) / 48000.0f;
    click.a1 = sinf(w), click.a2 = 0, click.ca = 2 * cosf(w);
    click.b1 = sinf(w * 2.76f), click.b2 = 0, click.cb = 2 * cosf(w * 2.76f);
    click.env = 0.1f;
}

/* Into x; independent of the master, as it's for the player. 0 if there's nothing. Two
 * rotating phasors: sinf here took a millisecond a block on the unit, and blocks came late. */
static int click_render(float *x)
{
    unsigned i;
    if (click.env < 0.0005f)
        return 0;
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float a = click.ca * click.a1 - click.a2, b = click.cb * click.b1 - click.b2;
        click.a2 = click.a1, click.a1 = a, click.b2 = click.b1, click.b1 = b;
        x[i] = click.env * (a + 0.3f * b);
        click.env *= 0.9985f;
    }
    return 1;
}

/* The track armed or recording (the count-in and the click want it), or -1. */
static int click_recording(void)
{
    unsigned t;
    for (t = 0; t < NTRACKS; t++)
        if (rec_state(t) != MOD_RS_IDLE || tracks[t].rec_due)
            return (int)t;
    return -1;
}

static int click_wanted(void)
{
    unsigned t, how = (unsigned)(mix[X_CLICK] + 0.5f);
    int rec = click_recording();
    if (how != 1)
        return how == 2;
    if (rec < 0)
        return 0;
    for (t = 0; t < NTRACKS; t++)           /* another source running keeps time well enough */
        if ((int)t != rec && tracks[t].slots_[S_MIDI].mem && !tracks[t].muted)
            return 0;
    return 1;
}

static void preroll_start(void)
{
    preroll_left = (uint32_t)((float)((host_time.meter ? host_time.meter : 4) * beat_ticks()) * clk.tick_len);
    click_hit(1);
    snprintf(status, sizeof status, "count-in: a bar, then it plays");
}

/* A block of the count-in: a tick on each beat, then the clock. */
static void preroll_block(void)
{
    uint32_t beat = (uint32_t)((float)beat_ticks() * clk.tick_len);
    if (!preroll_left)
        return;
    if (preroll_left > BLOCK_FRAMES) {
        uint32_t was = preroll_left;
        preroll_left -= BLOCK_FRAMES;
        if ((was - 1) / beat != (preroll_left - 1) / beat)
            click_hit(0);
    } else {
        preroll_left = 0;
        clock_play();
    }
}

/* The track scope's screen: its columns, and the encoders it gives. */
/* the five tracks' columns (the scope's screen, and VOICE's strip of them) */
/* The first start's engine: wavetable (the poly, docs/CURATION.md), else any engine not on the
 * shelf, else any at all (it was polysaw, shelved: the review 2026-11-27, 31). -1 none. */
static int first_engine(void)
{
    int f = find_file("wavetable", MOD_ENGINE), i, any = -1;
    for (i = 0; f < 0 && i < (int)nfiles; i++)
        if (files[i].kind == MOD_ENGINE) {
            if (!files[i].shelf)
                f = i;
            else if (any < 0)
                any = i;
        }
    return f >= 0 ? f : any;
}

static void view_cols(struct shuttle_view *v)
{
    unsigned t, n, c, wait = 0;
    if (launch_grid && ui.running)          /* beats until the grid, rounded up */
        wait = (grid_ticks() - host_time.pos % grid_ticks() + beat_ticks() - 1) / beat_ticks();
    for (t = 0; t < NTRACKS; t++) {
        struct track_col *o = &v->col[t];
        const struct track *q = &tracks[t];
        const struct slot *e = &q->slots_[S_ENGINE];
        n = q->poly_n_;
        if (!n)
            for (c = 0; c < 128; c++)
                n += q->sounding_[c] != 0;
        o->name = e->mem ? e->desc->name : q->slots_[S_MIDI].mem || q->slots_[S_MFX].mem || q->slots_[S_MFX2].mem || q->slots_[S_MFX3].mem ? "midi" : "-";
        o->voices = n, o->limit = track_lim(t);
        o->level = (unsigned)(q->level + 0.5f), o->state = q->scenes_[q->scene_].used ? q->scene_ + 1 : 0;
        o->deviated = q->deviated, o->changed = q->changed;
        o->muted = q->muted, o->focus = t == focus_track, o->group = key_group >> t & 1;
        o->bouncing = bounce_sources() >> t & 1;
        o->mute_dev = set_on >= 0 && sets[set_on].used && !track_empty(t) && (q->muted != (sets[set_on].mute[t] != 0));
        o->cost = est_trk[t];               /* (twice a second: 5 of them were most of the scope's view) */
        o->due = q->mute_due ? (q->muted ? "on" : "mute") : q->state_due >= 0 ? "state" : q->relaunch_due ? "again" : 0;
        o->wait = o->due ? wait : 0;
        o->midi = !e->mem && (q->slots_[S_MIDI].mem || q->slots_[S_MFX].mem || q->slots_[S_MFX2].mem || q->slots_[S_MFX3].mem);
        o->out_ch = (unsigned)((q == trk ? mix[X_MOUT] : q->mout_) + 0.5f) == MOUT_OFF ? 0
                  : (unsigned)((q == trk ? mix[X_MOUT_CH] : q->mout_ch_) + 0.5f);
    }
    if (set_due >= 0 && !v->col[focus_track].due)
        v->col[focus_track].due = "scene", v->col[focus_track].wait = wait;
}

static void view_tracks(struct shuttle_view *v)
{
    static struct mod_param p[5] = {
        { "level", "%", 0, 100, 100, MOD_INT }, { "send", "%", 0, 100, 0, MOD_INT },
        { "pan", "%", -100, 100, 0, MOD_INT }, { "ctl1", "", 0, 100, 0, MOD_INT },
    };                                      /* (whole numbers: the encoders step by 1) */
    static float val[5];
    unsigned c, held = ui_face() == UI_SET_FACE && ui.held_stage >= 0 ? (unsigned)ui.held_stage + 1 : 0;
    const struct track *f = held ? &tracks[held - 1] : trk;
    view_cols(v);
    v->mod_name = "tracks", v->params = p, v->values = val, v->nparams = 4, v->page = 0, v->label = 0;
    v->view = VIEW_MIX, v->mixer = held ? 0 : 1;
    if (!held) {                            /* the levels: 1-4 tracks 2-5 (TYPE track 1: its column) */
        for (c = 0; c < 5; c++) {           /* five tracks, five knobs: TYPE track 1, 1-4 tracks 2-5 */
            const struct track *q = &tracks[(c + 1) % 5];
            /* the knob shows only the track: its label is ~6 characters, the status the page */
            snprintf(p[c].name, sizeof p[c].name, "T%u", (c + 1) % 5 + 1);
            p[c].curve = MOD_INT;
            strcpy(p[c].unit, "%"), p[c].min = 0, p[c].max = 100;
            val[c] = q->level;
        }
        v->nparams = 5, v->type_param = 5;  /* (p[4]: track 1, under TYPE) */
    } else {                                /* a track held: its sound, its VOICE's page 1 (2.7) */
        struct slot sl = f->slots_[S_ENGINE];   /* (a copy on page 1: as UI_SOUND turns it) */
        sl.param_page = 0;
        for (c = 0; c < 4; c++) {
            int i = sl.mem ? slot_cell(&sl, c) : -1;
            if (i >= 0)
                p[c] = sl.desc->params[i], val[c] = sl.value[i];
            else
                memset(&p[c], 0, sizeof p[c]), strcpy(p[c].name, "-"), val[c] = 0;
        }
    }
}

/* A channel message for a track that is not the focused one (its channel, and something
 * in it: an external sequencer plays the tracks, docs/PERFORM.md): played there, 1. */
static int midi_track(const uint8_t *m)
{
    unsigned t, k, ch = (m[0] & 15) + 1;
    for (t = 0; t < NTRACKS; t++) {
        if (t == focus_track || track_ch(t) != ch)
            continue;
        for (k = 0; k < NSLOTS && !tracks[t].slots_[k].mem; k++)
            ;
        if (k == NSLOTS)
            continue;
        track_use(t);
        if (!expr_input(m[0], m[1], m[2]))
            midi_input(m[0], m[1], m[2]);
        track_use(focus_track);
        return 1;
    }
    return 0;
}

/* A track whose MIDI in is MPE takes the whole zone (every channel), focused or not: 1 if
 * one did. Its member channels' expression is that note's, as with the set's midi in MPE. */
static int mpe_track(const uint8_t *m)
{
    unsigned t, k;
    for (t = 0; t < NTRACKS && track_ch(t) != MIDI_MPE; t++)
        ;
    if (t == NTRACKS)
        return 0;
    for (k = 0; k < NSLOTS && !tracks[t].slots_[k].mem; k++)
        ;
    if (k == NSLOTS)
        return 0;                           /* an empty track: as if none */
    track_use(t);
    if (!expr_input(m[0], m[1], m[2])) {
        midi_input(m[0], m[1], m[2]);
        if ((m[0] & 0xF0) == 0x90 && m[2] && (m[0] & 15))
            mpe_send(m[0] & 15);            /* what came before the note-on, to it now */
    }
    track_use(focus_track);
    return 1;
}

/* The set played from a sequencer (app/README.md): a state or a mute goes to the track
 * on the message's channel, else to the track being edited; both as the panel does them. */
static int midi_map(const uint8_t *m)
{
    unsigned t = focus_track, k, v = m[2];
    if ((m[0] & 0xF0) != 0xB0 || m[1] < SCENE_CC || m[1] > SET_CC)
        return 0;
    for (k = 0; k < NTRACKS; k++)
        if (track_ch(k) == (m[0] & 15) + 1u)
            t = k;
    if (m[1] == SCENE_CC) {
        track_use(t);
        scene_go(v < NSCENES ? v : v * NSCENES / 128u, 1);
        track_use(focus_track);
    } else if (m[1] == MUTE_CC) {
        unsigned on = v >= 64;
        if (tracks[t].muted == on)
            tracks[t].mute_due = 0;
        else if (launch_grid && ui.running)
            tracks[t].mute_due = 1;
        else
            mute_flip(t);
    } else {
        k = v < NSETS ? v : v * NSETS / 128u;
        if (sets[k].used) {
            set_due = (int)k;
            if (!launch_grid || !ui.running)
                launch_pos = clk.pos, launch();
        }
    }
    return 1;
}

/* One audio block (audio_block() waits for it): the clock, the modules, the output, then
 * the panel, USB and the screen in the time left. */
/* What a pass of the loop did when a block came late (lab row 16, first): each part's cycles,
 * the slowest part named, the pass's total, the longest idle call in the wait before it. So a
 * late block on the unit says where it came from (PLAN P8-3: one at a page change, 2026-11-05). */
enum { PH_AUDIO, PH_GOV, PH_UI, PH_DISK, PH_SHOW, PH_FLUSH, PH_SNAP, PH_N };
static const char ph_name[PH_N] = { 'a', 'g', 'u', 'd', 's', 'f', 'n' };
static uint32_t ph_t[PH_N], ph_prev[PH_N], ph_mark, ph_idle;
static uint32_t ph_idle_prev, ph_start, ph_start_prev, ph_fbud, ph_fbud_prev;   /* (the plog's) */
#define PHASE(i)        do { uint32_t now_ = TSCL; ph_t[i] = now_ - ph_mark; ph_mark = now_; } while (0)

static void ph_worst(const uint32_t *t, char *part, uint32_t *part_t, uint32_t *total)
{
    unsigned k, w = 0;
    uint32_t sum = 0;
    for (k = 0; k < PH_N; k++) {
        sum += t[k];
        if (t[k] > t[w])
            w = k;
    }
    *part = ph_name[w], *part_t = t[w], *total = sum;
}

static void late_note(unsigned lost)
{
    struct plog_late *e = &plog.late[plog.nlate++ % PLOG_N];
    unsigned t;
    ph_worst(ph_t, &late_part, &late_part_t, &late_total);
    ph_worst(ph_prev, &late_prev_part, &late_prev_t, &late_prev_total);
    late_idle = ph_idle;
    e->blk = blk_n, e->pos = host_time.pos, e->lost = lost;
    e->total = late_total, e->audio = ph_t[PH_AUDIO];
    e->slowest = (uint32_t)(uint8_t)late_part << 24 | (late_part_t >> 8 & 0xFFFFFFu);
    e->loading = (uint32_t)busy_void;
    for (t = 0; t < NTRACKS; t++)
        e->trk[t] = tcyc[t];                /* (the late pass's: this pass hasn't run them yet) */
    for (t = 0; t < PH_N; t++)
        e->ph[t] = ph_t[t], e->prev[t] = ph_prev[t];
    e->keep = room_keep, e->peak = room_peak;
    e->idle[0] = ph_idle, e->idle[1] = ph_idle_prev;
    e->start[0] = ph_start, e->start[1] = ph_start_prev;
    e->fbud[0] = ph_fbud, e->fbud[1] = ph_fbud_prev;
    memcpy(e->shw[0], sh_now, sizeof sh_now), memcpy(e->shw[1], sh_prev, sizeof sh_prev);
}

/* MIX duck (the review 3.4: "the groove half of the instrument has no pump"): the key track's
 * peak, followed, pushes each other track with a duck amount down; all the way at DUCK_FULL
 * (-12 dB, a kick at its level), back over the set's release. A block late, so the key can be
 * any track. */
#define DUCK_FULL       0.25f
static float duck_env;


/* The files read again (the computer wrote the disk and let go; a stick came in): every track's
 * slots, and BACK's copy of one, keep their modules by name as the numbers move (a stick's come
 * first), then all are loaded again. (Before 2026-11-17 only the focused track's were renamed.) */
static void rescan_keep(void)
{
    static char was[NTRACKS][NSLOTS][16], bk_was[16];
    unsigned t, k;
    for (t = 0; t < NTRACKS; t++)
        for (k = 0; k < NSLOTS; k++) {
            int f = tracks[t].slots_[k].file;
            snprintf(was[t][k], sizeof was[t][k], "%s", f >= 0 && (unsigned)f < nfiles ? files[f].title : "");
        }
    snprintf(bk_was, sizeof bk_was, "%s", bk.kind == BK_SLOT && bk.sl.file >= 0 && (unsigned)bk.sl.file < nfiles
             ? files[bk.sl.file].title : "");
    scan();
    patch_scan();
    for (t = 0; t < NTRACKS; t++)
        for (k = 0; k < NSLOTS; k++)
            if (tracks[t].slots_[k].file >= 0)
                tracks[t].slots_[k].file = was[t][k][0] ? find_file(was[t][k], slot_kind[k]) : -1;
    if (bk.kind == BK_SLOT && bk.sl.file >= 0)
        bk.sl.file = bk_was[0] ? find_file(bk_was, slot_kind[bk.k]) : -1;
    reload_all();
}

/* A USB stick coming in (usb auto, sdk/usbhost.h; the host's ffdisk.h on the computer): its loops
 * numbered past its files; and for a Shuttle whose folder is on it, its modules found again (a
 * rescan: the sound stops for it). Going out: what was read stays (the files are in RAM); a Shuttle
 * whose folder is on it can't save till it is back. */
static void stick_watch(void)
{
    int in = stick_in();
    if (in == stick_was)
        return;
    stick_was = in;
    if (!in) {
        snprintf(status, sizeof status, home_internal() ? "stick out" : "stick out: the songs are on it");
        return;
    }
    if (stick_mods()) {
        unsigned n0 = nfiles;
        BOOT_STEP(30);                      /* (a hang now: in the main loop, reading the stick) */
        rescan_keep();
        BOOT_STEP(31);
        snprintf(status, sizeof status, "stick in: %u modules (%+d)", nfiles, (int)nfiles - (int)n0);
    } else if (loops_stick())
        snprintf(status, sizeof status, "stick in");
}

/* At start, with usb at auto: up to 2 s for a stick to come up (the port turns host half a second
 * after no computer shows; a stick enumerates in a few hundred ms more). A computer on the port
 * keeps the device: given up after 0.8 s. A host with nothing attached: after 1.5 s. A stick with
 * modules is scanned again here, before any song loads, so nothing reloads. */
static void stick_up(void)
{
#ifdef APP_USB_DUAL
    /* Shuttle's folder on the stick: nothing to run without it, and it comes up from scratch
     * (the launcher let the port go), so up to 6 s; for loops only, 2 s */
    uint32_t t0 = TSCL, ms, most = home_internal() ? 2000 : 6000;
    BOOT_STEP(20);
    while ((ms = (TSCL - t0) / CYCLES_PER_MS) < most && !stick_in()) {
        app_poll();                         /* (not app_service: the start-up isn't over, sdk/app.h) */
        if (!usbh_host_role && ms > 800)
            break;
        if (usbh_host_role && !(USBH_DEVCTL & 0x60) && ms > most - 500)
            break;
        if (ms % 16 == 0)
            app_progress();                 /* (6 s of waiting is no hang) */
    }
    BOOT_STEP(stick_in() ? 22 : 21);
    stick_was = stick_in();
#endif
}
static void stick_wait(void)
{
    stick_up();
#ifdef APP_USB_DUAL
    if (stick_in() && stick_mods())         /* (Shuttle's folder on it: read again) */
        scan(), patch_scan();
#endif
}

/* Battery power saving (only when GP4[11] == 0, i.e. on batteries):
 *   - Default on battery: 15% dim (85% of full 127 = 108).
 *   - After interaction stops: dims in 5 s steps down to 80% dim (20% = 25) over 3 min (180 s).
 *   - Auto-shutdown (saving unsaved work via power_off_hook):
 *       * 10 min (600 s) with no output (sound, the transport, notes out) AND no interaction;
 *       * 1 hour (3600 s) with no interaction regardless of output.
 *   - On outside power (GP4[11], or a computer's USB: the user's unit went off "even on AC power",
 *     2026-11-30, on the computer's 5 V, which GP4[11] doesn't see): full brightness (127), and
 *     off only after the set's "auto off" (off, 1, 2, 4, 8 h; 8 h at first) with no interaction
 *     and 10 min with no output; never while a computer has the USB port (the lab, MIDI, the disk
 *     may be why it's on: the owner, 2026-12-02). On batteries the hour stays, whatever it says. */
#define PWR_BL_FULL     127u
#define PWR_BL_BAT      108u
#define PWR_BL_MIN      25u
#define PWR_DIM_STEP_S  5u
#define PWR_DIM_MAX_S   180u
#define PWR_OFF_QUIET_S 600u
#define PWR_OFF_IDLE_S  3600u
#define PWR_OFF_EXT_S   (8u * 3600u)

/* Outside power's limit in seconds, 0 never: a computer has the USB port, or the setting is off */
static uint32_t pwr_ext_s(int computer, float setting)
{
    unsigned v = (unsigned)(setting + 0.5f);
    return computer || !v ? 0 : 3600u << (v - 1);
}

static unsigned pwr_step(int on_bat, uint32_t ext_s, uint32_t idle_s, uint32_t quiet_s, int *want_off)
{
    unsigned steps, n;
    *want_off = 0;
    if (!on_bat) {
        *want_off = ext_s && idle_s >= ext_s && quiet_s >= PWR_OFF_QUIET_S;
        return PWR_BL_FULL;
    }
    if (idle_s >= PWR_OFF_IDLE_S || (idle_s >= PWR_OFF_QUIET_S && quiet_s >= PWR_OFF_QUIET_S))
        *want_off = 1;
    n = PWR_DIM_MAX_S / PWR_DIM_STEP_S;
    steps = (unsigned)(idle_s / PWR_DIM_STEP_S);
    if (steps > n)
        steps = n;
    return PWR_BL_BAT - (PWR_BL_BAT - PWR_BL_MIN) * steps / n;
}

/* A computer has the USB port: configured, its 5 V valid */
static int pwr_computer(void)
{
#ifdef _TMS320C6X
    return usb.config && (USB_R8(USB_DEVCTL) >> 3 & 3) == 3;
#else
    return 0;
#endif
}

/* On batteries: GP4[11] says not, and no computer has the USB port */
static int pwr_on_bat(void)
{
#ifdef _TMS320C6X
    return controls_battery() >= 0 && !pwr_computer();
#else
    return 0;
#endif
}

static uint32_t pwr_act_blk, pwr_poll_blk;
static unsigned pwr_duty = PWR_BL_FULL;

static void pwr_touch(void)
{
    pwr_act_blk = blk_n;
    if (pwr_duty < PWR_BL_BAT) {
#ifdef _TMS320C6X
        unsigned want = pwr_on_bat() ? PWR_BL_BAT : PWR_BL_FULL;
        if (want != pwr_duty)
            backlight(pwr_duty = want);
#endif
    }
}

/* The battery at BAT!, its lowest reading (there is none below it, so "critical" is BAT! for
 * PWR_BAT_CRIT_S): a warning at once and each minute, then off, the question first (the owner,
 * 2026-12-01). Called once a second; level -1 outside power, 0 BAT! .. 3. Once begun, a flicker to
 * B1 keeps the count; B2 or outside power ends it. 1: warn, 2: off. */
#define PWR_BAT_CRIT_S  600u
static int pwr_low(int level, uint32_t now_s, uint32_t *since)
{
    uint32_t d;
    if (level < 0 || level >= 2 || (level == 1 && !*since)) {
        if (level != 1)
            *since = 0;
        return 0;
    }
    if (!*since) {
        *since = now_s + 1;
        return 1;
    }
    d = now_s + 1 - *since;
    return d >= PWR_BAT_CRIT_S ? 2 : d % 60 == 0;
}

static void pwr_service(void)
{
    int on_bat = 0, want_off = 0;
    uint32_t idle_s, quiet_s;
    unsigned want;
    if (out_peak >= 1e-3f || ui.running)   /* heard, or the transport going (a set may drive only
                                             * external synths: review 2026-11-22) */
        pwr_out_blk = blk_n;
    if (blk_n - pwr_poll_blk < 750)         /* once a second (48000 / 64 = 750 blocks/s) */
        return;
    pwr_poll_blk = blk_n;
    on_bat = pwr_on_bat();
    idle_s = (blk_n - pwr_act_blk) / 750;
    quiet_s = (blk_n - pwr_out_blk) / 750;
    want = pwr_step(on_bat, pwr_ext_s(pwr_computer(), mix[X_AUTO_OFF]), idle_s, quiet_s, &want_off);
#ifdef _TMS320C6X
    static uint32_t low_since;
    switch (pwr_low(on_bat ? controls_battery() : -1, blk_n / 750, &low_since)) {
    case 1:
        snprintf(status, sizeof status, "battery low%s", song_dirty ? ": hold KEEP to save" : "");
        break;
    case 2:
        want_off = 1;
        break;
    }
#endif
    if (want != pwr_duty) {
        pwr_duty = want;
#ifdef _TMS320C6X
        backlight(want);
#endif
    }
    if (want_off && !msc.mounted) {
#ifdef _TMS320C6X
        power_off();
#endif
    }
}

/* Off with unsaved changes (the owner, 2026-12-01; the power button, auto-off, a flat battery):
 * `FaWi unsaved: hold KEEP saves` for PWR_ASK_MS; KEEP held 0.4 s saves; nothing pressed: off, the
 * work in RECOVER as before. pwr_answer is the rule: 1 save, -1 time's up, 0 still asking. */
#define PWR_ASK_MS      5000u
static int pwr_answer(uint32_t ms, int keep, uint32_t *held_at)
{
    if (!keep)
        *held_at = 0;
    else if (!*held_at)
        *held_at = ms + 1;
    else if (ms + 1 - *held_at >= UI_KEEP_HOLD / (UI_RATE / 1000))
        return 1;
    return ms >= PWR_ASK_MS ? -1 : 0;
}

/* power_off's hook: the loop has stopped, so this scans the keys and sends the screen itself (the
 * output silenced first: the DMA would replay its last blocks). Mounted by a computer: no save, no
 * question (as auto-off waits). */
static void power_last(void)
{
#ifdef _TMS320C6X
    if (song_dirty && !msc.mounted) {
        uint32_t t0 = TSCL, held = 0;
        int r = 0;
        char q[48];
        struct event e;
        audio_silence();
        snprintf(q, sizeof q, "%s unsaved: hold KEEP saves", song_short(patch));
        fb_rect(0, H / 2 - 20, W, 40, S_BG);
        fb_text_centre(W / 2, H / 2 - 8, q, SR(R_ALERT), FB_CLEAR, 1);
        while (!r) {
            controls_scan();
            while (controls_event(&e))
                ;
            r = pwr_answer((TSCL - t0) / CYCLES_PER_MS, buttons_down >> UI_BTN_KEEP & 1, &held);
            fb_flush(CYCLES_PER_MS / 2);
            lcd_dma_busy();
            wd_kick();
            delay_ms(1);
        }
        if (r > 0) {
            save_asked = 1;                 /* (asked once: the loops a save can't hold are skipped) */
            save_now();                     /* (playing: written by keep_flush, below) */
            fb_rect(0, H / 2 - 20, W, 40, S_BG);
            fb_text_centre(W / 2, H / 2 - 8, "saved", S_TEXT, FB_CLEAR, 1);
            for (t0 = TSCL; TSCL - t0 < 300u * CYCLES_PER_MS;)
                fb_flush(CYCLES_PER_MS / 2), lcd_dma_busy();
        }
    }
#endif
    recover_final();
}

static void shuttle_block(void)
{
#ifdef LAB_HOTCOLD
    hc_n++;
#endif
    static float l[BLOCK_FRAMES], r[BLOCK_FRAMES];
    static unsigned ejected, writes, blocks, drawing;
    struct event e;
    struct ui_action a;
    uint8_t m[3];
    unsigned i, s;
    static unsigned late_was;
    int32_t *out = audio_block();
    uint32_t t0 = TSCL, pct;
    prof_t0 = t0, tail_t0 = t0;
    if (audio_late != late_was)         /* the pass before made it: note why */
        late_note(audio_late - late_was), late_was = audio_late;
    ph_idle_prev = ph_idle, ph_start_prev = ph_start, ph_fbud_prev = ph_fbud;
    ph_idle = audio_idle_max, audio_idle_max = 0;   /* (the wait just done: the next pass's) */
#ifdef _TMS320C6X
    ph_start = t0 - audio_finish;
#endif
    ph_fbud = 0;
    memcpy(sh_prev, sh_now, sizeof sh_now), memset(sh_now, 0, sizeof sh_now);
    memcpy(ph_prev, ph_t, sizeof ph_t), memset(ph_t, 0, sizeof ph_t), ph_mark = t0;
    float master = mix[X_MASTER] / 100.0f, ck[BLOCK_FRAMES];
    int clipped = 0;
    struct clock_ev ev[32];
    unsigned nev, src = (unsigned)(mix[X_CLOCK] + 0.5f), cout = (unsigned)(mix[X_CLK_OUT] + 0.5f);
    static unsigned sync_out_on;
    if (src != clk.source) {
        clock_set_source(src);
        if (src == CLK_INT)
            clock_start(1);
    }
    clk.ppqn_in = (unsigned)(mix[X_PPQN_IN] + 0.5f);
    clk.ppqn_out = (unsigned)(mix[X_PPQN_OUT] + 0.5f);
    if ((cout >> 1 & 1) != sync_out_on) {
        /* Codec writes, made here: up to a few ms if the codec doesn't answer (on the unit it
         * didn't, 2026-11-18: each write timed out). Marked, so that time isn't kept as the
         * music's peak, which starved the screen for 35 s. Said if it failed. */
        if (!audio_sync_out(sync_out_on = cout >> 1 & 1))
            snprintf(status, sizeof status, "SYNC OUT: no answer from codec");
        pass_stall = 1;
    }
    aux_in = audio_input();
    if (seed_blocks < SEED_BLOCKS) {
        if (!seed_blocks++)
            entropy = SEED_CHIP() ^ seed_mix(seed_kept[0]);
        seed_stir(aux_in);
        seed_kept[0] = entropy;
    }
    clock_sync_in(aux_in);
    preroll_block();
#ifdef _TMS320C6X
    {   /* A stall loses blocks, and the clock counts blocks: everything after it would come late
         * for good. Whole blocks only, each block's small unevenness cancels out; and not a long
         * stall, which would fire every note it held back at once: that gap is heard anyway. */
        static uint32_t last;
        static int32_t behind;
        uint32_t dt = t0 - last;
        last = t0;
        behind += (int32_t)(dt - AUDIO_BLOCK_CYCLES);
        if (behind > 100 * (int32_t)CYCLES_PER_MS)
            behind = 0;
        else if (behind >= (int32_t)AUDIO_BLOCK_CYCLES) {
            int k = behind / (int32_t)AUDIO_BLOCK_CYCLES;
            clock_behind((unsigned)k * BLOCK_FRAMES);
            behind -= k * (int32_t)AUDIO_BLOCK_CYCLES;
        } else if (behind < 0 || (dt <= AUDIO_BLOCK_CYCLES * 9 / 8 && behind < (int32_t)AUDIO_BLOCK_CYCLES / 2))
            behind = 0;                     /* a steady block: nothing is owed, and two clocks' drift never adds up */
    }
#endif
    nev = clock_block(ev, 32);
    bar_at = -1;
    ui.running = clk.running;
    rec_block();
    host_time.running = clk.running, host_time.pos = clk.pos;
    block_at += BLOCK_FRAMES;               /* (swing's time line: this block's first frame) */
    host_time.tick_len = clk.tick_len, host_time.bpm = CLOCK_RATE * 60.0f / (clk.tick_len * CLOCK_PPQN);
    host_time.meter = (unsigned)(mix[X_METER] + 0.5f), host_time.unit = mix[X_UNIT] > 0.5f ? 8 : 4;
    key_block();
    {                                   /* the clock out and the TAP LED, once */
        unsigned k;
        for (k = 0; k < nev; k++) {
            if (ev[k].type == CLK_EV_TICK && ev[k].pos % beat_ticks() == 0 && click_wanted())
                click_hit(ev[k].pos % (beat_ticks() * (host_time.meter ? host_time.meter : 4)) == 0);
            uint8_t rt = ev[k].type == CLK_EV_TICK ? 0xF8 : ev[k].type == CLK_EV_START ? 0xFA
                         : ev[k].type == CLK_EV_CONTINUE ? 0xFB : 0xFC;
            if ((cout & 1) && ev[k].type == CLK_EV_CONTINUE)    /* where from, then go on */
                midi_send(0xF2, ev[k].pos / 6 & 0x7F, ev[k].pos / 6 >> 7 & 0x7F);
            if (cout & 1)
                midi_send(rt, 0, 0);
            if (ev[k].type == CLK_EV_TICK && song_due && !song_go && launch_grid && !deck_cut_early()) {
                /* The load stops the sound: before the grid, so the new song's first note is on it */
                float ms = (float)load_all_t / CYCLES_PER_MS;
                uint32_t at = ev[k].pos + 1 + (uint32_t)((ms > 25 ? ms : 25) * (CLOCK_RATE / 1000.0f) / clk.tick_len);
                if (on_grid(at))
                    song_go = 1, song_at = at;
            }
            if (ev[k].type == CLK_EV_TICK && ev[k].pos % (beat_ticks() * (host_time.meter ? host_time.meter : 4)) == 0)
                bar_at = ev[k].at,          /* a bar: bounces and loops start on it */
                bar_no = ev[k].pos / (beat_ticks() * (host_time.meter ? host_time.meter : 4));
            if (ev[k].type == CLK_EV_TICK && on_grid(ev[k].pos)) {
                launch_pos = ev[k].pos, launch();   /* what waits, on the grid */
                grid_at = (ui.now + ev[k].at) | 1, grid_pos = ev[k].pos;   /* (D24: a press before it) */
            }
            if (ev[k].type == CLK_EV_TICK && ev[k].pos % CLOCK_PPQN == 0) {   /* a beat: the TAP LED */
                ui.beat_at = ui.now + ev[k].at;
                ui.beat_count = ev[k].pos / CLOCK_PPQN;
                ui.beat_len = (uint32_t)(clk.tick_len * CLOCK_PPQN);
            }
        }
    }
    deck_fade_step();                   /* a cut cued: the last beat's fade (build.h) */
    {                                   /* every track with a module: its level and pan, then */
        static float tl[BLOCK_FRAMES], tr[BLOCK_FRAMES];    /* past the send or through it */
        static float sl[BLOCK_FRAMES], sr[BLOCK_FRAMES], bl[BLOCK_FRAMES], br[BLOCK_FRAMES];
        unsigned t, k, key = (unsigned)(mix[X_DKEY] + 0.5f);
        float key_peak = 0;
        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        memset(sl, 0, sizeof sl), memset(sr, 0, sizeof sr), memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
        bounce_clear();
        prof_at[0] = TSCL;
        looper_block(bar_at, BLOCK_FRAMES); /* AUX (or a track, the set) into the looper's ring */
        for (t = 0; t < NTRACKS; t++) {
            for (k = 0; k < NSLOTS && !tracks[t].slots_[k].mem; k++)
                ;
            if (k == NSLOTS) {
                ecyc[t] = 0;
                continue;
            }
            track_use(t);
            tcyc[t] = TSCL;
            if (spread_qn)
                spread_run(t);
            loop_pre(t, bar_at);
            looper_pre(t, bar_at);
            track_block(ev, nev, tl, tr);
            prv_mix(t, tl, tr);             /* a WAV previewed on the SOURCE page (source.h) */
            tcyc[t] = TSCL - tcyc[t];
            cost_learn(t);
            if (t == focus_track && tcyc[t] / (BLOCK_FRAMES * (CYCLES_PER_MS / 48) / 100) > tcpu_peak)
                tcpu_peak = tcyc[t] / (BLOCK_FRAMES * (CYCLES_PER_MS / 48) / 100);
            {
                float g = trk->level / 100.0f, p = trk->pan / 100.0f, sd = trk->send / 100.0f, sd2 = trk->send2 / 100.0f;
                float gl = g * (p > 0 ? 1 - p : 1), gr = g * (p < 0 ? 1 + p : 1);
                float m0 = trk->gain, m1 = trk->muted && NOTELESS(slots[S_ENGINE].desc) ? 0.0f : 1.0f;
                float dm;
                if (track_fades()) {        /* MIX fade: the level glides to the mute (track_fades) */
                    float step = (float)BLOCK_FRAMES / (MOD_RATE * mix[X_FADE]);
                    m1 = trk->muted && !trk->live_open ? (m0 > step ? m0 - step : 0)
                         : trk->muted ? 1.0f        /* a live key through the mute: at once */
                         : (m0 + step < 1 ? m0 + step : 1);
                    if (trk->muted && m1 <= 0)
                        track_gate(1);      /* faded out: the notes stop now */
                } else if (trk->gated != trk->muted)
                    track_gate(trk->muted); /* (the fade turned off mid-way) */
                if (bnc_fading >> t & 1)
                    m1 = 0;                 /* a bounce's sources: out as the loop comes in */
                trk->gain = m1;             /* a mute fades over the block (1.3 ms) */
                {                           /* MIX duck: the key's level (last block's) pushes it down */
                    float d1 = key && t + 1 != key && trk->duck_ > 0.5f
                               ? 1.0f - trk->duck_ / 100.0f * (duck_env > DUCK_FULL ? 1.0f : duck_env / DUCK_FULL) : 1.0f;
                    m0 *= trk->duck_g, m1 *= d1, trk->duck_g = d1;
                }
                dm = (m1 - m0) / BLOCK_FRAMES;
                {
                    float pk = trk_peak[t];
                    for (i = 0; i < BLOCK_FRAMES; i++) {
                        float mg = m0 + dm * (float)i, x = mg * gl * tl[i], y = mg * gr * tr[i], ax = fabsf(x), ay = fabsf(y);
                        l[i] += x, r[i] += y;   /* all of it; a send takes a copy */
                        sl[i] += sd * x, sr[i] += sd * y, bl[i] += sd2 * x, br[i] += sd2 * y;
                        pk = ax > pk ? ax : ay > pk ? ay : pk;  /* (the strip's meter: one compare a sample) */
                    }
                    trk_peak[t] = pk > 1 ? 1 : pk;
                }
                loop_feeds(t, m0, dm, g, sl, sr, bl, br);
                bounce_track(t, tl, tr, m0, dm, gl, gr);
                lp_track_out(t, m0, dm, gl, gr, tl, tr);    /* (a looper's `from`, next block) */
                if (t + 1 == key)           /* the key: its peak after its level and mute */
                    for (i = 0; i < BLOCK_FRAMES; i++) {
                        float x = fabsf(m1 * gl * tl[i]), y = fabsf(m1 * gr * tr[i]);
                        key_peak = x > key_peak ? x : y > key_peak ? y : key_peak;
                    }
            }
        }
        spread_next();
        {                               /* the key's follower: at once up, down over the release */
            float fall = expf(-(float)BLOCK_FRAMES * 1000.0f / (MOD_RATE * mix[X_DREL]));
            duck_env = key_peak > duck_env * fall ? key_peak : duck_env * fall;
        }
        if (song_go && !tail_known)     /* a song comes in: which sends ring on through it */
            song_tails = song_send_keeps(), tail_known = 1;
        if (song_go && song_tails)      /* the tracks and what they send fade to nothing, then a */
            for (i = 0; i < BLOCK_FRAMES; i++) {    /* block of the kept sends' tails alone */
                float g = tail_stage ? 0.0f : 1 - (float)(i + 1) / BLOCK_FRAMES;
                l[i] *= g, r[i] *= g, sl[i] *= g, sr[i] *= g, bl[i] *= g, br[i] *= g;
            }
        prof_at[1] = TSCL;
        bus_hush_in(sl, sr, bl, br);
        bounce_fade_sends(sl, sr, bl, br);   /* (the block after a bounce's swap) */
        {
            uint32_t c = TSCL;
            track_use(0);               /* the sends, on the copies the tracks sent */
            send_run(sl, sr);
            track_use(1);
            send_run(bl, br);
            tail_acc += TSCL - c;
        }
        tail_last = tail_acc, tail_acc = 0;
        bus_hush_out(sl, sr, bl, br);   /* (a baked bus after a bounce, bounce.h) */
        bounce_returns(sl, sr, bl, br);
        if (song_go && song_tails && (song_tails & 3) != 3)   /* a send not kept: with the tracks */
            for (i = 0; i < BLOCK_FRAMES; i++) {
                float g = tail_stage ? 0.0f : 1 - (float)(i + 1) / BLOCK_FRAMES;
                if (!(song_tails & 1))
                    sl[i] *= g, sr[i] *= g;
                if (!(song_tails & 2))
                    bl[i] *= g, br[i] *= g;
            }
        for (i = 0; i < BLOCK_FRAMES; i++)
            l[i] += sl[i] + bl[i], r[i] += sr[i] + br[i];
        if (tail_blocks)
            deck_tails(l, r);           /* the old song's inserts and sends, ringing on (build.h) */
        bounce_block(l, r);
        bounce_after();
        track_use(focus_track);
        prof_at[2] = TSCL;
    }
    {
        static unsigned n;
        uint32_t c0 = TSCL, c;
        master_p.lo_db = master_v[MA_LO], master_p.lo_hz = master_v[MA_LOF], master_p.mid_db = master_v[MA_MID];
        master_p.hi_hz = master_v[MA_HIF], master_p.hi_db = master_v[MA_HI], master_p.thr_db = master_v[MA_THR];
        master_p.ratio = master_v[MA_RATIO], master_p.att_ms = master_v[MA_ATT], master_p.rel_ms = master_v[MA_REL];
        master_p.make_db = master_v[MA_MAKE], master_p.lim_db = master_v[MA_SOFT], master_p.lim_rel_ms = master_v[MA_SREL];
        master_p.drive_db = master_v[MA_DRIVE];
        if (master_byp)                     /* each part starts afresh when it is back */
            master_s.eq_on = master_s.c_on = master_s.d_on = master_s.l_on = 0, master_s.gr_db = 0;
        else
            master_run(&master_s, &master_p, l, r, BLOCK_FRAMES);
        master_gr = master_s.gr_db > master_gr * 0.97f ? master_s.gr_db : master_gr * 0.97f;
        c = TSCL - c0;
        master_max = c > master_max ? c : master_max;
        if (++n >= 750)
            n = 0, master_shown = master_max, master_max = 0;
        prof_at[3] = TSCL;
    }
    lim_ceiling = master_lin(master_v[MA_CEIL]), lim_release = master_coef(master_v[MA_WREL]);
    {
        float w = -master_db(lim_gain);
        wall_gr = w > wall_gr * 0.97f ? w : wall_gr * 0.97f;
    }
    if (ui.bypass & 1u << S_MIX)        /* MIX bypassed: the output muted */
        master = 0;
    out_peak *= 0.97f;                  /* about 60 ms to fall by half */
    out_lr[0] *= 0.97f, out_lr[1] *= 0.97f;
    for (i = 0; i < NTRACKS; i++)
        trk_peak[i] *= 0.97f;
    memset(ck, 0, sizeof ck);
    click_render(ck);
    go_heard = song_go;                 /* (a press after this, "now": the next block fades first) */
    for (i = 0; i < BLOCK_FRAMES; i++) {
        float x = l[i] * master + ck[i], y = r[i] * master + ck[i], ax, ay;
        if ((song_go && !song_tails && !deck_cut_smooth() && !deck_cut_fading()) || recover_go) {   /* a song comes in after this block: it fades */
            float fg = 1 - (float)(i + 1) / BLOCK_FRAMES;
            x *= fg, y *= fg;
        }
        ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        float pk = ax > ay ? ax : ay;
        if (pk > out_peak) out_peak = pk > 1 ? 1 : pk;
        if (ax > out_lr[0]) out_lr[0] = ax > 1 ? 1 : ax;
        if (ay > out_lr[1]) out_lr[1] = ay > 1 ? 1 : ay;
        if (pk * lim_gain > LIM_CEILING)    /* the limiter: down at once, back slowly; both sides */
            lim_gain = LIM_CEILING / pk, clipped = 1;
        x *= lim_gain, y *= lim_gain;
        lim_gain += (1 - lim_gain) * LIM_RELEASE;
        out[2 * i] = (int32_t)(x * 2147483647.0f);
        out[2 * i + 1] = (int32_t)(y * 2147483647.0f);
#ifdef LAB_SINE
        {                               /* (a lab build: left a quiet steady sine, for finding replays) */
            static float c = 1, sn = 0;     /* a turning phasor: 1001 Hz, kept on the circle */
            const float wc = 0.99142777f, ws = 0.13065597f;   /* cos, sin of 2 pi 1001 / 48000 */
            float c2 = c * wc - sn * ws, g;
            sn = sn * wc + c * ws, c = c2;
            g = 1.5f - 0.5f * (c * c + sn * sn), c *= g, sn *= g;
            out[2 * i] = (int32_t)(0.03f * sn * 2147483647.0f);
        }
#endif
    }
    if (sync_out_on) {                  /* SYNC OUT: the audio mono on the right (the speaker, line
                                         * outs, headphones' ring), the pulses on the left (the
                                         * headphones' tip alone; clock_sync_out) */
        for (i = 0; i < BLOCK_FRAMES; i++)
            out[2 * i + 1] = (out[2 * i] >> 1) + (out[2 * i + 1] >> 1);
        clock_sync_out(ev, nev, out);
    }
    audio_done();
    lcd_dma_busy();                     /* (a band ends during the audio: off before it goes again) */
    PHASE(PH_AUDIO);
    {                                   /* late: the governor, at most every 0.1 s */
        static unsigned late_seen, since = 1000;
        int panel_starved;
        if (since < 1000)
            since++;
        blk_n++;
        if (!drawing)
            show_blk = blk_n;               /* nothing waiting to be drawn: not starved */
        panel_starved = blk_n - show_blk > PANEL_STARVED && !busy_void;
        /* No room left: not one block waited for in 0.34 s, or the panel had something to draw and
         * no turn for 0.5 s. Not yet heard (the other
         * block is the slack), but USB, the lab and the encoders run only while waiting, and the
         * panel only with room: they stop answering while the sound goes on (five polysaw tracks
         * + reverbs on the unit, 2026-11-04). A voice goes then too. Not overruns: the screen
         * borrows the other block's slack on purpose, so a redraw is a run of them; nor a high
         * total: the drawing is elastic, it fills what is free (91-100 % for a moment at 70 %
         * of music, cutting voices for nothing, 2026-11-04). */
        /* A late block in a load's window (busy_void: the load and the window after it) is
         * counted but cuts nothing: the load stalled the loop on purpose, with the output
         * silenced, and the catch-up after it is a moment's, not the set's (a voice went after
         * each insert loaded at 67 %, 2026-11-05). */
        /* (a knob's wait only: a key's ends with the whole screen drawn, seconds after its own
         * change under load, and cut a voice for nothing: 8 s after a load at 88 %, 2026-12-01) */
        int unseen = ui_ev_at && ui_ev_enc && TSCL - ui_ev_at > UI_WAIT_GOV && !busy_void;
        if (((audio_late != late_seen && !busy_void) || starved || panel_starved) && since > 75)
            gov_why = audio_late != late_seen && !busy_void ? 1 : starved ? 2 : 3,
            governor(), since = 0, show_blk = blk_n;   /* (then another 0.5 s before the next) */
        else if (unseen && since > 225)     /* (a voice a 0.3 s while the control waits) */
            gov_why = 4, governor(), since = 0;
        starved = 0;
        late_seen = audio_late;
        gov_back();
    }
    if (clipped)
        ui_activity(S_MIX);
    if ((keep_song || nwaits || loops_wait) && !ui.running) {  /* KEEP's file, once quiet (or a while stopped) */
        keep_quiet++;
        if ((out_peak < 0.001f && keep_quiet >= KEEP_QUIET) || keep_quiet >= KEEP_STOPPED)
            pass_stall = 1, keep_flush();
    } else
        keep_quiet = 0;
    if (rec_n && !ui.running && out_peak < 0.001f) {   /* too big for a record: plain, now */
        if (++recover_quiet >= RECOVER_QUIET)
            recover_quiet = 0, recover_flush();
    } else
        recover_quiet = 0;
    {
        uint32_t a = TSCL - t0;
        pct = a / (BLOCK_FRAMES * (CYCLES_PER_MS / 48) / 100);   /* of 64 frames at 48 kHz */
        if (!pass_stall)                /* (a stall on purpose: not the music's peak; a write of
                                         * 0.3 s held the screen out for 16 s, 2026-11-16) */
            prof_block(a);
        /* The peak is held 16 s before it fades: chords strike on the bar, and fading from
         * each block (a 256th) forgot a 1.1 ms attack within 0.1 s, so the screen took that
         * room again and the next bar's attack came late (P8-3, the user's set, 2026-11-05). */
        static unsigned need_hold;
        if (pass_stall)
            a = audio_need, pass_stall = 0;
        audio_need = a > audio_need ? a : audio_need - audio_need / 256;
        if (a >= audio_peak)
            audio_peak = a, need_hold = NEED_HOLD;
        else if (need_hold)
            need_hold--;
        else
            audio_peak -= audio_peak / 256;
        if (host_time.running) {        /* (each step sees a 16th of the blocks: its hold too) */
            unsigned st = peak_step(host_time.pos);
            if (a >= step_peak[st])
                step_peak[st] = a, step_hold[st] = NEED_HOLD / 16;
            else if (step_hold[st])
                step_hold[st]--;
            else
                step_peak[st] -= step_peak[st] / 256;
        }
    }
    block_pct = pct;
    if (pct > cpu_peak)
        cpu_peak = pct;
#ifdef _TMS320C6X
    {                                   /* 256 blocks of the loop, waits subtracted */
        static uint32_t at, wait0, n, waits0;
        if (++n >= 256) {
            uint32_t el = TSCL - at, w = audio_wait - wait0;
            busy_pct = el && w < el ? (uint32_t)(100 - (uint64_t)w * 100 / el) : 100;
            screen_pct = el ? (uint32_t)((uint64_t)screen_cyc * 100 / el) : 0;
            busy_pct = busy_pct > screen_pct ? busy_pct - screen_pct : 0;   /* what is needed */
            screen_cyc = 0;
            /* Not one block waited for, and the panel had no more than its floor (0.15 ms in 3
             * blocks, ~4 %). A page drawn while playing fills the slack on purpose (elastic): no
             * wait for up to 1 s, the screen 25 % of it, and 20 notes cut over 30 page changes
             * at 66 %, for a panel that had its turn (2026-12-05; docs/PERFORM.md: "no turn"). */
            starved = audio_waits == waits0 && !busy_void && screen_pct < 8;
            busy_void -= busy_void > 0;
            at = TSCL, wait0 = audio_wait, waits0 = audio_waits, n = 0;
        }
    }
#else
    busy_pct = pct;                     /* the host never waits */
    {                                   /* a load's window ends here too (the governor reads it) */
        static unsigned n;
        if (++n >= 256)
            n = 0, busy_void -= busy_void > 0;
    }
#endif
    for (s = 0; s < NSLOTS; s++) {
        if (slot_cyc[s] > slot_win[s])
            slot_win[s] = slot_cyc[s];
        slot_cyc[s] = 0;
    }
    if (++slot_blocks >= SLOT_WIN) {
        slot_blocks = 0;
        memcpy(slot_prev, slot_win, sizeof slot_win), memset(slot_win, 0, sizeof slot_win);
    }
    rec_step();                         /* (after the share: the writing isn't the audio's) */
    PHASE(PH_GOV);

    ui_tick(BLOCK_FRAMES);
    {                                       /* KEEP held: what a black key does now (CUJ rule 5) */
        static unsigned keep_was;
        static int ready_was;
        if (ui.keep_down && !keep_was && !ui.keep_used)
            snprintf(status, sizeof status, "KEEP: bounce 1-5, st 6-10, sc 11+");
        if (ui_save_ready() && !ready_was)  /* 0.4 s: letting go saves (the title's * flashes) */
            snprintf(status, sizeof status, "let go: save, or a black key");
        keep_was = ui.keep_down, ready_was = ui_save_ready();
    }
    controls_scan();
    app_service();
    {
        static int first = 1;               /* (the hang line's step: the main loop runs) */
        if (first)
            first = 0, BOOT_STEP(13);
    }
    while (controls_event(&e)) {
        pwr_touch();
        /* (a key or a release changes no cell: its wait would end only with the whole screen
         * drawn, at 65 % a second; the slow "turns" of the profile were those, 2026-11-12) */
        if (!ui_ev_at && (e.type == EV_ENC || e.type == EV_BTN_DOWN))
            ui_ev_at = TSCL | 1, ui_ev_enc = e.type == EV_ENC, prof_ui_start();
        if (e.type == EV_ENC || e.type == EV_BTN_DOWN || e.type == EV_BTN_UP)
            drawing = 1;                    /* wake screen immediately on control event (once) */
        list_keys_now();                    /* (the song list's page shown: its keys the lists) */
        if (ui_event(&e, &a))
            act(&a), list_keys_now();
    }
    if (panic_rest && panic_skip)       /* (NO + OK: not in its own pass) */
        panic_skip = 0;
    else if (panic_rest) {              /* OK held's other tracks: one a pass */
        unsigned t = 0;
        if (panic_first && panic_rest >> (panic_first - 1) & 1)
            t = panic_first - 1;
        else
            while (!(panic_rest >> t & 1))
                t++;
        panic_first = 0;
        panic_rest &= ~(1u << t);
        track_use(t), panic(), track_use(focus_track);
    }
    peek_check();
    if (!est_have || blk_n - est_blk >= EST_EVERY) {   /* (cost_estimate(NTRACKS): their sum) */
        unsigned t;
        for (est_line = 0, t = 0; t < NTRACKS; t++)
            est_line += est_trk[t] = cost_track(t, 1);
        est_blk = blk_n, est_have = 1;
    }
    cost_room();                        /* (on a change of voice, limit or track: up to 0.45 ms, here
                                         * with the input that made it, not in the screen's room) */
    PHASE(PH_UI);
    if (disk_req >= 0) {
        shuttle_disk(disk_req);
        disk_req = -1;
    }
    if (seed_blocks >= SEED_BLOCKS && mix[X_SEED] < 0) {
        seed_pick();                        /* the boot's, now there is noise */
        reload_all();
    }
    if (reload_due && (int32_t)(ui.now + 1 - reload_due) >= 0) {
        reload_due = 0;
        reload_all();
    }
    if (settings_due && (int32_t)(ui.now + 1 - settings_due) >= 0)
        settings_due = settings_write() ? ui.now + UI_RATE / 4 + 1 : 0;
    if (songs_moving && !ui.running)        /* the trash's files: at the stop (songs.h) */
        songs_move();
    if (lists_dirty && !ui.running)         /* the song lists' files: stopped (songs.h) */
        lists_flush();
    if (idx_dirty)                          /* the song index's changed blocks (songs.h) */
        idx_write();
    {                                       /* track scope's LEDs: the tracks playing; the focused one */
        unsigned t, m = 0, ph = ui.now / (UI_RATE / 4) % 4;   /* flashes in a second: on 3/4 when */
        for (t = 0; t < NTRACKS; t++) {     /* it sounds, 1/4 when muted or empty (muted and focused */
            int sounds;                     /* showed nothing, the user 2026-11-21) */
            /* a track: a source, a voice or a MIDI effect. A send's module in T1's or T2's FX B
             * slot is the set's (a new song's T2 was lit with no track, the user 2026-11-23) */
            sounds = !track_empty(t) && !tracks[t].muted;
            if (t == focus_track ? (sounds ? ph != 3 : ph == 0) : sounds)
                m |= 1u << t;
            if (tracks[t].mute_due && ui.now / (UI_RATE / 8) % 2)
                m ^= 1u << t;               /* waiting for the grid: blinks */
        }
        ui.track_leds = m;
    }
    {                                       /* the LEDs (PLAN 2.1): REC's the focused track's recording, */
                                            /* OK's what waits or is asked; the set's stage when focused */
        unsigned w;                         /* (notes or audio: the seam says it) */
        unsigned rs = rec_state(focus_track);
        ui.rec = rs == MOD_RS_DUBBING && seq_rmode_of(focus_track) <= 0 ? 3     /* dub: a slow blink */
               : rs >= MOD_RS_RECORDING ? 2 : rs == MOD_RS_ARMED ? 1 : 0;
        ui.waits = anything_due() || anything_asked() || hand_set >= 0;
        w = ui_leds();
        if (set_focus && ui_face() == UI_SOUND_FACE) {
            w = (w & ~0x1Fu) | 1u << set_stage;
            unsigned j, by = master_byp << 3;   /* bypassed: a slow blink, as a track's stage */
            for (j = 0; j < 2; j++)             /* (a send: T1's or T2's FX B) */
                by |= ((j == focus_track ? ui.bypass : tracks[j].bypass) >> S_FX2 & 1u) << (j + 1);
            for (j = 1; j < 4; j++)
                if (by >> j & 1)
                    w = (w & ~(1u << j)) | (ui.now / (UI_RATE / 2) % 2) << j;
        }
        leds(w);
    }
    if (recover_go) {                       /* the unsaved work: its read and load stall some 40 ms */
        recover_go = 0;                     /* (on the unit, playing: 31 late blocks before) */
        audio_drain();
        recover_load();
    }
    if (song_go && (!go_heard || deck_cut_fading()))
        ;                                   /* set after this block's output (a press: "now"): one
                                             * more block, faded, then the stall (else a click); a
                                             * ready deck: its engines' fade first, then the cut */
    else if (song_go && song_tails && !tail_stage && !deck_cut_smooth())
        tail_stage = 1;                     /* one more block first: the tails alone (both buffers) */
    else if (song_go) {                     /* in the clock's time: the sequencers from the grid */
        unsigned t;
        char was[sizeof status];
        song_go = 0;
        if (deck_cut_smooth())
            ;                               /* a cut built in time: faded already, the tails ring on */
        else if (song_tails)                /* the two blocks of tails play through the stall */
            load_tails = 1;
        else
            audio_drain();                  /* the faded block heard, then the stall */
        if (back_due)
            back_apply();
        else if (deck_cut_due())
            deck_cut();                     /* the background deck in (build.h) */
        else
            load_patch(song_due);
        load_tails = 0, tail_stage = 0, song_tails = 0, tail_known = 0;
        memcpy(was, status, sizeof was);
        relaunch_quiet = (1u << NTRACKS) - 1;   /* the song's own (the set list's line stays) */
        for (t = 0; t < NTRACKS; t++)       /* the stall's ticks come next, and with them the grid */
            if ((int32_t)(clk.pos - song_at) >= 0)
                relaunch(t, song_at);
            else
                tracks[t].relaunch_due = 1;
        memcpy(status, was, sizeof was);
    }
    program_out();
    smix_step();
    lanes_step();
    while (midi_read(m)) {
        if (m[0] < 0xF8)
            pwr_touch();
        if (m[0] >= 0xF8)               /* realtime: the clock, the transport */
            clock_midi(m[0]);
        else if (m[0] == 0xF2)          /* Song Position */
            clock_spp(m[1] | m[2] << 7);
        else if ((m[0] & 0xF0) == 0xC0)     /* Program Change: no song (they are ids now: its numbers */
            ;                               /* meant nothing, a stray one stopped the sound; 2026-11-27) */
        else if (midi_map(m))
            ;
        else if ((m[0] & 0xF0) == 0xB0 && (m[1] == 120 || m[1] == 123)) {
            panic();                    /* All Sound Off, All Notes Off: every track's notes, as OK
                                         * held (this one's now, the rest a pass each), but the
                                         * drones play on (a computer sends it at each stop) */
            panic_rest = ((1u << NTRACKS) - 1) & ~(1u << (trk - tracks));
        }
        else if (m[0] < 0xF0 && mpe_track(m))
            ;                           /* a track's MIDI in is the MPE zone: every channel its */
        else if (m[0] < 0xF0 && mix[X_MIDI] < MIDI_MPE - 0.5f && midi_track(m))
            ;                           /* another track's channel: played there */
        else if (m[0] < 0xF0 && mix[X_MIDI] > 0.5f && mix[X_MIDI] < MIDI_MPE - 0.5f
                 && (m[0] & 15) != (unsigned)(mix[X_MIDI] + 0.5f) - 1)
            ;                           /* MIX midi in: another channel's */
        else {
            unsigned t = m[0] & 0xF0;   /* expression goes out with the notes (not MPE's) */
            if (m[0] < 0xF0 && mout() >= MOUT_SOURCE && mix[X_MIDI] < MIDI_MPE - 0.5f
                    && (t == 0xE0 || t == 0xD0 || t == 0xA0 || (t == 0xB0 && (m[1] == 1 || m[1] == 74))))
                out_send(m[0], m[1], m[2]);
            if (!expr_input(m[0], m[1], m[2])) {
                midi_input(m[0], m[1], m[2]);
                if (t == 0x90 && m[2] && (m[0] & 15) && mix[X_MIDI] > MIDI_MPE - 0.5f)
                    mpe_send(m[0] & 15);    /* MPE: what came before the note-on, to it now */
            }
        }
    }
    if (msc.ejected != ejected) {       /* the computer wrote and let go: new modules? */
        ejected = msc.ejected;
        if (ejected && msc.writes != writes) {
            writes = msc.writes;
            /* The computer may have moved or deleted SET.CFG or RECOVER.CFG and put another
             * file in their sectors: the blocks written in place found again first. Kept from
             * before, the next record went into the new SHUTTLE.APP (2026-11-18). */
            if (set_busy)
                flashbg_finish(), set_busy = 0;
            if (rec_busy)
                flashbg_finish(), rec_busy = 0;
            if (idx_busy)
                flashbg_finish(), idx_busy = 0;
            settings_find();
            rec_setup();
            idx_setup();
            rescan_keep();
        }
    }
    stick_watch();
    pwr_service();
    PHASE(PH_DISK);
    if (!drawing && ++blocks % 16 == 0)    /* a region a block until it is all drawn */
        drawing = 1;
    if (drawing) {                      /* only with room left in the block (an overrun is not yet heard,
                                         * audio_hw.h, but the next block then has less) */
        uint32_t t;
        /* After a big action in this pass (a load: input 0.64 ms), the view of what it changed
         * took 0.56 ms against a learned 0.16 and the next block came late: it waits a pass,
         * which then has the whole block's room (2026-11-08). */
        int32_t room = ui_room();
        sh_now[4] = (uint32_t)room, sh_now[5] = room_keep;
        pu_passes += ui_ev_at != 0;
        /* A pass only with room for the view and the least piece worth drawing after it (a knob's
         * value, 0.04 ms): with a quarter of the view on top (0.015 ms) passes made the view and
         * then left every piece out, 455 of 464 while a turn waited 0.6 s (2026-11-21). */
        int32_t need = (int32_t)(view_need + UI_PIECE_MIN + 20000);
        ui_floor_pass = 0;
        if (ph_t[PH_UI] < BLOCK_CYCLES / 4 && room <= need)
            ui_floor_pass = ui_floor();     /* no room: the floor's pass, if it is due and fits */
        if (ph_t[PH_UI] < BLOCK_CYCLES / 4 && (ui_floor_pass || room > need)) {   /* each piece: its own, in show() */
            t = TSCL;
            sc_hurry = ui_ev_at != 0;
            drawing = show();
            if (ui_ev_at) {                 /* (the profile: what the waiting control saw) */
                if (sc_last >= 0)
                    pu_drew |= 1u << (sc_last < 31 ? sc_last : 31);
                else if (sc_skipped)
                    pu_skipped++;
            }
            show_blk = blk_n;
            t = TSCL - t;
            draw_need = t > draw_need ? t : draw_need - draw_need / 256;
            screen_cyc += t;
        } else
            draw_need -= draw_need / 64, pu_noroom += ui_ev_at != 0;   /* tried again in time, should it have been a one-off */
    } else
        pu_idle += ui_ev_at != 0;
    PHASE(PH_SHOW);
    {                                   /* the screen gets what is left (a little always) */
        int32_t left = ui_room();
        uint32_t tf = TSCL;
        int flushed;
        /* (the flush's least, 0.054 ms, only on the floor's pass when there is no room: a few dirty
         * tiles now send in that much, where before less than a band's compare sent nothing) */
        ph_fbud = left > 20000 ? (uint32_t)left : ui_floor_pass ? 20000 : left > 0 ? (uint32_t)left : 0;
        if (ui_ev_at && ui_ev_enc && ui_ev_cell)
            fb_first(ui_ev_list ? UI_LIST_BAND0 : UI_CELL_BAND);    /* a turned knob's cells sent first (a list's rows) */
        flushed = fb_flush(ph_fbud);
        screen_cyc += TSCL - tf;
        /* A knob's turn is on the panel when its cells are: OUT, the status line and the columns
         * move all the time, and waiting for all of it made a turn's wait seconds where its cells
         * were sent in tens of ms (2026-11-21). A key's waits for the screen, as before. */
        if (ui_ev_at && ui_ev_enc && ui_ev_cell && !flushed && !lcd_dma_busy()
                && (ui_ev_list ? !ui_list_dirty() : !fb_bands_dirty(UI_CELL_BAND)))
            flushed = 1;
        if (flushed && (!drawing || ui_ev_cell) && ui_ev_at) {
            uint32_t l = TSCL - ui_ev_at;   /* a control's change is on the panel */
            ui_ev_at = 0, ui_ev_cell = 0, ui_ev_list = 0;
            ui_lat_max = l > ui_lat_max ? l : ui_lat_max, ui_lat_sum += l, ui_lat_n++;
            prof_ui(l);
        }
    }
    PHASE(PH_FLUSH);
    if (block_pct < SNAP_ROOM && ui_room() > (int32_t)SNAP_CYCLES)
        snap_step();                    /* the crash copy, a line where there is room */
    if (keep_take && (!ui.running || (block_pct < SNAP_ROOM && ui_room() > (int32_t)SNAP_CYCLES)))
        keep_step();                    /* KEEP's text, the same way */
    mark_step(0);                       /* BACK's copy of the song being taken (a bounce's) */
    PHASE(PH_SNAP);
}

int main(void)
{
    shuttle_start();
    for (;;)
        shuttle_block();
}
