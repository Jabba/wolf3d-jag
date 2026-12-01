/* plat_files.c: data file access for the host backends (stdio).
 * Files are looked up in the current directory, by lower-case name.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <stdio.h>
#include "../plat.h"
#include "plat_host.h"

#define MAXFILES 16

static FILE *files[MAXFILES];

int host_opt_scale;
int host_opt_fullscreen;

int plat_fopen(const char *name)
{
    for (int i = 0; i < MAXFILES; i++)
    {
        if (!files[i])
        {
            files[i] = fopen(name, "rb");
            return files[i] ? i : -1;
        }
    }
    return -1;
}

int32_t plat_fread(int fh, void *buf, int32_t len)
{
    if (fh < 0 || fh >= MAXFILES || !files[fh])
        return -1;
    return (int32_t)fread(buf, 1, len, files[fh]);
}

int32_t plat_fseek(int fh, int32_t pos)
{
    if (fh < 0 || fh >= MAXFILES || !files[fh])
        return -1;
    return fseek(files[fh], pos, SEEK_SET) == 0 ? pos : -1;
}

int32_t plat_fsize(int fh)
{
    if (fh < 0 || fh >= MAXFILES || !files[fh])
        return -1;
    long cur = ftell(files[fh]);
    fseek(files[fh], 0, SEEK_END);
    long size = ftell(files[fh]);
    fseek(files[fh], cur, SEEK_SET);
    return (int32_t)size;
}

void plat_fclose(int fh)
{
    if (fh < 0 || fh >= MAXFILES || !files[fh])
        return;
    fclose(files[fh]);
    files[fh] = NULL;
}

/* ---- save data: 64 words in a file (big-endian, like the EEPROM) ---------- */

#include <stdlib.h>
#include <string.h>

const char *host_nvram_default;     /* set by a backend; NULL = memory only */
static uint16_t nvram[PLAT_NVRAM_WORDS];
static int      nvram_loaded;

static const char *nvram_path(void)
{
    const char *p = getenv("WOLF_NVRAM");
    return p && *p ? p : host_nvram_default;
}

int plat_nvram_read(uint16_t *words)
{
    if (!nvram_loaded)
    {
        const char *path = nvram_path();
        FILE *f = path ? fopen(path, "rb") : NULL;
        uint8_t b[PLAT_NVRAM_WORDS * 2];
        memset(b, 0xff, sizeof(b));         /* a blank EEPROM reads all ones */
        if (f)
        {
            if (fread(b, 1, sizeof(b), f) != sizeof(b))
                memset(b, 0xff, sizeof(b));
            fclose(f);
        }
        for (int i = 0; i < PLAT_NVRAM_WORDS; i++)
            nvram[i] = (uint16_t)(b[2 * i] << 8 | b[2 * i + 1]);
        nvram_loaded = 1;
    }
    memcpy(words, nvram, sizeof(nvram));
    return 1;
}

int plat_nvram_write(int index, uint16_t w)
{
    uint16_t dummy[PLAT_NVRAM_WORDS];
    if (index < 0 || index >= PLAT_NVRAM_WORDS)
        return 0;
    plat_nvram_read(dummy);
    nvram[index] = w;
    const char *path = nvram_path();
    if (!path)
        return 1;
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    for (int i = 0; i < PLAT_NVRAM_WORDS; i++)
    {
        fputc(nvram[i] >> 8, f);
        fputc(nvram[i] & 0xff, f);
    }
    return fclose(f) == 0;
}
