/* modbench: what module builds cost on the unit, with no one at it (tools/sweep.py). Run from
 * RAM (lab.py run), it carries the module files in itself (sweep.py links them in: mods.S),
 * so nothing is written to the disk. Each module is loaded into the pool as Shuttle loads it,
 * given its default parameters, and played the same way every time: an engine a chord of
 * four struck every 96 blocks (attacks cost most), an effect a saw and noise. Every block's
 * call is timed with TSCL, three ways:
 *
 *   warm   the calls one after another, as a lone module would run
 *   L1     the L1 caches (program and data) emptied before each call: Shuttle's other
 *          modules ran in between, but the code and state are still in L2
 *   L2     L2 emptied as well: everything from DDR, the worst a block can be
 *
 * The screen (lab.py text) shows a row a module: its index, then the mean cycles a block of
 * warm, L1 and L2, and the most of L1's; row 0 says `modbench done P pages` when all is
 * measured. DOWN shows the next page of rows, UP the one before. A last page has each
 * module's output level (a module that sounds nothing is suspect) and its name.
 * -DMODBENCH_STRIKE: the means are of the blocks a chord starts in only (an engine's), so a
 * strike's cost warm and from L2 or DDR can be told apart (the first strike after a quiet
 * spell, 2026-11-06). */
#include <math.h>
#include <string.h>
#include "app.h"
#include "modload.h"
#include "workload.h"

struct modbench_entry { const uint8_t *data; uint32_t len; const char *name; };
extern const struct modbench_entry modbench_tab[];     /* mods.S, made by tools/sweep.py */

#define MAX_MODS        48
static struct {
    uint32_t mean[3], most;
    float level;
    uint32_t hash;                          /* FNV-1a of every sample out (the first pass) */
    const char *err;
} res[MAX_MODS];
static unsigned nmods, done;

static uint32_t host_millis(void) { return TSCL / CYCLES_PER_MS; }
static void host_log(const char *msg) { (void)msg; }
static void host_midi_out(void *c, unsigned s, unsigned d1, unsigned d2) { (void)c, (void)s, (void)d1, (void)d2; }
static void host_param_out(void *c, unsigned p, float v) { (void)c, (void)p, (void)v; }
static void *shared_block;
static uint32_t shared_size;
static void *host_shared(void *c, uint32_t size)
{
    (void)c;
    if (!shared_block && size && (shared_block = mod_keep(size)))
        shared_size = size;
    return shared_block && shared_size == size ? shared_block : 0;
}
static struct mod_time host_time = { 1, 0, 1000.0f, 120.0f, 4, 4, 0, 0 };
static const struct mod_host host = { MOD_ABI, MOD_RATE, host_millis, host_log, host_midi_out, 0, host_param_out,
                                      &host_time, 12345, host_shared };

static void cache_empty(unsigned how)       /* 1: the L1s, 2: and L2 */
{
    REG32(0x01845044) = 1;                  /* L1DWBINV */
    while (REG32(0x01845044) & 1)
        ;
    if (how > 1) {
        REG32(0x01845004) = 1;              /* L2WBINV */
        while (REG32(0x01845004) & 1)
            ;
    }
    REG32(0x01845028) = 1;                  /* L1PINV */
    while (REG32(0x01845028) & 1)
        ;
}

static float l[MOD_BLOCK], r[MOD_BLOCK];

static void bench(unsigned k)
{
    const struct mod_desc *d;
    void *mem;
    unsigned how, b, i;
    double sum2 = 0;
    res[k].hash = 2166136261u;
    mod_pool_reset(), mod_code_reset();
    shared_block = 0;
    d = mod_load(modbench_tab[k].data, modbench_tab[k].len, &res[k].err);
    if (!d)
        return;
    if (d->kind != MOD_ENGINE && d->kind != MOD_EFFECT) {
        res[k].err = "midi";
        return;
    }
    for (how = 0; how < 3; how++) {
        uint64_t total = 0;
        unsigned counted = 0;
        mod_pool_reset();
        wl_noise = 1, host_time.pos = 0;
        if (!(mem = mod_instance(d, &host))) {
            res[k].err = "create failed";
            return;
        }
        for (i = 0; i < d->nparams; i++)
            d->set_param(mem, i, d->params[i].def);
        for (b = 0; b < BLOCKS; b++) {
            uint32_t t0, c;
            if (d->kind == MOD_EFFECT)
                wl_input(b, l, r);
            if (how)
                cache_empty(how);
            t0 = TSCL;
            wl_play(d, mem, b, l, r);
            c = TSCL - t0;
#ifdef MODBENCH_STRIKE
            if (d->kind == MOD_ENGINE && b % STRIKE)
                c = 0;
            else
                counted++;
#else
            counted++;
#endif
            total += c;
            if (how == 1 && c > res[k].most)
                res[k].most = c;
            if (how == 0)
                for (i = 0; i < MOD_BLOCK; i++) {
                    uint32_t u[2];
                    unsigned j;
                    sum2 += (double)l[i] * l[i] + (double)r[i] * r[i];
                    memcpy(&u[0], &l[i], 4), memcpy(&u[1], &r[i], 4);
                    for (j = 0; j < 2; j++)
                        res[k].hash = (res[k].hash ^ u[j]) * 16777619u;
                }
            host_time.pos += 1;
            if (b % 64 == 63)
                app_service();
        }
        res[k].mean[how] = (uint32_t)(total / (counted ? counted : 1));
        app_service();
    }
    res[k].level = (float)sqrt(sum2 / (2.0 * BLOCKS * MOD_BLOCK));
}

static unsigned page, pages;

static void show(void)
{
    char row[CON_COLS + 1], buf[16];
    unsigned i, k, per = CON_ROWS - 2, nrows = nmods * 2;
    pages = (nrows + per - 1) / per;
    for (i = 0; i < CON_ROWS - 1; i++)
        con_print(i, 0, "                                  ", C_WHITE);
    strcpy(row, done < nmods ? "modbench " : "modbench done ");
    strcat(row, fmt_dec(buf, done < nmods ? done : pages, 0));
    strcat(row, done < nmods ? "/" : " pages ");
    strcat(row, fmt_dec(buf, done < nmods ? nmods : page, 0));
    con_print(0, 0, row, C_CYAN);
    for (i = 0; i < per; i++) {
        unsigned at = page * per + i;
        if (at >= nrows || (k = at % nmods, at / nmods == 0 && k >= done))
            break;
        row[0] = 0;
        strcat(row, fmt_dec(buf, k, 0));
        if (at / nmods == 0) {              /* the cycles */
            unsigned j;
            if (res[k].err) {
                strcat(row, " ! "), strcat(row, res[k].err);
            } else
                for (j = 0; j < 4; j++) {
                    strcat(row, " ");
                    strcat(row, fmt_dec(buf, j < 3 ? res[k].mean[j] : res[k].most, 0));
                }
        } else {                            /* the level (millionths) and the name */
#ifdef MODBENCH_HASH                        /* (two builds of a module, compared to the bit) */
            {
                static const char hx[] = "0123456789abcdef";
                unsigned j, n = strlen(row);
                strcat(row, " H ");
                for (j = 0, n += 3; j < 8; j++)
                    row[n + j] = hx[res[k].hash >> (28 - 4 * j) & 15];
                row[n + 8] = 0;
            }
#else
            strcat(row, " L ");
            strcat(row, fmt_dec(buf, (uint32_t)(res[k].level * 1e6f), 0));
#endif
            strcat(row, " ");
            strncat(row, modbench_tab[k].name, 12);
        }
        con_print(1 + i, 0, row, C_WHITE);
    }
}

int main(void)
{
    struct event e;
    app_begin();
    /* The pool runs to the top of RAM, over Shuttle's unpacked GM font and gm's tables
     * (0xC3800000-0xC3EFFFFF, kept across app starts): their marks cleared, so Shuttle
     * unpacks GM.FNT again at its next start (gm failed to make an instance, 2026-11-07) */
    *(volatile uint32_t *)0xC3900000u = 0;
    *(volatile uint32_t *)0xC3800000u = 0;
    for (nmods = 0; nmods < MAX_MODS && modbench_tab[nmods].data; nmods++)
        ;
    show();
    for (done = 0; done < nmods; done++) {
        bench(done);
        show();
        con_update(CON_COLS * CON_ROWS);
        app_service();
    }
    show();
    for (;;) {
        controls_scan();
        app_service();
        while (controls_event(&e))
            if (e.type == EV_BTN_DOWN && (e.id == BTN_DOWN || e.id == BTN_UP)) {
                page = e.id == BTN_DOWN ? (page + 1) % pages : (page + pages - 1) % pages;
                show();
            }
        con_update(CON_COLS);
    }
}
