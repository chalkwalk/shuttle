/* A font's levels (tools/levelfont.py): one gain a program and one for the kit, so every sound
 * starts at the engines' -24 LUFS (docs/LEVELS.md) rather than at whatever the font's maker chose.
 * They live in the font, in a chunk of its INFO list that other players skip: "ELZg", 129 int16
 * (programs 0-127, then the kit), in hundredths of a dB. Read byte by byte: in a font sent over
 * SysEx, or packed, the chunk can be at any address. SPDX-License-Identifier: MIT */
#ifndef GMLEVEL_H
#define GMLEVEL_H

#define GM_LEVELS 129

static unsigned gm_u32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

/* the font's levels into lv (hundredths of a dB); 0 if it has none (lv left as it was) */
static int gm_levels(const unsigned char *font, unsigned len, short *lv)
{
    unsigned o = 12, i;
    if (len < 12 || gm_u32(font) != 0x46464952u)           /* "RIFF" */
        return 0;
    while (o + 8 <= len) {
        unsigned id = gm_u32(font + o), sz = gm_u32(font + o + 4), end = o + 8 + sz;
        if (end > len)
            return 0;
        if (id == 0x5453494Cu && sz >= 4 && gm_u32(font + o + 8) == 0x4F464E49u) {  /* "LIST" "INFO" */
            unsigned q = o + 12;
            while (q + 8 <= end) {
                unsigned cid = gm_u32(font + q), csz = gm_u32(font + q + 4);
                if (cid == 0x675A4C45u && csz == 2 * GM_LEVELS && q + 8 + csz <= end) {   /* "ELZg" */
                    for (i = 0; i < GM_LEVELS; i++)
                        lv[i] = (short)(font[q + 8 + 2 * i] | font[q + 9 + 2 * i] << 8);
                    return 1;
                }
                q += 8 + csz + (csz & 1);
            }
            return 0;
        }
        o = end + (sz & 1);
    }
    return 0;
}

#endif
