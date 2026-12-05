# Optimization strategies

Companion to [17-performance.md](17-performance.md). Several independent
plans for making the Jaguar build fast, with what each is expected to gain,
what it costs, and what it risks. Numbers come from `make jag-profile` in
Virtual Jaguar (NTSC, shareware demo 0, full view 304x152) after the work
of steps 10/11 so far - repeat on BigPEmu/hardware before final decisions.

## Where the time goes today (~340 ms per frame, ~2.9 fps)

| Part | ms | Runs on |
|---|---|---|
| Raycast (`AsmRefresh`: ray stepping, `CalcHeight`, `spotvis`) | ~225 | 68000 |
| Wall column drawing | ~52 | GPU (68000 waits) |
| Sprites / weapon + "Demo" overlay | ~15 / ~12 | GPU (68000 waits) |
| Ceiling/floor clear, screen copy | ~2 / 0.2 | Blitter |
| Game logic, input, status bar, rest | ~35 | 68000 |

## Ground rules for every plan

- **Demo sync is the correctness test.** The renderer feeds the game logic
  (`spotvis` → `FL_VISABLE`, see `CLAUDE.md`). Anything that changes which
  tiles/actors are seen, or rounds differently, desyncs the demos.
- Every GPU/DSP routine keeps a **C reference** used by the host builds
  (like `src/host/plat_walls.c`), so `make test-demos` keeps checking the
  logic, and `make jag-demotest` checks logic **and pixels** on the Jaguar.
- Measure before and after with `make jag-profile`; record results in
  `docs/perf-baseline.md`.

---

## Plan A - GPU raycaster (biggest single win)

**Idea.** Port `AsmRefresh` and its `Hit*` helpers to JRISC. The GPU walks
the rays and writes, per column, what the 68000 needs: the wall column table
(already used by the GPU drawer), `wallheight[]`, and the `spotvis` marks.
The column drawer then runs straight after, without returning to the 68000.

**Expected gain.** ~225 ms → ~10-20 ms. Frame ~340 → ~120 ms (**~8 fps**),
more with the plans below.

**Work.**
1. Make the C raycast table-driven and self-contained (inputs: view
   position/angle, `tilemap`, door positions, pushwall state; outputs:
   columns, `wallheight`, `spotvis`) so it can serve as the host reference.
2. JRISC port: ~600-900 instructions. GPU RAM is 4 KB, shared with the
   drawers (500 bytes now): may need overlays (load raycast, then drawer)
   or moving the sprite drawer elsewhere.
3. `CalcHeight` divides (`heightnumerator / (nx >> 8)`): the GPU `DIV` is
   32/32 unsigned - handle signs and match C's truncation exactly.
4. `tilemap`/`spotvis` stay in DRAM; the GPU reads/writes them directly.

**Risks.** High effort; JRISC hardware bugs (jumps near long-word
boundaries, `DIV` timing); any mismatch desyncs demos - but the demo test
pinpoints the first bad frame.

**Status (2026-11-28): done**; pushwalls added 2026-11-29 (below). C reference: `src/host/plat_raycast.c`
(host demo + frame hashes match, x86 and big-endian). JRISC: cmd 3 in
`src/jag/gpu_walls.s` (GPU program now 2.7 KB of 4 KB). `make jag-raycheck`
compares GPU and C output every frame on the Jaguar. Lesson: m68k GCC aligns
`int32_t`/pointers to 2 bytes - every table the GPU reads with `load` must be
`aligned(4)` (checked at run time). Virtual Jaguar, same build conditions:
frame 3904 -> 924 profile units (~4.2x), walls 2439 -> ~300 (~8x).

**Pushwalls on the GPU (2026-11-29).** `plat_raycast_c` now includes the
pushwall cases (generated from `AsmRefresh`), and the GPU does them too, so
no frame uses the 68000 raycast any more (moving pushwalls stuttered at
100-240 ms per frame before). GPU program: 4056 of 4092 bytes (the
horizontal pushwall case reuses the vertical code with x/y swapped; the
unused cmd 2 was removed). Tests: `make test-raycast` (host, 2304 views
around 24 simulated moving pushwalls in E1M1) and `make jag-raytest` (192
views, GPU vs the original on the Jaguar; checked in JagMCP: 0 differ).
GPU RAM is now full: further GPU code needs overlays or trimming.

## Plan B - faster raycaster on the 68000

**Idea.** Keep the raycast on the 68000 but make it cheap: work with 16-bit
quantities where the values allow, use `DIVU`/`DIVS` (32/16) for
`CalcHeight` when the divisor fits, unroll the tile-step loop, hand-write
the hot loop in 68000 assembly.

**Expected gain.** 1.5-2.5x on the raycast (~225 → ~100-150 ms). Frame
~200-250 ms (**4-5 fps**).

**Work.** Medium. Exactness is easy to keep (same integer maths), and the
host tests prove it.

**Risks.** Low. But it caps out well below Plan A, so it is mostly useful as
a fallback, or for parts of the raycast that don't fit in GPU RAM.

## Plan C - overlap the processors (pipelining)

**Idea.** Today the 68000 waits while the GPU draws. Split the frame:
the raycast (visibility) must finish before the next logic step, but the
**drawing** of walls, sprites and weapon doesn't. Let the GPU draw frame N
into the back buffer while the 68000 runs the logic, input and sound of
frame N+1, then wait for the GPU only before the flip.

**Expected gain.** Hides the GPU drawing time (~80 ms now, ~20-40 ms after
Plan A/E) behind the 68000's logic (~35 ms) - roughly **+20-40% fps**.

**Work.** Medium: double-buffered column/sprite tables, the draw command
issued before the logic step, a GPU-busy wait before `VL_Flip`. Ordering
of 2D overlays (status bar, messages, fizzles) must stay correct.

**Risks.** Bus contention: the 68000 slows down while the GPU/Blitter use
the bus; the gain may be smaller than the sum. Medium complexity in the
frame loop - keep it behind a define with the synchronous path as
fallback.

**Status (2026-11-29): done (first version).** GPU commands no longer wait;
`plat_gpu_sync()` waits where the 68000 touches the screen (`VL_LockSurface`,
`plat_present`, `plat_fill`, `plat_read_screen`, crosshair, fizzle, demo
hash). On the Jaguar `ThreeDRefresh` leaves the flip pending
(`vl_flippending`) and shows the frame at the start of the next one, so the
GPU draws sprites/weapon while the 68000 runs the next tics. Frame 827 ->
675 profile units (~18%) in Virtual Jaguar. The overlay's C now includes
the wait for the GPU + the flip (~310): the GPU sprite drawing is longer
than the logic it overlaps - next target. Status bar updates during logic
also sync (via `VL_LockSurface`); refine if profiling shows it matters.

**Follow-ups (2026-11-29).** The overlay units are 0.1 ms, and the overlay
itself cost ~32 ms that was counted in T before; T now excludes it.
Overlay fields: G GPU wait, V flip, C clear, W raycast (+posting walls),
S sprites (statics, actors), P weapon + posting shapes, T frame.
- Tighter GPU pixel loops (walls 6, sprite fill 4 instructions per pixel).
- Sprites as whole shapes: `ScaleShape`/`SimpleScaleShape` queue one
  `plat_shape_t` per sprite; the column loop runs in `plat_draw_shapes`
  (C reference in `src/host/plat_walls.c`, GPU cmd 4). Frame 40.5 ->
  30.8 ms in Virtual Jaguar (~32 fps; 390 ms before Plan A).
- Measured: the GPU drawing walls slows the 68000 by ~3.5 ms per frame
  (bus contention) - fewer GPU byte writes would help both.

**Second round (2026-12-03 to 2026-12-05, JagMCP, `FLOORS=1`; see
`docs/perf-baseline.md`).**
- 3D view drawn straight into one of three framebuffers and shown by the
  Object Processor with the screen buffer around it (no per-frame copy,
  drawing never waits for the VBL).
- The GPU raises a CPU interrupt when it goes idle; the 68000 waits with
  `STOP` instead of polling the bus: 177 -> 130 ms per frame (142 -> 99.5
  without floors).
- GPU command queue (`jag_gpu_post`): floor, walls and sprites are queued
  and started from the GPU-idle interrupt; `VL_LockSurface` waits only when
  the GPU draws into the locked buffer and the rectangle overlaps the view.
  99.4 -> 96.4 ms. The 68000 now mostly waits at the start of a frame for
  the previous one: the GPU is the limit.

## Plan D - render less (optional "performance" modes)

**Idea.** Fewer pixels: a smaller default view size (already a menu
option), or half horizontal resolution (cast 152 rays, draw double-wide
columns), or a reduced-detail mode for floors/far sprites.

**Expected gain.** Roughly proportional to the pixels: half-width casting
halves raycast and wall drawing.

**Work.** Low for view size; medium for half-width.

**Risks.** **Changes visibility → desyncs demos.** Allowed only as a user
option that is switched off while demos play/record, and it must never be
the default. Looks worse.

## Plan E - memory and bus efficiency

**Ideas.**
- **Textures in DRAM:** wall pages are read from cartridge ROM (slower than
  DRAM). Copy the textures a level uses into RAM at level start (~1.5 MB
  is free, see step 09).
- **Fewer, wider writes:** the GPU writes one byte per pixel down a column.
  Draw columns into a GPU-local buffer and write phrases, or let the
  Blitter scale texture columns (the Jaguar DOOM approach: Blitter does the
  vertical scaling with fractional steps, the GPU only sets it up).
- **Put hot data in GPU RAM:** the column table, the texture column being
  drawn.

**Expected gain.** Wall/sprite drawing 52+27 ms → maybe 15-25 ms; helps
Plan C because the bus is busy for less time.

**Work.** Texture copy: low. Blitter column scaling: medium/high, and it
must still be pixel-identical (the C reference decides which pixel gets
which texel - the Blitter's fractional stepping must match it, or the
column table carries precomputed spans).

**Risks.** Blitter rounding not matching the C reference → pixel
differences (not logic: drawing doesn't affect the game state, so demos
stay in sync; only the pixel check fails, and could then be relaxed for
this one step with care).

**Status (2026-11-28):** texture copy done (`PM_StartupPak` copies the wall
pages to DRAM on the Jaguar). No change in Virtual Jaguar, which does not
model ROM wait states - measure on BigPEmu/hardware.

## Plan F - 68000 housekeeping

**Ideas.** Profile the logic side (`DoActor`, pathing, `UpdatePaletteShifts`,
status bar redraws); present only the view when the status bar hasn't
changed; try `-Os` vs `-O2` (the 68000 has no cache, smaller code is not
automatically faster); remove the `PACKED` attribute from structs that are
not file images (`objtype`, `statobj_t`, `doorobj_t`: GCC accesses packed
members byte by byte on the 68000).

**Expected gain.** 10-30 ms per frame, more after Plan A when logic becomes
a larger share.

**Work.** Low-medium, in small independent pieces.

**Status (2026-11-28):** `PACKED` removed on the Jaguar for `objstruct`,
`statstruct`, `doorstruct` and the gamestate struct (`STATE_STRUCT` in
`wl_def.h`; host keeps them packed for its save files). ROM -30 KB, frame
928 -> 827 profile units (~11%) in Virtual Jaguar. Remaining big items:
moving-pushwall frames still use the 68000 raycast (~1000 units).

**Status (2026-12-04):** game logic profiled with PC sampling in JagMCP:
about 19 ms per frame. The largest item, status bar redraws (4.7 ms, a
32-bit multiply per pixel through aliasing), now copies rows: logic 21.0
-> 17.1 ms. The rest (actors, pathing, doors, sound position) is spread
over many small functions. The same fix pattern made the 2D screens fast:
fades (table built by additions instead of 768 multiplies and divisions per
step), full-screen pictures and menu text.

**Risks.** Removing `PACKED` changes struct layouts: fine for game code,
but check save games (step 16) and anything that writes structs raw.

## Plan G - use the DSP as a second RISC

**Idea.** Jerry's DSP (same JRISC, 8 KB local RAM) is idle until sound
arrives. It could do the raycast while the GPU draws (with Plan A/C), or
take sprite transforms.

**Expected gain.** Parallelism on top of Plan A/C.

**Risks.** The DSP is needed for sound mixing and music (steps 13-14) and
has slower main-memory access. Probably better kept for audio; revisit if
audio leaves enough DSP time.

**Status (2026-12-04):** now the most promising next step. With floors the
GPU is the limit (walls + floor ~26 ms per frame); the DSP could draw part
of the floor rows between its sound interrupts.

---

## Recommended order

1. **Plan A** (GPU raycaster) - the only plan that removes the main
   bottleneck. Do it in two parts: the self-contained C reference first
   (host tests prove it), then the JRISC port (Jaguar demo test proves it).
2. **Plan E, texture copy part** - cheap, measure whether ROM reads matter.
3. **Plan C** (overlap) once the GPU does all 3D work.
4. **Plan F** pieces as profiling shows them worth it.
5. **Plan D** only as optional user settings; **Plan G** only if audio
   leaves the DSP spare.

Target from the plan README: 20+ fps at full view. Rough estimate after
A + C + E: 10-15 fps at full view, 20+ fps one or two view sizes smaller -
to be confirmed by measurement after each step.
