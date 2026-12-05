// ID_VL.H

// wolf compatability

void Quit (const char *error,...);

//===========================================================================

#define CHARWIDTH		2
#define TILEWIDTH		4

//===========================================================================

// 8-bit indexed drawing surface (screen buffer or latch pic)
typedef struct
{
    int   w, h, pitch;
    byte *pixels;
} surface_t;

extern surface_t *screenBuffer, *curSurface;

// The port always renders at the original resolution.
#define screenWidth     PLAT_SCREENWIDTH
#define screenHeight    PLAT_SCREENHEIGHT
#define scaleFactor     1u
#define bufferPitch     PLAT_SCREENWIDTH
#define curPitch        ((unsigned) curSurface->pitch)

extern	boolean  screenfaded;
extern	unsigned bordercolor;

extern wlcolor_t gamepal[256];
extern wlcolor_t curpal[256];

//===========================================================================

//
// VGA hardware routines
//

#define VL_WaitVBL(a) plat_delay_ms((a)*8)

void VL_SetVGAPlaneMode (void);
void VL_SetTextMode (void);
void VL_Shutdown (void);

void VL_ConvertPalette(byte *srcpal, wlcolor_t *destpal, int numColors);
void VL_FillPalette (int red, int green, int blue);
void VL_GetColor    (int color, int *red, int *green, int *blue);
void VL_SetPalette  (wlcolor_t *palette, boolean forceupdate);
void VL_GetPalette  (wlcolor_t *palette);
void VL_FadeOut     (int start, int end, int red, int green, int blue, int steps);
void VL_FadeIn      (int start, int end, wlcolor_t *palette, int steps);

surface_t *VL_CreateSurface (int width, int height);
void       VL_FreeSurface   (surface_t *surface);
void       VL_Flip          (void);
void       VL_Present       (const byte *pixels);
extern byte vl_shown[PLAT_SCREENWIDTH * PLAT_SCREENHEIGHT];

// waits for asynchronous (GPU) drawing into the surface first
// (plat_screen_lock): the caller may touch the view
static inline byte *VL_LockSurface(surface_t *surface)
{
    plat_screen_lock(surface->pixels, 0, 0, PLAT_SCREENWIDTH, PLAT_SCREENHEIGHT);
    return surface->pixels;
}

// the same, for code that only touches the rectangle x, y, w, h (the
// status bar does not need the newest 3D view in the screen buffer)
static inline byte *VL_LockSurfaceRect(surface_t *surface, int x, int y, int w, int h)
{
    plat_screen_lock(surface->pixels, x, y, w, h);
    return surface->pixels;
}

// set by ThreeDRefresh when the frame it drew is to be shown at the start of
// the next one (the Jaguar GPU finishes it meanwhile); cleared by VL_Flip
extern boolean vl_flippending;
static inline void VL_UnlockSurface(surface_t *surface) { (void) surface; }

byte VL_GetPixel        (int x, int y);
void VL_Plot            (int x, int y, int color);
void VL_Hlin            (unsigned x, unsigned y, unsigned width, int color);
void VL_Vlin            (int x, int y, int height, int color);
void VL_BarScaledCoord  (int scx, int scy, int scwidth, int scheight, int color);
static inline void VL_Bar (int x, int y, int width, int height, int color)
{
    VL_BarScaledCoord(scaleFactor*x, scaleFactor*y,
        scaleFactor*width, scaleFactor*height, color);
}
void VL_ClearScreen(int color);

void VL_MungePic                (byte *source, unsigned width, unsigned height);
void VL_DrawPicBare             (int x, int y, byte *pic, int width, int height);
void VL_PlanarToLinear(const byte *source, int width, int height, byte *dest, unsigned pitch);
void VL_MemToLatch              (byte *source, int width, int height,
                                    surface_t *destSurface, int x, int y);
void VL_ScreenToScreen          (surface_t *source, surface_t *dest);
void VL_MemToScreenScaledCoord  (byte *source, int width, int height, int scx, int scy);
void VL_MemToScreenPartScaledCoord (byte *source, int origwidth, int origheight,
                                    int srcx, int srcy, int destx, int desty,
                                    int width, int height);

static inline void VL_MemToScreen (byte *source, int width, int height, int x, int y)
{
    VL_MemToScreenScaledCoord(source, width, height,
        scaleFactor*x, scaleFactor*y);
}

void VL_MaskedToScreen (byte *source, int width, int height, int x, int y);

void VL_LatchToScreenScaledCoord (surface_t *source, int xsrc, int ysrc,
    int width, int height, int scxdest, int scydest);

static inline void VL_LatchToScreen (surface_t *source, int xsrc, int ysrc,
    int width, int height, int xdest, int ydest)
{
    VL_LatchToScreenScaledCoord(source,xsrc,ysrc,width,height,
        scaleFactor*xdest,scaleFactor*ydest);
}
static inline void VL_LatchWholeToScreenScaledCoord (surface_t *source, int scx, int scy)
{
    VL_LatchToScreenScaledCoord(source,0,0,source->w,source->h,scx,scy);
}
static inline void VL_LatchWholeToScreen (surface_t *source, int x, int y)
{
    VL_LatchToScreenScaledCoord(source,0,0,source->w,source->h,
        scaleFactor*x,scaleFactor*y);
}
