# Step 11 — GPU Raycaster & Wall Rendering

## Goal

Move the 3D wall refresh (`WallRefresh` → `AsmRefresh` → `Hit*Wall/Door/PWall`
→ `ScalePost`, all in Wolf4SDL's `wl_draw.c`) from the 68000 to the Tom GPU
(and Blitter), reaching a playable frame rate for walls. Wolf4SDL's C
`AsmRefresh` is the reference implementation the GPU code is translated from
and tested against.

## Background

- The original refresh casts one ray per screen column across a 64×64 tile
  map (`tilemap`), records `wallheight[x]` (needed later for sprite
  clipping), and scales a 64-texel wall column to that height.
- The GPU runs at 26.6 MHz with single-cycle ops, 32-bit registers, a
  hardware divider, and only **4 KB of local RAM** for code + data. Code must
  run from local RAM. Main RAM access goes over the shared bus.
- The Blitter can draw a vertically scaled column using A1 fractional
  stepping (texture source via A2/A1 with increments) — or the GPU can write
  pixels itself. Which is faster for 1-pixel-wide columns must be measured.

## Design

1. **68000** (per frame): update game state, compute player position/angle,
   `viewx/viewy`, `viewsin/viewcos`, and publish them in a shared struct.
2. **GPU** (per frame):
   - for each column x in the view: step through the map from the player
     (translation of Wolf4SDL's C `AsmRefresh`), handle doors
     (`doorposition`), pushwalls (`pwallpos`), and compute
     `wallheight[x]`, texture page and texture column
   - draw the column: ceiling colour, scaled texture column, floor colour
   - write `wallheight[]` back to main RAM for sprite clipping
3. **68000** meanwhile prepares the sprite list (`DrawScaleds`) and HUD.
4. Sync via a mailbox flag; 68000 never touches the back buffer while the
   GPU is drawing.

## Tasks

- [x] Data the GPU reads: `tilemap` (64×64 bytes), door positions/state,
      pushwall state, texture page pointer table, `finetangent`/`sintable`
      (or recompute with the hardware divider), `pixelangle[]`,
      `heightnumerator`, view params. Lay these out in one contiguous,
      phrase-aligned block so the GPU can fetch them efficiently.
      *Done:* `plat_raycast_t` (32-bit fields, 4-byte aligned; m68k GCC aligns to 2 by default).
- [x] Write the GPU raycaster in JRISC assembly (`src/jag/gpu_refresh.gas`),
      matching the C reference bit-for-bit on `wallheight[]` and texture
      column (test harness: run both on the same view, compare arrays,
      report mismatches on screen).
      *Done:* cmd 3 in `src/jag/gpu_walls.s`, pushwalls included; harnesses `make jag-raycheck` (every frame) and `make jag-raytest` (pushwalls).
- [ ] Column draw, option A: GPU writes pixels (texture in RAM, step 16.16).
      Option B: GPU programs the Blitter per column (overhead per blit
      matters; batch). Implement A first, benchmark B.
      *A done* (cmd 1); B (Blitter per column) not benchmarked.
- [x] Ceiling/floor fill: Blitter fills the two halves of the view before the
      walls (or per column in the GPU loop) — `VGAClearScreen` replacement.
- [x] Fit in 4 KB: raycaster + column drawer + tables. If it doesn't, keep
      tables in main RAM, or split into overlays loaded per phase (raycast
      pass → write per-column results to RAM → draw pass).
      *Done:* 4056 of 4092 bytes with raycast, walls and sprites; no overlays. Full now.
- [x] Respect GPU errata (no execution from main RAM, careful jump/`MOVEI`
      placement, register bank switching rules for interrupts).
- [x] Keep the C path selectable at runtime/compile time for debugging.
      *Done:* `JAG_RAYCAST_C`.
- [ ] Measure: frame time for walls only at max view size, NTSC and PAL.
      *NTSC done* (`make jag-profile`, see `docs/perf-baseline.md`); PAL open.

## Deliverables

- GPU wall renderer with a debug toggle to compare against the C renderer.

## Done when

- Walls render identically to the C renderer (pixel diff in emulator).
- Wall refresh at full view size ≤ ~25 ms per frame (budget for ≥ 20 fps
  total).

## Risks

- **Biggest technical risk of the project.** Mitigations: get the C reference
  exactly right first (step 03/10), build an automated comparison harness,
  and test on hardware or BigPEmu early, since GPU timing/bugs are poorly
  emulated by Virtual Jaguar.
- Bus contention: 68000 work during GPU rendering slows both. Keep the 68000
  on light work (or halted waiting for the mailbox) during the wall pass if
  needed.
