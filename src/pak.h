/* pak.h: access to the asset pack made by tools/mkpak (docs/PAKFORMAT.md).
 *
 * When a pack is loaded (pak_open), id_pm and id_ca take their data from it
 * instead of the original data files. On the Jaguar the pack is in ROM.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PAK_H
#define PAK_H

#include <stdint.h>

/* Validate a pack in memory; returns 0 on success, or quits with an error. */
int pak_open(const uint8_t *data, uint32_t size);

/* Non-NULL once a pack is open. */
extern const uint8_t *pak_data;

/* Start of a named section ("VSWAP", "GRAPH", "MAPS", "AUDIO"), or NULL. */
const uint8_t *pak_section(const char *name, uint32_t *size);

/* Native-order 32-bit value at a 4-byte aligned address in the pack. */
static inline uint32_t pak_u32(const uint8_t *p)
{
    return *(const uint32_t *)(const void *)p;
}

/* Is p inside the pack? (Such data is used in place and never freed.) */
extern uint32_t pak_size_bytes;
static inline int pak_owns(const void *p)
{
    return pak_data && (const uint8_t *)p >= pak_data
        && (const uint8_t *)p < pak_data + pak_size_bytes;
}

/* Graphics chunk `chunk` (NULL if the data has none). */
const uint8_t *pak_grchunk(int chunk, uint32_t *size);

#endif
