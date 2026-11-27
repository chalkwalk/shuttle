/* Shuttle's song numbers (app/cfgnum.h) against the C library: cfg_frac writes what " %g"
 * does, and cfg_num reads what strtof does, for every float tried. Every 61st float in the fixed
 * form's range by default (about 18 million, both signs), every one with "all".
 *   cfgnum_test [all] */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "cfgnum.h"

static int fail(const char *what, float v, const char *a, const char *b)
{
    unsigned u;
    memcpy(&u, &v, 4);
    printf("FAIL: cfgnum: %s of %.9g (0x%08x): \"%s\", the library \"%s\"\n", what, v, u, a, b);
    return 1;
}

static int one(float v)
{
    char a[24], b[24], *qa, *qb;
    float x, y;
    int n = cfg_frac(a, v);
    snprintf(b, sizeof b, " %g", v);
    if (n && (strcmp(a, b) || n != (int)strlen(b)))
        return fail("write", v, a, b);
    x = cfg_num(b, &qa), y = strtof(b, &qb);
    if (memcmp(&x, &y, 4) || qa != qb) {
        char c[24];
        snprintf(c, sizeof c, "%.9g", x);
        return fail("read", v, c, b);
    }
    return 0;
}

int main(int argc, char **argv)
{
    static const char *const s[] = { "0", "-0", "7", "-12", "0.5", "1.", ".25", "-0.0001", "123456789012345",
                                     "1e3", "2.5e-3", "inf", "nan", "x", "", " 42", "0000.000100", "999999.5" };
    unsigned stride = argc > 1 && !strcmp(argv[1], "all") ? 1 : 61, u, lo, hi, k;
    unsigned long tried = 0;
    union { float f; unsigned u; } c;
    for (k = 0; k < sizeof s / sizeof *s; k++) {    /* the odd ones: what strtof makes of them */
        char *qa, *qb;
        float x = cfg_num(s[k], &qa), y = strtof(s[k], &qb);
        if ((memcmp(&x, &y, 4) && !(isnan(x) && isnan(y))) || qa != qb)
            return printf("FAIL: cfgnum: read \"%s\": %g (%td), strtof %g (%td)\n", s[k], x, qa - s[k], y, qb - s[k]), 1;
    }
    c.f = 1e-4f, lo = c.u - 2;
    c.f = 1e6f, hi = c.u + 2;
    for (u = lo; u <= hi; u += stride, tried += 2) {
        c.u = u;
        if (one(c.f) || one(-c.f))
            return 1;
    }
    for (k = 0; k < 2000; k++) {                    /* (whole numbers and outside the range: the library's) */
        c.u = k * 2147483u;
        if (!isnan(c.f) && !isinf(c.f) && one(c.f))
            return 1;
    }
    printf("PASS: cfgnum: %%g written and strtof read as the library does, %lu floats from 1e-4 to 1e6\n", tried);
    return 0;
}
