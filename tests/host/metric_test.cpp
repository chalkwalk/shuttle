// Host test of modules/metric: notes placed by the clock get chalkwalk-music's metric weight
// as velocity (AccentVel.h on MetricGrid.h) and pass or not as Density.h decides, for every
// meter 1-16 in quarters and eighths, every sub-step of two bars, every density, musicality
// and selection (against the headers themselves when ../chalkwalk-music is beside us;
// otherwise 4/4 by hand). A note held back is held back with its note-off; a note just after
// its tick lands on the same step; the labels fit a cell.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
#ifdef CHALKWALK_METRIC
#include <chalkwalk/music/AccentVel.h>
#include <chalkwalk/music/Density.h>
#include <chalkwalk/music/MetricGrid.h>
namespace cw = chalkwalk::music;
#endif
extern "C" const mod_desc metric_desc;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: metric: " __VA_ARGS__); puts(""); exit(1); } } while (0)

static const mod_desc &d = metric_desc;
static unsigned out[64][3], nout;
static void midi_out(void *, unsigned st, unsigned d1, unsigned d2)
{
    if (nout < 64)
        out[nout][0] = st, out[nout][1] = d1, out[nout][2] = d2;
    nout++;
}
static const mod_host host = { MOD_ABI, MOD_RATE, 0, 0, midi_out, 0 };
alignas(8) static unsigned char mem[4096];

static void set(const char *name, float v)
{
    unsigned i;
    for (i = 0; i < d.nparams && strcmp(d.params[i].name, name); i++)
        ;
    CHECK(i < d.nparams, "no %s", name);
    d.set_param(mem, i, v);
}

static void fresh()
{
    CHECK(d.state_size <= sizeof mem, "state %u", d.state_size);
    memset(mem, 0, sizeof mem);
    CHECK(d.create(mem, &host), "create");
    d.clock(mem, MOD_CLK_START, 0);
}

// the note at sub-step k (of 4 a pulse) of a bar: ticks up to it, the note, its off; the
// velocity it came out with, or 0 held back (its off then held back too)
static unsigned ticks;
static unsigned play(unsigned k, unsigned sub, unsigned vel, int after = 0)
{
    for (; ticks < k * sub + (after ? 1 : 0); ticks++)
        d.clock(mem, MOD_CLK_TICK, 1000);
    nout = 0;
    d.midi_in(mem, 0x90, 60, vel);
    unsigned v = nout ? out[0][2] : 0;
    CHECK(nout <= 1 && (!nout || (out[0][0] == 0x90 && out[0][1] == 60)), "note out");
    nout = 0;
    d.midi_in(mem, 0x80, 60, 0);
    CHECK(nout == (v ? 1u : 0u), "the note-off %s", v ? "was lost" : "of a held-back note passed");
    return v;
}

int main()
{
    unsigned checked = 0;
    for (int unit = 0; unit <= 1; unit++)
        for (int n = 1; n <= 16; n++) {     // velocity by weight: "set" about 64, accent 100 %
            fresh(), ticks = 0;
            set("meter", n), set("unit", unit), set("velocity", 1), set("centre", 64), set("accent", 100);
            unsigned sub = unit ? 3 : 6;
            for (unsigned k = 0; k < 8u * n; k++) {
                unsigned v = play(k, sub, 100);
#ifdef CHALKWALK_METRIC
                double bar = unit ? n / 2.0 : n, ppq = unit ? k / 8.0 : k / 4.0;
                unsigned want = (unsigned)cw::accentVelocity(64, 1.0f, cw::MetricGrid::metricWeight(ppq, bar, n, unit ? 8 : 4));
#else
                // 4/4 is [3,1,2,1]: counts 5 3 4 3 on the beats, 2 the "&", 1 "e"/"a"
                static const unsigned w44[16] = { 127, 1, 33, 1, 64, 1, 33, 1, 96, 1, 33, 1, 64, 1, 33, 1 };
                if (n != 4 || unit)
                    continue;
                unsigned want = w44[k % 16];
#endif
                CHECK(v == want, "%u/%u sub-step %u: velocity %u, want %u", n, unit ? 8 : 4, k, v, want);
                checked++;
            }
        }
#ifdef CHALKWALK_METRIC
    static const cw::Density::Musicality mus[3] = { cw::Density::Musicality::Uniform, cw::Density::Musicality::Mixed,
                                                    cw::Density::Musicality::Metric };
    for (int sel = 0; sel <= 1; sel++)
        for (int mu = 0; mu < 3; mu++)
            for (int n : { 3, 4, 6, 7 })
                for (int loop : { 1, 2 })
                    for (int dens = 1; dens <= 100; dens += 3) {
                        fresh(), ticks = 0;
                        set("meter", n), set("density", dens), set("musical", mu), set("select", sel), set("loop", loop);
                        set("velocity", 0);
                        unsigned steps = 4 * n;
                        for (unsigned k = 0; k < 3 * steps; k++) {
                            unsigned bar = k / steps, kb = k % steps;
                            int64_t pos = sel == 0 ? (int64_t)(bar % loop * steps + kb) : (int64_t)k;
                            float r = mu == 0 ? cw::Density::rerollPerStep(0, (int64_t)k) : cw::Density::rerollPerBar(0, bar, kb);
                            bool want = cw::Density::densitySurvives(dens / 100.0f, 0, kb / 4.0, n, n, 4, mus[mu],
                                                                     sel ? cw::Density::DensitySelection::Reroll
                                                                         : cw::Density::DensitySelection::Scrub,
                                                                     0, pos, (int)(dens + 0.5f), r);
                            unsigned v = play(k, 6, 90);
                            CHECK((v != 0) == want, "density %d musical %d select %d %u/4 loop %d step %u: %s, want %s", dens,
                                  mu, sel, n, loop, k, v ? "played" : "held back", want ? "played" : "held back");
                            CHECK(!v || v == 90, "velocity changed with velocity off");
                            checked++;
                        }
                    }
#endif
    {                                       // metric at 25 %, rerolled: downbeats stay, the "e"s go
        unsigned kept[16] = { 0 };
        fresh(), ticks = 0;
        set("meter", 4), set("density", 25), set("musical", 2), set("select", 1), set("velocity", 0);
        for (unsigned k = 0; k < 16 * 64; k++)
            kept[k % 16] += play(k, 6, 90) != 0;
        CHECK(kept[0] > 50 && kept[1] < 6 && kept[3] < 6 && kept[0] > kept[8] && kept[8] > kept[2], "kept %u %u %u %u of 64",
              kept[0], kept[8], kept[2], kept[1]);
    }
    fresh(), ticks = 0;                     // a note a tick after its step lands on the step
    set("meter", 4), set("velocity", 1), set("centre", 64), set("accent", 100);
    CHECK(play(0, 6, 100, 1) == 127 && play(8, 6, 100, 1) == 96 && play(17, 6, 100, 1) == 1, "a tick late");
    for (unsigned i = 0; i < d.nparams; i++)
        for (float x = d.params[i].min; x <= d.params[i].max; x += 1) {
            const char *l = d.label(i, x);
            CHECK(!l || strlen(l) <= 6, "label %s", l);
        }
    printf("PASS: metric: %u notes as chalkwalk-music%s (weights as velocity, meters 1-16 /4 /8, density by musicality "
           "and selection), offs held back with their notes, a late note on its step, labels\n", checked,
#ifdef CHALKWALK_METRIC
           "'s headers"
#else
           " by hand (4/4)"
#endif
    );
    return 0;
}
