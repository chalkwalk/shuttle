/* SPDX-License-Identifier: MIT */
/* scrolltest: does the ELZ_1's panel scroll by itself? (seq2's roll, docs/design/2026-12-01-seq2-design.md)
 *
 * MIPI DCS vertical scrolling: VSCRDEF (0x33) splits the panel into a fixed top, a scrolling middle
 * and a fixed bottom; VSCRSADD (0x37) says which memory row the middle starts at. Only someone
 * looking at the unit can tell whether it works: `hako screen shot` reads RAM, never the panel.
 *
 * What it shows, for about 25 seconds, then the screen as it was (NORON, 0x13) and a word:
 *   - a blue band at the top and a grey one at the bottom with words in them: they must stay put;
 *   - between them (the roll's rows, 58-179) numbered stripes:
 *     phase 1 (10 s): they move up, one row every 30 ms: the panel scrolls;
 *     phase 2 (10 s): a red bar is written into memory row 100 each second while it scrolls on;
 *       it moves with the stripes (writes go to memory rows, which the scroll doesn't move: fb.h
 *       would need to know the offset) or stays (the panel maps writes too);
 *     phase 3: scrolling off (NORON): the stripes back where they were drawn.
 * If nothing moves in phase 1, the panel ignores 0x33/0x37. Three clicks of the power button
 * leave at any time. Build and run: tests/unit/scrolltest/run.sh. */
/* (the console rows: written by nothing here, so never drawn) */
#include "app.h"

#define TFA     58                          /* the fixed top: the status line and the chain */
#define VSA     122                         /* the roll */
#define BFA     (320 - TFA - VSA)

static void vscrdef(unsigned top, unsigned mid, unsigned bot)
{
    dcs_cmd(0x33);
    dcs_data(top >> 8), dcs_data(top & 0xFF), dcs_data(mid >> 8), dcs_data(mid & 0xFF);
    dcs_data(bot >> 8), dcs_data(bot & 0xFF);
}
static void vscrsadd(unsigned row)
{
    dcs_cmd(0x37);
    dcs_data(row >> 8), dcs_data(row & 0xFF);
}
static void wait_ms(unsigned ms)            /* with the app kept reachable (three clicks, `hako`) */
{
    while (ms--)
        app_service(), delay_ms(1);
}
static void stripes(void)
{
    unsigned r;
    char s[8];
    for (r = 0; r < VSA; r += 10) {
        unsigned h = r + 10 > VSA ? VSA - r : 10;
        fill(0, TFA + r, 240, h, (r / 10) & 1 ? BGR565(40, 40, 60) : BGR565(20, 90, 60));
        if (h >= 10) {
            s[0] = (char)('0' + r / 100), s[1] = (char)('0' + r / 10 % 10), s[2] = 0;
            text(4, TFA + r - 2, s, C_WHITE, (r / 10) & 1 ? BGR565(40, 40, 60) : BGR565(20, 90, 60));
        }
    }
}

int main(void)
{
    unsigned k, off = 0;
    app_begin();
    lcd_dma_wait();
    fill(0, 0, 240, TFA, BGR565(20, 40, 140));
    text(6, 4, "TOP: must stay put", C_WHITE, BGR565(20, 40, 140));
    text(6, 24, "phase 1: stripes move up?", C_YELLOW, BGR565(20, 40, 140));
    fill(0, TFA + VSA, 240, BFA, BGR565(60, 60, 60));
    text(6, TFA + VSA + 8, "BOTTOM: must stay put", C_WHITE, BGR565(60, 60, 60));
    text(6, TFA + VSA + 30, "3 clicks of power: out", C_WHITE, BGR565(60, 60, 60));
    stripes();
    vscrdef(TFA, VSA, BFA);
    for (k = 0; k < 10000 / 30; k++) {      /* phase 1: a row every 30 ms */
        off = (off + 1) % VSA, vscrsadd(TFA + off);
        wait_ms(30);
    }
    fill(6, 24, 228, 16, BGR565(20, 40, 140));
    text(6, 24, "phase 2: red bar moves too?", C_YELLOW, BGR565(20, 40, 140));
    for (k = 0; k < 10000 / 30; k++) {      /* phase 2: a red bar into memory row 100 each second */
        if (k % 33 == 0)
            fill(60, 100, 120, 3, C_RED);
        off = (off + 1) % VSA, vscrsadd(TFA + off);
        wait_ms(30);
    }
    dcs_cmd(0x13);                          /* phase 3: normal display (scrolling off) */
    fill(6, 24, 228, 16, BGR565(20, 40, 140));
    text(6, 24, "phase 3: still, as drawn", C_YELLOW, BGR565(20, 40, 140));
    for (;;)
        wait_ms(100);
}
