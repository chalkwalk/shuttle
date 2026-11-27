/* modules/gm/flac.h against the flac tool: a packed font decodes to exactly the samples the
 * tool gives. Usage: flac_test PACKED.FNT DECODED.RAW */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../hako/sdk/flac.h"

static void *load(const char *p, long *n)
{
    FILE *f = fopen(p, "rb");
    void *b;
    if (!f)
        exit(2);
    fseek(f, 0, SEEK_END), *n = ftell(f), rewind(f);
    b = malloc(*n + 8);
    if (fread(b, 1, *n, f) != (size_t)*n)
        exit(2);
    fclose(f);
    return b;
}

int main(int c, char **v)
{
    long nf, nr;
    uint8_t *f = load(v[1], &nf);
    int16_t *r = load(v[2], &nr), *o;
    uint32_t h[5];
    static int32_t work[4096 + 8];
    int n;
    memcpy(h, f, sizeof h);
    o = calloc(h[3] / 2 + 8, 2);
    n = flac_decode(f + 20 + (h[1] - h[3]), h[4], o, h[3] / 2, work, 4096, 0);
    if (n * 2 != (int)nr || memcmp(o, r, nr)) {
        long i = 0;
        while (i < n && i < nr / 2 && o[i] == r[i])
            i++;
        printf("FAIL: flac: %d samples, %ld wanted, first difference at %ld\n", n, nr / 2, i);
        return 1;
    }
    printf("PASS: flac: %d samples exactly as the flac tool decodes them\n", n);
    return 0;
}
