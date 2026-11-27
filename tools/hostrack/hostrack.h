/* Shuttle on the computer, driven a block at a time (tools/hostrack/app.h). Include after
 * app/main.c, built with -Dmain=shuttle_main (its main() unused):
 *
 *   hr_boot(image)       the disk image (mkfs.fat's, the modules in MODULES/) into RAM, and
 *                        Shuttle started (shuttle_start)
 *   hr_block()           one block of 64 frames (the output in hr_out_block)
 *   hr_run(ms)           blocks for that long; the output's peak and RMS (hr_peak, hr_rms)
 *   hr_down/hr_up(b)     a panel button; hr_press(b) both, a block apart
 *   hr_turn(enc, d)      an encoder, d detents
 *   hr_key_down/up(k)    a key of the keyboard (0-39)
 *   hr_midi_in()         MIDI from USB (app.h); what Shuttle sent is hr_out[0 .. hr_nout)
 *   con_want[row]        the lab text (lab.py text)
 */
#include <math.h>
#include <stdlib.h>

static float hr_peak, hr_rms;
static unsigned long hr_blocks;

static int hr_boot(const char *image)
{
    FILE *f = fopen(image, "rb");
    long n;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    hr_disk = malloc(n);
    hr_disk_n = n / 512;
    if (fread(hr_disk, 1, n, f) != (size_t)n)
        return fclose(f), 0;
    fclose(f);
    shuttle_start();
    return 1;
}

static void hr_block(void)
{
    hr_cycles += BLOCK_FRAMES * (CYCLES_PER_MS / 48);
    hr_blocks++;
    shuttle_block();
}

/* blocks for ms milliseconds; the left output's peak and RMS over them */
static void hr_run(unsigned ms)
{
    unsigned b, i, nb = ms * 48 / BLOCK_FRAMES + 1;
    double sum = 0;
    hr_peak = 0;
    for (b = 0; b < nb; b++) {
        hr_block();
        for (i = 0; i < BLOCK_FRAMES; i++) {
            float x = hr_out_block[2 * i] / 2147483648.0f, a = fabsf(x);
            sum += x * x;
            if (a > hr_peak)
                hr_peak = a;
        }
    }
    hr_rms = sqrtf(sum / (nb * BLOCK_FRAMES));
}

static void hr_down(uint8_t b) { post(EV_BTN_DOWN, b, 0); hr_block(); }
static void hr_up(uint8_t b) { post(EV_BTN_UP, b, 0); hr_block(); }
static void hr_press(uint8_t b) { hr_down(b); hr_up(b); }
static void hr_turn(uint8_t enc, int d)
{
    for (; d; d += d > 0 ? -1 : 1)
        post(EV_ENC, enc, d > 0 ? 1 : -1), hr_block();
}
static void hr_key_down(uint8_t k) { post(EV_KEY_DOWN, k, 0); hr_block(); }
static void hr_key_up(uint8_t k) { post(EV_KEY_UP, k, 0); hr_block(); }
