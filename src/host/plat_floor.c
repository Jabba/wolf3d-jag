/* plat_floor.c: textured floor and ceiling in C - Wolf4SDL's
 * DrawFloorAndCeiling ("Textured Floor and Ceiling by DarkOne",
 * wl_floorceiling.c), moved here unchanged apart from taking its inputs from
 * a plat_floor_t (without the optional shading). This is the reference the
 * Jaguar GPU version (src/jag/gpu_floor.s) must match.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "../plat.h"

#define TILESHIFT      16
#define TEXTURESHIFT   6
#define TEXTURESIZE    64
#define MAPSIZE        64

/* as wl_def.h's FixedMul (rounded 16.16 multiply) */
static int32_t fixed_mul(int32_t a, int32_t b)
{
    return (int32_t) (((int64_t) a * b + 0x8000) >> 16);
}

void plat_draw_floor_c(const plat_floor_t *f)
{
    int32_t dist;                       /* distance to row projection */
    int32_t tex_step;                   /* global step per one screen pixel */
    int32_t gu, gv, du, dv;             /* global texture coordinates */
    int u, v;                           /* local texture coordinates */
    const uint8_t *toptex = 0, *bottex = 0;
    unsigned lasttoptex = 0xffffffff, lastbottex = 0xffffffff;
    uint8_t *vbuf = f->vbuf;
    int vbufPitch = f->pitch, viewwidth = f->viewwidth;

    int halfheight = f->viewheight >> 1;
    int y0 = f->min_wallheight >> 3;    /* starting y value */
    if(y0 > halfheight)
        return;                         /* view obscured by walls */
    if(!y0) y0 = 1;                     /* don't let division by zero */
    unsigned bot_offset0 = vbufPitch * (halfheight + y0);
    unsigned top_offset0 = vbufPitch * (halfheight - y0 - 1);

    /* draw horizontal lines */
    unsigned bot_offset = bot_offset0, top_offset = top_offset0;
    for(int y = y0; y < halfheight; y++, bot_offset += vbufPitch, top_offset -= vbufPitch)
    {
        dist = (f->heightnumerator / (y + 1)) << 5;
        gu =  f->viewx + fixed_mul(dist, f->viewcos);
        gv = -f->viewy + fixed_mul(dist, f->viewsin);
        tex_step = (dist << 8) / viewwidth / 175;
        du =  fixed_mul(tex_step, f->viewsin);
        dv = -fixed_mul(tex_step, f->viewcos);
        gu -= (viewwidth >> 1) * du;
        gv -= (viewwidth >> 1) * dv;    /* starting point (leftmost) */
        unsigned bot_add = bot_offset, top_add = top_offset;
        for(int x = 0; x < viewwidth; x++, bot_add++, top_add++)
        {
            if(f->wallheight[x] >> 3 <= y)
            {
                int curx = (gu >> TILESHIFT) & (MAPSIZE - 1);
                int cury = (-(gv >> TILESHIFT) - 1) & (MAPSIZE - 1);
                unsigned curtex = f->plane[cury * MAPSIZE + curx];
                if(curtex)
                {
                    unsigned curtoptex = curtex >> 8;
                    if (curtoptex != lasttoptex)
                    {
                        lasttoptex = curtoptex;
                        toptex = f->textures[curtoptex];
                    }
                    unsigned curbottex = curtex & 0xff;
                    if (curbottex != lastbottex)
                    {
                        lastbottex = curbottex;
                        bottex = f->textures[curbottex];
                    }
                    u = (gu >> (TILESHIFT - TEXTURESHIFT)) & (TEXTURESIZE - 1);
                    v = (gv >> (TILESHIFT - TEXTURESHIFT)) & (TEXTURESIZE - 1);
                    unsigned texoffs = (u << TEXTURESHIFT) + (TEXTURESIZE - 1) - v;
                    if(curtoptex)
                        vbuf[top_add] = toptex[texoffs];
                    if(curbottex)
                        vbuf[bot_add] = bottex[texoffs];
                }
            }
            gu += du;
            gv += dv;
        }
    }
}

#ifndef JAGUAR
void plat_draw_floor(const plat_floor_t *f)
{
    plat_draw_floor_c(f);
}
#endif
