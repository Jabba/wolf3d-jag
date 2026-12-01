/* jag_input.c: joypad (port 1). Read once per VBL from the interrupt.
 * The pad is a 4-row matrix: write a row select to JOYSTICK ($F14000, low
 * nibble E/D/B/7 for port 1), read JOYSTICK bits 8-11 and JOYBUTS bits 0-1,
 * all active low.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "jag.h"
#include "jagregs.h"

#define JOYSTICK REG16(0xF14000)

volatile uint32_t jag_pad;

static const uint16_t rowsel[4] = { 0x0E, 0x0D, 0x0B, 0x07 };

/* bit numbers in jag_pad for JOYSTICK bits 8..11 of each row */
static const uint8_t rowbits[4][4] = {
    { JAG_PAD_UP, JAG_PAD_DOWN, JAG_PAD_LEFT, JAG_PAD_RIGHT },
    { JAG_PAD_STAR, JAG_PAD_7, JAG_PAD_4, JAG_PAD_1 },
    { JAG_PAD_0, JAG_PAD_8, JAG_PAD_5, JAG_PAD_2 },
    { JAG_PAD_HASH, JAG_PAD_9, JAG_PAD_6, JAG_PAD_3 },
};
static const uint8_t firebit[4] = { JAG_PAD_A, JAG_PAD_B, JAG_PAD_C, JAG_PAD_OPTION };

void jag_pad_poll(void)
{
    uint32_t pad = 0;
    for (int r = 0; r < 4; r++)
    {
        JOYSTICK = 0x8100 | 0xF0 | rowsel[r];   /* audio enabled, port 2 idle */
        uint16_t j = JOYSTICK;
        uint16_t b = JOYBUTS;
        for (int i = 0; i < 4; i++)
            if (!(j & (0x100 << i)))
                pad |= 1u << rowbits[r][i];
        if (!(b & 2))
            pad |= 1u << firebit[r];
        if (r == 0 && !(b & 1))
            pad |= 1u << JAG_PAD_PAUSE;
    }
    jag_pad = pad;
}
