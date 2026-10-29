/* Shuttle on the computer: app's chain (SOURCE -> MIDI FX -> VOICE -> FX A -> FX B -> MIX) with
 * every module in modules/ compiled in for the host, played from held notes or a MIDI file,
 * written to a WAV file. For trying modules and patches without the unit; the sound is the
 * unit's but for float rounding (the unit runs the same C, built by TI's compiler).
 *
 *   make deskrack     builds work/host/deskrack
 *
 *   deskrack [options] OUT.WAV
 *     -p FILE          a patch (PATCH/Pnn.CFG or SHUTTLE.CFG from the unit's disk)
 *     -s SLOT=NAME     a module in a slot: source, voice, fxa, fxb, mfx (the MIDI effect,
 *                      after the source; or 0-4)
 *     -v SLOT.PARAM=V  a parameter, by its name as the screen shows it ("voice.cutoff=900";
 *                      "mix.tempo=100" for MIX's own); not clamped, so "nan" tests the
 *                      NaN restart (a patch file's values are clamped, as Shuttle does)
 *     -n NOTES         held notes, comma-separated MIDI numbers (default 60,64,67)
 *     -m FILE.mid      play a MIDI file (format 0 or 1) instead
 *     -t SECONDS       how long the notes are held (2), or the MIDI file's end
 *     -l SECONDS       the length of the WAV (held time + 2)
 *     -L               list the modules and their parameters
 *     -C               docs/CATALOGUE.md: the same with what each does, in Markdown
 *
 * The clock is Shuttle's internal one at MIX's tempo, running from the start. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "module.h"
#include "clock.h"
#include "voices.h"
#include "deskrack_mods.h"                  /* generated: the modules' descriptors */
#include "../tools/hostfont.h"               /* gm's font: $ELZ_GM_FNT, else ours (work/gm/tiny/GM.FNT) */

#define BLOCK           MOD_BLOCK
enum { S_MIDI, S_ENGINE, S_FX1, S_FX2, S_MFX, NSLOTS };
static const unsigned slot_kind[NSLOTS] = { MOD_MIDI, MOD_ENGINE, MOD_EFFECT, MOD_EFFECT, MOD_MIDI };
static const char *const slot_name[NSLOTS] = { "source", "voice", "fxa", "fxb", "mfx" };
#define MFX_BYPASS      (1u << 5)           /* as Shuttle's: bits 0-4 the stages, then the MIDI effect */

/* MIX, as app/main.c's (the clock settings are left out: the clock is internal) */
enum { X_MASTER, X_VOICES, X_TEMPO, X_CLOCK, X_SRC, X_VOICE, X_FXA, X_FXB, X_PPQN_IN, X_CLK_OUT,
       X_PPQN_OUT, X_METER, X_UNIT, NMIX };
static const struct mod_param mix_params[NMIX] = {
    { "master", "%", 0, 100, 80, MOD_LIN }, { "voices", "", 1, VOICES_MAX, 4, MOD_INT },
    { "tempo", "BPM", 30, 300, 120, MOD_INT }, { "clock", "", 0, 2, 0, MOD_INT },
    { "src vel", "%", 0, 100, 100, MOD_LIN }, { "voice", "%", 0, 100, 100, MOD_LIN },
    { "fx a", "%", 0, 100, 100, MOD_LIN }, { "fx b", "%", 0, 100, 100, MOD_LIN },
    { "sync in", "ppq", 1, 24, 2, MOD_INT }, { "clk out", "", 0, 3, 0, MOD_INT },
    { "sync out", "ppq", 1, 24, 2, MOD_INT }, { "meter", "", 1, 16, 4, MOD_INT }, { "unit", "", 0, 1, 0, MOD_INT },
};
static float mix[NMIX];
static unsigned bypass;

#define MAX_VALUES      208                 /* as app/main.c: seq has 202 (it was 32: the rest lost) */
static struct slot {
    const struct mod_desc *desc;
    void *mem;
    float value[MAX_VALUES];
    unsigned nvalues;
} slots[NSLOTS];
static void *vmem[VOICES_MAX];
static unsigned ninst;
static struct voices vs;
static uint32_t frames;

static void die(const char *fmt, const char *s)
{
    fprintf(stderr, "deskrack: ");
    fprintf(stderr, fmt, s);
    fputc('\n', stderr);
    exit(1);
}

static const struct mod_desc *find_mod(const char *name)
{
    unsigned i;
    for (i = 0; i < NMODS; i++)
        if (!strcasecmp(mods[i]->name, name))
            return mods[i];
    return 0;
}

static int slot_index(const char *s)
{
    unsigned i;
    for (i = 0; i < NSLOTS; i++)
        if (!strcasecmp(s, slot_name[i]) || (s[0] == '0' + (int)i && !s[1]))
            return i;
    return -1;
}

/* --- the host side of the module interface, as Shuttle's --- */
static void route(uint8_t st, uint8_t d1, uint8_t d2);
static uint32_t host_millis(void) { return frames / 48; }
static void host_log(const char *s) { fprintf(stderr, "log: %s\n", s); }
static void mfx_input(uint8_t st, uint8_t d1, uint8_t d2);
static void host_midi_out(void *ctx, unsigned st, unsigned d1, unsigned d2)
{
    if (ctx == (void *)&slots[S_MIDI])      /* the source's: through the MIDI effect */
        mfx_input(st & 0xFF, d1 & 0x7F, d2 & 0x7F);
    else
        route(st & 0xFF, d1 & 0x7F, d2 & 0x7F);
}
static void host_param_out(void *ctx, unsigned i, float v)
{
    struct slot *sl = ctx;
    if (sl && sl->desc && i < sl->nvalues)
        sl->value[i] = v;
}
static struct mod_time host_time;
/* mod_host.shared, as Shuttle's: one block a module, zeroed the first time, 0 if another size */
static void *host_shared(void *ctx, uint32_t size)
{
    static const struct mod_desc *who[64];
    static void *mem[64];
    static uint32_t sz[64];
    const struct mod_desc *d = ((struct slot *)ctx)->desc;
    unsigned i;
    for (i = 0; i < 64 && who[i] && who[i] != d; i++)
        ;
    if (i == 64)
        return 0;
    if (!who[i]) {
        if (!(mem[i] = calloc(1, size)))
            return 0;
        who[i] = d, sz[i] = size;
    }
    return sz[i] == size ? mem[i] : 0;
}
#define HOST(s)         { MOD_ABI, MOD_RATE, host_millis, host_log, host_midi_out, (void *)&slots[s], host_param_out, \
                          &host_time, 0, host_shared }
static const struct mod_host hosts[NSLOTS] = { HOST(0), HOST(1), HOST(2), HOST(3), HOST(4) };
static const struct mod_host *host_for(unsigned s) { return &hosts[s]; }

static void route(uint8_t st, uint8_t d1, uint8_t d2)
{
    struct slot *e = &slots[S_ENGINE];
    unsigned i, type = st & 0xF0;
    if (!e->mem)
        return;
    if (!(e->desc->flags & MOD_F_MONO) && (type == 0x80 || type == 0x90)) {
        /* a polyphonic engine has its own voices: every note goes to it as it is */
        if (type == 0x90 && d2)
            e->desc->note_on(e->mem, d1, d2);
        else
            e->desc->note_off(e->mem, d1);
    } else if (type == 0x90 && d2) {
        int ended;
        unsigned v = voices_on(&vs, d1, &ended);
        if (ended >= 0)
            e->desc->note_off(vmem[v], ended);
        e->desc->note_on(vmem[v], d1, d2);
    } else if (type == 0x80 || type == 0x90) {
        int v = voices_off(&vs, d1);
        if (v >= 0)
            e->desc->note_off(vmem[v], d1);
    } else if (type == 0xB0) {
        for (i = 0; i < ninst; i++)
            if (e->desc->cc)
                e->desc->cc(vmem[i], d1, d2);
        for (i = S_FX1; i <= S_FX2; i++)
            if (slots[i].mem && slots[i].desc->cc)
                slots[i].desc->cc(slots[i].mem, d1, d2);
    }
}

static void mfx_input(uint8_t st, uint8_t d1, uint8_t d2)
{
    struct slot *m = &slots[S_MFX];
    if (m->mem && m->desc->midi_in && !(bypass & MFX_BYPASS))
        m->desc->midi_in(m->mem, st, d1, d2);
    else
        route(st, d1, d2);
}

static void midi_input(uint8_t st, uint8_t d1, uint8_t d2)
{
    struct slot *m = &slots[S_MIDI];
    if ((st & 0xF0) == 0x90 && d2) {
        unsigned v = (unsigned)(d2 * mix[X_SRC] / 100.0f + 0.5f);
        d2 = v < 1 ? 1 : v > 127 ? 127 : v;
    }
    if (m->mem && m->desc->midi_in && !(bypass >> S_MIDI & 1))
        m->desc->midi_in(m->mem, st, d1, d2);
    else
        mfx_input(st, d1, d2);
}

static void *instance(const struct mod_desc *d, const struct mod_host *h)
{
    void *m = aligned_alloc(16, (d->state_size + 15) & ~15u);
    if (!m)
        die("%s: out of memory", d->name);
    memset(m, 0, d->state_size);
    return d->create(m, h) ? m : (free(m), (void *)0);
}

static void slot_set(unsigned s, unsigned i, float v)
{
    unsigned k;
    if (s == S_ENGINE)
        for (k = 0; k < ninst; k++)
            slots[s].desc->set_param(vmem[k], i, v);
    else
        slots[s].desc->set_param(slots[s].mem, i, v);
}

/* As Shuttle: a block with a NaN or infinity re-creates that module in place */
static int block_ok(const float *l, const float *r)
{
    float s = 0;
    unsigned i;
    for (i = 0; i < BLOCK; i++)
        s += l[i] + r[i];
    return s - s == 0;
}

static unsigned revived;

static void slot_revive(unsigned s)
{
    struct slot *sl = &slots[s];
    unsigned k, i, n = s == S_ENGINE ? ninst : 1;
    for (k = 0; k < n; k++) {
        void *m = s == S_ENGINE ? vmem[k] : sl->mem;
        memset(m, 0, sl->desc->state_size);
        if (!sl->desc->create(m, host_for(s))) {
            fprintf(stderr, "%s: NaN, stopped\n", sl->desc->name);
            sl->mem = 0;
            if (s == S_ENGINE)
                ninst = 0;
            return;
        }
    }
    if (s == S_ENGINE)
        voices_reset(&vs, ninst);
    for (i = 0; i < sl->nvalues; i++)
        slot_set(s, i, sl->value[i]);
    if (!revived++)
        fprintf(stderr, "%s: NaN at %.3f s, restarted\n", sl->desc->name, frames / (double)MOD_RATE);
}

static void load_all(void)
{
    unsigned s, i;
    for (s = 0; s < NSLOTS; s++) {
        struct slot *sl = &slots[s];
        if (!sl->desc)
            continue;
        if (sl->desc->kind != slot_kind[s])
            die("%s: not that slot's kind", sl->desc->name);
        if (!(sl->mem = instance(sl->desc, host_for(s))))
            die("%s: create failed", sl->desc->name);
        if (sl->nvalues != sl->desc->nparams) {  /* Shuttle leaves a line's trailing defaults out: */
            unsigned had = sl->nvalues < sl->desc->nparams ? sl->nvalues : 0;   /* keep what it gave */
            sl->nvalues = sl->desc->nparams < MAX_VALUES ? sl->desc->nparams : MAX_VALUES;
            for (i = had; i < sl->nvalues; i++)
                sl->value[i] = sl->desc->params[i].def;
        }
        if (s == S_ENGINE) {
            vmem[0] = sl->mem;
            ninst = 1;
            if (sl->desc->flags & MOD_F_MONO)
                while (ninst < (unsigned)(mix[X_VOICES] + 0.5f) && (vmem[ninst] = instance(sl->desc, host_for(S_ENGINE))))
                    ninst++;
            voices_reset(&vs, ninst);
        }
        for (i = 0; i < sl->nvalues; i++) {
            const struct mod_param *q = &sl->desc->params[i];
            float v = sl->value[i];
            if (!(v >= q->min && v <= q->max))  /* a patch file's: out of range, or NaN (then the default) */
                sl->value[i] = v > q->max ? q->max : v < q->min ? q->min : q->def;
            slot_set(s, i, sl->value[i]);
        }
    }
}

/* A patch file as Shuttle writes it: "M" and MIX's values, "SLOT NAME v1 v2 ...", "B" the
 * bypassed stages; SHUTTLE.CFG's "P n" is skipped. */
static void cfg_load(const char *path)
{
    char line[8192], name[16];             /* a seq's line runs past 2 kB */
    FILE *f = fopen(path, "r");
    unsigned s;
    if (!f)
        die("%s: can't open", path);
    while (fgets(line, sizeof line, f)) {
        char *p = line, *q;
        float *dst;
        unsigned k = 0, max;
        struct slot *sl = 0;
        if (sscanf(p, "B %u", &s) == 1) {
            bypass = s & (0x1F | MFX_BYPASS);
            continue;
        }
        if (*p == 'M') {
            dst = mix, p++, max = NMIX;
        } else {
            if (sscanf(p, "%u %15s", &s, name) != 2 || s >= NSLOTS)
                continue;
            sl = &slots[s];
            if (!(sl->desc = find_mod(name)))
                die("no module %s (deskrack -L lists them)", name);
            p = strchr(p, ' ') + 1 + strlen(name);
            dst = sl->value, max = MAX_VALUES;
        }
        for (; k < max; k++) {
            float v = strtof(p, &q);
            if (q == p)
                break;
            dst[k] = v;
            p = q;
        }
        if (sl)
            sl->nvalues = k;
    }
    fclose(f);
}

/* -v SLOT.PARAM=V, after the modules are loaded */
static void set_named(const char *arg)
{
    char sname[16], pname[16];
    float v;
    unsigned i;
    int s;
    if (sscanf(arg, "%15[^.].%15[^=]=%f", sname, pname, &v) != 3)
        die("-v %s: SLOT.PARAM=VALUE", arg);
    if (!strcasecmp(sname, "mix")) {
        for (i = 0; i < NMIX; i++)
            if (!strcasecmp(mix_params[i].name, pname))
                break;
        if (i == NMIX)
            die("MIX has no %s", pname);
        mix[i] = v;
        return;
    }
    if ((s = slot_index(sname)) < 0 || !slots[s].mem)
        die("-v %s: no module in that slot", arg);
    for (i = 0; i < slots[s].nvalues; i++)
        if (!strcasecmp(slots[s].desc->params[i].name, pname))
            break;
    if (i == slots[s].nvalues)
        die("no parameter %s", pname);
    slots[s].value[i] = v;
    slot_set(s, i, v);
}

/* --- a MIDI file's notes, in frames --- */
struct mev { uint32_t at; uint8_t st, d1, d2; };
static struct mev *mevs;
static unsigned nmevs, cap;

static uint32_t varlen(const uint8_t **p, const uint8_t *e)
{
    uint32_t v = 0;
    while (*p < e) {
        uint8_t b = *(*p)++;
        v = v << 7 | (b & 0x7F);
        if (!(b & 0x80))
            break;
    }
    return v;
}

static int mev_cmp(const void *a, const void *b)
{
    const struct mev *x = a, *y = b;
    return x->at < y->at ? -1 : x->at > y->at ? 1 : 0;
}

/* Tempo changes are taken from wherever they are (format 1 keeps them in track 0) but
 * applied in tick order: first the events in ticks, then ticks to frames by the tempo map. */
static void midi_file(const char *path)
{
    static struct { uint32_t tick, usq; } tempo[256];
    unsigned ntempo = 0, division, ntracks, t, i, k;
    long n;
    uint8_t *buf;
    const uint8_t *p, *e;
    FILE *f = fopen(path, "rb");
    if (!f)
        die("%s: can't open", path);
    fseek(f, 0, SEEK_END), n = ftell(f), fseek(f, 0, SEEK_SET);
    buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n || n < 14 || memcmp(buf, "MThd", 4))
        die("%s: not a MIDI file", path);
    fclose(f);
    ntracks = buf[10] << 8 | buf[11];
    division = buf[12] << 8 | buf[13];
    if (division & 0x8000)
        die("%s: SMPTE time isn't supported", path);
    p = buf + 8 + (buf[4] << 24 | buf[5] << 16 | buf[6] << 8 | buf[7]);
    for (t = 0; t < ntracks && p + 8 <= buf + n; t++) {
        uint32_t len = p[4] << 24 | p[5] << 16 | p[6] << 8 | p[7], tick = 0;
        uint8_t run = 0;
        const uint8_t *q = p + 8;
        e = q + len > buf + n ? buf + n : q + len;
        if (memcmp(p, "MTrk", 4))
            break;
        while (q < e) {
            uint8_t st;
            tick += varlen(&q, e);
            st = *q < 0x80 ? run : *q++;
            if (st == 0xFF) {               /* meta: tempo kept, the rest skipped */
                uint8_t type = *q++;
                uint32_t l = varlen(&q, e);
                if (type == 0x51 && l == 3 && ntempo < 256)
                    tempo[ntempo].tick = tick, tempo[ntempo++].usq = q[0] << 16 | q[1] << 8 | q[2];
                q += l;
            } else if (st == 0xF0 || st == 0xF7) {
                q += varlen(&q, e);
            } else {
                unsigned two = (st & 0xE0) != 0xC0;
                run = st;
                if (nmevs == cap)
                    mevs = realloc(mevs, (cap = cap ? cap * 2 : 1024) * sizeof *mevs);
                mevs[nmevs].at = tick, mevs[nmevs].st = st;
                mevs[nmevs].d1 = q[0], mevs[nmevs].d2 = two ? q[1] : 0;
                nmevs++;
                q += 1 + two;
            }
        }
        p = e;
    }
    /* ticks to frames: each event through the tempo changes before it */
    for (i = 0; i < ntempo; i++)            /* in tick order (an insertion sort: few) */
        for (k = i; k && tempo[k - 1].tick > tempo[k].tick; k--) {
            uint32_t a = tempo[k].tick, b = tempo[k].usq;
            tempo[k].tick = tempo[k - 1].tick, tempo[k].usq = tempo[k - 1].usq;
            tempo[k - 1].tick = a, tempo[k - 1].usq = b;
        }
    for (i = 0; i < nmevs; i++) {
        double sec = 0;
        uint32_t last = 0, usq = 500000, tk = mevs[i].at;
        for (k = 0; k < ntempo && tempo[k].tick <= tk; k++) {
            sec += (double)(tempo[k].tick - last) * usq / 1e6 / division;
            last = tempo[k].tick, usq = tempo[k].usq;
        }
        sec += (double)(tk - last) * usq / 1e6 / division;
        mevs[i].at = (uint32_t)(sec * MOD_RATE + 0.5);
    }
    qsort(mevs, nmevs, sizeof *mevs, mev_cmp);
    free(buf);
}

static void list(void)
{
    static const char *const kind[] = { "", "VOICE", "FX", "SOURCE" };
    unsigned i, k;
    for (i = 0; i < NMODS; i++) {
        const struct mod_desc *d = mods[i];
        printf("%-10s %-6s %-12s %s\n", d->name, kind[d->kind & 3], d->licence, d->author);
        for (k = 0; k < d->nparams; k++)
            printf("    %-12s %g..%g %s (%g)\n", d->params[k].name, d->params[k].min, d->params[k].max,
                   d->params[k].unit, d->params[k].def);
    }
}

/* docs/CATALOGUE.md: every module by stage, what it does, its parameters (and the words a
 * stepped one shows) */
static void catalogue(void)
{
    static const unsigned order[3] = { MOD_MIDI, MOD_ENGINE, MOD_EFFECT };
    static const char *const heading[3] = { "SOURCE and MIDI FX (MIDI modules)", "VOICE (engines)", "INSERT and the sends (effects)" };
    unsigned g, i, k, kk, nk;
    static uint8_t korder[512];
    printf("# Module catalogue\n\nEvery module in `modules/`, by the stage it goes in: what it does (the text Shuttle\n"
           "shows while choosing it) and its parameters, in the order of the encoder pages (four a page;\n"
           "a module's own page map where it has one, \"-\" a knob with nothing on it).\n"
           "Made by `make catalogue` (`deskrack -C`) from the modules themselves; do not edit.\n");
    for (g = 0; g < 3; g++) {
        printf("\n## %s\n", heading[g]);
        for (i = 0; i < NMODS; i++) {
            const struct mod_desc *d = mods[i];
            if (d->kind != order[g])
                continue;
            printf("\n### %s\n\n%s\n\n", d->name, d->info ? d->info : "(no description)");
            if (d->kind == MOD_MIDI)
                printf("- %s\n", d->flags & MOD_F_MFX ? "SOURCE or MIDI FX" : "SOURCE only (it makes its own notes)");
            if (d->flags & MOD_F_MONO)
                printf("- mono: Shuttle runs it as several voices (MIX voices)\n");
            printf("- %s, %s\n", d->licence, d->author);
            {                               /* the order the knobs show them: a page map's, or as listed */
                unsigned n = 0, p, j, mapped = d->npages && d->page_map;
                uint8_t seen[256] = { 0 };
                if (mapped) {
                    printf("- pages:");
                    for (p = 0; p < d->npages; p++) {
                        printf("%s %u-%u", p ? "," : "", n + 1, n + 4);
                        if (d->page_names && d->page_names[p])
                            printf(" %s", d->page_names[p]);
                        for (j = 0; j < 4; j++)
                            if (d->page_map[4 * p + j] < d->nparams && !seen[d->page_map[4 * p + j]])
                                seen[d->page_map[4 * p + j]] = 1, korder[n++] = d->page_map[4 * p + j];
                            else
                                korder[n++] = 255;          /* no knob there */
                    }
                    printf("\n");
                    while (n && korder[n - 1] == 255)   /* (the last page's empty end: not listed) */
                        n--;
                    for (k = 0; k < d->nparams; k++)
                        if (!seen[k])
                            korder[n++] = (uint8_t)(k | 128);   /* off the pages */
                } else
                    for (k = 0; k < d->nparams; k++)
                        korder[n++] = (uint8_t)k;
                nk = n;
            }
            printf("\n| # | parameter | range | default | |\n|---|---|---|---|---|\n");
            for (kk = 0; kk < nk; kk++) {
                const struct mod_param *q;
                char words[400] = "";
                if (korder[kk] == 255) {
                    printf("| %u | - | | | |\n", kk + 1);
                    continue;
                }
                k = korder[kk] & 127;
                q = &d->params[k];
                if (q->curve == MOD_INT && d->label && q->max - q->min <= 24) {
                    int v;
                    for (v = (int)q->min; v <= (int)q->max; v++) {
                        const char *w = d->label(k, (float)v);
                        if (!w)
                            break;
                        snprintf(words + strlen(words), sizeof words - strlen(words), "%s%d %s", v > (int)q->min ? ", " : "", v, w);
                    }
                    if (v <= (int)q->max)
                        words[0] = 0;
                }
                if (korder[kk] & 128)
                    printf("| - | %s | %g..%g%s%s | %g | off the pages %s |\n", q->name, q->min, q->max, *q->unit ? " " : "", q->unit,
                           q->def, words);
                else
                    printf("| %u | %s | %g..%g%s%s | %g | %s |\n", kk + 1, q->name, q->min, q->max, *q->unit ? " " : "", q->unit,
                           q->def, words);
            }
        }
    }
}

static void put16(FILE *f, unsigned v) { fputc(v & 255, f), fputc(v >> 8 & 255, f); }
static void put32(FILE *f, uint32_t v) { put16(f, v & 0xFFFF), put16(f, v >> 16); }

int main(int argc, char **argv)
{
    const char *notes = "60,64,67", *midi = 0, *out = 0, *sets[64];
    double hold = 2, length = -1;
    unsigned nsets = 0, i, s, total, next = 0, nheld = 0, peak_clip = 0;
    uint8_t held[128];
    int16_t *pcm;
    float peak = 0;
    clock_t c0;
    host_gm_font(0);                        /* before any module is made: gm and wavetable read it */
    FILE *f;

    for (i = 0; i < NMIX; i++)
        mix[i] = mix_params[i].def;
    for (i = 1; i < (unsigned)argc; i++) {
        const char *a = argv[i], *v = i + 1 < (unsigned)argc ? argv[i + 1] : 0;
        if (!strcmp(a, "-L"))
            return list(), 0;
        if (!strcmp(a, "-C"))
            return catalogue(), 0;
        if (a[0] != '-' || !a[1]) {
            out = a;
            continue;
        }
        if (!v)
            die("%s needs a value", a);
        i++;
        switch (a[1]) {
        case 'p': cfg_load(v); break;
        case 's': {
            char sn[16], mn[16];
            int k;
            if (sscanf(v, "%15[^=]=%15s", sn, mn) != 2 || (k = slot_index(sn)) < 0)
                die("-s %s: SLOT=NAME, the slot source, voice, fxa, fxb or mfx", v);
            if (!(slots[k].desc = find_mod(mn)) && strcasecmp(mn, "none"))
                die("no module %s (deskrack -L lists them)", mn);
            slots[k].nvalues = 0;
            break;
        }
        case 'v': if (nsets < 64) sets[nsets++] = v; break;
        case 'n': notes = v; break;
        case 'm': midi = v; break;
        case 't': hold = atof(v); break;
        case 'l': length = atof(v); break;
        default: die("unknown option %s (see the top of tools/deskrack.c)", a);
        }
    }
    if (!out)
        die("%s", "usage: deskrack [-p PATCH.CFG] [-s SLOT=NAME] [-v SLOT.PARAM=V] [-n NOTES | -m FILE.mid] [-t S] [-l S] OUT.WAV");
    if (!slots[S_ENGINE].desc && !(slots[S_ENGINE].desc = find_mod("polysaw")))
        die("%s", "no voice module");
    for (i = 0; i < nsets; i++)             /* MIX first: the voices are made at load */
        if (!strncasecmp(sets[i], "mix.", 4))
            set_named(sets[i]);
    load_all();
    for (i = 0; i < nsets; i++)
        if (strncasecmp(sets[i], "mix.", 4))
            set_named(sets[i]);
    for (i = S_MIDI; i <= S_MFX; i += S_MFX - S_MIDI)  /* the tempo, as Shuttle: both MIDI slots */
        for (s = 0; slots[i].mem && s < slots[i].nvalues; s++)
            if (!strcmp(slots[i].desc->params[s].name, "tempo"))
                slot_set(i, s, slots[i].value[s] = mix[X_TEMPO]);
    clock_set_source(CLK_INT);
    clock_set_bpm(mix[X_TEMPO]);
    clock_start(1);

    if (midi) {
        midi_file(midi);
        hold = nmevs ? mevs[nmevs - 1].at / (double)MOD_RATE : 0;
    } else {
        const char *p = notes;
        while (*p && nheld < 128) {
            char *q;
            long nn = strtol(p, &q, 10);
            if (q == p)
                break;
            if (nn >= 0 && nn < 128)
                held[nheld++] = nn;
            p = *q == ',' ? q + 1 : q;
        }
    }
    if (length < 0)
        length = hold + 2;
    total = (unsigned)(length * MOD_RATE) / BLOCK * BLOCK;
    pcm = malloc(total * 4 + 4);

    c0 = clock();
    for (frames = 0; frames < total; frames += BLOCK) {
        static float l[BLOCK], r[BLOCK], vl[BLOCK], vr[BLOCK], dl[BLOCK], dr[BLOCK];
        static const unsigned ms[2] = { S_MIDI, S_MFX };
        struct slot *en = &slots[S_ENGINE], *m;
        struct clock_ev ev[32];
        unsigned nev, pos[2] = { 0, 0 }, k, j;
        int live[2];
        float master = bypass & 1u << 4 ? 0 : mix[X_MASTER] / 100.0f;

        /* the input up to this block's end (at the block's start, as the unit's USB) */
        if (midi) {
            for (; next < nmevs && mevs[next].at < frames + BLOCK; next++)
                midi_input(mevs[next].st, mevs[next].d1, mevs[next].d2);
        } else {
            if (frames == 0)
                for (k = 0; k < nheld; k++)
                    midi_input(0x90, held[k], 100);
            if (frames < hold * MOD_RATE && frames + BLOCK >= hold * MOD_RATE)
                for (k = 0; k < nheld; k++)
                    midi_input(0x80, held[k], 0);
        }
        nev = clock_block(ev, 32);
        host_time.running = clk.running, host_time.pos = clk.pos;
        host_time.tick_len = clk.tick_len, host_time.bpm = CLOCK_RATE * 60.0f / (clk.tick_len * CLOCK_PPQN);
        host_time.meter = (unsigned)(mix[X_METER] + 0.5f), host_time.unit = mix[X_UNIT] > 0.5f ? 8 : 4;
        for (j = 0; j < 2; j++)             /* the MIDI slots, their ticks split at the clock's events */
            live[j] = slots[ms[j]].mem && !(bypass & (ms[j] == S_MFX ? MFX_BYPASS : 1u << ms[j]));
        for (k = 0; k < nev; k++)
            for (j = 0; j < 2; j++) {
                m = &slots[ms[j]];
                if (!live[j] || !m->desc->clock)
                    continue;
                if (ev[k].at > pos[j] && m->desc->tick)
                    m->desc->tick(m->mem, ev[k].at - pos[j]);
                pos[j] = ev[k].at;
                host_time.pos = ev[k].pos;
                m->desc->clock(m->mem, ev[k].type == CLK_EV_TICK ? MOD_CLK_TICK : ev[k].type == CLK_EV_START
                               ? MOD_CLK_START : MOD_CLK_STOP, (unsigned)(clk.tick_len + 0.5f));
            }
        for (j = 0; j < 2; j++) {
            m = &slots[ms[j]];
            if (live[j] && m->desc->tick && pos[j] < BLOCK)
                m->desc->tick(m->mem, BLOCK - pos[j]);
        }

        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        if (ninst == 1)
            en->desc->render(en->mem, l, r, BLOCK);
        else if (ninst) {
            float g = 1.0f / sqrtf((float)ninst);
            for (k = 0; k < ninst; k++) {
                en->desc->render(vmem[k], vl, vr, BLOCK);
                for (i = 0; i < BLOCK; i++)
                    l[i] += g * vl[i], r[i] += g * vr[i];
            }
        }
        if (ninst && !block_ok(l, r)) {
            memset(l, 0, sizeof l), memset(r, 0, sizeof r);
            slot_revive(S_ENGINE);
        }
        if (!ninst || bypass & 1u << S_ENGINE)
            memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        else
            for (i = 0; i < BLOCK; i++)
                l[i] *= mix[X_VOICE] / 100.0f, r[i] *= mix[X_VOICE] / 100.0f;
        for (s = S_FX1; s <= S_FX2; s++) {
            float w = mix[s == S_FX1 ? X_FXA : X_FXB] / 100.0f;
            if (!slots[s].mem || bypass & 1u << s)
                continue;
            memcpy(dl, l, sizeof l), memcpy(dr, r, sizeof r);
            slots[s].desc->process(slots[s].mem, l, r, BLOCK);
            if (!block_ok(l, r)) {
                memcpy(l, dl, sizeof l), memcpy(r, dr, sizeof r);
                slot_revive(s);
                continue;
            }
            for (i = 0; i < BLOCK; i++)
                l[i] = dl[i] + w * (l[i] - dl[i]), r[i] = dr[i] + w * (r[i] - dr[i]);
        }
        for (i = 0; i < BLOCK; i++) {
            float x = l[i] * master, y = r[i] * master;
            float ax = fabsf(x) > fabsf(y) ? fabsf(x) : fabsf(y);
            if (ax > peak)
                peak = ax;
            peak_clip += ax > 0.999f;
            x = x > 0.999f ? 0.999f : x < -0.999f ? -0.999f : x;
            y = y > 0.999f ? 0.999f : y < -0.999f ? -0.999f : y;
            pcm[2 * (frames + i)] = (int16_t)lrintf(x * 32767);
            pcm[2 * (frames + i) + 1] = (int16_t)lrintf(y * 32767);
        }
    }

    if (!(f = fopen(out, "wb")))
        die("%s: can't write", out);
    fwrite("RIFF", 1, 4, f), put32(f, 36 + total * 4), fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16), put16(f, 1), put16(f, 2), put32(f, MOD_RATE), put32(f, MOD_RATE * 4), put16(f, 4), put16(f, 16);
    fwrite("data", 1, 4, f), put32(f, total * 4);
    for (i = 0; i < total * 2; i++)
        put16(f, (uint16_t)pcm[i]);
    fclose(f);
    if (revived)
        printf("%u restarts after a NaN\n", revived);
    printf("%s: %.2f s; %s -> %s -> %s -> %s -> %s; peak %.1f dBFS%s; %.0fx real time on this computer\n", out,
           (double)total / MOD_RATE, slots[0].desc ? slots[0].desc->name : "-",
           slots[S_MFX].desc ? slots[S_MFX].desc->name : "-", slots[1].desc->name,
           slots[2].desc ? slots[2].desc->name : "-", slots[3].desc ? slots[3].desc->name : "-",
           peak > 0 ? 20 * log10f(peak) : -999.0, peak_clip ? " (clipped)" : "",
           (double)total / MOD_RATE / ((double)(clock() - c0) / CLOCKS_PER_SEC + 1e-9));
    return 0;
}
