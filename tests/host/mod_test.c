/* Host test of msdk/modload.h's mod_relocate(): a NAME.MOD (linked at its link_base) moved to
 * another base must equal the image the linker made at that base.
 *
 *   mod_test NAME.MOD BASE OUT.img      (tests/host/run.sh compares OUT.img with the link)
 * A file of format 2 (LZ4) is unpacked first, as Shuttle does (msdk/modpack.h). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#define MODLOAD_HOST_TEST
#define REG32(a)        (*(volatile uint32_t *)(uintptr_t)(a))
#include "modload.h"
#include "modpack.h"

int main(int argc, char **argv)
{
    static uint8_t f[1 << 20], packed[1 << 20];
    struct mod_file_header h;
    size_t n;
    FILE *fp;
    if (argc != 4 || !(fp = fopen(argv[1], "rb")))
        return 2;
    n = fread(packed, 1, sizeof packed, fp);
    fclose(fp);
    if (n >= 8 && packed[4] == 2) {
        if (!(n = mod_unpack(packed, (uint32_t)n, f, sizeof f))) {
            fprintf(stderr, "FAIL: %s: not unpacked\n", argv[1]);
            return 1;
        }
    } else
        memcpy(f, packed, n);
    memcpy(&h, f, sizeof h);
    if (n < sizeof h || h.magic != MOD_MAGIC || mod_crc(0, f + sizeof h, h.size + 4 * h.nrelocs) != h.crc) {
        fprintf(stderr, "FAIL: %s: header or CRC\n", argv[1]);
        return 1;
    }
    if (h.nrelocs && mod_relocate(f + sizeof h, h.size, f + sizeof h + h.size, h.nrelocs, h.link_base,
                                  (uint32_t)strtoul(argv[2], 0, 0) + 0x100)) {
        fprintf(stderr, "FAIL: %s: moved by a distance not of 64 KB\n", argv[1]);
        return 1;
    }
    if (!mod_relocate(f + sizeof h, h.size, f + sizeof h + h.size, h.nrelocs, h.link_base,
                      (uint32_t)strtoul(argv[2], 0, 0))) {
        fprintf(stderr, "FAIL: %s: relocation\n", argv[1]);
        return 1;
    }
    fp = fopen(argv[3], "wb");
    fwrite(f + sizeof h, 1, h.size, fp);
    fclose(fp);
    return 0;
}
