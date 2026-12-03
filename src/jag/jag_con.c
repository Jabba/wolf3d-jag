/* jag_con.c: debug console (8x8 text drawn into the framebuffer) and the
 * crash screen for 68000 exceptions.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "jag.h"
#include "jagregs.h"

extern const uint8_t jag_font[64][8];

#define COLS (JAG_SCREENW / 8)
#define ROWS (JAG_SCREENH / 8)

static int con_col, con_row;
static uint8_t con_fg = 15, con_bg = 0;

/* console colours in CLUT entries 0..15 (set by jag_con_clear) */
static const uint16_t con_palette[16] = {
    RGB16(0, 0, 0),    RGB16(0, 0, 20),   RGB16(0, 40, 0),   RGB16(0, 40, 20),
    RGB16(20, 0, 0),   RGB16(20, 0, 20),  RGB16(20, 20, 0),  RGB16(20, 40, 20),
    RGB16(10, 20, 10), RGB16(10, 20, 31), RGB16(10, 63, 10), RGB16(10, 63, 31),
    RGB16(31, 20, 10), RGB16(31, 20, 31), RGB16(31, 63, 10), RGB16(31, 63, 31),
};

void jag_con_clear(uint8_t bg)
{
    for (int i = 0; i < 16; i++)
        jag_set_clut(i, con_palette[i]);
    jag_video_full();
    memset(jag_framebuffer(), bg, JAG_SCREENW * JAG_SCREENH);
    con_col = con_row = 0;
}

void jag_con_goto(int col, int row)
{
    con_col = col;
    con_row = row;
}

void jag_con_color(uint8_t fg, uint8_t bg)
{
    con_fg = fg;
    con_bg = bg;
}

static void putc_at(int col, int row, char c)
{
    if (c >= 'a' && c <= 'z')
        c -= 32;
    if (c < 32 || c > 95)
        c = '?';
    const uint8_t *g = jag_font[c - 32];
    uint8_t *p = jag_framebuffer() + row * 8 * JAG_SCREENW + col * 8;
    for (int y = 0; y < 8; y++, p += JAG_SCREENW)
        for (int x = 0; x < 8; x++)
            p[x] = (g[y] & (0x80 >> x)) ? con_fg : con_bg;
}

void jag_con_puts(const char *s)
{
    for (; *s; s++)
    {
        if (*s == '\n' || con_col >= COLS)
        {
            con_col = 0;
            if (++con_row >= ROWS)
            {
                /* scroll up one text row */
                uint8_t *fb = jag_framebuffer();
                memmove(fb, fb + 8 * JAG_SCREENW, (ROWS - 1) * 8 * JAG_SCREENW);
                memset(fb + (ROWS - 1) * 8 * JAG_SCREENW, con_bg, 8 * JAG_SCREENW);
                con_row = ROWS - 1;
            }
            if (*s == '\n')
                continue;
        }
        putc_at(con_col++, con_row, *s);
    }
}

void jag_con_printf(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    jag_con_puts(buf);
}

/* ---- crash screen -------------------------------------------------------- */

extern uint32_t jag_crash_regs[16];      /* d0-d7, a0-a7 (vectors.S) */
extern uint16_t jag_crash_vector;

static const char *exception_name(int v)
{
    switch (v)
    {
        case 2:  return "BUS ERROR";
        case 3:  return "ADDRESS ERROR";
        case 4:  return "ILLEGAL INSTRUCTION";
        case 5:  return "DIVIDE BY ZERO";
        case 6:  return "CHK";
        case 7:  return "TRAPV";
        case 8:  return "PRIVILEGE VIOLATION";
        case 9:  return "TRACE";
        case 10: return "LINE A";
        case 11: return "LINE F";
        case 24: return "SPURIOUS INTERRUPT";
        default: return "UNEXPECTED EXCEPTION";
    }
}

static void crash_screen_start(const char *title)
{
    jag_gpu_stop();
    jag_con_clear(1);                       /* dark blue */
    jag_con_color(15, 1);
    jag_con_printf("*** %s ***\n\n", title);
}

static int plausible_pc(uint32_t pc)
{
    return !(pc & 1) && (pc < 0x200000 || (pc >= 0x800000 && pc < 0xE00000));
}

/* Called from vectors.S with interrupts masked; never returns. */
void jag_crash(const uint16_t *frame) __attribute__((noreturn));
void jag_crash(const uint16_t *frame)
{
    int v = jag_crash_vector;
    uint16_t sr;
    uint32_t pc;

    crash_screen_start(exception_name(v));
    /* A 68000 bus/address error pushes a 7-word frame; Virtual Jaguar pushes
     * the short 3-word one. A real long frame has a supervisor-mode SR and a
     * valid PC in the right place. */
    int longframe = (v == 2 || v == 3) && (frame[4] & 0x2000)
                    && plausible_pc(((uint32_t)frame[5] << 16) | frame[6]);
    if (longframe)
    {
        /* group 0 frame: status word, access address, IR, SR, PC */
        uint32_t addr = ((uint32_t)frame[1] << 16) | frame[2];
        sr = frame[4];
        pc = ((uint32_t)frame[5] << 16) | frame[6];
        jag_con_printf("ACCESS %08lX %s  IR %04X\n",
                       (unsigned long)addr, (frame[0] & 0x10) ? "READ" : "WRITE",
                       frame[3]);
    }
    else
    {
        sr = frame[0];
        pc = ((uint32_t)frame[1] << 16) | frame[2];
    }
    jag_con_printf("PC %08lX  SR %04X  VECTOR %d\n\n", (unsigned long)pc, sr, v);
    for (int i = 0; i < 8; i++)
        jag_con_printf("D%d %08lX   A%d %08lX\n", i, (unsigned long)jag_crash_regs[i],
                       i, (unsigned long)jag_crash_regs[8 + i]);
    jag_con_printf("\nTIMECOUNT %lu  VBL %lu\n",
                   (unsigned long)jag_timecount, (unsigned long)jag_vblcount);

    jag_video_poll_forever();
}

void jag_fatal(const char *msg)
{
    __asm__ volatile ("move.w #0x2700,%%sr" ::: "cc");
    crash_screen_start("FATAL ERROR");
    jag_con_puts(msg);
    jag_video_poll_forever();
}
