/* Host test of modules/wavetable: the note's pitch (A4 at 440 Hz), no aliasing at a high
 * note (the energy between harmonics 50 dB down), the scan moving the spectrum (basic:
 * sine first, brighter frames later), every bank sounding and bounded at every position,
 * a bank change while playing built over blocks with no gap and the old bank meanwhile,
 * the release ending in silence, the labels; with a host's shared memory (abi 11) the same
 * sound, each bank made once for every instance, and a bank made before there at once. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../modules/wavetable/wavetable.c"

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: wavetable: " __VA_ARGS__); puts(""); exit(1); } } while (0)
#define N               MOD_RATE

static struct state s;
static float L[N], R[N];
static const struct mod_host host = { MOD_ABI, MOD_RATE, 0, 0, 0, 0 };

static void *shared_get(void *ctx, uint32_t size) { return size == sizeof(struct shared) ? ctx : 0; }

/* A small font made here (no font file in git): preset 0 on every key, one sample at 48 kHz,
 * root 60, one second of a pluck whose upper harmonics die first (harmonic h at e^-3ht / h). */
static unsigned char sf[200000];
static unsigned sfn;
static void p8(unsigned v) { sf[sfn++] = (unsigned char)v; }
static void p16(unsigned v) { p8(v & 255), p8(v >> 8); }
static void p32(unsigned v) { p16(v & 0xFFFF), p16(v >> 16); }
static void pid(const char *id) { memcpy(sf + sfn, id, 4), sfn += 4; }
static void pname(const char *n) { memset(sf + sfn, 0, 20), memcpy(sf + sfn, n, strlen(n)), sfn += 20; }
static unsigned open_chunk(const char *id) { pid(id), p32(0); return sfn; }
static void close_chunk(unsigned at) { unsigned n = sfn - at; memcpy(sf + at - 4, &n, 4); }
#define SMP             48000
static void make_font(void)
{
    unsigned riff, list, c, i, h;
    sfn = 0;
    riff = open_chunk("RIFF"), pid("sfbk");
    list = open_chunk("LIST"), pid("sdta");
    c = open_chunk("smpl");
    for (i = 0; i < SMP + 46; i++) {
        double t = i / 48000.0, y = 0;
        for (h = 1; i < SMP && h <= 40; h++)
            y += exp(-3.0 * h * t) / h * sin(2 * M_PI * 261.6256 * h * t);
        p16((unsigned)(short)(y * 12000));
    }
    close_chunk(c), close_chunk(list);
    list = open_chunk("LIST"), pid("pdta");
    c = open_chunk("phdr");
    pname("Pluck"), p16(0), p16(0), p16(0), p32(0), p32(0), p32(0);
    pname("EOP"), p16(0), p16(0), p16(1), p32(0), p32(0), p32(0);
    close_chunk(c);
    c = open_chunk("pbag"), p16(0), p16(0), p16(1), p16(0), close_chunk(c);
    c = open_chunk("pmod"), p16(0), p16(0), p16(0), p16(0), p16(0), close_chunk(c);
    c = open_chunk("pgen"), p16(41), p16(0), p16(0), p16(0), close_chunk(c);
    c = open_chunk("inst"), pname("Pluck"), p16(0), pname("EOI"), p16(1), close_chunk(c);
    c = open_chunk("ibag"), p16(0), p16(0), p16(2), p16(0), close_chunk(c);
    c = open_chunk("imod"), p16(0), p16(0), p16(0), p16(0), p16(0), close_chunk(c);
    c = open_chunk("igen"), p16(43), p8(0), p8(127), p16(53), p16(0), p16(0), p16(0), close_chunk(c);
    c = open_chunk("shdr");
    pname("Pluck"), p32(0), p32(SMP), p32(0), p32(0), p32(48000), p8(60), p8(0), p16(0), p16(1);
    pname("EOS"), p32(0), p32(0), p32(0), p32(0), p32(0), p8(0), p8(0), p16(0), p16(0);
    close_chunk(c), close_chunk(list), close_chunk(riff);
}

static void fresh(void)
{
    memset(&s, 0, sizeof s);
    CHECK(module_desc.create(&s, &host), "create");
    module_desc.set_param(&s, P_SCAN_ENV, 0);
    module_desc.set_param(&s, P_CUTOFF, 16000);
    module_desc.set_param(&s, P_RES, 0);
    module_desc.set_param(&s, P_SUSTAIN, 100);
}
static void set(unsigned i, float v) { module_desc.set_param(&s, i, v); }
static void run(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i += MOD_BLOCK)
        module_desc.render(&s, L + i, R + i, MOD_BLOCK);
    for (i = 0; i < n; i++)
        CHECK(isfinite(L[i]) && fabsf(L[i]) < 1.5f && isfinite(R[i]) && fabsf(R[i]) < 1.5f, "sample %u: %g", i, L[i]);
}
static float at(float hz, unsigned a, unsigned n)   /* Goertzel, Hann window, dB */
{
    double w = 2 * cos(2 * M_PI * hz / MOD_RATE), s0, s1 = 0, s2 = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        s0 = L[a + i] * (0.5 - 0.5 * cos(2 * M_PI * i / n)) + w * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 10 * log10f((float)(s1 * s1 + s2 * s2 - w * s1 * s2) + 1e-20f);
}
static float rms(unsigned a, unsigned n)
{
    double q = 0;
    unsigned i;
    for (i = a; i < a + n; i++)
        q += L[i] * L[i];
    return sqrtf(q / n);
}

int main(void)
{
    float f, h2, lo, hi, worst = -999;
    unsigned b, i, k;

    fresh();                                /* basic, position 0: a sine */
    module_desc.note_on(&s, 69, 127);
    run(N);
    f = at(440, 24000, 8192), h2 = at(880, 24000, 8192);
    CHECK(f - h2 > 40 && f - at(500, 24000, 8192) > 40, "A4 sine: 440 %.1f, 880 %.1f dB", f, h2);

    fresh();                                /* the scan: later frames have more harmonics */
    set(P_POS, 70);
    module_desc.note_on(&s, 57, 127);
    run(N);
    lo = at(220, 24000, 8192), hi = at(660, 24000, 8192);
    CHECK(lo - hi < 20, "basic at 70 %%: 3rd harmonic %.1f dB under the fundamental", lo - hi);

    fresh();                                /* a high saw (basic 66 %): no aliases */
    set(P_POS, 66.7f);
    module_desc.note_on(&s, 100, 127);      /* 2637 Hz: harmonics up to 9 below Nyquist */
    run(N);
    f = at(2637.02f, 24000, 16384);
    for (k = 1; k < 9; k++) {               /* between the harmonics */
        float a = at(2637.02f * (k + 0.5f), 24000, 16384);
        if (a - f > worst)
            worst = a - f;
    }
    CHECK(worst < -50, "C7 saw: an alias %.1f dB from the fundamental", worst);

    for (b = 0; b < NB_DRAWN; b++) {        /* every drawn bank at every position sounds, bounded */
        fresh();
        set(P_BANK, b);
        while (s.want != s.bank)
            run(MOD_BLOCK);
        for (k = 0; k <= 4; k++) {
            set(P_POS, 25.0f * k);
            module_desc.note_on(&s, 48 + 7 * k, 100);
            run(N / 4);
            CHECK(rms(N / 8, N / 8) > 0.01f, "bank %s at %u%%: rms %.4f", bank_names[b], 25 * k, rms(N / 8, N / 8));
            module_desc.note_off(&s, 48 + 7 * k);
        }
        CHECK(!strcmp(module_desc.label(P_BANK, b), bank_names[b]), "label %u", b);
    }

    fresh();                                /* a bank change while a note plays */
    module_desc.note_on(&s, 60, 100);
    run(N / 4);
    set(P_BANK, B_SYNC);
    CHECK(s.want != s.bank && s.bank == B_BASIC, "the change starts building");
    for (i = 0; i < 1000 && s.want != s.bank; i++) {
        run(MOD_BLOCK);
        CHECK(rms(0, MOD_BLOCK) > 0.02f, "a gap while building (block %u)", i);
    }
    CHECK(s.want == s.bank && s.bank == B_SYNC && i <= NF * ST_N, "built in %u blocks", i);
    run(N / 4);
    CHECK(rms(0, N / 4) > 0.02f, "after the change: rms %.4f", rms(0, N / 4));

    {                                       /* the attack: full in the time set (500 ms) */
        unsigned t, j;
        fresh();
        set(P_ATTACK, 500);
        module_desc.note_on(&s, 69, 100);
        for (j = 0; j < NV && s.v[j].stage != 1; j++)
            ;
        CHECK(j < NV, "attack: no voice");
        for (t = 0; s.v[j].stage == 1 && t < MOD_RATE; t += MOD_BLOCK)
            run(MOD_BLOCK);
        CHECK(t * 1000 / MOD_RATE > 450 && t * 1000 / MOD_RATE < 550, "attack 500 ms: full at %u ms",
              t * 1000 / MOD_RATE);
        module_desc.note_off(&s, 69);
        run(N);
        fresh();
        module_desc.note_on(&s, 60, 100);
        run(N / 4);
    }
    module_desc.note_off(&s, 60);           /* the release ends the voice */
    run(N);
    CHECK(L[N - 1] == 0 && !s.v[0].stage, "release: %g", L[N - 1]);
    {                                       /* shared banks: the same sound, made once */
        static struct shared shm;
        static struct state s2;
        static float L2[N], R2[N], ref[N / 8];
        unsigned blocks = 0, k;
        struct mod_host sh_host = host;
        sh_host.shared = shared_get, sh_host.host_ctx = &shm;
        for (k = 0; k < 2; k++) {           /* private, then shared: bank sync, a note */
            memset(&s, 0, sizeof s);
            CHECK(module_desc.create(&s, k ? &sh_host : &host), "create %u", k);
            CHECK(!k || (s.sh == &shm && shm.built == 1), "shared: bank 0 made at create (%x)", shm.built);
            set(P_BANK, B_SYNC);
            module_desc.note_on(&s, 57, 100);
            for (i = 0; i < 1000 && s.want != s.bank; i++)
                module_desc.render(&s, L2, R2, MOD_BLOCK);
            if (k)
                blocks = i;
            run(N / 8);
            if (!k)
                memcpy(ref, L, sizeof ref);
            else
                CHECK(!memcmp(ref, L, sizeof ref), "shared: not the same sound as alone");
        }
        CHECK(shm.built == (1u | 1u << B_SYNC) && blocks <= NF * ST_N, "shared: built %x in %u blocks", shm.built, blocks);
        memset(&s2, 0, sizeof s2);          /* a second instance: nothing to make */
        CHECK(module_desc.create(&s2, &sh_host) && s2.sh == &shm && s2.bank == 0, "shared: second create");
        module_desc.set_param(&s2, P_BANK, B_SYNC);
        CHECK(s2.bank == B_SYNC && s2.want == B_SYNC, "shared: a bank made before is there at once (%u)", s2.bank);
        module_desc.set_param(&s2, P_BANK, B_FOLD);
        CHECK(s2.bank == B_SYNC && s2.want == B_FOLD, "shared: a new bank is made first");
        for (i = 0; i < 1000 && s2.want != s2.bank; i++)
            module_desc.render(&s2, L2, R2, MOD_BLOCK);
        CHECK(s2.bank == B_FOLD && shm.built == (1u | 1u << B_SYNC | 1u << B_FOLD), "shared: fold made (%x)", shm.built);
    }
    {                                       /* the acoustic banks: 64 frames from the font's sample */
        static struct shared shm;
        struct mod_host sh_host = host;
        float d0 = 0, d1 = 0;
        unsigned ab;
        sh_host.shared = shared_get, sh_host.host_ctx = &shm;
        memset(&shm, 0, sizeof shm);
        memset(&s, 0, sizeof s);            /* no font: the bank isn't made, the old one plays */
        CHECK(module_desc.create(&s, &sh_host), "acoustic: create");
        CHECK(!strcmp(module_desc.label(P_BANK, B_PIANO), "no font"), "acoustic: label without a font");
        set(P_BANK, B_PIANO);
        for (ab = 0; ab < 100; ab++)
            run(MOD_BLOCK);
        CHECK(s.bank == B_BASIC && shm.failed >> B_PIANO & 1, "acoustic: no font, bank %u", s.bank);
        make_font();
        test_font = sf, test_font_len = sfn;
        memset(&shm, 0, sizeof shm);
        memset(&s, 0, sizeof s);
        CHECK(module_desc.create(&s, &sh_host), "acoustic: create");
        CHECK(!strcmp(module_desc.label(P_BANK, B_PIANO), "piano"), "acoustic: label");
        set(P_SCAN_ENV, 0), set(P_CUTOFF, 16000), set(P_RES, 0), set(P_SUSTAIN, 100);
        module_desc.note_on(&s, 60, 100);
        run(N / 8);
        set(P_BANK, B_PIANO);
        for (ab = 0; ab < 4000 && s.want != s.bank; ab++) {
            run(MOD_BLOCK);
            CHECK(rms(0, MOD_BLOCK) > 0.008f, "acoustic: a gap while building (block %u)", ab);   /* (a gap is near 0; an averaged frame is spikier, 0.016) */
        }
        CHECK(s.bank == B_PIANO && ab <= NFA * AST_N + RENDER_STEPS, "acoustic: piano built in %u blocks (the note rendered, then its frames)", ab);
        set(P_BANK, B_STRINGS);             /* the font has no program 48: not made */
        for (k = 0; k < 100; k++)
            run(MOD_BLOCK);
        CHECK(s.bank == B_PIANO && shm.failed >> B_STRINGS & 1, "acoustic: strings without its program");
        module_desc.note_off(&s, 60);
        run(N);
        for (k = 0; k < 2; k++) {           /* the start is bright, the end nearly a sine */
            set(P_POS, k ? 100 : 0);
            module_desc.note_on(&s, 57, 127);
            run(N);
            f = at(220, 24000, 8192), h2 = at(660, 24000, 8192);
            CHECK(rms(24000, 8192) > 0.02f, "acoustic at %u%%: silent", 100 * k);
            if (!k)
                d0 = f - h2;
            else
                d1 = f - h2;
            module_desc.note_off(&s, 57);
            run(N);
        }
        CHECK(d0 < 15 && d1 > 40, "acoustic: 3rd harmonic under the fundamental %.1f dB at 0, %.1f at 100", d0, d1);
        printf("acoustic: piano in %u blocks, 3rd harmonic %.1f dB down at the start, %.1f at the end\n", ab, d0, d1);
        {                                   /* 2.5: prepare() makes every bank at start, the percent rising */
            int pc, last = -1;
            unsigned calls = 0;
            clock_t c0;
            memset(&shm, 0, sizeof shm);
            memset(&s, 0, sizeof s);
            CHECK(module_desc.abi >= 0x205u && module_desc.prepare, "prepare: in the descriptor");
            CHECK(module_desc.create(&s, &sh_host), "prepare: create");
            c0 = clock();
            while ((pc = module_desc.prepare(&s)) < 100 && calls < 100000) {
                CHECK(pc >= last && pc >= 0, "prepare: the percent went back (%d after %d)", pc, last);
                last = pc, calls++;
            }
            CHECK(pc == 100 && calls > 1, "prepare: done in pieces (%d, last %d, %u calls)", pc, last, calls);
            CHECK((shm.built | shm.failed) == (1u << NB) - 1 && shm.built == (1u << (B_PIANO + 1)) - 1,
                  "prepare: the drawn banks and piano made, the rest not in the font (built %x failed %x)", shm.built, shm.failed);
            set(P_BANK, B_PIANO);
            CHECK(s.bank == B_PIANO, "prepare: piano at once afterwards");
            set(P_BANK, B_STEPS);
            CHECK(s.bank == B_STEPS, "prepare: steps at once afterwards");
            CHECK(module_desc.prepare(&s) == 100, "prepare: done stays done");
            printf("prepare: every bank in %u calls, %.0f ms here\n", calls, 1000.0 * (clock() - c0) / CLOCKS_PER_SEC);
        }
        test_font = 0;
    }
    {                                       /* scan att: the scan envelope rises, then falls */
        memset(&s, 0, sizeof s);
        CHECK(module_desc.create(&s, &host), "scan att: create");
        module_desc.note_on(&s, 60, 100);
        CHECK(s.v[0].senv == 1.0f && !s.v[0].srise, "scan att: at the least, at once as before");
        module_desc.note_off(&s, 60);
        run(N);
        set(P_SCAN_ATT, 500);
        module_desc.note_on(&s, 62, 100);
        for (k = 0; k < MOD_RATE / 4 / MOD_BLOCK; k++)  /* 250 ms */
            run(MOD_BLOCK);
        for (k = 0; k < NV && s.v[k].note != 62; k++)
            ;
        CHECK(k < NV && s.v[k].srise && fabsf(s.v[k].senv - 0.5f) < 0.03f, "scan att: halfway at 250 ms (voice %u, %.3f, rise %d, stage %d)", k, s.v[k].senv, s.v[k].srise, s.v[k].stage);
        for (k = 0; k < MOD_RATE / 2 / MOD_BLOCK; k++)
            run(MOD_BLOCK);
        for (k = 0; k < NV && s.v[k].note != 62; k++)
            ;
        CHECK(!s.v[k].srise && s.v[k].senv < 0.2f && s.v[k].senv > 0.02f, "scan att: then falling, 250 ms into scan dec 600 (%.3f)", s.v[k].senv);
        module_desc.note_off(&s, 62);
    }
    printf("PASS: wavetable: A4 a clean sine, the scan brightens, a C7 saw's aliases %.0f dB down, the drawn banks sound, acoustic banks from a font, "
           "a bank change built over %u blocks without a gap, attack time, release to silence, shared banks made once\n", worst, i);
    return 0;
}
