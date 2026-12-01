/* pak.c: asset pack access (see pak.h, docs/PAKFORMAT.md).
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "wl_def.h"
#include "pak.h"

#define PAK_VERSION 1

const uint8_t *pak_data;
uint32_t pak_size_bytes;
static uint32_t pak_nsections;

static const uint8_t *graph;
static uint32_t graph_nchunks;
static const uint8_t *graph_data;

int pak_open(const uint8_t *data, uint32_t size)
{
    if (size < 24 || memcmp(data, "WPAK", 4) != 0)
        Quit("Not an asset pack (bad magic)");
    // byte-order flag first: a big-endian pack stores 00 00 00 01 here
    int pakbig = data[11] == 1;
    if (pakbig != WOLF_BIG_ENDIAN)
        Quit("Asset pack was made for the other byte order (use mkpak --endian %s)",
             WOLF_BIG_ENDIAN ? "big" : "little");
    if (pak_u32(data + 4) != PAK_VERSION)
        Quit("Asset pack has version %u, expected %u", pak_u32(data + 4), PAK_VERSION);
    if (pak_u32(data + 20) > size)
        Quit("Asset pack is truncated");

    pak_data = data;
    pak_size_bytes = size;
    pak_nsections = pak_u32(data + 12);

    graph = pak_section("GRAPH", NULL);
    if (!graph)
        Quit("Asset pack has no GRAPH section");
    graph_nchunks = pak_u32(graph);
    graph_data = graph + ((4 + 8 * graph_nchunks + 7) & ~7u);
    if (graph_nchunks != NUMCHUNKS)
        Quit("Asset pack has %u graphics chunks, this build expects %u "
             "(pack made for another game version?)", graph_nchunks, NUMCHUNKS);
    return 0;
}

const uint8_t *pak_section(const char *name, uint32_t *size)
{
    for (uint32_t i = 0; i < pak_nsections; i++)
    {
        const uint8_t *e = pak_data + 24 + 16 * i;
        if (strncmp((const char *) e, name, 8) == 0)
        {
            if (size)
                *size = pak_u32(e + 12);
            return pak_data + pak_u32(e + 8);
        }
    }
    return NULL;
}

const uint8_t *pak_grchunk(int chunk, uint32_t *size)
{
    if (chunk < 0 || (uint32_t) chunk >= graph_nchunks)
        return NULL;
    uint32_t off = pak_u32(graph + 4 + 8 * chunk);
    if (off == 0xffffffff)
        return NULL;
    if (size)
        *size = pak_u32(graph + 4 + 8 * chunk + 4);
    return graph_data + off;
}
