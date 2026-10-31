/* Numbers in song files, written and read without the C library's %g and strtof, which take
 * 50 us and 2 us a call on the unit (a song is 3,000 numbers, read and written at each switch).
 * Each gives what the library would; tests/host/cfgnum_test.c holds them to it. Included by 
 * Shuttle (main.c) and by that test alone. SPDX-License-Identifier: MIT */
#ifndef SHUTTLE_CFGNUM_H
#define SHUTTLE_CFGNUM_H

#include <stdint.h>
#include <stdlib.h>

/* " %g" of a fraction, written as the C library writes it but in integers: the library took
 * ~50 us a call on the unit, and a song's 60 fractions were half of BACK's copy at each switch
 * (3 ms, 2026-11-26). The fixed form only, 1e-4 <= |v| < 1e6 (else 0: the library's). A float is
 * m 2^e exactly, m 10^k fits 64 bits for k <= 9, and the sixth digit rounds half to even on that
 * exact value, as the library does. tests/host/cfgnum_test.c holds it to the library. */
static int cfg_frac(char *t, float v)
{
    static const uint32_t p10[10] = { 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000 };
    static const float lo[10] = { 1e-4f, 1e-3f, 1e-2f, 1e-1f, 1, 10, 100, 1000, 10000, 100000 };
    union { float f; uint32_t u; } x;
    float a = v < 0 ? -v : v;
    uint64_t p, q, r, half;
    uint32_t m;
    int e, e10, k, i, n = 0, nd;
    char d[6];
    if (!(a >= 1e-4f && a < 1e6f))
        return 0;
    x.f = a;
    e = (int)(x.u >> 23) - 150, m = (x.u & 0x7FFFFFu) | 0x800000u;   /* a = m 2^e, e < 0 here */
    for (e10 = 5; e10 > -4 && a < lo[e10 + 4]; e10--)
        ;
    for (;;) {                              /* the six digits: a 10^(5 - e10), rounded */
        k = 5 - e10;
        p = (uint64_t)m * p10[k];
        q = p >> -e, r = p & ((1ull << -e) - 1), half = 1ull << (-e - 1);
        if (r > half || (r == half && (q & 1)))
            q++;
        if (q >= 1000000) {                 /* rounded up to the next power of ten */
            if (e10 == 5)
                return 0;                   /* (1e+06: the exponent form) */
            e10++;
        } else if (q < 100000) {
            if (e10 == -4)
                return 0;
            e10--;
        } else
            break;
    }
    for (i = 6; i-- > 0; q /= 10)
        d[i] = (char)('0' + q % 10);
    for (nd = 6; nd > 1 && d[nd - 1] == '0'; nd--)
        ;
    t[n++] = ' ';
    if (v < 0)
        t[n++] = '-';
    if (e10 >= 0) {
        for (i = 0; i <= e10; i++)
            t[n++] = d[i];
        if (nd > e10 + 1)
            for (t[n++] = '.'; i < nd; i++)
                t[n++] = d[i];
    } else {
        t[n++] = '0', t[n++] = '.';
        for (i = -1; i > e10; i--)
            t[n++] = '0';
        for (i = 0; i < nd; i++)
            t[n++] = d[i];
    }
    t[n] = 0;
    return n;
}

/* A number of a song file, as strtof reads it, without the library for what songs hold: a sign,
 * digits, a point, digits (the library took ~2 us a number on the unit, and a song is 3,000 of
 * them: most of its 5 ms parse at each switch, 2026-11-26). Anything else (an exponent, inf, more
 * than 15 digits) goes to strtof. The digits are a whole number exact in a double, divided by an
 * exact power of ten: the double is correctly rounded, the float from it all but always too
 * (tests/host/cfgnum_test.c holds it to strtof on what cfg_val writes). */
static float cfg_num(const char *p, char **end)
{
    static const double p10[16] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15 };
    const char *s = p;
    uint64_t m = 0;
    int nd = 0, frac = 0, neg = 0, any = 0;
    double d;
    while (*s == ' ' || *s == '\t')
        s++;
    if (*s == '-' || *s == '+')
        neg = *s++ == '-';
    for (; *s >= '0' && *s <= '9'; s++, any = 1)
        if (m || *s != '0')
            m = m * 10 + (unsigned)(*s - '0'), nd++;
    if (*s == '.')
        for (s++; *s >= '0' && *s <= '9'; s++, any = 1)
            m = m * 10 + (unsigned)(*s - '0'), nd += m != 0, frac++;
    if (!any || nd > 15 || frac > 15 || *s == 'e' || *s == 'E' || (*s >= 'a' && *s <= 'z') || *s == '.')
        return strtof(p, end);
    if (end)
        *end = (char *)s;
    d = (double)m;
    if (frac)
        d /= p10[frac];
    return neg ? -(float)d : (float)d;
}

#endif
