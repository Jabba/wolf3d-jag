/* Step 06 bootstrap test ROM: shows the 70 Hz tic counter, the VBL counter
 * and their ratio, checks newlib (malloc, sprintf) and a GPU round trip
 * through the mailbox. Built with -DCRASHTEST it triggers an address error
 * after 3 seconds to show the crash screen.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <stdlib.h>
#include <string.h>
#include "../jag.h"

extern const uint32_t boot_gpu[], boot_gpu_end[];
extern size_t jag_heap_free(void);

int main(void)
{
    jag_init();
    jag_con_clear(0);
    jag_con_color(15, 0);
    jag_con_printf("WOLF3D-JAG BOOT TEST (STEP 06)\n");
    jag_con_printf("REGION: %s\n", jag_is_pal() ? "PAL" : "NTSC");

    void *p = malloc(100000);
    jag_con_printf("MALLOC 100000: %s, HEAP FREE %lu\n",
                   p ? "OK" : "FAILED", (unsigned long)jag_heap_free());
    free(p);

    jag_gpu_run(boot_gpu, boot_gpu_end);

    uint32_t gpu_ok = 0, gpu_fail = 0, n = 0;
    uint32_t t0 = jag_timecount, v0 = jag_vblcount;

    for (;;)
    {
        /* GPU round trip: send n, expect n + 1 back */
        jag_mailbox.arg[0] = n;
        jag_mailbox.result = 0;
        jag_mailbox.cmd = 1;
        uint32_t wait = jag_timecount;
        while (jag_mailbox.cmd && jag_timecount - wait < 10)
            ;
        if (!jag_mailbox.cmd && jag_mailbox.result == n + 1)
            gpu_ok++;
        else
            gpu_fail++;
        n++;

        jag_wait_vbl();
        uint32_t t = jag_timecount - t0, v = jag_vblcount - v0;
        jag_con_goto(0, 4);
        jag_con_printf("TIMECOUNT %8lu\nVBLCOUNT  %8lu\n",
                       (unsigned long)t, (unsigned long)v);
        jag_con_printf("SECONDS   %8lu (BY TIC)\n", (unsigned long)(t / 70));
        if (v)
            jag_con_printf("TICS/VBL  %3lu.%03lu (NTSC 1.167 PAL 1.400)\n",
                           (unsigned long)(t / v), (unsigned long)((t * 1000 / v) % 1000));
        jag_con_printf("GPU ROUND TRIPS OK %lu FAIL %lu\n",
                       (unsigned long)gpu_ok, (unsigned long)gpu_fail);
        static uint32_t pad_seen;
        pad_seen |= jag_pad;
        jag_con_printf("PAD %08lX  EVER %08lX\n", (unsigned long)jag_pad,
                       (unsigned long)pad_seen);

#ifdef CRASHTEST
        if (t > 3 * 70)
        {
            jag_con_printf("TRIGGERING ADDRESS ERROR...\n");
            volatile uint16_t *odd = (volatile uint16_t *)(jag_framebuffer() + 1);
            *odd = 0x1234;
        }
#endif
    }
}
