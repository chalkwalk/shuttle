/* tremolo: an amplitude LFO effect. SPDX-License-Identifier: MIT */
#include <math.h>
#include "module.h"

enum { P_RATE, P_DEPTH, NP };

static const struct mod_param params[NP] = {
    { "rate",  "Hz", 0.1f, 20, 5, MOD_EXP },
    { "depth", "%",  0, 100, 50,  MOD_LIN },
};

struct state {
    float p[NP];
    float phase;
};

static int create(void *mem, const struct mod_host *host)
{
    struct state *s = mem;                  /* zeroed by the host */
    unsigned i;
    (void)host;
    for (i = 0; i < NP; i++)
        s->p[i] = params[i].def;
    return 1;
}

static void set_param(void *mem, unsigned i, float v)
{
    struct state *s = mem;
    if (i < NP)
        s->p[i] = v;
}

static void process(void *mem, float *left, float *right, unsigned n)
{
    struct state *s = mem;
    float inc = s->p[P_RATE] / MOD_RATE, depth = s->p[P_DEPTH] / 100.0f;
    unsigned i;
    for (i = 0; i < n; i++) {
        float g = 1.0f - depth * 0.5f * (1.0f + sinf(6.2831853f * s->phase));
        left[i] *= g;
        right[i] *= g;
        if ((s->phase += inc) >= 1.0f)
            s->phase -= 1.0f;
    }
}

/* The pages (docs/design/2026-12-06-module-pages-design.md): the stage's order, play */
static const uint8_t page_map[1 * 4] = {
    0, 1, MOD_PAGE_NONE, MOD_PAGE_NONE,   /* rate, depth */
};
static const char *const page_names[1] = { "play" };

const struct mod_desc module_desc = {     /* fields by name: the rest are 0, "none" */
    .magic = MOD_MAGIC, .abi = MOD_ABI, .kind = MOD_EFFECT,
    .name = "tremolo", .author = "your name", .licence = "MIT",
    .state_size = sizeof(struct state), .nparams = NP, .params = params,
    .create = create, .set_param = set_param, .process = process,
    .info = "The volume swung by an LFO: rate and depth. The template to copy (modules/tremolo).",
    .npages = 1, .page_map = page_map, .page_names = page_names,
};
