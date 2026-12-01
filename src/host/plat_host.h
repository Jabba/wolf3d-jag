/* plat_host.h: things shared by the host backends (not used by game code).
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PLAT_HOST_H
#define PLAT_HOST_H

/* Set from the command line before plat_init(). */
extern int host_opt_scale;
extern int host_opt_fullscreen;
/* The save-data file when WOLF_NVRAM is not set (NULL: memory only). */
extern const char *host_nvram_default;

#endif
