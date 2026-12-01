/* Step 05 ROM layout test: is a valid big-endian asset pack in ROM?
 * Green background = yes, red = no (bad magic, version or byte order).
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "../jagregs.h"

extern const uint8_t __pak_start[], __pak_end[];

static uint32_t __attribute__((aligned(8))) object_list[2] = { 0, 4 };

static int pak_ok(void)
{
    const uint8_t *p = __pak_start;
    const uint32_t *w = (const uint32_t *)(const void *)p;
    if (((uint32_t)p & 7) != 0)
        return 0;
    if (p[0] != 'W' || p[1] != 'P' || p[2] != 'A' || p[3] != 'K')
        return 0;
    /* version 1, big-endian flag, total size fits in ROM */
    return w[1] == 1 && w[2] == 1 && w[5] <= (uint32_t)(__pak_end - __pak_start);
}

int main(void)
{
    jag_set_olp(object_list);
    BG = pak_ok() ? RGB16(0, 63, 0) : RGB16(31, 0, 0);
    BORD1 = 0;
    BORD2 = 0;
    VDE = 0xFFFF;
    VMODE = VMODE_VIDEN | VMODE_RGB16 | VMODE_CSYNC | VMODE_BGEN |
            VMODE_PWIDTH(4);
    for (;;)
        ;
}
