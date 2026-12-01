# Step 10 — First Playable Build (68000-only Renderer)

## Goal

The complete game runs on the Jaguar using Wolf4SDL's C renderer
(`AsmRefresh`, `ScalePost`, `ScaleShape` in `wl_draw.c`) on the 68000. It will be slow (single-digit fps at full view size),
but every system is integrated: video, input, timing, assets, game logic.
This is the baseline that GPU work in steps 11–12 is measured against.

## Tasks

- [x] Link the game code (`src/*.c`) with the Jaguar backend
      (`src/jag/*`, implementing `plat.h`) into `build/wolf3d.j64`.
- [x] Exclude Wolf4SDL's optional features (`USE_SHADING`, `USE_PARALLAX`,
      `USE_FLOORCEILINGTEX`, `USE_HIRES`, `USE_DIR3DSPR`, sky/weather) from the
      Jaguar build.
- [x] Compile with `m68k-elf-gcc -m68000 -O2 -fomit-frame-pointer`, 32-bit
      `int` (avoid `-mshort`; it breaks newlib ABI and hides int-size bugs).
- [x] Fix alignment faults: any `word`/`long` access at an odd address
      crashes the 68000. Typical culprits: packed byte streams in demos,
      map/RLEW data, sprite post data, `t_compshape` offsets. Read such data
      byte-wise or align it in `mkpak`.
- [x] Optimise the obvious hot spots in C just enough to make testing
      bearable:
  - reduce default view size (`viewsize`) for testing
  - replace 32-bit multiply/divide in inner loops with shifts/tables
    (the 68000 has only 16×16→32 `MULS` and 32/16 `DIVS`; `FixedByFrac`
    and `CalcHeight` should use them directly)
      *Done differently:* exact `FixedMul` from 16x16 multiplies, then the GPU renderer (steps 11/12, 17a).
- [x] Verify the game timing: `CalcTics` must run against the 70 Hz
      `TimeCount`; at low fps tics are large but movement speed must stay
      correct.
- [ ] Run the built-in demos on the Jaguar and compare per-tic checksums with
      the host build (debug build prints them on the Skunkboard console or
      stores them in RAM for the emulator debugger).
      *Open:* `make jag-demotest` exists (logic + pixel hashes per frame); a full pass on BigPEmu/JagMCP is still to be recorded.
- [ ] Play through episode 1 in the emulator: doors, pushwalls, keys,
      elevators, secret levels, boss, end-of-episode screens.
      *Open:* two levels played in BigPEmu so far.

## Deliverables

- `build/wolf3d.j64`: full shareware episode playable (slowly) in BigPEmu.

## Done when

- Demos stay in sync with the host build.
- Episode 1 can be completed without crashes.
- A frame-time breakdown (raycast / walls / sprites / HUD / flip) is
  recorded in `docs/perf-baseline.md` as the reference for step 17.

## Risks

- Expect ~1–5 fps at full view on the 68000; that is fine — correctness is
  the only goal here.
