/* Host test of the modules' DSP (modules/), built with gcc and driven through their
 * descriptors as a host would: polysaw plays A4 at 440 Hz, stays bounded and falls silent
 * after the release; delay echoes an impulse after its time; arp plays held notes at its
 * tempo and lets other messages through. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"

extern const struct mod_desc polysaw_desc, delay_desc, arp_desc, fm2_desc;

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); exit(1); } } while (0)

static unsigned midi_n, midi_on, midi_last_note, midi_first_on_frame, frame;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    midi_n++;
    if ((st & 0xF0) == 0x90 && d2) {
        if (!midi_on++)
            midi_first_on_frame = frame;
        midi_last_note = d1;
    }
}
static uint32_t millis(void) { return 0; }
static void logline(const char *s) { puts(s); }
static struct mod_time timeline = { 1, 0, 1250, 96, 4, 4 };   /* 96 BPM: 1250 frames a tick */
static const struct mod_host host = { MOD_ABI, 48000, millis, logline, midi_out, 0, 0, &timeline };

static void *instance(const struct mod_desc *d)
{
    void *m = calloc(1, d->state_size);
    CHECK(d->magic == MOD_MAGIC && d->abi == MOD_ABI, "%s: header", d->name);
    CHECK(d->create(m, &host), "%s: create", d->name);
    return m;
}

int main(void)
{
    static float l[48000 * 2], r[48000 * 2];
    unsigned i, crossings = 0, n = 48000;
    float peak = 0, tail = 0;
    void *m;

    /* polysaw: one second of A4, then the release */
    m = instance(&polysaw_desc);
    polysaw_desc.set_param(m, 10, 0);       /* spread 0: mono */
    polysaw_desc.note_on(m, 69, 100);
    for (i = 0; i < n; i += MOD_BLOCK)
        polysaw_desc.render(m, l + i, r + i, MOD_BLOCK);
    for (i = n / 2; i < n; i++) {
        CHECK(isfinite(l[i]) && l[i] == r[i], "polysaw: NaN or not mono at %u", i);
        if (fabsf(l[i]) > peak)
            peak = fabsf(l[i]);
        if (l[i - 1] < 0 && l[i] >= 0)
            crossings++;
    }
    CHECK(peak > 0.02f && peak < 1.0f, "polysaw: peak %f", peak);
    {                                       /* spread 100: the first note at the right only */
        void *m2 = instance(&polysaw_desc);
        static float l2[4096], r2[4096];
        polysaw_desc.set_param(m2, 10, 100);
        polysaw_desc.note_on(m2, 69, 100);
        for (i = 0; i < 4096; i += MOD_BLOCK)
            polysaw_desc.render(m2, l2 + i, r2 + i, MOD_BLOCK);
        for (i = 2048; i < 4096; i++)
            CHECK(l2[i] == 0.0f && isfinite(r2[i]), "polysaw spread: %g %g at %u", l2[i], r2[i], i);
    }
    {                                       /* attack 500 ms (no filter sweep): full by then, */
        void *m3 = instance(&polysaw_desc);  /* not much before */
        static float l3[48000], r3[48000];
        float last, at = 0;
        unsigned b;
        polysaw_desc.set_param(m3, 10, 0), polysaw_desc.set_param(m3, 4, 0);   /* spread, env amt */
        polysaw_desc.set_param(m3, 5, 500), polysaw_desc.set_param(m3, 7, 100); /* attack, sustain */
        polysaw_desc.note_on(m3, 69, 100);
        for (i = 0; i < 48000; i += MOD_BLOCK)
            polysaw_desc.render(m3, l3 + i, r3 + i, MOD_BLOCK);
        for (b = 0, last = 0; b < 960; b++)     /* the level of 1 ms at 900 ms: full */
            last = fmaxf(last, fabsf(l3[43200 + b]));
        for (i = 0; i + 960 <= 48000; i += 480) {
            float pk = 0;
            for (b = 0; b < 960; b++)
                pk = fmaxf(pk, fabsf(l3[i + b]));
            if (pk >= 0.98f * last) {
                at = (i + 480) * 1000.0f / 48000;
                break;
            }
        }
        CHECK(at > 400 && at < 550, "polysaw: attack 500 ms, full at %.0f ms", at);
    }
    CHECK(crossings >= 215 && crossings <= 225, "polysaw: %u upward crossings in 0.5 s (want 220)", crossings);
    polysaw_desc.note_off(m, 69);
    for (i = 0; i < n * 2; i += MOD_BLOCK)
        polysaw_desc.render(m, l + i, r + i, MOD_BLOCK);
    for (i = n * 2 - 4800; i < n * 2; i++)
        tail = fmaxf(tail, fabsf(l[i]));
    CHECK(tail < 1e-4f, "polysaw: still sounding 2 s after the release: %g", tail);
    printf("polysaw: peak %.3f, %u crossings in 0.5 s (440 Hz), silent after release\n", peak, crossings);
    free(m);
    {                                       /* voices 1 (ABI 8): a second note takes the first's */
        void *m4 = instance(&polysaw_desc);  /* voice, so its release leaves nothing sounding */
        CHECK(polysaw_desc.voices, "polysaw: no voices()");
        polysaw_desc.voices(m4, 1);
        polysaw_desc.note_on(m4, 69, 100), polysaw_desc.note_on(m4, 81, 100);
        polysaw_desc.note_off(m4, 81);
        for (i = 0; i < n * 2; i += MOD_BLOCK)
            polysaw_desc.render(m4, l + i, r + i, MOD_BLOCK);
        for (tail = 0, i = n * 2 - 4800; i < n * 2; i++)
            tail = fmaxf(tail, fabsf(l[i]));
        CHECK(tail < 1e-4f, "polysaw voices 1: the first note still sounds: %g", tail);
        free(m4);
    }

    /* delay: an impulse comes back after 375 ms (18000 frames) on the left */
    m = instance(&delay_desc);
    memset(l, 0, sizeof l);
    memset(r, 0, sizeof r);
    l[0] = r[0] = 1.0f;
    for (i = 0; i < n; i += MOD_BLOCK)
        delay_desc.process(m, l + i, r + i, MOD_BLOCK);
    {
        unsigned at = 0;
        for (i = 1; i < n; i++)
            if (fabsf(l[i]) > 0.1f || fabsf(r[i]) > 0.1f) {
                at = i;
                break;
            }
        CHECK(at == 18000, "delay: first echo at %u (want 18000)", at);
        printf("delay: first echo at frame %u (375 ms)\n", at);
    }
    for (i = 0; i < delay_desc.nparams && strcmp(delay_desc.params[i].name, "sync"); i++)
        ;
    CHECK(i < delay_desc.nparams && !strcmp(delay_desc.label(i, 5), "1/8"), "delay: sync 5 isn't 1/8");
    delay_desc.set_param(m, i, 5);          /* synced: an eighth at 96 BPM, 12 ticks of 1250 frames */
    memset(l, 0, sizeof l);
    memset(r, 0, sizeof r);
    for (i = 0; i < n; i += MOD_BLOCK)      /* the old echoes away first */
        delay_desc.process(m, l + i, r + i, MOD_BLOCK);
    memset(l, 0, sizeof l);
    memset(r, 0, sizeof r);
    {
        unsigned at = 0;
        delay_desc.set_param(m, 1, 0);      /* no feedback: only the first echo */
        for (i = 0; i < 4 * n; i += MOD_BLOCK) {
            float bl[MOD_BLOCK] = { 0 }, br[MOD_BLOCK] = { 0 };
            if (!i)
                bl[0] = br[0] = 1.0f;
            delay_desc.process(m, bl, br, MOD_BLOCK);
            for (unsigned j = 0; j < MOD_BLOCK && !at; j++)
                if (i + j && (fabsf(bl[j]) > 0.1f || fabsf(br[j]) > 0.1f))
                    at = i + j;
        }
        CHECK(at == 15000, "delay: synced 1/8 at 96 BPM: first echo at %u (want 15000)", at);
    }
    free(m);
    {                                       /* warp: the repeats' pitch moves; none without it */
        double sd[2];
        unsigned wi, wv;
        for (wi = 0; wi < delay_desc.nparams && strcmp(delay_desc.params[wi].name, "warp"); wi++)
            ;
        CHECK(wi < delay_desc.nparams, "delay: no warp");
        for (wv = 0; wv < 2; wv++) {
            void *wm = instance(&delay_desc);
            unsigned b, j, last = 0, cnt = 0;
            double sum = 0, sq = 0;
            float prev = 0;
            delay_desc.set_param(wm, 3, 100), delay_desc.set_param(wm, 1, 60), delay_desc.set_param(wm, wi, wv ? 100 : 0);
            for (b = 0; b < 750 * 3; b++) { /* 3 s of a 440 Hz sine; the last 2 s measured */
                float bl[MOD_BLOCK], br[MOD_BLOCK];
                for (j = 0; j < MOD_BLOCK; j++)
                    bl[j] = br[j] = 0.5f * sinf(6.2831853f * 440.0f * (float)(b * MOD_BLOCK + j) / 48000.0f);
                delay_desc.process(wm, bl, br, MOD_BLOCK);
                for (j = 0; j < MOD_BLOCK; j++) {
                    unsigned at = b * MOD_BLOCK + j;
                    if (b >= 750 && prev < 0 && bl[j] >= 0) {   /* the periods between rising crossings */
                        if (last) {
                            double p = (double)(at - last) - prev / (double)(bl[j] - prev);
                            sum += p, sq += p * p, cnt++;
                        }
                        last = at;
                        prev = bl[j];       /* (the fraction is coarse; enough to see a sway) */
                    }
                    prev = bl[j];
                }
            }
            sd[wv] = cnt > 1 ? sqrt(sq / cnt - (sum / cnt) * (sum / cnt)) : 0;
            free(wm);
        }
        CHECK(sd[0] < 1.0 && sd[1] > 2.0, "delay warp: the period's spread %.2f frames without, %.2f with", sd[0], sd[1]);
        printf("delay warp: the period's spread %.2f frames without, %.2f with\n", sd[0], sd[1]);
    }
    {                                       /* hold: nothing more goes in, the repeats stay as they are */
        void *ha = instance(&delay_desc), *hb = instance(&delay_desc);
        unsigned b, hi = 0;
        double e1 = 0, e2 = 0, e3 = 0, diff = 0;
        uint32_t rng = 1;
        for (hi = 0; hi < delay_desc.nparams && strcmp(delay_desc.params[hi].name, "hold"); hi++)
            ;
        CHECK(hi < delay_desc.nparams, "delay: no hold");
        delay_desc.set_param(ha, 3, 100), delay_desc.set_param(hb, 3, 100);   /* mix 100: the echoes alone */
        for (b = 0; b < 750 * 6; b++) {     /* 6 s: 0.2 s of noise; held at 0.5 s; noise into b from 1 s; off at 4 s */
            float al[MOD_BLOCK], ar[MOD_BLOCK], bl2[MOD_BLOCK], br2[MOD_BLOCK];
            unsigned j;
            if (b == 375)
                delay_desc.set_param(ha, hi, 1), delay_desc.set_param(hb, hi, 1);
            if (b == 3000)
                delay_desc.set_param(ha, hi, 0), delay_desc.set_param(hb, hi, 0);
            for (j = 0; j < MOD_BLOCK; j++) {
                float x;
                rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                x = (float)(int32_t)rng * (0.5f / 2147483648.0f);
                al[j] = ar[j] = b < 150 ? x : 0;
                bl2[j] = br2[j] = b < 150 || (b >= 750 && b < 3000) ? x * 2 : 0;
                if (b < 150)
                    bl2[j] = br2[j] = x;
            }
            delay_desc.process(ha, al, ar, MOD_BLOCK), delay_desc.process(hb, bl2, br2, MOD_BLOCK);
            for (j = 0; j < MOD_BLOCK; j++) {
                if (b >= 750 && b < 3000)
                    diff = fmax(diff, fabs((double)al[j] - bl2[j]));
                if (b >= 750 && b < 1875)    /* (1.5 s each: whole turns of the 0.75 s loop) */
                    e1 += al[j] * al[j];
                if (b >= 1875 && b < 3000)
                    e2 += al[j] * al[j];
                if (b >= 4125 && b < 4500)
                    e3 += al[j] * al[j];
            }
        }
        e1 /= 1125, e2 /= 1125, e3 /= 375;
        CHECK(diff < 1e-6 && e1 > 1e-6 && fabs(10 * log10(e2 / e1)) < 0.1 && 10 * log10(e3 / e2) < -6,
              "delay: hold: the input got in (%g), or it moved %.2f dB in 1.5 s, or let go it fell %.1f dB",
              diff, 10 * log10(e2 / e1), 10 * log10(e3 / e2));
        printf("delay: held, no input gets in and the repeats move %.3f dB in 1.5 s; let go, %.0f dB in 1.5 s\n",
               10 * log10(e2 / e1), 10 * log10(e3 / e2));
        free(ha), free(hb);
    }

    {   /* mode: ping L, ping R, stereo, mono. An impulse on one side, feedback 50, mix 100, time 10 ms
         * (480 frames): the energy of each side at the first three echoes. */
        unsigned mi, md, e, j;
        for (mi = 0; mi < delay_desc.nparams && strcmp(delay_desc.params[mi].name, "mode"); mi++)
            ;
        CHECK(mi < delay_desc.nparams && mi == delay_desc.nparams - 1, "delay: no mode, or not last");
        CHECK(!strcmp(delay_desc.label(mi, 0), "ping L") && !strcmp(delay_desc.label(mi, 1), "ping R")
              && !strcmp(delay_desc.label(mi, 2), "stereo") && !strcmp(delay_desc.label(mi, 3), "mono"),
              "delay: mode labels");
        for (md = 0; md < 4; md++) {
            for (unsigned side = 0; side < 2; side++) {     /* the impulse on the left, then the right */
                void *dm = instance(&delay_desc);
                static float ml[4800], mr[4800];
                float el[3] = { 0 }, er[3] = { 0 };
                delay_desc.set_param(dm, 0, 10), delay_desc.set_param(dm, 1, 50), delay_desc.set_param(dm, 3, 100);
                delay_desc.set_param(dm, mi, (float)md);
                memset(ml, 0, sizeof ml), memset(mr, 0, sizeof mr);
                (side ? mr : ml)[0] = 1.0f;
                for (i = 0; i < 4800; i += MOD_BLOCK)
                    delay_desc.process(dm, ml + i, mr + i, MOD_BLOCK);
                for (e = 0; e < 3; e++)
                    for (j = 480 * (e + 1) - 4; j < 480 * (e + 1) + 4; j++)
                        el[e] += fabsf(ml[j]), er[e] += fabsf(mr[j]);
                printf("delay mode %s, impulse %s: echoes L %.3f %.3f %.3f  R %.3f %.3f %.3f\n",
                       delay_desc.label(mi, (float)md), side ? "right" : "left",
                       el[0], el[1], el[2], er[0], er[1], er[2]);
                if (md == 0)                /* ping L: from either side the first is left, then right */
                    CHECK(el[0] > 0.1f && er[0] < 1e-6f && el[1] < 1e-6f && er[1] > 0.05f && el[2] > 0.02f,
                          "delay ping L (impulse %u)", side);
                if (md == 1)
                    CHECK(er[0] > 0.1f && el[0] < 1e-6f && er[1] < 1e-6f && el[1] > 0.05f && er[2] > 0.02f,
                          "delay ping R (impulse %u)", side);
                if (md == 2)                /* stereo: each side its own */
                    for (e = 0; e < 3; e++)
                        CHECK((side ? er : el)[e] > 0.02f && (side ? el : er)[e] < 1e-6f,
                              "delay stereo (impulse %u, echo %u)", side, e);
                if (md == 3)
                    for (e = 0; e < 3; e++)
                        CHECK(el[e] > 0.02f && fabsf(el[e] - er[e]) < 1e-6f, "delay mono (echo %u)", e);
                free(dm);
            }
        }
        {   /* mode stepped while noise echoes, hold on in stereo: finite, under 2; held, it keeps */
            void *dm = instance(&delay_desc);
            unsigned b, hi;
            uint32_t rng = 7;
            double e1 = 0, e2 = 0;
            float pk = 0;
            for (hi = 0; strcmp(delay_desc.params[hi].name, "hold"); hi++)
                ;
            delay_desc.set_param(dm, 1, 90), delay_desc.set_param(dm, 3, 100);
            for (b = 0; b < 750 * 4; b++) {
                float bl[MOD_BLOCK], br[MOD_BLOCK];
                for (j = 0; j < MOD_BLOCK; j++) {
                    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                    bl[j] = (float)(int32_t)rng * (0.5f / 2147483648.0f) * (b < 750);
                    br[j] = -bl[j];
                }
                if (b % 50 == 0 && b < 1500)
                    delay_desc.set_param(dm, mi, (float)((b / 50) % 4));
                if (b == 1500)
                    delay_desc.set_param(dm, mi, 2), delay_desc.set_param(dm, hi, 1);
                delay_desc.process(dm, bl, br, MOD_BLOCK);
                for (j = 0; j < MOD_BLOCK; j++) {
                    CHECK(isfinite(bl[j]) && isfinite(br[j]), "delay mode switch: not finite");
                    pk = fmaxf(pk, fmaxf(fabsf(bl[j]), fabsf(br[j])));
                    if (b >= 1875 && b < 2437)
                        e1 += bl[j] * bl[j] + br[j] * br[j];
                    if (b >= 2437 && b < 3000)
                        e2 += bl[j] * bl[j] + br[j] * br[j];
                }
            }
            CHECK(pk < 2 && e1 > 1e-3 && fabs(10 * log10(e2 / e1)) < 0.2,
                  "delay mode switch: peak %g; held in stereo it moved %.2f dB", pk, 10 * log10(e2 / e1));
            printf("delay mode: stepped while echoing, peak %.2f; held in stereo, %.3f dB in 0.75 s\n",
                   pk, 10 * log10(e2 / e1));
            free(dm);
        }
    }

    /* arp: hold C E G, up, at the host's 96 BPM, 4 per beat: a note every 7500 frames */
    m = instance(&arp_desc);
    arp_desc.midi_in(m, 0xB0, 1, 64);       /* a CC passes through */
    CHECK(midi_n == 1, "arp: CC not passed through");
    arp_desc.midi_in(m, 0x90, 60, 100);
    arp_desc.midi_in(m, 0x90, 64, 100);
    arp_desc.midi_in(m, 0x90, 67, 100);
    timeline.running = 0;                   /* stopped: on its own, at the host's tempo */
    for (frame = 0; frame < n; frame += MOD_BLOCK)
        arp_desc.tick(m, MOD_BLOCK);
    CHECK(midi_on == 7, "arp: %u notes in 1 s (want 7)", midi_on);
    {                                       /* playing: on the grid, a note each 6 ticks from */
        unsigned ons = midi_on, first = 0, t;   /* the song position's (6 at 4 a beat) */
        timeline.running = 1;
        for (t = 1; t <= 48; t++) {         /* two beats, from tick 1 */
            arp_desc.tick(m, 1250);
            frame += 1250;
            timeline.pos = t;
            arp_desc.clock(m, MOD_CLK_TICK, 1250);
            if (midi_on > ons && !first)
                first = t;
        }
        CHECK(midi_on - ons == 8 && first == 6, "arp on the timeline: %u notes, the first at tick %u (want 8, 6)",
              midi_on - ons, first);
        timeline.pos = 0;
    }
    {                                       /* 1/1: a note in four beats, on the grid and off it */
        unsigned ons = midi_on, t, i;
        for (i = 0; arp_desc.params[i].name[0] != 's'; i++)
            ;
        arp_desc.set_param(m, i, -1);
        for (t = 1; t <= 24 * 8; t++) {
            arp_desc.tick(m, 1250);
            timeline.pos = t;
            arp_desc.clock(m, MOD_CLK_TICK, 1250);
        }
        CHECK(midi_on - ons == 2, "arp at 1/1 on the timeline: %u notes in 8 beats (want 2)", midi_on - ons);
        timeline.pos = 0, timeline.running = 0, ons = midi_on;
        arp_desc.clock(m, MOD_CLK_STOP, 0);
        for (t = 0; t < 24 * 8; t++)
            arp_desc.tick(m, 1250);
        CHECK(midi_on - ons == 2, "arp at 1/1 on its own: %u notes in 8 beats (want 2)", midi_on - ons);
        CHECK(!strcmp(arp_desc.label(i, -1), "1/1") && !arp_desc.label(i, 4), "arp: rate words");
    }
    arp_desc.midi_in(m, 0x80, 60, 0);
    arp_desc.midi_in(m, 0x80, 64, 0);
    arp_desc.midi_in(m, 0x80, 67, 0);
    printf("arp: %u notes in 1 s at 96 BPM, last %u\n", midi_on, midi_last_note);
    free(m);

    /* fm2 (C++): index 0 is a pure sine at the note; with FM, still bounded; silent after
     * the release */
    m = instance(&fm2_desc);
    fm2_desc.set_param(m, 1, 0.0f);         /* 2>1: none */
    fm2_desc.set_param(m, 13, 0.0f);        /* spread: none, both sides alike */
    fm2_desc.note_on(m, 69, 127);
    for (i = 0; i < n; i += MOD_BLOCK)
        fm2_desc.render(m, l + i, r + i, MOD_BLOCK);
    for (crossings = 0, peak = 0, i = 1; i < n / 2; i++) {
        if (l[i - 1] < 0 && l[i] >= 0)
            crossings++;
        peak = fmaxf(peak, fabsf(l[i]));
    }
    CHECK(crossings >= 218 && crossings <= 222, "fm2: %u upward crossings in 0.5 s (want 220)", crossings);
    fm2_desc.set_param(m, 1, 100.0f);       /* 2>1 full */
    fm2_desc.set_param(m, 0, 100.0f);       /* and full feedback on both */
    fm2_desc.set_param(m, 3, -100.0f);
    fm2_desc.note_on(m, 76, 127);
    for (i = 0; i < n; i += MOD_BLOCK)
        fm2_desc.render(m, l + i, r + i, MOD_BLOCK);
    for (i = 0; i < n; i++)
        CHECK(isfinite(l[i]) && fabsf(l[i]) < 1.0f && l[i] == r[i], "fm2: %g at %u", l[i], i);
    fm2_desc.note_off(m, 69);
    fm2_desc.note_off(m, 76);
    for (i = 0; i < n * 2; i += MOD_BLOCK)
        fm2_desc.render(m, l + i, r + i, MOD_BLOCK);
    for (tail = 0, i = n * 2 - 4800; i < n * 2; i++)
        tail = fmaxf(tail, fabsf(l[i]));
    CHECK(tail < 1e-4f, "fm2: still sounding 2 s after the release: %g", tail);
    printf("fm2: %u crossings in 0.5 s (440 Hz), peak %.3f, bounded with FM, silent after release\n",
           crossings, peak);
    free(m);
    puts("PASS: modules (polysaw, its voice limit, delay, its tempo sync, arp, fm2) on the host");
    return 0;
}
