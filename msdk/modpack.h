/* A module file as kept on the disk (format 2, tools/mkmod.py: the image and its relocations as
 * one LZ4 block, the header's last word its length) made what the loader takes (format 1), as 
 * Shuttle reads the disk: so the disk holds about three quarters of the bytes, and a module loaded
 * mid-set waits for nothing new. The CRC is the unpacked bytes': a block decoded wrong is refused.
 * Include after modload.h (mod_crc). Plain C, shared with the host tests. SPDX-License-Identifier: MIT */
#ifndef ELZ_MODPACK_H
#define ELZ_MODPACK_H

#include <stdint.h>
#include <string.h>
#include "module.h"
#include "lz4.h"

/* The file's bytes once unpacked (format 1), whatever it is: 0 if it is not a module. */
static uint32_t mod_unpacked_len(const uint8_t *f, uint32_t len)
{
    struct mod_file_header h;
    if (len < sizeof h)
        return 0;
    memcpy(&h, f, sizeof h);
    if (h.magic != MOD_MAGIC || (h.format != 1 && h.format != 2) || h.size > 64u << 20 || h.nrelocs > 16u << 20)
        return 0;
    return h.format == 1 ? len : (uint32_t)sizeof h + h.size + 4 * h.nrelocs;
}

/* Format 2 at f (len bytes) into out (cap bytes) as format 1: its length, or 0 (not format 2,
 * cut short, a bad block, the CRC). out must not overlap f. */
static uint32_t mod_unpack(const uint8_t *f, uint32_t len, uint8_t *out, uint32_t cap)
{
    struct mod_file_header h;
    uint32_t body, want = mod_unpacked_len(f, len);
    if (!want || want > cap)
        return 0;
    memcpy(&h, f, sizeof h);
    body = want - (uint32_t)sizeof h;
    if (h.format != 2 || h.reserved > len - sizeof h)
        return 0;
    if (lz4_decode(f + sizeof h, h.reserved, out + sizeof h, body) != body || mod_crc(0, out + sizeof h, body) != h.crc)
        return 0;
    h.format = 1, h.reserved = 0;
    memcpy(out, &h, sizeof h);
    return want;
}

#endif
