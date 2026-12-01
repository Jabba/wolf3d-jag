/* jag_eeprom.c: the cartridge's serial EEPROM (93C46 type: 64 x 16-bit words)
 * - plat_nvram_read / plat_nvram_write for the Jaguar.
 *
 * Wiring (Atari's cartridge EEPROM notes; see docs/JAGUAR.md):
 *   any access to GPIO_0 ($F14800) clocks the chip, a write's bit 0 is DI;
 *   any access to GPIO_1 ($F15000) ends a command (pulses CS low);
 *   DO is bit 0 of JOYSTICK ($F14000).
 * Commands (9 bits, start bit first): READ 1 10 aaaaaa, EWEN 1 00 11xxxx,
 * WRITE 1 01 aaaaaa + 16 data bits, EWDS 1 00 00xxxx. After a write the chip
 * holds DO low while it programs (up to ~10 ms) and raises it when done.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <stdint.h>
#include "../plat.h"

#define GPIO0    (*(volatile uint16_t *)0xF14800)
#define GPIO1    (*(volatile uint16_t *)0xF15000)
#define JOYDO    (*(volatile uint16_t *)0xF14000)

#define EE_READ  0x180
#define EE_EWEN  0x130
#define EE_WRITE 0x140
#define EE_EWDS  0x100

static uint16_t irq_off(void)
{
    uint16_t sr;
    __asm__ volatile ("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) :: "cc");
    return sr;
}

static void irq_restore(uint16_t sr)
{
    __asm__ volatile ("move.w %0,%%sr" :: "d"(sr) : "cc");
}

static void ee_end(void)
{
    (void)GPIO1;
}

static void ee_bits(uint16_t v, int n)
{
    while (n--)
        GPIO0 = (v >> n) & 1;
}

static uint16_t ee_read(int addr)
{
    uint16_t v = 0;
    ee_end();
    ee_bits(EE_READ | (addr & 63), 9);
    for (int i = 0; i < 16; i++)
    {
        (void)GPIO0;                        /* clock: the next bit on DO */
        v = (uint16_t)(v << 1 | (JOYDO & 1));
    }
    ee_end();
    return v;
}

int plat_nvram_read(uint16_t *words)
{
    uint16_t sr = irq_off();
    for (int i = 0; i < PLAT_NVRAM_WORDS; i++)
        words[i] = ee_read(i);
    irq_restore(sr);
    return 1;
}

int plat_nvram_write(int index, uint16_t w)
{
    if (index < 0 || index >= PLAT_NVRAM_WORDS)
        return 0;
    uint16_t sr = irq_off();
    ee_end();
    ee_bits(EE_EWEN, 9);
    ee_end();
    ee_bits(EE_WRITE | index, 9);
    ee_bits(w, 16);
    ee_end();                               /* starts programming */
    irq_restore(sr);

    /* busy: DO low until the word is written (datasheets: <= 10 ms) */
    uint32_t t0 = plat_time_ms();
    while (!(JOYDO & 1))
        if (plat_time_ms() - t0 > 30)
            break;

    sr = irq_off();
    ee_end();
    ee_bits(EE_EWDS, 9);
    ee_end();
    uint16_t back = ee_read(index);
    irq_restore(sr);
    return back == w;
}
