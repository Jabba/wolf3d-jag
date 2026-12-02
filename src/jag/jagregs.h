/* Jaguar hardware register definitions (subset), from the Jaguar Technical
 * Reference Manual. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef JAGREGS_H
#define JAGREGS_H

#include <stdint.h>

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

/* Tom */
#define MEMCON1   REG16(0xF00000)
#define OLP       REG32(0xF00020)   /* object list pointer, words swapped */
#define VMODE     REG16(0xF00028)
#define BORD1     REG16(0xF0002A)   /* border colour: red, green */
#define BORD2     REG16(0xF0002C)   /* border colour: blue */
#define HDB1      REG16(0xF00038)
#define HDB2      REG16(0xF0003A)
#define HDE       REG16(0xF0003C)
#define VDB       REG16(0xF00046)
#define VDE       REG16(0xF00048)
#define VI        REG16(0xF0004E)
#define BG        REG16(0xF00058)   /* background colour */
#define INT1      REG16(0xF000E0)
#define INT2      REG16(0xF000E2)
#define G_PC      REG32(0xF02110)
#define G_CTRL    REG32(0xF02114)

#define VC        REG16(0xF00006)
#define CLUT      ((volatile uint16_t *)0xF00400)
#define G_FLAGS   REG32(0xF02100)
#define GPU_RAM_BASE 0xF03000
#define GPU_RAM_SIZE 4096

/* Blitter */
#define A1_BASE   REG32(0xF02200)
#define A1_FLAGS  REG32(0xF02204)
#define A1_PIXEL  REG32(0xF0220C)
#define A1_STEP   REG32(0xF02210)
#define A1_FSTEP  REG32(0xF02214)
#define A1_FPIXEL REG32(0xF02218)
#define A2_BASE   REG32(0xF02224)
#define A2_FLAGS  REG32(0xF02228)
#define A2_PIXEL  REG32(0xF02230)
#define A2_STEP   REG32(0xF02234)
#define B_CMD     REG32(0xF02238)   /* write: command; read bit 0: idle */
#define B_COUNT   REG32(0xF0223C)   /* outer << 16 | inner */
#define B_PATD    (*(volatile uint32_t *)0xF02268)  /* 64-bit pattern */

#define BLIT_SRCEN   0x00000001
#define BLIT_UPDA1   0x00000200
#define BLIT_UPDA2   0x00000400
#define BLIT_PATDSEL 0x00010000
#define BLIT_LFU_S   0x01800000
#define BLIT_PITCH1  0x00000000
#define BLIT_PIXEL8  0x00000018
#define BLIT_WID320  0x00004200
#define BLIT_WID64   0x00003000
#define BLIT_WID1024 0x00005000
#define BLIT_XADDPHR 0x00000000
#define BLIT_XADDPIX 0x00010000
#define BLIT_PIXEL32 0x00000028

/* INT1 bits: enables (low byte), clear pending (high byte) */
#define C_VIDENA  0x0001
#define C_GPUENA  0x0002
#define C_OPENA   0x0004
#define C_PITENA  0x0008
#define C_JERENA  0x0010
#define C_VIDCLR  0x0100
#define C_JERCLR  0x1000

/* Jerry */
#define D_FLAGS   REG32(0xF1A100)
#define D_PC      REG32(0xF1A110)
#define D_CTRL    REG32(0xF1A114)
#define DSP_RAM_BASE 0xF1B000
#define DSP_RAM_SIZE 8192
#define JOYBUTS   REG16(0xF14002)
#define JPIT1     REG16(0xF10000)   /* timer 1 prescaler */
#define JPIT2     REG16(0xF10002)   /* timer 1 divider */
#define J_INT     REG16(0xF10020)   /* Jerry -> Tom interrupts */
#define J_TIM1ENA 0x0004
#define J_TIM1CLR 0x0400

/* JOYBUTS bit 4: 1 = NTSC, 0 = PAL */
#define CONFIG_NTSC 0x0010

/* 68000 vector table in DRAM at address 0 (symbol from rom.ld) */
extern volatile uint32_t __vectors[256];
#define VECTOR(n) (__vectors[n])

/* VMODE bits */
#define VMODE_VIDEN   0x0001
#define VMODE_CRY16   0x0000
#define VMODE_RGB24   0x0002
#define VMODE_RGB16   0x0006
#define VMODE_CSYNC   0x0040
#define VMODE_BGEN    0x0080
#define VMODE_PWIDTH(n) (((n) - 1) << 9)

/* 16-bit RGB: RRRRR BBBBB GGGGGG */
#define RGB16(r5, g6, b5) ((uint16_t)(((r5) << 11) | ((b5) << 6) | (g6)))

/* The Object Processor reads OLP with its halves swapped. */
static inline void jag_set_olp(const void *list)
{
    uint32_t a = (uint32_t)list;
    OLP = (a << 16) | (a >> 16);
}

#endif
