/* plat_raycast.c: the raycast of the 3D view in C - Wolf4SDL's AsmRefresh,
 * HitVertWall/HitHorizWall/HitVertDoor/HitHorizDoor, CalcHeight and the
 * column recording of ScalePost, taken out of wl_draw.c so that it works
 * only on its inputs (plat_raycast_t). The pushwall cases are left out: the
 * game uses its own copy of AsmRefresh while a pushwall moves. This is the
 * reference the Jaguar GPU version must match exactly (it feeds spotvis,
 * which the game logic reads).
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include "../plat.h"

#define TILESHIFT       16
#define TILEGLOBAL      (1L << TILESHIFT)
#define MAPSHIFT        6
#define MAPSIZE         64
#define MAPAREA         (MAPSIZE * MAPSIZE)
#define FINEANGLES      3600
#define MINDIST         0x5800L
#define TEXTURESIZE     64
#define TEXTUREFROMFIXEDSHIFT 4
#define TEXTUREMASK     (TEXTURESIZE * (TEXTURESIZE - 1))

/* same as FixedMul in wl_def.h: ((int64_t)a * b + 0x8000) >> 16 */
static inline int32_t fmul(int32_t a, int32_t b)
{
    uint32_t ua = (uint32_t) a, ub = (uint32_t) b;
    uint16_t ah = (uint16_t) (ua >> 16), al = (uint16_t) ua;
    uint16_t bh = (uint16_t) (ub >> 16), bl = (uint16_t) ub;
    uint32_t lo = (uint32_t) al * bl;
    uint32_t t = lo + 0x8000;
    uint32_t res = (((uint32_t) ah * bh) << 16) + (uint32_t) ah * bl
                 + (uint32_t) al * bh + (t >> 16) + ((uint32_t) (t < lo) << 16);
    if (a < 0)
        res -= ub << 16;
    if (b < 0)
        res -= ua << 16;
    return (int32_t) res;
}

typedef struct
{
    plat_raycast_t *r;
    int pixx;
    short xtile, ytile, xtilestep, ytilestep;
    int32_t xintercept, yintercept;
    int tilehit;
    int texdelta;
    int lastside, lastintercept, lasttilehit, lasttexture;
    const uint8_t *postsource;
    int postx;
} rc_t;

static int calc_height(rc_t *s)
{
    plat_raycast_t *r = s->r;
    int32_t z = fmul(s->xintercept - r->viewx, r->viewcos)
              - fmul(s->yintercept - r->viewy, r->viewsin);
    if (z < MINDIST) z = MINDIST;
    int height = r->heightnumerator / (z >> 8);
    if (height < r->min_wallheight) r->min_wallheight = height;
    return height;
}

static void scale_post(rc_t *s)
{
    plat_raycast_t *r = s->r;
    if (r->ncols < MAPSIZE * 5)         /* viewwidth <= 320 */
    {
        r->cols[r->ncols].x = s->postx;
        r->cols[r->ncols].src = s->postsource;
        r->cols[r->ncols].h = r->wallheight[s->postx];
        r->ncols++;
    }
}

/* the part all Hit* functions share; returns 1 if the post continues */
static int continue_post(rc_t *s, int texture)
{
    int32_t *wallheight = s->r->wallheight;
    if ((s->pixx & 3) && texture == s->lasttexture)
    {
        scale_post(s);
        s->postx = s->pixx;
        wallheight[s->pixx] = wallheight[s->pixx - 1];
        return 1;
    }
    scale_post(s);
    wallheight[s->pixx] = calc_height(s);
    s->postsource += texture - s->lasttexture;
    s->postx = s->pixx;
    s->lasttexture = texture;
    return 1;
}

static void new_post(rc_t *s, int side, int texture)
{
    if (s->lastside != -1) scale_post(s);
    s->lastside = side;
    s->lasttilehit = s->tilehit;
    s->lasttexture = texture;
    s->r->wallheight[s->pixx] = calc_height(s);
    s->postx = s->pixx;
}

static void hit_vert_wall(rc_t *s)
{
    plat_raycast_t *r = s->r;
    const uint8_t *page;
    int texture = ((s->yintercept + s->texdelta) >> TEXTUREFROMFIXEDSHIFT) & TEXTUREMASK;
    if (s->xtilestep == -1)
    {
        texture = TEXTUREMASK - texture;
        s->xintercept += TILEGLOBAL;
    }

    if (s->lastside == 1 && s->lastintercept == s->xtile
        && s->lasttilehit == s->tilehit && !(s->lasttilehit & 0x40))
    {
        continue_post(s, texture);
        return;
    }
    new_post(s, 1, texture);
    s->lastintercept = s->xtile;

    if (s->tilehit & 0x40)
    {
        s->ytile = (short) (s->yintercept >> TILESHIFT);
        if (r->tilemap[((s->xtile - s->xtilestep) << MAPSHIFT) + s->ytile] & 0x80)
            page = r->vdoorside;
        else
            page = r->vwall[s->tilehit & 63];
    }
    else
        page = r->vwall[s->tilehit & 63];
    s->postsource = page + texture;
}

static void hit_horiz_wall(rc_t *s)
{
    plat_raycast_t *r = s->r;
    const uint8_t *page;
    int texture = ((s->xintercept + s->texdelta) >> TEXTUREFROMFIXEDSHIFT) & TEXTUREMASK;
    if (s->ytilestep == -1)
        s->yintercept += TILEGLOBAL;
    else
        texture = TEXTUREMASK - texture;

    if (s->lastside == 0 && s->lastintercept == s->ytile
        && s->lasttilehit == s->tilehit && !(s->lasttilehit & 0x40))
    {
        continue_post(s, texture);
        return;
    }
    new_post(s, 0, texture);
    s->lastintercept = s->ytile;

    if (s->tilehit & 0x40)
    {
        s->xtile = (short) (s->xintercept >> TILESHIFT);
        if (r->tilemap[(s->xtile << MAPSHIFT) + s->ytile - s->ytilestep] & 0x80)
            page = r->hdoorside;
        else
            page = r->hwall[s->tilehit & 63];
    }
    else
        page = r->hwall[s->tilehit & 63];
    s->postsource = page + texture;
}

static void hit_door(rc_t *s, int32_t intercept, const uint8_t *const *pages)
{
    int doornum = s->tilehit & 0x7f;
    int texture = ((intercept - s->r->doorposition[doornum]) >> TEXTUREFROMFIXEDSHIFT)
                & TEXTUREMASK;
    if (s->lasttilehit == s->tilehit)
    {
        continue_post(s, texture);
        return;
    }
    new_post(s, 2, texture);
    s->postsource = pages[doornum] + texture;
}

void plat_raycast_c(plat_raycast_t *r)
{
    rc_t st, *s = &st;
    const uint8_t *tilemap = r->tilemap;
    const int32_t *finetangent = r->finetangent;
    uint32_t xpartialdown = r->viewx & (TILEGLOBAL - 1);
    uint32_t xpartialup = TILEGLOBAL - xpartialdown;
    uint32_t ypartialdown = r->viewy & (TILEGLOBAL - 1);
    uint32_t ypartialup = TILEGLOBAL - ypartialdown;
    uint16_t xspot, yspot;

    s->r = r;
    s->lastside = -1;
    s->lastintercept = s->lasttilehit = s->lasttexture = 0;
    s->postsource = 0;
    s->postx = 0;
    r->ncols = 0;

    /* from here on: Wolf4SDL's AsmRefresh, names mapped to s-> / r-> */

    int32_t xstep = 0,ystep = 0;
    uint32_t xpartial = 0,ypartial = 0;
    int playerInPushwallBackTile = r->pwall && tilemap[(r->focaltx<<MAPSHIFT)+r->focalty] == 64;

    for(s->pixx=0;s->pixx<r->viewwidth;s->pixx++)
    {
        short angl=r->midangle+r->pixelangle[s->pixx];
        if(angl<0) angl+=FINEANGLES;
        if(angl>=3600) angl-=FINEANGLES;
        if(angl<900)
        {
            s->xtilestep=1;
            s->ytilestep=-1;
            xstep=finetangent[900-1-angl];
            ystep=-finetangent[angl];
            xpartial=xpartialup;
            ypartial=ypartialdown;
        }
        else if(angl<1800)
        {
            s->xtilestep=-1;
            s->ytilestep=-1;
            xstep=-finetangent[angl-900];
            ystep=-finetangent[1800-1-angl];
            xpartial=xpartialdown;
            ypartial=ypartialdown;
        }
        else if(angl<2700)
        {
            s->xtilestep=-1;
            s->ytilestep=1;
            xstep=-finetangent[2700-1-angl];
            ystep=finetangent[angl-1800];
            xpartial=xpartialdown;
            ypartial=ypartialup;
        }
        else if(angl<3600)
        {
            s->xtilestep=1;
            s->ytilestep=1;
            xstep=finetangent[angl-2700];
            ystep=finetangent[3600-1-angl];
            xpartial=xpartialup;
            ypartial=ypartialup;
        }
        s->yintercept=fmul(ystep,xpartial)+r->viewy;
        s->xtile=r->focaltx+s->xtilestep;
        xspot=(uint16_t)((s->xtile<<MAPSHIFT)+((uint32_t)s->yintercept>>16));
        s->xintercept=fmul(xstep,ypartial)+r->viewx;
        s->ytile=r->focalty+s->ytilestep;
        yspot=(uint16_t)((((uint32_t)s->xintercept>>16)<<MAPSHIFT)+s->ytile);
        s->texdelta=0;

        // Special treatment when player is in back tile of pushwall
        if(playerInPushwallBackTile)
        {
            if(    (r->pwalldir == 1 && s->xtilestep ==  1)
                || (r->pwalldir == 3 && s->xtilestep == -1))
            {
                int32_t yintbuf = s->yintercept - ((ystep * (64 - r->pwallpos)) >> 6);
                if((yintbuf >> 16) == r->focalty)   // ray hits pushwall back?
                {
                    if(r->pwalldir == 1)
                        s->xintercept = (r->focaltx << TILESHIFT) + (r->pwallpos << 10);
                    else
                        s->xintercept = (r->focaltx << TILESHIFT) - TILEGLOBAL + ((64 - r->pwallpos) << 10);
                    s->yintercept = yintbuf;
                    s->ytile = (short) (s->yintercept >> TILESHIFT);
                    s->tilehit = r->pwalltile;
                    hit_vert_wall(s);
                    continue;
                }
            }
            else if((r->pwalldir == 2 && s->ytilestep ==  1)
                ||  (r->pwalldir == 0 && s->ytilestep == -1))
            {
                int32_t xintbuf = s->xintercept - ((xstep * (64 - r->pwallpos)) >> 6);
                if((xintbuf >> 16) == r->focaltx)   // ray hits pushwall back?
                {
                    s->xintercept = xintbuf;
                    if(r->pwalldir == 2)
                        s->yintercept = (r->focalty << TILESHIFT) + (r->pwallpos << 10);
                    else
                        s->yintercept = (r->focalty << TILESHIFT) - TILEGLOBAL + ((64 - r->pwallpos) << 10);
                    s->xtile = (short) (s->xintercept >> TILESHIFT);
                    s->tilehit = r->pwalltile;
                    hit_horiz_wall(s);
                    continue;
                }
            }
        }

        do
        {
            if(s->ytilestep==-1 && (s->yintercept>>16)<=s->ytile) goto horizentry;
            if(s->ytilestep==1 && (s->yintercept>>16)>=s->ytile) goto horizentry;
vertentry:
            if((uint32_t)s->yintercept>MAPSIZE*65536-1 || (uint16_t)s->xtile>=MAPSIZE)
            {
                if(s->xtile<0) s->xintercept=0, s->xtile=0;
                else if(s->xtile>=MAPSIZE) s->xintercept=MAPSIZE<<TILESHIFT, s->xtile=MAPSIZE-1;
                else s->xtile=(short) (s->xintercept >> TILESHIFT);
                if(s->yintercept<0) s->yintercept=0, s->ytile=0;
                else if(s->yintercept>=(MAPSIZE<<TILESHIFT)) s->yintercept=MAPSIZE<<TILESHIFT, s->ytile=MAPSIZE-1;
                yspot=0xffff;
                s->tilehit=0;
                hit_horiz_wall(s);
                break;
            }
            if(xspot>=MAPAREA) break;
            s->tilehit=tilemap[xspot];
            if(s->tilehit)
            {
                if(s->tilehit&0x80)
                {
                    int32_t yintbuf=s->yintercept+(ystep>>1);
                    if((yintbuf>>16)!=(s->yintercept>>16))
                        goto passvert;
                    if((uint16_t)yintbuf<r->doorposition[s->tilehit&0x7f])
                        goto passvert;
                    s->yintercept=yintbuf;
                    s->xintercept=(s->xtile<<TILESHIFT)|0x8000;
                    s->ytile = (short) (s->yintercept >> TILESHIFT);
                    hit_door(s, s->yintercept, r->vdoor);
                }
                else
                {
                    if(s->tilehit==64)
                    {
                        if(r->pwalldir==3 || r->pwalldir==1)
                        {
	                        int32_t yintbuf;
                            int pwallposnorm;
                            int pwallposinv;
                            if(r->pwalldir==3)
                            {
                                pwallposnorm = 64-r->pwallpos;
                                pwallposinv = r->pwallpos;
                            }
                            else
                            {
                                pwallposnorm = r->pwallpos;
                                pwallposinv = 64-r->pwallpos;
                            }
                            if((r->pwalldir == 1 && s->xtile==r->pwallx && ((uint32_t)s->yintercept>>16)==r->pwally)
                                || (r->pwalldir == 3 && !(s->xtile==r->pwallx && ((uint32_t)s->yintercept>>16)==r->pwally)))
                            {
                                yintbuf=s->yintercept+((ystep*pwallposnorm)>>6);
                                if((yintbuf>>16)!=(s->yintercept>>16))
                                    goto passvert;

                                s->xintercept=(s->xtile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
                                s->yintercept=yintbuf;
                                s->ytile = (short) (s->yintercept >> TILESHIFT);
                                s->tilehit=r->pwalltile;
                                hit_vert_wall(s);
                            }
                            else
                            {
                                yintbuf=s->yintercept+((ystep*pwallposinv)>>6);
                                if((yintbuf>>16)!=(s->yintercept>>16))
                                    goto passvert;

                                s->xintercept=(s->xtile<<TILESHIFT)-(pwallposinv<<10);
                                s->yintercept=yintbuf;
                                s->ytile = (short) (s->yintercept >> TILESHIFT);
                                s->tilehit=r->pwalltile;
                                hit_vert_wall(s);
                            }
                        }
                        else
                        {
                            int pwallposi = r->pwallpos;
                            if(r->pwalldir==0) pwallposi = 64-r->pwallpos;
                            if((r->pwalldir==2 && (uint16_t)s->yintercept<(pwallposi<<10))
                                || (r->pwalldir==0 && (uint16_t)s->yintercept>(pwallposi<<10)))
                            {
                                if(((uint32_t)s->yintercept>>16)==r->pwally && s->xtile==r->pwallx)
                                {
                                    if((r->pwalldir==2 && (int32_t)((uint16_t)s->yintercept)+ystep<(pwallposi<<10))
                                            || (r->pwalldir==0 && (int32_t)((uint16_t)s->yintercept)+ystep>(pwallposi<<10)))
                                        goto passvert;

                                    if(r->pwalldir==2)
                                        s->yintercept=(s->yintercept&0xffff0000)+(pwallposi<<10);
                                    else
                                        s->yintercept=(s->yintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
                                    s->xintercept=s->xintercept-((xstep*(64-r->pwallpos))>>6);
                                    s->xtile = (short) (s->xintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_horiz_wall(s);
                                }
                                else
                                {
                                    s->texdelta = -(pwallposi<<10);
                                    s->xintercept=s->xtile<<TILESHIFT;
                                    s->ytile = (short) (s->yintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_vert_wall(s);
                                }
                            }
                            else
                            {
                                if(((uint32_t)s->yintercept>>16)==r->pwally && s->xtile==r->pwallx)
                                {
                                    s->texdelta = -(pwallposi<<10);
                                    s->xintercept=s->xtile<<TILESHIFT;
                                    s->ytile = (short) (s->yintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_vert_wall(s);
                                }
                                else
                                {
                                    if((r->pwalldir==2 && (int32_t)((uint16_t)s->yintercept)+ystep>(pwallposi<<10))
                                            || (r->pwalldir==0 && (int32_t)((uint16_t)s->yintercept)+ystep<(pwallposi<<10)))
                                        goto passvert;

                                    if(r->pwalldir==2)
                                        s->yintercept=(s->yintercept&0xffff0000)-((64-r->pwallpos)<<10);
                                    else
                                        s->yintercept=(s->yintercept&0xffff0000)+((64-r->pwallpos)<<10);
                                    s->xintercept=s->xintercept-((xstep*r->pwallpos)>>6);
                                    s->xtile = (short) (s->xintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_horiz_wall(s);
                                }
                            }
                        }
                    }
                    else
                    {
                        s->xintercept=s->xtile<<TILESHIFT;
                        s->ytile = (short) (s->yintercept >> TILESHIFT);
                        hit_vert_wall(s);
                    }
                }
                break;
            }
passvert:
            r->spotvis[xspot]=1;
            s->xtile+=s->xtilestep;
            s->yintercept+=ystep;
            xspot=(uint16_t)((s->xtile<<MAPSHIFT)+((uint32_t)s->yintercept>>16));
        }
        while(1);
        continue;

        do
        {
            if(s->xtilestep==-1 && (s->xintercept>>16)<=s->xtile) goto vertentry;
            if(s->xtilestep==1 && (s->xintercept>>16)>=s->xtile) goto vertentry;
horizentry:
            if((uint32_t)s->xintercept>MAPSIZE*65536-1 || (uint16_t)s->ytile>=MAPSIZE)
            {
                if(s->ytile<0) s->yintercept=0, s->ytile=0;
                else if(s->ytile>=MAPSIZE) s->yintercept=MAPSIZE<<TILESHIFT, s->ytile=MAPSIZE-1;
                else s->ytile=(short) (s->yintercept >> TILESHIFT);
                if(s->xintercept<0) s->xintercept=0, s->xtile=0;
                else if(s->xintercept>=(MAPSIZE<<TILESHIFT)) s->xintercept=MAPSIZE<<TILESHIFT, s->xtile=MAPSIZE-1;
                xspot=0xffff;
                s->tilehit=0;
                hit_vert_wall(s);
                break;
            }
            if(yspot>=MAPAREA) break;
            s->tilehit=tilemap[yspot];
            if(s->tilehit)
            {
                if(s->tilehit&0x80)
                {
                    int32_t xintbuf=s->xintercept+(xstep>>1);
                    if((xintbuf>>16)!=(s->xintercept>>16))
                        goto passhoriz;
                    if((uint16_t)xintbuf<r->doorposition[s->tilehit&0x7f])
                        goto passhoriz;
                    s->xintercept=xintbuf;
                    s->yintercept=(s->ytile<<TILESHIFT)+0x8000;
                    s->xtile = (short) (s->xintercept >> TILESHIFT);
                    hit_door(s, s->xintercept, r->hdoor);
                }
                else
                {
                    if(s->tilehit==64)
                    {
                        if(r->pwalldir==0 || r->pwalldir==2)
                        {
                            int32_t xintbuf;
                            int pwallposnorm;
                            int pwallposinv;
                            if(r->pwalldir==0)
                            {
                                pwallposnorm = 64-r->pwallpos;
                                pwallposinv = r->pwallpos;
                            }
                            else
                            {
                                pwallposnorm = r->pwallpos;
                                pwallposinv = 64-r->pwallpos;
                            }
                            if((r->pwalldir == 2 && s->ytile==r->pwally && ((uint32_t)s->xintercept>>16)==r->pwallx)
                                || (r->pwalldir == 0 && !(s->ytile==r->pwally && ((uint32_t)s->xintercept>>16)==r->pwallx)))
                            {
                                xintbuf=s->xintercept+((xstep*pwallposnorm)>>6);
                                if((xintbuf>>16)!=(s->xintercept>>16))
                                    goto passhoriz;

                                s->yintercept=(s->ytile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
                                s->xintercept=xintbuf;
                                s->xtile = (short) (s->xintercept >> TILESHIFT);
                                s->tilehit=r->pwalltile;
                                hit_horiz_wall(s);
                            }
                            else
                            {
                                xintbuf=s->xintercept+((xstep*pwallposinv)>>6);
                                if((xintbuf>>16)!=(s->xintercept>>16))
                                    goto passhoriz;

                                s->yintercept=(s->ytile<<TILESHIFT)-(pwallposinv<<10);
                                s->xintercept=xintbuf;
                                s->xtile = (short) (s->xintercept >> TILESHIFT);
                                s->tilehit=r->pwalltile;
                                hit_horiz_wall(s);
                            }
                        }
                        else
                        {
                            int pwallposi = r->pwallpos;
                            if(r->pwalldir==3) pwallposi = 64-r->pwallpos;
                            if((r->pwalldir==1 && (uint16_t)s->xintercept<(pwallposi<<10))
                                    || (r->pwalldir==3 && (uint16_t)s->xintercept>(pwallposi<<10)))
                            {
                                if(((uint32_t)s->xintercept>>16)==r->pwallx && s->ytile==r->pwally)
                                {
                                    if((r->pwalldir==1 && (int32_t)((uint16_t)s->xintercept)+xstep<(pwallposi<<10))
                                            || (r->pwalldir==3 && (int32_t)((uint16_t)s->xintercept)+xstep>(pwallposi<<10)))
                                        goto passhoriz;

                                    if(r->pwalldir==1)
                                        s->xintercept=(s->xintercept&0xffff0000)+(pwallposi<<10);
                                    else
                                        s->xintercept=(s->xintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
                                    s->yintercept=s->yintercept-((ystep*(64-r->pwallpos))>>6);
                                    s->ytile = (short) (s->yintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_vert_wall(s);
                                }
                                else
                                {
                                    s->texdelta = -(pwallposi<<10);
                                    s->yintercept=s->ytile<<TILESHIFT;
                                    s->xtile = (short) (s->xintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_horiz_wall(s);
                                }
                            }
                            else
                            {
                                if(((uint32_t)s->xintercept>>16)==r->pwallx && s->ytile==r->pwally)
                                {
                                    s->texdelta = -(pwallposi<<10);
                                    s->yintercept=s->ytile<<TILESHIFT;
                                    s->xtile = (short) (s->xintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_horiz_wall(s);
                                }
                                else
                                {
                                    if((r->pwalldir==1 && (int32_t)((uint16_t)s->xintercept)+xstep>(pwallposi<<10))
                                            || (r->pwalldir==3 && (int32_t)((uint16_t)s->xintercept)+xstep<(pwallposi<<10)))
                                        goto passhoriz;

                                    if(r->pwalldir==1)
                                        s->xintercept=(s->xintercept&0xffff0000)-((64-r->pwallpos)<<10);
                                    else
                                        s->xintercept=(s->xintercept&0xffff0000)+((64-r->pwallpos)<<10);
                                    s->yintercept=s->yintercept-((ystep*r->pwallpos)>>6);
                                    s->ytile = (short) (s->yintercept >> TILESHIFT);
                                    s->tilehit=r->pwalltile;
                                    hit_vert_wall(s);
                                }
                            }
                        }
                    }
                    else
                    {
                        s->yintercept=s->ytile<<TILESHIFT;
                        s->xtile = (short) (s->xintercept >> TILESHIFT);
                        hit_horiz_wall(s);
                    }
                }
                break;
            }
passhoriz:
            r->spotvis[yspot]=1;
            s->ytile+=s->ytilestep;
            s->xintercept+=xstep;
            yspot=(uint16_t)((((uint32_t)s->xintercept>>16)<<MAPSHIFT)+s->ytile);
        }
        while(1);
    }

    scale_post(s);                      /* the last post */
}

#ifndef JAGUAR
void plat_raycast(plat_raycast_t *r)
{
    plat_raycast_c(r);
}
#endif
