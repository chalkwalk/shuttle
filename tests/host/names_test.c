/* Host test of the song names (app/names.h): 128 words a side, each 6 letters at most (a
 * value cell), no two in a list starting with the same two letters (so the short form of a name
 * of the lists is that name's alone); the short form: the first two letters of each word. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "names.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: names: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static void is(const char *name, const char *want)
{
    char s[8];
    name_short(name, s);
    CHECK(!strcmp(s, want), "short form of \"%s\" is \"%s\", want \"%s\"", name, s, want);
}

int main(void)
{
    unsigned side, i, j;
    CHECK(NAME_WORDS == 128, "%u words a side", NAME_WORDS);
    for (side = 0; side < 2; side++)
        for (i = 0; i < NAME_WORDS; i++) {
            const char *w = name_words[side][i];
            CHECK(strlen(w) >= 2 && strlen(w) <= 6, "\"%s\": 2 to 6 letters", w);
            for (j = 0; j < i; j++)
                CHECK(tolower(w[0]) != tolower(name_words[side][j][0]) || tolower(w[1]) != tolower(name_words[side][j][1]),
                      "\"%s\" and \"%s\" start alike", w, name_words[side][j]);
        }
    is("Faded Wire", "FaWi");
    is("faded wire", "fawi");               /* (as written: a name from the computer keeps its case) */
    is("Amber", "Am");
    is("A Fox", "AFo");
    is("", "new");
    is("  Late  Moth ", "LaMo");
    puts("PASS: names: 128 + 128 words of 6 letters at most, unique first two letters; the short form");
    return 0;
}
