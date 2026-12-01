#include "version.h"

#ifdef USE_FLOORCEILINGTEX

#include "wl_def.h"
#include "plat.h"

// Textured Floor and Ceiling by DarkOne
// With multi-textured floors and ceilings stored in lower and upper bytes of
// according tile in third mapplane, respectively.
// wolf3d-jag: the drawing loop moved unchanged to plat_draw_floor (C
// reference src/host/plat_floor.c, GPU on the Jaguar); shading not ported.
// It is called between the raycast and the walls (wl_draw.c).
// The plane value if it is the same for every tile of the level, else 0
// (checked once per level; the plane does not change during play).
static int32_t FloorUniform(void)
{
    static const word *plane;
    static int lastmap = -1, lastep = -1;
    static int32_t uniform;
    int i;
    if (plane != mapsegs[2] || lastmap != gamestate.mapon
        || lastep != gamestate.episode)
    {
        plane = mapsegs[2];
        lastmap = gamestate.mapon;
        lastep = gamestate.episode;
        uniform = plane[0];
        for (i = 1; i < MAPSIZE * MAPSIZE; i++)
            if (plane[i] != uniform)
            {
                uniform = 0;
                break;
            }
    }
    return uniform;
}

// Does the floor cover every pixel the walls leave (one floor and one
// ceiling texture everywhere)? Then the view need not be cleared first.
boolean FloorCoversView(void)
{
    int32_t u = FloorUniform();
    return (u >> 8) != 0 && (u & 0xff) != 0;
}

void DrawFloorAndCeiling(byte *vbuf, unsigned vbufPitch, int min_wallheight)
{
    static const uint8_t *textures[256] __attribute__((aligned(4)));
    static plat_floor_t f __attribute__((aligned(4)));
    int i;

    // wall pages are copied to RAM per level: refresh the table when they move
    if (textures[0] != PM_GetTexture(0))
        for (i = 0; i < 256; i++)
            textures[i] = PM_GetTexture(i < PMSpriteStart ? i : 0);

    f.vbuf = vbuf;
    f.pitch = vbufPitch;
    f.viewwidth = viewwidth;
    f.viewheight = viewheight;
    f.min_wallheight = min_wallheight;
    f.wallheight = (const int32_t *) wallheight;
    f.viewx = viewx;
    f.viewy = viewy;
    f.viewsin = viewsin;
    f.viewcos = viewcos;
    f.heightnumerator = heightnumerator;
    f.plane = mapsegs[2];
    f.textures = textures;
    f.uniform = FloorUniform();
    plat_draw_floor(&f);
}

#endif
