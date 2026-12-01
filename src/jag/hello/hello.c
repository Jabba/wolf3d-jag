/* Step 01 smoke test: show a solid background colour.
 * The 68000 sets blue, then starts a GPU program that changes it to red, so
 * a red screen means the whole C + rmac/GPU toolchain works.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "../jagregs.h"

extern const uint32_t hello_gpu[], hello_gpu_end[];

#define GPU_RAM ((volatile uint32_t *)0xF03000)

static void gpu_run(const uint32_t *code, const uint32_t *end)
{
    volatile uint32_t *dst = GPU_RAM;
    while (code < end)
        *dst++ = *code++;       /* GPU RAM needs 32-bit writes */
    G_PC = 0xF03000;
    G_CTRL = 1;                 /* GPUGO */
}

/* One STOP object (type 4); the OP needs a valid list to run each line.
 * Kept in DRAM (.data), not ROM. */
static uint32_t __attribute__((aligned(8))) object_list[2] = { 0, 4 };

int main(void)
{
    const uint16_t colour = RGB16(0, 0, 31);   /* blue */

    jag_set_olp(object_list);
    BG = colour;
    BORD1 = 0;                  /* black border */
    BORD2 = 0;
    VDE = 0xFFFF;               /* let the OP run to the end of the field */
    VMODE = VMODE_VIDEN | VMODE_RGB16 | VMODE_CSYNC | VMODE_BGEN |
            VMODE_PWIDTH(4);

    gpu_run(hello_gpu, hello_gpu_end);

    for (;;)
        ;
}
