/* modcheck: every module (or those named) through the checks any module must pass, whoever wrote
 * it (docs/SUCCESS.md, "the platform others grow"). Linked with the modules as deskrack is.
 *
 *   work/host/modcheck [NAME...]          (make modcheck)
 *
 * FAIL (exit 1): a descriptor out of shape (magic, abi, name, parameters' ranges and pages),
 * create() refusing, output that isn't finite or runs away (|x| > 16) at the defaults, at every
 * parameter's minimum and at every maximum, MIDI out that isn't MIDI. WARN: an engine (not a
 * drone) still sounding 4 s after its notes end, an effect still sounding 6 s after its input,
 * labels over Shuttle's six letters, a parameter on no page, subnormal output, no licence. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
#include "deskrack_mods.h"
#include "../../tools/hostfont.h"

#define RATE        48000
#define BLOCK       64
#define MAX_VALUES  208                     /* Shuttle's (app/main.c) */

static int fails, warns;
static const char *cur;
#define FAIL(...) do { printf("FAIL %-10s ", cur); printf(__VA_ARGS__); putchar('\n'); fails++; } while (0)
#define WARN(...) do { printf("warn %-10s ", cur); printf(__VA_ARGS__); putchar('\n'); warns++; } while (0)

static unsigned midi_bad, midi_n;
static void midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    (void)ctx;
    midi_n++;
    if (st < 0x80 || st > 0xFF || d1 > 127 || d2 > 127)
        midi_bad++;
}
static void param_out(void *ctx, unsigned p, float v) { (void)ctx, (void)p, (void)v; }
static uint32_t millis(void) { return 0; }
static void logline(const char *s) { (void)s; }
static void *shared_mem[64];
static uint32_t shared_size[64];
static unsigned mod_index;
static void *shared(void *ctx, uint32_t size)
{
    (void)ctx;
    if (!shared_mem[mod_index])
        shared_mem[mod_index] = calloc(1, size), shared_size[mod_index] = size;
    return shared_size[mod_index] == size ? shared_mem[mod_index] : 0;
}
static struct mod_time timeline = { 1, 0, 1250, 96, 4, 4, 0, 0 };
static const struct mod_host host = { MOD_ABI, RATE, millis, logline, midi_out, 0, param_out, &timeline, 0x12345678u, shared };

static float L[BLOCK], R[BLOCK];
struct sound { int finite; float peak, tail_rms; unsigned subnormal; };

static void look(struct sound *s, int tail)
{
    unsigned i;
    for (i = 0; i < BLOCK; i++) {
        float x[2] = { L[i], R[i] };
        unsigned c;
        for (c = 0; c < 2; c++) {
            if (!isfinite(x[c]))
                s->finite = 0;
            else {
                if (fabsf(x[c]) > s->peak)
                    s->peak = fabsf(x[c]);
                if (x[c] != 0 && fabsf(x[c]) < 1.17549435e-38f)
                    s->subnormal++;
                if (tail)
                    s->tail_rms += x[c] * x[c];
            }
        }
    }
}

static void *make(const struct mod_desc *d)
{
    void *m = aligned_alloc(16, (d->state_size + 15) & ~15u);
    if (!m)
        return 0;
    memset(m, 0, d->state_size);
    if (!d->create(m, &host)) {
        free(m);
        return 0;
    }
    return m;
}

static void set_all(const struct mod_desc *d, void *m, int which)
{
    unsigned i;
    for (i = 0; i < d->nparams; i++)
        d->set_param(m, i, which < 0 ? d->params[i].min : which > 0 ? d->params[i].max : d->params[i].def);
}

/* One run: notes (engines, MIDI) or noise (effects) for 1 s, then nothing for `rest` s. */
static struct sound run(const struct mod_desc *d, void *m, float rest)
{
    static const unsigned notes[] = { 48, 60, 64, 67 };
    struct sound s = { 1, 0, 0, 0 };
    unsigned b, i, nb = (unsigned)((1 + rest) * RATE / BLOCK), on = RATE / BLOCK, tail = nb - RATE / 4 / BLOCK;
    uint32_t rng = 1;
    for (b = 0; b < nb; b++) {
        if (b == 0)
            for (i = 0; i < 4; i++) {
                if (d->kind == MOD_ENGINE && d->note_on)
                    d->note_on(m, notes[i], 100);
                if (d->kind == MOD_MIDI && d->midi_in)
                    d->midi_in(m, 0x90, notes[i], 100);
            }
        if (b == on)
            for (i = 0; i < 4; i++) {
                if (d->kind == MOD_ENGINE && d->note_off)
                    d->note_off(m, notes[i]);
                if (d->kind == MOD_MIDI && d->midi_in)
                    d->midi_in(m, 0x80, notes[i], 0);
            }
        timeline.pos = b * BLOCK / 1250;
        if (d->kind == MOD_ENGINE && d->render)
            d->render(m, L, R, BLOCK);
        else if (d->kind == MOD_EFFECT && d->process) {
            for (i = 0; i < BLOCK; i++) {
                rng = rng * 1664525u + 1013904223u;
                L[i] = R[i] = b < on ? ((int32_t)rng >> 8) * (0.5f / 8388608.0f) : 0;
            }
            d->process(m, L, R, BLOCK);
        } else {
            memset(L, 0, sizeof L), memset(R, 0, sizeof R);
            if (d->tick)
                d->tick(m, BLOCK);
        }
        look(&s, b >= tail);
    }
    s.tail_rms = sqrtf(s.tail_rms / ((nb - tail) * BLOCK * 2.0f));
    return s;
}

static void check(const struct mod_desc *d)
{
    unsigned i, k;
    static const char *const how[3] = { "minimums", "defaults", "maximums" };
    cur = d->name[0] ? d->name : "?";
    if (d->magic != MOD_MAGIC)
        FAIL("magic %08x", (unsigned)d->magic);
    if (d->abi < MOD_ABI_MIN || d->abi > MOD_ABI)
        FAIL("abi %u (this host: %u-%u)", (unsigned)d->abi, MOD_ABI_MIN, MOD_ABI);
    if (!d->name[0] || memchr(d->name, 0, sizeof d->name) == 0)
        FAIL("name empty or not ended");
    if (d->kind != MOD_ENGINE && d->kind != MOD_EFFECT && d->kind != MOD_MIDI)
        FAIL("kind %u", (unsigned)d->kind);
    if (!d->licence[0])
        WARN("no licence");
    if (d->nparams > MAX_VALUES)
        FAIL("%u parameters, Shuttle keeps %u", (unsigned)d->nparams, MAX_VALUES);
    if (!d->create || !d->set_param)
        FAIL("no create or set_param");
    if (d->kind == MOD_ENGINE && (!d->note_on || !d->note_off || !d->render))
        FAIL("an engine without note_on, note_off or render");
    if (d->kind == MOD_EFFECT && !d->process)
        FAIL("an effect without process");
    if (d->kind == MOD_MIDI && !d->midi_in)
        FAIL("a MIDI module without midi_in");
    for (i = 0; i < d->nparams; i++) {
        const struct mod_param *p = &d->params[i];
        if (!p->name[0] || !memchr(p->name, 0, sizeof p->name))
            FAIL("parameter %u: name empty or not ended", i);
        if (memchr(p->name, '|', strnlen(p->name, sizeof p->name)))
            FAIL("%s: a '|' in the name (songs keep values by name, '|' between them)", p->name);
        for (k = 0; k < i; k++)
            if (!strncmp(d->params[k].name, p->name, sizeof p->name))
                FAIL("%s: two parameters of that name (songs keep values by name)", p->name);
        if (!(p->min <= p->def && p->def <= p->max))
            FAIL("%s: default %g outside %g..%g", p->name, p->def, p->min, p->max);
        if (p->curve == MOD_EXP && !(p->min > 0) && strcmp(p->unit, "ms") && strcmp(p->unit, "s"))
            FAIL("%s: exponential from %g (must be > 0; a time in ms or s may start at 0)", p->name, p->min);
        if ((p->flags & ~0xFu))
            FAIL("%s: flags 0x%x (MOD_P_HOLD, HIDDEN, NO_GLIDE, NO_STATE only)", p->name, (unsigned)p->flags);
        if ((p->flags & MOD_P_HOLD) && !(p->curve == MOD_INT && p->min == 0 && p->max == 1))
            FAIL("%s: a hold is 0 or 1 (MOD_INT)", p->name);
        if ((p->flags & MOD_P_HIDDEN) && !(d->npages && d->page_map))
            FAIL("%s: hidden, with no page map to leave it off", p->name);
        if (d->label) {
            float v[3] = { p->min, p->def, p->max };
            for (k = 0; k < 3; k++) {
                const char *t = d->label(i, v[k]);
                if (t && strlen(t) > 6) {
                    WARN("%s: label \"%s\" at %g is over six letters", p->name, t, v[k]);
                    break;
                }
            }
        }
    }
    if (d->npages) {
        static unsigned char seen[MAX_VALUES + 1];
        memset(seen, 0, sizeof seen);
        for (i = 0; i < 4 * d->npages; i++)
            if (d->page_map[i] != MOD_PAGE_NONE) {
                if (d->page_map[i] >= d->nparams)
                    FAIL("page %u knob %u: parameter %u of %u", i / 4, i % 4, d->page_map[i], (unsigned)d->nparams);
                else if ((d->params[d->page_map[i]].flags & MOD_P_HIDDEN))
                    FAIL("%s: hidden, on page %u", d->params[d->page_map[i]].name, i / 4);
                else
                    seen[d->page_map[i]] = 1;
            }
        if (d->abi >= 0x204u && d->ntables) {   /* tables (2.4): inside the pages, named, apart */
            unsigned k, j;
            if (!d->tables)
                FAIL("ntables %u and no tables", (unsigned)d->ntables);
            for (k = 0; d->tables && k < d->ntables; k++) {
                const struct mod_table *t = &d->tables[k];
                if (!t->rows || t->first + t->rows > d->npages || !t->name || !t->name[0])
                    FAIL("table %u: pages %u + %u of %u, or no name", k, t->first, t->rows, (unsigned)d->npages);
                for (j = 0; j < k; j++)
                    if (t->first < d->tables[j].first + d->tables[j].rows && d->tables[j].first < t->first + t->rows)
                        FAIL("tables %u and %u overlap", j, k);
                if (t->name && strlen(t->name) > 6)
                    FAIL("table %u: '%s' over six letters (the tab)", k, t->name);
            }
        }
        if (d->abi >= 0x201 && d->npicks) {  /* pick pages (2.1): a chooser on its page's first knob, */
            unsigned k;                     /* MOD_INT 0 .. n-1; what they reach in range */
            if (!d->picks)
                FAIL("npicks %u and no picks", (unsigned)d->npicks);
            for (k = 0; d->picks && k < d->npicks; k++) {
                const struct mod_pick *pk = &d->picks[k];
                if (pk->page >= d->npages || pk->param >= d->nparams || !pk->n || !pk->map
                        || d->page_map[4 * pk->page] != pk->param)
                    FAIL("pick %u: page %u, chooser %u not its first knob", k, pk->page, pk->param);
                else if (d->params[pk->param].curve != MOD_INT || d->params[pk->param].min != 0
                        || d->params[pk->param].max != pk->n - 1)
                    FAIL("pick %u: %s is not MOD_INT 0..%u", k, d->params[pk->param].name, pk->n - 1u);
                else
                    for (i = 0; i < 3u * pk->n; i++) {
                        unsigned e = pk->map[i];
                        if (e < d->nparams)
                            seen[e] = 1;
                        else if (e != MOD_PAGE_NONE && (e != MOD_PICK_ALL || i < 3))
                            FAIL("pick %u choice %u knob %u: parameter %u", k, i / 3, i % 3 + 2, e);
                    }
            }
        }
        for (i = 0; i < d->nparams && i < MAX_VALUES; i++)
            if (!seen[i] && !((d->params[i].flags & MOD_P_HIDDEN))) {
                WARN("%s is on no page", d->params[i].name);
                break;
            }
    }
    if (fails || !d->create || !d->set_param)
        return;
    for (k = 0; k < 3; k++) {
        void *m = make(d);
        struct sound s;
        float rest = d->kind == MOD_EFFECT ? 6.0f : 4.0f;
        if (!m) {
            FAIL("create() refused (%u bytes)", (unsigned)d->state_size);
            return;
        }
        midi_bad = 0;
        set_all(d, m, (int)k - 1);
        s = run(d, m, rest);
        if (!s.finite)
            FAIL("not finite at the %s", how[k]);
        else if (s.peak > 16)
            FAIL("peak %.1f at the %s", s.peak, how[k]);
        if (midi_bad)
            FAIL("%u MIDI messages out of range at the %s", midi_bad, how[k]);
        if (s.subnormal)
            WARN("%u subnormal samples at the %s", s.subnormal, how[k]);
        if (k == 1 && d->kind != MOD_MIDI && !(d->flags & MOD_F_DRONE) && s.finite && s.tail_rms > 1e-3f)
            WARN("still sounding %.0f s after the %s end: %.1f dB", rest, d->kind == MOD_EFFECT ? "input's" : "notes'",
                 20 * log10f(s.tail_rms));
        free(m);
    }
    if (d->kind == MOD_ENGINE && d->render) {   /* rendered in parts (21 + 43 frames): Shuttle may one day */
        void *m1 = make(d), *m2 = make(d);      /* split a block at a note inside it (period 18's strum
                                                 * question); for now a warning, not a fail */
        static float l2[BLOCK], r2[BLOCK];
        double e1 = 0, e2 = 0;
        unsigned b, j, ok = 1;
        if (m1 && m2) {
            set_all(d, m1, 0), set_all(d, m2, 0);
            for (j = 0; j < 4; j++)
                d->note_on(m1, 48 + 7 * j, 100), d->note_on(m2, 48 + 7 * j, 100);
            for (b = 0; b < RATE / 2 / BLOCK; b++) {
                d->render(m1, L, R, BLOCK);
                d->render(m2, l2, r2, 21), d->render(m2, l2 + 21, r2 + 21, BLOCK - 21);
                for (j = 0; j < BLOCK; j++) {
                    ok &= isfinite(l2[j]) && isfinite(r2[j]) && fabsf(l2[j]) < 16 && fabsf(r2[j]) < 16;
                    e1 += L[j] * L[j] + R[j] * R[j], e2 += l2[j] * l2[j] + r2[j] * r2[j];
                }
            }
            if (!ok)
                WARN("rendered in parts (21 + 43): not finite or too loud");
            else if (e1 > 1e-6 && (e2 < e1 * 0.5 || e2 > e1 * 2))
                WARN("rendered in parts (21 + 43): %.1f dB from whole blocks", 10 * log10(e2 / e1));
        }
        free(m1), free(m2);
    }
}

int main(int argc, char **argv)
{
    unsigned i, checked = 0;
    host_gm_font(0);                        /* gm with the font a release ships (ELZ_GM_FNT=none: without) */
    if (argc == 2 && !strcmp(argv[1], "--pages")) {    /* for tools/budget.py: each module's pages (tabs) */
        for (i = 0; i < NMODS; i++) {                  /* of four knobs (no map: four a page, the */
            const struct mod_desc *d = mods[i];        /* parameters not hidden, in order) */
            unsigned n = 0, k;
            if (d->npages && d->page_map) {
                n = d->npages;
                if (d->abi >= 0x204u && d->tables)     /* a table is one tab (2.4): its rows */
                    for (k = 0; k < d->ntables; k++)   /* are walked, not remembered */
                        n -= d->tables[k].rows > 1 ? d->tables[k].rows - 1u : 0;
            } else {
                for (k = 0; k < d->nparams; k++)
                    n += !(d->params[k].flags & MOD_P_HIDDEN);
                n = (n + 3) / 4;
            }
            if (d->abi >= 0x202u && d->flags & MOD_F_SAMPLES)
                n++;                                   /* Shuttle's SOURCE page */
            printf("pages %s %u\n", d->name, n);
        }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--depth")) {    /* for tools/depth.py: where each parameter */
        for (i = 0; i < NMODS; i++) {                  /* is: "depth MODULE PAGE CHOICE NAME" (page */
            const struct mod_desc *d = mods[i];        /* from 1, -1 off the pages; choice: a pick */
            unsigned k, c, j, seen[256] = { 0 };       /* page's, from 0, or -1) */
            if (d->abi >= 0x201)
                for (k = 0; k < d->npicks; k++) {
                    const struct mod_pick *pk = &d->picks[k];
                    for (c = 0; c < pk->n; c++)
                        for (j = 0; j < 3; j++) {
                            unsigned q = pk->map[3 * c + j];
                            if (q < d->nparams && !seen[q])
                                seen[q] = 1, printf("depth %s %u %u %s\n", d->name, pk->page + 1, c, d->params[q].name);
                        }
                }
            if (d->npages && d->page_map) {
                for (k = 0; k < 4 * d->npages; k++) {
                    unsigned q = d->page_map[k];
                    if (q < d->nparams && !seen[q])
                        seen[q] = 1, printf("depth %s %u -1 %s\n", d->name, k / 4 + 1, d->params[q].name);
                }
            } else
                for (k = j = 0; k < d->nparams; k++)
                    if (!(d->params[k].flags & MOD_P_HIDDEN))
                        seen[k] = 1, printf("depth %s %u -1 %s\n", d->name, j / 4 + 1, d->params[k].name), j++;
            for (k = 0; k < d->nparams; k++)
                if (!seen[k])
                    printf("depth %s -1 -1 %s\n", d->name, d->params[k].name);
        }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--page1")) {    /* each module's first four knobs (PLAN 4.2): */
        for (i = 0; i < NMODS; i++) {                  /* the four most playable, by the author */
            const struct mod_desc *d = mods[i];
            unsigned k, n;
            printf("%-10s %-5s", d->name, d->kind == MOD_ENGINE ? "voice" : d->kind == MOD_EFFECT ? "fx" : "midi");
            if (d->npages && d->page_map)
                for (n = 0; n < 4; n++)
                    k = d->page_map[n], printf(" | %s", k == MOD_PAGE_NONE ? "-" : d->params[k].name);
            else
                for (k = n = 0; k < d->nparams && n < 4; k++)
                    if (!(d->params[k].flags & MOD_P_HIDDEN))
                        printf(" | %s", d->params[k].name), n++;
            printf("\n");
        }
        return 0;
    }
    for (i = 0; i < NMODS; i++) {
        int a, want = argc < 2;
        for (a = 1; a < argc; a++)
            want |= !strcmp(argv[a], mods[i]->name);
        if (!want)
            continue;
        int before = fails;
        mod_index = i;
        check(mods[i]);
        if (fails == before)
            printf("ok   %s\n", mods[i]->name);
        checked++;
    }
    printf("%u modules: %d failed, %d warnings\n", checked, fails, warns);
    return fails != 0 || !checked;
}
