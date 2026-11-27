/* Shuttle (app/main.c) on the computer: this app.h stands in for sdk/app.h and the
 * hardware below it (the LCD, the controls, the codec, USB MIDI, the USB disk, the rescue
 * timer). Put tools/hostrack before sdk on the include path; it also replaces ffdisk.h
 * (FatFs over a disk image in RAM) and modload.h (the modules linked in, found by the
 * name in each .MOD file). The program around it (tools/hostrack/hostrack.h) calls 
 * Shuttle's shuttle_start() and then shuttle_block() for each block, so a test (or the browser)
 * drives it a block at a time. */
#ifndef HOSTRACK_APP_H
#define HOSTRACK_APP_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W               240
#define H               320
#define BGR565(r, g, b) ((uint16_t)(((b) >> 3) << 11 | ((g) >> 2) << 5 | (r) >> 3))
#define C_BLACK         BGR565(0, 0, 0)
#define C_WHITE         BGR565(255, 255, 255)
#define C_RED           BGR565(255, 0, 0)
#define C_GREEN         BGR565(0, 255, 0)
#define C_YELLOW        BGR565(255, 255, 0)
#define C_CYAN          BGR565(0, 255, 255)
#define C_BLUE          BGR565(0, 0, 255)
#define C_MAGENTA       BGR565(255, 0, 255)
#define NOINIT
#define ALIGNED(n)      __attribute__((aligned(n)))
#define CYCLES_PER_MS   372000u
#define BOOT_STEP(n)    ((void)0)
#define BLOCK_FRAMES    64

/* the cycle counter: the blocks so far, and a little for each look (so a loop that waits
 * on it ends) */
static uint32_t hr_cycles;
#define TSCL            (hr_cycles += 50)

/* the panel: the framebuffer's writes land in hr_lcd (fb.h's runs, through a window) */
static uint16_t hr_lcd[W * H];
static unsigned hr_wx0, hr_wx1, hr_wy, hr_wx, hr_lcd_writes;
static void lcd_window(unsigned x0, unsigned y0, unsigned w, unsigned h)
{
    (void)h;
    hr_wx0 = hr_wx = x0, hr_wx1 = x0 + w, hr_wy = y0;
}
static void dcs_data(uint16_t v)
{
    if (hr_wy < H && hr_wx < W)
        hr_lcd[hr_wy * W + hr_wx] = v;
    if (++hr_wx == hr_wx1)
        hr_wx = hr_wx0, hr_wy++;
    hr_lcd_writes++;
}
#define FB_CYCLES()     ((uint32_t)(hr_lcd_writes * 186u))
static void (*app_idle_hook)(void);
static void (*resume_hook)(void);           /* (sdk/resume.h: no menu to go back from here) */
static unsigned lcd_dma_busy(void) { return 0; }     /* (the DMA as writes, done at once) */
static void lcd_dma(const uint16_t *px, unsigned x, unsigned y, unsigned w, unsigned h)
{
    unsigned i;
    lcd_window(x, y, w, h);
    for (i = 0; i < w * h; i++)
        dcs_data(px[i]);
}
static void text(unsigned x, unsigned y, const char *s, uint16_t fg, uint16_t bg)  /* (the start-up's only) */
{
    (void)x, (void)y, (void)s, (void)fg, (void)bg;
}
static void fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t c)
{
    unsigned i, j;
    for (j = y; j < y + h && j < H; j++)
        for (i = x; i < x + w && i < W; i++)
            hr_lcd[j * W + i] = c;
}
#include "font15.h"

/* the launcher's word on the app's folder (sdk/launch.h): what a test sets, "" none (SHUTTLE_HOME) */
static char hr_home[24];
static int launch_home(char *dir, unsigned n)
{
    if (!hr_home[0] || strlen(hr_home) + 1 > n)
        return 0;
    memcpy(dir, hr_home, strlen(hr_home) + 1);
    return 1;
}

/* the lab text (lab.py text): con_line's rows */
#define CON_COLS        (W / 7)
#define CON_ROWS        18
static char con_want[CON_ROWS][CON_COLS + 1];
static void con_line(unsigned row, const char *s, uint16_t fg)
{
    (void)fg;
    if (row < CON_ROWS)
        snprintf(con_want[row], sizeof con_want[row], "%s", s);
}
static void con_print(unsigned row, unsigned col, const char *s, uint16_t fg)
{
    (void)col;
    con_line(row, s, fg);
}

/* the controls: events the harness posts */
enum { EV_KEY_DOWN = 1, EV_KEY_UP, EV_BTN_DOWN, EV_BTN_UP, EV_ENC };
enum {
    BTN_OSCILLATOR = 0, BTN_ARPSEQ = 1, BTN_PLUS = 2, BTN_MENU = 3,
    BTN_ENVELOPE = 4, BTN_MINUS = 6, BTN_DOWN = 7,
    BTN_FILTER = 8, BTN_SAVE = 10, BTN_UP = 11,
    BTN_EFFECTS = 12, BTN_TAP = 14, BTN_OK = 15,
};
enum { ENC_TYPE, ENC_1, ENC_2, ENC_3, ENC_4, NENC };
struct event { uint8_t type, id; int8_t delta; };
#define NEVENTS         64
static struct event ctl_ring[NEVENTS];
static unsigned ctl_head, ctl_tail, hr_leds;
static void post(uint8_t type, uint8_t id, int8_t delta)
{
    unsigned next = (ctl_head + 1) % NEVENTS;
    if (next == ctl_tail)
        return;
    ctl_ring[ctl_head] = (struct event){ type, id, delta };
    ctl_head = next;
}
static int controls_event(struct event *e)
{
    if (ctl_tail == ctl_head)
        return 0;
    *e = ctl_ring[ctl_tail];
    ctl_tail = (ctl_tail + 1) % NEVENTS;
    return 1;
}
static void controls_scan(void) {}
static void leds(unsigned mask) { hr_leds = mask; }

/* USB MIDI: a queue in, a log out */
#define HR_MIDI         256
static uint8_t hr_in[HR_MIDI][3], hr_out[HR_MIDI][3];
static unsigned hr_in_head, hr_in_tail, hr_nout;
static int midi_read(uint8_t m[3])
{
    if (hr_in_tail == hr_in_head)
        return 0;
    memcpy(m, hr_in[hr_in_tail], 3);
    hr_in_tail = (hr_in_tail + 1) % HR_MIDI;
    return 1;
}
static void midi_send(uint8_t st, uint8_t d1, uint8_t d2)
{
    if (hr_nout < HR_MIDI)
        hr_out[hr_nout][0] = st, hr_out[hr_nout][1] = d1, hr_out[hr_nout][2] = d2, hr_nout++;
}
static void hr_midi_in(uint8_t st, uint8_t d1, uint8_t d2)
{
    unsigned next = (hr_in_head + 1) % HR_MIDI;
    if (next != hr_in_tail)
        hr_in[hr_in_head][0] = st, hr_in[hr_in_head][1] = d1, hr_in[hr_in_head][2] = d2, hr_in_head = next;
}

/* the USB disk, as the computer sees it */
static struct { unsigned mounted, ejected, writes, unit, attention; } msc;
static int msc_take(void) { if (msc.mounted && !msc.unit) return 0; msc.unit = 1; return 1; }
static int msc_give(void) { if (msc.unit) msc.unit = 0, msc.ejected = msc.mounted = 0; return 1; }
static int (*reload_disk_hook)(int unit);
static void (*reload_leave_hook)(void);
static void (*power_off_hook)(void);

/* the rescue timer's lab line */
static struct { unsigned armed, live, ticks, watch, starting; } rescue;
static unsigned rescue_ifr(void) { return 0; }

/* the audio: a block is ready whenever Shuttle asks (hostrack.h calls shuttle_block) */
static unsigned audio_late, audio_overrun;
static uint32_t audio_idle_max;            /* (audio_hw.h's longest idle call: none here) */
static uint32_t audio_wait;                 /* the host never waits */
static unsigned audio_waits;
static int32_t hr_out_block[2 * BLOCK_FRAMES], hr_in_block[2 * BLOCK_FRAMES];
static unsigned hr_sync_out;
static unsigned hr_silences;                /* Shuttle stopped the sound to wait (a test counts) */
#define audio_silences hr_silences
static void audio_silence(void) { hr_silences++; }
static void audio_drain(void) {}
static void audio_start_dma(void (*report)(int)) { report(1); }
static int32_t *audio_block(void) { return hr_out_block; }
static void audio_done(void) {}
static const int32_t *audio_input(void) { return hr_in_block; }
static int hr_sync_fail;                    /* the codec not answering (shuttle_test) */
static int audio_sync_out(unsigned on) { hr_sync_out = on; return !hr_sync_fail; }

static void app_begin(void) {}
static void app_service(void) {}
static void app_poll(void) {}
static void app_progress(void) {}
static void app_halt(const char *msg)
{
    fprintf(stderr, "shuttle halted: %s\n", msg);
    exit(1);
}

#endif
