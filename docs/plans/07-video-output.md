# Step 07 — Video Output

## Goal

Implement the `id_vl`/`id_vh` layer on the Object Processor so all 2D screens
(title, menus, intermissions, status bar, text pages) render correctly.

## Design

- **Framebuffer format:** 8bpp indexed (CLUT) bitmap, 320x200 — matches the
  game's palette-based art, palette fades become 256 CLUT writes, and every
  pixel is one byte for the renderer.
- **Two framebuffers** in DRAM (64 KB each), phrase-aligned. Draw into the
  back buffer, flip at VBL (replaces Mode X `bufferofs`/`displayofs` page
  flipping and `VL_SetScreen`).
- **Aspect ratio:** VGA 320x200 was shown stretched to 4:3. On NTSC use a
  *scaled bitmap object* with vertical scale ≈ 1.2 (200 → 240 lines), or
  show 1:1 with black borders. Start with 1:1, add scaling later.
- **Palette:** VGA uses 6-bit RGB; convert to Tom's CLUT (RGB16 mode,
  R5 B5 G6). Write the CLUT during VBL to avoid tearing.
- **Latches:** Wolf4SDL keeps latches as `SDL_Surface`s
  (`VL_MemToLatch`, `VL_LatchToScreenScaledCoord`); after step 03 they are
  plain `byte*` buffers, copied to the screen by the Blitter.

## Tasks

- [x] `src/jag/jag_video.c`:
  - [x] build the object list each VBL: one bitmap object (back/front
        buffer), a stop object; set `VMODE` (RGB16, CLUT), `BORD1/2`,
        `HDB/HDE/VDB/VDE` for NTSC and PAL
  - [x] `plat_present()` = request flip at next VBL; `VL_WaitVBL` waits on
        `vblcount`
  - [x] palette upload queue applied in the VBL handler
- [x] `id_vl.c` already draws into a linear buffer after step 03 — reuse it
      unchanged on the Jaguar (`VL_Plot`, `VL_Hlin`, `VL_Vlin`, `VL_Bar*`,
      `VL_MemToScreen*`, `VL_ScreenToScreen`, `VL_FadeIn/Out`,
      `VL_SetPalette`); `plat_backbuffer()` returns the Jaguar back buffer.
- [~] Use the Blitter for `VL_Bar` (fill), `VL_ScreenToScreen` and pic
      blits once the C version works (keep C as fallback with a define).
- [x] `VH_UpdateScreen` / `VW_UpdateScreen` → `plat_present()` (flip).
      With full-frame double buffering, anything drawn once (status bar,
      menu backgrounds) must be drawn into both buffers or copied across.
- [~] Screen effects: `FizzleFade` (`id_vh`) — it reads/writes pixels
      between two buffers; works on the linear buffers, but check its
      per-frame pixel budget on the 68000 (move to GPU if slow).
- [x] Red/white damage/bonus flashes (`palshifted`, `InitRedShifts`) work via
      CLUT uploads — verify timing is per VBL.

## Outcome (2026-11-27)

- The **whole game** is built for the Jaguar (`make jag` → `build/wolf3d.j64`,
  2 MB with the shareware pack): game code from `src/`, the Jaguar backend
  `src/jag/plat_jag.c` and the step 06 system layer. In Virtual Jaguar it
  runs the demo loop: PG-13, title, credits, high scores with fades and
  correct colours, then the 3D demo (68000 C renderer, slow - step 10/11).
- Video in `jag_sys.c` (not a separate `jag_video.c`): two 320x200 8bpp
  framebuffers flipped at VBL, the OP list rebuilt every VBL, palette
  changes queued and loaded into the CLUT at VBL (8-bit RGB → RGB16).
  `plat_present()` copies the game's screen buffer into the back buffer and
  requests a flip.
- The game's own `id_vl`/`id_vh` code is used unchanged (linear buffers
  since step 03).
- Startup was ~20 s in Virtual Jaguar, mostly soft-float trig: the tables of
  `BuildTables`/`CalcProjection` are now generated on the host
  (`tools/mktables.c`, `src/wl_mathtab.c`, `-DWOLF_GEN_TABLES`) for all
  builds - same values as the x86 reference (all demo/frame tests still
  match), no float at startup, and no newlib-vs-glibc rounding risk for
  these tables. PG-13 now appears after ~11 s.
- Game changes: `plat_early_init()` (opens the ROM pack) and `plat_exit()`
  (`Quit()` shows the error on the Jaguar); no `$HOME` config dir on the
  Jaguar; `crt0` passes `argc = 0`.
- `[~]` Blitter for fills/copies and the 64 KB per-frame copy in
  `plat_present()` (~24 ms on the 68000): step 10/17. FizzleFade works on
  the linear buffers; speed to be checked in step 10.
- The sign-on memory meters (green bars) draw on black, because the id
  sign-on picture is not used: removed in step 15.

## Deliverables

- ROM that cycles through the signon/title/credits pics and the main menu
  background from `assets.pak` with correct colours and fades.

## Done when

All 2D screens of the game look identical to the host build (compare
screenshots), and fades run at the same speed as on PC.

## Risks

- OP list corruption: rebuild every VBL, keep it in RAM aligned to 32 bytes
  (phrase-aligned at minimum).
- PAL vs NTSC timing differences in video registers — test both.
