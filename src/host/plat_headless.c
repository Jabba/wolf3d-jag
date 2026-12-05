/* plat_headless.c: platform backend without window, sound or input.
 *
 * Time is virtual: it only advances when the game waits, so demos run as
 * fast as the CPU allows and give the same per-frame checksums every run
 * (see wl_tichash.c). Use with WOLF_TICLOG=<file> and --demotest.
 * WOLF_FRAMELOG=<file> writes a checksum of every presented image (pixels
 * and palette), to compare rendering between builds.
 * WOLF_INPUT=<file> scripts input for UI tests: one line per event,
 *     <ms> key <scan> <1|0> [ascii]   key down/up (decimal or 0x scan code)
 *     <ms> shot <file.ppm>            the image on display as a PPM
 * at virtual time <ms> (lines in time order).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../plat.h"
#include "plat_host.h"

static uint32_t now_ms;

void plat_init(void) {}
void plat_early_init(void) {}

uint32_t plat_free_ram(void) { return 0; }

void plat_demotest_report(const char *text)
{
    fputs(text, stdout);
    exit(0);
}

void plat_exit(int code, const char *msg)
{
    if (msg && *msg)
        puts(msg);
    exit(code);
}

void plat_shutdown(void) {}

void plat_debug_print(const char *s)
{
    fputs(s, stderr);
}

static FILE     *framelog;
static int       framelog_checked;
static uint32_t  frameno;
static wlcolor_t curpal[256];

void plat_set_palette(const wlcolor_t *pal)
{
    for (int i = 0; i < 256; i++)
        curpal[i] = pal[i];
}

static uint8_t shown[PLAT_SCREENWIDTH * PLAT_SCREENHEIGHT];

/* ---- scripted input (WOLF_INPUT) ---- */
static FILE *script;
static int   script_checked;
static struct { uint32_t ms; int shot, scan, down, ascii; char file[256]; } next_ev;
static int   next_valid;

static void script_read(void)
{
    char line[300], what[16];
    next_valid = 0;
    if (!script_checked)
    {
        const char *path = getenv("WOLF_INPUT");
        script_checked = 1;
        if (path && *path && !(script = fopen(path, "r")))
            perror(path);
    }
    while (script && fgets(line, sizeof(line), script))
    {
        unsigned long ms;
        if (sscanf(line, "%lu %15s", &ms, what) != 2)
            continue;
        next_ev.ms = (uint32_t)ms;
        next_ev.ascii = 0;
        if (!strcmp(what, "shot") && sscanf(line, "%*u %*s %255s", next_ev.file) == 1)
            next_ev.shot = 1;
        else if (!strcmp(what, "key") &&
                 sscanf(line, "%*u %*s %i %i %i", &next_ev.scan, &next_ev.down, &next_ev.ascii) >= 2)
            next_ev.shot = 0;
        else
            continue;
        next_valid = 1;
        return;
    }
}

static void write_shot(const char *file, const uint8_t *pixels)
{
    FILE *f = fopen(file, "wb");
    if (!f) { perror(file); return; }
    fprintf(f, "P6\n%d %d\n255\n", PLAT_SCREENWIDTH, PLAT_SCREENHEIGHT);
    for (int i = 0; i < PLAT_SCREENWIDTH * PLAT_SCREENHEIGHT; i++)
    {
        const wlcolor_t *c = &curpal[pixels[i]];
        uint8_t rgb[3] = { c->r, c->g, c->b };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

uint8_t *plat_view_begin(const uint8_t *screen, int x, int y, int w, int h)
{
    (void) screen; (void) x; (void) y; (void) w; (void) h;
    return NULL;
}

void plat_view_end(void) { }
void plat_view_show(void) { }
void plat_screen_lock(const uint8_t *p, int x, int y, int w, int h)
{ (void) p; (void) x; (void) y; (void) w; (void) h; plat_gpu_sync(); }

void plat_read_screen(uint8_t *pixels)
{
    memcpy(pixels, shown, sizeof(shown));
}

void plat_present(const uint8_t *pixels)
{
    memcpy(shown, pixels, sizeof(shown));
    if (!framelog_checked)
    {
        const char *path = getenv("WOLF_FRAMELOG");
        framelog_checked = 1;
        if (path && *path)
            framelog = fopen(path, "w");
    }
    if (!framelog)
        return;

    uint32_t h = 2166136261u;
    for (int i = 0; i < PLAT_SCREENWIDTH * PLAT_SCREENHEIGHT; i++)
    {
        const wlcolor_t *c = &curpal[pixels[i]];
        h = (h ^ c->r) * 16777619u;
        h = (h ^ c->g) * 16777619u;
        h = (h ^ c->b) * 16777619u;
    }
    fprintf(framelog, "%u %08x\n", (unsigned)frameno++, (unsigned)h);
}

uint32_t plat_time_ms(void)
{
    /* Busy-wait loops poll the clock; make every poll move time forward. */
    return now_ms++;
}

uint32_t plat_timecount(void)
{
    return plat_time_ms() * 7 / 100;
}

uint32_t plat_prof_us(void)
{
    return 0;
}

void plat_delay_ms(int ms)
{
    if (ms > 0)
        now_ms += ms;
}

int plat_poll_event(plat_event_t *ev)
{
    if (!script_checked)
        script_read();
    while (next_valid && now_ms >= next_ev.ms)
    {
        if (next_ev.shot)
        {
            write_shot(next_ev.file, shown);
            script_read();
            continue;
        }
        ev->type = next_ev.down ? PLAT_EV_KEYDOWN : PLAT_EV_KEYUP;
        ev->scan = next_ev.scan;
        ev->ascii = next_ev.down ? next_ev.ascii : 0;
        script_read();
        return 1;
    }
    ev->type = PLAT_EV_NONE;
    return 0;
}

void plat_sfx_play(int c, const uint8_t *pcm, int len, int rate, int lvol, int rvol)
{
    (void)c; (void)pcm; (void)len; (void)rate; (void)lvol; (void)rvol;
}
void plat_sfx_play16(int c, const int16_t *pcm, int len, int rate, int lvol, int rvol)
{
    (void)c; (void)pcm; (void)len; (void)rate; (void)lvol; (void)rvol;
}
void plat_sfx_set_volume(int c, int lvol, int rvol) { (void)c; (void)lvol; (void)rvol; }
void plat_sfx_stop(int c) { (void)c; }
int  plat_sfx_playing(int c) { (void)c; return 0; }
void plat_music_play(const uint8_t *a, uint32_t n, uint32_t pos, int pred, int index)
{ (void)a; (void)n; (void)pos; (void)pred; (void)index; }
uint32_t plat_music_stop(void) { return 0; }
void plat_music_volume(int vol) { (void)vol; }
