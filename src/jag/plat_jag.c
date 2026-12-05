/* plat_jag.c: Jaguar platform backend (see plat.h).
 * Video: double-buffered 8bpp framebuffers + CLUT (jag_sys.c). Time: Jerry
 * timer 1 at 70 Hz. Data: the asset pack in ROM. Input (step 08) and sound
 * (steps 13-14) are stubs for now.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <malloc.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../plat.h"
#include "../pak.h"
#include "jag.h"
#include "jagregs.h"

extern const uint8_t __pak_start[], __pak_end[];

/* ---- lifecycle ------------------------------------------------------------ */

void plat_early_init(void)
{
    jag_init();
    jag_con_clear(0);
    pak_open(__pak_start, (uint32_t)(__pak_end - __pak_start));
}

extern const uint32_t gpu_walls[], gpu_walls_end[];
extern const uint32_t dsp_sound[], dsp_sound_end[];

static void sfx_init(void);

void plat_init(void)
{
    jag_gpu_run(gpu_walls, gpu_walls_end);
    sfx_init();
}

/* ---- 3D view: walls and sprites drawn by the GPU (src/jag/gpu_walls.s) - */

/* The buffer that posted commands draw into (plat_screen_lock) */
static const uint8_t *gpu_dst;

/* Queue a GPU command (jag_gpu_post): the GPU runs it after the ones
 * before it, while the 68000 goes on. arg5/result: cmd 4 only. */
static void gpu_command(uint32_t cmd, const void *table, int n, uint8_t *vbuf,
                        int pitch, int viewheight, uint32_t arg5, uint32_t result)
{
    uint32_t a[6];
    jag_blit_wait();                    /* the view is cleared first */
    a[0] = (uint32_t)table;
    a[1] = (uint32_t)n;
    a[2] = (uint32_t)vbuf;
    a[3] = (uint32_t)pitch;
    a[4] = (uint32_t)viewheight;
    a[5] = arg5;
    gpu_dst = vbuf;
    __asm__ volatile ("" ::: "memory"); /* the table is complete */
    jag_gpu_post(cmd, a, result);       /* no wait: see plat_gpu_sync */
}

void plat_gpu_sync(void)
{
    jag_blit_wait();                    /* a view clear (plat_clear_view) */
    jag_gpu_idle_wait();                /* every queued command has run */
    __asm__ volatile ("" ::: "memory");
}

/* ---- textured floor/ceiling: GPU cmd 5, an overlay over the raycast ------
 * GPU RAM is full, so gpu_floor (assembled at ray_start) is copied over the
 * raycast code once the raycast is done, and the raycast is copied back
 * before the next one. Both copies run while the GPU draws walls or sprites,
 * whose code lies below ray_start. */
extern const uint32_t gpu_floor[], gpu_floor_end[];
extern const char ray_start[], fl_wh_end[];
static int floor_loaded;

static void gpu_overlay(const uint32_t *src, const uint32_t *end)
{
#ifdef JAG_OVERLAY_68K
    volatile uint32_t *dst = (volatile uint32_t *)ray_start;
    while (src < end)
        *dst++ = *src++;                /* GPU RAM needs 32-bit writes */
#else
    /* the Blitter copies while the 68000 goes on; GPU commands and the
     * raycast wait for it (gpu_command, plat_raycast) */
    jag_blit_copy_longs((volatile void *)ray_start, src, end - src);
#endif
}

static void raycast_restore(void)
{
    if (floor_loaded)
    {
        const uint32_t *ray = gpu_walls + ((uint32_t)ray_start - GPU_RAM_BASE) / 4;
        gpu_overlay(ray, ray + (fl_wh_end - ray_start) / 4); /* code + fl_wh */
        floor_loaded = 0;
    }
}

void plat_draw_floor(const plat_floor_t *f)
{
#ifndef JAG_FLOOR_C
    /* the GPU writes longwords: needs an aligned view whose width is a
     * multiple of 4 (always true for the view sizes Wolf4SDL offers) */
    if (((uint32_t)f->vbuf | f->pitch | f->viewwidth) & 3)
#endif
    {
        plat_gpu_sync();
        plat_draw_floor_c(f);
        return;
    }
#ifndef JAG_FLOOR_C
    if ((uint32_t)(fl_wh_end - ray_start) / 4 > (uint32_t)(gpu_walls_end - gpu_walls)
                                    - ((uint32_t)ray_start - GPU_RAM_BASE) / 4)
        jag_fatal("gpu_floor larger than the raycast it replaces");
    if (!floor_loaded)
    {
        gpu_overlay(gpu_floor, gpu_floor_end);
        floor_loaded = 1;
    }
    /* the per-row divisions of plat_draw_floor_c, computed here once per
     * view size: dist = (heightnumerator / (y + 1)) << 5 and tex_step */
    static int32_t rows[100 * 2] __attribute__((aligned(4)));
    static int32_t rows_hn, rows_vw, rows_vh;
    if (f->heightnumerator != rows_hn || f->viewwidth != rows_vw
        || f->viewheight != rows_vh)
    {
        int y;
        for (y = 0; y < f->viewheight >> 1 && y < 100; y++)
        {
            int32_t dist = (f->heightnumerator / (y + 1)) << 5;
            rows[2 * y] = dist;
            rows[2 * y + 1] = (dist << 8) / f->viewwidth / 175;
        }
        rows_hn = f->heightnumerator;
        rows_vw = f->viewwidth;
        rows_vh = f->viewheight;
    }
    ((plat_floor_t *)f)->rows = rows;
#ifdef JAG_FLOOR_CHECK
    /* the C version on a copy of the view must give the same pixels */
    static uint8_t ref[320 * 200];
    plat_floor_t c = *f;
    int y, x, h = f->viewheight, w = f->viewwidth;
    plat_gpu_sync();
    for (y = 0; y < h; y++)
        memcpy(ref + y * w, f->vbuf + y * f->pitch, w);
    c.vbuf = ref;
    c.pitch = w;
    plat_draw_floor_c(&c);
#endif
    gpu_command(5, f, 0, f->vbuf, f->pitch, f->viewheight, 0, 0);
#ifdef JAG_FLOOR_CHECK
    /* compare where the C version draws: rows y0.. below and above the
     * middle, columns not covered by the walls (drawn after the floor) */
    plat_gpu_sync();
    {
        int half = h >> 1, y0 = f->min_wallheight >> 3, yy;
        if (!y0) y0 = 1;
        for (y = y0; y < half; y++)
            for (x = 0; x < w; x++)
            {
                if (f->wallheight[x] >> 3 > y)
                    continue;
                for (yy = half + y; yy >= 0; yy = (yy == half + y) ? half - y - 1 : -1)
                    if (ref[yy * w + x] != f->vbuf[yy * f->pitch + x])
                    {
                        char buf[80];
                        snprintf(buf, sizeof buf, "floor: GPU != C at x %d y %d (%d, %d)",
                                 x, yy, f->vbuf[yy * f->pitch + x], ref[yy * w + x]);
                        jag_fatal(buf);
                    }
            }
    }
#endif
#endif
}

void plat_draw_sprites(const plat_spritecol_t *cols, int n, uint8_t *vbuf,
                       int pitch, int viewheight)
{
    /* not used by the game any more (plat_draw_shapes draws sprites) */
    (void)cols; (void)n; (void)vbuf; (void)pitch; (void)viewheight;
    jag_fatal("plat_draw_sprites is not implemented on the Jaguar");
}

void plat_draw_shapes(const plat_shape_t *s, int n, const int32_t *wallheight,
                      int viewwidth, uint8_t *vbuf, int pitch, int viewheight)
{
    if (n <= 0)
        return;
    /* cmd 4 reads arg[5] and result (viewwidth) as input */
    gpu_command(4, s, n, vbuf, pitch, viewheight, (uint32_t)wallheight,
                (uint32_t)viewwidth);
}

void plat_clear_map(uint8_t *map)
{
    if ((uintptr_t)map & 7)
        memset(map, 0, 64 * 64);
    else
        jag_blit_clear_map(map);        /* ~30x faster than the 68000 */
}

void plat_clear_view(uint8_t *dst, int pitch, int w, int h1, uint8_t c1,
                     int h2, uint8_t c2)
{
    plat_gpu_sync();
    if (pitch == JAG_SCREENW && !((uintptr_t)dst & 7) && !(w & 7))
        jag_blit_fill2(dst, h1, c1, dst + h1 * pitch, h2, c2, w);
    else
    {
        plat_fill(dst, pitch, w, h1, c1);
        plat_fill(dst + h1 * pitch, pitch, w, h2, c2);
    }
}

void plat_fill(uint8_t *dst, int pitch, int w, int h, uint8_t color)
{
    if (h <= 0 || w <= 0)
        return;
    plat_gpu_sync();
    if (pitch == JAG_SCREENW && !((uintptr_t)dst & 7) && !(w & 7))
        jag_blit_fill(dst, w, h, color);
    else
        for (int y = 0; y < h; y++, dst += pitch)
            memset(dst, color, w);
}

/* raycast on the GPU (cmd 3); JAG_RAYCAST_C uses the 68000 C version */
_Static_assert(offsetof(plat_raycast_t, ncols) == 88
               && offsetof(plat_raycast_t, min_wallheight) == 92
               && offsetof(plat_raycast_t, pwall) == 96
               && offsetof(plat_raycast_t, pwalltile) == 116,
               "gpu_walls.s expects this plat_raycast_t layout");

void plat_raycast(plat_raycast_t *r)
{
#ifdef JAG_RAYCAST_C
    plat_raycast_c(r);
#else
    if (((uintptr_t)r | (uintptr_t)r->finetangent | (uintptr_t)r->hwall
         | (uintptr_t)r->vwall | (uintptr_t)r->hdoor | (uintptr_t)r->vdoor
         | (uintptr_t)r->cols | (uintptr_t)r->wallheight) & 3)
        jag_fatal("plat_raycast: tables must be 4-byte aligned");
#ifdef JAG_RAYCAST_CHECK
    static uint8_t vis[64 * 64];
    static plat_wallcol_t cols[320];
    static int32_t wh[320];
    plat_raycast_t c = *r;
    memcpy(vis, r->spotvis, sizeof vis);
    c.spotvis = vis; c.cols = cols; c.wallheight = wh;
    plat_raycast_c(&c);
#endif
    jag_gpu_idle_wait();                /* the GPU only: the Blitter may
                                           still clear the view */
    if (floor_loaded)
    {
        raycast_restore();              /* over the floor code: the GPU
                                           is idle */
        jag_blit_wait();                /* the raycast code is back */
    }
    __asm__ volatile ("" ::: "memory");
    jag_mailbox.arg[0] = (uint32_t)r;
    __asm__ volatile ("" ::: "memory");
    jag_mailbox.cmd = 3;
    while (jag_mailbox.cmd && jag_blit_poll())
        ;                               /* the view clear runs meanwhile */
    jag_gpu_wait(&jag_mailbox.cmd);
    __asm__ volatile ("" ::: "memory");
#ifdef JAG_RAYCAST_CHECK
    {
        char buf[200];
        const char *what = 0;
        int i = 0;
        if (r->ncols != c.ncols) what = "ncols";
        else if (r->min_wallheight != c.min_wallheight) what = "minwh";
        if (!what)
            for (i = 0; i < r->viewwidth; i++)
                if (r->wallheight[i] != wh[i]) { what = "wallheight"; break; }
        if (!what)
            for (i = 0; i < c.ncols; i++)
                if (r->cols[i].x != cols[i].x || r->cols[i].src != cols[i].src
                    || r->cols[i].h != cols[i].h) { what = "col"; break; }
        if (!what)
            for (i = 0; i < 4096; i++)
                if (r->spotvis[i] != vis[i]) { what = "spotvis"; break; }
        if (what)
        {
            int j = i < 320 ? i : 0;
            siprintf(buf, "RAYCAST %s i=%d\nGPU n=%ld min=%ld x=%ld src=%lx h=%ld wh=%ld\n"
                     "C   n=%ld min=%ld x=%ld src=%lx h=%ld wh=%ld\nvis %d %d",
                     what, i, r->ncols, r->min_wallheight, r->cols[j].x,
                     (long)r->cols[j].src, r->cols[j].h, r->wallheight[j],
                     c.ncols, c.min_wallheight, cols[j].x, (long)cols[j].src,
                     cols[j].h, wh[j], i < 4096 ? r->spotvis[i] : 0, i < 4096 ? vis[i] : 0);
            jag_fatal(buf);
        }
    }
#endif
#endif
}

void plat_draw_walls(const plat_wallcol_t *cols, int n, uint8_t *vbuf,
                     int pitch, int viewheight)
{
    if (n > 0)
        gpu_command(1, cols, n, vbuf, pitch, viewheight, 0, 0);
}

void plat_shutdown(void)
{
}

void plat_debug_print(const char *s)
{
    jag_con_puts(s);
}

void plat_exit(int code, const char *msg)
{
    if (msg && *msg)
        jag_fatal(msg);
    (void)code;
    jag_fatal("The game has ended.");
}

extern size_t jag_heap_free(void);

uint32_t plat_free_ram(void)
{
    /* never handed to malloc + free inside malloc's arena */
    struct mallinfo mi = mallinfo();
    return (uint32_t)(jag_heap_free() + mi.fordblks);
}

void plat_demotest_report(const char *text)
{
    __asm__ volatile ("move.w #0x2700,%%sr" ::: "cc");
    jag_con_clear(0);
    jag_con_color(15, 0);
    jag_con_puts("WOLF3D-JAG DEMO SYNC TEST\n\n");
    jag_con_puts(text);
    jag_video_poll_forever();
}

/* ---- video ---------------------------------------------------------------- */

void plat_set_palette(const wlcolor_t *pal)
{
    uint16_t clut[256];
    for (int i = 0; i < 256; i++)
        clut[i] = (uint16_t)(((pal[i].r >> 3) << 11) | ((pal[i].b >> 3) << 6) | (pal[i].g >> 2));
    jag_queue_clut(clut);
}

/* View mode: the newest complete 3D frame is in view_src; view_unsynced
 * while the screen's view rectangle does not have it yet. The frame being
 * drawn (plat_view_begin .. plat_view_end) is in view_draw. */
static const uint8_t *view_screen;
static uint8_t *view_src;
static int view_x, view_y, view_w, view_h, view_unsynced;
static struct { const uint8_t *screen; uint8_t *buf; int x, y, w, h; } view_draw;

uint8_t *plat_view_begin(const uint8_t *screen, int x, int y, int w, int h)
{
#ifdef JAG_NO_VIEWMODE
    (void) screen; (void) x; (void) y; (void) w; (void) h;
    return NULL;
#else
    if (((uintptr_t)screen & 7) || (x & 7) || (w & 7) || w <= 0 || h <= 0)
        return NULL;
    plat_gpu_sync();
    view_draw.screen = screen;
    view_draw.x = x;
    view_draw.y = y;
    view_draw.w = w;
    view_draw.h = h;
    view_draw.buf = jag_backbuffer();
    return view_draw.buf;
#endif
}

void plat_view_end(void)
{
    view_screen = view_draw.screen;
    view_x = view_draw.x;
    view_y = view_draw.y;
    view_w = view_draw.w;
    view_h = view_draw.h;
    view_src = view_draw.buf;
    view_unsynced = 1;
}

void plat_view_show(void)
{
    plat_gpu_sync();
    jag_flip_view(view_screen, view_x, view_y, view_w, view_h);
}

static void view_sync(const uint8_t *p, int x, int y, int w, int h)
{
    if (view_unsynced && p == view_screen
        && x < view_x + view_w && view_x < x + w
        && y < view_y + view_h && view_y < y + h)
    {
        unsigned ofs = view_y * JAG_SCREENW + view_x;
        plat_gpu_sync();
        jag_blit_copy_rect((uint8_t *)view_screen + ofs, view_src + ofs, view_w, view_h);
        view_unsynced = 0;
    }
}

void plat_screen_lock(const uint8_t *p, int x, int y, int w, int h)
{
    /* Blitter fills (plat_fill) finish first; the GPU only when its
     * queued commands draw into p (not in view mode: the view has a
     * buffer of its own), so the game logic can update the status bar
     * while the GPU draws the view */
    jag_blit_wait();
    if (gpu_dst >= p && gpu_dst < p + JAG_SCREENW * 200)
        plat_gpu_sync();
    view_sync(p, x, y, w, h);
}

void plat_present(const uint8_t *pixels)
{
    plat_gpu_sync();
    view_sync(pixels, 0, 0, JAG_SCREENW, 200);
    uint8_t *back = jag_backbuffer();
#ifdef JAG_NO_BLITTER
    memcpy(back, pixels, JAG_SCREENW * JAG_SCREENH);
#else
    if (((uintptr_t)pixels & 7) == 0)
        jag_blit_copy_screen(back, pixels);
    else
        memcpy(back, pixels, JAG_SCREENW * JAG_SCREENH);
#endif
    jag_flip();
}

void plat_read_screen(uint8_t *pixels)
{
    plat_gpu_sync();
    jag_wait_flip();
    int x, y, w, h;
    const uint8_t *screen = jag_shown_view(&x, &y, &w, &h);
    if (screen)
    {
        const uint8_t *fb = jag_framebuffer();
        memcpy(pixels, screen, JAG_SCREENW * JAG_SCREENH);
        for (int i = y; i < y + h; i++)
            memcpy(pixels + i * JAG_SCREENW + x, fb + i * JAG_SCREENW + x, w);
    }
    else
        memcpy(pixels, jag_framebuffer(), JAG_SCREENW * JAG_SCREENH);
}

/* ---- time ----------------------------------------------------------------- */

uint32_t plat_timecount(void)
{
    return jag_timecount;
}

uint32_t plat_time_ms(void)
{
    /* rounded up, so that plat_time_ms() * 7 / 100 == plat_timecount() */
    return (jag_timecount * 100 + 6) / 7;
}

uint32_t plat_prof_us(void)
{
    return jag_prof_us();
}

void plat_delay_ms(int ms)
{
    if (ms <= 0)
        return;
    uint32_t tics = ((uint32_t)ms * 7 + 99) / 100;
    uint32_t start = jag_timecount;
    while (jag_timecount - start < tics)
        ;
}

/* ---- input: joypad buttons become key events ------------------------------
 * Gameplay keys of the PC version, which the menus also understand:
 *   D-pad = arrows, A = Ctrl (fire / select / yes), B = Space (open /
 *   select), C = Alt (strafe / back / no), Option = Esc (menu),
 *   Pause = Pause, keypad 1-9 = 1-9 (weapons), 0 = Shift (run),
 *   # = Enter, * = Tab. */

static const struct { uint8_t scan, ascii; } padkeys[JAG_PAD_NUMBUTTONS] = {
    [JAG_PAD_UP]     = { 0x48, 0 },   [JAG_PAD_DOWN]  = { 0x50, 0 },
    [JAG_PAD_LEFT]   = { 0x4b, 0 },   [JAG_PAD_RIGHT] = { 0x4d, 0 },
    [JAG_PAD_A]      = { 0x1d, 0 },   [JAG_PAD_B]     = { 0x39, ' ' },
    [JAG_PAD_C]      = { 0x38, 0 },   [JAG_PAD_OPTION] = { 0x01, 27 },
    [JAG_PAD_PAUSE]  = { 0x61, 0 },
    [JAG_PAD_0]      = { 0x2a, 0 },
    [JAG_PAD_1] = { 0x02, '1' }, [JAG_PAD_2] = { 0x03, '2' }, [JAG_PAD_3] = { 0x04, '3' },
    [JAG_PAD_4] = { 0x05, '4' }, [JAG_PAD_5] = { 0x06, '5' }, [JAG_PAD_6] = { 0x07, '6' },
    [JAG_PAD_7] = { 0x08, '7' }, [JAG_PAD_8] = { 0x09, '8' }, [JAG_PAD_9] = { 0x0a, '9' },
    [JAG_PAD_STAR]   = { 0x0f, 9 },   [JAG_PAD_HASH]  = { 0x1c, 13 },
};

static uint32_t pad_reported;       /* state already sent as events */

int plat_poll_event(plat_event_t *ev)
{
    uint32_t now = jag_pad;
    uint32_t changed = now ^ pad_reported;
    if (!changed)
    {
        ev->type = PLAT_EV_NONE;
        return 0;
    }
    for (int b = 0; b < JAG_PAD_NUMBUTTONS; b++)
    {
        if (!(changed & (1u << b)))
            continue;
        pad_reported ^= 1u << b;
        int down = (now >> b) & 1;
        ev->type = down ? PLAT_EV_KEYDOWN : PLAT_EV_KEYUP;
        ev->scan = padkeys[b].scan;
        ev->ascii = down ? padkeys[b].ascii : 0;
        return 1;
    }
    ev->type = PLAT_EV_NONE;
    return 0;
}

/* ---- sound effects: the DSP mixer (src/jag/dsp_sound.s) ------------------
 * Channel table in DSP RAM, 6 longwords per channel (see dsp_sound.s). */

#define SFX_OUTRATE 20774u           /* 26.59 MHz / (64 * 20) */
#define SFX_CHANNELS ((volatile uint32_t *)0xF1BF00)
enum { CH_BASE, CH_POS, CH_STEP, CH_LEN, CH_LVOL, CH_RVOL, CH_SIZE };
/* music state, 6 longwords after the channels (see dsp_sound.s) */
#define MUSIC_STATE ((volatile uint32_t *)0xF1BF80)
enum { MU_BASE, MU_POS, MU_LEN, MU_PRED, MU_INDEX, MU_VOL, MU_PHASE, MU_PREV };

static void sfx_init(void)
{
    for (int c = 0; c < PLAT_SFX_CHANNELS; c++)
        for (int i = 0; i < CH_SIZE; i++)
            SFX_CHANNELS[c * CH_SIZE + i] = 0;
    for (int i = 0; i < 8; i++)
        MUSIC_STATE[i] = 0;
    MUSIC_STATE[MU_VOL] = 16;
    jag_dsp_run(dsp_sound, dsp_sound_end);
}

void plat_sfx_play(int c, const uint8_t *pcm, int len, int rate, int lvol, int rvol)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || len <= 0)
        return;
    volatile uint32_t *ch = SFX_CHANNELS + c * CH_SIZE;
    ch[CH_LEN] = 0;                     /* idle while it is set up */
    ch[CH_BASE] = (uint32_t)pcm;
    ch[CH_POS] = 0;
    ch[CH_STEP] = ((uint32_t)rate << 16) / SFX_OUTRATE;
    ch[CH_LVOL] = (uint32_t)lvol;
    ch[CH_RVOL] = (uint32_t)rvol;
    ch[CH_LEN] = (uint32_t)len;         /* armed */
}

void plat_sfx_play16(int c, const int16_t *pcm, int len, int rate, int lvol, int rvol)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS || len <= 0)
        return;
    volatile uint32_t *ch = SFX_CHANNELS + c * CH_SIZE;
    ch[CH_LEN] = 0;
    ch[CH_BASE] = (uint32_t)pcm | 0x80000000u;  /* bit 31: 16-bit samples */
    ch[CH_POS] = 0;
    ch[CH_STEP] = ((uint32_t)rate << 16) / SFX_OUTRATE;
    ch[CH_LVOL] = (uint32_t)lvol;
    ch[CH_RVOL] = (uint32_t)rvol;
    ch[CH_LEN] = (uint32_t)len;
}

void plat_sfx_set_volume(int c, int lvol, int rvol)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS)
        return;
    SFX_CHANNELS[c * CH_SIZE + CH_LVOL] = (uint32_t)lvol;
    SFX_CHANNELS[c * CH_SIZE + CH_RVOL] = (uint32_t)rvol;
}

void plat_sfx_stop(int c)
{
    if (c >= 0 && c < PLAT_SFX_CHANNELS)
        SFX_CHANNELS[c * CH_SIZE + CH_LEN] = 0;
}

int plat_sfx_playing(int c)
{
    if (c < 0 || c >= PLAT_SFX_CHANNELS)
        return 0;
    return SFX_CHANNELS[c * CH_SIZE + CH_LEN] != 0;
}

/* ---- music: the ADPCM voice of the DSP mixer ---------------------------- */

void plat_music_play(const uint8_t *adpcm, uint32_t nsamples, uint32_t pos, int pred, int index)
{
    MUSIC_STATE[MU_LEN] = 0;            /* off while it is set up */
    for (volatile int i = 0; i < 300; i++)  /* > 1 sample: an interrupt that */
        ;                               /* saw the old len has stored its state */
    MUSIC_STATE[MU_BASE] = (uint32_t)adpcm;
    MUSIC_STATE[MU_POS] = pos;
    MUSIC_STATE[MU_PRED] = (uint32_t)pred;
    MUSIC_STATE[MU_INDEX] = (uint32_t)index;
    MUSIC_STATE[MU_PHASE] = 0;
    MUSIC_STATE[MU_PREV] = (uint32_t)pred;
    MUSIC_STATE[MU_LEN] = nsamples;     /* armed */
}

uint32_t plat_music_stop(void)
{
    MUSIC_STATE[MU_LEN] = 0;
    return MUSIC_STATE[MU_POS];
}

void plat_music_volume(int vol)
{
    MUSIC_STATE[MU_VOL] = (uint32_t)vol;
}

/* ---- files: everything comes from the asset pack ------------------------ */

int plat_fopen(const char *name) { (void)name; return -1; }
int32_t plat_fread(int fh, void *buf, int32_t len) { (void)fh; (void)buf; (void)len; return -1; }
int32_t plat_fseek(int fh, int32_t pos) { (void)fh; (void)pos; return -1; }
int32_t plat_fsize(int fh) { (void)fh; return -1; }
void plat_fclose(int fh) { (void)fh; }
