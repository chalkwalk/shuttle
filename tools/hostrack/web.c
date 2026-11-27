/* Shuttle in the browser: app/main.c on tools/hostrack, built by emcc (make web).
 * tools/hostrack/web/index.html loads it with the disk image (work/web/disk.img), and calls:
 *
 *   web_boot(n)          after copying the image into web_disk_buf(n): Shuttle starts
 *   web_render(out, n)   n blocks of 64 frames, interleaved stereo floats into out
 *   web_event(t, id, d)  a panel event (controls.h's EV_*, the id, an encoder's delta)
 *   web_midi(st, d1, d2) MIDI in (Web MIDI)
 *   web_lcd()            the panel's pixels (240 x 320 BGR565); web_lcd_writes() counts
 *                        the writes, so the page redraws only after a change
 *   web_text(row)        the lab text's rows; web_leds() the LED word
 *   web_disk()/web_disk_blocks()   the disk now (patches saved to it), to download
 *   web_files()          Shuttle's own files as text; web_put_files() them back */
#include <emscripten.h>

#define main shuttle_main
#include "main.c"
#undef main
#undef snprintf

EMSCRIPTEN_KEEPALIVE uint8_t *web_disk_buf(uint32_t bytes)
{
    free(hr_disk);
    hr_disk = malloc(bytes);
    hr_disk_n = bytes / 512;
    return hr_disk;
}

EMSCRIPTEN_KEEPALIVE void web_boot(void) { shuttle_start(); }

EMSCRIPTEN_KEEPALIVE void web_render(float *out, unsigned blocks)
{
    unsigned b, i;
    for (b = 0; b < blocks; b++) {
        hr_cycles += BLOCK_FRAMES * (CYCLES_PER_MS / 48);
        shuttle_block();
        for (i = 0; i < 2 * BLOCK_FRAMES; i++)
            *out++ = hr_out_block[i] / 2147483648.0f;
    }
}

EMSCRIPTEN_KEEPALIVE void web_event(unsigned type, unsigned id, int delta) { post(type, id, delta); }
EMSCRIPTEN_KEEPALIVE void web_midi(unsigned st, unsigned d1, unsigned d2) { hr_midi_in(st, d1, d2); }
EMSCRIPTEN_KEEPALIVE uint16_t *web_lcd(void) { return hr_lcd; }
EMSCRIPTEN_KEEPALIVE unsigned web_lcd_writes(void) { return hr_lcd_writes; }
EMSCRIPTEN_KEEPALIVE const char *web_text(unsigned row) { return row < CON_ROWS ? con_want[row] : ""; }
EMSCRIPTEN_KEEPALIVE unsigned web_leds(void) { return hr_leds; }
EMSCRIPTEN_KEEPALIVE uint8_t *web_disk(void) { return hr_disk; }
EMSCRIPTEN_KEEPALIVE unsigned web_disk_blocks(void) { return hr_disk_n; }
EMSCRIPTEN_KEEPALIVE unsigned web_disk_writes(void) { return hr_disk_writes; }

/* The patches kept in the browser: Shuttle's own files (SHUTTLE.CFG, SET.CFG, the PATCH files)
 * as text, "== PATH\n" before each, for localStorage; and back onto a fresh disk before
 * web_boot(), so a newer build's modules come with the patches made before. */
static char web_files_buf[(99 + 2) * 16384];

static void web_add_file(const char *path, unsigned *n)
{
    FIL f;
    UINT got;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return;
    if (*n + 64 + f_size(&f) < sizeof web_files_buf) {
        *n += snprintf(web_files_buf + *n, sizeof web_files_buf - *n, "== %s\n", path);
        if (f_read(&f, web_files_buf + *n, f_size(&f), &got) == FR_OK)
            *n += got;
        if (*n && web_files_buf[*n - 1] != '\n')
            web_files_buf[(*n)++] = '\n';
    }
    f_close(&f);
}

EMSCRIPTEN_KEEPALIVE const char *web_files(void)
{
    DIR d;
    FILINFO fi;
    unsigned n = 0;
    char path[56];
    home_find();                            /* (Shuttle's folder: its DATA/) */
    web_add_file(p_cfg, &n);
    web_add_file(p_set, &n);
    if (f_findfirst(&d, &fi, p_patch, "*.CFG") == FR_OK)
        while (fi.fname[0]) {
            snprintf(path, sizeof path, "%s/%s", p_patch, fi.fname);
            web_add_file(path, &n);
            if (f_findnext(&d, &fi) != FR_OK)
                break;
        }
    f_closedir(&d);
    web_files_buf[n] = 0;
    return web_files_buf;
}

/* before web_boot(): the files from web_files() onto the disk; how many were written */
EMSCRIPTEN_KEEPALIVE unsigned web_put_files(char *text)
{
    static FATFS wfs;
    unsigned count = 0;
    char *p = text;
    if (f_mount(&wfs, "1:", 1) != FR_OK)
        return 0;
    home_find();
    home_dirs();
    while (!strncmp(p, "== ", 3)) {
        char *name = p + 3, *body = strchr(name, '\n'), *end;
        FIL f;
        UINT w;
        if (!body)
            break;
        *body++ = 0;
        for (end = body; *end && strncmp(end, "\n== ", 4); end++)
            ;
        if (*end)
            end++;                          /* the body's last newline is its own */
        if (!strncmp(name, "1:/", 3) && !strstr(name, "..") && f_open(&f, name, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
            f_write(&f, body, end - body, &w);
            f_close(&f);
            count++;
        }
        p = end;
    }
    f_unmount("1:");
    return count;
}
