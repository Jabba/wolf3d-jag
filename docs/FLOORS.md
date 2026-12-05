# Textured floor and ceiling

The first engine feature for mods: one floor and one ceiling texture per
level, drawn by the GPU on the Jaguar. It is a build option (`FLOORS=1`);
the normal build and its tests are unchanged.

## Building

```sh
make rom FLOORS=1 DATA=path/to/your/wl1/files     # -> build/floors/wolf3d-wl1.j64
```

`FLOORS=1` builds everything in `build/floors`. The textures per level come
from a table (`FLOORCEIL`, default `tools/mkpak/floorceil-wl1.txt`), one line
per level:

```
# LEVEL FLOOR CEILING   (VSWAP wall page numbers; 0 = the plain colour)
1   1   22
2   3   22
```

Levels without a line keep the plain colours. Shareware v1.4 has wall
textures in pages 0-55 and 98-105.

### Textures from other data

`IMPORT_WALLS` copies wall textures from another `VSWAP` file (for example
a mod's own art) into empty wall pages of the data being built. Shareware
pages 56-97 are empty:

```sh
make rom FLOORS=1 DATA=data/wl1 FLOORCEIL=data/floorceil-mod.txt \
  IMPORT_WALLS="Wolf3d_MOD/VSWAP.WL1:26=56 Wolf3d_MOD/VSWAP.WL1:27=57"
```

Delete `build/floors/assets-*.pak` after changing `IMPORT_WALLS` or the
table only through the variable (the build does not see that change). Keep
tables that refer to imported pages, and the imported art, out of git.

## How it works

**The routine.** Wolf4SDL already contains textured floors and ceilings
(`USE_FLOORCEILINGTEX`, `src/wl_floorceiling.c`, by DarkOne): for each row
below and above the walls it computes the distance of that row, walks the
map in texture space along the row and draws one texel per pixel. The
texture of each tile comes from the third map plane: ceiling page in the
high byte, floor page in the low byte.

**Data.** The levels have an empty third plane. `tools/mkpak/mkpak.py
--floorceil` fills it while building the asset pack: for each level in the
table, plane 2 becomes one value (`ceiling << 8 | floor`) for every tile,
stored with the same compression the engine already expands. No engine
code reads the table. A map editor could also paint textures per tile.

**Platform split.** As for the walls and the raycast, the drawing loop is
behind `plat.h`: `plat_draw_floor(const plat_floor_t *)`.
`src/host/plat_floor.c` is DarkOne's loop, unchanged apart from taking its
inputs from the struct; it is the reference. On the Jaguar the GPU draws.
All demo frames of the host build are identical to the original routine's.

**Order.** The floor is drawn right after the raycast and before the walls
(`WallRefresh` in `src/wl_draw.c`). The walls then cover exactly the pixels
the original skips (checked: all demo frames identical), so the GPU needs
no per-pixel wall test.

**GPU program.** GPU RAM was full, so the floor program (`gpu_floor` in
`src/jag/gpu_walls.s`, GPU command 5) is an overlay: assembled at the
address of the raycast code, copied there after each raycast and replaced
by the raycast again before the next one (`plat_draw_floor` and
`raycast_restore` in `src/jag/plat_jag.c`). The Blitter does both copies
(about 1 KB each), so the 68000 does not wait for them. The floor is queued
with the walls and sprites (see ARCHITECTURE.md, GPU command queue); the
raycast code goes back once the GPU is idle, just before the next raycast.

- **Fast path** (one texture pair for the whole level, `plat_floor_t.uniform`,
  found by the 68000 once per level): per pixel the texture offset from
  `gu` and `~gv`, two texel reads and shifts into two longwords; four pixels
  per pass, two 32-bit stores. About 19 instructions per pixel.
- **General path** (textures per tile): the exact C algorithm with the wall
  test (limits in GPU RAM), a tile cache and four pixels per longword,
  merged with the screen where only some are drawn.
- **No GPU divisions.** The two divisions per row (`dist`, `tex_step`) are
  computed by the 68000 once per view size (`rows[]`). With the GPU's
  divider, two back-to-back divisions gave slightly different results on
  JagMCP (texture coordinates off by one texel).

## Checks

- Host: the `FLOORS=1` demo frames equal those of Wolf4SDL's original
  routine (compare `WOLF_FRAMELOG` of `--demotest` runs).
- Jaguar: `JAG_EXTRA="-DJAG_FASTSTART -DJAG_FLOOR_CHECK"` compares every
  frame's GPU floor with the C version and stops with the first differing
  pixel. Passes 12000 frames in JagMCP. `JAG_FLOOR_C` draws with the 68000
  instead (slow).

## Cost

JagMCP, `WOLF_PROFILE`, the same demo, frame time in ms:

| | frame |
|---|---|
| no floors | 80-108 |
| first GPU version | 172-206 |
| order + fast path | 138-151 |

The finer profile (2026-12-01) put the GPU floor at about 40 ms per frame
(the walls wait for it), plus about 4 ms on the 68000 for copying the
overlay in and the raycast back (now done by the Blitter, -10 ms).
What remains on the GPU is mostly the two texel reads per pixel from DRAM.

Later work on the whole frame (JagMCP, average over the same stretch of the
demos, `prof_time` / `prof_frames`, ms per frame with floors):

| change | frame |
|---|---|
| half resolution (below) | about -27 |
| 3D view shown straight from a framebuffer | about -2 |
| 68000 sleeps (STOP) while the GPU works | 177 -> 130 |
| status bar copied by rows | 103.1 -> 99.4 |
| GPU command queue (68000 overlaps the GPU) | 99.4 -> 96.4 |

(The last two rows come from a newer, longer measuring window, so they do
not continue the 130 directly.) The GPU is now the limit: a PC-sample
profile (2026-12-04) shows the 68000 asleep about half of each frame,
waiting for walls + floor (~26 ms), the raycast (~14 ms) and the sprites
(~10 ms). Next candidate: let the DSP draw part of the floor.

Hardware: the floors, half resolution and the changes above were played
on a real Jaguar (2026-12-03 to 2026-12-05).

### Half resolution (default)

`FLOORS=1` draws the fast path at half horizontal resolution: one texel for
every two pixels. At the Jaguar's resolution the difference is hard to see
(checked on hardware). Same demo frame in JagMCP: 105 ms instead of 132 ms
(the wait for the floor drops from 47 to 29 ms). The general path (textures
per tile) stays at full resolution.

`FLOORHALF=0` builds the full-resolution version in `build/floors-full`.
`JAG_FLOOR_CHECK` compares with the full-resolution C version, so use it
with `FLOORHALF=0`.
