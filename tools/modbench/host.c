/* modbench's workload on the computer, built with one module and --coverage by
 * tools/estimate.py: gcov then says how often each source line ran in that second of audio,
 * the weights the estimate puts on the unit's code. Once through, as main.c's first pass. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "module.h"
#include "workload.h"

extern const struct mod_desc module_desc;

static uint32_t host_millis(void) { return 0; }
static void host_log(const char *msg) { (void)msg; }
static void host_midi_out(void *c, unsigned s, unsigned d1, unsigned d2) { (void)c, (void)s, (void)d1, (void)d2; }
static void host_param_out(void *c, unsigned p, float v) { (void)c, (void)p, (void)v; }
static void *shared_block;
static uint32_t shared_size;
static void *host_shared(void *c, uint32_t size)
{
    (void)c;
    if (!shared_block && size && (shared_block = calloc(1, size)))
        shared_size = size;
    return shared_block && shared_size == size ? shared_block : 0;
}
static struct mod_time host_time = { 1, 0, 1000.0f, 120.0f, 4, 4, 0, 0 };
static const struct mod_host host = { MOD_ABI, MOD_RATE, host_millis, host_log, host_midi_out, 0, host_param_out,
                                      &host_time, 12345, host_shared };

int main(void)
{
    const struct mod_desc *d = &module_desc;
    static float l[MOD_BLOCK], r[MOD_BLOCK];
    double sum2 = 0;
    unsigned b, i;
    void *mem = aligned_alloc(8, (d->state_size + 15) & ~7u);
    memset(mem, 0, d->state_size);
    if (!d->create(mem, &host)) {
        fprintf(stderr, "create failed\n");
        return 1;
    }
    for (i = 0; i < d->nparams; i++)
        d->set_param(mem, i, d->params[i].def);
    for (b = 0; b < BLOCKS; b++) {
        if (d->kind == MOD_EFFECT)
            wl_input(b, l, r);
        wl_play(d, mem, b, l, r);
        for (i = 0; i < MOD_BLOCK; i++)
            sum2 += (double)l[i] * l[i] + (double)r[i] * r[i];
        host_time.pos += 1;
    }
    printf("%.6f\n", sum2 / (2.0 * BLOCKS * MOD_BLOCK));
    return 0;
}
