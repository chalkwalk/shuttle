/* Host test of modules/seq2 (docs/design/2026-12-01-seq2-design.md): a first take sets the length
 * at the end of its bar and keeps the notes as played (start and length in 96ths); they play back
 * on the next pass at their time; quantize moves a start as it plays and leaves it stored; a dub
 * adds where it falls; RESTORE takes a take back; the block saves and loads (and takes any bytes);
 * the keys pass through; labels fit a cell. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
extern const struct mod_desc seq2_desc;

#define CHECK(c, ...) do { checks++; if (!(c)) { printf("FAIL: seq2: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define TICK            1000                /* frames a tick: 120 BPM */
#define BLOCK           50                  /* frames a call (a tick is 20 of them) */

static const struct mod_desc *d = &seq2_desc;
static struct { unsigned st, n, v; uint32_t at; } ev[512];
static unsigned nev, checks;
static uint32_t now;
static float value[16];
static struct mod_time tl = { 1, 0, TICK, 120, 4, 4 };
static void midi_out(void *ctx, unsigned st, unsigned n, unsigned v)
{
    (void)ctx;
    if (nev < 512)
        ev[nev].st = st & 0xF0, ev[nev].n = n, ev[nev].v = v, ev[nev].at = now;
    nev++;
}
static void param_out(void *ctx, unsigned i, float v)
{
    (void)ctx;
    CHECK(i < 16, "param %u", i);
    value[i] = v;
}
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0, param_out, &tl };
static _Alignas(8) unsigned char mem[16384], mem2[16384];

static unsigned param(const char *name)
{
    unsigned i;
    for (i = 0; i < d->nparams && strcmp(d->params[i].name, name); i++)
        ;
    CHECK(i < d->nparams, "no %s", name);
    return i;
}
static void fresh(void *m)
{
    CHECK(d->state_size <= sizeof mem, "state %u", d->state_size);
    memset(m, 0, sizeof mem);
    CHECK(d->create(m, &host), "create");
    nev = 0, now = 0, tl.pos = 0;
    memset(value, 0, sizeof value);
    d->clock(m, MOD_CLK_START, 0);
}
/* n ticks of the host's clock, the frames before each first (as Shuttle calls them) */
static void run(unsigned n)
{
    unsigned f;
    while (n--) {
        for (f = 0; f < TICK; f += BLOCK)
            now += BLOCK, d->tick(mem, BLOCK);
        tl.pos++;
        d->clock(mem, MOD_CLK_TICK, TICK);
    }
}
static void key(unsigned on, unsigned n) { d->midi_in(mem, on ? 0x90 : 0x80, n, on ? 100 : 0); }
static int rec(unsigned verb) { return d->record(mem, verb) & 0xFF; }
static int find_on(unsigned n, unsigned from)   /* the first note-on of n at or after event from */
{
    unsigned i;
    for (i = from; i < nev && i < 512; i++)
        if (ev[i].st == 0x90 && ev[i].n == n && ev[i].v)
            return (int)i;
    return -1;
}
static int find_off(unsigned n, unsigned from)
{
    unsigned i;
    for (i = from; i < nev && i < 512; i++)
        if (ev[i].n == n && (ev[i].st == 0x80 || (ev[i].st == 0x90 && !ev[i].v)))
            return (int)i;
    return -1;
}
static unsigned u16(const uint8_t *b) { return b[0] | (unsigned)b[1] << 8; }

int main(void)
{
    unsigned len = param("length"), q = param("quantize");
    uint8_t blk[1024], blk2[1024];
    unsigned n, n2;
    int i, j;

    /* thru: a key is heard at once, recording or not */
    fresh(mem);
    key(1, 50);
    CHECK(nev == 1 && ev[0].st == 0x90 && ev[0].n == 50, "the key didn't pass through (%u events)", nev);
    key(0, 50);
    CHECK(d->label(len, 0) && !strcmp(d->label(len, 0), "rec") && !strcmp(d->label(len, 16), "1 bar")
          && !strcmp(d->label(len, 32), "2 bar"), "length labels %s %s", d->label(len, 0), d->label(len, 16));

    /* a first take: from bar 1; C4 for a 16th at the start, E4 for an 8th on beat 2; END in beat 2
     * closes it at the bar's end: 16 steps */
    fresh(mem);
    CHECK(rec(MOD_REC_ARM) == MOD_RS_ARMED, "arm");
    CHECK(rec(MOD_REC_START) == MOD_RS_RECORDING, "a first take is RECORDING (%d)", rec(MOD_REC_STATE));
    key(1, 60), run(6), key(0, 60);
    run(18);
    key(1, 64), run(12), key(0, 64);
    rec(MOD_REC_END);
    CHECK(rec(MOD_REC_STATE) == MOD_RS_RECORDING, "the first take ended before its bar");
    nev = 0;                                /* (the bar's end is also the next pass's first note) */
    run(96 - 36);
    CHECK(rec(MOD_REC_STATE) == MOD_RS_IDLE && value[len] == 16, "the first take: state %d, length %g",
          rec(MOD_REC_STATE), value[len]);
    n = d->save(mem, blk, sizeof blk);
    CHECK(n == 4 + 12 && blk[3] == 2, "saved %u bytes, %u notes", n, blk[3]);
    CHECK(u16(blk + 4) == 0 && u16(blk + 6) == 24 && blk[8] == 60, "C4: start %u, length %u, key %u",
          u16(blk + 4), u16(blk + 6), blk[8]);
    CHECK(u16(blk + 10) == 96 && u16(blk + 12) == 48 && blk[14] == 64, "E4: start %u, length %u, key %u",
          u16(blk + 10), u16(blk + 12), blk[14]);

    /* the next pass plays them at their time: bar 2 begins at tick 96 */
    run(96);
    i = find_on(60, 0), j = find_on(64, 0);
    CHECK(i >= 0 && ev[i].at + BLOCK >= 96 * TICK && ev[i].at <= 96 * TICK + BLOCK, "C4 played at frame %d (want %u)",
          i >= 0 ? (int)ev[i].at : -1, 96 * TICK);
    CHECK(j >= 0 && ev[j].at + BLOCK >= 120 * TICK && ev[j].at <= 120 * TICK + BLOCK, "E4 played at frame %d (want %u)",
          j >= 0 ? (int)ev[j].at : -1, 120 * TICK);
    i = find_off(60, (unsigned)i);
    CHECK(i >= 0 && ev[i].at + BLOCK >= 102 * TICK && ev[i].at <= 102 * TICK + BLOCK, "C4 ended at frame %d (want %u)",
          i >= 0 ? (int)ev[i].at : -1, 102 * TICK);

    /* a dub: G4 played 2 ticks after beat 3 goes in there (timing as played) */
    rec(MOD_REC_ARM);
    CHECK(rec(MOD_REC_START) == MOD_RS_DUBBING, "a take over notes dubs");
    run(48 + 2);                            /* bar 3, beat 3 and 2 ticks */
    key(1, 67), run(6), key(0, 67);
    rec(MOD_REC_END);
    CHECK(rec(MOD_REC_STATE) == MOD_RS_IDLE && (d->record(mem, MOD_REC_STATE) & MOD_RS_TAKE), "the dub ended, a take");
    n = d->save(mem, blk, sizeof blk);
    CHECK(n == 4 + 18 && u16(blk + 16) == 4 * 50 && blk[20] == 67, "G4 dubbed at %u (want %u), key %u",
          u16(blk + 16), 4 * 50, blk[20]);

    /* quantize 1/16 moves it to beat 3's line as it plays (2 ticks late: back to it); not stored */
    d->set_param(mem, q, 2);
    run(96 - 56);                           /* to bar 4 */
    nev = 0;
    run(96);
    i = find_on(67, 0);
    CHECK(i >= 0 && ev[i].at + BLOCK >= (3 * 96 + 48) * TICK && ev[i].at <= (3 * 96 + 48) * TICK + BLOCK,
          "G4 quantized played at %d (want %u)", i >= 0 ? (int)ev[i].at : -1, (3 * 96 + 48) * TICK);
    n2 = d->save(mem, blk2, sizeof blk2);
    CHECK(n2 == n && !memcmp(blk, blk2, n), "quantize changed what's stored");
    d->set_param(mem, q, 0);

    /* RESTORE: the dub taken back */
    rec(MOD_REC_RESTORE);
    n2 = d->save(mem, blk2, sizeof blk2);
    CHECK(n2 == 4 + 12, "RESTORE left %u bytes", n2);

    /* saved and loaded: the same notes; any bytes taken without harm */
    memset(mem2, 0, sizeof mem2);
    CHECK(d->create(mem2, &host), "create 2");
    d->load(mem2, blk2, n2);
    n = d->save(mem2, blk, sizeof blk);
    CHECK(n == n2 && !memcmp(blk, blk2, n), "load then save differs");
    for (n = 0; n < 200; n++) {
        uint8_t junk[64];
        unsigned k;
        for (k = 0; k < sizeof junk; k++)
            junk[k] = (uint8_t)(rand() & 0xFF);
        junk[0] = 'S', junk[1] = '2', junk[2] = 1;
        d->load(mem2, junk, (unsigned)(rand() % 64));
    }
    CHECK(d->save(mem2, blk, sizeof blk) <= 4 + 6 * 160, "junk: a block too long");

    /* a relaunch: the track's position goes back with no START (Shuttle's pos0). The loop plays
     * from there at once, and a note playing ends (its end was due on the old count) */
    fresh(mem);
    d->set_param(mem, len, 16);
    {
        static const uint8_t two[4 + 12] = { 'S', '2', 1, 2,  0, 0, 44, 1, 60, 100,  48, 0, 24, 0, 64, 100 };
        d->load(mem, two, sizeof two);      /* C4 at 0 for 300 96ths (past the loop), E4 at beat 2 */
    }
    run(110);                               /* bar 2, past its first beat: C4 sounding */
    nev = 0, tl.pos = 0;                    /* relaunched */
    run(30);
    i = find_off(60, 0), j = find_on(64, 0);
    CHECK(i >= 0 && ev[i].at <= 110 * TICK + 2 * TICK, "relaunch: C4 left sounding (off at %d)", i >= 0 ? (int)ev[i].at : -1);
    CHECK(j >= 0 && ev[j].at + BLOCK >= (110 + 12) * TICK && ev[j].at <= (110 + 12) * TICK + BLOCK,
          "relaunch: E4 at frame %d (want %u: beat 2 of the new count)", j >= 0 ? (int)ev[j].at : -1, (110 + 12) * TICK);

    /* a first take stopped: END closes it at once */
    fresh(mem);
    rec(MOD_REC_ARM), rec(MOD_REC_START);
    key(1, 72), run(3), key(0, 72);
    d->clock(mem, MOD_CLK_STOP, 0);
    rec(MOD_REC_END);
    CHECK(rec(MOD_REC_STATE) == MOD_RS_IDLE && value[len] == 16, "stopped: state %d, length %g", rec(MOD_REC_STATE), value[len]);

    /* editing on the page (item 6, 2026-12-01): a cursor (at: 16ths, key), the note under it (its
     * start in the cursor's 16th, its key): note len 0 is none, up from 0 adds one, down to 0
     * deletes it; note vel its velocity. The four mirror the note as the cursor moves, so setting
     * the value they hold changes nothing (a song's load sets them all). States leave them. */
    {
        unsigned at = param("at"), ky = param("key"), nl = param("note len"), nv = param("note vel");
        unsigned g0;
        fresh(mem);
        d->set_param(mem, len, 16);
        CHECK(d->params[at].flags & MOD_P_NO_STATE && d->params[nl].flags & MOD_P_NO_STATE, "edit: kept by states");
        d->set_param(mem, ky, 60), d->set_param(mem, at, 4), d->set_param(mem, nl, 2);
        n = d->save(mem, blk, sizeof blk);
        CHECK(n == 4 + 6 && u16(blk + 4) == 4 * 24 && u16(blk + 6) == 2 * 24 && blk[8] == 60 && blk[9] == 100,
              "edit: a note added: %u bytes, start %u len %u key %u vel %u", n, u16(blk + 4), u16(blk + 6), blk[8], blk[9]);
        d->set_param(mem, nv, 80);
        n = d->save(mem, blk, sizeof blk);
        CHECK(blk[9] == 80, "edit: velocity %u", blk[9]);
        d->set_param(mem, at, 5);
        CHECK(value[nl] == 0, "edit: the cursor off the note: note len %g", value[nl]);
        d->set_param(mem, at, 4);
        CHECK(value[nl] == 2 && value[nv] == 80, "edit: back on it: len %g vel %g", value[nl], value[nv]);
        d->set_param(mem, ky, 64), d->set_param(mem, nl, 1);           /* a chord: another key, same time */
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 12, "edit: the chord's second note");
        g0 = (unsigned)d->pos(mem, 1);
        d->set_param(mem, nl, 1), d->set_param(mem, nv, value[nv]);  /* the values it holds: nothing */
        CHECK((unsigned)d->pos(mem, 1) == g0, "edit: setting the mirrored values changed the notes");
        d->set_param(mem, ky, 60), d->set_param(mem, nl, 0);           /* deleted */
        n = d->save(mem, blk, sizeof blk);
        CHECK(n == 4 + 6 && blk[8] == 64, "edit: the note deleted (%u bytes, key %u)", n, blk[8]);
        {   /* a note played late is under its 16th's cursor; a load moves the mirror to what is there */
            static const uint8_t late[4 + 6] = { 'S', '2', 1, 1,  98, 0, 30, 0, 67, 90 };
            d->set_param(mem, ky, 67);
            d->load(mem, late, sizeof late);
            CHECK(value[nl] == 1 && value[nv] == 90, "edit: after a load: len %g vel %g", value[nl], value[nv]);
        }
        CHECK(!strcmp(d->label(nl, 0), "-"), "edit: no note says -");
    }

    /* wipe (item 6, 2026-12-01; as seq): NO held while dubbing, what passes is wiped and not
     * heard; a tap (RESTORE while wiping) brings it back; a key meanwhile takes only its note out
     * (what was wiped comes back) and isn't heard; once a 16th after the press's own has passed,
     * the state says WIPED; the take's RESTORE brings back the notes as the take began. */
    {
        static const uint8_t four[4 + 24] = { 'S', '2', 1, 4,  0, 0, 24, 0, 60, 100,  96, 0, 24, 0, 62, 100,
                                              192, 0, 24, 0, 64, 100,  32, 1, 24, 0, 65, 100 };
        int st;
        fresh(mem);
        d->set_param(mem, len, 16);
        d->load(mem, four, sizeof four);   /* C4 D4 E4 F4 on the four beats */
        rec(MOD_REC_ARM), rec(MOD_REC_START);
        run(20);                            /* beat 1 and 20 ticks (80 96ths: late in step 3) */
        st = d->record(mem, MOD_REC_WIPE);
        CHECK(!(st & MOD_RS_WIPED), "wipe: WIPED at the press");
        nev = 0;
        run(25);                            /* past beat 2, not 3: D4 wiped, unheard */
        CHECK(find_on(62, 0) < 0, "wipe: D4 heard while wiping");
        CHECK(d->record(mem, MOD_REC_STATE) & MOD_RS_WIPED, "wipe: held over a 16th, not WIPED");
        rec(MOD_REC_WIPE_END);
        n = d->save(mem, blk, sizeof blk);
        CHECK(n == 4 + 18 && blk[8] == 60 && blk[14] != 62 && blk[20] != 62, "wipe: D4 not wiped (%u bytes)", n);
        nev = 0;
        run(96);                            /* the next pass: C4 E4 F4, no D4 */
        CHECK(find_on(60, 0) >= 0 && find_on(64, 0) >= 0 && find_on(65, 0) >= 0 && find_on(62, 0) < 0,
              "wipe: the next pass");

        /* a tap: RESTORE while wiping brings back what it took */
        run(75);                            /* the next bar, 24 ticks in (beat 2) */
        d->record(mem, MOD_REC_WIPE);
        run(30);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 12, "wipe 2: E4 not wiped");
        rec(MOD_REC_RESTORE);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 18, "wipe: a tap left %u bytes", d->save(mem, blk, sizeof blk));
        CHECK(rec(MOD_REC_STATE) == MOD_RS_DUBBING, "wipe: the tap ended the take (%d)", rec(MOD_REC_STATE));

        /* a key while wiping: only that note out, what was wiped back; the key not heard */
        run(112);                           /* the next bar, 70 ticks in (late in step 11): F4 ahead */
        d->record(mem, MOD_REC_WIPE);
        run(20);                            /* F4 (beat 4) wiped */
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 12, "wipe 3: F4 not wiped");
        nev = 0;
        key(1, 60);
        CHECK(find_on(60, 0) < 0, "wipe: the key was heard");
        key(0, 60);
        rec(MOD_REC_WIPE_END);
        n = d->save(mem, blk, sizeof blk);
        CHECK(n == 4 + 12 && blk[8] != 60 && blk[14] != 60, "wipe: a key: %u bytes, C4 left (%u %u)", n, blk[8], blk[14]);
        rec(MOD_REC_END);
        CHECK(d->record(mem, MOD_REC_STATE) & MOD_RS_TAKE, "wipe: the take not undoable");
        rec(MOD_REC_RESTORE);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 24, "wipe: the take's RESTORE: %u bytes", d->save(mem, blk, sizeof blk));
    }

    /* KEEP + REC (MOD_REC_KEEP_LAST, as the host's capture): what was played while not recording,
     * the last phrase (back to a bar with no note, at most 4 bars; 1, 2 or 4) kept as a take. An
     * empty seq2 takes its length from it, the notes where they fell in the loop; one with notes
     * gets them dubbed in. RESTORE takes it back; nothing played keeps nothing. */
    {
        int st;
        fresh(mem);
        st = d->record(mem, MOD_REC_KEEP_LAST);
        CHECK(!(st & MOD_RS_TAKE) && value[len] == 0, "keep last: nothing played kept something");
        run(96 * 3);                        /* bar 4 */
        key(1, 60), run(12), key(0, 60);    /* beat 1 of bar 4, an 8th */
        run(12);
        key(1, 64), run(6), key(0, 64);     /* beat 2 */
        run(96 * 2 - 30);                   /* (a bar with nothing after it) */
        st = d->record(mem, MOD_REC_KEEP_LAST);
        CHECK(st & MOD_RS_TAKE && value[len] == 16, "keep last: a bar kept: state %x, length %g", st, value[len]);
        n = d->save(mem, blk, sizeof blk);
        CHECK(n == 4 + 12, "keep last: %u bytes", n);
        CHECK((u16(blk + 4) == 0 && blk[8] == 60 && u16(blk + 6) == 48) || (u16(blk + 10) == 0 && blk[14] == 60),
              "keep last: C4 at the loop's start (%u key %u len %u)", u16(blk + 4), blk[8], u16(blk + 6));
        nev = 0;
        run(100);                           /* past the next bar's start: C4 plays */
        CHECK(find_on(60, 0) >= 0, "keep last: C4 not played");
        /* again, played over the loop: dubbed in */
        run(96 * 2);
        key(1, 67), run(6), key(0, 67);
        run(96 * 2);
        st = d->record(mem, MOD_REC_KEEP_LAST);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 18 && value[len] == 16, "keep last: the dub (%u bytes, length %g)",
              d->save(mem, blk, sizeof blk), value[len]);
        rec(MOD_REC_RESTORE);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 12, "keep last: RESTORE");
    }

    /* replace (rec mode 1, set by the host's REC mode, the owner 2026-12-01): a dub wipes what
     * passes, unheard, every pass until the take ends (each pass is the loop); what was played in a
     * pass goes on the next unless played again; the mode back to dub keeps what is there now */
    {
        static const uint8_t four[4 + 24] = { 'S', '2', 1, 4,  0, 0, 24, 0, 60, 100,  96, 0, 24, 0, 62, 100,
                                              192, 0, 24, 0, 64, 100,  32, 1, 24, 0, 65, 100 };
        unsigned rm = param("rec mode");
        fresh(mem);
        d->set_param(mem, len, 16);
        d->load(mem, four, sizeof four);
        CHECK(d->params[rm].flags & MOD_P_NO_STATE, "replace: rec mode kept by states");
        d->set_param(mem, rm, 1), value[rm] = 1;   /* (value[]: what the module sends back) */
        rec(MOD_REC_ARM), rec(MOD_REC_START);
        run(30);                            /* C4 and D4 passed: gone, unheard */
        CHECK(find_on(60, 0) < 0 && find_on(62, 0) < 0, "replace: old notes heard");
        key(1, 67), run(3), key(0, 67);     /* G4 at tick 30 */
        run(96 - 33);                       /* E4 and F4 gone: G4 alone, the pass as played */
        n = d->save(mem, blk, sizeof blk);
        CHECK(n == 4 + 6 && blk[8] == 67 && u16(blk + 4) == 30 * 4, "replace: left %u bytes, key %u at %u", n, blk[8], u16(blk + 4));
        CHECK(value[rm] == 1, "replace: turned itself to dub (%g)", value[rm]);
        run(40);                            /* the next pass, G4 not played again: gone */
        CHECK(d->save(mem, blk, sizeof blk) == 4, "replace: G4 not wiped on the next pass");
        key(1, 69), run(3), key(0, 69);     /* A4, then dub: it stays */
        d->set_param(mem, rm, 0);
        run(96 * 2);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 6 && blk[8] == 69, "replace then dub: A4 not kept");
        rec(MOD_REC_END), rec(MOD_REC_RESTORE);
        CHECK(d->save(mem, blk, sizeof blk) == 4 + 24, "replace: RESTORE: %u bytes", d->save(mem, blk, sizeof blk));
    }

    /* a first take left open ends itself at the most (128 steps: 8 bars), no dub after it */
    fresh(mem);
    rec(MOD_REC_ARM), rec(MOD_REC_START);
    key(1, 60), run(6), key(0, 60);
    run(8 * 96);
    CHECK(rec(MOD_REC_STATE) == MOD_RS_IDLE && value[len] == 128, "the most: state %d, length %g", rec(MOD_REC_STATE), value[len]);

    printf("PASS: seq2: a first take sets the length at its bar's end and keeps timing as played; plays back on time; "
           "quantize at playback only; dub; RESTORE; a relaunch; save/load and any bytes; thru; labels; editing by the cursor; wipe; KEEP + REC; replace; a first take ends at the most (%u checks)\n", checks);
    return 0;
}
