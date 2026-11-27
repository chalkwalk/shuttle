/* sdk/flashbg.h on the computer: the disk is hr_disk (ffdisk.h here), a flash address the
 * unit's (FFDISK_INTERNAL + 512 * LBA). Each step writes one block after a step of "busy", so
 * a test sees the writing take many blocks. While busy the flash is in flight, as during an
 * erase on the unit (spiflash_inflight): what must wait for it (a song's read) waits here too.
 * Until 2026-11-16 it never was, and those paths ran only on the unit. */
#ifndef FLASHBG_H
#define FLASHBG_H

#define FLASH_SECTOR        4096u
#define FLASHBG_MAX         64
#ifndef FFDISK_INTERNAL
#define FFDISK_INTERNAL     0x800000u
#endif
static uint8_t *hr_disk;                    /* (ffdisk.h's) */
static uint32_t hr_disk_n;

static struct {
    uint32_t addr[FLASHBG_MAX];
    const uint8_t *data;
    unsigned n, at, phase, busy;
    int result;
} fbg;
static unsigned fbg_fail_at;                /* a test: fail before block fbg_fail_at - 1 (0 never) */
static unsigned spiflash_inflight;          /* the flash busy: each "busy" step (flashbg_step) */

static int flashbg_start(const uint32_t *addr, const uint8_t *data, unsigned n)
{
    unsigned i;
    if (fbg.phase || !n || n > FLASHBG_MAX)
        return 0;
    for (i = 0; i < n; i++)
        if (addr[i] < FFDISK_INTERNAL || addr[i] % 512 || (addr[i] - FFDISK_INTERNAL) / 512 >= hr_disk_n)
            return 0;
    memcpy(fbg.addr, addr, n * sizeof *addr);
    fbg.data = data, fbg.n = n, fbg.at = 0, fbg.phase = 1, fbg.result = 1;
    return 1;
}

static int flashbg_step(void)
{
    if (!fbg.phase)
        return fbg.result > 0 ? 0 : fbg.result;
    if ((fbg.busy ^= 1))
        return spiflash_inflight = 1, 1;
    spiflash_inflight = 0;
    if (fbg_fail_at && fbg.at + 1 >= fbg_fail_at) {
        fbg.phase = 0, fbg.result = -1, spiflash_inflight = 0;
        return -1;
    }
    memcpy(hr_disk + (fbg.addr[fbg.at] - FFDISK_INTERNAL), fbg.data + 512 * fbg.at, 512);
    if (++fbg.at == fbg.n)
        fbg.phase = 0;
    return fbg.phase ? 1 : 0;
}

static int flashbg_erase_next(void) { return 0; }

static int flashbg_finish(void)
{
    int r;
    while ((r = flashbg_step()) > 0)
        ;
    return r;
}

#endif
