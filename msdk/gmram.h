/* The GM font in RAM: what modules/gm plays and wavetable's acoustic banks are made from. 
 * Shuttle unpacks its folder's GM.FNT there at start-up (app/modfiles.h), or a font sent over
 * SysEx lands there (tools/sendfont.py). A header (the magic; the font's length; two words 
 * Shuttle's lab peek reads), then at 512 the font, a plain SF2.
 * On the unit it is at Shuttle's RELOAD_RAM_BASE. On the computer it is wherever the host program
 * put it: Shuttle's own loader on the host's disk (tools/hostrack), tools/hostfont.h elsewhere;
 * nowhere at all is allowed, and gm is then silent.
 * SPDX-License-Identifier: MIT */
#ifndef ELZ_GMRAM_H
#define ELZ_GMRAM_H
#include <stdint.h>

#define GM_RAM_MAGIC    0x31464D47u         /* "GMF1" */
#define GM_RAM_FONT     512u                /* the font's offset from the header */

#ifdef _TMS320C6X
#define GM_RAM_HEAD     ((const uint32_t *)0xC3900000u)  /* app/main.c's RELOAD_RAM_BASE */
#else
/* Weak: every file that includes this shares the one pointer, and the host program sets it. */
__attribute__((weak)) const uint32_t *gm_ram_host;
#define GM_RAM_HEAD     gm_ram_host
#endif

/* The font and its length, or 0 when there is none. */
static inline const uint8_t *gm_ram_font(uint32_t *len)
{
    const volatile uint32_t *h = GM_RAM_HEAD;
    if (!h || h[0] != GM_RAM_MAGIC)
        return 0;
    *len = h[1];
    return (const uint8_t *)h + GM_RAM_FONT;
}

#endif
