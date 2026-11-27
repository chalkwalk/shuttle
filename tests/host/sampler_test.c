/* modules/sampler on a fake host: slices of a source played on keys (start and end exact, speed,
 * reverse, choke, gate, loop), chromatic from a root, a source's tune and tempo (beats, follow),
 * edges faded, a source gone stops its voices, the table saved and loaded, a source arriving
 * becomes a slice of its own, the chosen slice's values reported. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../modules/sampler/sampler.c"

static unsigned fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: sampler: " __VA_ARGS__); printf("\n"); } } while (0)

#define SRC_FRAMES  48000                   /* a second, in chunks of 1000 frames */
#define PER         1000
static int16_t audio[3][SRC_FRAMES];        /* sources 0 and 1 never cross zero; 2 a 100 Hz sine */
static const int16_t *chunks[3][SRC_FRAMES / PER];
static int have[MOD_SOURCES];               /* sources the fake host serves */
static float reported[NP];
static unsigned nreported;
static struct mod_time tm;

static int fake_sample(void *ctx, unsigned src, struct mod_sample *o)
{
    (void)ctx;
    if (src >= 3 || !have[src])
        return 0;
    o->frames = SRC_FRAMES, o->ch = 1, o->per = PER, o->first = 0, o->scale = 1.0f, o->chunk = chunks[src];
    return 1;
}
static void fake_param_out(void *ctx, unsigned p, float v)
{
    (void)ctx;
    if (p < NP)
        reported[p] = v, nreported++;
}
static unsigned shown_n, shown_src;
static uint32_t shown_at, shown_a, shown_b;
static void fake_show(void *ctx, unsigned src, uint32_t at, uint32_t a, uint32_t b)
{
    (void)ctx;
    shown_n++, shown_src = src, shown_at = at, shown_a = a, shown_b = b;
}
static struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0, fake_param_out, &tm, 1, 0, fake_sample, fake_show };
static struct state s;
static float L[4 * MOD_RATE], R[4 * MOD_RATE];

static float src_at(unsigned src, uint32_t f) { return audio[src][f] / 32767.0f; }

static void fresh(void)
{
    memset(&s, 0, sizeof s);
    have[0] = have[1] = have[2] = 1;
    module_desc.create(&s, &host);
}
/* the table: count slices from sl, sources at their defaults but for tune0 on source 0 */
static void table(const struct mod_slice *sl, unsigned count, int tune0, unsigned mode)
{
    static struct mod_source src[MOD_SOURCES];
    static uint8_t buf[MOD_STATE_MAX];
    unsigned n;
    memset(src, 0, sizeof src);
    src[0].tune = (int16_t)tune0;
    n = slices_pack(src, sl, count, mode, buf, sizeof buf);
    module_desc.load(&s, buf, n);
}
static struct mod_slice slice(uint32_t a, uint32_t b, unsigned src)
{
    struct mod_slice q;
    memset(&q, 0, sizeof q);
    q.start = a, q.end = b, q.src = (uint8_t)src, q.attack = 0, q.decay = 255, q.level = 255, q.speed = 4096, q.root = 60;
    return q;
}
static void run(unsigned frames)
{
    unsigned i;
    for (i = 0; i < frames; i += MOD_BLOCK)
        module_desc.render(&s, L + i, R + i, MOD_BLOCK);
}
/* frames with sound, from the start of L */
static unsigned sounding(unsigned frames)
{
    unsigned i, last = 0;
    for (i = 0; i < frames; i++)
        if (fabsf(L[i]) > 1e-5f)
            last = i + 1;
    return last;
}

int main(void)
{
    unsigned i, k;
    for (i = 0; i < SRC_FRAMES; i++) {       /* never zero, so silence is silence */
        audio[0][i] = (int16_t)(2000 + (i * 13) % 20000);
        audio[1][i] = (int16_t)(-3000 - (i * 7) % 9000);
        audio[2][i] = (int16_t)lrintf(12000 * sinf(6.2831853f * 100 * (i + 0.5f) / MOD_RATE));
    }
    for (i = 0; i < SRC_FRAMES / PER; i++)
        chunks[0][i] = audio[0] + i * PER, chunks[1][i] = audio[1] + i * PER, chunks[2][i] = audio[2] + i * PER;

    {   /* a slice of frames 1000-5000 at speed 1: those 4000 frames, then silence */
        struct mod_slice q = slice(1000, 5000, 0);
        unsigned bad = 0;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(8000);
        k = sounding(8000);
        CHECK(k >= 3990 && k <= 4010, "speed 1: %u frames sound, not 4000", k);
        for (i = 200; i < 3800; i += 7)
            if (fabsf(L[i] - src_at(0, 1000 + i)) > 1e-4f || L[i] != R[i])
                bad++;
        CHECK(!bad, "speed 1: %u frames not the source's", bad);
        CHECK(fabsf(L[0]) < 0.01f * fabsf(src_at(0, 1000)) + 1e-4f && fabsf(L[k - 1]) < 0.02f,
              "the edges not faded: %g, %g", L[0], L[k - 1]);
    }
    {   /* speed 2: half as long; reverse: from the end */
        struct mod_slice q = slice(1000, 5000, 0);
        q.speed = 8192;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(8000);
        k = sounding(8000);
        CHECK(k >= 1990 && k <= 2010, "speed 2: %u frames sound, not 2000", k);
        CHECK(fabsf(L[500] - src_at(0, 2000)) < 1e-3f, "speed 2: frame 500 is not the source's 1000th");
        q.speed = 4096, q.flags = SLICE_REV;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(8000);
        CHECK(fabsf(L[300] - src_at(0, 4999 - 300)) < 1e-3f && sounding(8000) <= 4010, "reverse: not end to start");
    }
    {   /* choke: two slices in group 1, the second stops the first */
        struct mod_slice q[2] = { slice(0, 40000, 0), slice(0, 40000, 1) };
        q[0].flags = q[1].flags = 1u << 3;
        fresh(), table(q, 2, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(1000);
        module_desc.note_on(&s, SLICE_BASE + 1, 127);
        run(1000);                          /* (L from 0 again: the second's block) */
        CHECK(fabsf(L[500] - src_at(1, 500)) < 1e-3f, "choke: the first still sounds with the second (%g)", L[500]);
        q[0].flags = q[1].flags = 0;        /* no group: both */
        fresh(), table(q, 2, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(1000);
        module_desc.note_on(&s, SLICE_BASE + 1, 127);
        run(1000);
        CHECK(fabsf(L[500] - src_at(0, 1024 + 500) - src_at(1, 500)) < 1e-3f, "no choke: not both (%g)", L[500]);  /* (run: whole blocks, 1024) */
    }
    {   /* gate: stops at its note-off; without, plays on */
        struct mod_slice q = slice(0, 40000, 0);
        q.flags = SLICE_GATE;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(1000);
        module_desc.note_off(&s, SLICE_BASE);
        run(1000);
        CHECK(sounding(1000) < 200, "gate: still sounding after its note-off (%u)", sounding(1000));
        q.flags = 0;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(1000);
        module_desc.note_off(&s, SLICE_BASE);
        run(1000);
        CHECK(sounding(1000) == 1000, "one-shot: stopped at its note-off");
    }
    {   /* loop: round again while held */
        struct mod_slice q = slice(1000, 2000, 0);
        q.flags = SLICE_LOOP;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(4000);
        CHECK(sounding(4000) == 4000, "loop: stopped (%u)", sounding(4000));
    }
    {   /* chromatic: root 60, note 72 an octave up; fine +100 a semitone */
        struct mod_slice q = slice(1000, 5000, 0);
        fresh(), table(&q, 1, 0, 1);
        module_desc.note_on(&s, 72, 127);
        run(8000);
        k = sounding(8000);
        CHECK(k >= 1990 && k <= 2010, "chromatic: note 72 on root 60 sounds %u frames, not 2000", k);
        q.fine = 100;
        fresh(), table(&q, 1, 0, 1);
        module_desc.note_on(&s, 60, 127);
        run(8000);
        k = sounding(8000);
        CHECK(fabsf(k - 4000 / 1.0594631f) < 12, "fine +100: %u frames, not %.0f", k, 4000 / 1.0594631f);
    }
    {   /* a source's tune: -500 cents, every slice of it 5 semitones down */
        struct mod_slice q = slice(1000, 5000, 0);
        fresh(), table(&q, 1, -500, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(12000);
        k = sounding(12000);
        CHECK(fabsf(k - 4000 * 1.3348399f) < 15, "tune -500: %u frames, not %.0f", k, 4000 * 1.3348399f);
    }
    {   /* beats 2 on a 1-second source: 120 BPM; following the song at 90: 0.75 */
        struct mod_slice q = slice(1000, 5000, 0);
        fresh(), table(&q, 1, 0, 0);
        module_desc.set_param(&s, P_SLICE, 0);
        module_desc.set_param(&s, P_BEATS, 2);
        CHECK(s.src[0].tempo == 1200, "beats 2 on a second: tempo %u, not 1200", s.src[0].tempo);
        module_desc.set_param(&s, P_FOLLOW, 1);
        tm.bpm = 90;
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(8000);
        k = sounding(8000);
        CHECK(fabsf(k - 4000 / 0.75f) < 15, "follow at 90: %u frames, not %.0f", k, 4000 / 0.75f);
        tm.bpm = 0;
    }
    {   /* a source gone: its voices stop; sample() refusing: silence, no crash */
        struct mod_slice q = slice(0, 40000, 0);
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(1000);
        have[0] = 0;
        module_desc.source(&s, 0);
        run(1000);
        CHECK(sounding(1000) < 100, "a source gone: still sounding (%u)", sounding(1000));
        module_desc.note_on(&s, SLICE_BASE, 127);
        run(1000);
        CHECK(sounding(1000) == 0, "no source: sounds");
        have[0] = 1;
    }
    {   /* save and load: the same table */
        struct mod_slice q[3] = { slice(1, 2, 0), slice(3, 99, 1), slice(500, 40000, 0) };
        static uint8_t a[MOD_STATE_MAX], b[MOD_STATE_MAX];
        unsigned na, nb;
        q[1].flags = SLICE_REV | 2u << 3, q[2].fine = -40, q[2].speed = 3000;
        fresh(), table(q, 3, 250, 1);
        na = module_desc.save(&s, a, sizeof a);
        fresh(), module_desc.load(&s, a, na);
        nb = module_desc.save(&s, b, sizeof b);
        CHECK(na && na == nb && !memcmp(a, b, na), "save, load, save: %u then %u bytes, or different", na, nb);
        CHECK(s.nslices == 3 && s.mode == 1 && s.src[0].tune == 250, "load: %u slices, mode %u", s.nslices, s.mode);
    }
    {   /* the table loaded under a sounding voice (the SOURCE page's tune, tempo, follow): its slice
         * the same, it plays on at the new tune; its slice changed, it fades out, not cut */
        struct mod_slice q = slice(0, 20000, 0), q2 = slice(0, 9000, 0);
        unsigned j, on = 0;
        fresh(), table(&q, 1, 0, 0);
        module_desc.note_on(&s, 48, 127), run(512);
        table(&q, 1, -500, 0);
        for (j = 0; j < NV; j++)
            on += s.v[j].on == 1;
        run(512);
        CHECK(on == 1 && fabsf(L[256]) > 1e-4f, "load, same slice: the voice cut (%u playing)", on);
        table(&q2, 1, -500, 0);
        for (j = 0, on = 0; j < NV; j++)
            on += s.v[j].on == 2;
        CHECK(on == 1, "load, the slice changed: the voice not faded (%u fading)", on);
    }
    {   /* a source arriving with no slice of it: the first free slice is all of it */
        fresh();
        module_desc.source(&s, 1);
        CHECK(s.nslices == 1 && s.sl[0].src == 1 && s.sl[0].start == 0 && s.sl[0].end == SRC_FRAMES,
              "a new source: no slice of its own (%u slices)", s.nslices);
        module_desc.source(&s, 1);
        CHECK(s.nslices == 1, "the same source again: another slice");
        module_desc.source(&s, 0);
        CHECK(s.nslices == 2 && s.sl[1].src == 0, "a second source: not on the next key");
    }
    {   /* the chosen slice's values reported when the slice knob moves; a note doesn't move it (the
         * host turns it for its own keys: an arp's notes left the knobs jumping, the user 2026-11-23) */
        struct mod_slice q[2] = { slice(0, 24000, 0), slice(0, 48000, 1) };
        q[1].level = 128, q[1].speed = 8192;
        fresh(), table(q, 2, 0, 0);
        nreported = 0;
        module_desc.note_on(&s, SLICE_BASE + 1, 127);
        CHECK(nreported == 0 && s.sel == 0, "a note moved the knobs (%u reported, slice %u)", nreported, s.sel);
        module_desc.set_param(&s, P_SLICE, 1);
        CHECK(nreported >= 4 && reported[P_SLICE] == 1 && fabsf(reported[P_LEVEL] - 50.2f) < 0.5f
              && fabsf(reported[P_SPEED] - 2.0f) < 1e-3f && fabsf(reported[P_END] - 100.0f) < 1e-3f,
              "the slice knob: the slice's values not reported (%u; slice %g level %g speed %g end %g)", nreported,
              reported[P_SLICE], reported[P_LEVEL], reported[P_SPEED], reported[P_END]);
        module_desc.set_param(&s, P_LEVEL, 100);
        CHECK(s.sl[1].level == 255 && s.sl[0].level == 255, "level: not the chosen slice's");
    }
    {   /* the chop: keys 60, 62, 64 at about 10000, 20000, 30000 of source 0 (no zero crossing: at
         * the playhead, a block's accuracy); then OK at 40000: three slices back to back */
        struct mod_slice q = slice(0, 100, 1);  /* an old slice on key 48, kept */
        unsigned n0;
        fresh(), table(&q, 1, 0, 0);
        module_desc.chop(&s, MOD_CHOP_START, 0, 0);
        CHECK(module_desc.pos(&s, 0) == 0, "chop: playhead %d at the start", module_desc.pos(&s, 0));
        run(9984), module_desc.chop(&s, MOD_CHOP_CUT, 0, 60);
        module_desc.note_on(&s, 70, 127);   /* (a note meanwhile: nothing but the source) */
        run(9984), module_desc.chop(&s, MOD_CHOP_CUT, 0, 62);
        CHECK(fabsf(L[100] - src_at(0, 9984 + 100)) < 1e-3f, "chop: not hearing the source (%g)", L[100]);
        run(9984), module_desc.chop(&s, MOD_CHOP_CUT, 0, 64);
        run(9984);
        CHECK(module_desc.pos(&s, 1) == 3 && module_desc.pos(&s, 0) == 4 * 9984, "chop: %d cuts, playhead %d",
              module_desc.pos(&s, 1), module_desc.pos(&s, 0));
        s.sel = 12, nreported = 0, shown_n = 0, reported[P_START] = -1;   /* (key 60's slice on the knobs) */
        module_desc.chop(&s, MOD_CHOP_END, 0, 0);
        n0 = s.nslices;
        CHECK(nreported && fabsf(reported[P_START] - 9984 * 100.0f / SRC_FRAMES) < 0.01f && shown_n && shown_a == 9984,
              "chop: END did not report the slice on the knobs (%u, start %g; shown %u at %u)", nreported, reported[P_START],
              shown_n, (unsigned)shown_a);
        CHECK(module_desc.pos(&s, 0) == -1, "chop: still playing after END");
        CHECK(s.sl[12].start == 9984 && s.sl[12].end == 2 * 9984 && s.sl[14].start == 2 * 9984 && s.sl[14].end == 3 * 9984
              && s.sl[16].start == 3 * 9984 && s.sl[16].end == 4 * 9984 && s.sl[12].src == 0 && s.sl[12].root == 60,
              "chop: slices %u-%u, %u-%u, %u-%u", (unsigned)s.sl[12].start, (unsigned)s.sl[12].end, (unsigned)s.sl[14].start,
              (unsigned)s.sl[14].end, (unsigned)s.sl[16].start, (unsigned)s.sl[16].end);
        CHECK(s.sl[0].src == 1 && s.sl[0].end == 100 && n0 == 17, "chop: the old slice changed, or %u slices", n0);
        CHECK(SLICE_CHOKE(s.sl[12].flags) && SLICE_CHOKE(s.sl[12].flags) == SLICE_CHOKE(s.sl[14].flags)
              && SLICE_CHOKE(s.sl[14].flags) == SLICE_CHOKE(s.sl[16].flags), "chop: its slices not in one choke group");
    }
    {   /* keys 60, 62, 60: 62 owns the 2nd cut to the 3rd, 60 the 3rd to the end; the 1st-2nd nobody's */
        fresh();
        module_desc.chop(&s, MOD_CHOP_START, 0, 0);
        run(1024), module_desc.chop(&s, MOD_CHOP_CUT, 0, 60);
        run(1024), module_desc.chop(&s, MOD_CHOP_CUT, 0, 62);
        run(1024), module_desc.chop(&s, MOD_CHOP_CUT, 0, 60);
        run(1024), module_desc.chop(&s, MOD_CHOP_END, 0, 0);
        CHECK(s.sl[14].start == 2048 && s.sl[14].end == 3072 && s.sl[12].start == 3072 && s.sl[12].end == 4096,
              "chop: a key twice: 62 %u-%u, 60 %u-%u", (unsigned)s.sl[14].start, (unsigned)s.sl[14].end,
              (unsigned)s.sl[12].start, (unsigned)s.sl[12].end);
    }
    {   /* on a sine, every cut on a zero crossing (a sign change within 96 frames) */
        unsigned bad = 0, j;
        fresh();
        module_desc.chop(&s, MOD_CHOP_START, 2, 0);
        for (j = 0; j < 10; j++)
            run(1088), module_desc.chop(&s, MOD_CHOP_CUT, 2, 48 + j);
        module_desc.chop(&s, MOD_CHOP_END, 2, 0);
        for (j = 0; j < 9; j++) {           /* a crossing within 96 of the playhead: on one; none: at it */
            uint32_t f = s.sl[j].start, ph = 1088 * (j + 1), d, near = 0;
            for (d = 0; d <= 96 && !near; d++)
                near = (ph - d > 0 && (audio[2][ph - d - 1] < 0) != (audio[2][ph - d] < 0))
                       || (audio[2][ph + d - 1] < 0) != (audio[2][ph + d] < 0);
            if (near ? (audio[2][f - 1] < 0) == (audio[2][f] < 0) || (f > ph ? f - ph : ph - f) > 96 : f != ph)
                bad++;
        }
        CHECK(!bad, "chop: %u cuts off a zero crossing", bad);
    }
    {   /* OFF leaves the table; END with no cuts changes nothing */
        struct mod_slice q = slice(10, 20, 0);
        fresh(), table(&q, 1, 0, 0);
        module_desc.chop(&s, MOD_CHOP_START, 0, 0);
        run(1024), module_desc.chop(&s, MOD_CHOP_CUT, 0, 60);
        module_desc.chop(&s, MOD_CHOP_OFF, 0, 0);
        CHECK(s.nslices == 1 && s.sl[0].end == 20 && module_desc.pos(&s, 0) == -1, "chop OFF: the table changed");
        module_desc.chop(&s, MOD_CHOP_START, 0, 0);
        run(1024), module_desc.chop(&s, MOD_CHOP_END, 0, 0);
        CHECK(s.nslices == 1 && s.sl[0].end == 20, "chop END with no cuts: the table changed");
    }
    {   /* the source played out: the playhead says -1, END cuts the last at its end */
        fresh();
        module_desc.chop(&s, MOD_CHOP_START, 0, 0);
        run(1024), module_desc.chop(&s, MOD_CHOP_CUT, 0, 60);
        run(SRC_FRAMES);
        CHECK(module_desc.pos(&s, 0) == -1, "chop: the playhead %d past the source's end", module_desc.pos(&s, 0));
        module_desc.chop(&s, MOD_CHOP_END, 0, 0);
        CHECK(s.sl[12].start == 1024 && s.sl[12].end == SRC_FRAMES, "chop: the last slice %u-%u, not to the end",
              (unsigned)s.sl[12].start, (unsigned)s.sl[12].end);
    }
    {   /* start and end set by knob snap to a zero crossing too */
        struct mod_slice q = slice(0, 48000, 2);
        fresh(), table(&q, 1, 0, 0);
        module_desc.set_param(&s, P_SLICE, 0);
        module_desc.set_param(&s, P_START, 10.1f);
        {
            uint32_t f = s.sl[0].start;
            CHECK(f && (audio[2][f - 1] < 0) != (audio[2][f] < 0), "a knob's start %u not on a zero crossing", (unsigned)f);
        }
    }
    {   /* what Shuttle draws (mod_host.show): the slice chosen, whole; a knob's start or end, there */
        struct mod_slice q[2];
        q[0] = slice(0, 20000, 2), q[1] = slice(30000, 40000, 1);
        fresh(), table(q, 2, 0, 0);
        shown_n = 0;
        module_desc.set_param(&s, P_SLICE, 1);
        CHECK(shown_n == 1 && shown_src == 1 && shown_at == ~0u && shown_a == 30000 && shown_b == 40000,
              "show on choosing: %u calls, src %u at %u, %u-%u", shown_n, shown_src, (unsigned)shown_at, (unsigned)shown_a, (unsigned)shown_b);
        module_desc.set_param(&s, P_SLICE, 0);
        module_desc.set_param(&s, P_END, 50.0f);
        CHECK(shown_src == 2 && shown_at == s.sl[0].end && shown_b == s.sl[0].end && shown_a == 0,
              "show on end: src %u at %u, %u-%u (end %u)", shown_src, (unsigned)shown_at, (unsigned)shown_a, (unsigned)shown_b,
              (unsigned)s.sl[0].end);
        module_desc.note_on(&s, SLICE_BASE + 1, 100);   /* a note shows nothing: the knob chooses */
        CHECK(shown_src == 2 && shown_a == 0, "show on a note: src %u from %u", shown_src, (unsigned)shown_a);
    }
    {   /* the slice knob's "all", below the first slice: a slice's value turned is every slice's */
        struct mod_slice q[3];
        const char *l;
        q[0] = slice(0, 10000, 0), q[1] = slice(10000, 20000, 0), q[2] = slice(0, 40000, 1);
        for (i = 0; i < 3; i++)
            q[i].flags = 1u << 3, q[i].decay = 255;   /* a chop's choke group */
        q[1].level = 100;
        fresh(), table(q, 3, 0, 0);
        module_desc.set_param(&s, P_SLICE, 1);
        nreported = 0, shown_n = 0;
        module_desc.set_param(&s, P_SLICE, -1);
        CHECK(s.all && reported[P_SLICE] == -1.0f && shown_n == 1 && fabsf(reported[P_LEVEL] - 39.2f) < 0.5f,
              "all: not chosen (all %u, reported %g, shown %u, level %g: slice 2's)", s.all, reported[P_SLICE],
              shown_n, reported[P_LEVEL]);
        module_desc.set_param(&s, P_CHOKE, 0);
        module_desc.set_param(&s, P_DECAY, 50);
        module_desc.set_param(&s, P_TUNE, -2);
        for (i = 0; i < 3 && !SLICE_CHOKE(s.sl[i].flags) && s.sl[i].decay == 128; i++) {}
        CHECK(i == 3, "all: slice %u's choke %u, decay %u", i, i < 3 ? SLICE_CHOKE(s.sl[i].flags) : 0, i < 3 ? s.sl[i].decay : 0);
        CHECK(s.src[0].tune == -200 && s.src[1].tune == -200, "all: tune %d, %d", s.src[0].tune, s.src[1].tune);
        CHECK(s.sl[3].decay == 255 && !s.sl[3].end, "all: an empty slice set");
        module_desc.set_param(&s, P_START, 50);
        CHECK(s.sl[0].start == 0 && s.sl[1].start == 10000 && s.sl[2].start == 0, "all: a start set");
        module_desc.note_on(&s, SLICE_BASE, 127), module_desc.note_on(&s, SLICE_BASE + 1, 127);
        CHECK(s.v[0].on == 1 && s.v[1].on == 1, "all: choke off, the two notes not both sounding");
        module_desc.set_param(&s, P_SLICE, 2);
        module_desc.set_param(&s, P_LEVEL, 0);
        CHECK(!s.all && s.sl[2].level == 0 && s.sl[0].level == 255, "all left: level not slice 3's alone");
        l = module_desc.label(P_SLICE, -1);
        CHECK(l && !strcmp(l, "all"), "label: -1 is %s, not all", l ? l : "(none)");
    }
    {   /* a voice stolen (all voices busy) fades out, not cut: one voice, a looping sine held, a
         * second key: no step in the output bigger than the sine's own and two short fades */
        struct mod_slice q = slice(0, 48000, 2);
        float last, step = 0;
        unsigned j;
        q.flags = SLICE_LOOP;
        fresh(), table(&q, 1, 0, 1);
        module_desc.voices(&s, 1);
        module_desc.note_on(&s, 60, 127);
        run(1024);                          /* (phase 64 of 480: the sine near 0.74 of its peak) */
        last = L[1023];
        module_desc.note_on(&s, 64, 127);
        run(MOD_BLOCK);
        for (j = 0; j < MOD_BLOCK; j++)
            step = fmaxf(step, fabsf(L[j] - (j ? L[j - 1] : last)));
        CHECK(step < 0.03f, "a stolen voice cut: a step of %.3f in the output", step);
        run(2048);
        CHECK(fabsf(L[1000]) > 0.05f, "the stealing note not sounding (%g)", L[1000]);
    }
    {   /* cost: 8 voices a second (information) */
        struct mod_slice q = slice(0, 48000, 0);
        clock_t c0;
        q.flags = SLICE_LOOP;
        fresh(), table(&q, 1, 0, 1);
        for (i = 0; i < 8; i++)
            module_desc.note_on(&s, 60 + i, 127);
        c0 = clock();
        run(MOD_RATE);
        printf("sampler: 8 voices, a second in %.1f ms here\n", (clock() - c0) * 1000.0 / CLOCKS_PER_SEC);
    }
    {   /* the slice dial names its key (slice n on SLICE_BASE + n, C3 = 48, Shuttle's names) */
        const char *a = module_desc.label(P_SLICE, 0), *b;
        CHECK(a && !strcmp(a, "C3"), "label: slice 1 is %s, not C3", a ? a : "(none)");
        b = module_desc.label(P_SLICE, 13);
        CHECK(b && !strcmp(b, "C#4"), "label: slice 14 is %s, not C#4", b ? b : "(none)");
    }
    if (fails)
        printf("FAIL: sampler: %u of %u checks\n", fails, checks);
    else
        printf("PASS: sampler: slices exact at speed 1 and 2, reverse, choke, gate, loop, chromatic from a root and fine, a source's tune and tempo followed, edges faded, a source gone stopped, the table saved, a new source a slice of its own, the chop (cuts by key in time order, on zero crossings) (%u checks)\n", checks);
    return fails != 0;
}
