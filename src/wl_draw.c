// WL_DRAW.C

#include "wl_def.h"

#include "wl_cloudsky.h"
#include "wl_atmos.h"
#include "wl_shade.h"

/*
=============================================================================

                               LOCAL CONSTANTS

=============================================================================
*/

// the door is the last picture before the sprites
#define DOORWALL        (PMSpriteStart-8)

#define ACTORSIZE       0x4000

/*
=============================================================================

                              GLOBAL VARIABLES

=============================================================================
*/

static byte *vbuf = NULL;
unsigned vbufPitch = 0;

int32_t    lasttimecount;
int32_t    frameon;
boolean fpscounter;

int fps_frames=0, fps_time=0, fps=0;

int *wallheight;
int min_wallheight;

//
// math tables
//
short *pixelangle;
int32_t finetangent[FINEANGLES/4] __attribute__((aligned(4)));  // read by the GPU
fixed sintable[ANGLES+ANGLES/4];
fixed *costable = sintable+(ANGLES/4);

//
// refresh variables
//
fixed   viewx,viewy;                    // the focal point
short   viewangle;
fixed   viewsin,viewcos;

void    TransformActor (objtype *ob);
void    BuildTables (void);
void    ClearScreen (void);
int     CalcRotate (objtype *ob);
void    DrawScaleds (void);
void    CalcTics (void);
void    ThreeDRefresh (void);



//
// wall optimization variables
//
int     lastside;               // true for vertical
int32_t    lastintercept;
int     lasttilehit;
int     lasttexture;

//
// ray tracing variables
//
short    focaltx,focalty,viewtx,viewty;
longword xpartialup,xpartialdown,ypartialup,ypartialdown;

short   midangle,angle;

word    tilehit;
int     pixx;

short   xtile,ytile;
short   xtilestep,ytilestep;
int32_t    xintercept,yintercept;
word    xstep,ystep;
word    xspot,yspot;
int     texdelta;

word horizwall[MAXWALLTILES],vertwall[MAXWALLTILES];


/*
============================================================================

                           3 - D  DEFINITIONS

============================================================================
*/

/*
========================
=
= TransformActor
=
= Takes paramaters:
=   gx,gy               : globalx/globaly of point
=
= globals:
=   viewx,viewy         : point of view
=   viewcos,viewsin     : sin/cos of viewangle
=   scale               : conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
========================
*/


//
// transform actor
//
void TransformActor (objtype *ob)
{
    fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
    gx = ob->x-viewx;
    gy = ob->y-viewy;

//
// calculate newx
//
    gxt = FixedMul(gx,viewcos);
    gyt = FixedMul(gy,viewsin);
    nx = gxt-gyt-ACTORSIZE;         // fudge the shape forward a bit, because
                                    // the midpoint could put parts of the shape
                                    // into an adjacent wall

//
// calculate newy
//
    gxt = FixedMul(gx,viewsin);
    gyt = FixedMul(gy,viewcos);
    ny = gyt+gxt;

//
// calculate perspective ratio
//
    ob->transx = nx;
    ob->transy = ny;

    if (nx<MINDIST)                 // too close, don't overflow the divide
    {
        ob->viewheight = 0;
        return;
    }

    ob->viewx = (word)(centerx + ny*scale/nx);

//
// calculate height (heightnumerator/(nx>>8))
//
    ob->viewheight = (word)(heightnumerator/(nx>>8));
}

//==========================================================================

/*
========================
=
= TransformTile
=
= Takes paramaters:
=   tx,ty               : tile the object is centered in
=
= globals:
=   viewx,viewy         : point of view
=   viewcos,viewsin     : sin/cos of viewangle
=   scale               : conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
= Returns true if the tile is withing getting distance
=
========================
*/

boolean TransformTile (int tx, int ty, short *dispx, short *dispheight)
{
    fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
    gx = ((int32_t)tx<<TILESHIFT)+0x8000-viewx;
    gy = ((int32_t)ty<<TILESHIFT)+0x8000-viewy;

//
// calculate newx
//
    gxt = FixedMul(gx,viewcos);
    gyt = FixedMul(gy,viewsin);
    nx = gxt-gyt-0x2000;            // 0x2000 is size of object

//
// calculate newy
//
    gxt = FixedMul(gx,viewsin);
    gyt = FixedMul(gy,viewcos);
    ny = gyt+gxt;


//
// calculate height / perspective ratio
//
    if (nx<MINDIST)                 // too close, don't overflow the divide
        *dispheight = 0;
    else
    {
        *dispx = (short)(centerx + ny*scale/nx);
        *dispheight = (short)(heightnumerator/(nx>>8));
    }

//
// see if it should be grabbed
//
    if (nx<TILEGLOBAL && ny>-TILEGLOBAL/2 && ny<TILEGLOBAL/2)
        return true;
    else
        return false;
}

//==========================================================================

/*
====================
=
= CalcHeight
=
= Calculates the height of xintercept,yintercept from viewx,viewy
=
====================
*/

int CalcHeight()
{
    fixed z = FixedMul(xintercept - viewx, viewcos)
        - FixedMul(yintercept - viewy, viewsin);
    if(z < MINDIST) z = MINDIST;
    int height = heightnumerator / (z >> 8);
    if(height < min_wallheight) min_wallheight = height;
    return height;
}

//==========================================================================

/*
===================
=
= ScalePost
=
===================
*/

byte *postsource;
int postx;
int postwidth;

#ifdef WOLF_PROFILE
// Frame-time breakdown (WOLF_PROFILE builds): average over 16 frames, drawn in
// the top left corner of the view, in 1/10 ms, in frame order:
// line 1: G = waiting for the GPU (previous frame), V = show it (copy to the
//   display), X = clear the visibility map, U = view setup, C = start the
//   view clear, R = raycast (GPU; 68000 waits), F = floor (posting it),
//   W = posting the walls (waits for the floor), S = sprites (statics,
//   actors), P = weapon and posting the shapes (waits for the walls);
// line 2: L = everything outside the 3D view (game logic, status bar, input),
//   T = whole frame.
enum { PR_CLEAR, PR_WALLS, PR_SPRITES, PR_WEAPON, PR_FLIP, PR_TOTAL, PR_POSTS, PR_GPUWAIT, PR_SHOW, PR_STAT, PR_ACT,
       PR_VIS, PR_SETUP, PR_RAY, PR_FLOOR, PR_LOGIC, PR_NUM };
static uint32_t prof_end;
static uint32_t prof_acc[PR_NUM], prof_avg[PR_NUM], prof_t, prof_frame;
uint32_t prof_frames, prof_time, prof_logic;   // frames, total and logic time (read by emulator scripts)
volatile uint8_t prof_in3d;        // 1 inside ThreeDRefresh (PC sampling scripts)
static int prof_n;
#define PROF_START()  (prof_t = plat_prof_us())
#define PROF_MARK(s)  do { uint32_t t_ = plat_prof_us(); prof_acc[s] += t_ - prof_t; prof_t = t_; } while (0)

static void ProfileOverlay (void)
{
    char buf[80];
#define PA(s) ((unsigned long) prof_avg[s] / 100)
    fontnumber = 0;
    SETFONTCOLOR(15,0);
    VWB_Bar(viewscreenx, viewscreeny, 240, 20, 0);
    snprintf(buf, sizeof(buf), "G%lu V%lu X%lu U%lu C%lu R%lu F%lu W%lu S%lu(%lu,%lu) P%lu",
             PA(PR_GPUWAIT), PA(PR_SHOW), PA(PR_VIS), PA(PR_SETUP), PA(PR_CLEAR),
             PA(PR_RAY), PA(PR_FLOOR), PA(PR_WALLS), PA(PR_SPRITES), PA(PR_STAT),
             PA(PR_ACT), PA(PR_WEAPON));
    PrintX = viewscreenx + 2; PrintY = viewscreeny + 1;
    US_Print(buf);
    snprintf(buf, sizeof(buf), "L%lu T%lu", PA(PR_LOGIC), PA(PR_TOTAL));
    PrintX = viewscreenx + 2; PrintY = viewscreeny + 10;
    US_Print(buf);
#undef PA
}
#else
#define PROF_START()
#define PROF_MARK(s)
#endif

static void ScalePost_(void);

void ScalePost()
{
#ifdef WOLF_PROFILE
    uint32_t t0 = plat_prof_us();
    ScalePost_();
    prof_acc[PR_POSTS] += plat_prof_us() - t0;
#else
    ScalePost_();
#endif
}

// Wall columns are recorded here by ScalePost and drawn in one go after the
// raycast by plat_draw_walls (C on the host, GPU on the Jaguar).
#define MAXVIEWWIDTH PLAT_SCREENWIDTH
static plat_wallcol_t wallcols[MAXVIEWWIDTH] __attribute__((aligned(4)));
static int numwallcols;

void FlushWalls (void)
{
    plat_draw_walls(wallcols, numwallcols, vbuf, vbufPitch, viewheight);
    numwallcols = 0;
}

static void ScalePost_(void)
{
    if (numwallcols < MAXVIEWWIDTH)
    {
        wallcols[numwallcols].x = postx;
        wallcols[numwallcols].src = postsource;
        wallcols[numwallcols].h = wallheight[postx];
        numwallcols++;
    }
}

void GlobalScalePost(byte *vidbuf, unsigned pitch)
{
    vbuf = vidbuf;
    vbufPitch = pitch;
    ScalePost();
}

/*
====================
=
= HitVertWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HitVertWall (void)
{
    int wallpic;
    int texture;

    texture = ((yintercept+texdelta)>>TEXTUREFROMFIXEDSHIFT)&TEXTUREMASK;
    if (xtilestep == -1)
    {
        texture = TEXTUREMASK-texture;
        xintercept += TILEGLOBAL;
    }

    if(lastside==1 && lastintercept==xtile && lasttilehit==tilehit && !(lasttilehit & 0x40))
    {
        if((pixx&3) && texture == lasttexture)
        {
            ScalePost();
            postx = pixx;
            wallheight[pixx] = wallheight[pixx-1];
            return;
        }
        ScalePost();
        wallheight[pixx] = CalcHeight();
        postsource+=texture-lasttexture;
        postwidth=1;
        postx=pixx;
        lasttexture=texture;
        return;
    }

    if(lastside!=-1) ScalePost();

    lastside=1;
    lastintercept=xtile;
    lasttilehit=tilehit;
    lasttexture=texture;
    wallheight[pixx] = CalcHeight();
    postx = pixx;
    postwidth = 1;

    if (tilehit & 0x40)
    {                                                               // check for adjacent doors
        ytile = (short)(yintercept>>TILESHIFT);
        if ( tilemap[xtile-xtilestep][ytile]&0x80 )
            wallpic = DOORWALL+3;
        else
            wallpic = vertwall[tilehit & ~0x40];
    }
    else
        wallpic = vertwall[tilehit];

    postsource = PM_GetTexture(wallpic) + texture;
}


/*
====================
=
= HitHorizWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HitHorizWall (void)
{
    int wallpic;
    int texture;

    texture = ((xintercept+texdelta)>>TEXTUREFROMFIXEDSHIFT)&TEXTUREMASK;
    if (ytilestep == -1)
        yintercept += TILEGLOBAL;
    else
        texture = TEXTUREMASK-texture;

    if(lastside==0 && lastintercept==ytile && lasttilehit==tilehit && !(lasttilehit & 0x40))
    {
        if((pixx&3) && texture == lasttexture)
        {
            ScalePost();
            postx=pixx;
            wallheight[pixx] = wallheight[pixx-1];
            return;
        }
        ScalePost();
        wallheight[pixx] = CalcHeight();
        postsource+=texture-lasttexture;
        postwidth=1;
        postx=pixx;
        lasttexture=texture;
        return;
    }

    if(lastside!=-1) ScalePost();

    lastside=0;
    lastintercept=ytile;
    lasttilehit=tilehit;
    lasttexture=texture;
    wallheight[pixx] = CalcHeight();
    postx = pixx;
    postwidth = 1;

    if (tilehit & 0x40)
    {                                                               // check for adjacent doors
        xtile = (short)(xintercept>>TILESHIFT);
        if ( tilemap[xtile][ytile-ytilestep]&0x80)
            wallpic = DOORWALL+2;
        else
            wallpic = horizwall[tilehit & ~0x40];
    }
    else
        wallpic = horizwall[tilehit];

    postsource = PM_GetTexture(wallpic) + texture;
}

//==========================================================================

/*
====================
=
= HitHorizDoor
=
====================
*/

void HitHorizDoor (void)
{
    int doorpage = DOORWALL;
    int doornum;
    int texture;

    doornum = tilehit&0x7f;
    texture = ((xintercept-doorposition[doornum])>>TEXTUREFROMFIXEDSHIFT)&TEXTUREMASK;

    if(lasttilehit==tilehit)
    {
        if((pixx&3) && texture == lasttexture)
        {
            ScalePost();
            postx=pixx;
            wallheight[pixx] = wallheight[pixx-1];
            return;
        }
        ScalePost();
        wallheight[pixx] = CalcHeight();
        postsource+=texture-lasttexture;
        postwidth=1;
        postx=pixx;
        lasttexture=texture;
        return;
    }

    if(lastside!=-1) ScalePost();

    lastside=2;
    lasttilehit=tilehit;
    lasttexture=texture;
    wallheight[pixx] = CalcHeight();
    postx = pixx;
    postwidth = 1;

    switch(doorobjlist[doornum].lock)
    {
        case dr_normal:
            doorpage = DOORWALL;
            break;
        case dr_lock1:
        case dr_lock2:
        case dr_lock3:
        case dr_lock4:
            doorpage = DOORWALL+6;
            break;
        case dr_elevator:
            doorpage = DOORWALL+4;
            break;
    }

    postsource = PM_GetTexture(doorpage) + texture;
}

//==========================================================================

/*
====================
=
= HitVertDoor
=
====================
*/

void HitVertDoor (void)
{
    int doorpage = DOORWALL+1;
    int doornum;
    int texture;

    doornum = tilehit&0x7f;
    texture = ((yintercept-doorposition[doornum])>>TEXTUREFROMFIXEDSHIFT)&TEXTUREMASK;

    if(lasttilehit==tilehit)
    {
        if((pixx&3) && texture == lasttexture)
        {
            ScalePost();
            postx=pixx;
            wallheight[pixx] = wallheight[pixx-1];
            return;
        }
        ScalePost();
        wallheight[pixx] = CalcHeight();
        postsource+=texture-lasttexture;
        postwidth=1;
        postx=pixx;
        lasttexture=texture;
        return;
    }

    if(lastside!=-1) ScalePost();

    lastside=2;
    lasttilehit=tilehit;
    lasttexture=texture;
    wallheight[pixx] = CalcHeight();
    postx = pixx;
    postwidth = 1;

    switch(doorobjlist[doornum].lock)
    {
        case dr_normal:
            doorpage = DOORWALL+1;
            break;
        case dr_lock1:
        case dr_lock2:
        case dr_lock3:
        case dr_lock4:
            doorpage = DOORWALL+7;
            break;
        case dr_elevator:
            doorpage = DOORWALL+5;
            break;
    }

    postsource = PM_GetTexture(doorpage) + texture;
}

//==========================================================================

#define HitHorizBorder HitHorizWall
#define HitVertBorder HitVertWall

//==========================================================================

byte vgaCeiling[]=
{
#ifndef SPEAR
 0x1d,0x1d,0x1d,0x1d,0x1d,0x1d,0x1d,0x1d,0x1d,0xbf,
 0x4e,0x4e,0x4e,0x1d,0x8d,0x4e,0x1d,0x2d,0x1d,0x8d,
 0x1d,0x1d,0x1d,0x1d,0x1d,0x2d,0xdd,0x1d,0x1d,0x98,

 0x1d,0x9d,0x2d,0xdd,0xdd,0x9d,0x2d,0x4d,0x1d,0xdd,
 0x7d,0x1d,0x2d,0x2d,0xdd,0xd7,0x1d,0x1d,0x1d,0x2d,
 0x1d,0x1d,0x1d,0x1d,0xdd,0xdd,0x7d,0xdd,0xdd,0xdd
#else
 0x6f,0x4f,0x1d,0xde,0xdf,0x2e,0x7f,0x9e,0xae,0x7f,
 0x1d,0xde,0xdf,0xde,0xdf,0xde,0xe1,0xdc,0x2e,0x1d,0xdc
#endif
};

/*
=====================
=
= VGAClearScreen
=
=====================
*/

void VGAClearScreen (void)
{
    byte ceiling=vgaCeiling[gamestate.episode*10+mapon];

    int y;
    byte *ptr = vbuf;
#ifdef USE_SHADING
    for(y = 0; y < viewheight / 2; y++, ptr += vbufPitch)
        memset(ptr, shadetable[GetShade((viewheight / 2 - y) << 3)][ceiling], viewwidth);
    for(; y < viewheight; y++, ptr += vbufPitch)
        memset(ptr, shadetable[GetShade((y - viewheight / 2) << 3)][0x19], viewwidth);
#else
    (void) y;
    plat_clear_view(ptr, vbufPitch, viewwidth, viewheight / 2, ceiling,
                    viewheight - viewheight / 2, 0x19);
#endif
}

//==========================================================================

/*
=====================
=
= CalcRotate
=
=====================
*/

int CalcRotate (objtype *ob)
{
    int angle, viewangle;

    // this isn't exactly correct, as it should vary by a trig value,
    // but it is close enough with only eight rotations

    viewangle = player->angle + (centerx - ob->viewx)/8;

    if (ob->obclass == rocketobj || ob->obclass == hrocketobj)
        angle = (viewangle-180) - ob->angle;
    else
        angle = (viewangle-180) - dirangle[ob->dir];

    angle+=ANGLES/16;
    while (angle>=ANGLES)
        angle-=ANGLES;
    while (angle<0)
        angle+=ANGLES;

    if (ob->state->rotate == 2)             // 2 rotation pain frame
        return 0;               // pain with shooting frame bugfix

    return angle/(ANGLES/8);
}

// Sprite columns are queued by ScaleShape/SimpleScaleShape and drawn in
// order by plat_draw_sprites (C on the host, GPU on the Jaguar).
// Scaled sprites are queued here and drawn in order by plat_draw_shapes
// after the weapon (C on the host, the GPU on the Jaguar).
#define MAXSHAPES 256
static plat_shape_t shapes[MAXSHAPES] __attribute__((aligned(4)));
static int numshapes;

void FlushSprites (void)
{
    if (numshapes)
        plat_draw_shapes(shapes, numshapes, (const int32_t *) wallheight, viewwidth,
                         vbuf, vbufPitch, viewheight);
    numshapes = 0;
}

static void QueueShape (int actx, const byte *shape, unsigned pixheight,
                        int upperedge, int32_t maxwall)
{
    if (numshapes == MAXSHAPES)
        FlushSprites();
    plat_shape_t *c = &shapes[numshapes++];
    c->actx = actx;
    c->shape = shape;
    c->pixheight = (int32_t) pixheight;
    c->upperedge = upperedge;
    c->maxwall = maxwall;
}

void ScaleShape (int xcenter, int shapenum, unsigned height, uint32_t flags)
{
    unsigned scale = height>>3;      // low three bits are fractional
    if(!scale) return;               // too close or far away

    QueueShape(xcenter-scale, (const byte *) PM_GetSprite(shapenum),
               scale*SPRITESCALEFACTOR, viewheight/2-scale, (int) height);
}

void SimpleScaleShape (int xcenter, int shapenum, unsigned height)
{
    unsigned scale = height>>1;
    QueueShape(xcenter-scale, (const byte *) PM_GetSprite(shapenum),
               scale*SPRITESCALEFACTOR, viewheight/2-scale, INT32_MAX);
}

/*
=====================
=
= DrawScaleds
=
= Draws all objects that are visable
=
=====================
*/

#define MAXVISABLE 250

typedef struct
{
    short      viewx,
               viewheight,
               shapenum;
    short      flags;          // this must be changed to uint32_t, when you
                               // you need more than 16-flags for drawing
#ifdef USE_DIR3DSPR
    statobj_t *transsprite;
#endif
} visobj_t;

visobj_t vislist[MAXVISABLE];
visobj_t *visptr,*visstep,*farthest;

void DrawScaleds (void)
{
    int      i,least,numvisable,height;
    byte     *tilespot,*visspot;
    unsigned spotloc;

    statobj_t *statptr;
    objtype   *obj;

    visptr = &vislist[0];
#ifdef WOLF_PROFILE
    uint32_t pt0 = plat_prof_us();
#endif

//
// place static objects
//
    for (statptr = &statobjlist[0] ; statptr !=laststatobj ; statptr++)
    {
        if ((visptr->shapenum = statptr->shapenum) == -1)
            continue;                                               // object has been deleted

        if (!*statptr->visspot)
            continue;                                               // not visable

        if (TransformTile (statptr->tilex,statptr->tiley,
            &visptr->viewx,&visptr->viewheight) && statptr->flags & FL_BONUS)
        {
            GetBonus (statptr);
            if(statptr->shapenum == -1)
                continue;                                           // object has been taken
        }

        if (!visptr->viewheight)
            continue;                                               // to close to the object

#ifdef USE_DIR3DSPR
        if(statptr->flags & FL_DIR_MASK)
            visptr->transsprite=statptr;
        else
            visptr->transsprite=NULL;
#endif

        if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
        {
            visptr->flags = (short) statptr->flags;
            visptr++;
        }
    }

#ifdef WOLF_PROFILE
    uint32_t pt1 = plat_prof_us();
    prof_acc[PR_STAT] += pt1 - pt0;
#endif
//
// place active objects
//
    for (obj = player->next;obj;obj=obj->next)
    {
        if ((visptr->shapenum = obj->state->shapenum)==0)
            continue;                                               // no shape

        spotloc = (obj->tilex<<mapshift)+obj->tiley;   // optimize: keep in struct?
        visspot = &spotvis[0][0]+spotloc;
        tilespot = &tilemap[0][0]+spotloc;

        //
        // could be in any of the nine surrounding tiles
        //
        if (*visspot
            || ( *(visspot-1) && !*(tilespot-1) )
            || ( *(visspot+1) && !*(tilespot+1) )
            || ( *(visspot-65) && !*(tilespot-65) )
            || ( *(visspot-64) && !*(tilespot-64) )
            || ( *(visspot-63) && !*(tilespot-63) )
            || ( *(visspot+65) && !*(tilespot+65) )
            || ( *(visspot+64) && !*(tilespot+64) )
            || ( *(visspot+63) && !*(tilespot+63) ) )
        {
            obj->active = ac_yes;
            TransformActor (obj);
            if (!obj->viewheight)
                continue;                                               // too close or far away

            visptr->viewx = obj->viewx;
            visptr->viewheight = obj->viewheight;
            if (visptr->shapenum == -1)
                visptr->shapenum = obj->temp1;  // special shape

            if (obj->state->rotate)
                visptr->shapenum += CalcRotate (obj);

            if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
            {
                visptr->flags = (short) obj->flags;
#ifdef USE_DIR3DSPR
                visptr->transsprite = NULL;
#endif
                visptr++;
            }
            obj->flags |= FL_VISABLE;
        }
        else
            obj->flags &= ~FL_VISABLE;
    }

//
// draw from back to front
//
    numvisable = (int) (visptr-&vislist[0]);
#ifdef WOLF_PROFILE
    prof_acc[PR_ACT] += plat_prof_us() - pt1;
#endif

    if (!numvisable)
        return;                                                                 // no visable objects

    for (i = 0; i<numvisable; i++)
    {
        least = 32000;
        for (visstep=&vislist[0] ; visstep<visptr ; visstep++)
        {
            height = visstep->viewheight;
            if (height < least)
            {
                least = height;
                farthest = visstep;
            }
        }
        //
        // draw farthest
        //
#ifdef USE_DIR3DSPR
        if(farthest->transsprite)
            Scale3DShape(vbuf, vbufPitch, farthest->transsprite);
        else
#endif
            ScaleShape(farthest->viewx, farthest->shapenum, farthest->viewheight, farthest->flags);

        farthest->viewheight = 32000;
    }
}

//==========================================================================

/*
==============
=
= DrawPlayerWeapon
=
= Draw the player's hands
=
==============
*/

int weaponscale[NUMWEAPONS] = {SPR_KNIFEREADY, SPR_PISTOLREADY,
    SPR_MACHINEGUNREADY, SPR_CHAINREADY};

void DrawPlayerWeapon (void)
{
    int shapenum;

#ifndef SPEAR
    if (gamestate.victoryflag)
    {
#ifndef APOGEE_1_0
        if (player->state == &states[s_deathcam] && (GetTimeCount()&32) )
            SimpleScaleShape(viewwidth/2,SPR_DEATHCAM,viewheight+1);
#endif
        return;
    }
#endif

    if (gamestate.weapon != wp_none)
    {
        shapenum = weaponscale[gamestate.weapon]+gamestate.weaponframe;
        SimpleScaleShape(viewwidth/2,shapenum,viewheight+1);
    }

    if (demorecord || demoplayback)
        SimpleScaleShape(viewwidth/2,SPR_DEMO,viewheight+1);
}

boolean crosshair = false;

void DrawCrosshair (void)
{
    if (gamestate.victoryflag)
        return;

    const int c = (gamestate.health >= 50) ? 2 : (gamestate.health >= 25) ? 6 : 4;
    const int h = (viewsize == 21 && ingame) ? screenHeight : screenHeight - scaleFactor * STATUSLINES;
    const int f = (int)scaleFactor - 1;

    for (int i = -f; i <= f; i++)
    {
            VL_Hlin (screenWidth / 2 - 2 * scaleFactor,
                     h / 2 + i,
                     4 * scaleFactor + 1,
                     c);
            VL_Vlin (screenWidth / 2 + i,
                     h / 2 - 2 * scaleFactor,
                     4 * scaleFactor + 1,
                     c);
    }
}

//==========================================================================


/*
=====================
=
= CalcTics
=
=====================
*/

void CalcTics (void)
{
//
// calculate tics since last refresh for adaptive timing
//
    if (lasttimecount > (int32_t) GetTimeCount())
        lasttimecount = GetTimeCount();    // if the game was paused a LONG time

    uint32_t curtime = plat_time_ms();
    tics = (curtime * 7) / 100 - lasttimecount;
    if(!tics)
    {
        // wait until end of current tic
        plat_delay_ms(((lasttimecount + 1) * 100) / 7 - curtime);
        tics = 1;
    }

    lasttimecount += tics;

    if (tics>MAXTICS)
        tics = MAXTICS;
}


//==========================================================================

void AsmRefresh()
{
    int32_t xstep = 0,ystep = 0;
    longword xpartial = 0,ypartial = 0;
    boolean playerInPushwallBackTile = tilemap[focaltx][focalty] == 64;

    for(pixx=0;pixx<viewwidth;pixx++)
    {
        short angl=midangle+pixelangle[pixx];
        if(angl<0) angl+=FINEANGLES;
        if(angl>=3600) angl-=FINEANGLES;
        if(angl<900)
        {
            xtilestep=1;
            ytilestep=-1;
            xstep=finetangent[900-1-angl];
            ystep=-finetangent[angl];
            xpartial=xpartialup;
            ypartial=ypartialdown;
        }
        else if(angl<1800)
        {
            xtilestep=-1;
            ytilestep=-1;
            xstep=-finetangent[angl-900];
            ystep=-finetangent[1800-1-angl];
            xpartial=xpartialdown;
            ypartial=ypartialdown;
        }
        else if(angl<2700)
        {
            xtilestep=-1;
            ytilestep=1;
            xstep=-finetangent[2700-1-angl];
            ystep=finetangent[angl-1800];
            xpartial=xpartialdown;
            ypartial=ypartialup;
        }
        else if(angl<3600)
        {
            xtilestep=1;
            ytilestep=1;
            xstep=finetangent[angl-2700];
            ystep=finetangent[3600-1-angl];
            xpartial=xpartialup;
            ypartial=ypartialup;
        }
        yintercept=FixedMul(ystep,xpartial)+viewy;
        xtile=focaltx+xtilestep;
        xspot=(word)((xtile<<mapshift)+((uint32_t)yintercept>>16));
        xintercept=FixedMul(xstep,ypartial)+viewx;
        ytile=focalty+ytilestep;
        yspot=(word)((((uint32_t)xintercept>>16)<<mapshift)+ytile);
        texdelta=0;

        // Special treatment when player is in back tile of pushwall
        if(playerInPushwallBackTile)
        {
            if(    (pwalldir == di_east && xtilestep ==  1)
                || (pwalldir == di_west && xtilestep == -1))
            {
                int32_t yintbuf = yintercept - ((ystep * (64 - pwallpos)) >> 6);
                if((yintbuf >> 16) == focalty)   // ray hits pushwall back?
                {
                    if(pwalldir == di_east)
                        xintercept = (focaltx << TILESHIFT) + (pwallpos << 10);
                    else
                        xintercept = (focaltx << TILESHIFT) - TILEGLOBAL + ((64 - pwallpos) << 10);
                    yintercept = yintbuf;
                    ytile = (short) (yintercept >> TILESHIFT);
                    tilehit = pwalltile;
                    HitVertWall();
                    continue;
                }
            }
            else if((pwalldir == di_south && ytilestep ==  1)
                ||  (pwalldir == di_north && ytilestep == -1))
            {
                int32_t xintbuf = xintercept - ((xstep * (64 - pwallpos)) >> 6);
                if((xintbuf >> 16) == focaltx)   // ray hits pushwall back?
                {
                    xintercept = xintbuf;
                    if(pwalldir == di_south)
                        yintercept = (focalty << TILESHIFT) + (pwallpos << 10);
                    else
                        yintercept = (focalty << TILESHIFT) - TILEGLOBAL + ((64 - pwallpos) << 10);
                    xtile = (short) (xintercept >> TILESHIFT);
                    tilehit = pwalltile;
                    HitHorizWall();
                    continue;
                }
            }
        }

        do
        {
            if(ytilestep==-1 && (yintercept>>16)<=ytile) goto horizentry;
            if(ytilestep==1 && (yintercept>>16)>=ytile) goto horizentry;
vertentry:
            if((uint32_t)yintercept>mapheight*65536-1 || (word)xtile>=mapwidth)
            {
                if(xtile<0) xintercept=0, xtile=0;
                else if(xtile>=mapwidth) xintercept=mapwidth<<TILESHIFT, xtile=mapwidth-1;
                else xtile=(short) (xintercept >> TILESHIFT);
                if(yintercept<0) yintercept=0, ytile=0;
                else if(yintercept>=(mapheight<<TILESHIFT)) yintercept=mapheight<<TILESHIFT, ytile=mapheight-1;
                yspot=0xffff;
                tilehit=0;
                HitHorizBorder();
                break;
            }
            if(xspot>=maparea) break;
            tilehit=((byte *)tilemap)[xspot];
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int32_t yintbuf=yintercept+(ystep>>1);
                    if((yintbuf>>16)!=(yintercept>>16))
                        goto passvert;
                    if((word)yintbuf<doorposition[tilehit&0x7f])
                        goto passvert;
                    yintercept=yintbuf;
                    xintercept=(xtile<<TILESHIFT)|0x8000;
                    ytile = (short) (yintercept >> TILESHIFT);
                    HitVertDoor();
                }
                else
                {
                    if(tilehit==64)
                    {
                        if(pwalldir==di_west || pwalldir==di_east)
                        {
	                        int32_t yintbuf;
                            int pwallposnorm;
                            int pwallposinv;
                            if(pwalldir==di_west)
                            {
                                pwallposnorm = 64-pwallpos;
                                pwallposinv = pwallpos;
                            }
                            else
                            {
                                pwallposnorm = pwallpos;
                                pwallposinv = 64-pwallpos;
                            }
                            if((pwalldir == di_east && xtile==pwallx && ((uint32_t)yintercept>>16)==pwally)
                                || (pwalldir == di_west && !(xtile==pwallx && ((uint32_t)yintercept>>16)==pwally)))
                            {
                                yintbuf=yintercept+((ystep*pwallposnorm)>>6);
                                if((yintbuf>>16)!=(yintercept>>16))
                                    goto passvert;

                                xintercept=(xtile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
                                yintercept=yintbuf;
                                ytile = (short) (yintercept >> TILESHIFT);
                                tilehit=pwalltile;
                                HitVertWall();
                            }
                            else
                            {
                                yintbuf=yintercept+((ystep*pwallposinv)>>6);
                                if((yintbuf>>16)!=(yintercept>>16))
                                    goto passvert;

                                xintercept=(xtile<<TILESHIFT)-(pwallposinv<<10);
                                yintercept=yintbuf;
                                ytile = (short) (yintercept >> TILESHIFT);
                                tilehit=pwalltile;
                                HitVertWall();
                            }
                        }
                        else
                        {
                            int pwallposi = pwallpos;
                            if(pwalldir==di_north) pwallposi = 64-pwallpos;
                            if((pwalldir==di_south && (word)yintercept<(pwallposi<<10))
                                || (pwalldir==di_north && (word)yintercept>(pwallposi<<10)))
                            {
                                if(((uint32_t)yintercept>>16)==pwally && xtile==pwallx)
                                {
                                    if((pwalldir==di_south && (int32_t)((word)yintercept)+ystep<(pwallposi<<10))
                                            || (pwalldir==di_north && (int32_t)((word)yintercept)+ystep>(pwallposi<<10)))
                                        goto passvert;

                                    if(pwalldir==di_south)
                                        yintercept=(yintercept&0xffff0000)+(pwallposi<<10);
                                    else
                                        yintercept=(yintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
                                    xintercept=xintercept-((xstep*(64-pwallpos))>>6);
                                    xtile = (short) (xintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitHorizWall();
                                }
                                else
                                {
                                    texdelta = -(pwallposi<<10);
                                    xintercept=xtile<<TILESHIFT;
                                    ytile = (short) (yintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitVertWall();
                                }
                            }
                            else
                            {
                                if(((uint32_t)yintercept>>16)==pwally && xtile==pwallx)
                                {
                                    texdelta = -(pwallposi<<10);
                                    xintercept=xtile<<TILESHIFT;
                                    ytile = (short) (yintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitVertWall();
                                }
                                else
                                {
                                    if((pwalldir==di_south && (int32_t)((word)yintercept)+ystep>(pwallposi<<10))
                                            || (pwalldir==di_north && (int32_t)((word)yintercept)+ystep<(pwallposi<<10)))
                                        goto passvert;

                                    if(pwalldir==di_south)
                                        yintercept=(yintercept&0xffff0000)-((64-pwallpos)<<10);
                                    else
                                        yintercept=(yintercept&0xffff0000)+((64-pwallpos)<<10);
                                    xintercept=xintercept-((xstep*pwallpos)>>6);
                                    xtile = (short) (xintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitHorizWall();
                                }
                            }
                        }
                    }
                    else
                    {
                        xintercept=xtile<<TILESHIFT;
                        ytile = (short) (yintercept >> TILESHIFT);
                        HitVertWall();
                    }
                }
                break;
            }
passvert:
            *((byte *)spotvis+xspot)=1;
            xtile+=xtilestep;
            yintercept+=ystep;
            xspot=(word)((xtile<<mapshift)+((uint32_t)yintercept>>16));
        }
        while(1);
        continue;

        do
        {
            if(xtilestep==-1 && (xintercept>>16)<=xtile) goto vertentry;
            if(xtilestep==1 && (xintercept>>16)>=xtile) goto vertentry;
horizentry:
            if((uint32_t)xintercept>mapwidth*65536-1 || (word)ytile>=mapheight)
            {
                if(ytile<0) yintercept=0, ytile=0;
                else if(ytile>=mapheight) yintercept=mapheight<<TILESHIFT, ytile=mapheight-1;
                else ytile=(short) (yintercept >> TILESHIFT);
                if(xintercept<0) xintercept=0, xtile=0;
                else if(xintercept>=(mapwidth<<TILESHIFT)) xintercept=mapwidth<<TILESHIFT, xtile=mapwidth-1;
                xspot=0xffff;
                tilehit=0;
                HitVertBorder();
                break;
            }
            if(yspot>=maparea) break;
            tilehit=((byte *)tilemap)[yspot];
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int32_t xintbuf=xintercept+(xstep>>1);
                    if((xintbuf>>16)!=(xintercept>>16))
                        goto passhoriz;
                    if((word)xintbuf<doorposition[tilehit&0x7f])
                        goto passhoriz;
                    xintercept=xintbuf;
                    yintercept=(ytile<<TILESHIFT)+0x8000;
                    xtile = (short) (xintercept >> TILESHIFT);
                    HitHorizDoor();
                }
                else
                {
                    if(tilehit==64)
                    {
                        if(pwalldir==di_north || pwalldir==di_south)
                        {
                            int32_t xintbuf;
                            int pwallposnorm;
                            int pwallposinv;
                            if(pwalldir==di_north)
                            {
                                pwallposnorm = 64-pwallpos;
                                pwallposinv = pwallpos;
                            }
                            else
                            {
                                pwallposnorm = pwallpos;
                                pwallposinv = 64-pwallpos;
                            }
                            if((pwalldir == di_south && ytile==pwally && ((uint32_t)xintercept>>16)==pwallx)
                                || (pwalldir == di_north && !(ytile==pwally && ((uint32_t)xintercept>>16)==pwallx)))
                            {
                                xintbuf=xintercept+((xstep*pwallposnorm)>>6);
                                if((xintbuf>>16)!=(xintercept>>16))
                                    goto passhoriz;

                                yintercept=(ytile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
                                xintercept=xintbuf;
                                xtile = (short) (xintercept >> TILESHIFT);
                                tilehit=pwalltile;
                                HitHorizWall();
                            }
                            else
                            {
                                xintbuf=xintercept+((xstep*pwallposinv)>>6);
                                if((xintbuf>>16)!=(xintercept>>16))
                                    goto passhoriz;

                                yintercept=(ytile<<TILESHIFT)-(pwallposinv<<10);
                                xintercept=xintbuf;
                                xtile = (short) (xintercept >> TILESHIFT);
                                tilehit=pwalltile;
                                HitHorizWall();
                            }
                        }
                        else
                        {
                            int pwallposi = pwallpos;
                            if(pwalldir==di_west) pwallposi = 64-pwallpos;
                            if((pwalldir==di_east && (word)xintercept<(pwallposi<<10))
                                    || (pwalldir==di_west && (word)xintercept>(pwallposi<<10)))
                            {
                                if(((uint32_t)xintercept>>16)==pwallx && ytile==pwally)
                                {
                                    if((pwalldir==di_east && (int32_t)((word)xintercept)+xstep<(pwallposi<<10))
                                            || (pwalldir==di_west && (int32_t)((word)xintercept)+xstep>(pwallposi<<10)))
                                        goto passhoriz;

                                    if(pwalldir==di_east)
                                        xintercept=(xintercept&0xffff0000)+(pwallposi<<10);
                                    else
                                        xintercept=(xintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
                                    yintercept=yintercept-((ystep*(64-pwallpos))>>6);
                                    ytile = (short) (yintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitVertWall();
                                }
                                else
                                {
                                    texdelta = -(pwallposi<<10);
                                    yintercept=ytile<<TILESHIFT;
                                    xtile = (short) (xintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitHorizWall();
                                }
                            }
                            else
                            {
                                if(((uint32_t)xintercept>>16)==pwallx && ytile==pwally)
                                {
                                    texdelta = -(pwallposi<<10);
                                    yintercept=ytile<<TILESHIFT;
                                    xtile = (short) (xintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitHorizWall();
                                }
                                else
                                {
                                    if((pwalldir==di_east && (int32_t)((word)xintercept)+xstep>(pwallposi<<10))
                                            || (pwalldir==di_west && (int32_t)((word)xintercept)+xstep<(pwallposi<<10)))
                                        goto passhoriz;

                                    if(pwalldir==di_east)
                                        xintercept=(xintercept&0xffff0000)-((64-pwallpos)<<10);
                                    else
                                        xintercept=(xintercept&0xffff0000)+((64-pwallpos)<<10);
                                    yintercept=yintercept-((ystep*pwallpos)>>6);
                                    ytile = (short) (yintercept >> TILESHIFT);
                                    tilehit=pwalltile;
                                    HitVertWall();
                                }
                            }
                        }
                    }
                    else
                    {
                        yintercept=ytile<<TILESHIFT;
                        xtile = (short) (xintercept >> TILESHIFT);
                        HitHorizWall();
                    }
                }
                break;
            }
passhoriz:
            *((byte *)spotvis+yspot)=1;
            ytile+=ytilestep;
            xintercept+=xstep;
            yspot=(word)((((uint32_t)xintercept>>16)<<mapshift)+ytile);
        }
        while(1);
    }
}

// The raycast is done by plat_raycast (the C reference in
// src/host/plat_raycast.c on the host, the GPU on the Jaguar). AsmRefresh
// above is kept as the original for the raycast test (RaycastTest).
static void RaycastPlat (void)
{
    // 4-byte aligned: the GPU reads these (m68k aligns to 2 by default)
    static const byte *hwall[64] __attribute__((aligned(4)));
    static const byte *vwall[64] __attribute__((aligned(4)));
    static const byte *hdoor[MAXDOORS] __attribute__((aligned(4)));
    static const byte *vdoor[MAXDOORS] __attribute__((aligned(4)));
    static plat_raycast_t rc __attribute__((aligned(4)));

    if (!hwall[0])
    {
        for (int i = 0; i < 64; i++)
        {
            hwall[i] = PM_GetTexture(horizwall[i]);
            vwall[i] = PM_GetTexture(vertwall[i]);
        }
    }
    int ndoors = (int) (lastdoorobj - doorobjlist);
    for (int i = 0; i < ndoors; i++)
    {
        int h = DOORWALL, v = DOORWALL+1;
        switch (doorobjlist[i].lock)
        {
            case dr_lock1: case dr_lock2: case dr_lock3: case dr_lock4:
                h = DOORWALL+6; v = DOORWALL+7; break;
            case dr_elevator:
                h = DOORWALL+4; v = DOORWALL+5; break;
            default: break;
        }
        hdoor[i] = PM_GetTexture(h);
        vdoor[i] = PM_GetTexture(v);
    }

    rc.viewx = viewx; rc.viewy = viewy;
    rc.viewsin = viewsin; rc.viewcos = viewcos;
    rc.midangle = midangle;
    rc.focaltx = focaltx; rc.focalty = focalty;
    rc.viewwidth = viewwidth;
    rc.heightnumerator = heightnumerator;
    rc.tilemap = &tilemap[0][0];
    rc.spotvis = &spotvis[0][0];
    rc.finetangent = finetangent;
    rc.pixelangle = pixelangle;
    rc.doorposition = doorposition;
    rc.hwall = hwall; rc.vwall = vwall;
    rc.hdoor = hdoor; rc.vdoor = vdoor;
    rc.hdoorside = PM_GetTexture(DOORWALL+2);
    rc.vdoorside = PM_GetTexture(DOORWALL+3);
    rc.cols = wallcols;
    rc.wallheight = (int32_t *) wallheight;
    rc.min_wallheight = min_wallheight;
    rc.pwall = pwallstate != 0;
    rc.pwallx = pwallx; rc.pwally = pwally;
    rc.pwalldir = pwalldir; rc.pwallpos = pwallpos;
    rc.pwalltile = pwalltile;
    plat_raycast(&rc);
    numwallcols = rc.ncols;
    min_wallheight = rc.min_wallheight;
}

// ---- raycast test ------------------------------------------------------
// Compares plat_raycast (C reference / GPU) with the original AsmRefresh for
// many views around simulated moving pushwalls in the current level.
// Returns the number of differing views; writes a summary to report.

// fewer views on the Jaguar: the 68000 runs the original AsmRefresh
#ifdef JAGUAR
#define RT_CANDS 12
#define RT_POSSTEP 21
#define RT_VIEWS 2
#else
#define RT_CANDS 24
#define RT_POSSTEP 9
#define RT_VIEWS 6
#endif

static uint32_t rt_seed = 12345;
static unsigned rt_rand (unsigned n)
{
    rt_seed = rt_seed * 1103515245u + 12345u;
    return (rt_seed >> 8) % n;
}

int RaycastTest (char *report, int size)
{
    static int32_t ref_wh[MAXVIEWWIDTH];
    static plat_wallcol_t ref_cols[MAXVIEWWIDTH];
    static byte ref_vis[MAPSIZE*MAPSIZE];
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
    int tests = 0, fails = 0, cands = 0, firstfail = -1;
    char what[128] = "";
    int32_t ox = player->x, oy = player->y;
    short oangle = player->angle;

    for (int x = 2; x < MAPSIZE-3 && cands < RT_CANDS; x++)
    for (int y = 2; y < MAPSIZE-3 && cands < RT_CANDS; y++)
    {
        byte tile = tilemap[x][y];
        if (!tile || (tile & 0xc0))
            continue;
        for (int d = 0; d < 4; d++)
        {
            int x1 = x+dx[d], y1 = y+dy[d], x2 = x1+dx[d], y2 = y1+dy[d];
            if (tilemap[x1][y1] || tilemap[x2][y2])
                continue;
            cands++;
            for (int stage = 0; stage < 2; stage++)
            for (int pos = 0; pos < 64; pos += RT_POSSTEP)
            for (int v = 0; v < RT_VIEWS; v++)
            {
                int px = stage ? x1 : x, py = stage ? y1 : y;  // pwallx/y
                byte save0 = tilemap[x][y], save1 = tilemap[x1][y1], save2 = tilemap[x2][y2];
                tilemap[x][y] = stage ? 0 : 64;
                tilemap[px][py] = 64;
                tilemap[px+dx[d]][py+dy[d]] = 64;
                pwallstate = (word) (stage*128 + pos*2 + 1);
                pwallx = px; pwally = py; pwalldir = (byte) d;
                pwallpos = (word) pos; pwalltile = tile;

                // a view on a free tile (or inside the moving block's tiles)
                int tx, ty, tries = 0;
                do {
                    tx = px - 5 + (int) rt_rand(11);
                    ty = py - 5 + (int) rt_rand(11);
                } while ((tx < 1 || ty < 1 || tx > MAPSIZE-2 || ty > MAPSIZE-2
                          || (tilemap[tx][ty] && tilemap[tx][ty] != 64)
                          || (tilemap[tx][ty] & 0x80)) && ++tries < 100);
                // the first view of each position stands in the block's
                // back tile, in the part the block has already left (the
                // case where the player follows the wall)
                int back = v == 0 && pos > 0;
                if (back)
                    tx = px, ty = py, tries = 0;
                if (tries < 100)
                {
                    player->x = ((int32_t) tx << TILESHIFT) + 0x2000 + (int32_t) rt_rand(0xc000);
                    player->y = ((int32_t) ty << TILESHIFT) + 0x2000 + (int32_t) rt_rand(0xc000);
                    if (back)
                    {
                        // halfway into the part that is free: pos/64 of the
                        // tile, on the side the block came from
                        int32_t free = (int32_t) pos << 10, mid = free / 2;
                        if (d == 0) player->y = ((int32_t) (ty + 1) << TILESHIFT) - mid;
                        if (d == 1) player->x = ((int32_t) tx << TILESHIFT) + mid;
                        if (d == 2) player->y = ((int32_t) ty << TILESHIFT) + mid;
                        if (d == 3) player->x = ((int32_t) (tx + 1) << TILESHIFT) - mid;
                    }
                    player->angle = (short) rt_rand(ANGLES);
                    CalcViewVariables();
                    xpartialdown = viewx&(TILEGLOBAL-1);
                    xpartialup = TILEGLOBAL-xpartialdown;
                    ypartialdown = viewy&(TILEGLOBAL-1);
                    ypartialup = TILEGLOBAL-ypartialdown;

                    // the original
                    memset(spotvis, 0, maparea);
                    min_wallheight = viewheight;
                    lastside = -1;
                    // plat_raycast starts each frame from this state; the
                    // original keeps it from the last frame (only matters
                    // when the first column continues a door post)
                    lastintercept = lasttilehit = lasttexture = 0;
                    postsource = NULL;
                    postx = 0;
                    numwallcols = 0;
                    AsmRefresh();
                    ScalePost();
                    int ref_n = numwallcols, ref_min = min_wallheight;
                    memcpy(ref_cols, wallcols, sizeof(wallcols));
                    memcpy(ref_wh, wallheight, viewwidth * sizeof(int32_t));
                    memcpy(ref_vis, spotvis, maparea);

                    // plat_raycast
                    memset(spotvis, 0, maparea);
                    min_wallheight = viewheight;
                    RaycastPlat();
                    plat_gpu_sync();

                    const char *bad = NULL;
                    if (numwallcols != ref_n) bad = "ncols";
                    else if (min_wallheight != ref_min) bad = "minwh";
                    else if (memcmp(ref_wh, wallheight, viewwidth * sizeof(int32_t))) bad = "wallheight";
                    else if (memcmp(ref_vis, spotvis, maparea)) bad = "spotvis";
                    else
                        for (int i = 0; i < ref_n && !bad; i++)
                            if (ref_cols[i].x != wallcols[i].x || ref_cols[i].src != wallcols[i].src
                                || ref_cols[i].h != wallcols[i].h)
                            {
                                static char buf[96];
                                snprintf(buf, sizeof(buf), "cols i%d x%d/%d src%+ld h%d/%d", i,
                                         (int) ref_cols[i].x, (int) wallcols[i].x,
                                         (long) (wallcols[i].src - ref_cols[i].src),
                                         (int) ref_cols[i].h, (int) wallcols[i].h);
                                bad = buf;
                            }
                    if (bad)
                    {
                        if (!fails)
                        {
                            firstfail = tests;
                            snprintf(what, sizeof(what), "%s d%d s%d p%d", bad, d, stage, pos);
                        }
                        fails++;
                    }
                    tests++;
                }
                tilemap[x][y] = save0; tilemap[x1][y1] = save1; tilemap[x2][y2] = save2;
            }
        }
    }
    pwallstate = 0;
    player->x = ox; player->y = oy; player->angle = oangle;
    numwallcols = 0;
    snprintf(report, size, "RAYCAST TEST: %d pushwalls, %d views, %d differ%s%s (first at %d)\n",
             cands, tests, fails, fails ? ": " : "", what, firstfail);
    return fails;
}

/*
====================
=
= WallRefresh
=
====================
*/

#ifdef USE_FLOORCEILINGTEX
static boolean floorcovers;     // view not cleared: the floor covers it
#endif

void WallRefresh (void)
{
    xpartialdown = viewx&(TILEGLOBAL-1);
    xpartialup = TILEGLOBAL-xpartialdown;
    ypartialdown = viewy&(TILEGLOBAL-1);
    ypartialup = TILEGLOBAL-ypartialdown;

    min_wallheight = viewheight;
    RaycastPlat ();
    PROF_MARK(PR_RAY);
#ifdef USE_FLOORCEILINGTEX
    if (floorcovers && !(min_wallheight >> 3))
    {
        // the floor starts at row 1 then: clear the two middle rows (the
        // walls drawn after it cover the rest)
        int half = viewheight / 2;
        plat_clear_view(vbuf + (half - 1) * vbufPitch, vbufPitch, viewwidth,
                        1, vgaCeiling[gamestate.episode*10+mapon], 1, 0x19);
    }
    // before the walls, which cover the pixels it must not draw (so the
    // Jaguar GPU can skip the per-pixel wall test)
    DrawFloorAndCeiling(vbuf, vbufPitch, min_wallheight);
    PROF_MARK(PR_FLOOR);
#endif
    FlushWalls ();
}

void CalcViewVariables()
{
    viewangle = player->angle;
    midangle = viewangle*(FINEANGLES/ANGLES);
    viewsin = sintable[viewangle];
    viewcos = costable[viewangle];
    viewx = player->x - FixedMul(focallength,viewcos);
    viewy = player->y + FixedMul(focallength,viewsin);

    focaltx = (short)(viewx>>TILESHIFT);
    focalty = (short)(viewy>>TILESHIFT);

    viewtx = (short)(player->x >> TILESHIFT);
    viewty = (short)(player->y >> TILESHIFT);
}

//==========================================================================

/*
========================
=
= ThreeDRefresh
=
========================
*/


// the frame waiting to be shown (vl_flippending) was drawn into a
// plat_view_begin buffer: plat_view_show shows it
static byte *viewpending;

void    ThreeDRefresh (void)
{
    byte *screen, *target;
#ifdef WOLF_PROFILE
    uint32_t frame_start = plat_prof_us();
    prof_in3d = 1;
    if (prof_frame)
    {
        prof_acc[PR_TOTAL] += frame_start - prof_frame;
        prof_time += frame_start - prof_frame;
        prof_acc[PR_LOGIC] += frame_start - prof_end;
        prof_logic += frame_start - prof_end;
    }
    prof_frame = frame_start;
    prof_frames++;
    PROF_START();
#endif
//
// clear out the traced array
//
    // show the previous frame first (see the end of this function)
    if (vl_flippending)
    {
#ifdef WOLF_PROFILE
        plat_gpu_sync();
        PROF_MARK(PR_GPUWAIT);
        {
            uint32_t t0 = plat_prof_us();
            screen = screenBuffer->pixels;
            if (viewpending)
                screenBuffer->pixels = viewpending;
#ifndef WOLF_PROFILE_QUIET   // no overlay (PC sampling runs)
            ProfileOverlay();
#endif
            screenBuffer->pixels = screen;
            prof_frame += plat_prof_us() - t0;  // not part of the frame time
            PROF_START();
        }
#endif
        if (viewpending)
        {
            vl_flippending = false;
            plat_view_show();
        }
        else
            VL_Flip();
        PROF_MARK(PR_SHOW);
    }
    viewpending = NULL;

    plat_clear_map(&spotvis[0][0]);
    spotvis[player->tilex][player->tiley] = 1;       // Detect all sprites over player fix
    PROF_MARK(PR_VIS);

    // the 3D view (and what is drawn over it below) may go to a buffer of
    // its own that the platform shows over the screen (Jaguar). Only the 3D
    // view: the status bar, which the game updates during the frame (items
    // are picked up in DrawScaleds), stays in the screen buffer.
    screen = screenBuffer->pixels;
    target = fizzlein ? NULL : plat_view_begin(screen, viewscreenx, viewscreeny,
                                               viewwidth, viewheight);
    vbuf = target ? target : VL_LockSurface(screenBuffer);
    if(vbuf == NULL) return;

    vbuf += screenofs;
    vbufPitch = bufferPitch;

    CalcViewVariables();

//
// follow the walls from there to the right, drawing as we go
//
#ifdef USE_FLOORCEILINGTEX
    floorcovers = FloorCoversView();
#endif
    PROF_MARK(PR_SETUP);
#ifdef USE_FLOORCEILINGTEX
    if (!floorcovers)
#endif
    VGAClearScreen ();
    PROF_MARK(PR_CLEAR);
#if defined(USE_FEATUREFLAGS) && defined(USE_STARSKY)
    if(GetFeatureFlags() & FF_STARSKY)
        DrawStarSky(vbuf, vbufPitch);
#endif

    WallRefresh ();
    PROF_MARK(PR_WALLS);

#if defined(USE_FEATUREFLAGS) && defined(USE_PARALLAX)
    if(GetFeatureFlags() & FF_PARALLAXSKY)
        DrawParallax(vbuf, vbufPitch);
#endif
#if defined(USE_FEATUREFLAGS) && defined(USE_CLOUDSKY)
    if(GetFeatureFlags() & FF_CLOUDSKY)
        DrawClouds(vbuf, vbufPitch, min_wallheight);
#endif

//
// draw all the scaled images
//
    DrawScaleds();                  // draw scaled stuff
    PROF_MARK(PR_SPRITES);

#if defined(USE_FEATUREFLAGS) && defined(USE_RAIN)
    if(GetFeatureFlags() & FF_RAIN)
        DrawRain(vbuf, vbufPitch);
#endif
#if defined(USE_FEATUREFLAGS) && defined(USE_SNOW)
    if(GetFeatureFlags() & FF_SNOW)
        DrawSnow(vbuf, vbufPitch);
#endif

    DrawPlayerWeapon ();    // draw player's hands
    FlushSprites ();
    if (target)
        screenBuffer->pixels = target;  // 2D drawing over the view below
    if (crosshair)
    {
        plat_gpu_sync();
        DrawCrosshair ();
    }
    PROF_MARK(PR_WEAPON);

    if(Keyboard[sc_Tab] && viewsize == 21 && gamestate.weapon != wp_none)
    {
        plat_gpu_sync();
        ShowActStatus();
    }

    VL_UnlockSurface(screenBuffer);
    vbuf = NULL;
    screenBuffer->pixels = screen;
    if (target)
        plat_view_end();

//
// show screen and time last cycle
//

    if (fizzlein)
    {
        plat_gpu_sync();
        FizzleFade(screenBuffer, 0, 0, screenWidth, screenHeight, 20, false);
        fizzlein = false;

        lasttimecount = GetTimeCount();          // don't make a big tic count
    }
    else
    {
#ifndef REMDEBUG
        if (fpscounter)
        {
            fontnumber = 0;
            SETFONTCOLOR(7,127);
            PrintX=4; PrintY=1;
            VWB_Bar(0,0,50,10,bordercol);
            US_PrintSigned(fps);
            US_Print(" fps");
        }
#endif
#ifdef JAGUAR
        // The GPU may still be drawing sprites/weapon: let the 68000 go on
        // with the next tics and show this frame at the start of the next
        // ThreeDRefresh (or at any earlier VL_Flip).
        vl_flippending = true;
        viewpending = target;
        PROF_MARK(PR_FLIP);
#else
#ifdef WOLF_PROFILE
        ProfileOverlay();
        PROF_START();
#endif
        VL_Flip();
        PROF_MARK(PR_FLIP);
#endif
#ifdef WOLF_PROFILE
        if (++prof_n == 16)
        {
            for (int i = 0; i < PR_NUM; i++)
            {
                prof_avg[i] = prof_acc[i] / 16;
                prof_acc[i] = 0;
            }
            prof_n = 0;
        }
        prof_end = plat_prof_us();
        prof_in3d = 0;
#endif
    }

#ifndef REMDEBUG
    if (fpscounter)
    {
        fps_frames++;
        fps_time+=tics;

        if(fps_time>35)
        {
            fps_time-=35;
            fps=fps_frames<<1;
            fps_frames=0;
        }
    }
#endif
}
