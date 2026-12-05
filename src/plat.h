/* plat.h: the interface between the game code and a platform backend.
 *
 * The game code (id_*.c, wl_*.c) uses only this header for video, timing,
 * input, sound and data files. Backends:
 *   src/host/plat_sdl.c       Linux/SDL2 (window, keyboard, audio)
 *   src/host/plat_headless.c  no I/O, virtual clock; for demo checksums
 *   src/jag/...               Atari Jaguar (steps 06-09, 13)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef PLAT_H
#define PLAT_H

#include <stdint.h>

#define PLAT_SCREENWIDTH   320
#define PLAT_SCREENHEIGHT  200

/* 8-bit RGB palette entry (a is unused; keeps the layout of SDL_Color). */
typedef struct
{
    uint8_t r, g, b, a;
} wlcolor_t;

/* ---- lifecycle ------------------------------------------------------- */

/* First thing in main(), before the command line and data files are looked
 * at (the Jaguar opens its ROM asset pack here). */
void     plat_early_init(void);
void     plat_init(void);
void     plat_shutdown(void);
void     plat_debug_print(const char *s);
/* Show the result of a demo test ROM and stop (JAG_DEMOTEST builds). */
void     plat_demotest_report(const char *text) __attribute__((noreturn));
/* End the program; msg (may be NULL/empty) is an error to show. */
void     plat_exit(int code, const char *msg) __attribute__((noreturn));

/* ---- video ------------------------------------------------------------ */

/* Show a 320x200 8-bit indexed image (pitch 320) with the current palette. */
void     plat_present(const uint8_t *pixels);
/* Copy the image currently on display (as last passed to plat_present). */
void     plat_read_screen(uint8_t *pixels);

/* The 3D view straight to the display (Jaguar: a second Object Processor
 * bitmap over the screen, no copy). plat_view_begin: a buffer laid out like
 * the screen to draw the next 3D frame's rectangle x, y, w, h into, or NULL
 * (then draw into the screen as usual). plat_view_show: show screen with
 * that rectangle over it. plat_screen_lock: the game is about to use the
 * rectangle x, y, w, h of buffer p (VL_LockSurface): waits for asynchronous
 * drawing into p, and if p is the screen and the rectangle overlaps the
 * view, the view rectangle gets the newest 3D frame first.
 * Host: NULL / plat_gpu_sync. */
uint8_t *plat_view_begin(const uint8_t *screen, int x, int y, int w, int h);
void     plat_view_end(void);       /* the frame begun is complete */
void     plat_view_show(void);
void     plat_screen_lock(const uint8_t *p, int x, int y, int w, int h);
/* Set all 256 palette entries; takes effect on the next plat_present(). */
void     plat_set_palette(const wlcolor_t *pal);

/* Bytes of RAM still available to malloc (0 if unknown). */
uint32_t plat_free_ram(void);

/* ---- 3D view: wall columns ----------------------------------------------- */

/* One textured wall column: screen column x, 64-byte texture column src,
 * wall height h (wallheight[] units, 8 per pixel). */
typedef struct
{
    int32_t        x;
    const uint8_t *src;
    int32_t        h;
} plat_wallcol_t;

/* Draw wall columns into the view (vbuf = top left of the view). Host: C
 * (src/host/plat_walls.c, the reference); Jaguar: the GPU. */
void     plat_draw_walls(const plat_wallcol_t *cols, int n, uint8_t *vbuf,
                         int pitch, int viewheight);

/* Raycast of the 3D view (Wolf4SDL's AsmRefresh + Hit* + CalcHeight),
 * including a moving pushwall. Inputs are the view and the level
 * tables; outputs are the wall column table (one entry per column, as
 * ScalePost records them), wallheight[], the spotvis marks and
 * min_wallheight. Map size is fixed at 64x64. Host: C (src/host/
 * plat_raycast.c, the reference); Jaguar: the GPU. All fields are 32 bits
 * wide so the GPU can read the block directly. */
typedef struct
{
    int32_t viewx, viewy, viewsin, viewcos;
    int32_t midangle, focaltx, focalty, viewwidth, heightnumerator;
    const uint8_t  *tilemap;            /* [64][64] */
    uint8_t        *spotvis;            /* [64][64] */
    const int32_t  *finetangent;        /* [900] */
    const int16_t  *pixelangle;         /* [viewwidth] */
    const uint16_t *doorposition;       /* [doors] */
    const uint8_t *const *hwall;        /* [64] texture page per wall tile */
    const uint8_t *const *vwall;        /* [64] */
    const uint8_t *const *hdoor;        /* [doors] door texture pages */
    const uint8_t *const *vdoor;        /* [doors] */
    const uint8_t  *hdoorside, *vdoorside;  /* door frame pages */
    plat_wallcol_t *cols;               /* out: [viewwidth] */
    int32_t        *wallheight;         /* out: [viewwidth] */
    int32_t         ncols;              /* out */
    int32_t         min_wallheight;     /* in/out */
    /* moving pushwall (pwall != 0): tile 64 in tilemap is the moving block */
    int32_t pwall, pwallx, pwally, pwalldir, pwallpos, pwalltile;
} plat_raycast_t;

void     plat_raycast(plat_raycast_t *r);
/* The C version (also linked into the Jaguar build for comparison). */
void     plat_raycast_c(plat_raycast_t *r);

/* One sprite column: screen column x, the sprite (t_compshape page), its
 * post list for this column (cline), and the scale (pixheight, upperedge
 * as in ScaleShape). Drawn strictly in order (later columns overwrite). */
typedef struct
{
    int32_t        x;
    const uint8_t *shape;
    const uint8_t *cline;
    int32_t        pixheight;
    int32_t        upperedge;
} plat_spritecol_t;

void     plat_draw_sprites(const plat_spritecol_t *cols, int n, uint8_t *vbuf,
                           int pitch, int viewheight);

/* One scaled sprite (Wolf4SDL's ScaleShape / SimpleScaleShape): actx =
 * xcenter - scale, the t_compshape, pixheight = scale * SPRITESCALEFACTOR,
 * upperedge = viewheight/2 - scale, and maxwall: a column is drawn only if
 * wallheight[x] <= maxwall (INT32_MAX: always). Drawn in order. */
typedef struct
{
    int32_t        actx;
    const uint8_t *shape;
    int32_t        pixheight;
    int32_t        upperedge;
    int32_t        maxwall;
} plat_shape_t;

void     plat_draw_shapes(const plat_shape_t *s, int n, const int32_t *wallheight,
                          int viewwidth, uint8_t *vbuf, int pitch, int viewheight);

/* Textured floor and ceiling (Wolf4SDL's DrawFloorAndCeiling, by DarkOne;
 * USE_FLOORCEILINGTEX). Draws the rows below and above the walls: for each
 * pixel not covered by a wall (wallheight[x] >> 3 <= row), the map tile under
 * it gives plane[tile] = ceiling page << 8 | floor page (0 = not drawn) and
 * textures[page] the 64x64 texture. Host: C (src/host/plat_floor.c, the
 * reference); Jaguar: the GPU. Called before the walls are drawn (pixels
 * the walls cover may be written too). All fields are 32 bits wide. */
typedef struct
{
    uint8_t        *vbuf;               /* top left of the view */
    int32_t         pitch, viewwidth, viewheight, min_wallheight;
    const int32_t  *wallheight;         /* [viewwidth] */
    int32_t         viewx, viewy, viewsin, viewcos, heightnumerator;
    const uint16_t *plane;              /* [64][64] map plane 2, by y then x */
    const uint8_t *const *textures;     /* [256] */
    const int32_t  *rows;               /* Jaguar: [y] dist, tex_step (set by
                                           plat_draw_floor) */
    int32_t         uniform;            /* plane value if the same for every
                                           tile, else 0 (a faster path) */
} plat_floor_t;

void     plat_draw_floor(const plat_floor_t *f);
/* The C version (also linked into the Jaguar build for comparison). */
void     plat_draw_floor_c(const plat_floor_t *f);

/* Wait until drawing started by plat_draw_walls/plat_draw_sprites has
 * finished (they may return before the image is complete: on the Jaguar
 * the GPU draws while the 68000 continues). Needed before the 68000 reads
 * or writes the 3D view; plat_present, plat_read_screen and plat_fill do it
 * themselves. Host: nothing to do. */
void     plat_gpu_sync(void);

/* Fill a w x h rectangle (pitch bytes per line) with one colour. */
void     plat_fill(uint8_t *dst, int pitch, int w, int h, uint8_t color);

/* Clear a 64 x 64 byte map (the visibility map) to 0. Jaguar: the Blitter
 * when map is 8-byte aligned. Returns when done. */
void     plat_clear_map(uint8_t *map);

/* Clear the 3D view: h1 rows of colour c1, then h2 rows of c2. May return
 * before it is done (Jaguar: the Blitter, while the GPU raycasts); drawing
 * into the view (plat_draw_*, plat_gpu_sync) waits for it. */
void     plat_clear_view(uint8_t *dst, int pitch, int w, int h1, uint8_t c1,
                         int h2, uint8_t c2);

/* ---- time ------------------------------------------------------------- */

/* Time in milliseconds since plat_init(). */
uint32_t plat_time_ms(void);
/* Time in 70 Hz tics since plat_init(); always plat_time_ms() * 7 / 100. */
uint32_t plat_timecount(void);
/* Free-running microsecond clock for profiling (may wrap; 0 if none). */
uint32_t plat_prof_us(void);
/* Wait (at least) ms milliseconds. */
void     plat_delay_ms(int ms);

/* ---- input ------------------------------------------------------------ */

enum
{
    PLAT_EV_NONE,
    PLAT_EV_KEYDOWN,     /* scan = PC set-1 scan code (sc_* in id_in.h) */
    PLAT_EV_KEYUP,
    PLAT_EV_QUIT
};

typedef struct
{
    int type;
    int scan;
    int ascii;           /* KEYDOWN: typed character (with shift), or 0 */
} plat_event_t;

/* Returns 0 when no event is pending. */
int      plat_poll_event(plat_event_t *ev);

/* ---- digitized sound -------------------------------------------------- */

/* channels 0-3: digitized sounds; 4: AdLib sound effects (as PCM) */
#define PLAT_SFX_CHANNELS 5

/* Play unsigned 8-bit mono PCM at `rate` Hz on a channel; volumes 0..15. */
void     plat_sfx_play(int chan, const uint8_t *pcm, int len, int rate,
                       int lvol, int rvol);
/* The same for signed 16-bit PCM (native byte order, 2-byte aligned). */
void     plat_sfx_play16(int chan, const int16_t *pcm, int len, int rate,
                         int lvol, int rvol);
void     plat_sfx_set_volume(int chan, int lvol, int rvol);
void     plat_sfx_stop(int chan);
int      plat_sfx_playing(int chan);

/* ---- music ------------------------------------------------------------ */

/* IMA ADPCM, mono, 7042 Hz, 4 bits per sample (high nibble first); see
 * docs/PAKFORMAT.md (MUSICPCM). Plays `nsamples` from sample `pos` on, with
 * the decoder state (pred, index) of that position, and loops from sample 0
 * with state (0, 0). */
#define PLAT_MUSIC_RATE 7042
void     plat_music_play(const uint8_t *adpcm, uint32_t nsamples,
                         uint32_t pos, int pred, int index);
/* Stops the music; returns the sample position it had reached. */
uint32_t plat_music_stop(void);
void     plat_music_volume(int vol);      /* 0..16 */

/* ---- save data -------------------------------------------------------- */

/* Non-volatile memory: the cartridge EEPROM (64 x 16-bit words) on the
 * Jaguar, a file on the host (WOLF_NVRAM, or ~/.wolf3d-jag/nvram.bin for
 * the SDL build; memory only for the headless build without WOLF_NVRAM).
 * Writes are slow and wear the chip: write only words that changed. */
#define PLAT_NVRAM_WORDS 64
int      plat_nvram_read(uint16_t *words);         /* all words; 0 = failed */
int      plat_nvram_write(int index, uint16_t w);  /* verified; 0 = failed */

/* ---- data files (read only) ------------------------------------------- */

/* Open a game data file by its lower-case name, e.g. "vswap.wl1".
 * Returns a handle >= 0, or -1. */
int      plat_fopen(const char *name);
int32_t  plat_fread(int fh, void *buf, int32_t len);
int32_t  plat_fseek(int fh, int32_t pos);    /* absolute; returns pos or -1 */
int32_t  plat_fsize(int fh);
void     plat_fclose(int fh);

#endif
