/* sdk/ffdisk.h on the computer (tools/hostrack/app.h): drive "1:" is a FAT image held in
 * RAM (hr_disk, hr_disk_n blocks of 512), as mkfs.fat makes it (no partition table), read
 * from a file by the harness; writes change the RAM copy only. Drive "0:", the USB stick, is
 * hr_stick when a test plugs one in (0: none). */
#include "ff.h"
#include "diskio.h"

#ifndef FFDISK_STALL
#define FFDISK_STALL()
#endif

static uint8_t *hr_disk;
static uint32_t hr_disk_n;
static unsigned hr_disk_writes;
static uint8_t *hr_stick;
static uint32_t hr_stick_n;

static uint8_t *hr_drive(BYTE pdrv, uint32_t *n)
{
    *n = pdrv == 1 ? hr_disk_n : pdrv == 0 ? hr_stick_n : 0;
    return pdrv == 1 ? hr_disk : pdrv == 0 ? hr_stick : 0;
}
DSTATUS disk_status(BYTE pdrv) { uint32_t n; return hr_drive(pdrv, &n) ? 0 : pdrv == 0 ? STA_NODISK : STA_NOINIT; }
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }

DRESULT disk_read(BYTE pdrv, BYTE *buf, LBA_t lba, UINT count)
{
    uint32_t n;
    uint8_t *d = hr_drive(pdrv, &n);
    if (!d)
        return RES_NOTRDY;
    if (lba + count > n)
        return RES_PARERR;
    memcpy(buf, d + lba * 512, count * 512);
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buf, LBA_t lba, UINT count)
{
    uint32_t n;
    uint8_t *d = hr_drive(pdrv, &n);
    if (!d)
        return RES_NOTRDY;
    if (lba + count > n)
        return RES_PARERR;
    memcpy(d + lba * 512, buf, count * 512);
    if (pdrv == 1)
        hr_disk_writes++;
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buf)
{
    uint32_t n;
    hr_drive(pdrv, &n);
    switch (cmd) {
    case CTRL_SYNC:         return RES_OK;
    case GET_SECTOR_COUNT:  *(LBA_t *)buf = n; return RES_OK;
    case GET_SECTOR_SIZE:   *(WORD *)buf = 512; return RES_OK;
    case GET_BLOCK_SIZE:    *(DWORD *)buf = 8; return RES_OK;
    }
    return RES_PARERR;
}
