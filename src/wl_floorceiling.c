#include "version.h"

#ifdef USE_FLOORCEILINGTEX

#include "wl_def.h"
#include "plat.h"

// Textured Floor and Ceiling by DarkOne
// With multi-textured floors and ceilings stored in lower and upper bytes of
// according tile in third mapplane, respectively.
// wolf3d-jag: the drawing loop moved unchanged to plat_draw_floor (C
// reference src/host/plat_floor.c, GPU on the Jaguar); shading not ported.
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
    plat_draw_floor(&f);
}

#endif
