# Step 12 — Sprites, Statics & Player Weapon

## Goal

Draw scaled sprites (enemies, statics, projectiles) and the player weapon
efficiently, clipped against `wallheight[]`, moving Wolf4SDL's C
`ScaleShape` / `SimpleScaleShape` (`wl_draw.c`) to the GPU. (The original's
runtime-compiled x86 scalers are already gone in Wolf4SDL.)

## Background

- `DrawScaleds` (`wl_draw.c`) builds a list of visible objects
  (`vislist`), sorts them far-to-near, and calls `ScaleShape` for each.
- Sprites are stored as `t_compshape`: `leftpix`, `rightpix`, and per-column
  offsets to "posts" (start/end/source triples). Transparent pixels are
  skipped by the post structure.
- `DrawPlayerWeapon` uses `SimpleScaleShape` (no wall clipping).

## Tasks

- [x] Decide the sprite post format on Jaguar (set in `mkpak`):
  - keep `t_compshape` (byte-swapped) — simplest, already tested on host
  - or convert to a GPU-friendly layout (aligned 32-bit post records)
      *Done:* `t_compshape` kept (header native order, posts little-endian).
- [x] Implement sprite drawing on the GPU as a second pass after walls:
  - input: sorted list of (screen x center, height, shape pointer) built on
    the 68000 by `DrawScaleds`, plus `wallheight[]`
  - per visible column: skip if `wallheight[x] > height`, then draw each
    post scaled, skipping transparent runs
  - may require a GPU code overlay (load sprite code after the wall pass)
    if 4 KB is exceeded
      *Done:* cmd 4 draws whole shapes (`plat_draw_shapes`, C reference in `src/host/plat_walls.c`); no overlay needed.
- [x] Player weapon: draw with the same routine but without clipping; it is
      a fixed set of scales for a given view size — consider pre-scaling the
      weapon frames for the active view size into RAM at size change.
      *Done* with the same routine; no pre-scaling.
- [ ] Alternatively benchmark using the **Object Processor** for the weapon
      (a separate scaled bitmap object on top of the framebuffer) — saves
      drawing it each frame. Needs 8bpp with transparency (colour 0 or a
      reserved index) — the game palette uses index 0 as black, so pick a
      reserved transparent index in `mkpak`.
- [ ] Verify sprite ordering and clipping against doors/pushwalls in all
      tricky cases (sprite partly behind a door edge, very close sprites,
      sprites taller than the view).
      *Partly:* host frame hashes match; the GPU checked visually in BigPEmu/JagMCP. A pixel pass of `make jag-demotest` is still open.
- [ ] Keep the C `ScaleShape` path selectable for debugging and as the
      comparison reference.
      *Partly:* the C reference runs on the host; no Jaguar build switch.

## Deliverables

- Full 3D view (walls + sprites + weapon) rendered with GPU assistance.

## Done when

- Pixel-identical (or visually identical, documented if not) to the host
  renderer across the demos.
- Sprites add ≤ ~10 ms per frame in busy scenes (e.g. E1M1 start room with
  guards, E1 boss room).

## Risks

- Many large, close sprites (Hans Grösse, dog packs) can exceed the frame
  budget; consider capping drawing cost (e.g. column skipping at extreme
  scales) only if measurements demand it.
