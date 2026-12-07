/* SPDX-License-Identifier: MIT */
/* The start-up screen: "Shuttle", large, "on Hako" under it, and a bar that fills as it comes up. Drawn with
 * fill() straight to the panel, as the framebuffer isn't in use yet. app_halt() still says in
 * red if the audio doesn't start. */
#ifndef SPLASH_H
#define SPLASH_H

#define SPLASH_STEPS    11                  /* modules, the set, the audio's nine */
#define SPLASH_SCALE    5                   /* seven letters, 6 columns each: 205 of 240 pixels */
#define SPLASH_BAR_X    48
#define SPLASH_BAR_Y    206
#define SPLASH_BAR_W    144
#define SPLASH_ACCENT   BGR565(243, 195, 74)    /* amber, as the focus (R_FOCUS) */
#define SPLASH_DIM      BGR565(42, 50, 68)

static void splash_glyph(int x, int y, const uint8_t *g, uint16_t c)
{
    int r, k;
    for (r = 0; r < 7; r++)
        for (k = 0; k < 5; k++)
            if (g[r] >> (4 - k) & 1)
                fill(x + k * SPLASH_SCALE, y + r * SPLASH_SCALE, SPLASH_SCALE, SPLASH_SCALE, c);
}

static void splash_show(void)
{
    static const uint8_t name[7][7] = {     /* "Shuttle", 5 x 7 each, a row a byte, bit 4 leftmost */
        { 14, 17, 16, 14, 1, 17, 14 }, { 16, 16, 22, 25, 17, 17, 17 }, { 0, 0, 17, 17, 17, 19, 13 },
        { 8, 8, 28, 8, 8, 9, 6 }, { 8, 8, 28, 8, 8, 9, 6 }, { 12, 4, 4, 4, 4, 4, 14 },
        { 0, 0, 14, 17, 31, 16, 14 },
    };
    int i, x0 = (W - (7 * 6 - 1) * SPLASH_SCALE) / 2;
    fill(0, 0, W, H, C_BLACK);
    for (i = 0; i < 7; i++)
        splash_glyph(x0 + i * 6 * SPLASH_SCALE, 100, name[i], i == 6 ? SPLASH_ACCENT : C_WHITE);
    text((W - 7 * 8) / 2, 150, "on Hako", SPLASH_ACCENT, C_BLACK);
    fill(SPLASH_BAR_X, SPLASH_BAR_Y, SPLASH_BAR_W, 4, SPLASH_DIM);
}

/* One bar, shared out by how long each part takes: the font is most of a start when there is
 * one, and the audio's nine steps are over at once. Without a font the bar just jumps over it. */
#define SPLASH_FONT_FROM 5
#define SPLASH_FONT_TO  65
#define SPLASH_PREP_TO  88                  /* then the modules' prepare(): wavetable's banks */

static void splash_to(unsigned percent)
{
    fill(SPLASH_BAR_X, SPLASH_BAR_Y, SPLASH_BAR_W * (int)percent / 100, 4, SPLASH_ACCENT);
}

static void splash_step(void)
{
    static unsigned done;
    static const uint8_t at[SPLASH_STEPS] = { SPLASH_FONT_FROM, 90, 91, 92, 93, 94, 95, 96, 97, 98, 100 };
    if (done < SPLASH_STEPS)
        splash_to(at[done++]);
}

/* The sound font, the one long wait: its share of the bar, and its name under it. */
static void splash_font(unsigned percent)
{
    static int shown = -1;
    if (shown < 0)
        text((W - 10 * 8) / 2, SPLASH_BAR_Y + 12, "sound font", SPLASH_DIM, C_BLACK);
    if ((int)percent != shown)
        splash_to(SPLASH_FONT_FROM + (SPLASH_FONT_TO - SPLASH_FONT_FROM) * (percent > 100 ? 100 : percent) / 100);
    shown = (int)percent;
}

/* A module's prepare() at start (wavetable's banks, about 2 s): its name under the bar in place
 * of the font's, and the bar from the font's end on. Called with the file's number, once per
 * piece; the name is drawn when the file changes. */
static void splash_prep(const char *name, unsigned file, unsigned percent)
{
    static int named = -1;
    if ((int)file != named) {
        int n = (int)strlen(name);
        fill(0, SPLASH_BAR_Y + 12, W, 16, C_BLACK);
        text((W - n * 8) / 2, SPLASH_BAR_Y + 12, name, SPLASH_DIM, C_BLACK);
        named = (int)file;
    }
    splash_to(SPLASH_FONT_TO + (SPLASH_PREP_TO - SPLASH_FONT_TO) * (percent > 100 ? 100 : percent) / 100);
}

#endif
