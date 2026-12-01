// wl_mathtab.c: the floating-point table calculations of BuildTables() and
// CalcProjection() (moved here unchanged from wl_main.c).
//
// The game normally uses tables generated from this code on the build host
// by tools/mktables.c (WOLF_GEN_TABLES): the Jaguar has no FPU (soft-float
// took seconds at startup) and its libm may round differently from the x86
// reference. Builds without WOLF_GEN_TABLES compute them at run time.
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wl_def.h"
#include "wl_mathtab.h"

static const float radtoint = (float)(FINEANGLES/2/PI);

void MT_CalcTrig (int32_t *finetangent, fixed *sintable)
{
    //
    // calculate fine tangents
    //

    int i;
    for(i=0;i<FINEANGLES/8;i++)
    {
        double tang=tan((i+0.5)/radtoint);
        finetangent[i]=(int32_t)(tang*GLOBAL1);
        finetangent[FINEANGLES/4-1-i]=(int32_t)((1/tang)*GLOBAL1);
    }

    //
    // costable overlays sintable with a quarter phase shift
    // ANGLES is assumed to be divisable by four
    //

    float angle=0;
    float anglestep=(float)(PI/2/ANGLEQUAD);
    for(i=0; i<ANGLEQUAD; i++)
    {
        fixed value=(int32_t)(GLOBAL1*sin(angle));
        sintable[i]=sintable[i+ANGLES]=sintable[ANGLES/2-i]=value;
        sintable[ANGLES-i]=sintable[ANGLES/2+i]=-value;
        angle+=anglestep;
    }
    sintable[ANGLEQUAD] = 65536;
    sintable[3*ANGLEQUAD] = -65536;
}

void MT_CalcProjection (int viewwidth, int32_t focal, short *pixelangle, fixed *scale)
{
    int     i;
    int    intang;
    float   angle;
    double  tang;
    int     halfview;
    double  facedist;

    facedist = focal+MINDIST;
    halfview = viewwidth/2;                                 // half view in pixels

    //
    // calculate scale value for vertical height calculations
    // and sprite x calculations
    //
    *scale = (fixed) (halfview*facedist/(MT_VIEWGLOBAL/2));

    //
    // calculate the angle offset from view angle of each pixel's ray
    //

    for (i=0;i<halfview;i++)
    {
        // start 1/2 pixel over, so viewangle bisects two middle pixels
        tang = (int32_t)i*MT_VIEWGLOBAL/viewwidth/facedist;
        angle = (float) atan(tang);
        intang = (int) (angle*radtoint);
        pixelangle[halfview-1-i] = intang;
        pixelangle[halfview+i] = -intang;
    }
}
