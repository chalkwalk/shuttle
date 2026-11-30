/* What modbench plays, the same on the unit (main.c, timed) and on the computer (host.c,
 * counted for tools/estimate.py): an engine a chord of four struck every STRIKE blocks and
 * let go halfway, an effect a saw at 110 Hz and noise. BLOCKS blocks a run. */
#define BLOCKS          768                 /* a second of audio */
#ifndef STRIKE                              /* (MODBENCH_FLAGS=-DSTRIKE=768: a chord a second) */
#define STRIKE          96                  /* blocks between chords */
#endif

#ifndef WL_CHORD                            /* another chord: MODBENCH_FLAGS=-DWL_CHORD=36,38,40,41 */
#define WL_CHORD 48, 55, 60, 64             /* (tools/sweep.py; drums: C D E F, the user's set) */
#endif

static uint32_t wl_noise = 1;

static void wl_input(unsigned b, float *l, float *r)    /* an effect's input, before the call */
{
    unsigned i;
    for (i = 0; i < MOD_BLOCK; i++) {
        float ph = (float)((b * MOD_BLOCK + i) % 436) / 436.0f;
        wl_noise = wl_noise * 1664525u + 1013904223u;
        l[i] = 0.25f * (2.0f * ph - 1.0f) + 0.05f * ((int32_t)wl_noise * (1.0f / 2147483648.0f));
        r[i] = l[i] * 0.9f;
    }
}

static void wl_play(const struct mod_desc *d, void *mem, unsigned b, float *l, float *r)   /* the call */
{
    static const unsigned chord[4] = { WL_CHORD };
    unsigned n;
    if (d->kind == MOD_ENGINE) {
        if (b % STRIKE == 0)
            for (n = 0; n < 4; n++) {
                if (b)
                    d->note_off(mem, chord[n]);
                d->note_on(mem, chord[n], 100);
            }
        else if (b % STRIKE == STRIKE / 2)
            for (n = 0; n < 4; n++)
                d->note_off(mem, chord[n]);
        d->render(mem, l, r, MOD_BLOCK);
    } else
        d->process(mem, l, r, MOD_BLOCK);
}
