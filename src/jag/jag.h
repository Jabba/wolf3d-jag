/* jag.h: Jaguar system layer (startup, interrupts, timer, video, console,
 * crash screen, GPU loader). Used by the Jaguar platform backend.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef JAG_H
#define JAG_H

#include <stdint.h>

/* ---- system ------------------------------------------------------------ */

/* Video, interrupts, 70 Hz timer. Call once at the start of main(). */
void     jag_init(void);
int      jag_is_pal(void);

extern volatile uint32_t jag_vblcount;     /* video frames since jag_init */
extern volatile uint32_t jag_timecount;    /* 70 Hz tics since jag_init */

/* Microsecond clock for profiling (~32 us resolution). */
uint32_t jag_prof_us(void);

/* Wait until the next vertical blank. */
void     jag_wait_vbl(void);

/* ---- joypad (port 1), sampled every VBL --------------------------------- */

enum
{
    JAG_PAD_UP, JAG_PAD_DOWN, JAG_PAD_LEFT, JAG_PAD_RIGHT,
    JAG_PAD_A, JAG_PAD_B, JAG_PAD_C, JAG_PAD_OPTION, JAG_PAD_PAUSE,
    JAG_PAD_0, JAG_PAD_1, JAG_PAD_2, JAG_PAD_3, JAG_PAD_4, JAG_PAD_5,
    JAG_PAD_6, JAG_PAD_7, JAG_PAD_8, JAG_PAD_9, JAG_PAD_STAR, JAG_PAD_HASH,
    JAG_PAD_NUMBUTTONS
};

extern volatile uint32_t jag_pad;   /* bit n set = button n held */
void     jag_pad_poll(void);        /* called from the VBL interrupt */

/* ---- video ------------------------------------------------------------- */

#define JAG_SCREENW 320
#define JAG_SCREENH 200

/* Double-buffered 320x200 8bpp display with a 256-entry CLUT (RGB16).
 * jag_framebuffer: the buffer being shown (the console draws there).
 * jag_backbuffer:  the buffer to draw the next frame into (waits until a
 *                  pending flip has happened).
 * jag_flip:        show the back buffer from the next VBL on.
 * jag_queue_clut:  load all 256 CLUT entries at the next VBL.
 * jag_set_clut:    write one CLUT entry now. */
uint8_t *jag_framebuffer(void);
uint8_t *jag_backbuffer(void);
void     jag_flip(void);
void     jag_gpu_wait(volatile uint32_t *busy);
void     jag_gpu_post(uint32_t cmd, const uint32_t *arg, uint32_t result);
void     jag_gpu_idle_wait(void);
void     jag_wait_flip(void);
void     jag_flip_view(const uint8_t *screen, int x, int y, int w, int h);
const uint8_t *jag_shown_view(int *x, int *y, int *w, int *h);
void     jag_video_full(void);
void     jag_blit_copy_rect(void *dst, const void *src, int w, int h);
void     jag_queue_clut(const uint16_t *rgb16);
void     jag_set_clut(int index, uint16_t rgb16);

/* Blitter: copy a 320x200 8bpp image (8-byte aligned buffers). */
void     jag_blit_copy_screen(void *dst, const void *src);
void     jag_blit_wait(void);
/* Blitter: fill w x h (dst 8-byte aligned, w multiple of 8, pitch 320). */
void     jag_blit_fill(void *dst, int w, int h, uint8_t color);
void     jag_blit_fill2(void *dst1, int h1, uint8_t color1,
                        void *dst2, int h2, uint8_t color2, int w);
int      jag_blit_poll(void);
void     jag_blit_clear_map(void *dst);
void     jag_blit_copy_longs(volatile void *dst, const void *src, int n);

/* ---- debug console (text drawn into the framebuffer) ------------------- */

void     jag_con_clear(uint8_t bg);
void     jag_con_goto(int col, int row);   /* 40 x 25 cells of 8x8 */
void     jag_con_color(uint8_t fg, uint8_t bg);
void     jag_con_puts(const char *s);
void     jag_con_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* ---- crash screen ------------------------------------------------------ */

/* Never returns: keeps the display refreshed with interrupts masked. */
void     jag_video_poll_forever(void) __attribute__((noreturn));

/* Show a message and halt (used for Quit() errors and fatal problems). */
void     jag_fatal(const char *msg) __attribute__((noreturn));

/* ---- GPU --------------------------------------------------------------- */

/* Copy a code blob (assembled with .org $F03000) into GPU RAM and start it. */
void     jag_gpu_run(const void *code, const void *code_end);
void     jag_gpu_stop(void);
int      jag_gpu_running(void);

/* Copy a code blob (assembled with .org $F1B000) into DSP RAM and start it. */
void     jag_dsp_run(const void *code, const void *code_end);

/* 68000 <-> GPU mailbox: a DRAM struct; jag_gpu_run() stores its address in
 * the last longword of GPU RAM (JAG_GPU_MAILBOX_PTR) before starting the GPU.
 * GPU programs must not use that longword. */
#define JAG_GPU_MAILBOX_PTR 0xF03FFC
typedef struct
{
    volatile uint32_t cmd;      /* written by the 68000, cleared by the GPU */
    volatile uint32_t arg[6];
    volatile uint32_t result;   /* written by the GPU */
} jag_mailbox_t;

extern jag_mailbox_t jag_mailbox;

#endif
