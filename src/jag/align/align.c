/* Display alignment test: a 1-pixel white frame around the 320x200 image,
 * tick marks every 10 pixels (long ones every 50) and column numbers along
 * the top and bottom. Tells how much of the image an emulator/TV shows.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "../jag.h"
#include "../jagregs.h"

static void draw(uint8_t *fb)
{
    memset(fb, 1, JAG_SCREENW * JAG_SCREENH);
    for (int x = 0; x < JAG_SCREENW; x++)
        fb[x] = fb[(JAG_SCREENH - 1) * JAG_SCREENW + x] = 15;
    for (int y = 0; y < JAG_SCREENH; y++)
        fb[y * JAG_SCREENW] = fb[y * JAG_SCREENW + JAG_SCREENW - 1] = 15;
    for (int x = 0; x < JAG_SCREENW; x += 10)
    {
        int len = x % 50 ? 6 : 14;
        for (int y = 1; y < len; y++)
        {
            fb[y * JAG_SCREENW + x] = 14;
            fb[(JAG_SCREENH - 1 - y) * JAG_SCREENW + x] = 14;
        }
    }
}

int main(void)
{
    jag_init();
    jag_con_clear(1);
    draw(jag_framebuffer());
    jag_con_color(15, 1);
    for (int c = 0; c <= 6; c++)
    {
        int x = c * 50;
        jag_con_goto(x / 8 + (c ? 0 : 1), 2);
        jag_con_printf("%d", x);
        jag_con_goto(x / 8 + (c ? 0 : 1), 22);
        jag_con_printf("%d", x);
    }
    jag_con_goto(8, 11);
    jag_con_printf("ALIGNMENT TEST %s", jag_is_pal() ? "PAL" : "NTSC");
    jag_con_goto(4, 13);
    jag_con_printf("WHITE FRAME = EDGE OF THE IMAGE");
    for (;;)
        ;
}
