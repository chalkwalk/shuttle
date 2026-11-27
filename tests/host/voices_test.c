/* Host test of Shuttle's voice allocation (app/voices.h). */
#include <stdio.h>
#include <stdlib.h>
#include "voices.h"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: voices: " __VA_ARGS__); puts(""); exit(1); } } while (0)

int main(void)
{
    struct voices v;
    int ended;
    unsigned a, b, c, d, e, k;
    voices_reset(&v, 4);
    a = voices_on(&v, 60, &ended); CHECK(ended < 0, "a");
    b = voices_on(&v, 64, &ended); CHECK(ended < 0 && b != a, "b");
    c = voices_on(&v, 67, &ended); CHECK(ended < 0 && c != a && c != b, "c");
    d = voices_on(&v, 71, &ended); CHECK(ended < 0 && d != a && d != b && d != c, "d");
    e = voices_on(&v, 72, &ended);          /* all held: the oldest (60) is stolen */
    CHECK(e == a && ended == 60, "steal: voice %u ended %d", e, ended);
    CHECK(voices_off(&v, 60) < 0, "the stolen note's off finds no voice");
    CHECK(voices_off(&v, 64) == (int)b, "off 64");
    k = voices_on(&v, 74, &ended);          /* a free voice beats the oldest held */
    CHECK(k == b && ended < 0, "free first: voice %u ended %d", k, ended);
    k = voices_on(&v, 74, &ended);          /* the same note again: the same voice */
    CHECK(k == b && ended < 0, "same note: voice %u", k);
    voices_off(&v, 67);
    voices_off(&v, 71);                     /* c freed before d: c is the longest free */
    k = voices_on(&v, 50, &ended);
    CHECK(k == c && ended < 0, "longest free: voice %u (want %u)", k, c);
    voices_reset(&v, 1);                    /* one voice: each note takes it over */
    voices_on(&v, 60, &ended);
    k = voices_on(&v, 62, &ended);
    CHECK(k == 0 && ended == 60, "one voice");
    puts("PASS: voices: steal the oldest, free first, the same note keeps its voice");
    return 0;
}
