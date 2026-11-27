/* The GM font for a host program that doesn't run Shuttle (deskrack, modcheck, the gm tests):
 * read a GM.FNT (tools/packfont.py) or a plain .sf2, and put it where msdk/gmram.h looks, as 
 * Shuttle's loader does on the unit (app/modfiles.h). The path is the first of: the one given,
 * $ELZ_GM_FNT, HOST_GM_FNT (the Makefile's: our own font, work/gm/tiny/GM.FNT). "none", or a file
 * that isn't there, leaves no font: gm is then silent, as on a unit without GM.FNT.
 * SPDX-License-Identifier: MIT */
#ifndef ELZ_HOSTFONT_H
#define ELZ_HOSTFONT_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gmram.h"
#include "flac.h"

/* the font's length, or 0 if there is none (and a message on stderr if one was asked for) */
static unsigned host_gm_font(const char *path)
{
    static uint32_t *ram;
    uint8_t *file, *font;
    uint32_t h[5], rest, sum = 0, i;
    long n;
    FILE *f;
    if (!path)
        path = getenv("ELZ_GM_FNT");
#ifdef HOST_GM_FNT
    if (!path)
        path = HOST_GM_FNT;
#endif
    gm_ram_host = 0;
    if (!path || !strcmp(path, "none"))
        return 0;
    if (!(f = fopen(path, "rb"))) {
        fprintf(stderr, "%s: no such font: gm is silent (make tinyfont)\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END), n = ftell(f), fseek(f, 0, SEEK_SET);
    file = malloc((size_t)n + 1);
    if (!file || fread(file, 1, (size_t)n, f) != (size_t)n) {
        fclose(f), free(file);
        return 0;
    }
    fclose(f);
    free(ram);
    if (n >= 12 && !memcmp(file, "RIFF", 4)) {          /* a plain SF2, as it is */
        h[1] = (uint32_t)n;
        ram = calloc(1, GM_RAM_FONT + h[1] + 8);
        font = (uint8_t *)ram + GM_RAM_FONT;
        memcpy(font, file, h[1]);
    } else {                                            /* packed: as modfiles.h's font_unpack */
        static int32_t work[4096 + 8];
        memcpy(h, file, sizeof h);
        rest = h[1] - h[3];
        if (n < 20 || memcmp(file, "GMFN", 4) || 20 + rest + h[4] != (uint32_t)n) {
            fprintf(stderr, "%s: not a font\n", path);
            free(file);
            return 0;
        }
        ram = calloc(1, GM_RAM_FONT + h[1] + 8);
        font = (uint8_t *)ram + GM_RAM_FONT;
        memcpy(font, file + 20, h[2]);
        memcpy(font + h[2] + h[3], file + 20 + h[2], rest - h[2]);
        if (flac_decode(file + 20 + rest, h[4], (int16_t *)(font + h[2]), h[3] / 2, work, 4096, 0) * 2 != (int)h[3]) {
            fprintf(stderr, "%s: damaged\n", path);
            free(file);
            return 0;
        }
    }
    free(file);
    for (i = 0; i < h[1]; i++)              /* another font, other tables (gm compares words 1-3) */
        sum = sum * 31 + font[i];
    ram[1] = h[1], ram[2] = sum, ram[3] = 0;
    ram[0] = GM_RAM_MAGIC;
    gm_ram_host = ram;
    return h[1];
}
#endif
