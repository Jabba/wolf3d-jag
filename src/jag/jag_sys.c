/* jag_sys.c: Jaguar system layer - video setup, Object Processor list,
 * interrupts (VBL + Jerry timer), 70 Hz tic counter, GPU loader.
 * Register facts: Atari Jaguar Technical Reference; see docs/JAGUAR.md.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <string.h>
#include "jag.h"
#include "jagregs.h"

volatile uint32_t jag_vblcount;
volatile uint32_t jag_timecount;

static int pal;

/* ---- framebuffer and Object Processor list ----------------------------- */

/* Three framebuffers: one displayed, one waiting for the next VBL, one to
 * draw into (so drawing never waits for the VBL). */
#define NUM_FB 3
static uint8_t  framebuffers[NUM_FB][JAG_SCREENW * JAG_SCREENH] __attribute__((aligned(16)));
static volatile int displayed;              /* index of the shown buffer */
static volatile int flip_pending;
static volatile int flip_index;             /* the buffer to show next */
static int back = 1;                        /* the buffer to draw into */
/* View mode (jag_flip_view): the OP shows the game's screen buffer and, over
 * it, the 3D view rectangle from the framebuffer; else the framebuffer. */
static struct { const uint8_t *screen; int x, y, w, h; } view_next, view_shown;
static volatile int clut_pending;
static uint16_t clut_queue[256];
static int bitmap_ypos;

/* The OP writes into the list while displaying it, so the live list is
 * rebuilt from a template on every VBL. Objects are phrase (8-byte)
 * aligned; the bitmap object comes first. */
#define OPLIST_LONGS 22         /* 5 bitmaps (2 phrases each) + stop */
static uint32_t oplist[OPLIST_LONGS] __attribute__((aligned(32)));
static uint32_t optemplate[OPLIST_LONGS];

/* Bitmap object, phrase 0: type 0, YPOS (half-lines), HEIGHT, LINK, DATA.
 * Phrase 1: XPOS, DEPTH, PITCH, DWIDTH, IWIDTH, flags. */
static void make_bitmap(uint32_t *o, const void *data, const void *link,
                        int xpos, int ypos, int height, int depth,
                        int dwidth, int iwidth)
{
    uint32_t d = (uint32_t)data >> 3;
    uint32_t l = (uint32_t)link >> 3;

    o[0] = (d << 11) | (l >> 8);
    o[1] = ((l & 0xff) << 24) | ((uint32_t)height << 14) | ((uint32_t)ypos << 3);
    o[2] = (uint32_t)iwidth >> 4;
    o[3] = ((uint32_t)(iwidth & 0xf) << 28) | ((uint32_t)dwidth << 18)
         | (1u << 15) /* pitch 1 */ | ((uint32_t)depth << 12) | (xpos & 0xfff);
}

static void make_stop(uint32_t *o)
{
    o[0] = 0;
    o[1] = 4;                   /* type 4 = stop */
}

/* The list for the shown buffer: one full-screen bitmap, or in view mode
 * the view rectangle of the framebuffer and the screen buffer around it
 * (top, left, right, bottom: no pixel is fetched twice), then the stop
 * object. */
static void make_oplist(void)
{
    uint32_t *o = optemplate;

    if (view_shown.screen)
    {
        const uint8_t *sc = view_shown.screen;
        int x = view_shown.x, y = view_shown.y, w = view_shown.w, h = view_shown.h;
        int r = x + w;
        struct { const uint8_t *d; int x, y, w, h; } part[5] = {
            { framebuffers[displayed] + y * JAG_SCREENW + x, x, y, w, h },
            { sc, 0, 0, JAG_SCREENW, y },
            { sc + y * JAG_SCREENW, 0, y, x, h },
            { sc + y * JAG_SCREENW + r, r, y, JAG_SCREENW - r, h },
            { sc + (y + h) * JAG_SCREENW, 0, y + h, JAG_SCREENW, JAG_SCREENH - y - h },
        };
        for (int i = 0; i < 5; i++)
            if (part[i].w > 0 && part[i].h > 0)
            {
                make_bitmap(o, part[i].d, &oplist[o - optemplate + 4],
                            part[i].x, bitmap_ypos + part[i].y * 2, part[i].h,
                            3, JAG_SCREENW / 8, part[i].w / 8);
                o += 4;
            }
    }
    else
    {
        make_bitmap(o, framebuffers[displayed], &oplist[4],
                    0, bitmap_ypos, JAG_SCREENH, 3, JAG_SCREENW / 8, JAG_SCREENW / 8);
        o += 4;
    }
    make_stop(o);               /* right after the last bitmap */
    for (o += 2; o < &optemplate[OPLIST_LONGS]; )
        *o++ = 0;
}

/* ---- interrupts --------------------------------------------------------- */

extern void jag_irq_entry(void);
extern void jag_exc_2(void), jag_exc_3(void), jag_exc_4(void), jag_exc_5(void),
            jag_exc_6(void), jag_exc_7(void), jag_exc_8(void), jag_exc_9(void),
            jag_exc_10(void), jag_exc_11(void), jag_exc_24(void), jag_exc_0(void);

static uint16_t int1_enabled;
static volatile uint8_t gpuq_n;         /* GPU command queue (jag_gpu_post) */
static void gpuq_start(void);

void jag_irq(void)
{
    uint16_t pending = INT1 & 0x1f;

    /* Jerry timer 1: the 70 Hz game tic. Always check Jerry's own latch:
     * Virtual Jaguar does not set Tom's Jerry-pending bit in INT1. */
    if (J_INT & J_TIM1ENA)
    {
        jag_timecount++;
        J_INT = J_TIM1CLR | J_TIM1ENA;          /* ack, keep enabled */
        pending |= C_JERENA;
    }

    /* C_GPUENA: the GPU went idle (gpu_walls.s, wait): start the next
     * queued command. Checked on every interrupt, so a lost GPU interrupt
     * only delays the queue. The interrupt also wakes the 68000 from STOP
     * in jag_gpu_wait. */
    if (gpuq_n)
        gpuq_start();
    if (pending & C_VIDENA)
    {
        if (flip_pending)
        {
            displayed = flip_index;
            view_shown = view_next;
            make_oplist();
            flip_pending = 0;
        }
        for (int i = 0; i < OPLIST_LONGS; i++)
            oplist[i] = optemplate[i];
        jag_pad_poll();
        if (clut_pending)
        {
            for (int i = 0; i < 256; i++)
                CLUT[i] = clut_queue[i];
            clut_pending = 0;
        }
        jag_vblcount++;
    }

    INT1 = int1_enabled | (uint16_t)(pending << 8);    /* clear handled */
    INT2 = 0;                                           /* resume bus */
}

/* Keep the display alive with interrupts masked (crash screen): rebuild the
 * OP list once per field by watching the video line counter. */
static int vi_line;

void jag_video_poll_forever(void)
{
    for (;;)
    {
        while ((VC & 0x7ff) < vi_line)
            ;
        for (int i = 0; i < OPLIST_LONGS; i++)
            oplist[i] = optemplate[i];
        while ((VC & 0x7ff) >= vi_line)
            ;
    }
}

/* Microseconds from the VBL count and the half-line counter. jag_vblcount
 * increments at half-line VI, so the line offset is counted from there.
 * Resolution one half-line (~32 us). */
uint32_t jag_prof_us(void)
{
    uint32_t v, vc;
    do
    {
        v = jag_vblcount;
        vc = VC & 0x7ff;
    } while (v != jag_vblcount);
    uint32_t lines = pal ? 625 : 525;              /* half-lines per field */
    uint32_t field_us = pal ? 20000 : 16683;
    uint32_t off = (vc + lines - (uint32_t)vi_line) % lines;
    return v * field_us + off * field_us / lines;
}

void jag_wait_vbl(void)
{
    uint32_t v = jag_vblcount;
    while (jag_vblcount == v)
        ;
}

int jag_is_pal(void)
{
    return pal;
}

/* ---- init --------------------------------------------------------------- */

static void install_vectors(void)
{
    /* default: everything is a crash */
    for (int v = 2; v < 256; v++)
        VECTOR(v) = (uint32_t)jag_exc_0;
    VECTOR(2) = (uint32_t)jag_exc_2;
    VECTOR(3) = (uint32_t)jag_exc_3;
    VECTOR(4) = (uint32_t)jag_exc_4;
    VECTOR(5) = (uint32_t)jag_exc_5;
    VECTOR(6) = (uint32_t)jag_exc_6;
    VECTOR(7) = (uint32_t)jag_exc_7;
    VECTOR(8) = (uint32_t)jag_exc_8;
    VECTOR(9) = (uint32_t)jag_exc_9;
    VECTOR(10) = (uint32_t)jag_exc_10;
    VECTOR(11) = (uint32_t)jag_exc_11;
    VECTOR(24) = (uint32_t)jag_exc_24;
    VECTOR(64) = (uint32_t)jag_irq_entry;      /* Tom interrupts ($100) */
}

static void video_init(void)
{
    /* Centre a 320x200 window (4 clocks per pixel) on the region's screen
     * middle; timing registers (HP, VP, ...) were set by the boot ROM. */
    int hmid = pal ? 843 : 823;     /* pixel clocks */
    int vmid = pal ? 322 : 266;     /* half-lines */
    /* JAG_HSHIFT (pixel clocks): BigPEmu shows slightly less than 320
     * pixels; -16 (4 pixels left) centres the image so a few pixels of
     * overscan are lost evenly on both sides (tested with make jag-align). */
#ifndef JAG_HSHIFT
#define JAG_HSHIFT (-16)
#endif
    int hdb = hmid - JAG_SCREENW * 4 / 2 + JAG_HSHIFT;
    int vdb = vmid - JAG_SCREENH;   /* 200 lines = 400 half-lines */
    int vde = vdb + JAG_SCREENH * 2;

    memset(framebuffers, 0, sizeof(framebuffers));
    for (int i = 0; i < 256; i++)
        CLUT[i] = 0;

    displayed = 0;
    bitmap_ypos = vdb;
    make_oplist();
    for (int i = 0; i < OPLIST_LONGS; i++)
        oplist[i] = optemplate[i];

    /* The horizontal counter runs 0..HP in each half of the line; bit 10
     * marks the second half. HDE falls in the second half, so it is encoded
     * as an offset from HP+1 with $400 set (HP as set by the boot ROM:
     * NTSC 844, PAL 850). */
    int hp = pal ? 850 : 844;
    int hde = hdb + JAG_SCREENW * 4;
    HDB1 = hdb;
    HDB2 = hdb;
    HDE = (uint16_t)((hde - (hp + 1)) | 0x400);
    VDB = vdb;
    VDE = vde;
    /* VI must be odd: Tom compares it with the half-line counter only on
     * odd values (found with JagMCP, which models the chip's netlist; an
     * even VI never interrupts there, while BigPEmu/Virtual Jaguar accept
     * it). */
    VI = vde | 1;
    vi_line = vde;
    BG = 0;
    BORD1 = 0;
    BORD2 = 0;
    jag_set_olp(oplist);
    VMODE = VMODE_VIDEN | VMODE_RGB16 | VMODE_CSYNC | VMODE_BGEN | VMODE_PWIDTH(4);
}

static void timer_init(void)
{
    /* Jerry timer 1 at 70 Hz: clock / ((prescaler+1) * (divider+1)).
     * NTSC 26.590906 MHz: 10 * 37987 = 379870 -> 70.0000 Hz
     * PAL  26.593900 MHz:  8 * 47489 = 379912 -> 70.0002 Hz */
    if (pal)
    {
        JPIT1 = 7;
        JPIT2 = 47488;
    }
    else
    {
        JPIT1 = 9;
        JPIT2 = 37986;
    }
    J_INT = J_TIM1CLR | J_TIM1ENA;
}

void jag_init(void)
{
    pal = (JOYBUTS & CONFIG_NTSC) == 0;

    install_vectors();
    video_init();
    timer_init();

    int1_enabled = C_VIDENA | C_JERENA | C_GPUENA;
    INT1 = int1_enabled | C_VIDCLR | C_JERCLR;
    INT2 = 0;
    __asm__ volatile ("move.w #0x2000,%%sr" ::: "cc");   /* enable interrupts */
}

uint8_t *jag_framebuffer(void)
{
    return framebuffers[displayed];
}

/* Neither shown nor waiting to be shown; the same until the next flip. */
uint8_t *jag_backbuffer(void)
{
    return framebuffers[back];
}

void jag_wait_flip(void)
{
    while (flip_pending)
        ;
}

static void flip_start(void)
{
    jag_wait_flip();                /* at most one flip per VBL */
    flip_index = back;
    flip_pending = 1;
    back = (back + 1) % NUM_FB;
    if (back == displayed)
        back = (back + 1) % NUM_FB;
}

void jag_flip(void)
{
    jag_wait_flip();
    view_next.screen = NULL;
    flip_start();
}

/* Show screen (8-byte aligned, shown directly: later changes appear at
 * once) with the back buffer's rectangle x, y, w, h over it (x and w
 * multiples of 8) from the next VBL on. */
void jag_flip_view(const uint8_t *screen, int x, int y, int w, int h)
{
    jag_wait_flip();
    view_next.screen = screen;
    view_next.x = x;
    view_next.y = y;
    view_next.w = w;
    view_next.h = h;
    flip_start();
}

/* The view rectangle being shown (NULL screen: none). */
const uint8_t *jag_shown_view(int *x, int *y, int *w, int *h)
{
    *x = view_shown.x;
    *y = view_shown.y;
    *w = view_shown.w;
    *h = view_shown.h;
    return view_shown.screen;
}

/* Back to one full-screen bitmap at once (crash screen, console). */
void jag_video_full(void)
{
    flip_pending = 0;
    view_shown.screen = NULL;
    make_oplist();
}

void jag_set_clut(int index, uint16_t rgb16)
{
    CLUT[index & 255] = rgb16;
}

void jag_queue_clut(const uint16_t *rgb16)
{
    for (int i = 0; i < 256; i++)
        clut_queue[i] = rgb16[i];
    clut_pending = 1;
}

/* Wait until *busy is 0, which the GPU clears before it raises its CPU
 * interrupt: sleep with STOP instead of polling (the loop would fetch from
 * the cartridge and read DRAM, taking the bus from the GPU and the
 * Blitter). Interrupts are masked between the test and STOP, so the
 * interrupt cannot slip in between; any interrupt (VBL, timer) also wakes
 * it and it tests again. */
void jag_gpu_wait(volatile uint32_t *busy)
{
#ifdef JAG_GPU_POLL
    while (*busy)
        ;
#else
    for (;;)
    {
        __asm__ volatile ("move.w #0x2700,%%sr" ::: "cc", "memory");
        if (!*busy)
            break;
        __asm__ volatile ("stop #0x2000" ::: "cc", "memory");
    }
    __asm__ volatile ("move.w #0x2000,%%sr" ::: "cc", "memory");
#endif
}

/* GPU command queue. A command posted while the GPU is busy waits here and
 * the GPU-idle interrupt starts it (jag_irq), so the 68000 goes on with
 * its own work (sprite setup, the next tics) instead of sleeping in
 * jag_gpu_wait. The 68000 only touches the queue with interrupts masked. */
#define GPUQ_LEN 4
static struct { uint32_t cmd, arg[6], result; } gpuq[GPUQ_LEN];
static volatile uint8_t gpuq_head;

/* start queued commands while the GPU is idle; interrupts masked */
static void gpuq_start(void)
{
    while (gpuq_n && !jag_mailbox.cmd)
    {
        const uint32_t *e = &gpuq[gpuq_head].cmd;
        for (int i = 0; i < 6; i++)
            jag_mailbox.arg[i] = e[1 + i];
        jag_mailbox.result = e[7];
        __asm__ volatile ("" ::: "memory");
        jag_mailbox.cmd = e[0];
        gpuq_head = (gpuq_head + 1) & (GPUQ_LEN - 1);
        gpuq_n--;
    }
}

/* Post a GPU command (arg[0..5], result as the GPU reads them). Everything
 * it reads must stay unchanged until jag_gpu_idle_wait. */
void jag_gpu_post(uint32_t cmd, const uint32_t *arg, uint32_t result)
{
    for (;;)
    {
        __asm__ volatile ("move.w #0x2700,%%sr" ::: "cc", "memory");
        gpuq_start();
        if (gpuq_n < GPUQ_LEN)
            break;
        __asm__ volatile ("stop #0x2000" ::: "cc", "memory");   /* full */
    }
    int t = (gpuq_head + gpuq_n) & (GPUQ_LEN - 1);
    gpuq[t].cmd = cmd;
    for (int i = 0; i < 6; i++)
        gpuq[t].arg[i] = arg[i];
    gpuq[t].result = result;
    gpuq_n++;
    gpuq_start();                       /* at once if the GPU is idle */
    __asm__ volatile ("move.w #0x2000,%%sr" ::: "cc", "memory");
}

/* Wait until the queue is empty and the GPU idle (see jag_gpu_wait) */
void jag_gpu_idle_wait(void)
{
#ifdef JAG_GPU_POLL
    for (;;)
    {
        __asm__ volatile ("move.w #0x2700,%%sr" ::: "cc", "memory");
        gpuq_start();
        int busy = gpuq_n || jag_mailbox.cmd;
        __asm__ volatile ("move.w #0x2000,%%sr" ::: "cc", "memory");
        if (!busy)
            break;
    }
#else
    for (;;)
    {
        __asm__ volatile ("move.w #0x2700,%%sr" ::: "cc", "memory");
        gpuq_start();
        if (!gpuq_n && !jag_mailbox.cmd)
            break;
        __asm__ volatile ("stop #0x2000" ::: "cc", "memory");
    }
    __asm__ volatile ("move.w #0x2000,%%sr" ::: "cc", "memory");
#endif
}

/* ---- Blitter --------------------------------------------------------------- */

/* A second fill waiting for the Blitter (jag_blit_fill2) */
static struct { void *dst; int w, h; uint8_t color; } blit_next;
static volatile int blit_pending;

static void blit_fill_start(void *dst, int w, int h, uint8_t color);

/* Start the pending fill if the Blitter is idle (call while waiting).
 * Returns whether a fill is still pending. */
int jag_blit_poll(void)
{
    if (blit_pending && (B_CMD & 1))
    {
        blit_pending = 0;
        blit_fill_start(blit_next.dst, blit_next.w, blit_next.h, blit_next.color);
    }
    return blit_pending;
}

/* Wait until the Blitter is idle, including a pending fill. */
void jag_blit_wait(void)
{
    for (;;)
    {
        while (!(B_CMD & 1))
            ;
        if (!blit_pending)
            return;
        jag_blit_poll();
    }
}

/* Copy a w x h rectangle between 320-pixel-wide images (both 8-byte
 * aligned, w a multiple of 8) in phrase mode; returns when done. */
void jag_blit_copy_rect(void *dst, const void *src, int w, int h)
{
    const uint32_t flags = BLIT_PITCH1 | BLIT_PIXEL8 | BLIT_WID320 | BLIT_XADDPHR;
    const uint32_t step = (1u << 16) | ((uint32_t)(-w) & 0xffff);

    jag_blit_wait();
    A1_BASE = (uint32_t)dst;
    A1_FLAGS = flags;
    A1_PIXEL = 0;
    A1_STEP = step;
    A1_FSTEP = 0;
    A1_FPIXEL = 0;
    A2_BASE = (uint32_t)src;
    A2_FLAGS = flags;
    A2_PIXEL = 0;
    A2_STEP = step;
    B_COUNT = ((uint32_t)h << 16) | (uint32_t)w;
    B_CMD = BLIT_SRCEN | BLIT_UPDA1 | BLIT_UPDA2 | BLIT_LFU_S;
    jag_blit_wait();
}

/* Copy a 320x200 8bpp image (both 8-byte aligned) in phrase mode. */
void jag_blit_copy_screen(void *dst, const void *src)
{
    const uint32_t flags = BLIT_PITCH1 | BLIT_PIXEL8 | BLIT_WID320 | BLIT_XADDPHR;
    const uint32_t step = (1u << 16) | ((uint32_t)(-JAG_SCREENW) & 0xffff);

    jag_blit_wait();
    A1_BASE = (uint32_t)dst;
    A1_FLAGS = flags;
    A1_PIXEL = 0;
    A1_STEP = step;
    A1_FSTEP = 0;
    A1_FPIXEL = 0;
    A2_BASE = (uint32_t)src;
    A2_FLAGS = flags;
    A2_PIXEL = 0;
    A2_STEP = step;
    B_COUNT = ((uint32_t)JAG_SCREENH << 16) | JAG_SCREENW;
    B_CMD = BLIT_SRCEN | BLIT_UPDA1 | BLIT_UPDA2 | BLIT_LFU_S;
    jag_blit_wait();
}

/* Fill a rectangle with one colour (pattern fill, phrase mode). dst must be
 * 8-byte aligned, w a multiple of 8, lines 320 pixels apart. */
static void blit_fill_start_w(void *dst, int w, int h, uint8_t color, uint32_t wid);

static void blit_fill_start(void *dst, int w, int h, uint8_t color)
{
    blit_fill_start_w(dst, w, h, color, BLIT_WID320);
}

/* Copy n longwords to GPU (or DSP) RAM, which takes 32-bit writes only: one
 * row of 32-bit pixels. src and dst must have the same address modulo 8:
 * the Blitter reads phrases, and a 4-byte offset shifts the copy by one
 * longword. Returns at once; jag_blit_wait waits for it. */
void jag_blit_copy_longs(volatile void *dst, const void *src, int n)
{
    if (((uint32_t)dst ^ (uint32_t)src) & 7)
        jag_fatal("jag_blit_copy_longs: src and dst not phrase-aligned alike");
    const uint32_t flags = BLIT_PITCH1 | BLIT_PIXEL32 | BLIT_WID1024 | BLIT_XADDPIX;

    jag_blit_wait();
    A1_BASE = (uint32_t)dst;
    A1_FLAGS = flags;
    A1_PIXEL = 0;
    A1_STEP = 0;
    A1_FSTEP = 0;
    A1_FPIXEL = 0;
    A2_BASE = (uint32_t)src;
    A2_FLAGS = flags;
    A2_PIXEL = 0;
    A2_STEP = 0;
    B_COUNT = (1u << 16) | (uint32_t)n;
    B_CMD = BLIT_SRCEN | BLIT_LFU_S;
}

/* Clear 64 x 64 bytes (8-byte aligned), e.g. the visibility map. */
void jag_blit_clear_map(void *dst)
{
    jag_blit_wait();
    blit_fill_start_w(dst, 64, 64, 0, BLIT_WID64);
    jag_blit_wait();
}

static void blit_fill_start_w(void *dst, int w, int h, uint8_t color, uint32_t wid)
{
    const uint32_t flags = BLIT_PITCH1 | BLIT_PIXEL8 | wid | BLIT_XADDPHR;
    uint32_t c = color * 0x01010101u;

    A1_BASE = (uint32_t)dst;
    A1_FLAGS = flags;
    A1_PIXEL = 0;
    A1_STEP = (1u << 16) | ((uint32_t)(-w) & 0xffff);
    A1_FSTEP = 0;
    A1_FPIXEL = 0;
    (&B_PATD)[0] = c;
    (&B_PATD)[1] = c;
    B_COUNT = ((uint32_t)h << 16) | (uint32_t)w;
    B_CMD = BLIT_PATDSEL | BLIT_UPDA1;
}

void jag_blit_fill(void *dst, int w, int h, uint8_t color)
{
    jag_blit_wait();
    blit_fill_start(dst, w, h, color);
    jag_blit_wait();
}

/* Two fills, returning at once: the first starts now, the second when the
 * Blitter is next found idle (jag_blit_poll, jag_blit_wait). */
void jag_blit_fill2(void *dst1, int h1, uint8_t color1,
                    void *dst2, int h2, uint8_t color2, int w)
{
    jag_blit_wait();
    blit_next.dst = dst2;
    blit_next.w = w;
    blit_next.h = h2;
    blit_next.color = color2;
    blit_fill_start(dst1, w, h1, color1);
    blit_pending = h2 > 0;
}

/* ---- GPU ----------------------------------------------------------------- */

jag_mailbox_t jag_mailbox __attribute__((aligned(8)));

void jag_gpu_stop(void)
{
    G_CTRL = 0;
}

int jag_gpu_running(void)
{
    return G_CTRL & 1;
}

void jag_dsp_run(const void *code, const void *code_end)
{
    const uint32_t *src = (const uint32_t *)code;
    const uint32_t *end = (const uint32_t *)code_end;
    volatile uint32_t *dst = (volatile uint32_t *)DSP_RAM_BASE;

    D_CTRL = 0;
    if ((uint32_t)((const uint8_t *)code_end - (const uint8_t *)code) > DSP_RAM_SIZE - 256)
        jag_fatal("DSP program too large");
    while (src < end)
        *dst++ = *src++;            /* DSP RAM needs 32-bit writes */
    D_PC = DSP_RAM_BASE;
    D_CTRL = 1;                     /* DSPGO */
}

void jag_gpu_run(const void *code, const void *code_end)
{
    const uint32_t *src = (const uint32_t *)code;
    const uint32_t *end = (const uint32_t *)code_end;
    volatile uint32_t *dst = (volatile uint32_t *)GPU_RAM_BASE;

    jag_gpu_stop();
    if ((uint32_t)((const uint8_t *)code_end - (const uint8_t *)code) > GPU_RAM_SIZE - 4)
        jag_fatal("GPU program larger than 4 KB");
    while (src < end)
        *dst++ = *src++;            /* GPU RAM needs 32-bit writes */
    *(volatile uint32_t *)JAG_GPU_MAILBOX_PTR = (uint32_t)&jag_mailbox;
    G_PC = GPU_RAM_BASE;
    G_CTRL = 1;                     /* GPUGO */
}
