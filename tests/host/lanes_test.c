/* Host test of modules/lanes: each lane its own E(k, n) and offset, lanes of different lengths
 * drifting, the accent on a round's first beat, chance, gates, the keys through, the shared lane
 * choice, beats and offset kept inside the steps, and the song position followed (a pause plays
 * on in place). Included whole to reach hit(). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/lanes/lanes.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: lanes: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static struct { uint8_t st, d1, d2; } out[8192];
static unsigned nout;
static float told[NP];
static unsigned ntold;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    if (nout < 8192)
        out[nout].st = st, out[nout].d1 = d1, out[nout].d2 = d2, nout++;
}
static void param_out(void *ctx, unsigned i, float v) { (void)ctx; told[i] = v, ntold++; }
static struct mod_time tm;
static struct mod_host host = { MOD_ABI, 48000, 0, 0, midi_out, 0, param_out, 0 };

static struct state *fresh(int timeline)
{
    static struct state s;
    unsigned i;
    memset(&s, 0, sizeof s);
    host.time = timeline ? &tm : 0;
    memset(&tm, 0, sizeof tm);
    CHECK(module_desc.create(&s, &host), "create");
    for (i = 0; i < NL; i++)                /* all silent: each test gives its lanes beats */
        module_desc.set_param(&s, P_L(i, K_BEATS), 0);
    nout = ntold = 0;
    return &s;
}

/* n steps of sixteenths (6 ticks each) from the song position, a lane's note hits as a string */
static void steps(struct state *s, unsigned n, unsigned note, char *got)
{
    unsigned st, k, i;
    for (st = 0; st < n; st++) {
        unsigned was = nout, hitn = 0;
        for (k = 0; k < 6; k++) {
            module_desc.clock(s, MOD_CLK_TICK, 1000);
            module_desc.tick(s, 1000);
            tm.pos++;
        }
        for (i = was; i < nout; i++)
            hitn += (out[i].st & 0xF0) == 0x90 && out[i].d2 && out[i].d1 == note;
        got[st] = hitn ? 'x' : '.';
    }
    got[n] = 0;
}

int main(void)
{
    char got[80];
    struct state *s;
    unsigned i;

    {   /* E(k, n) with its offset, as euclid's */
        char p[40];
        for (i = 0; i < 8; i++)
            p[i] = hit((int)i, 8, 3, 0) ? 'x' : '.';
        p[8] = 0;
        CHECK(!strcmp(p, "x..x..x."), "E(3,8) %s", p);
        for (i = 0; i < 8; i++)
            p[i] = hit((int)i, 8, 3, 2) ? 'x' : '.';
        p[8] = 0;
        CHECK(!strcmp(p, "..x..x..") || !strcmp(p, "x.x..x.."), "E(3,8)+2 %s", p);
        CHECK(hit(2, 8, 3, 2) == 2 && hit(5, 8, 3, 2) == 1, "the round's first beat: the accent");
    }
    {   /* the default kit: four on the floor, the backbeat, off-beat hats */
        static struct state d;
        memset(&d, 0, sizeof d), host.time = &tm, memset(&tm, 0, sizeof tm), nout = 0;
        module_desc.create(&d, &host);
        steps(&d, 16, 36, got);
        CHECK(!strcmp(got, "x...x...x...x..."), "kick %s", got);
        tm.pos = 0, nout = 0, memset(&d.on, 0, sizeof d.on), d.non = 0;
        steps(&d, 16, 38, got);
        CHECK(!strcmp(got, "....x.......x..."), "snare %s", got);
        tm.pos = 0, nout = 0, d.non = 0;
        steps(&d, 16, 42, got);
        CHECK(!strcmp(got, "..x...x...x...x."), "hat %s", got);
        tm.pos = 0, nout = 0, d.non = 0;
        steps(&d, 16, 39, got);
        CHECK(!strcmp(got, "................"), "lane 4 silent by default %s", got);
    }
    {   /* lanes of their own lengths drift: 3 against 4 */
        s = fresh(1);
        module_desc.set_param(s, P_L(0, K_STEPS), 3), module_desc.set_param(s, P_L(0, K_BEATS), 1);
        module_desc.set_param(s, P_L(1, K_STEPS), 4), module_desc.set_param(s, P_L(1, K_BEATS), 1);
        module_desc.set_param(s, P_L(1, K_NOTE), 38), module_desc.set_param(s, P_L(1, K_OFF), 0);
        steps(s, 12, 36, got);
        CHECK(!strcmp(got, "x..x..x..x.."), "3 steps %s", got);
        tm.pos = 0, nout = 0, s->non = 0;
        steps(s, 12, 38, got);
        CHECK(!strcmp(got, "x...x...x..."), "4 steps %s", got);
        tm.pos = 6 * 5;                     /* step 5: where each is in its own round */
        module_desc.clock(s, MOD_CLK_TICK, 1000);
        CHECK(module_desc.pos(s, 0) == 2 && module_desc.pos(s, 1) == 1, "pos %d %d",
              module_desc.pos(s, 0), module_desc.pos(s, 1));
        module_desc.clock(s, MOD_CLK_STOP, 0);
        CHECK(module_desc.pos(s, 0) == -1, "stopped: no position");
    }
    {   /* velocity, the accent on the round's first beat, gates, notes off at the stop */
        unsigned on = 0, off = 0, v0 = 0, v1 = 0;
        s = fresh(1);
        module_desc.set_param(s, P_L(0, K_STEPS), 4), module_desc.set_param(s, P_L(0, K_BEATS), 2);
        module_desc.set_param(s, P_L(0, K_VEL), 80), module_desc.set_param(s, P_ACCENT, 25);
        steps(s, 4, 36, got);
        for (i = 0; i < nout; i++)
            if ((out[i].st & 0xF0) == 0x90 && out[i].d2) {
                if (!on++)
                    v0 = out[i].d2;
                else
                    v1 = out[i].d2;
            } else if ((out[i].st & 0xF0) == 0x80)
                off++;
        CHECK(on == 2 && v0 == 100 && v1 == 80, "accent: %u notes, %u then %u", on, v0, v1);
        CHECK(off == 2, "each ended by its gate: %u offs", off);
        tm.pos = 0, nout = 0;
        module_desc.set_param(s, P_GATE, 100);
        module_desc.clock(s, MOD_CLK_TICK, 1000);
        module_desc.clock(s, MOD_CLK_STOP, 0);
        for (i = off = 0; i < nout; i++)
            off += (out[i].st & 0xF0) == 0x80;
        CHECK(off == 1, "stopped: the sounding note off (%u)", off);
    }
    {   /* chance: about that share of the beats */
        unsigned on = 0;
        s = fresh(1);
        module_desc.set_param(s, P_L(0, K_STEPS), 1), module_desc.set_param(s, P_L(0, K_BEATS), 1);
        module_desc.set_param(s, P_L(0, K_CHANCE), 25);
        for (i = 0; i < 8; i++)
            steps(s, 50, 36, got);
        for (i = 0; i < nout; i++)
            on += (out[i].st & 0xF0) == 0x90 && out[i].d2;
        CHECK(on > 60 && on < 140, "chance 25 %%: %u of 400", on);
    }
    {   /* the keys through; the tables (2.4): a lane a row; beats and offset kept inside */
        s = fresh(1);
        module_desc.midi_in(s, 0x90, 60, 99);
        CHECK(nout == 1 && out[0].d1 == 60 && out[0].d2 == 99, "a key through");
        CHECK(module_desc.ntables == 2 && module_desc.tables[0].first == 1 && module_desc.tables[0].rows == NL
              && module_desc.tables[1].first == 1 + NL && module_desc.page_map[4 * 4 + 1] == P_L(3, K_BEATS)
              && module_desc.page_map[4 * (1 + NL + 2)] == P_L(2, K_NOTE), "rhythm and notes, a lane a row");
        {
            struct mod_view v;
            memset(&v, 0, sizeof v);
            module_desc.view(s, 3, &v);
            CHECK(v.lit == 2, "rhythm's third row lights lane 3 (%u)", v.lit);
            module_desc.view(s, 0, &v);
            CHECK(v.lit == 255, "play lights no lane");
        }
        module_desc.set_param(s, P_L(2, K_BEATS), 9), module_desc.set_param(s, P_L(2, K_OFF), 12);
        module_desc.set_param(s, P_L(2, K_STEPS), 6);
        CHECK(s->p[P_L(2, K_BEATS)] == 6 && s->p[P_L(2, K_OFF)] == 5 && told[P_L(2, K_BEATS)] == 6,
              "beats %g offset %g inside 6 steps", s->p[P_L(2, K_BEATS)], s->p[P_L(2, K_OFF)]);
        CHECK(!strcmp(label(P_L(0, K_NOTE), 36), "C2") && !strcmp(label(P_L(0, K_NOTE), 0), "C-1")   /* (Shuttle's
              names, 48 = C3: one way across Shuttle, 2026-11-23) */, "labels %s %s", label(P_L(0, K_NOTE), 36), label(P_L(0, K_NOTE), 0));
    }
    {   /* the song position: a pause plays on in place; no timeline: its own count of ticks */
        s = fresh(1);
        module_desc.set_param(s, P_L(0, K_STEPS), 8), module_desc.set_param(s, P_L(0, K_BEATS), 1);
        module_desc.set_param(s, P_L(0, K_OFF), 3);
        tm.pos = 6 * 3;
        steps(s, 2, 36, got);
        CHECK(!strcmp(got, "x."), "from step 3 in place: %s", got);
        s = fresh(0);
        module_desc.set_param(s, P_L(0, K_STEPS), 2), module_desc.set_param(s, P_L(0, K_BEATS), 1);
        module_desc.clock(s, MOD_CLK_START, 0);
        steps(s, 4, 36, got);
        CHECK(!strcmp(got, "x.x."), "no timeline %s", got);
    }
    puts("lanes: all pass");
    return 0;
}
