/* Notes onto a mono engine's instances (Shuttle's voices): a note held again keeps its
 * voice, a new one takes a free voice (the longest free), else the oldest note's voice,
 * which is stolen (its note ends first). Plain C, host-tested (tests/host/voices_test.c). */
#include <stdint.h>

#define VOICES_MAX      8

struct voices {
    unsigned n;                             /* instances in use, 1..VOICES_MAX */
    uint8_t note[VOICES_MAX], gate[VOICES_MAX];
    uint32_t age[VOICES_MAX], clock;        /* when each was last given a note */
};

static void voices_reset(struct voices *v, unsigned n)
{
    unsigned i;
    v->n = n;
    for (i = 0; i < VOICES_MAX; i++)
        v->gate[i] = 0, v->age[i] = 0;
}

/* The voice for a new note; *ended is the note it was still playing (to end first), or -1. */
static unsigned voices_on(struct voices *v, unsigned note, int *ended)
{
    unsigned i, k = 0;
    *ended = -1;
    for (i = 0; i < v->n; i++)
        if (v->gate[i] && v->note[i] == note)
            break;
    if (i < v->n)
        k = i;
    else
        for (i = 1; i < v->n; i++) {        /* free beats held; then the older */
            if (v->gate[i] != v->gate[k] ? !v->gate[i] : v->age[i] < v->age[k])
                k = i;
        }
    if (v->gate[k] && v->note[k] != note)
        *ended = v->note[k];
    v->note[k] = note;
    v->gate[k] = 1;
    v->age[k] = ++v->clock;
    return k;
}

/* The voice playing a note that ends, or -1. */
static int voices_off(struct voices *v, unsigned note)
{
    unsigned i;
    for (i = 0; i < v->n; i++)
        if (v->gate[i] && v->note[i] == note) {
            v->gate[i] = 0;
            return i;
        }
    return -1;
}
