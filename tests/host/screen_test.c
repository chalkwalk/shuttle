/* Host test of sdk/fb.h and Shuttle's screen (app/screen.h): draw each stage's view,
 * flush with a small budget per call as on the unit, and check that the panel (followed
 * through its DCS commands by lcd_shadow.h) ends equal to the framebuffer, and that a
 * redraw with nothing changed sends nothing.
 *   screen_test [DIR]    also writes DIR/screen-<view>.ppm to look at */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: screen: " __VA_ARGS__); puts(""); exit(1); } } while (0)

#define W 240
#define H 320
#define BGR565(r, g, b) ((uint16_t)(((b) >> 3) << 11 | ((g) >> 2) << 5 | (r) >> 3))
static uint32_t fake_reg, writes;
static uint32_t *reg32(int a) { writes += a == 2; return &fake_reg; }  /* counts the data writes */
#define REG32(a) (*reg32(a))
#define LIDD_CS0_ADDR 1
#define LIDD_CS0_DATA 2
#include "lcd_shadow.h"
static void lcd_window(unsigned x0, unsigned y0, unsigned w, unsigned h)
{
    dcs_cmd(0x2A); dcs_data(x0 >> 8); dcs_data(x0 & 0xFF); dcs_data((x0 + w - 1) >> 8); dcs_data((x0 + w - 1) & 0xFF);
    dcs_cmd(0x2B); dcs_data(y0 >> 8); dcs_data(y0 & 0xFF); dcs_data((y0 + h - 1) >> 8); dcs_data((y0 + h - 1) & 0xFF);
    dcs_cmd(0x2C);
}
/* the cycle counter: each write to the panel costs the unit about 0.5 µs = 186 cycles */
#define FB_CYCLES() ((uint32_t)(writes * 186u))
#ifdef FB_DMA                               /* (built both ways by run.sh) the DMA as writes, done at once */
static unsigned lcd_dma_busy(void) { return 0; }
static void lcd_dma(const uint16_t *px, unsigned x, unsigned y, unsigned w, unsigned h)
{
    unsigned i;
    lcd_window(x, y, w, h);
    for (i = 0; i < w * h; i++)
        dcs_data(px[i]);
}
#endif
#include "font15.h"
#include "fb.h"
#include "screen.h"
/* seq2 itself (its roll is its own canvas since 2.3): its state and draw() to drive the canvas */
#define create s2_create
#define set_param s2_set_param
#define label s2_label
#define params s2_params
#define page_map s2_page_map
#define page_names s2_page_names
#define page_view s2_page_view
#define module_desc s2_module_desc
#define state s2_state
#define note s2_note
#define draw s2_draw
#define view s2_view
#include "../../modules/seq2/seq2.c"
#undef create
#undef set_param
#undef label
#undef params
#undef page_map
#undef page_names
#undef page_view
#undef module_desc
#undef state
#undef note
#undef draw
#undef view

static unsigned flush_all(void)
{
    unsigned calls = 0;
    while (!fb_flush(372000u * 4 / 10)) {  /* 0.4 ms a block */
        calls++;
        CHECK(calls < 2000, "flush never finished");
    }
    return calls;
}

static void ppm(const char *dir, const char *name)
{
    char path[512];
    FILE *f;
    unsigned i;
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/screen-%s.ppm", dir, name);
    f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (i = 0; i < W * H; i++) {
        uint16_t v = lcd_shadow[i];
        unsigned b = v >> 11, g = v >> 5 & 63, r = v & 31;
        fputc(r * 255 / 31, f), fputc(g * 255 / 63, f), fputc(b * 255 / 31, f);
    }
    fclose(f);
}

static const struct mod_param euclid_p[] = {
    { "mode", "", 0, 9, 1, MOD_INT }, { "octaves", "", 1, 4, 1, MOD_INT },
    { "pat steps", "", 1, 32, 8, MOD_INT }, { "pat beats", "", 0, 32, 8, MOD_INT },
    { "pat offset", "", 0, 31, 0, MOD_INT }, { "rhy steps", "", 1, 32, 8, MOD_INT },
    { "rhy beats", "", 0, 32, 5, MOD_INT }, { "rhy offset", "", 0, 31, 0, MOD_INT },
    { "tempo", "BPM", 40, 240, 120, MOD_INT }, { "rate", "/bt", 1, 8, 4, MOD_INT },
    { "gate", "%", 5, 100, 80, MOD_LIN },
};
static const float euclid_v[] = { 1, 1, 4, 3, 0, 8, 5, 0, 122, 4, 80 };
static const struct mod_param saw_p[] = {
    { "wave", "", 0, 3, 0, MOD_INT }, { "width", "%", 0, 100, 50, MOD_LIN },
    { "cutoff", "Hz", 20, 20000, 2000, MOD_EXP }, { "reso", "%", 0, 100, 20, MOD_LIN },
};
static const float saw_v[] = { 1, 50, 1200, 35 };

/* the status line is two pieces now (the bar and the left, then the right): all of it */
static int status_all(const struct shuttle_view *t)
{
    int n = 0;
    while (sc_status(t))
        n++;
    return n;
}

/* a canvas that draws past the body and past its budget (the canvas's cut and clip) */
static unsigned cv_calls;
static void cv_greedy(void *mem, unsigned page, const struct mod_canvas *c)
{
    int i;
    (void)mem, (void)page;
    cv_calls++;
    c->rect(c, -20, -20, c->w + 40, c->h + 40, R_ACCENT);
    for (i = 0; i < 20; i++)
        c->rect(c, 0, 0, c->w, c->h, R_ACCENT);
}
static const char *test_label(unsigned i, float x) { (void)i, (void)x; return "C4+"; }

/* The list piece's tests (screen v2 stage 6): rows by number, a detail each, one name long */
static unsigned lt_asked;                   /* the highest row asked for, +1 */
static const char *lt_row(const struct shuttle_view *v, unsigned i, const char **detail)
{
    static char name[64], det[16];
    (void)v;
    if (i + 1 > lt_asked)
        lt_asked = i + 1;
    if (i == 1)
        snprintf(name, sizeof name, "a very long name that runs on and on and on");
    else
        snprintf(name, sizeof name, "row %u", i);
    snprintf(det, sizeof det, "MIT %u", i);
    *detail = det;
    return name;
}
static int lt_muted(const struct shuttle_view *v, unsigned i) { (void)v; return i == 1; }
/* The list alone, on a cleared body: what it draws, nothing else's */
static unsigned lt_draw(const struct shuttle_view *v, int fresh)
{
    unsigned k = 0;
    if (fresh) {
        sc_list_reset();
        fb_rect(0, SC_BODY_Y, W, SC_BODY_END - SC_BODY_Y, S_BG);
    }
    strcpy(sc_sig[5], "drawn");
    while (sc_list(v) && k < 100)
        k++;
    return k;
}
static unsigned lt_count(int x0, int x1, int y0, int y1, uint16_t c)  /* pixels of c in [x0,x1) x [y0,y1) */
{
    unsigned n = 0;
    int x, y;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            n += fb[y * W + x] == c;
    return n;
}
static int lt_ink_right(int y0, int y1)     /* the rightmost pixel not the background, x < 231 */
{
    int x, y, r = -1;
    for (y = y0; y < y1; y++)
        for (x = 0; x < 231; x++)
            if (fb[y * W + x] != S_BG && fb[y * W + x] != S_CELL && x > r)
                r = x;
    return r;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : 0;
    static uint8_t notes[128];
    struct shuttle_view v;
    unsigned i, calls;
    uint32_t before;
    {                                       /* the small font (screen v2): 6x10, 6 px a letter, nothing
                                             * outside its 10 rows */
        unsigned x, y, in = 0, out = 0;
        fb_rect(0, 0, W, 40, S_BG);
        CHECK(sc_small(10, 10, "Ab", S_TEXT, S_BG) == 12, "small: width of Ab");
        CHECK(sc_small_width("abc") == 18, "small: width of abc");
        for (y = 0; y < 40; y++)
            for (x = 0; x < 40; x++)
                if (fb[y * W + x] == S_TEXT)
                    *(y >= 10 && y < 20 && x >= 10 && x < 22 ? &in : &out) += 1;
        CHECK(in > 10 && !out, "small: ink in its box %u, outside %u", in, out);
        sc_cap(30, 0, 'M', S_TEXT);
        for (y = 0, in = 0; y < 8; y++)
            for (x = 30; x < 35; x++)
                in += fb[y * W + x] == S_TEXT;
        CHECK(in > 5, "small: the M cap drew %u", in);
    }
    {                                       /* a pick table's column names fit their 46 px (the user,
                                             * 2026-11-30: wavedrum's "kick start" ran into the next) */
        char s[16];
        CHECK(!strcmp(sc_col_name(s, sizeof s, "ratio 1", 44), "ratio"), "col name: '%s', not ratio", s);
        CHECK(!strcmp(sc_col_name(s, sizeof s, "kick start", 44), "start"), "col name: '%s', not start", s);
        CHECK(!strcmp(sc_col_name(s, sizeof s, "level", 44), "level"), "col name: '%s', not level", s);
        CHECK(fb_text_width(sc_col_name(s, sizeof s, "snare noise", 44), 1) <= 44, "col name '%s' too wide", s);
        /* the timing marks keep up with the music at any load (the user, 2026-11-29: at 100 BPM
         * seq lit 8 of its 16 steps): 16ths at 150 BPM are 100 ms apart */
        CHECK(sc_rate_ms(100, SC_PLAY_FAST_MS, SC_PLAY_SLOW_MS) <= 100, "the playhead's ceiling at full load: %u ms",
              (unsigned)sc_rate_ms(100, SC_PLAY_FAST_MS, SC_PLAY_SLOW_MS));
        CHECK(sc_rate_ms(100, SC_BAR_FAST_MS, SC_BAR_SLOW_MS) <= 100, "bar.beat's ceiling at full load: %u ms",
              (unsigned)sc_rate_ms(100, SC_BAR_FAST_MS, SC_BAR_SLOW_MS));
        /* and a pick page's knobs: "metal e" said nothing (the user, 2026-11-30) */
        CHECK(!strcmp(sc_knob_word("metal end", 1, 7), "end"), "knob on a pick page: '%s'", sc_knob_word("metal end", 1, 7));
        CHECK(!strcmp(sc_knob_word("metal end", 0, 7), "metal end"), "knob elsewhere: '%s'", sc_knob_word("metal end", 0, 7));
        CHECK(!strcmp(sc_knob_word("ratio 1", 1, 7), "ratio 1"), "a name that fits: '%s'", sc_knob_word("ratio 1", 1, 7));
    }
    {                                       /* fb_line ends at its end, every slope (it once ran on
                                             * forever from 190,165 to 194,167: the EQ's curve) */
        int x0, y0, dx, dy;
        alarm(10);
        for (x0 = 181; x0 < 200; x0 += 3)
            for (y0 = 150; y0 < 170; y0 += 3)
                for (dx = -9; dx <= 9; dx++)
                    for (dy = -9; dy <= 9; dy++) {
                        fb_pixel(x0 + dx, y0 + dy, 0);
                        fb_line(x0, y0, x0 + dx, y0 + dy, 0x1234);
                        CHECK(fb[(y0 + dy) * W + x0 + dx] == 0x1234, "fb_line %d,%d to %d,%d: no end", x0, y0, x0 + dx, y0 + dy);
                    }
        alarm(0);
    }

    memset(&v, 0, sizeof v);
    v.patch = v.patch_shown = 7, snprintf(v.song, sizeof v.song, "FaWi");   /* (a song by its short form: names.h) */
    v.bpm10 = 1220, v.running = 1, v.bar = 12, v.beat = 3, v.cpu = 38, v.clock = "INT";
    v.stage_mod[0] = "euclid", v.stage_mod[1] = "polysaw", v.stage_mod[2] = "delay";
    v.stage_mod[3] = "reverb", v.stage_mod[4] = "mix";
    v.bypass = 1u << 2;
    v.levels[0] = 100, v.levels[1] = 90, v.levels[2] = 60, v.levels[3] = 35, v.levels[4] = 80;
    v.peak = 0.55f, v.voices = 4, v.notes = notes;
    notes[60] = notes[64] = notes[67] = 1;

    fb_invalidate();                        /* the panel at power-on: unknown */
    screen_reset();
    /* SOURCE: euclid */
    v.focus = 0, v.mod_name = "euclid", v.licence = "MIT", v.params = euclid_p, v.values = euclid_v;
    v.nparams = 11, v.page = 1, v.view = VIEW_KIND, v.kind = MOD_VIEW_RINGS;  /* (euclid's rings, 2.3) */
    v.kv.n = 2, v.kv.lit = v.kv.cursor = 255, v.kv.cap[0] = "RHYTHM", v.kv.cap[1] = "PATTERN", v.kv.cap[2] = "UP";
    v.kv.u.ring[0].steps = 8, v.kv.u.ring[0].pulses = 5, v.kv.u.ring[0].pos = -1;
    v.kv.u.ring[1].steps = 4, v.kv.u.ring[1].pulses = 3, v.kv.u.ring[1].pos = -1;
    screen_draw_all(&v);
    calls = flush_all();
    CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "the panel differs from the framebuffer after a full flush");
    printf("screen: the first full screen took %u blocks at 0.4 ms (%u px written)\n", calls + 1, writes);
#ifdef FB_DMA
    /* 0.4 ms holds a few rows of a band at this test's 186 cycles a pixel: the bands must go in
     * parts (a whole band whatever the budget made late blocks on the unit, 2026-11-15), and the
     * panel still ends as the framebuffer (checked above) */
    CHECK(fb_dma_split > 0, "no band was sent in parts: a band went whole past its budget");
    CHECK(fb_px16 > 16u * 150 && fb_px16 < 16u * 220, "the learned cost a pixel is %u/16 cycles, not ~186", fb_px16);
#endif
    ppm(dir, "source");

    before = writes;
    screen_draw_all(&v);
    CHECK(fb_flush(1000000) && writes == before, "a redraw with nothing changed wrote %u px", writes - before);
    /* the knob cells (screen v2, stage 4): 50 px, 252-301, the name on top in 6x10 and the ring
     * under it, nothing of the ring in the name's rows or past the cell */
    CHECK(fb[301 * W + 40] == S_CELL && fb[302 * W + 40] == S_BG && fb[(SC_BOT_Y + 14) * W + 40] != S_CELL,
          "the knob cells run into the bottom bar (%04x %04x)", fb[301 * W + 40], fb[302 * W + 40]);
    CHECK(fb[SC_KNOB_Y * W + 40] == S_CELL && fb[(SC_KNOB_Y - 1) * W + 40] != S_CELL && SC_KNOB_Y == 252,
          "the knob cells aren't 50 px from 252 (%04x %04x)", fb[SC_KNOB_Y * W + 40], fb[(SC_KNOB_Y - 1) * W + 40]);
    {
    unsigned px;
    for (px = 0, i = 0; i < W * 10; i++)    /* (rows 252-263: the names') */
        px += fb[(SC_KNOB_Y + 2 + i / W) * W + i % W] == SR(R_EDIT) || fb[(SC_KNOB_Y + 2 + i / W) * W + i % W] == S_LINE;
    CHECK(px == 0, "a ring in the knobs' name rows (%u px)", px);
    for (px = 0, i = 0; i < W * 10; i++)
        px += fb[(SC_KNOB_Y + 1 + i / W) * W + i % W] == S_MUTED;
    CHECK(px > 20, "no knob names at the cells' top (%u px)", px);
    }

    {   /* the page row (241-250): the pages by name, the shown one lit on its chip, the others dim;
         * numbers when the module names none; its status word at the right, cyan. No popover:
         * paging leaves the body as it is (the owner, 2026-12-02) */
        static const char *const nm[3] = { "pat", "rhythm", "clock" };
        unsigned lit = 0, dim = 0, cy = 0, bar = 0;
        v.pg_n = 3, v.pg_cur = 1, v.pg_name[0] = nm[0], v.pg_name[1] = nm[1], v.pg_name[2] = nm[2];
        v.status = "run";
        screen_draw_all(&v);
        for (i = 0; i < 36 * 10; i++) {
            uint16_t c1 = fb[(SC_PAGE_Y + i / 36) * W + sc_page_x(&v, 1) + i % 36];
            uint16_t c0 = fb[(SC_PAGE_Y + i / 36) * W + sc_page_x(&v, 0) + i % 18];
            lit += c1 == S_TEXT, dim += c0 == S_DIM, bar += c0 == S_TEXT;
        }
        CHECK(lit > 20 && fb[SC_PAGE_Y * W + sc_page_x(&v, 1)] == S_LINE, "the shown page isn't lit on its chip (%u)", lit);
        CHECK(dim > 10 && bar == 0, "another page isn't dim (%u dim, %u lit)", dim, bar);
        for (i = 0; i < 40 * 10; i++)
            cy += fb[(SC_PAGE_Y + i / 40) * W + W - 40 + i % 40] == SR(R_INFO);
        CHECK(cy > 10, "no status word at the page row's right (%u)", cy);
        v.pg_name[0] = v.pg_name[1] = v.pg_name[2] = 0;
        screen_draw_all(&v);
        CHECK(sc_page_x(&v, 1) - sc_page_x(&v, 0) < 20, "no names: not numbers (%d apart)", sc_page_x(&v, 1) - sc_page_x(&v, 0));
        for (lit = 0, i = 0; i < 12 * 10; i++)
            lit += fb[(SC_PAGE_Y + i / 12) * W + sc_page_x(&v, 1) + i % 12] == S_TEXT;
        CHECK(lit > 5, "no names: the shown number not lit (%u)", lit);
        v.pg_cur = 2;                       /* paged: the row follows, no popover over the body */
        screen_draw_all(&v);
        for (bar = 0, i = 0; i < W; i++)
            bar += fb[150 * W + i] == S_BAR;
        CHECK(bar < W / 2, "paging covered the body (%u px of bar)", bar);
        v.pg_n = 0, v.status = 0;
        screen_draw_all(&v);
        flush_all();
    }

    {   /* colours by function (screen v2, stage 4): two themes of roles, every colour a role's */
        uint16_t was = sc_theme[1][R_TEXT];
        unsigned pal = sc_pal;
        CHECK(R_ROLES >= 20 && sc_theme[0][R_TEXT] == SC(233, 237, 243) && sc_theme[0][R_BG] == SC(0, 0, 0)
              && sc_theme[1][R_BG] == SC(22, 8, 30), "the themes aren't today's palettes");
        sc_theme[1][R_TEXT] = 0x1234, sc_pal = 1;
        CHECK(SR(R_TEXT) == 0x1234 && S_TEXT == 0x1234, "theme 1 doesn't set the text's colour");
        sc_pal = 0;
        CHECK(S_TEXT == sc_theme[0][R_TEXT] && SR(R_EDIT) == sc_theme[0][R_EDIT] && S_HALF == SR(R_HALF) && S_BAR_NEAR == SR(R_LOAD_NEAR),
              "an S_ colour isn't its role's");
        sc_theme[1][R_TEXT] = was, sc_pal = pal;
    }
    {   /* ABI 2.3 (screen v2 stage 5): view kinds and a canvas appended to the desc; modules draw in
         * roles, MOD_R_* the same numbers as the screen's */
        CHECK(MOD_ABI == 0x205u && MOD_ABI_MIN == 0x200u, "MOD_ABI %x", MOD_ABI);
        CHECK(offsetof(struct mod_desc, page_view) > offsetof(struct mod_desc, chop)
              && offsetof(struct mod_desc, view) > offsetof(struct mod_desc, page_view)
              && offsetof(struct mod_desc, draw) > offsetof(struct mod_desc, view), "2.3's fields not appended");
        CHECK(offsetof(struct mod_desc, prepare) > offsetof(struct mod_desc, tables), "2.5's prepare not appended");
        CHECK(MOD_VIEW_NONE == 0 && MOD_VIEW_CANVAS == 8, "the kinds' numbers");
        CHECK(MOD_R_BG == R_BG && MOD_R_TEXT == R_TEXT && MOD_R_EDIT == R_EDIT && MOD_R_SOUNDING == R_SOUNDING
              && MOD_R_KEY_B == R_KEY_B && MOD_R_LANE_IN == R_LANE_IN && MOD_R_RECORD == R_RECORD && MOD_R_ROLES == R_ROLES,
              "MOD_R_* aren't the screen's roles");
    }
    {   /* every colour drawn is a role: no hue names and no RGB in the app outside the theme table
         * (the owner, 2026-12-02: the functional palette everywhere, so theming is one table) */
        FILE *g = popen("awk '/^static uint16_t sc_theme/,/^};/ {next} /define SC\\(r, g, b\\)/ {next} "
                        "/S_(AMBER|CYAN|RED|GREEN|BLUE)([^A-Z_]|$)|[^A-Z_]SC\\(|BGR565\\(/ {print FILENAME \":\" FNR}' "
                        "app/*.h app/*.c | grep -v '^app/splash.h:'", "r");
        char line[160];
        unsigned bad = 0;
        while (g && fgets(line, sizeof line, g))
            printf("screen: a colour not a role at %s", line), bad++;
        CHECK(g && pclose(g) >= 0 && bad == 0, "%u colours named by hue or RGB outside the theme table", bad);
    }

    /* VOICE: polysaw, notes sounding */
    v.focus = 1, v.mod_name = "polysaw", v.params = saw_p, v.values = saw_v, v.nparams = 4, v.page = 0;
    v.view = VIEW_KEYS, v.message = "OK loads it, NO cancels";
    before = writes;
    screen_draw_all(&v);
    flush_all();
    CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "VOICE");
    {   /* screen v2, stage 4: the chain in 24-44; no header (no licence while playing); the message
         * a band over the body's foot (225-240), and gone, the body's own rows there again */
        unsigned lic = 0, k;
        CHECK(fb[SC_CHAIN_Y * W + 48 + 10] == SR(R_FOCUS) && fb[(SC_CHAIN_Y + SC_CHAIN_H - 1) * W + 48 + 10] == SR(R_FOCUS)
              && fb[(SC_CHAIN_Y + SC_CHAIN_H) * W + 48 + 10] == S_BG && SC_CHAIN_Y + SC_CHAIN_H < SC_BODY_Y,
              "the focused stage button isn't in 24-44");
        v.licence = "MIT";
        sc_sig[2][0] = 0;
        screen_draw_all(&v);
        for (k = 0; k < 40 * 20; k++)
            lic += fb[(SC_BODY_Y + k / 40) * W + W - 40 + k % 40] == S_DIM;
        CHECK(lic == 0, "a licence while playing (%u px)", lic);
        CHECK(fb[SC_MSG_Y * W + 200] == S_BAR && fb[(SC_MSG_Y + 15) * W + 200] == S_BAR && fb[(SC_MSG_Y - 1) * W + 200] != S_BAR,
              "the message isn't a band at 225-240");
        CHECK(SC_MSG_Y + 16 == SC_BODY_END && SC_BODY_END == SC_PAGE_Y, "the band isn't the body's foot (%d)", SC_MSG_Y);
        v.message = 0;
        screen_draw_all(&v);
        CHECK(fb[(SC_MSG_Y + 8) * W + 200] != S_BAR, "the message band stayed with no message");
        v.licence = 0, v.message = "OK loads it, NO cancels";
        screen_draw_all(&v);
        flush_all();
    }
    printf("screen: SOURCE -> VOICE: %u px written\n", writes - before);
    ppm(dir, "voice");

    {   /* SOURCE: lanes, rows of dots (the user, 2026-11-20: five rings would not sit), the step
         * each lane is on marked, and only the marks drawn as it plays */
        static const struct mod_param lane_p[4] = {
            { "rhythm of", "", 0, 5, 0, MOD_INT }, { "1 steps", "", 1, 32, 16, MOD_INT },
            { "1 beats", "", 0, 32, 4, MOD_INT }, { "1 offset", "", 0, 31, 0, MOD_INT },
        };
        static const float lane_v[4] = { 2, 16, 4, 0 };
        static const float kit[5][4] = { { 16, 4, 0, 36 }, { 16, 2, 4, 38 }, { 12, 5, 0, 42 }, { 7, 3, 1, 39 }, { 32, 9, 2, 46 } };
        struct shuttle_view lv = v;
        unsigned l, guard = 0;
        lv.focus = 0, lv.mod_name = "lanes", lv.params = lane_p, lv.values = lane_v, lv.nparams = 4, lv.page = 0;
        lv.view = VIEW_KIND, lv.kind = MOD_VIEW_LANES, lv.message = 0;   /* (lanes' picture, 2.3) */
        memset(&lv.kv, 0, sizeof lv.kv), lv.kv.n = 5, lv.kv.lit = 2, lv.kv.cursor = 255;
        for (l = 0; l < 5; l++)
            lv.kv.u.ring[l].steps = (uint8_t)kit[l][0], lv.kv.u.ring[l].pulses = (uint8_t)kit[l][1],
            lv.kv.u.ring[l].offset = (uint8_t)kit[l][2], lv.kv.u.ring[l].note = (uint8_t)kit[l][3], lv.kv.u.ring[l].pos = -1;
        while (screen_draw(&lv) && guard++ < 400)
            flush_all();
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "lanes");
        CHECK(fb[sc_klane_y(0) * W + sc_klane_x(&lv.kv, 0)] == SR(R_ACCENT) && fb[sc_klane_y(0) * W + sc_klane_x(&lv.kv, 4)] == SR(R_PULSE)
              && fb[sc_klane_y(0) * W + sc_klane_x(&lv.kv, 5)] == S_DIM, "lane 1: its first beat amber, a beat, a rest");
        CHECK(fb[sc_klane_y(2) * W + sc_klane_x(&lv.kv, 1)] != S_BG && fb[sc_klane_y(2) * W + sc_klane_x(&lv.kv, 12)] == S_BG,
              "lane 3: 12 steps drawn, none past them");
        CHECK(fb[sc_klane_y(4) * W + sc_klane_x(&lv.kv, 31)] != S_BG, "lane 5: all 32 steps");
        for (l = 0; l < 5; l++)
            lv.kv.u.ring[l].pos = 3;
        before = writes;
        while (screen_draw(&lv) && guard++ < 800)
            flush_all();
        flush_all();
        CHECK(fb[(sc_klane_y(1) + 5) * W + sc_klane_x(&lv.kv, 3)] == SR(R_PLAYHEAD), "the step playing marked");
        CHECK(writes - before < 400, "a step on: only the marks (%u px)", writes - before);
        ppm(dir, "lanes");
        lv.kv.u.ring[1].pos = 4;
        while (screen_draw(&lv) && guard++ < 1200)
            flush_all();
        flush_all();
        CHECK(fb[(sc_klane_y(1) + 5) * W + sc_klane_x(&lv.kv, 3)] == S_BG && fb[(sc_klane_y(1) + 5) * W + sc_klane_x(&lv.kv, 4)] == SR(R_PLAYHEAD),
              "the mark moved on");
        printf("screen: lanes drawn and played\n");
    }

    {                                       /* turning: only the value's part redraws, and ends as a fresh cell would */
        static uint16_t turned[W * H];
        static float tv[4];
        static const struct mod_param pan_p[4] = {
            { "wave", "", 0, 3, 0, MOD_INT }, { "pan", "", -100, 100, 0, MOD_LIN },
            { "cutoff", "Hz", 20, 20000, 2000, MOD_EXP }, { "reso", "%", 0, 100, 20, MOD_LIN },
        };
        struct shuttle_view tv_ = v;
        unsigned step, k, px = 0, five;
        for (five = 0; five < 2; five++) {  /* four cells, then five narrow ones (TYPE a knob) */
        memcpy(tv, saw_v, sizeof tv);
        tv_.message = 0, tv_.values = tv, tv_.params = pan_p, tv_.type_param = five;
        screen_draw_all(&tv_);
        flush_all();
        for (step = 0; step < 60; step++) {
            tv[1] = -100 + 200.0f * ((step * 37) % 61) / 60;    /* across zero, both ways */
            tv[2] = 20 + 19980.0f * (step % 11) / 10;
            tv[3] = (float)(step * 7 % 101);
            notes[36 + (step * 13) % 60] ^= 1;  /* keys come and go: white and black */
            notes[36 + (step * 29) % 60] ^= 1;
            before = writes;
            for (k = 0; screen_draw(&tv_); k++)
                ;
            flush_all();
            CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "turn %u: the panel differs", step);
            px += writes - before;
        }
        {                                   /* seq's mode alone, then a message come and gone */
            static const char *const modes[3] = { "run", "rec", "dub" };
            unsigned m;
            for (m = 0; m < 3; m++) {
                tv_.status = modes[m];
                before = writes, k = 0;
                while (screen_draw(&tv_))
                    k++;
                flush_all();
                CHECK(k == 1 && writes - before < 2000, "mode %s: %u pieces, %u px", modes[m], k, writes - before);
            }
            tv_.message = "late: T4 lost a voice";
            screen_draw_all(&tv_);
            tv_.message = 0;
            screen_draw_all(&tv_);
            flush_all();
        }
        memcpy(turned, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&tv_);
        for (i = 0, k = 0; i < W * H; i++)
            k += turned[i] != fb[i];
        CHECK(k == 0, "60 turns (%s) left %u px unlike a fresh screen", five ? "five" : "four", k);
        printf("screen: 60 turns of three knobs (%s cells): %u px a turn\n", five ? "five" : "four", px / 60);
        flush_all();
        px = 0;
        }
    }

    v.message = 0;
    v.focus = 2, v.mod_name = "delay", v.view = VIEW_FX, v.pending = "reverb";
    screen_draw_all(&v);
    flush_all();
    CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "FX A");
    ppm(dir, "fxa");

    {                                       /* the sampler's slice under its knobs (Task 9): columns
                                             * from a source whose loudness grows, their heights
                                             * following it; the start and end marks where asked; a
                                             * redraw in pieces as a fresh one */
        static int16_t src[2][4096];
        static const int16_t *const chunk[2] = { src[0], src[1] };
        static int8_t lo[SC_PIC_W], hi[SC_PIC_W];
        static uint16_t inc[W * H];
        struct shuttle_view wv = v;
        unsigned c, k, h0, h1, rises = 0, prev = 0;
        for (k = 0; k < 8192; k++)          /* a 4 kHz sine, louder along the source (a column: cycles) */
            src[k / 4096][k % 4096] = (int16_t)(30000.0 * k / 8192 * sin(k * 2 * 3.14159265 * 4000 / 48000 + 0.3));
        sc_wave_cols(chunk, 4096, 0, 1, 1.0f, 0, 8192, lo, hi, SC_PIC_W, 19);  /* (the old strip's half: its thresholds) */
        for (c = 0; c < SC_PIC_W; c += 19) {
            unsigned hh = (unsigned)(hi[c] - lo[c]);
            rises += hh >= prev, prev = hh;
        }
        h0 = (unsigned)(hi[2] - lo[2]), h1 = (unsigned)(hi[SC_PIC_W - 3] - lo[SC_PIC_W - 3]);
        CHECK(h0 < 6 && h1 > 30 && rises >= 8, "wave: columns %u .. %u high, rising %u of 12", h0, h1, rises);   /* (16 frames looked at a column: a 4 kHz sine aliases a few) */
        wv.view = VIEW_KEYS, wv.pending = 0, wv.mod_name = "sampler", wv.params = saw_p, wv.values = saw_v, wv.nparams = 4;
        sc_wave_cols(chunk, 4096, 0, 1, 1.0f, 0, 8192, lo, hi, SC_PIC_W, 127);
        wv.view = VIEW_KIND, wv.kind = MOD_VIEW_WAVE, memset(&wv.kv, 0, sizeof wv.kv);   /* (WAVE, 2.3) */
        wv.kv.at = SC_PIC_W, wv.kv.u.wave.lo = lo, wv.kv.u.wave.hi = hi, wv.kv.u.wave.mark[0] = 40, wv.kv.u.wave.mark[1] = 200;
        screen_draw_all(&wv);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "wave");
        ppm(dir, "wave");
        CHECK(fb[(SC_PIC_Y0 + 4) * W + SC_PIC_X0 + 40] == SR(R_MARK) && fb[(SC_PIC_Y1 - 4) * W + SC_PIC_X0 + 200] == SR(R_MARK)
              && fb[(SC_PIC_Y0 + 4) * W + SC_PIC_X0 + 120] != SR(R_MARK), "wave: the marks not at 40 and 200");
        for (c = 0, h0 = h1 = 0; c < 20; c++)   /* lit at the loud end more than the quiet */
            for (k = SC_PIC_Y0; k < SC_PIC_Y1; k++)
                h0 += fb[k * W + SC_PIC_X0 + 5 + c] == S_TEXT, h1 += fb[k * W + SC_PIC_X0 + SC_PIC_W - 25 + c] == S_TEXT;
        CHECK(h1 > 4 * h0 + 20, "wave: %u px lit at the loud end, %u at the quiet", h1, h0);
        wv.kv.u.wave.mark[0] = 60;          /* a mark moved: in pieces, as fresh */
        sc_wave_cols(chunk, 4096, 0, 1, 1.0f, 2000, 6000, lo, hi, SC_PIC_W, 127);
        for (k = 0; screen_draw(&wv) && k < 50; k++)
            ;
        flush_all();
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&wv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "wave: a mark moved left %u px unlike a fresh screen", k);
        wv.view = VIEW_KEYS, wv.kind = 0;   /* gone: the set's columns again, as fresh */
        for (k = 0; screen_draw(&wv) && k < 50; k++)
            ;
        flush_all();
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&wv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "wave: gone left %u px unlike a fresh screen", k);
        flush_all();
        for (c = 0; c < 2; c++) {           /* back and gone again, the columns drawn between */
            wv.view = c ? VIEW_KEYS : VIEW_KIND, wv.kind = c ? 0 : MOD_VIEW_WAVE;
            for (k = 0; screen_draw(&wv) && k < 50; k++)
                ;
            flush_all();
        }
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&wv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "wave: gone again left %u px unlike a fresh screen", k);
        flush_all();
    }

    {                                       /* a sample module's SOURCE page (app/source.h): the
                                             * lines drawn; a line moved and a word changed, drawn in
                                             * pieces, end as a fresh screen would */
        static char rows[20][2][SC_ROW];
        static uint16_t inc[W * H];
        struct shuttle_view sv = v;
        unsigned r, k, lit = 0;
        for (r = 0; r < 20; r++)
            snprintf(rows[r][0], SC_ROW, "src %u", r + 1), snprintf(rows[r][1], SC_ROW, r ? "-" : "A.WAV 90.0");
        sv.view = VIEW_SOURCE, sv.mod_name = "sampler", sv.pending = 0, sv.src_rows = (const char (*)[2][SC_ROW])rows;
        sv.nlist = 20, sv.list_pos = 0, sv.params = saw_p, sv.values = saw_v, sv.nparams = 4, sv.map = 0;
        sc_list_set(&sv);
        CHECK(sv.lst.row && sv.lst.n == 20 && sv.lst.lit == 0 && sv.lst.rows == 10 && !sv.lst.nums, "source: its list");
        screen_draw_all(&sv);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "source");
        for (i = (112 - SC_UP) * W; i < (126 - SC_UP) * W; i++)
            lit += fb[i] == S_TEXT;
        CHECK(lit > 20, "source: the first line not drawn lit (%u px)", lit);
        ppm(dir, "source");
        sv.list_pos = 3, snprintf(rows[3][1], SC_ROW, "> B.WAV"), sc_list_set(&sv);
        for (k = 0; screen_draw(&sv) && k < 50; k++)
            ;
        flush_all();
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&sv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "source: a line moved and a word changed left %u px unlike a fresh screen", k);
        flush_all();
        snprintf(rows[3][1], SC_ROW, "> C.WAV");    /* a word alone (encoder 1 on a line) */
        for (k = 0; screen_draw(&sv) && k < 50; k++)
            ;
        flush_all();
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&sv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "source: a word changed left %u px unlike a fresh screen", k);
        flush_all();
    }

    {                                       /* a control waiting (sc_hurry: a TYPE turn in the picker or a
                                             * list): the list's rows come before the pieces round it (the
                                             * CPU's column here). It draws a row a call; in the round of
                                             * 24 pieces, a detent's ten rows took ten rounds: at 78 % a
                                             * second and more (2026-12-05) */
        static char rows[30][2][SC_ROW];
        struct shuttle_view hv = v;
        unsigned r, k, last_list = 0, first_other = 0, n_list = 0;
        for (r = 0; r < 30; r++)
            snprintf(rows[r][0], SC_ROW, "line %u", r + 1), snprintf(rows[r][1], SC_ROW, "-");
        hv.view = VIEW_SOURCE, hv.mod_name = "sampler", hv.pending = 0, hv.src_rows = (const char (*)[2][SC_ROW])rows;
        hv.nlist = 30, hv.list_pos = 0, hv.params = saw_p, hv.values = saw_v, hv.nparams = 4, hv.map = 0, hv.message = 0, hv.cpu = 10;
        sc_list_set(&hv);
        screen_reset(), screen_draw_all(&hv), flush_all();
        hv.list_pos = 12, hv.cpu = 60, sc_list_set(&hv);
        sc_hurry = 1;
        for (k = 1; k < 200; k++) {
            if (!screen_draw(&hv))
                break;
            if (sc_last == SC_LIST_COST)
                last_list = k, n_list++;
            else if (!first_other)
                first_other = k;
        }
        sc_hurry = 0;
        flush_all();
        CHECK(n_list >= 5 && first_other && last_list < first_other,
              "a control waiting: the list's %u rows done at call %u, another piece drawn first at %u", n_list, last_list, first_other);
    }

    {                                       /* the list piece (screen v2 stage 6, the owner's Q1, Q2, Q5):
                                             * ten rows at 15 px from y 54, the lit one on a chip, the
                                             * detail right-justified to x 229, a thumb always there */
        struct shuttle_view lv = v;
        unsigned k, n, y0 = SC_LIST_Y, ye = SC_LIST_Y + 10 * SC_LIST_DY;
        int dx;
        lv.lst.n = 30, lv.lst.lit = 0, lv.lst.rows = 10, lv.lst.row = lt_row, lv.lst.nums = 0;
        lt_asked = 0, lt_draw(&lv, 1);
        CHECK(lt_asked == 10, "list: rows 0-9 asked for (%u)", lt_asked);
        CHECK(lt_count(6, 230, y0, y0 + 15, S_CELL) > 1500, "list: row 0 on the chip (%u px)",
              lt_count(6, 230, y0, y0 + 15, S_CELL));
        CHECK(lt_count(0, W, y0 + 15, ye, S_CELL) == 0, "list: one chip");
        CHECK(lt_count(16, 230, y0 + 9 * 15, ye, S_DIM) > 10, "list: row 9 drawn");
        CHECK(lt_count(0, W, ye, SC_FOOT_HINT, S_DIM) == 0, "list: nothing under row 9");
        CHECK(lt_count(0, 6, y0, ye, S_BG) == 6u * (ye - y0) && lt_count(234, W, y0, ye, S_BG) == 6u * (ye - y0),
              "list: ink in the side strips' columns");
        dx = lt_ink_right(y0 + 2 * 15, y0 + 3 * 15);
        CHECK(dx >= 222 && dx <= 229, "list: the detail ends at x %d, not 229", dx);
        {                                   /* row 1's long name: cut before its detail */
            const char *d;
            int dw;
            lt_row(&lv, 1, &d), dw = fb_text_width(d, 1);
            CHECK(lt_count(230 - dw - 4, 230 - dw, y0 + 15, y0 + 30, S_DIM) == 0, "list: a long name runs into its detail");
        }
        CHECK(lt_count(231, 233, y0, y0 + 50, S_MUTED) >= 96 && lt_count(231, 233, y0 + 52, ye, S_MUTED) == 0,
              "list: 30 rows, lit 0: the thumb a third, at the top (%u, %u)",
              lt_count(231, 233, y0, y0 + 50, S_MUTED), lt_count(231, 233, y0 + 52, ye, S_MUTED));
        CHECK(lt_count(231, 232, y0 + 52, ye, S_LINE) > 90, "list: the track under the thumb");
        before = writes, flush_all(), before = writes;
        CHECK(lt_draw(&lv, 0) == 0, "list: unchanged, drawn again");
        flush_all();
        CHECK(writes == before, "list: unchanged sent %u px", writes - before);
        /* the window: two rows kept above and below the lit one, moved no more than that needs */
        CHECK(sc_list_first(30, 15, 10, 0) == 8 && sc_list_first(30, 16, 10, 8) == 9 && sc_list_first(30, 16, 10, 13) == 13 && sc_list_first(30, 0, 10, 8) == 0
              && sc_list_first(30, 29, 10, 0) == 20 && sc_list_first(30, 15, 10, 20) == 13 && sc_list_first(6, 5, 10, 3) == 0,
              "list: the window");
        lv.lst.lit = 29, lt_draw(&lv, 0);
        CHECK(lt_count(231, 233, ye - 50, ye, S_MUTED) >= 96 && lt_count(231, 233, y0, ye - 52, S_MUTED) == 0,
              "list: lit 29: the thumb at the foot");
        lv.lst.lit = 15, lt_draw(&lv, 0), flush_all();
        lv.lst.lit = 16, before = writes, k = lt_draw(&lv, 0), flush_all();
        CHECK(k <= 2 && writes - before <= 4u * 225 * 15, /* (the flush sends whole 16 px tiles' spans) */ "list: lit 15 to 16: %u rows, %u px", k, writes - before);
        lv.lst.n = 6, lv.lst.lit = 2, lt_draw(&lv, 1);
        CHECK(lt_count(231, 233, y0, ye, S_MUTED) >= 2u * (ye - y0) - 4, "list: 6 rows: the thumb the track's height");
        CHECK(lt_count(0, W, y0 + 6 * 15, ye, S_CELL) + lt_count(16, 230, y0 + 6 * 15, ye, S_DIM) == 0, "list: 6 rows: none past them");
        lv.lst.n = 30, lv.lst.lit = 4, lv.lst.nums = 1, lt_draw(&lv, 1);
        n = sc_list_first(30, 4, 10, 0);
        for (k = 0; k < 5; k++) {
            unsigned ink = lt_count(7, 13, y0 + 15 * (4 + k - n), y0 + 15 * (5 + k - n), S_TEXT);
            CHECK(k < 4 ? ink > 5 : ink == 0, "list: nums: line %u, %u px at x 7", 4 + k, ink);
        }
        sc_list_reset();
    }

    {                                       /* a list that goes round (the owner, 2026-12-03): the lines
                                             * past its end shown from its top, after a divider; all four
                                             * numbered lines always there; a short list's repeats dimmer */
        struct shuttle_view lv = v;
        const int y0 = SC_LIST_Y;
        unsigned k, r;
        lv.lst.n = 6, lv.lst.lit = 4, lv.lst.rows = 10, lv.lst.row = lt_row, lv.lst.nums = 1, lv.lst.ring = 1;
        lt_draw(&lv, 1);
        for (k = 0; k < 4; k++)             /* lines 4, 5, then 0, 1 again: numbered 1-4 */
            CHECK(lt_count(7, 13, y0 + 15 * (int)(4 + k), y0 + 15 * (int)(5 + k), S_TEXT) > 5, "ring, 6 lines, lit 4: number %u", k + 1);
        CHECK(lt_count(16, 230, y0 + 90, y0 + 120, S_MUTED) > 20 && lt_count(16, 230, y0 + 90, y0 + 120, S_DIM) == 0,
              "ring, 6 lines: the repeats dimmer");
        CHECK(lt_count(6, 230, y0 + 90, y0 + 91, S_LINE) > 150, "ring, 6 lines: the divider at its end");
        CHECK(lt_count(6, 230, y0 + 121, y0 + 150, S_MUTED) + lt_count(6, 230, y0 + 121, y0 + 150, S_DIM) == 0,
              "ring, 6 lines: nothing past the numbered lines");
        lv.lst.n = 20, lv.lst.lit = 15, lt_draw(&lv, 1);
        for (r = 16; r <= 19; r++)
            lv.lst.lit = r, lt_draw(&lv, 0);
        for (k = 0; k < 4; k++)             /* lit 19 on row 6; 0-2 under it after the divider */
            CHECK(lt_count(7, 13, y0 + 15 * (int)(6 + k), y0 + 15 * (int)(7 + k), S_TEXT) > 5, "ring, 20 lines, lit 19: number %u", k + 1);
        CHECK(lt_count(6, 230, y0 + 90, y0 + 105, S_CELL) > 1500, "ring, 20 lines: lit 19 on row 6");
        CHECK(lt_count(6, 230, y0 + 105, y0 + 106, S_LINE) > 150, "ring, 20 lines: the divider before line 0");
        CHECK(sc_list_item(&lv.lst, 7) == 0 && sc_list_item(&lv.lst, 9) == 2 && sc_list_item(&lv.lst, 0) == 13,
              "ring, 20 lines: rows 13-19 then 0-2 (%d %d %d)", sc_list_item(&lv.lst, 0), sc_list_item(&lv.lst, 7), sc_list_item(&lv.lst, 9));
        lv.lst.lit = 0, lt_draw(&lv, 0);    /* on round: the window goes on, no jump to the top */
        CHECK(sc_list_item(&lv.lst, 6) == 0 && sc_list_item(&lv.lst, 0) == 14, "ring, 20 lines: 19 to 0 scrolled on (%d at row 6)",
              sc_list_item(&lv.lst, 6));
        sc_list_reset();
    }

    {                                       /* the four lists on the piece (stage 6.2): each view's rows */
        static char rows[SONG_ROWS][2][SC_ROW];
        static const char *const pn[3] = { "song", "feel", "name" };
        static const uint8_t lst[6] = { 0, 1, 2, 3, 0, 1 };
        struct shuttle_view lv = v;
        const char *d, *nm;
        unsigned r;
        CHECK(SONG_ROWS == 10, "songs: %u rows", SONG_ROWS);
        for (r = 0; r < SONG_ROWS; r++)
            snprintf(rows[r][0], SC_ROW, "song %u", r), snprintf(rows[r][1], SC_ROW, "AB");
        lv.pending = 0, lv.view = VIEW_SONGS, lv.src_rows = (const char (*)[2][SC_ROW])rows, lv.nlist = 10, lv.list_pos = 2;
        lv.song_list = -1, memset(&lv.lst, 0, sizeof lv.lst);
        sc_list_set(&lv);
        nm = lv.lst.row(&lv, 9, &d);
        CHECK(lv.lst.n == 10 && lv.lst.lit == 2 && lv.lst.rows == 10 && !strcmp(nm, "song 9") && !strcmp(d, "AB"), "songs: its list");
        lt_draw(&lv, 1);
        CHECK(lt_count(16, 230, SC_LIST_Y + 9 * 15, SC_LIST_Y + 150, S_DIM) > 10, "songs: ten rows drawn");
        lv.lst.th_n = 40, lv.lst.th_first = 30, lt_draw(&lv, 1);     /* a window of a longer list: its thumb */
        CHECK(lt_count(231, 233, SC_LIST_Y + 110, SC_LIST_Y + 150, S_MUTED) >= 70
              && lt_count(231, 233, SC_LIST_Y, SC_LIST_Y + 108, S_MUTED) == 0, "songs: the thumb of 40, from 30");
        memset(&lv.lst, 0, sizeof lv.lst);
        lv.view = VIEW_SETUP, lv.page_names = pn, lv.npages = 3, lv.page = 1, sc_list_set(&lv);
        nm = lv.lst.row(&lv, 2, &d);
        CHECK(lv.lst.n == 3 && lv.lst.lit == 1 && !strcmp(nm, "name") && (!d || !*d), "setup: its list");
        memset(&lv.lst, 0, sizeof lv.lst);
        lv.view = VIEW_LIST, lv.list = lst, lv.nlist = 6, lv.list_pos = 1, lv.params = saw_p, lv.values = saw_v;
        lv.nparams = 4, lv.label = 0, sc_list_set(&lv);
        nm = lv.lst.row(&lv, 2, &d);
        CHECK(lv.lst.n == 6 && lv.lst.lit == 1 && lv.lst.nums && !strcmp(nm, "cutoff") && d && strstr(d, "1"), "mix list: its list ('%s' '%s')", nm, d ? d : "");
        lv.pending = "fm", memset(&lv.lst, 0, sizeof lv.lst), sc_list_set(&lv);
        CHECK(!lv.lst.row, "the picker: not a list yet");
        lv.pending = 0, lv.view = VIEW_KEYS, sc_list_set(&lv);
        CHECK(!lv.lst.row, "the keys: no list");
        {                                   /* sc_body draws no list rows of its own now */
            FILE *f = fopen("app/screen.h", "r");
            static char src[200000];
            size_t n = f ? fread(src, 1, sizeof src - 1, f) : 0;
            char *b, *e;
            if (f)
                fclose(f);
            src[n] = 0;
            b = strstr(src, "static int sc_body(const struct shuttle_view *v)\n{");
            e = b ? strstr(b, "\n}\n") : 0;
            CHECK(b && e, "sc_body found");
            *e = 0;
            CHECK(!strstr(b, "src_rows[") && !strstr(b, "page_names[") && !strstr(b, "v->list[i]"),
                  "sc_body still draws a list's rows");
        }
        sc_list_reset();
    }

    {                                       /* the picker as a list (6.3, the owner's Q3), its description
                                             * directly under the lit module (the owner, 2026-12-03): two
                                             * rows, the lit one (y 84), up to four lines of description
                                             * (y 99-158, rows 2-5: the owner, 2026-12-04), three rows (y 159,
                                             * 174, 189); round its ends */
        struct shuttle_view pv = v;
        unsigned k, y;
        const int yl = SC_LIST_Y + 30, yd = SC_LIST_Y + 45, yb = SC_LIST_Y + 105;
        pv.pending = "row 0", pv.view = VIEW_KEYS, pv.licence = 0;
        pv.info = "a long description of what this module does, so long that it runs to more than four lines "
                  "when it is wrapped at the body's width, and then some more words after that, and more, and "
                  "more again until it is surely cut at four lines of text";
        memset(&pv.lst, 0, sizeof pv.lst);
        pv.lst.n = 30, pv.lst.lit = 0, pv.lst.rows = 6, pv.lst.gap = 4, pv.lst.mid = 1, pv.lst.above = 2, pv.lst.row = lt_row;
        screen_reset(), sc_list_reset();
        for (k = 0; screen_draw(&pv) && k < 400; k++)
            ;
        CHECK(sc_pick_y(&pv) == yd, "picker: the description from y %d", sc_pick_y(&pv));
        CHECK(lt_count(6, 230, yl, yl + 15, S_CELL) > 1500, "picker: the lit row on the chip, third");
        CHECK(lt_count(6, 230, yl, yl + 1, S_LINE) > 150, "picker: the divider over row 0 (the list starts again)");
        CHECK(lt_count(0, W, SC_LIST_Y, yl, S_CELL) + lt_count(0, W, yd, SC_FOOT_HINT, S_CELL) == 0, "picker: one chip");
        for (y = 0; y < SC_PICK_LINES; y++)
            CHECK(lt_count(6, 230, yd + 15 * (int)y, yd + 15 * (int)y + 15, S_TEXT) > 10, "picker: description line %u", y + 1);
        CHECK(lt_count(16, 230, yb, yb + 15, S_DIM) > 10 && lt_count(16, 230, yb + 15, yb + 30, S_DIM) > 10
              && lt_count(16, 230, yb + 30, yb + 45, S_DIM) > 10, "picker: three rows under the description");
        CHECK(lt_count(0, W, yb + 45, SC_MSG_Y, S_DIM) + lt_count(0, W, yb + 45, SC_MSG_Y, S_TEXT) == 0,
              "picker: ink under its last row (the description runs past four lines?)");
        k = lt_ink_right(yb, yb + 15);
        CHECK(k >= 222 && k <= 229, "picker: the licence right-justified (x %u)", k);
        flush_all(), ppm(dir, "picker");
        {                                   /* which rows: round the ends; a short list not twice */
            static const unsigned ns[3] = { 30, 3, 2 };
            static const char *const want[3][5] = { { "row 28", "row 29", "row 0", "row 1", "row 2" },
                                                    { "", "", "row 0", "row 1", "row 2" },
                                                    { "", "", "row 0", "row 1", "" } };
            unsigned t, r;
            for (t = 0; t < 3; t++)
                for (r = 0; r < 5; r++) {
                    char w[16] = "";
                    int i;
                    pv.lst.n = ns[t], i = sc_list_at(&pv.lst, r);
                    if (i >= 0)
                        snprintf(w, sizeof w, "row %d", i);
                    CHECK(!strcmp(w, want[t][r]), "picker: %u modules, slot %u: '%s' not '%s'", ns[t], r, w, want[t][r]);
                }
            pv.lst.n = 3, lt_draw(&pv, 1);
            CHECK(lt_count(0, W, SC_LIST_Y, yl, S_DIM) == 0, "picker: 3 modules: nothing above the lit one");
            CHECK(lt_count(231, 233, SC_LIST_Y, SC_LIST_Y + 150, S_MUTED) >= 2u * 150 - 4, "picker: 3 modules: the thumb the track's height");
            pv.lst.muted = lt_muted, lt_draw(&pv, 1);     /* a shelved module, loaded: its row muted */
            CHECK(lt_count(16, 230, yb, yb + 15, S_MUTED) > 10 && lt_count(16, 230, yb, yb + 15, S_DIM) == 0
                  && lt_count(16, 230, yb + 15, yb + 30, S_DIM) > 10, "picker: a muted row");
            pv.lst.muted = 0;
        }
        sc_list_reset();
    }
    {                                       /* the picker's shapes (the owner, 2026-12-03, to compare):
                                             * centred, the lit row and its description in the middle
                                             * (biased up), the rows round them; the chip over the
                                             * description too */
        static const char *const txt[2] = {
            "four lines of words: what this module does, said at some length so that it wraps to four "
            "lines in the body, no more",
            "two lines: a short word on what this one does" };
        struct shuttle_view pv = v;
        unsigned t, k, d, y;
        for (t = 0; t < 2; t++) {
            const char *p = txt[t];
            for (k = 0; *p && k < 9; k++)
                p = sc_wrap_line(6, SC_BODY_Y, W - 12, p, S_TEXT);
            d = sc_wrap_n(txt[t], W - 12, SC_PICK_LINES);
            CHECK(d == k && d == (t ? 2u : 4u), "picker: '%.12s' %u lines counted, %u drawn", txt[t], d, k);
        }
        pv.pending = "row 0", pv.view = VIEW_KEYS, pv.licence = 0, pv.info = txt[0];
        memset(&pv.lst, 0, sizeof pv.lst);
        pv.lst.n = 30, pv.lst.lit = 0, pv.lst.row = lt_row;
        sc_pick_shape(&pv.lst, txt[0], 2);      /* soft, as it opens */
        CHECK(pv.lst.rows == 6 && pv.lst.gap == 4 && pv.lst.above == 2 && pv.lst.chip_n == 4, "picker, 4 lines: its shape");
        screen_reset(), sc_list_reset();
        for (k = 0; screen_draw(&pv) && k < 400; k++)
            ;
        CHECK(lt_count(6, 230, 84, 99, S_CELL) > 1500, "picker centred, 4 lines: the lit row third");
        for (y = 99; y < 159; y += 15)
            CHECK(lt_count(6, 230, (int)y, (int)y + 15, S_TEXT) > 10, "picker centred: description at y %u", y);
        for (y = 159; y < 204; y += 15)
            CHECK(lt_count(16, 230, (int)y, (int)y + 15, S_DIM) > 10, "picker centred: a row at y %u", y);
        CHECK(lt_count(6, 230, 99, 159, S_CELL) > 4 * 1500, "picker: the chip over the four lines");
        flush_all(), ppm(dir, "picker-opened");
        pv.info = txt[1], sc_pick_shape(&pv.lst, txt[1], 3);        /* soft, after turns back */
        CHECK(pv.lst.rows == 8 && pv.lst.gap == 2 && pv.lst.above == 3 && pv.lst.chip_n == 2, "picker back, 2 lines: its shape");
        screen_reset(), sc_list_reset();
        for (k = 0; screen_draw(&pv) && k < 400; k++)
            ;
        CHECK(lt_count(6, 230, 99, 114, S_CELL) > 1500 && lt_count(16, 230, 54, 99, S_DIM) > 30,
              "picker centred, 2 lines: the lit row fourth, three above");
        CHECK(lt_count(6, 230, 114, 144, S_CELL) > 2 * 1500 && lt_count(6, 230, 114, 144, S_TEXT) > 20,
              "picker: the chip over the description, its words on it");
        CHECK(lt_count(0, W, 144, 204, S_CELL) == 0 && lt_count(16, 230, 189, 204, S_DIM) > 10,
              "picker centred: four rows after it, no chip");
        flush_all(), ppm(dir, "picker-centred-chip");
        {                                   /* soft's rows above and the room, by lines */
            static const struct { int soft; unsigned d; uint8_t rows, above; } sh[] = {
                { 2, 2, 8, 2 }, { 1, 1, 9, 1 }, { 3, 5, 6, 3 }, { 0, 4, 6, 2 }, { 4, 4, 6, 2 },   /* (0, 4: as opened; 5: cut at four) */
            };
            for (k = 0; k < sizeof sh / sizeof sh[0]; k++) {
                struct sc_list l;
                memset(&l, 0, sizeof l);
                sc_pick_shape(&l, sh[k].d == 4 ? txt[0] : sh[k].d == 2 ? txt[1] : sh[k].d == 1 ? "one line" :
                              "five lines and more: this one says a great deal about itself, far more than will "
                              "fit, so that it is cut at four lines on the screen, and more and more besides", sh[k].soft);
                d = sh[k].d > SC_PICK_LINES ? SC_PICK_LINES : sh[k].d;
                CHECK(l.mid && l.rows == sh[k].rows && l.above == sh[k].above && l.gap == d && l.chip_n == d,
                      "picker soft %d, %u lines: %u rows, %u above, room %u, chip %u", sh[k].soft, sh[k].d, l.rows, l.above,
                      l.gap, l.chip_n);
            }
        }
        sc_list_reset();
    }

    {                                       /* one hint line (6.4, the owner's Q4): each view's hint at
                                             * y 209 in R_MUTED, by sc_hint; it fits before the right strip,
                                             * never in the band; none over a picture */
        static const int views[] = { VIEW_SETUP, VIEW_LIST, VIEW_MOVES, VIEW_SOURCE, VIEW_SONGS, VIEW_EMPTY, VIEW_KEYS, VIEW_FX };
        static const char *const stl[] = { 0, "SEND A", "MIDI FX 2" };
        struct shuttle_view hv = v;
        char buf[48];
        const char *h;
        unsigned k, f, l;
        hv.pending = 0, hv.tscope = 0, hv.info = 0, hv.message = 0, memset(&hv.lst, 0, sizeof hv.lst);
        for (k = 0; k < sizeof views / sizeof views[0]; k++)
            for (f = 0; f < 4; f++)
                for (l = 0; l < 3; l++) {
                    hv.view = views[k], hv.focus = f, hv.stage_label = stl[l], hv.song_list = (int)f - 1;
                    hv.mod_name = l ? "+ add" : "fm";
                    h = sc_hint_of(&hv, buf, sizeof buf);
                    CHECK(h && *h, "hint: view %d has none", views[k]);
                    CHECK(6 + fb_text_width(h, 1) <= 233, "hint: '%s' runs into the right strip", h);
                }
        hv.view = VIEW_KEYS, hv.focus = 2, hv.stage_label = 0;
        CHECK(!strcmp(sc_hint_of(&hv, buf, sizeof buf), "hold VOICE + SELECT: another"), "hint: a loaded VOICE: '%s'",
              sc_hint_of(&hv, buf, sizeof buf));
        hv.view = VIEW_KIND;
        CHECK(!sc_hint_of(&hv, buf, sizeof buf), "hint: none over a picture");
        hv.view = VIEW_KEYS, hv.pending = "fm", hv.held = 1;
        CHECK(!strcmp(sc_hint_of(&hv, buf, sizeof buf), "let go: load  NO: keep"), "hint: the picker held");
        hv.held = 0;
        CHECK(!strcmp(sc_hint_of(&hv, buf, sizeof buf), "OK: load  NO: cancel"), "hint: the picker");
        hv.pending = 0, hv.tscope = 1;
        CHECK(!sc_hint_of(&hv, buf, sizeof buf), "hint: none in track scope");
        hv.tscope = 0, hv.view = VIEW_LIST, hv.list = (const uint8_t[]){ 0, 1 }, hv.nlist = 2, hv.list_pos = 0;
        hv.params = saw_p, hv.values = saw_v, hv.nparams = 4, hv.map = 0, hv.label = 0;
        screen_reset(), sc_list_reset(), sc_list_set(&hv);
        screen_draw_all(&hv);
        CHECK(lt_count(6, 233, SC_FOOT_HINT, SC_FOOT_HINT + 15, S_MUTED) > 20, "hint: drawn at y 209");
        CHECK(lt_count(0, W, SC_MSG_Y, SC_BODY_END, S_MUTED) == 0, "hint: something muted in the band");
        {                                   /* sc_body writes no hint of its own */
            FILE *fp = fopen("app/screen.h", "r");
            static char src[200000];
            size_t n = fp ? fread(src, 1, sizeof src - 1, fp) : 0;
            char *b, *e;
            if (fp)
                fclose(fp);
            src[n] = 0;
            b = strstr(src, "static int sc_body(const struct shuttle_view *v)\n{");
            e = b ? strstr(b, "\n}\n") : 0;
            CHECK(b && e, "sc_body found");
            *e = 0;
            CHECK(!strstr(b, "SC_FOOT_HINT") && !strstr(b, "choose a module"), "sc_body writes a hint");
        }
        sc_list_reset();
    }

    {                                       /* the lanes view (MIX's lanes line, app/lanes.h): a curve a
                                             * lane, the one picked amber; the playhead a mark under
                                             * them that moves, and leaves the screen as a fresh one */
        static uint8_t pts[2][256];
        static uint16_t inc[W * H];
        struct shuttle_view mv = v;
        unsigned r, k, amb = 0, mark = 0;
        for (r = 0; r < 64; r++)
            pts[0][r] = (uint8_t)(4 * r), pts[1][r] = (uint8_t)(254 - 4 * r);
        mv.view = VIEW_MOVES, mv.pending = 0, mv.map = 0, mv.params = saw_p, mv.values = saw_v, mv.nparams = 4;
        mv.mv_n = 2, mv.mv_sel = 0, mv.mv_npts = 64, mv.mv_x = 10;
        mv.mv_v[0] = pts[0], mv.mv_v[1] = pts[1], mv.mv_names[0] = "cutoff", mv.mv_names[1] = "resonance";
        screen_draw_all(&mv);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "lanes view");
        for (i = (130 - SC_UP) * W; i < (146 - SC_UP) * W; i++)
            amb += fb[i] == SR(R_EDIT) && i % W >= 64;
        for (i = (130 - SC_UP + 14 + 2) * W; i < (130 - SC_UP + 14 + 4) * W; i++)
            mark += fb[i] == SR(R_PLAYHEAD);
        CHECK(amb > 100 && mark >= 3, "lanes view: the picked curve %u px amber, the playhead %u", amb, mark);
        ppm(dir, "lanes");
        mv.mv_x = 40, mv.mv_sel = 1;
        for (k = 0; screen_draw(&mv) && k < 50; k++)
            ;
        flush_all();
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&mv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "lanes view: the playhead moved and another picked left %u px unlike a fresh screen", k);
        flush_all();
    }

    {                                       /* MIDI FX's empty page after its effects says how to add one
                                             * (a held MFX + SELECT, D34), not what an empty stage says */
        static uint16_t plain[W * H];
        struct shuttle_view ev = v;
        unsigned k, n;
        ev.view = VIEW_EMPTY, ev.pending = 0, ev.mod_name = "-";
        screen_reset();
        for (k = 0; k < 20 && sc_body(&ev); k++)
            ;
        sc_hint_sig[0] = 0, sc_hint(&ev);   /* (what it says is its hint line's, 6.4) */
        memcpy(plain, fb, sizeof plain);
        ev.mod_name = "+ add";
        screen_reset();
        for (k = 0; k < 20 && sc_body(&ev); k++)
            ;
        sc_hint_sig[0] = 0, sc_hint(&ev);
        for (n = 0, k = SC_BODY_Y * W; k < SC_MSG_Y * W; k++)
            n += plain[k] != fb[k];
        CHECK(n > 50, "MFX's add page draws as an empty stage (%u px differ)", n);
    }
    {                                       /* the host's lists and lanes stay between the side strips
                                             * (their marks at x 1 hid under the master's, stage 5) */
        static uint8_t pts[2][256], lst[6] = { 0, 1, 2, 3, 0, 1 };
        struct shuttle_view lv = v;
        unsigned r, k, ink;
        int x, y;
        for (r = 0; r < 64; r++)
            pts[0][r] = (uint8_t)(4 * r), pts[1][r] = (uint8_t)(254 - 4 * r);
        for (r = 0; r < 2; r++) {
            lv = v, lv.pending = 0, lv.map = 0, lv.params = saw_p, lv.values = saw_v, lv.nparams = 4;
            if (r == 0)
                lv.view = VIEW_LIST, lv.list = lst, lv.nlist = 6, lv.list_pos = 0;
            else
                lv.view = VIEW_MOVES, lv.mv_n = 2, lv.mv_sel = 0, lv.mv_npts = 64, lv.mv_x = 10,
                lv.mv_v[0] = pts[0], lv.mv_v[1] = pts[1], lv.mv_names[0] = "cutoff", lv.mv_names[1] = "resonance";
            screen_reset();
            sc_list_set(&lv);
            for (k = 0; k < 20 && sc_body(&lv); k++)
                ;
            for (k = 0; k < 20 && sc_list(&lv); k++)
                ;
            for (ink = 0, y = SC_BODY_Y; y < SC_MSG_Y; y++)
                for (x = 0; x < W; x++)
                    ink += (x <= SC_SIDE_W || x >= W - SC_SIDE_W - 1) && fb[y * W + x] != S_BG;
            CHECK(!ink, "%s: %u px under the side strips", r ? "the lanes view" : "MIX's list", ink);
        }
    }

    {                                       /* seq2's roll, its own canvas (2.3): C3 for a beat from the loop's
                                             * start sounds (its key green, its bar down to the keys), E3 on
                                             * beat 3 falls toward them (cyan, higher up); the loop's start line
                                             * amber; the keys drawn; a later playhead ends as a fresh screen */
        static struct s2_state st;
        static struct mod_host sh;
        static struct mod_time stime;
        static uint16_t inc[W * H];
        struct shuttle_view rv = v;
        unsigned k, cx = SC_CV_X + 12 * SC_CV_W / 37 + 3, ex = SC_CV_X + 16 * SC_CV_W / 37 + 3, cyan = 0;
        const int RT = SC_CV_Y, RK = SC_CV_Y + SC_CV_H - 17;
        int y;
#define RDRAW() do { rv.kgen = s2_view(&st, rv.kpage, &rv.kv); \
                     for (k = 0; screen_draw(&rv) && k < 200; k++) {} flush_all(); } while (0)
        stime.meter = 4, stime.unit = 4, sh.time = &stime;
        s2_create(&st, &sh);
        s2_set_param(&st, P_LEN, 16), s2_set_param(&st, P_ZOOM, 16), s2_set_param(&st, P_OCT, 3);
        st.n[0].start = 0, st.n[0].len = 96, st.n[0].key = 48, st.n[0].vel = 100;
        st.n[1].start = 192, st.n[1].len = 48, st.n[1].key = 52, st.n[1].vel = 100, st.nn = 2;
        st.running = 1, st.pos = 6;         /* (24 96ths in) */
        rv.view = VIEW_KIND, rv.kind = MOD_VIEW_CANVAS, rv.pending = 0, rv.map = 0, rv.params = saw_p, rv.values = saw_v, rv.nparams = 4;
        rv.kdraw = s2_draw, rv.kmem = &st, rv.kpage = 0, rv.kheld = 0, rv.klow = 36, rv.kscale = 0;
        rv.kgen = s2_view(&st, 0, &rv.kv);
        screen_draw_all(&rv);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "roll");
        CHECK(fb[(RK + 6) * W + cx] == SR(R_SOUNDING), "roll: C3's key not lit green (%04x)", fb[(RK + 6) * W + cx]);
        CHECK(fb[(RK - 3) * W + cx] == SR(R_SOUNDING), "roll: C3's bar not down to the keys, green as it sounds");
        CHECK(fb[(RK + 6) * W + ex] == SR(R_KEY_W), "roll: E3's key lit before it sounds (%04x)", fb[(RK + 6) * W + ex]);
        for (y = RT; y < RK; y++)
            cyan += fb[y * W + ex] == SR(R_FUTURE);
        CHECK(cyan > 10, "roll: E3 not falling (%u px)", cyan);
        y = RK - 1 - (int)((384 - 24) * (float)(RK - 1 - RT) / 384.0f);
        CHECK(fb[y * W + SC_CV_X + 2] == SR(R_PLAYHEAD) || fb[(y + 1) * W + SC_CV_X + 2] == SR(R_PLAYHEAD), "roll: no loop line at y %d", y);
        for (y = RT; y < SC_MSG_Y; y++)     /* nothing outside the canvas: the gaps by the strips the ground */
            CHECK(fb[y * W + 5] == S_BG && fb[y * W + W - 6] == S_BG, "roll: drawn outside x 6-233 at y %d", y);
        ppm(dir, "roll");
        {   /* the edit page, stopped: a box on D3's column round the 16th at beat 2 (its bottom edge on
             * the 96th it starts at), the window from the loop's start */
            int yb = RK - 1 - (int)(96 * (float)(RK - 1 - RT) / 384.0f), dx = SC_CV_X + 14 * SC_CV_W / 37;
            st.running = 0, rv.kpage = 1, s2_set_param(&st, P_AT, 4), s2_set_param(&st, P_KEY, 50);
            RDRAW();
            CHECK(fb[yb * W + dx + 2] == S_TEXT && fb[(yb - 3) * W + dx] == S_TEXT, "roll: no cursor box at D3 beat 2 (%04x %04x)",
                  fb[yb * W + dx + 2], fb[(yb - 3) * W + dx]);
            ppm(dir, "roll_cursor");
            rv.kpage = 0;
        }
        {   /* the lanes out of the song's scale dark (item 6, 2026-12-01): D major's F dark, its F# not;
             * none given, the piano's (C major's) */
            int yl = RK - 1 - (int)(36 * (float)(RK - 1 - RT) / 384.0f);
            unsigned fx = SC_CV_X + 17 * SC_CV_W / 37 + 3, fsx = SC_CV_X + 18 * SC_CV_W / 37 + 3;
            rv.kscale = 1u << 2 | 1u << 4 | 1u << 6 | 1u << 7 | 1u << 9 | 1u << 11 | 1u << 1;
            RDRAW();
            CHECK(fb[yl * W + fx] == S_BG && fb[yl * W + fsx] == SR(R_LANE_IN), "roll: D major's lanes (in the scale lighter): F %04x, F# %04x",
                  fb[yl * W + fx], fb[yl * W + fsx]);
            ppm(dir, "roll_scale");
            rv.kscale = 0;
            RDRAW();
            CHECK(fb[yl * W + fx] == SR(R_LANE_IN) && fb[yl * W + fsx] == S_BG, "roll: no scale: the piano's lanes (white lighter)");
        }
        {   /* recording (the owner, 2026-12-01: know it's happening, see the bars go by, the keys flash
             * as you play): a key held lights at once (the keys first, not after the roll); the
             * playhead red while a take records; a first take (no loop yet) runs upward from the keys:
             * what you played rising, a held key's note growing from it, the bars, `REC bar N` in red */
            static uint8_t held[128];
            float pp = (float)(RK - 1 - RT) / 384.0f;
            unsigned gx = SC_CV_X + 24 * SC_CV_W / 37 + 3, hx = SC_CV_X + 28 * SC_CV_W / 37 + 3, red = 0;
            int x;
            RDRAW();
            held[52] = 100, rv.kheld = held;
            for (k = 0; k < 6 && fb[(RK + 6) * W + ex] != SR(R_SOUNDING); k++)
                screen_draw(&rv);
            CHECK(fb[(RK + 6) * W + ex] == SR(R_SOUNDING), "roll: E3 held not lit green at once (%04x after %u)", fb[(RK + 6) * W + ex], k);
            st.rs = MOD_RS_DUBBING;         /* the owner (2026-12-01): your keys blue dubbing, red replacing */
            RDRAW();
            CHECK(fb[(RK + 6) * W + ex] == SR(R_DUB), "roll: E3 held dubbing not blue (%04x)", fb[(RK + 6) * W + ex]);
            s2_set_param(&st, P_RMODE, 1);
            RDRAW();
            CHECK(fb[(RK + 6) * W + ex] == SR(R_RECORD), "roll: E3 held replacing not red (%04x)", fb[(RK + 6) * W + ex]);
            held[52] = 0, s2_set_param(&st, P_RMODE, 0);
            st.running = 1, st.pos = 6;
            RDRAW();
            CHECK(fb[(RK - 1) * W + SC_CV_X + 2] == SR(R_DUB), "roll: the playhead not blue dubbing (%04x)", fb[(RK - 1) * W + SC_CV_X + 2]);
            held[64] = 90, st.on_at[64] = 250 + 1;  /* a first take: E4 held from 250, C4 played at 100 */
            st.n[0].start = 100, st.n[0].len = 50, st.n[0].key = 60, st.nn = 1;
            s2_set_param(&st, P_LEN, 0), st.rs = MOD_RS_RECORDING, st.origin = 0, st.pos = 75, stime.meter = 2;
            RDRAW();
            ppm(dir, "roll_first_take");
            CHECK(fb[(RK - 1 - (int)(175 * pp)) * W + gx] == SR(R_NOTE), "first take: the note played not risen (%04x)",
                  fb[(RK - 1 - (int)(175 * pp)) * W + gx]);
            CHECK(fb[(RK - 1 - (int)(25 * pp)) * W + hx] == SR(R_RECORD), "first take: the held note not growing red (%04x)",
                  fb[(RK - 1 - (int)(25 * pp)) * W + hx]);
            CHECK(fb[(RK - 1 - (int)(108 * pp)) * W + SC_CV_X + 1] == S_DIM, "first take: no bar line (%04x)",
                  fb[(RK - 1 - (int)(108 * pp)) * W + SC_CV_X + 1]);
            for (y = RT; y < RT + 16; y++)
                for (x = SC_CV_X; x < 100; x++)
                    red += fb[y * W + x] == SR(R_RECORD);
            CHECK(red > 10, "first take: no REC bar label (%u px)", red);
            held[64] = 0, st.on_at[64] = 0, rv.kheld = 0, st.rs = MOD_RS_IDLE, stime.meter = 4;
            st.n[0].start = 0, st.n[0].len = 96, st.n[0].key = 48, st.nn = 2, s2_set_param(&st, P_LEN, 16);
        }
        {   /* a canvas that draws too much: cut at the budget, the mark shown, the next picture a
             * frame later; one that draws past the body: clipped */
            static struct shuttle_view cv;
            cv = rv, cv.kdraw = cv_greedy, cv.kmem = 0, cv.kgen = 100;
            screen_reset();
            screen_draw_all(&cv), flush_all();
            CHECK(fb[(SC_CV_Y + 1) * W + SC_CV_X + SC_CV_W - 2] == S_DIM, "canvas: cut, but no mark (%04x)",
                  fb[(SC_CV_Y + 1) * W + SC_CV_X + SC_CV_W - 2]);
            for (y = SC_CV_Y - 1; y < SC_MSG_Y; y++)    /* (the strips' room either side; the gap above) */
                for (k = 0; k < W; k++)
                    if ((y < SC_CV_Y && k >= SC_SIDE_W && k < W - SC_SIDE_W) || k == SC_CV_X - 1 || k == SC_CV_X + SC_CV_W)
                        CHECK(fb[y * W + k] == S_BG, "canvas: drawn outside the body at %u,%d (%04x)", k, y, fb[y * W + k]);
            cv.kgen = 101, cv_calls = 0;
            screen_draw(&cv);
            CHECK(cv_calls == 0, "canvas: cut, but the next picture not a frame later (%u calls)", cv_calls);
            for (k = 0; k < 200 && screen_draw(&cv); k++) {}
            CHECK(cv_calls > 0, "canvas: the picture after never drawn");
            cv_calls = 0, screen_draw_all(&cv);
            CHECK(cv_calls == 0, "canvas: the same number drawn again (%u calls)", cv_calls);
        }
        st.running = 1, st.pos = 50;        /* E3 sounds now (200) */
        RDRAW();                            /* (the greedy canvas's last picture was cut: this one a frame later) */
        RDRAW();
        CHECK(fb[(RK + 6) * W + ex] == SR(R_SOUNDING), "roll: E3's key not lit as it sounds");
        memcpy(inc, fb, sizeof fb);
        screen_reset();
        screen_draw_all(&rv);
        for (i = 0, k = 0; i < W * H; i++)
            k += inc[i] != fb[i];
        CHECK(k == 0, "roll: a later playhead left %u px unlike a fresh screen", k);
        flush_all();
#undef RDRAW
    }
    {
        {   /* the status line's alert ("\2": the last bar before a take's most): amber across, dark
             * text; and REC's mode after the track on the top line (R replace, D dub) */
            struct shuttle_view av = v;
            static uint16_t d0[W * 16];
            av.message = "\2T1 LAST BAR: 3";
            screen_draw_all(&av), flush_all();
            CHECK(fb[(SC_MSG_Y + 5) * W + W - 6] == SR(R_ALERT), "alert: no amber bar (%04x)", fb[(SC_MSG_Y + 5) * W + W - 6]);
            av.message = "", av.track = 1, av.rec_mode = 0;
            screen_draw_all(&av), flush_all();
            memcpy(d0, fb, sizeof d0);
            av.rec_mode = 'R';
            screen_draw_all(&av), flush_all();
            CHECK(memcmp(d0, fb, sizeof d0), "top line: no mark for REC's mode");
        }
    }

    {                                       /* seq's grid as STEPS (2.3; view_seq fills it): the playing
                                             * step moving, the edited one framed, its second page */
        struct shuttle_view sv = v;
        unsigned c, n = 0;
        sv.view = VIEW_KIND, sv.kind = MOD_VIEW_STEPS, sv.mod_name = "seq", memset(&sv.kv, 0, sizeof sv.kv);
        sv.kv.n = 16, sv.kv.at = 0, sv.kv.total = 32, sv.kv.cursor = 3, sv.kv.lit = 1;
        for (c = 0; c < 16; c++)
            sv.kv.u.step[c].kind = c % 2 ? MOD_STEP_REST : c % 4 ? MOD_STEP_ACCENT : MOD_STEP_NOTE,
            strncpy(sv.kv.u.step[c].label, c % 2 ? "." : "C4+", 8);
        sv.params = saw_p, sv.values = saw_v, sv.nparams = 4, sv.page = 0, sv.label = 0, sv.focus = 0, sv.pending = 0;
        screen_draw_all(&sv);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "grid");
        ppm(dir, "seq");
        for (c = 0; c < SC_STEP_W; c++)
            n += fb[SC_PIC_Y0 * W + SC_PIC_X0 + 3 * (SC_STEP_W + 4) + c] == SR(R_CURSOR);
        CHECK(n == SC_STEP_W, "the edited step has no frame: %u", n);
        for (n = 0, c = 0; c < 80 * 12; c++)   /* which steps of how many, under them */
            n += fb[(SC_PIC_Y1 - 12 + c / 80) * W + SC_PIC_X1 - 80 + c % 80] == S_MUTED;
        CHECK(n > 10, "no 1-16 of 32 under the steps");
        sv.kv.lit = 2;
        before = writes, calls = 0;
        while (screen_draw(&sv))
            calls++;
        flush_all();
        CHECK(calls == 1 && writes - before < (unsigned)(SC_PIC_W * SC_PIC_H) / 4, "a step played: %u calls, %u px", calls, writes - before);
        {   /* the playhead into the next row at the unit's rates: drawn there (review 2026-11-22) */
            unsigned k, lit = 0;
            writes += 400000u, sc_rate_host = 1;    /* (long past any earlier draw) */
            sv.kv.lit = 4;
            for (k = 0; k < 20 && screen_draw(&sv); k++) {}
            flush_all();
            for (k = 0; k < SC_STEP_W; k++)
                lit += fb[(SC_PIC_Y0 + SC_STEP_H + 6 + 3) * W + SC_PIC_X0 + k] == S_LINE;
            sc_rate_host = 0;
            CHECK(lit > 20, "the playhead left row 1 and is not in row 2 (%u px lit)", lit);
            sv.kv.lit = 2;
            screen_draw_all(&sv);
        }
        sv.kv.lit = 255;                    /* off this page: none lit */
        screen_draw_all(&sv);
        sv.kv.at = 16, sv.kv.cursor = 2;
        screen_draw_all(&sv);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "grid, page 2");
        screen_draw_all(&v);
        flush_all();
    }

    {                                       /* a pick page (abi 2.1): fm's matrix, then its operators */
        static struct mod_param pp[33];
        static float pv[33];
        static uint8_t pmap[8], cmap[60], omap[12];
        static const char *const rows[5] = { "into 1", "into 2", "into 3", "into 4", "out" };
        static const char *const cols[4] = { "op 1", "op 2", "op 3", "op 4" };
        static const char *const names[5] = { "matrix", "ops" };
        static struct mod_pick pk[2];
        struct shuttle_view pv_ = v;
        unsigned c, n, lit, other;
        for (c = 0; c < 20; c++) {          /* 0-19 the amounts, 20 the chooser, 21-32 ratio, fine, detune */
            snprintf(pp[c].name, sizeof pp[c].name, "%u>%u", c % 4 + 1, c / 4 + 1);
            pp[c].min = -100, pp[c].max = 100, pp[c].curve = MOD_LIN;
            pv[c] = c == 1 ? 50 : c == 11 ? 30 : c == 16 ? 100 : 0;
            cmap[3 * c] = (uint8_t)c, cmap[3 * c + 1] = cmap[3 * c + 2] = VIEW_NONE;
        }
        strcpy(pp[20].name, "cell"), pp[20].max = 19, pp[20].curve = MOD_INT;
        for (c = 0; c < 12; c++) {
            snprintf(pp[21 + c].name, sizeof pp[21 + c].name, "%s %u", c < 4 ? "ratio" : c < 8 ? "fine" : "detune", c % 4 + 1);
            pp[21 + c].min = c < 4 ? 0 : -50, pp[21 + c].max = 50, pp[21 + c].curve = MOD_INT;
            pv[21 + c] = (float)(c % 4 + 1);
            omap[3 * (c % 4) + c / 4] = (uint8_t)(21 + c);
        }
        pmap[0] = 20, pmap[1] = 0, pmap[2] = pmap[3] = VIEW_NONE;
        pmap[4] = 20, pmap[5] = 21, pmap[6] = 25, pmap[7] = 29;
        pk[0].page = 0, pk[0].param = 20, pk[0].n = 20, pk[0].cols = 4, pk[0].map = cmap;
        pk[0].row_names = rows, pk[0].col_names = cols;
        pk[1].page = 1, pk[1].param = 20, pk[1].n = 4, pk[1].cols = 1, pk[1].map = omap;
        pv[20] = 6;
        pv_.view = VIEW_GRID, pv_.mod_name = "fm", pv_.params = pp, pv_.values = pv, pv_.nparams = 33;
        pv_.map = pmap, pv_.npages = 2, pv_.page_names = names, pv_.page = 0, pv_.page_title = "matrix";
        pv_.grid_rows = 0, pv_.pick = &pk[0], pv_.pick_c = 6, pv_.label = 0, pv_.pending = 0, pv_.message = 0;
        pmap[1] = 6;
        screen_draw_all(&pv_);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "pick page");
        ppm(dir, "pick-matrix");
        for (c = 0, lit = other = 0; c < 40; c++)  /* cell 6 (into 2, op 3) lit; cell 5 beside it not */
            lit += fb[(112 - SC_UP + 16 + 20 + 8) * W + 52 + 2 * 46 + 1 + c] == S_LINE
                   || fb[(112 - SC_UP + 16 + 20 - 2) * W + 52 + 2 * 46 + c] == SR(R_EDIT),
            other += fb[(112 - SC_UP + 16 + 20 + 8) * W + 52 + 46 + 1 + c] == S_LINE;
        CHECK(lit > 20 && !other, "the cell chosen lit: %u, its neighbour %u", lit, other);
        pv_.pick_c = 7, pmap[1] = 7;        /* the next cell: its row again, and the cells */
        before = writes, calls = 0;
        while (screen_draw(&pv_))
            calls++;
        flush_all();
        CHECK(calls >= 1 && calls <= 4 && writes - before < 240 * 60, "a cell on: %u calls, %u px", calls, writes - before);
        pv_.page = 1, pv_.page_title = "ops", pv_.pick = &pk[1], pv_.pick_c = 2;
        screen_draw_all(&pv_);
        flush_all();
        ppm(dir, "pick-ops");
        for (c = 0, n = 0; c < 40; c++)     /* op 3's row: a bar under its values */
            n += fb[(112 - SC_UP + 16 + 40 + 1) * W + 52 + 46 + c] == S_LINE, n += 1000 * (fb[(112 - SC_UP + 16 + 20 + 1) * W + 52 + 46 + c] == S_LINE);
        CHECK(n > 20 && n < 1000, "the operator chosen: %u", n);
        screen_draw_all(&v);
        flush_all();
    }

    {                                       /* a module's grid (abi 13): five rows of four, one lit */
        static struct mod_param gp[20];
        static float gv[20];
        static uint8_t gmap[24];
        static const char *const rows[6] = { "into 1", "into 2", "into 3", "into 4", "out", "ratios" };
        static const char *const cols[4] = { "op 1", "op 2", "op 3", "op 4" };
        struct shuttle_view gv_ = v;
        unsigned c, n;
        for (c = 0; c < 20; c++) {
            snprintf(gp[c].name, sizeof gp[c].name, "%u>%u", c % 4 + 1, c / 4 + 1);
            gp[c].min = -100, gp[c].max = 100, gp[c].curve = MOD_LIN;
            gv[c] = c % 3 ? 0 : c % 2 ? -35 : 70;
            gmap[c] = (uint8_t)c;
        }
        gmap[20] = gmap[21] = gmap[22] = gmap[23] = VIEW_NONE;
        gv_.view = VIEW_GRID, gv_.mod_name = "fm4", gv_.params = gp, gv_.values = gv, gv_.nparams = 20;
        gv_.map = gmap, gv_.npages = 6, gv_.page_names = rows, gv_.page = 1, gv_.page_title = "into 2";
        gv_.grid_first = 0, gv_.grid_rows = 5, gv_.grid_cols = cols, gv_.label = 0, gv_.pending = 0, gv_.message = 0;
        screen_draw_all(&gv_);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "module grid");
        ppm(dir, "mgrid");
        for (c = 0, n = 0; c < 40; c++)     /* row 2 (into 2) lit, row 1 not */
            n += fb[(112 - SC_UP + 16 + 20 + 8) * W + 54 + c] == S_LINE, n += 1000 * (fb[(112 - SC_UP + 16 + 8) * W + 54 + c] == S_LINE);
        CHECK(n > 0 && n < 1000, "the lit row: %u", n);
        gv[5] = 100;                        /* a value turned: only its row again */
        before = writes, calls = 0;
        while (screen_draw(&gv_))
            calls++;
        flush_all();
        CHECK(calls == 3 && /* its ring, its value, the row */ writes - before < 240 * 20, "a cell turned: %u calls, %u px", calls, writes - before);
        screen_draw_all(&v);
        flush_all();
    }

    {                                       /* track scope: five columns over the stage, and back */
        static uint16_t was[320 * 240];
        struct shuttle_view tv = v;
        unsigned c, px = 0;
        memcpy(was, fb, sizeof was);
        tv.tscope = 1, tv.track = 2, tv.message = "T2 cutoff 40";
        for (c = 0; c < 5; c++)
            tv.col[c] = (struct track_col){ "-", 0, 4, 100, 1, 0, 0, 0, 0, 0, 0, 0 };
        tv.col[0] = (struct track_col){ "wavetable", 3, 4, 80, 2, 1, 0, 0, 1, 1034, 0, 0 };
        tv.col[1] = (struct track_col){ "polysaw", 4, 4, 100, 1, 0, 1, 1, 0, 96, "on", 3 };
        tv.col[3] = (struct track_col){ "midi", 0, 4, 100, 8, 0, 0, 0, 0, 0, "state", 4 };
        {                                   /* the state's marks: + picked by hand, * changed since kept */
            struct track_col m = tv.col[0];
            char t[8];
            m.state = 2, m.deviated = 1, m.changed = 1, sc_state_text(t, sizeof t, "S", &m);
            CHECK(!strcmp(t, "S2+*"), "marks: %s, not S2+*", t);
            m.deviated = 0, sc_state_text(t, sizeof t, "S", &m);
            CHECK(!strcmp(t, "S2*"), "marks: %s, not S2*", t);
            m.deviated = 1, m.changed = 0, sc_state_text(t, sizeof t, "St", &m);
            CHECK(!strcmp(t, "St2+"), "marks: %s, not St2+", t);
            m.state = 0, m.deviated = 1, m.changed = 1, sc_state_text(t, sizeof t, "St", &m);
            CHECK(!strcmp(t, "St-"), "marks (no state): %s, not St-", t);
            CHECK(sc_rate_ms(0, 41, 331) == 41 && sc_rate_ms(40, 41, 331) == 186
                  && sc_rate_ms(80, 41, 331) == 331 && sc_rate_ms(95, 41, 331) == 331,
                  "rate_ms: %u %u %u %u", sc_rate_ms(0, 41, 331), sc_rate_ms(40, 41, 331),
                  sc_rate_ms(80, 41, 331), sc_rate_ms(95, 41, 331));
        }
        calls = 0;
        while (screen_draw(&tv) && calls < 40)
            calls++;
        CHECK(calls < 40, "the scope never settled");
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "scope");
        ppm(dir, "tracks");
        for (i = 0; i < W; i++)
            CHECK(fb[202 * W + i] == S_BG && fb[203 * W + i] == S_BG, "the stage left under the columns");
        /* the columns under the strip's (screen v2, stage 3): the same 48 px pitch and 47 px cells,
         * the same marks: focus framed white on the lighter cell, mute a red line where the level
         * is, the level green then amber at the strip's split */
        CHECK(fb[48 * W + 1 * 48 + 40] == S_LINE, "the focused head isn't the strip's lit cell (%04x)", fb[48 * W + 1 * 48 + 40]);
        CHECK(fb[88 * W + 1 * 48] == S_TEXT && fb[88 * W + 1 * 48 + 46] == S_TEXT && fb[189 * W + 1 * 48 + 30] == S_TEXT,
              "the focused column isn't framed white");
        CHECK(fb[46 * W + 1 * 48 + 30] == S_TEXT, "the focused column's frame has no top");
        CHECK(fb[88 * W + 2 * 48] != S_TEXT, "an unfocused column framed");
        CHECK(fb[48 * W + 2 * 48 + 46] == S_CELL && fb[48 * W + 2 * 48 + 47] == S_BG,
              "a head isn't the strip's 47 px cell (%04x %04x)", fb[48 * W + 2 * 48 + 46], fb[48 * W + 2 * 48 + 47]);
        CHECK(fb[48 * W + 0 * 48 + 40] == S_CELL, "a grouped head filled");
        for (px = 0, i = 0; i < W * 10; i++)  /* no level bar in the columns: the strip has it */
            px += fb[(93 + i / W) * W + i % W] == SR(R_LEVEL_HOT) && i % W < 3 * 48;
        CHECK(px == 0, "a level bar in the columns (%u)", px);
        {                                   /* the bottom bar in track scope (screen v2: always shown), the
                                             * status line above it still */
            tv.message = "T2 cutoff 40", tv.keyline = "C Maj +0/0", tv.scene_no = 3;
            tv.trk_used = 0x0B, tv.st_used = 0x05, tv.sc_used = 0x01, tv.track = 2, tv.mute_mask = 0x02;
            while (screen_draw(&tv))
                ;
            flush_all();
            ppm(dir, "keystrip");
            CHECK(fb[(SC_BOT_Y + 1) * W + sc_bot_x(0, 1) + 1] == SR(R_MUTE) && fb[(SC_BOT_Y + 1) * W + sc_bot_x(0, 0) + 1] != SR(R_MUTE),
                  "track scope: T2 muted not red, or T1 red");
            CHECK(fb[(SC_BOT_Y + 1) * W + sc_bot_x(1, 2) + 1] == SR(R_STATE), "track scope: state 3 not lit");
            for (px = 0, i = 0; i < 40 * 12; i++)
                px += fb[(SC_BOT_Y + 2 + i / 40) * W + 3 + i % 40] == S_MUTED;
            CHECK(px > 20, "track scope: no key name (%u)", px);
            for (px = 0, i = 0; i < 60 * 10; i++)   /* the message band at y=225..240 stays visible */
                px += fb[(SC_MSG_Y + 2 + i / 60) * W + 4 + i % 60] == SR(R_INFO);
            CHECK(px > 20, "the scope status line not shown (%u)", px);
            tv.keyline = 0, tv.scene_no = 0, tv.mute_mask = 0;
            while (screen_draw(&tv))
                ;
            flush_all();
        }
        tv.col[1].wait = 2;
        before = writes;
        CHECK(screen_draw(&tv) == 12 && !screen_draw(&tv), "a countdown: one column");
        flush_all();
        CHECK(writes - before < 48 * 160, "a countdown wrote %u px", writes - before);
        {   /* half select seen (the owner, 2026-12-01: it was invisible): the column heads violet (the
             * focused one bright), the bottom bar violet; not the top bar (screen v2) */
            unsigned hp = 0, x, y;
            tv.half = 1;
            for (calls = 0; screen_draw(&tv) && calls < 40; calls++)
                ;
            CHECK(fb[50 * W + 2 * SC_COL + 2] == S_HALF_DIM && fb[50 * W + SC_COL + 2] == S_HALF,
                  "half: the heads not violet (%04x %04x)", fb[50 * W + 2 * SC_COL + 2], fb[50 * W + SC_COL + 2]);
            CHECK(fb[(SC_BOT_Y + 14) * W + 2] == S_HALF, "half: the bottom bar not violet (%04x)", fb[(SC_BOT_Y + 14) * W + 2]);
            for (y = 0; y < 16; y++)
                for (x = 0; x < W; x++)
                    hp += fb[y * W + x] == S_HALF;
            CHECK(!hp, "half: violet on the top bar (%u px; the bottom bar says it now)", hp);
            tv.half = 0;
            for (calls = 0; screen_draw(&tv) && calls < 40; calls++)
                ;
            CHECK(fb[50 * W + 2 * SC_COL + 2] == S_CELL && fb[(SC_BOT_Y + 14) * W + 2] != S_HALF, "half off: still violet");
        }
        screen_draw_all(&v);
        flush_all();
        CHECK(!memcmp(was, fb, sizeof was), "out of the scope: the stage isn't back");
    }

    v.pending = 0, v.focus = 4, v.mod_name = "mix", v.licence = 0, v.view = VIEW_MIX, v.params = saw_p;
    v.octave = 1, v.transpose = -2, v.patch_shown = 8;
    screen_draw_all(&v);
    flush_all();
    CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "MIX");
    ppm(dir, "mix");

    {                                       /* names.h: six letters a word at most (a value cell, SONG's
                                             * name page, shows it whole) */
        unsigned sd, r, wide = 0;
        for (sd = 0; sd < 2; sd++)
            for (r = 0; r < NAME_WORDS; r++)
                wide |= strlen(name_words[sd][r]) > 6;
        CHECK(!wide, "a word of names.h past six letters");
    }

    /* a parameter turned: only its cell is sent */
    {
        static float vals[4] = { 1, 50, 1300, 35 };   /* (static: v keeps it past the block) */
        v.values = vals;
        before = writes;
        screen_draw_all(&v);
        flush_all();
        CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "after a turn");
        CHECK(writes - before < 2000, "a turn sent %u px", writes - before);
        printf("screen: one parameter turned: %u px written\n", writes - before);
    }

    /* choosing the MIDI effect: SOURCE's box split, the TYPE hint, what the module does */
    v.octave = 0, v.transpose = 0;
    v.focus = 1, v.pending = "scale", v.stage_label = "MIDI FX";
    v.mod_name = "-", v.view = VIEW_EMPTY, v.params = saw_p, v.nparams = 4;
    v.info = "Scale quantiser: moves notes into a key (or drops the others), then shifts by degrees.";
    v.message = "OK loads it, NO cancels";
    screen_draw_all(&v);
    flush_all();
    CHECK(!memcmp(lcd_shadow, fb, sizeof fb), "MIDI FX");
    ppm(dir, "mfx");
    {                                       /* the picker's row: the module, its licence at the right
                                             * (each row's own since 6.3: the list's detail) */
        unsigned lic = 0, k;
        v.lst.n = 1, v.lst.lit = 0, v.lst.rows = 5, v.lst.row = lt_row, sc_list_reset();
        sc_sig[2][0] = 0;
        screen_draw_all(&v);
        for (k = 0; k < 40 * 15; k++)
            lic += fb[(SC_LIST_Y + k / 40) * W + W - 46 + k % 40] == S_TEXT;
        memset(&v.lst, 0, sizeof v.lst);
        CHECK(lic > 5, "the picker shows no licence at its row's right (%u)", lic);
        v.licence = 0;
    }
    {                                       /* with TYPE the cells end at the screen's edge, and its ring is theirs */
        int dx = 17, dy = 10;               /* a point of a ring 20 out, under the text */
        CHECK(fb[239 + 260 * W] == S_CELL && fb[260 * W] == S_CELL, "TYPE: the row of cells");
        dx = 12;
        CHECK(fb[-2 + dx + (SC_KNOB_CY + dy) * W] == SR(R_CHOOSE), "TYPE: its ring isn't where the others' would be");
    }
    v.pending = 0, v.stage_label = 0, v.info = 0, v.message = 0;
    {                                       /* rings and arcs: the pixels of their definition (edges in 1/65536ths) */
        static uint16_t want[W * H];
        int r, ri, k, x, y;
        for (r = 1; r <= 60; r += 3)
            for (ri = 0; ri <= r; ri += 1 + r / 5)
                for (k = 0; k < 14; k++) {
                    float a0 = k * 0.9f - 3.0f, span = k == 13 ? 6.3f : k * 0.5f;
                    int32_t ux = (int32_t)(65536.0f * sinf(a0)), uy = (int32_t)(-65536.0f * cosf(a0));
                    int32_t vx = (int32_t)(65536.0f * sinf(a0 + span)), vy = (int32_t)(-65536.0f * cosf(a0 + span));
                    int big = span > 3.14159265f, cx = 120 + k * 3 - 20, cy = k & 1 ? 20 : 160;
                    fb_rect(0, 0, W, H, 0);
                    memset(want, 0, sizeof want);
                    for (y = -r; y <= r; y++)
                        for (x = -r; x <= r; x++) {
                            int d = x * x + y * y, in;
                            int32_t s0 = ux * y - uy * x, s1 = vx * y - vy * x;
                            if (d > r * r + r || d < ri * ri - ri)
                                continue;
                            in = span >= 6.2831853f || (big ? (s0 >= 0 || s1 <= 0) : (s0 >= 0 && s1 <= 0));
                            if (in && (unsigned)(cx + x) < W && (unsigned)(cy + y) < H)
                                want[(cy + y) * W + cx + x] = 0x1234;
                        }
                    fb_arc(cx, cy, r, ri, a0, span, 0x1234);
                    CHECK(span <= 0 || !memcmp(fb, want, sizeof want), "arc r %d r_in %d a0 %.1f span %.1f", r, ri, a0, span);
                }
    }
    {                                       /* text on screen (written directly) as text clipped */
        static uint16_t want[W * H];
        int sc, bgk, x0 = 30, y0 = 40;
        for (sc = 1; sc <= 2; sc++)
            for (bgk = 0; bgk < 2; bgk++) {
                uint16_t bg = bgk ? 0x0F0F : FB_CLEAR;
                fb_rect(0, 0, W, H, 0);
                fb_text(x0 - W, y0, "Ag1 {x}~", 0xFFF0, bg, sc);      /* off the left: the slow path */
                memset(want, 0, sizeof want);
                {
                    int x, y;                   /* nothing on screen from that one */
                    for (y = 0; y < H; y++)
                        for (x = 0; x < W; x++)
                            CHECK(!fb[y * W + x], "text off screen drew at %d,%d", x, y);
                }
                fb_text(x0, y0, "Ag1 {x}~", 0xFFF0, bg, sc);
                memcpy(want, fb, sizeof want);
                fb_rect(0, 0, W, H, 0);
                {                               /* the slow path by hand: per pixel as before */
                    const char *t = "Ag1 {x}~";
                    int x = x0;
                    for (; *t; t++) {
                        unsigned ch = (unsigned char)*t - 0x20, w = FONT15_W[ch], col, r;
                        for (col = 0; col <= w; col++)
                            for (r = 0; r < FONT15_H; r++) {
                                int on = col < w && FONT15_COLS[ch][col] >> r & 1;
                                if (on || bg != FB_CLEAR)
                                    fb_rect(x + sc * col, y0 + sc * r, sc, sc, on ? 0xFFF0 : bg);
                            }
                        x += sc * (w + 1);
                    }
                }
                CHECK(!memcmp(fb, want, sizeof want), "text scale %d bg %d differs", sc, bgk);
            }
    }
    {                                       /* sc_fixed: as %.Nf */
        static const float xs[] = { 0, 0.004f, 0.05f, 1, 9.996f, 12.34f, 100, 1234.4f, 12000, -0.3f, -7.26f, -120 };
        char a[32], b[32];
        unsigned k;
        int d;
        for (k = 0; k < sizeof xs / sizeof xs[0]; k++)
            for (d = 0; d <= 2; d++) {
                (snprintf)(b, sizeof b, "%.*f", d, xs[k]);
                if (!strcmp(b, "-0") || !strcmp(b, "-0.0") || !strcmp(b, "-0.00"))
                    memmove(b, b + 1, strlen(b));
                CHECK(!strcmp(sc_fixed(a, xs[k], d), b), "sc_fixed(%g, %d): %s, %%f %s", xs[k], d, a, b);
            }
    }
    {                                       /* sdk/fmt.h against the C library */
        static const char *const fi[] = { "%d", "%u", "%x", "%X", "%5d", "%-5d|", "%05d", "%+d", "% d", "%02u",
                                          "%.3d", "%3.2u", "%c%c", "%%%d" };
        static const int vi[] = { 0, 1, -1, 7, 42, -42, 255, 65535, 1000000, -2147483647 - 1, 2147483647 };
        static const char *const ff[] = { "%.0f", "%.1f", "%.2f", "%.3f", "%.4f", "%8.2f", "%-8.1f|", "%+.1f",
                                          "%08.2f", "%g", "%.3g", "%e" };
        static const double vf[] = { 0, 0.51, 1.26, 2.51, 9.996, 12.34, -0.3, -7.26, 99.94, 1234.4, 120000, 0.001 };
        static const char *const fs[] = { "%s", "%5s|", "%-5s|", "%.2s", "%-6.3s|", "%*s", "%-*s|", "%.*s" };
        static const char *const vs[] = { "", "a", "abc", "abcdefgh" };
        char a[64], b[64];
        unsigned i, k;
        for (i = 0; i < sizeof fi / sizeof fi[0]; i++)
            for (k = 0; k < sizeof vi / sizeof vi[0]; k++) {
                int na = fmt_snprintf(a, sizeof a, fi[i], vi[k], vi[k] & 0x7F ? vi[k] & 0x7F : 'z');
                int nb = (snprintf)(b, sizeof b, fi[i], vi[k], vi[k] & 0x7F ? vi[k] & 0x7F : 'z');
                if (!strcmp(fi[i], "%c%c") && ((vi[k] & 0x7F) < 32 || (vi[k] & 0x7F) == 127))
                    continue;
                CHECK(na == nb && !strcmp(a, b), "fmt %s of %d: '%s', libc '%s'", fi[i], vi[k], a, b);
            }
        for (i = 0; i < sizeof ff / sizeof ff[0]; i++)
            for (k = 0; k < sizeof vf / sizeof vf[0]; k++) {
                float x = (float)vf[k];     /* as Shuttle passes them: floats */
                int na = fmt_snprintf(a, sizeof a, ff[i], x), nb = (snprintf)(b, sizeof b, ff[i], x);
                CHECK(na == nb && !strcmp(a, b), "fmt %s of %g: '%s', libc '%s'", ff[i], vf[k], a, b);
            }
        for (i = 0; i < sizeof fs / sizeof fs[0]; i++)
            for (k = 0; k < sizeof vs / sizeof vs[0]; k++) {
                int na = strchr(fs[i], '*') ? fmt_snprintf(a, sizeof a, fs[i], 4, vs[k]) : fmt_snprintf(a, sizeof a, fs[i], vs[k]);
                int nb = strchr(fs[i], '*') ? (snprintf)(b, sizeof b, fs[i], 4, vs[k]) : (snprintf)(b, sizeof b, fs[i], vs[k]);
                CHECK(na == nb && !strcmp(a, b), "fmt %s of '%s': '%s', libc '%s'", fs[i], vs[k], a, b);
            }
        CHECK(fmt_snprintf(a, 4, "%s|%u", "abcdef", 12u) == 9 && !strcmp(a, "abc"), "fmt truncation: '%s'", a);
        CHECK(fmt_snprintf(a, sizeof a, "P%02u %u.%u %s cpu %u%% late %u", 3u, 120u, 5u, "INT", 49u, 812u) > 0
              && !strcmp(a, "P03 120.5 INT cpu 49% late 812"), "fmt status: '%s'", a);
    }
    {                                       /* the top bar (screen v2, stage 1): the song and the
                                             * transport; the load's colour; REC by PLAY's icon */
        const struct { unsigned est; uint16_t col; } band[] = {   /* (not static: the palette is a variable) */
            { 500, S_BAR_OK }, { 749, S_BAR_OK }, { 750, S_BAR_OK }, { 1000, S_BAR_OK }, { 1001, S_BAR_EST },
        };
        struct shuttle_view t;
        unsigned b, x, y;
        memset(&t, 0, sizeof t);
        t.track = 1, t.patch = t.patch_shown = 2, snprintf(t.song, sizeof t.song, "MiFo"), t.scene_no = 2, t.bpm10 = 1200, t.clock = "INT";
        t.running = 1, t.bar = 1, t.beat = 1, t.cpu = 50, t.tcpu = 30;
        for (b = 0; b < 5; b++) {
            t.estimate = band[b].est, t.beat = b + 1;
            CHECK(status_all(&t), "top bar not drawn");
            CHECK(fb[100 + 2 * W] == band[b].col, "estimate %u: bar %04x, not %04x", band[b].est, fb[100 + 2 * W], band[b].col);
        }
        {                                   /* what really runs wins over the estimate (a forecast) */
            const struct { unsigned est, cpu, dropped; uint16_t col; } real[] = {   /* (not static: the palette is a variable) */
                { 500, 64, 0, S_BAR_OK }, { 500, 65, 0, S_BAR_NEAR }, { 500, 84, 0, S_BAR_NEAR }, { 500, 85, 0, S_BAR_HIGH },
                { 0, 30, 0, S_BAR }, { 0, 65, 0, S_BAR_NEAR }, { 0, 90, 0, S_BAR_HIGH },
                { 1500, 64, 0, S_BAR_EST }, { 1500, 65, 0, S_BAR_NEAR }, { 1500, 85, 0, S_BAR_HIGH },
                { 500, 30, 1, S_BAR_OVER }, { 1500, 90, 1, S_BAR_OVER },   /* dropped: red whatever else */
            };
            for (b = 0; b < sizeof real / sizeof real[0]; b++) {
                t.estimate = real[b].est, t.cpu = real[b].cpu, t.dropped = real[b].dropped, t.beat = b + 1;
                CHECK(status_all(&t), "top bar not drawn");
                CHECK(fb[100 + 2 * W] == real[b].col, "cpu %u est %u dropped %u: bar %04x, not %04x", real[b].cpu,
                      real[b].est, real[b].dropped, fb[100 + 2 * W], real[b].col);
            }
            t.cpu = 50, t.dropped = 0;
        }
        t.estimate = 500, status_all(&t);
        for (y = SC_TOP_H; y < SC_TOP_H + 1; y++)      /* 16 rows: row 16 is the strip's, not the bar's */
            CHECK(fb[100 + y * W] != S_BAR_OK, "the top bar runs past 16 rows");
        {                                   /* the song left; the set's place after it in the small font,
                                             * nothing there without a set list */
            unsigned ink = 0;
            for (y = 0; y < SC_TOP_H; y++)
                for (x = 0; x < 6; x++)
                    ink += fb[x + y * W] == S_TEXT;
            CHECK(ink > 3, "the song's name not at the left");
            for (y = 0, ink = 0; y < SC_TOP_H - 2; y++)    /* (above the CPU line) */
                for (x = 46; x < 112; x++)
                    ink += fb[x + y * W] == S_TEXT || fb[x + y * W] == S_MUTED;
            CHECK(!ink, "no set list: %u px of ink where its place would be", ink);
            snprintf(t.setst, sizeof t.setst, "A3/8>FaWi");
            status_all(&t);
            for (y = 0, ink = 0; y < SC_TOP_H - 2; y++)    /* (above the CPU line) */
                for (x = 46; x < 112; x++)
                    ink += fb[x + y * W] == S_TEXT || fb[x + y * W] == S_MUTED;
            CHECK(ink > 20, "a set list: its place not drawn (%u px)", ink);
            t.setst[0] = 0;
        }
        {                                   /* no track on the top bar now (the strip has them) */
            static uint16_t a[W * SC_TOP_H];
            struct shuttle_view o = t;
            status_all(&t), memcpy(a, fb, sizeof a);
            o.track = 3, status_all(&o);
            CHECK(!memcmp(a, fb, sizeof a), "the top bar shows the focused track");
            status_all(&t);
        }
        {                                   /* REC (the owner, 2026-12-01): always there, by the transport,
                                             * in a place kept for the large circle. Colour how REC writes
                                             * (blue dub, red replace or a first take, grey none), size when */
            struct shuttle_view r = t;
            int cx = SC_REC_X, cy = SC_REC_Y;
            r.rec_mode = 'D', r.rec = 0, status_all(&r);
            CHECK(fb[cx + cy * W] == SR(R_DUB) && fb[cx + 4 + cy * W] != SR(R_DUB), "dub if you record: not a small blue circle (%04x %04x)",
                  fb[cx + cy * W], fb[cx + 4 + cy * W]);
            r.rec_mode = 'R', status_all(&r);
            CHECK(fb[cx + cy * W] == SR(R_REPLACE) && fb[cx + 4 + cy * W] != SR(R_REPLACE), "replace if you record: not a small red circle");
            r.rec = 1, r.blink = 1, status_all(&r);
            CHECK(fb[cx + 4 + cy * W] == SR(R_REPLACE), "replace pending, blink on: not large (%04x)", fb[cx + 4 + cy * W]);
            r.blink = 0, status_all(&r);
            CHECK(fb[cx + cy * W] == SR(R_REPLACE) && fb[cx + 4 + cy * W] != SR(R_REPLACE), "replace pending, blink off: not small");
            r.rec_mode = 'D', r.rec = 3, status_all(&r);
            CHECK(fb[cx + 4 + cy * W] == SR(R_DUB) && fb[cx + 5 + cy * W] == S_TEXT, "dubbing: not large solid blue (%04x %04x)",
                  fb[cx + 4 + cy * W], fb[cx + 5 + cy * W]);
            r.rec_mode = 'N', r.rec = 0, status_all(&r);
            CHECK(fb[cx + cy * W] == S_MUTED && fb[cx + 4 + cy * W] != S_MUTED, "no recorder: not a small grey circle");
        }
        {                                   /* PLAY's state as an icon: a triangle playing, a square stopped */
            struct shuttle_view p = t;
            p.running = 1, status_all(&p);
            CHECK(fb[SC_PLAY_X + 6 + 4 * W] != S_TEXT && fb[SC_PLAY_X + 7 * W] == S_TEXT, "playing: not a triangle");
            p.running = 0, status_all(&p);
            CHECK(fb[SC_PLAY_X + 6 + 4 * W] == S_TEXT && fb[SC_PLAY_X + 4 * W] == S_TEXT, "stopped: not a square");
        }
        {                                   /* the clock: its letter left of a small clock; lost: crossed red */
            static uint16_t a[W * SC_TOP_H];
            struct shuttle_view c = t;
            unsigned red = 0;
            c.clock = "INT", status_all(&c), memcpy(a, fb, sizeof a);
            c.clock = "USB", status_all(&c);
            CHECK(memcmp(a, fb, sizeof a), "the clock: internal and external alike");
            c.clock = "LOST", status_all(&c);
            for (y = 0; y < SC_TOP_H; y++)
                for (x = SC_CLK_X; x < SC_CLK_X + 18; x++)
                    red += fb[x + y * W] == SR(R_DANGER);
            CHECK(red > 3, "the clock lost: not crossed red (%u px)", red);
        }
        {                                   /* the CPU: no line along the bar's foot now (the side strip,
                                             * stage 5); the estimate's tick stays */
            t.estimate = 500, t.cpu = 50, t.beat = 2, status_all(&t);
            CHECK(fb[W / 4 + (SC_TOP_H - 1) * W] != S_TEXT, "a CPU line in the top bar");
            CHECK(fb[W / 2 - 1 + (SC_TOP_H - 2) * W] == SR(R_WARN), "the estimate's tick");
        }
        {                                   /* the longest of everything: the left and the right never meet */
            struct shuttle_view l = t;
            unsigned gap = 0;
            snprintf(l.song, sizeof l.song, "MiFo"), l.dirty = 1, snprintf(l.setst, sizeof l.setst, "C12/12~>MeQu60%%!");
            l.bar = 999, l.beat = 4, l.bpm10 = 2400, l.battery = 2, l.rec_mode = 'R', l.rec = 2;
            status_all(&l);
            for (x = SC_REC_X - 7; x > 0; x--) {
                unsigned ink = 0;
                for (y = 1; y < SC_TOP_H - 2; y++)
                    ink |= fb[x + y * W] == S_TEXT || fb[x + y * W] == S_MUTED;
                if (ink)
                    break;
                gap++;
            }
            CHECK(gap >= 2, "top bar: the left runs into REC (%u px apart)", gap);
        }
    }
    {                                       /* the bottom bar (screen v2, stage 2): the keyboard, always
                                             * shown: the white keys' key and octave left, its colour full or
                                             * half select; the black keys' M (mutes), st (states), sc (scenes) */
        struct shuttle_view k;
        unsigned calls3;
        memset(&k, 0, sizeof k);
        k.track = 1, k.trk_used = 0x0F, k.st_used = 0x07, k.sc_used = 0x0F, k.mute_mask = 1u << 2;
        k.scene_no = 2, k.set_no = 1, k.keyline = "C Ion +1/0";
        for (calls3 = 0; sc_bottom(&k) && calls3 < 4; calls3++)
            ;
        CHECK(fb[2 + (SC_BOT_Y + 14) * W] == S_BAR, "bottom bar: not the bar's colour (%04x)", fb[2 + (SC_BOT_Y + 14) * W]);
        CHECK(fb[sc_bot_x(0, 2) + 1 + (SC_BOT_Y + 1) * W] == SR(R_MUTE), "M: T3 muted, not red");
        CHECK(fb[sc_bot_x(0, 1) + 1 + (SC_BOT_Y + 1) * W] != SR(R_MUTE), "M: T2 not muted, red");
        CHECK(fb[sc_bot_x(1, 1) + 1 + (SC_BOT_Y + 1) * W] == SR(R_STATE), "st: state 2 not lit green");
        CHECK(fb[sc_bot_x(2, 0) + 1 + (SC_BOT_Y + 1) * W] == SR(R_SCENE), "sc: scene 1 not lit cyan");
        CHECK(!sc_bottom(&k), "bottom bar unchanged: drawn again");
        k.sc_due = 3, k.blink = 1;
        CHECK(sc_bottom(&k), "a scene waiting: not drawn");
        {
            uint16_t on = fb[sc_bot_x(2, 2) + 1 + (SC_BOT_Y + 1) * W], off;
            k.blink = 0, sc_bottom(&k);
            off = fb[sc_bot_x(2, 2) + 1 + (SC_BOT_Y + 1) * W];
            CHECK(on != off, "a waiting scene does not blink (%04x %04x)", on, off);
        }
        k.half = 1, sc_bottom(&k);
        CHECK(fb[2 + (SC_BOT_Y + 14) * W] == S_HALF, "half: the whole bar not violet");
        CHECK(fb[sc_bot_x(1, 0) - 3 + (SC_BOT_Y + 8) * W] == S_BAR, "half: the st letter not on a dark chip");
        CHECK(fb[sc_bot_x(0, 4) + 1 + (SC_BOT_Y + 1) * W] == S_HALF_DIM, "half: an unlit cell not violet dim");
        CHECK(sc_bot_x(2, 4) + 7 <= W, "bottom bar: the last cell off the screen");
    }
    {                                       /* the track strip (screen v2): a column a track, its level,
                                             * mute and focus, under the top bar */
        struct shuttle_view s;
        unsigned calls2, col;
        memset(&s, 0, sizeof s);
        s.track = 2, s.trk_used = 0x0F, s.tpeak[0] = 0.5f, s.tpeak[1] = 0.9f, s.tpeak[2] = 0.6f;
        s.mute_mask = 1u << 2;
        for (calls2 = 0; sc_strip(&s) && calls2 < 4; calls2++)
            ;
        col = 1 * SC_STRIP_COL;
        CHECK(fb[col + SC_STRIP_Y * W] == S_TEXT && fb[col + (SC_STRIP_Y + SC_STRIP_H - 1) * W] == S_TEXT,
              "the focused track (T2) not framed white");
        CHECK(fb[2 * SC_STRIP_COL + 20 + (SC_STRIP_Y + 3) * W] == SR(R_MUTE), "T3 muted: no red line (%04x)",
              fb[2 * SC_STRIP_COL + 20 + (SC_STRIP_Y + 3) * W]);
        CHECK(fb[3 * SC_STRIP_COL + 20 + SC_STRIP_Y * W] == S_CELL, "T4: its top edge marked (the latch's went to hold)");
        CHECK(fb[0 * SC_STRIP_COL + 6 + (SC_STRIP_Y + 3) * W] == SR(R_LEVEL), "T1 at 0.5: not green");
        CHECK(fb[1 * SC_STRIP_COL + 3 + 34 + (SC_STRIP_Y + 3) * W] == SR(R_LEVEL_HOT), "T2 at 0.9: not amber near its top");
        CHECK(fb[4 * SC_STRIP_COL + 20 + (SC_STRIP_Y + 3) * W] != SR(R_LEVEL), "T5 silent: a level");
        s.focus = 1;                        /* under the top bar, over the stage buttons (the owner, 2026-12-02) */
        sc_sig[1][0] = 0, sc_chain(&s);
        CHECK(SC_STRIP_Y == SC_TOP_H && SC_STRIP_Y + SC_STRIP_H < SC_CHAIN_Y, "the strip isn't between the top bar and the buttons");
        CHECK(fb[SC_CHAIN_Y * W + 48 + 10] == SR(R_FOCUS), "the focused stage button isn't at SC_CHAIN_Y");
        CHECK(fb[(SC_STRIP_Y + 3) * W + 6] == SR(R_LEVEL), "the chain cleared the strip");
        CHECK(!sc_strip(&s), "the strip unchanged: drawn again");
        s.tpeak[0] = 0.2f;
        CHECK(sc_strip(&s), "a level changed: not drawn");
    }
    {                                       /* the kinds (screen v2 stage 5, ABI 2.3): a module's page asks
                                             * for a picture by kind and the host draws it at the body's size */
        static struct shuttle_view k;
        static const int8_t wlo[64] = { -60, -100, -30, -90 }, whi[64] = { 60, 100, 30, 90 };
        unsigned x, y, n, kind;
        unsigned lo_x, hi_x, lo_y, hi_y;
        for (kind = MOD_VIEW_STEPS; kind <= MOD_VIEW_TEXT; kind++) {
            memset(&k, 0, sizeof k);
            k.mod_name = "kinds", k.licence = "MIT", k.params = saw_p, k.values = saw_v, k.nparams = 4;
            k.view = VIEW_KIND, k.kind = kind, k.kgen = 1, k.focus = 1, k.notes = notes;
            switch (kind) {
            case MOD_VIEW_STEPS:
                k.kv.n = 16, k.kv.lit = 1, k.kv.total = 16;
                for (i = 0; i < 16; i++)
                    k.kv.u.step[i].kind = i % 4 == 0 ? MOD_STEP_ACCENT : i % 3 ? MOD_STEP_NOTE : MOD_STEP_REST,
                    memcpy(k.kv.u.step[i].label, "C4", 2);
                break;
            case MOD_VIEW_RINGS:
                k.kv.n = 2, k.kv.u.ring[0].steps = 8, k.kv.u.ring[0].pulses = 3, k.kv.u.ring[0].pos = 2;
                k.kv.u.ring[1].steps = 16, k.kv.u.ring[1].pulses = 5, k.kv.u.ring[1].pos = 7;
                break;
            case MOD_VIEW_LANES:
                k.kv.n = 5, k.kv.lit = 2;
                for (i = 0; i < 5; i++)
                    k.kv.u.ring[i].steps = 16, k.kv.u.ring[i].pulses = (uint8_t)(3 + i), k.kv.u.ring[i].note = (uint8_t)(48 + i), k.kv.u.ring[i].pos = 1;
                break;
            case MOD_VIEW_ENV:
                k.kv.n = 4, k.kv.at = 100;
                k.kv.u.pt[0].x = 0, k.kv.u.pt[0].y = 0, k.kv.u.pt[1].x = 40, k.kv.u.pt[1].y = 255;
                k.kv.u.pt[2].x = 120, k.kv.u.pt[2].y = 160, k.kv.u.pt[3].x = 255, k.kv.u.pt[3].y = 0;
                break;
            case MOD_VIEW_WAVE:
                k.kv.at = 64, k.kv.u.wave.lo = wlo, k.kv.u.wave.hi = whi, k.kv.u.wave.mark[0] = 10, k.kv.u.wave.mark[1] = 50;
                break;
            case MOD_VIEW_METER:
                k.kv.n = 2, k.kv.u.meter[0].name = "in", k.kv.u.meter[0].level = 200, k.kv.u.meter[0].role = R_LEVEL;
                k.kv.u.meter[1].name = "gr", k.kv.u.meter[1].level = 120, k.kv.u.meter[1].role = R_WARN;
                break;
            case MOD_VIEW_TEXT:
                k.kv.n = 6, k.kv.lit = 1;
                for (i = 0; i < 6; i++)
                    k.kv.u.line[i] = "a line of text";
                break;
            }
            screen_reset();
            for (i = 0; i < 6; i++)
                screen_draw_all(&k);
            flush_all();
            ppm(dir, kind == MOD_VIEW_STEPS ? "kind-steps" : kind == MOD_VIEW_RINGS ? "kind-rings" : kind == MOD_VIEW_LANES ? "kind-lanes" :
                     kind == MOD_VIEW_ENV ? "kind-env" : kind == MOD_VIEW_WAVE ? "kind-wave" : kind == MOD_VIEW_METER ? "kind-meter" : "kind-text");
            /* its ink: within x 6-233, y 46-224 and, where the kind fills, near the body's edges */
            lo_x = W, hi_x = 0, lo_y = H, hi_y = 0;
            for (y = SC_BODY_Y; y < SC_MSG_Y; y++)
                for (x = SC_SIDE_W; x < W - SC_SIDE_W; x++)    /* (between the side strips) */
                    if (fb[y * W + x] != S_BG)
                        lo_x = x < lo_x ? x : lo_x, hi_x = x > hi_x ? x : hi_x, lo_y = y < lo_y ? y : lo_y, hi_y = y > hi_y ? y : hi_y;
            CHECK(lo_x >= 6 && hi_x <= 233 && lo_y >= 46 && hi_y <= 224,
                  "kind %u: ink outside the body (x %u-%u, y %u-%u)", kind, lo_x, hi_x, lo_y, hi_y);
            if (kind != MOD_VIEW_METER && kind != MOD_VIEW_TEXT)
                CHECK((kind == MOD_VIEW_RINGS || (lo_x <= 6 + 12 && hi_x >= 233 - 12)) && lo_y <= 46 + 12 && hi_y >= 224 - 12,  /* (rings: round, the height) */
                      "kind %u: not at the body's size (x %u-%u, y %u-%u)", kind, lo_x, hi_x, lo_y, hi_y);
            for (n = 0, y = SC_BODY_Y; y < SC_MSG_Y; y++)   /* (the old picture's keys/OUT: none) */
                for (x = 0; x < W; x++)
                    n += fb[y * W + x] == SR(R_KEY_W);
            CHECK(!n, "kind %u: the default picture's keys under it (%u px)", kind, n);
            switch (kind) {
            case MOD_VIEW_STEPS:
                CHECK(fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + (SC_STEP_W + 4) + 2] == S_LINE, "STEPS: the playing step (2) not lit");
                CHECK(fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + 2] == S_CELL, "STEPS: a step not a cell");
                for (n = 0, y = SC_PIC_Y0; y < SC_PIC_Y0 + SC_STEP_H; y++)
                    for (x = SC_PIC_X0; x < SC_PIC_X0 + SC_STEP_W; x++)
                        n += fb[y * W + x] == SR(R_ACCENT);
                CHECK(n > 4, "STEPS: step 1's accent not in the accent's colour");
                break;
            case MOD_VIEW_RINGS: {
                int rx, ry;
                sc_kring_at(0, 0, 8, 0, &rx, &ry);
                CHECK(fb[ry * W + rx] == SR(R_ACCENT), "RINGS: the outer ring's first hit not the accent (%04x)", fb[ry * W + rx]);
                sc_kring_at(0, 2, 8, 8, &rx, &ry);
                CHECK(fb[ry * W + rx] == SR(R_PLAYHEAD), "RINGS: no playhead mark at the outer's step 3");
                break; }
            case MOD_VIEW_LANES:
                for (n = 0, x = SC_PIC_X0; x < SC_PIC_X0 + 30; x++)
                    n += fb[(sc_klane_y(2) - 1) * W + x] == S_TEXT;
                CHECK(n > 2, "LANES: the lit lane's name not bright");
                for (n = 0, x = SC_PIC_X0; x < SC_PIC_X0 + 30; x++)
                    n += fb[(sc_klane_y(0) - 1) * W + x] == S_TEXT;
                CHECK(!n, "LANES: an unlit lane's name bright");
                break;
            case MOD_VIEW_ENV:
                for (n = 0, y = SC_PIC_Y0; y < SC_PIC_Y1; y++)
                    n += fb[y * W + sc_kenv_x(40)] == SR(R_CURVE);
                CHECK(n && fb[sc_kenv_y(255) * W + sc_kenv_x(40)] == SR(R_CURVE), "ENV: the line not through its peak");
                CHECK(fb[(SC_ENV_FLOOR + 5) * W + sc_kenv_x(100)] == S_TEXT, "ENV: the held note's tick missing");
                break;
            case MOD_VIEW_WAVE:
                CHECK(fb[(SC_PIC_Y0 + SC_PIC_H / 2) * W + SC_PIC_X0 + 1] == S_TEXT, "WAVE: no column");
                CHECK(fb[(SC_PIC_Y0 + 1) * W + SC_PIC_X0 + 10 * SC_PIC_W / 64] == SR(R_MARK), "WAVE: no mark");
                break;
            case MOD_VIEW_METER:
                for (n = 0, x = SC_PIC_X0 + 50; x < SC_PIC_X1; x++)
                    n += fb[(SC_KMETER_Y(1) + 6) * W + x] == SR(R_WARN);
                CHECK(n > 20, "METER: the second meter not in its role's colour");
                break;
            case MOD_VIEW_TEXT:
                for (n = 0, x = SC_PIC_X0; x < SC_PIC_X1; x++)
                    n += fb[(SC_PIC_Y0 + 4 + 22 + 6) * W + x] == S_TEXT;
                CHECK(n > 4, "TEXT: the lit line not bright");
                for (n = 0, x = SC_PIC_X0; x < SC_PIC_X1; x++)
                    n += fb[(SC_PIC_Y0 + 4 + 6) * W + x] == S_TEXT;
                CHECK(!n, "TEXT: an unlit line bright");
                break;
            }
            before = writes;                /* the same frame again: nothing sent */
            screen_draw_all(&k);
            CHECK(fb_flush(1000000) && writes == before, "kind %u: unchanged, %u px written", kind, writes - before);
        }
        /* only where it plays moves: the step's cells, not the body */
        memset(&k.kv, 0, sizeof k.kv), k.kind = MOD_VIEW_STEPS, k.kv.n = 16, k.kv.lit = 0;
        screen_reset();
        for (i = 0; i < 6; i++)
            screen_draw_all(&k);
        flush_all();
        before = writes, k.kv.lit = 1, k.cpu = 0;
        for (i = 0; i < 3; i++)
            screen_draw_all(&k);
        flush_all();
        CHECK(writes > before && writes - before <= (unsigned)(SC_PIC_W * SC_PIC_H) / 4,   /* (two cells in one band: the flush sends the span) */
              "STEPS: the step moving rewrote %u px, not about its two cells", writes - before);
        CHECK(fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + (SC_STEP_W + 4) + 2] == S_LINE && fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + 2] == S_CELL,
              "STEPS: the lit step didn't move");
        /* where it plays is under the budget too: with no room, the step waits (drawn ungated, the
         * marks cost 0.34-0.46 ms on a full pass and the next block came late, 2026-12-05) */
        k.kv.lit = 2, k.cpu = 0;
        sc_cost[SC_KIND_MARKS] = 1000000, sc_budget = 1, sc_from = FB_CYCLES();
        for (i = 0; i < 3; i++)
            screen_draw(&k);
        sc_budget = 0;
        CHECK(fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + 2 * (SC_STEP_W + 4) + 2] == S_CELL,
              "STEPS: the step's marks drew with no room");
        for (i = 0; i < 3; i++)
            screen_draw_all(&k);
        CHECK(fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + 2 * (SC_STEP_W + 4) + 2] == S_LINE,
              "STEPS: the step's marks never drew once there was room");
        /* the budget spent before the round: no piece is even checked (each check, a signature's
         * snprintf, took time the pass didn't have: 0.44 ms of checks on 0.23 of room, a late
         * block on a page change, 2026-12-05); the round goes on from there next time */
        {
            static uint32_t keep[60];
            unsigned c, moved = 0;
            k.kv.lit = 5, screen_reset();
            for (c = 0; c < 60; c++)
                sc_cost[c] = 1000000 + c;
            memcpy(keep, sc_cost, sizeof keep);
            sc_budget = 1, sc_from = FB_CYCLES() - 1000;
            CHECK(!screen_draw(&k), "a round with its budget spent drew");
            sc_budget = 0;
            for (c = 0; c < 60; c++)
                moved += sc_cost[c] != keep[c];
            CHECK(!moved, "a round with its budget spent checked %u pieces", moved);
            memset(sc_cost, 0, sizeof sc_cost);
            for (i = 0; i < 12; i++)
                screen_draw_all(&k);
        }
        /* a ring's position moving: the old mark goes, the new one comes */
        {
            int rx, ry;
            memset(&k.kv, 0, sizeof k.kv), k.kind = MOD_VIEW_RINGS, k.kv.n = 1;
            k.kv.u.ring[0].steps = 8, k.kv.u.ring[0].pulses = 3, k.kv.u.ring[0].pos = 2;
            screen_reset();
            for (i = 0; i < 6; i++)
                screen_draw_all(&k);
            k.kv.u.ring[0].pos = 3, k.cpu = 0;
            for (i = 0; i < 3; i++)
                screen_draw_all(&k);
            sc_kring_at(0, 2, 8, 8, &rx, &ry);
            CHECK(fb[ry * W + rx] == S_BG, "RINGS: the old position's mark left (%04x)", fb[ry * W + rx]);
            sc_kring_at(0, 3, 8, 8, &rx, &ry);
            CHECK(fb[ry * W + rx] == SR(R_PLAYHEAD), "RINGS: no mark at the new position");
        }
        /* a page change mid-shape: RINGS half drawn, then a page with no kind: no ring pixels left */
        memset(&k.kv, 0, sizeof k.kv), k.kind = MOD_VIEW_RINGS, k.kv.n = 2;
        k.kv.u.ring[0].steps = 8, k.kv.u.ring[0].pulses = 3, k.kv.u.ring[1].steps = 16, k.kv.u.ring[1].pulses = 5;
        screen_reset();
        for (i = 0; i < 400; i++) {         /* a call at a time, until the first ring is on */
            int rx, ry;
            screen_draw(&k);
            sc_kring_at(0, 0, 8, 0, &rx, &ry);
            if (fb[ry * W + rx] == SR(R_ACCENT))
                break;
        }
        CHECK(i < 400, "RINGS never drawn a call at a time");
        k.view = VIEW_KEYS, k.page = 1;
        for (i = 0; i < 6; i++)
            screen_draw_all(&k);
        flush_all();
        for (n = 0, y = SC_PIC_Y0; y < SC_FOOT_VOICES - 4; y++)
            for (x = SC_PIC_X0; x < SC_PIC_X1; x++)
                n += fb[y * W + x] == SR(R_PULSE) || fb[y * W + x] == SR(R_ACCENT);
        CHECK(!n, "a page change mid-RINGS left %u ring px", n);
        {                                   /* the body cleared mid-shape (a page to the same kind): the
                                             * shape starts again, not from the part it had reached */
            static uint16_t got[W * H];
            memset(&k.kv, 0, sizeof k.kv), k.view = VIEW_KIND, k.kind = MOD_VIEW_STEPS, k.kv.n = 16, k.kv.lit = 3;
            k.page = 0, screen_reset();
            for (i = 0; i < 400 && fb[(SC_PIC_Y0 + 2) * W + SC_PIC_X0 + 2] != S_CELL; i++)
                screen_draw(&k);
            CHECK(i < 400, "STEPS never drawn a call at a time");
            k.page = 1;
            for (i = 0; i < 12; i++)
                screen_draw_all(&k);
            flush_all();
            memcpy(got, fb, sizeof got);
            screen_reset();
            for (i = 0; i < 12; i++)
                screen_draw_all(&k);
            flush_all();
            for (n = 0, i = 0; i < W * H; i++)
                n += got[i] != fb[i];
            CHECK(!n, "STEPS: the body cleared mid-shape, %u px differ from a whole redraw", n);
        }
    }
    {                                       /* the side strips (screen v2 stage 5): the master's level at
                                             * x 0-4 (green, amber over -6 dB, red over -1 dB, a held
                                             * peak), the CPU at 235-239 (blocks on the load's colour, near
                                             * from 65 %), redrawn only where they moved; none in track scope */
        static struct shuttle_view sv;
        unsigned n, x, y2, red = 0, amber = 0, green = 0, w0;
        memset(&sv, 0, sizeof sv);
        sv.view = VIEW_KEYS, sv.mod_name = "x", sv.params = saw_p, sv.values = saw_v, sv.nparams = 4, sv.cpu = 40;
        sv.peak_lr[0] = 0.97f, sv.peak_lr[1] = 0.5f;
        screen_reset();
        screen_draw_all(&sv), flush_all();
        ppm(dir, "strips");
        for (y2 = SC_SIDE_TOP; y2 < SC_SIDE_BOT; y2++)
            red += fb[y2 * W + 0] == SR(R_LEVEL_CLIP), amber += fb[y2 * W + 3] == SR(R_LEVEL_HOT), green += fb[y2 * W + 3] == SR(R_LEVEL);
        CHECK(red > 0 && fb[(SC_SIDE_BOT - SC_SIDE_H + 2) * W + 0] == SR(R_LEVEL_CLIP), "master 0.97: no red near its top (%u)", red);
        CHECK(green > 50 && !amber, "master 0.5: not only green (%u green, %u amber)", green, amber);
        for (n = 0, y2 = SC_BODY_Y; y2 < SC_BODY_Y + 8; y2++)
            for (x = 0; x < SC_SIDE_W; x++)
                n += fb[y2 * W + x] == S_MUTED;
        CHECK(n > 8, "master strip: no M at its top (%u px)", n);
        CHECK(fb[(sc_cpu_y(0) + 1) * W + 237] == SR(R_LOAD_FILL), "CPU 40: the first block not the fill colour (%04x)",
              fb[(sc_cpu_y(0) + 1) * W + 237]);
        CHECK(fb[(sc_cpu_y(0) - 1) * W + 237] == sc_load_colour(&sv), "CPU: the gap between blocks not the strip's ground");
        CHECK(fb[(sc_cpu_y(SC_CPU_BLOCKS - 2) + 1) * W + 237] == sc_load_colour(&sv), "CPU 40: lit near its top");
        for (n = 0, x = 0; x < W; x++)      /* no CPU line in the top bar */
            n += fb[(SC_TOP_H - 1) * W + x] == S_TEXT;
        CHECK(n < 40, "the top bar still has a CPU line (%u px)", n);
        sv.cpu = 70;
        writes += 400000u, screen_draw_all(&sv), flush_all();
        CHECK(fb[(sc_cpu_y(0) + 1) * W + 237] == SR(R_LOAD_FILL_NEAR), "CPU 70: not the near colour (%04x)", fb[(sc_cpu_y(0) + 1) * W + 237]);
        {                                   /* the blocks stand off the ground at every load (from 75 %
                                             * the ground is amber, then reddy orange, then red) */
            static const unsigned load[] = { 40, 70, 80, 90 };
            for (n = 0; n < 4; n++) {
                sv.cpu = load[n], sv.dropped = 0;
                writes += 400000u, screen_draw_all(&sv), flush_all();
                CHECK(fb[(sc_cpu_y(0) + 1) * W + 237] != fb[(sc_cpu_y(SC_CPU_BLOCKS - 1) + 1) * W + 237],
                      "CPU %u: the blocks the ground's colour", load[n]);
            }
            sv.cpu = 70;
        }
        sv.cpu = 40;
        writes += 400000u, screen_draw_all(&sv), flush_all();
        w0 = writes, sv.cpu = 42;           /* a small move: the blocks between, not the strip (a mark
                                             * in a block far off stays: the flush sends only changes,
                                             * so the writes alone can't tell) */
        fb[(sc_cpu_y(30) + 1) * W + 237] = 0x1234;
        writes += 400000u, w0 += 400000u, screen_draw_all(&sv), flush_all();
        CHECK(writes > w0 && fb[(sc_cpu_y(30) + 1) * W + 237] == 0x1234, "CPU 40 to 42 redrew the whole strip");
        fb[(sc_cpu_y(30) + 1) * W + 237] = sc_load_colour(&sv);
        for (n = 0; n < 5; n++)
            sv.col[n].name = "-";
        sv.tscope = 1;                      /* track scope: the columns full width, no strips */
        screen_draw_all(&sv), flush_all();
        sv.cpu = 70, sv.peak_lr[0] = sv.peak_lr[1] = 0.97f;    /* (levels move there: the strips
                                             * would draw if they weren't held back) */
        screen_draw_all(&sv), flush_all();
        CHECK(fb[(sc_cpu_y(0) + 1) * W + 237] != SR(R_LOAD_FILL_NEAR) && fb[(SC_SIDE_BOT - 3) * W + 3] != SR(R_LEVEL),
              "track scope: the strips still drawn");
        sv.cpu = 40, sv.peak_lr[0] = sv.peak_lr[1] = 0.5f;
        sv.tscope = 0;
        screen_draw_all(&sv), flush_all();
        CHECK(fb[(sc_cpu_y(0) + 1) * W + 237] == SR(R_LOAD_FILL), "the strips not back after track scope");
    }
    puts("PASS: screen: fb flushes to an equal panel within a 0.4 ms budget a block; views drawn; unchanged = nothing sent; "
         "rings and arcs as defined, text, fmt as the C library");
    return 0;
}
