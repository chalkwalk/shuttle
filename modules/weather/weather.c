/* weather: wind, rain, surf and fire in one engine, each with its own level (the review, 2026-11-11:
 * "a bed is then one track with a mix a hand can ride, not four tracks of five"; the user: a
 * weather one picks from, cheaper than four). Page 1 is the four levels; an element at 0 is not
 * run at all, so one element costs what that module costs alone, and all four what the four do.
 *
 * The elements are modules/wind, rain, surf and fire as they are: each is compiled again here in
 * a file of its own (el_*.c), so its statics keep to themselves, under another descriptor name,
 * and this file runs them as Shuttle would: create, set_param, render, the notes, the mute.
 * Their cuts stay open; one low and high cut on the sum serves them all (one filter, not three),
 * so wind's `tone` is left at its default (the cut does that job here).
 *
 * Like the elements it sounds with no notes (MOD_F_DRONE), and the track's mute swells each away
 * over `swell`. A key goes to all four: it pushes a gust (and tunes the whistle), a shower, a
 * wave, a stoking. SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "module.h"
#include "weather.h"

extern const struct mod_desc weather_wind_desc, weather_rain_desc, weather_surf_desc, weather_fire_desc;

enum { E_WIND, E_RAIN, E_SURF, E_FIRE, NE };
static const struct mod_desc *const els[NE] = {
    &weather_wind_desc, &weather_rain_desc, &weather_surf_desc, &weather_fire_desc,
};
/* each element's memory, at an 8-aligned place in ours: room over what each needs on the host
 * (320, 4364, 428, 4964 bytes); create fails if an element grew past it, and weather_test says so */
static const uint16_t el_at[NE + 1] = { 0, 1024, 6144, 7168, 13312 };

enum {
    P_WIND, P_RAIN, P_SURF, P_FIRE,         /* the levels, page 1 */
    P_STRENGTH, P_GUSTS, P_WHISTLE, P_RUMBLE,
    P_AMOUNT, P_DROPS, P_WATER,
    P_WAVES, P_SEA, P_FOAM,
    P_CRACKLE, P_POPS, P_ROAR,
    P_LOW, P_HIGH, P_WIDTH, P_SWELL,
    P_ELEMENT,                              /* the pick page's chooser: rain, surf or fire (not ours to use) */
    NP
};

static const struct mod_param params[NP] = {
    { "wind",     "%", 0, 100, 0, MOD_LIN },        /* each element's level: 0 off (and no cost) */
    { "rain",     "%", 0, 100, 100, MOD_LIN },
    { "surf",     "%", 0, 100, 0, MOD_LIN },
    { "fire",     "%", 0, 100, 0, MOD_LIN },
    { "strength", "%", 0, 100, 50, MOD_LIN },       /* the elements' own, their defaults theirs */
    { "gusts",    "%", 0, 100, 100, MOD_LIN },
    { "whistle",  "%", 0, 100, 50, MOD_LIN },
    { "rumble",   "%", 0, 100, 50, MOD_LIN },
    { "amount",   "%", 0, 100, 50, MOD_LIN },
    { "drops",    "%", 0, 100, 50, MOD_LIN },
    { "water",    "%", 0, 100, 7, MOD_LIN },
    { "waves",    "s", 4, 30, 9.5f, MOD_EXP },
    { "sea",      "%", 0, 100, 32, MOD_LIN },
    { "foam",     "%", 0, 100, 50, MOD_LIN },
    { "crackle",  "%", 0, 100, 50, MOD_LIN },
    { "pops",     "%", 0, 100, 50, MOD_LIN },
    { "roar",     "%", 0, 100, 50, MOD_LIN },
    { "low cut",  "Hz", WX_LOW_MIN, 4000, WX_LOW_MIN, MOD_EXP },   /* on the sum */
    { "high cut", "Hz", 300, WX_HIGH_MAX, WX_HIGH_MAX, MOD_EXP },
    { "width",    "%", 0, 100, 100, MOD_LIN },      /* 100: each element's own default width */
    { "swell",    "s", 0, 10, 3, MOD_LIN },         /* all four's */
    { "element",  "", 0, 2, 0, MOD_INT, MOD_P_NO_STATE },
};

/* where a parameter goes: an element's parameter of that name (OWN: ours alone, ALL: every element's) */
#define OWN 255
#define ALL 254
static const struct { uint8_t e; char name[10]; } fwd[NP] = {
    { OWN, "" }, { OWN, "" }, { OWN, "" }, { OWN, "" },
    { E_WIND, "strength" }, { E_WIND, "gusts" }, { E_WIND, "whistle" }, { E_WIND, "rumble" },
    { E_RAIN, "amount" }, { E_RAIN, "drops" }, { E_RAIN, "water" },
    { E_SURF, "waves" }, { E_SURF, "sea" }, { E_SURF, "foam" },
    { E_FIRE, "crackle" }, { E_FIRE, "pops" }, { E_FIRE, "roar" },
    { OWN, "" }, { OWN, "" }, { ALL, "width" }, { ALL, "swell" },
    { OWN, "" },
};

struct state {
    float p[NP];
    float g[NE];                            /* each element's level as last rendered (0-1) */
    int8_t idx[NP][NE];                     /* the element's parameter for each of ours, -1 none */
    float width_def[NE];                    /* each element's own default width */
    struct wx_cut cut;
    uint64_t mem[13312 / 8];                /* the elements' (el_at) */
};

static void *el_mem(struct state *s, unsigned e) { return (char *)s->mem + el_at[e]; }

static int el_param(const struct mod_desc *d, const char *name)
{
    unsigned i;
    for (i = 0; i < d->nparams; i++)
        if (!strcmp(d->params[i].name, name))
            return (int)i;
    return -1;
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    unsigned e;
    if (i >= NP)
        return;
    s->p[i] = v;
    if (i == P_LOW || i == P_HIGH)
        wx_cut_set(&s->cut, s->p[P_LOW], s->p[P_HIGH]);
    for (e = 0; e < NE; e++)
        if (s->idx[i][e] >= 0)
            els[e]->set_param(el_mem(s, e), (unsigned)s->idx[i][e], i == P_WIDTH ? v * s->width_def[e] / 100 : v);
}

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;
    unsigned i, e;
    for (e = 0; e < NE; e++) {
        int w = el_param(els[e], "width");
        if (els[e]->state_size > (uint32_t)(el_at[e + 1] - el_at[e]) || !els[e]->create(el_mem(s, e), host))
            return 0;
        s->width_def[e] = w >= 0 ? els[e]->params[w].def : 100;
    }
    for (i = 0; i < NP; i++)
        for (e = 0; e < NE; e++)
            s->idx[i][e] = (int8_t)(fwd[i].e == e || fwd[i].e == ALL ? el_param(els[e], fwd[i].name) : -1);
    for (i = 0; i < NP; i++)
        set_param(s, i, params[i].def);
    for (e = 0; e < NE; e++)
        s->g[e] = s->p[P_WIND + e] * 0.01f;
    return 1;
}

static void render(void *mem, float *restrict left, float *restrict right, unsigned n)
{
    struct state *s = mem;
    float tl[MOD_BLOCK], tr[MOD_BLOCK];
    unsigned e, i, ran = 0;
    memset(left, 0, n * sizeof *left), memset(right, 0, n * sizeof *right);
    for (e = 0; e < NE; e++) {
        float g0 = s->g[e], g1 = s->p[P_WIND + e] * 0.01f;
        if (g0 <= 0 && g1 <= 0)
            continue;                       /* off: not run (it picks up where it was when turned up) */
        els[e]->render(el_mem(s, e), tl, tr, n);
        ran++;
        if (g0 == g1)
            for (i = 0; i < n; i++)
                left[i] += g1 * tl[i], right[i] += g1 * tr[i];
        else {                              /* a level moved: across the block, no step */
            float g = g0, dg = (g1 - g0) / (float)n;
            for (i = 0; i < n; i++)
                g += dg, left[i] += g * tl[i], right[i] += g * tr[i];
        }
        s->g[e] = g1;
    }
    wx_cut_run(&s->cut, left, right, n);
    if (ran > 1)                            /* one alone is under its own ceiling already (a second */
        wx_ceiling_block(left, right, n);   /* would bend its loudest pops again) */
}

static void note_on(void *mem, unsigned note, unsigned vel)
{
    struct state *s = mem;
    unsigned e;
    for (e = 0; e < NE; e++)
        els[e]->note_on(el_mem(s, e), note, vel);
}

static void note_off(void *mem, unsigned note)
{
    struct state *s = mem;
    unsigned e;
    for (e = 0; e < NE; e++)
        els[e]->note_off(el_mem(s, e), note);
}

static void expr(void *mem, int note, unsigned kind, float value)
{
    struct state *s = mem;
    unsigned e;
    for (e = 0; e < NE; e++)
        if (els[e]->expr)
            els[e]->expr(el_mem(s, e), note, kind, value);
}

/* Four pages (the budget is five, the user 2026-11-18; there were six): rain, surf and fire have
 * three knobs each, so they share a pick page (msdk/module.h 2.1): encoder 1 the element, 2-4 its
 * knobs. Wind has four, so it keeps its own. */
static const uint8_t page_map[4 * 4] = {
    P_WIND, P_RAIN, P_SURF, P_FIRE,
    P_STRENGTH, P_GUSTS, P_WHISTLE, P_RUMBLE,
    P_ELEMENT, P_AMOUNT, P_DROPS, P_WATER,          /* (knobs 2-4: the pick's) */
    P_LOW, P_HIGH, P_WIDTH, P_SWELL,
};
static const char *const page_names[4] = { "mix", "wind", "water & fire", "out" };
static const uint8_t element_map[3 * 3] = {
    P_AMOUNT, P_DROPS, P_WATER,  P_WAVES, P_SEA, P_FOAM,  P_CRACKLE, P_POPS, P_ROAR,
};
static const struct mod_pick picks[1] = { { 2, P_ELEMENT, 3, 1, element_map, 0, 0 } };

static const char *label(unsigned i, float x)
{
    static const char *const names[3] = { "rain", "surf", "fire" };
    int v = (int)(x + 0.5f);
    return i == P_ELEMENT && v >= 0 && v < 3 ? names[v] : 0;
}

/* abi 15: the share of the measured cost (COSTS.CFG's weather row: all four on) the elements
 * turned up need, in thousandths: each element's peak alone on the unit over all four's, one
 * note stirring (tools/scenarios/archive/weather_cost.py, 2026-11-11: all four 21.2 %, wind 5.2, rain
 * 9.9, surf 7.1, fire 6.5). Peaks don't add (each element's come in other blocks), so one
 * element is right, and two or three are over rather than under: the cost line never flatters. */
static unsigned cost(const void *mem)
{
    static const unsigned share[NE] = { 245, 467, 335, 307 };
    const struct state *s = mem;
    unsigned e, k = 0;
    for (e = 0; e < NE; e++)
        if (s->p[P_WIND + e] > 0)
            k += share[e];
    return k == 0 ? 1 : k > 1000 ? 1000 : k;     /* (none on: nothing to speak of, not "all") */
}

const struct mod_desc module_desc = {
    MOD_MAGIC, MOD_ABI, MOD_ENGINE, "weather", "ELZ_1 platform", "MIT",
    sizeof(struct state), NP, params,
    create, set_param, note_on, note_off, render, 0, 0, 0,
    0, MOD_F_DRONE, 0, label, 0,
    "Weather with no notes: wind, rain, surf and fire, each its own level (0 is off and costs nothing). A key stirs them.",
    expr, 0, 0,
    4, page_map, page_names,
    0, 0, 0,
    0, cost,
    0, { 0, 0, 0, 0, 0 }, 0, 0, 0,
    1, picks,
};
