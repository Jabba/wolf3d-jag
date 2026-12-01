/* endian.h: little-endian data access for the original (x86) data files.
 *
 * Rule for the port: data the code reads as native word/longword values is
 * converted to native byte order when it is loaded (LE16/LE32 below; the
 * Jaguar asset packer in step 05 does the same conversion offline). Data the
 * code reads byte by byte (READWORD/READLONGWORD in wl_def.h, e.g. sprite
 * posts) stays little-endian.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef WOLF_ENDIAN_H
#define WOLF_ENDIAN_H

#include <stdint.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define WOLF_BIG_ENDIAN 1
#else
#define WOLF_BIG_ENDIAN 0
#endif

static inline uint16_t SWAP16(uint16_t v)
{
    return (uint16_t)((v >> 8) | (v << 8));
}

static inline uint32_t SWAP32(uint32_t v)
{
    return (v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24);
}

/* Convert a little-endian value (as read from a file) to native order. */
#if WOLF_BIG_ENDIAN
#define LE16(v) SWAP16((uint16_t)(v))
#define LE32(v) SWAP32((uint32_t)(v))
#else
#define LE16(v) ((uint16_t)(v))
#define LE32(v) ((uint32_t)(v))
#endif

/* Convert arrays in place (no-ops on little-endian hosts). */
static inline void LE16_array(void *p, uint32_t count)
{
#if WOLF_BIG_ENDIAN
    uint16_t *w = (uint16_t *)p;
    while (count--) { *w = SWAP16(*w); w++; }
#else
    (void)p; (void)count;
#endif
}

static inline void LE32_array(void *p, uint32_t count)
{
#if WOLF_BIG_ENDIAN
    uint32_t *l = (uint32_t *)p;
    while (count--) { *l = SWAP32(*l); l++; }
#else
    (void)p; (void)count;
#endif
}

/* Data read as native words/longwords must be even-aligned: the 68000
 * faults on odd word/long addresses (QEMU m68k does not). Checked in debug
 * builds where the port relies on it (page/chunk starts). */
#define ASSERT_ALIGNED(p, n) assert((((uintptr_t)(p)) & ((n) - 1)) == 0 && "misaligned data")

/* Read little-endian values from a byte buffer (any alignment). */
static inline uint16_t GET_LE16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static inline uint32_t GET_LE32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16
         | (uint32_t)p[3] << 24;
}

#endif
