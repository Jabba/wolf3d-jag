// ID_VL.C

#include <string.h>
#include "wl_def.h"

// Uncomment the following line, if you get destination out of bounds
// assertion errors and want to ignore them during debugging
//#define IGNORE_BAD_DEST

#ifdef IGNORE_BAD_DEST
#undef assert
#define assert(x) if(!(x)) return
#define assert_ret(x) if(!(x)) return 0
#else
#define assert_ret(x) assert(x)
#endif

static surface_t screenSurface;
static byte      screenPixels[PLAT_SCREENWIDTH * PLAT_SCREENHEIGHT] __attribute__((aligned(8)));

surface_t *screenBuffer = NULL;
surface_t *curSurface = NULL;

boolean	 screenfaded;
unsigned bordercolor;

wlcolor_t palette1[256], palette2[256];
wlcolor_t curpal[256];


#define CASSERT(x) extern int ASSERT_COMPILE[((x) != 0) * 2 - 1];
#define RGB(r, g, b) {(r)*255/63, (g)*255/63, (b)*255/63, 255}

wlcolor_t gamepal[]={
#ifdef SPEAR
    #include "sodpal.inc"
#else
    #include "wolfpal.inc"
#endif
};

CASSERT(lengthof(gamepal) == 256)

//===========================================================================


/*
=======================
=
= VL_Shutdown
=
=======================
*/

void	VL_Shutdown (void)
{
	//VL_SetTextMode ();
}


/*
=======================
=
= VL_SetVGAPlaneMode
=
=======================
*/

void	VL_SetVGAPlaneMode (void)
{
    screenSurface.w = PLAT_SCREENWIDTH;
    screenSurface.h = PLAT_SCREENHEIGHT;
    screenSurface.pitch = PLAT_SCREENWIDTH;
    screenSurface.pixels = screenPixels;
    memset(screenPixels, 0, sizeof(screenPixels));

    memcpy(curpal, gamepal, sizeof(wlcolor_t) * 256);
    plat_set_palette(curpal);

    screenBuffer = &screenSurface;
    curSurface = screenBuffer;

    pixelangle = (short *) malloc(screenWidth * sizeof(short));
    CHECKMALLOCRESULT(pixelangle);
    wallheight = (int *) malloc(screenWidth * sizeof(int));
    CHECKMALLOCRESULT(wallheight);
}

surface_t *VL_CreateSurface (int width, int height)
{
    surface_t *surf = (surface_t *) malloc(sizeof(surface_t));
    CHECKMALLOCRESULT(surf);
    surf->w = width;
    surf->h = height;
    surf->pitch = width;
    surf->pixels = (byte *) calloc(width, height);
    CHECKMALLOCRESULT(surf->pixels);
    return surf;
}

void VL_FreeSurface (surface_t *surface)
{
    if (!surface)
        return;
    free(surface->pixels);
    free(surface);
}

void VL_ClearScreen(int color)
{
    memset(curSurface->pixels, color, curSurface->pitch * curSurface->h);
}

/*
=============================================================================

						PALETTE OPS

		To avoid snow, do a WaitVBL BEFORE calling these

=============================================================================
*/

/*
=================
=
= VL_ConvertPalette
=
=================
*/

void VL_ConvertPalette(byte *srcpal, wlcolor_t *destpal, int numColors)
{
    for(int i=0; i<numColors; i++)
    {
        destpal[i].r = *srcpal++ * 255 / 63;
        destpal[i].g = *srcpal++ * 255 / 63;
        destpal[i].b = *srcpal++ * 255 / 63;
    }
}

/*
=================
=
= VL_FillPalette
=
=================
*/

void VL_FillPalette (int red, int green, int blue)
{
    int i;
    wlcolor_t pal[256];

    for(i=0; i<256; i++)
    {
        pal[i].r = red;
        pal[i].g = green;
        pal[i].b = blue;
    }

    VL_SetPalette(pal, true);
}

//===========================================================================

/*
=================
=
= VL_GetColor
=
=================
*/

void VL_GetColor	(int color, int *red, int *green, int *blue)
{
    wlcolor_t *col = &curpal[color];
    *red = col->r;
    *green = col->g;
    *blue = col->b;
}

//===========================================================================

/*
 =================
 =
 = VL_Flip
 = For SDL2
 =
 =================
 */

// Work buffer for FizzleFade: starts as the image on display
// (plat_read_screen) and gets the new image pixel by pixel.
byte vl_shown[PLAT_SCREENWIDTH * PLAT_SCREENHEIGHT] __attribute__((aligned(8)));

void VL_Present(const byte *pixels)
{
    plat_present(pixels);
}

boolean vl_flippending;

void VL_Flip(void)
{
   vl_flippending = false;
   VL_Present(screenBuffer->pixels);
}

//===========================================================================

/*
=================
=
= VL_SetPalette
=
=================
*/

void VL_SetPalette (wlcolor_t *palette, boolean forceupdate)
{
    memcpy(curpal, palette, sizeof(wlcolor_t) * 256);
    plat_set_palette(curpal);

    if(forceupdate)
        VL_Present(curSurface->pixels);
}


//===========================================================================

/*
=================
=
= VL_GetPalette
=
=================
*/

void VL_GetPalette (wlcolor_t *palette)
{
    memcpy(palette, curpal, sizeof(wlcolor_t) * 256);
}


//===========================================================================

/*
=================
=
= VL_FadeOut
=
= Fades the current palette to the given color in the given number of steps
=
=================
*/

// wolf3d-jag: fade_tab[255 + d] = d * i / steps for d = -255..255, made
// with additions: the fades did 768 32-bit multiplies and divisions per
// step, which are library calls on the 68000 (a fade took 2-3 s there)
static int16_t fade_tab[511];

static void FadeTable (int i, int steps)
{
    int d, q = 0, r = 0;
    fade_tab[255] = 0;
    for (d = 1; d <= 255; d++)
    {
        r += i;
        while (r >= steps)
        {
            r -= steps;
            q++;
        }
        fade_tab[255 + d] = q;
        fade_tab[255 - d] = -q;     // C division truncates towards zero
    }
}

void VL_FadeOut (int start, int end, int red, int green, int blue, int steps)
{
	int		    i,j,orig,delta;
	wlcolor_t   *origptr, *newptr;

    red = red * 255 / 63;
    green = green * 255 / 63;
    blue = blue * 255 / 63;

	VL_WaitVBL(1);
	VL_GetPalette(palette1);
	memcpy(palette2, palette1, sizeof(wlcolor_t) * 256);

//
// fade through intermediate frames
//
	for (i=0;i<steps;i++)
	{
		origptr = &palette1[start];
		newptr = &palette2[start];
		FadeTable(i, steps);
		for (j=start;j<=end;j++)
		{
			orig = origptr->r;
			delta = red-orig;
			newptr->r = orig + fade_tab[255 + delta];
			orig = origptr->g;
			delta = green-orig;
			newptr->g = orig + fade_tab[255 + delta];
			orig = origptr->b;
			delta = blue-orig;
			newptr->b = orig + fade_tab[255 + delta];
			origptr++;
			newptr++;
		}

		VL_SetPalette (palette2, true);
	}

//
// final color
//
	VL_FillPalette (red,green,blue);

	screenfaded = true;
}


/*
=================
=
= VL_FadeIn
=
=================
*/

void VL_FadeIn (int start, int end, wlcolor_t *palette, int steps)
{
	int i,j,delta;

	VL_WaitVBL(1);
	VL_GetPalette(palette1);
	memcpy(palette2, palette1, sizeof(wlcolor_t) * 256);

//
// fade through intermediate frames
//
	for (i=0;i<steps;i++)
	{
		FadeTable(i, steps);
		for (j=start;j<=end;j++)
		{
			delta = palette[j].r-palette1[j].r;
			palette2[j].r = palette1[j].r + fade_tab[255 + delta];
			delta = palette[j].g-palette1[j].g;
			palette2[j].g = palette1[j].g + fade_tab[255 + delta];
			delta = palette[j].b-palette1[j].b;
			palette2[j].b = palette1[j].b + fade_tab[255 + delta];
		}

		VL_SetPalette(palette2, true);
	}

//
// final color
//
	VL_SetPalette (palette, true);
	screenfaded = false;
}

/*
=============================================================================

							PIXEL OPS

=============================================================================
*/

/*
=================
=
= VL_Plot
=
=================
*/

void VL_Plot (int x, int y, int color)
{
    byte *ptr;

    assert(x >= 0 && (unsigned) x < screenWidth
            && y >= 0 && (unsigned) y < screenHeight
            && "VL_Plot: Pixel out of bounds!");

    ptr = VL_LockSurfaceRect(curSurface, x, y, 1, 1);
    if(ptr == NULL) return;

    ptr[y * curPitch + x] = color;

    VL_UnlockSurface(curSurface);
}

/*
=================
=
= VL_GetPixel
=
=================
*/

byte VL_GetPixel (int x, int y)
{
    byte *ptr;
    byte col;

    assert_ret(x >= 0 && (unsigned) x < screenWidth
            && y >= 0 && (unsigned) y < screenHeight
            && "VL_GetPixel: Pixel out of bounds!");

    ptr = VL_LockSurface(curSurface);
    if(ptr == NULL) return 0;

    col = ((byte *) curSurface->pixels)[y * curPitch + x];

    VL_UnlockSurface(curSurface);

    return col;
}


/*
=================
=
= VL_Hlin
=
=================
*/

void VL_Hlin (unsigned x, unsigned y, unsigned width, int color)
{
    byte *ptr;

    assert(x >= 0 && x + width <= screenWidth
            && y >= 0 && y < screenHeight
            && "VL_Hlin: Destination rectangle out of bounds!");

    ptr = VL_LockSurfaceRect(curSurface, x, y, width, 1);
    if(ptr == NULL) return;

    memset(ptr + y * curPitch + x, color, width);

    VL_UnlockSurface(curSurface);
}


/*
=================
=
= VL_Vlin
=
=================
*/

void VL_Vlin (int x, int y, int height, int color)
{
	byte *ptr;

	assert(x >= 0 && (unsigned) x < screenWidth
			&& y >= 0 && (unsigned) y + height <= screenHeight
			&& "VL_Vlin: Destination rectangle out of bounds!");

	ptr = VL_LockSurfaceRect(curSurface, x, y, 1, height);
	if(ptr == NULL) return;

	ptr += y * curPitch + x;

	while (height--)
	{
		*ptr = color;
		ptr += curPitch;
	}

	VL_UnlockSurface(curSurface);
}


/*
=================
=
= VL_Bar
=
=================
*/

void VL_BarScaledCoord (int scx, int scy, int scwidth, int scheight, int color)
{
	byte *ptr;

	assert(scx >= 0 && (unsigned) scx + scwidth <= screenWidth
			&& scy >= 0 && (unsigned) scy + scheight <= screenHeight
			&& "VL_BarScaledCoord: Destination rectangle out of bounds!");

	ptr = VL_LockSurfaceRect(curSurface, scx, scy, scwidth, scheight);
	if(ptr == NULL) return;

	ptr += scy * curPitch + scx;

	while (scheight--)
	{
		memset(ptr, color, scwidth);
		ptr += curPitch;
	}
	VL_UnlockSurface(curSurface);
}

/*
============================================================================

							MEMORY OPS

============================================================================
*/

/*
=================
=
= VL_MemToLatch
=
=================
*/

// wolf3d-jag: a planar picture (plane p holds the columns p, p+4, ...) to
// a linear buffer, with row pointers: the index arithmetic of the loops it
// replaces did 32-bit multiplies per pixel (library calls on the 68000)
void VL_PlanarToLinear(const byte *source, int width, int height,
    byte *dest, unsigned pitch)
{
    int qw = width >> 2;
    for(int j = 0; j < height; j++, dest += pitch)
    {
        for(int p = 0; p < 4; p++)
        {
            const byte *s = source + p * qw * height + j * qw;
            for(int i = p; i < width; i += 4)
                dest[i] = *s++;
        }
    }
}

void VL_MemToLatch(byte *source, int width, int height,
    surface_t *destSurface, int x, int y)
{
    byte *ptr;
    int xsrc, ysrc, pitch;

    assert(x >= 0 && (unsigned) x + width <= screenWidth
            && y >= 0 && (unsigned) y + height <= screenHeight
            && "VL_MemToLatch: Destination rectangle out of bounds!");

    ptr = VL_LockSurface(destSurface);
    if(ptr == NULL) return;

    pitch = destSurface->pitch;
    ptr += y * pitch + x;
    VL_PlanarToLinear(source, width, height, ptr, pitch);
    (void) xsrc; (void) ysrc;
    VL_UnlockSurface(destSurface);
}

//===========================================================================


/*
=================
=
= VL_MemToScreenScaledCoord
=
= Draws a block of data to the screen with scaling according to scaleFactor.
=
=================
*/

void VL_MemToScreenScaledCoord (byte *source, int width, int height, int destx, int desty)
{
    byte *ptr;
    int i, j, sci, scj;
    unsigned m, n;

    assert(destx >= 0 && destx + width * scaleFactor <= screenWidth
            && desty >= 0 && desty + height * scaleFactor <= screenHeight
            && "VL_MemToScreenScaledCoord: Destination rectangle out of bounds!");

    ptr = VL_LockSurfaceRect(curSurface, destx, desty, width * scaleFactor, height * scaleFactor);
    if(ptr == NULL) return;

    if(scaleFactor == 1)
        VL_PlanarToLinear(source, width, height, ptr + desty * curPitch + destx, curPitch);
    else
    for(j = 0, scj = 0; j < height; j++, scj += scaleFactor)
    {
        for(i = 0, sci = 0; i < width; i++, sci += scaleFactor)
        {
            byte col = source[(j * (width >> 2) + (i >> 2)) + (i & 3) * (width >> 2) * height];
            for(m = 0; m < scaleFactor; m++)
            {
                for(n = 0; n < scaleFactor; n++)
                {
                    ptr[(scj + m + desty) * curPitch + sci + n + destx] = col;
                }
            }
        }
    }
    VL_UnlockSurface(curSurface);
}

/*
=================
=
= VL_MemToScreenScaledCoord
=
= Draws a part of a block of data to the screen.
= The block has the size origwidth*origheight.
= The part at (srcx, srcy) has the size width*height
= and will be painted to (destx, desty) with scaling according to scaleFactor.
=
=================
*/

void VL_MemToScreenPartScaledCoord (byte *source, int origwidth, int origheight, int srcx, int srcy,
                                int destx, int desty, int width, int height)
{
    byte *ptr;
    int i, j, sci, scj;
    unsigned m, n;

    assert(destx >= 0 && destx + width * scaleFactor <= screenWidth
            && desty >= 0 && desty + height * scaleFactor <= screenHeight
            && "VL_MemToScreenScaledCoord: Destination rectangle out of bounds!");

    ptr = VL_LockSurfaceRect(curSurface, destx, desty, width * scaleFactor, height * scaleFactor);
    if(ptr == NULL) return;

    for(j = 0, scj = 0; j < height; j++, scj += scaleFactor)
    {
        for(i = 0, sci = 0; i < width; i++, sci += scaleFactor)
        {
            byte col = source[((j + srcy) * (origwidth >> 2) + ((i + srcx) >>2 ))
                + ((i + srcx) & 3) * (origwidth >> 2) * origheight];

            for(m = 0; m < scaleFactor; m++)
            {
                for(n = 0; n < scaleFactor; n++)
                {
                    ptr[(scj + m + desty) * curPitch + sci + n + destx] = col;
                }
            }
        }
    }
    VL_UnlockSurface(curSurface);
}

//==========================================================================

/*
=================
=
= VL_LatchToScreen
=
=================
*/

void VL_LatchToScreenScaledCoord(surface_t *source, int xsrc, int ysrc,
    int width, int height, int scxdest, int scydest)
{
	assert(scxdest >= 0 && scxdest + width * scaleFactor <= screenWidth
			&& scydest >= 0 && scydest + height * scaleFactor <= screenHeight
			&& "VL_LatchToScreenScaledCoord: Destination rectangle out of bounds!");

    {
        byte *src, *dest;
        unsigned srcPitch;
        int i, j, sci, scj;
        unsigned m, n;

        src = VL_LockSurface(source);
        if(src == NULL) return;

        srcPitch = source->pitch;

        dest = VL_LockSurfaceRect(curSurface, scxdest, scydest, width * scaleFactor, height * scaleFactor);
        if(dest == NULL) return;

        if(scaleFactor == 1)
        {
            // one row at a time: byte stores may alias curPitch, which made
            // the loop below redo a 32-bit multiply for every pixel
            unsigned pitch = curPitch;
            src += ysrc * srcPitch + xsrc;
            dest += scydest * pitch + scxdest;
            for(j = 0; j < height; j++, src += srcPitch, dest += pitch)
                memcpy(dest, src, width);
        }
        else
        for(j = 0, scj = 0; j < height; j++, scj += scaleFactor)
        {
            for(i = 0, sci = 0; i < width; i++, sci += scaleFactor)
            {
                byte col = src[(ysrc + j)*srcPitch + xsrc + i];
                for(m = 0; m < scaleFactor; m++)
                {
                    for(n = 0; n < scaleFactor; n++)
                    {
                        dest[(scydest + scj + m) * curPitch + scxdest + sci + n] = col;
                    }
                }
            }
        }
        VL_UnlockSurface(curSurface);
        VL_UnlockSurface(source);
    }
}

//===========================================================================

/*
=================
=
= VL_ScreenToScreen
=
=================
*/

void VL_ScreenToScreen (surface_t *source, surface_t *dest)
{
    for (int y = 0; y < source->h && y < dest->h; y++)
        memcpy(dest->pixels + y * dest->pitch, source->pixels + y * source->pitch,
               source->w < dest->w ? source->w : dest->w);
}
