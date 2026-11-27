/* Host test of app/texts.h, the songs' texts in one space (docs/design/2026-11-28-text-space-design.md):
 * blocks of their real size, first fit, freed and trimmed back, no room said by a 0. */
#include <stdio.h>
#include <stdlib.h>
#include "texts.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: texts: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static char mem[1 << 20];

int main(void)
{
    char *a, *b, *c, *d, *e[TEXT_BLOCKS + 1];
    unsigned i, n;
    text_init(mem, sizeof mem);
    CHECK(text_room() == sizeof mem, "empty: room %u", text_room());

    a = text_alloc(1000);
    b = text_alloc(300000);
    c = text_alloc(5000);
    CHECK(a && b && c && a >= mem && c + 5000 <= mem + sizeof mem, "three blocks: %p %p %p", a, b, c);
    CHECK(!(a < b + 300000 && b < a + 1000) && !(b < c + 5000 && c < b + 300000) && !(a < c + 5000 && c < a + 1000),
          "blocks overlap");
    memset(a, 'a', 1000), memset(b, 'b', 300000), memset(c, 'c', 5000);

    /* a block too big for any gap: 0, and nothing changed */
    CHECK(!text_alloc(sizeof mem), "the whole space given while three blocks hold it");
    CHECK(a[999] == 'a' && b[0] == 'b' && c[4999] == 'c', "a refusal touched a block");

    /* trimmed: the rest is room again, the text kept */
    n = text_room();
    text_trim(b, 1000);
    CHECK(b[999] == 'b', "trim lost the text");
    d = text_alloc(250000);                 /* fits only in what the trim gave back */
    CHECK(d && d >= b + 1000 && d + 250000 <= c, "the trimmed room not reused: %p (b %p c %p), room was %u", d, b, c, n);
    text_free(d);

    /* freed: neighbours join, so a block as big as the three fits where they were */
    text_free(a), text_free(b), text_free(c);
    CHECK(text_room() == sizeof mem, "all freed: room %u of %u", text_room(), (unsigned)sizeof mem);
    a = text_alloc(sizeof mem);
    CHECK(a == mem, "the whole space after the frees: %p", a);
    text_free(a);

    /* a hole in the middle is used before the end (first fit), and the end is still there */
    a = text_alloc(100000), b = text_alloc(100000), c = text_alloc(100000);
    text_free(b);
    d = text_alloc(50000);
    CHECK(d == b, "first fit: the hole at %p, given %p", b, d);
    text_free(a), text_free(c), text_free(d);

    /* the table full: 0, said, not a block outside it */
    for (i = 0; i < TEXT_BLOCKS; i++) {
        e[i] = text_alloc(16);
        CHECK(e[i], "block %u of %u refused", i + 1, TEXT_BLOCKS);
    }
    CHECK(!text_alloc(16), "a block past the table's %u", TEXT_BLOCKS);
    for (i = 0; i < TEXT_BLOCKS; i++)
        text_free(e[i]), e[i] = 0;

    /* free(0) and a pointer not its own: nothing */
    text_free(0), text_free(mem + 12345);
    CHECK(text_room() == sizeof mem, "a foreign free changed the space");

    /* blocks are aligned for any text writer (8) */
    a = text_alloc(3), b = text_alloc(5);
    CHECK(!((uintptr_t)a & 7) && !((uintptr_t)b & 7), "unaligned: %p %p", a, b);
    text_free(a), text_free(b);

    /* churn: songs' texts coming and going in any order never lose room (the joins) */
    srand(7);
    for (i = 0; i < 20000; i++) {
        unsigned k = (unsigned)rand() % 8;
        if (e[k] && rand() % 2)
            text_free(e[k]), e[k] = 0;
        else if (!e[k] && (e[k] = text_alloc(1 + (unsigned)rand() % 60000)) && rand() % 3 == 0)
            text_trim(e[k], 1 + (unsigned)rand() % 1000);
    }
    for (i = 0; i < 8; i++)
        text_free(e[i]);
    CHECK(text_room() == sizeof mem, "after the churn: room %u of %u", text_room(), (unsigned)sizeof mem);
    printf("PASS: texts (the songs' texts in one space: first fit, trims, frees joined, the table full, churn)\n");
    return 0;
}
