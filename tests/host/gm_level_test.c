/* modules/gm with a levelled font (tools/levelfont.py): it finds the font's levels, and each
 * program plays at exactly its level against the same program without it; programs left at 0
 * are unchanged; a level written as -6 dB halves the output. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define module_desc gm_desc
#include "../../modules/gm/gm.c"
#undef module_desc
#include "../../tools/hostfont.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: gm levels: " __VA_ARGS__); printf("\n"); exit(1); } } while (0)

static struct state s;
static const struct mod_host h = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };

/* the RMS of a held C4 on program p */
static double play(int p)
{
    float l[MOD_BLOCK], r[MOD_BLOCK];
    double e = 0;
    int k, i;
    set_param(&s, P_PROGRAM, p);
    note_on(&s, p >= KIT ? 38 : 60, 100);
    for (k = 0; k < 300; k++) {
        render(&s, l, r, MOD_BLOCK);
        for (i = 0; i < MOD_BLOCK; i++)
            e += (double)l[i] * l[i] + (double)r[i] * r[i];
    }
    note_off(&s, p >= KIT ? 38 : 60);
    for (k = 0; k < 2000; k++)              /* until it has died away: the next starts clean */
        render(&s, l, r, MOD_BLOCK);
    return sqrt(e);
}

int main(int argc, char **argv)
{
    short lv[GM_LEVELS];
    double with[GM_LEVELS], without;
    int p, n = 0;
    const uint8_t *font;
    uint32_t len;
    CHECK(argc == 2 && host_gm_font(argv[1]), "usage: gm_level_test LEVELLED.sf2");
    CHECK(create(&s, &h) && s.f, "no font");
    font = gm_ram_font(&len);
    CHECK(gm_levels(font, len, lv), "the font has no levels (ELZg)");
    CHECK(!memcmp(lv, s.lv, sizeof lv), "create() did not read them");
    for (p = 0; p <= KIT; p += 8)
        with[p] = play(p);
    memset(s.lv, 0, sizeof s.lv);
    for (p = 0; p <= KIT; p += 8) {
        double want;
        if (with[p] == 0)
            continue;
        without = play(p);
        want = pow(10.0, lv[p] / 2000.0);
        CHECK(fabs(with[p] / without / want - 1) < 1e-4, "program %d: %.5f of its level, want %.5f (%d)", p,
              with[p] / without, want, lv[p]);
        n += lv[p] != 0;
    }
    CHECK(n > 0, "every level tried was 0: nothing shown");
    s.lv[0] = -602;                         /* -6.02 dB */
    with[0] = play(0);
    memset(s.lv, 0, sizeof s.lv);
    CHECK(fabs(with[0] / play(0) - 0.5) < 1e-3, "-6 dB is not half");
    printf("PASS: gm levels: read from the font (ours, levelled), each program at its level (%d of 17 moved), -6 dB is half\n", n);
    return 0;
}
