/* plat_walls.c: wall column drawing in C - Wolf4SDL's ScalePost, moved here
 * unchanged apart from taking its inputs from a column table. This is the
 * reference the Jaguar GPU version (src/jag/gpu_walls.s) must match.
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "../plat.h"

#define TEXTURESIZE 64

static void draw_column(const plat_wallcol_t *c, uint8_t *vbuf, int vbufPitch,
                        int viewheight)
{
    int ywcount, yoffs, yw, yd, yendoffs;
    uint8_t col;
    const uint8_t *postsource = c->src;
    int postx = c->x;

    ywcount = yd = c->h >> 3;
    if(yd <= 0) yd = 100;

    yoffs = (viewheight / 2 - ywcount) * vbufPitch;
    if(yoffs < 0) yoffs = 0;
    yoffs += postx;

    yendoffs = viewheight / 2 + ywcount - 1;
    yw=TEXTURESIZE-1;

    while(yendoffs >= viewheight)
    {
        ywcount -= TEXTURESIZE/2;
        while(ywcount <= 0)
        {
            ywcount += yd;
            yw--;
        }
        yendoffs--;
    }
    if(yw < 0) return;

    col = postsource[yw];
    yendoffs = yendoffs * vbufPitch + postx;
    while(yoffs <= yendoffs)
    {
        vbuf[yendoffs] = col;
        ywcount -= TEXTURESIZE/2;
        if(ywcount <= 0)
        {
            do
            {
                ywcount += yd;
                yw--;
            }
            while(ywcount <= 0);
            if(yw < 0) break;
            col = postsource[yw];
        }
        yendoffs -= vbufPitch;
    }
}

/* Sprite posts: the inner loops of Wolf4SDL's ScaleShape/SimpleScaleShape.
 * A post list is 3 little-endian words per post (endy*2, offset of the
 * pixels - starty, starty*2), terminated by a 0 word. */
static unsigned rdword(const uint8_t **p)
{
    unsigned v = (*p)[0] | (*p)[1] << 8;
    *p += 2;
    return v;
}

static void draw_sprite_columns(const plat_spritecol_t *cols, int n, uint8_t *vbuf,
                                int vbufPitch, int viewheight)
{
    for (int c = 0; c < n; c++)
    {
        const uint8_t *shape = cols[c].shape;
        const uint8_t *line = cols[c].cline;
        unsigned pixheight = cols[c].pixheight;
        int upperedge = cols[c].upperedge;
        int lpix = cols[c].x;
        unsigned endy, starty, j;
        short newstart;
        int ycnt, scrstarty, screndy;
        uint8_t *vmem, col;

        while((endy = rdword(&line)) != 0)
        {
            endy >>= 1;
            newstart = rdword(&line);
            starty = rdword(&line) >> 1;
            j=starty;
            ycnt=j*pixheight;
            screndy=(ycnt>>6)+upperedge;
            if(screndy<0) vmem=vbuf+lpix;
            else vmem=vbuf+screndy*vbufPitch+lpix;
            for(;j<endy;j++)
            {
                scrstarty=screndy;
                ycnt+=pixheight;
                screndy=(ycnt>>6)+upperedge;
                if(scrstarty!=screndy && screndy>0)
                {
                    col=shape[newstart+j];
                    if(scrstarty<0) scrstarty=0;
                    if(screndy>viewheight) screndy=viewheight,j=endy;

                    while(scrstarty<screndy)
                    {
                        *vmem=col;
                        vmem+=vbufPitch;
                        scrstarty++;
                    }
                }
            }
        }
    }
}

void plat_draw_sprites(const plat_spritecol_t *cols, int n, uint8_t *vbuf,
                       int vbufPitch, int viewheight)
{
    draw_sprite_columns(cols, n, vbuf, vbufPitch, viewheight);
}

/* The column loop of ScaleShape/SimpleScaleShape (reference for cmd 4 in
 * src/jag/gpu_walls.s). t_compshape: word leftpix, rightpix, dataofs[]
 * (native order), then the post lists. */
void plat_draw_shapes(const plat_shape_t *s, int n, const int32_t *wallheight,
                      int viewwidth, uint8_t *vbuf, int pitch, int viewheight)
{
    for (int k = 0; k < n; k++)
    {
        const uint8_t *shape = s[k].shape;
        const uint16_t *hdr = (const uint16_t *)(const void *)shape;
        unsigned pixheight = (unsigned)s[k].pixheight;
        int actx = s[k].actx;
        int leftpix = hdr[0], rightpix = hdr[1];
        const uint16_t *cmdptr = hdr + 2;
        int i, lpix, rpix, pixcnt;
        plat_spritecol_t c;

        c.shape = shape;
        c.pixheight = (int32_t)pixheight;
        c.upperedge = s[k].upperedge;
        for(i=leftpix,pixcnt=i*pixheight,rpix=(pixcnt>>6)+actx;i<=rightpix;i++,cmdptr++)
        {
            lpix=rpix;
            if(lpix>=viewwidth) break;
            pixcnt+=pixheight;
            rpix=(pixcnt>>6)+actx;
            if(lpix!=rpix && rpix>0)
            {
                if(lpix<0) lpix=0;
                if(rpix>viewwidth) rpix=viewwidth,i=rightpix+1;
                c.cline = shape + *cmdptr;
                while(lpix<rpix)
                {
                    if(wallheight[lpix]<=s[k].maxwall)
                    {
                        c.x = lpix;
                        draw_sprite_columns(&c, 1, vbuf, pitch, viewheight);
                    }
                    lpix++;
                }
            }
        }
    }
}

void plat_gpu_sync(void)
{
}

void plat_clear_map(uint8_t *map)
{
    for (int i = 0; i < 64 * 64; i++)
        map[i] = 0;
}

void plat_clear_view(uint8_t *dst, int pitch, int w, int h1, uint8_t c1,
                     int h2, uint8_t c2)
{
    plat_fill(dst, pitch, w, h1, c1);
    plat_fill(dst + h1 * pitch, pitch, w, h2, c2);
}

void plat_fill(uint8_t *dst, int pitch, int w, int h, uint8_t color)
{
    for (int y = 0; y < h; y++, dst += pitch)
        for (int x = 0; x < w; x++)
            dst[x] = color;
}

void plat_draw_walls(const plat_wallcol_t *cols, int n, uint8_t *vbuf,
                     int pitch, int viewheight)
{
    for (int i = 0; i < n; i++)
        draw_column(&cols[i], vbuf, pitch, viewheight);
}
